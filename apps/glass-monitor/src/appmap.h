#pragma once
#include <QHash>
#include <QString>
#include <QStringList>
// Process -> application mapping for Activity Monitor rows.
// macOS rows carry the owning app's name and icon, not the raw
// helper-process comm (cc1plus, chrome, glass-music...). Linux
// equivalent: match the process executable (from /proc/<pid>/exe,
// falling back to cmdline argv[0]) against installed .desktop
// entries (Exec=/TryExec= basename -> Name=/Icon=). No match is
// honest: the executable basename is shown, never an invented app.
//
// Identity is not basename-deep for system apps: an entry scanned
// from a system applications dir only lends its name/icon to a
// process whose executable actually lives in a trusted install
// path (/usr, /opt — same rule as the shell's trustedInstallPath)
// or is exactly the absolute Exec= program that entry launches.
// A same-basename copy in a home dir (~/glass-music) therefore
// shows as itself, never as Music. User-dir entries are the
// user's own apps and map without the trusted-path requirement.
namespace monitorapp {

struct AppInfo {
    QString appName;   // desktop Name=, empty when unmatched
    QString iconName;  // desktop Icon= (theme name or path)
    QString iconPath;  // resolved icon file, empty when not found
    // Absolute Exec=/TryExec= program path when the entry names
    // one; empty for a bare PATH lookup or a wrapper-synthesised
    // name (flatpak/snap run). Exact-match identity evidence.
    QString execPath;
    bool isApp = false;
    // Entry came from a system applications dir (not the user's):
    // lookup() then requires a trusted executable path.
    bool systemEntry = false;
};

// Parse one .desktop file's [Desktop Entry] group. Returns false
// for non-Application / NoDisplay / Hidden entries and entries
// without Name+Exec. execBase receives the Exec program basename
// (field codes and arguments stripped, env/wrapper prefixes
// skipped). Pure: unit-tested without touching the filesystem
// beyond the given bytes.
bool parseDesktopEntry(const QByteArray& bytes, QString* execBase,
                       AppInfo* info);

// Executable basename for a process: exe symlink target (with the
// kernel's " (deleted)" suffix stripped), else cmdline argv[0],
// else comm. Interpreter processes (python3 script.py) resolve to
// the script basename so the row names the program, not python.
QString exeBaseName(const QString& exeTarget,
                    const QStringList& cmdline,
                    const QString& comm);

// Path that may vouch for the identity exeBaseName() derived, or
// empty when nothing trustworthy vouches. Only the kernel's exe
// target counts for a plain binary — cmdline argv[0] is
// process-controlled text, so a basename that fell back to it
// (or to comm) gets no path and cannot claim a system identity.
// An interpreter's script basename is vouched by the script path
// itself when absolute (cleaned and canonicalised, so neither
// /usr/../home/... nor a symlink under /usr pointing into home
// can borrow trust), never by the interpreter's own trusted path:
// `python3 ~/glass-music` is not Music just because python3
// lives in /usr/bin. A relative script path vouches for nothing.
QString exeIdentityPath(const QString& exeTarget,
                        const QStringList& cmdline);

// Trusted install path for system-app identity: /usr/... or
// /opt/... (path-boundary aware; "/usr-evil/x" is not trusted).
// The path is cleaned and canonicalised first, so neither ".."
// nor a symlink under /usr pointing into home can smuggle trust.
// Exact Exec= matching likewise compares canonical forms and
// refuses a target inside the user's home dir.
bool isTrustedInstallPath(const QString& exePath);

// Scan application dirs (XDG data dirs + ~/.local/share) once and
// build exec-basename -> AppInfo. First entry wins per basename,
// and system dirs are scanned before the user dir on purpose: a
// user .desktop must not spoof a system app's name/icon, while
// user entries still map exec basenames no system entry claims.
// Icon files are
// resolved lazily per icon name against the icon theme dirs and
// cached; unresolved icons stay empty (QML falls back to a
// symbolic glyph, never a wrong app icon).
class AppMap {
public:
    AppMap();
    // Test seam: explicit dirs instead of XDG lookup. The first
    // `systemDirCount` application dirs are system dirs (their
    // entries require a trusted executable path at lookup); the
    // rest are user dirs. Defaults to none, i.e. all user.
    AppMap(const QStringList& applicationDirs,
           const QStringList& iconDirs, int systemDirCount = 0);
    // Identity for an executable basename running as exePath
    // (from exeIdentityPath()). A system entry is returned only
    // when exePath is in a trusted install path or exactly the
    // entry's absolute Exec= program; otherwise the result is an
    // unmatched AppInfo and the caller shows the basename itself.
    AppInfo lookup(const QString& exeBase,
                   const QString& exePath) const;
    // No executable path known: system entries never match
    // (fail closed), user entries still do.
    AppInfo lookup(const QString& exeBase) const;
    int size() const { return m_byExec.size(); }
private:
    void scan(const QStringList& applicationDirs, int systemDirCount);
    QString resolveIcon(const QString& iconName) const;
    QHash<QString, AppInfo> m_byExec;
    QStringList m_iconDirs;
    mutable QHash<QString, QString> m_iconCache;
};

} // namespace monitorapp
