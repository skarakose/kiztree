#include "GuiUtils.h"
#include <ctime>
#include <QStorageInfo>
#include <QLocale>
#include <fcntl.h>
#include <unistd.h>
#include <sys/ioctl.h>
#include <linux/btrfs.h>
#include <set>
#include <cstring>

namespace GuiUtils {

    QString normalizeFsTypeForHelper(const QString& solidFsType) {
        const QString t = solidFsType.trimmed().toLower();
        if (t.contains("ntfs")) {
            return QStringLiteral("ntfs");
        }
        if (t.contains("ext4")) {
            return QStringLiteral("ext4");
        }
        if (t.contains("btrfs")) {
            return QStringLiteral("btrfs");
        }
        return {};
    }

    QList<BtrfsSubvolume> getAllBtrfsSubvolumes() {
        QList<BtrfsSubvolume> btrfsList;
        std::set<uint64_t> seenIds;
        auto volumes = QStorageInfo::mountedVolumes();

        for (const auto& vol : volumes) {
            if (vol.fileSystemType() == "btrfs") {
                QString mp = vol.rootPath();
                int fd = open(mp.toUtf8().constData(), O_RDONLY | O_DIRECTORY);
                if (fd < 0) continue;

                struct btrfs_ioctl_get_subvol_info_args info;
                memset(&info, 0, sizeof(info));

                if (ioctl(fd, BTRFS_IOC_GET_SUBVOL_INFO, &info) >= 0) {
                    if (seenIds.find(info.treeid) == seenIds.end()) {
                        seenIds.insert(info.treeid);
                        BtrfsSubvolume subvol;
                        subvol.id = info.treeid;
                        subvol.name = QString::fromUtf8(info.name);
                        subvol.mountPoint = mp;
                        subvol.devicePath = QString::fromUtf8(vol.device());
                        btrfsList.append(subvol);
                    }
                }
                close(fd);
            }
        }
        return btrfsList;
    }

    std::string uint64ToFormattedTime(const uint64_t timeSeconds) {
        using time_t_limits = std::numeric_limits<std::time_t>;

        const auto max_time_t_as_u64 =
            static_cast<std::uint64_t>(time_t_limits::max());

        if (timeSeconds > max_time_t_as_u64) {
            return "out-of-range";
        }

        const std::time_t tt = static_cast<std::time_t>(timeSeconds);

        std::tm tm{};
        if (::localtime_r(&tt, &tm) == nullptr) {
            return "invalid-time";
        }

        std::array<char, 20> buf{};
        if (std::strftime(buf.data(), buf.size(), "%Y-%m-%d %H:%M:%S", &tm) == 0) {
            return "format-error";
        }
        return std::string{buf.data()};
    }

    std::string ntfsTimeToLocalStr(const uint64_t ntfsTime) {
        if (ntfsTime == 0) {
            return "N/A";
        }

        const std::uint64_t secs1601_u64 = ntfsTime / 10'000'000ULL;
        static constexpr std::int64_t kSecsBetween1601And1970 = 11'644'473'600LL;

        const std::int64_t secs1601 = static_cast<std::int64_t>(secs1601_u64);
        const std::int64_t secs1970 = secs1601 - kSecsBetween1601And1970;

        using time_limits = std::numeric_limits<std::time_t>;
        const auto min_tt = static_cast<std::int64_t>(time_limits::min());
        const auto max_tt = static_cast<std::int64_t>(time_limits::max());

        if (secs1970 < min_tt || secs1970 > max_tt) {
            return "out-of-range";
        }

        const std::time_t tt = static_cast<std::time_t>(secs1970);

        std::tm tm{};
        if (::localtime_r(&tt, &tm) == nullptr) {
            return "invalid-time";
        }

        std::array<char, 20> buf{};
        if (std::strftime(buf.data(), buf.size(), "%Y-%m-%d %H:%M:%S", &tm) == 0) {
            return "format-error";
        }

        return std::string{buf.data()};
    }

    QString formatSize(uint64_t bytes) {
        if (bytes < 1024) {
            return QString::number(bytes) + " B";
        }

        double s = static_cast<double>(bytes) / 1024.0;
        QString unit = "KB";
        if (s >= 1024.0) { s /= 1024.0; unit = "MB"; }
        if (s >= 1024.0) { s /= 1024.0; unit = "GB"; }
        if (s >= 1024.0) { s /= 1024.0; unit = "TB"; }

        return QLocale().toString(s, 'f', 1) + " " + unit;
    }

    QString formatSizeExact(uint64_t bytes) {
        return QLocale().toString(static_cast<qulonglong>(bytes)) + " bytes";
    }
}
