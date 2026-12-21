#pragma once
#include <QCoreApplication>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QString>
#include <QStringList>

// Trusted-tool resolution for the shell (security batch40).
// Settings already refuses to PATH-resolve secret-bearing /
// privileged / system-mutating tools (nmcli, systemctl, busctl,
// ...): a user-writable directory early in PATH (~/.local/bin in
// many session setups) could shadow them and fake a privileged
// result -- a fake systemctl reporting "restarting", a fake
// passwd reporting a passwordless account, a fake nmcli
// answering the panel probes. The shell spawned the same tools
// bare. They now resolve only in trusted system directories and
// run with a fixed trusted PATH (their own child lookups, e.g.
// systemd-inhibit -> sleep, cannot be shadowed either) with
// loader hooks stripped. Absent from trusted dirs = honest
// refusal, never a PATH fallback. The one exception mirrors
// Settings: a temp-dir fake is accepted ONLY when the test
// harness explicitly opts in with GLASS_SHELL_TEST_HARNESS=1
// (harnesses cannot write /usr/bin); mere absence of a trusted
// binary never enables it, and a home-directory shadow is never
// accepted either way. User-app launches (paplay/pw-play/
// aplay sound playback) stay PATH-resolved on purpose.
// Dictation tools joined the trusted set in security batch57:
// pw-record captures the mic, whisper-cli receives the speech
// and wtype injects keystrokes, so a shadow of any of them is
// a microphone/keystroke hijack, not a user-app launch.
// Accessibility/media tools joined in security batch58: orca
// reads the whole screen (and its path is baked into the
// autostart Exec), spd-say/espeak receive typed, selected and
// notification text, and xdg-open fires automatically on
// removable-media mount with no click -- a shadow of any of
// them captures screen/text or runs unprompted at mount.
// First-party glass-files joined in security batch59: the shell
// hardcodes it for desktop menu verbs and Trash/Downloads/
// Show-in-Files, so a shadow runs as Files itself and receives
// the location -- impersonation, not a user-app launch. (Photos
// speech was already trusted-only since batch46.)
// Every first-party glass-* app joined in security batch60:
// voice control "open <app>" hardcodes glass-settings/files/
// terminal/calendar/music/photos/notes/reminders/contacts/
// mail/messages/store/weather/clock/calculator/passwords, and
// launcher .desktop Exec=glass-* lines (38 names, incl. the
// QML launchExec hardcodes) reach AppsModel::launchProgram --
// a ~/.local/bin shadow of any of them ran as that app itself
// (Settings/Passwords/Store/Terminal impersonation) with the
// full inherited env. Genuine user-app launches (any other
// .desktop Exec, paplay/pw-play/aplay) stay PATH-resolved.
// konsole joined in security batch61: AppsModel::launchExec
// (terminal=true) hardcodes it as the shell's chosen system
// terminal (a declared glass-shell dependency) with the user's
// app as its -e argument, so a ~/.local/bin/konsole shadow
// intercepted every Terminal=true launch, saw the full command
// line and ran with the full inherited env. The wrapped user
// app stays a documented PATH launch inside the real terminal;
// absent konsole = honest refusal, never the shadow.
// Security batch63: first-party .desktop Exec lines are now
// absolute (/usr/bin/glass-*) so consumers outside the shell
// (xdg-terminal-exec reading xdg-terminals.list, xdg-open/gio
// default handlers from mimeapps.list, the systemd autostart
// generator) cannot PATH-resolve them to a ~/.local/bin
// shadow either. isTrustedTool therefore also accepts the
// absolute form when its directory is a trusted dir, so the
// shell keeps scrubbing the env for its own launches instead
// of falling through to a plain startDetached.
namespace GlassTrusted {

inline const QString& trustedPath() {
    static const QString path = QStringLiteral(
        "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"
        "/sbin:/bin");
    return path;
}

inline bool isTrustedTool(const QString& program) {
    static const QStringList tools = {
        QStringLiteral("nmcli"), QStringLiteral("bluetoothctl"),
        QStringLiteral("wpctl"), QStringLiteral("pactl"),
        QStringLiteral("brightnessctl"),
        QStringLiteral("kscreen-doctor"),
        QStringLiteral("busctl"), QStringLiteral("systemctl"),
        QStringLiteral("loginctl"), QStringLiteral("passwd"),
        QStringLiteral("systemd-inhibit"),
        QStringLiteral("pw-dump"), QStringLiteral("pkill"),
        QStringLiteral("kdeconnect-cli"),
        QStringLiteral("pw-record"),
        QStringLiteral("whisper-cli"),
        QStringLiteral("wtype"),
        QStringLiteral("orca"),
        QStringLiteral("spd-say"),
        QStringLiteral("espeak-ng"),
        QStringLiteral("espeak"),
        QStringLiteral("xdg-open"),
        QStringLiteral("konsole"),
        QStringLiteral("glass-about"), QStringLiteral("glass-archive"), QStringLiteral("glass-books"),
        QStringLiteral("glass-browser"), QStringLiteral("glass-calculator"), QStringLiteral("glass-calendar"),
        QStringLiteral("glass-camera"), QStringLiteral("glass-clock"), QStringLiteral("glass-code"),
        QStringLiteral("glass-contacts"), QStringLiteral("glass-dictionary"), QStringLiteral("glass-disks"),
        QStringLiteral("glass-files"), QStringLiteral("glass-fonts"), QStringLiteral("glass-help"),
        QStringLiteral("glass-mail"), QStringLiteral("glass-maps"), QStringLiteral("glass-messages"),
        QStringLiteral("glass-monitor"), QStringLiteral("glass-music"), QStringLiteral("glass-notes"),
        QStringLiteral("glass-passwords"), QStringLiteral("glass-photos"), QStringLiteral("glass-podcasts"),
        QStringLiteral("glass-presentation"), QStringLiteral("glass-recorder"), QStringLiteral("glass-reminders"),
        QStringLiteral("glass-screenshot"), QStringLiteral("glass-settings"), QStringLiteral("glass-shell"),
        QStringLiteral("glass-spreadsheet"), QStringLiteral("glass-stickies"), QStringLiteral("glass-store"),
        QStringLiteral("glass-terminal"), QStringLiteral("glass-text"), QStringLiteral("glass-translate"),
        QStringLiteral("glass-weather"), QStringLiteral("glass-writer")};
    if (tools.contains(program)) return true;
    // Absolute form (batch63 .desktop Exec): trusted only when
    // the directory itself is a trusted dir -- /tmp/... or
    // ~/.local/bin/glass-settings stays a plain user launch.
    const QFileInfo fi(program);
    return fi.isAbsolute()
        && trustedPath().split(QLatin1Char(':'))
               .contains(fi.absolutePath())
        && tools.contains(fi.fileName());
}

inline bool exeIsHarnessFake(const QString& exe) {
    return exe.startsWith(QStringLiteral("/tmp/"))
        || exe.startsWith(QStringLiteral("/var/tmp/"))
        || exe.startsWith(QStringLiteral("/dev/shm/"));
}

// Absolute trusted path for `name`, or empty = refuse to run.
inline QString trustedExe(const QString& name) {
    if (name.contains(QLatin1Char('/'))) {
        const QFileInfo fi(name);
        if (!fi.isAbsolute() || !fi.isExecutable()) return QString();
        const QString dir = fi.absolutePath();
        for (const QString& d :
             trustedPath().split(QLatin1Char(':')))
            if (dir == d) return name;
        return QString();
    }
    if (qEnvironmentVariable("GLASS_SHELL_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found =
            QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            const QString canon =
                QFileInfo(found).canonicalFilePath();
            if (exeIsHarnessFake(canon)) return canon;
        }
    }
    for (const QString& d : trustedPath().split(QLatin1Char(':'))) {
        const QString cand = d + QLatin1Char('/') + name;
        if (QFileInfo(cand).isExecutable()) return cand;
    }
    return QString();
}

inline QProcessEnvironment trustedToolEnv(const QString& exe) {
    QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys())
        if (key.startsWith(QStringLiteral("LD_"))
            || key.startsWith(QStringLiteral("DYLD_")))
            env.remove(key);
    // Security batch73: Qt plugin/QML import paths and
    // GLIBC_TUNABLES join the scrub list (batch70/71/72
    // list). The session scripts unset them at login, but
    // a value reaching the shell env afterwards (user
    // manager environment.d import, dbus activation) must
    // not ride into trusted launches -- a user-writable
    // QT_PLUGIN_PATH/QML2_IMPORT_PATH shadows packaged Qt
    // plugins/QML imports inside Settings/Passwords/Store.
    for (const char* key : {"BASH_ENV", "ENV", "SHELLOPTS",
                            "BASHOPTS", "IFS", "CDPATH",
                            "GLIBC_TUNABLES",
                            "QT_PLUGIN_PATH",
                            "QML_IMPORT_PATH",
                            "QML2_IMPORT_PATH",
                            "QT_QPA_PLATFORM_PLUGIN_PATH"})
        env.remove(QLatin1String(key));
    env.insert(QStringLiteral("PATH"),
               exeIsHarnessFake(exe)
                   ? trustedPath() + QLatin1Char(':')
                         + qEnvironmentVariable("PATH")
                   : trustedPath());
    return env;
}

// Resolve `program` for spawning: trusted tools become their
// trusted absolute path (empty = refuse), anything else passes
// through unchanged (user-app launches, harness fixture paths
// already absolute). Sets the sanitized env on `proc` for
// trusted tools.
inline QString resolveForSpawn(QProcess& proc,
                               const QString& program) {
    if (!isTrustedTool(program)) return program;
    const QString exe = trustedExe(program);
    if (!exe.isEmpty())
        proc.setProcessEnvironment(trustedToolEnv(exe));
    return exe;
}

// Detached launch of a trusted tool by name: re-resolves in
// trusted dirs only (empty = honest refusal, never a PATH
// fallback) and runs with the scrubbed trusted env. For
// fire-and-forget spawns (screen reader, speech, xdg-open)
// that used QProcess::startDetached on a PATH-resolved path
// with the full inherited env.
inline bool startDetachedTrusted(const QString& name,
                                 const QStringList& args) {
    const QString exe = trustedExe(name);
    if (exe.isEmpty()) return false;
    QProcess proc;
    proc.setProgram(exe);
    proc.setArguments(args);
    proc.setProcessEnvironment(trustedToolEnv(exe));
    qint64 pid = 0;
    return proc.startDetached(&pid);
}

// Trusted resolution for the one-shot KWin window-action
// scripts (security batch69). FocusedApp loads these .js files
// into the COMPOSITOR via org.kde.kwin.Scripting, so whoever
// controls the file runs code inside KWin (window close/move/
// fullscreen, shortcut registration) on a Window-menu click.
// They used to resolve env-first (GLASS_KWIN_ACTION_DIR from
// the user-writable session env / environment.d), then
// QStandardPaths::locate(GenericDataLocation) -- which searches
// ~/.local/share BEFORE /usr/share, so a planted
// ~/.local/share/glassos/kwin/glass-window-action/close.js
// shadowed the packaged script -- then dev-tree paths and the
// shell's cwd. Now: whitelisted file names only, packaged
// copies under trusted system data dirs only, canonical path
// must stay inside that dir (no symlink escape), absent =
// empty = honest refusal. The env/dev overrides survive ONLY
// under the explicit GLASS_SHELL_TEST_HARNESS=1 opt-in, same
// rule as trustedExe's harness fakes.
inline QString trustedKwinActionScript(const QString& file) {
    static const QStringList files = {
        QStringLiteral("minimise.js"), QStringLiteral("zoom.js"),
        QStringLiteral("fullscreen.js"),
        QStringLiteral("close.js")};
    if (!files.contains(file)) return QString();
    const QString rel =
        QStringLiteral("glassos/kwin/glass-window-action/") + file;
    if (qEnvironmentVariable("GLASS_SHELL_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString envDir = qEnvironmentVariable(
            "GLASS_KWIN_ACTION_DIR");
        const QStringList dev = {
            envDir.isEmpty() ? QString()
                             : envDir + QLatin1Char('/') + file,
            QCoreApplication::applicationDirPath()
                + QStringLiteral(
                      "/../../shell/data/kwin/"
                      "glass-window-action/")
                + file};
        for (const QString& c : dev)
            if (!c.isEmpty() && QFileInfo::exists(c))
                return QFileInfo(c).canonicalFilePath();
    }
    for (const QString& d : {QStringLiteral("/usr/local/share"),
                             QStringLiteral("/usr/share")}) {
        const QString cand = d + QLatin1Char('/') + rel;
        if (!QFileInfo::exists(cand)) continue;
        const QString canon = QFileInfo(cand).canonicalFilePath();
        if (canon.startsWith(d + QLatin1Char('/'))) return canon;
        return QString(); // symlink escape: refuse, never follow
    }
    return QString();
}

} // namespace GlassTrusted
