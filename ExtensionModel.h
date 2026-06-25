#ifndef KIZTREE_EXTENSIONMODEL_H
#define KIZTREE_EXTENSIONMODEL_H

#include <QAbstractTableModel>
#include <QColor>
#include <QString>
#include <vector>
#include "ScannerEngine.h"

struct ExtensionStats {
    QString extension;      // e.g. "mkv" (no dot, lowercase)
    QString friendlyName;   // e.g. "MKV - Matroska Video"
    uint64_t totalSize  = 0;
    uint64_t allocated  = 0;
    uint64_t fileCount  = 0;
    QColor   color;
};

/**
 * @brief Table model for the Extension View panel (right side of Tree View tab).
 * Aggregates all file records by extension and shows per-category statistics.
 */
class ExtensionModel : public QAbstractTableModel {
    Q_OBJECT

public:
    enum Column {
        ColExtension = 0,
        ColFileType,
        ColPercent,
        ColSize,
        ColAllocated,
        ColFiles,
        ColumnCount
    };

    explicit ExtensionModel(QObject *parent = nullptr);

    void setResults(const ScannerEngine::SearchDatabase *db, uint64_t totalDriveSize);

    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    // Access raw stats (used by TreemapWidget for color lookup)
    const std::vector<ExtensionStats>& stats() const { return m_stats; }

private:
    static QString friendlyNameFor(const QString& ext);

    std::vector<ExtensionStats> m_stats;
    const ScannerEngine::SearchDatabase *m_db = nullptr;
    uint64_t m_totalDriveSize = 0;
};

#endif // KIZTREE_EXTENSIONMODEL_H
