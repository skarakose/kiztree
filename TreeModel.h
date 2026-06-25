#ifndef KIZTREE_TREEMODEL_H
#define KIZTREE_TREEMODEL_H

#include <QAbstractItemModel>
#include "ScannerEngine.h"
#include "TreeEngine.h"

/**
 * @brief Tree model for the WizTree "Tree View" tab.
 * Displays directories in a hierarchical tree with size, percentage, and file count columns.
 */
class TreeModel : public QAbstractItemModel {
    Q_OBJECT

public:
    enum Column {
        ColName = 0,
        ColPercent,
        ColSize,
        ColAllocated,
        ColModified,
        ColFiles,
        ColSubdirs,
        ColumnCount
    };

    explicit TreeModel(QObject *parent = nullptr);

    void setData(const ScannerEngine::SearchDatabase* db,
                 TreeEngine::TreeDatabase* tree,
                 const QString& fsType);

    // QAbstractItemModel interface
    QModelIndex index(int row, int column, const QModelIndex &parent = QModelIndex()) const override;
    QModelIndex parent(const QModelIndex &index) const override;
    int rowCount(const QModelIndex &parent = QModelIndex()) const override;
    int columnCount(const QModelIndex &parent = QModelIndex()) const override;
    QVariant data(const QModelIndex &index, int role = Qt::DisplayRole) const override;
    QVariant headerData(int section, Qt::Orientation orientation, int role = Qt::DisplayRole) const override;

    /**
     * @brief Returns the TreeNode index for a given model index.
     */
    uint32_t getNodeIndex(const QModelIndex &index) const;

    /**
     * @brief Returns the QModelIndex for a given TreeNode index.
     * Used by TreemapWidget to navigate the tree to a clicked directory.
     */
    QModelIndex indexForNodeIdx(uint32_t nodeIdx) const;

private:
    const ScannerEngine::SearchDatabase* m_db = nullptr;
    TreeEngine::TreeDatabase* m_tree = nullptr;
    QString m_fsType;
};

#endif //KIZTREE_TREEMODEL_H
