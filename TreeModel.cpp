#include "TreeModel.h"
#include "GuiUtils.h"
#include <QIcon>
#include <QLocale>

TreeModel::TreeModel(QObject *parent) : QAbstractItemModel(parent) {}

void TreeModel::setData(const ScannerEngine::SearchDatabase* db,
                         TreeEngine::TreeDatabase* tree,
                         const QString& fsType) {
    beginResetModel();
    m_db = db;
    m_tree = tree;
    m_fsType = fsType;
    endResetModel();
}

QModelIndex TreeModel::index(int row, int column, const QModelIndex &parent) const {
    if (!m_tree || !m_db || m_tree->nodes.empty()) {
        return {};
    }

    if (!parent.isValid()) {
        // Top level: children of root
        if (m_tree->rootNodeIdx == 0xFFFFFFFF) return {};

        const auto& rootNode = m_tree->nodes[m_tree->rootNodeIdx];
        if (row < 0 || row >= static_cast<int>(rootNode.children.size())) {
            return {};
        }

        uint32_t childIdx = rootNode.children[row];
        return createIndex(row, column, static_cast<quintptr>(childIdx));
    }

    // Child of an existing node
    uint32_t parentIdx = static_cast<uint32_t>(parent.internalId());
    if (parentIdx & 0x80000000) {
        // File has no children!
        return {};
    }

    if (parentIdx >= m_tree->nodes.size()) return {};

    const auto& parentNode = m_tree->nodes[parentIdx];
    if (row < 0 || row >= static_cast<int>(parentNode.children.size())) {
        return {};
    }

    uint32_t childIdx = parentNode.children[row];
    return createIndex(row, column, static_cast<quintptr>(childIdx));
}

QModelIndex TreeModel::parent(const QModelIndex &index) const {
    if (!index.isValid() || !m_tree) {
        return {};
    }

    uint32_t childIdx = static_cast<uint32_t>(index.internalId());
    uint32_t parentNodeIdx = 0xFFFFFFFF;

    if (childIdx & 0x80000000) {
        // It's a file
        uint32_t fileRecordIdx = childIdx & 0x7FFFFFFF;
        if (fileRecordIdx >= m_db->records.size()) return {};
        uint32_t parentRecordIdx = m_db->records[fileRecordIdx].parentRecordIdx;
        if (parentRecordIdx != 0xFFFFFFFF && parentRecordIdx < m_tree->recordToNodeIdx.size()) {
            parentNodeIdx = m_tree->recordToNodeIdx[parentRecordIdx];
        }
    } else {
        // It's a directory node
        if (childIdx >= m_tree->nodes.size()) return {};
        parentNodeIdx = m_tree->nodes[childIdx].parentNodeIdx;
    }

    // If parent is root or invalid, return invalid (top-level item)
    if (parentNodeIdx == 0xFFFFFFFF || parentNodeIdx == m_tree->rootNodeIdx) {
        return {};
    }

    if (parentNodeIdx >= m_tree->nodes.size()) return {};

    // Find the row of the parent within its own parent
    const auto& parentNode = m_tree->nodes[parentNodeIdx];
    uint32_t grandparentIdx = parentNode.parentNodeIdx;

    if (grandparentIdx == 0xFFFFFFFF) {
        grandparentIdx = m_tree->rootNodeIdx;
    }

    if (grandparentIdx >= m_tree->nodes.size()) return {};

    const auto& grandparentNode = m_tree->nodes[grandparentIdx];
    int parentRow = 0;
    for (uint32_t i = 0; i < grandparentNode.children.size(); ++i) {
        if (grandparentNode.children[i] == parentNodeIdx) {
            parentRow = static_cast<int>(i);
            break;
        }
    }

    return createIndex(parentRow, 0, static_cast<quintptr>(parentNodeIdx));
}

int TreeModel::rowCount(const QModelIndex &parent) const {
    if (!m_tree || !m_db || m_tree->nodes.empty()) {
        return 0;
    }

    if (!parent.isValid()) {
        // Top level: children of root
        if (m_tree->rootNodeIdx == 0xFFFFFFFF) return 0;
        return static_cast<int>(m_tree->nodes[m_tree->rootNodeIdx].children.size());
    }

    uint32_t parentIdx = static_cast<uint32_t>(parent.internalId());
    if (parentIdx & 0x80000000) {
        // File has no children!
        return 0;
    }

    if (parentIdx >= m_tree->nodes.size()) return 0;

    return static_cast<int>(m_tree->nodes[parentIdx].children.size());
}

int TreeModel::columnCount(const QModelIndex &parent) const {
    Q_UNUSED(parent);
    return ColumnCount;
}

QVariant TreeModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || !m_tree || !m_db) {
        return {};
    }

    uint32_t childIdx = static_cast<uint32_t>(index.internalId());
    bool isDir = !(childIdx & 0x80000000);
    uint32_t recordIdx = 0xFFFFFFFF;
    uint64_t totalSize = 0;
    uint64_t fileCount = 0;
    uint64_t subdirCount = 0;
    double percentOfParent = 0.0;

    if (isDir) {
        if (childIdx >= m_tree->nodes.size()) return {};
        const auto& node = m_tree->nodes[childIdx];
        recordIdx = node.recordIdx;
        totalSize = node.totalSize;
        fileCount = node.fileCount;
        subdirCount = node.subdirCount;
        percentOfParent = node.percentOfParent;
    } else {
        recordIdx = childIdx & 0x7FFFFFFF;
        if (recordIdx >= m_db->records.size()) return {};
        const auto& rec = m_db->records[recordIdx];
        totalSize = rec.size;
        percentOfParent = (static_cast<double>(rec.size) / (m_tree->totalDriveSize > 0 ? m_tree->totalDriveSize : 1)) * 100.0;
    }

    if (recordIdx >= m_db->records.size()) return {};
    const auto& rec = m_db->records[recordIdx];

    if (role == Qt::DecorationRole && index.column() == ColName) {
        if (isDir) {
            return QIcon::fromTheme("inode-directory");
        } else {
            return QIcon::fromTheme("document-new");
        }
    }

    if (role == Qt::UserRole && index.column() == ColPercent) {
        return percentOfParent;
    }

    if (role != Qt::DisplayRole) {
        return {};
    }

    switch (index.column()) {
        case ColName:
            return QString::fromUtf8(&m_db->stringPool[rec.nameOffset], rec.nameLen);

        case ColPercent:
            return QString::number(percentOfParent, 'f', 1) + " %";

        case ColSize:
            return GuiUtils::formatSize(totalSize);

        case ColAllocated:
            return GuiUtils::formatSize(totalSize);

        case ColModified:
            if (m_fsType == "ntfs") {
                return QString::fromStdString(GuiUtils::ntfsTimeToLocalStr(rec.modificationTime));
            } else {
                return QString::fromStdString(GuiUtils::uint64ToFormattedTime(rec.modificationTime));
            }

        case ColFiles:
            return isDir ? QVariant(QLocale().toString(static_cast<qulonglong>(fileCount))) : QVariant("");

        case ColSubdirs:
            return isDir ? QVariant(QLocale().toString(static_cast<qulonglong>(subdirCount))) : QVariant("");

        default:
            return {};
    }
}

QVariant TreeModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (role != Qt::DisplayRole || orientation != Qt::Horizontal) return {};

    switch (section) {
        case ColName: return "File Name";
        case ColPercent: return "% of Drive";
        case ColSize: return "Size";
        case ColAllocated: return "Allocated";
        case ColModified: return "Modified";
        case ColFiles: return "Files";
        case ColSubdirs: return "Subdirs";
        default: return {};
    }
}

uint32_t TreeModel::getNodeIndex(const QModelIndex &index) const {
    if (!index.isValid()) return 0xFFFFFFFF;
    return static_cast<uint32_t>(index.internalId());
}

QModelIndex TreeModel::indexForNodeIdx(uint32_t nodeIdx) const {
    if (!m_tree || nodeIdx == 0xFFFFFFFF || nodeIdx >= m_tree->nodes.size())
        return {};

    // Find parent node
    uint32_t parentNodeIdx = m_tree->nodes[nodeIdx].parentNodeIdx;
    if (parentNodeIdx == 0xFFFFFFFF) {
        parentNodeIdx = m_tree->rootNodeIdx;
    }
    if (parentNodeIdx == 0xFFFFFFFF || parentNodeIdx >= m_tree->nodes.size())
        return {};

    // Find row of nodeIdx in parent's children list
    const auto& children = m_tree->nodes[parentNodeIdx].children;
    for (int row = 0; row < static_cast<int>(children.size()); ++row) {
        if (children[row] == nodeIdx) {
            return createIndex(row, 0, static_cast<quintptr>(nodeIdx));
        }
    }
    return {};
}
