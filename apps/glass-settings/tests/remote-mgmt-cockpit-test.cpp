// Backend harness: security batch1115. Remote management
// read and switched only cockpit.socket, never
// cockpit.service. A socket-activated (or directly started)
// cockpit.service keeps the inherited listen socket and
// keeps serving the web console after the socket unit is
// disabled/stopped, so the toggle settled OFF clean while
// remote administration was still reachable. Stateful
// systemctl/pkexec runner stubs; run via
// tests/run-remote-mgmt-cockpit-test.sh.
#include "settingsbackend.h"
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
template <typename Pred> static bool waitFor(Pred pred) {
    for (int i = 0; i < 240 && !pred(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(25);
    }
    QCoreApplication::processEvents();
    return pred();
}
static QString readFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()) : QString();
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName(
        "glass-settings-remote-mgmt-cockpit-test");
    const QString work =
        qEnvironmentVariable("REMOTE_MGMT_TEST_WORK");
    auto plant = [&](const QString& name) {
        QFile f(work + QLatin1Char('/') + name);
        f.open(QIODevice::WriteOnly);
    };
    auto unplant = [&](const QString& name) {
        QFile::remove(work + QLatin1Char('/') + name);
    };
    auto exists = [&](const QString& name) {
        return QFile::exists(work + QLatin1Char('/') + name);
    };

    SettingsBackend b;
    // Socket inactive, service active (socket-activated
    // earlier, or started directly): remote management is
    // ON, never a clean OFF.
    plant(QStringLiteral("cockpit.service-active"));
    b.refreshSharingExtras();
    check(waitFor([&] {
              return b.remoteManagementKnown()
                  && b.remoteManagement();
          }),
          "svc-only: reads known on");
    check(!exists("cockpit.socket-active"),
          "svc-only: socket really inactive");

    // OFF must stop the service too, and settle clean only
    // once both units are inactive.
    b.setRemoteManagement(false);
    check(waitFor([&] { return !b.networkBusy(); }),
          "off: settles");
    check(!exists("cockpit.service-active"),
          "off: cockpit.service stopped");
    check(!exists("cockpit.socket-active"),
          "off: cockpit.socket inactive");
    check(b.remoteManagementKnown() && !b.remoteManagement(),
          "off: reads known off");
    check(readFile(work + "/systemctl.log")
              .contains(QStringLiteral("stop cockpit.service")),
          "off: systemctl stop cockpit.service ran");
    check(b.networkError().isEmpty(),
          "off: no error (" + b.networkError() + ")");

    // ON enables the socket and settles on.
    b.setRemoteManagement(true);
    check(waitFor([&] { return !b.networkBusy(); }),
          "on: settles");
    check(exists("cockpit.socket-active"),
          "on: cockpit.socket active");
    check(b.remoteManagementKnown() && b.remoteManagement(),
          "on: reads known on");
    check(b.networkError().isEmpty(),
          "on: no error (" + b.networkError() + ")");

    // Service refusing to stop: honest error, still reads
    // on, never a settled OFF.
    plant(QStringLiteral("cockpit.service-active"));
    plant(QStringLiteral("svc-stop-fail"));
    b.setRemoteManagement(false);
    check(waitFor([&] { return !b.networkBusy(); }),
          "stop-fail: settles");
    check(exists("cockpit.service-active"),
          "stop-fail: service still active");
    check(b.remoteManagementKnown() && b.remoteManagement(),
          "stop-fail: still reads on");
    check(!b.networkError().isEmpty(),
          "stop-fail: error surfaced (" + b.networkError()
              + ")");
    unplant(QStringLiteral("svc-stop-fail"));
    unplant(QStringLiteral("cockpit.service-active"));
    unplant(QStringLiteral("cockpit.socket-active"));

    // Unreadable socket state with the service inactive is
    // unknown, never a guessed OFF.
    plant(QStringLiteral("cockpit.socket-garbage"));
    b.refreshSharingExtras();
    check(waitFor([&] { return !b.remoteManagementKnown(); }),
          "garbage: remote management unknown");
    check(!b.remoteManagement(),
          "garbage: not claimed on either");
    unplant(QStringLiteral("cockpit.socket-garbage"));

    // Neither unit present: not installed, known=false,
    // and turning it on names the install fix.
    plant(QStringLiteral("cockpit.socket-absent"));
    plant(QStringLiteral("cockpit.service-absent"));
    b.refreshSharingExtras();
    check(waitFor([&] { return !b.remoteManagementKnown(); }),
          "absent: remote management unknown");
    b.setRemoteManagement(true);
    check(waitFor([&] { return !b.networkBusy(); }),
          "absent on: settles");
    check(b.networkError().contains(
              QStringLiteral("not installed")),
          "absent on: install fix named (" + b.networkError()
              + ")");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
