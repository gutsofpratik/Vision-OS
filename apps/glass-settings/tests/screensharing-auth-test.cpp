// Backend harness (security batch621): the wayvnc fallback for
// Screen Sharing must never start unauthenticated. Real backend,
// temp XDG_CONFIG_HOME; systemctl/wayvnc/nmcli/pactl are runner
// stubs. Run via tests/run-screensharing-auth-test.sh.
#include "settingsbackend.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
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
static QString readFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()) : QString();
}
static bool waitIdle(SettingsBackend& b) {
    for (int i = 0; i < 600 && b.networkBusy(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
    return !b.networkBusy();
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName(
        "glass-settings-screensharing-auth-test");
    const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString unit = cfg + QStringLiteral(
        "/systemd/user/glass-screen-sharing.service");
    const QString wayvncConf = cfg + QStringLiteral(
        "/glass-screen-sharing/wayvnc.conf");

    SettingsBackend b;
    b.setScreenSharing(true);
    check(waitIdle(b), "turn on settles");
    check(b.screenSharing(), "screen sharing reports on");
    const QString unitText = readFile(unit);
    check(unitText.contains(QStringLiteral("--config=")),
          "unit passes an explicit wayvnc config");
    check(!unitText.contains(QStringLiteral("ExecStart="))
              || unitText.contains(QStringLiteral("--config=")),
          "unit never starts bare unauthenticated wayvnc");
    const QString conf = readFile(wayvncConf);
    check(conf.contains(QStringLiteral("enable_auth=true")),
          "wayvnc config requires authentication");
    check(conf.contains(QStringLiteral("username=vision")),
          "wayvnc config names the user");
    QString password;
    for (const QString& line : conf.split(QLatin1Char('\n')))
        if (line.startsWith(QStringLiteral("password=")))
            password = line.mid(9).trimmed();
    check(password.size() >= 12,
          "wayvnc config carries a generated password");
    check(b.property("screenSharingPassword").toString() == password
              && !password.isEmpty(),
          "password is surfaced for the Sharing row");
    const QFileInfo fi(wayvncConf);
    check(fi.exists()
              && (fi.permissions()
                  & (QFileDevice::ReadGroup
                     | QFileDevice::ReadOther)) == 0,
          "password config is owner-only (0600)");

    // Toggle off/on: same password survives (VNC clients keep
    // working), unit stays authenticated.
    b.setScreenSharing(false);
    check(waitIdle(b), "turn off settles");
    check(!b.screenSharing(), "screen sharing reports off");
    b.setScreenSharing(true);
    check(waitIdle(b), "turn on again settles");
    check(readFile(wayvncConf).contains(
              QStringLiteral("password=") + password),
          "password persists across toggles");
    check(readFile(unit).contains(QStringLiteral("--config=")),
          "unit stays authenticated across toggles");

    std::printf("\n%d check(s), %d failure(s)\n", checks,
                failures);
    return failures ? 1 : 0;
}
