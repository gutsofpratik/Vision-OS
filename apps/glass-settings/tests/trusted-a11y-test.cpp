// Security batch54: Settings accessibility/helper launches
// (orca, spd-say, xdg-open, whisper-cli, notify-send, eviacam,
// glass-help) must never be PATH-resolved. A ~/.local/bin shadow
// would otherwise run as the screen reader / head pointer, be
// baked into autostart + live-captions scripts, or fake the
// CUPS/help launch, with LD_PRELOAD/BASH_ENV riding along.
// Fakes: non-temp shadow dir + temp harness bin (runner script).
// Without GLASS_SETTINGS_TEST_HARNESS=1 nothing shadow/temp runs;
// with it, only canonical temp fakes run, scrubbed env.
#include "personalinputbackend.h"
#include "settingsbackend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QThread>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QString readFile(const QString& p) {
    QFile f(p);
    return f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()) : QString();
}
static bool waitMarker(const QString& p) {
    for (int i = 0; i < 40 && !QFile::exists(p); ++i)
        QThread::msleep(50);
    QThread::msleep(150);
    return QFile::exists(p);
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName(
        "glass-settings-trusted-a11y-test");
    const QString shadow = qEnvironmentVariable("A11Y_SHADOW_BIN");
    const QString tempBin = qEnvironmentVariable("A11Y_TEMP_BIN");
    const QString markers = qEnvironmentVariable("A11Y_MARKERS");
    const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString data = qEnvironmentVariable("XDG_DATA_HOME");
    auto ran = [&](const char* t) {
        return QFile::exists(markers + "/" + t + ".ran");
    };
    auto clearMarkers = [&] {
        for (const QString& f :
             QDir(markers).entryList(QDir::Files))
            QFile::remove(markers + "/" + f);
    };
    PersonalInputBackend b(nullptr);
    SettingsBackend s;

    // Phase 1: no opt-in, non-temp shadow first on PATH.
    qunsetenv("GLASS_SETTINGS_TEST_HARNESS");
    qputenv("PATH", (shadow + ":/usr/bin:/bin").toUtf8());
    clearMarkers();
    b.setA11yToggle(QStringLiteral("screenReader"), true);
    check(!b.screenReader()
              && b.error().contains(QStringLiteral("Orca")),
          "no opt-in: orca shadow refused, honest error ("
              + b.error() + ")");
    check(!waitMarker(markers + "/orca.ran"),
          "no opt-in: shadow orca never ran");
    check(!readFile(cfg + "/autostart/org.glassos.screen-reader"
                          ".desktop")
               .contains(shadow),
          "no opt-in: shadow orca not baked into autostart");
    b.setA11yToggle(QStringLiteral("announceTime"), true);
    check(b.error().contains(QStringLiteral("speech tool")),
          "no opt-in: spd-say shadow refused (" + b.error() + ")");
    check(!ran("spd-say"), "no opt-in: shadow spd-say never ran");
    check(!readFile(cfg + "/systemd/user/glass-announce-time"
                          ".service")
               .contains(shadow),
          "no opt-in: shadow speaker not baked into unit");
    b.openPrinterAdmin();
    QThread::msleep(300);
    check(!ran("xdg-open"),
          "no opt-in: shadow xdg-open never ran (trusted or "
          "honest absence)");
    b.setLiveCaptions(true);
    check(!b.liveCaptions()
              && b.error().contains(QStringLiteral("whisper-cli")),
          "no opt-in: whisper/notify shadows refused ("
              + b.error() + ")");
    check(!readFile(data + "/vision-os/glass-live-captions.sh")
               .contains(shadow),
          "no opt-in: shadows not baked into captions script");
    b.setHeadPointer(true);
    check(!b.headPointer()
              && b.error().contains(QStringLiteral("eviacam")),
          "no opt-in: eviacam shadow refused (" + b.error() + ")");
    check(!waitMarker(markers + "/eviacam.ran"),
          "no opt-in: shadow eviacam never ran");
    s.openHelp();
    check(s.helpError().contains(QStringLiteral("glass-help")),
          "no opt-in: glass-help shadow refused ("
              + s.helpError() + ")");
    check(!waitMarker(markers + "/glass-help.ran"),
          "no opt-in: shadow glass-help never ran");

    // Phase 2: opt-in, but shadow is non-temp (and via a temp
    // symlink): still refused.
    qputenv("GLASS_SETTINGS_TEST_HARNESS", "1");
    clearMarkers();
    b.setA11yToggle(QStringLiteral("screenReader"), true);
    check(!b.screenReader() && !waitMarker(markers + "/orca.ran"),
          "opt-in non-temp: orca shadow still refused");
    const QString linkBin =
        qEnvironmentVariable("A11Y_LINK_BIN");
    qputenv("PATH", (linkBin + ":/usr/bin:/bin").toUtf8());
    b.setHeadPointer(true);
    check(!b.headPointer()
              && !waitMarker(markers + "/eviacam.ran"),
          "opt-in temp symlink to non-temp: eviacam refused");

    // Phase 3: opt-in + canonical temp fakes run, scrubbed env.
    qputenv("PATH", (tempBin + ":/usr/bin:/bin").toUtf8());
    clearMarkers();
    b.setA11yToggle(QStringLiteral("screenReader"), true);
    check(b.screenReader() && waitMarker(markers + "/orca.ran"),
          "harness temp: orca runs, reads on");
    const QString orcaEnv = readFile(markers + "/orca.env");
    check(orcaEnv.contains(
              "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
              "/usr/bin:/sbin:/bin:" + tempBin),
          "harness temp: orca child fixed trusted PATH first");
    check(!orcaEnv.contains("LD_PRELOAD=")
              && !orcaEnv.contains("BASH_ENV="),
          "harness temp: LD_*/BASH_ENV stripped for orca");
    check(orcaEnv.contains("GLASS_SESSION_MARK=kept"),
          "harness temp: session env kept for orca");
    check(readFile(cfg + "/autostart/org.glassos.screen-reader"
                         ".desktop")
              .contains("Exec=" + tempBin + "/orca"),
          "harness temp: autostart names resolved orca");
    b.setA11yToggle(QStringLiteral("screenReader"), false);

    // Announce-time fallback (backend batch64): the unit used to
    // bake only the first existing speaker, so a present-but-
    // broken spd-say silenced the hourly time until the toggle
    // was redone, even with a working espeak installed. The unit
    // now chains every trusted speaker that exists, in order.
    b.setA11yToggle(QStringLiteral("announceTime"), true);
    {
        const QString unit = readFile(
            cfg + "/systemd/user/glass-announce-time.service");
        check(b.announceTime() && b.error().isEmpty(),
              "harness temp: announce time on, reads on ("
                  + b.error() + ")");
        check(unit.contains(tempBin + "/spd-say")
                  && unit.contains(QStringLiteral(" || "))
                  && unit.contains(tempBin + "/espeak-ng")
                  && unit.contains(tempBin + "/espeak"),
              "harness temp: announce unit chains spd-say || "
              "espeak-ng || espeak");
    }
    b.setA11yToggle(QStringLiteral("announceTime"), false);
    check(!b.announceTime()
              && !QFile::exists(
                     cfg + "/systemd/user/glass-announce-time"
                           ".service"),
          "harness temp: announce time off removes the unit");

    // Launch-failure honesty (backend batch62): a trusted orca
    // that exists but cannot exec must not read as on --
    // startTrustedDetached's result was ignored, so autostart
    // + flag stayed written with nothing speaking. Failure
    // surfaces an error and rolls the persisted state back.
    {
        QFile bad(tempBin + "/orca");
        bad.open(QIODevice::WriteOnly | QIODevice::Truncate);
        bad.write("#!/nonexistent/glass-orca-interp\n"
                  "exec sleep 5\n");
        bad.close();
        QFile::setPermissions(tempBin + "/orca",
                              QFileDevice::ReadOwner
                                  | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner);
        clearMarkers();
        b.setA11yToggle(QStringLiteral("screenReader"), true);
        check(!b.screenReader()
                  && b.error().contains(
                         QStringLiteral("failed to start"))
                  && !QFile::exists(
                         cfg + "/autostart/"
                               "org.glassos.screen-reader"
                               ".desktop"),
              "harness temp: orca launch failure honest, "
              "rolled back (" + b.error() + ")");
        QFile good(tempBin + "/orca");
        good.open(QIODevice::WriteOnly | QIODevice::Truncate);
        good.write(("#!/bin/sh\ntouch " + markers
                    + "/orca.ran\n").toUtf8());
        good.close();
        QFile::setPermissions(tempBin + "/orca",
                              QFileDevice::ReadOwner
                                  | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner);
    }

    b.openPrinterAdmin();
    check(waitMarker(markers + "/xdg-open.ran")
              && readFile(markers + "/xdg-open.args")
                     .contains("http://localhost:631/admin"),
          "harness temp: xdg-open gets CUPS URL");
    check(!readFile(markers + "/xdg-open.env")
               .contains("LD_PRELOAD="),
          "harness temp: xdg-open env scrubbed");

    b.setLiveCaptions(true);
    const QString script =
        readFile(data + "/vision-os/glass-live-captions.sh");
    check(b.liveCaptions() && b.error().isEmpty(),
          "harness temp: live captions on (" + b.error() + ")");
    check(script.contains(tempBin + "/whisper-cli")
              && script.contains(tempBin + "/notify-send"),
          "harness temp: captions script names temp tools");
    check(script.contains(
              "PATH=/usr/local/sbin:/usr/local/bin:/usr/sbin:"
              "/usr/bin:/sbin:/bin"),
          "harness temp: captions script fixed trusted PATH");
    b.setLiveCaptions(false);

    clearMarkers();
    b.setHeadPointer(true);
    check(b.headPointer() && waitMarker(markers + "/eviacam.ran"),
          "harness temp: eviacam runs, reads on");
    check(!readFile(markers + "/eviacam.env")
               .contains("BASH_ENV="),
          "harness temp: eviacam env scrubbed");
    b.setHeadPointer(false);

    // Head-pointer launch-failure honesty (backend batch65):
    // setHeadPointer ignored startTrustedDetached's result, so a
    // trusted eviacam that exists but cannot exec still read as
    // on ("tracks your head") with autostart written and nothing
    // tracking -- the one unchecked detached caller left outside
    // speech (Orca, same file, was fixed in batch62). Failure
    // must surface an error and roll the autostart back.
    {
        QFile bad(tempBin + "/eviacam");
        bad.open(QIODevice::WriteOnly | QIODevice::Truncate);
        bad.write("#!/nonexistent/glass-eviacam-interp\n"
                  "exec sleep 5\n");
        bad.close();
        QFile::setPermissions(tempBin + "/eviacam",
                              QFileDevice::ReadOwner
                                  | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner);
        clearMarkers();
        b.setHeadPointer(true);
        check(!b.headPointer()
                  && b.error().contains(
                         QStringLiteral("failed to start"))
                  && !QFile::exists(
                         cfg + "/autostart/"
                               "org.glassos.head-pointer"
                               ".desktop"),
              "harness temp: eviacam launch failure honest, "
              "rolled back (" + b.error() + ")");
        QFile good(tempBin + "/eviacam");
        good.open(QIODevice::WriteOnly | QIODevice::Truncate);
        good.write(("#!/bin/sh\ntouch " + markers
                    + "/eviacam.ran\n").toUtf8());
        good.close();
        QFile::setPermissions(tempBin + "/eviacam",
                              QFileDevice::ReadOwner
                                  | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner);
        // Recovery: the restored eviacam turns on cleanly.
        clearMarkers();
        b.setHeadPointer(true);
        check(b.headPointer() && b.error().isEmpty()
                  && waitMarker(markers + "/eviacam.ran"),
              "harness temp: eviacam recovery reads on ("
                  + b.error() + ")");
        b.setHeadPointer(false);
    }

    clearMarkers();
    s.openHelp();
    check(s.helpError().isEmpty()
              && waitMarker(markers + "/glass-help.ran"),
          "harness temp: glass-help runs");
    check(!readFile(markers + "/glass-help.env")
               .contains("LD_PRELOAD="),
          "harness temp: glass-help env scrubbed");

    // Stop-command honesty (backend batch69): turning the
    // screen reader / head pointer OFF removed the autostart
    // and ignored the pkill result, so a nonzero exit, an
    // unstartable pkill, or a hang read as cleanly off while
    // the running Orca kept speaking / eviacam kept tracking.
    // pkill exit 0 (signalled) and 1 (none running) are the
    // only confirmed stops; anything else must surface a
    // "may keep ..." error with the persisted off state kept.
    {
        auto writePkill = [&](const QByteArray& body) {
            QFile f(tempBin + "/pkill");
            f.open(QIODevice::WriteOnly | QIODevice::Truncate);
            f.write(body); f.close();
            QFile::setPermissions(tempBin + "/pkill",
                                  QFileDevice::ReadOwner
                                      | QFileDevice::WriteOwner
                                      | QFileDevice::ExeOwner);
        };
        writePkill("#!/bin/sh\nexit 3\n");
        b.setA11yToggle(QStringLiteral("screenReader"), true);
        b.setA11yToggle(QStringLiteral("screenReader"), false);
        check(!b.screenReader()
                  && b.error().contains(
                         QStringLiteral("may keep speaking")),
              "stop-fail: nonzero pkill exit is honest (orca) ("
                  + b.error() + ")");
        writePkill("#!/nonexistent/glass-pkill-interp\nexit 0\n");
        b.setHeadPointer(true);
        b.setHeadPointer(false);
        check(!b.headPointer()
                  && b.error().contains(
                         QStringLiteral("may keep tracking")),
              "stop-fail: unstartable pkill is honest (eviacam) ("
                  + b.error() + ")");
        writePkill("#!/bin/sh\nexec sleep 10\n");
        b.setA11yToggle(QStringLiteral("screenReader"), true);
        b.setA11yToggle(QStringLiteral("screenReader"), false);
        check(!b.screenReader()
                  && b.error().contains(
                         QStringLiteral("may keep speaking")),
              "stop-hang: timed-out pkill is honest (orca) ("
                  + b.error() + ")");
        writePkill("#!/bin/sh\nexit 1\n");
        b.setA11yToggle(QStringLiteral("screenReader"), true);
        b.setA11yToggle(QStringLiteral("screenReader"), false);
        check(!b.screenReader() && b.error().isEmpty(),
              "stop-none: pkill exit 1 (none running) reads "
              "clean off (" + b.error() + ")");
        writePkill("#!/bin/sh\nexit 0\n");
        b.setHeadPointer(true);
        b.setHeadPointer(false);
        check(!b.headPointer() && b.error().isEmpty(),
              "stop-ok: pkill exit 0 reads clean off ("
                  + b.error() + ")");
        QFile::remove(tempBin + "/pkill");
    }

    // Phase 4: opt-in removed, temp fakes refused again.
    qunsetenv("GLASS_SETTINGS_TEST_HARNESS");
    clearMarkers();
    b.setA11yToggle(QStringLiteral("screenReader"), true);
    check(!b.screenReader() && !waitMarker(markers + "/orca.ran"),
          "opt-in removed: temp orca re-refused");
    s.openHelp();
    check(!s.helpError().isEmpty()
              && !waitMarker(markers + "/glass-help.ran"),
          "opt-in removed: temp glass-help re-refused");

    std::printf("%d/%d checks passed\n", checks - failures,
                checks);
    return failures ? 1 : 0;
}
