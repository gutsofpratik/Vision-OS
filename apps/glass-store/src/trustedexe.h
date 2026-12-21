#pragma once
// Trusted executable resolution for the Store (security batch 6).
//
// pkexec and every tool it runs as root (pacman, sh) must never be
// PATH-resolved from the inherited environment: a user-writable
// directory early in PATH (~/.local/bin in many session setups)
// could shadow pkexec itself (a fake administrator prompt harvesting
// the password) or pacman (real pkexec then runs the shadow as root
// after a prompt the user reads as a package install, and a shadow
// at a non-/usr/bin path also bypasses Settings' Ask-to-buy polkit
// rule, which matches program == "/usr/bin/pacman" only). Flatpak is
// resolved the same way: it installs/removes software, so a shadow
// must not stand in for it either. The AUR helper (yay/paru) too:
// a real helper invokes sudo for installs, so a ~/.local/bin shadow
// could present a fake sudo password prompt (security batch 9).
// Compat lane tools (wine/waydroid/darling, batch 11) likewise: a
// waydroid shadow stands in for the client of a privileged
// container service and can fake install results or a sudo
// prompt; wine/darling shadows receive the routed foreign binary.
//
// Port of Settings' trustedExe()+sanitizedPkexecEnv()
// (settingsbackend.cpp), deliberately WITHOUT Settings' temp-dir
// harness fallback: absolute trusted system paths only, and a
// missing trusted executable means "refuse", never a PATH fallback.
// /usr/local/* is excluded too (user-writable in some setups); on
// Arch every tool resolved here ships in /usr/bin.
#include <QFileInfo>
#include <QProcessEnvironment>
#include <QString>
#include <QStringList>

namespace StoreTrusted {

inline QString trustedPath() {
    return QStringLiteral("/usr/sbin:/usr/bin:/sbin:/bin");
}

inline bool inTrustedDir(const QString& path) {
    const QString dir = QFileInfo(path).absolutePath();
    for (const QString& d : trustedPath().split(QLatin1Char(':')))
        if (dir == d) return true;
    return false;
}

// Absolute path of `name` in a trusted system directory, or empty.
// A bare name is only ever looked up in the trusted dirs (PATH is
// never consulted); an absolute path is accepted only if it already
// is an executable in a trusted dir.
inline QString trustedExe(const QString& name) {
    if (name.isEmpty()) return QString();
    if (name.contains(QLatin1Char('/'))) {
        const QFileInfo fi(name);
        return fi.isAbsolute() && fi.isExecutable() && inTrustedDir(name)
            ? name : QString();
    }
    for (const QString& d : trustedPath().split(QLatin1Char(':'))) {
        const QString cand = d + QLatin1Char('/') + name;
        if (QFileInfo(cand).isExecutable()) return cand;
    }
    return QString();
}

// True only for an absolute, executable path in a trusted dir —
// the gate run() applies to pkexec and to the tool handed to it.
inline bool isTrustedExePath(const QString& path) {
    return !path.isEmpty() && trustedExe(path) == path;
}

// Environment for pkexec: fixed trusted PATH and only what the
// polkit authentication agent needs to reach the session/display.
// Everything else (LD_PRELOAD/LD_LIBRARY_PATH, PYTHONPATH and other
// interpreter hooks, session steering beyond the bus address) is
// dropped, so the root tool inherits nothing user-controlled.
inline QProcessEnvironment sanitizedPkexecEnv() {
    QProcessEnvironment env;
    env.insert(QStringLiteral("PATH"), trustedPath());
    for (const char* key : {"DISPLAY", "WAYLAND_DISPLAY",
                            "XAUTHORITY", "XDG_RUNTIME_DIR",
                            "DBUS_SESSION_BUS_ADDRESS", "LANG",
                            "LC_ALL"}) {
        const QString v = qEnvironmentVariable(key);
        if (!v.isEmpty()) env.insert(QLatin1String(key), v);
    }
    return env;
}

// Loader/interpreter/tool hook keys that must never reach a
// Store-launched process from the session env or from caller env
// additions: LD_*/DYLD_* (dynamic loader), BASH_ENV/ENV (makepkg
// is bash, reached via a real AUR helper), PERL5OPT/RUBYOPT and
// friends, GIT_SSH_COMMAND/GIT_CONFIG_* (yay fetches PKGBUILDs
// via git), SUDO_ASKPASS/SSH_ASKPASS (fake password prompts),
// and QT_PLUGIN_PATH/QML_IMPORT_PATH/QML2_IMPORT_PATH/
// QT_QPA_PLATFORM_PLUGIN_PATH/GLIBC_TUNABLES (batch74:
// user-writable Qt plugin/QML paths shadow packaged
// plugins/imports inside Store-launched apps/tools).
inline bool isHookEnvKey(const QString& key) {
    if (key.startsWith(QLatin1String("LD_"))
        || key.startsWith(QLatin1String("DYLD_"))
        || key.startsWith(QLatin1String("GIT_CONFIG_")))
        return true;
    for (const char* hook : {"BASH_ENV", "ENV", "PYTHONPATH",
                             "PYTHONSTARTUP", "PERL5LIB",
                             "PERL5OPT", "RUBYLIB", "RUBYOPT",
                             "NODE_OPTIONS", "GIT_SSH",
                             "GIT_SSH_COMMAND", "SUDO_ASKPASS",
                             "SSH_ASKPASS", "GLIBC_TUNABLES",
                             "QT_PLUGIN_PATH", "QML_IMPORT_PATH",
                             "QML2_IMPORT_PATH",
                             "QT_QPA_PLATFORM_PLUGIN_PATH"})
        if (key == QLatin1String(hook)) return true;
    return false;
}

inline void stripHookEnv(QProcessEnvironment& env) {
    for (const QString& key : env.keys())
        if (isHookEnvKey(key)) env.remove(key);
}

// Environment for non-privileged trusted tools (flatpak, pacman
// queries, AUR helper, nmcli/systemctl probes, permission procs,
// compat lane tools, routed AppImage/ELF binaries): the session
// environment with trusted dirs first in PATH (so sub-tools like
// fakeroot/sudo cannot be shadowed from ~/.local/bin; later
// entries stay for user tools) and loader/interpreter hooks
// stripped. One helper for every Store process so the hygiene
// cannot drift per call site.
inline QProcessEnvironment sanitizedToolEnv() {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString path = env.value(QStringLiteral("PATH"));
    env.insert(QStringLiteral("PATH"),
               trustedPath()
                   + (path.isEmpty() ? QString()
                                     : QLatin1Char(':') + path));
    stripHookEnv(env);
    return env;
}

// Apply caller env additions ("KEY=value") to an already
// sanitized environment, refusing hook keys and PATH so a caller
// can never silently re-add LD_PRELOAD or shadow-first PATH for
// a trusted tool (security batch 11). Legitimate additions like
// WINEPREFIX pass through unchanged.
inline void applyCallerEnv(QProcessEnvironment& env,
                           const QStringList& additions) {
    for (const QString& kv : additions) {
        const int eq = kv.indexOf(QLatin1Char('='));
        if (eq <= 0) continue;
        const QString key = kv.left(eq);
        if (key == QStringLiteral("PATH") || isHookEnvKey(key))
            continue;
        env.insert(key, kv.mid(eq + 1));
    }
}

} // namespace StoreTrusted
