// Backend harness: AirPlay receiver rows. Real unit file in a
// temp XDG_CONFIG_HOME (runner sets it), real backend;
// systemctl is a stateful runner stub (enable/disable/is-enabled
// over a flag file, every call logged) and uxplay is a stub
// binary the runner can remove to prove the honest
// not-installed failure. Run via tests/run-airplay-test.sh.
#include "personalinputbackend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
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

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName("glass-settings-airplay-test");
    const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString unit =
        cfg + QStringLiteral("/systemd/user/glass-airplay.service");
    const QString systemctlLog =
        qEnvironmentVariable("AIRPLAY_TEST_SYSTEMCTL_LOG");
    const QString uxplayStub =
        qEnvironmentVariable("AIRPLAY_TEST_UXPLAY_STUB");
    const QString work =
        qEnvironmentVariable("AIRPLAY_TEST_WORK");
    auto plant = [&](const QString& name) {
        QFile f(work + QLatin1Char('/') + name);
        f.open(QIODevice::WriteOnly);
    };
    auto unplant = [&](const QString& name) {
        QFile::remove(work + QLatin1Char('/') + name);
    };

    PersonalInputBackend b(nullptr);

    // Fresh: off, anyone on the network, no PIN.
    check(!b.airplayReceiver(), "fresh: receiver off");
    check(b.airplayAllow() == QStringLiteral(
              "Anyone on the Same Network"),
          "fresh: allow anyone on network");
    check(!b.airplayRequirePin(), "fresh: no PIN");

    // UxPlay absent: enabling fails honestly, stays off.
    QFile::remove(uxplayStub);
    b.setAirplayReceiver(true);
    check(!b.airplayReceiver(), "no uxplay: stays off");
    check(b.error().contains(QStringLiteral("UxPlay is not "
                                            "installed")),
          "no uxplay: error names it");
    // Restore the stub for the rest of the run.
    {
        QFile f(uxplayStub);
        f.open(QIODevice::WriteOnly);
        f.write("#!/bin/sh\nexit 0\n");
        f.close();
        QFile::setPermissions(uxplayStub,
            QFileDevice::ReadOwner | QFileDevice::WriteOwner
                | QFileDevice::ExeOwner);
    }

    // Allow/PIN choices write the unit before first enable.
    b.setAirplayAllow(QStringLiteral("Only allowed devices"));
    check(b.airplayAllow()
              == QStringLiteral("Only allowed devices"),
          "allow: restricted reads back");
    check(readFile(unit).contains(QStringLiteral(" -restrict")),
          "allow: -restrict in unit");
    b.setAirplayRequirePin(true);
    check(b.airplayRequirePin(), "pin: reads back on");
    check(readFile(unit).contains(QStringLiteral(" -pin")),
          "pin: -pin in unit");
    check(readFile(unit).contains(
              QStringLiteral("-n \"Vision OS\"")),
          "unit: advertises as Vision OS");

    // Enable: systemctl enable --now, reads on.
    b.setAirplayReceiver(true);
    check(b.airplayReceiver(), "enable: reads on");
    check(b.error().isEmpty(), "enable: no error");
    check(readFile(systemctlLog).contains(
              QStringLiteral("enable --now "
                             "glass-airplay.service")),
          "enable: systemctl called");

    // Changing allow while on restarts the service.
    b.setAirplayAllow(
        QStringLiteral("Anyone on the Same Network"));
    check(!readFile(unit).contains(QStringLiteral(" -restrict")),
          "allow: restriction removed from unit");
    check(readFile(systemctlLog).contains(
              QStringLiteral("restart glass-airplay.service")),
          "allow while on: service restarted");
    check(b.airplayReceiver(), "allow while on: still on");
    check(b.airplayRequirePin(), "allow change keeps PIN");

    // Disable: unit (and choices) survive, reads off.
    b.setAirplayReceiver(false);
    check(!b.airplayReceiver(), "disable: reads off");
    check(QFile::exists(unit), "disable: unit kept");
    check(b.airplayRequirePin(), "disable: PIN choice kept");

    // Backend batch73: allow/PIN restart results were
    // discarded and receiver on/off never verified is-active,
    // so a failed restart claimed the new PIN/access while
    // the old unrestricted receiver kept running, and a
    // disable that left the receiver up read clean off.
    b.setAirplayReceiver(true);
    check(b.airplayReceiver() && b.error().isEmpty(),
          "batch73 enable again: clean on");
    plant(QStringLiteral("fail-restart"));
    b.setAirplayRequirePin(false);
    check(b.error().contains(
              QStringLiteral("still uses the previous")),
          "airplay pin restart-fail: honest (" + b.error()
              + ")");
    check(!readFile(unit).contains(QStringLiteral(" -pin")),
          "airplay pin restart-fail: unit persisted");
    unplant(QStringLiteral("fail-restart"));
    b.setAirplayRequirePin(true);
    check(b.airplayRequirePin() && b.error().isEmpty(),
          "airplay pin again: clean after failure");
    plant(QStringLiteral("fail-reload"));
    b.setAirplayAllow(QStringLiteral("Only allowed devices"));
    check(b.error().contains(
              QStringLiteral("still uses the previous")),
          "airplay allow reload-fail: honest (" + b.error()
              + ")");
    unplant(QStringLiteral("fail-reload"));
    b.setAirplayAllow(
        QStringLiteral("Anyone on the Same Network"));
    check(b.error().isEmpty(),
          "airplay allow again: clean after failure");
    plant(QStringLiteral("keep-active"));
    b.setAirplayReceiver(false);
    check(!b.airplayReceiver()
              && b.error().contains(
                     QStringLiteral("may still be receiving"))
              && !b.status().contains(
                     QStringLiteral("receiver off")),
          "airplay off still-active: honest (" + b.error()
              + ")");
    unplant(QStringLiteral("keep-active"));
    b.setAirplayReceiver(false);
    check(!b.airplayReceiver() && b.error().isEmpty(),
          "airplay off again: clean after failure");
    plant(QStringLiteral("no-active"));
    b.setAirplayReceiver(true);
    check(b.error().contains(
              QStringLiteral("did not stay running")),
          "airplay on not-active: honest (" + b.error() + ")");
    unplant(QStringLiteral("no-active"));
    b.setAirplayReceiver(false);
    check(!b.airplayReceiver() && b.error().isEmpty(),
          "airplay final off: clean");

    // A fresh backend over the same config reads the choices.
    PersonalInputBackend b2(nullptr);
    check(!b2.airplayReceiver(), "reopen: off");
    check(b2.airplayRequirePin(), "reopen: PIN kept");
    check(b2.airplayAllow() == QStringLiteral(
              "Anyone on the Same Network"),
          "reopen: allow kept");

    std::printf("%d/%d checks passed\n", checks - failures,
                checks);
    return failures == 0 ? 0 : 1;
}
