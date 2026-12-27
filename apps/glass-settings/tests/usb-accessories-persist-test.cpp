// Backend harness: security batch1120. "Allow accessories
// to connect: Deny" (and Lockdown's USB half) wrote only the
// runtime sysfs authorized_default, which the kernel resets
// to 1 at boot -- so Deny/Lockdown silently stopped holding
// new USB accessories unauthorised after a restart, while
// the stealth half of Lockdown was persisted. Deny must
// also install a udev rule reapplying authorized_default=0
// when each root hub appears; Allow must remove it. Fixture
// sys/etc roots + pkexec-exec runner stub; run via
// tests/run-usb-accessories-persist-test.sh.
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
static void writeFile(const QString& path, const QString& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(data.toUtf8());
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName(
        "glass-settings-usb-accessories-persist-test");
    const QString sys =
        qEnvironmentVariable("GLASS_SETTINGS_SYS_ROOT");
    const QString etc =
        qEnvironmentVariable("GLASS_SETTINGS_ETC_ROOT");
    const QString usb1 = sys
        + "/bus/usb/devices/usb1/authorized_default";
    const QString usb2 = sys
        + "/bus/usb/devices/usb2/authorized_default";
    const QString rule = etc
        + "/udev/rules.d/99-vision-usb-accessories.rules";
    writeFile(usb1, "1\n");
    writeFile(usb2, "1\n");

    SettingsBackend b;
    b.refreshSecurityExtras();
    check(waitFor([&] {
              return b.usbAccessories() == QStringLiteral("Allow");
          }),
          "initial: reads Allow");

    // Deny: runtime sysfs 0 on every bus AND a persistence
    // rule, settled clean.
    b.setUsbAccessories(QStringLiteral("Deny"));
    check(waitFor([&] { return !b.wiredBusy(); }),
          "deny: settles");
    check(readFile(usb1).trimmed() == QStringLiteral("0")
              && readFile(usb2).trimmed() == QStringLiteral("0"),
          "deny: authorized_default=0 on both buses");
    check(b.usbAccessories() == QStringLiteral("Deny"),
          "deny: reads Deny");
    check(QFile::exists(rule),
          "deny: udev persistence rule installed");
    const QString ruleText = readFile(rule);
    check(ruleText.contains(
              QStringLiteral("ATTR{authorized_default}=\"0\""))
              && ruleText.contains(
                     QStringLiteral("KERNEL==\"usb*\"")),
          "deny: rule reapplies 0 to root hubs");
    check(b.wiredError().isEmpty(),
          "deny: no error (" + b.wiredError() + ")");

    // Simulated reboot: kernel resets authorized_default to
    // 1; the rule is what reapplies Deny at coldplug, so it
    // must still be there (udev application itself is the
    // VM check, not this harness).
    writeFile(usb1, "1\n");
    writeFile(usb2, "1\n");
    check(QFile::exists(rule),
          "reboot: persistence rule survives sysfs reset");

    // Allow: runtime back to 1 and the rule removed, so a
    // restart cannot resurrect Deny.
    b.setUsbAccessories(QStringLiteral("Allow"));
    check(waitFor([&] { return !b.wiredBusy(); }),
          "allow: settles");
    check(readFile(usb1).trimmed() == QStringLiteral("1")
              && readFile(usb2).trimmed() == QStringLiteral("1"),
          "allow: authorized_default=1 on both buses");
    check(b.usbAccessories() == QStringLiteral("Allow"),
          "allow: reads Allow");
    check(!QFile::exists(rule),
          "allow: persistence rule removed");
    check(b.wiredError().isEmpty(),
          "allow: no error (" + b.wiredError() + ")");

    // Unknown label: refused, nothing written.
    b.setUsbAccessories(QStringLiteral("Maybe"));
    check(waitFor([&] { return !b.wiredBusy(); }),
          "unknown: settles");
    check(!b.wiredError().isEmpty(),
          "unknown: error surfaced (" + b.wiredError() + ")");
    check(readFile(usb1).trimmed() == QStringLiteral("1")
              && !QFile::exists(rule),
          "unknown: sysfs and rule untouched");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
