#pragma once
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QString>
#include <QStringList>
#include <QUrl>
#include <sys/stat.h>

// File-dialog plumbing (Open / Save As via QtQuick.Dialogs, which
// uses the platform file dialog — the xdg-desktop-portal chooser
// where the session provides one). Pure header so the harness can
// test it without a dialog, like goto.h / history.h.
//
// The dialog speaks file:// URLs; tabs speak paths (possibly
// "~/Documents/untitled.txt"). Everything crossing that boundary
// goes through here so percent-encoding, "~", symlinks and
// non-local URLs are handled once, not by QML string math.
namespace textdialog {

// "~/x" -> "<home>/x"; "~" alone -> home. Anything else untouched
// (a literal "~user" is a relative folder name, not expanded).
inline QString expandHome(const QString& path, const QString& home) {
    if (path == QStringLiteral("~")) return home;
    if (path.startsWith(QStringLiteral("~/")))
        return home + path.mid(1);
    return path;
}

// Absolute, cleaned form for comparison/seeding. Relative paths
// resolve against the working directory, as loadFile/saveFile see
// them. Empty stays empty.
inline QString absoluteClean(const QString& path, const QString& home) {
    const QString full = expandHome(path.trimmed(), home);
    if (full.isEmpty()) return QString();
    return QDir::cleanPath(QFileInfo(full).absoluteFilePath());
}

// file:// URL from the dialog -> local path, or empty when the
// URL is not a local file (https:, file://other-host/, empty).
// Percent-encoding is decoded; a fragment/query never becomes
// part of the filename.
inline QString localPathFromUrl(const QString& url) {
    const QUrl u(url.trimmed());
    if (!u.isValid() || u.scheme() != QStringLiteral("file"))
        return QString();
    if (!u.host().isEmpty()
        && u.host() != QStringLiteral("localhost"))
        return QString();
    // toLocalFile() keeps a localhost host as a UNC-style
    // "//localhost/..." path; the path alone is the local file.
    return u.host() == QStringLiteral("localhost") ? u.path()
                                                   : u.toLocalFile();
}

// Local path (maybe "~/...") -> file:// URL for seeding the
// dialog. Empty path -> empty URL (dialog opens unseeded).
inline QString urlFromLocalPath(const QString& path,
                                const QString& home) {
    const QString full = absoluteClean(path, home);
    if (full.isEmpty()) return QString();
    return QUrl::fromLocalFile(full).toString(QUrl::FullyEncoded);
}

struct Seed {
    QString folderUrl; // dialog currentFolder
    QString fileUrl;   // dialog currentFile (Save As name seed)
    QString name;      // bare file name, for titles/status
};

// Where Open / Save As should start for a tab: its own folder and
// name when it has a path, else the fallback folder (Documents).
// A path whose folder does not exist yet (fresh untitled) still
// seeds that folder — the dialog falls back on its own, and Save
// As keeps the suggested name instead of inventing one.
inline Seed seedFor(const QString& path, const QString& home,
                    const QString& fallbackFolder) {
    Seed s;
    const QString full = absoluteClean(path, home);
    if (full.isEmpty()) {
        s.folderUrl = urlFromLocalPath(fallbackFolder, home);
        return s;
    }
    const QFileInfo fi(full);
    s.name = fi.fileName();
    s.fileUrl = QUrl::fromLocalFile(full).toString(QUrl::FullyEncoded);
    s.folderUrl = QUrl::fromLocalFile(fi.absolutePath()).toString(QUrl::FullyEncoded);
    return s;
}

// The path a save would really land on, for comparison only:
// final-component symlinks are followed even when their target
// does not exist yet (a dangling link still aliases the file
// Save As would create through it), and the parent folder is
// canonicalised so a symlinked folder aliases the uncreated
// files inside it. Bounded and loop-safe: a symlink cycle
// stops at the first repeat instead of spinning.
inline QString resolvedForCompare(QString path) {
    QStringList seen;
    for (int hop = 0; hop < 40; ++hop) {
        if (seen.contains(path)) break;
        seen << path;
        const QFileInfo fi(path);
        if (fi.isSymLink()) {
            QString target = fi.symLinkTarget();
            if (QFileInfo(target).isRelative())
                target = fi.absolutePath() + QLatin1Char('/')
                    + target;
            path = QDir::cleanPath(target);
            continue;
        }
        const QString parent =
            QFileInfo(fi.absolutePath()).canonicalFilePath();
        if (parent.isEmpty()) break;
        const QString name = fi.fileName();
        const QString joined = name.isEmpty()
            ? parent
            : QDir::cleanPath(parent + QLatin1Char('/') + name);
        if (joined == path) break;
        path = joined;
    }
    return path;
}

// Same file? "~", "."/"..", symlinks (final, dangling, or a
// symlinked parent folder) and hard links must not let one
// file open in two tabs, or let Save As silently overwrite a
// file another tab is editing. Existing files also compare by
// device+inode, so hard links and bind-mounted aliases count;
// not-yet-existing ones compare by resolvedForCompare().
inline bool samePath(const QString& a, const QString& b,
                     const QString& home) {
    const QString fa = absoluteClean(a, home);
    const QString fb = absoluteClean(b, home);
    if (fa.isEmpty() || fb.isEmpty()) return false;
    if (fa == fb) return true;
    if (resolvedForCompare(fa) == resolvedForCompare(fb))
        return true;
    struct stat sa, sb;
    return ::stat(QFile::encodeName(fa).constData(), &sa) == 0
        && ::stat(QFile::encodeName(fb).constData(), &sb) == 0
        && sa.st_dev == sb.st_dev && sa.st_ino == sb.st_ino;
}

// Dialog name filters, widest last: the editor refuses binary
// content on open, so "All files" is safe to offer — picking a
// binary reports the refusal instead of damaging it.
inline QStringList nameFilters() {
    return {QStringLiteral(
                "Text files (*.txt *.md *.markdown *.log *.csv)"),
            QStringLiteral("Markdown (*.md *.markdown)"),
            QStringLiteral(
                "Code (*.qml *.js *.ts *.py *.sh *.cpp *.cc *.c "
                "*.h *.hpp *.rs *.go *.java *.kt *.swift *.css "
                "*.html *.xml *.json *.toml *.yaml *.yml *.ini)"),
            QStringLiteral("All files (*)")};
}

} // namespace textdialog
