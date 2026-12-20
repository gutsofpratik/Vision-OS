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

// Environment for non-privileged trusted tools (flatpak, pacman
// queries, AUR helper, nmcli/systemctl probes, permission procs):
// the session environment with trusted dirs first in PATH (so
// sub-tools like fakeroot/sudo cannot be shadowed from
// ~/.local/bin; later entries stay for user tools) and
// loader/interpreter hooks stripped. One helper for every Store
// process so the hygiene cannot drift per call site.
inline QProcessEnvironment sanitizedToolEnv() {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString path = env.value(QStringLiteral("PATH"));
    env.insert(QStringLiteral("PATH"),
               trustedPath()
                   + (path.isEmpty() ? QString()
                                     : QLatin1Char(':') + path));
    for (const char* hook : {"LD_PRELOAD", "LD_LIBRARY_PATH",
                             "LD_AUDIT", "PYTHONPATH", "PERL5LIB",
                             "RUBYLIB", "NODE_OPTIONS"})
        env.remove(QLatin1String(hook));
    return env;
}

} // namespace StoreTrusted
