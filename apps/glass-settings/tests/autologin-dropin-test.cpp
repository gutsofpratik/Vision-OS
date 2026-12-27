// Backend harness: automatic-login honesty (security
// batch1100). SDDM resolves [Autologin] User= from sddm.conf
// then sddm.conf.d/*.conf in name order, later files winning
// (shell SystemController::autoLoginUser documents the same
// order). Settings read only its own 99-vision-autologin.conf
// and sddm.conf, so the shipped live glass.conf (User=glass,
// lexically AFTER 99-*) was invisible: the row read Off while
// SDDM autologinned glass, turning Off removed only the
// nonexistent 99-* file and settled clean, and turning
// Current user on wrote a 99-* file glass.conf still
// overrode. Fixture etc root via GLASS_SETTINGS_ETC_ROOT,
// fake pkexec in PATH. Run via
// tests/run-autologin-dropin-test.sh.
#include "settingsbackend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QThread>
#include <cstdio>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static void writeFile(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(data);
}
static QString readFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()) : QString();
}
template <typename Pred> static bool waitFor(Pred pred) {
    for (int i = 0; i < 600 && !pred(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(50);
    }
    QCoreApplication::processEvents();
    return pred();
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName(
        "glass-settings-autologin-test");
    qputenv("GLASS_SETTINGS_TEST_HARNESS", "1");
    const QString etc =
        qEnvironmentVariable("GLASS_SETTINGS_ETC_ROOT");
    const QString dropDir = etc + "/sddm.conf.d";
    const QString glassConf = dropDir + "/glass.conf";
    const QString legacy = dropDir + "/99-vision-autologin.conf";
    const QString ours = dropDir + "/zz-vision-autologin.conf";
    SettingsBackend backend;
    const QString me = backend.userName();
    // readWired settles asynchronously (unit probes); a
    // setter issued while wiredBusy is refused, so every
    // step waits for idle first, like a user tapping after
    // the pane settles.
    auto waitIdle = [&] {
        return waitFor([&] { return !backend.wiredBusy(); });
    };

    // Shipped live shape: glass.conf autologins glass; no
    // Settings drop-in, no sddm.conf. The row must say glass,
    // never Off.
    writeFile(glassConf,
              "[Autologin]\nUser=glass\nSession=glass\n"
              "Relogin=false\n");
    waitIdle();
    backend.refreshWired();
    check(waitFor([&] {
              return backend.autoLogin()
                  == QStringLiteral("glass");
          }),
          "live glass.conf User=glass reads glass, not Off: "
              + backend.autoLogin());

    // Turning Off must not claim success while glass.conf
    // (not Settings-owned) still autologins: the error names
    // the file that wins and the file is untouched.
    waitIdle();
    backend.setAutoLogin(QStringLiteral("Off"));
    const bool offNamed = waitFor([&] {
        return backend.wiredError().contains(
            QStringLiteral("glass.conf"));
    });
    check(offNamed,
          "Off with glass.conf present errors naming it: "
              + backend.wiredError());
    check(backend.autoLogin() == QStringLiteral("glass"),
          "still reads glass after refused Off: "
              + backend.autoLogin());
    check(readFile(glassConf).contains("User=glass"),
          "glass.conf untouched by Off");

    // Turning Current user on must actually win over
    // glass.conf: Settings' drop-in sorts after it, the
    // legacy 99-* file is migrated away, and the re-read
    // settles on Current user with no error.
    writeFile(legacy,
              "[Autologin]\nUser=stale\nRelogin=false\n");
    waitIdle();
    backend.setAutoLogin(QStringLiteral("Current user"));
    const bool currentWon = waitFor([&] {
        return backend.autoLogin()
                == QStringLiteral("Current user")
            && backend.wiredError().isEmpty();
    });
    check(currentWon,
          "Current user wins over glass.conf: "
              + backend.autoLogin() + " / "
              + backend.wiredError());
    check(readFile(ours).contains("User=" + me),
          "zz-vision-autologin.conf carries User=" + me);
    check(!QFile::exists(legacy),
          "legacy 99-vision-autologin.conf migrated away");

    // With glass.conf gone (installed shape), Off removes
    // Settings' drop-in and settles clean.
    QFile::remove(glassConf);
    waitIdle();
    backend.setAutoLogin(QStringLiteral("Off"));
    const bool offClean = waitFor([&] {
        return backend.autoLogin() == QStringLiteral("Off")
            && backend.wiredError().isEmpty();
    });
    check(offClean,
          "installed shape Off settles clean: "
              + backend.autoLogin() + " / "
              + backend.wiredError());
    check(!QFile::exists(ours),
          "zz-vision-autologin.conf removed by Off");

    // sddm.conf alone counts, and Off names it instead of
    // claiming success over a file Settings does not own.
    writeFile(etc + "/sddm.conf", "[Autologin]\nUser=alice\n");
    waitIdle();
    backend.refreshWired();
    check(waitFor([&] {
              return backend.autoLogin()
                  == QStringLiteral("alice");
          }),
          "sddm.conf User=alice reads alice: "
              + backend.autoLogin());
    waitIdle();
    backend.setAutoLogin(QStringLiteral("Off"));
    const bool sddmNamed = waitFor([&] {
        return backend.wiredError().contains(
            QStringLiteral("sddm.conf"));
    });
    check(sddmNamed,
          "Off with sddm.conf present errors naming it: "
              + backend.wiredError());

    // Later drop-in wins; an explicit empty User= in a later
    // file clears an earlier one (SDDM autologins nobody).
    writeFile(dropDir + "/50-first.conf",
              "[Autologin]\nUser=alice\n");
    writeFile(dropDir + "/60-second.conf",
              "[Autologin]\nUser=bob\n");
    waitIdle();
    backend.refreshWired();
    check(waitFor([&] {
              return backend.autoLogin()
                  == QStringLiteral("bob");
          }),
          "later drop-in wins (bob over alice): "
              + backend.autoLogin());
    writeFile(dropDir + "/70-clear.conf",
              "[Autologin]\nUser=\n");
    waitIdle();
    backend.refreshWired();
    check(waitFor([&] {
              return backend.autoLogin()
                  == QStringLiteral("Off");
          }),
          "explicit empty User= clears: "
              + backend.autoLogin());

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
