#include <KFileItem>
#include <KFileItemActions>
#include <KFileItemListProperties>
#include <QClipboard>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QFont>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QMimeData>
#include <QProcess>
#include <QSplitter>
#include <QStatusBar>
#include <QStorageInfo>
#include <QTimer>
#include <QVBoxLayout>
#include <algorithm>
#include <chrono>
#include <numeric>

#include "ExtensionModel.h"
#include "FileModel.h"
#include "GuiUtils.h"
#include "MainWindow.h"
#include "PercentBarDelegate.h"
#include "ScannerManager.h"
#include "TreeModel.h"

#include <Solid/Block>
#include <Solid/Device>
#include <Solid/StorageAccess>
#include <Solid/StorageVolume>

MainWindow::~MainWindow() = default;

MainWindow::MainWindow(QWidget *parent)
    : QMainWindow(parent), m_manager(std::make_unique<ScannerManager>(this)) {
  setWindowTitle("KizTree");

  auto *centralWidget = new QWidget(this);
  auto *mainLayout = new QVBoxLayout(centralWidget);
  mainLayout->setSpacing(0);
  mainLayout->setContentsMargins(0, 0, 0, 0);

  // ========================================
  // TOP BAR: Drive selector + Info panel
  // ========================================
  auto *topBar = new QFrame(centralWidget);
  topBar->setObjectName("topBar");
  topBar->setFrameShape(QFrame::NoFrame);
  auto *topBarLayout = new QHBoxLayout(topBar);
  topBarLayout->setContentsMargins(4, 4, 4, 4);
  topBarLayout->setSpacing(8);

  // Left side: Drive selector + Scan button
  auto *selectGrid = new QGridLayout();
  selectGrid->setHorizontalSpacing(4);
  selectGrid->setVerticalSpacing(0);

  auto *selectLabel = new QLabel("Select:", topBar);
  selectGrid->addWidget(selectLabel, 0, 0);

  driveSelector = new QComboBox(topBar);
  driveSelector->setMinimumWidth(350);
  driveSelector->setPlaceholderText("No drive selected");
  selectGrid->addWidget(driveSelector, 0, 1);

  scanBtn = new QPushButton("Scan", topBar);
  scanBtn->setIcon(QIcon::fromTheme("media-playback-start"));
  scanBtn->setEnabled(false);
  connect(scanBtn, &QPushButton::clicked, this, &MainWindow::onScanButtonClicked);
  selectGrid->addWidget(scanBtn, 0, 2);

  scanProgressBar = new QProgressBar(topBar);
  scanProgressBar->setTextVisible(false);
  scanProgressBar->setRange(0, 100);
  scanProgressBar->setValue(0);
  scanProgressBar->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
  selectGrid->addWidget(scanProgressBar, 1, 0, 1, 3);

  scanTimeLabel = new QLabel("", topBar);
  scanTimeLabel->setStyleSheet("color: palette(text); font-size: 11px;");
  scanTimeLabel->hide();
  selectGrid->addWidget(scanTimeLabel, 2, 0, 1, 3);

  topBarLayout->addLayout(selectGrid);

  // Middle: Selection info (Horizontal arrangement)
  auto *infoLayout = new QHBoxLayout();
  infoLayout->setContentsMargins(16, 0, 0, 0);
  infoLayout->setSpacing(16);

  driveNameLabel = new QLabel("", topBar);
  driveNameLabel->setStyleSheet("font-weight: bold; font-size: 12px;");
  infoLayout->addWidget(driveNameLabel);

  totalSpaceLabel = new QLabel("", topBar);
  totalSpaceLabel->setStyleSheet("font-size: 12px;");
  infoLayout->addWidget(totalSpaceLabel);

  usedSpaceLabel = new QLabel("", topBar);
  usedSpaceLabel->setStyleSheet("font-size: 12px;");
  infoLayout->addWidget(usedSpaceLabel);

  freeSpaceLabel = new QLabel("", topBar);
  freeSpaceLabel->setStyleSheet("font-size: 12px;");
  infoLayout->addWidget(freeSpaceLabel);

  topBarLayout->addLayout(infoLayout);
  topBarLayout->addStretch();

  mainLayout->addWidget(topBar);

  // ========================================
  // TAB WIDGET: Tree View + File View
  // ========================================
  tabWidget = new QTabWidget(centralWidget);

  // --- Tree View Tab ---
  // Layout: horizontal splitter [ treeView | extTableView ]
  treeHSplitter = new QSplitter(Qt::Horizontal);
  treeHSplitter->setChildrenCollapsible(false);

  // Tree view (left)
  treeView = new QTreeView();
  treeModel = new TreeModel(this);
  treeView->setModel(treeModel);
  treeView->setAlternatingRowColors(true);
  treeView->setSelectionBehavior(QAbstractItemView::SelectRows);
  treeView->setSortingEnabled(false);
  treeView->setAnimated(true);
  treeView->setUniformRowHeights(true);
  treeView->setItemDelegateForColumn(TreeModel::ColPercent,
                                     new PercentBarDelegate(this));
  treeView->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(treeView, &QTreeView::customContextMenuRequested, this,
          &MainWindow::showTreeContextMenu);
  treeView->header()->setStretchLastSection(true);
  treeView->header()->setSectionResizeMode(QHeaderView::Interactive);
  connect(treeView->selectionModel(), &QItemSelectionModel::selectionChanged,
          this, &MainWindow::onTreeSelectionChanged);

  // Extension table (right panel)
  extTableView = new QTableView();
  extModel = new ExtensionModel(this);
  extTableView->setModel(extModel);
  extTableView->setAlternatingRowColors(true);
  extTableView->setSelectionBehavior(QAbstractItemView::SelectRows);
  extTableView->verticalHeader()->setVisible(false);
  extTableView->setWordWrap(false);
  extTableView->setSortingEnabled(true);
  extTableView->setItemDelegateForColumn(ExtensionModel::ColPercent,
                                         new PercentBarDelegate(this));
  extTableView->horizontalHeader()->setSectionResizeMode(
      QHeaderView::Interactive);
  extTableView->horizontalHeader()->setStretchLastSection(true);
  extTableView->setColumnWidth(ExtensionModel::ColExtension, 80);
  extTableView->setColumnWidth(ExtensionModel::ColFileType, 160);
  extTableView->setColumnWidth(ExtensionModel::ColPercent, 110);
  extTableView->setColumnWidth(ExtensionModel::ColSize, 90);
  extTableView->setColumnWidth(ExtensionModel::ColAllocated, 90);
  extTableView->setMinimumWidth(200);

  treeHSplitter->addWidget(treeView);
  treeHSplitter->addWidget(extTableView);
  treeHSplitter->setStretchFactor(0, 55);
  treeHSplitter->setStretchFactor(1, 45);

  tabWidget->addTab(treeHSplitter, QIcon::fromTheme("view-list-tree"),
                    "Tree View");

  // --- File View Tab ---
  auto *fileTab = new QWidget();
  auto *fileTabLayout = new QVBoxLayout(fileTab);
  fileTabLayout->setContentsMargins(0, 4, 0, 0);

  // Filter bar for File View
  auto *filterBar = new QHBoxLayout();
  filterBar->setContentsMargins(8, 0, 8, 4);

  searchLine = new QLineEdit(fileTab);
  searchLine->setPlaceholderText("Filter files...");
  searchLine->setClearButtonEnabled(true);
  searchLine->addAction(QIcon::fromTheme("edit-find"),
                        QLineEdit::LeadingPosition);
  connect(searchLine, &QLineEdit::textChanged, this,
          &MainWindow::onSearchTextChanged);
  filterBar->addWidget(searchLine);

  fileTabLayout->addLayout(filterBar);

  fileTableView = new QTableView(fileTab);
  fileModel = new FileModel(this);
  fileTableView->setModel(fileModel);
  fileTableView->setAlternatingRowColors(true);
  fileTableView->setSelectionBehavior(QAbstractItemView::SelectRows);
  fileTableView->verticalHeader()->setVisible(false);
  fileTableView->setWordWrap(false);
  fileTableView->setSortingEnabled(true);
  fileTableView->setItemDelegateForColumn(FileModel::ColPercent,
                                          new PercentBarDelegate(this));
  fileTableView->setContextMenuPolicy(Qt::CustomContextMenu);
  connect(fileTableView, &QTableView::customContextMenuRequested, this,
          &MainWindow::showFileContextMenu);

  // Column widths
  fileTableView->horizontalHeader()->setSectionResizeMode(
      QHeaderView::Interactive);
  fileTableView->horizontalHeader()->setStretchLastSection(true);
  fileTableView->setColumnWidth(FileModel::ColName, 300);
  fileTableView->setColumnWidth(FileModel::ColPath, 350);
  fileTableView->setColumnWidth(FileModel::ColPercent, 120);
  fileTableView->setColumnWidth(FileModel::ColSize, 100);
  fileTableView->setColumnWidth(FileModel::ColAllocated, 100);

  // Drag support
  fileTableView->setDragEnabled(true);
  fileTableView->setDragDropMode(QAbstractItemView::DragOnly);
  fileTableView->setDefaultDropAction(Qt::CopyAction);

  fileTabLayout->addWidget(fileTableView);
  tabWidget->addTab(fileTab, QIcon::fromTheme("view-list-details"),
                    "File View");

  connect(tabWidget, &QTabWidget::currentChanged, this,
          &MainWindow::onTabChanged);

  mainLayout->addWidget(tabWidget);

  // ========================================
  // STATUS BAR
  // ========================================
  statusLabel = new QLabel(this);
  statusRightLabel = new QLabel(this);
  statusBar()->addWidget(statusLabel, 1);
  statusBar()->addPermanentWidget(statusRightLabel);

  setCentralWidget(centralWidget);
  resize(1200, 800);

  // Connect scanner manager signals
  connect(m_manager.get(), &ScannerManager::progressMessage, statusLabel,
          &QLabel::setText);
  connect(m_manager.get(), &ScannerManager::progressValue, scanProgressBar,
          &QProgressBar::setValue);
  connect(m_manager.get(), &ScannerManager::errorMessage, this,
          [](const QString &title, const QString &msg) {
            QMessageBox::critical(nullptr, title, msg);
          });

  // Populate partition combo box on startup
  QTimer::singleShot(0, this, &MainWindow::populatePartitions);
}

void MainWindow::populatePartitions() {
  driveSelector->clear();
  m_availablePartitions.clear();

  auto devices =
      Solid::Device::listFromType(Solid::DeviceInterface::StorageVolume);
  for (const auto &device : devices) {
    auto *volume = device.as<Solid::StorageVolume>();
    auto *block = device.as<Solid::Block>();

    if (!volume || !block) {
      continue;
    }

    if (volume->fsType().contains("ntfs", Qt::CaseInsensitive) ||
        volume->fsType().contains("ext4", Qt::CaseInsensitive)) {
      auto *access = device.as<Solid::StorageAccess>();
      QString mp = access ? access->filePath() : "";
      if (mp.isEmpty()) {
        continue;
      }

      PartitionInfo info = {volume->fsType(), device.product(), block->device(),
                            mp};
      m_availablePartitions.push_back(info);
    }
  }

  auto btrfsVols = GuiUtils::getAllBtrfsSubvolumes();
  for (const auto &subvol : btrfsVols) {
    PartitionInfo info = {"btrfs", subvol.name, subvol.devicePath,
                          subvol.mountPoint, subvol.id};
    m_availablePartitions.push_back(info);
  }

  for (int i = 0; i < static_cast<int>(m_availablePartitions.size()); ++i) {
    const auto &p = m_availablePartitions[i];
    QString text =
        QString("[%1] %2 (%3) - %4")
            .arg(p.fsType.toUpper(), p.name, p.devicePath, p.mountPoint);
    driveSelector->addItem(text, i);
  }

  if (!m_availablePartitions.empty()) {
    scanBtn->setEnabled(true);
  }
}

void MainWindow::onScanButtonClicked() {
  if (m_manager->isRunning()) {
    m_manager->requestCancel();
    return;
  }

  int idx = driveSelector->currentIndex();
  if (idx < 0 || idx >= static_cast<int>(m_availablePartitions.size())) {
    return;
  }

  const auto &selected = m_availablePartitions[idx];
  const QString fsTypeNormalized =
      GuiUtils::normalizeFsTypeForHelper(selected.fsType);
  if (fsTypeNormalized.isEmpty()) {
    QMessageBox::warning(this, tr("Unsupported filesystem"),
                         tr("This filesystem type is not supported for raw "
                            "scanning.\n\nDetected: %1")
                             .arg(selected.fsType));
    return;
  }

  scanBtn->setText("Cancel");
  scanProgressBar->setValue(0);
  scanProgressBar->setVisible(true);
  scanTimeLabel->setText("");
  scanTimeLabel->hide();
  driveSelector->setEnabled(false);

  auto newDb = m_manager->scanDevice(selected.devicePath, fsTypeNormalized,
                                     selected.mountPoint);

  scanBtn->setText("Scan");
  driveSelector->setEnabled(true);

  if (newDb) {
    setDatabase(std::move(*newDb), selected.mountPoint, selected.devicePath,
                selected.fsType);
  } else {
    statusLabel->setText("Scan failed or cancelled.");
  }
}

void MainWindow::setDatabase(ScannerEngine::SearchDatabase &&database,
                             QString mountPath, QString devicePath,
                             const QString &fsType) {
  auto startTime = std::chrono::steady_clock::now();

  db = std::move(database);

  if (mountPath == "Not Mounted") {
    mountPath.clear();
  }

  m_mountPath = std::move(mountPath);
  m_devicePath = std::move(devicePath);

  const QString fsTypeNormalized = GuiUtils::normalizeFsTypeForHelper(fsType);
  m_fsType = fsTypeNormalized.isEmpty() ? fsType : fsTypeNormalized;

  // Calculate directory sizes (from kerything's ScannerEngine)
  db.calculateDirectorySizes();

  // Get drive space info
  if (!m_mountPath.isEmpty()) {
    QStorageInfo storageInfo(m_mountPath);
    if (storageInfo.isValid()) {
      m_totalDriveSpace = static_cast<uint64_t>(storageInfo.bytesTotal());
      m_freeDriveSpace = static_cast<uint64_t>(storageInfo.bytesAvailable());
      m_usedDriveSpace = m_totalDriveSpace - m_freeDriveSpace;
    }
  } else {
    // Estimate from scanned data
    m_totalDriveSpace = 0;
    for (const auto &rec : db.records) {
      if (!rec.isDir) {
        m_totalDriveSpace += rec.size;
      }
    }
    m_usedDriveSpace = m_totalDriveSpace;
    m_freeDriveSpace = 0;
  }

  // Build tree database
  treeDb.totalDriveSize = m_totalDriveSpace;
  treeDb.usedDriveSize = m_usedDriveSpace;
  treeDb.buildFromDatabase(db);

  // Update Tree View
  treeModel->setData(&db, &treeDb, m_fsType);

  // Set initial column widths for tree view after data is loaded
  treeView->setColumnWidth(TreeModel::ColName, 300);
  treeView->setColumnWidth(TreeModel::ColPercent, 120);
  treeView->setColumnWidth(TreeModel::ColSize, 100);
  treeView->setColumnWidth(TreeModel::ColAllocated, 100);
  treeView->setColumnWidth(TreeModel::ColModified, 160);
  treeView->setColumnWidth(TreeModel::ColFiles, 80);
  treeView->setColumnWidth(TreeModel::ColSubdirs, 80);

  // Update Extension View
  extModel->setResults(&db, m_totalDriveSpace);
  extTableView->horizontalHeader()->setSortIndicator(ExtensionModel::ColSize,
                                                     Qt::DescendingOrder);
  extModel->sort(ExtensionModel::ColSize, Qt::DescendingOrder);

  // Build and update File View
  buildFileList();

  // Default sort by size descending in File View
  fileTableView->horizontalHeader()->setSortIndicator(FileModel::ColSize,
                                                      Qt::DescendingOrder);
  fileModel->sort(FileModel::ColSize, Qt::DescendingOrder);

  auto endTime = std::chrono::steady_clock::now();
  m_scanTime = std::chrono::duration<double>(endTime - startTime).count();

  // Update UI
  updateDriveInfoPanel();
  updateStatusBar();

  QString title = QString("[%1] - KizTree").arg(m_devicePath);
  setWindowTitle(title);

  scanTimeLabel->setText(
      QString("Processing complete in %1 seconds").arg(m_scanTime, 0, 'f', 2));
  scanTimeLabel->show();
  scanProgressBar->setValue(100);
}

void MainWindow::buildFileList() {
  // Collect all file record indices (non-directory)
  std::vector<uint32_t> allFiles;
  allFiles.reserve(db.records.size());

  QString filterText = searchLine ? searchLine->text().toLower() : "";

  for (uint32_t i = 0; i < static_cast<uint32_t>(db.records.size()); ++i) {
    const auto &rec = db.records[i];
    // Include files (and optionally directories)
    if (!rec.isDir) {
      if (!filterText.isEmpty()) {
        QString name =
            QString::fromUtf8(&db.stringPool[rec.nameOffset], rec.nameLen)
                .toLower();
        if (!name.contains(filterText)) {
          continue;
        }
      }
      allFiles.push_back(i);
    }
  }

  fileModel->setResults(std::move(allFiles), &db, m_mountPath, m_fsType,
                        m_totalDriveSpace);
}

void MainWindow::updateDriveInfoPanel() {
  driveNameLabel->setText(
      QString("[%1] %2").arg(m_fsType.toUpper(), m_devicePath));

  totalSpaceLabel->setText(QString("Total Space:    %1")
                               .arg(GuiUtils::formatSize(m_totalDriveSpace)));

  if (m_totalDriveSpace > 0) {
    double usedPct = (static_cast<double>(m_usedDriveSpace) /
                      static_cast<double>(m_totalDriveSpace)) *
                     100.0;
    double freePct = 100.0 - usedPct;

    usedSpaceLabel->setText(QString("Space Used:    %1  (%2%)")
                                .arg(GuiUtils::formatSize(m_usedDriveSpace))
                                .arg(QString::number(usedPct, 'f', 1)));

    freeSpaceLabel->setText(QString("Space Free:     %1  (%2%)")
                                .arg(GuiUtils::formatSize(m_freeDriveSpace))
                                .arg(QString::number(freePct, 'f', 1)));
  } else {
    usedSpaceLabel->setText(QString("Space Used:    %1")
                                .arg(GuiUtils::formatSize(m_usedDriveSpace)));
    freeSpaceLabel->setText("Space Free:     N/A");
  }
}

void MainWindow::updateStatusBar() {
  uint64_t totalFiles = 0;
  uint64_t totalSize = 0;
  for (const auto &rec : db.records) {
    if (!rec.isDir) {
      totalFiles++;
      totalSize += rec.size;
    }
  }

  statusRightLabel->setText(QString("(%L1 files  Total Size: %2)")
                                .arg(totalFiles)
                                .arg(GuiUtils::formatSize(totalSize)));

  statusLabel->setText(QString("%L1 objects indexed").arg(db.records.size()));
}

void MainWindow::onSearchTextChanged(const QString &text) {
  Q_UNUSED(text);
  if (db.records.empty())
    return;
  buildFileList();

  // Re-sort
  int sortCol = fileTableView->horizontalHeader()->sortIndicatorSection();
  Qt::SortOrder sortOrder =
      fileTableView->horizontalHeader()->sortIndicatorOrder();
  fileModel->sort(sortCol, sortOrder);
}

void MainWindow::onTabChanged(int index) {
  Q_UNUSED(index);
  updateStatusBar();
}

void MainWindow::onTreeSelectionChanged() {
  auto selectedIndexes = treeView->selectionModel()->selectedRows();
  if (selectedIndexes.isEmpty())
    return;

  uint32_t nodeIdx = treeModel->getNodeIndex(selectedIndexes.first());
  if (nodeIdx == 0xFFFFFFFF)
    return;

  if (nodeIdx & 0x80000000) {
    // It's a file
    uint32_t fileRecordIdx = nodeIdx & 0x7FFFFFFF;
    if (fileRecordIdx >= db.records.size())
      return;
    const auto &rec = db.records[fileRecordIdx];
    QString path = QString::fromStdString(db.getFullPath(fileRecordIdx));
    statusLabel->setText(QString("Selected: %1  |  Size: %2")
                             .arg(path)
                             .arg(GuiUtils::formatSize(rec.size)));
    return;
  }

  if (nodeIdx >= treeDb.nodes.size())
    return;

  const auto &node = treeDb.nodes[nodeIdx];
  const auto &rec = db.records[node.recordIdx];

  QString path = QString::fromStdString(db.getFullPath(node.recordIdx));

  statusLabel->setText(
      QString("Selected: %1  |  Size: %2  |  Files: %L3  |  Subdirs: %L4")
          .arg(path)
          .arg(GuiUtils::formatSize(node.totalSize))
          .arg(node.fileCount)
          .arg(node.subdirCount));
}

void MainWindow::showTreeContextMenu(const QPoint &pos) {
  showContextMenu(treeView->indexAt(pos),
                  treeView->viewport()->mapToGlobal(pos), true);
}

void MainWindow::showFileContextMenu(const QPoint &pos) {
  showContextMenu(fileTableView->indexAt(pos),
                  fileTableView->viewport()->mapToGlobal(pos), false);
}

void MainWindow::showContextMenu(const QModelIndex &index,
                                 const QPoint &globalPos, bool isTreeView) {
  if (!index.isValid())
    return;

  QModelIndexList selectedIndexes =
      isTreeView ? treeView->selectionModel()->selectedRows()
                 : fileTableView->selectionModel()->selectedRows();
  if (selectedIndexes.isEmpty()) {
    selectedIndexes.append(index);
  }

  KFileItemList items;
  QString firstPath;
  for (const QModelIndex &idx : selectedIndexes) {
    QString fullPath = getSelectedItemPath(idx, isTreeView);
    if (!fullPath.isEmpty()) {
      if (firstPath.isEmpty()) {
        firstPath = fullPath;
      }
      KFileItem fileItem(QUrl::fromLocalFile(fullPath));
      fileItem.determineMimeType();
      items.append(fileItem);
    }
  }

  if (items.isEmpty())
    return;

  QMenu menu(this);
  KFileItemActions menuActions;

  bool isMounted = !m_mountPath.isEmpty();
  if (isMounted) {
    menuActions.setItemListProperties(KFileItemListProperties(items));
    menuActions.insertOpenWithActionsTo(nullptr, &menu, QStringList());
  }

  QAction *actOpen =
      new QAction(QIcon::fromTheme("document-open"), "Open", this);
  actOpen->setShortcut(QKeySequence(Qt::Key_Return));

  QAction *actOpenFolder =
      new QAction(QIcon::fromTheme("folder-open"), "Open File Location", this);
  actOpenFolder->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_Return));

  QAction *actOpenTerminal = new QAction(QIcon::fromTheme("utilities-terminal"),
                                         "Open Terminal Here", this);
  actOpenTerminal->setShortcut(QKeySequence(Qt::ALT | Qt::SHIFT | Qt::Key_F4));

  menu.addAction(actOpen);
  menu.addAction(actOpenFolder);
  menu.addAction(actOpenTerminal);

  menu.addSeparator();

  QAction *actCopyFile =
      new QAction(QIcon::fromTheme("edit-copy"), "Copy File", this);
  actCopyFile->setShortcut(QKeySequence(Qt::CTRL | Qt::Key_C));

  QAction *actCopyFileName =
      new QAction(QIcon::fromTheme("edit-copy"), "Copy File Name", this);
  actCopyFileName->setShortcut(QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C));

  QAction *actCopyFullPath =
      new QAction(QIcon::fromTheme("link"), "Copy Full Path", this);
  actCopyFullPath->setShortcut(QKeySequence(Qt::CTRL | Qt::ALT | Qt::Key_C));

  menu.addAction(actCopyFile);
  menu.addAction(actCopyFileName);
  menu.addAction(actCopyFullPath);

  menu.addSeparator();

  if (isMounted) {
    menuActions.addActionsTo(&menu);
  } else {
    menu.addAction("Metadata/Actions unavailable (Unmounted)")
        ->setEnabled(false);
  }

  QAction *selected = menu.exec(globalPos);
  if (!selected)
    return;

  QFileInfo fi(firstPath);
  QString dirPath = fi.isDir() ? fi.absoluteFilePath() : fi.absolutePath();

  if (selected == actOpen) {
    QDesktopServices::openUrl(QUrl::fromLocalFile(firstPath));
  } else if (selected == actOpenFolder) {
    QDesktopServices::openUrl(QUrl::fromLocalFile(dirPath));
  } else if (selected == actOpenTerminal) {
    if (!QProcess::startDetached("konsole", {}, dirPath)) {
      if (!QProcess::startDetached("gnome-terminal",
                                   {"--working-directory=" + dirPath})) {
        if (!QProcess::startDetached("xdg-terminal", {}, dirPath)) {
          QProcess::startDetached("xterm", {}, dirPath);
        }
      }
    }
  } else if (selected == actCopyFile) {
    QList<QUrl> urls;
    for (const auto &item : items) {
      urls.append(item.url());
    }
    auto *mimeData = new QMimeData();
    mimeData->setUrls(urls);
    QGuiApplication::clipboard()->setMimeData(mimeData);
  } else if (selected == actCopyFileName) {
    QStringList fileNames;
    for (const auto &item : items) {
      fileNames.append(item.name());
    }
    QGuiApplication::clipboard()->setText(fileNames.join('\n'));
  } else if (selected == actCopyFullPath) {
    QStringList fullPaths;
    for (const auto &item : items) {
      fullPaths.append(item.localPath());
    }
    QGuiApplication::clipboard()->setText(fullPaths.join('\n'));
  }
}

QString MainWindow::getSelectedItemPath(const QModelIndex &index,
                                        bool isTreeView) {
  if (!index.isValid() || db.records.empty())
    return {};

  QString relativePath;
  QString fileName;

  if (isTreeView) {
    uint32_t nodeIdx = treeModel->getNodeIndex(index);
    if (nodeIdx == 0xFFFFFFFF)
      return {};

    if (nodeIdx & 0x80000000) {
      uint32_t fileRecordIdx = nodeIdx & 0x7FFFFFFF;
      if (fileRecordIdx >= db.records.size())
        return {};
      const auto &rec = db.records[fileRecordIdx];
      fileName = QString::fromUtf8(&db.stringPool[rec.nameOffset], rec.nameLen);
      relativePath =
          QString::fromStdString(db.getFullPath(rec.parentRecordIdx));
    } else {
      if (nodeIdx >= treeDb.nodes.size())
        return {};
      const auto &node = treeDb.nodes[nodeIdx];
      relativePath = QString::fromStdString(db.getFullPath(node.recordIdx));
      return QDir::cleanPath(m_mountPath + "/" + relativePath);
    }
  } else {
    uint32_t recordIdx = fileModel->getRecordIndex(index.row());
    if (recordIdx >= db.records.size())
      return {};
    const auto &rec = db.records[recordIdx];
    fileName = QString::fromUtf8(&db.stringPool[rec.nameOffset], rec.nameLen);
    relativePath = QString::fromStdString(db.getFullPath(rec.parentRecordIdx));
  }

  return QDir::cleanPath(m_mountPath + "/" + relativePath + "/" + fileName);
}
