// VITAL FIX: TBB and Qt both want 'emit'.
#ifdef emit
#define QT_EMIT_BACKUP emit
#undef emit
#endif

#include "TreemapWidget.h"
#include "ScannerEngine.h"
#include "TreeEngine.h"

#ifdef QT_EMIT_BACKUP
#define emit QT_EMIT_BACKUP
#undef QT_EMIT_BACKUP
#endif

#include "ExtensionModel.h"
#include "ExtensionColorMap.h"
#include "GuiUtils.h"

#include <QPainter>
#include <QMouseEvent>
#include <QToolTip>
#include <QFontMetrics>
#include <algorithm>
#include <numeric>
#include <limits>
#include <cmath>

// ============================================================================
// Squarified Treemap — correct, simple, no depth limit
// Each rectangle stops being subdivided only when it's too small to see.
// ============================================================================

// Minimum pixel dimension for a block to be rendered at all
static constexpr double kMinSize = 4.0;
// Header height for a directory label
static constexpr int kHeaderH = 14;
// Minimum height to draw a header
static constexpr int kMinHeaderHeight = 18;

// ---------------------------------------------------------------------------
// squarify: distribute `items` (each with a .size) into `area`.
// Writes the computed QRectF back into each item's .rect.
// ---------------------------------------------------------------------------
struct SqItem { int idx; uint64_t size; QRectF rect; };

static void squarify(std::vector<SqItem>& items, const QRectF& area)
{
    if (items.empty() || area.width() < 1 || area.height() < 1) return;

    double total = 0;
    for (auto& it : items) total += static_cast<double>(it.size);
    if (total <= 0) return;

    // Normalize to pixel area
    const double px = area.width() * area.height();
    std::vector<double> norm(items.size());
    for (int i = 0; i < (int)items.size(); ++i)
        norm[i] = (static_cast<double>(items[i].size) / total) * px;

    // Worst aspect ratio for items[s..e] in a strip of given short side
    auto worst = [&](int s, int e, double side) -> double {
        if (side <= 0) return std::numeric_limits<double>::max();
        double sum = 0, mn = norm[s], mx = norm[s];
        for (int i = s; i <= e; ++i) {
            sum += norm[i]; mn = std::min(mn, norm[i]); mx = std::max(mx, norm[i]);
        }
        double w = side * side / sum;
        return std::max(w * mx, mn / w);
    };

    QRectF rem = area;
    int s = 0, n = (int)items.size();

    // Flush items[s..e] into rem, then shrink rem
    auto flush = [&](int s2, int e) {
        bool horiz = rem.width() >= rem.height();
        double sum = 0;
        for (int i = s2; i <= e; ++i) sum += norm[i];
        if (sum <= 0) return;
        double strip = sum / (horiz ? rem.width() : rem.height());
        double pos   = horiz ? rem.top() : rem.left();
        for (int i = s2; i <= e; ++i) {
            double len = (norm[i] / sum) * (horiz ? rem.width() : rem.height());
            items[i].rect = horiz
                ? QRectF(rem.left(), pos, strip, len)
                : QRectF(pos, rem.top(), len, strip);
            pos += len;
        }
        if (horiz)
            rem = QRectF(rem.left(), rem.top() + strip, rem.width(), rem.height() - strip);
        else
            rem = QRectF(rem.left() + strip, rem.top(), rem.width() - strip, rem.height());
    };

    while (s < n) {
        double side = std::min(rem.width(), rem.height());
        int e = s;
        while (e + 1 < n && worst(s, e + 1, side) <= worst(s, e, side))
            ++e;
        flush(s, e);
        s = e + 1;
    }
}

// ============================================================================
// TreemapWidget
// ============================================================================
TreemapWidget::TreemapWidget(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
    setMinimumHeight(100);
    setAttribute(Qt::WA_OpaquePaintEvent, true);
}

void TreemapWidget::setData(const TreeEngine::TreeDatabase *treeDb,
                            const ScannerEngine::SearchDatabase *db,
                            const ExtensionModel *extModel)
{
    m_treeDb   = treeDb;
    m_db       = db;
    m_extModel = extModel;
    m_hovered  = {};
    m_layoutDirty = true;
    update();
}

void TreemapWidget::setHighlightedNodeIdx(uint32_t nodeIdx)
{
    m_highlightedNodeIdx = nodeIdx;
    update();
}

// ============================================================================
// Layout — build flat list of rectangles to draw
// ============================================================================

// Recursively layout a directory node into `area`.
// Stops only when area is too small.
void TreemapWidget::layoutNode(uint32_t nodeIdx, const QRectF& area, int depth)
{
    if (!m_treeDb || !m_db) return;
    if (area.width() < kMinSize || area.height() < kMinSize) return;
    if (nodeIdx >= m_treeDb->nodes.size()) return;

    const auto& node = m_treeDb->nodes[nodeIdx];
    if (node.totalSize == 0) return;

    // Get directory name for label
    QString label;
    if (node.recordIdx < m_db->records.size()) {
        const auto& rec = m_db->records[node.recordIdx];
        label = QString::fromUtf8(&m_db->stringPool[rec.nameOffset], rec.nameLen);
    }
    if (label.isEmpty()) label = "/";

    // Reserve header strip (only if there's room)
    bool hasHeader = (depth > 0) && (area.height() >= kMinHeaderHeight);
    QRectF inner = hasHeader ? area.adjusted(1, kHeaderH, -1, -1) : area;

    // Record this directory as a DirRect for painting/hit-testing
    m_dirRects.push_back({ area, nodeIdx, depth, label, node.totalSize, hasHeader });

    if (inner.width() < kMinSize || inner.height() < kMinSize) return;

    // Separate children: subdirs vs files
    std::vector<SqItem> children;
    children.reserve(node.children.size());
    int childIdx = 0;
    for (uint32_t encoded : node.children) {
        if (encoded & 0x80000000) {
            uint32_t ri = encoded & 0x7FFFFFFF;
            if (ri < m_db->records.size()) {
                uint64_t sz = m_db->records[ri].size;
                if (sz > 0) children.push_back({ childIdx, sz, {} });
            }
        } else {
            if (encoded < m_treeDb->nodes.size()) {
                uint64_t sz = m_treeDb->nodes[encoded].totalSize;
                if (sz > 0) children.push_back({ childIdx, sz, {} });
            }
        }
        ++childIdx;
    }

    if (children.empty()) return;

    squarify(children, inner);

    // Map results
    int ci = 0;
    for (uint32_t encoded : node.children) {
        // find matching SqItem for this child
        SqItem* sq = nullptr;
        for (auto& it : children) {
            if (it.idx == ci) { sq = &it; break; }
        }
        ++ci;
        if (!sq || sq->rect.width() < kMinSize || sq->rect.height() < kMinSize) continue;

        if (encoded & 0x80000000) {
            // File
            uint32_t ri = encoded & 0x7FFFFFFF;
            if (ri < m_db->records.size()) {
                const auto& rec = m_db->records[ri];
                QString name = QString::fromUtf8(&m_db->stringPool[rec.nameOffset], rec.nameLen);
                m_fileRects.push_back({ sq->rect, ri, ExtensionColorMap::colorForFilename(name) });
            }
        } else {
            // Subdir — recurse (no depth limit, only pixel size limit)
            layoutNode(encoded, sq->rect, depth + 1);
        }
    }
}

void TreemapWidget::rebuildLayout()
{
    m_dirRects.clear();
    m_fileRects.clear();
    m_layoutDirty = false;

    if (!m_treeDb || !m_db || m_treeDb->nodes.empty()) return;
    if (m_treeDb->rootNodeIdx == 0xFFFFFFFF) return;

    layoutNode(m_treeDb->rootNodeIdx, QRectF(0, 0, width(), height()), 0);
}

// ============================================================================
// Paint
// ============================================================================
void TreemapWidget::paintEvent(QPaintEvent*)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, false);
    p.fillRect(rect(), QColor(15, 15, 20));

    if (m_layoutDirty) rebuildLayout();

    if (!m_treeDb || m_treeDb->nodes.empty()) {
        p.setPen(QColor(100, 100, 120));
        p.drawText(rect(), Qt::AlignCenter, "Scan a drive to see the treemap");
        return;
    }

    // 1. Draw files (colored rectangles)
    for (const auto& fr : m_fileRects) {
        bool hov = (m_hovered.isFile && m_hovered.fileIdx < m_fileRects.size()
                    && &m_fileRects[m_hovered.fileIdx] == &fr);
        QColor col = hov ? fr.color.lighter(130) : fr.color;
        p.fillRect(fr.rect, col);

        // Glass highlight
        QRectF glass(fr.rect.left(), fr.rect.top(), fr.rect.width(), fr.rect.height() * 0.3);
        QLinearGradient g(glass.topLeft(), glass.bottomLeft());
        g.setColorAt(0, QColor(255,255,255,55));
        g.setColorAt(1, QColor(255,255,255,0));
        p.fillRect(glass, g);

        // 1px dark border
        p.setPen(QColor(0,0,0,90));
        p.drawRect(fr.rect.adjusted(0,0,-1,-1));

        // Label if large enough
        if (fr.rect.width() > 40 && fr.rect.height() > 14 && fr.recordIdx != 0xFFFFFFFF) {
            const auto& rec = m_db->records[fr.recordIdx];
            QString name = QString::fromUtf8(&m_db->stringPool[rec.nameOffset], rec.nameLen);
            p.setPen(QColor(255,255,255,210));
            QFont f = p.font(); f.setPointSize(6); p.setFont(f);
            p.drawText(fr.rect.adjusted(2,2,-2,-2), Qt::AlignTop|Qt::AlignLeft,
                       QFontMetrics(f).elidedText(name, Qt::ElideRight, (int)fr.rect.width()-4));
        }
    }

    // 2. Draw directory borders + headers on top
    QFont dirFont = p.font();
    dirFont.setPointSize(7);
    dirFont.setBold(true);
    p.setFont(dirFont);

    for (const auto& dr : m_dirRects) {
        bool highlighted = (dr.nodeIdx == m_highlightedNodeIdx);
        bool hovered = (!m_hovered.isFile && m_hovered.dirNodeIdx == dr.nodeIdx);

        // Border
        QPen pen;
        if (highlighted)     pen = QPen(QColor(255,220,50), 2);
        else if (hovered)    pen = QPen(QColor(200,220,255), 1);
        else if (dr.depth==0) pen = QPen(QColor(0,0,0,0), 0);       // root: no border
        else if (dr.depth==1) pen = QPen(QColor(60,60,75), 2);
        else                  pen = QPen(QColor(40,40,55), 1);
        p.setPen(pen);
        if (dr.depth > 0) p.drawRect(dr.rect.adjusted(0,0,-1,-1));

        // Header
        if (dr.hasHeader) {
            QRectF hdr(dr.rect.left(), dr.rect.top(), dr.rect.width(), kHeaderH);
            QLinearGradient hg(hdr.topLeft(), hdr.bottomLeft());
            hg.setColorAt(0, QColor(30,30,45,220));
            hg.setColorAt(1, QColor(20,20,30,200));
            p.fillRect(hdr, hg);

            // Label: name + size
            QString label = dr.label + "  (" + GuiUtils::formatSize(dr.totalSize) + ")";
            p.setPen(highlighted ? QColor(255,230,80) : QColor(210,210,230));
            QFontMetrics fm(dirFont);
            p.drawText(QRectF(hdr.left()+3, hdr.top(), hdr.width()-6, hdr.height()),
                       Qt::AlignVCenter | Qt::AlignLeft,
                       fm.elidedText(label, Qt::ElideRight, (int)hdr.width()-6));
        }
    }
}

// ============================================================================
// Hit testing
// ============================================================================
void TreemapWidget::mouseMoveEvent(QMouseEvent* ev)
{
    if (m_layoutDirty) rebuildLayout();
    const QPointF pos = ev->position();

    HitResult hit{};

    // Check files first (they're on top visually)
    for (int i = (int)m_fileRects.size()-1; i >= 0; --i) {
        if (m_fileRects[i].rect.contains(pos)) {
            hit.isFile = true;
            hit.fileIdx = i;
            break;
        }
    }

    // If no file hit, find deepest dir
    if (!hit.isFile) {
        int bestDepth = -1;
        for (const auto& dr : m_dirRects) {
            if (dr.rect.contains(pos) && dr.depth > bestDepth) {
                bestDepth = dr.depth;
                hit.dirNodeIdx = dr.nodeIdx;
            }
        }
        if (bestDepth >= 0) hit.isFile = false;
    }

    if (hit.isFile != m_hovered.isFile || hit.fileIdx != m_hovered.fileIdx
        || hit.dirNodeIdx != m_hovered.dirNodeIdx) {
        m_hovered = hit;
        update();
    }

    // Tooltip
    if (hit.isFile && hit.fileIdx < m_fileRects.size()) {
        const auto& fr = m_fileRects[hit.fileIdx];
        if (fr.recordIdx < m_db->records.size()) {
            const auto& rec = m_db->records[fr.recordIdx];
            QString name = QString::fromUtf8(&m_db->stringPool[rec.nameOffset], rec.nameLen);
            QString path = QString::fromStdString(m_db->getFullPath(rec.parentRecordIdx));
            QToolTip::showText(ev->globalPosition().toPoint(),
                QString("<b>%1</b><br>%2<br>%3").arg(
                    name.toHtmlEscaped(), path.toHtmlEscaped(), GuiUtils::formatSize(rec.size)),
                this);
        }
    } else {
        for (const auto& dr : m_dirRects) {
            if (dr.nodeIdx == hit.dirNodeIdx) {
                QToolTip::showText(ev->globalPosition().toPoint(),
                    QString("<b>%1</b><br>%2").arg(
                        dr.label.toHtmlEscaped(), GuiUtils::formatSize(dr.totalSize)),
                    this);
                break;
            }
        }
    }
}

void TreemapWidget::mousePressEvent(QMouseEvent* ev)
{
    if (ev->button() != Qt::LeftButton) return;
    if (m_layoutDirty) rebuildLayout();
    if (!m_hovered.isFile) {
        Q_EMIT directorySelected(m_hovered.dirNodeIdx);
    }
}

void TreemapWidget::leaveEvent(QEvent*)
{
    m_hovered = {};
    QToolTip::hideText();
    update();
}

void TreemapWidget::resizeEvent(QResizeEvent*)
{
    m_layoutDirty = true;
    update();
}
