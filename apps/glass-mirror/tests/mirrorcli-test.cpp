// Security batch331: Mirror child-process trust. The shipped
// backend honoured GLASS_MIRROR_KDECONNECT_CLI /
// GLASS_MIRROR_CONFIG_DIR with no harness gate (any planted env
// ran an arbitrary executable on open and redirected the
// per-device config writes), and kdeconnect-cli / scrcpy /
// systemctl children inherited loader/Qt/shell hook env
// (runCli stripped only LD_PRELOAD/LD_LIBRARY_PATH; scrcpy and
// systemctl stripped nothing). Fakes are temp scripts; the
// harness gate is GLASS_MIRROR_TEST_HARNESS=1, same pattern as
// the other apps. Harness is NOT VM.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>
#include <functional>

static int fails = 0;
static void check(const char* name, bool cond) {
    std::printf("%s %s\n", cond ? "PASS" : "FAIL", name);
    if (!cond) ++fails;
}
static QString readAll(const QString& p) {
    QFile f(p);
    return f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()) : QString();
}
static bool waitFor(const std::function<bool()>& cond,
                    int ms = 4000) {
    QElapsedTimer t; t.start();
    while (t.elapsed() < ms) {
        QCoreApplication::processEvents();
        if (cond()) return true;
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    return cond();
}
static bool writeExe(const QString& path, const QString& body) {
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return false;
    f.write(body.toUtf8());
    f.close();
    return QFile::setPermissions(path,
        QFileDevice::ReadOwner | QFileDevice::WriteOwner
        | QFileDevice::ExeOwner);
}
static bool hasDevice(const MirrorBackend& b,
                      const QString& name) {
    for (const QVariant& v : b.devices())
        if (v.toMap().value(QStringLiteral("name")).toString()
            == name)
            return true;
    return false;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 2;
    const QString root = tmp.path();
    const QString record = root + QStringLiteral("/cli-record");
    const QString record2 = root + QStringLiteral("/scrcpy-record");
    const QString cfg = root + QStringLiteral("/cfg");
    QDir().mkpath(cfg + QStringLiteral("/planted1"));
    QDir().mkpath(cfg + QStringLiteral("/abc123"));
    QDir().mkpath(root + QStringLiteral("/bin"));
    {
        QFile f(cfg + QStringLiteral("/planted1/config"));
        f.open(QIODevice::WriteOnly);
        f.write("[General]\nname=PlantedPhone\n");
    }
    {
        QFile f(cfg + QStringLiteral("/abc123/config"));
        f.open(QIODevice::WriteOnly);
        f.write("[General]\nname=FakePhone\n[Plugins]\n"
                "kdeconnect_notificationsEnabled=true\n");
    }
    const QString fakeCli = root + QStringLiteral("/fake-cli");
    const QString envDump = QStringLiteral(
        "printf 'QT_PLUGIN_PATH=%s\\n' \"$QT_PLUGIN_PATH\"\n"
        "printf 'QML2_IMPORT_PATH=%s\\n' \"$QML2_IMPORT_PATH\"\n"
        "printf 'BASH_ENV=%s\\n' \"$BASH_ENV\"\n"
        "printf 'LD_PRELOAD=%s\\n' \"$LD_PRELOAD\"\n"
        "printf 'PYTHONPATH=%s\\n' \"$PYTHONPATH\"\n"
        "printf 'OPENSSL_CONF=%s\\n' \"$OPENSSL_CONF\"\n"
        "printf 'GTK_MODULES=%s\\n' \"$GTK_MODULES\"\n"
        "printf 'PATH=%s\\n' \"$PATH\"\n"
        "printf 'KEEP=%s\\n' \"$GLASS_MIRROR_KEEP\"\n");
    if (!writeExe(fakeCli, QStringLiteral("#!/bin/sh\n")
            + QStringLiteral("echo \"ARGS:$*\" >> \"$MIRROR_RECORD\"\n")
            + QStringLiteral("{\n") + envDump
            + QStringLiteral("} >> \"$MIRROR_RECORD\"\n")
            + QStringLiteral(
                "echo '- FakePhone: abc123 (paired and reachable)'\n")))
        return 2;
    if (!writeExe(root + QStringLiteral("/bin/scrcpy"),
            QStringLiteral("#!/bin/sh\n{\n") + envDump
            + QStringLiteral("} >> \"$MIRROR_RECORD2\"\n")))
        return 2;

    qputenv("MIRROR_RECORD", record.toUtf8());
    qputenv("MIRROR_RECORD2", record2.toUtf8());
    qputenv("GLASS_MIRROR_KDECONNECT_CLI", fakeCli.toUtf8());
    qputenv("GLASS_MIRROR_CONFIG_DIR", cfg.toUtf8());
    qputenv("GLASS_MIRROR_KEEP", "kept");
    for (const char* k : {"QT_PLUGIN_PATH", "QML2_IMPORT_PATH",
                          "BASH_ENV", "LD_PRELOAD", "PYTHONPATH",
                          "OPENSSL_CONF", "GTK_MODULES"})
        qputenv(k, "/evil/planted");

    // A: no harness gate set -- planted fixture/config must be
    // inert on open (ctor refresh) and for config writes.
    qunsetenv("GLASS_MIRROR_TEST_HARNESS");
    {
        MirrorBackend b;
        waitFor([&] { return !b.scanning()
                             && !b.error().isEmpty(); });
        QThread::msleep(200);
        QCoreApplication::processEvents();
        check("ungated fixture cli never runs on open",
              !QFile::exists(record));
        check("ungated fixture: honest no-cli state",
              !b.daemonAvailable() && b.devices().isEmpty());
        b.setPlugin(QStringLiteral("abc123"),
                    QStringLiteral("notifications"), false);
        check("ungated config dir never written",
              readAll(cfg + QStringLiteral("/abc123/config"))
                  .contains(QStringLiteral("=true")));
    }

    // B: harness gate on -- temp fixture + config work, child
    // env scrubbed, session vars kept, PATH fixed trusted.
    qputenv("GLASS_MIRROR_TEST_HARNESS", "1");
    QFile::remove(record);
    {
        MirrorBackend b;
        const bool ran = waitFor([&] {
            return !b.scanning()
                && hasDevice(b, QStringLiteral("FakePhone"))
                && readAll(record).contains(
                       QStringLiteral("--list-available")); });
        QThread::msleep(300);
        QCoreApplication::processEvents();
        check("harness fixture cli runs", ran);
        for (const QVariant& v : b.devices())
            std::printf("device: %s\n", qPrintable(
                v.toMap().value(QStringLiteral("name"))
                    .toString()));
        check("harness devices from cli + config",
              hasDevice(b, QStringLiteral("FakePhone"))
              && hasDevice(b, QStringLiteral("Paired phone")));
        const QString rec = readAll(record);
        check("cli child env scrubbed",
              !rec.contains(QStringLiteral("/evil/planted")));
        check("cli child PATH fixed trusted",
              rec.contains(QStringLiteral(
                  "PATH=/usr/local/sbin:/usr/local/bin:"
                  "/usr/sbin:/usr/bin:/sbin:/bin")));
        check("cli child session var kept",
              rec.contains(QStringLiteral("KEEP=kept")));
    }

    // C: scrcpy via harness temp fake runs scrubbed too.
    qputenv("PATH", (root + QStringLiteral("/bin:/usr/bin:/bin"))
                         .toUtf8());
    {
        MirrorBackend b;
        waitFor([&] { return !b.scanning(); });
        check("harness scrcpy fake accepted",
              b.mirrorToolAvailable());
        b.startMirror(QStringLiteral("abc123"));
        const bool ran = waitFor(
            [&] { return QFile::exists(record2); });
        check("scrcpy fake runs", ran);
        const QString rec = readAll(record2);
        check("scrcpy child env scrubbed",
              ran && !rec.contains(QStringLiteral("/evil/planted"))
              && rec.contains(QStringLiteral("KEEP=kept")));
    }

    std::printf(fails ? "mirrorcli: %d FAIL\n"
                      : "mirrorcli: ALL PASS\n", fails);
    return fails ? 1 : 0;
}
