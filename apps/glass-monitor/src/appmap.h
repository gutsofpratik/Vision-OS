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
namespace monitorapp {

struct AppInfo {
    QString appName;   // desktop Name=, empty when unmatched
    QString iconName;  // desktop Icon= (theme name or path)
    QString iconPath;  // resolved icon file, empty when not found
    bool isApp = false;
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
    // Test seam: explicit dirs instead of XDG lookup.
    AppMap(const QStringList& applicationDirs,
           const QStringList& iconDirs);
    AppInfo lookup(const QString& exeBase) const;
    int size() const { return m_byExec.size(); }
private:
    void scan(const QStringList& applicationDirs);
    QString resolveIcon(const QString& iconName) const;
    QHash<QString, AppInfo> m_byExec;
    QStringList m_iconDirs;
    mutable QHash<QString, QString> m_iconCache;
};

} // namespace monitorapp
