// Security batch1125: VPN kill switch row must read the live
// enforcement state, not just the boot-unit enablement. A unit
// that is enabled but inactive/failed (stopped, or ExecStart
// nft -f failed at boot) enforces nothing, yet read ON; a unit
// disabled but still active enforces now, yet read OFF.
#include "settingsbackend.h"
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QGuiApplication>
#include <QThread>
#include <cstdio>
#include <QObject>

static int failures = 0, checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static void setMarker(const QString& dir, const QString& unit,
                      bool on) {
    const QString p = dir + QLatin1Char('/') + unit;
    if (on) { QFile f(p); f.open(QIODevice::WriteOnly); }
    else QFile::remove(p);
}
static bool waitKnown(SettingsBackend& b) {
    QElapsedTimer t; t.start();
    while (t.elapsed() < 15000) {
        QCoreApplication::processEvents();
        if (b.vpnKillSwitchKnown()) {
            // Let the rest of the chain settle.
            QThread::msleep(150);
            QCoreApplication::processEvents();
            return true;
        }
        QThread::msleep(10);
    }
    return false;
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName(
        "glass-settings-killswitch-read-test");
    const QString state = qEnvironmentVariable("KILLSWITCH_STATE");
    const QString unit =
        QStringLiteral("glass-vpn-killswitch.service");
    SettingsBackend b;
    int emits = 0;
    QObject::connect(&b, &SettingsBackend::networkChanged,
                     [&] { ++emits; });

    auto scenario = [&](bool enabled, bool active, bool want,
                        const QString& name) {
        setMarker(state + "/enabled", unit, enabled);
        setMarker(state + "/active", unit, active);
        b.refreshSharingExtras();
        // Wait until the async chain goes quiet (finish() is
        // the last networkChanged), so no stale value from the
        // previous scenario can pass.
        QElapsedTimer t; t.start();
        int lastEmits = -1;
        QElapsedTimer quiet; quiet.start();
        while (t.elapsed() < 15000) {
            QCoreApplication::processEvents();
            if (emits != lastEmits) {
                lastEmits = emits; quiet.restart();
            } else if (quiet.elapsed() > 600
                       && b.vpnKillSwitchKnown())
                break;
            QThread::msleep(10);
        }
        check(waitKnown(b), name + ": state known");
        check(b.vpnKillSwitch() == want,
              name + (want ? ": reads ON" : ": reads OFF")
                  + " (got "
                  + (b.vpnKillSwitch() ? "ON" : "OFF") + ")");
    };

    scenario(true, true, true, "enabled+active");
    scenario(true, false, false, "enabled+inactive");
    scenario(false, true, true, "disabled+active");
    scenario(false, false, false, "disabled+inactive");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
