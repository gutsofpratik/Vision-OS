// Backend harness: batch22 P1-3 + Dec 20 extension. nmcli
// (Wi-Fi password on stdin via --ask, saved-secret reads),
// checkupdates/pacman (update display) and systemctl (unit
// enable/disable) must resolve through trustedExe only, never
// PATH: a
// shadow early in PATH would harvest the password or spoof update
// results. Fake tools live in a temp dir at the front of PATH.
// Without GLASS_SETTINGS_TEST_HARNESS=1 they must never run and
// the pane must fail honest; with the explicit opt-in the same
// fakes run (harnesses cannot write /usr/bin). On a dev box with
// a real trusted nmcli/checkupdates the no-opt-in phase would use
// the real tool instead -- the runner script skips then.
// Run via tests/run-trusted-tools-test.sh.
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
    for (int i = 0; i < 100 && !pred(); ++i) {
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
        "glass-settings-trusted-tools-test");
    const QString markers =
        qEnvironmentVariable("TRUSTED_TEST_MARKERS");
    SettingsBackend backend;
    QCoreApplication::processEvents();

    // Phase 1: no harness opt-in. The PATH shadows must not run;
    // the Wi-Fi password must go nowhere and both panes must say
    // the tool was not found in a trusted system directory.
    qunsetenv("GLASS_SETTINGS_TEST_HARNESS");
    backend.connectWifi(QStringLiteral("TestNet"),
                        QStringLiteral("secret123"));
    check(waitFor([&] {
              return !backend.wifiBusy()
                  && backend.wifiError().contains(
                         QStringLiteral("trusted system"));
          }),
          "no harness flag: nmcli shadow refused, honest error ("
              + backend.wifiError() + ")");
    check(!QFile::exists(markers + "/nmcli-ran"),
          "no harness flag: shadow nmcli never executed");
    check(!QFile::exists(markers + "/nmcli-secret"),
          "no harness flag: Wi-Fi password reached no shadow");
    backend.checkSystemUpdates();
    check(waitFor([&] {
              return !backend.systemUpdateBusy()
                  && backend.systemUpdateStatus().contains(
                         QStringLiteral("trusted system"));
          }),
          "no harness flag: checkupdates/pacman shadow refused ("
              + backend.systemUpdateStatus() + ")");
    check(!QFile::exists(markers + "/checkupdates-ran")
              && !QFile::exists(markers + "/pacman-ran"),
          "no harness flag: shadow update tools never executed");
    check(backend.systemUpdates().isEmpty(),
          "no harness flag: no spoofed updates listed");
    // Extended list (Dec 20 keepalive): systemctl is privileged
    // (unit enable/disable) and was PATH-resolved. The shadow
    // must not run without the flag (a real trusted systemctl
    // may legitimately run instead -- marker absence is the
    // proof either way).
    backend.setPreventSleep(true);
    check(waitFor([&] { return !backend.wiredBusy(); }),
          "no harness flag: prevent-sleep settles");
    check(!QFile::exists(markers + "/systemctl-ran"),
          "no harness flag: shadow systemctl never executed");

    // Phase 2: explicit harness opt-in -- the temp-dir fakes are
    // the trustedExe exception and must work end to end.
    qputenv("GLASS_SETTINGS_TEST_HARNESS", "1");
    backend.refreshWifi(false);
    check(waitFor([&] {
              return !backend.wifiBusy() && backend.wifiEnabled()
                  && backend.wifiNetworks().size() == 1;
          }),
          "harness flag: fake nmcli lists one network");
    backend.connectWifi(QStringLiteral("TestNet"),
                        QStringLiteral("secret123"));
    check(waitFor([&] {
              QFile f(markers + "/nmcli-secret");
              return f.open(QIODevice::ReadOnly)
                  && QString::fromUtf8(f.readAll())
                         .contains(QStringLiteral("secret123"));
          }),
          "harness flag: password reaches fake nmcli on stdin");
    backend.checkSystemUpdates();
    check(waitFor([&] {
              return !backend.systemUpdateBusy()
                  && backend.systemUpdates().size() == 1;
          }),
          "harness flag: fake checkupdates lists one update ("
              + backend.systemUpdateStatus() + ")");

    // With the flag the temp-dir fake systemctl wins even over
    // a real /usr/bin/systemctl (harness precedence), so the
    // unit flow is exercised end to end.
    backend.setPreventSleep(true);
    check(waitFor([&] {
              return !backend.wiredBusy()
                  && QFile::exists(markers + "/systemctl-ran");
          }),
          "harness flag: fake systemctl runs prevent-sleep flow");

    // Phase 3: checkupdates exit 2 = up to date, NOT a failure.
    // Regression: the pane searched the error text for "exit 2",
    // which run() never produces, so an up-to-date system always
    // showed "Update check failed" (Pratik VM, Dec 20).
    { QFile f(markers + "/checkupdates-none");
      f.open(QIODevice::WriteOnly); }
    backend.checkSystemUpdates();
    check(waitFor([&] {
              return !backend.systemUpdateBusy()
                  && backend.systemUpdates().isEmpty()
                  && backend.systemUpdateStatus().contains(
                         QStringLiteral("up to date"));
          }),
          "checkupdates exit 2 reads up to date, not failed ("
              + backend.systemUpdateStatus() + ")");

    // Phase 4 (security batch27): pacman -Qu also exits 1 on a
    // real error (missing/corrupt sync DB), with the reason on
    // stderr. Exit-1-with-error-text must read "failed", never
    // "up to date" hiding security updates. checkupdates fails
    // first (exit 1 + stderr), then the pacman fallback errors
    // the same way.
    QFile::remove(markers + "/checkupdates-none");
    { QFile f(markers + "/update-tools-error");
      f.open(QIODevice::WriteOnly); }
    backend.checkSystemUpdates();
    check(waitFor([&] {
              return !backend.systemUpdateBusy()
                  && backend.systemUpdateStatus().contains(
                         QStringLiteral("failed"))
                  && !backend.systemUpdateStatus().contains(
                         QStringLiteral("up to date"));
          }),
          "pacman exit 1 with error text reads failed, not "
          "up to date (" + backend.systemUpdateStatus() + ")");
    check(backend.systemUpdates().isEmpty(),
          "errored update check lists no invented updates");

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
