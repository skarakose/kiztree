#ifndef KIZTREE_EXTENSIONCOLORMAP_H
#define KIZTREE_EXTENSIONCOLORMAP_H

#include <QColor>
#include <QHash>
#include <QString>
#include <QStringList>

namespace ExtensionColorMap {

    // WizTree-compatible category-based color scheme (13 categories + gray fallback)
    struct Category {
        QColor color;
        QStringList extensions;
    };

    inline const Category kCategories[] = {
        { QColor(0xD4, 0x7A, 0x1E), { "mp3","ogg","wav","wma","flac","aac","m4a","opus","aiff" } },
        { QColor(0x9A, 0xB8, 0x1E), { "mkv","mp4","mpeg","mpg","mov","ogm","ogv","swf","webm","wmv","avi","flv","m4v","3gp","ts","m2ts" } },
        { QColor(0x2E, 0x8B, 0x2E), { "bmp","gif","jpeg","jpg","pcx","png","tga","tif","tiff","webp","ico","heic","avif","svg","raw","cr2","nef","arw" } },
        { QColor(0x80, 0x2E, 0xB8), { "7z","ace","arj","cab","gz","gzip","jar","rar","tar","tgz","z","zip","bz2","xz","zst","lz4","lzma" } },
        { QColor(0xC8, 0x3C, 0x6E), { "exe","apk","appimage","deb","rpm","flatpak","snap","run" } },
        { QColor(0x1E, 0x6A, 0xB8), { "dll","so","dylib","o","a","lib" } },
        { QColor(0x6E, 0x5A, 0xD4), { "sys","ko","kext","drv" } },
        { QColor(0xB8, 0x1E, 0xA0), { "txt","log","md","rst","csv","tsv","json","xml","yaml","yml","toml","ini","cfg","conf" } },
        { QColor(0xCC, 0x1A, 0x1A), { "vdi","vhd","vhdx","qcow","qcow2","vmdk","img" } },
        { QColor(0x80, 0x72, 0x1A), { "iso","nrg","bin","cue","mdf","dmg" } },
        { QColor(0x1A, 0x80, 0x72), { "doc","dot","wbk","docx","xls","xlsx","ppt","pptx","pub","odt","ods","odp","pdf" } },
        { QColor(0x66, 0x3D, 0x1A), { "msi","pkg","setup" } },
    };

    inline constexpr QColor kDefaultColor = QColor(0x80, 0x80, 0x80);

    /**
     * Build and return a static extension -> color hash map.
     * Call once; result is cached.
     */
    inline const QHash<QString, QColor>& colorMap() {
        static QHash<QString, QColor> map = []() {
            QHash<QString, QColor> m;
            m.reserve(256);
            for (const auto& cat : kCategories) {
                for (const QString& ext : cat.extensions) {
                    m.insert(ext, cat.color);
                }
            }
            return m;
        }();
        return map;
    }

    /**
     * Returns the color for a given extension string.
     * The extension should be lowercase without the leading dot (e.g. "mkv").
     * Returns kDefaultColor (gray) for unknown extensions.
     */
    inline QColor colorFor(const QString& ext) {
        return colorMap().value(ext.toLower(), kDefaultColor);
    }

    /**
     * Returns the color for a filename (extracts extension automatically).
     * Extension is extracted as the part after the last dot.
     */
    inline QColor colorForFilename(const QString& filename) {
        int dot = filename.lastIndexOf('.');
        if (dot < 0 || dot == filename.size() - 1) return kDefaultColor;
        return colorFor(filename.mid(dot + 1));
    }

} // namespace ExtensionColorMap

#endif // KIZTREE_EXTENSIONCOLORMAP_H
