#ifndef KIZTREE_GUIUTILS_H
#define KIZTREE_GUIUTILS_H

#include <QString>
#include <string>
#include <QList>
#include <cstdint>

namespace GuiUtils {
    struct BtrfsSubvolume {
        QString name;
        uint64_t id;
        QString mountPoint;
        QString devicePath;
    };

    QList<BtrfsSubvolume> getAllBtrfsSubvolumes();

    /**
     * Normalizes a filesystem type string to a standard format.
     */
    [[nodiscard]] QString normalizeFsTypeForHelper(const QString& solidFsType);

    /**
     * Converts a timestamp in seconds since the Unix epoch to a formatted
     * date and time string in the local time zone.
     */
    [[nodiscard]] std::string uint64ToFormattedTime(uint64_t timeSeconds);

    /**
     * Converts an NTFS timestamp to a human-readable date and time string.
     */
    [[nodiscard]] std::string ntfsTimeToLocalStr(uint64_t ntfsTime);

    /**
     * Formats a byte size to a human-readable string (e.g., "1.5 GB").
     */
    [[nodiscard]] QString formatSize(uint64_t bytes);

    /**
     * Formats a byte size with full precision (e.g., "1,234,567 bytes").
     */
    [[nodiscard]] QString formatSizeExact(uint64_t bytes);
}

#endif //KIZTREE_GUIUTILS_H
