#include "personalinputbackend.h"
#include "procinput.h"  // batch501
#include "passkeyprivacy.h"
#include "bluetoothsharing.h"
#include "glasswallpaper.h"
#include "settingsfixturegate.h"
#include <type_traits>
#include <QDateTime>
#include <QDir>
#include <QUrl>
#include <QMap>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QSettings>
#include <QStandardPaths>
#include <QSysInfo>
#include <QVector>
#include <QMetaObject>
#include <QPointer>
#include <QTimer>
#include <QCoreApplication>
#include <QEventLoop>
#include <QThread>
#include <memory>
#include <thread>
#include <pwd.h>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>

// See personalinputbackend.h for the store each row writes. The ini
// helpers mirror SettingsBackend's (same files, same format) but are
// local to this pair so neither backend depends on the other.

static QString configDir() {
    const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME");
    return cfg.isEmpty() ? QDir::homePath() + QStringLiteral("/.config")
                         : cfg;
}
static QString iniGet(const QString& path, const QString& section,
                      const QString& key, const QString& fallback) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return fallback;
    const QString header = QLatin1Char('[') + section + QLatin1Char(']');
    // Security batch1160: KConfig uses the LAST entry when a
    // key/group is defined multiple times in one file, so the
    // read must too -- returning the first match showed proxy
    // Off while a second [Proxy Settings] section kept KIO on
    // a manual proxy.
    bool in = false;
    QString found = fallback;
    for (const QString& raw :
         QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            in = line == header;
            continue;
        }
        if (!in) continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq > 0 && line.left(eq).trimmed() == key)
            found = line.mid(eq + 1).trimmed();
    }
    return found;
}
static bool writeText(const QString& path, const QString& content,
                      QString& error) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)
        || f.write(content.toUtf8()) < 0 || !f.commit()) {
        error = QObject::tr("Could not write %1: %2")
                    .arg(path, f.errorString());
        return false;
    }
    return true;
}

// Security batch741: iniSet/iniRemove treated "exists but
// unreadable" exactly like "absent" -- they started from an
// empty line list and QSaveFile-renamed a one-key file over
// kdeglobals/kwinrc/kcminputrc, destroying every other key
// (a read-only config was likewise rename-replaced, defeating
// its mode). A FIFO planted at the config path blocked
// QFile::open on the GUI thread forever. Read-for-write now
// refuses anything that is not a readable+writable regular
// file (symlink to one is followed to its canonical target,
// so dotfiles links survive), caps the read, and never
// opens a non-regular file. Absent stays absent.
static bool iniReadForWrite(const QString& path, QStringList& lines,
                            QString& writePath, QString& error) {
    lines.clear();
    writePath = path;
    struct stat lst {};
    if (::lstat(QFile::encodeName(path).constData(), &lst) != 0) {
        if (errno == ENOENT) return true; // genuinely absent
        error = QObject::tr("Could not read %1, so it was left "
                            "unchanged.").arg(path);
        return false;
    }
    struct stat st = lst;
    if (S_ISLNK(lst.st_mode)) {
        const QString canon = QFileInfo(path).canonicalFilePath();
        if (canon.isEmpty()
            || ::stat(QFile::encodeName(canon).constData(), &st) != 0) {
            error = QObject::tr("%1 is a dangling link, so it was "
                                "left unchanged.").arg(path);
            return false;
        }
        writePath = canon;
    }
    if (!S_ISREG(st.st_mode)) {
        error = QObject::tr("%1 is not a regular file, so it was "
                            "left unchanged.").arg(path);
        return false;
    }
    if (st.st_size > 4 * 1024 * 1024) {
        error = QObject::tr("%1 is too large to edit safely, so "
                            "it was left unchanged.").arg(path);
        return false;
    }
    if (st.st_uid == ::geteuid()
        && (st.st_mode & 0600) != 0600) {
        error = QObject::tr("%1 is not readable and writable, "
                            "so it was left unchanged.").arg(path);
        return false;
    }
    const int fd = ::open(QFile::encodeName(writePath).constData(),
                          O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
        error = QObject::tr("Could not read %1, so it was left "
                            "unchanged.").arg(path);
        return false;
    }
    QByteArray data;
    char buf[65536];
    bool ok = true;
    for (;;) {
        const ssize_t n = ::read(fd, buf, sizeof(buf));
        if (n < 0) { if (errno == EINTR) continue; ok = false; break; }
        if (n == 0) break;
        data.append(buf, qsizetype(n));
        if (data.size() > 4 * 1024 * 1024) { ok = false; break; }
    }
    ::close(fd);
    if (!ok) {
        error = QObject::tr("Could not read %1, so it was left "
                            "unchanged.").arg(path);
        return false;
    }
    lines = QString::fromUtf8(data).split(QLatin1Char('\n'));
    return true;
}
static bool iniSet(const QString& path, const QString& section,
                   const QString& key, const QString& value,
                   QString& error) {
    QStringList lines;
    QString writePath;
    if (!iniReadForWrite(path, lines, writePath, error))
        return false;
    const QString header = QLatin1Char('[') + section + QLatin1Char(']');
    // Security batch1160: scan EVERY matching section, not just
    // the first -- KConfig last-entry-wins meant a duplicate
    // section/key later in the file silently overrode the value
    // written here (proxy Off settled while KIO stayed manual).
    // Converge: keep the entry at the last occurrence, drop
    // earlier duplicates; a fresh key lands at the end of the
    // last matching section.
    int lastHeaderAt = -1, lastSectionEnd = lines.size();
    QVector<int> keyAts;
    bool inSection = false;
    for (int i = 0; i < lines.size(); ++i) {
        const QString line = lines.at(i).trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            if (inSection) lastSectionEnd = i;
            inSection = line == header;
            if (inSection) {
                lastHeaderAt = i;
                lastSectionEnd = lines.size();
            }
            continue;
        }
        if (inSection) {
            const int eq = line.indexOf(QLatin1Char('='));
            if (eq > 0 && line.left(eq).trimmed() == key)
                keyAts.append(i);
        }
    }
    const QString entry = key + QLatin1Char('=') + value;
    if (!keyAts.isEmpty()) {
        lines[keyAts.last()] = entry;
        for (int i = keyAts.size() - 2; i >= 0; --i)
            lines.removeAt(keyAts.at(i));
    } else if (lastHeaderAt >= 0)
        lines.insert(lastSectionEnd, entry);
    else {
        if (!lines.isEmpty() && !lines.last().isEmpty())
            lines << QString();
        lines << header << entry;
    }
    QString content = lines.join(QLatin1Char('\n'));
    if (!content.endsWith(QLatin1Char('\n'))) content += QLatin1Char('\n');
    return writeText(writePath, content, error);
}
static bool iniRemoveKey(const QString& path, const QString& section,
                         const QString& key, QString& error) {
    QStringList lines;
    QString writePath;
    if (!iniReadForWrite(path, lines, writePath, error))
        return false; // unreadable/non-regular: not removed
    if (lines.isEmpty() && !QFileInfo::exists(path))
        return true; // absent = removed
    const QString header = QLatin1Char('[') + section + QLatin1Char(']');
    QStringList kept;
    bool inSection = false;
    for (const QString& line : lines) {
        const QString t = line.trimmed();
        if (t.startsWith(QLatin1Char('['))) inSection = t == header;
        else if (inSection) {
            const int eq = t.indexOf(QLatin1Char('='));
            if (eq > 0 && t.left(eq).trimmed() == key) continue;
        }
        kept << line;
    }
    return writeText(writePath, kept.join(QLatin1Char('\n')), error);
}
static bool iniRemoveSection(const QString& path,
                             const QString& section, QString& error) {
    QStringList lines;
    QString writePath;
    if (!iniReadForWrite(path, lines, writePath, error))
        return false; // unreadable/non-regular: not removed
    if (lines.isEmpty() && !QFileInfo::exists(path))
        return true; // absent = removed
    const QString header = QLatin1Char('[') + section + QLatin1Char(']');
    QStringList kept;
    bool inSection = false;
    for (const QString& line : lines) {
        const QString t = line.trimmed();
        if (t.startsWith(QLatin1Char('['))) {
            inSection = t == header;
            if (inSection) continue;
        } else if (inSection) {
            continue;
        }
        kept << line;
    }
    return writeText(writePath, kept.join(QLatin1Char('\n')), error);
}
// Entries of one ini section as key -> value (empty if absent).
static QMap<QString, QString> iniSection(const QString& path,
                                         const QString& section) {
    QMap<QString, QString> out;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return out;
    const QString header = QLatin1Char('[') + section + QLatin1Char(']');
    bool in = false;
    for (const QString& raw :
         QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.startsWith(QLatin1Char('['))) {
            in = line == header;
            continue;
        }
        if (!in) continue;
        const int eq = line.indexOf(QLatin1Char('='));
        if (eq > 0)
            out.insert(line.left(eq).trimmed(),
                       line.mid(eq + 1).trimmed());
    }
    return out;
}
static bool asBool(const QString& v, bool fallback) {
    return v.isEmpty() ? fallback
                       : v.toLower() == QStringLiteral("true");
}
// KWin reads kwinrc/kcminputrc on reconfigure; if it is not running
// the stored value applies at next sign-in (rows say so).
static QString trustedExe(const QString& name);
static QProcessEnvironment trustedToolEnv(const QString& exe);
static void kwinReconfigure() {
    // Detached and silenced: no session bus / no KWin is a normal
    // state (value applies at next sign-in), not a pane error.
    // busctl is trusted-only (below): never PATH-resolved, a
    // ~/.local/bin shadow must not run as the reconfigure call.
    const QString busctl = trustedExe(QStringLiteral("busctl"));
    if (busctl.isEmpty()) return;
    QProcess p;
    p.setProcessEnvironment(trustedToolEnv(busctl));
    p.setProgram(busctl);
    p.setArguments({QStringLiteral("--user"), QStringLiteral("call"),
                    QStringLiteral("org.kde.KWin"),
                    QStringLiteral("/KWin"),
                    QStringLiteral("org.kde.KWin"),
                    QStringLiteral("reconfigure")});
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    qint64 pid = 0;
    p.startDetached(&pid);
}


// --- pkexec hardening -----------------------------------------------------
// pkexec and the tool it runs as root must never be PATH-resolved
// from the inherited environment: a user-writable directory early
// in PATH (~/.local/bin in many session setups) could shadow
// pkexec itself (a fake administrator prompt harvesting the
// password) or the root tool (sh/systemctl/pacman/...). Both are
// resolved only in trusted system directories, the root shell
// gets a fixed PATH, and pkexec runs with a sanitized
// environment (no LD_*/interpreter hooks; only what the polkit
// agent needs to reach the session). The one exception mirrors
// the gatedTestRoot temp allowance: a PATH-resolved binary under
// a temp dir is accepted ONLY when the fake-tool test harness
// explicitly opts in with GLASS_SETTINGS_TEST_HARNESS=1 (the
// harnesses cannot write /usr/bin). Mere absence of a trusted
// binary never enables it: on a system where polkit was removed,
// a planted /tmp/pkexec early in PATH must not become the
// "administrator prompt". A home-directory shadow is never
// accepted either way.
static const QString kTrustedPath = QStringLiteral(
    "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin");
static bool inTrustedDir(const QString& path) {
    const QString dir = QFileInfo(path).absolutePath();
    for (const QString& d : kTrustedPath.split(QLatin1Char(':')))
        if (dir == d) return true;
    return false;
}
static QString trustedExe(const QString& name) {
    if (name.contains(QLatin1Char('/'))) {
        const QFileInfo fi(name);
        if (!fi.isAbsolute() || !fi.isExecutable())
            return QString();
        if (inTrustedDir(name)) return name;
        // Already-resolved harness fake (e.g. balooctl path
        // handed to runCapture): canonical temp only, opt-in
        // only -- a home shadow path is never honoured.
        if (qEnvironmentVariable("GLASS_SETTINGS_TEST_HARNESS")
            == QStringLiteral("1")) {
            const QString canon = fi.canonicalFilePath();
            for (const QString& base : {QStringLiteral("/tmp/"),
                                        QStringLiteral("/var/tmp/"),
                                        QStringLiteral("/dev/shm/")})
                if (canon.startsWith(base)) return canon;
        }
        return QString();
    }
    // Fake-tool harness (temp dirs only, explicit opt-in only,
    // see above): with the flag set a temp-dir fake wins even
    // over a real trusted binary -- systemctl/busctl exist on
    // every CI box, so trusted-first would silently bypass the
    // fakes the harnesses assert on. Without the flag a temp
    // shadow is never consulted at all.
    if (qEnvironmentVariable("GLASS_SETTINGS_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found =
            QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            const QString canon =
                QFileInfo(found).canonicalFilePath();
            for (const QString& base : {QStringLiteral("/tmp/"),
                                        QStringLiteral("/var/tmp/"),
                                        QStringLiteral("/dev/shm/")})
                if (canon.startsWith(base)) return canon;
        }
    }
    for (const QString& d : kTrustedPath.split(QLatin1Char(':'))) {
        const QString cand = d + QLatin1Char('/') + name;
        if (QFileInfo(cand).isExecutable()) return cand;
    }
    return QString();
}
static bool pkexecIsHarnessFake() {
    const QString pk = trustedExe(QStringLiteral("pkexec"));
    return pk.startsWith(QStringLiteral("/tmp/"))
        || pk.startsWith(QStringLiteral("/var/tmp/"))
        || pk.startsWith(QStringLiteral("/dev/shm/"));
}
// Security batch92 (shell+Store batch91 twin): pin the
// session runtime/bus. trustedToolEnv kept inherited
// XDG_RUNTIME_DIR/DBUS_SESSION_BUS_ADDRESS and
// sanitizedPkexecEnv copied them -- a planted value
// (environment.d import, dbus activation, systemctl --user
// set-environment) steered systemctl/busctl --user,
// wpctl/pactl, secret-tool and the pkexec polkit-agent
// lookup at a fake session bus/runtime (fake unit/audio/
// keyring state, fake success). logind always creates
// /run/user/<uid> with the user bus at <runtime>/bus, so
// pin exactly that; absent canonical dir = no logind
// session to trust, remove both fail-closed.
static void pinSessionBusEnv(QProcessEnvironment& env) {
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
static bool displaySocketExists(const QString& path) {
    struct stat st;
    return ::stat(path.toUtf8().constData(), &st) == 0
        && S_ISSOCK(st.st_mode);
}
static bool allDigits(const QString& s) {
    if (s.isEmpty()) return false;
    for (const QChar c : s)
        if (!c.isDigit()) return false;
    return true;
}
static QString canonicalRuntimeDir() {
    return QStringLiteral("/run/user/")
        + QString::number(::getuid());
}
static QString validatedWaylandDisplay(const QString& v) {
    const QString prefix = QStringLiteral("wayland-");
    if (!v.startsWith(prefix)
        || !allDigits(v.mid(prefix.size())))
        return QString();
    return displaySocketExists(canonicalRuntimeDir()
                               + QLatin1Char('/') + v)
        ? v : QString();
}
static QString validatedDisplay(const QString& v) {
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
static QString validatedXauthority(const QString& v) {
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
static void insertValidatedDisplayEnv(QProcessEnvironment& env) {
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

static QProcessEnvironment sanitizedPkexecEnv() {
    QProcessEnvironment env;
    // Harness fake pkexec (temp dir): keep the harness PATH
    // reachable for its stub tools. A trusted pkexec always
    // gets the fixed PATH alone.
    env.insert(QStringLiteral("PATH"),
               pkexecIsHarnessFake()
                   ? kTrustedPath + QLatin1Char(':')
                         + qEnvironmentVariable("PATH")
                   : kTrustedPath);
    // Only what the polkit authentication agent needs to find
    // the session/display; everything else (LD_PRELOAD,
    // PYTHONPATH, session-bus steering beyond the address
    // itself, ...) is dropped.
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
// Rewrite a pkexec invocation in place: exe becomes the trusted
// pkexec, args[0] the trusted absolute tool, and a root `sh -c`
// script gets the fixed PATH before anything else runs. False =
// refuse to run (honest error at the call site, never a
// PATH-resolved fallback).
static bool hardenPkexec(QString& exe, QStringList& args) {
    const QString pk = trustedExe(QStringLiteral("pkexec"));
    if (pk.isEmpty() || args.isEmpty()) return false;
    const QString tool = trustedExe(args.first());
    if (tool.isEmpty()) return false;
    exe = pk;
    args[0] = tool;
    if ((tool.endsWith(QStringLiteral("/sh"))
         || tool.endsWith(QStringLiteral("/bash")))
        && args.size() >= 3
        && args.at(1) == QStringLiteral("-c"))
        args[2] = QStringLiteral("PATH=") + kTrustedPath
            + (pkexecIsHarnessFake()
                   ? QLatin1Char(':')
                         + qEnvironmentVariable("PATH")
                   : QString())
            + QStringLiteral("; export PATH; ") + args.at(2);
    return true;
}

// Secret-bearing / privileged / system-mutating tools (batch22
// P1-3, extended Dec 20 keepalive -- security batch28 residual:
// the non-listed tools were still PATH-resolved). nmcli receives
// the Wi-Fi password on stdin (--ask) and can read saved secrets;
// checkupdates/pacman/flatpak/fwupdmgr decide update/install
// claims; systemctl/busctl/timedatectl/resolvectl/cupsctl/
// powerprofilesctl/kscreen-doctor/brightnessctl mutate system
// state through polkit/D-Bus; firewall-cmd/ufw/nft are the
// firewall; cryptsetup/efibootmgr/snapper/timeshift read or
// steer disk/boot/snapshot state; bluetoothctl pairs devices;
// getent steers account identity into privileged writes;
// secret-tool reads the keyring; parecord captures the
// microphone; geoclue-where-am-i reports location; wayvnc is
// baked into a user unit as the screen-sharing server. None of
// them may be PATH-resolved -- a ~/.local/bin shadow early in
// PATH would harvest a secret or fake a privileged result.
// They resolve through trustedExe only (same temp-dir harness
// exception as pkexec), and run with a fixed trusted PATH so
// their own child lookups (checkupdates -> fakeroot/pacman)
// cannot be shadowed either; loader/interpreter hooks are
// stripped for the same reason. Absent from trusted dirs =
// honest refusal, never a PATH fallback. Security batch54
// extends this to the accessibility/helper launches that were
// still PATH-resolved (orca, spd-say/espeak, xdg-open,
// whisper-cli, notify-send, eviacam, glass-help, password /
// account / pairing / disk managers, balooctl, glass-installer
// and the remaining run() helpers id/ip/net/xdg-mime/
// xdg-settings/avahi-browse/pgrep): a ~/.local/bin shadow ran
// as the screen reader/head pointer, was baked into autostart
// entries, systemd units and the live-captions script, and
// could fake the CUPS/help launch -- same class as the tools
// above, so they resolve through trustedExe only and launch
// with trustedToolEnv. Generated shell scripts pin the fixed
// trusted PATH so their bare coreutils/tool calls cannot be
// shadowed either.
static bool trustedOnlyTool(const QString& program) {
    return program == QStringLiteral("nmcli")
        || program == QStringLiteral("checkupdates")
        || program == QStringLiteral("pacman")
        || program == QStringLiteral("systemctl")
        || program == QStringLiteral("busctl")
        || program == QStringLiteral("firewall-cmd")
        || program == QStringLiteral("ufw")
        || program == QStringLiteral("nft")
        || program == QStringLiteral("timedatectl")
        || program == QStringLiteral("cupsctl")
        || program == QStringLiteral("cryptsetup")
        || program == QStringLiteral("flatpak")
        || program == QStringLiteral("bluetoothctl")
        || program == QStringLiteral("getent")
        || program == QStringLiteral("resolvectl")
        || program == QStringLiteral("powerprofilesctl")
        || program == QStringLiteral("efibootmgr")
        || program == QStringLiteral("snapper")
        || program == QStringLiteral("secret-tool")
        || program == QStringLiteral("timeshift")
        || program == QStringLiteral("kscreen-doctor")
        || program == QStringLiteral("brightnessctl")
        || program == QStringLiteral("parecord")
        || program == QStringLiteral("fwupdmgr")
        || program == QStringLiteral("wayvnc")
        || program == QStringLiteral("geoclue-where-am-i")
        || program == QStringLiteral("pactl")
        || program == QStringLiteral("wpctl")
        || program == QStringLiteral("parec")
        || program == QStringLiteral("pkill")
        || program == QStringLiteral("lpstat")
        || program == QStringLiteral("lpoptions")
        || program == QStringLiteral("upower")
        || program == QStringLiteral("testparm")
        || program == QStringLiteral("ss")
        || program == QStringLiteral("orca")
        || program == QStringLiteral("spd-say")
        || program == QStringLiteral("espeak-ng")
        || program == QStringLiteral("espeak")
        || program == QStringLiteral("xdg-open")
        || program == QStringLiteral("whisper-cli")
        || program == QStringLiteral("notify-send")
        || program == QStringLiteral("eviacam")
        || program == QStringLiteral("glass-help")
        || program == QStringLiteral("glass-passwords")
        || program == QStringLiteral("kwalletmanager6")
        || program == QStringLiteral("kwalletmanager5")
        || program == QStringLiteral("seahorse")
        || program == QStringLiteral("gnome-secrets")
        || program == QStringLiteral("balooctl6")
        || program == QStringLiteral("balooctl")
        || program == QStringLiteral("glass-installer")
        || program == QStringLiteral("kcmshell6")
        || program == QStringLiteral("systemsettings")
        || program == QStringLiteral("gnome-control-center")
        || program == QStringLiteral("bluedevil-wizard")
        || program == QStringLiteral("glass-settings")
        || program == QStringLiteral("partitionmanager")
        || program == QStringLiteral("gparted")
        || program == QStringLiteral("avahi-browse")
        || program == QStringLiteral("pgrep")
        || program == QStringLiteral("id")
        || program == QStringLiteral("ip")
        || program == QStringLiteral("net")
        || program == QStringLiteral("xdg-mime")
        || program == QStringLiteral("xdg-settings")
        || program == QStringLiteral("pipewire")
        || program == QStringLiteral("kdeconnect-cli")
        || program == QStringLiteral("keyd")
        || program == QStringLiteral("vdirsyncer")
        || program == QStringLiteral("uxplay");
}
static bool exeIsHarnessFake(const QString& exe) {
    return exe.startsWith(QStringLiteral("/tmp/"))
        || exe.startsWith(QStringLiteral("/var/tmp/"))
        || exe.startsWith(QStringLiteral("/dev/shm/"));
}
// Security batch87: flatpak env-redirect strip (mirrors
// batch86 Store stripFlatpakRedirect). trustedToolEnv kept
// FLATPAK_*/XDG_DATA_HOME/HOME, so a planted session redirect
// (user manager environment.d import, dbus activation) steered
// the Privacy permission ledger (flatpak permission-list/set/
// reset) at an attacker-prepared installation/permission
// store -- the pane would show/edit a fake ledger while the
// portal kept using the real one. Applied only when the
// launched exe is flatpak, so other trusted tools keep their
// session env. Tradeoff (batch83/84/86 class): a custom
// XDG_DATA_HOME/FLATPAK_USER_DIR installation is ignored here.
static void stripSettingsFlatpakRedirect(
        QProcessEnvironment& env) {
    for (const char* key : {"FLATPAK_USER_DIR",
                            "FLATPAK_SYSTEM_DIR",
                            "FLATPAK_CONFIG_DIR",
                            "FLATPAK_RUN_DIR",
                            "FLATPAK_SYSTEM_CACHE_DIR",
                            "XDG_DATA_HOME"})
        env.remove(QLatin1String(key));
    if (const passwd* pw = getpwuid(getuid());
        pw && pw->pw_dir && pw->pw_dir[0])
        env.insert(QStringLiteral("HOME"),
                   QString::fromUtf8(pw->pw_dir));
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
static bool displaySocketExists95(const QString& path) {
    struct stat st;
    return ::stat(path.toUtf8().constData(), &st) == 0
        && S_ISSOCK(st.st_mode);
}
static bool allDigits95(const QString& s) {
    if (s.isEmpty()) return false;
    for (const QChar c : s)
        if (!c.isDigit()) return false;
    return true;
}
static QString canonicalRuntimeDir95() {
    return QStringLiteral("/run/user/")
        + QString::number(::getuid());
}
static QString validatedWaylandDisplay95(const QString& v) {
    const QString prefix = QStringLiteral("wayland-");
    if (!v.startsWith(prefix)
        || !allDigits95(v.mid(prefix.size())))
        return QString();
    return displaySocketExists95(canonicalRuntimeDir95()
                                 + QLatin1Char('/') + v)
        ? v : QString();
}
static QString validatedDisplay95(const QString& v) {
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
static QString validatedXauthority95(const QString& v) {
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
static void insertValidatedDisplayEnv95(QProcessEnvironment& env) {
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
static void sanitizeXdgDirs(QProcessEnvironment& env) {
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
static QProcessEnvironment trustedToolEnv(const QString& exe) {
    QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys())
        if (key.startsWith(QStringLiteral("LD_"))
            || key.startsWith(QStringLiteral("DYLD_")))
            env.remove(key);
    // Security batch96: LOCPATH/NLSPATH join the scrub list
    // (batch96 shell list) -- glibc setlocale()/catgets()
    // load locale archives/message catalogs from those
    // dirs, so a planted user-writable path would steer
    // locale/catalog parsing inside trusted launches.
    // LANG/LC_ALL stay (name only; i18n).
    // Security batch99: BROWSER joins the scrub list
    // (batch99 shell list) -- xdg-open execs $BROWSER
    // as a command for URLs, so a planted value would
    // steer trusted URL opens to an arbitrary command.
    // Default-browser choice unaffected: unset BROWSER
    // falls back to the mimeapps.list handler.
    // Security batch100: AT_SPI_BUS_ADDRESS and
    // SPEECHD_ADDRESS/HOST/PORT join the scrub list
    // (batch100 shell list) -- orca/spd-say are trusted
    // launches carrying screen/notification/selected
    // text; a planted a11y-bus or speech-server address
    // would steer that text to a fake registry/server.
    // Unset, both use session defaults.
    // Security batch101 (shell list): LOCPATH/NLSPATH join the scrub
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
    // Security batch102 (shell list): GCONV_PATH/CHARSETALIASDIR join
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
    // Security batch74: Qt plugin/QML import paths and
    // GLIBC_TUNABLES join the scrub list (batch73 shell
    // list). Session scripts unset them at login, but a
    // value reaching this app's env afterwards (user
    // manager environment.d import, dbus activation) must
    // not ride into trusted launches -- a user-writable
    // QT_PLUGIN_PATH/QML2_IMPORT_PATH shadows packaged Qt
    // plugins/QML imports inside the launched app.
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
                            "CHECKUPDATES_DB", "CHECKUPDATES_DIFF",
                            // Security batch88: planted
                            // system-bus redirect must not
                            // steer timedatectl/systemctl/
                            // nmcli/bluetoothctl and friends
                            // at a fake bus; unset falls
                            // back to the fixed system
                            // socket. Session-bus address
                            // is legit per-session, kept.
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
    if (exe == QStringLiteral("flatpak")
        || exe.endsWith(QStringLiteral("/flatpak")))
        stripSettingsFlatpakRedirect(env);
    insertValidatedDisplayEnv95(env);
    sanitizeXdgDirs(env);
    env.insert(QStringLiteral("PATH"),
               exeIsHarnessFake(exe)
                   ? kTrustedPath + QLatin1Char(':')
                         + qEnvironmentVariable("PATH")
                   : kTrustedPath);
    pinSessionBusEnv(env);
    return env;
}
// Detached launch with the scrubbed trusted env (batch54):
// The static QProcess detached launch inherits the full session
// env, so LD_PRELOAD/BASH_ENV rode into orca/eviacam/xdg-open/
// glass-help and friends. Session env (display/bus) is kept by
// trustedToolEnv; loader/shell hooks and PATH are not.
static bool startTrustedDetached(const QString& exe,
                                 const QStringList& args) {
    if (exe.isEmpty()) return false;
    QProcess p;
    p.setProcessEnvironment(trustedToolEnv(exe));
    p.setProgram(exe);
    p.setArguments(args);
    qint64 pid = 0;
    return p.startDetached(&pid);
}

// Root-install without a user-writable staging file (TOCTOU) --
// mirrors SettingsBackend's kRootInstallFn: content travels as an
// argv value into the pkexec shell, which writes a root-owned
// mktemp sibling in the destination directory, chmods, and
// renames atomically. The old predictable cache path could be
// swapped/symlinked by any same-user process between the write
// and the administrator prompt (systemd units included).
static const QString kRootInstallFn = QStringLiteral(
    "vi(){ d=$1; m=$2; c=$3; mkdir -p \"$(dirname \"$d\")\" "
    "|| return 1; t=$(mktemp \"$d.vision.XXXXXX\") || return 1; "
    "printf %s \"$c\" > \"$t\" && chmod \"$m\" \"$t\" "
    "&& mv -f \"$t\" \"$d\" || { rm -f \"$t\"; return 1; }; }; ");


// --- live wait (Dec 23 Settings freeze, Pratik: "turned on the
// fre settings and the shell crashed") ---------------------------
// runCapture/runTool used QProcess::waitForFinished on the GUI
// thread: every pkexec admin toggle (firewall block-all, Family
// sharing, backup, timezone, ...) froze Settings solid for the
// whole password prompt -- up to 120 s, input-dead, no paint --
// and queued clicks then fired more prompts back to back. The
// shell never crashed; Settings looked crashed. Wait on a nested
// event loop instead: painting stays live while the tool (or
// the auth dialog, a separate process) runs. User input is
// EXCLUDED from the nested loop: Dec 23 VM proof showed a
// navigation click processed mid-wait destroying the QML
// delegate whose onToggled handler was on the stack -- Qt
// fatals ("Object destroyed while one of its QML signal
// handlers is in progress", SIGABRT). Clicks queue and land
// after the wait; the auth dialog stays fully usable.
// Depth-capped so timer-driven
// refresh probes re-entering during a long auth wait cannot
// recurse without bound; past the cap the short probe falls
// back to a plain bounded wait. Worker threads (readAll
// snapshot) keep the plain wait -- no event loop there.
static bool waitProcessLive(QProcess& proc, int timeoutMs) {
    if (proc.state() == QProcess::NotRunning) return true;
    static thread_local int depth = 0;
    QCoreApplication* app = QCoreApplication::instance();
    if (!app || depth >= 3
        || QThread::currentThread() != app->thread())
        return proc.waitForFinished(timeoutMs);
    ++depth;
    QEventLoop loop;
    QTimer timer;
    timer.setSingleShot(true);
    QObject::connect(&timer, &QTimer::timeout, &loop,
                     &QEventLoop::quit);
    QObject::connect(&proc, &QProcess::finished, &loop,
                     &QEventLoop::quit);
    QObject::connect(&proc, &QProcess::errorOccurred, &loop,
                     [&loop](QProcess::ProcessError e) {
                         if (e == QProcess::FailedToStart)
                             loop.quit();
                     });
    timer.start(qMax(timeoutMs, 0));
    loop.exec(QEventLoop::ExcludeUserInputEvents);
    --depth;
    return proc.state() == QProcess::NotRunning;
}
// One administrator prompt at a time: with input live during a
// prompt, a second admin toggle must not queue a second pkexec
// behind the first (the Dec 23 VM queue of surprise prompts).
// It fails honestly and its toggle reverts; retry after the
// open prompt is answered or cancelled.
static bool& adminPromptInFlight() {
    return GlassWallpaper::adminPromptInFlight();
}
struct AdminPromptGuard {
    bool held = false;
    explicit AdminPromptGuard(bool privileged) {
        if (privileged && !adminPromptInFlight()) {
            adminPromptInFlight() = true;
            held = true;
        }
    }
    ~AdminPromptGuard() {
        if (held) adminPromptInFlight() = false;
    }
    AdminPromptGuard(const AdminPromptGuard&) = delete;
    AdminPromptGuard& operator=(const AdminPromptGuard&) = delete;
};
static const char* kAdminBusyText =
    "Another administrator approval is already waiting — "
    "answer or cancel that prompt first, then try again.";

// Run a tool capturing stdout and stderr separately (the read-only
// secret-service / Wi-Fi / firewall probes below need stdout even
// when the tool also warns on stderr). False on timeout/non-zero.
static bool runCapture(const QString& program, const QStringList& args,
                       QString& out, QString& err,
                       int timeoutMs = 4000) {
    // Batch54: every runner program is trusted-only now (the
    // list above documents the classes; no PATH fallback for
    // any of them, /bin/sh and resolved absolute paths included).
    Q_UNUSED(trustedOnlyTool(program))
    const bool trustedOnly = true;
    const bool privileged =
        program == QStringLiteral("pkexec");
    if (privileged && adminPromptInFlight()) {
        err = QObject::tr(kAdminBusyText);
        return false;
    }
    AdminPromptGuard adminGuard(privileged);
    QString exe = trustedExe(program);
    QStringList runArgs = args;
    QProcess p;
    if (trustedOnly && exe.isEmpty()) {
        err = QObject::tr("%1 was not found in a trusted system "
                          "directory, so this was not attempted.")
                  .arg(program);
        return false;
    }
    if (trustedOnly)
        p.setProcessEnvironment(trustedToolEnv(exe));
    if (program == QStringLiteral("pkexec")) {
        if (!hardenPkexec(exe, runArgs)) {
            err = QObject::tr("pkexec or the administrator tool "
                "it would run was not found in a trusted system "
                "directory, so this change was not attempted.");
            return false;
        }
        p.setProcessEnvironment(sanitizedPkexecEnv());
    }
    p.start(exe, runArgs);
    if (!waitProcessLive(p, timeoutMs)) {
        err = QObject::tr("%1 did not finish.").arg(program);
        p.kill();
        waitProcessLive(p, 3000);
        return false;
    }
    out = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
    err = QString::fromUtf8(p.readAllStandardError()).trimmed();
    return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}
// runCapture with stdin bytes (profile content: too large for an
// argv value, and root must never re-open the validated file by
// its user-writable pathname -- swap between validation and the
// pkexec prompt would install unvalidated content).
static bool runCaptureStdin(const QString& program,
                            const QStringList& args,
                            const QByteArray& stdinData,
                            QString& out, QString& err,
                            int timeoutMs = 4000) {
    // Batch54: every runner program is trusted-only now (the
    // list above documents the classes; no PATH fallback for
    // any of them, /bin/sh and resolved absolute paths included).
    Q_UNUSED(trustedOnlyTool(program))
    const bool trustedOnly = true;
    const bool privileged =
        program == QStringLiteral("pkexec");
    if (privileged && adminPromptInFlight()) {
        err = QObject::tr(kAdminBusyText);
        return false;
    }
    AdminPromptGuard adminGuard(privileged);
    QString exe = trustedExe(program);
    QStringList runArgs = args;
    QProcess p;
    if (trustedOnly && exe.isEmpty()) {
        err = QObject::tr("%1 was not found in a trusted system "
                          "directory, so this was not attempted.")
                  .arg(program);
        return false;
    }
    if (trustedOnly)
        p.setProcessEnvironment(trustedToolEnv(exe));
    if (program == QStringLiteral("pkexec")) {
        if (!hardenPkexec(exe, runArgs)) {
            err = QObject::tr("pkexec or the administrator tool "
                "it would run was not found in a trusted system "
                "directory, so this change was not attempted.");
            return false;
        }
        p.setProcessEnvironment(sanitizedPkexecEnv());
    }
    p.start(exe, runArgs);
    p.write(stdinData);
    p.closeWriteChannel();
    if (!waitProcessLive(p, timeoutMs)) {
        err = QObject::tr("%1 did not finish.").arg(program);
        p.kill();
        waitProcessLive(p, 3000);
        return false;
    }
    out = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
    err = QString::fromUtf8(p.readAllStandardError()).trimmed();
    return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}

// Backend batch79: pkexec exit + settle re-read (file /
// is-enabled / default zone) read clean when the timer or
// firewall died at once -- batch74-78 class, personal-input
// lanes. On is clean only when is-active says active;
// unknown is could-not-be-confirmed, never clean. Empty
// return = verified running.
static QString verifySystemUnitRunning(const QString& unit,
                                       const QString& label) {
    QString out, err;
    runCapture(QStringLiteral("systemctl"),
               {QStringLiteral("is-active"), unit}, out, err,
               8000);
    const QString word = out.trimmed();
    const bool known =
        word == QStringLiteral("active")
        || word == QStringLiteral("inactive")
        || word == QStringLiteral("failed")
        || word == QStringLiteral("activating")
        || word == QStringLiteral("deactivating");
    if (!known)
        return QObject::tr(
            "%1 was turned on, but whether it is running "
            "could not be confirmed.").arg(label);
    if (word != QStringLiteral("active"))
        return QObject::tr(
            "%1 was turned on, but it did not stay running, "
            "so it may not take effect until you restart.")
            .arg(label);
    return QString();
}

using InputDevice =
    GlassSettingsProcInput::SettingsInputDevice;
static QVector<InputDevice> inputDevices() {
    return GlassSettingsProcInput::settingsInputDevices();
}
static QString kcmPath() {
    return configDir() + QStringLiteral("/kcminputrc");
}
static QString kwinPath() {
    return configDir() + QStringLiteral("/kwinrc");
}
static bool writeDeviceValue(bool touchpad, const QString& key,
                             const QString& value, QString& error) {
    bool any = false;
    for (const InputDevice& d : inputDevices()) {
        if (d.touchpad != touchpad) continue;
        any = true;
        if (!iniSet(kcmPath(), d.section, key, value, error))
            return false;
    }
    if (!any) {
        error = touchpad
            ? QObject::tr("No trackpad was found on this computer, "
                          "so there is nothing to apply this to.")
            : QObject::tr("No mouse was found on this computer, so "
                          "there is nothing to apply this to.");
        return false;
    }
    return true;
}
static QString deviceValue(bool touchpad, const QString& key,
                           const QString& fallback) {
    for (const InputDevice& d : inputDevices()) {
        if (d.touchpad != touchpad) continue;
        const QString v = iniGet(kcmPath(), d.section, key, QString());
        if (!v.isEmpty()) return v;
    }
    return fallback;
}

// KDE Connect paired devices: subdirs of ~/.config/kdeconnect
// carrying a device config or its pairing certificate. Anything
// else in that folder is not a device and is left alone.
static QStringList kdeConnectDeviceDirs() {
    QDir root(configDir() + QStringLiteral("/kdeconnect"));
    QStringList out;
    for (const QString& name :
         root.entryList(QDir::Dirs | QDir::NoDotAndDotDot,
                        QDir::Name)) {
        const QString dir = root.filePath(name);
        if (QFile::exists(dir + QStringLiteral("/config"))
            || QFile::exists(dir
                             + QStringLiteral("/certificate.pem")))
            out << dir;
    }
    return out;
}
// Aggregate plugin state: on when any paired device has it on;
// an absent key is enabled (KDE Connect's default), and no paired
// device reads off.
static bool kdeConnectPluginEnabled(const QString& pluginKey) {
    for (const QString& dir : kdeConnectDeviceDirs())
        if (asBool(iniGet(dir + QStringLiteral("/config"),
                          QStringLiteral("Plugins"), pluginKey,
                          QString()),
                   true))
            return true;
    return false;
}

static_assert(!std::is_default_constructible_v<PersonalInputBackend>,
              "QML must use the deferred PersonalInput factory");
PersonalInputBackend::PersonalInputBackend(QObject* parent)
    : QObject(parent) {
    readAll();
}
PersonalInputBackend::PersonalInputBackend(DeferInitialRead)
    : QObject(nullptr) {
    // First paint first: probe on the refresh worker thread.
    QTimer::singleShot(0, this, [this] { refresh(); });
}
PersonalInputBackend* PersonalInputBackend::create(
        QQmlEngine* engine, QJSEngine* scriptEngine) {
    Q_UNUSED(engine)
    Q_UNUSED(scriptEngine)
    return new PersonalInputBackend(DeferInitialRead{});
}
void PersonalInputBackend::fail(const QString& message) {
    m_error = message;
    readAll();
    emit changed();
}
void PersonalInputBackend::refresh() {
    if (m_refreshInFlight) {
        m_refreshQueued = true;
        return;
    }
    m_refreshInFlight = true;
    const quint64 gen = m_stateGen;
    QPointer<PersonalInputBackend> self(this);
    std::thread([self, gen] {
        // Worker thread: ctor runs the synchronous readAll()
        // (subprocess probes) here, never on the UI thread.
        auto snap = std::make_unique<PersonalInputBackend>(nullptr);
        if (!self) return;
        QMetaObject::invokeMethod(
            self.data(),
            [self, gen, snap = std::move(snap)]() mutable {
                if (!self) return;
                self->m_refreshInFlight = false;
                if (self->m_stateGen == gen) {
                    self->copyStateFrom(*snap);
                    emit self->changed();
                }
                // else: a setter re-read landed while the
                // snapshot was taken; it is newer, keep it and
                // refresh again below.
                if (self->m_refreshQueued
                    || self->m_stateGen != gen) {
                    self->m_refreshQueued = false;
                    self->refresh();
                }
            },
            Qt::QueuedConnection);
    }).detach();
}
// Copy every readAll()-populated member from a worker snapshot.
// m_error/m_status are deliberately NOT copied: they belong to
// the live object's last setter/fail, a fresh snapshot has none.
// Keep this list in sync with the member declarations in the
// header (generated from them, Dec 20 2026).
void PersonalInputBackend::copyStateFrom(
    const PersonalInputBackend& other) {
    m_minimiseEffect = other.m_minimiseEffect;
    m_titlebarDoubleClick = other.m_titlebarDoubleClick;
    m_recentMax = other.m_recentMax;
    m_overviewShortcut = other.m_overviewShortcut;
    for (int i = 0; i < 4; ++i) m_hotCorners[i] = other.m_hotCorners[i];
    m_localeRegion = other.m_localeRegion;
    m_localeTemperature = other.m_localeTemperature;
    m_localeMeasurement = other.m_localeMeasurement;
    m_localeFirstDay = other.m_localeFirstDay;
    m_localeNumberFormat = other.m_localeNumberFormat;
    m_dictEnglish = other.m_dictEnglish;
    m_dictHindi = other.m_dictHindi;
    m_dictMarathi = other.m_dictMarathi;
    m_thesaurus = other.m_thesaurus;
    m_modifierControl = other.m_modifierControl;
    m_modifierOption = other.m_modifierOption;
    m_modifierCommand = other.m_modifierCommand;
    m_inputLayouts = other.m_inputLayouts;
    m_trackpadSecondary = other.m_trackpadSecondary;
    m_mouseSide = other.m_mouseSide;
    m_tiling = other.m_tiling;
    m_autoSwitchLayout = other.m_autoSwitchLayout;
    m_middleEmulation = other.m_middleEmulation;
    m_manageDefaultPrinter = other.m_manageDefaultPrinter;
    m_stickyKeys = other.m_stickyKeys;
    m_slowKeys = other.m_slowKeys;
    m_mouseKeys = other.m_mouseKeys;
    m_flashAlerts = other.m_flashAlerts;
    m_zoomEffect = other.m_zoomEffect;
    m_invertColours = other.m_invertColours;
    m_screenReader = other.m_screenReader;
    m_announceTime = other.m_announceTime;
    m_textHighlight = other.m_textHighlight;
    m_preferredLanguages = other.m_preferredLanguages;
    m_sharedFolders = other.m_sharedFolders;
    m_backgroundServices = other.m_backgroundServices;
    m_dragStyle = other.m_dragStyle;
    m_mouseDevices = other.m_mouseDevices;
    m_castTargets = other.m_castTargets;
    m_automationSummary = other.m_automationSummary;
    m_firewallBlockAll = other.m_firewallBlockAll;
    m_secretService = other.m_secretService;
    m_wifiProfiles = other.m_wifiProfiles;
    m_deletedPasswords = other.m_deletedPasswords;
    m_calendarSystem = other.m_calendarSystem;
    m_searchShortcut = other.m_searchShortcut;
    m_addedExtensions = other.m_addedExtensions;
    m_privateFolders = other.m_privateFolders;
    m_backupAuto = other.m_backupAuto;
    m_lastBackup = other.m_lastBackup;
    m_oldestBackup = other.m_oldestBackup;
    m_rootVolume = other.m_rootVolume;
    m_backupOnBattery = other.m_backupOnBattery;
    m_backupNotifyOldDeleted = other.m_backupNotifyOldDeleted;
    m_efiBootOptions = other.m_efiBootOptions;
    m_efiBootNext = other.m_efiBootNext;
    m_efiError = other.m_efiError;
    m_secretCollections = other.m_secretCollections;
    m_archiveUnused = other.m_archiveUnused;
    m_fnStandardKeys = other.m_fnStandardKeys;
    m_tiledMargins = other.m_tiledMargins;
    m_colourFilters = other.m_colourFilters;
    m_zoomFocusTracking = other.m_zoomFocusTracking;
    m_zoomScrollGesture = other.m_zoomScrollGesture;
    m_groupWindows = other.m_groupWindows;
    m_separateSpaces = other.m_separateSpaces;
    m_trackpadGuard = other.m_trackpadGuard;
    m_zoomStyle = other.m_zoomStyle;
    m_overviewGesture = other.m_overviewGesture;
    m_perAppRules = other.m_perAppRules;
    m_walletFill = other.m_walletFill;
    m_developerMode = other.m_developerMode;
    m_sharedClipboard = other.m_sharedClipboard;
    m_phoneNotifications = other.m_phoneNotifications;
    m_handoffShare = other.m_handoffShare;
    m_pairedDevices = other.m_pairedDevices;
    m_appExpose = other.m_appExpose;
    m_showWindowsMode = other.m_showWindowsMode;
    m_regulatoryInfo = other.m_regulatoryInfo;
    m_translationLanguages = other.m_translationLanguages;
    m_zoomStep = other.m_zoomStep;
    m_preferTabs = other.m_preferTabs;
    m_closeWindowsOnQuit = other.m_closeWindowsOnQuit;
    m_switchToSpace = other.m_switchToSpace;
    m_autoTimeZone = other.m_autoTimeZone;
    m_deviceProfiles = other.m_deviceProfiles;
    m_enrolmentStatus = other.m_enrolmentStatus;
    m_managedBy = other.m_managedBy;
    m_snapshotOptions = other.m_snapshotOptions;
    m_snapshotRestore = other.m_snapshotRestore;
    m_accountSummary = other.m_accountSummary;
    m_warrantyCoverage = other.m_warrantyCoverage;
    m_warrantyRemind = other.m_warrantyRemind;
    m_airplayReceiver = other.m_airplayReceiver;
    m_airplayAllow = other.m_airplayAllow;
    m_verificationCodes = other.m_verificationCodes;
    m_targetDiskMode = other.m_targetDiskMode;
    m_warrantyCheck = other.m_warrantyCheck;
    m_warrantyRepair = other.m_warrantyRepair;
    m_autofillSummary = other.m_autofillSummary;
    m_passwordSharing = other.m_passwordSharing;
    m_accessibilityShortcut = other.m_accessibilityShortcut;
    m_airplayRequirePin = other.m_airplayRequirePin;
    m_headphoneAccommodations = other.m_headphoneAccommodations;
    m_screenTimeShare = other.m_screenTimeShare;
    m_liveCaptions = other.m_liveCaptions;
    m_headPointer = other.m_headPointer;
    m_autofillCards = other.m_autofillCards;
    m_diagnosticsReport = other.m_diagnosticsReport;
    m_familyLocationSharing = other.m_familyLocationSharing;
    m_autofillPasskeys = other.m_autofillPasskeys;
    m_familyPurchaseSharing = other.m_familyPurchaseSharing;
    m_familySubscriptionSharing = other.m_familySubscriptionSharing;
    m_fnKeyAction = other.m_fnKeyAction;
    m_backupExcludeFolders = other.m_backupExcludeFolders;
}

static QString cornerLabel(const QString& value) {
    if (value.isEmpty() || value == QStringLiteral("None"))
        return QStringLiteral("—");
    // Mission Control replaced stock Overview (Dec 23 2026);
    // the legacy border value reads as Mission Control.
    if (value == QStringLiteral("MissionControl")
        || value == QStringLiteral("Overview"))
        return QStringLiteral("Mission Control");
    if (value == QStringLiteral("KRunner")
        || value == QStringLiteral("ApplicationLauncher"))
        return QStringLiteral("Search");
    if (value == QStringLiteral("ShowDesktop"))
        return QStringLiteral("Desktop");
    if (value == QStringLiteral("LockScreen"))
        return QStringLiteral("Lock Screen");
    return value; // unknown KWin action, shown verbatim
}
static QString cornerValue(const QString& label) {
    if (label == QStringLiteral("Mission Control")
        || label == QStringLiteral("Overview"))
        return QStringLiteral("MissionControl");
    if (label == QStringLiteral("Search")) return QStringLiteral("KRunner");
    if (label == QStringLiteral("Desktop")) return QStringLiteral("ShowDesktop");
    if (label == QStringLiteral("Lock Screen")) return QStringLiteral("LockScreen");
    return QStringLiteral("None");
}
static QString localeOf(const QString& key) {
    return iniGet(configDir() + QStringLiteral("/plasma-localerc"),
                  QStringLiteral("Formats"), key, QString());
}

// Baloo exclude list: baloofilerc [General] "exclude folders"
// (KConfig may store it as "exclude folders[$e]" with $HOME
// expansion). Returns the raw entries; keyName reports which
// spelling the file uses so writes preserve it.
static QStringList balooExcludeList(QString* keyName = nullptr) {
    const QMap<QString, QString> general = iniSection(
        configDir() + QStringLiteral("/baloofilerc"),
        QStringLiteral("General"));
    for (auto it = general.constBegin(); it != general.constEnd();
         ++it) {
        if (!it.key().startsWith(QStringLiteral("exclude folders")))
            continue;
        if (keyName) *keyName = it.key();
        return it.value().split(QLatin1Char(','), Qt::SkipEmptyParts);
    }
    if (keyName) *keyName = QStringLiteral("exclude folders");
    return {};
}
static QString expandHome(QString path) {
    if (path == QStringLiteral("$HOME"))
        return QDir::homePath();
    if (path.startsWith(QStringLiteral("$HOME/")))
        path.replace(0, 5, QDir::homePath());
    while (path.size() > 1 && path.endsWith(QLatin1Char('/')))
        path.chop(1);
    return path;
}


// Test-root gate (S2): GLASS_SETTINGS_*_ROOT hooks exist so the
// fake-tool harnesses can point system trees (/etc, /sys, /proc,
// /var, /dev, /usr/share) at fixtures. Honoured ONLY under the
// real account home (getpwuid, never $HOME) or a temp dir
// (/tmp, /var/tmp, /dev/shm) -- anywhere else the environment
// could steer privileged writes (pkexec installs, chpasswd
// targets, SDDM autologin) at an attacker-chosen tree, so the
// system path wins. Symlinks are resolved through the deepest
// existing ancestor so a link under home/temp cannot escape.
static QString gatedTestRoot(const char* envName,
                             const QString& systemPath) {
    // Security batch561: fixture roots are harness-only. A
    // leaked session env must not redirect Settings reads/
    // writes (pacman.conf, crypttab, passwd, systemd units)
    // to a user-writable tree in production; the temp/home
    // allowance below only applies under the explicit
    // GLASS_SETTINGS_TEST_HARNESS=1 opt-in, like trustedExe.
    if (qEnvironmentVariable("GLASS_SETTINGS_TEST_HARNESS")
        != QStringLiteral("1"))
        return systemPath;
    const QString env = qEnvironmentVariable(envName);
    if (env.isEmpty() || !env.startsWith(QLatin1Char('/')))
        return systemPath;
    QString resolved = QDir::cleanPath(env);
    QString tail;
    while (!QFileInfo::exists(resolved)) {
        const int slash = resolved.lastIndexOf(QLatin1Char('/'));
        if (slash <= 0) return systemPath;
        tail = resolved.mid(slash) + tail;
        resolved = resolved.left(slash);
    }
    const QString canon = QFileInfo(resolved).canonicalFilePath();
    if (canon.isEmpty()) return systemPath;
    resolved = QDir::cleanPath(canon + tail);
    QStringList allowed{QStringLiteral("/tmp"),
                        QStringLiteral("/var/tmp"),
                        QStringLiteral("/dev/shm")};
    if (const passwd* pw = getpwuid(getuid());
        pw && pw->pw_dir && pw->pw_dir[0])
        allowed.append(QDir::cleanPath(
            QString::fromUtf8(pw->pw_dir)));
    for (const QString& base : allowed)
        if (resolved == base
            || resolved.startsWith(base + QLatin1Char('/')))
            return resolved;
    return systemPath;
}

static QString etcRoot() {
    return gatedTestRoot("GLASS_SETTINGS_ETC_ROOT",
                         QStringLiteral("/etc"));
}
static QString sysRoot() {
    return gatedTestRoot("GLASS_SETTINGS_SYS_ROOT",
                         QStringLiteral("/sys"));
}
struct SnapshotList {
    bool ok = false;
    QString error;
    QVector<QPair<int, QString>> snaps; // number, date text
};
static SnapshotList snapperSnapshots() {
    SnapshotList result;
    const QString snapper =
        trustedExe(QStringLiteral("snapper"));
    if (snapper.isEmpty()) {
        result.error = QObject::tr("Snapper not installed");
        return result;
    }
    QString out, err;
    if (!runCapture(snapper,
                    {QStringLiteral("--csvout"),
                     QStringLiteral("-c"), QStringLiteral("root"),
                     QStringLiteral("list")},
                    out, err, 10000)) {
        result.error = (err.isEmpty() ? out : err)
                           .section(QLatin1Char('\n'), 0, 0)
                           .left(120);
        if (result.error.isEmpty())
            result.error = QObject::tr("snapper list failed");
        return result;
    }
    result.ok = true;
    for (const QString& line :
         out.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        // csvout columns: type,number,pre-number,date,user,...
        const QStringList cols = line.split(QLatin1Char(','));
        if (cols.size() < 4) continue;
        bool numeric = false;
        const int number = cols.at(1).trimmed().toInt(&numeric);
        if (!numeric || number <= 0) continue; // header / current
        result.snaps.append({number, cols.at(3).trimmed()});
    }
    return result;
}

// glass-backup.service is generated here (never hand-edited
// state): the on-battery policy is its ExecCondition plus a
// marker comment Settings reads back. $$ is systemd's escape
// for a literal $ in unit files. The condition passes when a
// Mains supply is online or no battery exists (desktops, VMs);
// on battery alone it exits 1, which systemd treats as
// "condition not met, skip" -- the timer simply tries again
// next hour/day. sysRoot() is baked in so the harness can run
// the exact condition against a fake power_supply tree.
static QString backupServicePath() {
    return etcRoot()
        + QStringLiteral("/systemd/system/glass-backup.service");
}
static QString backupServiceContent(bool onBattery) {
    QString snapper =
        trustedExe(QStringLiteral("snapper"));
    if (snapper.isEmpty())
        snapper = QStringLiteral("/usr/bin/snapper");
    QString content = QStringLiteral(
        "[Unit]\nDescription=Vision automatic snapshot\n"
        "# vision-backup-on-battery: %1\n\n"
        "[Service]\nType=oneshot\n")
        .arg(onBattery ? QStringLiteral("yes")
                       : QStringLiteral("no"));
    if (!onBattery)
        content += QStringLiteral(
            "ExecCondition=/bin/sh -c \"b=0; "
            "for d in %1/class/power_supply/*; do "
            "t=$$(cat $$d/type 2>/dev/null); "
            "[ \\\"$$t\\\" = Mains ] && "
            "[ \\\"$$(cat $$d/online 2>/dev/null)\\\" = 1 ] "
            "&& exit 0; "
            "[ \\\"$$t\\\" = Battery ] && b=1; "
            "done; [ $$b = 0 ]\"\n")
            .arg(sysRoot());
    content += QStringLiteral(
        "ExecStart=%1 -c root create --description "
        "'Vision automatic backup'\n").arg(snapper);
    return content;
}
// Read-back of the on-battery policy. A service written before
// this row was wired has no marker and no condition, so it
// really does back up on battery: report that, never the
// default. No service at all = the macOS default (off), which
// setBackupAuto then writes into the service it installs.
static bool backupOnBatteryFromDisk() {
    QFile f(backupServicePath());
    if (!f.open(QIODevice::ReadOnly)) return false;
    const QString content = QString::fromUtf8(f.readAll());
    if (content.contains(
            QStringLiteral("# vision-backup-on-battery: yes")))
        return true;
    if (content.contains(
            QStringLiteral("# vision-backup-on-battery: no")))
        return false;
    return true; // legacy service: no condition, runs on battery
}
static QString backupWatchUnit(const QString& ext) {
    return configDir()
        + QStringLiteral("/systemd/user/glass-backup-watch.")
        + ext;
}
static QString backupWatchScriptPath() {
    QString data = qEnvironmentVariable("XDG_DATA_HOME");
    if (data.isEmpty())
        data = QDir::homePath() + QStringLiteral("/.local/share");
    const QString dir = data + QStringLiteral("/vision-os");
    QDir().mkpath(dir);
    return dir + QStringLiteral("/glass-backup-watch.sh");
}

// Organisation named by a profile file, from the plist
// PayloadOrganization value (empty when unnamed/unreadable).
static QString profileOrganisation(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    const QString text = QString::fromUtf8(f.read(1024 * 1024));
    static const QRegularExpression re(QStringLiteral(
        "PayloadOrganization</key>\\s*<string>([^<]+)</string>"));
    return re.match(text).captured(1).trimmed();
}

// --- Internet Accounts + Warranty ---------------------------------
// App-data folders of the Glass apps (org GlassOS), the same
// convention the Deleted-passwords count above uses.
static QString appDataFile(const QString& app, const QString& name) {
    return QStandardPaths::writableLocation(
               QStandardPaths::GenericDataLocation)
        + QStringLiteral("/GlassOS/") + app + QLatin1Char('/') + name;
}
static QJsonDocument readJsonFile(const QString& path, bool& exists) {
    QFile f(path);
    exists = f.exists();
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll());
}
static bool writeJsonFile(const QString& path,
                          const QJsonDocument& doc, QString& error) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QSaveFile f(path);
    const QByteArray bytes = doc.toJson();
    if (!f.open(QIODevice::WriteOnly)
        || f.write(bytes) != bytes.size() || !f.commit()) {
        error = QObject::tr("Could not write %1: %2")
                    .arg(path, f.errorString());
        return false;
    }
    return true;
}
// Mail account as Glass Mail stores it: account.json is a list
// whose first entry is {name, email, imap, smtp}.
static QVariantMap mailAccount() {
    bool exists = false;
    const QJsonDocument doc = readJsonFile(
        appDataFile(QStringLiteral("glass-mail"),
                    QStringLiteral("account.json")), exists);
    if (!doc.isArray() || doc.array().isEmpty()) return {};
    return doc.array().first().toObject().toVariantMap();
}
// Calendar account as Glass Calendar stores it: caldav.json
// {account:{server,user,email}, calendars, tombstones, lastSync}.
static QVariantMap calendarAccount() {
    bool exists = false;
    const QJsonDocument doc = readJsonFile(
        appDataFile(QStringLiteral("glass-calendar"),
                    QStringLiteral("caldav.json")), exists);
    if (!doc.isObject()) return {};
    return doc.object().value(QStringLiteral("account"))
        .toObject().toVariantMap();
}
static QString warrantyDir() {
    QString docs = QStandardPaths::writableLocation(
        QStandardPaths::DocumentsLocation);
    if (docs.isEmpty()) docs = QDir::homePath() + QStringLiteral("/Documents");
    return docs + QStringLiteral("/Vision Care");
}
// Newest proof-of-purchase file in the warranty folder (empty
// when none). The date in the name is the day it was added here.
static QFileInfo newestProof() {
    const QFileInfoList files = QDir(warrantyDir()).entryInfoList(
        {QStringLiteral("proof-of-purchase*")}, QDir::Files,
        QDir::Time);
    return files.isEmpty() ? QFileInfo() : files.first();
}
// Shared personalisation store (QSettings GlassOS/glass-ui, the
// file Backend.sharedGet/sharedSet and the shell watch).
// customize/<key> is where the Personal/Input pref rows write.
static QVariant sharedCustomize(const QString& key,
                                const QVariant& fallback) {
    return QSettings(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-ui"))
        .value(QStringLiteral("customize/") + key, fallback);
}
static void sharedCustomizeSet(const QString& key,
                               const QVariant& value) {
    QSettings shared(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-ui"));
    shared.setValue(QStringLiteral("customize/") + key, value);
    shared.sync();
}
// Hot Corners > Require modifier key (shared customize/*):
// while on, the shell parks KWin's electric borders in
// customize/hot-corners-saved-<Corner> and fires them only
// with Option held on the desktop, so the corner rows read
// and write the parked labels, not the None in kwinrc.
static bool hotCornerModifierOn() {
    const QVariant v = sharedCustomize(
        QStringLiteral("hot-corners-require-modifier-key"),
        false);
    return v.toBool() || v.toString() == QStringLiteral("true");
}
// Password-manager picker value; the row's first option is the
// default until the user picks otherwise.
static QString autofillManager() {
    return sharedCustomize(QStringLiteral("autofill-manager"),
                           QStringLiteral("Glass Passwords"))
        .toString();
}
// DMI serial, same source and placeholder filtering as
// SettingsBackend::serialNumber (the warranty page's row).
static QString deviceSerial() {
    QFile f(sysRoot()
            + QStringLiteral("/class/dmi/id/product_serial"));
    const QString v = f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()).trimmed() : QString();
    if (v.isEmpty())
        return QObject::tr("serial not readable");
    const QString lower = v.toLower();
    if (lower.contains(QStringLiteral("to be filled"))
        || lower == QStringLiteral("none")
        || lower == QStringLiteral("not specified")
        || lower.contains(QStringLiteral("default string")))
        return QObject::tr("serial not reported by firmware");
    return QObject::tr("serial %1").arg(v);
}
static QString headphoneConfPath() {
    return configDir() + QStringLiteral(
        "/pipewire/pipewire.conf.d/99-vision-headphone.conf");
}
static QString screenTimeUnit(const QString& ext) {
    return configDir()
        + QStringLiteral("/systemd/user/glass-screen-time-share.")
        + ext;
}
static QString screenTimeScriptPath() {
    QString data = qEnvironmentVariable("XDG_DATA_HOME");
    if (data.isEmpty())
        data = QDir::homePath() + QStringLiteral("/.local/share");
    const QString dir = data + QStringLiteral("/vision-os");
    QDir().mkpath(dir);
    return dir + QStringLiteral("/glass-screen-time-share.sh");
}
static QString airplayUnitPath() {
    return configDir()
        + QStringLiteral("/systemd/user/glass-airplay.service");
}
static QString warrantyUnit(const QString& ext) {
    return configDir()
        + QStringLiteral("/systemd/user/glass-warranty-remind.")
        + ext;
}
static QString warrantyScriptPath() {
    QString data = qEnvironmentVariable("XDG_DATA_HOME");
    if (data.isEmpty())
        data = QDir::homePath() + QStringLiteral("/.local/share");
    const QString dir = data + QStringLiteral("/vision-os");
    QDir().mkpath(dir);
    return dir + QStringLiteral("/glass-warranty-remind.sh");
}

// --- Pending-reduction pass helpers (see header) ------------------
// User-unit paths + script paths for the rows wired in this pass.
// Scripts live beside the other vision-os helper scripts; unit
// files are the read-back store (enabled state from systemd).
static QString userUnit(const QString& name, const QString& ext) {
    return configDir() + QStringLiteral("/systemd/user/") + name
        + QLatin1Char('.') + ext;
}
// Batch109: a script path comes from XDG_DATA_HOME/home and
// may contain spaces; an unquoted ExecStart splits there, so
// the timer service can never run while the first direct run
// succeeds and the pane claims the row is on. Quote it for
// systemd and escape its expansions (%% literal %, $$
// literal $, \" and \\ inside the quoted string).
static QString systemdQuotedPath(QString path) {
    path.replace(QLatin1Char('\\'), QStringLiteral("\\\\"))
        .replace(QLatin1Char('"'), QStringLiteral("\\\""))
        .replace(QLatin1Char('%'), QStringLiteral("%%"))
        .replace(QLatin1Char('$'), QStringLiteral("$$"));
    return QLatin1Char('"') + path + QLatin1Char('"');
}
static QString visionScriptPath(const QString& name) {
    QString data = qEnvironmentVariable("XDG_DATA_HOME");
    if (data.isEmpty())
        data = QDir::homePath() + QStringLiteral("/.local/share");
    const QString dir = data + QStringLiteral("/vision-os");
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
static bool userUnitEnabled(const QString& unitFile,
                            const QString& unitName) {
    if (!QFile::exists(unitFile)) return false;
    QString out, err;
    return runCapture(QStringLiteral("systemctl"),
                      {QStringLiteral("--user"),
                       QStringLiteral("is-enabled"), unitName},
                      out, err, 3000)
        && out == QStringLiteral("enabled");
}
static QString devRoot() {
    return gatedTestRoot("GLASS_SETTINGS_DEV_ROOT",
                         QStringLiteral("/dev"));
}
static QString varRoot() {
    return gatedTestRoot("GLASS_SETTINGS_VAR_ROOT",
                         QStringLiteral("/var"));
}
// ggml model for whisper-cli, same places the shell dictation
// looks (read-only here; nothing is downloaded).
static QString whisperModel() {
    const QStringList dirs{
        QDir::homePath() + QStringLiteral("/.local/share/whisper"),
        QStringLiteral("/usr/share/whisper.cpp"),
        QStringLiteral("/usr/share/whisper")};
    for (const QString& dir : dirs) {
        const QStringList models = QDir(dir).entryList(
            {QStringLiteral("ggml-*.bin")}, QDir::Files, QDir::Name);
        if (!models.isEmpty()) return dir + QLatin1Char('/') + models.first();
    }
    return QString();
}
static QString headPointerAutostart() {
    return configDir()
        + QStringLiteral("/autostart/org.glassos.head-pointer.desktop");
}
// Browser profiles carrying a credit-card AutoFill switch:
// Firefox profile dirs (user.js wins over prefs.js) and
// Chromium/Chrome Preferences files. Absent pref = the
// browser's own default (on in both).
struct CardProfile {
    QString path; // user.js (Firefox) or Preferences (Chromium)
    bool firefox = false;
    bool on = true;
};
static QVector<CardProfile> cardProfiles() {
    QVector<CardProfile> out;
    const QDir ff(QDir::homePath() + QStringLiteral("/.mozilla/firefox"));
    for (const QString& name :
         ff.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Name)) {
        const QString dir = ff.filePath(name);
        if (!QFile::exists(dir + QStringLiteral("/prefs.js"))
            && !QFile::exists(dir + QStringLiteral("/user.js")))
            continue;
        bool on = true;
        static const QRegularExpression prefRe(QStringLiteral(
            "extensions\\.formautofill\\.creditCards\\.enabled"
            "\"\\s*,\\s*(true|false)"));
        for (const QString& file :
             {QStringLiteral("/prefs.js"), QStringLiteral("/user.js")}) {
            QFile f(dir + file);
            if (!f.open(QIODevice::ReadOnly)) continue;
            const auto m = prefRe.match(QString::fromUtf8(f.readAll()));
            if (m.hasMatch())
                on = m.captured(1) == QStringLiteral("true");
        }
        out.append({dir + QStringLiteral("/user.js"), true, on});
    }
    for (const QString& rel :
         {QStringLiteral("/.config/chromium/Default/Preferences"),
          QStringLiteral("/.config/google-chrome/Default/Preferences")}) {
        const QString path = QDir::homePath() + rel;
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) continue;
        const QJsonDocument doc = QJsonDocument::fromJson(f.readAll());
        if (!doc.isObject()) continue;
        const QJsonValue v = doc.object()
                                 .value(QStringLiteral("autofill"))
                                 .toObject()
                                 .value(QStringLiteral("credit_card_enabled"));
        out.append({path, false, !v.isBool() || v.toBool()});
    }
    return out;
}
static QString familyLocationDir() {
    // Identity from the uid, never $USER: this directory is
    // created/chowned through pkexec and read by other local
    // accounts, so a forged environment must not steer it into
    // another account's family folder.
    QString user;
    if (const passwd* pw = getpwuid(getuid());
        pw && pw->pw_name && pw->pw_name[0])
        user = QString::fromUtf8(pw->pw_name);
    if (user.isEmpty())
        user = QStringLiteral("uid%1").arg(
            static_cast<uint>(::getuid()));
    user.replace(QRegularExpression(QStringLiteral("[^A-Za-z0-9._-]")),
                 QStringLiteral("-"));
    return varRoot() + QStringLiteral("/lib/vision/family/") + user;
}
// Firefox profiles + their WebAuthn (passkey) switch:
// security.webauth.webauthn in prefs.js/user.js (user.js wins,
// absent = Firefox default on). Chromium has no equivalent
// profile switch, so passkeys are Firefox-only here.
struct PasskeyProfile { QString userJs; bool on = true; };
static QVector<PasskeyProfile> passkeyProfiles() {
    QVector<PasskeyProfile> out;
    const QDir ff(QDir::homePath()
                  + QStringLiteral("/.mozilla/firefox"));
    for (const QString& name :
         ff.entryList(QDir::Dirs | QDir::NoDotAndDotDot,
                      QDir::Name)) {
        const QString dir = ff.filePath(name);
        if (!QFile::exists(dir + QStringLiteral("/prefs.js"))
            && !QFile::exists(dir + QStringLiteral("/user.js")))
            continue;
        bool on = true;
        static const QRegularExpression prefRe(QStringLiteral(
            "security\\.webauth\\.webauthn\""
            "\\s*,\\s*(true|false)"));
        for (const QString& file :
             {QStringLiteral("/prefs.js"),
              QStringLiteral("/user.js")}) {
            QFile f(dir + file);
            if (!f.open(QIODevice::ReadOnly)) continue;
            const auto m = prefRe.match(
                QString::fromUtf8(f.readAll()));
            if (m.hasMatch())
                on = m.captured(1) == QStringLiteral("true");
        }
        out.append({dir + QStringLiteral("/user.js"), on});
    }
    return out;
}
// Managed keyd config for the fn modifier row. Only this file
// is ours; a user's own /etc/keyd/*.conf is never touched.
static QString fnKeydConfPath() {
    return etcRoot() + QStringLiteral("/keyd/vision-fn.conf");
}
static QString fnKeyActionRead() {
    QFile f(fnKeydConfPath());
    if (!f.open(QIODevice::ReadOnly))
        return QObject::tr("Function");
    static const QRegularExpression re(QStringLiteral(
        "^\\s*fn\\s*=\\s*(\\S+)"),
        QRegularExpression::MultilineOption);
    const auto m = re.match(QString::fromUtf8(f.readAll()));
    if (!m.hasMatch()) return QObject::tr("Function");
    if (m.captured(1) == QStringLiteral("leftcontrol"))
        return QObject::tr("Control");
    if (m.captured(1) == QStringLiteral("noop"))
        return QObject::tr("No Action");
    return QObject::tr("Function");
}
static QString geoclueWhereAmI() {
    QString exe = trustedExe(QStringLiteral("geoclue-where-am-i"));
    if (exe.isEmpty()
        && QFile::exists(QStringLiteral(
               "/usr/lib/geoclue-2.0/demos/where-am-i")))
        exe = QStringLiteral("/usr/lib/geoclue-2.0/demos/where-am-i");
    return exe;
}
static QString vdirsyncerConfigPath() {
    return configDir() + QStringLiteral("/vdirsyncer/config");
}
// Backend batch84: vdirsyncer config values are TOML basic
// strings. The email check allows quote/backslash and a URL
// path can carry them too, so interpolating either raw broke
// out of the string and corrupted (or steered) the config
// the hourly timer runs. Escape for the basic-string grammar.
static QString davConfigEscape(QString value) {
    value.replace(QLatin1Char('\\'), QStringLiteral("\\\\"));
    value.replace(QLatin1Char('"'), QStringLiteral("\\\""));
    value.replace(QLatin1Char('\n'), QStringLiteral("\\n"));
    value.replace(QLatin1Char('\r'), QStringLiteral("\\r"));
    value.replace(QLatin1Char('\t'), QStringLiteral("\\t"));
    return value;
}

void PersonalInputBackend::readAll() {
    ++m_stateGen;
    const QString kwin = kwinPath();
    const bool lamp = asBool(iniGet(kwin, QStringLiteral("Plugins"),
                                    QStringLiteral("magiclampEnabled"),
                                    QString()), false);
    const bool scale = asBool(iniGet(kwin, QStringLiteral("Plugins"),
                                     QStringLiteral("minimizeanimationEnabled"),
                                     QString()), true);
    m_minimiseEffect = lamp ? tr("Genie")
                            : scale ? tr("Scale") : tr("Scale");
    const QString dbl = iniGet(kwin, QStringLiteral("Windows"),
                               QStringLiteral("TitlebarDoubleClickCommand"),
                               QStringLiteral("Maximize"));
    m_titlebarDoubleClick = dbl == QStringLiteral("Maximize") ? tr("Zoom")
        : dbl == QStringLiteral("Minimize") ? tr("Minimise")
        : dbl == QStringLiteral("None") ? tr("Do Nothing") : dbl;
    m_tiling = asBool(iniGet(kwin, QStringLiteral("Windows"),
                             QStringLiteral("ElectricBorderTiling"),
                             QString()), true);
    m_recentMax = iniGet(configDir() + QStringLiteral("/kdeglobals"),
                         QStringLiteral("RecentDocuments"),
                         QStringLiteral("MaxEntries"),
                         QStringLiteral("10"));
    // Mission Control shortcut (our effect registers it;
    // stock Overview is disabled and its binding is dormant).
    const QString overview = iniGet(
        configDir() + QStringLiteral("/kglobalshortcutsrc"),
        QStringLiteral("kwin"),
        QStringLiteral("Mission Control"), QString());
    const QString binding = overview.section(QLatin1Char(','), 0, 0).trimmed();
    m_overviewShortcut = binding.isEmpty()
        ? tr("Meta+W (default)")
        : binding == QStringLiteral("none") ? tr("Not bound") : binding;
    static const char* corners[4] = {"TopLeft", "TopRight",
                                     "BottomLeft", "BottomRight"};
    for (int i = 0; i < 4; ++i) {
        const QString corner = QString::fromLatin1(corners[i]);
        QString value = iniGet(kwin,
                               QStringLiteral("ElectricBorders"),
                               corner, QString());
        if (hotCornerModifierOn()
            && (value.isEmpty()
                || value == QStringLiteral("None")))
            value = sharedCustomize(
                        QStringLiteral("hot-corners-saved-")
                            + corner,
                        QString())
                        .toString();
        // Mission Control corners live in the edge script's
        // config group (ElectricBorders stays None: the stock
        // enum cannot name a custom effect).
        if ((value.isEmpty()
             || value == QStringLiteral("None"))
            && iniGet(kwin,
                      QStringLiteral(
                          "Script-glass-mission-control-edges"),
                      corner, QString())
                   == QStringLiteral("MissionControl"))
            value = QStringLiteral("MissionControl");
        m_hotCorners[i] = cornerLabel(value);
    }

    const QString lang = localeOf(QStringLiteral("LANG"));
    m_localeRegion = lang.startsWith(QStringLiteral("en_IN")) ? tr("India")
        : lang.startsWith(QStringLiteral("en_US")) ? tr("United States")
        : lang.startsWith(QStringLiteral("en_GB")) ? tr("United Kingdom")
        : lang.isEmpty() ? tr("India") : lang;
    QString measure = localeOf(QStringLiteral("LC_MEASUREMENT"));
    if (measure.isEmpty()) measure = lang;
    m_localeTemperature = measure.startsWith(QStringLiteral("en_US"))
        ? QStringLiteral("°F") : QStringLiteral("°C");
    m_localeMeasurement = measure.startsWith(QStringLiteral("en_US"))
        ? tr("US") : measure.startsWith(QStringLiteral("en_GB"))
        ? tr("UK") : tr("Metric");
    QString numeric = localeOf(QStringLiteral("LC_NUMERIC"));
    if (numeric.isEmpty()) numeric = lang;
    m_localeNumberFormat = numeric.startsWith(QStringLiteral("en_US"))
        ? QStringLiteral("100,000") : QStringLiteral("1,00,000");
    const int weekStart = iniGet(configDir() + QStringLiteral("/kdeglobals"),
                                 QStringLiteral("Locale"),
                                 QStringLiteral("WeekStartDay"),
                                 QStringLiteral("1")).toInt();
    m_localeFirstDay = weekStart == 7 ? tr("Sunday")
        : weekStart == 6 ? tr("Saturday") : tr("Monday");

    // Test hook (inert when unset): point dictionary checks at a
    // fixture tree instead of /usr/share.
    const QString share = gatedTestRoot(
        "GLASS_SETTINGS_SHARE_ROOT",
        QStringLiteral("/usr/share"));
    auto dictState = [&share](const QStringList& names) {
        for (const QString& n : names)
            if (QFile::exists(share + QStringLiteral("/hunspell/") + n))
                return QObject::tr("Installed");
        return QObject::tr("Not installed");
    };
    m_dictEnglish = dictState({QStringLiteral("en_IN.dic"),
                               QStringLiteral("en_US.dic"),
                               QStringLiteral("en_GB.dic")});
    m_dictHindi = dictState({QStringLiteral("hi_IN.dic")});
    m_dictMarathi = dictState({QStringLiteral("mr_IN.dic")});
    m_thesaurus = QDir(share + QStringLiteral("/mythes"))
                      .entryList({QStringLiteral("th_*.dat")},
                                 QDir::Files).isEmpty()
        ? tr("Not installed") : tr("Installed");

    const QStringList options =
        iniGet(kcmPath(), QStringLiteral("Keyboard"),
               QStringLiteral("Options"), QString())
            .split(QLatin1Char(','), Qt::SkipEmptyParts);
    const bool altWin = options.contains(QStringLiteral("altwin:swap_alt_win"));
    const bool ctrlAlt = options.contains(QStringLiteral("ctrl:swap_lalt_lctl"));
    const bool ctrlWin = options.contains(QStringLiteral("ctrl:swap_lwin_lctl"));
    m_modifierControl = ctrlWin ? tr("Command (swap)")
        : ctrlAlt ? tr("Option (swap)") : tr("Control");
    m_modifierOption = altWin ? tr("Command (swap)")
        : ctrlAlt ? tr("Control (swap)") : tr("Option");
    m_modifierCommand = altWin ? tr("Option (swap)")
        : ctrlWin ? tr("Control (swap)") : tr("Command");
    m_autoSwitchLayout =
        iniGet(kcmPath(), QStringLiteral("Keyboard"),
               QStringLiteral("SwitchingPolicy"),
               QStringLiteral("Global")) != QStringLiteral("Global");
    m_inputLayouts = iniGet(kcmPath(), QStringLiteral("Keyboard"),
                            QStringLiteral("LayoutList"), QString());
    if (m_inputLayouts.isEmpty())
        m_inputLayouts = iniGet(kcmPath(), QStringLiteral("Keyboard"),
                                QStringLiteral("Layout"), QString());
    if (m_inputLayouts.isEmpty()) m_inputLayouts = tr("System default");

    const bool clickfinger = asBool(
        deviceValue(true, QStringLiteral("ClickMethodClickfinger"),
                    QString()), true);
    const bool areas = asBool(
        deviceValue(true, QStringLiteral("ClickMethodAreas"),
                    QString()), false);
    m_trackpadSecondary = areas && !clickfinger
        ? tr("Click in bottom-right corner")
        : clickfinger ? tr("Click or tap with two fingers") : tr("Off");
    m_mouseSide = asBool(deviceValue(false, QStringLiteral("LeftHanded"),
                                     QString()), false)
        ? tr("Click on right side") : tr("Click on left side");
    m_middleEmulation = asBool(
        deviceValue(false, QStringLiteral("MiddleButtonEmulation"),
                    QString()), false);

    // No pinned user default in ~/.cups/lpoptions = CUPS manages it.
    m_manageDefaultPrinter = true;
    QFile lp(QDir::homePath() + QStringLiteral("/.cups/lpoptions"));
    if (lp.open(QIODevice::ReadOnly))
        for (const QString& line :
             QString::fromUtf8(lp.readAll()).split(QLatin1Char('\n')))
            if (line.trimmed().startsWith(QStringLiteral("Default ")))
                m_manageDefaultPrinter = false;

    const QString kaccess = configDir() + QStringLiteral("/kaccessrc");
    m_stickyKeys = asBool(iniGet(kaccess, QStringLiteral("Keyboard"),
                                 QStringLiteral("StickyKeys"), QString()),
                          false);
    m_slowKeys = asBool(iniGet(kaccess, QStringLiteral("Keyboard"),
                               QStringLiteral("SlowKeys"), QString()),
                        false);
    m_mouseKeys = asBool(iniGet(kaccess, QStringLiteral("Mouse"),
                                QStringLiteral("MouseKeys"), QString()),
                         false);
    m_flashAlerts = asBool(iniGet(kaccess, QStringLiteral("Bell"),
                                  QStringLiteral("VisibleBell"),
                                  QString()),
                           false);
    m_zoomEffect = asBool(iniGet(kwin, QStringLiteral("Plugins"),
                                 QStringLiteral("zoomEnabled"), QString()),
                          false);
    m_invertColours = asBool(iniGet(kwin, QStringLiteral("Plugins"),
                                    QStringLiteral("invertEnabled"),
                                    QString()),
                             false);
    // Screen reader is on only when both halves agree: the
    // kaccessrc flag and the autostart entry that runs Orca.
    m_screenReader =
        asBool(iniGet(kaccess, QStringLiteral("ScreenReader"),
                      QStringLiteral("Enabled"), QString()), false)
        && QFile::exists(configDir()
                         + QStringLiteral(
                               "/autostart/org.glassos.screen-reader"
                               ".desktop"));
    m_announceTime = QFile::exists(
        configDir()
        + QStringLiteral("/systemd/user/glass-announce-time.timer"));

    const QString selection = iniGet(
        configDir() + QStringLiteral("/kdeglobals"),
        QStringLiteral("Colors:Selection"),
        QStringLiteral("BackgroundNormal"), QString());
    m_textHighlight = selection.isEmpty() ? tr("Automatic")
        : selection == QStringLiteral("128,128,128") ? tr("Graphite")
                                                      : tr("Accent");
    const QStringList langs =
        iniGet(configDir() + QStringLiteral("/plasma-localerc"),
               QStringLiteral("Translations"), QStringLiteral("LANGUAGE"),
               QString())
            .split(QLatin1Char(':'), Qt::SkipEmptyParts);
    QStringList langNames;
    for (const QString& code : langs)
        langNames << (code.startsWith(QStringLiteral("hi")) ? tr("Hindi")
                      : code.startsWith(QStringLiteral("mr"))
                          ? tr("Marathi")
                      : code.startsWith(QStringLiteral("en"))
                          ? tr("English")
                          : code);
    m_preferredLanguages = langNames.isEmpty()
        ? tr("System default")
        : langNames.join(QStringLiteral(" · "));

    const QString usershares = QDir::homePath()
        + QStringLiteral("/.local/share/samba/usershares");
    const int shares = QDir(usershares)
                           .entryList(QDir::Files | QDir::NoDotAndDotDot)
                           .size();
    m_sharedFolders = shares > 0
        ? tr("%1 shared folder(s)").arg(shares)
        : QFile::exists(QStringLiteral("/etc/samba/smb.conf"))
              ? tr("No shared folders")
              : tr("Samba not installed");
    const int services =
        QDir(configDir() + QStringLiteral("/systemd/user"))
            .entryList({QStringLiteral("*.service"),
                        QStringLiteral("*.timer")},
                       QDir::Files)
            .size();
    m_backgroundServices = services > 0
        ? tr("%1 user service(s)").arg(services)
        : tr("No user services");

    m_dragStyle =
        asBool(deviceValue(true, QStringLiteral("TapAndDragLock"),
                           QString()), false)
            ? tr("Drag lock")
            : tr("Standard");
    QStringList mice;
    for (const InputDevice& d : inputDevices())
        if (d.mouse) mice << d.name;
    m_mouseDevices = mice.isEmpty() ? tr("No mouse found")
                                    : mice.join(QStringLiteral(", "));

    // The live UI reads Backend.blockAllEnabled on explicit entry.
    // A routine input refresh must not activate firewalld or polkit.
    if (trustedExe(QStringLiteral("firewall-cmd")).isEmpty()) {
        m_firewallBlockAll = false;
        // Test hook gated by settingsfixturegate.h (batch526:
        // harness + canonical temp file only; production reads
        // the real /etc/default/ufw, bounded so no source can
        // hang the GUI).
        const QString path =
            GlassSettingsFixture::fixtureFilePath(
                "GLASS_SETTINGS_UFW_DEFAULT",
                QStringLiteral("/etc/default/ufw"));
        const QByteArray bytes =
            GlassSettingsFixture::readBounded(path, 64 * 1024);
        if (!bytes.isEmpty())
            for (const QString& raw :
                 QString::fromUtf8(bytes).split(QLatin1Char('\n'))) {
                const QString line = raw.trimmed();
                if (!line.startsWith(QStringLiteral("DEFAULT_INPUT_POLICY")))
                    continue;
                const QString v = line.section(QLatin1Char('='), 1)
                                      .trimmed()
                                      .remove(QLatin1Char('"'))
                                      .remove(QLatin1Char('\''));
                m_firewallBlockAll = v == QStringLiteral("DROP")
                    || v == QStringLiteral("REJECT");
            }
    }

    // Calendar system (kdeglobals [Locale] CalendarSystem, the
    // store KDE calendar apps read; absent = Gregorian).
    const QString calendar = iniGet(
        configDir() + QStringLiteral("/kdeglobals"),
        QStringLiteral("Locale"), QStringLiteral("CalendarSystem"),
        QStringLiteral("gregorian"));
    m_calendarSystem = calendar == QStringLiteral("buddhist")
            ? tr("Buddhist")
        : calendar.startsWith(QStringLiteral("islamic"))
            ? tr("Islamic")
        : calendar == QStringLiteral("gregorian") ? tr("Gregorian")
                                                  : calendar;
    // KRunner search binding (read-only; absent = its default).
    const QString krunner = iniGet(
        configDir() + QStringLiteral("/kglobalshortcutsrc"),
        QStringLiteral("org.kde.krunner.desktop"),
        QStringLiteral("_launch"), QString());
    const QString krunnerBinding =
        krunner.section(QLatin1Char(','), 0, 0).trimmed();
    m_searchShortcut = krunnerBinding.isEmpty()
            ? tr("Alt+Space (KRunner default)")
        : krunnerBinding == QStringLiteral("none") ? tr("Not bound")
                                                   : krunnerBinding;
    // Added Files extensions: user service menus on disk.
    QString dataHome = qEnvironmentVariable("XDG_DATA_HOME");
    if (dataHome.isEmpty())
        dataHome = QDir::homePath() + QStringLiteral("/.local/share");
    const int extensions =
        QDir(dataHome + QStringLiteral("/kio/servicemenus"))
            .entryList({QStringLiteral("*.desktop")}, QDir::Files)
            .size();
    m_addedExtensions = extensions > 0
        ? tr("%1 added").arg(extensions) : tr("None added");
    // Tiled-window margins: kwinrc [Tiling] padding (px gap).
    m_tiledMargins = iniGet(kwin, QStringLiteral("Tiling"),
                            QStringLiteral("padding"),
                            QStringLiteral("0")).toInt() > 0;

    const int privateCount = balooExcludeList().size();
    m_privateFolders = privateCount > 0
        ? tr("%1 folder(s) excluded").arg(privateCount)
        : tr("None excluded");

    // Backup: snapper root snapshots + automatic-snapshot timer.
    const SnapshotList snapshots = snapperSnapshots();
    if (!snapshots.ok) {
        m_lastBackup = snapshots.error;
        m_oldestBackup = snapshots.error;
    } else if (snapshots.snaps.isEmpty()) {
        m_lastBackup = tr("No snapshots yet");
        m_oldestBackup = tr("No snapshots yet");
    } else {
        m_oldestBackup = snapshots.snaps.first().second;
        m_lastBackup = snapshots.snaps.last().second;
    }
    // Restore picker: newest snapshot first; the first entry
    // is the resting value, picking a snapshot asks first.
    m_snapshotOptions.clear();
    if (!snapshots.ok || snapshots.snaps.isEmpty()) {
        m_snapshotOptions << (snapshots.ok
            ? tr("No snapshots available") : snapshots.error);
    } else {
        m_snapshotOptions << tr("Choose a snapshot…");
        for (int i = snapshots.snaps.size() - 1; i >= 0; --i)
            m_snapshotOptions << tr("#%1 · %2")
                .arg(snapshots.snaps.at(i).first)
                .arg(snapshots.snaps.at(i).second);
    }
    m_snapshotRestore = m_snapshotOptions.first();
    m_backupAuto = tr("Manually");
    {
        const QString timerPath = etcRoot()
            + QStringLiteral("/systemd/system/glass-backup.timer");
        QFile timer(timerPath);
        if (timer.open(QIODevice::ReadOnly)) {
            const QString content =
                QString::fromUtf8(timer.readAll());
            QString out, err;
            const bool enabled = runCapture(
                QStringLiteral("systemctl"),
                {QStringLiteral("is-enabled"),
                 QStringLiteral("glass-backup.timer")},
                out, err, 3000)
                && out == QStringLiteral("enabled");
            if (enabled
                && content.contains(QStringLiteral("OnCalendar=hourly")))
                m_backupAuto = tr("Hourly");
            else if (enabled
                     && content.contains(
                            QStringLiteral("OnCalendar=daily")))
                m_backupAuto = tr("Daily");
        }
    }
    m_backupOnBattery = backupOnBatteryFromDisk();
    m_backupNotifyOldDeleted = false;
    if (QFile::exists(backupWatchUnit(QStringLiteral("timer")))) {
        QString out, err;
        m_backupNotifyOldDeleted = runCapture(
            QStringLiteral("systemctl"),
            {QStringLiteral("--user"), QStringLiteral("is-enabled"),
             QStringLiteral("glass-backup-watch.timer")},
            out, err, 3000)
            && out == QStringLiteral("enabled");
    }
    // Automatic time zone: glass-autotz timer on disk and
    // enabled (same read-back shape as the backup timer).
    m_autoTimeZone = false;
    if (QFile::exists(etcRoot() + QStringLiteral(
            "/systemd/system/glass-autotz.timer"))) {
        QString out, err;
        m_autoTimeZone = runCapture(
            QStringLiteral("systemctl"),
            {QStringLiteral("is-enabled"),
             QStringLiteral("glass-autotz.timer")},
            out, err, 3000) && out == QStringLiteral("enabled");
    }

    // Device profiles: files an organisation installed into
    // /etc/vision/profiles (or /var/lib/vision/profiles),
    // read live; no enrolment agent applies them yet.
    {
        int count = 0;
        QStringList organisations;
        for (const QString& dir :
             {etcRoot() + QStringLiteral("/vision/profiles"),
              QStringLiteral("/var/lib/vision/profiles")}) {
            for (const QString& name :
                 QDir(dir).entryList(QDir::Files)) {
                ++count;
                const QString org =
                    profileOrganisation(dir + QLatin1Char('/')
                                        + name);
                if (!org.isEmpty()
                    && !organisations.contains(org))
                    organisations << org;
            }
        }
        m_deviceProfiles = count == 0
            ? tr("None installed")
            : tr("%1 profile file(s) present").arg(count);
        m_enrolmentStatus = count == 0
            ? tr("Not managed")
            : tr("Profile files present · no enrolment agent "
                 "applies them yet");
        m_managedBy = count == 0 ? tr("Not managed")
            : organisations.isEmpty()
                ? tr("Organisation not named in profile")
                : organisations.join(QStringLiteral(", "));
    }

    // Root volume from /proc/mounts (test hook like the others).
    m_rootVolume = tr("Unknown");
    {
        const QString mountsPath = gatedTestRoot(
            "GLASS_SETTINGS_PROC_MOUNTS",
            QStringLiteral("/proc/mounts"));
        QFile mounts(mountsPath);
        if (mounts.open(QIODevice::ReadOnly))
            for (const QString& line :
                 QString::fromUtf8(mounts.readAll())
                     .split(QLatin1Char('\n'))) {
                const QStringList fields =
                    line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
                if (fields.size() >= 3
                    && fields.at(1) == QStringLiteral("/")) {
                    m_rootVolume = tr("%1 · %2")
                                       .arg(fields.at(2), fields.at(0));
                    break;
                }
            }
    }

    // EFI boot entries / one-time BootNext (efibootmgr, read-only
    // here; the setter goes through one pkexec).
    m_efiBootOptions = {tr("Not available")};
    m_efiBootNext = tr("Not available");
    m_efiError.clear();
    if (trustedExe(QStringLiteral("efibootmgr"))
            .isEmpty()) {
        m_efiError = tr("efibootmgr is not installed, so the "
                        "next-boot entry cannot be read or set.");
    } else {
        QString out, err;
        if (!runCapture(QStringLiteral("efibootmgr"), {}, out, err,
                        5000)) {
            m_efiError = (err.isEmpty() ? out : err)
                             .section(QLatin1Char('\n'), 0, 0);
            if (m_efiError.isEmpty())
                m_efiError = tr("efibootmgr could not read the "
                                "EFI boot entries.");
        } else {
            QStringList options = {tr("Default (BootOrder)")};
            QString bootNext;
            static const QRegularExpression entryRe(
                QStringLiteral("^Boot([0-9A-Fa-f]{4})\\*?\\s+(.*)$"));
            for (const QString& line :
                 out.split(QLatin1Char('\n'))) {
                if (line.startsWith(QStringLiteral("BootNext:")))
                    bootNext = line.section(QLatin1Char(':'), 1)
                                   .trimmed();
                const auto match = entryRe.match(line);
                if (!match.hasMatch()) continue;
                QString name = match.captured(2)
                                   .section(QLatin1Char('\t'), 0, 0)
                                   .trimmed();
                options << tr("Boot%1 · %2")
                               .arg(match.captured(1).toUpper(), name);
            }
            m_efiBootOptions = options;
            m_efiBootNext = options.first();
            for (const QString& option : options)
                if (!bootNext.isEmpty()
                    && option.startsWith(
                           QStringLiteral("Boot")
                           + bootNext.toUpper()))
                    m_efiBootNext = option;
        }
    }

    // Secret service owner (read-only; no secret is ever read).
    if (trustedExe(QStringLiteral("busctl")).isEmpty()) {
        m_secretService = tr("Unknown — busctl not installed");
    } else {
        QString out, err;
        if (runCapture(QStringLiteral("busctl"),
                       {QStringLiteral("--user"), QStringLiteral("call"),
                        QStringLiteral("org.freedesktop.DBus"),
                        QStringLiteral("/org/freedesktop/DBus"),
                        QStringLiteral("org.freedesktop.DBus"),
                        QStringLiteral("GetNameOwner"),
                        QStringLiteral("s"),
                        QStringLiteral("org.freedesktop.secrets")},
                       out, err, 3000)) {
            const QString owner =
                out.section(QLatin1Char('"'), 1, 1);
            m_secretService = owner.isEmpty()
                ? tr("Running")
                : tr("Running (%1)").arg(owner);
        } else {
            m_secretService = tr("Not running");
        }
    }

    // Secret-service collections/items (counts only, via busctl
    // get-property; nothing is unlocked and no secret is read).
    if (trustedExe(QStringLiteral("busctl"))
            .isEmpty()) {
        m_secretCollections = tr("Unknown — busctl not installed");
    } else {
        QString out, err;
        if (!runCapture(
                QStringLiteral("busctl"),
                {QStringLiteral("--user"),
                 QStringLiteral("get-property"),
                 QStringLiteral("org.freedesktop.secrets"),
                 QStringLiteral("/org/freedesktop/secrets"),
                 QStringLiteral("org.freedesktop.Secret.Service"),
                 QStringLiteral("Collections")},
                out, err, 3000)) {
            m_secretCollections = tr("Not running");
        } else {
            static const QRegularExpression pathRe(
                QStringLiteral("\"(/org/freedesktop/secrets/"
                               "[^\"]+)\""));
            QStringList collections;
            auto it = pathRe.globalMatch(out);
            while (it.hasNext()) collections << it.next().captured(1);
            int items = 0;
            for (const QString& collection : collections) {
                QString itemOut, itemErr;
                if (!runCapture(
                        QStringLiteral("busctl"),
                        {QStringLiteral("--user"),
                         QStringLiteral("get-property"),
                         QStringLiteral("org.freedesktop.secrets"),
                         collection,
                         QStringLiteral(
                             "org.freedesktop.Secret.Collection"),
                         QStringLiteral("Items")},
                        itemOut, itemErr, 3000))
                    continue;
                auto itemIt = pathRe.globalMatch(itemOut);
                while (itemIt.hasNext()) {
                    itemIt.next();
                    ++items;
                }
            }
            m_secretCollections =
                tr("%1 collection(s) · %2 item(s)")
                    .arg(collections.size()).arg(items);
        }
    }

    // Archive-unused timer (systemd user) + hid_apple fnmode.
    m_archiveUnused = false;
    if (QFile::exists(configDir()
                      + QStringLiteral("/systemd/user/"
                                       "glass-archive-unused.timer"))) {
        QString out, err;
        m_archiveUnused = runCapture(
            QStringLiteral("systemctl"),
            {QStringLiteral("--user"), QStringLiteral("is-enabled"),
             QStringLiteral("glass-archive-unused.timer")},
            out, err, 3000)
            && out == QStringLiteral("enabled");
    }
    m_fnStandardKeys = false;
    {
        QFile fnmode(sysRoot()
                     + QStringLiteral("/module/hid_apple/parameters/"
                                      "fnmode"));
        if (fnmode.open(QIODevice::ReadOnly))
            m_fnStandardKeys =
                QString::fromUtf8(fnmode.readAll()).trimmed()
                == QStringLiteral("2");
    }

    // Saved Wi-Fi profiles (count only; secrets are not read).
    if (trustedExe(QStringLiteral("nmcli")).isEmpty()) {
        m_wifiProfiles = tr("NetworkManager not found");
    } else {
        QString out, err;
        if (runCapture(QStringLiteral("nmcli"),
                       {QStringLiteral("-t"), QStringLiteral("-f"),
                        QStringLiteral("TYPE"), QStringLiteral("connection"),
                        QStringLiteral("show")},
                       out, err, 4000)) {
            int n = 0;
            for (const QString& line :
                 out.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
                if (line.trimmed() == QStringLiteral("802-11-wireless"))
                    ++n;
            m_wifiProfiles = n == 0 ? tr("No saved networks")
                                    : tr("%1 saved network(s)").arg(n);
        } else {
            m_wifiProfiles = err.isEmpty()
                ? tr("NetworkManager unreachable")
                : err.left(120);
        }
    }

    // Deleted passwords: glass-passwords moves removed entries
    // to deleted.json in its app-data folder (org GlassOS, app
    // glass-passwords). Count only; nothing in the file is
    // shown here. Missing file = nothing deleted yet.
    {
        const QString path = QStandardPaths::writableLocation(
                                 QStandardPaths::GenericDataLocation)
            + QStringLiteral("/GlassOS/glass-passwords/deleted.json");
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly)) {
            m_deletedPasswords = tr("None");
        } else {
            const QJsonDocument doc =
                QJsonDocument::fromJson(f.readAll());
            const int n = doc.isArray() ? doc.array().size() : 0;
            m_deletedPasswords = n == 0 ? tr("None")
                : tr("%1 in Recently Deleted").arg(n);
        }
    }

    // Cast / mirror targets: mDNS discovery (avahi-browse
    // parseable output, resolved lines start with "=;"). Names
    // only; nothing is connected to or streamed.
    if (trustedExe(
            QStringLiteral("avahi-browse")).isEmpty()) {
        m_castTargets = tr("Discovery unavailable "
                           "(avahi-browse not installed)");
    } else {
        QStringList names;
        for (const QString& svc : {QStringLiteral("_googlecast._tcp"),
                                   QStringLiteral("_airplay._tcp")}) {
            QString out, err;
            if (!runCapture(QStringLiteral("avahi-browse"),
                            {QStringLiteral("-r"), QStringLiteral("-t"),
                             QStringLiteral("-p"), svc},
                            out, err, 5000))
                continue;
            for (const QString& line : out.split(
                     QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                const QStringList f = line.split(QLatin1Char(';'));
                // =;iface;proto;name;type;domain;host;addr;port;txt
                if (f.size() >= 5 && f.at(0) == QLatin1String("=")
                    && !names.contains(f.at(3)))
                    names << f.at(3);
            }
        }
        m_castTargets = names.isEmpty()
            ? tr("None found on this network")
            : names.join(QStringLiteral(" · "));
    }

    // Automation: what runs or acts without being opened by
    // hand -- systemd user units, Files service menus, login
    // items. Read-only counts from the real stores.
    {
        QString dataHome = qEnvironmentVariable("XDG_DATA_HOME");
        if (dataHome.isEmpty())
            dataHome = QDir::homePath()
                + QStringLiteral("/.local/share");
        const int units = QDir(configDir()
                               + QStringLiteral("/systemd/user"))
            .entryList({QStringLiteral("*.service"),
                        QStringLiteral("*.timer")},
                       QDir::Files).size();
        const int menus = QDir(dataHome
                               + QStringLiteral("/kio/servicemenus"))
            .entryList({QStringLiteral("*.desktop")},
                       QDir::Files).size();
        const int login = QDir(configDir()
                               + QStringLiteral("/autostart"))
            .entryList({QStringLiteral("*.desktop")},
                       QDir::Files).size();
        m_automationSummary =
            tr("%1 user unit(s) · %2 service menu(s) · "
               "%3 login item(s)")
                .arg(units).arg(menus).arg(login);
    }

    // KWin effects / window behaviour (kwinrc). Absent keys read
    // as KWin's own defaults: colour filters, focus tracking,
    // autogroup and per-output desktops off; the scroll gesture
    // is Meta+Ctrl until explicitly emptied; ZoomFactor 1.2.
    m_colourFilters = asBool(
        iniGet(kwin, QStringLiteral("Plugins"),
               QStringLiteral("colorblindnesscorrectionEnabled"),
               QString()), false);
    m_zoomFocusTracking = asBool(
        iniGet(kwin, QStringLiteral("Effect-zoom"),
               QStringLiteral("EnableFocusTracking"), QString()),
        false);
    {
        const QString mods = iniGet(
            kwin, QStringLiteral("Effect-zoom"),
            QStringLiteral("ScrollGestureModKeys"),
            QStringLiteral("Meta+Ctrl"));
        m_zoomScrollGesture = !mods.trimmed().isEmpty();
        bool ok = false;
        const double factor = iniGet(
            kwin, QStringLiteral("Effect-zoom"),
            QStringLiteral("ZoomFactor"), QStringLiteral("1.2"))
            .toDouble(&ok);
        const double clamped = qBound(1.05, ok ? factor : 1.2, 2.0);
        m_zoomStep = (clamped - 1.05) / 0.95;
    }
    const bool magnifier = asBool(
        iniGet(kwin, QStringLiteral("Plugins"),
               QStringLiteral("magnifierEnabled"), QString()), false);
    m_zoomStyle = m_zoomEffect ? tr("Full screen")
        : magnifier ? tr("Magnify region") : tr("Off");
    m_groupWindows = asBool(
        iniGet(kwin, QStringLiteral("Windows"),
               QStringLiteral("AutogroupSimilarWindows"), QString()),
        false);
    m_separateSpaces = asBool(
        iniGet(kwin, QStringLiteral("Desktops"),
               QStringLiteral("perOutputVirtualDesktops"),
               QString()), false)
        || asBool(iniGet(kwin, QStringLiteral("Windows"),
                         QStringLiteral("PerOutputVirtualDesktops"),
                         QString()), false);
    // The gesture belongs to our Mission Control effect now.
    // It is an effect config key, NOT the plugin switch:
    // gesture Off must not kill the shortcut/hot corner.
    // Contract: [Effect-glass-mission-control] GestureEnabled.
    m_overviewGesture = asBool(
        iniGet(kwin,
               QStringLiteral("Effect-glass-mission-control"),
               QStringLiteral("GestureEnabled"), QString()),
        true)
        ? tr("Swipe up with four fingers") : tr("Off");
    // Per-app window rules (kwinrulesrc groups; [General] holds
    // the rule count/list, every other group is one rule).
    {
        QFile rules(configDir() + QStringLiteral("/kwinrulesrc"));
        int count = 0;
        if (rules.open(QIODevice::ReadOnly))
            for (const QString& raw : QString::fromUtf8(
                     rules.readAll()).split(QLatin1Char('\n'))) {
                const QString line = raw.trimmed();
                if (line.startsWith(QLatin1Char('['))
                    && line != QStringLiteral("[General]"))
                    ++count;
            }
        m_perAppRules = count > 0
            ? tr("%1 per-app rule(s)").arg(count)
            : tr("No per-app rules");
    }
    // KDE Wallet subsystem (kwalletrc [Wallet] Enabled; absent
    // means enabled, KWallet's own default).
    m_walletFill = asBool(
        iniGet(configDir() + QStringLiteral("/kwalletrc"),
               QStringLiteral("Wallet"), QStringLiteral("Enabled"),
               QString()),
        true);
    // KDE Connect plugins, aggregate over paired devices (see
    // header); no paired device reads off for all three.
    m_sharedClipboard = kdeConnectPluginEnabled(
        QStringLiteral("kdeconnect_clipboardEnabled"));
    m_phoneNotifications = kdeConnectPluginEnabled(
        QStringLiteral("kdeconnect_notificationsEnabled"));
    m_handoffShare = kdeConnectPluginEnabled(
        QStringLiteral("kdeconnect_shareEnabled"));
    // App Expose: Present Windows effect (enabled by default in
    // KWin; the four-finger swipe down is its gesture binding).
    m_appExpose = asBool(
        iniGet(kwin, QStringLiteral("Plugins"),
               QStringLiteral("presentwindowsEnabled"), QString()),
        true)
        ? tr("Swipe down with four fingers") : tr("Off");
    // Window switcher grouping: [TabBox] ApplicationsMode.
    m_showWindowsMode =
        iniGet(kwin, QStringLiteral("TabBox"),
               QStringLiteral("ApplicationsMode"),
               QStringLiteral("0")) == QStringLiteral("1")
            ? tr("One at a Time") : tr("All at Once");
    // Prefer tabs: Dolphin opens folders requested by other apps
    // in a tab of the existing window (dolphinrc; absent = off,
    // Dolphin's own default).
    m_preferTabs = asBool(
        iniGet(configDir() + QStringLiteral("/dolphinrc"),
               QStringLiteral("General"),
               QStringLiteral("OpenExternallyCalledFolderInNewTab"),
               QString()),
        false);
    // Close windows on quit: session restore at next sign-in
    // (ksmserverrc loginMode; absent = restorePreviousLogout,
    // the session manager's own default).
    m_closeWindowsOnQuit =
        iniGet(configDir() + QStringLiteral("/ksmserverrc"),
               QStringLiteral("General"),
               QStringLiteral("loginMode"), QString())
        == QStringLiteral("emptySession");
    // Switch to a Space: window switcher scope (kwinrc [TabBox]
    // DesktopMode; absent/0 = windows from every Space, KWin's
    // default, 1 = current Space only).
    m_switchToSpace =
        iniGet(kwin, QStringLiteral("TabBox"),
               QStringLiteral("DesktopMode"),
               QStringLiteral("0")) != QStringLiteral("1");
    // Developer mode: yama ptrace_scope 0 = any same-user
    // process may be inspected by a debugger. Test hook like
    // the others points /proc at a fixture tree.
    {
        const QString proc = gatedTestRoot(
            "GLASS_SETTINGS_PROC_ROOT",
            QStringLiteral("/proc"));
        QFile scope(proc + QStringLiteral(
                        "/sys/kernel/yama/ptrace_scope"));
        m_developerMode = scope.open(QIODevice::ReadOnly)
            && QString::fromUtf8(scope.readAll()).trimmed()
                   == QStringLiteral("0");
    }
    // Regulatory: wireless region the cfg80211 stack reports.
    {
        QFile regdom(sysRoot() + QStringLiteral(
                         "/module/cfg80211/parameters/"
                         "ieee80211_regdom"));
        const QString code = regdom.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(regdom.readAll()).trimmed()
            : QString();
        m_regulatoryInfo = code.isEmpty()
            ? tr("Not reported by the wireless driver")
            : code == QStringLiteral("00")
                  ? tr("Wireless region: world (00)")
                  : tr("Wireless region: %1").arg(code);
    }
    // Translation languages: tesseract data actually installed.
    {
        const QString share = gatedTestRoot(
            "GLASS_SETTINGS_SHARE_ROOT",
            QStringLiteral("/usr/share"));
        QStringList names;
        const QStringList files =
            QDir(share + QStringLiteral("/tessdata"))
                .entryList({QStringLiteral("*.traineddata")},
                           QDir::Files, QDir::Name);
        for (const QString& file : files) {
            const QString code = file.section(
                QLatin1Char('.'), 0, 0);
            if (code == QStringLiteral("osd")) continue;
            names << (code == QStringLiteral("eng")
                          ? tr("English")
                      : code == QStringLiteral("hin")
                          ? tr("Hindi")
                      : code == QStringLiteral("mar")
                          ? tr("Marathi") : code);
        }
        m_translationLanguages = names.isEmpty()
            ? tr("None installed")
            : names.join(QStringLiteral(" \u00b7 "));
    }
    // Paired Bluetooth devices (names only, read-only).
    const QString btTool = trustedExe(QStringLiteral("bluetoothctl"));
    if (btTool.isEmpty()) {
        m_pairedDevices = tr("Bluetooth tools not installed");
    } else if (!exeIsHarnessFake(btTool)
               && QDir(sysRoot() + QStringLiteral("/class/bluetooth"))
                      .entryList({QStringLiteral("hci*")}, QDir::Dirs).isEmpty()) {
        // bluetoothctl can wait for BlueZ twice on machines without an
        // adapter. Refresh rechecks sysfs after a USB adapter is attached.
        m_pairedDevices = tr("No Bluetooth controller found");
    } else {
        QString out, err;
        // BlueZ >= 5.71 spells it `devices Paired`; older
        // releases only know `paired-devices`.
        bool ok = runCapture(
            QStringLiteral("bluetoothctl"),
            {QStringLiteral("devices"), QStringLiteral("Paired")},
            out, err, 3000);
        if (!ok)
            ok = runCapture(QStringLiteral("bluetoothctl"),
                            {QStringLiteral("paired-devices")},
                            out, err, 3000);
        if (!ok) {
            m_pairedDevices = err.isEmpty()
                ? tr("No Bluetooth controller found")
                : err.section(QLatin1Char('\n'), 0, 0).left(80);
        } else {
            QStringList names;
            for (const QString& line :
                 out.split(QLatin1Char('\n'),
                           Qt::SkipEmptyParts)) {
                // "Device AA:BB:CC:DD:EE:FF Name..."
                const QStringList parts = line.trimmed().split(
                    QLatin1Char(' '), Qt::SkipEmptyParts);
                if (parts.size() >= 3
                    && parts.first() == QStringLiteral("Device"))
                    names << parts.mid(2).join(
                        QStringLiteral(" "));
            }
            m_pairedDevices = names.isEmpty()
                ? tr("No paired devices")
                : names.join(QStringLiteral(" \u00b7 "));
        }
    }

    // Trackpad guard timer (glass-trackpad-guard, see header).
    m_trackpadGuard = false;
    if (QFile::exists(configDir()
                      + QStringLiteral("/systemd/user/"
                                       "glass-trackpad-guard.timer"))) {
        QString out, err;
        m_trackpadGuard = runCapture(
            QStringLiteral("systemctl"),
            {QStringLiteral("--user"), QStringLiteral("is-enabled"),
             QStringLiteral("glass-trackpad-guard.timer")},
            out, err, 3000)
            && out == QStringLiteral("enabled");
    }

    // Internet Accounts: identities the Mail/Calendar apps have
    // on file (never passwords -- none are stored in either).
    {
        QStringList parts;
        const QString mail = mailAccount()
            .value(QStringLiteral("email")).toString();
        if (!mail.isEmpty()) parts << tr("Mail: %1").arg(mail);
        const QVariantMap cal = calendarAccount();
        const QString calUser =
            cal.value(QStringLiteral("user")).toString();
        if (!calUser.isEmpty())
            parts << tr("Calendar: %1").arg(calUser);
        QFile davConfig(vdirsyncerConfigPath());
        if (davConfig.open(QIODevice::ReadOnly)) {
            const QString dav = QString::fromUtf8(davConfig.readAll());
            if (dav.contains(QStringLiteral("[pair vision_contacts]")))
                parts << tr("Contacts sync (vdirsyncer)");
            if (dav.contains(QStringLiteral("[pair vision_notes]")))
                parts << tr("Notes sync (vdirsyncer)");
        }
        m_accountSummary = parts.isEmpty()
            ? tr("No accounts yet")
            : parts.join(QStringLiteral(" · "));
    }

    // Warranty: proof of purchase on file + reminder timer.
    {
        const QFileInfo proof = newestProof();
        m_warrantyCoverage = proof.exists()
            ? tr("Proof of purchase on file (%1) · no Vision "
                 "Care cover record")
                  .arg(proof.fileName())
            : tr("No proof of purchase on file");
        // Check coverage / Repair: there is no Vision Care
        // backend or service network to query, so these rows
        // report exactly what is on this computer -- proof
        // file, hostname, DMI serial -- and say so.
        const QString device = tr("%1 · %2")
            .arg(QSysInfo::machineHostName(), deviceSerial());
        m_warrantyCheck = proof.exists()
            ? tr("No Vision Care backend to check with · %1 · "
                 "proof of purchase on file (%2); cover itself "
                 "is not verified")
                  .arg(device, proof.fileName())
            : tr("No Vision Care backend to check with · %1 · "
                 "no proof of purchase on file")
                  .arg(device);
        m_warrantyRepair = proof.exists()
            ? tr("No Vision Care service network · for repair, "
                 "give the seller or manufacturer %1 and the "
                 "proof of purchase on file (%2)")
                  .arg(device, proof.fileName())
            : tr("No Vision Care service network · add a proof "
                 "of purchase first; a repairer will ask for "
                 "%1").arg(device);
        m_warrantyRemind = false;
        if (QFile::exists(warrantyUnit(QStringLiteral("timer")))) {
            QString out, err;
            m_warrantyRemind = runCapture(
                QStringLiteral("systemctl"),
                {QStringLiteral("--user"),
                 QStringLiteral("is-enabled"),
                 QStringLiteral("glass-warranty-remind.timer")},
                out, err, 3000)
                && out == QStringLiteral("enabled");
        }
    }

    // AirPlay receiver: the unit file is the store for the
    // allow/PIN choices; enabled state comes from systemd.
    {
        m_airplayAllow = tr("Anyone on the Same Network");
        m_airplayRequirePin = false;
        QFile unit(airplayUnitPath());
        if (unit.open(QIODevice::ReadOnly)) {
            const QString exec = iniGet(
                airplayUnitPath(), QStringLiteral("Service"),
                QStringLiteral("ExecStart"), QString());
            if (exec.contains(QStringLiteral(" -restrict")))
                m_airplayAllow = tr("Only allowed devices");
            m_airplayRequirePin =
                exec.contains(QStringLiteral(" -pin"));
        }
        // Verification codes: entries in the Passwords vault
        // carrying a TOTP secret. Count only; no secret or code
        // is read into Settings.
        {
            const QString path = QStandardPaths::writableLocation(
                                     QStandardPaths::GenericDataLocation)
                + QStringLiteral("/GlassOS/glass-passwords/"
                                 "vault.json");
            QFile f(path);
            int n = 0;
            if (f.open(QIODevice::ReadOnly)) {
                const QJsonDocument doc =
                    QJsonDocument::fromJson(f.readAll());
                if (doc.isArray())
                    for (const QJsonValue& v : doc.array())
                        if (!v.toObject()
                                 .value(QStringLiteral("totp"))
                                 .toString().isEmpty())
                            ++n;
            }
            m_verificationCodes = n == 0
                ? tr("None yet — add one in Passwords")
                : tr("%1 in Passwords").arg(n);
        }
        m_airplayReceiver = false;
        if (QFile::exists(airplayUnitPath())) {
            QString out, err;
            m_airplayReceiver = runCapture(
                QStringLiteral("systemctl"),
                {QStringLiteral("--user"),
                 QStringLiteral("is-enabled"),
                 QStringLiteral("glass-airplay.service")},
                out, err, 3000)
                && out == QStringLiteral("enabled");
        }
    }

    // Headphone accommodations: the filter-chain conf file is
    // the store (marker line distinguishes ours).
    {
        QFile conf(headphoneConfPath());
        m_headphoneAccommodations = conf.open(QIODevice::ReadOnly)
            && QString::fromUtf8(conf.readAll()).contains(
                   QStringLiteral("vision.headphones"));
    }
    // Screen Time share: weekly timer enabled state.
    {
        m_screenTimeShare = false;
        if (QFile::exists(screenTimeUnit(QStringLiteral("timer")))) {
            QString out, err;
            m_screenTimeShare = runCapture(
                QStringLiteral("systemctl"),
                {QStringLiteral("--user"),
                 QStringLiteral("is-enabled"),
                 QStringLiteral("glass-screen-time-share.timer")},
                out, err, 3000)
                && out == QStringLiteral("enabled");
        }
    }

    // Target disk mode: USB device-mode (gadget) controllers
    // the kernel exposes. Presence is named; no gadget is
    // configured here, so a present controller is never
    // claimed as a working target-disk mode.
    {
        const QDir udc(sysRoot() + QStringLiteral("/class/udc"));
        const QStringList controllers = udc.exists()
            ? udc.entryList(QDir::Dirs | QDir::NoDotAndDotDot,
                            QDir::Name)
            : QStringList();
        m_targetDiskMode = controllers.isEmpty()
            ? tr("No USB gadget controller found "
                 "(/sys/class/udc) — this computer cannot be "
                 "shared as an external disk")
            : tr("USB gadget controller %1 present · target "
                 "disk mode is not configured, so this disk is "
                 "not shared")
                  .arg(controllers.join(QStringLiteral(", ")));
    }

    // Set up AutoFill: summary of the choices above it.
    // Contact/codes read the shared store (defaults are the
    // rows' own); passwords is the real kwalletrc toggle,
    // passkeys the Firefox WebAuthn switch and credit cards
    // the browser profiles, all read from their real stores.
    {
        const QVector<CardProfile> profiles = cardProfiles();
        m_autofillCards = !profiles.isEmpty();
        for (const CardProfile& profile : profiles)
            m_autofillCards = m_autofillCards && profile.on;
        auto onOff = [](bool on) {
            return on ? QObject::tr("on") : QObject::tr("off");
        };
        const QVector<PasskeyProfile> passkeys =
            passkeyProfiles();
        m_autofillPasskeys = !passkeys.isEmpty();
        for (const PasskeyProfile& profile : passkeys)
            m_autofillPasskeys =
                m_autofillPasskeys && profile.on;
        m_autofillSummary =
            tr("Manager: %1 · passwords %2 · passkeys %3 · "
               "credit cards %4 · contact %5 · verification "
               "codes: %6")
                .arg(autofillManager(), onOff(m_walletFill),
                     onOff(m_autofillPasskeys),
                     onOff(m_autofillCards),
                     onOff(sharedCustomize(
                               QStringLiteral("autofill-contact"),
                               false).toBool()),
                     sharedCustomize(
                         QStringLiteral("autofill-codes"),
                         QStringLiteral("Delete after use"))
                         .toString());
    }

    // Share passwords: the vault is per-user; nothing is
    // shared with family or groups. Other local accounts are
    // counted from /etc/passwd so the row can say who else
    // has an account here (uid >= 1000, nobody excluded).
    {
        QFile passwd(etcRoot() + QStringLiteral("/passwd"));
        if (!passwd.open(QIODevice::ReadOnly)) {
            m_passwordSharing =
                tr("Per-user vault · passwords are not shared "
                   "· local accounts could not be read "
                   "(/etc/passwd)");
        } else {
            const uint me = static_cast<uint>(::getuid());
            int others = 0;
            for (const QString& line :
                 QString::fromUtf8(passwd.readAll())
                     .split(QLatin1Char('\n'),
                            Qt::SkipEmptyParts)) {
                const QStringList f = line.split(QLatin1Char(':'));
                bool numeric = false;
                const uint uid = f.size() > 2
                    ? f.at(2).toUInt(&numeric) : 0;
                if (numeric && uid >= 1000 && uid != 65534
                    && uid != me)
                    ++others;
            }
            m_passwordSharing = others == 0
                ? tr("Per-user vault · passwords are not "
                     "shared · no other local user accounts")
                : tr("Per-user vault · passwords are not "
                     "shared · %1 other local user account(s) "
                     "have their own vault")
                      .arg(others);
        }
    }

    // Accessibility Shortcut: the shell panel is opened from
    // Search ("Open Accessibility Shortcuts") or the menu-bar
    // Accessibility icon when that Menu Bar row is on. There
    // is no triple-press power key or Option-Command-F5
    // binding in the shell, and the row detail says so.
    {
        const bool menuBarIcon = sharedCustomize(
            QStringLiteral("menu-bar-accessibility-shortcuts"),
            false).toBool();
        m_accessibilityShortcut = menuBarIcon
            ? tr("Menu-bar Accessibility icon, or Search › "
                 "Open Accessibility Shortcuts")
            : tr("Search › Open Accessibility Shortcuts · "
                 "menu-bar icon is off (Menu Bar settings)");
    }

    // Pending-reduction pass read-backs (see header). Toggles
    // read their real store: user-unit enabled state, autostart
    // file, browser profiles. Exclude-folders is detection
    // only: subvolume mountpoints from /proc/mounts.
    m_liveCaptions = userUnitEnabled(
        userUnit(QStringLiteral("glass-live-captions"),
                 QStringLiteral("service")),
        QStringLiteral("glass-live-captions.service"));
    m_headPointer = QFile::exists(headPointerAutostart());
    m_diagnosticsReport = userUnitEnabled(
        userUnit(QStringLiteral("glass-diagnostics"),
                 QStringLiteral("timer")),
        QStringLiteral("glass-diagnostics.timer"));
    m_familyLocationSharing = userUnitEnabled(
        userUnit(QStringLiteral("glass-family-location"),
                 QStringLiteral("timer")),
        QStringLiteral("glass-family-location.timer"));
    m_familyPurchaseSharing = userUnitEnabled(
        userUnit(QStringLiteral("glass-family-purchases"),
                 QStringLiteral("timer")),
        QStringLiteral("glass-family-purchases.timer"));
    m_familySubscriptionSharing = userUnitEnabled(
        userUnit(QStringLiteral("glass-family-subscriptions"),
                 QStringLiteral("timer")),
        QStringLiteral("glass-family-subscriptions.timer"));
    m_fnKeyAction = fnKeyActionRead();
    {
        const QString proc = gatedTestRoot(
            "GLASS_SETTINGS_PROC_ROOT",
            QStringLiteral("/proc"));
        QFile mounts(proc + QStringLiteral("/mounts"));
        QStringList subvolumes;
        if (mounts.open(QIODevice::ReadOnly)) {
            for (const QString& line :
                 QString::fromUtf8(mounts.readAll())
                     .split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
                // dev mountpoint fstype options dump pass;
                // spaces in paths are \040-escaped by the kernel.
                const QStringList f = line.split(QLatin1Char(' '));
                if (f.size() < 4 || f.at(2) != QStringLiteral("btrfs"))
                    continue;
                if (!f.at(3).contains(QStringLiteral("subvol=")))
                    continue;
                QString point = f.at(1);
                point.replace(QStringLiteral("\\040"),
                              QStringLiteral(" "));
                if (point != QStringLiteral("/"))
                    subvolumes << point;
            }
        }
        subvolumes.removeDuplicates();
        m_backupExcludeFolders = subvolumes.isEmpty()
            ? tr("No separate Btrfs subvolumes found — the whole "
                 "root volume is snapshotted")
            : tr("Left out (own subvolume): %1")
                  .arg(subvolumes.join(QStringLiteral(", ")));
    }
}

// One verified config write: set, re-read through readAll(), and
// fail loudly if the confirmed value is not the chosen label.
void PersonalInputBackend::setMinimiseEffect(const QString& label) {
    m_error.clear(); m_status.clear();
    const bool genie = label == tr("Genie");
    QString error;
    if (!iniSet(kwinPath(), QStringLiteral("Plugins"),
                QStringLiteral("magiclampEnabled"),
                genie ? QStringLiteral("true") : QStringLiteral("false"),
                error)
        || !iniSet(kwinPath(), QStringLiteral("Plugins"),
                   QStringLiteral("minimizeanimationEnabled"),
                   genie ? QStringLiteral("false") : QStringLiteral("true"),
                   error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    if (m_minimiseEffect != label)
        fail(tr("Minimise effect was set to %1, but kwinrc still "
                "reports %2.").arg(label, m_minimiseEffect));
    else emit changed();
}
void PersonalInputBackend::setTitlebarDoubleClick(const QString& label) {
    m_error.clear(); m_status.clear();
    const QString value = label == tr("Zoom") ? QStringLiteral("Maximize")
        : label == tr("Minimise") ? QStringLiteral("Minimize")
                                  : QStringLiteral("None");
    QString error;
    if (!iniSet(kwinPath(), QStringLiteral("Windows"),
                QStringLiteral("TitlebarDoubleClickCommand"), value,
                error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    if (m_titlebarDoubleClick != label)
        fail(tr("Title-bar double-click was set to %1, but kwinrc "
                "still reports %2.").arg(label, m_titlebarDoubleClick));
    else emit changed();
}
void PersonalInputBackend::setTiling(bool on) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!iniSet(kwinPath(), QStringLiteral("Windows"),
                QStringLiteral("ElectricBorderTiling"),
                on ? QStringLiteral("true") : QStringLiteral("false"),
                error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    if (m_tiling != on)
        fail(tr("Edge tiling did not re-read as written in kwinrc."));
    else emit changed();
}
void PersonalInputBackend::setRecentMax(const QString& label) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!iniSet(configDir() + QStringLiteral("/kdeglobals"),
                QStringLiteral("RecentDocuments"),
                QStringLiteral("MaxEntries"), label, error)) {
        fail(error); return;
    }
    readAll();
    if (m_recentMax != label)
        fail(tr("Recent count was set to %1, but kdeglobals still "
                "reports %2.").arg(label, m_recentMax));
    else emit changed();
}
void PersonalInputBackend::setHotCorner(const QString& corner,
                                        const QString& label) {
    m_error.clear(); m_status.clear();
    const QString key = corner == QStringLiteral("topLeft")
            ? QStringLiteral("TopLeft")
        : corner == QStringLiteral("topRight")
            ? QStringLiteral("TopRight")
        : corner == QStringLiteral("bottomLeft")
            ? QStringLiteral("BottomLeft")
            : QStringLiteral("BottomRight");
    QString error;
    const QString value = cornerValue(label);
    const bool mission =
        value == QStringLiteral("MissionControl");
    if (hotCornerModifierOn()) {
        // Parked: the shell fires this label with Option held
        // and restores it to kwinrc when the row goes off.
        sharedCustomizeSet(QStringLiteral("hot-corners-saved-")
                               + key,
                           value);
        if (!iniSet(kwinPath(),
                    QStringLiteral("ElectricBorders"), key,
                    QStringLiteral("None"), error)) {
            fail(error); return;
        }
    } else if (!iniSet(kwinPath(),
                       QStringLiteral("ElectricBorders"), key,
                       // Mission Control has no stock border
                       // action: border None, edge script below.
                       mission ? QStringLiteral("None") : value,
                       error)) {
        fail(error); return;
    }
    // Keep the edge script's corner map in step in both
    // modes: while the modifier row is on the script must
    // NOT also fire (that would double-toggle), so it only
    // registers the corner when the row is off.
    if (!iniSet(kwinPath(),
                QStringLiteral(
                    "Script-glass-mission-control-edges"),
                key,
                mission && !hotCornerModifierOn()
                    ? QStringLiteral("MissionControl")
                    : QStringLiteral("None"),
                error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    const QString now = corner == QStringLiteral("topLeft")
            ? m_hotCorners[0]
        : corner == QStringLiteral("topRight") ? m_hotCorners[1]
        : corner == QStringLiteral("bottomLeft") ? m_hotCorners[2]
                                                 : m_hotCorners[3];
    if (now != label)
        fail(tr("Hot corner was set to %1, but it still "
                "reports %2.").arg(label, now));
    else emit changed();
}

static bool setLocaleKey(const QString& key, const QString& value,
                         QString& error) {
    return iniSet(configDir() + QStringLiteral("/plasma-localerc"),
                  QStringLiteral("Formats"), key, value, error);
}
void PersonalInputBackend::setLocaleRegion(const QString& label) {
    m_error.clear(); m_status.clear();
    const QString value = label == tr("United States")
            ? QStringLiteral("en_US.UTF-8")
        : label == tr("United Kingdom") ? QStringLiteral("en_GB.UTF-8")
                                        : QStringLiteral("en_IN.UTF-8");
    QString error;
    if (!setLocaleKey(QStringLiteral("LANG"), value, error)) {
        fail(error); return;
    }
    readAll();
    if (m_localeRegion != label)
        fail(tr("Region was set to %1, but plasma-localerc still "
                "reports %2.").arg(label, m_localeRegion));
    else emit changed();
}
void PersonalInputBackend::setLocaleTemperature(const QString& label) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!setLocaleKey(QStringLiteral("LC_MEASUREMENT"),
                      label == QStringLiteral("°F")
                          ? QStringLiteral("en_US.UTF-8")
                          : QStringLiteral("en_IN.UTF-8"), error)) {
        fail(error); return;
    }
    readAll();
    if (m_localeTemperature != label)
        fail(tr("Temperature unit did not re-read as written in "
                "plasma-localerc."));
    else emit changed();
}
void PersonalInputBackend::setLocaleMeasurement(const QString& label) {
    m_error.clear(); m_status.clear();
    const QString value = label == tr("US")
            ? QStringLiteral("en_US.UTF-8")
        : label == tr("UK") ? QStringLiteral("en_GB.UTF-8")
                            : QStringLiteral("en_IN.UTF-8");
    QString error;
    if (!setLocaleKey(QStringLiteral("LC_MEASUREMENT"), value, error)) {
        fail(error); return;
    }
    readAll();
    if (m_localeMeasurement != label)
        fail(tr("Measurement system did not re-read as written in "
                "plasma-localerc."));
    else emit changed();
}
void PersonalInputBackend::setLocaleNumberFormat(const QString& label) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!setLocaleKey(QStringLiteral("LC_NUMERIC"),
                      label == QStringLiteral("100,000")
                          ? QStringLiteral("en_US.UTF-8")
                          : QStringLiteral("en_IN.UTF-8"), error)) {
        fail(error); return;
    }
    readAll();
    if (m_localeNumberFormat != label)
        fail(tr("Number format did not re-read as written in "
                "plasma-localerc."));
    else emit changed();
}
void PersonalInputBackend::setLocaleFirstDay(const QString& label) {
    m_error.clear(); m_status.clear();
    const QString value = label == tr("Sunday") ? QStringLiteral("7")
        : label == tr("Saturday") ? QStringLiteral("6")
                                  : QStringLiteral("1");
    QString error;
    if (!iniSet(configDir() + QStringLiteral("/kdeglobals"),
                QStringLiteral("Locale"),
                QStringLiteral("WeekStartDay"), value, error)) {
        fail(error); return;
    }
    readAll();
    if (m_localeFirstDay != label)
        fail(tr("First day of week did not re-read as written in "
                "kdeglobals."));
    else emit changed();
}

void PersonalInputBackend::setModifier(const QString& which,
                                       const QString& label) {
    m_error.clear(); m_status.clear();
    static const QString altWin = QStringLiteral("altwin:swap_alt_win");
    static const QString ctrlAlt = QStringLiteral("ctrl:swap_lalt_lctl");
    static const QString ctrlWin = QStringLiteral("ctrl:swap_lwin_lctl");
    QStringList options =
        iniGet(kcmPath(), QStringLiteral("Keyboard"),
               QStringLiteral("Options"), QString())
            .split(QLatin1Char(','), Qt::SkipEmptyParts);
    // Drop every swap involving this key, then add the chosen one;
    // unrelated options (Caps Lock etc.) are preserved.
    if (which == QStringLiteral("control")) {
        options.removeAll(ctrlAlt); options.removeAll(ctrlWin);
        if (label == tr("Command (swap)")) {
            options.removeAll(altWin); options << ctrlWin;
        } else if (label == tr("Option (swap)")) options << ctrlAlt;
    } else if (which == QStringLiteral("option")) {
        options.removeAll(altWin); options.removeAll(ctrlAlt);
        if (label == tr("Command (swap)")) {
            options.removeAll(ctrlWin); options << altWin;
        } else if (label == tr("Control (swap)")) options << ctrlAlt;
    } else {
        options.removeAll(altWin); options.removeAll(ctrlWin);
        if (label == tr("Option (swap)")) {
            options.removeAll(ctrlAlt); options << altWin;
        } else if (label == tr("Control (swap)")) options << ctrlWin;
    }
    QString error;
    if (!iniSet(kcmPath(), QStringLiteral("Keyboard"),
                QStringLiteral("Options"),
                options.join(QLatin1Char(',')), error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    const QString now = which == QStringLiteral("control")
            ? m_modifierControl
        : which == QStringLiteral("option") ? m_modifierOption
                                            : m_modifierCommand;
    if (now != label)
        fail(tr("Modifier was set to %1, but kcminputrc still "
                "reports %2.").arg(label, now));
    else emit changed();
}
void PersonalInputBackend::setAutoSwitchLayout(bool on) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!iniSet(kcmPath(), QStringLiteral("Keyboard"),
                QStringLiteral("SwitchingPolicy"),
                on ? QStringLiteral("Application")
                   : QStringLiteral("Global"), error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    if (m_autoSwitchLayout != on)
        fail(tr("Input-source switching did not re-read as written "
                "in kcminputrc."));
    else emit changed();
}
void PersonalInputBackend::addInputLayout(const QString& label) {
    m_error.clear(); m_status.clear();
    static const QVector<QPair<QString, QString>> layouts = {
        {tr("English (US)"), QStringLiteral("us")},
        {tr("English (UK)"), QStringLiteral("gb")},
        {tr("English (India)"), QStringLiteral("in")},
        {tr("German"), QStringLiteral("de")},
        {tr("French"), QStringLiteral("fr")},
        {tr("Spanish"), QStringLiteral("es")},
        {tr("Italian"), QStringLiteral("it")},
        {tr("Japanese"), QStringLiteral("jp")},
    };
    QString code;
    for (const auto& l : layouts)
        if (l.first == label) code = l.second;
    if (code.isEmpty()) {
        fail(tr("Unknown input source: %1").arg(label));
        return;
    }
    QStringList list =
        iniGet(kcmPath(), QStringLiteral("Keyboard"),
               QStringLiteral("LayoutList"), QString())
            .split(QLatin1Char(','), Qt::SkipEmptyParts);
    if (list.isEmpty()) {
        const QString one = iniGet(kcmPath(), QStringLiteral("Keyboard"),
                                   QStringLiteral("Layout"), QString());
        if (!one.isEmpty()) list << one;
    }
    if (list.contains(code)) {
        m_status = tr("%1 is already an input source.").arg(label);
        readAll(); emit changed(); return;
    }
    list << code;
    QString error;
    if (!iniSet(kcmPath(), QStringLiteral("Keyboard"),
                QStringLiteral("Use"), QStringLiteral("true"), error)
        || !iniSet(kcmPath(), QStringLiteral("Keyboard"),
                   QStringLiteral("LayoutList"),
                   list.join(QLatin1Char(',')), error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    if (!m_inputLayouts.split(QLatin1Char(',')).contains(code))
        fail(tr("%1 was added, but kcminputrc still reports %2.")
                 .arg(label, m_inputLayouts));
    else {
        m_status = tr("%1 added — switch input sources from the "
                      "keyboard.").arg(label);
        emit changed();
    }
}
void PersonalInputBackend::setTrackpadSecondary(const QString& label) {
    m_error.clear(); m_status.clear();
    const bool finger = label == tr("Click or tap with two fingers");
    const bool areas = label == tr("Click in bottom-right corner");
    QString error;
    if (!writeDeviceValue(true, QStringLiteral("ClickMethodClickfinger"),
                          finger ? QStringLiteral("true")
                                 : QStringLiteral("false"), error)
        || !writeDeviceValue(true, QStringLiteral("ClickMethodAreas"),
                             areas ? QStringLiteral("true")
                                   : QStringLiteral("false"), error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    if (m_trackpadSecondary != label)
        fail(tr("Secondary click was set to %1, but kcminputrc "
                "still reports %2.").arg(label, m_trackpadSecondary));
    else emit changed();
}
void PersonalInputBackend::setMouseSide(const QString& label) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!writeDeviceValue(false, QStringLiteral("LeftHanded"),
                          label == tr("Click on right side")
                              ? QStringLiteral("true")
                              : QStringLiteral("false"), error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    if (m_mouseSide != label)
        fail(tr("Mouse buttons were set to %1, but kcminputrc "
                "still reports %2.").arg(label, m_mouseSide));
    else emit changed();
}
void PersonalInputBackend::setMiddleEmulation(bool on) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!writeDeviceValue(false,
                          QStringLiteral("MiddleButtonEmulation"),
                          on ? QStringLiteral("true")
                             : QStringLiteral("false"), error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    if (m_middleEmulation != on)
        fail(tr("Middle-button emulation did not re-read as "
                "written in kcminputrc."));
    else emit changed();
}
void PersonalInputBackend::setManageDefaultPrinter(bool on) {
    m_error.clear(); m_status.clear();
    const QString path = QDir::homePath()
        + QStringLiteral("/.cups/lpoptions");
    if (on) {
        // Unpin the user default; CUPS then manages it (system
        // default / last used). Other lpoptions lines stay.
        QStringList kept;
        QFile in(path);
        if (in.open(QIODevice::ReadOnly))
            for (const QString& line :
                 QString::fromUtf8(in.readAll())
                     .split(QLatin1Char('\n')))
                if (!line.trimmed().startsWith(
                        QStringLiteral("Default ")))
                    kept << line;
        QString error;
        if (!writeText(path, kept.join(QLatin1Char('\n')), error)) {
            fail(error); return;
        }
    } else {
        // Pin the current default as the user default, confirmed
        // by lpoptions writing it back to ~/.cups/lpoptions.
        const QString lpstatExe =
            trustedExe(QStringLiteral("lpstat"));
        if (lpstatExe.isEmpty()) {
            fail(tr("lpstat is not installed, so no default "
                    "printer can be pinned."));
            return;
        }
        QProcess lpstat;
        lpstat.setProcessEnvironment(trustedToolEnv(lpstatExe));
        lpstat.start(lpstatExe, {QStringLiteral("-d")});
        if (!waitProcessLive(lpstat, 5000)
            || lpstat.exitCode() != 0) {
            fail(tr("lpstat could not report a default printer to "
                    "pin: %1")
                     .arg(QString::fromUtf8(
                              lpstat.readAllStandardError()).trimmed()));
            return;
        }
        const QString out =
            QString::fromUtf8(lpstat.readAllStandardOutput());
        const QString printer =
            out.section(QLatin1Char(':'), 1).trimmed()
               .section(QLatin1Char(' '), 0, 0);
        if (printer.isEmpty()
            || out.contains(QStringLiteral("no system default"))) {
            fail(tr("There is no default printer to pin yet — "
                    "choose one above first."));
            return;
        }
        const QString lpoptionsExe =
            trustedExe(QStringLiteral("lpoptions"));
        if (lpoptionsExe.isEmpty()) {
            fail(tr("lpoptions is not installed, so %1 cannot "
                    "be pinned.").arg(printer));
            return;
        }
        QProcess lpoptions;
        lpoptions.setProcessEnvironment(
            trustedToolEnv(lpoptionsExe));
        lpoptions.start(lpoptionsExe,
                        {QStringLiteral("-d"), printer});
        if (!waitProcessLive(lpoptions, 5000)
            || lpoptions.exitCode() != 0) {
            fail(tr("lpoptions could not pin %1: %2")
                     .arg(printer,
                          QString::fromUtf8(
                              lpoptions.readAllStandardError())
                              .trimmed()));
            return;
        }
    }
    readAll();
    if (m_manageDefaultPrinter != on)
        fail(tr("Default-printer management did not re-read as "
                "written in ~/.cups/lpoptions."));
    else emit changed();
}
void PersonalInputBackend::resetDefaultApps() {
    m_error.clear(); m_status.clear();
    const QString path = configDir() + QStringLiteral("/mimeapps.list");
    QStringList kept;
    bool inDefaults = false, removed = false;
    QFile in(path);
    if (in.open(QIODevice::ReadOnly)) {
        for (const QString& line :
             QString::fromUtf8(in.readAll()).split(QLatin1Char('\n'))) {
            const QString t = line.trimmed();
            if (t.startsWith(QLatin1Char('['))) {
                inDefaults = t == QStringLiteral("[Default Applications]");
                if (inDefaults) { removed = true; continue; }
            } else if (inDefaults) {
                if (!t.isEmpty()) removed = true;
                continue;
            }
            kept << line;
        }
    }
    QString error;
    if (removed && !writeText(path, kept.join(QLatin1Char('\n')), error)) {
        fail(error); return;
    }
    const QString check = iniGet(path,
                                 QStringLiteral("Default Applications"),
                                 QStringLiteral("x-scheme-handler/http"),
                                 QString());
    readAll();
    if (!check.isEmpty())
        fail(tr("Default apps were reset, but mimeapps.list still "
                "pins a web browser."));
    else {
        m_status = removed
            ? tr("Default apps reset — system defaults apply again.")
            : tr("No pinned default apps — system defaults already "
                 "apply.");
        emit changed();
    }
}

// --- Accessibility / appearance / language / input rows below ---
// Same contract as above: write the real store, re-read through
// readAll(), fail loudly (row keeps the confirmed value) when the
// store does not re-read as written or a needed program is absent.

static QString kaccessPath() {
    return configDir() + QStringLiteral("/kaccessrc");
}
static QString screenReaderAutostart() {
    return configDir()
        + QStringLiteral("/autostart/org.glassos.screen-reader.desktop");
}
static QString announceUnit(const QString& ext) {
    return configDir() + QStringLiteral("/systemd/user/glass-announce-time.")
        + ext;
}
static bool runTool(const QString& program, const QStringList& args,
                    QString& output, int timeoutMs = 8000) {
    // Same trusted-only routing as runCapture (security batch30:
    // this runner bypassed it, so its 51 systemctl calls and the
    // pkill calls were PATH-resolved despite the extended list).
    // Batch54: every runner program is trusted-only now (the
    // list above documents the classes; no PATH fallback for
    // any of them, /bin/sh and resolved absolute paths included).
    Q_UNUSED(trustedOnlyTool(program))
    const bool trustedOnly = true;
    const bool privileged =
        program == QStringLiteral("pkexec");
    if (privileged && adminPromptInFlight()) {
        output = QObject::tr(kAdminBusyText);
        return false;
    }
    AdminPromptGuard adminGuard(privileged);
    QString exe = trustedExe(program);
    QStringList runArgs = args;
    QProcess p;
    if (trustedOnly && exe.isEmpty()) {
        output = QObject::tr("%1 was not found in a trusted system "
                             "directory, so this was not attempted.")
                     .arg(program);
        return false;
    }
    if (trustedOnly)
        p.setProcessEnvironment(trustedToolEnv(exe));
    if (program == QStringLiteral("pkexec")) {
        if (!hardenPkexec(exe, runArgs)) {
            output = QObject::tr(
                "pkexec or the administrator tool it would run was "
                "not found in a trusted system directory, so this "
                "change was not attempted.");
            return false;
        }
        p.setProcessEnvironment(sanitizedPkexecEnv());
    }
    p.start(exe, runArgs);
    if (!waitProcessLive(p, timeoutMs)) {
        output = QObject::tr("%1 did not finish.").arg(program);
        p.kill();
        waitProcessLive(p, 3000);
        return false;
    }
    output = QString::fromUtf8(p.readAllStandardError()).trimmed();
    if (output.isEmpty())
        output = QString::fromUtf8(p.readAllStandardOutput()).trimmed();
    return p.exitStatus() == QProcess::NormalExit && p.exitCode() == 0;
}

// Stop a running a11y helper (backend batch69): turning Orca /
// eviacam off removed the autostart and ignored the pkill
// result, so a missing/unstartable pkill, a nonzero exit, or a
// hang read as cleanly off while the running reader kept
// speaking / head pointer kept tracking (Translate stop class,
// batch68). Owned + awaited now: trusted pkill only, scrubbed
// env, bounded waits, kill on timeout. pkill exit 0 (signalled)
// and 1 (none running) are the only confirmed stops.
static bool stopA11yProcess(const QString& name) {
    const QString exe = trustedExe(QStringLiteral("pkill"));
    if (exe.isEmpty()) return false;
    QProcess p;
    p.setProcessEnvironment(trustedToolEnv(exe));
    p.setProgram(exe);
    p.setArguments({QStringLiteral("-x"), name});
    p.setStandardOutputFile(QProcess::nullDevice());
    p.setStandardErrorFile(QProcess::nullDevice());
    p.start();
    if (!p.waitForStarted(3000)) {
        p.kill(); waitProcessLive(p, 1000);
        return false;
    }
    if (!waitProcessLive(p, 3000)) {
        p.kill(); waitProcessLive(p, 1000);
        return false;
    }
    return p.exitStatus() == QProcess::NormalExit
        && (p.exitCode() == 0 || p.exitCode() == 1);
}

// systemctl --user with the exit code kept (backend batch70):
// runTool collapses every failure to false and does not kill
// a hung child, so a stop path that must distinguish "timer
// inactive" (is-active exit 3) from "could not ask" cannot
// use it. Trusted systemctl only, scrubbed env, bounded
// waits, kill on timeout; -1 = missing/unstartable/hung/
// crashed, never a confirmed result.
static int systemctlUserExit(const QStringList& args,
                             QString& output) {
    output.clear();
    const QString exe = trustedExe(QStringLiteral("systemctl"));
    if (exe.isEmpty()) return -1;
    QProcess p;
    p.setProcessEnvironment(trustedToolEnv(exe));
    p.setProgram(exe);
    p.setArguments(args);
    p.start();
    if (!p.waitForStarted(3000)) {
        p.kill(); waitProcessLive(p, 1000);
        return -1;
    }
    if (!waitProcessLive(p, 5000)) {
        p.kill(); waitProcessLive(p, 1000);
        return -1;
    }
    output = QString::fromUtf8(p.readAllStandardOutput())
                 .trimmed();
    return p.exitStatus() == QProcess::NormalExit
        ? p.exitCode() : -1;
}

// Generated user scripts (backend batch81): embed trusted
// absolute tools, never bare names under the script's pinned
// PATH (/usr/local first -- a shadow there ran hourly/monthly
// as the user). Coreutils fall back to their /usr/bin home,
// never a PATH lookup (diagnostics batch80 pattern).
// Generated user scripts/units (backend batch82): embed
// trusted absolute tools, never bare names under a pinned
// PATH (/usr/local first -- a shadow there ran hourly/
// weekly/continuously as the user). Coreutils fall back to
// their /usr/bin home, never a PATH lookup.
static QString coreToolPath(const QString& name) {
    const QString path = trustedExe(name);
    return path.isEmpty()
        ? QStringLiteral("/usr/bin/") + name : path;
}
static QString shellQuoted(QString value) {
    value.replace(QLatin1Char('\''),
                  QStringLiteral("'\\''"));
    return QLatin1Char('\'') + value + QLatin1Char('\'');
}
// Enabled is not running (batch74-81 class): a user timer/
// service that died at once never runs its script, so ON
// settle must verify is-active, not just re-read is-enabled.
// Empty = confirmed active; unknown = could-not-be-
// confirmed, never clean.
static QString userUnitNotActiveError(const QString& unit,
                                      const QString& what,
                                      const QString& noun) {
    QString out;
    systemctlUserExit(
        {QStringLiteral("--user"),
         QStringLiteral("is-active"), unit}, out);
    const QString word = out.trimmed();
    if (word == QStringLiteral("active")) return QString();
    const bool known =
        word == QStringLiteral("inactive")
        || word == QStringLiteral("failed")
        || word == QStringLiteral("activating")
        || word == QStringLiteral("deactivating");
    return known
        ? QObject::tr("%1 was turned on, but the %2 did not "
                      "stay running, so it may not run until "
                      "you sign in again.").arg(what, noun)
        : QObject::tr("%1 was turned on, but whether the %2 "
                      "is running could not be confirmed.")
              .arg(what, noun);
}
static QString userTimerNotActiveError(const QString& unit,
                                       const QString& what) {
    return userUnitNotActiveError(unit, what,
                                  QStringLiteral("timer"));
}

// Stop a user unit and prove it stopped (backend batch71):
// batch70 fixed family-location, but the other nine OFF paths
// (announce-time, backup-watch, archive-unused, trackpad
// guard, warranty, Screen Time share, live captions,
// diagnostics, family purchase/subscription sharing) still
// ignored the disable --now + daemon-reload results and
// deleted the unit files, so the toggle re-read off and
// claimed clean off while the loaded timer/service could
// keep running until sign-out. Persisted off (files removed)
// stays either way so the next sign-in is off; only disable
// exit 0 + reload exit 0 + unit inactive confirm the stop.
static bool stopUserUnitVerified(const QString& unit,
                                 const QStringList& files,
                                 bool* filesGone = nullptr) {
    QString out;
    const bool disabled = systemctlUserExit(
        {QStringLiteral("--user"), QStringLiteral("disable"),
         QStringLiteral("--now"), unit}, out) == 0;
    for (const QString& f : files) QFile::remove(f);
    if (filesGone) {
        *filesGone = true;
        for (const QString& f : files)
            if (QFile::exists(f)) *filesGone = false;
    }
    const bool reloaded = systemctlUserExit(
        {QStringLiteral("--user"),
         QStringLiteral("daemon-reload")}, out) == 0;
    const int activeExit = systemctlUserExit(
        {QStringLiteral("--user"), QStringLiteral("is-active"),
         unit}, out);
    const bool inactive = activeExit == 3
        || (activeExit > 0
            && (out == QStringLiteral("inactive")
                || out == QStringLiteral("failed")));
    return disabled && reloaded && inactive;
}

void PersonalInputBackend::setA11yToggle(const QString& key, bool on) {
    m_error.clear(); m_status.clear();
    QString error, offError, onError;
    auto boolStr = [](bool v) {
        return v ? QStringLiteral("true") : QStringLiteral("false");
    };
    if (key == QStringLiteral("screenReader")) {
        if (on) {
            const QString orca =
                trustedExe(QStringLiteral("orca"));
            if (orca.isEmpty()) {
                fail(tr("The Orca screen reader is not installed, so "
                        "there is nothing to turn on. Install Orca "
                        "from the Store, then turn this on."));
                return;
            }
            if (!writeText(screenReaderAutostart(),
                           QStringLiteral(
                               "[Desktop Entry]\nType=Application\n"
                               "Name=Screen Reader\nExec=")
                               + orca
                               + QStringLiteral(
                                     "\nX-GNOME-Autostart-enabled=true\n"),
                           error)
                || !iniSet(kaccessPath(), QStringLiteral("ScreenReader"),
                           QStringLiteral("Enabled"),
                           QStringLiteral("true"), error)) {
                fail(error); return;
            }
            if (!startTrustedDetached(orca, {})) {
                // Launch failure is not success (batch62, same
                // as the shell panel): roll autostart+flag back
                // so the toggle re-reads off, and say so.
                QFile::remove(screenReaderAutostart());
                QString ignored;
                iniSet(kaccessPath(), QStringLiteral("ScreenReader"),
                       QStringLiteral("Enabled"),
                       QStringLiteral("false"), ignored);
                readAll();
                fail(tr("The Orca screen reader failed to start, "
                        "so it was turned back off. Check the "
                        "Orca install, then turn this on again."));
                return;
            }
        } else {
            QFile::remove(screenReaderAutostart());
            if (!iniSet(kaccessPath(), QStringLiteral("ScreenReader"),
                        QStringLiteral("Enabled"),
                        QStringLiteral("false"), error)) {
                fail(error); return;
            }
            // Persisted off stays (next sign-in is off either
            // way); an unconfirmed stop is an honest error,
            // never a clean off (batch69).
            if (!stopA11yProcess(QStringLiteral("orca"))) {
                readAll();
                fail(tr("Screen reader is off for the next "
                        "sign-in, but the running Orca could not "
                        "be stopped, so it may keep speaking "
                        "until you sign out. Turn it on and off "
                        "again to retry."));
                return;
            }
        }
        readAll();
        if (m_screenReader != on)
            fail(tr("Screen reader did not re-read as written in "
                    "kaccessrc / autostart."));
        else emit changed();
        return;
    }
    if (key == QStringLiteral("announceTime")) {
        if (on) {
            // announce-time fallback (backend batch64): chain
            // every trusted speaker that exists, in preference
            // order, instead of baking only the first -- a
            // present-but-broken spd-say used to silence the
            // hourly time until this toggle was redone, even
            // with a working espeak installed.
            QStringList speakers;
            for (const QString& tool :
                 {QStringLiteral("spd-say"), QStringLiteral("espeak-ng"),
                  QStringLiteral("espeak")}) {
                const QString exe = trustedExe(tool);
                if (!exe.isEmpty()) speakers << exe;
            }
            if (speakers.isEmpty()) {
                fail(tr("No speech tool (spd-say or espeak) is "
                        "installed, so the time cannot be spoken. "
                        "Install one from the Store, then turn this "
                        "on."));
                return;
            }
            // Minimal real consumer: a systemd user timer that
            // speaks the hour. The service shells out to date so
            // the spoken text is always the current time.
            // spd-say/espeak do not expand $(...); wrap in sh.
            // Batch82: date was bare under the unit's pinned
            // PATH (/usr/local first); embed the trusted
            // absolute date like the speakers.
            const QString date = coreToolPath(
                QStringLiteral("date"));
            const QString spoken =
                QStringLiteral(" \\\"It is $$(") + date
                + QStringLiteral(" +%%H:%%M)\\\"");
            const QString wrapped =
                QStringLiteral("[Unit]\nDescription=Announce the time\n"
                               "[Service]\nType=oneshot\n"
                               "Environment=PATH=/usr/local/sbin:"
                               "/usr/local/bin:/usr/sbin:/usr/bin:"
                               "/sbin:/bin\n"
                               "ExecStart=/bin/sh -c \"")
                + speakers.join(
                      // $$ / %% are systemd escapes: the shell
                      // must receive $(<date> +%H:%M) literally.
                      spoken + QStringLiteral(" || "))
                + spoken + QStringLiteral("\"\n");
            if (!writeText(announceUnit(QStringLiteral("service")),
                           wrapped, error)
                || !writeText(announceUnit(QStringLiteral("timer")),
                              QStringLiteral(
                                  "[Unit]\nDescription=Announce the "
                                  "time hourly\n[Timer]\n"
                                  "OnCalendar=hourly\n"
                                  "Persistent=false\n[Install]\n"
                                  "WantedBy=timers.target\n"),
                              error)) {
                fail(error); return;
            }
            QString out;
            if (!runTool(QStringLiteral("systemctl"),
                         {QStringLiteral("--user"),
                          QStringLiteral("daemon-reload")}, out)
                || !runTool(QStringLiteral("systemctl"),
                            {QStringLiteral("--user"),
                             QStringLiteral("enable"),
                             QStringLiteral("--now"),
                             QStringLiteral("glass-announce-time.timer")},
                            out)) {
                QFile::remove(announceUnit(QStringLiteral("service")));
                QFile::remove(announceUnit(QStringLiteral("timer")));
                fail(tr("systemd could not enable the announce-time "
                        "timer: %1").arg(out));
                return;
            }
            onError = userUnitNotActiveError(
                QStringLiteral("glass-announce-time.timer"),
                tr("Announce-the-time"), tr("timer"));
        } else if (!stopUserUnitVerified(
                       QStringLiteral("glass-announce-time.timer"),
                       {announceUnit(QStringLiteral("service")),
                        announceUnit(QStringLiteral("timer"))})) {
            offError = tr(
                "Announce-the-time is off for the next sign-in, "
                "but stopping its timer could not be confirmed, "
                "so it may keep announcing the time until you "
                "sign out. Turn it on and off again to retry.");
        }
        readAll();
        if (!offError.isEmpty())
            fail(offError);
        else if (!onError.isEmpty())
            fail(onError);
        else if (m_announceTime != on)
            fail(tr("Announce-the-time timer did not re-read as "
                    "written."));
        else emit changed();
        return;
    }
    struct Target { const char* file; const char* section;
                    const char* iniKey; };
    static const QMap<QString, Target> targets = {
        {QStringLiteral("stickyKeys"),
         {"kaccess", "Keyboard", "StickyKeys"}},
        {QStringLiteral("slowKeys"), {"kaccess", "Keyboard", "SlowKeys"}},
        {QStringLiteral("mouseKeys"), {"kaccess", "Mouse", "MouseKeys"}},
        {QStringLiteral("flashAlerts"), {"kaccess", "Bell", "VisibleBell"}},
        {QStringLiteral("zoomEffect"), {"kwin", "Plugins", "zoomEnabled"}},
        {QStringLiteral("invertColours"),
         {"kwin", "Plugins", "invertEnabled"}},
    };
    const auto it = targets.constFind(key);
    if (it == targets.constEnd()) {
        fail(tr("Unknown accessibility row: %1").arg(key));
        return;
    }
    const QString path = QString::fromLatin1(it->file)
            == QStringLiteral("kwin") ? kwinPath() : kaccessPath();
    if (!iniSet(path, QString::fromLatin1(it->section),
                QString::fromLatin1(it->iniKey), boolStr(on), error)) {
        fail(error); return;
    }
    readAll();
    kwinReconfigure();
    const bool confirmed = key == QStringLiteral("stickyKeys") ? m_stickyKeys
        : key == QStringLiteral("slowKeys") ? m_slowKeys
        : key == QStringLiteral("mouseKeys") ? m_mouseKeys
        : key == QStringLiteral("flashAlerts") ? m_flashAlerts
        : key == QStringLiteral("zoomEffect") ? m_zoomEffect
                                              : m_invertColours;
    if (confirmed != on)
        fail(tr("The setting did not re-read as written in %1.")
                 .arg(QFileInfo(path).fileName()));
    else {
        emit changed();
        if (key == QStringLiteral("invertColours"))
            verifyKwinEffectStuck(key, on, tr("Invert colours"));
    }
}

void PersonalInputBackend::setTextHighlight(const QString& label) {
    m_error.clear(); m_status.clear();
    const QString path = configDir() + QStringLiteral("/kdeglobals");
    const QString section = QStringLiteral("Colors:Selection");
    QString error;
    if (label == tr("Automatic")) {
        if (!iniRemoveKey(path, section,
                          QStringLiteral("BackgroundNormal"), error)
            || !iniRemoveKey(path, section,
                             QStringLiteral("ForegroundNormal"), error)) {
            fail(error); return;
        }
    } else {
        QString colour = QStringLiteral("128,128,128"); // Graphite
        if (label == tr("Accent")) {
            colour = iniGet(path, QStringLiteral("General"),
                            QStringLiteral("AccentColor"), QString());
            if (colour.isEmpty())
                colour = QStringLiteral("61,174,233"); // Breeze blue
        }
        if (!iniSet(path, section, QStringLiteral("BackgroundNormal"),
                    colour, error)
            || !iniSet(path, section,
                       QStringLiteral("ForegroundNormal"),
                       QStringLiteral("255,255,255"), error)) {
            fail(error); return;
        }
    }
    readAll();
    if (m_textHighlight != label)
        fail(tr("Text highlight colour was set to %1, but kdeglobals "
                "still reports %2.").arg(label, m_textHighlight));
    else emit changed();
}

void PersonalInputBackend::addPreferredLanguage(const QString& label) {
    m_error.clear(); m_status.clear();
    const QString code = label == tr("Hindi") ? QStringLiteral("hi")
        : label == tr("Marathi") ? QStringLiteral("mr")
                                 : QStringLiteral("en");
    const QString path = configDir() + QStringLiteral("/plasma-localerc");
    QStringList langs =
        iniGet(path, QStringLiteral("Translations"),
               QStringLiteral("LANGUAGE"), QString())
            .split(QLatin1Char(':'), Qt::SkipEmptyParts);
    if (!langs.contains(code)) langs << code;
    QString error;
    if (!iniSet(path, QStringLiteral("Translations"),
                QStringLiteral("LANGUAGE"),
                langs.join(QLatin1Char(':')), error)) {
        fail(error); return;
    }
    readAll();
    if (!m_preferredLanguages.contains(label))
        fail(tr("%1 was added, but plasma-localerc still reports %2.")
                 .arg(label, m_preferredLanguages));
    else {
        m_status = tr("Preferred languages apply to new sessions: %1")
                       .arg(m_preferredLanguages);
        emit changed();
    }
}

void PersonalInputBackend::setDragStyle(const QString& label) {
    m_error.clear(); m_status.clear();
    if (label == tr("Three-finger drag")) {
        fail(tr("Three-finger drag is not a libinput feature, so it "
                "cannot be applied to this trackpad. Standard and "
                "Drag lock are the real choices."));
        return;
    }
    const bool lock = label == tr("Drag lock");
    QString error;
    if (!writeDeviceValue(true, QStringLiteral("TapAndDrag"),
                          QStringLiteral("true"), error)
        || !writeDeviceValue(true, QStringLiteral("TapAndDragLock"),
                             lock ? QStringLiteral("true")
                                  : QStringLiteral("false"),
                             error)) {
        fail(error); return;
    }
    readAll();
    kwinReconfigure();
    if (m_dragStyle != label)
        fail(tr("Dragging style was set to %1, but kcminputrc still "
                "reports %2.").arg(label, m_dragStyle));
    else emit changed();
}

void PersonalInputBackend::openPrinterAdmin() {
    m_error.clear(); m_status.clear();
    const QString opener =
        trustedExe(QStringLiteral("xdg-open"));
    if (opener.isEmpty()) {
        fail(tr("xdg-open is not installed, so the CUPS admin page "
                "cannot be opened."));
        return;
    }
    if (!startTrustedDetached(
            opener, {QStringLiteral("http://localhost:631/admin")})) {
        fail(tr("Could not open the CUPS admin page "
                "(http://localhost:631/admin)."));
        return;
    }
    m_status = tr("CUPS admin opened in your browser — adding a "
                  "printer there asks for administrator sign-in.");
    emit changed();
}

void PersonalInputBackend::openPasswordManager() {
    m_error.clear(); m_status.clear();
    // The Password manager picker (shared customize/
    // autofill-manager) decides what opens here. Settings
    // never reads or writes secret material; encrypted
    // import/export lives in the manager itself.
    const QString manager = autofillManager();
    if (manager == QStringLiteral("Glass Passwords")) {
        const QString path = trustedExe(
            QStringLiteral("glass-passwords"));
        if (path.isEmpty()) {
            fail(tr("Password manager is set to Glass "
                    "Passwords, but glass-passwords is not "
                    "installed — install it or choose System "
                    "keyring above."));
            return;
        }
        if (!startTrustedDetached(path, {})) {
            fail(tr("Could not start glass-passwords."));
            return;
        }
        m_status = tr("Opened Glass Passwords — your chosen "
                      "password manager.");
        emit changed();
        return;
    }
    if (manager != QStringLiteral("System keyring")) {
        fail(tr("Password manager is set to \"%1\", which is "
                "not a choice Settings knows — pick Glass "
                "Passwords or System keyring above.")
                 .arg(manager));
        return;
    }
    for (const QString& exe : {QStringLiteral("kwalletmanager6"),
                               QStringLiteral("kwalletmanager5"),
                               QStringLiteral("seahorse"),
                               QStringLiteral("gnome-secrets")}) {
        const QString path = trustedExe(exe);
        if (path.isEmpty()) continue;
        if (!startTrustedDetached(path, {})) {
            fail(tr("Could not start %1.").arg(exe));
            return;
        }
        m_status = tr("Opened %1 (system keyring) — import "
                      "and encrypted export are in its menus.")
                       .arg(exe);
        emit changed();
        return;
    }
    fail(tr("Password manager is set to System keyring, but "
            "no keyring manager is installed (kwalletmanager, "
            "seahorse or gnome-secrets), so there is nothing "
            "to import or export with."));
}

// Shortcut categories -> kglobalshortcutsrc sections. A single-key
// category (Mission Control) restores just that binding; the rest remove
// the whole section so KGlobalAccel defaults apply again.
struct ShortcutCategory {
    QStringList sections;
    QString singleKey; // in sections.first(), when set
};
static ShortcutCategory shortcutCategory(const QString& category) {
    if (category == QStringLiteral("Mission Control")
        || category == QStringLiteral("Overview"))
        return {{QStringLiteral("kwin")},
                QStringLiteral("Mission Control")};
    if (category == QStringLiteral("Search"))
        return {{QStringLiteral("org.kde.krunner.desktop")}, QString()};
    if (category == QStringLiteral("Screenshots"))
        return {{QStringLiteral("org.kde.spectacle.desktop")}, QString()};
    if (category == QStringLiteral("Accessibility"))
        return {{QStringLiteral("kaccess")}, QString()};
    if (category == QStringLiteral("Input Sources"))
        return {{QStringLiteral("Keyboard Layout Switcher")}, QString()};
    if (category == QStringLiteral("Function Keys"))
        return {{QStringLiteral("kmix"),
                 QStringLiteral("org.kde.kmix.desktop"),
                 QStringLiteral("mediacontrol")},
                QString()};
    if (category == QStringLiteral("Launcher & Dock"))
        return {{QStringLiteral("org.kde.plasmashell"),
                 QStringLiteral("plasmashell")},
                QString()};
    if (category == QStringLiteral("Keyboard"))
        return {{QStringLiteral("kwin")}, QString()};
    return {{}, QString()}; // App Shortcuts: per-app sections
}
static QString shortcutsPath() {
    return configDir() + QStringLiteral("/kglobalshortcutsrc");
}

QString PersonalInputBackend::shortcutSummary(const QString& category) {
    const ShortcutCategory cat = shortcutCategory(category);
    if (cat.sections.isEmpty())
        return tr("Per-app sections in kglobalshortcutsrc");
    int bound = 0;
    for (const QString& section : cat.sections) {
        const QMap<QString, QString> entries =
            iniSection(shortcutsPath(), section);
        for (auto it = entries.constBegin(); it != entries.constEnd();
             ++it) {
            if (!cat.singleKey.isEmpty() && it.key() != cat.singleKey)
                continue;
            const QString binding =
                it.value().section(QLatin1Char(','), 0, 0).trimmed();
            if (!binding.isEmpty()
                && binding != QStringLiteral("none"))
                ++bound;
        }
    }
    return bound > 0
        ? tr("%1 custom binding(s)").arg(bound)
        : tr("System defaults");
}

void PersonalInputBackend::restoreShortcuts(const QString& category) {
    m_error.clear(); m_status.clear();
    const ShortcutCategory cat = shortcutCategory(category);
    if (cat.sections.isEmpty()) {
        fail(tr("App shortcuts are stored per app in "
                "kglobalshortcutsrc; restore them from the app's "
                "own section there."));
        return;
    }
    QString error;
    if (!cat.singleKey.isEmpty()) {
        if (!iniRemoveKey(shortcutsPath(), cat.sections.first(),
                          cat.singleKey, error)) {
            fail(error); return;
        }
    } else {
        for (const QString& section : cat.sections)
            if (!iniRemoveSection(shortcutsPath(), section, error)) {
                fail(error); return;
            }
    }
    readAll();
    if (shortcutSummary(category) != tr("System defaults"))
        fail(tr("%1 shortcuts were restored, but kglobalshortcutsrc "
                "still reports custom bindings.").arg(category));
    else {
        m_status = tr("%1 shortcuts restored to system defaults "
                      "(kglobalshortcutsrc).").arg(category);
        emit changed();
    }
}

void PersonalInputBackend::setFirewallBlockAll(bool on) {
    m_error.clear(); m_status.clear();
    const QString firewallCmd =
        trustedExe(QStringLiteral("firewall-cmd"));
    const QString ufwExe = trustedExe(QStringLiteral("ufw"));
    const bool firewalld = !firewallCmd.isEmpty();
    const bool ufw = !ufwExe.isEmpty();
    if (!firewalld && !ufw) {
        fail(tr("No firewall tool found (firewalld / ufw), so "
                "incoming connections cannot be blocked. Install "
                "one from the Store, then turn this on."));
        return;
    }
    if (trustedExe(QStringLiteral("pkexec"))
            .isEmpty()) {
        fail(tr("pkexec is not installed, so administrator approval "
                "cannot be asked for the firewall change."));
        return;
    }
    // One pkexec, fixed command string (no user input in it).
    // Turning block-all on also enables the firewall, or the
    // policy would sit in a config file nothing enforces.
    // Batch79: tools travel as trusted absolute argv, never
    // bare names the root shell resolves; ufw on must also
    // report Status: active in the same root shell (its
    // settle re-read is the config file alone, which reads
    // DROP while nothing enforces it), firewalld on is
    // verified is-active after pkexec below.
    const QString systemctl =
        trustedExe(QStringLiteral("systemctl"));
    if (firewalld && on && systemctl.isEmpty()) {
        fail(tr("systemctl is not installed, so starting "
                "firewalld cannot be confirmed."));
        return;
    }
    const QString script = firewalld
        ? (on ? QStringLiteral(
                    "\"$1\" enable --now firewalld && "
                    "\"$2\" --set-default-zone=drop")
              : QStringLiteral(
                    "\"$2\" --set-default-zone=public"))
        : (on ? QStringLiteral(
                    "\"$2\" default deny incoming && "
                    "\"$2\" --force enable && "
                    "s=$(\"$2\" status); "
                    "case \"$s\" in *\"Status: active\"*) ;; "
                    "*) echo vision-ufw-inactive; exit 3;; esac")
              : QStringLiteral(
                    "\"$2\" default allow incoming"));
    QString out, err;
    if (!runCapture(QStringLiteral("pkexec"),
                    {QStringLiteral("sh"), QStringLiteral("-c"),
                     script, QStringLiteral("sh"), systemctl,
                     firewalld ? firewallCmd : ufwExe},
                    out, err, 120000)) {
        if (out.contains(QStringLiteral("vision-ufw-inactive")))
            fail(tr("Block-all was turned on, but it did not "
                    "stay running, so it may not take effect "
                    "until you restart."));
        else
            fail(tr("The firewall change failed: %1")
                     .arg(err.isEmpty() ? out : err));
        return;
    }
    readAll();
    if (on && firewalld) {
        const QString verify = verifySystemUnitRunning(
            QStringLiteral("firewalld"), tr("Block-all"));
        if (!verify.isEmpty()) { fail(verify); return; }
    }
    if (firewalld) {
        QString zone, error;
        if (!runCapture(QStringLiteral("firewall-cmd"),
                        {QStringLiteral("--get-default-zone")}, zone, error, 3000)) {
            fail(tr("Could not verify the firewall zone. %1").arg(error));
            return;
        }
        m_firewallBlockAll = zone == QStringLiteral("drop")
            || zone == QStringLiteral("block");
    }
    if (m_firewallBlockAll != on)
        fail(tr("Block-all was turned %1, but %2 still reports it %3.")
                 .arg(on ? tr("on") : tr("off"),
                      firewalld ? QStringLiteral("firewalld")
                                : QStringLiteral("ufw"),
                      m_firewallBlockAll ? tr("on") : tr("off")));
    else {
        m_status = on
            ? tr("Incoming connections are now blocked by default (%1).")
                  .arg(firewalld ? QStringLiteral("firewalld")
                                 : QStringLiteral("ufw"))
            : tr("Incoming connections follow the normal %1 policy again.")
                  .arg(firewalld ? QStringLiteral("firewalld")
                                 : QStringLiteral("ufw"));
        emit changed();
    }
}

void PersonalInputBackend::importSettings() {
    m_error.clear(); m_status.clear();
    QString docs = QStandardPaths::writableLocation(
        QStandardPaths::DocumentsLocation);
    if (docs.isEmpty()) docs = QDir::homePath();
    const QString path =
        docs + QStringLiteral("/vision-settings-export.txt");
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly)) {
        fail(tr("No export file at %1 — use Export settings first, "
                "or put an export there.").arg(path));
        return;
    }
    // Format is the one SettingsBackend::exportSettings writes:
    // two titled sections of "  key = value" lines.
    QSettings local(QStringLiteral("GlassOS"),
                    QStringLiteral("glass-settings"));
    QSettings shared(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-ui"));
    QSettings* target = nullptr;
    int applied = 0;
    for (const QString& raw :
         QString::fromUtf8(in.readAll()).split(QLatin1Char('\n'))) {
        const QString line = raw.trimmed();
        if (line.startsWith(QStringLiteral("Settings preferences")))
            target = &local;
        else if (line.startsWith(
                     QStringLiteral("Shared personalisation")))
            target = &shared;
        else if (target && line.contains(QStringLiteral(" = "))) {
            const QString key =
                line.section(QStringLiteral(" = "), 0, 0).trimmed();
            const QString value =
                line.section(QStringLiteral(" = "), 1).trimmed();
            if (key.isEmpty()) continue;
            if (value == QStringLiteral("true")
                || value == QStringLiteral("false"))
                target->setValue(key, value == QStringLiteral("true"));
            else
                target->setValue(key, value);
            ++applied;
        }
    }
    if (applied == 0) {
        fail(tr("%1 contains no settings entries to import.")
                 .arg(path));
        return;
    }
    local.sync();
    shared.sync();
    readAll();
    m_status = tr("Imported %1 setting(s) from %2.").arg(applied).arg(path);
    emit changed();
}

void PersonalInputBackend::setCalendarSystem(const QString& label) {
    m_error.clear(); m_status.clear();
    const QString value = label == tr("Buddhist")
            ? QStringLiteral("buddhist")
        : label == tr("Islamic") ? QStringLiteral("islamic-civil")
                                 : QStringLiteral("gregorian");
    QString error;
    if (!iniSet(configDir() + QStringLiteral("/kdeglobals"),
                QStringLiteral("Locale"),
                QStringLiteral("CalendarSystem"), value, error)) {
        fail(error); return;
    }
    readAll();
    if (m_calendarSystem != label)
        fail(tr("Calendar was set to %1, but kdeglobals still "
                "reports %2.").arg(label, m_calendarSystem));
    else {
        m_status = tr("Calendar system applies to KDE apps in new "
                      "sessions.");
        emit changed();
    }
}

void PersonalInputBackend::setTiledMargins(bool on) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!iniSet(kwinPath(), QStringLiteral("Tiling"),
                QStringLiteral("padding"),
                on ? QStringLiteral("8") : QStringLiteral("0"),
                error)) {
        fail(error); return;
    }
    readAll(); kwinReconfigure();
    if (m_tiledMargins != on)
        fail(tr("Tiled-window margins did not re-read as written "
                "in kwinrc."));
    else emit changed();
}

void PersonalInputBackend::togglePrivateFolder(const QString& path) {
    m_error.clear(); m_status.clear();
    const QString folder = expandHome(path.trimmed());
    if (folder.isEmpty() || !QFileInfo(folder).isDir()) {
        fail(tr("%1 is not a folder on this computer.").arg(path));
        return;
    }
    QString keyName;
    QStringList entries = balooExcludeList(&keyName);
    bool present = false;
    for (const QString& e : entries)
        if (expandHome(e.trimmed()) == folder) present = true;
    if (present) {
        QStringList kept;
        for (const QString& e : entries)
            if (expandHome(e.trimmed()) != folder) kept << e;
        entries = kept;
    } else {
        entries << folder;
    }
    QString error;
    if (!iniSet(configDir() + QStringLiteral("/baloofilerc"),
                QStringLiteral("General"), keyName,
                entries.join(QLatin1Char(',')), error)) {
        fail(error); return;
    }
    readAll();
    bool nowPresent = false;
    for (const QString& e : balooExcludeList())
        if (expandHome(e.trimmed()) == folder) nowPresent = true;
    if (nowPresent == present)
        fail(tr("Private folders did not re-read as written in "
                "baloofilerc."));
    else {
        m_status = present
            ? tr("%1 is no longer excluded from Baloo/Dolphin "
                 "file search. %2.").arg(folder, m_privateFolders)
            : tr("%1 is now excluded from Baloo/Dolphin file "
                 "search. %2.").arg(folder, m_privateFolders);
        emit changed();
    }
}

void PersonalInputBackend::rebuildSearchIndex() {
    m_error.clear(); m_status.clear();
    QString tool =
        trustedExe(QStringLiteral("balooctl6"));
    if (tool.isEmpty())
        tool = trustedExe(
            QStringLiteral("balooctl"));
    if (tool.isEmpty()) {
        fail(tr("balooctl6 is not installed, so there is no Baloo "
                "file index to rebuild. Vision Search does not "
                "use that index."));
        return;
    }
    QString out, err;
    if (!runCapture(tool, {QStringLiteral("purge")}, out, err,
                    30000)) {
        fail(tr("Baloo index purge failed: %1")
                 .arg(err.isEmpty() ? out : err));
        return;
    }
    QString statusOut, statusErr;
    const bool statusOk = runCapture(
        tool, {QStringLiteral("status")}, statusOut, statusErr,
        10000);
    readAll();
    m_status = statusOk && !statusOut.isEmpty()
        ? tr("Baloo index purged — Dolphin file search "
             "re-indexes in the background. %1")
              .arg(statusOut.section(QLatin1Char('\n'), 0, 0))
        : tr("Baloo index purged — Dolphin file search "
             "re-indexes in the background.");
    emit changed();
}

void PersonalInputBackend::setBackupAuto(const QString& label) {
    m_error.clear(); m_status.clear();
    if (trustedExe(QStringLiteral("pkexec"))
            .isEmpty()) {
        fail(tr("pkexec is not installed, so administrator "
                "approval cannot be asked for the backup timer."));
        return;
    }
    const QString destDir = etcRoot() + QStringLiteral("/systemd/system");
    QString out, err;
    bool ok = false;
    if (label == tr("Manually")) {
        // Timer only: glass-backup.service stays, carrying the
        // on-battery policy for when automatic backups return.
        // Batch72: the old `disable 2>/dev/null; rm;
        // daemon-reload` checked only the reload exit, so a
        // failed disable (timer still loaded/active) or a
        // failed rm read as clean off. Verify the end state
        // in the same root shell: rm + reload succeeded, the
        // timer file is gone, the unit is not enabled, and
        // is-active reports inactive/failed. (Disable exit
        // alone is not required: disabling an already-absent
        // timer fails, but the verified end state is off.)
        // systemctl travels as a trusted absolute path ($2),
        // never a bare name the root shell resolves.
        const QString systemctl =
            trustedExe(QStringLiteral("systemctl"));
        if (systemctl.isEmpty()) {
            fail(tr("systemctl is not installed, so stopping "
                    "the automatic snapshot timer cannot be "
                    "confirmed."));
            return;
        }
        ok = runCapture(
            QStringLiteral("pkexec"),
            {QStringLiteral("sh"), QStringLiteral("-c"),
             QStringLiteral(
                 "\"$2\" disable --now glass-backup.timer; "
                 "rm -f \"$1/glass-backup.timer\"; r=$?; "
                 "\"$2\" daemon-reload; l=$?; "
                 "state=$(\"$2\" is-active "
                 "glass-backup.timer 2>/dev/null); "
                 "en=$(\"$2\" is-enabled "
                 "glass-backup.timer 2>/dev/null); "
                 "[ \"$r\" -eq 0 ] && [ \"$l\" -eq 0 ] && "
                 "[ ! -e \"$1/glass-backup.timer\" ] && "
                 "[ \"$en\" != enabled ] && "
                 "{ [ \"$state\" = inactive ] || "
                 "[ \"$state\" = failed ]; }"),
             QStringLiteral("sh"), destDir, systemctl},
            out, err, 120000);
    } else {
        const QString snapper =
            trustedExe(QStringLiteral("snapper"));
        if (snapper.isEmpty()) {
            fail(tr("Snapper is not installed, so automatic "
                    "snapshots cannot run. Install snapper on "
                    "Btrfs, then retry."));
            return;
        }
        // Preserve the on-battery policy already on disk (or
        // the off default when no service exists yet).
        const QString service =
            backupServiceContent(backupOnBatteryFromDisk());
        const QString timer = QStringLiteral(
            "[Unit]\nDescription=Vision automatic snapshot\n\n"
            "[Timer]\nOnCalendar=%1\nPersistent=true\n\n"
            "[Install]\nWantedBy=timers.target\n")
            .arg(label == tr("Hourly") ? QStringLiteral("hourly")
                                       : QStringLiteral("daily"));
        const QString systemctl =
            trustedExe(QStringLiteral("systemctl"));
        if (systemctl.isEmpty()) {
            fail(tr("systemctl is not installed, so starting "
                    "the automatic snapshot timer cannot be "
                    "confirmed."));
            return;
        }
        ok = runCapture(
            QStringLiteral("pkexec"),
            {QStringLiteral("sh"), QStringLiteral("-c"),
             kRootInstallFn + QStringLiteral(
                 "vi \"$3/glass-backup.service\" 0644 \"$1\" && "
                 "vi \"$3/glass-backup.timer\" 0644 \"$2\" && "
                 "\"$4\" daemon-reload && "
                 "\"$4\" enable --now "
                 "glass-backup.timer"),
             QStringLiteral("sh"), service, timer, destDir,
             systemctl},
            out, err, 120000);
    }
    if (!ok) {
        // OFF unconfirmed (batch72): persisted off (timer file
        // removed) stays for the next restart, but a loaded
        // timer may still fire until then -- never clean off.
        if (label == tr("Manually"))
            fail(tr("Stopping the automatic snapshot timer "
                    "could not be confirmed, so a snapshot may "
                    "still be taken until you restart. Choose "
                    "Manually again to retry. %1")
                     .arg(err.isEmpty() ? out : err));
        else
            fail(tr("The backup timer change failed: %1")
                     .arg(err.isEmpty() ? out : err));
        return;
    }
    readAll();
    if (label != tr("Manually")) {
        const QString verify = verifySystemUnitRunning(
            QStringLiteral("glass-backup.timer"),
            tr("Automatic backup"));
        if (!verify.isEmpty()) { fail(verify); return; }
    }
    if (m_backupAuto != label)
        fail(tr("Automatic backup was set to %1, but the "
                "glass-backup timer still reports %2.")
                 .arg(label, m_backupAuto));
    else {
        m_status = label == tr("Manually")
            ? tr("Automatic snapshots are off; Back up now still "
                 "takes one.")
            : tr("A snapper snapshot will be taken %1 by the "
                 "glass-backup system timer.")
                  .arg(label.toLower());
        emit changed();
    }
}

void PersonalInputBackend::backupNow() {
    m_error.clear(); m_status.clear();
    const QString snapper =
        trustedExe(QStringLiteral("snapper"));
    if (snapper.isEmpty()) {
        fail(tr("Snapper is not installed, so no snapshot can be "
                "taken. Install snapper on Btrfs, then retry."));
        return;
    }
    if (trustedExe(QStringLiteral("pkexec"))
            .isEmpty()) {
        fail(tr("pkexec is not installed, so administrator "
                "approval cannot be asked for the snapshot."));
        return;
    }
    QString out, err;
    if (!runCapture(QStringLiteral("pkexec"),
                    {snapper, QStringLiteral("-c"),
                     QStringLiteral("root"),
                     QStringLiteral("create"),
                     QStringLiteral("--print-number"),
                     QStringLiteral("--description"),
                     QStringLiteral("Vision Settings backup")},
                    out, err, 300000)) {
        fail(tr("Snapshot failed: %1")
                 .arg(err.isEmpty() ? out : err));
        return;
    }
    bool numeric = false;
    const int number =
        out.section(QLatin1Char('\n'), -1).trimmed().toInt(&numeric);
    readAll();
    const SnapshotList snapshots = snapperSnapshots();
    bool confirmed = false;
    if (numeric && snapshots.ok)
        for (const auto& snap : snapshots.snaps)
            if (snap.first == number) confirmed = true;
    if (!confirmed)
        fail(tr("Snapper reported snapshot %1, but listing the "
                "root config does not show it.").arg(out));
    else {
        m_status = tr("Snapshot %1 created. Last backup: %2.")
                       .arg(number).arg(m_lastBackup);
        emit changed();
    }
}

void PersonalInputBackend::setBackupOnBattery(bool on) {
    m_error.clear(); m_status.clear();
    if (trustedExe(QStringLiteral("pkexec"))
            .isEmpty()) {
        fail(tr("pkexec is not installed, so administrator "
                "approval cannot be asked for the backup "
                "service."));
        return;
    }
    const QString service = backupServiceContent(on);
    const QString destDir =
        etcRoot() + QStringLiteral("/systemd/system");
    const QString systemctl =
        trustedExe(QStringLiteral("systemctl"));
    if (systemctl.isEmpty()) {
        fail(tr("systemctl is not installed, so reloading "
                "the backup service cannot be confirmed."));
        return;
    }
    QString out, err;
    // Install the service (policy carrier) even when no timer
    // exists yet, so the choice is real state the next
    // setBackupAuto preserves -- not a saved preference.
    const bool ok = runCapture(
        QStringLiteral("pkexec"),
        {QStringLiteral("sh"), QStringLiteral("-c"),
         kRootInstallFn + QStringLiteral(
             "vi \"$2/glass-backup.service\" 0644 \"$1\" && "
             "\"$3\" daemon-reload"),
         QStringLiteral("sh"), service, destDir, systemctl},
        out, err, 120000);
    if (!ok) {
        fail(tr("The backup service change failed: %1")
                 .arg(err.isEmpty() ? out : err));
        return;
    }
    readAll();
    if (m_backupOnBattery != on)
        fail(tr("Back up on battery was turned %1, but "
                "glass-backup.service does not confirm it.")
                 .arg(on ? tr("on") : tr("off")));
    else {
        m_status = on
            ? tr("Automatic snapshots will run on battery "
                 "power too.")
            : tr("Automatic snapshots wait for mains power; "
                 "Back up now still takes one any time.");
        emit changed();
    }
}

void PersonalInputBackend::setBackupNotifyOldDeleted(bool on) {
    m_error.clear(); m_status.clear();
    QString error, offError, onError;
    if (on) {
        const QString snapper =
            trustedExe(QStringLiteral("snapper"));
        if (snapper.isEmpty()) {
            fail(tr("Snapper is not installed, so there are no "
                    "snapshots whose deletion could be "
                    "reported."));
            return;
        }
        const QString notify =
            trustedExe(
                QStringLiteral("notify-send"));
        if (notify.isEmpty()) {
            fail(tr("notify-send is not installed, so deleted "
                    "backups could not be announced."));
            return;
        }
        // Diff watcher: snapshot numbers seen last run vs now.
        // First run only seeds the state file. Batch81: the
        // script ran bare mkdir/awk/sort/mktemp/comm/tr/cp
        // under its pinned PATH (/usr/local first), masked a
        // snapper failure behind exit 0, let an awk/sort
        // failure read as "everything deleted", and advanced
        // the state even when the notify failed, so the
        // deletion notice was lost. Trusted absolute tools
        // embedded; any failure exits nonzero WITHOUT
        // touching state, so the next hourly run retries and
        // a broken list never reads as deletions.
        // First run only seeds the state file. Batch101: a
        // snapper failure used to exit 0 (hourly unit success,
        // deletions never checked, seed at turn-on ignored so
        // the row claimed notices anyway) and a notify failure
        // still advanced the seen state, losing that deletion
        // forever. Failures now exit 1 with the state untouched
        // (a broken list never reads as "everything was
        // deleted", a failed notice retries next hour), and
        // the state advances by atomic mv only after notify.
        const QString scriptPath = backupWatchScriptPath();
        const QString script = QStringLiteral(
            "#!/bin/sh\n"
            "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
            "/usr/bin:/sbin:/bin; export PATH\n"
            "# Managed by Vision Settings: report deleted "
            "snapshots.\n"
            "snap=%1\n"
            "ns=%2\n"
            "dir=${XDG_STATE_HOME:-$HOME/.local/state}"
            "/vision-os\n"
            "'%3' -p \"$dir\" || exit 1\n"
            "tmp=$('%4') || exit 1\n"
            "raw=$('%4') || exit 1\n"
            "trap \"'%5' -f \\\"$tmp\\\" \\\"$raw\\\"\" EXIT\n"
            "\"$snap\" --csvout -c root list > \"$raw\" "
            "2>/dev/null || { echo 'backup-watch: snapper list failed, "
            "keeping seen state' >&2; exit 1; }\n"
            "'%6' -F, '$2 ~ /^[0-9]+$/ && $2 > 0 "
            "{print $2}' \"$raw\" > \"$tmp\" || exit 1\n"
            "'%7' -o \"$tmp\" \"$tmp\" || exit 1\n"
            "state=\"$dir/backup-snapshots.seen\"\n"
            "if [ -f \"$state\" ]; then\n"
            "  gone=$('%8' -23 \"$state\" \"$tmp\") || exit 1\n"
            "  if [ -n \"$gone\" ]; then\n"
            "    list=$(printf '%s' \"$gone\" "
            "| '%9' '\\n' ' ') || exit 1\n"
            "    \"$ns\" -a Vision 'Old backups deleted' "
            "\"Snapshot(s) $list are no longer kept.\" "
            "|| exit 1\n"
            "  fi\n"
            "fi\n"
            "'__MV__' \"$tmp\" \"$state\" || exit 1\n")
            .arg(shellQuoted(snapper), shellQuoted(notify),
                 coreToolPath(QStringLiteral("mkdir")),
                 coreToolPath(QStringLiteral("mktemp")),
                 coreToolPath(QStringLiteral("rm")),
                 coreToolPath(QStringLiteral("awk")),
                 coreToolPath(QStringLiteral("sort")),
                 coreToolPath(QStringLiteral("comm")),
                 coreToolPath(QStringLiteral("tr")))
            .replace(QStringLiteral("__MV__"),
                     coreToolPath(QStringLiteral("mv")));
        const QString service = QStringLiteral(
            "[Unit]\nDescription=Vision: report deleted "
            "backups\n\n[Service]\nType=oneshot\n"
            "ExecStart=/bin/sh \"%1\"\n").arg(scriptPath);
        const QString timer = QStringLiteral(
            "[Unit]\nDescription=Vision: hourly deleted-"
            "backup check\n\n[Timer]\nOnBootSec=5min\n"
            "OnUnitActiveSec=1h\nPersistent=true\n\n"
            "[Install]\nWantedBy=timers.target\n");
        if (!writeText(scriptPath, script, error)
            || !writeText(backupWatchUnit(
                              QStringLiteral("service")),
                          service, error)
            || !writeText(backupWatchUnit(
                              QStringLiteral("timer")),
                          timer, error)) {
            fail(error); return;
        }
        QString out;
        if (!runTool(QStringLiteral("systemctl"),
                     {QStringLiteral("--user"),
                      QStringLiteral("daemon-reload")}, out)
            || !runTool(QStringLiteral("systemctl"),
                        {QStringLiteral("--user"),
                         QStringLiteral("enable"),
                         QStringLiteral("--now"),
                         QStringLiteral(
                             "glass-backup-watch.timer")},
                        out)) {
            QFile::remove(backupWatchUnit(
                QStringLiteral("service")));
            QFile::remove(backupWatchUnit(
                QStringLiteral("timer")));
            fail(tr("systemd could not enable the "
                    "deleted-backup watcher: %1").arg(out));
            return;
        }
        onError = userTimerNotActiveError(
            QStringLiteral("glass-backup-watch.timer"),
            tr("Deleted-backup notifications"));
        // Seed now, so only deletions after this moment are
        // reported (not ones that already happened). The
        // seed run is the first real check: its failure
        // (snapper broken, notify failed, state unwritable)
        // must read honest, never clean on.
        QString seedOut;
        if (onError.isEmpty()
            && !runTool(QStringLiteral("/bin/sh"),
                        {scriptPath}, seedOut))
            onError = tr("Deleted-backup notifications are on, but the first deleted-backup check failed: Settings could not check which snapshots are kept, so deletions may not be reported until the hourly check succeeds.");
    } else if (!stopUserUnitVerified(
                   QStringLiteral("glass-backup-watch.timer"),
                   {backupWatchUnit(QStringLiteral("service")),
                    backupWatchUnit(QStringLiteral("timer"))})) {
        offError = tr(
            "Deleted-backup notifications are off for the next "
            "sign-in, but stopping the watcher timer could not "
            "be confirmed, so it may keep checking until you "
            "sign out. Turn it on and off again to retry.");
    }
    readAll();
    if (!offError.isEmpty())
        fail(offError);
    else if (!onError.isEmpty())
        fail(onError);
    else if (m_backupNotifyOldDeleted != on)
        fail(tr("The deleted-backup watcher did not re-read "
                "as written."));
    else {
        m_status = on
            ? tr("You will be notified when an old snapshot "
                 "is deleted (checked hourly).")
            : tr("Deleted-backup notifications are off.");
        emit changed();
    }
}

void PersonalInputBackend::setEfiBootNext(const QString& label) {
    m_error.clear(); m_status.clear();
    readAll();
    if (m_efiBootOptions == QStringList{tr("Not available")}) {
        fail(m_efiError.isEmpty()
                 ? tr("EFI boot entries are not available here.")
                 : m_efiError);
        return;
    }
    if (!m_efiBootOptions.contains(label)) {
        fail(tr("Unknown boot entry: %1").arg(label));
        return;
    }
    if (trustedExe(QStringLiteral("pkexec"))
            .isEmpty()) {
        fail(tr("pkexec is not installed, so administrator "
                "approval cannot be asked for the boot change."));
        return;
    }
    const QString efibootmgr =
        trustedExe(QStringLiteral("efibootmgr"));
    QStringList args = {efibootmgr};
    if (label == tr("Default (BootOrder)")) {
        args << QStringLiteral("-N"); // delete BootNext
    } else {
        // "Boot0001 · Name" -> -n 0001
        args << QStringLiteral("-n") << label.mid(4, 4);
    }
    QString out, err;
    if (!runCapture(QStringLiteral("pkexec"), args, out, err,
                    120000)) {
        fail(tr("Setting the next boot entry failed: %1")
                 .arg(err.isEmpty() ? out : err));
        return;
    }
    readAll();
    if (m_efiBootNext != label)
        fail(tr("Next boot was set to %1, but efibootmgr still "
                "reports %2.").arg(label, m_efiBootNext));
    else {
        m_status = label == tr("Default (BootOrder)")
            ? tr("The next boot follows the normal EFI BootOrder.")
            : tr("The next boot only will start %1; after that "
                 "the normal BootOrder applies again.").arg(label);
        emit changed();
    }
}

static QString archiveUnit(const QString& ext) {
    return configDir()
        + QStringLiteral("/systemd/user/glass-archive-unused.") + ext;
}
void PersonalInputBackend::setArchiveUnused(bool on) {
    m_error.clear(); m_status.clear();
    QString error, offError, onError;
    if (on) {
        const QString flatpak =
            trustedExe(QStringLiteral("flatpak"));
        if (flatpak.isEmpty()) {
            fail(tr("Flatpak is not installed, so unused runtimes "
                    "cannot be archived."));
            return;
        }
        const QString service = QStringLiteral(
            "[Unit]\nDescription=Vision archive unused Flatpak "
            "runtimes\n\n[Service]\nType=oneshot\n"
            "UnsetEnvironment=FLATPAK_USER_DIR FLATPAK_SYSTEM_DIR FLATPAK_CONFIG_DIR FLATPAK_RUN_DIR FLATPAK_SYSTEM_CACHE_DIR XDG_DATA_HOME\n"
            "Environment=HOME=%h\n"
            "ExecStart=%1 uninstall --user --unused -y\n")
            .arg(flatpak);
        const QString timer = QStringLiteral(
            "[Unit]\nDescription=Vision archive unused Flatpak "
            "runtimes monthly\n\n[Timer]\nOnCalendar=monthly\n"
            "Persistent=true\n\n[Install]\n"
            "WantedBy=timers.target\n");
        if (!writeText(archiveUnit(QStringLiteral("service")),
                       service, error)
            || !writeText(archiveUnit(QStringLiteral("timer")),
                          timer, error)) {
            fail(error); return;
        }
        QString out;
        if (!runTool(QStringLiteral("systemctl"),
                     {QStringLiteral("--user"),
                      QStringLiteral("daemon-reload")}, out)
            || !runTool(QStringLiteral("systemctl"),
                        {QStringLiteral("--user"),
                         QStringLiteral("enable"),
                         QStringLiteral("--now"),
                         QStringLiteral("glass-archive-unused.timer")},
                        out)) {
            QFile::remove(archiveUnit(QStringLiteral("service")));
            QFile::remove(archiveUnit(QStringLiteral("timer")));
            fail(tr("systemd could not enable the archive-unused "
                    "timer: %1").arg(out));
            return;
        }
        // Batch82: ExecStart already ran the trusted absolute
        // flatpak (no bare tool); ON settle still only
        // re-read is-enabled, so a timer that died at once
        // read clean on. Verify it stayed running.
        onError = userUnitNotActiveError(
            QStringLiteral("glass-archive-unused.timer"),
            tr("Archive-unused"), tr("timer"));
    } else if (!stopUserUnitVerified(
                   QStringLiteral("glass-archive-unused.timer"),
                   {archiveUnit(QStringLiteral("service")),
                    archiveUnit(QStringLiteral("timer"))})) {
        offError = tr(
            "Archive-unused is off for the next sign-in, but "
            "stopping its timer could not be confirmed, so it "
            "may keep archiving until you sign out. Turn it on "
            "and off again to retry.");
    }
    readAll();
    if (!offError.isEmpty())
        fail(offError);
    else if (!onError.isEmpty())
        fail(onError);
    else if (m_archiveUnused != on)
        fail(tr("Archive-unused timer did not re-read as written."));
    else emit changed();
}

void PersonalInputBackend::setFnStandardKeys(bool on) {
    m_error.clear(); m_status.clear();
    const QString fnmodePath = sysRoot()
        + QStringLiteral("/module/hid_apple/parameters/fnmode");
    if (!QFile::exists(fnmodePath)) {
        fail(tr("The hid_apple driver is not loaded, so there is "
                "no Apple keyboard function-key mode to set on "
                "this computer."));
        return;
    }
    if (trustedExe(QStringLiteral("pkexec"))
            .isEmpty()) {
        fail(tr("pkexec is not installed, so administrator "
                "approval cannot be asked for the keyboard "
                "change."));
        return;
    }
    const QString value = on ? QStringLiteral("2")
                             : QStringLiteral("1");
    const QString confContent =
        QStringLiteral("options hid_apple fnmode=%1\n").arg(value);
    QString out, err;
    if (!runCapture(
            QStringLiteral("pkexec"),
            {QStringLiteral("sh"), QStringLiteral("-c"),
             kRootInstallFn + QStringLiteral(
                 "printf %s \"$1\" > \"$2\" && "
                 "vi \"$4\" 0644 \"$3\""),
             QStringLiteral("sh"), value, fnmodePath, confContent,
             etcRoot() + QStringLiteral("/modprobe.d/hid_apple.conf")},
            out, err, 120000)) {
        fail(tr("Setting the function-key mode failed: %1")
                 .arg(err.isEmpty() ? out : err));
        return;
    }
    readAll();
    if (m_fnStandardKeys != on)
        fail(tr("Function-key mode was set to fnmode=%1, but "
                "hid_apple still reports it %2.")
                 .arg(value, m_fnStandardKeys ? tr("on") : tr("off")));
    else emit changed();
}

void PersonalInputBackend::resetAllSettings() {
    m_error.clear(); m_status.clear();
    // The two stores Export/Import already round-trip: Settings-
    // local preferences and the shared personalisation store the
    // shell watches (defaults apply live). KDE/system config
    // files (kwinrc, kcminputrc, ...) are not touched.
    QSettings local(QStringLiteral("GlassOS"),
                    QStringLiteral("glass-settings"));
    QSettings shared(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-ui"));
    const int before = local.allKeys().size()
        + shared.allKeys().size();
    local.clear();
    shared.clear();
    local.sync();
    shared.sync();
    QSettings localCheck(QStringLiteral("GlassOS"),
                         QStringLiteral("glass-settings"));
    QSettings sharedCheck(QStringLiteral("GlassOS"),
                          QStringLiteral("glass-ui"));
    const int after = localCheck.allKeys().size()
        + sharedCheck.allKeys().size();
    readAll();
    if (after != 0)
        fail(tr("Settings were reset, but %1 stored value(s) "
                "still re-read.").arg(after));
    else {
        m_status = before > 0
            ? tr("Reset %1 stored setting(s) to defaults. "
                 "KDE/system configuration was not touched.")
                  .arg(before)
            : tr("No stored Vision settings — defaults already "
                 "apply.");
        emit changed();
    }
}

void PersonalInputBackend::resetNetwork() {
    m_error.clear(); m_status.clear();
    if (trustedExe(QStringLiteral("nmcli")).isEmpty()) {
        fail(tr("Wi-Fi is unavailable on this computer."));
        return;
    }
    auto listUuids = [](QStringList& uuids, QString& error) {
        QString out, err;
        if (!runCapture(QStringLiteral("nmcli"),
                        {QStringLiteral("-t"), QStringLiteral("-f"),
                         QStringLiteral("UUID"),
                         QStringLiteral("connection"),
                         QStringLiteral("show")},
                        out, err, 10000)) {
            error = err.isEmpty() ? out : err;
            return false;
        }
        uuids = out.split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        for (QString& uuid : uuids) uuid = uuid.trimmed();
        uuids.removeAll(QString());
        return true;
    };
    QStringList uuids;
    QString error;
    if (!listUuids(uuids, error)) {
        fail(tr("NetworkManager could not list profiles: %1")
                 .arg(error));
        return;
    }
    int deleted = 0;
    for (const QString& uuid : uuids) {
        QString out, err;
        if (!runCapture(QStringLiteral("nmcli"),
                        {QStringLiteral("connection"),
                         QStringLiteral("delete"), uuid},
                        out, err, 15000)) {
            readAll();
            fail(tr("Deleted %1 of %2 profile(s), then "
                    "NetworkManager refused %3: %4")
                     .arg(deleted).arg(uuids.size()).arg(uuid)
                     .arg(err.isEmpty() ? out : err));
            return;
        }
        ++deleted;
    }
    QStringList remaining;
    if (!listUuids(remaining, error)) {
        fail(tr("Profiles were deleted, but re-listing failed: %1")
                 .arg(error));
        return;
    }
    readAll();
    if (!remaining.isEmpty())
        fail(tr("Network reset deleted %1 profile(s), but %2 "
                "still re-read.").arg(deleted).arg(remaining.size()));
    else {
        m_status = deleted > 0
            ? tr("Forgot %1 network profile(s).").arg(deleted)
            : tr("No saved network profiles to forget.");
        emit changed();
    }
}

// KWin can silently revert an effect flag it cannot load
// (invert / colour-blindness shaders on VM renderers): the
// ini re-read right after writing confirms, then reconfigure
// flips it back and the toggle just never stays on, with no
// error (Dec 23 VM sweep). Re-read once KWin has settled and
// say so honestly instead of leaving a dead toggle.
void PersonalInputBackend::verifyKwinEffectStuck(
        const QString& key, bool on, const QString& label) {
    const int gen = ++m_kwinVerifyGen;
    QTimer::singleShot(2500, this, [this, key, on, label, gen] {
        if (gen != m_kwinVerifyGen) return; // newer toggle won
        readAll();
        const bool now = key == QStringLiteral("invertColours")
                ? m_invertColours : m_colourFilters;
        if (now != on) {
            fail(tr("%1 could not stay %2 — KWin turned the "
                    "effect back off, which happens when its "
                    "shader cannot run on this graphics "
                    "driver.")
                     .arg(label, on ? tr("on") : tr("off")));
        } else {
            emit changed();
        }
    });
}

void PersonalInputBackend::setKwinToggle(const QString& key, bool on) {
    m_error.clear(); m_status.clear();
    QString error;
    const QString boolStr = on ? QStringLiteral("true")
                               : QStringLiteral("false");
    bool ok = false;
    if (key == QStringLiteral("colourFilters"))
        ok = iniSet(kwinPath(), QStringLiteral("Plugins"),
                    QStringLiteral("colorblindnesscorrectionEnabled"),
                    boolStr, error);
    else if (key == QStringLiteral("zoomFocusTracking"))
        ok = iniSet(kwinPath(), QStringLiteral("Effect-zoom"),
                    QStringLiteral("EnableFocusTracking"), boolStr,
                    error);
    else if (key == QStringLiteral("zoomScrollGesture"))
        // Empty modifier set = no scroll gesture; Meta+Ctrl is
        // KWin's own default combination.
        ok = iniSet(kwinPath(), QStringLiteral("Effect-zoom"),
                    QStringLiteral("ScrollGestureModKeys"),
                    on ? QStringLiteral("Meta+Ctrl") : QString(),
                    error);
    else if (key == QStringLiteral("groupWindows"))
        ok = iniSet(kwinPath(), QStringLiteral("Windows"),
                    QStringLiteral("AutogroupSimilarWindows"), boolStr,
                    error);
    else if (key == QStringLiteral("separateSpaces"))
        // Both spellings KWin 6.7+ reads/writes for per-output
        // virtual desktops; older KWin ignores both (row says so).
        ok = iniSet(kwinPath(), QStringLiteral("Desktops"),
                    QStringLiteral("perOutputVirtualDesktops"),
                    boolStr, error)
            && iniSet(kwinPath(), QStringLiteral("Windows"),
                      QStringLiteral("PerOutputVirtualDesktops"),
                      boolStr, error);
    else {
        fail(tr("Unknown window row: %1").arg(key));
        return;
    }
    if (!ok) { fail(error); return; }
    readAll();
    kwinReconfigure();
    const bool confirmed =
        key == QStringLiteral("colourFilters") ? m_colourFilters
        : key == QStringLiteral("zoomFocusTracking")
            ? m_zoomFocusTracking
        : key == QStringLiteral("zoomScrollGesture")
            ? m_zoomScrollGesture
        : key == QStringLiteral("groupWindows") ? m_groupWindows
                                                : m_separateSpaces;
    if (confirmed != on)
        fail(tr("The setting did not re-read as written in kwinrc."));
    else {
        emit changed();
        if (key == QStringLiteral("colourFilters"))
            verifyKwinEffectStuck(key, on, tr("Colour filters"));
    }
}

void PersonalInputBackend::setZoomStyle(const QString& label) {
    m_error.clear(); m_status.clear();
    // Full screen = zoom effect, Magnify region = magnifier
    // effect; KWin treats them as mutually exclusive, so both
    // plugin flags are written every time.
    const bool zoom = label == tr("Full screen");
    const bool magnifier = label == tr("Magnify region");
    if (!zoom && !magnifier && label != tr("Off")) {
        fail(tr("Unknown zoom style: %1").arg(label));
        return;
    }
    QString error;
    if (!iniSet(kwinPath(), QStringLiteral("Plugins"),
                QStringLiteral("zoomEnabled"),
                zoom ? QStringLiteral("true")
                     : QStringLiteral("false"), error)
        || !iniSet(kwinPath(), QStringLiteral("Plugins"),
                   QStringLiteral("magnifierEnabled"),
                   magnifier ? QStringLiteral("true")
                             : QStringLiteral("false"), error)) {
        fail(error); return;
    }
    readAll();
    kwinReconfigure();
    if (m_zoomStyle != label)
        fail(tr("Zoom style was set to %1, but kwinrc still "
                "reports %2.").arg(label, m_zoomStyle));
    else emit changed();
}

void PersonalInputBackend::setZoomStep(double value) {
    m_error.clear(); m_status.clear();
    const double clamped = qBound(0.0, value, 1.0);
    const double factor = 1.05 + 0.95 * clamped;
    QString error;
    if (!iniSet(kwinPath(), QStringLiteral("Effect-zoom"),
                QStringLiteral("ZoomFactor"),
                QString::number(factor, 'f', 3), error)) {
        fail(error); return;
    }
    readAll();
    kwinReconfigure();
    if (qAbs(m_zoomStep - clamped) > 0.01)
        fail(tr("Zoom step did not re-read as written in kwinrc."));
    else emit changed();
}

void PersonalInputBackend::setOverviewGesture(const QString& label) {
    m_error.clear(); m_status.clear();
    const bool on = label == tr("Swipe up with four fingers");
    if (!on && label != tr("Off")) {
        fail(tr("Unknown Mission Control gesture: %1").arg(label));
        return;
    }
    QString error;
    if (!iniSet(kwinPath(),
                QStringLiteral("Effect-glass-mission-control"),
                QStringLiteral("GestureEnabled"),
                on ? QStringLiteral("true")
                   : QStringLiteral("false"), error)
        // Stock Overview never comes back as a side effect.
        || !iniSet(kwinPath(), QStringLiteral("Plugins"),
                   QStringLiteral("overviewEnabled"),
                   QStringLiteral("false"), error)) {
        fail(error); return;
    }
    readAll();
    kwinReconfigure();
    if (m_overviewGesture != label)
        fail(tr("Mission Control gesture was set to %1, but kwinrc still "
                "reports %2.").arg(label, m_overviewGesture));
    else emit changed();
}

// Trackpad guard: the timer script below is the consumer. It
// re-checks /proc/bus/input/devices every 20s and flips each
// detected trackpad's kcminputrc [Libinput] Enabled flag, then
// asks KWin to reconfigure. Env hooks match the backend's own
// (GLASS_SETTINGS_PROC_INPUT / XDG_CONFIG_HOME) so the harness
// can run the exact shipped script against fixtures -- batch501:
// the proc hook is harness-temp-regular only in the script too,
// else the real proc node (procinput.h).
static QString trackpadGuardUnit(const QString& ext) {
    return configDir()
        + QStringLiteral("/systemd/user/glass-trackpad-guard.")
        + ext;
}
static QString trackpadGuardScriptPath() {
    QString data = qEnvironmentVariable("XDG_DATA_HOME");
    if (data.isEmpty())
        data = QDir::homePath() + QStringLiteral("/.local/share");
    return data + QStringLiteral("/vision-os/glass-trackpad-guard.py");
}
static QString trackpadGuardScript(const QString& busctl) {
    return QString::fromUtf8(R"PY(#!/usr/bin/env python3
# Vision OS trackpad guard: disable the built-in trackpad in
# kcminputrc while a mouse is present, re-enable it otherwise.
import os, re, stat, subprocess, sys

# batch501: fixture hook honoured only under the test harness
# for a canonical temp regular file; a leaked env must not
# hang this 20s timer on a FIFO or spoof devices (procinput.h).
proc = "/proc/bus/input/devices"
if os.environ.get("GLASS_SETTINGS_TEST_HARNESS") == "1":
    cand = os.path.realpath(os.environ.get(
        "GLASS_SETTINGS_PROC_INPUT", ""))
    if cand.startswith(("/tmp/", "/var/tmp/", "/dev/shm/")):
        try:
            if stat.S_ISREG(os.stat(cand).st_mode):
                proc = cand
        except OSError:
            pass
cfg = os.environ.get("XDG_CONFIG_HOME") or os.path.expanduser(
    "~/.config")
path = os.path.join(cfg, "kcminputrc")

devices, cur = [], {}
try:
    lines = open(proc).read(262144).splitlines()
except OSError as e:
    # Unreadable device list is failure, not "no trackpad":
    # exiting 0 left the guard silently doing nothing.
    print("trackpad guard: cannot read %s: %s" % (proc, e),
          file=sys.stderr)
    sys.exit(1)
for line in lines + [""]:
    if not line.strip():
        if cur.get("name") and len(cur["name"]) <= 128 and not any(
                c in "[]" or ord(c) < 32 or ord(c) == 127
                for c in cur["name"]):
            devices.append(cur)
        cur = {}
    elif line.startswith("I:"):
        v = re.search(r"Vendor=([0-9a-fA-F]+)", line)
        p = re.search(r"Product=([0-9a-fA-F]+)", line)
        cur["vendor"] = int(v.group(1), 16) if v else 0
        cur["product"] = int(p.group(1), 16) if p else 0
    elif line.startswith("N: Name="):
        cur["name"] = line[8:].strip().strip('"')
    elif line.startswith("H: Handlers="):
        cur["handlers"] = line[12:].strip()

def is_pad(d):
    n = d["name"].lower()
    return any(k in n for k in
               ("touchpad", "trackpad", "glidepoint", "touch pad"))

pads = [d for d in devices if is_pad(d)]
mouse = any(not is_pad(d) and "mouse" in d.get("handlers", "")
            and "keyboard" not in d["name"].lower()
            for d in devices)
if not pads:
    sys.exit(0)
want = "false" if mouse else "true"

try:
    text = open(path).read()
except OSError:
    text = ""
out, changed = text, False
for d in pads:
    header = "[Libinput][%d][%d][%s]" % (
        d.get("vendor", 0), d.get("product", 0), d["name"])
    lines = out.split("\n")
    start = next((i for i, l in enumerate(lines)
                  if l.strip() == header), None)
    if start is None:
        if out and not out.endswith("\n"):
            out += "\n"
        out += header + "\nEnabled=" + want + "\n"
        changed = True
        continue
    end = next((i for i in range(start + 1, len(lines))
                if lines[i].strip().startswith("[")), len(lines))
    key = next((i for i in range(start + 1, end)
                if lines[i].split("=", 1)[0].strip() == "Enabled"),
               None)
    if key is None:
        lines.insert(end, "Enabled=" + want)
        changed = True
    elif lines[key].split("=", 1)[1].strip() != want:
        lines[key] = "Enabled=" + want
        changed = True
    out = "\n".join(lines)
if changed:
    try:
        os.makedirs(cfg, exist_ok=True)
        with open(path, "w") as f:
            f.write(out)
    except OSError as e:
        print("trackpad guard: cannot write %s: %s" % (path, e),
              file=sys.stderr)
        sys.exit(1)
    # Trusted absolute busctl (batch82: bare "busctl" was a
    # PATH lookup from the unit), result checked: KWin never
    # reconfiguring meant the written flag did nothing until
    # sign-in while the guard exited 0. On failure revert
    # the file so the next 20s run retries the change
    # instead of seeing "no change" forever.
    r = subprocess.run([BUSCTL, "--user", "call",
                        "org.kde.KWin", "/KWin",
                        "org.kde.KWin", "reconfigure"],
                       stdout=subprocess.DEVNULL,
                       stderr=subprocess.DEVNULL)
    if r.returncode != 0:
        try:
            with open(path, "w") as f:
                f.write(text)
        except OSError:
            pass
        print("trackpad guard: KWin reconfigure failed",
              file=sys.stderr)
        sys.exit(1)
)PY").replace(QStringLiteral("BUSCTL"),
              shellQuoted(busctl));
}

void PersonalInputBackend::setTrackpadGuard(bool on) {
    m_error.clear(); m_status.clear();
    QString error, offError, onError;
    if (on) {
        const QString python =
            trustedExe(QStringLiteral("python3"));
        if (python.isEmpty()) {
            fail(tr("python3 is not installed, so the trackpad "
                    "guard cannot run."));
            return;
        }
        bool havePad = false;
        for (const InputDevice& d : inputDevices())
            havePad = havePad || d.touchpad;
        if (!havePad) {
            fail(tr("No trackpad was found on this computer, so "
                    "there is nothing to guard."));
            return;
        }
        const QString service = QStringLiteral(
            "[Unit]\nDescription=Vision trackpad guard\n\n"
            "[Service]\nType=oneshot\nExecStart=%1 \"%2\"\n")
            .arg(python, trackpadGuardScriptPath());
        const QString timer = QStringLiteral(
            "[Unit]\nDescription=Vision trackpad guard check\n\n"
            "[Timer]\nOnBootSec=20s\nOnUnitActiveSec=20s\n\n"
            "[Install]\nWantedBy=timers.target\n");
        if (!writeText(trackpadGuardScriptPath(),
                       trackpadGuardScript(coreToolPath(
                           QStringLiteral("busctl"))),
                       error)
            || !writeText(trackpadGuardUnit(QStringLiteral("service")),
                          service, error)
            || !writeText(trackpadGuardUnit(QStringLiteral("timer")),
                          timer, error)) {
            fail(error); return;
        }
        QString out;
        if (!runTool(QStringLiteral("systemctl"),
                     {QStringLiteral("--user"),
                      QStringLiteral("daemon-reload")}, out)
            || !runTool(QStringLiteral("systemctl"),
                        {QStringLiteral("--user"),
                         QStringLiteral("enable"),
                         QStringLiteral("--now"),
                         QStringLiteral("glass-trackpad-guard.timer")},
                        out)
            || !runTool(QStringLiteral("systemctl"),
                        {QStringLiteral("--user"),
                         QStringLiteral("start"),
                         QStringLiteral("glass-trackpad-guard.service")},
                        out)) {
            QFile::remove(trackpadGuardUnit(QStringLiteral("service")));
            QFile::remove(trackpadGuardUnit(QStringLiteral("timer")));
            fail(tr("systemd could not enable the trackpad guard "
                    "timer: %1").arg(out));
            return;
        }
        onError = userUnitNotActiveError(
            QStringLiteral("glass-trackpad-guard.timer"),
            tr("The trackpad guard"), tr("timer"));
    } else {
        if (!stopUserUnitVerified(
                QStringLiteral("glass-trackpad-guard.timer"),
                {trackpadGuardUnit(QStringLiteral("service")),
                 trackpadGuardUnit(QStringLiteral("timer"))}))
            offError = tr(
                "The trackpad guard is off for the next "
                "sign-in, but stopping its timer could not be "
                "confirmed, so it may keep guarding until you "
                "sign out. Turn it on and off again to retry.");
        // Restore the trackpad: the guard may have left it off.
        QString ignored;
        writeDeviceValue(true, QStringLiteral("Enabled"),
                         QStringLiteral("true"), ignored);
        kwinReconfigure();
    }
    readAll();
    if (!offError.isEmpty())
        fail(offError);
    else if (!onError.isEmpty())
        fail(onError);
    else if (m_trackpadGuard != on)
        fail(tr("Trackpad guard timer did not re-read as written."));
    else emit changed();
}

void PersonalInputBackend::openInstaller() {
    m_error.clear(); m_status.clear();
    // Transfer and erase live in the installer; Settings only
    // opens it and never touches accounts, apps or files itself.
    const QString path = trustedExe(
        QStringLiteral("glass-installer"));
    if (path.isEmpty()) {
        fail(tr("The Vision OS installer (glass-installer) is not "
                "installed, so transfer and erase cannot be "
                "opened from here."));
        return;
    }
    if (!startTrustedDetached(path, {})) {
        fail(tr("Could not start the Vision OS installer."));
        return;
    }
    m_status = tr("Installer opened — transfer and erase are "
                  "there, nothing has been changed yet.");
    emit changed();
}

void PersonalInputBackend::setWalletFill(bool on) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!iniSet(configDir() + QStringLiteral("/kwalletrc"),
                QStringLiteral("Wallet"),
                QStringLiteral("Enabled"),
                on ? QStringLiteral("true")
                   : QStringLiteral("false"),
                error)) {
        fail(error); return;
    }
    readAll();
    if (m_walletFill != on)
        fail(tr("KDE Wallet setting did not re-read as written "
                "in kwalletrc."));
    else emit changed();
}

void PersonalInputBackend::setKdeConnectPlugin(
    const QString& pluginKey, const QString& label, bool on) {
    m_error.clear(); m_status.clear();
    const QStringList devices = kdeConnectDeviceDirs();
    if (devices.isEmpty()) {
        fail(tr("No paired KDE Connect device was found, so %1 "
                "has nothing to apply to. Pair your phone first "
                "in KDE Connect (install the KDE Connect app on "
                "the phone), then try again.").arg(label));
        return;
    }
    QString error;
    for (const QString& dir : devices) {
        if (!iniSet(dir + QStringLiteral("/config"),
                    QStringLiteral("Plugins"), pluginKey,
                    on ? QStringLiteral("true")
                       : QStringLiteral("false"),
                    error)) {
            fail(error); return;
        }
    }
    // Best-effort: a running daemon picks the plugin change up on
    // restart; not running (or a failed restart) still leaves the
    // written config, which applies when KDE Connect next starts.
    QString out, err;
    if (runCapture(QStringLiteral("pgrep"),
                   {QStringLiteral("-x"),
                    QStringLiteral("kdeconnectd")},
                   out, err, 3000))
        runCapture(QStringLiteral("systemctl"),
                   {QStringLiteral("--user"),
                    QStringLiteral("restart"),
                    QStringLiteral("app-org.kde.kdeconnect.daemon"
                                   "@autostart.service")},
                   out, err, 5000);
    readAll();
    const bool aggregate =
        pluginKey == QStringLiteral("kdeconnect_clipboardEnabled")
            ? m_sharedClipboard
        : pluginKey
                == QStringLiteral("kdeconnect_notificationsEnabled")
            ? m_phoneNotifications
            : m_handoffShare;
    if (aggregate != on) {
        fail(tr("%1 did not re-read as written in the KDE "
                "Connect device config.").arg(label));
        return;
    }
    m_status = tr("%1 %2 for %3 paired KDE Connect device(s). "
                  "The same plugin must also be on in KDE "
                  "Connect on the phone.")
                   .arg(label, on ? tr("on") : tr("off"))
                   .arg(devices.size());
    emit changed();
}
void PersonalInputBackend::setSharedClipboard(bool on) {
    setKdeConnectPlugin(
        QStringLiteral("kdeconnect_clipboardEnabled"),
        tr("Shared clipboard"), on);
}
void PersonalInputBackend::setPhoneNotifications(bool on) {
    setKdeConnectPlugin(
        QStringLiteral("kdeconnect_notificationsEnabled"),
        tr("Notifications from phone"), on);
}
void PersonalInputBackend::setHandoffShare(bool on) {
    setKdeConnectPlugin(QStringLiteral("kdeconnect_shareEnabled"),
                        tr("Handoff"), on);
}

void PersonalInputBackend::setAppExpose(const QString& label) {
    m_error.clear(); m_status.clear();
    const bool on = label == tr("Swipe down with four fingers");
    if (!on && label != tr("Off")) {
        fail(tr("Unknown App Exposé gesture: %1").arg(label));
        return;
    }
    QString error;
    if (!iniSet(kwinPath(), QStringLiteral("Plugins"),
                QStringLiteral("presentwindowsEnabled"),
                on ? QStringLiteral("true")
                   : QStringLiteral("false"),
                error)) {
        fail(error); return;
    }
    readAll();
    kwinReconfigure();
    if (m_appExpose != label)
        fail(tr("App Exposé gesture was set to %1, but kwinrc "
                "still reports %2.").arg(label, m_appExpose));
    else emit changed();
}

void PersonalInputBackend::setShowWindowsMode(
        const QString& label) {
    m_error.clear(); m_status.clear();
    if (label != tr("All at Once")
        && label != tr("One at a Time")) {
        fail(tr("Unknown window grouping: %1").arg(label));
        return;
    }
    QString error;
    if (!iniSet(kwinPath(), QStringLiteral("TabBox"),
                QStringLiteral("ApplicationsMode"),
                label == tr("One at a Time")
                    ? QStringLiteral("1") : QStringLiteral("0"),
                error)) {
        fail(error); return;
    }
    readAll();
    kwinReconfigure();
    if (m_showWindowsMode != label)
        fail(tr("Window grouping was set to %1, but kwinrc "
                "still reports %2.")
                 .arg(label, m_showWindowsMode));
    else emit changed();
}

void PersonalInputBackend::setDeveloperMode(bool on) {
    m_error.clear(); m_status.clear();
    const QString proc = gatedTestRoot(
        "GLASS_SETTINGS_PROC_ROOT", QStringLiteral("/proc"));
    const QString scopePath =
        proc + QStringLiteral("/sys/kernel/yama/ptrace_scope");
    if (!QFile::exists(scopePath)) {
        fail(tr("The yama security module is not loaded, so "
                "there is no ptrace scope to relax on this "
                "computer."));
        return;
    }
    if (trustedExe(QStringLiteral("pkexec"))
            .isEmpty()) {
        fail(tr("pkexec is not installed, so administrator "
                "approval cannot be asked for the developer-mode "
                "change."));
        return;
    }
    // 0 = debuggers may inspect any same-user app; 1 = the
    // restricted distro default (only descendants).
    const QString value = on ? QStringLiteral("0")
                             : QStringLiteral("1");
    const QString confContent = QStringLiteral(
        "kernel.yama.ptrace_scope = %1\n").arg(value);
    QString out, err;
    if (!runCapture(
            QStringLiteral("pkexec"),
            {QStringLiteral("sh"), QStringLiteral("-c"),
             kRootInstallFn + QStringLiteral(
                 "printf %s \"$1\" > \"$2\" && "
                 "vi \"$4\" 0644 \"$3\""),
             QStringLiteral("sh"), value, scopePath, confContent,
             etcRoot() + QStringLiteral(
                 "/sysctl.d/99-vision-developer-mode.conf")},
            out, err, 120000)) {
        fail(tr("Setting developer mode failed: %1")
                 .arg(err.isEmpty() ? out : err));
        return;
    }
    readAll();
    if (m_developerMode != on)
        fail(tr("Developer mode was set to ptrace_scope=%1, "
                "but the kernel still reports it %2.")
                 .arg(value,
                      m_developerMode ? tr("on") : tr("off")));
    else emit changed();
}

void PersonalInputBackend::openAccountManager() {
    m_error.clear(); m_status.clear();
    // Sign-in (OAuth, passwords, 2FA) lives in the account
    // manager; Settings only opens it and collects nothing.
    const QVector<QPair<QString, QStringList>> candidates = {
        {QStringLiteral("kcmshell6"),
         {QStringLiteral("kcm_kaccounts")}},
        {QStringLiteral("systemsettings"),
         {QStringLiteral("kcm_kaccounts")}},
        {QStringLiteral("gnome-control-center"),
         {QStringLiteral("online-accounts")}},
    };
    for (const auto& candidate : candidates) {
        const QString path =
            trustedExe(candidate.first);
        if (path.isEmpty()) continue;
        if (!startTrustedDetached(path, candidate.second)) {
            fail(tr("Could not start %1.").arg(candidate.first));
            return;
        }
        m_status = tr("Account manager opened — sign-in happens "
                      "there, no password was collected here.");
        emit changed();
        return;
    }
    fail(tr("No system account manager is installed "
            "(KAccounts or GNOME Online Accounts), so accounts "
            "cannot be added from here yet."));
}

void PersonalInputBackend::openPairDevice() {
    m_error.clear(); m_status.clear();
    // Pairing itself (discovery, codes, trust) lives in the
    // Bluetooth wizard, or this app's own Bluetooth pane.
    const QString wizard = trustedExe(
        QStringLiteral("bluedevil-wizard"));
    if (!wizard.isEmpty()) {
        if (!startTrustedDetached(wizard, {})) {
            fail(tr("Could not start the Bluetooth pairing "
                    "wizard."));
            return;
        }
        m_status = tr("Pairing wizard opened.");
        emit changed();
        return;
    }
    const QString settings = trustedExe(
        QStringLiteral("glass-settings"));
    if (settings.isEmpty()) {
        fail(tr("Neither the Bluetooth pairing wizard "
                "(bluedevil-wizard) nor glass-settings was "
                "found, so pairing cannot be opened from here."));
        return;
    }
    if (!startTrustedDetached(
            settings, {QStringLiteral("--pane=Bluetooth")})) {
        fail(tr("Could not open Bluetooth settings."));
        return;
    }
    m_status = tr("Bluetooth settings opened — pair the device "
                  "there.");
    emit changed();
}

void PersonalInputBackend::setReceiveFrom(const QString& label) {
    m_error.clear(); m_status.clear();
    const bool contacts = label == tr("Contacts Only");
    const bool everyone = label == tr("Everyone for 10 Minutes");
    const bool noOne = label == tr("No One");
    if (!contacts && !everyone && !noOne) {
        fail(tr("Unknown nearby-sharing choice: %1").arg(label));
        return;
    }
    // Receiving = BlueZ OBEX user service; discoverability is
    // the controller flag. Both halves are set every time so
    // the three labels stay mutually exclusive, and any tool
    // failure is reported verbatim instead of snapping back.
    // batch1085: enable/disable --now, never bare start/stop
    // -- runtime-only meant No One resurrected at next
    // sign-in when obex was enabled, and Contacts/Everyone
    // vanished when it was not.
    QString out;
    if (!runTool(QStringLiteral("systemctl"),
                 GlassBluetoothSharing::systemctlArgs(!noOne),
                 out)) {
        fail(tr("Bluetooth file receiving could not be turned "
                "%1: %2")
                 .arg(noOne ? tr("off") : tr("on"), out));
        return;
    }
    QString btOut, btErr;
    if (everyone
        && !runCapture(QStringLiteral("bluetoothctl"),
                       {QStringLiteral("discoverable-timeout"),
                        QStringLiteral("600")},
                       btOut, btErr)) {
        fail(tr("The 10-minute discoverable timeout could not "
                "be set: %1")
                 .arg(btErr.isEmpty() ? btOut : btErr));
        return;
    }
    if (!runCapture(QStringLiteral("bluetoothctl"),
                    {QStringLiteral("discoverable"),
                     everyone ? QStringLiteral("on")
                              : QStringLiteral("off")},
                    btOut, btErr)
        || !btOut.contains(QStringLiteral("succeeded"))) {
        fail(tr("Bluetooth discoverability could not be turned "
                "%1: %2")
                 .arg(everyone ? tr("on") : tr("off"),
                      !btErr.isEmpty() ? btErr
                      : btOut.isEmpty()
                          ? tr("bluetoothctl did not confirm it")
                          : btOut));
        return;
    }
    m_status = everyone
        ? tr("Discoverable for 10 minutes — nearby devices can "
             "send you files over Bluetooth.")
        : contacts
              ? tr("Receiving from paired devices only; this "
                   "computer is not discoverable.")
              : tr("Nearby file receiving is off.");
    emit changed();
}

void PersonalInputBackend::openDisks() {
    m_error.clear(); m_status.clear();
    // Preparing another volume lives in the Disks app;
    // snapshots themselves stay on the root volume (snapper).
    for (const QString& exe : {QStringLiteral("glass-disks"),
                               QStringLiteral("gnome-disks"),
                               QStringLiteral("partitionmanager"),
                               QStringLiteral("gparted")}) {
        const QString path = trustedExe(exe);
        if (path.isEmpty()) continue;
        if (!startTrustedDetached(path, {})) {
            fail(tr("Could not start %1.").arg(exe));
            return;
        }
        m_status = tr("Disks opened — prepare the volume there; "
                      "snapshots stay on the root volume until "
                      "a backup target is configured.");
        emit changed();
        return;
    }
    fail(tr("No Disks app is installed (glass-disks, "
            "gnome-disks, partitionmanager or gparted), so "
            "another volume cannot be prepared from here."));
}

void PersonalInputBackend::setPreferTabs(bool on) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!iniSet(configDir() + QStringLiteral("/dolphinrc"),
                QStringLiteral("General"),
                QStringLiteral("OpenExternallyCalledFolderInNewTab"),
                on ? QStringLiteral("true")
                   : QStringLiteral("false"), error)) {
        fail(error); return;
    }
    readAll();
    if (m_preferTabs != on)
        fail(tr("Prefer tabs did not re-read as written in "
                "dolphinrc."));
    else emit changed();
}

void PersonalInputBackend::setCloseWindowsOnQuit(bool on) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!iniSet(configDir() + QStringLiteral("/ksmserverrc"),
                QStringLiteral("General"),
                QStringLiteral("loginMode"),
                on ? QStringLiteral("emptySession")
                   : QStringLiteral("restorePreviousLogout"),
                error)) {
        fail(error); return;
    }
    readAll();
    if (m_closeWindowsOnQuit != on)
        fail(tr("Session restore did not re-read as written in "
                "ksmserverrc."));
    else emit changed();
}

void PersonalInputBackend::setSwitchToSpace(bool on) {
    m_error.clear(); m_status.clear();
    QString error;
    if (!iniSet(kwinPath(), QStringLiteral("TabBox"),
                QStringLiteral("DesktopMode"),
                on ? QStringLiteral("0") : QStringLiteral("1"),
                error)) {
        fail(error); return;
    }
    readAll();
    kwinReconfigure();
    if (m_switchToSpace != on)
        fail(tr("Window switcher Space scope did not re-read as "
                "written in kwinrc."));
    else emit changed();
}


// ---- General subpages: Date & Time, Dictionary, Device
// Management, Backup restore (see header). ----

void PersonalInputBackend::setAutoTimeZone(bool on) {
    m_error.clear(); m_status.clear();
    if (trustedExe(QStringLiteral("pkexec"))
            .isEmpty()) {
        fail(tr("pkexec is not installed, so administrator "
                "approval cannot be asked for the time zone "
                "timer."));
        return;
    }
    const QString destDir =
        etcRoot() + QStringLiteral("/systemd/system");
    const QString scriptDest =
        etcRoot() + QStringLiteral("/vision/glass-autotz.sh");
    QString out, err;
    bool ok = false;
    if (!on) {
        // Batch72: same verified end state as the backup
        // timer off path -- rm + reload succeeded, timer /
        // service / script files gone, unit not enabled,
        // is-active inactive/failed. The old shell checked
        // only the daemon-reload exit. systemctl travels as
        // a trusted absolute path ($3).
        const QString systemctl =
            trustedExe(QStringLiteral("systemctl"));
        if (systemctl.isEmpty()) {
            fail(tr("systemctl is not installed, so stopping "
                    "the automatic time zone timer cannot be "
                    "confirmed."));
            return;
        }
        ok = runCapture(
            QStringLiteral("pkexec"),
            {QStringLiteral("sh"), QStringLiteral("-c"),
             QStringLiteral(
                 "\"$3\" disable --now glass-autotz.timer; "
                 "rm -f \"$1/glass-autotz.timer\" "
                 "\"$1/glass-autotz.service\" \"$2\"; r=$?; "
                 "\"$3\" daemon-reload; l=$?; "
                 "state=$(\"$3\" is-active "
                 "glass-autotz.timer 2>/dev/null); "
                 "en=$(\"$3\" is-enabled "
                 "glass-autotz.timer 2>/dev/null); "
                 "[ \"$r\" -eq 0 ] && [ \"$l\" -eq 0 ] && "
                 "[ ! -e \"$1/glass-autotz.timer\" ] && "
                 "[ ! -e \"$1/glass-autotz.service\" ] && "
                 "[ ! -e \"$2\" ] && "
                 "[ \"$en\" != enabled ] && "
                 "{ [ \"$state\" = inactive ] || "
                 "[ \"$state\" = failed ]; }"),
             QStringLiteral("sh"), destDir, scriptDest,
             systemctl},
            out, err, 120000);
    } else {
        const QString curl =
            trustedExe(QStringLiteral("curl"));
        const QString timedatectl = trustedExe(QStringLiteral("timedatectl"));
        if (curl.isEmpty() || timedatectl.isEmpty()) {
            fail(tr("curl and timedatectl are needed to look up "
                    "the network location's time zone; one of "
                    "them is not installed."));
            return;
        }
        // Test hook (inert when unset): zoneinfo tree root.
        const QString zoneinfo = gatedTestRoot(
            "GLASS_SETTINGS_ZONEINFO_ROOT",
            QStringLiteral("/usr/share/zoneinfo"));
        // Security batch631: curl -q (no ~/.curlrc steering:
        // insecure/proxy/output) + https-only --proto/
        // --proto-redir, same pinning as the installer fetches.
        // The script runs as root from the timer, so it trusts
        // nothing from the network: the reply must be a plain
        // zone name that exists in the zoneinfo tree, and it
        // is passed as one argument, never through a shell.
        // Offline / lookup failure exits 0 and changes nothing.
        const QString script = QStringLiteral(
            "#!/bin/sh\n"
            "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
            "/usr/bin:/sbin:/bin; export PATH\n"
            "# Managed by Vision Settings: set the system time "
            "zone\n# from the network (IP) location.\n"
            "zone=$(\"%1\" -q -fsS --proto '=https' "
            "--proto-redir '=https' --max-time 10 "
            "https://ipapi.co/timezone/ 2>/dev/null) || exit 0\n"
            "zone=$(printf %s \"$zone\" | tr -d ' \\r\\n\\t')\n"
            "case \"$zone\" in ''|*[!A-Za-z/_+-]*|/*|*..*) "
            "exit 0;; esac\n"
            "[ -f \"%2/$zone\" ] || exit 0\n"
            "cur=$(\"%3\" show -p Timezone --value "
            "2>/dev/null)\n"
            "[ \"$cur\" = \"$zone\" ] && exit 0\n"
            "exec \"%3\" set-timezone \"$zone\"\n")
            .arg(curl, zoneinfo, timedatectl);
        const QString service = QStringLiteral(
            "[Unit]\nDescription=Vision automatic time zone\n"
            "After=network-online.target\n"
            "Wants=network-online.target\n\n"
            "[Service]\nType=oneshot\n"
            "ExecStart=/bin/sh \"%1\"\n").arg(scriptDest);
        const QString timer = QStringLiteral(
            "[Unit]\nDescription=Vision automatic time zone\n\n"
            "[Timer]\nOnBootSec=2min\nOnUnitActiveSec=6h\n"
            "Persistent=true\n\n"
            "[Install]\nWantedBy=timers.target\n");
        const QString systemctl =
            trustedExe(QStringLiteral("systemctl"));
        if (systemctl.isEmpty()) {
            fail(tr("systemctl is not installed, so starting "
                    "the automatic time zone timer cannot be "
                    "confirmed."));
            return;
        }
        ok = runCapture(
            QStringLiteral("pkexec"),
            {QStringLiteral("sh"), QStringLiteral("-c"),
             kRootInstallFn + QStringLiteral(
                 "vi \"$4\" 0755 \"$1\" && "
                 "vi \"$5/glass-autotz.service\" 0644 \"$2\" && "
                 "vi \"$5/glass-autotz.timer\" 0644 \"$3\" && "
                 "\"$6\" daemon-reload && "
                 "\"$6\" enable --now "
                 "glass-autotz.timer && "
                 "\"$6\" start glass-autotz.service"),
             QStringLiteral("sh"), script, service,
             timer, scriptDest, destDir, systemctl},
            out, err, 120000);
    }
    if (!ok) {
        if (!on)
            fail(tr("Stopping the automatic time zone timer "
                    "could not be confirmed, so it may keep "
                    "changing the time zone until you restart. "
                    "Turn it off again to retry. %1")
                     .arg(err.isEmpty() ? out : err));
        else
            fail(tr("The automatic time zone change failed: %1")
                     .arg(err.isEmpty() ? out : err));
        return;
    }
    readAll();
    if (on) {
        const QString verify = verifySystemUnitRunning(
            QStringLiteral("glass-autotz.timer"),
            tr("Automatic time zone"));
        if (!verify.isEmpty()) { fail(verify); return; }
    }
    if (m_autoTimeZone != on)
        fail(tr("Automatic time zone was turned %1, but the "
                "glass-autotz timer does not confirm it.")
                 .arg(on ? tr("on") : tr("off")));
    else {
        m_status = on
            ? tr("The time zone will follow your network "
                 "location (checked every 6 hours).")
            : tr("Automatic time zone is off; the current "
                 "zone stays until you change it.");
        emit changed();
    }
}

void PersonalInputBackend::setManualDateTime(const QString& text) {
    m_error.clear(); m_status.clear();
    const QString trimmed = text.trimmed();
    QDateTime when = QDateTime::fromString(
        trimmed, QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    if (!when.isValid())
        when = QDateTime::fromString(
            trimmed, QStringLiteral("yyyy-MM-dd HH:mm"));
    if (!when.isValid() || when.date().year() < 2000
        || when.date().year() > 2100) {
        fail(tr("Enter the date and time as yyyy-MM-dd HH:mm, "
                "for example 2026-12-19 14:30."));
        return;
    }
    const QString timedatectl = trustedExe(QStringLiteral("timedatectl"));
    if (timedatectl.isEmpty()
        || trustedExe(QStringLiteral("pkexec")).isEmpty()) {
        fail(tr("timedatectl and pkexec are needed to set the "
                "system clock; one of them is not installed."));
        return;
    }
    const QString stamp =
        when.toString(QStringLiteral("yyyy-MM-dd HH:mm:ss"));
    QString out, err;
    if (!runCapture(
            QStringLiteral("pkexec"),
            {QStringLiteral("sh"), QStringLiteral("-c"),
             QStringLiteral("\"$1\" set-ntp false && "
                            "\"$1\" set-time \"$2\""),
             QStringLiteral("sh"), timedatectl, stamp},
            out, err, 120000)) {
        fail(tr("Setting the date and time failed: %1")
                 .arg(err.isEmpty() ? out : err));
        return;
    }
    // Re-read: network time must now be off, or the manual
    // clock would be overwritten at the next sync.
    QString showOut, showErr;
    const bool ntpOff = runCapture(
        timedatectl,
        {QStringLiteral("show"), QStringLiteral("-p"),
         QStringLiteral("NTP"), QStringLiteral("--value")},
        showOut, showErr, 8000)
        && showOut.trimmed() == QStringLiteral("no");
    readAll();
    if (!ntpOff)
        fail(tr("The clock was set to %1, but timedatectl does "
                "not confirm network time is off, so it may "
                "be overwritten.").arg(stamp));
    else {
        m_status = tr("Date and time set to %1. Network time "
                      "is off.").arg(stamp);
        emit changed();
    }
}

void PersonalInputBackend::downloadDictionaries() {
    m_error.clear(); m_status.clear();
    readAll();
    QStringList packages;
    if (m_dictEnglish != tr("Installed"))
        packages << QStringLiteral("hunspell-en_GB");
    if (m_thesaurus != tr("Installed"))
        packages << QStringLiteral("mythes-en");
    const bool indicMissing = m_dictHindi != tr("Installed")
        || m_dictMarathi != tr("Installed");
    if (packages.isEmpty()) {
        m_status = indicMissing
            ? tr("English dictionary and thesaurus are already "
                 "installed. Hindi and Marathi have no official "
                 "Arch package, so they cannot be downloaded "
                 "here.")
            : tr("All dictionaries are already installed.");
        emit changed();
        return;
    }
    const QString pacman =
        trustedExe(QStringLiteral("pacman"));
    if (pacman.isEmpty()
        || trustedExe(QStringLiteral("pkexec"))
               .isEmpty()) {
        fail(tr("pacman and pkexec are needed to install "
                "dictionary packages; one of them is not "
                "installed."));
        return;
    }
    QStringList args = {pacman, QStringLiteral("-S"),
                        QStringLiteral("--needed"),
                        QStringLiteral("--noconfirm")};
    args += packages;
    QString out, err;
    if (!runCapture(QStringLiteral("pkexec"), args, out, err,
                    600000)) {
        fail(tr("Installing %1 failed: %2")
                 .arg(packages.join(QStringLiteral(", ")),
                      err.isEmpty() ? out : err));
        return;
    }
    readAll();
    const bool englishOk = !packages.contains(
                               QStringLiteral("hunspell-en_GB"))
        || m_dictEnglish == tr("Installed");
    const bool thesaurusOk = !packages.contains(
                                 QStringLiteral("mythes-en"))
        || m_thesaurus == tr("Installed");
    if (!englishOk || !thesaurusOk)
        fail(tr("pacman reported success, but the dictionary "
                "files are still not on disk."));
    else {
        m_status = tr("Installed %1 for offline look-up.%2")
                       .arg(packages.join(QStringLiteral(", ")),
                            indicMissing
                                ? tr(" Hindi and Marathi have no "
                                     "official Arch package, so "
                                     "they were not downloaded.")
                                : QString());
        emit changed();
    }
}

void PersonalInputBackend::installProfile(const QString& path) {
    m_error.clear(); m_status.clear();
    QString local = path;
    if (local.startsWith(QStringLiteral("file://")))
        local = QUrl(local).toLocalFile();
    QFile f(local);
    if (!f.open(QIODevice::ReadOnly)) {
        fail(tr("Could not read %1.").arg(local));
        return;
    }
    const QByteArray content = f.read(5 * 1024 * 1024 + 1);
    if (content.size() > 5 * 1024 * 1024) {
        fail(tr("That file is too large to be a configuration "
                "profile."));
        return;
    }
    const QString text = QString::fromUtf8(content);
    if (!text.contains(QStringLiteral("PayloadType"))
        && !text.contains(QStringLiteral("PayloadOrganization"))) {
        fail(tr("That file is not a configuration profile: it "
                "carries no PayloadType or "
                "PayloadOrganization."));
        return;
    }
    QString name = QFileInfo(local).fileName();
    name.replace(QRegularExpression(
                     QStringLiteral("[^A-Za-z0-9._-]")),
                 QStringLiteral("_"));
    if (name.isEmpty() || name.startsWith(QLatin1Char('.')))
        name = QStringLiteral("profile.mobileconfig");
    if (trustedExe(QStringLiteral("pkexec"))
            .isEmpty()) {
        fail(tr("pkexec is not installed, so administrator "
                "approval cannot be asked to install the "
                "profile."));
        return;
    }
    const QString dest = etcRoot()
        + QStringLiteral("/vision/profiles/") + name;
    QString out, err;
    // The exact validated bytes travel on stdin; root writes a
    // mktemp sibling in the destination directory and renames.
    // Security batch636: a profile can carry Wi-Fi passwords,
    // VPN shared secrets and PKCS#12 private keys, so the
    // installed copy must never be world-readable (it was chmod
    // 0644 in a default-umask folder: every other local account
    // could read those secrets). File 0640 + folder 0750, grouped
    // to the installing user's primary group (pkexec sets
    // PKEXEC_UID) so Settings can still list profiles and read
    // the organisation name; no PKEXEC_UID fails closed to the
    // root group. Tightening the folder also protects profiles
    // installed world-readable by older builds.
    if (!runCaptureStdin(
            QStringLiteral("pkexec"),
            {QStringLiteral("sh"), QStringLiteral("-c"),
             QStringLiteral(
                 "d=$1; dir=$(dirname \"$d\"); g=0; "
                 "case \"$PKEXEC_UID\" in ''|*[!0-9]*) ;; *) "
                 "gg=$(id -g \"$PKEXEC_UID\" 2>/dev/null) "
                 "&& g=$gg;; esac; "
                 "mkdir -p \"$dir\" || exit 1; "
                 "chgrp \"$g\" \"$dir\" && chmod 0750 \"$dir\" "
                 "|| exit 1; "
                 "t=$(mktemp \"$d.vision.XXXXXX\") || exit 1; "
                 "cat > \"$t\" && chgrp \"$g\" \"$t\" "
                 "&& chmod 0640 \"$t\" "
                 "&& mv -f \"$t\" \"$d\" "
                 "|| { rm -f \"$t\"; exit 1; }"),
             QStringLiteral("sh"), dest},
            content, out, err, 120000)) {
        fail(tr("Installing the profile failed: %1")
                 .arg(err.isEmpty() ? out : err));
        return;
    }
    readAll();
    if (!QFile::exists(dest))
        fail(tr("The profile was installed, but %1 is not on "
                "disk.").arg(dest));
    else {
        m_status = tr("Profile installed to %1. No enrolment "
                      "agent applies its payloads yet, so "
                      "nothing on this computer changes until "
                      "one lands.").arg(dest);
        emit changed();
    }
}

void PersonalInputBackend::restoreSnapshot(const QString& label) {
    m_error.clear(); m_status.clear();
    static const QRegularExpression re(
        QStringLiteral("^#(\\d+)\\b"));
    const auto match = re.match(label);
    if (!match.hasMatch()
        || !m_snapshotOptions.contains(label)) {
        fail(tr("Choose a snapshot from the list first."));
        return;
    }
    const QString number = match.captured(1);
    const QString snapper =
        trustedExe(QStringLiteral("snapper"));
    if (snapper.isEmpty()
        || trustedExe(QStringLiteral("pkexec"))
               .isEmpty()) {
        fail(tr("snapper and pkexec are needed to restore a "
                "snapshot; one of them is not installed."));
        return;
    }
    QString out, err;
    if (!runCapture(
            QStringLiteral("pkexec"),
            {snapper, QStringLiteral("-c"),
             QStringLiteral("root"), QStringLiteral("rollback"),
             number},
            out, err, 300000)) {
        fail(tr("Restoring snapshot %1 failed: %2")
                 .arg(number, err.isEmpty() ? out : err));
        return;
    }
    readAll();
    m_status = tr("Snapshot %1 will be restored at the next "
                  "restart. Restart to finish; until then this "
                  "system keeps running as it is.").arg(number);
    emit changed();
}

void PersonalInputBackend::addInternetAccount(
        const QString& provider, const QString& emailIn,
        const QString& serverIn, bool mail, bool calendars,
        bool contacts, bool reminders, bool notes) {
    m_error.clear(); m_status.clear();
    const QString email = emailIn.trimmed();
    QString server = serverIn.trimmed();
    // OAuth providers sign in through the system account manager;
    // Settings collects no password for them (or anyone).
    if (provider == QStringLiteral("Google")
        || provider == QStringLiteral("Microsoft")
        || provider == QStringLiteral("Other")) {
        openAccountManager();
        return;
    }
    const bool wantMail = provider == QStringLiteral("Mail (IMAP)");
    const bool wantDav = provider == QStringLiteral("Calendar (CalDAV)");
    if (!wantMail && !wantDav) {
        fail(tr("Choose a provider first."));
        return;
    }
    // Validate every checked service before writing anything,
    // so a refused combination leaves no half-added account.
    if (mail && !wantMail) {
        fail(tr("Mail is set up with the Mail (IMAP) provider; "
                "choose it, or uncheck Mail."));
        return;
    }
    if ((calendars || contacts || reminders || notes) && !wantDav) {
        fail(tr("Calendars, Contacts, Reminders and Notes are "
                "set up with the Calendar (CalDAV) provider "
                "and its DAV server address; choose it, or "
                "uncheck them."));
        return;
    }
    if (!mail && !calendars && !contacts && !reminders && !notes) {
        fail(tr("Check a service so there is something to "
                "set up."));
        return;
    }
    static const QRegularExpression emailRe(QStringLiteral(
        "^[^@\\s]+@[^@\\s]+\\.[^@\\s]+$"));
    if (!emailRe.match(email).hasMatch()) {
        fail(tr("Enter the account email address."));
        return;
    }
    if (server.isEmpty()) {
        fail(wantMail
            ? tr("Enter the IMAP server host.")
            : tr("Enter the CalDAV server address."));
        return;
    }
    // Contacts/Notes sync through vdirsyncer; both tools must
    // exist before anything is written (see header).
    QString vdirsyncer;
    QString secretTool;
    if (contacts || notes) {
        vdirsyncer = trustedExe(QStringLiteral("vdirsyncer"));
        secretTool = trustedExe(QStringLiteral("secret-tool"));
        if (vdirsyncer.isEmpty() || secretTool.isEmpty()) {
            fail(tr("Contacts/Notes sync needs vdirsyncer and "
                    "secret-tool (libsecret), which are not "
                    "installed on this computer. Nothing was "
                    "added."));
            return;
        }
    }
    QStringList done;
    QString error;
    if (mail) {
        // Preserve name/SMTP already on file for the same
        // account; a different account starts clean rather than
        // inheriting another account's sending host.
        const QVariantMap old = mailAccount();
        const bool same = old.value(QStringLiteral("email"))
                              .toString().compare(
                                  email, Qt::CaseInsensitive) == 0;
        const QVariantMap account{
            {QStringLiteral("name"),
             same ? old.value(QStringLiteral("name")).toString()
                  : QString()},
            {QStringLiteral("email"), email},
            {QStringLiteral("imap"), server},
            {QStringLiteral("smtp"),
             same ? old.value(QStringLiteral("smtp")).toString()
                  : QString()}};
        const QString path = appDataFile(
            QStringLiteral("glass-mail"),
            QStringLiteral("account.json"));
        if (!writeJsonFile(path,
                QJsonDocument(QJsonArray{
                    QJsonObject::fromVariantMap(account)}),
                error)) {
            fail(error); return;
        }
        const QVariantMap now = mailAccount();
        if (now.value(QStringLiteral("email")).toString() != email
            || now.value(QStringLiteral("imap")).toString()
                   != server) {
            fail(tr("The Mail account did not re-read as written."));
            return;
        }
        done << tr("Mail account saved for %1. Glass Mail "
                   "shows it in its account settings; it has "
                   "no IMAP transport yet, so no mail syncs "
                   "until that lands.").arg(email);
    }
    if (!wantDav) {
        readAll();
        m_status = done.join(QStringLiteral(" "));
        emit changed();
        return;
    }
    // DAV services: mirror Glass Calendar's own validation
    // (https URL, no credentials embedded) so every file we
    // write is one the consumers would accept themselves.
    if (!server.contains(QStringLiteral("://")))
        server = QStringLiteral("https://") + server;
    const QUrl parsed(server);
    const QString host = parsed.host().toLower();
    const bool loopback = host == QStringLiteral("localhost")
        || host == QStringLiteral("::1")
        || host.startsWith(QStringLiteral("127."));
    if (!parsed.isValid() || host.isEmpty()
        || (parsed.scheme() != QStringLiteral("https")
            && parsed.scheme() != QStringLiteral("http"))) {
        fail(tr("That server address is not a valid http(s) URL."));
        return;
    }
    if (!parsed.userName().isEmpty()
        || !parsed.password().isEmpty()) {
        fail(tr("Remove the username/password from the server "
                "address; the password is entered in Calendar "
                "or the system keyring, never stored here."));
        return;
    }
    if (parsed.scheme() == QStringLiteral("http") && !loopback) {
        fail(tr("That address uses plain http, which would send "
                "your password and data unencrypted. Use the "
                "https address."));
        return;
    }
    QUrl clean = parsed;
    clean.setQuery(QString());
    clean.setFragment(QString());
    server = clean.toString();
    while (server.size() > 1 && server.endsWith(QLatin1Char('/'))
           && clean.path() == QStringLiteral("/"))
        server.chop(1);

    if (calendars || reminders) {
        // Calendars and Reminders share the Glass Calendar
        // account: it syncs VEVENT and VTODO, so reminders
        // sync there even though Glass Reminders does not
        // read them yet.
        const QString path = appDataFile(
            QStringLiteral("glass-calendar"),
            QStringLiteral("caldav.json"));
        bool exists = false;
        QJsonDocument doc = readJsonFile(path, exists);
        QJsonObject root = doc.isObject() ? doc.object() : QJsonObject{};
        if (exists && !doc.isObject()) {
            fail(tr("Calendar's account file is unreadable; open "
                    "Calendar Accounts there so it can recover it "
                    "before adding an account here."));
            return;
        }
        const QVariantMap old = calendarAccount();
        const QString oldServer =
            old.value(QStringLiteral("server")).toString();
        const QString oldUser =
            old.value(QStringLiteral("user")).toString();
        if (!oldServer.isEmpty()
            && (oldServer != server || oldUser != email)) {
            // Calendar detaches synced events/tombstones when the
            // identity changes; writing past it could push local
            // copies to the new server. Refuse, honestly.
            fail(tr("Calendar already has an account (%1). Change it "
                    "in Calendar Accounts, where synced events are "
                    "detached safely.").arg(oldUser));
            return;
        }
        root.insert(QStringLiteral("account"),
            QJsonObject::fromVariantMap(QVariantMap{
                {QStringLiteral("server"), server},
                {QStringLiteral("user"), email},
                {QStringLiteral("email"), email.toLower()}}));
        if (!root.contains(QStringLiteral("calendars")))
            root.insert(QStringLiteral("calendars"), QJsonArray{});
        if (!root.contains(QStringLiteral("tombstones")))
            root.insert(QStringLiteral("tombstones"), QJsonArray{});
        if (!root.contains(QStringLiteral("lastSync")))
            root.insert(QStringLiteral("lastSync"), QString());
        if (!writeJsonFile(path, QJsonDocument(root), error)) {
            fail(error); return;
        }
        const QVariantMap now = calendarAccount();
        if (now.value(QStringLiteral("server")).toString() != server
            || now.value(QStringLiteral("user")).toString() != email) {
            fail(tr("The Calendar account did not re-read as written."));
            return;
        }
        if (calendars)
            done << tr("Calendar account saved for %1. Open "
                       "Calendar Accounts and enter the password "
                       "there; calendars then sync both ways.")
                        .arg(email);
        if (reminders)
            done << tr("Reminders sync with that account as "
                       "VTODO in Glass Calendar (enter the "
                       "password in Calendar Accounts); Glass "
                       "Reminders does not read them yet.");
    }

    if (contacts || notes) {
        // vdirsyncer pairs (see header). Existing config is
        // preserved except our own sections, which are
        // replaced so re-adding an account updates it.
        const QString configPath = vdirsyncerConfigPath();
        QStringList rewritePairs;
        if (contacts) rewritePairs << QStringLiteral("vision_contacts");
        if (notes) rewritePairs << QStringLiteral("vision_notes");
        QStringList kept;
        QFile in(configPath);
        if (in.open(QIODevice::ReadOnly)) {
            bool ours = false;
            for (const QString& line :
                 QString::fromUtf8(in.readAll())
                     .split(QLatin1Char('\n'))) {
                const QString t = line.trimmed();
                if (t.startsWith(QLatin1Char('['))) {
                    ours = false;
                    for (const QString& pair : rewritePairs)
                        if (t == QStringLiteral("[pair %1]").arg(pair)
                            || t.startsWith(QStringLiteral(
                                   "[storage %1_").arg(pair)))
                            ours = true;
                    if (ours) continue;
                } else if (ours) {
                    continue;
                }
                kept << line;
            }
        }
        while (!kept.isEmpty() && kept.last().trimmed().isEmpty())
            kept.removeLast();
        const QString joined = kept.join(QLatin1Char('\n'));
        if (!joined.contains(QStringLiteral("[general]"))) {
            kept << QString() << QStringLiteral("[general]")
                 << QStringLiteral(
                        "status_path = "
                        "\"~/.local/share/vdirsyncer/status/\"");
        }
        auto addPair = [&](const QString& pair,
                           const QString& type,
                           const QString& folder,
                           const QString& fileext,
                           const QString& itemTypes) {
            kept << QString()
                 << QStringLiteral("[pair %1]").arg(pair)
                 << QStringLiteral("a = \"%1_local\"").arg(pair)
                 << QStringLiteral("b = \"%1_remote\"").arg(pair)
                 << QStringLiteral(
                        "collections = [\"from a\", \"from b\"]")
                 << QStringLiteral(
                        "conflict_resolution = \"b wins\"")
                 << QString()
                 << QStringLiteral("[storage %1_local]").arg(pair)
                 << QStringLiteral("type = \"filesystem\"")
                 << QStringLiteral(
                        "path = \"~/.local/share/vdirsyncer/%1/\"")
                        .arg(folder)
                 << QStringLiteral("fileext = \"%1\"").arg(fileext)
                 << QString()
                 << QStringLiteral("[storage %1_remote]").arg(pair)
                 << QStringLiteral("type = \"%1\"").arg(type)
                 << QStringLiteral("url = \"%1\"")
                        .arg(davConfigEscape(server))
                 << QStringLiteral("username = \"%1\"")
                        .arg(davConfigEscape(email))
                 // Backend batch84: embed the trusted absolute
                 // secret-tool resolved above. The bare name
                 // was PATH-resolved by vdirsyncer inside the
                 // timer service, so a ~/.local/bin shadow
                 // early in the user-manager PATH ran as the
                 // keyring reader (and received the lookup).
                 << QStringLiteral(
                        "password.fetch = [\"command\", "
                        "\"%1\", \"lookup\", "
                        "\"vision-dav\", \"%2\"]")
                        .arg(davConfigEscape(secretTool),
                             davConfigEscape(email));
            if (!itemTypes.isEmpty())
                kept << QStringLiteral("item_types = [%1]")
                            .arg(itemTypes);
        };
        QStringList pairs;
        if (contacts) {
            addPair(QStringLiteral("vision_contacts"),
                    QStringLiteral("carddav"),
                    QStringLiteral("contacts"),
                    QStringLiteral(".vcf"), QString());
            pairs << QStringLiteral("vision_contacts");
        }
        if (notes) {
            addPair(QStringLiteral("vision_notes"),
                    QStringLiteral("caldav"),
                    QStringLiteral("notes"),
                    QStringLiteral(".ics"),
                    QStringLiteral("\"VJOURNAL\""));
            pairs << QStringLiteral("vision_notes");
        }
        if (!writeText(configPath,
                       kept.join(QLatin1Char('\n'))
                           + QLatin1Char('\n'),
                       error)) {
            fail(error); return;
        }
        // Re-read: every pair we claim must be in the file.
        QFile check(configPath);
        const QString written = check.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(check.readAll()) : QString();
        for (const QString& pair : pairs)
            if (!written.contains(
                    QStringLiteral("[pair %1]").arg(pair))) {
                fail(tr("The vdirsyncer config did not re-read "
                        "as written (%1 missing).").arg(pair));
                return;
            }
        // Hourly sync timer over every pair now configured.
        QStringList allPairs;
        if (written.contains(QStringLiteral("[pair vision_contacts]")))
            allPairs << QStringLiteral("vision_contacts");
        if (written.contains(QStringLiteral("[pair vision_notes]")))
            allPairs << QStringLiteral("vision_notes");
        const QString service = userUnit(
            QStringLiteral("glass-dav-sync"),
            QStringLiteral("service"));
        const QString timer = userUnit(
            QStringLiteral("glass-dav-sync"),
            QStringLiteral("timer"));
        QString out;
        if (!writeText(service,
                       QStringLiteral(
                           "[Unit]\nDescription=Vision DAV sync "
                           "(vdirsyncer)\n\n[Service]\n"
                           "Type=oneshot\nExecStart=\"%1\" sync %2\n")
                           .arg(vdirsyncer,
                                allPairs.join(QLatin1Char(' '))),
                       error)
            || !writeText(timer,
                          QStringLiteral(
                              "[Unit]\nDescription=Vision DAV "
                              "sync hourly\n\n[Timer]\n"
                              "OnCalendar=hourly\n"
                              "Persistent=true\n\n[Install]\n"
                              "WantedBy=timers.target\n"),
                          error)
            || !runTool(QStringLiteral("systemctl"),
                        {QStringLiteral("--user"),
                         QStringLiteral("daemon-reload")}, out)
            || !runTool(QStringLiteral("systemctl"),
                        {QStringLiteral("--user"),
                         QStringLiteral("enable"),
                         QStringLiteral("--now"),
                         QStringLiteral("glass-dav-sync.timer")},
                        out)) {
            fail(tr("systemd could not enable the DAV sync "
                    "timer: %1").arg(error.isEmpty() ? out : error));
            return;
        }
        // Backend batch84: enable --now exit 0 was the whole
        // proof, so a timer that died at once (masked, failed
        // load) still read as configured hourly sync. Verify
        // is-active like the other user-unit ON paths;
        // unknown is could-not-be-confirmed, never clean.
        QString davState;
        const int davActiveExit = systemctlUserExit(
            {QStringLiteral("--user"),
             QStringLiteral("is-active"),
             QStringLiteral("glass-dav-sync.timer")}, davState);
        if (!(davActiveExit == 0
              && davState == QStringLiteral("active"))) {
            const bool davInactive = davActiveExit > 0
                && (davState == QStringLiteral("inactive")
                    || davState == QStringLiteral("failed"));
            fail(davInactive
                ? tr("The DAV sync config was written and the "
                     "hourly timer was enabled, but it did not "
                     "stay running, so contacts/notes will not "
                     "sync hourly. Add the account again to "
                     "retry.")
                : tr("The DAV sync config was written and the "
                     "hourly timer was enabled, but whether it "
                     "is running could not be confirmed, so "
                     "hourly sync is not confirmed. Add the "
                     "account again to retry."));
            return;
        }
        if (contacts)
            done << tr("Contacts sync configured in "
                       "vdirsyncer (CardDAV to "
                       "~/.local/share/vdirsyncer/contacts). "
                       "Store the password with: secret-tool "
                       "store --label='Vision DAV' vision-dav "
                       "%1, then run vdirsyncer discover "
                       "vision_contacts once; the hourly timer "
                       "syncs after that. Glass Contacts does "
                       "not read the synced folder yet.")
                        .arg(email);
        if (notes)
            done << tr("Notes sync configured in vdirsyncer "
                       "(CalDAV VJOURNAL to "
                       "~/.local/share/vdirsyncer/notes). "
                       "Store the password with: secret-tool "
                       "store --label='Vision DAV' vision-dav "
                       "%1, then run vdirsyncer discover "
                       "vision_notes once; the hourly timer "
                       "syncs after that. Glass Notes syncs "
                       "through its own folder and does not "
                       "read this yet.")
                        .arg(email);
    }
    readAll();
    m_status = done.join(QStringLiteral(" "));
    emit changed();
}
void PersonalInputBackend::addProofOfPurchase(const QString& path) {
    m_error.clear(); m_status.clear();
    const QFileInfo src(path);
    if (!src.isFile()) {
        fail(tr("That proof-of-purchase file does not exist."));
        return;
    }
    const QString dir = warrantyDir();
    QDir().mkpath(dir);
    const QString ext = src.suffix().isEmpty()
        ? QString() : QLatin1Char('.') + src.suffix().toLower();
    const QString dest = dir + QStringLiteral("/proof-of-purchase-")
        + QDateTime::currentDateTime().toString(
              QStringLiteral("yyyyMMdd-HHmmss")) + ext;
    if (!QFile::copy(path, dest)) {
        fail(tr("Could not copy the proof of purchase into %1.")
                 .arg(dir));
        return;
    }
    readAll();
    if (newestProof().absoluteFilePath() != dest) {
        fail(tr("The proof of purchase did not re-read from %1.")
                 .arg(dir));
        return;
    }
    m_status = tr("Proof of purchase saved in %1. No Vision "
                  "Care cover record exists yet, so this does "
                  "not claim cover.").arg(dir);
    emit changed();
}

void PersonalInputBackend::setWarrantyRemind(bool on) {
    m_error.clear(); m_status.clear();
    QString error, out, offError, onError, checkError;
    if (on) {
        if (!newestProof().exists()) {
            fail(tr("Add a proof of purchase first; the reminder "
                    "counts from its date."));
            return;
        }
        const QString notify =
            trustedExe(QStringLiteral("notify-send"));
        if (notify.isEmpty()) {
            fail(tr("notify-send is not installed, so the "
                    "reminder could not be shown."));
            return;
        }
        // Monthly check: notify once when the proof date's
        // yearly anniversary is within 30 days. The state file
        // keeps it to one notice per anniversary year. Cover
        // length is not recorded anywhere, so the notice asks
        // the user to check, never claims cover ends.
        // Batch81: the script ran bare ls/head/basename/sed/
        // cut/date/cat/mkdir/dirname and a bare notify-send
        // under its pinned PATH (/usr/local first), masked
        // every failure behind exit 0, and marked the year
        // reminded BEFORE notifying, so a failed notify lost
        // the notice for good. Newest-proof and date parsing
        // are pure shell now; date/mkdir/dirname/notify-send
        // are trusted absolute paths; the year is marked only
        // after the notice is shown, and any failure exits
        // nonzero so the next monthly run retries.
        // Batch102: the year was written before notify-send,
        // so a failed notice was lost for that anniversary
        // year, and nothing checked at turn-on -- the monthly
        // timer could first run after the anniversary and miss
        // it entirely. The year now records (atomic mv) only
        // after the notice succeeds, an unreadable proof date
        // fails the unit instead of exiting 0, a Feb 29 proof
        // reminds on Feb 28 in non-leap years, and turn-on runs
        // the check once and surfaces its failure.
        const QString script = QStringLiteral(
            "#!/bin/sh\n"
            "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
            "/usr/bin:/sbin:/bin; export PATH\n"
            "# Vision warranty reminder (installed by Settings).\n"
            "dir=%1\n"
            "proof=\n"
            "for f in \"$dir\"/proof-of-purchase*; do\n"
            "  [ -f \"$f\" ] || continue\n"
            "  if [ -z \"$proof\" ] || [ \"$f\" -nt \"$proof\" ]; "
            "then proof=$f; fi\n"
            "done\n"
            "[ -n \"$proof\" ] || exit 1\n"
            "base=${proof##*/}\n"
            "rest=${base#proof-of-purchase-}\n"
            "pdate=${rest%%-*}\n"
            "case $pdate in *[!0-9]*|'') exit 1 ;; esac\n"
            "[ ${#pdate} -eq 8 ] || exit 1\n"
            "month=${pdate#????}; month=${month%??}\n"
            "day=${pdate#??????}\n"
            "anniv_for() {\n"
            "  '%3' -d \"$1-$month-$day\" +%s 2>/dev/null "
            "&& return 0\n"
            "  [ \"$month$day\" = 0229 ] || return 1\n"
            "  '%3' -d \"$1-02-28\" +%s 2>/dev/null\n"
            "}\n"
            "year=$('%3' +%Y) || exit 1\n"
            "anniv=$(anniv_for \"$year\") || exit 1\n"
            "now=$('%3' +%s) || exit 1\n"
            "if [ \"$anniv\" -lt $((now - 86400)) ]; then\n"
            "  year=$((year + 1))\n"
            "  anniv=$(anniv_for \"$year\") || exit 1\n"
            "fi\n"
            "days=$(( (anniv - now) / 86400 ))\n"
            "state=\"${XDG_STATE_HOME:-$HOME/.local/state}"
            "/vision-warranty-reminded\"\n"
            "seen=\n"
            "if [ -f \"$state\" ]; then "
            "IFS= read -r seen < \"$state\" || true; fi\n"
            "if [ \"$days\" -le 30 ] && [ \"$seen\" != \"$year\" ]; "
            "then\n"
            "  %2 \"Vision Care\" \"The proof-of-purchase "
            "anniversary is in $days day(s). Check whether "
            "your cover is still running; Settings does not "
            "record cover length.\" || { echo "
            "'warranty-remind: notice failed, will retry' "
            ">&2; exit 1; }\n"
            "  '%4' -p \"$('%5' \"$state\")\" || exit 1\n"
            "  printf '%s\\n' \"$year\" > \"$state.new\" "
            "|| exit 1\n"
            "  '__MV__' \"$state.new\" \"$state\" || exit 1\n"
            "fi\n")
            .arg(shellQuoted(warrantyDir()),
                 shellQuoted(notify),
                 coreToolPath(QStringLiteral("date")),
                 coreToolPath(QStringLiteral("mkdir")),
                 coreToolPath(QStringLiteral("dirname")))
            .replace(QStringLiteral("__MV__"),
                     coreToolPath(QStringLiteral("mv")));
        const QString scriptPath = warrantyScriptPath();
        if (!writeText(scriptPath, script, error)
            || !QFile::setPermissions(scriptPath,
                    QFileDevice::ReadOwner
                        | QFileDevice::WriteOwner
                        | QFileDevice::ExeOwner)) {
            fail(error.isEmpty()
                ? tr("Could not make %1 executable.").arg(scriptPath)
                : error);
            return;
        }
        const QString service = QStringLiteral(
            "[Unit]\nDescription=Vision warranty reminder\n\n"
            "[Service]\nType=oneshot\nExecStart=%1\n")
            .arg(systemdQuotedPath(scriptPath));
        const QString timer = QStringLiteral(
            "[Unit]\nDescription=Vision warranty reminder "
            "monthly\n\n[Timer]\nOnCalendar=monthly\n"
            "Persistent=true\n\n[Install]\n"
            "WantedBy=timers.target\n");
        if (!writeText(warrantyUnit(QStringLiteral("service")),
                       service, error)
            || !writeText(warrantyUnit(QStringLiteral("timer")),
                          timer, error)) {
            fail(error); return;
        }
        if (!runTool(QStringLiteral("systemctl"),
                     {QStringLiteral("--user"),
                      QStringLiteral("daemon-reload")}, out)
            || !runTool(QStringLiteral("systemctl"),
                        {QStringLiteral("--user"),
                         QStringLiteral("enable"),
                         QStringLiteral("--now"),
                         QStringLiteral(
                             "glass-warranty-remind.timer")},
                        out)) {
            QFile::remove(warrantyUnit(QStringLiteral("service")));
            QFile::remove(warrantyUnit(QStringLiteral("timer")));
            fail(tr("systemd could not enable the warranty "
                    "reminder timer: %1").arg(out));
            return;
        }
        onError = userTimerNotActiveError(
            QStringLiteral("glass-warranty-remind.timer"),
            tr("Warranty reminders"));
        // First check now: the monthly timer alone could
        // first fire after the 30-day window has passed, and
        // its failure (notify broken, proof unreadable) must
        // read honest at enable, never clean on.
        QString checkOut;
        if (onError.isEmpty()
            && !runTool(QStringLiteral("/bin/sh"),
                        {scriptPath}, checkOut))
            onError = tr("Warranty reminders were turned on, "
                         "but the first warranty check failed, "
                         "so the anniversary notice may not "
                         "be shown until the monthly check "
                         "succeeds.");
        // Check now, so an anniversary inside 30 days is not
        // missed before the first monthly run. The timer
        // stays on (monthly retry), but the pane says so.
        if (!runTool(QStringLiteral("/bin/sh"), {scriptPath},
                     out))
            checkError = tr(
                "Warranty reminders are on, but Settings "
                "could not check the proof-of-purchase "
                "anniversary (%1), so this year's reminder "
                "may not be shown until the monthly check "
                "succeeds.").arg(out);
    } else if (!stopUserUnitVerified(
                   QStringLiteral("glass-warranty-remind.timer"),
                   {warrantyUnit(QStringLiteral("service")),
                    warrantyUnit(QStringLiteral("timer"))})) {
        offError = tr(
            "Warranty reminders are off for the next sign-in, "
            "but stopping the reminder timer could not be "
            "confirmed, so it may keep reminding until you "
            "sign out. Turn it on and off again to retry.");
    }
    readAll();
    if (!offError.isEmpty())
        fail(offError);
    else if (!onError.isEmpty())
        fail(onError);
    else if (!checkError.isEmpty())
        fail(checkError);
    else if (m_warrantyRemind != on)
        fail(tr("The warranty reminder timer did not re-read "
                "as written."));
    else emit changed();
}

// AirPlay receiver (see header). The unit is kept when the
// receiver is turned off so the allow/PIN choices survive.
bool PersonalInputBackend::writeAirplayUnit(QString& error) {
    // Trusted-only like wayvnc (batch30): never bake a bare
    // PATH-resolved name into the receiver unit.
    const QString uxplay =
        trustedExe(QStringLiteral("uxplay"));
    if (uxplay.isEmpty()) {
        error = tr("UxPlay was not found in a trusted system "
                   "directory, so the AirPlay receiver unit was "
                   "not written.");
        return false;
    }
    QString exec = uxplay + QStringLiteral(" -n \"Vision OS\"");
    if (m_airplayAllow == tr("Only allowed devices"))
        exec += QStringLiteral(" -restrict");
    if (m_airplayRequirePin) exec += QStringLiteral(" -pin");
    const QString unit = QStringLiteral(
        "[Unit]\nDescription=Vision AirPlay receiver (UxPlay)\n"
        "After=network-online.target\n\n[Service]\n"
        "ExecStart=%1\nRestart=on-failure\nRestartSec=3\n\n"
        "[Install]\nWantedBy=default.target\n").arg(exec);
    return writeText(airplayUnitPath(), unit, error);
}

void PersonalInputBackend::setAirplayReceiver(bool on) {
    m_error.clear(); m_status.clear();
    if (on && trustedExe(QStringLiteral("uxplay")).isEmpty()) {
        fail(tr("UxPlay is not installed, so this computer "
                "cannot receive AirPlay yet. It is in the AUR "
                "(uxplay); install it from the Store, then turn "
                "this on."));
        return;
    }
    QString error;
    if (!writeAirplayUnit(error)) { fail(error); return; }
    // Backend batch73: enable/disable --now exits were checked
    // but the running state never was -- readAll only re-reads
    // is-enabled, so a disable that left UxPlay up read clean
    // off while the computer kept receiving AirPlay, and an
    // enable whose service died at once read clean on. Owned,
    // awaited, verified like the batch71 user-unit stops:
    // reload + switch exit 0 and is-active must agree.
    QString out;
    const bool switched = systemctlUserExit(
        {QStringLiteral("--user"),
         QStringLiteral("daemon-reload")}, out) == 0
        && systemctlUserExit(
            {QStringLiteral("--user"),
             on ? QStringLiteral("enable")
                : QStringLiteral("disable"),
             QStringLiteral("--now"),
             QStringLiteral("glass-airplay.service")}, out) == 0;
    QString state;
    const int activeExit = systemctlUserExit(
        {QStringLiteral("--user"), QStringLiteral("is-active"),
         QStringLiteral("glass-airplay.service")}, state);
    const bool active = activeExit == 0
        && state == QStringLiteral("active");
    const bool inactive = activeExit > 0
        && (state == QStringLiteral("inactive")
            || state == QStringLiteral("failed"));
    readAll();
    if (!switched)
        fail(tr("systemd could not %1 the AirPlay receiver: %2")
                 .arg(on ? tr("start") : tr("stop"), out));
    else if (on && !active)
        fail(tr("The AirPlay receiver was enabled but did not "
                "stay running, so this computer is not "
                "receiving AirPlay. Turn it off and on again "
                "to retry."));
    else if (!on && !inactive)
        fail(tr("Stopping the AirPlay receiver could not be "
                "confirmed, so this computer may still be "
                "receiving AirPlay until you sign out. Turn "
                "it off again to retry."));
    else if (m_airplayReceiver != on)
        fail(tr("The AirPlay receiver did not re-read as %1.")
                 .arg(on ? tr("on") : tr("off")));
    else {
        m_status = on
            ? tr("AirPlay receiver on: this computer appears "
                 "as “Vision OS” on this network.")
            : tr("AirPlay receiver off.");
        emit changed();
    }
}

// Apply a rewritten glass-airplay unit to the running
// receiver (backend batch73): the allow/PIN setters discarded
// the daemon-reload + restart results and re-read only the
// unit file, so a failed restart claimed the new access/PIN
// while the old unrestricted UxPlay kept running. Only
// reload + restart exit 0 with the service active again
// confirm the running receiver picked the change up; when
// the receiver is off the written unit applies at next start
// (setAirplayReceiver reloads then), so nothing to confirm.
static bool restartAirplayIfRunning(bool running) {
    if (!running) return true;
    QString out;
    if (systemctlUserExit(
            {QStringLiteral("--user"),
             QStringLiteral("daemon-reload")}, out) != 0)
        return false;
    if (systemctlUserExit(
            {QStringLiteral("--user"),
             QStringLiteral("restart"),
             QStringLiteral("glass-airplay.service")}, out) != 0)
        return false;
    QString state;
    return systemctlUserExit(
               {QStringLiteral("--user"),
                QStringLiteral("is-active"),
                QStringLiteral("glass-airplay.service")},
               state) == 0
        && state == QStringLiteral("active");
}

void PersonalInputBackend::setAirplayAllow(const QString& label) {
    m_error.clear(); m_status.clear();
    const QString before = m_airplayAllow;
    m_airplayAllow = label == tr("Only allowed devices")
        ? tr("Only allowed devices")
        : tr("Anyone on the Same Network");
    QString error;
    if (!writeAirplayUnit(error)) {
        m_airplayAllow = before; fail(error); return;
    }
    if (!restartAirplayIfRunning(m_airplayReceiver)) {
        readAll();
        fail(tr("The new AirPlay access setting was written, "
                "but the running receiver could not be "
                "restarted, so it still uses the previous "
                "access setting until it restarts."));
        return;
    }
    readAll();
    if (m_airplayAllow != label)
        fail(tr("AirPlay access was set to %1, but the unit "
                "still reports %2.").arg(label, m_airplayAllow));
    else emit changed();
}

void PersonalInputBackend::setAirplayRequirePin(bool on) {
    m_error.clear(); m_status.clear();
    const bool before = m_airplayRequirePin;
    m_airplayRequirePin = on;
    QString error;
    if (!writeAirplayUnit(error)) {
        m_airplayRequirePin = before; fail(error); return;
    }
    if (!restartAirplayIfRunning(m_airplayReceiver)) {
        readAll();
        fail(tr("The new AirPlay PIN setting was written, but "
                "the running receiver could not be restarted, "
                "so it still uses the previous PIN setting "
                "until it restarts."));
        return;
    }
    readAll();
    if (m_airplayRequirePin != on)
        fail(tr("The AirPlay PIN setting did not re-read as "
                "written."));
    else {
        m_status = on
            ? tr("A one-time PIN is required; UxPlay prints it "
                 "to the service journal (journalctl --user "
                 "-u glass-airplay).")
            : tr("No PIN required for AirPlay.");
        emit changed();
    }
}

// Headphone accommodations (see header): PipeWire filter-chain
// sink with a presence-lift EQ. Toggling restarts the user
// audio stack; if PipeWire does not come back active the conf
// is rolled back and the stack restarted again, so a bad conf
// can never leave the machine silent.
void PersonalInputBackend::setHeadphoneAccommodations(bool on) {
    m_error.clear(); m_status.clear();
    if (trustedExe(
            QStringLiteral("pipewire")).isEmpty()) {
        fail(tr("PipeWire is not installed, so headphone "
                "accommodations cannot be applied."));
        return;
    }
    QString error, out;
    const QString path = headphoneConfPath();
    if (on) {
        const QString conf = QStringLiteral(
            "# Vision headphone accommodations (Settings >\n"
            "# Accessibility). Presence-lift EQ sink; select\n"
            "# \"Vision Headphones\" as the output device.\n"
            "context.modules = [\n"
            "  { name = libpipewire-module-filter-chain\n"
            "    args = {\n"
            "      node.description = \"Vision Headphones\"\n"
            "      media.name = \"Vision Headphones\"\n"
            "      filter.graph = {\n"
            "        nodes = [\n"
            "          { type = builtin name = shelf\n"
            "            label = bq_highshelf\n"
            "            control = { \"Freq\" = 4000.0\n"
            "                        \"Q\" = 0.7\n"
            "                        \"Gain\" = 4.0 } }\n"
            "          { type = builtin name = warmth\n"
            "            label = bq_peaking\n"
            "            control = { \"Freq\" = 250.0\n"
            "                        \"Q\" = 0.7\n"
            "                        \"Gain\" = 2.0 } }\n"
            "        ]\n"
            "        links = [ { output = \"shelf:Out\"\n"
            "                    input = \"warmth:In\" } ]\n"
            "      }\n"
            "      capture.props = {\n"
            "        node.name = \"vision.headphones\"\n"
            "        media.class = Audio/Sink\n"
            "        audio.channels = 2\n"
            "        audio.position = [ FL FR ]\n"
            "      }\n"
            "      playback.props = {\n"
            "        node.name = \"vision.headphones.output\"\n"
            "        node.passive = true\n"
            "        audio.channels = 2\n"
            "        audio.position = [ FL FR ]\n"
            "      }\n"
            "    }\n"
            "  }\n"
            "]\n");
        if (!writeText(path, conf, error)) { fail(error); return; }
    } else {
        QFile::remove(path);
    }
    auto restartAudio = [&] {
        return runTool(QStringLiteral("systemctl"),
            {QStringLiteral("--user"),
             QStringLiteral("restart"),
             QStringLiteral("pipewire.service"),
             QStringLiteral("pipewire-pulse.service"),
             QStringLiteral("wireplumber.service")}, out, 20000);
    };
    auto pipewireActive = [&] {
        QString o, e;
        return runCapture(QStringLiteral("systemctl"),
            {QStringLiteral("--user"),
             QStringLiteral("is-active"),
             QStringLiteral("pipewire.service")}, o, e, 5000)
            && o == QStringLiteral("active");
    };
    if (!restartAudio() || !pipewireActive()) {
        // Roll back to the previous state and restart again.
        if (on) QFile::remove(path);
        restartAudio();
        readAll();
        fail(tr("PipeWire did not come back after applying "
                "headphone accommodations, so the change was "
                "rolled back. %1").arg(out));
        return;
    }
    readAll();
    if (m_headphoneAccommodations != on)
        fail(tr("Headphone accommodations did not re-read as "
                "written."));
    else {
        m_status = on
            ? tr("Vision Headphones output added; select it as "
                 "the output device to hear the EQ.")
            : tr("Vision Headphones output removed.");
        emit changed();
    }
}

// Screen Time share across devices (see header): weekly timer
// pinging the usage summary to a paired phone.
void PersonalInputBackend::setScreenTimeShare(bool on) {
    m_error.clear(); m_status.clear();
    QString error, out, offError, onError;
    if (on) {
        const QString kdeconnect = trustedExe(
            QStringLiteral("kdeconnect-cli"));
        if (kdeconnect.isEmpty()) {
            fail(tr("KDE Connect is not installed, so Screen "
                    "Time cannot be shared to a phone."));
            return;
        }
        // Batch82: bare kdeconnect-cli/sed/head/ps/awk/sort
        // under the pinned PATH (/usr/local first), and every
        // failure masked as "nothing to do" (list failure =
        // no phone, ps failure = empty summary, both exit 0).
        // Trusted absolute tools embedded; list/ps/awk/sort/
        // ping failure exits nonzero, only a genuinely absent
        // phone is a clean no-send. No first ping at enable
        // (judged: weekly summary, an enable-time ping would
        // surprise); the timer is verified is-active instead.
        const QString script = QStringLiteral(
            "#!/bin/sh\n"
            "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
            "/usr/bin:/sbin:/bin; export PATH\n"
            "# Vision Screen Time share (installed by Settings).\n"
            "# Top CPU-time programs since boot, pinged to the\n"
            "# first reachable paired phone. No phone = no send.\n"
            "kdeconnect=%1\nps=%2\nawk=%3\nsort=%4\n"
            "head=%5\nmktemp=%6\nrm=%7\ncat=%8\n"
            "list=$(\"$kdeconnect\" --list-available "
            "2>/dev/null) || exit 1\n"
            "id=\n"
            "oldifs=$IFS; IFS='\n'\n"
            "for line in $list; do\n"
            "  case \"$line\" in\n"
            "    '- '*': '*) rest=${line#*: }; "
            "id=${rest%%[!A-Za-z0-9_-]*}; break ;;\n"
            "  esac\n"
            "done\n"
            "IFS=$oldifs\n"
            "[ -n \"$id\" ] || exit 0\n"
            "procs=$(\"$ps\" -eo comm=,times= --sort=-times "
            "2>/dev/null) || exit 1\n"
            "[ -n \"$procs\" ] || exit 1\n"
            "tmp=$(\"$mktemp\") || exit 1\n"
            "trap '\"$rm\" -f \"$tmp\" \"$tmp.sorted\" "
            "\"$tmp.top\" \"$tmp.fmt\"' EXIT\n"
            "printf '%s\\n' \"$procs\" | \"$awk\" "
            "'{s[$1]+=$2} END {for (k in s) print s[k], k}' "
            "> \"$tmp\" || exit 1\n"
            "\"$sort\" -rn \"$tmp\" > \"$tmp.sorted\" "
            "|| exit 1\n"
            "\"$head\" -n 5 \"$tmp.sorted\" > \"$tmp.top\" "
            "|| exit 1\n"
            "\"$awk\" '{printf \"%s %dm, \", $2, $1/60}' "
            "\"$tmp.top\" > \"$tmp.fmt\" || exit 1\n"
            "top=$(\"$cat\" \"$tmp.fmt\") || exit 1\n"
            "[ -n \"$top\" ] || exit 1\n"
            "\"$kdeconnect\" -d \"$id\" --ping-msg \\\n"
            "  \"Screen Time (top programs by CPU time since "
            "boot): $top\" || exit 1\n")
            .arg(shellQuoted(kdeconnect),
                 shellQuoted(coreToolPath(
                     QStringLiteral("ps"))),
                 shellQuoted(coreToolPath(
                     QStringLiteral("awk"))),
                 shellQuoted(coreToolPath(
                     QStringLiteral("sort"))),
                 shellQuoted(coreToolPath(
                     QStringLiteral("head"))),
                 shellQuoted(coreToolPath(
                     QStringLiteral("mktemp"))),
                 shellQuoted(coreToolPath(
                     QStringLiteral("rm"))),
                 shellQuoted(coreToolPath(
                     QStringLiteral("cat"))));
        const QString scriptPath = screenTimeScriptPath();
        if (!writeText(scriptPath, script, error)
            || !QFile::setPermissions(scriptPath,
                    QFileDevice::ReadOwner
                        | QFileDevice::WriteOwner
                        | QFileDevice::ExeOwner)) {
            fail(error.isEmpty()
                ? tr("Could not make %1 executable.").arg(scriptPath)
                : error);
            return;
        }
        const QString service = QStringLiteral(
            "[Unit]\nDescription=Vision Screen Time share\n\n"
            "[Service]\nType=oneshot\nExecStart=\"%1\"\n")
            .arg(scriptPath);
        const QString timer = QStringLiteral(
            "[Unit]\nDescription=Vision Screen Time share "
            "weekly\n\n[Timer]\nOnCalendar=weekly\n"
            "Persistent=true\n\n[Install]\n"
            "WantedBy=timers.target\n");
        if (!writeText(screenTimeUnit(QStringLiteral("service")),
                       service, error)
            || !writeText(screenTimeUnit(QStringLiteral("timer")),
                          timer, error)) {
            fail(error); return;
        }
        if (!runTool(QStringLiteral("systemctl"),
                     {QStringLiteral("--user"),
                      QStringLiteral("daemon-reload")}, out)
            || !runTool(QStringLiteral("systemctl"),
                        {QStringLiteral("--user"),
                         QStringLiteral("enable"),
                         QStringLiteral("--now"),
                         QStringLiteral(
                             "glass-screen-time-share.timer")},
                        out)) {
            QFile::remove(screenTimeUnit(QStringLiteral("service")));
            QFile::remove(screenTimeUnit(QStringLiteral("timer")));
            fail(tr("systemd could not enable the Screen Time "
                    "share timer: %1").arg(out));
            return;
        }
        onError = userUnitNotActiveError(
            QStringLiteral("glass-screen-time-share.timer"),
            tr("Screen Time sharing"), tr("timer"));
    } else if (!stopUserUnitVerified(
                   QStringLiteral("glass-screen-time-share.timer"),
                   {screenTimeUnit(QStringLiteral("service")),
                    screenTimeUnit(QStringLiteral("timer"))})) {
        offError = tr(
            "Screen Time sharing is off for the next sign-in, "
            "but stopping its timer could not be confirmed, "
            "so it may keep sharing until you sign out. Turn "
            "it on and off again to retry.");
    }
    readAll();
    if (!offError.isEmpty())
        fail(offError);
    else if (!onError.isEmpty())
        fail(onError);
    else if (m_screenTimeShare != on)
        fail(tr("The Screen Time share timer did not re-read "
                "as written."));
    else {
        m_status = on
            ? tr("A weekly Screen Time summary will be sent to "
                 "your paired phone when it is reachable.")
            : tr("Screen Time sharing off.");
        emit changed();
    }
}

// --- Pending-reduction pass setters (see header) ------------------
// Same honesty rules as the rest of this backend: a missing tool
// or profile fails with its name, writes settle on a re-read, and
// no row claims an effect its backend does not have.

void PersonalInputBackend::setLiveCaptions(bool on) {
    m_error.clear(); m_status.clear();
    QString error, out, offError, onError;
    const QString service = userUnit(
        QStringLiteral("glass-live-captions"),
        QStringLiteral("service"));
    if (on) {
        QStringList missing;
        const QString whisper = trustedExe(
            QStringLiteral("whisper-cli"));
        if (whisper.isEmpty())
            missing << tr("whisper-cli (whisper.cpp)");
        const QString model = whisperModel();
        if (model.isEmpty())
            missing << tr("a ggml model in ~/.local/share/whisper");
        const QString parec = trustedExe(QStringLiteral("parec"));
        if (parec.isEmpty()) missing << tr("parec (libpulse)");
        const QString pactl = trustedExe(QStringLiteral("pactl"));
        if (pactl.isEmpty()) missing << tr("pactl (libpulse)");
        const QString notify = trustedExe(
            QStringLiteral("notify-send"));
        if (notify.isEmpty()) missing << tr("notify-send");
        if (!missing.isEmpty()) {
            fail(tr("Live captions need %1, which is not "
                    "installed on this computer. Nothing was "
                    "turned on.")
                     .arg(missing.join(QStringLiteral(", "))));
            return;
        }
        // Chunked monitor capture -> whisper -> replacing
        // notification. Captions lag by roughly one chunk;
        // silence transcribes to nothing and shows nothing.
        // Batch82: sleep/mktemp/timeout/sed/grep/head/rm were
        // bare under the pinned PATH (/usr/local first), the
        // trusted paths were embedded unquoted, and every
        // failure looped forever (pactl/whisper/notify broken
        // = service active, no captions, Restart never
        // fires). Trusted absolute tools embedded shell-
        // quoted; three consecutive failures exit nonzero so
        // Restart=on-failure and the journal see it. Silence
        // and a timeout-killed parec with a written chunk
        // are success, not failure.
        const QString script = QStringLiteral(
            "#!/bin/sh\n"
            "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
            "/usr/bin:/sbin:/bin; export PATH\n"
            "# Vision live captions (installed by Settings).\n"
            "# Records the default sink's monitor in ~6s chunks,\n"
            "# transcribes on-device with whisper.cpp and shows\n"
            "# each chunk as a replacing notification.\n"
            "whisper=%1\nmodel=%2\nparec=%3\n"
            "pactl=%4\nnotify=%5\nsleep=%6\nmktemp=%7\n"
            "timeout=%8\nsed=%9\nrm=%10\n"
            "fails=0\n"
            "while true; do\n"
            "  sink=$(\"$pactl\" get-default-sink 2>/dev/null)\n"
            "  if [ $? -ne 0 ] || [ -z \"$sink\" ]; then\n"
            "    fails=$((fails+1))\n"
            "    [ \"$fails\" -ge 3 ] && exit 1\n"
            "    \"$sleep\" 5; continue\n"
            "  fi\n"
            "  tmp=$(\"$mktemp\" -d) || exit 1\n"
            "  \"$timeout\" 6 \"$parec\" "
            "--device=\"$sink.monitor\" \\\n"
            "    --format=s16le --rate=16000 --channels=1 \\\n"
            "    --file-format=wav \"$tmp/chunk.wav\" "
            "2>/dev/null\n"
            "  if [ ! -s \"$tmp/chunk.wav\" ]; then\n"
            "    \"$rm\" -rf \"$tmp\" || exit 1\n"
            "    fails=$((fails+1))\n"
            "    [ \"$fails\" -ge 3 ] && exit 1\n"
            "    \"$sleep\" 2; continue\n"
            "  fi\n"
            "  raw=$(\"$whisper\" -m \"$model\" \\\n"
            "    -f \"$tmp/chunk.wav\" -nt -np 2>/dev/null)\n"
            "  wrc=$?\n"
            "  \"$rm\" -rf \"$tmp\" || exit 1\n"
            "  if [ \"$wrc\" -ne 0 ]; then\n"
            "    fails=$((fails+1))\n"
            "    [ \"$fails\" -ge 3 ] && exit 1\n"
            "    continue\n"
            "  fi\n"
            "  cleaned=$(printf '%s\\n' \"$raw\" | \"$sed\" "
            "'s/\\[[^]]*\\]//g;s/^ *//;s/ *$//') || exit 1\n"
            "  text=; shown=0\n"
            "  oldifs=$IFS; IFS='\n'\n"
            "  for line in $cleaned; do\n"
            "    [ -n \"$line\" ] || continue\n"
            "    shown=$((shown+1))\n"
            "    [ \"$shown\" -gt 3 ] && break\n"
            "    text=\"$text${text:+\n}$line\"\n"
            "  done\n"
            "  IFS=$oldifs\n"
            "  case \"$text\" in\n"
            "    ''|'[BLANK_AUDIO]'|'(silence)') ;;\n"
            "    *) \"$notify\" -a 'Live captions' -r 4711 \\\n"
            "         -t 8000 'Live captions' \"$text\" || {\n"
            "         fails=$((fails+1))\n"
            "         [ \"$fails\" -ge 3 ] && exit 1\n"
            "         continue; } ;;\n"
            "  esac\n"
            "  fails=0\n"
            "done\n")
            .arg(shellQuoted(whisper), shellQuoted(model),
                 shellQuoted(parec), shellQuoted(pactl),
                 shellQuoted(notify),
                 shellQuoted(coreToolPath(
                     QStringLiteral("sleep"))),
                 shellQuoted(coreToolPath(
                     QStringLiteral("mktemp"))),
                 shellQuoted(coreToolPath(
                     QStringLiteral("timeout"))),
                 shellQuoted(coreToolPath(
                     QStringLiteral("sed"))),
                 shellQuoted(coreToolPath(
                     QStringLiteral("rm"))));
        const QString scriptPath = visionScriptPath(
            QStringLiteral("glass-live-captions.sh"));
        if (!writeText(scriptPath, script, error)
            || !QFile::setPermissions(scriptPath,
                    QFileDevice::ReadOwner | QFileDevice::WriteOwner
                        | QFileDevice::ExeOwner)) {
            fail(error.isEmpty()
                ? tr("Could not make %1 executable.").arg(scriptPath)
                : error);
            return;
        }
        const QString unit = QStringLiteral(
            "[Unit]\nDescription=Vision live captions\n\n"
            "[Service]\nType=simple\nExecStart=\"%1\"\n"
            "Restart=on-failure\nRestartSec=5\n\n"
            "[Install]\nWantedBy=default.target\n").arg(scriptPath);
        if (!writeText(service, unit, error)) {
            fail(error); return;
        }
        if (!runTool(QStringLiteral("systemctl"),
                     {QStringLiteral("--user"),
                      QStringLiteral("daemon-reload")}, out)
            || !runTool(QStringLiteral("systemctl"),
                        {QStringLiteral("--user"),
                         QStringLiteral("enable"),
                         QStringLiteral("--now"),
                         QStringLiteral("glass-live-captions.service")},
                        out)) {
            QFile::remove(service);
            fail(tr("systemd could not enable the live-captions "
                    "service: %1").arg(out));
            return;
        }
        onError = userUnitNotActiveError(
            QStringLiteral("glass-live-captions.service"),
            tr("Live captions"), tr("service"));
    } else if (!stopUserUnitVerified(
                   QStringLiteral("glass-live-captions.service"),
                   {service})) {
        offError = tr(
            "Live captions are off for the next sign-in, but "
            "stopping the captions service could not be "
            "confirmed, so it may keep captioning system "
            "audio until you sign out. Turn it on and off "
            "again to retry.");
    }
    readAll();
    if (!offError.isEmpty())
        fail(offError);
    else if (!onError.isEmpty())
        fail(onError);
    else if (m_liveCaptions != on)
        fail(tr("The live-captions service did not re-read as "
                "written."));
    else {
        m_status = on
            ? tr("Live captions on: system audio is captioned "
                 "in ~6-second chunks as notifications.")
            : tr("Live captions off.");
        emit changed();
    }
}

void PersonalInputBackend::setHeadPointer(bool on) {
    m_error.clear(); m_status.clear();
    QString error;
    if (on) {
        const QString eviacam = trustedExe(
            QStringLiteral("eviacam"));
        if (eviacam.isEmpty()) {
            fail(tr("eviacam (the head-tracking pointer) is not "
                    "installed, so there is nothing to turn on. "
                    "Install eviacam, then turn this on."));
            return;
        }
        const QStringList cameras = QDir(devRoot()).entryList(
            {QStringLiteral("video[0-9]*")},
            QDir::Files | QDir::System, QDir::Name);
        if (cameras.isEmpty()) {
            fail(tr("No camera was found (%1/video*), so head "
                    "movement cannot be tracked on this "
                    "computer.").arg(devRoot()));
            return;
        }
        if (!writeText(headPointerAutostart(),
                       QStringLiteral(
                           "[Desktop Entry]\nType=Application\n"
                           "Name=Head Pointer (eviacam)\nExec=")
                           + eviacam
                           + QStringLiteral(
                                 "\nX-GNOME-Autostart-enabled=true\n"),
                       error)) {
            fail(error); return;
        }
        if (!startTrustedDetached(eviacam, {})) {
            // Launch failure is not success (batch65, same as
            // Orca above): this was the one detached caller
            // still ignoring the result, so a trusted eviacam
            // that cannot exec read as on with nothing
            // tracking. Roll the autostart back so the toggle
            // re-reads off, and say so.
            QFile::remove(headPointerAutostart());
            readAll();
            fail(tr("Head pointer (eviacam) failed to start, "
                    "so it was turned back off. Check the "
                    "eviacam install, then turn this on again."));
            return;
        }
    } else {
        QFile::remove(headPointerAutostart());
        // Same stop honesty as Orca above (batch69).
        if (!stopA11yProcess(QStringLiteral("eviacam"))) {
            readAll();
            fail(tr("Head pointer is off for the next sign-in, "
                    "but the running eviacam could not be "
                    "stopped, so it may keep tracking until "
                    "you sign out. Turn it on and off again "
                    "to retry."));
            return;
        }
    }
    readAll();
    if (m_headPointer != on)
        fail(tr("Head pointer did not re-read as written in "
                "the autostart entry."));
    else {
        m_status = on
            ? tr("Head pointer on: eviacam tracks your head "
                 "with the camera and starts at sign-in.")
            : tr("Head pointer off.");
        emit changed();
    }
}

void PersonalInputBackend::setAutofillCards(bool on) {
    m_error.clear(); m_status.clear();
    const QVector<CardProfile> profiles = cardProfiles();
    if (profiles.isEmpty()) {
        fail(tr("No Firefox or Chromium profile was found on "
                "this computer, so there is no browser "
                "credit-card AutoFill switch to set."));
        return;
    }
    QString error;
    for (const CardProfile& profile : profiles) {
        if (profile.firefox) {
            // user.js is applied at every Firefox start and
            // wins over prefs.js; keep every other line.
            QStringList kept;
            QFile in(profile.path);
            if (in.open(QIODevice::ReadOnly))
                for (const QString& line :
                     QString::fromUtf8(in.readAll())
                         .split(QLatin1Char('\n')))
                    if (!line.contains(QStringLiteral(
                            "extensions.formautofill."
                            "creditCards.enabled")))
                        kept << line;
            while (!kept.isEmpty() && kept.last().trimmed().isEmpty())
                kept.removeLast();
            kept << QStringLiteral(
                        "user_pref(\"extensions.formautofill."
                        "creditCards.enabled\", %1);")
                        .arg(on ? QStringLiteral("true")
                                : QStringLiteral("false"));
            if (!writeText(profile.path,
                           kept.join(QLatin1Char('\n'))
                               + QLatin1Char('\n'),
                           error)) {
                fail(error); return;
            }
        } else {
            bool exists = false;
            QJsonDocument doc = readJsonFile(profile.path, exists);
            QJsonObject root = doc.object();
            QJsonObject autofill = root.value(
                QStringLiteral("autofill")).toObject();
            autofill.insert(QStringLiteral("credit_card_enabled"),
                            on);
            root.insert(QStringLiteral("autofill"), autofill);
            if (!writeJsonFile(profile.path, QJsonDocument(root),
                               error)) {
                fail(error); return;
            }
        }
    }
    // Keep the shared choice in step for the AutoFill summary
    // readers that still consult it.
    sharedCustomizeSet(QStringLiteral("autofill-cards"), on);
    readAll();
    if (m_autofillCards != on)
        fail(tr("Credit-card AutoFill did not re-read as "
                "written in the browser profile(s)."));
    else {
        m_status = on
            ? tr("Credit-card AutoFill on in your browser "
                 "profile(s); it applies at the next browser "
                 "start.")
            : tr("Credit-card AutoFill off in your browser "
                 "profile(s); it applies at the next browser "
                 "start.");
        emit changed();
    }
}

void PersonalInputBackend::setDiagnosticsReport(bool on) {
    m_error.clear(); m_status.clear();
    QString error, out, offError, onError;
    const QString service = userUnit(
        QStringLiteral("glass-diagnostics"),
        QStringLiteral("service"));
    const QString timer = userUnit(
        QStringLiteral("glass-diagnostics"),
        QStringLiteral("timer"));
    if (on) {
        QString docs = QStandardPaths::writableLocation(
            QStandardPaths::DocumentsLocation);
        if (docs.isEmpty())
            docs = QDir::homePath() + QStringLiteral("/Documents");
        const QString reportDir = docs
            + QStringLiteral("/Vision Diagnostics");
        // Batch80: the weekly script ran bare systemctl /
        // journalctl / coreutils under its pinned PATH
        // (/usr/local first -- a shadow there fabricated the
        // report the user shares by hand, or ran weekly as
        // the user), masked every section failure behind a
        // final echo (exit 0 even when no report file was
        // created), and ON settle re-read is-enabled only,
        // so a timer dying at once read clean on. Embed the
        // trusted absolute tools (comm-limits pattern;
        // systemctl/journalctl absent = honest refusal,
        // coreutils fall back to their /usr/bin home, never
        // a PATH lookup), propagate section failure as the
        // script exit, and verify the timer is-active.
        // hostname is dropped: inetutils is not in the
        // install closure and uname -a already carries the
        // node name -- the bare call failed silently into
        // the report. Journal unreadable stays a marked
        // degradation in the report, not a failed report.
        const QString systemctl =
            trustedExe(QStringLiteral("systemctl"));
        const QString journalctl =
            trustedExe(QStringLiteral("journalctl"));
        if (systemctl.isEmpty() || journalctl.isEmpty()) {
            fail(tr("%1 is not installed, so diagnostics "
                    "reports cannot be written.")
                     .arg(systemctl.isEmpty()
                              ? QStringLiteral("systemctl")
                              : QStringLiteral("journalctl")));
            return;
        }
        auto coreTool = [](const QString& name) {
            const QString path = trustedExe(name);
            return path.isEmpty()
                ? QStringLiteral("/usr/bin/") + name : path;
        };
        auto shellQuote = [](QString value) {
            value.replace(QLatin1Char('\''),
                          QStringLiteral("'\\''"));
            return QLatin1Char('\'') + value
                + QLatin1Char('\'');
        };
        // Local report only: system identity, failed units,
        // recent journal errors, disk/memory. Nothing is
        // uploaded anywhere; the user shares it by hand.
        // Batch103: the script ended `{ ... } > "$out"; echo
        // "$out"`, so a failed report write (full/read-only
        // Documents) still exited 0 -- the first-report check
        // below read success and the pane claimed weekly
        // reports while none existed, and the weekly unit
        // reported success forever. A write failure now exits
        // 1 (partial report removed) so turn-on surfaces it
        // and the timer unit fails honestly.
        const QString script = QStringLiteral(
            "#!/bin/sh\n"
            "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
            "/usr/bin:/sbin:/bin; export PATH\n"
            "# Vision diagnostics report (installed by Settings).\n"
            "# Writes a local report for the user to review or\n"
            "# share by hand. Nothing is uploaded.\n"
            "dir=%1\n"
            "'%4' -p \"$dir\" || exit 1\n"
            "stamp=$('%5' +%Y%m%d-%H%M%S) || exit 1\n"
            "[ -n \"$stamp\" ] || exit 1\n"
            "out=\"$dir/diagnostics-$stamp.txt\"\n"
            "fail=0\n"
            "{\n"
            "  echo \"Vision diagnostics report\"\n"
            "  '%5' -Is || { echo 'date failed'; fail=1; }\n"
            "  '%6' -a || { echo 'uname failed'; fail=1; }\n"
            "  '%7' /etc/os-release 2>/dev/null\n"
            "  echo; echo '== Failed units =='\n"
            "  '%2' --failed --no-pager 2>&1 || "
            "{ echo 'failed-units check failed'; fail=1; }\n"
            "  '%2' --user --failed --no-pager 2>&1 || "
            "{ echo 'user failed-units check failed'; "
            "fail=1; }\n"
            "  echo; echo '== Journal errors (7 days) =='\n"
            "  '%3' -p err --since '-7 days' -n 200 \\\n"
            "    --no-pager 2>&1 || echo 'journal not readable'\n"
            "  echo; echo '== Disk =='\n"
            "  '%8' -h 2>&1 || { echo 'df failed'; fail=1; }\n"
            "  echo; echo '== Memory =='\n"
            "  '%9' -h 2>&1 || { echo 'free failed'; fail=1; }\n"
            "} > \"$out\" || { echo 'diagnostics: report "
            "not written' >&2; exit 1; }\n"
            "[ -s \"$out\" ] || exit 1\n"
            "echo \"$out\"\n"
            "exit $fail\n")
            .arg(shellQuote(reportDir), systemctl, journalctl,
                 coreTool(QStringLiteral("mkdir")),
                 coreTool(QStringLiteral("date")),
                 coreTool(QStringLiteral("uname")),
                 coreTool(QStringLiteral("cat")),
                 coreTool(QStringLiteral("df")),
                 coreTool(QStringLiteral("free")));
        const QString scriptPath = visionScriptPath(
            QStringLiteral("glass-diagnostics.sh"));
        if (!writeText(scriptPath, script, error)
            || !QFile::setPermissions(scriptPath,
                    QFileDevice::ReadOwner | QFileDevice::WriteOwner
                        | QFileDevice::ExeOwner)) {
            fail(error.isEmpty()
                ? tr("Could not make %1 executable.").arg(scriptPath)
                : error);
            return;
        }
        if (!writeText(service,
                       QStringLiteral(
                           "[Unit]\nDescription=Vision diagnostics "
                           "report\n\n[Service]\nType=oneshot\n"
                           "ExecStart=%1\n")
                               .arg(systemdQuotedPath(scriptPath)),
                       error)
            || !writeText(timer,
                          QStringLiteral(
                              "[Unit]\nDescription=Vision "
                              "diagnostics report weekly\n\n"
                              "[Timer]\nOnCalendar=weekly\n"
                              "Persistent=true\n\n[Install]\n"
                              "WantedBy=timers.target\n"),
                          error)) {
            fail(error); return;
        }
        if (!runTool(QStringLiteral("systemctl"),
                     {QStringLiteral("--user"),
                      QStringLiteral("daemon-reload")}, out)
            || !runTool(QStringLiteral("systemctl"),
                        {QStringLiteral("--user"),
                         QStringLiteral("enable"),
                         QStringLiteral("--now"),
                         QStringLiteral("glass-diagnostics.timer")},
                        out)) {
            QFile::remove(service);
            QFile::remove(timer);
            fail(tr("systemd could not enable the diagnostics "
                    "timer: %1").arg(out));
            return;
        }
        // Enabled is not running (batch74-79 class): a timer
        // that died at once never writes the weekly report.
        QString activeOut;
        systemctlUserExit(
            {QStringLiteral("--user"),
             QStringLiteral("is-active"),
             QStringLiteral("glass-diagnostics.timer")},
            activeOut);
        const QString activeWord = activeOut.trimmed();
        if (activeWord != QStringLiteral("active")) {
            const bool known =
                activeWord == QStringLiteral("inactive")
                || activeWord == QStringLiteral("failed")
                || activeWord == QStringLiteral("activating")
                || activeWord == QStringLiteral("deactivating");
            onError = known
                ? tr("Diagnostics reports were turned on, but "
                     "the timer did not stay running, so "
                     "weekly reports may not be written until "
                     "you sign in again.")
                : tr("Diagnostics reports were turned on, but "
                     "whether the timer is running could not "
                     "be confirmed.");
        }
        // First report now, so the folder is never empty
        // while the row claims reports exist. Exit 0 alone
        // is not proof: the named file must exist non-empty.
        QString reportOut, reportErr;
        const bool reportRan = runCapture(
            QStringLiteral("/bin/sh"), {scriptPath},
            reportOut, reportErr, 60000);
        if (onError.isEmpty()
            && (!reportRan
                || QFileInfo(reportOut.trimmed()).size() <= 0))
            onError = tr("The first diagnostics report could "
                         "not be written: %1")
                          .arg(!reportErr.isEmpty() ? reportErr
                               : !reportRan
                                   ? tr("a section of the report "
                                        "failed")
                                   : tr("no report file appeared"));
    } else if (!stopUserUnitVerified(
                   QStringLiteral("glass-diagnostics.timer"),
                   {service, timer})) {
        offError = tr(
            "Diagnostics reports are off for the next "
            "sign-in, but stopping the diagnostics timer "
            "could not be confirmed, so it may keep writing "
            "reports until you sign out. Turn it on and off "
            "again to retry.");
    }
    sharedCustomizeSet(
        QStringLiteral("advanced-diagnostics-usage-data"), on);
    readAll();
    if (!offError.isEmpty())
        fail(offError);
    else if (!onError.isEmpty())
        fail(onError);
    else if (m_diagnosticsReport != on)
        fail(tr("The diagnostics timer did not re-read as "
                "written."));
    else {
        m_status = on
            ? tr("A diagnostics report is written weekly to "
                 "Documents/Vision Diagnostics. Nothing is "
                 "uploaded.")
            : tr("Diagnostics reports off; existing reports "
                 "were kept.");
        emit changed();
    }
}

void PersonalInputBackend::setFamilyLocationSharing(bool on) {
    m_error.clear(); m_status.clear();
    QString error, out;
    const QString service = userUnit(
        QStringLiteral("glass-family-location"),
        QStringLiteral("service"));
    const QString timer = userUnit(
        QStringLiteral("glass-family-location"),
        QStringLiteral("timer"));
    const QString dir = familyLocationDir();
    const QString sharedFile = dir + QStringLiteral("/location.json");
    QString offError;
    if (on) {
        const QString whereAmI = geoclueWhereAmI();
        if (whereAmI.isEmpty()) {
            fail(tr("GeoClue (geoclue-where-am-i) is not "
                    "installed, so this computer has no "
                    "location to share."));
            return;
        }
        if (trustedExe(QStringLiteral("pkexec")).isEmpty()) {
            fail(tr("pkexec is not installed, so administrator "
                    "approval cannot be asked to create the "
                    "shared family folder."));
            return;
        }
        // Shared folder other local accounts can traverse;
        // owned by this user so the timer can write the file.
        QString pkOut, pkErr;
        if (!runCapture(
                QStringLiteral("pkexec"),
                {QStringLiteral("sh"), QStringLiteral("-c"),
                 QStringLiteral(
                     "install -d -m 0755 \"$1\" && "
                     "chown \"$2\" \"$1\""),
                 QStringLiteral("sh"), dir,
                 QString::number(static_cast<uint>(::getuid()))},
                pkOut, pkErr, 120000)) {
            fail(tr("Creating the shared family folder failed: "
                    "%1").arg(pkErr.isEmpty() ? pkOut : pkErr));
            return;
        }
        if (!QFileInfo(dir).isDir()) {
            fail(tr("The shared family folder %1 was not "
                    "created.").arg(dir));
            return;
        }
        const QString script = QStringLiteral(
            "#!/bin/sh\n"
            "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
            "/usr/bin:/sbin:/bin; export PATH\n"
            "# Vision family location (installed by Settings).\n"
            "# Asks GeoClue for a fix and writes it where other\n"
            "# local accounts on this computer can read it.\n"
            "out=\"%1\"\n"
            "fix=$(\"%2\" -t 15 2>/dev/null)\n"
            // Batch105: lat/lon are interpolated unquoted
            // into location.json and acc inside quotes, so
            // only a plain number (acc: number + optional
            // unit word) may be extracted. The rest of the
            // GeoClue line verbatim let a non-numeric fix
            // (locale decimal comma, nan, crafted value)
            // write invalid or spoofed JSON into the file
            // other local accounts read; anything else now
            // extracts empty and writes the honest no-fix
            // error file below.
            "lat=$(printf %s \"$fix\" | sed -nE "
            "'s/^Latitude: *(-?[0-9]+(\\.[0-9]+)?) *$/"
            "\\1/p' | head -n 1)\n"
            "lon=$(printf %s \"$fix\" | sed -nE "
            "'s/^Longitude: *(-?[0-9]+(\\.[0-9]+)?) *$/"
            "\\1/p' | head -n 1)\n"
            "acc=$(printf %s \"$fix\" | sed -nE "
            "'s/^Accuracy: *([0-9]+(\\.[0-9]+)?"
            "( [A-Za-z]+)?) *$/\\1/p' | head -n 1)\n"
            "now=$(date -Is)\n"
            "if [ -n \"$lat\" ] && [ -n \"$lon\" ]; then\n"
            "  printf '{\"latitude\": %s, \"longitude\": %s, "
            "\"accuracy\": \"%s\", \"updated\": \"%s\"}\\n' \\\n"
            "    \"$lat\" \"$lon\" \"$acc\" \"$now\" > \"$out.tmp\"\n"
            "else\n"
            "  printf '{\"error\": \"no location fix\", "
            "\"updated\": \"%s\"}\\n' \"$now\" > \"$out.tmp\"\n"
            "fi\n"
            // Batch104: the printf into $out.tmp was unchecked
            // and chmod&&mv ran regardless, so a failed write
            // (full/blocked shared folder) still exited 0 --
            // chmod succeeded on a planted tmp directory and
            // mv renamed it onto location.json -- while the
            // pane and the timer unit claimed the location
            // was shared. A no-fix error file is honest and
            // still exits 0; only a write/chmod/mv failure
            // fails, with a journal line and no partial file.
            // $? here is the if-construct status, i.e. the
            // printf that ran.
            "if [ $? -ne 0 ]; then\n"
            "  echo 'family-location: location not written' "
            ">&2\n"
            "  rm -f \"$out.tmp\"; exit 1\n"
            "fi\n"
            "if ! chmod 0644 \"$out.tmp\" "
            "|| ! mv \"$out.tmp\" \"$out\"; then\n"
            "  echo 'family-location: location not written' "
            ">&2\n"
            "  rm -f \"$out.tmp\"; exit 1\n"
            "fi\n")
            .arg(sharedFile, whereAmI);
        const QString scriptPath = visionScriptPath(
            QStringLiteral("glass-family-location.sh"));
        if (!writeText(scriptPath, script, error)
            || !QFile::setPermissions(scriptPath,
                    QFileDevice::ReadOwner | QFileDevice::WriteOwner
                        | QFileDevice::ExeOwner)) {
            fail(error.isEmpty()
                ? tr("Could not make %1 executable.").arg(scriptPath)
                : error);
            return;
        }
        if (!writeText(service,
                       QStringLiteral(
                           "[Unit]\nDescription=Vision family "
                           "location\n\n[Service]\nType=oneshot\n"
                           "ExecStart=%1\n")
                               .arg(systemdQuotedPath(scriptPath)),
                       error)
            || !writeText(timer,
                          QStringLiteral(
                              "[Unit]\nDescription=Vision family "
                              "location every 15 minutes\n\n"
                              "[Timer]\nOnBootSec=2min\n"
                              "OnUnitActiveSec=15min\n"
                              "Persistent=true\n\n[Install]\n"
                              "WantedBy=timers.target\n"),
                          error)) {
            fail(error); return;
        }
        if (!runTool(QStringLiteral("systemctl"),
                     {QStringLiteral("--user"),
                      QStringLiteral("daemon-reload")}, out)
            || !runTool(QStringLiteral("systemctl"),
                        {QStringLiteral("--user"),
                         QStringLiteral("enable"),
                         QStringLiteral("--now"),
                         QStringLiteral(
                             "glass-family-location.timer")},
                        out)) {
            QFile::remove(service);
            QFile::remove(timer);
            fail(tr("systemd could not enable the family "
                    "location timer: %1").arg(out));
            return;
        }
        // First fix now. No fix writes an honest error file
        // and does not fail the toggle, but a script failure
        // (batch104: the shared location could not be
        // written) must surface instead of claiming sharing
        // on; the timer stays enabled for the 15-minute
        // retry, exactly like the diagnostics first report.
        QString firstOut;
        if (!runTool(QStringLiteral("/bin/sh"), {scriptPath},
                     firstOut, 30000))
            offError = tr(
                "Location sharing is on and the timer will "
                "retry every 15 minutes, but the first shared "
                "location could not be written: %1")
                .arg(firstOut.trimmed().isEmpty()
                         ? sharedFile : firstOut.trimmed());
    } else {
        // Stop owned + awaited + verified (backend batch70):
        // disable --now and daemon-reload results were ignored
        // and the unit files deleted, so the toggle re-read
        // off and claimed the shared file removed while the
        // loaded timer could keep running and recreating it
        // (a11y stop class, batch69; privacy-relevant here).
        // Persisted off (units gone, customize flag below)
        // stays either way so the next sign-in is off; only
        // disable exit 0 + reload exit 0 + timer no longer
        // active confirm the stop.
        QString ctlOut;
        const bool disabled = systemctlUserExit(
            {QStringLiteral("--user"),
             QStringLiteral("disable"), QStringLiteral("--now"),
             QStringLiteral("glass-family-location.timer")},
            ctlOut) == 0;
        QFile::remove(service);
        QFile::remove(timer);
        // Stop sharing means the shared file goes away too.
        QFile::remove(sharedFile);
        const bool fileGone = !QFile::exists(sharedFile);
        const bool reloaded = systemctlUserExit(
            {QStringLiteral("--user"),
             QStringLiteral("daemon-reload")}, ctlOut) == 0;
        const int activeExit = systemctlUserExit(
            {QStringLiteral("--user"),
             QStringLiteral("is-active"),
             QStringLiteral("glass-family-location.timer")},
            ctlOut);
        const bool inactive = activeExit == 3
            || (activeExit > 0
                && (ctlOut == QStringLiteral("inactive")
                    || ctlOut == QStringLiteral("failed")));
        if (!fileGone)
            offError = tr(
                "Location sharing is off for the next sign-in, "
                "but the shared location file could not be "
                "removed, so other accounts on this computer "
                "may still read your last shared location. "
                "Turn it on and off again to retry.");
        else if (!disabled || !reloaded || !inactive)
            offError = tr(
                "Location sharing is off for the next sign-in "
                "and the shared location file was removed, but "
                "stopping the family location timer could not "
                "be confirmed, so it may keep sharing your "
                "location until you sign out. Turn it on and "
                "off again to retry.");
    }
    sharedCustomizeSet(QStringLiteral("family-location-sharing"),
                       on);
    readAll();
    if (!offError.isEmpty())
        fail(offError);
    else if (m_familyLocationSharing != on)
        fail(tr("The family location timer did not re-read as "
                "written."));
    else {
        m_status = on
            ? tr("Location sharing on for other accounts on "
                 "this computer: %1, updated every 15 minutes.")
                  .arg(sharedFile)
            : tr("Location sharing off; the shared location "
                 "file was removed.");
        emit changed();
    }
}

void PersonalInputBackend::setAutofillPasskeys(bool on) {
    m_error.clear(); m_status.clear();
    // Security batch1000: Privacy > Passkeys master OFF =
    // this row never writes WebAuthn back on in Firefox,
    // whatever the AutoFill row says. Turning passkeys
    // off stays allowed.
    if (on && !passkeyprivacy::passkeysMasterOn()) {
        fail(tr("Passkeys are off in Settings > Privacy > "
                "Passkeys, so AutoFill cannot turn them on "
                "in Firefox."));
        return;
    }
    const QVector<PasskeyProfile> profiles = passkeyProfiles();
    if (profiles.isEmpty()) {
        fail(tr("No Firefox profile was found on this "
                "computer, so there is no passkey (WebAuthn) "
                "switch to set. Chromium exposes no equivalent "
                "profile switch."));
        return;
    }
    QString error;
    for (const PasskeyProfile& profile : profiles) {
        // user.js is applied at every Firefox start and wins
        // over prefs.js; keep every other line.
        QStringList kept;
        QFile in(profile.userJs);
        if (in.open(QIODevice::ReadOnly))
            for (const QString& line :
                 QString::fromUtf8(in.readAll())
                     .split(QLatin1Char('\n')))
                if (!line.contains(QStringLiteral(
                        "security.webauth.webauthn\"")))
                    kept << line;
        while (!kept.isEmpty() && kept.last().trimmed().isEmpty())
            kept.removeLast();
        kept << QStringLiteral(
                    "user_pref(\"security.webauth.webauthn\", "
                    "%1);")
                    .arg(on ? QStringLiteral("true")
                            : QStringLiteral("false"));
        if (!writeText(profile.userJs,
                       kept.join(QLatin1Char('\n'))
                           + QLatin1Char('\n'),
                       error)) {
            fail(error); return;
        }
    }
    sharedCustomizeSet(QStringLiteral("autofill-passkeys"), on);
    readAll();
    if (m_autofillPasskeys != on)
        fail(tr("Passkey AutoFill did not re-read as written "
                "in the Firefox profile(s)."));
    else {
        m_status = on
            ? tr("Passkeys on in Firefox; it applies at the "
                 "next Firefox start.")
            : tr("Passkeys off in Firefox at the next start; "
                 "security-key sign-in there stops too, "
                 "because Firefox has one WebAuthn switch.");
        emit changed();
    }
}

// Family purchase/subscription sharing: a daily timer writes
// one world-readable JSON file other local accounts (and
// Store's Installed page) can read. Purchases = the user
// Flatpak app library; subscriptions = the user Flatpak
// remotes this account follows. No cloud, no payment account.
// Backend batch83: the generated script masked every flatpak
// failure as an empty library (returncode ignored, exception
// -> txt=""), overwrote the shared file with apps=[] and
// exited 0; the first write ran the script by its
// ~/.local/share path through runCapture, which trustedExe
// refuses outside the harness, so ON always failed on a real
// system; ON never verified the timer is-active; the pkexec
// root shell ran bare install/chown under the pinned PATH
// (/usr/local first); ExecStart was unquoted; and the shared
// identity came from the spoofable $USER.
void PersonalInputBackend::setFamilyLibrarySharing(
        bool purchases, bool on) {
    m_error.clear(); m_status.clear();
    QString offError;
    const QString unit = purchases
        ? QStringLiteral("glass-family-purchases")
        : QStringLiteral("glass-family-subscriptions");
    const QString fileName = purchases
        ? QStringLiteral("purchases.json")
        : QStringLiteral("subscriptions.json");
    const QString service = userUnit(unit, QStringLiteral("service"));
    const QString timer = userUnit(unit, QStringLiteral("timer"));
    const QString dir = familyLocationDir();
    const QString sharedFile = dir + QLatin1Char('/') + fileName;
    const QString scriptPath = visionScriptPath(unit
                                               + QStringLiteral(".py"));
    QString error, out;
    if (on) {
        const QString flatpakExe =
            trustedExe(QStringLiteral("flatpak"));
        if (flatpakExe.isEmpty()) {
            fail(tr("Flatpak is not installed, so there is no "
                    "app library or remote list to share."));
            return;
        }
        const QString pythonExe =
            trustedExe(QStringLiteral("python3"));
        if (pythonExe.isEmpty()) {
            fail(tr("python3 is not installed, so the sharing "
                    "script cannot run."));
            return;
        }
        const QString installExe =
            trustedExe(QStringLiteral("install"));
        const QString chownExe =
            trustedExe(QStringLiteral("chown"));
        if (trustedExe(QStringLiteral("pkexec")).isEmpty()
            || installExe.isEmpty() || chownExe.isEmpty()) {
            fail(tr("pkexec is not installed, so administrator "
                    "approval cannot be asked to create the "
                    "shared family folder."));
            return;
        }
        QString pkOut, pkErr;
        if (!runCapture(
                QStringLiteral("pkexec"),
                {QStringLiteral("sh"), QStringLiteral("-c"),
                 QStringLiteral(
                     "\"$1\" -d -m 0755 \"$3\" && "
                     "\"$2\" \"$4\" \"$3\""),
                 QStringLiteral("sh"), installExe, chownExe,
                 dir,
                 QString::number(static_cast<uint>(::getuid()))},
                pkOut, pkErr, 120000)
            || !QFileInfo(dir).isDir()) {
            fail(tr("Creating the shared family folder failed: "
                    "%1").arg(pkErr.isEmpty() ? pkOut : pkErr));
            return;
        }
        // Paths embedded in the python script are escaped for
        // its double-quoted strings, never raw.
        auto pyEsc = [](QString v) {
            return v.replace(QLatin1Char('\\'),
                             QStringLiteral("\\\\"))
                .replace(QLatin1Char('"'),
                         QStringLiteral("\\\""));
        };
        const QString script = purchases
            ? QStringLiteral(
                  "#!%3\n"
                  "# Vision family purchase sharing (Settings).\n"
                  "# Writes this account's Flatpak app library\n"
                  "# where other local accounts can read it.\n"
                  "import datetime, json, os, pwd, subprocess, sys\n"
                  "import datetime, json, os, pwd, subprocess\n"
                  "for _k in (\"FLATPAK_USER_DIR\", "
                  "\"FLATPAK_SYSTEM_DIR\", \"FLATPAK_CONFIG_DIR\", "
                  "\"FLATPAK_RUN_DIR\", "
                  "\"FLATPAK_SYSTEM_CACHE_DIR\", "
                  "\"XDG_DATA_HOME\"):\n"
                  "    os.environ.pop(_k, None)\n"
                  "os.environ[\"HOME\"] = "
                  "pwd.getpwuid(os.getuid()).pw_dir\n"
                  "out = \"%1\"\n"
                  "rows = []\n"
                  "try:\n"
                  "    r = subprocess.run(\n"
                  "        [\"%2\", \"list\", \"--user\","
                  " \"--app\", \"--columns=application,name,"
                  "version\"], capture_output=True, text=True,"
                  " timeout=60)\n"
                  "except Exception as e:\n"
                  "    print(e, file=sys.stderr); sys.exit(1)\n"
                  "if r.returncode != 0:\n"
                  "    print(r.stderr.strip() or"
                  " 'flatpak list failed', file=sys.stderr)\n"
                  "    sys.exit(1)\n"
                  "for line in r.stdout.splitlines():\n"
                  "    f = line.split(\"\\t\")\n"
                  "    if len(f) >= 2 and f[0]:\n"
                  "        rows.append({\"appId\": f[0],"
                  " \"name\": f[1], \"version\":"
                  " f[2] if len(f) > 2 else \"\"})\n"
                  "try:\n"
                  "    user = pwd.getpwuid(os.getuid()).pw_name\n"
                  "except Exception:\n"
                  "    user = 'uid%d' % os.getuid()\n"
                  "data = {\"user\": user, \"updated\":"
                  " datetime.datetime.now()"
                  ".astimezone().isoformat(timespec=\"seconds\"),"
                  " \"apps\": rows}\n"
                  "tmp = out + \".tmp\"\n"
                  "with open(tmp, \"w\") as fh:\n"
                  "    json.dump(data, fh)\n"
                  "os.chmod(tmp, 0o644)\n"
                  "os.replace(tmp, out)\n")
                      .arg(pyEsc(sharedFile), pyEsc(flatpakExe),
                           pythonExe)
            : QStringLiteral(
                  "#!%3\n"
                  "# Vision family subscription sharing\n"
                  "# (Settings). Writes this account's Flatpak\n"
                  "# remotes where other local accounts can\n"
                  "# read them.\n"
                  "import datetime, json, os, pwd, subprocess, sys\n"
                  "import datetime, json, os, pwd, subprocess\n"
                  "for _k in (\"FLATPAK_USER_DIR\", "
                  "\"FLATPAK_SYSTEM_DIR\", \"FLATPAK_CONFIG_DIR\", "
                  "\"FLATPAK_RUN_DIR\", "
                  "\"FLATPAK_SYSTEM_CACHE_DIR\", "
                  "\"XDG_DATA_HOME\"):\n"
                  "    os.environ.pop(_k, None)\n"
                  "os.environ[\"HOME\"] = "
                  "pwd.getpwuid(os.getuid()).pw_dir\n"
                  "out = \"%1\"\n"
                  "rows = []\n"
                  "try:\n"
                  "    r = subprocess.run(\n"
                  "        [\"%2\", \"remotes\", \"--user\","
                  " \"--columns=name,url\"],"
                  " capture_output=True, text=True,"
                  " timeout=60)\n"
                  "except Exception as e:\n"
                  "    print(e, file=sys.stderr); sys.exit(1)\n"
                  "if r.returncode != 0:\n"
                  "    print(r.stderr.strip() or"
                  " 'flatpak remotes failed', file=sys.stderr)\n"
                  "    sys.exit(1)\n"
                  "for line in r.stdout.splitlines():\n"
                  "    f = line.split(\"\\t\")\n"
                  "    if len(f) >= 2 and f[0]:\n"
                  "        rows.append({\"name\": f[0],"
                  " \"url\": f[1]})\n"
                  "try:\n"
                  "    user = pwd.getpwuid(os.getuid()).pw_name\n"
                  "except Exception:\n"
                  "    user = 'uid%d' % os.getuid()\n"
                  "data = {\"user\": user, \"updated\":"
                  " datetime.datetime.now()"
                  ".astimezone().isoformat(timespec=\"seconds\"),"
                  " \"remotes\": rows}\n"
                  "tmp = out + \".tmp\"\n"
                  "with open(tmp, \"w\") as fh:\n"
                  "    json.dump(data, fh)\n"
                  "os.chmod(tmp, 0o644)\n"
                  "os.replace(tmp, out)\n")
                      .arg(pyEsc(sharedFile), pyEsc(flatpakExe),
                           pythonExe);
        if (!writeText(scriptPath, script, error)
            || !QFile::setPermissions(scriptPath,
                    QFileDevice::ReadOwner | QFileDevice::WriteOwner
                        | QFileDevice::ExeOwner)) {
            fail(error.isEmpty()
                ? tr("Could not make %1 executable.").arg(scriptPath)
                : error);
            return;
        }
        // First write now, before enabling anything, so a
        // flatpak failure is an honest error with the
        // previous shared file (and any existing timer)
        // untouched -- never an empty file claimed as on.
        // Run through the trusted python3: the script itself
        // lives in ~/.local/share, which runCapture refuses
        // as an untrusted program path.
        QString runOut, runErr;
        if (!runCapture(pythonExe, {scriptPath}, runOut, runErr,
                        90000)
            || !QFile::exists(sharedFile)) {
            readAll();
            fail(tr("The first shared %1 file could not be "
                    "written: %2")
                     .arg(fileName,
                          runErr.isEmpty() ? runOut : runErr));
            return;
        }
        QString quotedScript = scriptPath;
        quotedScript.replace(QLatin1Char('\\'),
                             QStringLiteral("\\\\"))
            .replace(QLatin1Char('"'), QStringLiteral("\\\""));
        if (!writeText(service,
                       QStringLiteral(
                           "[Unit]\nDescription=Vision family "
                           "%1 sharing\n\n[Service]\n"
                           "Type=oneshot\n"
                           "UnsetEnvironment=FLATPAK_USER_DIR FLATPAK_SYSTEM_DIR FLATPAK_CONFIG_DIR FLATPAK_RUN_DIR FLATPAK_SYSTEM_CACHE_DIR XDG_DATA_HOME\n"
                           "Environment=HOME=%h\n"
                           "Environment=PATH=/usr/local/sbin:"
                           "/usr/local/bin:/usr/sbin:/usr/bin:"
                           "/sbin:/bin\nExecStart=\"%2\"\n")
                           .arg(purchases ? QStringLiteral("purchase")
                                          : QStringLiteral("subscription"),
                                quotedScript),
                       error)
            || !writeText(timer,
                          QStringLiteral(
                              "[Unit]\nDescription=Vision family "
                              "sharing daily\n\n[Timer]\n"
                              "OnBootSec=5min\nOnCalendar=daily\n"
                              "Persistent=true\n\n[Install]\n"
                              "WantedBy=timers.target\n"),
                          error)) {
            fail(error); return;
        }
        if (!runTool(QStringLiteral("systemctl"),
                     {QStringLiteral("--user"),
                      QStringLiteral("daemon-reload")}, out)
            || !runTool(QStringLiteral("systemctl"),
                        {QStringLiteral("--user"),
                         QStringLiteral("enable"),
                         QStringLiteral("--now"),
                         unit + QStringLiteral(".timer")},
                        out)) {
            QFile::remove(service);
            QFile::remove(timer);
            fail(tr("systemd could not enable the family "
                    "sharing timer: %1").arg(out));
            return;
        }
        // Enabled is not running: verify the timer is
        // actually active, unknown included (batch82 class).
        QString activeOut;
        const int activeExit = systemctlUserExit(
            {QStringLiteral("--user"),
             QStringLiteral("is-active"),
             unit + QStringLiteral(".timer")}, activeOut);
        if (activeExit != 0
            || activeOut != QStringLiteral("active")) {
            sharedCustomizeSet(
                purchases
                    ? QStringLiteral("family-purchase-sharing")
                    : QStringLiteral("family-subscription-sharing"),
                on);
            readAll();
            fail(tr("The family sharing timer did not stay "
                    "running, so daily sharing could not be "
                    "confirmed. Turn it off and on again to "
                    "retry."));
            return;
        }
    } else {
        // Stop sharing means the shared file goes away too;
        // an unconfirmed stop / surviving shared file is an
        // honest error, never clean off (batch71).
        bool filesGone = false;
        const bool stopped = stopUserUnitVerified(
            unit + QStringLiteral(".timer"),
            {service, timer, scriptPath, sharedFile},
            &filesGone);
        if (!filesGone)
            offError = tr(
                "%1 sharing is off for the next sign-in, but "
                "the shared file could not be removed, so "
                "other accounts on this computer may still "
                "read it. Turn it on and off again to retry.")
                .arg(purchases ? tr("Purchase")
                               : tr("Subscription"));
        else if (!stopped)
            offError = tr(
                "%1 sharing is off for the next sign-in and "
                "the shared file was removed, but stopping "
                "the sharing timer could not be confirmed, "
                "so it may keep sharing until you sign out. "
                "Turn it on and off again to retry.")
                .arg(purchases ? tr("Purchase")
                               : tr("Subscription"));
    }
    sharedCustomizeSet(purchases
                           ? QStringLiteral("family-purchase-sharing")
                           : QStringLiteral("family-subscription-sharing"),
                       on);
    readAll();
    const bool now = purchases ? m_familyPurchaseSharing
                               : m_familySubscriptionSharing;
    if (!offError.isEmpty())
        fail(offError);
    else if (now != on)
        fail(tr("The family sharing timer did not re-read as "
                "written."));
    else {
        m_status = on
            ? tr("%1 sharing on for other accounts on this "
                 "computer: %2, updated daily.")
                  .arg(purchases ? tr("Purchase")
                                 : tr("Subscription"),
                       sharedFile)
            : tr("%1 sharing off; the shared file was removed.")
                  .arg(purchases ? tr("Purchase")
                                 : tr("Subscription"));
        emit changed();
    }
}
void PersonalInputBackend::setFamilyPurchaseSharing(bool on) {
    setFamilyLibrarySharing(true, on);
}
void PersonalInputBackend::setFamilySubscriptionSharing(bool on) {
    setFamilyLibrarySharing(false, on);
}

void PersonalInputBackend::setFnKeyAction(const QString& label) {
    m_error.clear(); m_status.clear();
    const QString conf = fnKeydConfPath();
    if (label == tr("Function")) {
        if (QFile::exists(conf)) {
            if (trustedExe(QStringLiteral("pkexec")).isEmpty()) {
                fail(tr("pkexec is not installed, so "
                        "administrator approval cannot be asked "
                        "to remove the fn remap."));
                return;
            }
            const QString systemctl =
                trustedExe(QStringLiteral("systemctl"));
            if (systemctl.isEmpty()) {
                fail(tr("systemctl is not installed, so "
                        "removing the fn remap cannot be "
                        "confirmed."));
                return;
            }
            // Backend batch73: the old `rm -f conf; systemctl
            // is-active --quiet keyd && systemctl restart keyd
            // || true` masked every failure behind the last
            // command -- a failed rm, or a failed keyd restart
            // leaving the old mapping live in the running
            // daemon, read as clean Function. Verify in the
            // root shell: rm ok, conf gone, and keyd either
            // not running or restarted clean. systemctl
            // travels as a trusted absolute path ($2), never
            // a bare name the root shell resolves.
            QString out, err;
            if (!runCapture(
                    QStringLiteral("pkexec"),
                    {QStringLiteral("sh"), QStringLiteral("-c"),
                     QStringLiteral(
                         "rm -f \"$1\"; r=$?; "
                         "state=$(\"$2\" is-active keyd "
                         "2>/dev/null); k=0; "
                         "if [ \"$state\" = active ]; then "
                         "\"$2\" restart keyd; k=$?; "
                         "elif [ \"$state\" != inactive ] && "
                         "[ \"$state\" != failed ]; then k=1; "
                         "fi; [ \"$r\" -eq 0 ] && "
                         "[ ! -e \"$1\" ] && [ \"$k\" -eq 0 ]"),
                     QStringLiteral("sh"), conf, systemctl},
                    out, err, 120000)) {
                fail(tr("Removing the fn remap failed: %1")
                         .arg(err.isEmpty() ? out : err));
                return;
            }
        }
    } else {
        if (trustedExe(
                QStringLiteral("keyd")).isEmpty()) {
            fail(tr("keyd is not installed, so the fn key "
                    "cannot be remapped on this computer."));
            return;
        }
        if (trustedExe(QStringLiteral("pkexec")).isEmpty()) {
            fail(tr("pkexec is not installed, so administrator "
                    "approval cannot be asked for the keyboard "
                    "change."));
            return;
        }
        const QString action = label == tr("Control")
            ? QStringLiteral("leftcontrol")
            : QStringLiteral("noop");
        const QString confContent = QStringLiteral(
            "# Vision OS fn modifier (Settings).\n"
            "[ids]\n*\n\n[main]\nfn = %1\n").arg(action);
        const QString systemctl =
            trustedExe(QStringLiteral("systemctl"));
        if (systemctl.isEmpty()) {
            fail(tr("systemctl is not installed, so the fn "
                    "key cannot be remapped on this computer."));
            return;
        }
        QString out, err;
        if (!runCapture(
                QStringLiteral("pkexec"),
                {QStringLiteral("sh"), QStringLiteral("-c"),
                 kRootInstallFn + QStringLiteral(
                     "vi \"$2\" 0644 \"$1\" && "
                     "\"$3\" enable keyd && "
                     "\"$3\" restart keyd"),
                 QStringLiteral("sh"), confContent, conf,
                 systemctl},
                out, err, 120000)) {
            fail(tr("Setting the fn key failed: %1")
                     .arg(err.isEmpty() ? out : err));
            return;
        }
    }
    sharedCustomizeSet(
        QStringLiteral("modifier-keys-function-fn"), label);
    readAll();
    if (m_fnKeyAction != label)
        fail(tr("The fn key was set to %1, but the keyd "
                "config still reports %2.")
                 .arg(label, m_fnKeyAction));
    else {
        m_status = label == tr("Function")
            ? tr("fn key back to Function; the Vision keyd "
                 "remap was removed.")
            : tr("fn key now acts as %1 (keyd). Keyboards "
                 "whose fn never reaches the OS are "
                 "unaffected.").arg(label);
        emit changed();
    }
}
