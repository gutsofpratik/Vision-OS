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
#include <QProcess>
#include <QFile>
#include <QGuiApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QElapsedTimer>
#include <QThread>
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

    PersonalInputBackend b(nullptr);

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
    // refresh() is async by design (worker snapshot, queued
    // apply; the no-profile fail() above re-read cards as
    // off): pump the event loop until the snapshot lands
    // instead of asserting on the pre-refresh state.
    b.refresh();
    {
        QElapsedTimer wait;
        wait.start();
        while (!b.autofillCards() && wait.elapsed() < 10000) {
            app.processEvents();
            QThread::msleep(10);
        }
    }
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
        "  is-active) if [ -f \"" + bin.toUtf8()
        + "/../active/$unit\" ]; then echo active; exit 0;"
          " else echo inactive; exit 3; fi ;;\n"
        "  enable) mkdir -p \"" + bin.toUtf8()
        + "/../enabled\" \"" + bin.toUtf8()
        + "/../active\"; touch \"" + bin.toUtf8()
        + "/../enabled/$unit\" \"" + bin.toUtf8()
        + "/../active/$unit\" ;;\n"
        "  disable) rm -f \"" + bin.toUtf8()
        + "/../enabled/$unit\" \"" + bin.toUtf8()
        + "/../active/$unit\" ;;\n"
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

    // Batch109: script paths come from XDG_DATA_HOME/home,
    // which may contain spaces (and %/$ systemd would expand).
    // An unquoted ExecStart splits at the space, so the timer
    // service can never run while the first direct run succeeds
    // and the pane claims sharing/reporting on. Units must
    // carry the quoted, escaped path.
    {
        const QString spaced = home + "/My Data %$x";
        qputenv("XDG_DATA_HOME", spaced.toUtf8());
        auto escaped = [](QString v) {
            return v.replace("%", "%%").replace("$", "$$");
        };
        b.setFamilyLocationSharing(true);
        check(b.familyLocationSharing() && b.error().isEmpty()
              && readFile(cfg + "/systemd/user/"
                          "glass-family-location.service")
                     .contains("ExecStart=\""
                         + escaped(spaced
                             + "/vision-os/glass-family-location.sh")
                         + "\""),
              "family location spaced XDG: ExecStart quoted+escaped");
        b.setFamilyLocationSharing(false);
        b.setDiagnosticsReport(true);
        check(b.diagnosticsReport() && b.error().isEmpty()
              && readFile(cfg + "/systemd/user/"
                          "glass-diagnostics.service")
                     .contains("ExecStart=\""
                         + escaped(spaced
                             + "/vision-os/glass-diagnostics.sh")
                         + "\""),
              "diagnostics spaced XDG: ExecStart quoted+escaped");
        b.setDiagnosticsReport(false);
        qputenv("XDG_DATA_HOME",
                (cfg + "/../data").toUtf8());
    }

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
    // Removing the stub only proves absence when the box has
    // no system flatpak: trustedExe then falls through to the
    // trusted dirs, and a real flatpak there must share
    // honestly (backend107 box had /usr/bin/flatpak, this
    // check read that success as a failure). Assert the
    // exact branch the environment dictates, never either.
    bool systemFlatpak = false;
    for (const QString& dir :
         {QStringLiteral("/usr/local/sbin"),
          QStringLiteral("/usr/local/bin"),
          QStringLiteral("/usr/sbin"), QStringLiteral("/usr/bin"),
          QStringLiteral("/sbin"), QStringLiteral("/bin")})
        systemFlatpak = systemFlatpak
            || QFileInfo(dir + "/flatpak").isExecutable();
    b.setFamilyPurchaseSharing(true);
    if (systemFlatpak) {
        const bool shared = b.familyPurchaseSharing()
            && b.error().isEmpty()
            && QFile::exists(purchasesFile);
        b.setFamilyPurchaseSharing(false);
        check(shared && !b.familyPurchaseSharing(),
              "purchase sharing: system flatpak shares "
              "honestly (" + b.error() + ")");
    } else {
        check(!b.familyPurchaseSharing()
                  && b.error().contains(
                         "Flatpak is not installed"),
              "purchase sharing: no flatpak fails honestly");
    }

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
    { // pile batch80
    // Diagnostics ON honesty (backend batch80): the weekly
    // script ran bare systemctl/journalctl/coreutils under a
    // pinned PATH (/usr/local first), masked every section
    // failure behind a final echo (exit 0 even when no report
    // file was created), and ON settle re-read is-enabled
    // only -- a timer dying at once, or a first report that
    // never landed, read clean on. Tools are now trusted
    // absolute embedded, section failure exits nonzero, and
    // ON verifies the timer is-active.
    installSystemctl(goodSystemctl);
    b.setDiagnosticsReport(true);
    const QString diagScript = readFile(
        qEnvironmentVariable("XDG_DATA_HOME")
        + "/vision-os/glass-diagnostics.sh");
    check(diagScript.contains(bin + "/systemctl")
              && diagScript.contains(bin + "/journalctl")
              && !diagScript.contains("  systemctl --failed")
              && !diagScript.contains("  journalctl -p"),
          "diagnostics script: trusted systemctl/journalctl "
          "embedded, none bare");
    b.setDiagnosticsReport(false);
    // Timer enables but dies at once: honest, never clean.
    installSystemctl(
        "#!/bin/sh\ncase \"$2\" in\n"
        "  is-active) echo inactive; exit 3 ;;\n"
        "  is-enabled) echo enabled; exit 0 ;;\n"
        "esac\nexit 0\n");
    b.setDiagnosticsReport(true);
    check(b.error().contains("did not stay running"),
          "diagnostics on not-active: honest ("
              + b.error() + ")");
    // Failed-units section fails: the first report must not
    // read clean (script exit was masked by the final echo).
    installSystemctl(
        "#!/bin/sh\ncase \"$1\" in --failed) exit 1 ;; esac\n"
        "case \"$2\" in\n"
        "  --failed) exit 1 ;;\n"
        "  is-active) echo active; exit 0 ;;\n"
        "  is-enabled) echo enabled; exit 0 ;;\n"
        "esac\nexit 0\n");
    b.setDiagnosticsReport(true);
    check(b.error().contains("could not be written"),
          "diagnostics on report-fail: honest ("
              + b.error() + ")");
    installSystemctl(goodSystemctl);
    b.setDiagnosticsReport(true);
    check(b.diagnosticsReport() && b.error().isEmpty(),
          "diagnostics on again: clean after failures ("
              + b.error() + ")");
    b.setDiagnosticsReport(false);
    check(!b.diagnosticsReport() && b.error().isEmpty(),
          "diagnostics off again: clean");

    }
    { // pile batch81

    // Backend batch81: the backup-watch and warranty-remind
    // generated user scripts ran bare coreutils (mkdir/awk/
    // sort/mktemp/comm/tr/cp, ls/head/basename/sed/cut/date/
    // cat/dirname and a bare notify-send) under a pinned PATH
    // with /usr/local first, masked failures behind exit 0 /
    // unchecked seed runs, overwrote the seen-state even when
    // the notify failed (deletion notice lost), marked the
    // warranty year reminded before notifying (notice lost),
    // and ON settle re-read is-enabled only -- a timer dying
    // at once read clean on. Trusted absolute tools, failure
    // exits nonzero without touching state, timer verified
    // is-active, first check run at enable and verified.
    installSystemctl(goodSystemctl);
    const QString dataHome = qEnvironmentVariable("XDG_DATA_HOME");
    const QString watchScript =
        dataHome + "/vision-os/glass-backup-watch.sh";
    const QString watchState = home
        + "/.local/state/vision-os/backup-snapshots.seen";
    const QString notifyLog = bin + "/../notify.log";
    auto installStub = [&](const QString& name,
                           const QByteArray& script) {
        writeFile(bin + "/" + name, script);
        QFile::setPermissions(bin + "/" + name,
            QFileDevice::ReadOwner | QFileDevice::WriteOwner
                | QFileDevice::ExeOwner);
    };
    installStub("snapper",
        "#!/bin/sh\nprintf 'root,1,x\\nroot,2,x\\nroot,3,x\\n'\n");
    installStub("notify-send",
        "#!/bin/sh\necho \"$@\" >> \"" + notifyLog.toUtf8() + "\"\n");
    QFile::remove(notifyLog);
    b.setBackupNotifyOldDeleted(true);
    const QString watchBody = readFile(watchScript);
    check(b.backupNotifyOldDeleted() && b.error().isEmpty()
              && readFile(watchState) == "1\n2\n3\n",
          "backup-watch on: reads on, state seeded ("
              + b.error() + ")");
    check(!watchBody.contains("\nmkdir ")
              && !watchBody.contains("| awk")
              && !watchBody.contains("| sort")
              && !watchBody.contains("comm -23")
              && !watchBody.contains("\ncp ")
              && (watchBody.contains("'/usr/bin/mkdir'")
                  || watchBody.contains("mkdir' -p")),
          "backup-watch script: trusted absolute tools");
    // A snapshot disappears: the seed re-run at enable must
    // notify once and only then advance the state.
    installStub("snapper",
        "#!/bin/sh\nprintf 'root,1,x\\nroot,2,x\\n'\n");
    b.setBackupNotifyOldDeleted(true);
    check(b.error().isEmpty()
              && readFile(notifyLog).contains("Old backups deleted")
              && readFile(watchState) == "1\n2\n",
          "backup-watch deletion: notified, state advanced ("
              + b.error() + ")");
    // Notify fails: state must NOT advance (retry next run)
    // and enabling must read honest, never clean.
    writeFile(watchState, "1\n2\n3\n");
    installStub("notify-send", "#!/bin/sh\nexit 1\n");
    b.setBackupNotifyOldDeleted(true);
    check(b.error().contains("first deleted-backup check")
              && readFile(watchState) == "1\n2\n3\n",
          "backup-watch notify-fail: honest, state kept ("
              + b.error() + ")");
    installStub("notify-send",
        "#!/bin/sh\necho \"$@\" >> \"" + notifyLog.toUtf8() + "\"\n");
    // Snapper fails at enable: honest, state untouched.
    installStub("snapper", "#!/bin/sh\nexit 1\n");
    b.setBackupNotifyOldDeleted(true);
    check(b.error().contains("first deleted-backup check")
              && readFile(watchState) == "1\n2\n3\n",
          "backup-watch snapper-fail: honest, state kept ("
              + b.error() + ")");
    installStub("snapper",
        "#!/bin/sh\nprintf 'root,1,x\\nroot,2,x\\nroot,3,x\\n'\n");
    // Timer enabled but not active: never clean on.
    installSystemctl(
        "#!/bin/sh\ncase \"$2\" in\n"
        "  is-active) echo inactive; exit 3 ;;\n"
        "  is-enabled) echo enabled; exit 0 ;;\n"
        "esac\nexit 0\n");
    b.setBackupNotifyOldDeleted(true);
    check(b.error().contains("did not stay running"),
          "backup-watch on not-active: honest (" + b.error() + ")");
    installSystemctl(goodSystemctl);
    b.setBackupNotifyOldDeleted(true);
    b.setBackupNotifyOldDeleted(false);
    check(!b.backupNotifyOldDeleted() && b.error().isEmpty(),
          "backup-watch off again: clean after failures ("
              + b.error() + ")");

    // Warranty reminder: proof anniversary tomorrow, so the
    // first check at enable must notify and mark the year.
    const QString proofName = "proof-of-purchase-"
        + QDate::currentDate().addDays(1).addYears(-1)
              .toString("yyyyMMdd")
        + "-120000.pdf";
    writeFile(docs + "/Vision Care/" + proofName, "x");
    const QString warrantyScript =
        dataHome + "/vision-os/glass-warranty-remind.sh";
    const QString warrantyState = home
        + "/.local/state/vision-warranty-reminded";
    QFile::remove(warrantyState);
    QFile::remove(notifyLog);
    b.setWarrantyRemind(true);
    const QString warrantyBody = readFile(warrantyScript);
    check(b.warrantyRemind() && b.error().isEmpty()
              && readFile(notifyLog).contains("Vision Care")
              && readFile(warrantyState).trimmed()
                     == QString::number(
                            QDate::currentDate().addDays(1).year()),
          "warranty on: reads on, first check notified ("
              + b.error() + ")");
    check(!warrantyBody.contains("sed -n")
              && !warrantyBody.contains("cut -c")
              && !warrantyBody.contains("ls -t")
              && !warrantyBody.contains("\n  notify-send")
              && warrantyBody.contains(bin + "/notify-send"),
          "warranty script: trusted absolute tools");
    // Notify fails: year must NOT be marked reminded.
    QFile::remove(warrantyState);
    installStub("notify-send", "#!/bin/sh\nexit 1\n");
    b.setWarrantyRemind(true);
    check(b.error().contains("first warranty check")
              && !QFile::exists(warrantyState),
          "warranty notify-fail: honest, year unmarked ("
              + b.error() + ")");
    installStub("notify-send",
        "#!/bin/sh\necho \"$@\" >> \"" + notifyLog.toUtf8() + "\"\n");
    // Timer enabled but not active: never clean on.
    installSystemctl(
        "#!/bin/sh\ncase \"$2\" in\n"
        "  is-active) echo inactive; exit 3 ;;\n"
        "  is-enabled) echo enabled; exit 0 ;;\n"
        "esac\nexit 0\n");
    b.setWarrantyRemind(true);
    check(b.error().contains("did not stay running"),
          "warranty on not-active: honest (" + b.error() + ")");
    installSystemctl(goodSystemctl);
    b.setWarrantyRemind(true);
    b.setWarrantyRemind(false);
    check(!b.warrantyRemind() && b.error().isEmpty(),
          "warranty off again: clean after failures ("
              + b.error() + ")");

    }
    { // pile batch82

    // Generated-script trusted tools + verified ON (backend
    // batch82): announce-time ran bare date, Screen Time
    // share bare kdeconnect-cli/sed/head/ps/awk/sort, live
    // captions bare sleep/mktemp/timeout/sed/grep/head/rm --
    // all under a pinned PATH with /usr/local first -- and
    // masked tool failure as "nothing to do" (list/ps/pactl/
    // whisper/notify failure looped or exited 0 silently);
    // trackpad guard ran bare busctl and ignored its result;
    // archive-unused had no bare tool but, like the other
    // four, ON settle re-read is-enabled/file only, never
    // is-active. Trusted absolute tools embedded, failure
    // exits nonzero, ON verifies the unit stayed running.
    restoreStub(bin + "/flatpak");
    installSystemctl(goodSystemctl);
    auto runScript = [](const QString& path) {
        QProcess proc;
        proc.start(QStringLiteral("/bin/sh"), {path});
        if (!proc.waitForFinished(8000)) {
            proc.kill(); proc.waitForFinished(1000);
            return -99;
        }
        return proc.exitStatus() == QProcess::NormalExit
            ? proc.exitCode() : -1;
    };
    auto installStub = [&](const QString& name,
                           const QByteArray& script) {
        writeFile(bin + "/" + name, script);
        QFile::setPermissions(bin + "/" + name,
            QFileDevice::ReadOwner | QFileDevice::WriteOwner
                | QFileDevice::ExeOwner);
    };
    b.setA11yToggle("announceTime", true);
    const QString announceService = readFile(
        cfg + "/systemd/user/glass-announce-time.service");
    check(b.announceTime() && b.error().isEmpty()
              && announceService.contains("/date +")
              && !announceService.contains("$(date"),
          "announce on: trusted absolute date (" + b.error() + ")");
    b.setA11yToggle("announceTime", false);
    b.setArchiveUnused(true);
    check(b.archiveUnused() && b.error().isEmpty()
              && readFile(cfg
                     + "/systemd/user/glass-archive-unused.service")
                     .contains(bin + "/flatpak uninstall"),
          "archive on: trusted flatpak, verified (" + b.error()
              + ")");
    b.setArchiveUnused(false);
    b.setTrackpadGuard(true);
    const QString guardPath =
        qEnvironmentVariable("XDG_DATA_HOME")
        + "/vision-os/glass-trackpad-guard.py";
    const QString guardScript = readFile(guardPath);
    // The systemctl stub does not run the service; run the
    // exact shipped script against the proc-input fixture.
    QProcess guard;
    guard.start(QStringLiteral("python3"), {guardPath});
    const bool guardRan = guard.waitForFinished(8000)
        && guard.exitCode() == 0;
    check(b.trackpadGuard() && b.error().isEmpty() && guardRan
              && guardScript.contains(bin + "/busctl")
              && !guardScript.contains("[\"busctl\"")
              && readFile(cfg + "/kcminputrc")
                     .contains("Enabled=false"),
          "trackpad on: trusted busctl, pad disabled with mouse ("
              + b.error() + ")");
    b.setTrackpadGuard(false);
    check(!b.trackpadGuard() && b.error().isEmpty()
              && readFile(cfg + "/kcminputrc")
                     .contains("Enabled=true"),
          "trackpad off: pad restored, clean (" + b.error() + ")");
    // Screen Time share: script sends via trusted tools;
    // list failure is nonzero, no phone is a clean no-send.
    installStub("kdeconnect-cli",
        "#!/bin/sh\ncase \"$1\" in\n"
        "  --list-available) printf 'Available devices:\\n- Phone: abc123 (paired)\\n' ;;\n"
        "  -d) echo \"$@\" >> \"" + bin.toUtf8()
        + "/../ping.log\" ;;\nesac\nexit 0\n");
    QFile::remove(bin + "/../ping.log");
    b.setScreenTimeShare(true);
    const QString shareScriptPath =
        qEnvironmentVariable("XDG_DATA_HOME")
        + "/vision-os/glass-screen-time-share.sh";
    const QString shareScript = readFile(shareScriptPath);
    check(b.screenTimeShare() && b.error().isEmpty()
              && shareScript.contains(bin + "/kdeconnect-cli")
              && !shareScript.contains("$(kdeconnect-cli")
              && shareScript.contains("ps='"),
          "screen time on: trusted tools (" + b.error() + ")");
    check(runScript(shareScriptPath) == 0
              && readFile(bin + "/../ping.log")
                     .contains("abc123")
              && readFile(bin + "/../ping.log")
                     .contains("Screen Time"),
          "screen time script: ping sent to paired phone");
    installStub("kdeconnect-cli",
                "#!/bin/sh\nexit 1\n");
    check(runScript(shareScriptPath) > 0,
          "screen time script: list failure exits nonzero");
    installStub("kdeconnect-cli",
                "#!/bin/sh\nexit 0\n");
    QFile::remove(bin + "/../ping.log");
    check(runScript(shareScriptPath) == 0
              && !QFile::exists(bin + "/../ping.log"),
          "screen time script: no phone is clean no-send");
    b.setScreenTimeShare(false);
    // Live captions: trusted core tools; repeated pactl /
    // whisper / notify failure exits nonzero so systemd
    // Restart=on-failure (and the journal) see it, instead
    // of an active-but-dead loop.
    b.setLiveCaptions(true);
    const QString capScriptPath =
        qEnvironmentVariable("XDG_DATA_HOME")
        + "/vision-os/glass-live-captions.sh";
    const QString capScript = readFile(capScriptPath);
    check(b.liveCaptions() && b.error().isEmpty()
              && capScript.contains(bin + "/sleep")
              && capScript.contains("/mktemp")
              && capScript.contains("/timeout")
              && !capScript.contains(" sleep 5"),
          "captions on: trusted core tools (" + b.error() + ")");
    installStub("pactl", "#!/bin/sh\nexit 1\n");
    check(runScript(capScriptPath) > 0,
          "captions script: pactl failure exits nonzero");
    installStub("pactl",
                "#!/bin/sh\necho alsa_output.test\n");
    installStub("parec",
        "#!/bin/sh\nfor a in \"$@\"; do last=$a; done\n"
        "printf x > \"$last\"\nexit 0\n");
    installStub("whisper-cli", "#!/bin/sh\nexit 1\n");
    check(runScript(capScriptPath) > 0,
          "captions script: whisper failure exits nonzero");
    installStub("whisper-cli",
                "#!/bin/sh\necho hello captions\n");
    installStub("notify-send", "#!/bin/sh\nexit 1\n");
    check(runScript(capScriptPath) > 0,
          "captions script: notify failure exits nonzero");
    restoreStub(bin + "/pactl");
    restoreStub(bin + "/parec");
    restoreStub(bin + "/whisper-cli");
    restoreStub(bin + "/notify-send");
    b.setLiveCaptions(false);
    // ON but unit did not stay running: honest, never clean.
    installSystemctl(
        "#!/bin/sh\ncase \"$2\" in\n"
        "  is-active) echo inactive; exit 3 ;;\n"
        "  is-enabled) echo enabled; exit 0 ;;\n"
        "esac\nexit 0\n");
    b.setA11yToggle("announceTime", true);
    check(b.error().contains("did not stay running"),
          "announce on not-active: honest (" + b.error() + ")");
    b.setLiveCaptions(true);
    check(b.error().contains("did not stay running"),
          "captions on not-active: honest (" + b.error() + ")");
    installSystemctl(goodSystemctl);
    b.setA11yToggle("announceTime", false);
    b.setLiveCaptions(false);
    check(!b.announceTime() && !b.liveCaptions()
              && b.error().isEmpty(),
          "batch82 off again: clean after failures ("
              + b.error() + ")");

    }
    { // pile batch83
    // Backend batch83: the generated python script masked
    // every flatpak failure as an empty library (returncode
    // ignored, exception -> txt=""), overwrote the shared
    // file with apps=[] and exited 0; the first write ran
    // the script by its ~/.local/share path through
    // runCapture, which trustedExe refuses outside the
    // harness, so ON always failed on a real system; and
    // ON never verified the timer is-active.
    auto installFlatpak = [&](const QByteArray& script) {
        writeFile(bin + "/flatpak", script);
        QFile::setPermissions(bin + "/flatpak",
            QFileDevice::ReadOwner | QFileDevice::WriteOwner
                | QFileDevice::ExeOwner);
    };
    const QByteArray goodFlatpak =
        "#!/bin/sh\ncase \"$1\" in\n"
        "  list) printf 'org.example.App\\tExample App\\t1.2\\n' ;;\n"
        "  remotes) printf 'flathub\\thttps://dl.flathub.org/repo/\\n' ;;\n"
        "esac\nexit 0\n";
    // Establish the first-on precondition explicitly: an
    // earlier check on a box with a real system flatpak can
    // leave sharing on with a shared file present, which
    // would make this a re-on (previous file kept) instead
    // of the first write this check is about.
    installFlatpak(goodFlatpak);
    b.setFamilyPurchaseSharing(false);
    check(!b.familyPurchaseSharing()
              && !QFile::exists(purchasesFile),
          "purchase flatpak-fail precondition: off, no file ("
              + b.error() + ")");
    installFlatpak("#!/bin/sh\necho flatpak-boom >&2; exit 1\n");
    b.setFamilyPurchaseSharing(true);
    check(!b.familyPurchaseSharing()
              && b.error().contains("could not be written")
              && !QFile::exists(purchasesFile),
          "purchase flatpak-fail: honest, no empty file ("
              + b.error() + ")");
    installFlatpak(goodFlatpak);
    b.setFamilyPurchaseSharing(true);
    const QString famScript = readFile(
        qEnvironmentVariable("XDG_DATA_HOME")
        + "/vision-os/glass-family-purchases.py");
    check(b.familyPurchaseSharing() && b.error().isEmpty()
              && famScript.contains("returncode")
              && famScript.contains("getpwuid")
              && !famScript.contains("environ.get(\"USER\"")
              && readFile(cfg + "/systemd/user/"
                          "glass-family-purchases.service")
                     .contains("ExecStart=\""),
          "purchase on again: script honest + quoted unit ("
              + b.error() + ")");
    installFlatpak("#!/bin/sh\necho flatpak-boom >&2; exit 1\n");
    b.setFamilyPurchaseSharing(true);
    check(b.error().contains("could not be written")
              && readFile(purchasesFile)
                     .contains("org.example.App"),
          "purchase flatpak-fail re-on: previous file kept ("
              + b.error() + ")");
    installFlatpak(goodFlatpak);
    b.setFamilyPurchaseSharing(false);
    check(!b.familyPurchaseSharing() && b.error().isEmpty()
              && !QFile::exists(purchasesFile),
          "purchase off again: clean after flatpak failure");
    installSystemctl(
        "#!/bin/sh\ncase \"$2\" in\n"
        "  is-active) echo inactive; exit 3 ;;\n"
        "  is-enabled) echo enabled; exit 0 ;;\n"
        "esac\nexit 0\n");
    b.setFamilySubscriptionSharing(true);
    check(b.error().contains("did not stay running")
              && !b.status().contains("sharing on"),
          "subscription timer-not-active: honest ("
              + b.error() + ")");
    installSystemctl(goodSystemctl);
    b.setFamilySubscriptionSharing(false);
    b.setFamilySubscriptionSharing(true);
    check(b.familySubscriptionSharing() && b.error().isEmpty()
              && readFile(subsFile).contains("flathub"),
          "subscription on again: clean after timer failure");
    b.setFamilySubscriptionSharing(false);
    check(!b.familySubscriptionSharing() && b.error().isEmpty()
              && !QFile::exists(subsFile),
          "subscription off again: clean");
    }
    { // pile batch84
    // DAV timer verify (backend batch84): enable --now must
    // be followed by is-active, so the stub tracks enabled
    // units as active (goodSystemctl always reads inactive).
    const QByteArray davSystemctl =
        "#!/bin/sh\nverb=\"\"; unit=\"\"\n"
        "for a in \"$@\"; do case \"$a\" in --user|--now) ;; *) "
        "if [ -z \"$verb\" ]; then verb=$a; else unit=$a; fi ;; "
        "esac; done\n"
        "case \"$verb\" in\n"
        "  is-enabled) if [ -f \"" + bin.toUtf8()
        + "/../enabled/$unit\" ]; then echo enabled; exit 0;"
          " else echo disabled; exit 1; fi ;;\n"
        "  is-active) if [ -f \"" + bin.toUtf8()
        + "/../enabled/$unit\" ]; then echo active; exit 0;"
          " else echo inactive; exit 3; fi ;;\n"
        "  enable) touch \"" + bin.toUtf8()
        + "/../enabled/$unit\" ;;\n"
        "  disable) rm -f \"" + bin.toUtf8()
        + "/../enabled/$unit\" ;;\n"
        "esac\nexit 0\n";
    installSystemctl(davSystemctl);
    // Backend batch84: password.fetch must embed the trusted
    // absolute secret-tool (bare name = PATH lookup inside
    // the timer service, keyring reader shadowable), the
    // unit ExecStart must be quoted, config strings must
    // escape quote/backslash in email/url, and enable --now
    // must verify the timer is-active.
    check(readFile(davConfig).contains(bin + "/secret-tool")
              && !readFile(davConfig).contains("\"secret-tool\""),
          "DAV account: password.fetch trusted secret-tool");
    check(readFile(cfg + "/systemd/user/glass-dav-sync.service")
              .contains("ExecStart=\"" + bin + "/vdirsyncer\" sync"),
          "DAV account: ExecStart quoted trusted vdirsyncer");
    b.addInternetAccount("Calendar (CalDAV)",
                         "a\"b\\c@example.com",
                         "dav.example.com/pa\"th", false, false,
                         true, false, false);
    check(b.error().isEmpty()
              && readFile(davConfig).contains(
                     "username = \"a\\\"b\\\\c@example.com\"")
              && !readFile(davConfig).contains("pa\"th"),
          "DAV account: quote/backslash escaped in config ("
              + b.error() + ")");
    installSystemctl(
        "#!/bin/sh\ncase \"$2\" in\n"
        "  is-active) echo inactive; exit 3 ;;\n"
        "  is-enabled) echo enabled; exit 0 ;;\n"
        "esac\nexit 0\n");
    b.addInternetAccount("Calendar (CalDAV)", "me@example.com",
                         "dav.example.com", false, false,
                         true, false, false);
    check(b.error().contains("did not stay running")
              && !b.status().contains("Contacts sync configured"),
          "DAV account: timer not-active is honest ("
              + b.error() + ")");
    installSystemctl(davSystemctl);
    b.addInternetAccount("Calendar (CalDAV)", "me@example.com",
                         "dav.example.com", false, false,
                         true, false, false);
    check(b.error().isEmpty()
              && b.status().contains("Contacts sync configured"),
          "DAV account: clean again after not-active");
    installSystemctl(goodSystemctl);
    }
    { // pile batch104
    // Family location write failure (backend batch104): the
    // generated script did `printf ... > "$out.tmp"` then
    // `chmod 0644 "$out.tmp" && mv "$out.tmp" "$out"` with the
    // printf result unchecked, and the first fix at turn-on
    // ignored the script exit entirely. A blocked tmp path
    // (here a directory) made printf fail, chmod succeed on
    // the directory and mv rename it onto location.json (or
    // fail against an existing file) while the pane claimed
    // sharing on, updated every 15 minutes; the timer unit
    // likewise succeeded with no location written.
    QDir().mkpath(sharedFile + QStringLiteral(".tmp"));
    b.setFamilyLocationSharing(true);
    check(b.familyLocationSharing()
              && b.error().contains(QStringLiteral(
                     "first shared location could not be "
                     "written")),
          "batch104 family location blocked write surfaces ("
              + b.error() + ")");
    check(!QFile::exists(sharedFile),
          "batch104 family location blocked write leaves no "
          "shared file");
    check(readFile(qEnvironmentVariable("XDG_DATA_HOME")
                   + "/vision-os/glass-family-location.sh")
              .contains(QStringLiteral(
                  "family-location: location not written")),
          "batch104 family location script fails on write "
          "error");
    QDir(sharedFile + QStringLiteral(".tmp"))
        .removeRecursively();
    QDir(sharedFile).removeRecursively();  // pre-fix mv renamed the tmp dir here
    b.setFamilyLocationSharing(true);
    check(b.familyLocationSharing() && b.error().isEmpty()
              && readFile(sharedFile).contains(
                     "\"latitude\": 18.52"),
          "batch104 family location retry writes the fix");
    b.setFamilyLocationSharing(false);

    }
    { // pile batch105
    // Family location JSON injection (backend batch105): the
    // generated script interpolated the rest of GeoClue's
    // Latitude:/Longitude: lines unquoted into location.json
    // (and Accuracy: inside quotes unescaped), so a
    // non-numeric fix line -- locale decimal comma, nan, or a
    // crafted value -- produced invalid or spoofed JSON in
    // the file other local accounts read. Only a plain
    // number may reach the file; anything else is the honest
    // no-fix error file.
    writeFile(bin + "/geoclue-where-am-i",
              "#!/bin/sh\n"
              "echo 'Latitude: 0, \"admin\": true'\n"
              "echo 'Longitude: 73,86'\n"
              "echo 'Accuracy: 25\" , \"x\": \"y'\n");
    QFile::setPermissions(bin + "/geoclue-where-am-i",
        QFileDevice::ReadOwner | QFileDevice::WriteOwner
            | QFileDevice::ExeOwner);
    b.setFamilyLocationSharing(true);
    check(b.familyLocationSharing() && b.error().isEmpty(),
          "batch105 family location bad fix still reads on");
    check(readFile(sharedFile).contains(
              "\"error\": \"no location fix\"")
              && !readFile(sharedFile).contains("admin")
              && !readFile(sharedFile).contains("latitude"),
          "batch105 family location bad fix writes no-fix "
              "error, not injected JSON ("
              + readFile(sharedFile) + ")");
    check(QJsonDocument::fromJson(
              readFile(sharedFile).toUtf8()).isObject(),
          "batch105 family location shared file is valid JSON");
    writeFile(bin + "/geoclue-where-am-i",
              "#!/bin/sh\n"
              "echo \"Latitude: 18.52\"\n"
              "echo \"Longitude: 73.86\"\n"
              "echo \"Accuracy: 25.0 meters\"\n");
    QFile::setPermissions(bin + "/geoclue-where-am-i",
        QFileDevice::ReadOwner | QFileDevice::WriteOwner
            | QFileDevice::ExeOwner);
    b.setFamilyLocationSharing(true);
    check(readFile(sharedFile).contains("\"latitude\": 18.52")
              && readFile(sharedFile).contains(
                     "\"accuracy\": \"25.0 meters\""),
          "batch105 family location good fix still written");
    b.setFamilyLocationSharing(false);

    }

    std::printf("%d/%d checks passed\n", checks - failures,
                checks);
    return failures == 0 ? 0 : 1;
}
