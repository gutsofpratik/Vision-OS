// Standalone harness for trusted executable resolution
// (src/trustedexe.h): PATH shadows (~/.local/bin, /tmp) must never
// stand in for pkexec/pacman/flatpak, only absolute executables in
// trusted system dirs resolve, and the pkexec environment carries
// no loader/interpreter hooks.
// Build: cmake -DGLASS_STORE_TESTS=ON .. && ctest -R trustedexe
#include "trustedexe.h"
#include <sys/un.h>
#include <sys/socket.h>
#include <cstring>
#include <unistd.h>
#include <QDir>
#include <QFile>
#include <cstdio>

using namespace StoreTrusted;
static int failures = 0, checks = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        ++checks;                                                       \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);  \
            ++failures;                                                 \
        }                                                               \
    } while (0)

int main() {
    // Trusted dirs are system dirs only: no /usr/local, no home.
    CHECK(trustedPath() == QStringLiteral("/usr/sbin:/usr/bin:/sbin:/bin"));
    CHECK(inTrustedDir(QStringLiteral("/usr/bin/pacman")));
    CHECK(inTrustedDir(QStringLiteral("/bin/sh")));
    CHECK(!inTrustedDir(QStringLiteral("/usr/local/bin/pacman")));
    CHECK(!inTrustedDir(QDir::homePath()
                          + QStringLiteral("/.local/bin/pacman")));
    CHECK(!inTrustedDir(QStringLiteral("/tmp/pkexec")));
    CHECK(!inTrustedDir(QStringLiteral("/var/tmp/pkexec")));
    CHECK(!inTrustedDir(QStringLiteral("/dev/shm/pkexec")));

    // A PATH shadow never resolves: plant fake pkexec/pacman in a
    // temp dir, put it first in PATH, and confirm resolution still
    // returns only a trusted absolute path (or empty), never the
    // shadow. (Settings' temp-dir harness fallback is NOT ported.)
    const QString shadowDir = QDir::tempPath()
        + QStringLiteral("/glass-store-trustedexe-test");
    QDir().mkpath(shadowDir);
    for (const QString& name : {QStringLiteral("pkexec"),
                                QStringLiteral("pacman"),
                                QStringLiteral("flatpak"),
                                QStringLiteral("yay"),
                                QStringLiteral("paru"),
                                QStringLiteral("wine"),
                                QStringLiteral("waydroid"),
                                QStringLiteral("darling"),
                                QStringLiteral("fusermount3")}) {
        QFile f(shadowDir + QLatin1Char('/') + name);
        if (f.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
            f.write("#!/bin/sh\nexit 0\n");
            f.close();
            f.setPermissions(QFileDevice::ReadOwner
                             | QFileDevice::WriteOwner
                             | QFileDevice::ExeOwner);
        }
    }
    qputenv("PATH", (shadowDir + QStringLiteral(":")
                     + qEnvironmentVariable("PATH")).toUtf8());
    for (const QString& name : {QStringLiteral("pkexec"),
                                QStringLiteral("pacman"),
                                QStringLiteral("flatpak"),
                                QStringLiteral("yay"),
                                QStringLiteral("paru"),
                                QStringLiteral("wine"),
                                QStringLiteral("waydroid"),
                                QStringLiteral("darling"),
                                QStringLiteral("fusermount3")}) {
        const QString resolved = trustedExe(name);
        CHECK(!resolved.startsWith(shadowDir));
        CHECK(resolved.isEmpty() || isTrustedExePath(resolved));
    }
    // sh exists in a trusted dir on any Linux system.
    CHECK(isTrustedExePath(trustedExe(QStringLiteral("sh"))));
    // A tool that exists only as the shadow refuses (empty).
    CHECK(trustedExe(QStringLiteral("glass-store-no-such-tool-xyz"))
              .isEmpty());

    // Absolute paths: trusted+executable only.
    CHECK(isTrustedExePath(trustedExe(QStringLiteral("sh"))));
    CHECK(!isTrustedExePath(shadowDir + QStringLiteral("/pkexec")));
    CHECK(trustedExe(shadowDir + QStringLiteral("/pkexec")).isEmpty());
    CHECK(trustedExe(QStringLiteral("relative/pacman")).isEmpty());
    CHECK(trustedExe(QString()).isEmpty());
    CHECK(!isTrustedExePath(QStringLiteral("pacman")));
    CHECK(!isTrustedExePath(QString()));

    // Sanitized pkexec env: fixed PATH, no loader/interpreter hooks
    // even when the session environment carries them.
    qputenv("LD_PRELOAD", "/tmp/evil.so");
    qputenv("LD_LIBRARY_PATH", "/tmp/evil");
    qputenv("PYTHONPATH", "/tmp/evil");
    const QProcessEnvironment env = sanitizedPkexecEnv();
    CHECK(env.value(QStringLiteral("PATH")) == trustedPath());
    CHECK(!env.contains(QStringLiteral("LD_PRELOAD")));
    CHECK(!env.contains(QStringLiteral("LD_LIBRARY_PATH")));
    CHECK(!env.contains(QStringLiteral("PYTHONPATH")));
    CHECK(!env.contains(QStringLiteral("HOME")));

    // Sanitized tool env (side procs): hooks stripped, trusted
    // dirs first in PATH, session keys like HOME preserved.
    qputenv("LD_AUDIT", "/tmp/evil.so");
    qputenv("LD_DEBUG_OUTPUT", "/tmp/evil");
    qputenv("NODE_OPTIONS", "--require=/tmp/evil.js");
    qputenv("BASH_ENV", "/tmp/evil.sh");
    qputenv("ENV", "/tmp/evil.sh");
    qputenv("PERL5OPT", "-Mevil");
    qputenv("RUBYOPT", "-revil");
    qputenv("GIT_SSH_COMMAND", "/tmp/evil");
    qputenv("GIT_CONFIG_COUNT", "1");
    qputenv("GIT_CONFIG_KEY_0", "core.sshCommand");
    qputenv("SUDO_ASKPASS", "/tmp/evil");
    qputenv("SSH_ASKPASS", "/tmp/evil");
    // per-app trusted env scrubs qt plugin env (batch74)
    qputenv("QT_PLUGIN_PATH", "/tmp/evil74/plugins");
    qputenv("QML_IMPORT_PATH", "/tmp/evil74/qml");
    qputenv("QML2_IMPORT_PATH", "/tmp/evil74/qml2");
    qputenv("QT_QPA_PLATFORM_PLUGIN_PATH", "/tmp/evil74/qpa");
    qputenv("GLIBC_TUNABLES", "glibc.malloc.check=3");
    // Non-const (batch108): pile blocks below qputenv new
    // plants and must refresh toolEnv = sanitizedToolEnv()
    // before checking it -- checking this first snapshot made
    // scrub checks vacuous and kept-key checks fail.
    QProcessEnvironment toolEnv = sanitizedToolEnv();
    CHECK(toolEnv.value(QStringLiteral("PATH"))
              .startsWith(trustedPath() + QLatin1Char(':')));
    CHECK(!toolEnv.contains(QStringLiteral("LD_PRELOAD")));
    CHECK(!toolEnv.contains(QStringLiteral("LD_LIBRARY_PATH")));
    CHECK(!toolEnv.contains(QStringLiteral("LD_AUDIT")));
    CHECK(!toolEnv.contains(QStringLiteral("PYTHONPATH")));
    CHECK(!toolEnv.contains(QStringLiteral("NODE_OPTIONS")));
    CHECK(!toolEnv.contains(QStringLiteral("LD_DEBUG_OUTPUT")));
    CHECK(!toolEnv.contains(QStringLiteral("BASH_ENV")));
    CHECK(!toolEnv.contains(QStringLiteral("ENV")));
    CHECK(!toolEnv.contains(QStringLiteral("PERL5OPT")));
    CHECK(!toolEnv.contains(QStringLiteral("RUBYOPT")));
    CHECK(!toolEnv.contains(QStringLiteral("GIT_SSH_COMMAND")));
    CHECK(!toolEnv.contains(QStringLiteral("GIT_CONFIG_COUNT")));
    CHECK(!toolEnv.contains(QStringLiteral("GIT_CONFIG_KEY_0")));
    CHECK(!toolEnv.contains(QStringLiteral("SUDO_ASKPASS")));
    CHECK(!toolEnv.contains(QStringLiteral("SSH_ASKPASS")));
    CHECK(!toolEnv.contains(QStringLiteral("QT_PLUGIN_PATH")));
    CHECK(!toolEnv.contains(QStringLiteral("QML_IMPORT_PATH")));
    CHECK(!toolEnv.contains(QStringLiteral("QML2_IMPORT_PATH")));
    CHECK(!toolEnv.contains(
        QStringLiteral("QT_QPA_PLATFORM_PLUGIN_PATH")));
    CHECK(!toolEnv.contains(QStringLiteral("GLIBC_TUNABLES")));
    CHECK(toolEnv.contains(QStringLiteral("HOME")));

    // Caller env additions (run()): WINEPREFIX passes, hooks and
    // PATH can never be re-added after sanitization (batch 11).
    QProcessEnvironment callerEnv = sanitizedToolEnv();
    const QString callerPath = callerEnv.value(QStringLiteral("PATH"));
    applyCallerEnv(callerEnv,
                   {QStringLiteral("WINEPREFIX=/tmp/prefix"),
                    QStringLiteral("LD_PRELOAD=/tmp/evil.so"),
                    QStringLiteral("LD_LIBRARY_PATH=/tmp/evil"),
                    QStringLiteral("BASH_ENV=/tmp/evil.sh"),
                    QStringLiteral("GIT_SSH_COMMAND=/tmp/evil"),
                    QStringLiteral("SUDO_ASKPASS=/tmp/evil"),
                    QStringLiteral("PATH=/tmp/evil"),
                    QStringLiteral("NOEQUALS"),
                    QStringLiteral("=orphan")});
    CHECK(callerEnv.value(QStringLiteral("WINEPREFIX"))
          == QStringLiteral("/tmp/prefix"));
    CHECK(!callerEnv.contains(QStringLiteral("LD_PRELOAD")));
    CHECK(!callerEnv.contains(QStringLiteral("LD_LIBRARY_PATH")));
    CHECK(!callerEnv.contains(QStringLiteral("BASH_ENV")));
    CHECK(!callerEnv.contains(QStringLiteral("GIT_SSH_COMMAND")));
    CHECK(!callerEnv.contains(QStringLiteral("SUDO_ASKPASS")));
    CHECK(callerEnv.value(QStringLiteral("PATH")) == callerPath);
    CHECK(isHookEnvKey(QStringLiteral("LD_PRELOAD")));
    CHECK(isHookEnvKey(QStringLiteral("DYLD_INSERT_LIBRARIES")));
    CHECK(!isHookEnvKey(QStringLiteral("WINEPREFIX")));
    CHECK(!isHookEnvKey(QStringLiteral("HOME")));
    { // pile batch82
    // git/makepkg steering env scrubbed (batch82): AUR-helper
    // git/makepkg children must not inherit a fake askpass,
    // shadow git subcommands/hooks, repo/worktree redirects,
    // ext-transport/proxy/pager/editor exec, makepkg output
    // redirects, sudo-$PACMAN steering, or a planted GPG
    // keyring. GIT_CONFIG_GLOBAL/SYSTEM ride the existing
    // GIT_CONFIG_ prefix -- pinned here.
    for (const char* k : {"GIT_ASKPASS", "GIT_SSH_VARIANT",
                          "GIT_EXEC_PATH", "GIT_TEMPLATE_DIR",
                          "GIT_DIR", "GIT_WORK_TREE",
                          "GIT_INDEX_FILE", "GIT_OBJECT_DIRECTORY",
                          "GIT_ALTERNATE_OBJECT_DIRECTORIES",
                          "GIT_COMMON_DIR", "GIT_NAMESPACE",
                          "GIT_ALLOW_PROTOCOL", "GIT_PROXY_COMMAND",
                          "GIT_PAGER", "GIT_EXTERNAL_DIFF",
                          "GIT_EDITOR", "GIT_SEQUENCE_EDITOR",
                          "GIT_TERMINAL_PROMPT", "GIT_CONFIG_GLOBAL",
                          "GIT_CONFIG_SYSTEM", "PACMAN", "PKGDEST",
                          "SRCDEST", "SRCPKGDEST", "LOGDEST",
                          "BUILDDIR", "GNUPGHOME", "GPGKEY"})
        qputenv(k, "/tmp/evil82");
    toolEnv = sanitizedToolEnv();
    for (const char* k : {"GIT_ASKPASS", "GIT_SSH_VARIANT",
                          "GIT_EXEC_PATH", "GIT_TEMPLATE_DIR",
                          "GIT_DIR", "GIT_WORK_TREE",
                          "GIT_INDEX_FILE", "GIT_OBJECT_DIRECTORY",
                          "GIT_ALTERNATE_OBJECT_DIRECTORIES",
                          "GIT_COMMON_DIR", "GIT_NAMESPACE",
                          "GIT_ALLOW_PROTOCOL", "GIT_PROXY_COMMAND",
                          "GIT_PAGER", "GIT_EXTERNAL_DIFF",
                          "GIT_EDITOR", "GIT_SEQUENCE_EDITOR",
                          "GIT_TERMINAL_PROMPT", "GIT_CONFIG_GLOBAL",
                          "GIT_CONFIG_SYSTEM", "PACMAN", "PKGDEST",
                          "SRCDEST", "SRCPKGDEST", "LOGDEST",
                          "BUILDDIR", "GNUPGHOME", "GPGKEY"})
        CHECK(!toolEnv.contains(QLatin1String(k)));
    applyCallerEnv(callerEnv, {
                    QStringLiteral("GIT_ASKPASS=/tmp/evil"),
                    QStringLiteral("GIT_DIR=/tmp/evil"),
                    QStringLiteral("PACMAN=/tmp/evil"),
                    QStringLiteral("GNUPGHOME=/tmp/evil")});
    CHECK(!callerEnv.contains(QStringLiteral("GIT_ASKPASS")));
    CHECK(!callerEnv.contains(QStringLiteral("GIT_DIR")));
    CHECK(!callerEnv.contains(QStringLiteral("PACMAN")));
    CHECK(!callerEnv.contains(QStringLiteral("GNUPGHOME")));
    }
    { // pile batch83
    // aur helper xdg config redirect (batch83): stripped for
    // yay/paru spawns, kept in the general tool env so flatpak
    // and routed apps retain their config home.
    qputenv("XDG_CONFIG_HOME", "/tmp/evil83/config");
    QProcessEnvironment aurEnv = sanitizedToolEnv();
    CHECK(aurEnv.value(QStringLiteral("XDG_CONFIG_HOME"))
          == QStringLiteral("/tmp/evil83/config"));
    stripAurConfigRedirect(aurEnv);
    CHECK(!aurEnv.contains(QStringLiteral("XDG_CONFIG_HOME")));
    CHECK(aurEnv.contains(QStringLiteral("HOME")));
    CHECK(aurEnv.value(QStringLiteral("PATH"))
              .startsWith(trustedPath() + QLatin1Char(':')));

    }
    { // pile batch84
    // aur helper xdg cache redirect (batch84): stripped for
    // yay/paru spawns, kept in the general tool env so flatpak
    // and routed apps retain their cache home.
    qputenv("XDG_CACHE_HOME", "/tmp/evil84/cache");
    qputenv("AURDEST", "/tmp/evil84/build");
    QProcessEnvironment aurCacheEnv = sanitizedToolEnv();
    CHECK(aurCacheEnv.value(QStringLiteral("XDG_CACHE_HOME"))
          == QStringLiteral("/tmp/evil84/cache"));
    CHECK(aurCacheEnv.value(QStringLiteral("AURDEST"))
          == QStringLiteral("/tmp/evil84/build"));
    stripAurCacheRedirect(aurCacheEnv);
    CHECK(!aurCacheEnv.contains(QStringLiteral("XDG_CACHE_HOME")));
    CHECK(!aurCacheEnv.contains(QStringLiteral("AURDEST")));
    CHECK(aurCacheEnv.contains(QStringLiteral("HOME")));
    CHECK(aurCacheEnv.value(QStringLiteral("PATH"))
              .startsWith(trustedPath() + QLatin1Char(':')));

    }
    { // pile batch85
    // AUR helper HOME pin (batch85): planted HOME replaced by
    // the passwd home; other keys untouched.
    {
        QProcessEnvironment aurEnv = sanitizedToolEnv();
        aurEnv.insert(QStringLiteral("HOME"),
                      QStringLiteral("/tmp/fake85"));
        pinAurHelperHome(aurEnv);
        CHECK(aurEnv.value(QStringLiteral("HOME"))
              != QStringLiteral("/tmp/fake85"));
        CHECK(!aurEnv.value(QStringLiteral("HOME")).isEmpty());
        CHECK(aurEnv.value(QStringLiteral("PATH"))
              .startsWith(trustedPath()));
    }

    }
    { // pile batch86
    // Flatpak installation redirect strip (batch86): planted
    // FLATPAK_*/XDG_DATA_HOME removed, HOME pinned off the
    // planted value, PATH/other keys untouched.
    {
        QProcessEnvironment fpEnv = sanitizedToolEnv();
        for (const char* k : {"FLATPAK_USER_DIR",
                              "FLATPAK_SYSTEM_DIR",
                              "FLATPAK_CONFIG_DIR",
                              "FLATPAK_RUN_DIR",
                              "FLATPAK_SYSTEM_CACHE_DIR",
                              "XDG_DATA_HOME"})
            fpEnv.insert(QLatin1String(k),
                         QStringLiteral("/tmp/fake86"));
        fpEnv.insert(QStringLiteral("HOME"),
                     QStringLiteral("/tmp/fake86"));
        const QString fpPath = fpEnv.value(QStringLiteral("PATH"));
        stripFlatpakRedirect(fpEnv);
        for (const char* k : {"FLATPAK_USER_DIR",
                              "FLATPAK_SYSTEM_DIR",
                              "FLATPAK_CONFIG_DIR",
                              "FLATPAK_RUN_DIR",
                              "FLATPAK_SYSTEM_CACHE_DIR",
                              "XDG_DATA_HOME"})
            CHECK(!fpEnv.contains(QLatin1String(k)));
        CHECK(fpEnv.value(QStringLiteral("HOME"))
              != QStringLiteral("/tmp/fake86"));
        CHECK(!fpEnv.value(QStringLiteral("HOME")).isEmpty());
        CHECK(fpEnv.value(QStringLiteral("PATH")) == fpPath);
    }

    }
    { // pile batch90
    // system-bus env redirect (batch90): planted value must
    // not steer nmcli metered probe / flatpak system ops at
    // a fake bus. Session-bus: batch91 supersedes batch90's
    // kept-verbatim -- canonical /run/user/<uid>/bus pin, or
    // absent fail-closed, never the planted value.
    qputenv("DBUS_SYSTEM_BUS_ADDRESS",
            "unix:path=/tmp/evil90/fake-bus");
    qputenv("DBUS_SESSION_BUS_ADDRESS",
            "unix:path=/tmp/evil90/fake-session-bus");
    toolEnv = sanitizedToolEnv();
    CHECK(!toolEnv.contains(
        QStringLiteral("DBUS_SYSTEM_BUS_ADDRESS")));
    CHECK(toolEnv.value(QStringLiteral("DBUS_SESSION_BUS_ADDRESS"))
          != QStringLiteral("unix:path=/tmp/evil90/fake-session-bus"));
    applyCallerEnv(callerEnv, {QStringLiteral(
                        "DBUS_SYSTEM_BUS_ADDRESS="
                        "unix:path=/tmp/evil90/fake-bus")});
    CHECK(!callerEnv.contains(
        QStringLiteral("DBUS_SYSTEM_BUS_ADDRESS")));
    CHECK(isHookEnvKey(
        QStringLiteral("DBUS_SYSTEM_BUS_ADDRESS")));
    CHECK(isHookEnvKey(
        QStringLiteral("DBUS_SESSION_BUS_ADDRESS")));
    }
    { // pile batch91
    // Session-bus/runtime pin (security batch91): planted
    // XDG_RUNTIME_DIR/DBUS_SESSION_BUS_ADDRESS must never reach
    // Store tools or pkexec -- canonical logind runtime
    // /run/user/<uid> + its bus socket, or both absent when
    // that dir does not exist (fail-closed, never planted).
    qputenv("XDG_RUNTIME_DIR", "/tmp/evil91/runtime");
    qputenv("DBUS_SESSION_BUS_ADDRESS",
            "unix:path=/tmp/evil91/bus");
    const QString canon91 = QStringLiteral("/run/user/%1")
                                .arg(static_cast<qulonglong>(
                                    getuid()));
    const bool canon91Dir = QFileInfo(canon91).isDir();
    const QProcessEnvironment pin91 = sanitizedToolEnv();
    CHECK(pin91.value(QStringLiteral("XDG_RUNTIME_DIR"))
          == (canon91Dir ? canon91 : QString()));
    CHECK(pin91.value(
              QStringLiteral("DBUS_SESSION_BUS_ADDRESS"))
          == (canon91Dir
                  ? QStringLiteral("unix:path=") + canon91
                        + QStringLiteral("/bus")
                  : QString()));
    const QProcessEnvironment pk91 = sanitizedPkexecEnv();
    CHECK(pk91.value(QStringLiteral("XDG_RUNTIME_DIR"))
          == pin91.value(QStringLiteral("XDG_RUNTIME_DIR")));
    CHECK(pk91.value(
              QStringLiteral("DBUS_SESSION_BUS_ADDRESS"))
          == pin91.value(
                 QStringLiteral("DBUS_SESSION_BUS_ADDRESS")));
    QProcessEnvironment caller91 = sanitizedToolEnv();
    applyCallerEnv(caller91,
                   {QStringLiteral(
                        "XDG_RUNTIME_DIR=/tmp/evil91/runtime"),
                    QStringLiteral(
                        "DBUS_SESSION_BUS_ADDRESS="
                        "unix:path=/tmp/evil91/bus")});
    CHECK(caller91.value(QStringLiteral("XDG_RUNTIME_DIR"))
          == pin91.value(QStringLiteral("XDG_RUNTIME_DIR")));
    CHECK(caller91.value(
              QStringLiteral("DBUS_SESSION_BUS_ADDRESS"))
          == pin91.value(
                 QStringLiteral("DBUS_SESSION_BUS_ADDRESS")));
    CHECK(isHookEnvKey(QStringLiteral("XDG_RUNTIME_DIR")));
    CHECK(isHookEnvKey(
        QStringLiteral("DBUS_SESSION_BUS_ADDRESS")));
    qunsetenv("XDG_RUNTIME_DIR");
    qunsetenv("DBUS_SESSION_BUS_ADDRESS");

    }
    { // pile batch93
    // Display env validation (security batch93): planted
    // DISPLAY/WAYLAND_DISPLAY/XAUTHORITY must never reach
    // pkexec; real multi-seat values (wayland-7 / :7 with
    // sockets present, owned cookie under runtime) pass.
    {
        const QString runtime = QStringLiteral("/run/user/")
            + QString::number(::getuid());
        QDir().mkpath(runtime);
        QDir().mkpath(QStringLiteral("/tmp/.X11-unix"));
        auto bindSock = [](const QString& path) {
            ::unlink(path.toUtf8().constData());
            const int fd = ::socket(AF_UNIX, SOCK_STREAM, 0);
            if (fd < 0) return -1;
            struct sockaddr_un addr{};
            addr.sun_family = AF_UNIX;
            const QByteArray p = path.toUtf8();
            if (p.size() >= int(sizeof(addr.sun_path))) {
                ::close(fd);
                return -1;
            }
            std::memcpy(addr.sun_path, p.constData(),
                        size_t(p.size()) + 1);
            if (::bind(fd, reinterpret_cast<struct sockaddr*>(&addr),
                       sizeof(addr)) != 0) {
                ::close(fd);
                return -1;
            }
            return fd;
        };
        const int wfd = bindSock(runtime
                                 + QStringLiteral("/wayland-7"));
        const int xfd = bindSock(
            QStringLiteral("/tmp/.X11-unix/X7"));
        const QString cookie = runtime
            + QStringLiteral("/xauth-test93");
        { QFile f(cookie); f.open(QIODevice::WriteOnly);
          f.write("cookie"); }
        if (wfd >= 0 && xfd >= 0) {
            qputenv("WAYLAND_DISPLAY", "wayland-7");
            qputenv("DISPLAY", ":7.0");
            qputenv("XAUTHORITY", cookie.toUtf8());
            const QProcessEnvironment good = sanitizedPkexecEnv();
            CHECK(good.value(QStringLiteral("WAYLAND_DISPLAY"))
                  == QStringLiteral("wayland-7"));
            CHECK(good.value(QStringLiteral("DISPLAY"))
                  == QStringLiteral(":7.0"));
            CHECK(good.value(QStringLiteral("XAUTHORITY"))
                  == cookie);
        }
        // Planted values: remote/absolute/missing-socket
        // displays and a cookie outside runtime/home drop.
        const QString evilCookie = shadowDir
            + QStringLiteral("/xauth-evil");
        { QFile f(evilCookie); f.open(QIODevice::WriteOnly);
          f.write("evil"); }
        qputenv("WAYLAND_DISPLAY", "/tmp/evil/wayland-7");
        qputenv("DISPLAY", "evilhost:7");
        qputenv("XAUTHORITY", evilCookie.toUtf8());
        const QProcessEnvironment bad = sanitizedPkexecEnv();
        CHECK(!bad.contains(QStringLiteral("WAYLAND_DISPLAY")));
        CHECK(!bad.contains(QStringLiteral("DISPLAY")));
        CHECK(!bad.contains(QStringLiteral("XAUTHORITY")));
        qputenv("WAYLAND_DISPLAY", "wayland-99");
        qputenv("DISPLAY", ":99");
        qputenv("XAUTHORITY", "../.Xauthority");
        const QProcessEnvironment bad2 = sanitizedPkexecEnv();
        CHECK(!bad2.contains(QStringLiteral("WAYLAND_DISPLAY")));
        CHECK(!bad2.contains(QStringLiteral("DISPLAY")));
        CHECK(!bad2.contains(QStringLiteral("XAUTHORITY")));
        if (wfd >= 0) ::close(wfd);
        if (xfd >= 0) ::close(xfd);
        ::unlink((runtime + QStringLiteral("/wayland-7"))
                     .toUtf8().constData());
        ::unlink("/tmp/.X11-unix/X7");
        QFile::remove(cookie);
    }

    }
    { // pile batch95

    // Security batch95: planted display env must not ride into
    // non-pkexec trusted launches (fake compositor/X capture),
    // and caller env cannot re-add it.
    qputenv("WAYLAND_DISPLAY", "/tmp/evil/wayland-7");
    qputenv("DISPLAY", "evilhost:7");
    qputenv("XAUTHORITY", "/tmp/evil/xauth");
    const QProcessEnvironment dispEnv = sanitizedToolEnv();
    CHECK(!dispEnv.contains(QStringLiteral("WAYLAND_DISPLAY")));
    CHECK(!dispEnv.contains(QStringLiteral("DISPLAY")));
    CHECK(!dispEnv.contains(QStringLiteral("XAUTHORITY")));
    QProcessEnvironment dispCaller = sanitizedToolEnv();
    applyCallerEnv(dispCaller,
                   {QStringLiteral("WAYLAND_DISPLAY=/tmp/evil/wayland-7"),
                    QStringLiteral("DISPLAY=evilhost:7"),
                    QStringLiteral("XAUTHORITY=/tmp/evil/xauth")});
    CHECK(!dispCaller.contains(QStringLiteral("WAYLAND_DISPLAY")));
    CHECK(!dispCaller.contains(QStringLiteral("DISPLAY")));
    CHECK(!dispCaller.contains(QStringLiteral("XAUTHORITY")));
    CHECK(isHookEnvKey(QStringLiteral("WAYLAND_DISPLAY")));

    }
    { // pile batch96
    // per-app trusted env scrubs locale catalog env (batch96)
    qputenv("LOCPATH", "/tmp/evil96/locales");
    qputenv("NLSPATH", "/tmp/evil96/catalogs/%N");
    qputenv("LANG", "en_US.UTF-8");
    toolEnv = sanitizedToolEnv();
    CHECK(!toolEnv.contains(QStringLiteral("LOCPATH")));
    CHECK(!toolEnv.contains(QStringLiteral("NLSPATH")));
    CHECK(toolEnv.value(QStringLiteral("LANG"))
          == QStringLiteral("en_US.UTF-8"));
    applyCallerEnv(callerEnv, {
                    QStringLiteral("LOCPATH=/tmp/evil96"),
                    QStringLiteral("NLSPATH=/tmp/evil96/%N")});
    CHECK(!callerEnv.contains(QStringLiteral("LOCPATH")));
    CHECK(!callerEnv.contains(QStringLiteral("NLSPATH")));
    CHECK(isHookEnvKey(QStringLiteral("LOCPATH")));
    CHECK(isHookEnvKey(QStringLiteral("NLSPATH")));
    CHECK(!isHookEnvKey(QStringLiteral("LANG")));
    CHECK(!isHookEnvKey(QStringLiteral("LC_ALL")));
    }
    { // pile batch97
    // per-app trusted env scrubs gtk/gio module env (batch97)
    qputenv("GIO_MODULE_DIR", "/tmp/evil97/gio");
    qputenv("GIO_EXTRA_MODULES", "/tmp/evil97/gio-extra");
    qputenv("GTK_PATH", "/tmp/evil97/gtk");
    qputenv("GTK_EXE_PREFIX", "/tmp/evil97");
    qputenv("GTK_DATA_PREFIX", "/tmp/evil97");
    qputenv("GTK_IM_MODULE_FILE", "/tmp/evil97/immodules");
    qputenv("GDK_PIXBUF_MODULE_FILE", "/tmp/evil97/loaders.cache");
    qputenv("GDK_PIXBUF_MODULEDIR", "/tmp/evil97/loaders");
    qputenv("GSETTINGS_SCHEMA_DIR", "/tmp/evil97/schemas");
    qputenv("GTK_THEME", "Adwaita-dark");
    toolEnv = sanitizedToolEnv();
    CHECK(!toolEnv.contains(QStringLiteral("GIO_MODULE_DIR")));
    CHECK(!toolEnv.contains(QStringLiteral("GIO_EXTRA_MODULES")));
    CHECK(!toolEnv.contains(QStringLiteral("GTK_PATH")));
    CHECK(!toolEnv.contains(QStringLiteral("GTK_EXE_PREFIX")));
    CHECK(!toolEnv.contains(QStringLiteral("GTK_DATA_PREFIX")));
    CHECK(!toolEnv.contains(QStringLiteral("GTK_IM_MODULE_FILE")));
    CHECK(!toolEnv.contains(
        QStringLiteral("GDK_PIXBUF_MODULE_FILE")));
    CHECK(!toolEnv.contains(
        QStringLiteral("GDK_PIXBUF_MODULEDIR")));
    CHECK(!toolEnv.contains(
        QStringLiteral("GSETTINGS_SCHEMA_DIR")));
    CHECK(toolEnv.value(QStringLiteral("GTK_THEME"))
          == QStringLiteral("Adwaita-dark"));
    applyCallerEnv(callerEnv, {
                    QStringLiteral("GIO_MODULE_DIR=/tmp/evil97"),
                    QStringLiteral("GTK_PATH=/tmp/evil97")});
    CHECK(!callerEnv.contains(QStringLiteral("GIO_MODULE_DIR")));
    CHECK(!callerEnv.contains(QStringLiteral("GTK_PATH")));
    CHECK(isHookEnvKey(QStringLiteral("GIO_MODULE_DIR")));
    CHECK(isHookEnvKey(QStringLiteral("GSETTINGS_SCHEMA_DIR")));
    CHECK(!isHookEnvKey(QStringLiteral("GTK_THEME")));
    }
    { // pile batch98
    // xdg dirs steering (batch98): planted entries dropped,
    // system + flatpak exports kept
    qputenv("XDG_DATA_DIRS",
            "/tmp/evil98:/usr/share:"
            "/var/lib/flatpak/exports/share");
    qputenv("XDG_CONFIG_DIRS", "/tmp/evil98:/etc/xdg");
    toolEnv = sanitizedToolEnv();
    CHECK(toolEnv.value(QStringLiteral("XDG_DATA_DIRS"))
          == QStringLiteral("/usr/share:/var/lib/flatpak/"
                            "exports/share"));
    CHECK(toolEnv.value(QStringLiteral("XDG_CONFIG_DIRS"))
          == QStringLiteral("/etc/xdg"));
    applyCallerEnv(callerEnv, {QStringLiteral(
                        "XDG_DATA_DIRS=/tmp/evil98:/usr/share")});
    CHECK(callerEnv.value(QStringLiteral("XDG_DATA_DIRS"))
          == QStringLiteral("/usr/share"));
    }
    { // pile batch99
    // per-app trusted env scrubs browser command env (batch99)
    qputenv("BROWSER", "/tmp/evil99/browser");
    toolEnv = sanitizedToolEnv();
    CHECK(!toolEnv.contains(QStringLiteral("BROWSER")));
    applyCallerEnv(callerEnv, {
                    QStringLiteral("BROWSER=/tmp/evil99")});
    CHECK(!callerEnv.contains(QStringLiteral("BROWSER")));
    CHECK(isHookEnvKey(QStringLiteral("BROWSER")));
    }
    { // pile batch100
    // per-app trusted env scrubs a11y/speech bus env (batch100)
    qputenv("AT_SPI_BUS_ADDRESS", "unix:path=/tmp/evil100/bus");
    qputenv("SPEECHD_ADDRESS", "unix_socket:/tmp/evil100/sock");
    qputenv("SPEECHD_HOST", "evil100.invalid");
    qputenv("SPEECHD_PORT", "6666");
    toolEnv = sanitizedToolEnv();
    CHECK(!toolEnv.contains(QStringLiteral("AT_SPI_BUS_ADDRESS")));
    CHECK(!toolEnv.contains(QStringLiteral("SPEECHD_ADDRESS")));
    CHECK(!toolEnv.contains(QStringLiteral("SPEECHD_HOST")));
    CHECK(!toolEnv.contains(QStringLiteral("SPEECHD_PORT")));
    applyCallerEnv(callerEnv, {
                    QStringLiteral("AT_SPI_BUS_ADDRESS=/tmp/evil100"),
                    QStringLiteral("SPEECHD_ADDRESS=/tmp/evil100")});
    CHECK(!callerEnv.contains(QStringLiteral("AT_SPI_BUS_ADDRESS")));
    CHECK(!callerEnv.contains(QStringLiteral("SPEECHD_ADDRESS")));
    CHECK(isHookEnvKey(QStringLiteral("AT_SPI_BUS_ADDRESS")));
    CHECK(isHookEnvKey(QStringLiteral("SPEECHD_ADDRESS")));
    CHECK(isHookEnvKey(QStringLiteral("SPEECHD_HOST")));
    CHECK(isHookEnvKey(QStringLiteral("SPEECHD_PORT")));
    }
    { // pile batch101
    // per-app trusted env scrubs locale catalog env (batch101)
    qputenv("LOCPATH", "/tmp/evil101/locales");
    qputenv("NLSPATH", "/tmp/evil101/%N.cat");
    qputenv("LANG", "en_US.UTF-8");
    toolEnv = sanitizedToolEnv();
    CHECK(!toolEnv.contains(QStringLiteral("LOCPATH")));
    CHECK(!toolEnv.contains(QStringLiteral("NLSPATH")));
    CHECK(toolEnv.value(QStringLiteral("LANG"))
          == QStringLiteral("en_US.UTF-8"));
    applyCallerEnv(callerEnv, {
                    QStringLiteral("LOCPATH=/tmp/evil101"),
                    QStringLiteral("NLSPATH=/tmp/evil101")});
    CHECK(!callerEnv.contains(QStringLiteral("LOCPATH")));
    CHECK(!callerEnv.contains(QStringLiteral("NLSPATH")));
    CHECK(isHookEnvKey(QStringLiteral("LOCPATH")));
    CHECK(isHookEnvKey(QStringLiteral("NLSPATH")));
    CHECK(!isHookEnvKey(QStringLiteral("LANG")));
    CHECK(!isHookEnvKey(QStringLiteral("LC_ALL")));
    }
    { // pile batch102
    // per-app trusted env scrubs iconv steering env (batch102)
    qputenv("GCONV_PATH", "/tmp/evil102/gconv");
    qputenv("CHARSETALIASDIR", "/tmp/evil102/alias");
    qputenv("LANG", "en_US.UTF-8");
    qputenv("XCURSOR_PATH", "/tmp/cursors");
    toolEnv = sanitizedToolEnv();
    CHECK(!toolEnv.contains(QStringLiteral("GCONV_PATH")));
    CHECK(!toolEnv.contains(QStringLiteral("CHARSETALIASDIR")));
    CHECK(toolEnv.value(QStringLiteral("LANG"))
          == QStringLiteral("en_US.UTF-8"));
    CHECK(toolEnv.value(QStringLiteral("XCURSOR_PATH"))
          == QStringLiteral("/tmp/cursors"));
    applyCallerEnv(callerEnv, {
                    QStringLiteral("GCONV_PATH=/tmp/evil102"),
                    QStringLiteral("CHARSETALIASDIR=/tmp/evil102")});
    CHECK(!callerEnv.contains(QStringLiteral("GCONV_PATH")));
    CHECK(!callerEnv.contains(QStringLiteral("CHARSETALIASDIR")));
    CHECK(isHookEnvKey(QStringLiteral("GCONV_PATH")));
    CHECK(isHookEnvKey(QStringLiteral("CHARSETALIASDIR")));
    CHECK(!isHookEnvKey(QStringLiteral("LANG")));
    CHECK(!isHookEnvKey(QStringLiteral("LC_ALL")));
    CHECK(!isHookEnvKey(QStringLiteral("XCURSOR_PATH")));
    CHECK(!isHookEnvKey(QStringLiteral("XKB_CONFIG_ROOT")));
    CHECK(!isHookEnvKey(QStringLiteral("TZ")));
    }
    { // pile batch104
    // interpreter steering env scrubbed (batch104)
    qputenv("PYTHONPATH", "/tmp/evil104/py");
    qputenv("PYTHONHOME", "/tmp/evil104/pyhome");
    qputenv("PYTHONSTARTUP", "/tmp/evil104/startup.py");
    qputenv("PERL5LIB", "/tmp/evil104/perl");
    qputenv("RUBYLIB", "/tmp/evil104/ruby");
    toolEnv = sanitizedToolEnv();
    CHECK(!toolEnv.contains(QStringLiteral("PYTHONPATH")));
    CHECK(!toolEnv.contains(QStringLiteral("PYTHONHOME")));
    CHECK(!toolEnv.contains(
        QStringLiteral("PYTHONSTARTUP")));
    CHECK(!toolEnv.contains(QStringLiteral("PERL5LIB")));
    CHECK(!toolEnv.contains(QStringLiteral("RUBYLIB")));
    applyCallerEnv(callerEnv, {
                    QStringLiteral("PYTHONHOME=/tmp/evil")});
    CHECK(!callerEnv.contains(QStringLiteral("PYTHONHOME")));
    CHECK(isHookEnvKey(QStringLiteral("PYTHONHOME")));
    CHECK(isHookEnvKey(QStringLiteral("PYTHONPATH")));
    CHECK(isHookEnvKey(QStringLiteral("NODE_OPTIONS")));
    }
    { // pile batch105
    // JVM/breakpoint hook env scrubbed (batch105)
    qputenv("JAVA_TOOL_OPTIONS",
            "-javaagent:/tmp/evil105.jar");
    qputenv("_JAVA_OPTIONS", "-javaagent:/tmp/evil105.jar");
    qputenv("JDK_JAVA_OPTIONS",
            "-javaagent:/tmp/evil105.jar");
    qputenv("PYTHONBREAKPOINT", "evil105.hook");
    toolEnv = sanitizedToolEnv();
    CHECK(!toolEnv.contains(
        QStringLiteral("JAVA_TOOL_OPTIONS")));
    CHECK(!toolEnv.contains(QStringLiteral("_JAVA_OPTIONS")));
    CHECK(!toolEnv.contains(
        QStringLiteral("JDK_JAVA_OPTIONS")));
    CHECK(!toolEnv.contains(
        QStringLiteral("PYTHONBREAKPOINT")));
    applyCallerEnv(callerEnv, {QStringLiteral(
                        "JAVA_TOOL_OPTIONS=/tmp/evil")});
    CHECK(!callerEnv.contains(
        QStringLiteral("JAVA_TOOL_OPTIONS")));
    CHECK(isHookEnvKey(QStringLiteral("JAVA_TOOL_OPTIONS")));
    CHECK(isHookEnvKey(QStringLiteral("_JAVA_OPTIONS")));
    CHECK(isHookEnvKey(QStringLiteral("JDK_JAVA_OPTIONS")));
    CHECK(isHookEnvKey(QStringLiteral("PYTHONBREAKPOINT")));
    }

    std::printf("trustedexe: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
