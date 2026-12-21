// Backend harness: pending-reduction pass rows (live captions,
// head pointer, browser credit-card AutoFill, backup exclude
// folders detection, diagnostics report timer, family location
// sharing, Contacts/Reminders/Notes account checks). Fixture
// trees + stub tools via tests/run-pending-wired-test.sh:
// systemctl is a stateful per-unit stub, whisper-cli/parec/
// pactl/notify-send/eviacam/vdirsyncer/secret-tool are stubs
// the harness removes to prove honest absent-tool failures,
// pkexec execs its arguments against the fixture var root, and
// geoclue-where-am-i prints a fixed fix.
#include "personalinputbackend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <cstdio>
#include <pwd.h>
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
static QString readFile(const QString& path) {
    QFile f(path);
    return f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()) : QString();
}
static void restoreStub(const QString& path) {
    writeFile(path, "#!/bin/sh\nexit 0\n");
    QFile::setPermissions(path, QFileDevice::ReadOwner
        | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName(
        "glass-settings-pending-wired-test");
    const QString home = qEnvironmentVariable("HOME");
    const QString cfg = qEnvironmentVariable("XDG_CONFIG_HOME");
    const QString bin = qEnvironmentVariable("PENDING_TEST_BIN");
    const QString var = qEnvironmentVariable(
        "GLASS_SETTINGS_VAR_ROOT");
    // Family dir identity is the uid's passwd name, never $USER
    // (the harness exports USER=tester to prove it is ignored).
    QString famUser;
    if (const passwd* pw = getpwuid(getuid());
        pw && pw->pw_name && pw->pw_name[0])
        famUser = QString::fromUtf8(pw->pw_name);
    if (famUser.isEmpty())
        famUser = QStringLiteral("uid%1").arg(
            static_cast<uint>(::getuid()));
    famUser.replace(QRegularExpression(
        QStringLiteral("[^A-Za-z0-9._-]")), QStringLiteral("-"));
    const QString docs = home + QStringLiteral("/Documents");

    // Fixtures: whisper model, Firefox + Chromium profiles
    // (no explicit card pref = browser default on), a camera,
    // and /proc/mounts with root + two subvolumes.
    writeFile(home + "/.local/share/whisper/ggml-tiny.bin", "x");
    writeFile(home + "/.mozilla/firefox/abcd.default/prefs.js",
              "user_pref(\"browser.shell.checkDefaultBrowser\","
              " false);\n");
    writeFile(home + "/.config/chromium/Default/Preferences",
              "{\"autofill\":{\"profile_enabled\":true}}");
    writeFile(qEnvironmentVariable("GLASS_SETTINGS_DEV_ROOT")
                  + "/video0", "");
    writeFile(qEnvironmentVariable("GLASS_SETTINGS_PROC_ROOT")
                  + "/mounts",
              "/dev/sda2 / btrfs rw,subvol=/@ 0 0\n"
              "/dev/sda2 /home btrfs rw,subvol=/@home 0 0\n"
              "/dev/sda2 /var/log btrfs rw,subvol=/@log 0 0\n"
              "tmpfs /run tmpfs rw 0 0\n");

    PersonalInputBackend b;

    // Fresh state + exclude-folders detection.
    check(!b.liveCaptions() && !b.headPointer()
              && !b.diagnosticsReport()
              && !b.familyLocationSharing(),
          "fresh: captions/head/diagnostics/family off");
    check(b.autofillCards(),
          "cards: browser default reads on");
    check(b.backupExcludeFolders().contains("/home")
              && b.backupExcludeFolders().contains("/var/log")
              && !b.backupExcludeFolders().contains("whole root"),
          "exclude folders: subvolumes listed from mounts");

    // Credit cards: both browser profiles written + re-read.
    b.setAutofillCards(false);
    check(!b.autofillCards() && b.error().isEmpty(),
          "cards off: reads off");
    check(readFile(home
              + "/.mozilla/firefox/abcd.default/user.js")
              .contains("creditCards.enabled\", false"),
          "cards off: Firefox user.js written");
    check(readFile(home + "/.config/chromium/Default/Preferences")
              .contains("\"credit_card_enabled\": false"),
          "cards off: Chromium Preferences written");
    check(b.autofillSummary().contains("credit cards off"),
          "cards off: summary follows browser state");
    b.setAutofillCards(true);
    check(b.autofillCards()
              && readFile(home
                     + "/.mozilla/firefox/abcd.default/user.js")
                     .contains("creditCards.enabled\", true"),
          "cards on: reads on, Firefox rewritten");
    // No profile at all: honest failure, nothing faked.
    QDir(home + "/.mozilla").rename(
        home + "/.mozilla", home + "/.mozilla-away");
    QDir(home + "/.config/chromium").rename(
        home + "/.config/chromium", home + "/.config/chromium-away");
    b.setAutofillCards(false);
    check(b.error().contains("No Firefox or Chromium profile"),
          "cards: no profile fails honestly");
    QDir(home + "/.mozilla-away").rename(
        home + "/.mozilla-away", home + "/.mozilla");
    QDir(home + "/.config/chromium-away").rename(
        home + "/.config/chromium-away", home + "/.config/chromium");
    b.refresh();
    check(b.autofillCards(), "cards: restored profiles read on");

    // Live captions: service + script, then honest absence.
    b.setLiveCaptions(true);
    check(b.liveCaptions() && b.error().isEmpty(),
          "captions on: reads on");
    check(readFile(cfg
              + "/systemd/user/glass-live-captions.service")
              .contains("glass-live-captions.sh"),
          "captions on: unit written");
    const QString captionScript = readFile(
        qEnvironmentVariable("XDG_DATA_HOME")
        + "/vision-os/glass-live-captions.sh");
    check(captionScript.contains("parec")
              || captionScript.contains(bin + "/parec"),
          "captions on: script records monitor with parec");
    check(captionScript.contains("ggml-tiny.bin"),
          "captions on: script uses the ggml model");
    b.setLiveCaptions(false);
    check(!b.liveCaptions()
              && !QFile::exists(cfg
                     + "/systemd/user/glass-live-captions.service"),
          "captions off: unit removed, reads off");
    QFile::remove(bin + "/whisper-cli");
    b.setLiveCaptions(true);
    check(!b.liveCaptions()
              && b.error().contains("whisper-cli"),
          "captions: no whisper-cli fails honestly");
    restoreStub(bin + "/whisper-cli");

    // Head pointer: autostart entry, then honest absence.
    b.setHeadPointer(true);
    check(b.headPointer()
              && QFile::exists(cfg
                     + "/autostart/org.glassos.head-pointer.desktop"),
          "head pointer on: autostart written");
    b.setHeadPointer(false);
    check(!b.headPointer()
              && !QFile::exists(cfg
                     + "/autostart/org.glassos.head-pointer.desktop"),
          "head pointer off: autostart removed");
    QFile::remove(bin + "/eviacam");
    b.setHeadPointer(true);
    check(!b.headPointer() && b.error().contains("eviacam"),
          "head pointer: no eviacam fails honestly");
    restoreStub(bin + "/eviacam");

    // Diagnostics: timer + first report written, kept on off.
    b.setDiagnosticsReport(true);
    check(b.diagnosticsReport() && b.error().isEmpty(),
          "diagnostics on: reads on");
    const QStringList reports = QDir(
        docs + "/Vision Diagnostics")
        .entryList({"diagnostics-*.txt"}, QDir::Files);
    check(reports.size() == 1
              && readFile(docs + "/Vision Diagnostics/"
                          + reports.first())
                     .contains("Vision diagnostics report"),
          "diagnostics on: first local report written");
    b.setDiagnosticsReport(false);
    check(!b.diagnosticsReport()
              && QDir(docs + "/Vision Diagnostics")
                     .entryList({"diagnostics-*.txt"},
                                QDir::Files).size() == 1,
          "diagnostics off: timer off, report kept");

    // Family location: shared dir + file for local accounts.
    b.setFamilyLocationSharing(true);
    const QString sharedFile =
        var + "/lib/vision/family/" + famUser + "/location.json";
    check(b.familyLocationSharing() && b.error().isEmpty(),
          "family location on: reads on");
    check(readFile(sharedFile).contains("\"latitude\": 18.52"),
          "family location on: GeoClue fix in shared file");
    b.setFamilyLocationSharing(false);
    check(!b.familyLocationSharing()
              && !QFile::exists(sharedFile),
          "family location off: shared file removed");

    // Family location OFF stop honesty (backend batch70):
    // disable --now / daemon-reload results were ignored and
    // the unit files deleted, so the toggle re-read off and
    // claimed the shared file removed while the loaded timer
    // could keep running and recreating it. Swap in failing
    // systemctl stubs; persisted off (units gone) must stay,
    // but the stop must read as unconfirmed, never clean.
    auto installSystemctl = [&](const QByteArray& script) {
        writeFile(bin + "/systemctl", script);
        QFile::setPermissions(bin + "/systemctl",
            QFileDevice::ReadOwner | QFileDevice::WriteOwner
                | QFileDevice::ExeOwner);
    };
    const QByteArray goodSystemctl =
        "#!/bin/sh\nverb=\"\"; unit=\"\"\n"
        "for a in \"$@\"; do case \"$a\" in --user|--now) ;; *) "
        "if [ -z \"$verb\" ]; then verb=$a; else unit=$a; fi ;; "
        "esac; done\n"
        "case \"$verb\" in\n"
        "  is-enabled) if [ -f \"" + bin.toUtf8()
        + "/../enabled/$unit\" ]; then echo enabled; exit 0;"
          " else echo disabled; exit 1; fi ;;\n"
        "  is-active) echo inactive; exit 3 ;;\n"
        "  enable) touch \"" + bin.toUtf8()
        + "/../enabled/$unit\" ;;\n"
        "  disable) rm -f \"" + bin.toUtf8()
        + "/../enabled/$unit\" ;;\n"
        "esac\nexit 0\n";
    // disable fails, timer still active.
    b.setFamilyLocationSharing(true);
    installSystemctl(
        "#!/bin/sh\ncase \"$2\" in\n"
        "  disable) echo boom >&2; exit 1 ;;\n"
        "  is-active) echo active; exit 0 ;;\n"
        "  is-enabled) echo enabled; exit 0 ;;\n"
        "esac\nexit 0\n");
    b.setFamilyLocationSharing(false);
    check(!b.familyLocationSharing()
              && b.error().contains("could not be confirmed")
              && b.error().contains("may keep sharing")
              && !b.status().contains("file was removed"),
          "family off stop-fail: nonzero disable is honest ("
              + b.error() + ")");
    // disable+reload succeed but timer still reads active.
    installSystemctl(goodSystemctl);
    b.setFamilyLocationSharing(true);
    installSystemctl(
        "#!/bin/sh\ncase \"$2\" in\n"
        "  is-active) echo active; exit 0 ;;\n"
        "  is-enabled) echo enabled; exit 0 ;;\n"
        "esac\nexit 0\n");
    b.setFamilyLocationSharing(false);
    check(b.error().contains("could not be confirmed")
              && b.error().contains("may keep sharing"),
          "family off still-active: honest (" + b.error() + ")");
    // daemon-reload fails after a clean disable.
    installSystemctl(goodSystemctl);
    b.setFamilyLocationSharing(true);
    installSystemctl(
        "#!/bin/sh\ncase \"$2\" in\n"
        "  daemon-reload) echo boom >&2; exit 1 ;;\n"
        "  is-active) echo inactive; exit 3 ;;\n"
        "  is-enabled) echo disabled; exit 1 ;;\n"
        "esac\nexit 0\n");
    b.setFamilyLocationSharing(false);
    check(b.error().contains("could not be confirmed"),
          "family off reload-fail: honest (" + b.error() + ")");
    // disable hangs: bounded wait, killed, honest.
    installSystemctl(goodSystemctl);
    b.setFamilyLocationSharing(true);
    installSystemctl(
        "#!/bin/sh\ncase \"$2\" in\n"
        "  disable) sleep 30 ;;\n"
        "  is-active) echo inactive; exit 3 ;;\n"
        "  is-enabled) echo enabled; exit 0 ;;\n"
        "esac\nexit 0\n");
    b.setFamilyLocationSharing(false);
    check(b.error().contains("could not be confirmed"),
          "family off stop-hang: timed-out disable is honest ("
              + b.error() + ")");
    installSystemctl(goodSystemctl);
    // Clean off still clean after the failures above.
    b.setFamilyLocationSharing(true);
    b.setFamilyLocationSharing(false);
    check(!b.familyLocationSharing() && b.error().isEmpty()
              && !QFile::exists(sharedFile),
          "family location off again: clean, file removed");

    // Account checks: absent vdirsyncer writes nothing.
    const QString davConfig = cfg + "/vdirsyncer/config";
    QFile::remove(bin + "/vdirsyncer");
    b.addInternetAccount("Calendar (CalDAV)", "me@example.com",
                         "dav.example.com", false, false,
                         true, false, false);
    check(b.error().contains("vdirsyncer")
              && !QFile::exists(davConfig),
          "contacts: no vdirsyncer fails, nothing written");
    restoreStub(bin + "/vdirsyncer");
    // Contacts with the Mail provider is refused up front.
    b.addInternetAccount("Mail (IMAP)", "me@example.com",
                         "imap.example.com", false, false,
                         true, false, false);
    check(b.error().contains("Calendar (CalDAV) provider")
              && !QFile::exists(davConfig),
          "contacts: Mail provider refused, nothing written");
    // Contacts + Reminders + Notes on the DAV provider.
    b.addInternetAccount("Calendar (CalDAV)", "me@example.com",
                         "dav.example.com", false, false,
                         true, true, true);
    check(b.error().isEmpty(), "DAV account: no error");
    const QString config = readFile(davConfig);
    check(config.contains("[pair vision_contacts]")
              && config.contains("type = \"carddav\"")
              && config.contains("[pair vision_notes]")
              && config.contains("\"VJOURNAL\"")
              && config.contains("secret-tool"),
          "DAV account: vdirsyncer pairs written");
    check(readFile(cfg + "/systemd/user/glass-dav-sync.service")
              .contains("sync vision_contacts vision_notes"),
          "DAV account: hourly sync timer covers both pairs");
    check(b.status().contains("vdirsyncer discover"),
          "DAV account: status names first-run discovery");
    check(b.status().contains("VTODO")
              && b.status().contains("Glass Reminders does not"),
          "DAV account: reminders honesty in status");
    check(b.accountSummary().contains("Contacts sync")
              && b.accountSummary().contains("Calendar:"),
          "DAV account: summary lists calendar + contacts sync");
    // Re-adding updates our sections instead of duplicating.
    b.addInternetAccount("Calendar (CalDAV)", "me@example.com",
                         "dav.example.com", false, false,
                         true, false, false);
    check(readFile(davConfig).count("[pair vision_contacts]") == 1
              && readFile(davConfig).contains("[pair vision_notes]"),
          "DAV account: re-add replaces, keeps other pair");

    // Passkeys: Firefox WebAuthn switch written + re-read;
    // summary follows; Chromium-only fails honestly.
    check(b.autofillPasskeys(), "passkeys: Firefox default on");
    b.setAutofillPasskeys(false);
    check(!b.autofillPasskeys() && b.error().isEmpty()
              && readFile(home
                     + "/.mozilla/firefox/abcd.default/user.js")
                     .contains(
                         "security.webauth.webauthn\", false")
              && b.autofillSummary().contains("passkeys off"),
          "passkeys off: user.js written, summary follows");
    b.setAutofillPasskeys(true);
    check(b.autofillPasskeys()
              && readFile(home
                     + "/.mozilla/firefox/abcd.default/user.js")
                     .contains(
                         "security.webauth.webauthn\", true"),
          "passkeys on: reads on, Firefox rewritten");
    QDir(home + "/.mozilla").rename(
        home + "/.mozilla", home + "/.mozilla-away");
    b.setAutofillPasskeys(false);
    check(b.error().contains("No Firefox profile"),
          "passkeys: no Firefox profile fails honestly");
    QDir(home + "/.mozilla-away").rename(
        home + "/.mozilla-away", home + "/.mozilla");
    b.refresh();

    // Family purchase/subscription sharing: shared JSON
    // files other accounts (and Store) read; off removes.
    b.setFamilyPurchaseSharing(true);
    const QString purchasesFile =
        var + "/lib/vision/family/" + famUser + "/purchases.json";
    check(b.familyPurchaseSharing() && b.error().isEmpty()
              && readFile(purchasesFile)
                     .contains("org.example.App"),
          "purchase sharing on: app library shared (" + b.error() + ")");
    b.setFamilySubscriptionSharing(true);
    const QString subsFile =
        var + "/lib/vision/family/" + famUser + "/subscriptions.json";
    check(b.familySubscriptionSharing() && b.error().isEmpty()
              && readFile(subsFile).contains("flathub"),
          "subscription sharing on: remotes shared (" + b.error() + ")");
    b.setFamilyPurchaseSharing(false);
    b.setFamilySubscriptionSharing(false);
    check(!b.familyPurchaseSharing()
              && !b.familySubscriptionSharing()
              && !QFile::exists(purchasesFile)
              && !QFile::exists(subsFile),
          "family sharing off: shared files removed");
    // Remaining user-unit OFF honesty (backend batch71):
    // diagnostics / live-captions / family purchase sharing
    // ignored disable+reload exactly like family location
    // did before batch70, so OFF read clean while the loaded
    // timer/service could keep reporting/captioning/sharing.
    installSystemctl(goodSystemctl);
    b.setDiagnosticsReport(true);
    installSystemctl(
        "#!/bin/sh\ncase \"$2\" in\n"
        "  disable) echo boom >&2; exit 1 ;;\n"
        "  is-active) echo active; exit 0 ;;\n"
        "  is-enabled) echo enabled; exit 0 ;;\n"
        "esac\nexit 0\n");
    b.setDiagnosticsReport(false);
    check(!b.diagnosticsReport()
              && b.error().contains("could not be confirmed")
              && b.error().contains("may keep")
              && !b.status().contains("reports off"),
          "diagnostics off stop-fail: nonzero disable is honest ("
              + b.error() + ")");
    installSystemctl(goodSystemctl);
    b.setLiveCaptions(true);
    installSystemctl(
        "#!/bin/sh\ncase \"$2\" in\n"
        "  is-active) echo active; exit 0 ;;\n"
        "  is-enabled) echo enabled; exit 0 ;;\n"
        "esac\nexit 0\n");
    b.setLiveCaptions(false);
    check(!b.liveCaptions()
              && b.error().contains("could not be confirmed")
              && b.error().contains("may keep")
              && b.status() != "Live captions off.",
          "captions off still-active: honest (" + b.error() + ")");
    installSystemctl(goodSystemctl);
    b.setFamilyPurchaseSharing(true);
    installSystemctl(
        "#!/bin/sh\ncase \"$2\" in\n"
        "  daemon-reload) echo boom >&2; exit 1 ;;\n"
        "  is-active) echo inactive; exit 3 ;;\n"
        "  is-enabled) echo disabled; exit 1 ;;\n"
        "esac\nexit 0\n");
    b.setFamilyPurchaseSharing(false);
    check(!b.familyPurchaseSharing()
              && b.error().contains("could not be confirmed")
              && b.error().contains("may keep sharing")
              && !b.status().contains("sharing off"),
          "purchase off reload-fail: honest (" + b.error() + ")");
    installSystemctl(goodSystemctl);
    b.setDiagnosticsReport(true);
    installSystemctl(
        "#!/bin/sh\ncase \"$2\" in\n"
        "  disable) sleep 30 ;;\n"
        "  is-active) echo inactive; exit 3 ;;\n"
        "  is-enabled) echo enabled; exit 0 ;;\n"
        "esac\nexit 0\n");
    b.setDiagnosticsReport(false);
    check(b.error().contains("could not be confirmed"),
          "diagnostics off stop-hang: timed-out disable is honest ("
              + b.error() + ")");
    installSystemctl(goodSystemctl);
    b.setDiagnosticsReport(true);
    b.setDiagnosticsReport(false);
    b.setLiveCaptions(true);
    b.setLiveCaptions(false);
    b.setFamilyPurchaseSharing(true);
    b.setFamilyPurchaseSharing(false);
    check(!b.diagnosticsReport() && !b.liveCaptions()
              && !b.familyPurchaseSharing()
              && b.error().isEmpty()
              && !QFile::exists(purchasesFile),
          "batch71 off again: clean after failures");

    // pkexec system-timer OFF honesty (backend batch72): the
    // glass-backup "Manually" and glass-autotz off paths ran
    // `disable 2>/dev/null; rm; daemon-reload` as root, so
    // only the reload exit was checked -- a failed disable
    // (timer still loaded/active) or a failed rm read as
    // clean off once the timer file was gone. Persisted off
    // (files removed) must stay; the stop must be verified.
    const QString etc =
        qEnvironmentVariable("GLASS_SETTINGS_ETC_ROOT");
    const QString backupTimer =
        etc + "/systemd/system/glass-backup.timer";
    const QString autotzTimer =
        etc + "/systemd/system/glass-autotz.timer";
    const QString autotzService =
        etc + "/systemd/system/glass-autotz.service";
    const QString autotzScript = etc + "/vision/glass-autotz.sh";
    auto plantSystemTimers = [&] {
        writeFile(backupTimer,
                  "[Timer]\nOnCalendar=daily\n");
        writeFile(autotzTimer, "[Timer]\nOnBootSec=2min\n");
        writeFile(autotzService, "[Service]\nType=oneshot\n");
        writeFile(autotzScript, "#!/bin/sh\nexit 0\n");
        writeFile(bin + "/../enabled/glass-backup.timer", "");
        writeFile(bin + "/../enabled/glass-autotz.timer", "");
    };
    // Backup disable fails, timer still enabled/active.
    plantSystemTimers();
    installSystemctl(
        "#!/bin/sh\ncase \"$1\" in\n"
        "  disable) echo boom >&2; exit 1 ;;\n"
        "  is-active) echo active; exit 0 ;;\n"
        "  is-enabled) echo enabled; exit 0 ;;\n"
        "esac\nexit 0\n");
    b.setBackupAuto("Manually");
    check(b.backupAuto() == "Manually"
              && !QFile::exists(backupTimer)
              && b.error().contains("could not be confirmed")
              && b.error().contains("may still be taken")
              && !b.status().contains("snapshots are off"),
          "backup off stop-fail: nonzero disable is honest ("
              + b.error() + ")");
    // Autotz disable+reload succeed but timer still active.
    plantSystemTimers();
    installSystemctl(
        "#!/bin/sh\ncase \"$1\" in\n"
        "  is-active) echo active; exit 0 ;;\n"
        "  is-enabled) echo disabled; exit 1 ;;\n"
        "esac\nexit 0\n");
    b.setAutoTimeZone(false);
    check(!b.autoTimeZone()
              && !QFile::exists(autotzTimer)
              && b.error().contains("could not be confirmed")
              && b.error().contains("may keep changing")
              && !b.status().contains("time zone is off"),
          "autotz off still-active: honest (" + b.error() + ")");
    // Backup rm fails (timer path is a non-empty directory,
    // which rm -f cannot remove even as root): the path
    // stays, so persisted off is not real -- never clean.
    plantSystemTimers();
    installSystemctl(
        "#!/bin/sh\ncase \"$1\" in\n"
        "  is-active) echo inactive; exit 3 ;;\n"
        "  is-enabled) echo disabled; exit 1 ;;\n"
        "esac\nexit 0\n");
    QFile::remove(backupTimer);
    writeFile(backupTimer + "/child", "x");
    b.setBackupAuto("Manually");
    const bool timerPathStayed = QFile::exists(backupTimer);
    QDir(backupTimer).removeRecursively();
    check(timerPathStayed
              && b.error().contains("could not be confirmed")
              && !b.status().contains("snapshots are off"),
          "backup off rm-fail: honest (" + b.error() + ")");
    // Autotz daemon-reload fails after a clean disable.
    plantSystemTimers();
    installSystemctl(
        "#!/bin/sh\ncase \"$1\" in\n"
        "  daemon-reload) echo boom >&2; exit 1 ;;\n"
        "  is-active) echo inactive; exit 3 ;;\n"
        "  is-enabled) echo disabled; exit 1 ;;\n"
        "esac\nexit 0\n");
    b.setAutoTimeZone(false);
    check(b.error().contains("could not be confirmed")
              && b.error().contains("may keep changing"),
          "autotz off reload-fail: honest (" + b.error() + ")");
    // Clean off still clean for both after the failures.
    plantSystemTimers();
    installSystemctl(goodSystemctl);
    b.setBackupAuto("Manually");
    check(b.backupAuto() == "Manually" && b.error().isEmpty()
              && !QFile::exists(backupTimer),
          "backup off again: clean after failures ("
              + b.error() + ")");
    b.setAutoTimeZone(false);
    check(!b.autoTimeZone() && b.error().isEmpty()
              && !QFile::exists(autotzTimer)
              && !QFile::exists(autotzService)
              && !QFile::exists(autotzScript),
          "autotz off again: clean after failures ("
              + b.error() + ")");
    QFile::remove(bin + "/flatpak");
    b.setFamilyPurchaseSharing(true);
    check(!b.familyPurchaseSharing()
              && b.error().contains("Flatpak is not installed"),
          "purchase sharing: no flatpak fails honestly");

    // fn modifier: keyd managed config via pkexec stub.
    check(b.fnKeyAction() == "Function",
          "fn: fresh reads Function");
    b.setFnKeyAction("Control");
    const QString fnConf = qEnvironmentVariable(
        "GLASS_SETTINGS_ETC_ROOT") + "/keyd/vision-fn.conf";
    check(b.fnKeyAction() == "Control" && b.error().isEmpty()
              && readFile(fnConf).contains("fn = leftcontrol"),
          "fn Control: keyd config written");
    b.setFnKeyAction("No Action");
    check(b.fnKeyAction() == "No Action"
              && readFile(fnConf).contains("fn = noop"),
          "fn No Action: keyd noop written");
    b.setFnKeyAction("Function");
    check(b.fnKeyAction() == "Function"
              && !QFile::exists(fnConf),
          "fn Function: managed config removed");
    // Backend batch73: the fn remove path ran
    // `rm -f conf; systemctl is-active --quiet keyd &&
    // systemctl restart keyd || true`, so a failed rm or a
    // failed keyd restart (old mapping still live in the
    // running daemon) read as clean Function.
    b.setFnKeyAction("No Action");
    installSystemctl(
        "#!/bin/sh\ncase \"$1\" in\n"
        "  is-active) echo active; exit 0 ;;\n"
        "  restart) echo boom >&2; exit 1 ;;\n"
        "esac\nexit 0\n");
    b.setFnKeyAction("Function");
    check(!QFile::exists(fnConf)
              && b.error().contains(
                     "Removing the fn remap failed")
              && !b.status().contains("remap was removed"),
          "fn remove restart-fail: honest (" + b.error() + ")");
    installSystemctl(goodSystemctl);
    b.setFnKeyAction("No Action");
    check(b.fnKeyAction() == "No Action" && b.error().isEmpty(),
          "fn No Action again: clean after failure (" + b.error() + ")");
    QFile::remove(fnConf);
    writeFile(fnConf + "/child", "x");
    b.setFnKeyAction("Function");
    const bool fnConfStayed = QFile::exists(fnConf);
    QDir(fnConf).removeRecursively();
    check(fnConfStayed
              && b.error().contains(
                     "Removing the fn remap failed")
              && !b.status().contains("remap was removed"),
          "fn remove rm-fail: honest (" + b.error() + ")");
    QFile::remove(bin + "/keyd");
    b.setFnKeyAction("Control");
    check(b.fnKeyAction() == "Function"
              && b.error().contains("keyd is not installed"),
          "fn: no keyd fails honestly");

    std::printf("%d/%d checks passed\n", checks - failures,
                checks);
    return failures == 0 ? 0 : 1;
}
