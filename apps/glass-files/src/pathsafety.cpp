#include "pathsafety.h"
#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>

namespace PathSafety {
namespace {

// Lexically cleaned absolute path, no trailing slash (except
// "/" itself). Relative paths anchor at the current folder,
// the same way QFileInfo::absoluteFilePath judges them.
QString cleanAbs(const QString& path) {
    if (path.isEmpty()) return {};
    QString p = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    while (p.size() > 1 && p.endsWith(QLatin1Char('/')))
        p.chop(1);
    return p;
}

bool isUnder(const QString& path, const QString& root) {
    return path == root
        || path.startsWith(root + QLatin1Char('/'));
}

// Mounted-volume prefixes: the volume root itself is
// protected, its contents are the user's. Returns the
// volume-root depth (component count) when `path` sits
// under a volume prefix, else -1.
int volumeRootDepth(const QString& path) {
    // /run/media/<user>/<vol> and /media/<user>/<vol>
    if (path.startsWith(QStringLiteral("/run/media/"))
        || path.startsWith(QStringLiteral("/media/")))
        return 4; // run/media/user/vol (media counts the same
                  // with the leading empty component split)
    if (path.startsWith(QStringLiteral("/mnt/")))
        return 2; // mnt/vol
    return -1;
}

bool judgeClean(const QString& p, const Roots& roots) {
    if (p.isEmpty()) return false;
    if (p == QStringLiteral("/")) return true;
    const QStringList parts =
        p.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    // Every top-level folder: /usr, /etc, /home, /opt, ...
    if (parts.size() == 1) return true;

    // Mounted volumes before the system-subtree rule:
    // /run/media/... would otherwise read as system /run.
    const int volDepth = volumeRootDepth(p);
    if (volDepth >= 0) {
        // Component count of the volume root itself. The
        // /media/<user>/<vol> shape has one fewer component
        // than /run/media/<user>/<vol>.
        const int rootParts =
            p.startsWith(QStringLiteral("/media/"))
                ? volDepth - 1
                : volDepth;
        if (parts.size() <= rootParts) return true;
        // On the volume: the user's files. Still fall
        // through to the home/user-root rules below in case
        // home itself lives on a mounted volume.
    } else {
        static const QStringList kSystem = {
            QStringLiteral("/usr"), QStringLiteral("/etc"),
            QStringLiteral("/var"), QStringLiteral("/boot"),
            QStringLiteral("/dev"), QStringLiteral("/proc"),
            QStringLiteral("/sys"), QStringLiteral("/run"),
            QStringLiteral("/bin"), QStringLiteral("/sbin"),
            QStringLiteral("/lib"), QStringLiteral("/lib64"),
            QStringLiteral("/opt"), QStringLiteral("/srv"),
            QStringLiteral("/root")};
        for (const QString& sys : kSystem)
            if (isUnder(p, sys)) return true;
    }

    const QString home = cleanAbs(roots.home);
    if (!home.isEmpty()) {
        // Home itself, and every ancestor of home.
        if (p == home || isUnder(home, p)) return true;
    }
    for (const QString& root : roots.userRoots)
        if (!root.isEmpty() && p == cleanAbs(root))
            return true;
    return false;
}

} // namespace

Roots systemRoots() {
    using SP = QStandardPaths;
    Roots roots;
    roots.home = QDir::homePath();
    const auto add = [&roots](const QString& p) {
        if (!p.isEmpty() && !roots.userRoots.contains(p))
            roots.userRoots.append(p);
    };
    for (SP::StandardLocation loc :
         {SP::DesktopLocation, SP::DocumentsLocation,
          SP::DownloadLocation, SP::PicturesLocation,
          SP::MusicLocation, SP::MoviesLocation,
          SP::GenericDataLocation, SP::ConfigLocation,
          SP::CacheLocation, SP::ApplicationsLocation})
        add(SP::writableLocation(loc));
    const QString home = roots.home;
    add(home + QStringLiteral("/Applications"));
    add(home + QStringLiteral("/.local"));
    add(home + QStringLiteral("/.local/share"));
    add(home + QStringLiteral("/.local/bin"));
    const QString data =
        SP::writableLocation(SP::GenericDataLocation);
    if (!data.isEmpty()) {
        add(data + QStringLiteral("/Trash"));
        add(data + QStringLiteral("/Trash/files"));
        add(data + QStringLiteral("/Trash/info"));
    }
    return roots;
}

bool isProtected(const QString& path, const Roots& roots) {
    if (path.isEmpty()) return false;
    const QString p = cleanAbs(path);
    if (judgeClean(p, roots)) return true;
    // A symlinked parent must not smuggle a system path in
    // under a harmless-looking name. The final component
    // being a link is different: trash/rename/cut act on
    // the link itself, so it is judged by its own path
    // (already done above), never by its target.
    const QFileInfo fi(path);
    if (!fi.isSymLink()) {
        const QString canon = fi.canonicalFilePath();
        if (!canon.isEmpty() && cleanAbs(canon) != p
            && judgeClean(cleanAbs(canon), roots))
            return true;
    }
    return false;
}

bool isProtected(const QString& path) {
    return isProtected(path, systemRoots());
}

QStringList protectedAmong(const QStringList& paths,
                           const Roots& roots) {
    QStringList out;
    for (const QString& p : paths)
        if (isProtected(p, roots)) out.append(p);
    return out;
}

QStringList protectedAmong(const QStringList& paths) {
    return protectedAmong(paths, systemRoots());
}

} // namespace PathSafety
