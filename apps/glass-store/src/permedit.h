#pragma once
// Flatpak permissions editor core (Store > Permissions sheet).
//
// Installed Flatpak apps get real toggles for the sandbox doors
// that matter, applied with `flatpak override --user` (the user's
// own override, never the package): granting writes the positive
// form (--share=network), revoking the negative (--unshare=network),
// exactly like Flatseal. The toggle state shown is the EFFECTIVE
// state parsed from `flatpak info --show-permissions` output, so a
// door the package itself declares reads ON until an override
// closes it. Pure logic (no QObject/QProcess) so
// tests/permedit_test.cpp can exercise it alone.
#include <QList>
#include <QString>
#include <QStringList>

namespace StorePermEdit {

struct Toggle {
    QString key;    // stable id used by QML/backend
    QString label;
    QString detail;
    QString level;  // broad | caution | info (sheet dot colour)
};

inline QList<Toggle> toggles() {
    return {
        {QStringLiteral("network"), QStringLiteral("Network access"),
         QStringLiteral("Can reach the internet and local network."),
         QStringLiteral("caution")},
        {QStringLiteral("home"), QStringLiteral("Your home folder"),
         QStringLiteral("Read/write access to your whole home folder."),
         QStringLiteral("broad")},
        {QStringLiteral("host"), QStringLiteral("Whole host filesystem"),
         QStringLiteral("Every file on this computer, outside the sandbox."),
         QStringLiteral("broad")},
        {QStringLiteral("devices-all"), QStringLiteral("All devices"),
         QStringLiteral("Every device node — most device isolation is gone."),
         QStringLiteral("broad")},
        {QStringLiteral("wayland"), QStringLiteral("Wayland display"),
         QStringLiteral("The normal display socket; without it the app may not open."),
         QStringLiteral("info")},
        {QStringLiteral("x11"), QStringLiteral("X11 display"),
         QStringLiteral("X11 lets apps see other windows' input; Wayland does not."),
         QStringLiteral("caution")},
        {QStringLiteral("pulseaudio"), QStringLiteral("Audio"),
         QStringLiteral("PulseAudio/PipeWire sound in and out."),
         QStringLiteral("info")},
        {QStringLiteral("session-bus"),
         QStringLiteral("Session bus — full access"),
         QStringLiteral("Unrestricted session D-Bus; escapes most of the sandbox."),
         QStringLiteral("broad")},
        {QStringLiteral("system-bus"),
         QStringLiteral("System bus — full access"),
         QStringLiteral("Unrestricted system D-Bus."),
         QStringLiteral("broad")},
        {QStringLiteral("ssh-auth"), QStringLiteral("SSH agent"),
         QStringLiteral("Can ask your SSH agent to sign — treat like key access."),
         QStringLiteral("caution")},
    };
}

inline bool isToggleKey(const QString& key) {
    for (const Toggle& t : toggles())
        if (t.key == key) return true;
    return false;
}

// flatpak override arguments (without the executable) that grant
// or revoke one door for one app. Empty for an unknown key — the
// caller must refuse rather than guess a flag.
inline QStringList overrideArgs(const QString& appId, const QString& key,
                                bool on) {
    QString flag;
    if (key == QStringLiteral("network"))
        flag = on ? QStringLiteral("--share=network")
                  : QStringLiteral("--unshare=network");
    else if (key == QStringLiteral("home")) {
        if (on) flag = QStringLiteral("--filesystem=home");
        else
            // batch1083: "~" is Flatpak's alias for the whole
            // home directory and "~/"/"home/" name the same
            // directory, each its own entry. Revoking only the
            // "home" spelling left an alias grant standing while
            // the sheet read the door closed, so OFF revokes
            // every spelling.
            return {QStringLiteral("override"),
                    QStringLiteral("--user"),
                    QStringLiteral("--nofilesystem=home"),
                    QStringLiteral("--nofilesystem=~"),
                    QStringLiteral("--nofilesystem=~/"),
                    QStringLiteral("--nofilesystem=home/"), appId};
    }
    else if (key == QStringLiteral("host"))
        flag = on ? QStringLiteral("--filesystem=host")
                  : QStringLiteral("--nofilesystem=host");
    else if (key == QStringLiteral("devices-all"))
        flag = on ? QStringLiteral("--device=all")
                  : QStringLiteral("--nodevice=all");
    else if (key == QStringLiteral("wayland")
             || key == QStringLiteral("x11")
             || key == QStringLiteral("pulseaudio")
             || key == QStringLiteral("session-bus")
             || key == QStringLiteral("system-bus")
             || key == QStringLiteral("ssh-auth"))
        flag = (on ? QStringLiteral("--socket=") : QStringLiteral("--nosocket="))
            + key;
    else
        return {};
    return {QStringLiteral("override"), QStringLiteral("--user"), flag, appId};
}

// Effective on/off for one door from `--show-permissions` keyfile
// text. Entries are `;`-separated; a `!` prefix is a removal.
// Later entries win, so an override's `!network` after the
// package's `network` reads OFF. `host` filesystem implies home,
// so home and host are tracked separately and home reads
// home||host: revoking only `home` while `host` stands (or only
// `host` while `home` stands) must not read the home door OFF
// while it is still open. Unknown keys read OFF, never a socket
// entry that happens to share the name.
inline bool effectiveState(const QString& keyfile, const QString& key) {
    if (!isToggleKey(key)) return false;
    QString section;
    bool state = false;
    bool homeState = false, tildeState = false,
         tildeSlashState = false, homeSlashState = false,
         hostState = false;
    for (const QString& rawLine : keyfile.split(QLatin1Char('\n'))) {
        const QString line = rawLine.trimmed();
        if (line.startsWith(QLatin1Char('[')) && line.endsWith(QLatin1Char(']'))) {
            section = line.mid(1, line.size() - 2);
            continue;
        }
        if (section != QStringLiteral("Context")) continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq <= 0) continue;
        const QString name = line.left(eq).trimmed();
        const QStringList entries =
            line.mid(eq + 1).split(QLatin1Char(';'), Qt::SkipEmptyParts);
        for (QString e : entries) {
            e = e.trimmed();
            const bool removed = e.startsWith(QLatin1Char('!'));
            if (removed) e = e.mid(1);
            // filesystem modes (home:ro) still mean the door is open
            QString path = e;
            for (const QString& suffix : {QStringLiteral(":ro"),
                                          QStringLiteral(":rw"),
                                          QStringLiteral(":create")})
                if (path.endsWith(suffix))
                    path = path.left(path.size() - suffix.size());
            if (name == QStringLiteral("filesystems")) {
                if (path == QStringLiteral("home"))
                    homeState = !removed;
                else if (path == QStringLiteral("~"))
                    tildeState = !removed;
                else if (path == QStringLiteral("~/"))
                    tildeSlashState = !removed;
                else if (path == QStringLiteral("home/"))
                    homeSlashState = !removed;
                else if (path == QStringLiteral("host"))
                    hostState = !removed;
            }
            bool hit = false;
            if (key == QStringLiteral("network"))
                hit = name == QStringLiteral("shared")
                    && e == QStringLiteral("network");
            else if (key == QStringLiteral("devices-all"))
                hit = name == QStringLiteral("devices")
                    && e == QStringLiteral("all");
            else if (key != QStringLiteral("home")
                     && key != QStringLiteral("host"))
                // socket toggles share their key name
                hit = name == QStringLiteral("sockets") && e == key;
            if (hit) state = !removed;
        }
    }
    if (key == QStringLiteral("home"))
        return homeState || tildeState || tildeSlashState
            || homeSlashState || hostState;
    if (key == QStringLiteral("host")) return hostState;
    return state;
}

} // namespace StorePermEdit
