// Backend harness: KDE Connect plugin rows (Shared clipboard /
// Notifications from phone / Handoff). Real per-device config
// files in a temp XDG_CONFIG_HOME (runner sets it), real backend:
// no paired device fails honestly, absent plugin keys default on,
// toggles write every paired device and preserve other keys, the
// aggregate reads on when any device has the plugin on, a
// certificate-only device counts as paired, non-device folders are
// ignored, and the daemon restart is attempted only while
// kdeconnectd is running (pgrep/systemctl are runner stubs).
// Run via tests/run-kdeconnect-test.sh.
#include "personalinputbackend.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QGuiApplication>
#include "awaitrefresh.h"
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
static bool writeFile(const QString& path, const QString& text) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    return f.open(QIODevice::WriteOnly)
        && f.write(text.toUtf8()) >= 0;
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName("glass-settings-kdeconnect-test");
    const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString kde = cfg + QStringLiteral("/kdeconnect");
    const QString dev1 = kde + QStringLiteral("/device-one");
    const QString dev2 = kde + QStringLiteral("/device-two");
    const QString cfg1 = dev1 + QStringLiteral("/config");
    const QString cfg2 = dev2 + QStringLiteral("/config");
    // Runner stubs: systemctl appends its args here; the pgrep
    // stub reports kdeconnectd only while this flag file exists.
    const QString systemctlLog =
        qEnvironmentVariable("KDECONNECT_TEST_SYSTEMCTL_LOG");
    const QString runningFlag =
        qEnvironmentVariable("KDECONNECT_TEST_RUNNING_FLAG");

    PersonalInputBackend b(nullptr);

    // No paired devices: reads off, setters fail naming pairing.
    check(!b.sharedClipboard() && !b.phoneNotifications()
              && !b.handoffShare(),
          "no devices: all three read off");
    b.setSharedClipboard(true);
    check(!b.error().isEmpty()
              && b.error().contains(QStringLiteral("KDE Connect"))
              && b.error().contains(QStringLiteral("Pair")),
          "no devices: setSharedClipboard fails naming pairing");
    check(!b.sharedClipboard(),
          "no devices: still off after failed toggle");
    b.setHandoffShare(true);
    check(!b.error().isEmpty() && !b.handoffShare(),
          "no devices: setHandoffShare fails, stays off");

    // One paired device, plugin keys absent: KDE Connect default
    // is enabled, so all three read on. A folder without config
    // or certificate is not a device and must be ignored.
    check(writeFile(cfg1,
                    QStringLiteral("[General]\nname=Pixel\n"
                                   "[Plugins]\n"
                                   "kdeconnect_smsEnabled=false\n"
                                   "[Other]\nkeep=me\n")),
          "fixture: device-one config written");
    QDir().mkpath(kde + QStringLiteral("/not-a-device"));
    check(awaitRefresh(b), "refresh delivered");
    check(b.sharedClipboard() && b.phoneNotifications()
              && b.handoffShare(),
          "absent plugin keys default on");

    // Toggle each plugin off, then on; other keys preserved.
    b.setSharedClipboard(false);
    check(b.error().isEmpty() && !b.sharedClipboard()
              && b.status().contains(QStringLiteral("1 paired")),
          "clipboard off: aggregate off, status names 1 device");
    check(readFile(cfg1).contains(
              QStringLiteral("kdeconnect_clipboardEnabled=false")),
          "clipboard off: key written false");
    check(!QFile::exists(kde
                         + QStringLiteral("/not-a-device/config")),
          "non-device folder untouched");
    b.setPhoneNotifications(false);
    check(b.error().isEmpty() && !b.phoneNotifications()
              && readFile(cfg1).contains(QStringLiteral(
                     "kdeconnect_notificationsEnabled=false")),
          "notifications off: written + aggregate off");
    b.setHandoffShare(false);
    check(b.error().isEmpty() && !b.handoffShare()
              && readFile(cfg1).contains(
                     QStringLiteral("kdeconnect_shareEnabled=false")),
          "share off: written + aggregate off");
    const QString afterOff = readFile(cfg1);
    check(afterOff.contains(QStringLiteral("name=Pixel"))
              && afterOff.contains(
                     QStringLiteral("kdeconnect_smsEnabled=false"))
              && afterOff.contains(QStringLiteral("keep=me")),
          "other config keys preserved");
    b.setSharedClipboard(true);
    b.setPhoneNotifications(true);
    b.setHandoffShare(true);
    check(b.error().isEmpty() && b.sharedClipboard()
              && b.phoneNotifications() && b.handoffShare()
              && readFile(cfg1).contains(QStringLiteral(
                     "kdeconnect_clipboardEnabled=true"))
              && readFile(cfg1).contains(QStringLiteral(
                     "kdeconnect_notificationsEnabled=true"))
              && readFile(cfg1).contains(
                     QStringLiteral("kdeconnect_shareEnabled=true")),
          "all three back on: keys written true");

    // Second device paired by certificate only (no config yet):
    // absent keys default on, so it alone keeps the aggregate on
    // once device-one is switched off by hand.
    check(writeFile(dev2 + QStringLiteral("/certificate.pem"),
                    QStringLiteral("fixture\n")),
          "fixture: device-two certificate written");
    check(writeFile(cfg1,
                    QStringLiteral("[General]\nname=Pixel\n"
                                   "[Plugins]\n"
                                   "kdeconnect_clipboardEnabled=false\n"
                                   "kdeconnect_notificationsEnabled=false\n"
                                   "kdeconnect_shareEnabled=false\n")),
          "fixture: device-one all off by hand");
    check(awaitRefresh(b), "refresh delivered");
    check(b.sharedClipboard() && b.phoneNotifications()
              && b.handoffShare(),
          "aggregate: certificate-only device defaults on");

    // A toggle writes every paired device (creating device-two's
    // config) and the status names both.
    b.setSharedClipboard(false);
    check(b.error().isEmpty() && !b.sharedClipboard()
              && b.status().contains(QStringLiteral("2 paired")),
          "clipboard off for 2 devices: aggregate off, status 2");
    check(readFile(cfg2).contains(
              QStringLiteral("kdeconnect_clipboardEnabled=false")),
          "certificate-only device got a config with the key");

    // Aggregate across two devices: one on is enough.
    check(writeFile(cfg1,
                    QStringLiteral("[Plugins]\n"
                                   "kdeconnect_clipboardEnabled=true\n")),
          "fixture: device-one clipboard on, device-two off");
    check(awaitRefresh(b), "refresh delivered");
    check(b.sharedClipboard(),
          "aggregate: any device on reads on");
    b.setSharedClipboard(true);
    check(b.error().isEmpty()
              && readFile(cfg2).contains(QStringLiteral(
                     "kdeconnect_clipboardEnabled=true")),
          "toggle on writes the off device too");

    // Daemon restart: only attempted while kdeconnectd runs.
    QFile::remove(systemctlLog);
    QFile::remove(runningFlag);
    b.setPhoneNotifications(true);
    check(!readFile(systemctlLog).contains(
              QStringLiteral("restart")),
          "daemon not running: no restart attempted");
    check(writeFile(runningFlag, QStringLiteral("1\n")),
          "fixture: kdeconnectd-running flag set");
    QFile::remove(systemctlLog);
    b.setPhoneNotifications(false);
    check(b.error().isEmpty() && !b.phoneNotifications()
              && readFile(systemctlLog).contains(QStringLiteral(
                     "restart app-org.kde.kdeconnect.daemon"
                     "@autostart.service")),
          "daemon running: restart of the autostart unit attempted");
    QFile::remove(runningFlag);

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
