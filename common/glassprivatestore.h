#pragma once
#include <QFile>
#include <cerrno>
#include <sys/stat.h>

namespace GlassPrivateStore {
// For fixed, private application state only. QSaveFile can follow a
// symlink or refuse to replace a FIFO on newer Qt. Never open either.
// Preserve regular files for atomic commit and reject other special
// entries (including directories, devices and sockets).
inline bool prepareSave(const QString& path) {
    struct stat st {};
    if (::lstat(QFile::encodeName(path).constData(), &st) != 0)
        return errno == ENOENT;
    if (S_ISREG(st.st_mode)) return true;
    if (!S_ISLNK(st.st_mode) && !S_ISFIFO(st.st_mode)) return false;
    return QFile::remove(path);
}
}
