#ifndef KIZTREE_MAINWINDOW_H
#define KIZTREE_MAINWINDOW_H

#include <QMainWindow>
#include <memory>
#include <vector>
#include <QLineEdit>
#include <QTableView>
#include <QTreeView>
#include <QTabWidget>
#include <QLabel>
#include <QComboBox>
#include <QPushButton>
#include <QProgressBar>
#include <QString>
#include <QFrame>
#include <QSplitter>
#include "ScannerEngine.h"
#include "TreeEngine.h"

class FileModel;
class TreeModel;
class ExtensionModel;

struct PartitionInfo {
    QString fsType;
    QString name;
    QString devicePath;
    QString mountPoint;
    uint64_t subvolId = 0;
};

class MainWindow : public QMainWindow {
    Q_OBJECT

public:
    explicit MainWindow(QWidget *parent = nullptr);
    ~MainWindow();

    void setDatabase(ScannerEngine::SearchDatabase&& database, QString mountPath, QString devicePath, const QString& fsType);

private slots:
    void populatePartitions();
    void onScanButtonClicked();
    void onSearchTextChanged(const QString &text);
    void onTabChanged(int index);
    void onTreeSelectionChanged();
    void showTreeContextMenu(const QPoint &pos);
    void showFileContextMenu(const QPoint &pos);

private:
    QString getSelectedItemPath(const QModelIndex& index, bool isTreeView);
    void showContextMenu(const QModelIndex &index, const QPoint &globalPos, bool isTreeView);
    void buildFileList();
    void updateDriveInfoPanel();
    void updateStatusBar();

    // Data
    std::unique_ptr<class ScannerManager> m_manager;
    std::vector<PartitionInfo> m_availablePartitions;
    ScannerEngine::SearchDatabase db;
    TreeEngine::TreeDatabase treeDb;
    QString m_fsType;
    QString m_mountPath;
    QString m_devicePath;
    double m_scanTime = 0.0;
    uint64_t m_totalDriveSpace = 0;
    uint64_t m_usedDriveSpace = 0;
    uint64_t m_freeDriveSpace = 0;

    // UI - Top bar
    QComboBox *driveSelector;
    QPushButton *scanBtn;
    QProgressBar *scanProgressBar;
    QLabel *scanTimeLabel;
    QLabel *driveNameLabel;
    QLabel *totalSpaceLabel;
    QLabel *usedSpaceLabel;
    QLabel *freeSpaceLabel;

    // UI - Tab widget
    QTabWidget *tabWidget;

    // UI - Tree View
    QTreeView *treeView;
    TreeModel *treeModel;

    // UI - Extension View (right panel of Tree View tab)
    QTableView      *extTableView;
    ExtensionModel  *extModel;

    // Splitter for Tree View tab layout
    QSplitter *treeHSplitter;  // horizontal: treeView | extTableView

    // UI - File View
    QTableView *fileTableView;
    FileModel *fileModel;

    // UI - Filter bar
    QLineEdit *searchLine;

    // UI - Status bar
    QLabel *statusLabel;
    QLabel *statusRightLabel;
};

#endif //KIZTREE_MAINWINDOW_H
