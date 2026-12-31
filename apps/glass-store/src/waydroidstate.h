#pragma once

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStringList>
#include <sys/stat.h>

namespace WaydroidState {
// Match Waydroid's config/rootfs initialization markers. A preloaded
// system image alone is insufficient. Check both mounts together, with
// no process startup on the Store UI thread.
inline bool imagePresent(const QString &path) {
    struct stat st {};
    return ::stat(QFile::encodeName(path).constData(), &st) == 0
        && ((S_ISREG(st.st_mode) && st.st_size > 0) || S_ISBLK(st.st_mode));
}

inline bool initialized(const QString &work = QStringLiteral("/var/lib/waydroid")) {
    const QDir dir(work);
    QFile config(dir.filePath(QStringLiteral("waydroid.cfg")));
    if (!QFileInfo(config).isFile()
        || !QFileInfo(dir.filePath(QStringLiteral("rootfs"))).isDir())
        return false;
    QStringList paths{dir.filePath(QStringLiteral("images")),
                      QStringLiteral("/etc/waydroid-extra/images"),
                      QStringLiteral("/usr/share/waydroid-extra/images")};
    if (config.open(QIODevice::ReadOnly)) {
        bool inSection = false;
        for (auto line : config.read(16384).split('\n')) {
            line = line.trimmed();
            if (line.startsWith('[')) inSection = line == "[waydroid]";
            const auto eq = line.indexOf('=');
            if (inSection && eq > 0 && line.left(eq).trimmed() == "images_path") {
                const auto path = QFile::decodeName(line.mid(eq + 1).trimmed());
                if (!QDir::isAbsolutePath(path)) return false;
                paths = QStringList{path};
                break;
            }
        }
    }
    for (const auto &path : paths) {
        const QDir images(path);
        if (imagePresent(images.filePath(QStringLiteral("system.img")))
            && imagePresent(images.filePath(QStringLiteral("vendor.img"))))
            return true;
    }
    return false;
}
} // namespace WaydroidState
