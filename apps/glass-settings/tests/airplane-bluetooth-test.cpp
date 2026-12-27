// Backend harness: security batch1110. Airplane mode claimed
// "Turn all radios off" but only ran nmcli radio all off
// (Wi-Fi + mobile broadband); Bluetooth stayed powered /
// discoverable and the read never consulted it, so the toggle
// settled ON clean while a radio still transmitted. Stateful
// nmcli/bluetoothctl runner stubs; run via
// tests/run-airplane-bluetooth-test.sh.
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
template <typename Pred> static bool waitFor(Pred pred) {
    for (int i = 0; i < 200 && !pred(); ++i) {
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
        "glass-settings-airplane-bluetooth-test");
    const QString work =
        qEnvironmentVariable("AIRPLANE_TEST_WORK");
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
    // Radios up, Bluetooth powered: airplane known-off.
    b.refreshNetwork();
    check(waitFor([&] { return !b.networkBusy(); }),
          "initial read settles");
    check(b.airplaneKnown() && !b.airplaneMode(),
          "initial: airplane known off");

    // ON must power Bluetooth off too, and settle clean.
    b.setAirplaneMode(true);
    check(waitFor([&] { return !b.networkBusy(); }),
          "on: settles");
    check(b.airplaneKnown() && b.airplaneMode(),
          "on: airplane reads on");
    check(!exists("bt-powered"),
          "on: Bluetooth powered off");
    check(exists("radio-off"), "on: nmcli radios off");
    check(readFile(work + "/bluetoothctl.log")
              .contains(QStringLiteral("power off")),
          "on: bluetoothctl power off ran");
    check(b.networkError().isEmpty(),
          "on: no error (" + b.networkError() + ")");

    // OFF re-enables Wi-Fi/mobile only; Bluetooth stays off.
    b.setAirplaneMode(false);
    check(waitFor([&] { return !b.networkBusy(); }),
          "off: settles");
    check(b.airplaneKnown() && !b.airplaneMode(),
          "off: airplane reads off");
    check(!exists("radio-off"), "off: nmcli radios back on");
    check(!exists("bt-powered"),
          "off: Bluetooth stays off");
    check(b.networkError().isEmpty(),
          "off: no error (" + b.networkError() + ")");

    // Bluetooth back on by hand while Wi-Fi/mobile are off is
    // NOT airplane mode (a radio is transmitting).
    plant("radio-off");
    plant("bt-powered");
    b.refreshNetwork();
    check(waitFor([&] { return !b.networkBusy(); }),
          "bt-on read settles");
    check(b.airplaneKnown() && !b.airplaneMode(),
          "bt-on: airplane reads off despite nmcli radios off");

    // Bluetooth refusing to power off: honest error naming
    // Bluetooth, airplane must not settle on.
    unplant("radio-off");
    plant("bt-fail-power");
    b.setAirplaneMode(true);
    check(waitFor([&] { return !b.networkBusy(); }),
          "bt-fail: settles");
    check(!b.airplaneMode(),
          "bt-fail: airplane does not read on");
    check(exists("bt-powered"), "bt-fail: Bluetooth still on");
    check(b.networkError().contains(
              QStringLiteral("Bluetooth")),
          "bt-fail: error names Bluetooth ("
              + b.networkError() + ")");
    unplant("bt-fail-power");

    // No Bluetooth controller at all: airplane can still be
    // on (there is no Bluetooth radio to silence).
    plant("bt-absent");
    unplant("bt-powered");
    b.setAirplaneMode(true);
    check(waitFor([&] { return !b.networkBusy(); }),
          "bt-absent: settles");
    check(b.airplaneKnown() && b.airplaneMode(),
          "bt-absent: airplane reads on");
    check(b.networkError().isEmpty(),
          "bt-absent: no error (" + b.networkError() + ")");
    unplant("bt-absent");

    // Bluetooth state unreadable (garbage show): airplane is
    // unknown, never a guessed on.
    plant("bt-garbage");
    b.refreshNetwork();
    check(waitFor([&] { return !b.networkBusy(); }),
          "bt-garbage read settles");
    check(!b.airplaneKnown(),
          "bt-garbage: airplane unknown");
    unplant("bt-garbage");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
