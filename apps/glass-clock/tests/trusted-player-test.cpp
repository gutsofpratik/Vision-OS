// Harness: Clock/alarmd sound players + daemon helpers are never
// PATH-resolved (security batch53). A ~/.local/bin paplay shadow
// first on PATH must not run arbitrary code in the session, fake
// ringing while the alarm stays silent, or inherit LD_PRELOAD &
// friends; a temp-dir fake runs ONLY under explicit
// GLASS_CLOCK_TEST_HARNESS=1, canonical path checked so a /tmp
// symlink to a home shadow is refused. Absent from trusted dirs
// = honest empty program, never an invented player.
#include "alarmstore.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QProcess>
#include <cstdio>
#include <unistd.h>

static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}
static bool writeExe(const QString& path, const QByteArray& body) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    f.write(body);
    f.close();
    return f.setPermissions(QFileDevice::ReadOwner
                            | QFileDevice::WriteOwner
                            | QFileDevice::ExeOwner);
}
static bool isTrustedDir(const QString& program) {
    for (const char* d : {"/usr/local/sbin/", "/usr/local/bin/",
                          "/usr/sbin/", "/usr/bin/", "/sbin/", "/bin/"})
        if (program.startsWith(QLatin1String(d))) return true;
    return false;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString base = QStringLiteral("/tmp/glass-clock-trusted-%1")
                             .arg(QCoreApplication::applicationPid());
    const QString fakeBin = base + QStringLiteral("/fakebin");
    const QString linkBin = base + QStringLiteral("/linkbin");
    QDir().mkpath(fakeBin);
    QDir().mkpath(linkBin);
    // Home shadow: the ~/.local/bin class, outside every temp dir.
    const QString shadow = QDir::homePath()
        + QStringLiteral("/.glass-clock-shadow-%1")
              .arg(QCoreApplication::applicationPid());
    QDir().mkpath(shadow);
    const QByteArray fake = "#!/bin/sh\nexit 0\n";
    expect(writeExe(fakeBin + QStringLiteral("/paplay"), fake),
           "write temp fake paplay");
    expect(writeExe(shadow + QStringLiteral("/paplay"), fake),
           "write home shadow paplay");
    expect(QFile::link(shadow + QStringLiteral("/paplay"),
                       linkBin + QStringLiteral("/paplay")),
           "link temp paplay to home shadow");

    const QByteArray origPath = qgetenv("PATH");
    const QString file = QStringLiteral("/x/glass-dawn.wav");

    // 1. Shadow first on PATH, no opt-in: never the shadow.
    qunsetenv("GLASS_CLOCK_TEST_HARNESS");
    qputenv("PATH", (shadow + QStringLiteral(":")
                     + QString::fromLocal8Bit(origPath)).toLocal8Bit());
    auto cmd = GlassAlarm::soundPlayerCommand(file, 80);
    expect(!cmd.program.startsWith(shadow),
           "home paplay shadow never resolved (no opt-in)");
    expect(cmd.program.isEmpty() || isTrustedDir(cmd.program),
           "resolved player is trusted-dir or honestly absent");

    // 2. Opt-in does not bless a non-temp shadow.
    qputenv("GLASS_CLOCK_TEST_HARNESS", "1");
    cmd = GlassAlarm::soundPlayerCommand(file, 80);
    expect(!cmd.program.startsWith(shadow),
           "home paplay shadow refused even with harness opt-in");

    // 3. /tmp symlink to the home shadow: canonical path refused.
    qputenv("PATH", linkBin.toLocal8Bit());
    cmd = GlassAlarm::soundPlayerCommand(file, 80);
    expect(cmd.program != linkBin + QStringLiteral("/paplay")
               && !cmd.program.startsWith(shadow),
           "/tmp symlink to home shadow refused (canonical)");

    // 4. Temp fake only under opt-in, with volume applied.
    qputenv("PATH", fakeBin.toLocal8Bit());
    cmd = GlassAlarm::soundPlayerCommand(file, 50);
    expect(cmd.program == QFileInfo(fakeBin
                                     + QStringLiteral("/paplay"))
                              .canonicalFilePath(),
           "temp fake paplay runs only under harness opt-in");
    expect(cmd.name == QStringLiteral("paplay")
               && cmd.args.first() == QStringLiteral("--volume=32768")
               && cmd.args.last() == file,
           "temp fake keeps paplay volume + file args");

    // 5. Opt-in removed: re-resolves, temp fake no longer runs.
    qunsetenv("GLASS_CLOCK_TEST_HARNESS");
    cmd = GlassAlarm::soundPlayerCommand(file, 80);
    expect(!cmd.program.startsWith(base),
           "opt-in removed re-resolves away from temp fake");
    expect(cmd.program.isEmpty() || isTrustedDir(cmd.program),
           "after opt-in removal: trusted or honestly absent");

    // 6. Empty PATH: trusted player or honest absence, no invention.
    qputenv("PATH", "/nonexistent-glass-clock-test");
    cmd = GlassAlarm::soundPlayerCommand(file, 80);
    expect(cmd.program.isEmpty() || isTrustedDir(cmd.program),
           "empty PATH: trusted player or honest absence");

    // 7. Child env scrubbed: fixed trusted PATH, loader/shell hooks
    // stripped, session env (audio/bus) kept.
    qputenv("LD_PRELOAD", "/tmp/evil.so");
    qputenv("BASH_ENV", "/tmp/evil.sh");
    qputenv("QT_PLUGIN_PATH", "/tmp/evil-plugins");
    qputenv("QML2_IMPORT_PATH", "/tmp/evil-qml");
    qputenv("GLIBC_TUNABLES", "glibc.malloc.check=3");
    qputenv("OPENSSL_CONF", "/tmp/evil.cnf");
    qputenv("GIO_EXTRA_MODULES", "/tmp/evil-gio");
    qputenv("SPA_PLUGIN_DIR", "/tmp/evil-spa");
    qputenv("VK_LAYER_PATH", "/tmp/evil-vk");
    // batch111: planted session runtime/bus + system bus must
    // never reach the child; canonical logind pin or absent.
    qputenv("XDG_RUNTIME_DIR", "/tmp/evil111/runtime");
    qputenv("DBUS_SESSION_BUS_ADDRESS", "unix:path=/tmp/evil111/bus");
    qputenv("DBUS_SYSTEM_BUS_ADDRESS", "unix:path=/tmp/evil111/sys");
    const QProcessEnvironment env = GlassAlarm::scrubbedClockEnvironment();
    expect(env.value(QStringLiteral("PATH"))
               == QStringLiteral("/usr/local/sbin:/usr/local/bin:"
                                 "/usr/sbin:/usr/bin:/sbin:/bin"),
           "child PATH fixed to trusted dirs");
    expect(!env.contains(QStringLiteral("LD_PRELOAD"))
               && !env.contains(QStringLiteral("BASH_ENV")),
           "LD_PRELOAD/BASH_ENV stripped from child env");
    expect(!env.contains(QStringLiteral("QT_PLUGIN_PATH"))
               && !env.contains(QStringLiteral("QML2_IMPORT_PATH"))
               && !env.contains(QStringLiteral("GLIBC_TUNABLES")),
           "clock trusted env scrubs qt plugin env");
    expect(!env.contains(QStringLiteral("OPENSSL_CONF"))
               && !env.contains(QStringLiteral("GIO_EXTRA_MODULES"))
               && !env.contains(QStringLiteral("SPA_PLUGIN_DIR"))
               && !env.contains(QStringLiteral("VK_LAYER_PATH")),
           "clock trusted env scrubs module loader env");
    const QString canonRuntime = QStringLiteral("/run/user/%1")
        .arg(static_cast<qulonglong>(getuid()));
    if (QFileInfo(canonRuntime).isDir()) {
        expect(env.value(QStringLiteral("XDG_RUNTIME_DIR"))
                   == canonRuntime
               && env.value(QStringLiteral(
                      "DBUS_SESSION_BUS_ADDRESS"))
                   == QStringLiteral("unix:path=") + canonRuntime
                          + QStringLiteral("/bus"),
               "batch111 session runtime/bus pinned canonical");
    } else {
        expect(!env.contains(QStringLiteral("XDG_RUNTIME_DIR"))
               && !env.contains(QStringLiteral(
                      "DBUS_SESSION_BUS_ADDRESS")),
               "batch111 no logind session: runtime/bus removed");
    }
    expect(!env.contains(QStringLiteral("DBUS_SYSTEM_BUS_ADDRESS")),
           "batch111 planted system bus scrubbed");
    qunsetenv("LD_PRELOAD");
    qunsetenv("BASH_ENV");
    qunsetenv("QT_PLUGIN_PATH");
    qunsetenv("QML2_IMPORT_PATH");
    qunsetenv("GLIBC_TUNABLES");
    qunsetenv("OPENSSL_CONF");
    qunsetenv("GIO_EXTRA_MODULES");
    qunsetenv("SPA_PLUGIN_DIR");
    qunsetenv("VK_LAYER_PATH");
    qunsetenv("XDG_RUNTIME_DIR");
    qunsetenv("DBUS_SESSION_BUS_ADDRESS");
    qunsetenv("DBUS_SYSTEM_BUS_ADDRESS");

    qputenv("PATH", origPath);
    QDir(base).removeRecursively();
    QDir(shadow).removeRecursively();
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
