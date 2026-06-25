#ifndef KIZTREE_TREEMAPWIDGET_H
#define KIZTREE_TREEMAPWIDGET_H

#include <QWidget>
#include <QRectF>
#include <QString>
#include <QColor>
#include <vector>
#include <cstdint>

// Forward declarations (avoid ScannerEngine.h TBB/emit issue in headers)
namespace ScannerEngine { struct SearchDatabase; }
namespace TreeEngine    { struct TreeDatabase;   }
class ExtensionModel;

class TreemapWidget : public QWidget {
    Q_OBJECT

public:
    explicit TreemapWidget(QWidget *parent = nullptr);

    void setData(const TreeEngine::TreeDatabase *treeDb,
                 const ScannerEngine::SearchDatabase *db,
                 const ExtensionModel *extModel);

    void setHighlightedNodeIdx(uint32_t nodeIdx);

signals:
    void directorySelected(uint32_t nodeIdx);

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    // ── Flat lists built by rebuildLayout ────────────────────────────────────
    struct FileRect {
        QRectF   rect;
        uint32_t recordIdx;
        QColor   color;
    };
    struct DirRect {
        QRectF   rect;
        uint32_t nodeIdx;
        int      depth;
        QString  label;
        uint64_t totalSize;
        bool     hasHeader;
    };

    // ── Hover / highlight ────────────────────────────────────────────────────
    struct HitResult {
        bool     isFile    = false;
        int      fileIdx   = -1;       // index into m_fileRects
        uint32_t dirNodeIdx = 0xFFFFFFFF;
    };

    // ── Data ─────────────────────────────────────────────────────────────────
    const TreeEngine::TreeDatabase      *m_treeDb  = nullptr;
    const ScannerEngine::SearchDatabase *m_db      = nullptr;
    const ExtensionModel                *m_extModel = nullptr;

    std::vector<FileRect> m_fileRects;
    std::vector<DirRect>  m_dirRects;

    bool       m_layoutDirty = true;
    HitResult  m_hovered;
    uint32_t   m_highlightedNodeIdx = 0xFFFFFFFF;

    // ── Layout ───────────────────────────────────────────────────────────────
    void rebuildLayout();
    void layoutNode(uint32_t nodeIdx, const QRectF& area, int depth);
};

#endif // KIZTREE_TREEMAPWIDGET_H
