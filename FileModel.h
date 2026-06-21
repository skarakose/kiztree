#ifndef KIZTREE_FILEMODEL_H
#define KIZTREE_FILEMODEL_H

#include <QAbstractTableModel>
#include <vector>
#include "ScannerEngine.h"

/**
 * @brief Flat file model for the WizTree "File View" tab.
 * Shows all files sorted by size descending, with percentage bars.
 */
class FileModel : public QAbstractTableModel {
    Q_OBJECT

public:
    enum Column {
        ColName = 0,
        ColPath,
        ColPercent,
        ColSize,
        ColAllocated,
        ColModified,
        ColumnCount
    };

    explicit FileModel(QObject *parent = nullptr);

    void setResults(std::vector<uint32_t> newResults,
                    const ScannerEngine::SearchDatabase* db,
                    const QString& mountPath,
                    const QString& fsType,
                    uint64_t totalDriveSize);

    void sort(int column, Qt::SortOrder order = Qt::AscendingOrder) override;

    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;

    uint32_t getRecordIndex(int row) const;

    // Drag support
    Qt::ItemFlags flags(const QModelIndex &index) const override;
    QStringList mimeTypes() const override;
    QMimeData *mimeData(const QModelIndexList &indexes) const override;

private:
    std::vector<uint32_t> m_results;
    const ScannerEngine::SearchDatabase* m_db = nullptr;
    QString m_mountPath;
    QString m_fsType;
    uint64_t m_totalDriveSize = 0;
};

#endif //KIZTREE_FILEMODEL_H
