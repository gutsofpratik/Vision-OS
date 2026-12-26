// Security batch970: Settings Privacy > Bluetooth master OFF
// must stop the shell's native Bluetooth use. Bluetooth's
// portal table (devices/bluetooth in kPrivacyCaps) only lets
// Settings deny recorded flatpak apps in the ledger; the shell
// itself never read customize/privacy-cap-allow-apps-to-
// request-app-bluetooth, so with the master OFF Control Centre
// still ran bluetoothctl discovery (scan on), listed paired
// device names/addresses (devices), connected to devices and
// powered the radio on -- the explicit denial was ignored by
// the one native consumer. Teardown stays allowed while OFF
// (disconnect / power off), as does the Powered-state probe.
// Real SystemController, fake bluetoothctl via the documented
// GLASS_SHELL_TEST_HARNESS temp-dir route, throwaway HOME.
#include "systemcontroller.h"
#include <QFile>
#include <QGuiApplication>
#include <QSettings>
#include <QThread>
#include <cstdio>

static int failures = 0, checks = 0;
static void expect(bool ok, const char* what) {
    ++checks;
    std::printf("%s %s\n", ok ? "ok  " : "FAIL", what);
    if (!ok) ++failures;
}

static const char* kMasterKey =
    "customize/privacy-cap-allow-apps-to-request-app-bluetooth";
static const char* kLegacyKey =
    "glass-settings-team1/privacy-cap-allow-apps-to-request-app-bluetooth";
static const char* kAddr = "AA:BB:CC:DD:EE:FF";

static QString fakeLog() {
    QFile f(qEnvironmentVariable("BT_FAKE_LOG"));
    if (!f.open(QIODevice::ReadOnly)) return QString();
    return QString::fromUtf8(f.readAll());
}
static void pump(int ms) {
    for (int i = 0; i < ms / 10; ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
}
static bool waitLog(const QString& needle, int ms = 3000) {
    for (int i = 0; i < ms / 10; ++i) {
        if (fakeLog().contains(needle)) return true;
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    return fakeLog().contains(needle);
}
static void setSharedMaster(bool on) {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-ui"));
    s.setValue(QLatin1String(kMasterKey), on);
    s.sync();
    QThread::msleep(10); // shared-store stamp is mtime-based
    QCoreApplication::processEvents();
}
static void clearSharedMaster() {
    QSettings s(QStringLiteral("GlassOS"), QStringLiteral("glass-ui"));
    s.remove(QLatin1String(kMasterKey));
    s.sync();
    QThread::msleep(10);
    QCoreApplication::processEvents();
}
static void setLegacyMaster(bool on) {
    QSettings s(QStringLiteral("GlassOS"),
                QStringLiteral("glass-settings"));
    s.setValue(QLatin1String(kLegacyKey), on);
    s.sync();
    QCoreApplication::processEvents();
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    app.setOrganizationName(QStringLiteral("GlassOS"));
    app.setApplicationName(QStringLiteral("glass-shell"));
    SystemController ctl;
    pump(200);

    // Master OFF in the shared store (what Settings writes):
    // no discovery, no device list, no connect, no power-on.
    setSharedMaster(false);
    expect(!ctl.scanBluetooth(), "master off: scan refused");
    expect(!ctl.connectBluetooth(QLatin1String(kAddr)),
           "master off: connect refused");
    expect(!ctl.setBluetooth(true), "master off: power on refused");
    ctl.refreshPanelData();
    pump(600);
    const QString offLog = fakeLog();
    expect(!offLog.contains(QStringLiteral("scan on")),
           "master off: bluetoothctl scan never spawned");
    expect(!offLog.contains(QStringLiteral("connect")),
           "master off: bluetoothctl connect never spawned");
    expect(!offLog.contains(QStringLiteral("power on")),
           "master off: bluetoothctl power on never spawned");
    expect(!offLog.contains(QStringLiteral("devices")),
           "master off: device list never probed");
    expect(ctl.bluetoothDevices().isEmpty(),
           "master off: no device names/addresses handed out");

    // Teardown is always allowed while OFF.
    expect(ctl.disconnectBluetooth(QLatin1String(kAddr)),
           "master off: disconnect still allowed");
    expect(ctl.setBluetooth(false),
           "master off: power off still allowed");
    expect(waitLog(QStringLiteral("disconnect")),
           "master off: disconnect spawned");
    expect(waitLog(QStringLiteral("power off")),
           "master off: power off spawned");

    // Master back ON: discovery/connect/power work again and
    // the device list populates (scan refusal above must not
    // have consumed the 30 s scan coalesce window).
    setSharedMaster(true);
    expect(ctl.scanBluetooth(), "master on: scan accepted");
    expect(waitLog(QStringLiteral("scan on")),
           "master on: bluetoothctl scan spawned");
    expect(ctl.connectBluetooth(QLatin1String(kAddr)),
           "master on: connect accepted");
    expect(waitLog(QStringLiteral("connect")),
           "master on: bluetoothctl connect spawned");
    expect(ctl.setBluetooth(true), "master on: power on accepted");
    expect(waitLog(QStringLiteral("power on")),
           "master on: bluetoothctl power on spawned");
    pump(800);
    expect(!ctl.bluetoothDevices().isEmpty(),
           "master on: device list populated");

    // Legacy Settings-local copy (shared key absent) is
    // honoured both ways, mirroring Settings privacyMasterOn().
    clearSharedMaster();
    setLegacyMaster(false);
    expect(!ctl.connectBluetooth(QLatin1String(kAddr)),
           "legacy master off: connect refused");
    setLegacyMaster(true);
    expect(ctl.connectBluetooth(QLatin1String(kAddr)),
           "legacy master on: connect accepted");

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
