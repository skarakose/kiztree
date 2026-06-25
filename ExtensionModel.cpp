#include "ExtensionModel.h"
#include "ExtensionColorMap.h"
#include "GuiUtils.h"

#include <QHash>
#include <QIcon>
#include <QLocale>
#include <algorithm>
#include <string_view>

// ---------------------------------------------------------------------------
// Friendly name table (~50 common extensions)
// ---------------------------------------------------------------------------
static const QHash<QString, QString>& friendlyNameTable() {
    static QHash<QString, QString> t = {
        // Audio
        {"mp3",  "MP3 - MPEG Audio"},
        {"ogg",  "OGG - Ogg Vorbis"},
        {"wav",  "WAV - Waveform Audio"},
        {"wma",  "WMA - Windows Media Audio"},
        {"flac", "FLAC - Lossless Audio"},
        {"aac",  "AAC - Advanced Audio"},
        {"opus", "OPUS - Opus Audio"},
        {"m4a",  "M4A - MPEG-4 Audio"},
        // Video
        {"mkv",  "MKV - Matroska Video"},
        {"mp4",  "MP4 - MPEG-4 Video"},
        {"avi",  "AVI - Audio Video Interleave"},
        {"mov",  "MOV - QuickTime Movie"},
        {"wmv",  "WMV - Windows Media Video"},
        {"webm", "WEBM - WebM Video"},
        {"mpg",  "MPG - MPEG Video"},
        {"mpeg", "MPEG - MPEG Video"},
        {"flv",  "FLV - Flash Video"},
        {"ts",   "TS - Transport Stream"},
        {"m2ts", "M2TS - Blu-ray Video"},
        // Image
        {"jpg",  "JPG - JPEG Image"},
        {"jpeg", "JPEG - JPEG Image"},
        {"png",  "PNG - Portable Network Graphic"},
        {"gif",  "GIF - Animated Image"},
        {"bmp",  "BMP - Bitmap Image"},
        {"tif",  "TIF - Tagged Image"},
        {"tiff", "TIFF - Tagged Image"},
        {"webp", "WEBP - WebP Image"},
        {"svg",  "SVG - Scalable Vector Graphic"},
        {"ico",  "ICO - Icon File"},
        {"heic", "HEIC - High Efficiency Image"},
        {"raw",  "RAW - Camera Raw Image"},
        // Archive
        {"zip",  "ZIP - Zip Archive"},
        {"rar",  "RAR - RAR Archive"},
        {"7z",   "7Z - 7-Zip Archive"},
        {"tar",  "TAR - Tape Archive"},
        {"gz",   "GZ - Gzip Archive"},
        {"bz2",  "BZ2 - Bzip2 Archive"},
        {"xz",   "XZ - XZ Archive"},
        {"zst",  "ZST - Zstandard Archive"},
        // Executable/System
        {"exe",  "EXE - Windows Application"},
        {"dll",  "DLL - Dynamic Link Library"},
        {"sys",  "SYS - System Driver"},
        {"so",   "SO - Shared Library"},
        {"deb",  "DEB - Debian Package"},
        {"rpm",  "RPM - RPM Package"},
        {"apk",  "APK - Android Package"},
        {"msi",  "MSI - Windows Installer"},
        // Text/Data
        {"txt",  "TXT - Text File"},
        {"log",  "LOG - Log File"},
        {"json", "JSON - JSON Data"},
        {"xml",  "XML - XML Data"},
        {"csv",  "CSV - Comma Separated Values"},
        {"md",   "MD - Markdown Document"},
        {"pdf",  "PDF - PDF Document"},
        // Office
        {"doc",  "DOC - Word Document"},
        {"docx", "DOCX - Word Document"},
        {"xls",  "XLS - Excel Spreadsheet"},
        {"xlsx", "XLSX - Excel Spreadsheet"},
        {"ppt",  "PPT - PowerPoint Presentation"},
        {"pptx", "PPTX - PowerPoint Presentation"},
        // Disk Image
        {"iso",  "ISO - Disc Image"},
        {"img",  "IMG - Disk Image"},
        {"bin",  "BIN - Binary Image"},
        {"vdi",  "VDI - VirtualBox Disk"},
        {"vmdk", "VMDK - VMware Disk"},
        {"qcow2","QCOW2 - QEMU Disk Image"},
    };
    return t;
}

// ---------------------------------------------------------------------------

ExtensionModel::ExtensionModel(QObject *parent)
    : QAbstractTableModel(parent) {}

QString ExtensionModel::friendlyNameFor(const QString& ext) {
    return friendlyNameTable().value(ext.toLower(), ext.toUpper() + " File");
}

void ExtensionModel::setResults(const ScannerEngine::SearchDatabase *db, uint64_t totalDriveSize) {
    beginResetModel();

    m_db = db;
    m_totalDriveSize = totalDriveSize;
    m_stats.clear();

    if (!db || db->records.empty()) {
        endResetModel();
        return;
    }

    // Aggregate by extension (lowercase, no dot)
    QHash<QString, int> extIndex; // extension -> index in m_stats
    extIndex.reserve(128);

    for (const auto& rec : db->records) {
        if (rec.isDir) continue;

        // Extract extension from name
        std::string_view name(&db->stringPool[rec.nameOffset], rec.nameLen);
        auto dotPos = name.rfind('.');
        QString ext;
        if (dotPos != std::string_view::npos && dotPos + 1 < name.size()) {
            ext = QString::fromUtf8(name.data() + dotPos + 1,
                                    static_cast<int>(name.size() - dotPos - 1)).toLower();
        } else {
            ext = QString(); // no extension
        }

        auto it = extIndex.find(ext);
        if (it == extIndex.end()) {
            ExtensionStats s;
            s.extension    = ext;
            s.friendlyName = ext.isEmpty() ? "(no extension)" : friendlyNameFor(ext);
            s.color        = ext.isEmpty() ? ExtensionColorMap::kDefaultColor
                                           : ExtensionColorMap::colorFor(ext);
            s.totalSize    = rec.size;
            s.allocated    = rec.size;
            s.fileCount    = 1;
            extIndex.insert(ext, static_cast<int>(m_stats.size()));
            m_stats.push_back(std::move(s));
        } else {
            auto& s = m_stats[it.value()];
            s.totalSize += rec.size;
            s.allocated += rec.size;
            s.fileCount += 1;
        }
    }

    // Default sort: by size descending
    std::sort(m_stats.begin(), m_stats.end(),
              [](const ExtensionStats& a, const ExtensionStats& b) {
                  return a.totalSize > b.totalSize;
              });

    endResetModel();
}

void ExtensionModel::sort(int column, Qt::SortOrder order) {
    if (m_stats.empty()) return;
    beginResetModel();

    auto asc = (order == Qt::AscendingOrder);

    std::sort(m_stats.begin(), m_stats.end(), [&](const ExtensionStats& a, const ExtensionStats& b) {
        switch (column) {
            case ColExtension:
                return asc ? (a.extension < b.extension) : (a.extension > b.extension);
            case ColFileType:
                return asc ? (a.friendlyName < b.friendlyName) : (a.friendlyName > b.friendlyName);
            case ColPercent:
            case ColSize:
            case ColAllocated:
                return asc ? (a.totalSize < b.totalSize) : (a.totalSize > b.totalSize);
            case ColFiles:
                return asc ? (a.fileCount < b.fileCount) : (a.fileCount > b.fileCount);
            default:
                return false;
        }
    });

    endResetModel();
}

int ExtensionModel::rowCount(const QModelIndex& parent) const {
    Q_UNUSED(parent);
    return static_cast<int>(m_stats.size());
}

int ExtensionModel::columnCount(const QModelIndex& parent) const {
    Q_UNUSED(parent);
    return ColumnCount;
}

QVariant ExtensionModel::headerData(int section, Qt::Orientation orientation, int role) const {
    if (role != Qt::DisplayRole || orientation != Qt::Horizontal) return {};
    switch (section) {
        case ColExtension:  return "Extension";
        case ColFileType:   return "File Type";
        case ColPercent:    return "% of Drive";
        case ColSize:       return "Size";
        case ColAllocated:  return "Allocated";
        case ColFiles:      return "Files";
        default:            return {};
    }
}

QVariant ExtensionModel::data(const QModelIndex& index, int role) const {
    if (!index.isValid() || index.row() >= static_cast<int>(m_stats.size()))
        return {};

    const ExtensionStats& s = m_stats[index.row()];

    // Color swatch in Extension column
    if (role == Qt::DecorationRole && index.column() == ColExtension) {
        return s.color;
    }

    // Raw percentage for PercentBarDelegate
    if (role == Qt::UserRole && index.column() == ColPercent) {
        uint64_t ref = (m_totalDriveSize > 0) ? m_totalDriveSize : 1;
        return (static_cast<double>(s.totalSize) / static_cast<double>(ref)) * 100.0;
    }

    if (role != Qt::DisplayRole) return {};

    switch (index.column()) {
        case ColExtension:
            return s.extension.isEmpty() ? QString("(none)") : ("." + s.extension);
        case ColFileType:
            return s.friendlyName;
        case ColPercent: {
            uint64_t ref = (m_totalDriveSize > 0) ? m_totalDriveSize : 1;
            double pct = (static_cast<double>(s.totalSize) / static_cast<double>(ref)) * 100.0;
            return QString::number(pct, 'f', 1) + " %";
        }
        case ColSize:
            return GuiUtils::formatSize(s.totalSize);
        case ColAllocated:
            return GuiUtils::formatSize(s.allocated);
        case ColFiles:
            return QLocale().toString(static_cast<qulonglong>(s.fileCount));
        default:
            return {};
    }
}
