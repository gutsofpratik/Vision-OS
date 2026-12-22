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
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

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


// Security batch91: pin the session runtime/bus (shell
// trustedtool.h twin). Store tools and pkexec kept inherited
// XDG_RUNTIME_DIR/DBUS_SESSION_BUS_ADDRESS -- a planted value
// steered systemctl/flatpak session ops and the pkexec
// polkit-agent lookup at a fake session bus/runtime. logind
// always creates /run/user/<uid> with the user bus at
// <runtime>/bus, so pin exactly that; absent canonical dir =
// no logind session to trust, remove both fail-closed.
inline void pinSessionBusEnv(QProcessEnvironment& env) {
    const QString runtime = QStringLiteral("/run/user/%1")
        .arg(static_cast<qulonglong>(getuid()));
    if (QFileInfo(runtime).isDir()) {
        env.insert(QStringLiteral("XDG_RUNTIME_DIR"), runtime);
        env.insert(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"),
                   QStringLiteral("unix:path=") + runtime
                       + QStringLiteral("/bus"));
    } else {
        env.remove(QStringLiteral("XDG_RUNTIME_DIR"));
        env.remove(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"));
    }
}

// Environment for pkexec: fixed trusted PATH and only what the
// polkit authentication agent needs to reach the session/display.
// Everything else (LD_PRELOAD/LD_LIBRARY_PATH, PYTHONPATH and other
// interpreter hooks, session steering beyond the bus address) is
// dropped, so the root tool inherits nothing user-controlled.

// Display env for pkexec (security batch93): DISPLAY,
// WAYLAND_DISPLAY and XAUTHORITY were copied verbatim, so a
// planted value steered the polkit agent / root tool at an
// attacker display (fake prompt surface, X11 keylogging of the
// password) or an attacker cookie file. Validate multi-seat-
// safe (any display number, never pinned to :0/wayland-0):
// WAYLAND_DISPLAY only as a bare wayland-N whose socket exists
// in the canonical /run/user/<uid>; DISPLAY only as local :N
// (optional .screen) with /tmp/.X11-unix/X<N> present;
// XAUTHORITY only as a canonical owned regular file under the
// runtime dir or ~/.Xauthority. Anything else is dropped
// (fail-closed: agent falls back, never a planted display).
inline bool displaySocketExists(const QString& path) {
    struct stat st;
    return ::stat(path.toUtf8().constData(), &st) == 0
        && S_ISSOCK(st.st_mode);
}
inline bool allDigits(const QString& s) {
    if (s.isEmpty()) return false;
    for (const QChar c : s)
        if (!c.isDigit()) return false;
    return true;
}
inline QString canonicalRuntimeDir() {
    return QStringLiteral("/run/user/")
        + QString::number(::getuid());
}
inline QString validatedWaylandDisplay(const QString& v) {
    const QString prefix = QStringLiteral("wayland-");
    if (!v.startsWith(prefix)
        || !allDigits(v.mid(prefix.size())))
        return QString();
    return displaySocketExists(canonicalRuntimeDir()
                               + QLatin1Char('/') + v)
        ? v : QString();
}
inline QString validatedDisplay(const QString& v) {
    if (!v.startsWith(QLatin1Char(':'))) return QString();
    const QString rest = v.mid(1);
    const int dot = rest.indexOf(QLatin1Char('.'));
    const QString num = dot < 0 ? rest : rest.left(dot);
    if (!allDigits(num)
        || (dot >= 0 && !allDigits(rest.mid(dot + 1))))
        return QString();
    return displaySocketExists(
               QStringLiteral("/tmp/.X11-unix/X") + num)
        ? v : QString();
}
inline QString validatedXauthority(const QString& v) {
    const QFileInfo fi(v);
    const QString canon = fi.canonicalFilePath();
    if (canon.isEmpty() || !fi.isFile()) return QString();
    struct stat st;
    if (::stat(canon.toUtf8().constData(), &st) != 0
        || !S_ISREG(st.st_mode) || st.st_uid != ::getuid())
        return QString();
    if (canon.startsWith(canonicalRuntimeDir()
                         + QLatin1Char('/')))
        return canon;
    const struct passwd* pw = ::getpwuid(::getuid());
    if (pw && pw->pw_dir
        && canon == QString::fromUtf8(pw->pw_dir)
                        + QStringLiteral("/.Xauthority"))
        return canon;
    return QString();
}
inline void insertValidatedDisplayEnv(QProcessEnvironment& env) {
    const QString wayland = validatedWaylandDisplay(
        qEnvironmentVariable("WAYLAND_DISPLAY"));
    if (!wayland.isEmpty())
        env.insert(QStringLiteral("WAYLAND_DISPLAY"), wayland);
    const QString display = validatedDisplay(
        qEnvironmentVariable("DISPLAY"));
    if (!display.isEmpty())
        env.insert(QStringLiteral("DISPLAY"), display);
    const QString xauth = validatedXauthority(
        qEnvironmentVariable("XAUTHORITY"));
    if (!xauth.isEmpty())
        env.insert(QStringLiteral("XAUTHORITY"), xauth);
}

inline QProcessEnvironment sanitizedPkexecEnv() {
    QProcessEnvironment env;
    env.insert(QStringLiteral("PATH"), trustedPath());
    insertValidatedDisplayEnv(env);
    for (const char* key : {"XDG_RUNTIME_DIR",
                            "DBUS_SESSION_BUS_ADDRESS", "LANG",
                            "LC_ALL"}) {
        const QString v = qEnvironmentVariable(key);
        if (!v.isEmpty()) env.insert(QLatin1String(key), v);
    }
    pinSessionBusEnv(env);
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
// plugins/imports inside Store-launched apps/tools), and
// git/makepkg steering (batch82: the AUR helper's git/
// makepkg children inherited GIT_ASKPASS -- a fake credential
// prompt, the git twin of the scrubbed SSH_ASKPASS --
// GIT_EXEC_PATH/GIT_TEMPLATE_DIR (shadow git subcommands,
// planted clone hooks), GIT_DIR/GIT_WORK_TREE/GIT_INDEX_FILE/
// GIT_OBJECT_DIRECTORY/GIT_ALTERNATE_OBJECT_DIRECTORIES/
// GIT_COMMON_DIR/GIT_NAMESPACE (repo/worktree redirect),
// GIT_ALLOW_PROTOCOL/GIT_PROXY_COMMAND (ext-transport/proxy
// command exec), GIT_PAGER/GIT_EXTERNAL_DIFF/GIT_EDITOR/
// GIT_SEQUENCE_EDITOR/GIT_SSH_VARIANT/GIT_TERMINAL_PROMPT,
// and makepkg's PACMAN (run under sudo), PKGDEST/SRCDEST/
// SRCPKGDEST/LOGDEST/BUILDDIR output redirects and
// GNUPGHOME/GPGKEY signature keyring/key redirect.
// GIT_CONFIG_GLOBAL/GIT_CONFIG_SYSTEM already ride the
// GIT_CONFIG_ prefix below).
// DBUS_SYSTEM_BUS_ADDRESS (batch90: a planted system-bus
// redirect steered the nmcli metered probe and flatpak
// system operations at an attacker bus serving fake
// replies; unset falls back to the fixed system socket,
// session-bus address is legit per-session and kept, and
// caller env cannot re-add it via applyCallerEnv).
// LOCPATH/NLSPATH (batch96: glibc setlocale()/catgets()
// load locale archives/message catalogs from those dirs,
// so a planted user-writable path steers locale/catalog
// parsing in Store tools; LANG/LC_ALL stay -- they only
// name a locale, scrubbing them breaks i18n).
// GTK/GIO module-loading env (batch97: GIO_MODULE_DIR/
// GIO_EXTRA_MODULES load .so extensions into GIO processes
// -- flatpak, xdg-open GTK handlers -- GTK_PATH/
// GTK_EXE_PREFIX/GTK_DATA_PREFIX/GTK_IM_MODULE_FILE steer
// GTK module/IM loading, GDK_PIXBUF_MODULE_FILE/MODULEDIR
// name pixbuf loader .so files, GSETTINGS_SCHEMA_DIR
// steers compiled-schema lookup; GTK_THEME stays, name
// only).
// BROWSER (batch99: xdg-open execs $BROWSER as a command
// for URLs, so a planted value steers trusted URL opens
// to an arbitrary command; default-browser choice is
// unaffected -- unset falls back to mimeapps.list).
// AT_SPI_BUS_ADDRESS/SPEECHD_ADDRESS/SPEECHD_HOST/
// SPEECHD_PORT (batch100: orca/spd-say trusted launches
// carry screen/notification/selected text; a planted
// a11y-bus or speech-server address steers that text to
// a fake registry/server; unset uses session defaults).
// LOCPATH/NLSPATH (batch101: glibc locale/message-catalog
// steering into trusted launches -- a planted locale
// redefines yes/no expressions and formats, a planted
// catalog path steers catgets text; LANG/LC_ALL stay).
// GCONV_PATH/CHARSETALIASDIR (batch102: glibc iconv
// module/alias steering into trusted launches -- a planted
// gconv module .so loads on first iconv conversion, same
// class as LD_*/GLIBC_TUNABLES; XCURSOR_PATH/
// XKB_CONFIG_ROOT/LANG/LC_ALL/TZ stay).
// PYTHONHOME (batch104: completes the interpreter list --
// PYTHONPATH/PYTHONSTARTUP/PERL5LIB/PERL5OPT/RUBYLIB/
// RUBYOPT/NODE_OPTIONS were here, PYTHONHOME was missing
// at all four trusted-env sites).
// JAVA_TOOL_OPTIONS/_JAVA_OPTIONS/JDK_JAVA_OPTIONS/
// PYTHONBREAKPOINT (batch105: JVM -javaagent / Python
// breakpoint hook code load; OPENSSL_* is batch79 pile).
inline bool isHookEnvKey(const QString& key) {
    if (key.startsWith(QLatin1String("LD_"))
        || key.startsWith(QLatin1String("DYLD_"))
        || key.startsWith(QLatin1String("GIT_CONFIG_")))
        return true;
    for (const char* hook : {"BASH_ENV", "ENV", "PYTHONPATH",
                             "PYTHONHOME",
                             "PYTHONBREAKPOINT",
                             "JAVA_TOOL_OPTIONS",
                             "_JAVA_OPTIONS",
                             "JDK_JAVA_OPTIONS",
                             "PYTHONSTARTUP", "PERL5LIB",
                             "PERL5OPT", "RUBYLIB", "RUBYOPT",
                             "NODE_OPTIONS", "GIT_SSH",
                             "GIT_SSH_COMMAND", "SUDO_ASKPASS",
                             "SSH_ASKPASS", "GLIBC_TUNABLES",
                             "OPENSSL_CONF", "OPENSSL_MODULES",
                             "OPENSSL_ENGINES", "GIO_EXTRA_MODULES",
                             "GTK_MODULES", "GTK_PATH",
                             "GST_PLUGIN_PATH", "GST_PLUGIN_SYSTEM_PATH",
                             "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR",
                             "GCONV_PATH", "LOCPATH",
                             "LIBGL_DRIVERS_PATH", "VK_ICD_FILENAMES",
                             "VK_LAYER_PATH",
                             "FONTCONFIG_FILE",
                             "FONTCONFIG_PATH",
                             "SSL_CERT_FILE", "SSL_CERT_DIR",
                             "DBUS_SYSTEM_BUS_ADDRESS",
                             "QT_PLUGIN_PATH", "QML_IMPORT_PATH",
                             "QML2_IMPORT_PATH",
                             "QT_QPA_PLATFORM_PLUGIN_PATH",
                             "GIT_ASKPASS", "GIT_SSH_VARIANT",
                             "GIT_EXEC_PATH", "GIT_TEMPLATE_DIR",
                             "GIT_DIR", "GIT_WORK_TREE",
                             "GIT_INDEX_FILE",
                             "GIT_OBJECT_DIRECTORY",
                             "GIT_ALTERNATE_OBJECT_DIRECTORIES",
                             "GIT_COMMON_DIR", "GIT_NAMESPACE",
                             "GIT_ALLOW_PROTOCOL",
                             "GIT_PROXY_COMMAND", "GIT_PAGER",
                             "GIT_EXTERNAL_DIFF", "GIT_EDITOR",
                             "GIT_SEQUENCE_EDITOR",
                             "GIT_TERMINAL_PROMPT", "PACMAN",
                             "PKGDEST", "SRCDEST", "SRCPKGDEST",
                             "LOGDEST", "BUILDDIR", "GNUPGHOME",
                             "GPGKEY", "XDG_RUNTIME_DIR",
                             "DBUS_SESSION_BUS_ADDRESS",
                             "DISPLAY", "WAYLAND_DISPLAY",
                             "XAUTHORITY", "LOCPATH", "NLSPATH",
                             "GIO_MODULE_DIR",
                             "GIO_EXTRA_MODULES", "GTK_PATH",
                             "GTK_EXE_PREFIX", "GTK_DATA_PREFIX",
                             "GTK_IM_MODULE_FILE",
                             "GDK_PIXBUF_MODULE_FILE",
                             "GDK_PIXBUF_MODULEDIR",
                             "GSETTINGS_SCHEMA_DIR",
                             "QT_QPA_PLATFORM_PLUGIN_PATH", "BROWSER",
                             "AT_SPI_BUS_ADDRESS",
                             "SPEECHD_ADDRESS", "SPEECHD_HOST",
                             "SPEECHD_PORT", "GCONV_PATH",
                             "CHARSETALIASDIR"})
        if (key == QLatin1String(hook)) return true;
    return false;
}

// Security batch98: XDG_DATA_DIRS/XDG_CONFIG_DIRS steering.
// Trusted launches include xdg-open/gio (shell + Settings),
// which resolve .desktop handlers, mimeapps and autostart
// entries through these dirs -- a planted user-writable entry
// (/tmp/evil, ~/.local/share is XDG_DATA_HOME by design and
// stays) first in the list shadows the packaged handler, so
// its Exec runs on a trusted open. Keep only system entries
// (/usr, /etc/xdg, flatpak exports); drop relative, .. and
// user-writable entries. None left = remove the key, so the
// spec default (/usr/local/share:/usr/share, /etc/xdg) applies.
inline void sanitizeXdgDirs(QProcessEnvironment& env) {
    for (const char* key : {"XDG_DATA_DIRS", "XDG_CONFIG_DIRS"}) {
        if (!env.contains(QLatin1String(key))) continue;
        QStringList kept;
        for (const QString& e :
             env.value(QLatin1String(key))
                 .split(QLatin1Char(':'), Qt::SkipEmptyParts)) {
            const bool sys =
                e == QStringLiteral("/usr")
                || e.startsWith(QStringLiteral("/usr/"))
                || e == QStringLiteral("/etc/xdg")
                || e.startsWith(QStringLiteral("/etc/xdg/"))
                || e == QStringLiteral(
                       "/var/lib/flatpak/exports/share")
                || e.startsWith(QStringLiteral(
                       "/var/lib/flatpak/exports/share/"));
            if (sys && !e.contains(QStringLiteral("/../"))
                && !e.endsWith(QStringLiteral("/..")))
                kept << e;
        }
        if (kept.isEmpty())
            env.remove(QLatin1String(key));
        else
            env.insert(QLatin1String(key),
                       kept.join(QLatin1Char(':')));
    }
}

inline void stripHookEnv(QProcessEnvironment& env) {
    for (const QString& key : env.keys())
        if (isHookEnvKey(key)) env.remove(key);
    sanitizeXdgDirs(env);
}

// Environment for non-privileged trusted tools (flatpak, pacman
// queries, AUR helper, nmcli/systemctl probes, permission procs,
// compat lane tools, routed AppImage/ELF binaries): the session
// environment with trusted dirs first in PATH (so sub-tools like
// fakeroot/sudo cannot be shadowed from ~/.local/bin; later
// entries stay for user tools) and loader/interpreter hooks
// stripped. One helper for every Store process so the hygiene
// cannot drift per call site.

// Display env for trusted (non-pkexec) launches (security
// batch95; batch93 did pkexec only): DISPLAY/WAYLAND_DISPLAY/
// XAUTHORITY were inherited verbatim, so a planted session
// value steered glass-passwords/kwallet/seahorse/Settings at
// an attacker compositor/X server (screen + keystroke capture
// of the vault) or attacker cookie. Validate multi-seat-safe
// (any display number): WAYLAND_DISPLAY only bare wayland-N
// with socket in canonical /run/user/<uid>; DISPLAY only
// local :N[.screen] with /tmp/.X11-unix/X<N>; XAUTHORITY only
// canonical uid-owned regular file under runtime or
// ~/.Xauthority. Else dropped fail-closed (GUI launch fails
// honest, never on a planted display). LANDING: batch93 adds
// the same validator for pkexec in Settings/Store -- keep ONE
// copy per file at hand-merge.
inline bool displaySocketExists95(const QString& path) {
    struct stat st;
    return ::stat(path.toUtf8().constData(), &st) == 0
        && S_ISSOCK(st.st_mode);
}
inline bool allDigits95(const QString& s) {
    if (s.isEmpty()) return false;
    for (const QChar c : s)
        if (!c.isDigit()) return false;
    return true;
}
inline QString canonicalRuntimeDir95() {
    return QStringLiteral("/run/user/")
        + QString::number(::getuid());
}
inline QString validatedWaylandDisplay95(const QString& v) {
    const QString prefix = QStringLiteral("wayland-");
    if (!v.startsWith(prefix)
        || !allDigits95(v.mid(prefix.size())))
        return QString();
    return displaySocketExists95(canonicalRuntimeDir95()
                                 + QLatin1Char('/') + v)
        ? v : QString();
}
inline QString validatedDisplay95(const QString& v) {
    if (!v.startsWith(QLatin1Char(':'))) return QString();
    const QString rest = v.mid(1);
    const int dot = rest.indexOf(QLatin1Char('.'));
    const QString num = dot < 0 ? rest : rest.left(dot);
    if (!allDigits95(num)
        || (dot >= 0 && !allDigits95(rest.mid(dot + 1))))
        return QString();
    return displaySocketExists95(
               QStringLiteral("/tmp/.X11-unix/X") + num)
        ? v : QString();
}
inline QString validatedXauthority95(const QString& v) {
    const QFileInfo fi(v);
    const QString canon = fi.canonicalFilePath();
    if (canon.isEmpty() || !fi.isFile()) return QString();
    struct stat st;
    if (::stat(canon.toUtf8().constData(), &st) != 0
        || !S_ISREG(st.st_mode) || st.st_uid != ::getuid())
        return QString();
    if (canon.startsWith(canonicalRuntimeDir95()
                         + QLatin1Char('/')))
        return canon;
    const struct passwd* pw = ::getpwuid(::getuid());
    if (pw && pw->pw_dir
        && canon == QString::fromUtf8(pw->pw_dir)
                        + QStringLiteral("/.Xauthority"))
        return canon;
    return QString();
}
inline void insertValidatedDisplayEnv95(QProcessEnvironment& env) {
    for (const char* key : {"DISPLAY", "WAYLAND_DISPLAY",
                            "XAUTHORITY"})
        env.remove(QLatin1String(key));
    const QString wayland = validatedWaylandDisplay95(
        qEnvironmentVariable("WAYLAND_DISPLAY"));
    if (!wayland.isEmpty())
        env.insert(QStringLiteral("WAYLAND_DISPLAY"), wayland);
    const QString display = validatedDisplay95(
        qEnvironmentVariable("DISPLAY"));
    if (!display.isEmpty())
        env.insert(QStringLiteral("DISPLAY"), display);
    const QString xauth = validatedXauthority95(
        qEnvironmentVariable("XAUTHORITY"));
    if (!xauth.isEmpty())
        env.insert(QStringLiteral("XAUTHORITY"), xauth);
}

inline QProcessEnvironment sanitizedToolEnv() {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString path = env.value(QStringLiteral("PATH"));
    env.insert(QStringLiteral("PATH"),
               trustedPath()
                   + (path.isEmpty() ? QString()
                                     : QLatin1Char(':') + path));
    stripHookEnv(env);
    pinSessionBusEnv(env);
    insertValidatedDisplayEnv95(env);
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
        // Caller-supplied XDG dirs get the same system-only
        // filter as the session env (batch98).
        if (key == QStringLiteral("XDG_DATA_DIRS")
            || key == QStringLiteral("XDG_CONFIG_DIRS"))
            sanitizeXdgDirs(env);
    }
}

// AUR helper config redirect (security batch83): the helper
// (yay/paru) reads its config under $XDG_CONFIG_HOME
// (yay/config.json, paru/paru.conf: pacmanBin/makepkgBin/
// editor/pager), makepkg reads
// $XDG_CONFIG_HOME/pacman/makepkg.conf (PACMAN, PKGDEST,
// GPGKEY, BUILDENV) and git reads
// $XDG_CONFIG_HOME/git/config (core.sshCommand,
// credential.helper, protocol.*.allow) -- so a session
// XDG_CONFIG_HOME redirect to a planted directory steers
// the helper's binaries and prompts even with every hook
// env key scrubbed. Strip it for yay/paru spawns only: the
// helper falls back to the user's real ~/.config (custom
// XDG_CONFIG_HOME users' helper config is ignored by the
// Store, same tradeoff as batch82's GNUPGHOME). Flatpak
// and routed apps keep XDG_CONFIG_HOME -- it is their
// legitimate config home.
inline void stripAurConfigRedirect(QProcessEnvironment& env) {
    env.remove(QStringLiteral("XDG_CONFIG_HOME"));
}

// AUR helper cache redirect (security batch84): yay's
// build/cache dir is $XDG_CACHE_HOME/yay (AURDEST env
// overrides it outright) and paru's clone/build cache is
// $XDG_CACHE_HOME/paru/clone -- so a session XDG_CACHE_HOME
// (or AURDEST) redirect to a planted directory makes the
// helper trust attacker-prepared trees. Store AUR today is
// read-only (-Ss/-Si/-Qua), but -Qua devel checks run git
// inside the cached clones, where a planted .git/config
// (core.fsmonitor, core.sshCommand, ext:: remote) executes
// on a mere update check; and once AUR install is wired, a
// planted clone would be reused as the PKGBUILD source
// instead of a fresh AUR clone. Strip both for yay/paru
// spawns only: the helper falls back to the user's real
// ~/.cache (custom XDG_CACHE_HOME users' helper cache is
// ignored by the Store, same tradeoff as batch83's
// XDG_CONFIG_HOME). Flatpak and routed apps keep
// XDG_CACHE_HOME -- it is their legitimate cache home.
inline void stripAurCacheRedirect(QProcessEnvironment& env) {
    env.remove(QStringLiteral("XDG_CACHE_HOME"));
    env.remove(QStringLiteral("AURDEST"));
}

// Pin HOME for the AUR helper (security batch85): yay/paru and
// their git/makepkg/gpg children resolve ~/.config/yay,
// ~/.cache/yay, ~/.gitconfig (core.sshCommand),
// ~/.makepkg.conf (PACMAN/PKGDEST/GPGKEY) and ~/.gnupg from
// HOME, so a planted session HOME redirect steers all of them
// at attacker-prepared trees -- bypassing the XDG_CONFIG_HOME,
// XDG_CACHE_HOME/AURDEST and GNUPGHOME strips. Pin HOME to the
// passwd entry for the real uid (QDir::homePath would just
// echo $HOME); if no passwd home exists, drop HOME so tools
// fall back to passwd lookup themselves. Applied in backend
// run() only for yay/paru, after caller env; flatpak, pacman
// queries and routed apps keep the session HOME.
inline void pinAurHelperHome(QProcessEnvironment& env) {
    const struct passwd* pw = getpwuid(getuid());
    if (pw && pw->pw_dir && pw->pw_dir[0])
        env.insert(QStringLiteral("HOME"),
                   QString::fromLocal8Bit(pw->pw_dir));
    else
        env.remove(QStringLiteral("HOME"));
}

// Strip flatpak installation redirects (security batch86):
// flatpak resolves its per-user installation from
// FLATPAK_USER_DIR, else $XDG_DATA_HOME/flatpak, else
// ~/.local/share/flatpak, and its system installation /
// installations.d config / run dir / system cache from
// FLATPAK_SYSTEM_DIR / FLATPAK_CONFIG_DIR / FLATPAK_RUN_DIR /
// FLATPAK_SYSTEM_CACHE_DIR. sanitizedToolEnv kept all of them
// (and HOME), so a planted session redirect pointed every
// Store flatpak job -- search, --user install/update/remove,
// permissions, and launch (flatpak run looks in the per-user
// installation first) -- at an attacker-prepared installation
// shadowing real app ids. Remove the redirect keys and pin
// HOME to the passwd home (QDir::homePath would echo $HOME;
// drop HOME if no passwd home so flatpak falls back to passwd
// lookup itself). Applied only where flatpak is the program;
// pacman/AUR/routed apps keep XDG_DATA_HOME and session HOME.
// Tradeoff: custom XDG_DATA_HOME / FLATPAK_USER_DIR users'
// flatpak installation is ignored by Store (same class as the
// batch83/84 AUR config/cache strips).
inline void stripFlatpakRedirect(QProcessEnvironment& env) {
    for (const char* key : {"FLATPAK_USER_DIR",
                            "FLATPAK_SYSTEM_DIR",
                            "FLATPAK_CONFIG_DIR",
                            "FLATPAK_RUN_DIR",
                            "FLATPAK_SYSTEM_CACHE_DIR",
                            "XDG_DATA_HOME"})
        env.remove(QLatin1String(key));
    const struct passwd* pw = getpwuid(getuid());
    if (pw && pw->pw_dir && pw->pw_dir[0])
        env.insert(QStringLiteral("HOME"),
                   QString::fromLocal8Bit(pw->pw_dir));
    else
        env.remove(QStringLiteral("HOME"));
}

} // namespace StoreTrusted
