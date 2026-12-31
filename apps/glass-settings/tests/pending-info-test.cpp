// Backend harness: former "Backend pending" info rows.
// Fixture trees via GLASS_SETTINGS_SYS_ROOT (UDC + DMI serial)
// and GLASS_SETTINGS_ETC_ROOT (/etc/passwd), temp
// XDG_CONFIG_HOME for the shared store, temp Documents for the
// proof of purchase, stub glass-passwords / kwalletmanager6
// binaries in PATH that drop marker files. Run via
// tests/run-pending-info-test.sh.
#include "personalinputbackend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include "awaitrefresh.h"
#include <QSettings>
#include <QSysInfo>
#include <QThread>
#include <cstdio>
#include <unistd.h>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static void writeFile(const QString& path, const QByteArray& data) {
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile f(path);
    f.open(QIODevice::WriteOnly);
    f.write(data);
}
static bool waitForFile(const QString& path) {
    for (int i = 0; i < 40; ++i) {
        if (QFile::exists(path)) return true;
        QThread::msleep(50);
    }
    return QFile::exists(path);
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName(
        "glass-settings-pending-info-test");
    const QString sys = qEnvironmentVariable(
        "GLASS_SETTINGS_SYS_ROOT");
    const QString etc = qEnvironmentVariable(
        "GLASS_SETTINGS_ETC_ROOT");
    const QString docs = qEnvironmentVariable(
        "PENDING_TEST_DOCUMENTS");
    const QString bin = qEnvironmentVariable("PENDING_TEST_BIN");
    const QString markers = qEnvironmentVariable(
        "PENDING_TEST_MARKERS");

    // Fixtures: DMI serial, passwd (me + 2 others + nobody +
    // a system account), no UDC dir, no proof of purchase.
    writeFile(sys + "/class/dmi/id/product_serial",
              "TESTSERIAL123\n");
    writeFile(etc + "/passwd",
              QString("me:x:%1:%1::/home/me:/bin/sh\n"
                      "alice:x:61000:61000::/home/alice:/bin/sh\n"
                      "bob:x:61001:61001::/home/bob:/bin/sh\n"
                      "nobody:x:65534:65534::/nonexistent:"
                      "/usr/sbin/nologin\n"
                      "daemon:x:1:1::/usr/sbin:/usr/sbin/nologin\n")
                  .arg(static_cast<uint>(::getuid()))
                  .toUtf8());

    // Firefox profile: passkey summary reads its WebAuthn
    // switch (absent pref = Firefox default on).
    writeFile(qEnvironmentVariable("HOME")
                  + "/.mozilla/firefox/abcd.default/prefs.js",
              "user_pref(\"browser.shell.checkDefaultBrowser\","
              " false);\n");

    PersonalInputBackend b(nullptr);

    // Target disk: no gadget controller -> unavailable, named
    // as such; present -> named, never claimed as sharing.
    check(b.targetDiskMode().contains("No USB gadget controller"),
          "target disk: absent UDC says unavailable");
    QDir().mkpath(sys + "/class/udc/dwc3.0.auto");
    check(awaitRefresh(b), "refresh delivered");
    check(b.targetDiskMode().contains("dwc3.0.auto"),
          "target disk: present UDC is named");
    check(b.targetDiskMode().contains("not configured")
              && b.targetDiskMode().contains("not shared"),
          "target disk: presence not claimed as working mode");
    QDir(sys + "/class/udc").removeRecursively();
    check(awaitRefresh(b), "refresh delivered");
    check(b.targetDiskMode().contains("No USB gadget controller"),
          "target disk: removed UDC reads absent again");

    // Warranty check/repair: no backend, hostname + serial,
    // proof state flips with the real file.
    check(b.warrantyCheck().contains("No Vision Care backend")
              && b.warrantyCheck().contains(
                     QSysInfo::machineHostName())
              && b.warrantyCheck().contains("TESTSERIAL123")
              && b.warrantyCheck().contains(
                     "no proof of purchase"),
          "warranty check: no backend + device + no proof");
    check(b.warrantyRepair().contains(
              "No Vision Care service network")
              && b.warrantyRepair().contains("TESTSERIAL123"),
          "warranty repair: no service network + serial");
    writeFile(docs + "/Vision Care/proof-of-purchase-test.txt",
              "receipt\n");
    check(awaitRefresh(b), "refresh delivered");
    check(b.warrantyCheck().contains(
              "proof-of-purchase-test.txt")
              && b.warrantyCheck().contains("not verified"),
          "warranty check: proof on file, cover not verified");
    check(b.warrantyRepair().contains(
              "proof-of-purchase-test.txt"),
          "warranty repair: proof named for the repairer");

    // AutoFill summary: row defaults, then shared-store edits
    // re-read exactly.
    check(b.autofillSummary().contains(
              "Manager: Glass Passwords")
              && b.autofillSummary().contains("passkeys on")
              && b.autofillSummary().contains("credit cards on")
              && b.autofillSummary().contains(
                     "verification codes: Delete after use"),
          "autofill summary: defaults");
    {
        QSettings shared(QStringLiteral("GlassOS"),
                         QStringLiteral("glass-ui"));
        shared.setValue("customize/autofill-manager",
                        "System keyring");
        // Credit cards read the browser profiles now, not the
        // shared store: no Chromium profile and no card pref
        // in Firefox user.js yet... the Firefox profile above
        // has no card pref, so cards read on; passkeys read
        // the Firefox WebAuthn switch, set off below through
        // the real setter.
        shared.setValue("customize/autofill-cards", true);
        shared.setValue("customize/autofill-codes", "Keep");
        shared.sync();
    }
    b.setAutofillPasskeys(false);
    check(awaitRefresh(b), "refresh delivered");
    check(b.autofillSummary().contains("Manager: System keyring")
              && b.autofillSummary().contains("passkeys off")
              && b.autofillSummary().contains("credit cards on")
              && b.autofillSummary().contains(
                     "verification codes: Keep"),
          "autofill summary: shared-store edits re-read");

    // Open Passwords respects the manager picker.
    b.openPasswordManager(); // System keyring, stub present
    check(waitForFile(markers + "/kwalletmanager6"),
          "open passwords: system keyring opens kwalletmanager");
    check(b.error().isEmpty(),
          "open passwords: system keyring no error");
    {
        QSettings shared(QStringLiteral("GlassOS"),
                         QStringLiteral("glass-ui"));
        shared.setValue("customize/autofill-manager",
                        "Glass Passwords");
        shared.sync();
    }
    QFile::remove(markers + "/kwalletmanager6");
    b.openPasswordManager(); // Glass stub present
    check(waitForFile(markers + "/glass-passwords"),
          "open passwords: Glass Passwords opens glass-passwords");
    check(!QFile::exists(markers + "/kwalletmanager6"),
          "open passwords: no keyring fallback when Glass chosen");
    QFile::remove(bin + "/glass-passwords");
    QFile::remove(markers + "/glass-passwords");
    b.openPasswordManager(); // Glass chosen, binary absent
    check(b.error().contains("glass-passwords is not installed"),
          "open passwords: absent Glass binary fails honestly");
    check(!QFile::exists(markers + "/kwalletmanager6"),
          "open passwords: absent Glass does not fall back");
    {
        QSettings shared(QStringLiteral("GlassOS"),
                         QStringLiteral("glass-ui"));
        shared.setValue("customize/autofill-manager", "Bogus");
        shared.sync();
    }
    b.openPasswordManager();
    check(b.error().contains("Bogus"),
          "open passwords: unknown manager fails honestly");

    // Share passwords: per-user, other accounts counted.
    check(awaitRefresh(b), "refresh delivered");
    check(b.passwordSharing().contains("Per-user vault")
              && b.passwordSharing().contains("not shared")
              && b.passwordSharing().contains(
                     "2 other local user account(s)"),
          "sharing: per-user + 2 others counted");
    QFile::remove(etc + "/passwd");
    check(awaitRefresh(b), "refresh delivered");
    check(b.passwordSharing().contains("could not be read"),
          "sharing: unreadable passwd stated");

    // Accessibility Shortcut: Search action; menu-bar icon
    // only when that row is on. No power-key claim anywhere.
    check(b.accessibilityShortcut().contains(
              "Search › Open Accessibility Shortcuts")
              && b.accessibilityShortcut().contains(
                     "menu-bar icon is off"),
          "a11y shortcut: Search route, icon off by default");
    {
        QSettings shared(QStringLiteral("GlassOS"),
                         QStringLiteral("glass-ui"));
        shared.setValue(
            "customize/menu-bar-accessibility-shortcuts", true);
        shared.sync();
    }
    check(awaitRefresh(b), "refresh delivered");
    check(b.accessibilityShortcut().contains(
              "Menu-bar Accessibility icon"),
          "a11y shortcut: menu-bar icon when enabled");
    check(!b.accessibilityShortcut().contains("power")
              && !b.accessibilityShortcut().contains("F5"),
          "a11y shortcut: no unimplemented binding claimed");

    // Headphone accommodations + Screen Time share: real
    // backends, off by default in a fresh home; enabling
    // Screen Time without kdeconnect-cli (absent in the
    // harness PATH) fails honestly and stays off.
    check(!b.headphoneAccommodations(),
          "headphone EQ: off without the PipeWire conf");
    check(!b.screenTimeShare(),
          "screen time share: off without the timer");
    b.setScreenTimeShare(true);
    check(!b.screenTimeShare() && !b.error().isEmpty(),
          "screen time share: no kdeconnect-cli = honest error");

    // Hot Corners > Require modifier key: while on, corner
    // rows read/write the parked shared-store labels (kwinrc
    // holds None, the shell fires with Option held); while
    // off they read/write kwinrc directly again.
    {
        const QString cfg = qEnvironmentVariable(
            "XDG_CONFIG_HOME");
        writeFile(cfg + "/kwinrc",
                  "[ElectricBorders]\nTopLeft=None\n"
                  "TopRight=None\nBottomLeft=None\n"
                  "BottomRight=None\n");
        QSettings shared(QStringLiteral("GlassOS"),
                         QStringLiteral("glass-ui"));
        shared.setValue(
            "customize/hot-corners-require-modifier-key", true);
        shared.setValue("customize/hot-corners-saved-TopLeft",
                        "Overview");
        shared.sync();
    }
    check(awaitRefresh(b), "refresh delivered");
    check(b.hotCornerTopLeft() == "Mission Control",
          "hot corner: parked label shown while modifier on");
    b.setHotCorner("topRight", "Lock Screen");
    check(b.error().isEmpty()
              && b.hotCornerTopRight() == "Lock Screen",
          "hot corner: set while parked re-reads label");
    {
        QSettings shared(QStringLiteral("GlassOS"),
                         QStringLiteral("glass-ui"));
        check(shared.value("customize/hot-corners-saved-"
                           "TopRight").toString()
                  == "LockScreen",
              "hot corner: parked value written to shared store");
        QFile kwin(qEnvironmentVariable("XDG_CONFIG_HOME")
                   + "/kwinrc");
        check(kwin.open(QIODevice::ReadOnly)
                  && QString::fromUtf8(kwin.readAll())
                         .contains("TopRight=None"),
              "hot corner: kwinrc stays parked at None");
        shared.setValue(
            "customize/hot-corners-require-modifier-key",
            false);
        shared.sync();
    }
    b.setHotCorner("bottomLeft", "Desktop");
    check(b.error().isEmpty()
              && b.hotCornerBottomLeft() == "Desktop",
          "hot corner: direct kwinrc write when modifier off");

    std::printf("%d/%d checks passed\n", checks - failures,
                checks);
    return failures == 0 ? 0 : 1;
}
