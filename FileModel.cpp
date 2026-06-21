// VITAL FIX: TBB and Qt both want 'emit'.
#ifdef emit
#define QT_EMIT_BACKUP emit
#undef emit
#endif

#include <execution>
#include <algorithm>

#ifdef QT_EMIT_BACKUP
#define emit QT_EMIT_BACKUP
#undef QT_EMIT_BACKUP
#endif

#include <string>
#include <QIcon>
#include <QMimeData>
#include <QUrl>
#include <QDir>
#include <QLocale>
#include "FileModel.h"
#include "GuiUtils.h"

FileModel::FileModel(QObject *parent) : QAbstractTableModel(parent) {}

void FileModel::setResults(std::vector<uint32_t> newResults,
                            const ScannerEngine::SearchDatabase* db,
                            const QString& mountPath,
                            const QString& fsType,
                            uint64_t totalDriveSize) {
    beginResetModel();
    m_results = std::move(newResults);
    m_db = db;
    m_mountPath = mountPath;
    m_fsType = fsType;
    m_totalDriveSize = totalDriveSize;
    endResetModel();
}

void FileModel::sort(int column, Qt::SortOrder order) {
    if (!m_db || m_results.empty()) {
        return;
    }

    beginResetModel();

    // Cache resolved paths for sorting by Path
    std::vector<std::string> resolvedPaths;
    if (column == ColPath) {
        resolvedPaths.resize(m_db->records.size());
        std::vector<bool> resolved(m_db->records.size(), false);

        auto resolvePath = [&](auto& self, uint32_t idx) -> const std::string& {
            if (idx == 0xFFFFFFFF) {
                static const std::string empty;
                return empty;
            }
            if (resolved[idx]) {
                return resolvedPaths[idx];
            }
            const auto& rec = m_db->records[idx];
            const std::string& parentPath = self(self, rec.parentRecordIdx);
            std::string name(&m_db->stringPool[rec.nameOffset], rec.nameLen);
            if (parentPath == "/") {
                resolvedPaths[idx] = "/" + name;
            } else if (parentPath.empty()) {
                resolvedPaths[idx] = name.empty() ? "/" : name;
            } else {
                resolvedPaths[idx] = parentPath + "/" + name;
            }
            resolved[idx] = true;
            return resolvedPaths[idx];
        };

        // Pre-resolve parent paths serially
        for (uint32_t idx : m_results) {
            resolvePath(resolvePath, m_db->records[idx].parentRecordIdx);
        }
    }

    auto policy = std::execution::par;

    auto compareCaseInsensitive = [](std::string_view s1, std::string_view s2) {
        return std::lexicographical_compare(
            s1.begin(), s1.end(),
            s2.begin(), s2.end(),
            [](char a, char b) {
                return std::tolower(static_cast<unsigned char>(a)) <
                       std::tolower(static_cast<unsigned char>(b));
            }
        );
    };

    auto getResolvedPath = [&](uint32_t parentIdx) -> const std::string& {
        if (parentIdx == 0xFFFFFFFF || parentIdx >= resolvedPaths.size()) {
            static const std::string empty;
            return empty;
        }
        return resolvedPaths[parentIdx];
    };

    auto compare = [&](uint32_t aIdx, uint32_t bIdx) {
        const auto& a = m_db->records[aIdx];
        const auto& b = m_db->records[bIdx];

        if (order == Qt::AscendingOrder) {
            switch (column) {
                case ColName:
                    return compareCaseInsensitive(
                        std::string_view(&m_db->stringPool[a.nameOffset], a.nameLen),
                        std::string_view(&m_db->stringPool[b.nameOffset], b.nameLen)
                    );
                case ColPath: {
                    const std::string& pathA = getResolvedPath(a.parentRecordIdx);
                    const std::string& pathB = getResolvedPath(b.parentRecordIdx);
                    return compareCaseInsensitive(pathA, pathB);
                }
                case ColPercent:
                case ColSize:
                case ColAllocated:
                    return a.size < b.size;
                case ColModified:
                    return a.modificationTime < b.modificationTime;
                default:
                    return false;
            }
        } else {
            switch (column) {
                case ColName:
                    return compareCaseInsensitive(
                        std::string_view(&m_db->stringPool[b.nameOffset], b.nameLen),
                        std::string_view(&m_db->stringPool[a.nameOffset], a.nameLen)
                    );
                case ColPath: {
                    const std::string& pathA = getResolvedPath(a.parentRecordIdx);
                    const std::string& pathB = getResolvedPath(b.parentRecordIdx);
                    return compareCaseInsensitive(pathB, pathA);
                }
                case ColPercent:
                case ColSize:
                case ColAllocated:
                    return b.size < a.size;
                case ColModified:
                    return b.modificationTime < a.modificationTime;
                default:
                    return false;
            }
        }
    };

    std::sort(policy, m_results.begin(), m_results.end(), compare);
    endResetModel();
}

int FileModel::rowCount(const QModelIndex &parent) const {
    Q_UNUSED(parent);
    return static_cast<int>(m_results.size());
}

int FileModel::columnCount(const QModelIndex &parent) const {
    Q_UNUSED(parent);
    return ColumnCount;
}

QVariant FileModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (role != Qt::DisplayRole || orientation != Qt::Horizontal) return {};
    switch (section) {
        case ColName: return "File Name";
        case ColPath: return "Path";
        case ColPercent: return "% of Drive";
        case ColSize: return "Size";
        case ColAllocated: return "Allocated";
        case ColModified: return "Modified";
        default: return {};
    }
}

QVariant FileModel::data(const QModelIndex &index, int role) const {
    if (!index.isValid() || !m_db) {
        return {};
    }

    if (index.row() < 0 || index.row() >= static_cast<int>(m_results.size())) {
        return {};
    }

    uint32_t recordIdx = m_results[index.row()];
    const ScannerEngine::FileRecord &rec = m_db->records[recordIdx];

    // Icon for the name column
    if (role == Qt::DecorationRole && index.column() == ColName) {
        if (rec.isDir) {
            return rec.isSymlink ? QIcon::fromTheme("inode-directory-symlink", QIcon::fromTheme("folder-remote")) : QIcon::fromTheme("inode-directory");
        }
        return rec.isSymlink ? QIcon::fromTheme("emblem-symbolic-link") : QIcon::fromTheme("document-new");
    }

    // Raw percentage value for the PercentBarDelegate
    if (role == Qt::UserRole && index.column() == ColPercent) {
        uint64_t refSize = (m_totalDriveSize > 0) ? m_totalDriveSize : 1;
        return (static_cast<double>(rec.size) / static_cast<double>(refSize)) * 100.0;
    }

    if (role != Qt::DisplayRole) {
        return {};
    }

    switch (index.column()) {
        case ColName:
            return QString::fromUtf8(&m_db->stringPool[rec.nameOffset], rec.nameLen);

        case ColPath:
            return QString::fromStdString(m_db->getFullPath(rec.parentRecordIdx));

        case ColPercent: {
            uint64_t refSize = (m_totalDriveSize > 0) ? m_totalDriveSize : 1;
            double pct = (static_cast<double>(rec.size) / static_cast<double>(refSize)) * 100.0;
            return QString::number(pct, 'f', 1) + " %";
        }

        case ColSize:
            return GuiUtils::formatSize(rec.size);

        case ColAllocated:
            return GuiUtils::formatSize(rec.size); // Approximate

        case ColModified:
            if (m_fsType == "ntfs") {
                return QString::fromStdString(GuiUtils::ntfsTimeToLocalStr(rec.modificationTime));
            } else {
                return QString::fromStdString(GuiUtils::uint64ToFormattedTime(rec.modificationTime));
            }

        default:
            return {};
    }
}

uint32_t FileModel::getRecordIndex(int row) const {
    if (row < 0 || row >= static_cast<int>(m_results.size())) {
        return 0;
    }
    return m_results[row];
}

Qt::ItemFlags FileModel::flags(const QModelIndex &index) const {
    Qt::ItemFlags defaultFlags = QAbstractTableModel::flags(index);
    if (index.isValid()) {
        return Qt::ItemIsDragEnabled | defaultFlags;
    }
    return defaultFlags;
}

QStringList FileModel::mimeTypes() const {
    return {"text/uri-list"};
}

QMimeData *FileModel::mimeData(const QModelIndexList &indexes) const {
    if (!m_db || m_mountPath.isEmpty()) {
        return nullptr;
    }

    QList<QUrl> urls;

    for (const QModelIndex &index : indexes) {
        if (index.column() == 0) {
            uint32_t recordIdx = m_results[index.row()];
            const auto &rec = m_db->records[recordIdx];
            QString fileName = QString::fromUtf8(&m_db->stringPool[rec.nameOffset], rec.nameLen);
            QString internalPath = QString::fromStdString(m_db->getFullPath(rec.parentRecordIdx));
            QString fullPath = QDir::cleanPath(m_mountPath + "/" + internalPath + "/" + fileName);
            urls.append(QUrl::fromLocalFile(fullPath));
        }
    }

    if (urls.isEmpty()) {
        return nullptr;
    }

    auto *mimeData = new QMimeData();
    mimeData->setUrls(urls);
    return mimeData;
}
