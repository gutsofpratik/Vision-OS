#include "tagscan.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSet>
#include <algorithm>
#include <sys/xattr.h>
#include <unistd.h>

namespace TagScan {

QStringList parseTags(const QByteArray& stored) {
    QStringList tags;
    for (const QString& t : QString::fromUtf8(stored).split(
             QLatin1Char(','), Qt::SkipEmptyParts)) {
        const QString trimmed = t.trimmed();
        if (!trimmed.isEmpty() && !tags.contains(trimmed))
            tags.append(trimmed);
    }
    return tags;
}

QStringList readTags(const QString& path) {
    const QByteArray p = QFile::encodeName(path);
    const ssize_t size = ::getxattr(p.constData(), kTagXattr, nullptr, 0);
    if (size <= 0) return {};
    QByteArray buf(int(size), Qt::Uninitialized);
    const ssize_t got = ::getxattr(p.constData(), kTagXattr, buf.data(),
                                   size_t(buf.size()));
    if (got <= 0) return {};
    buf.truncate(int(got));
    return parseTags(buf);
}

static QString cleanAbs(const QString& path) {
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}
static bool isWithin(const QString& path, const QString& dir) {
    return path == dir
        || path.startsWith(dir == QStringLiteral("/")
                               ? dir : dir + QLatin1Char('/'));
}
// Freedesktop trash dirs: ~/.local/share/Trash (excluded by the
// caller) and per-volume ".Trash" / ".Trash-<uid>" at a mount root.
static bool isTrashDirName(const QString& name) {
    return name == QStringLiteral(".Trash")
        || name.startsWith(QStringLiteral(".Trash-"));
}

Result scan(const QStringList& roots, const Options& options,
            const std::function<bool()>& cancelled) {
    Result result;

    QSet<QString> excluded;
    for (const QString& e : options.excludeDirs)
        if (!e.isEmpty()) excluded.insert(cleanAbs(e));

    // Normalise roots: resolve symlinks, drop missing ones loudly,
    // and collapse duplicates/nesting to the outermost root so no
    // subtree is walked (or counted) twice.
    QStringList cleanRoots;
    for (const QString& r : roots) {
        if (r.isEmpty()) continue;
        const QString canon = QFileInfo(r).canonicalFilePath();
        if (canon.isEmpty() || !QFileInfo(canon).isDir()) {
            if (!result.missingRoots.contains(r))
                result.missingRoots.append(r);
            continue;
        }
        if (!cleanRoots.contains(canon)) cleanRoots.append(canon);
    }
    std::sort(cleanRoots.begin(), cleanRoots.end(),
              [](const QString& a, const QString& b) {
                  return a.size() < b.size();
              });
    QStringList outerRoots;
    for (const QString& r : cleanRoots) {
        bool nested = false;
        for (const QString& kept : outerRoots)
            if (isWithin(r, kept)) { nested = true; break; }
        if (!nested) outerRoots.append(r);
    }

    QSet<QString> found;
    // Explicit stack (no recursion depth surprises on deep trees);
    // entries are pushed in reverse so the walk is deterministic.
    QStringList stack = outerRoots;
    std::reverse(stack.begin(), stack.end());
    QSet<QString> queuedDirs(stack.constBegin(), stack.constEnd());

    while (!stack.isEmpty()) {
        if (cancelled && cancelled()) {
            result.cancelled = true;
            break;
        }
        if (result.scanned >= options.maxScanned
            || found.size() >= options.maxFound) {
            result.truncated = true;
            break;
        }
        const QString path = stack.takeLast();
        const QFileInfo fi(path);
        ++result.scanned;

        if (excluded.contains(path)) continue;
        if (fi.isSymLink()) continue; // tags belong to the target
        if (!readTags(path).isEmpty()) found.insert(path);
        if (!fi.isDir()) continue;
        if (isTrashDirName(fi.fileName())
            && !outerRoots.contains(path))
            continue; // never resurrect trashed items
        // A folder we cannot list is counted, not treated as empty.
        // Permission bits are checked too: access() alone would
        // call a 000 folder readable when running as root.
        const QByteArray encoded = QFile::encodeName(path);
        const QFile::Permissions perms = fi.permissions();
        const bool anyRead = perms & (QFile::ReadOwner | QFile::ReadGroup
                                      | QFile::ReadOther);
        if (!anyRead || ::access(encoded.constData(), R_OK | X_OK) != 0) {
            ++result.unreadableDirs;
            continue;
        }
        const QFileInfoList entries = QDir(path).entryInfoList(
            QDir::AllEntries | QDir::Hidden | QDir::System
                | QDir::NoDotAndDotDot,
            QDir::Name | QDir::DirsFirst);
        for (auto it = entries.crbegin(); it != entries.crend(); ++it) {
            const QString child = it->absoluteFilePath();
            if (it->isDir() && !it->isSymLink()) {
                if (queuedDirs.contains(child)) continue;
                queuedDirs.insert(child);
            }
            stack.append(child);
        }
    }
    // A cap hit exactly as the stack emptied is not truncation:
    // only claim incompleteness when work was actually left over.
    if (stack.isEmpty()) result.truncated = false;

    result.taggedPaths = QStringList(found.constBegin(), found.constEnd());
    std::sort(result.taggedPaths.begin(), result.taggedPaths.end());
    return result;
}

} // namespace TagScan
