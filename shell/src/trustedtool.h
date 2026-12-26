#pragma once
#include <QCoreApplication>
#include <QFileInfo>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStandardPaths>
#include <QString>
#include <QStringList>
#include <pwd.h>
#include <sys/stat.h>
#include <unistd.h>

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
        QStringLiteral("glass-weather"), QStringLiteral("glass-writer"),
        QStringLiteral("glass-mirror"),
        QStringLiteral("glass-preview")};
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


// Security batch511: shell fixture env hooks
// (GLASS_SHELL_CONFIG_ROOT / _BACKLIGHT_ROOT / _IIO_ROOT /
// _SDDM_ROOT / _MOUNTS / _SHARING_FIXTURE) were honoured
// unconditionally in production. A leaked/planted session
// environment (environment.d import, dbus activation,
// systemctl --user set-environment) could redirect the
// shell's kwinrc/kaccessrc/autostart writes (iniSet truncate-
// writes, screen-reader .desktop write/remove, glass-effect
// kwinrc sync) and its brightness sysfs write at arbitrary
// user-writable paths, spoof the SDDM autologin user the
// lock screen reads, spoof ambient lux driving auto-
// brightness/True Tone, fake the mount table Search walks,
// or force sharing state holding/hiding notifications.
// Same gate as trustedExe temp fakes: honoured ONLY under
// explicit GLASS_SHELL_TEST_HARNESS=1 AND canonical path
// under a temp dir (symlink escape refused); otherwise the
// real production path/state is used, never the fixture.
inline bool shellTestHarness() {
    return qEnvironmentVariable("GLASS_SHELL_TEST_HARNESS")
        == QStringLiteral("1");
}
inline QString fixturePath(const char* envName,
                           const QString& fallback,
                           bool wantDir) {
    if (!shellTestHarness()) return fallback;
    const QString env = qEnvironmentVariable(envName);
    if (env.isEmpty()) return fallback;
    const QFileInfo fi(env);
    if (!fi.isAbsolute()) return fallback;
    const QString canon = fi.canonicalFilePath();
    if (!canon.isEmpty()) {
        if (!exeIsHarnessFake(canon + QLatin1Char('/')))
            return fallback;
        if (wantDir ? !QFileInfo(canon).isDir()
                    : !QFileInfo(canon).isFile())
            return fallback;
        return canon;
    }
    // Not-yet-created fixture dir (harness roots are often
    // mkpath'd by the first write): honoured only when the
    // nearest existing ancestor canonicalises under temp and
    // every remaining component is a plain name (no ..), so
    // a symlink ancestor escaping temp is still refused.
    if (!wantDir) return fallback;
    QString ancestor = fi.absoluteFilePath();
    QStringList rest;
    while (!ancestor.isEmpty() && !QFileInfo::exists(ancestor)) {
        const QFileInfo ai(ancestor);
        if (ai.fileName().isEmpty()
            || ai.fileName() == QLatin1String("..")
            || ai.fileName() == QLatin1String("."))
            return fallback;
        rest.prepend(ai.fileName());
        ancestor = ai.absolutePath();
    }
    const QString canonAncestor =
        QFileInfo(ancestor).canonicalFilePath();
    if (canonAncestor.isEmpty()
        || !QFileInfo(canonAncestor).isDir()
        || !exeIsHarnessFake(canonAncestor + QLatin1Char('/')))
        return fallback;
    return canonAncestor + QLatin1Char('/')
        + rest.join(QLatin1Char('/'));
}
inline QString fixtureRoot(const char* envName,
                           const QString& fallback) {
    return fixturePath(envName, fallback, true);
}
inline QString fixtureFile(const char* envName,
                           const QString& fallback) {
    return fixturePath(envName, fallback, false);
}
// Sharing fixture: -1 = not honoured, else 0/1 forced state.
inline int sharingFixture() {
    if (!shellTestHarness()
        || !qEnvironmentVariableIsSet(
               "GLASS_SHELL_SHARING_FIXTURE"))
        return -1;
    return qEnvironmentVariable("GLASS_SHELL_SHARING_FIXTURE")
            == QLatin1String("1") ? 1 : 0;
}

// Security batch91: pin the session runtime/bus. Trusted
// tools kept inherited XDG_RUNTIME_DIR/DBUS_SESSION_BUS_ADDRESS
// -- a planted value (environment.d import, dbus activation,
// systemctl --user set-environment) steered busctl --user /
// systemctl --user at a fake session bus (fake unit state and
// success) and wpctl/pactl/pw-* at a fake runtime (fake audio
// devices). logind always creates /run/user/<uid> with the
// user bus at <runtime>/bus, so pin exactly that; when the
// canonical dir does not exist there is no logind session to
// trust, so remove both (fail-closed, honest tool failure)
// rather than pass a planted endpoint through.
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

inline QProcessEnvironment trustedToolEnv(const QString& exe) {
    QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys())
        if (key.startsWith(QStringLiteral("LD_"))
            || key.startsWith(QStringLiteral("DYLD_")))
            env.remove(key);
    // Security batch96: LOCPATH/NLSPATH join the scrub list.
    // glibc setlocale() loads locale archive data from
    // LOCPATH and catgets() loads message catalogs from
    // NLSPATH -- a user-writable dir planted in the shell
    // env (environment.d import, dbus activation) would
    // steer locale/catalog parsing inside every trusted
    // launch. LANG/LC_ALL stay: they only NAME a locale,
    // scrubbing them would break i18n, and with LOCPATH
    // gone the name resolves only against system locales.
    // Security batch99: BROWSER joins the scrub list.
    // xdg-open (a trusted launch) execs $BROWSER as a
    // command for URLs, so a value planted in the shell
    // steer every trusted URL open to an arbitrary
    // command. The user's default-browser choice is
    // unaffected: with BROWSER unset xdg-open falls back
    // to the mimeapps.list default handler. HOME and the
    // rest of the session env stay.
    // Security batch100: AT_SPI_BUS_ADDRESS and
    // SPEECHD_ADDRESS/HOST/PORT join the scrub list.
    // orca/spd-say are trusted launches carrying screen,
    // notification and selected text; a planted a11y-bus
    // or speech-server address in the shell env would
    // steer that text to a fake registry/server. Unset,
    // both use the real session bus / speech-dispatcher
    // defaults. HOME/session env stay.
    // Security batch101: LOCPATH/NLSPATH join the scrub
    // list. Every trusted launch is a glibc process:
    // LOCPATH steers setlocale to user-writable locale
    // definitions (a planted locale redefines e.g. the
    // yes/no expressions and date/number formats trusted
    // tools parse/print), NLSPATH steers catgets message
    // catalogs. LANG/LC_ALL/LANGUAGE/TZ are legit user
    // settings and stay; unset, system locales/catalogs
    // are used. EDITOR/VISUAL/PAGER family judged not
    // scrubbed here: no man/less/sudoedit/systemctl-edit
    // consumer, piped output never pages, and konsole/
    // glass-terminal/glass-code launches legitimately
    // carry the user's editor/pager preference.
    // Security batch102: GCONV_PATH/CHARSETALIASDIR join
    // the scrub list. Every trusted launch is a glibc
    // process: GCONV_PATH steers iconv_open to user-writable
    // gconv modules (a planted gconv-modules + .so is loaded
    // into the trusted process on first iconv conversion --
    // same class as LD_*/GLIBC_TUNABLES), CHARSETALIASDIR
    // steers the charset.alias file iconv resolves names
    // through. XCURSOR_PATH/XKB_CONFIG_ROOT/LANG/LC_ALL/TZ
    // are legit user settings (cursor theme, keyboard
    // layout data, locale, timezone) and stay; unset,
    // system gconv modules/aliases are used.
    // Security batch104: interpreter steering env joins the
    // scrub list (Store list, batch103 candidate). Trusted
    // launches include Python tools (orca, firewall-cmd/ufw,
    // powerprofilesctl) and xdg-open handlers: PYTHONPATH/
    // PYTHONHOME/PYTHONSTARTUP, PERL5LIB/PERL5OPT, RUBYLIB/
    // RUBYOPT and NODE_OPTIONS let a planted session value
    // load user-writable code into them. Unset, interpreters
    // use their system library paths.
    // Security batch105: JVM + breakpoint hook env joins the
    // scrub list. JAVA_TOOL_OPTIONS/_JAVA_OPTIONS/
    // JDK_JAVA_OPTIONS are read by every JVM launch (a planted
    // -javaagent loads user-writable code into a Java xdg-open
    // handler / Store-launched app); PYTHONBREAKPOINT names an
    // imported callable breakpoint() invokes in Python trusted
    // tools (orca, firewall-cmd/ufw, powerprofilesctl).
    // OPENSSL_CONF/OPENSSL_MODULES are batch79 pile, not here.
    // Security batch73: Qt plugin/QML import paths and
    // GLIBC_TUNABLES join the scrub list (batch70/71/72
    // list). The session scripts unset them at login, but
    // a value reaching the shell env afterwards (user
    // manager environment.d import, dbus activation) must
    // not ride into trusted launches -- a user-writable
    // QT_PLUGIN_PATH/QML2_IMPORT_PATH shadows packaged Qt
    // plugins/QML imports inside Settings/Passwords/Store.
    // Security batch94: audio-server redirect env joins the
    // scrub list. PULSE_SERVER/PULSE_CLIENTCONFIG/PULSE_COOKIE
    // and PIPEWIRE_REMOTE/PIPEWIRE_RUNTIME_DIR steer wpctl/
    // pactl/pw-record/parecord at a fake audio server (fake
    // volume/mute/module success, mic capture to an attacker
    // remote), bypassing the batch91/92 runtime pin;
    // PIPEWIRE_CONFIG_DIR/PIPEWIRE_MODULE_DIR steer libpipewire
    // client config/module loading at planted files. Unset
    // falls back to the real session audio server.
    // Security batch97: GTK/GIO module-loading env joins
    // the scrub list (the GTK twin of batch73/74 Qt plugin
    // paths). GIO_MODULE_DIR/GIO_EXTRA_MODULES load .so
    // extensions into every GIO process (seahorse/gnome-
    // secrets vault, secret-tool, flatpak, xdg-open GTK
    // handlers), GTK_PATH/GTK_EXE_PREFIX/GTK_DATA_PREFIX
    // and GTK_IM_MODULE_FILE steer GTK module/theme/IM
    // loading, GDK_PIXBUF_MODULE_FILE/MODULEDIR name
    // pixbuf loader .so files, GSETTINGS_SCHEMA_DIR
    // steers compiled-schema lookup -- a user-writable
    // dir planted in the session env would run code
    // inside trusted launches. GTK_THEME stays (name
    // only; theming), unset falls back to system dirs.
    for (const char* key : {"BASH_ENV", "ENV", "SHELLOPTS",
                            "PYTHONPATH", "PYTHONHOME",
                            "PYTHONSTARTUP", "PERL5LIB",
                            "PERL5OPT", "RUBYLIB", "RUBYOPT",
                            "NODE_OPTIONS",
                            "JAVA_TOOL_OPTIONS",
                            "_JAVA_OPTIONS", "JDK_JAVA_OPTIONS",
                            "PYTHONBREAKPOINT",
                            "BASHOPTS", "IFS", "CDPATH",
                            "PYTHONPATH", "PYTHONHOME",
                            "PYTHONSTARTUP", "PERL5LIB",
                            "PERL5OPT", "RUBYLIB", "RUBYOPT",
                            "NODE_OPTIONS", "GIT_SSH",
                            "GIT_SSH_COMMAND", "SUDO_ASKPASS",
                            "SSH_ASKPASS",
                            // Security batch90: planted
                            // system-bus redirect must not
                            // steer nmcli/bluetoothctl/
                            // systemctl power actions/
                            // loginctl lock at a fake bus;
                            // unset falls back to the fixed
                            // system socket. Session-bus
                            // address is legit, kept.
                            "DBUS_SYSTEM_BUS_ADDRESS",
                            "GLIBC_TUNABLES",
                            "OPENSSL_CONF", "OPENSSL_MODULES",
                            "OPENSSL_ENGINES", "GIO_EXTRA_MODULES",
                            "GTK_MODULES", "GTK_PATH",
                            "GST_PLUGIN_PATH", "GST_PLUGIN_SYSTEM_PATH",
                            "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR",
                            "GCONV_PATH", "LOCPATH",
                            "LIBGL_DRIVERS_PATH", "VK_ICD_FILENAMES",
                            "VK_LAYER_PATH",
                            "GLIBC_TUNABLES", "FONTCONFIG_FILE",
                            "FONTCONFIG_PATH", "SSL_CERT_FILE",
                            "SSL_CERT_DIR",
                            "QT_PLUGIN_PATH",
                            "QML_IMPORT_PATH",
                            "QML2_IMPORT_PATH",
                            "PULSE_SERVER",
                            "PULSE_CLIENTCONFIG",
                            "PULSE_COOKIE", "PIPEWIRE_REMOTE",
                            "PIPEWIRE_RUNTIME_DIR",
                            "PIPEWIRE_CONFIG_DIR",
                            "PIPEWIRE_MODULE_DIR",
"GIO_MODULE_DIR", "GIO_EXTRA_MODULES",
                            "GTK_PATH", "GTK_EXE_PREFIX",
                            "GTK_DATA_PREFIX",
                            "GTK_IM_MODULE_FILE",
                            "GDK_PIXBUF_MODULE_FILE",
                            "GDK_PIXBUF_MODULEDIR",
                            "GSETTINGS_SCHEMA_DIR",
                            "QT_QPA_PLATFORM_PLUGIN_PATH",
                            "LOCPATH", "NLSPATH", "BROWSER",
                            "AT_SPI_BUS_ADDRESS",
                            "SPEECHD_ADDRESS", "SPEECHD_HOST",
                            "SPEECHD_PORT", "GCONV_PATH",
                            "CHARSETALIASDIR"})
        env.remove(QLatin1String(key));
    pinSessionBusEnv(env);
    insertValidatedDisplayEnv95(env);
    sanitizeXdgDirs(env);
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
