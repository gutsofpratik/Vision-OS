// Backend harness: security batch1135. The locker rows read
// kscreenlockerrc by picking ONE file (user if it exists, else
// shipped /etc/xdg), so a partial user file -- exactly what
// setting only "Require password" or only "Screen saver" writes
// -- dropped the shipped Autolock=false / LockOnResume=false
// and the OTHER row flipped to the compiled default (5 minutes
// / Immediately) the user never chose. Keys must cascade
// per-key: user, then /etc/xdg, then the default.
// Run via tests/run-locker-cascade-test.sh.
#include "settingsbackend.h"
#include <QCoreApplication>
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
static bool writeFile(const QString& path, const QString& text) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    if (text.isEmpty()) return QFile::remove(path) || !QFile::exists(path);
    QFile f(path);
    return f.open(QIODevice::WriteOnly | QIODevice::Text)
        && f.write(text.toUtf8()) >= 0;
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName(
        "glass-settings-locker-cascade-test");
    const QString userPath = qEnvironmentVariable("XDG_CONFIG_HOME")
        + QStringLiteral("/kscreenlockerrc");
    const QString etcPath =
        qEnvironmentVariable("GLASS_SETTINGS_ETC_ROOT")
        + QStringLiteral("/xdg/kscreenlockerrc");
    SettingsBackend backend;
    auto settle = [&] {
        backend.refreshWired();
        for (int i = 0; i < 40; ++i) {
            QCoreApplication::processEvents();
            QThread::msleep(25);
        }
        QCoreApplication::processEvents();
    };
    auto expect = [&](const QString& saver, const QString& require,
                      const QString& what) {
        settle();
        check(backend.screenSaverIdle() == saver
                  && backend.requirePasswordAfter() == require,
              what + " (saver='" + backend.screenSaverIdle()
                  + "' require='" + backend.requirePasswordAfter()
                  + "')");
    };

    // Shipped defaults, no user file: both Never.
    writeFile(etcPath, "[Daemon]\nAutolock=false\nLockOnResume=false\n");
    writeFile(userPath, QString());
    expect("Never", "Never", "shipped etc only reads Never/Never");

    // Setting only Require password writes a partial user file;
    // Screen saver must stay Never, not flip to 5 minutes.
    writeFile(userPath, "[Daemon]\nLockOnResume=true\nLockGrace=5\n");
    expect("Never", "5 seconds",
           "partial user file keeps shipped Autolock=false");

    // Setting only Screen saver likewise must not flip Require
    // password from Never to Immediately.
    writeFile(userPath, "[Daemon]\nAutolock=true\nTimeout=10\n");
    expect("10 minutes", "Never",
           "partial user file keeps shipped LockOnResume=false");

    // Per-key: user Autolock without Timeout takes etc Timeout.
    writeFile(etcPath,
              "[Daemon]\nAutolock=false\nTimeout=2\n"
              "LockOnResume=false\nLockGrace=300\n");
    writeFile(userPath, "[Daemon]\nAutolock=true\nLockOnResume=true\n");
    expect("2 minutes", "5 minutes",
           "missing Timeout/LockGrace cascade to etc values");

    // User keys still win over etc when present.
    writeFile(etcPath,
              "[Daemon]\nAutolock=true\nTimeout=1\n"
              "LockOnResume=true\nLockGrace=300\n");
    writeFile(userPath,
              "[Daemon]\nAutolock=false\nLockOnResume=true\nLockGrace=0\n");
    expect("Never", "Immediately", "user keys win over etc");

    // No etc file at all: compiled defaults still apply.
    writeFile(etcPath, QString());
    writeFile(userPath, "[Daemon]\nLockGrace=60\n");
    expect("5 minutes", "1 minute",
           "absent etc keeps compiled defaults");

    std::printf("%d checks, %d failure(s)\n", checks, failures);
    return failures ? 1 : 0;
}
