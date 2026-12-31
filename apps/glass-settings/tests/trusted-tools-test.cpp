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
#include <QDateTime>
#include <QStandardPaths>
#include <QDate>
#include "personalinputbackend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QProcess>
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

    // Phase 5 (backend batch74): prevent-sleep / auto-empty-trash
    // / auto-update-check checked enable/disable --now exits and
    // re-read is-enabled only. A unit that died at once (no
    // inhibitor held, timer never fires) read clean on; a unit
    // still running after disable read clean off (sleep still
    // inhibited, Trash still erased, updates still checked).
    // The stub systemctl is stateful: unit-start-dies makes
    // enable leave the unit inactive, unit-stop-ignored makes
    // disable leave it active, both with exit 0 + is-enabled
    // agreeing with the switch.
    QFile::remove(markers + "/update-tools-error");
    auto marker = [&markers](const QString& name, bool on) {
        if (on) { QFile f(markers + "/" + name);
                  f.open(QIODevice::WriteOnly); }
        else QFile::remove(markers + "/" + name);
    };
    struct UnitCase {
        const char* name;
        void (SettingsBackend::*set)(bool);
        const char* onFail;
        const char* offFail;
    };
    const UnitCase unitCases[] = {
        {"prevent-sleep", &SettingsBackend::setPreventSleep,
         "inhibitor did not stay running",
         "inhibitor is still running"},
        {"auto-empty-trash", &SettingsBackend::setAutoEmptyTrash,
         "timer did not stay running",
         "timer is still running"},
        {"auto-update-check", &SettingsBackend::setAutoUpdateCheck,
         "timer did not stay running",
         "timer is still running"},
    };
    for (const UnitCase& c : unitCases) {
        // Start from off (prevent-sleep is on from phase 2):
        // on-not-active means off -> on -> died at once.
        (backend.*c.set)(false);
        waitFor([&] { return !backend.wiredBusy(); });
        marker(QStringLiteral("unit-start-dies"), true);
        (backend.*c.set)(true);
        check(waitFor([&] { return !backend.wiredBusy(); })
                  && backend.wiredError().contains(
                         QString::fromLatin1(c.onFail)),
              QString::fromLatin1(c.name)
                  + " on not-active: honest ("
                  + backend.wiredError() + ")");
        marker(QStringLiteral("unit-start-dies"), false);
        (backend.*c.set)(true);
        check(waitFor([&] { return !backend.wiredBusy(); })
                  && backend.wiredError().isEmpty(),
              QString::fromLatin1(c.name)
                  + " on active: clean ("
                  + backend.wiredError() + ")");
        marker(QStringLiteral("unit-stop-ignored"), true);
        (backend.*c.set)(false);
        check(waitFor([&] { return !backend.wiredBusy(); })
                  && backend.wiredError().contains(
                         QString::fromLatin1(c.offFail)),
              QString::fromLatin1(c.name)
                  + " off still-active: honest ("
                  + backend.wiredError() + ")");
        marker(QStringLiteral("unit-stop-ignored"), false);
        (backend.*c.set)(false);
        check(waitFor([&] { return !backend.wiredBusy(); })
                  && backend.wiredError().isEmpty(),
              QString::fromLatin1(c.name)
                  + " off inactive: clean ("
                  + backend.wiredError() + ")");
    }

    // Phase 6 (backend batch75): glass-update-apps.timer goes
    // through setUserUnitTimer, which checked daemon-reload +
    // enable/disable --now exits only and settle re-read
    // is-enabled only -- same class as batch74. A timer dying
    // at once read clean on (apps never update); a timer still
    // running after disable read clean off (apps keep updating
    // until sign-out). Same stateful stub markers as phase 5.
    backend.setUpdateAutomation(QStringLiteral("installApps"),
                                false);
    waitFor([&] { return !backend.wiredBusy(); });
    marker(QStringLiteral("unit-start-dies"), true);
    backend.setUpdateAutomation(QStringLiteral("installApps"),
                                true);
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().contains(
                     QStringLiteral("did not stay running")),
          "update-apps on not-active: honest ("
              + backend.wiredError() + ")");
    marker(QStringLiteral("unit-start-dies"), false);
    backend.setUpdateAutomation(QStringLiteral("installApps"),
                                true);
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().isEmpty()
              && backend.updateInstallApps(),
          "update-apps on active: clean ("
              + backend.wiredError() + ")");
    marker(QStringLiteral("unit-stop-ignored"), true);
    backend.setUpdateAutomation(QStringLiteral("installApps"),
                                false);
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().contains(
                     QStringLiteral("is still running")),
          "update-apps off still-active: honest ("
              + backend.wiredError() + ")");
    marker(QStringLiteral("unit-stop-ignored"), false);
    backend.setUpdateAutomation(QStringLiteral("installApps"),
                                false);
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().isEmpty()
              && !backend.updateInstallApps(),
          "update-apps off inactive: clean ("
              + backend.wiredError() + ")");

    // Phase 7 (backend batch76): system timers via pkexec
    // setSystemTimer (download/installSystem/securityResponses)
    // + setBackgroundUpdates checked the pkexec exit and settle
    // re-read is-enabled only -- same class as batch74/75, plus
    // the off path ignored disable/rm failure (`;` + rm +
    // reload, files deleted while the timer may still run).
    // A timer dying at once read clean on; a timer still
    // running after disable read clean off. Same stateful stub
    // markers as phase 5; fake pkexec execs the root shell,
    // whose systemctl must be the trusted absolute stub.
    struct SysCase {
        const char* name;
        const char* kind; // nullptr = background updates
    };
    const SysCase sysCases[] = {
        {"system-download", "download"},
        {"system-install", "installSystem"},
        {"system-security", "securityResponses"},
        {"background-updates", nullptr},
    };
    for (const SysCase& c : sysCases) {
        auto setSys = [&backend, &c](bool on) {
            if (c.kind)
                backend.setUpdateAutomation(
                    QString::fromLatin1(c.kind), on);
            else
                backend.setBackgroundUpdates(on);
        };
        setSys(false);
        waitFor([&] { return !backend.wiredBusy(); });
        marker(QStringLiteral("unit-start-dies"), true);
        setSys(true);
        check(waitFor([&] { return !backend.wiredBusy(); })
                  && backend.wiredError().contains(
                         QStringLiteral("did not stay running")),
              QString::fromLatin1(c.name)
                  + " on not-active: honest ("
                  + backend.wiredError() + ")");
        marker(QStringLiteral("unit-start-dies"), false);
        setSys(true);
        check(waitFor([&] { return !backend.wiredBusy(); })
                  && backend.wiredError().isEmpty(),
              QString::fromLatin1(c.name)
                  + " on active: clean ("
                  + backend.wiredError() + ")");
        marker(QStringLiteral("unit-stop-ignored"), true);
        setSys(false);
        check(waitFor([&] { return !backend.wiredBusy(); })
                  && backend.wiredError().contains(
                         QStringLiteral("is still running")),
              QString::fromLatin1(c.name)
                  + " off still-active: honest ("
                  + backend.wiredError() + ")");
        marker(QStringLiteral("unit-stop-ignored"), false);
        setSys(false);
        check(waitFor([&] { return !backend.wiredBusy(); })
                  && backend.wiredError().isEmpty(),
              QString::fromLatin1(c.name)
                  + " off inactive: clean ("
                  + backend.wiredError() + ")");
    }


    // Phase 8 (backend batch77): glass-signed-auto-allow.timer
    // and glass-vpn-killswitch.service checked the pkexec exit
    // and settle re-read is-enabled only -- batch74-76 class;
    // both off paths also ignored disable failure
    // (`disable ... 2>/dev/null; rm; reload`, files deleted
    // while the unit may still run; the kill switch on path
    // only enabled, never started, its boot unit). A unit
    // dying at once read clean on; a unit still running after
    // disable read clean off. Same stateful stub markers.
    backend.setSignedAutoAllow(false);
    waitFor([&] { return !backend.wiredBusy(); });
    marker(QStringLiteral("unit-start-dies"), true);
    backend.setSignedAutoAllow(true);
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().contains(
                     QStringLiteral("did not stay running")),
          QStringLiteral("signed-auto-allow on not-active: "
                         "honest (")
              + backend.wiredError() + ")");
    marker(QStringLiteral("unit-start-dies"), false);
    backend.setSignedAutoAllow(true);
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().isEmpty(),
          QStringLiteral("signed-auto-allow on active: clean (")
              + backend.wiredError() + ")");
    marker(QStringLiteral("unit-stop-ignored"), true);
    backend.setSignedAutoAllow(false);
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().contains(
                     QStringLiteral("is still running")),
          QStringLiteral("signed-auto-allow off still-active: "
                         "honest (")
              + backend.wiredError() + ")");
    marker(QStringLiteral("unit-stop-ignored"), false);
    backend.setSignedAutoAllow(false);
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().isEmpty(),
          QStringLiteral("signed-auto-allow off inactive: "
                         "clean (")
              + backend.wiredError() + ")");

    backend.setVpnKillSwitch(false);
    waitFor([&] { return !backend.networkBusy(); });
    marker(QStringLiteral("unit-start-dies"), true);
    backend.setVpnKillSwitch(true);
    check(waitFor([&] { return !backend.networkBusy(); })
              && backend.networkError().contains(
                     QStringLiteral("did not stay running")),
          QStringLiteral("vpn-killswitch on not-active: "
                         "honest (")
              + backend.networkError() + ")");
    marker(QStringLiteral("unit-start-dies"), false);
    backend.setVpnKillSwitch(true);
    check(waitFor([&] { return !backend.networkBusy(); })
              && backend.networkError().isEmpty(),
          QStringLiteral("vpn-killswitch on active: clean (")
              + backend.networkError() + ")");
    // Security batch746: the kill-switch table had only an
    // output chain, so forwarded traffic (hotspot clients,
    // NAT/container/VM bridges) never traversed it and left
    // outside the tunnel while the pane promised non-tunnel
    // traffic is dropped. The installed rules must carry a
    // forward chain, policy drop, tunnel interfaces only.
    {
        QFile rules(qEnvironmentVariable(
                        "GLASS_SETTINGS_ETC_ROOT")
                    + QStringLiteral(
                        "/nftables/vision-killswitch.nft"));
        const QString text = rules.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(rules.readAll()) : QString();
        check(text.contains(QStringLiteral("chain forward"))
                  && text.contains(QStringLiteral(
                      "type filter hook forward"))
                  && text.contains(QStringLiteral(
                      "policy drop;\n"
                      "        iifname { \"tun*\", \"wg*\", "
                      "\"ppp*\", \"tailscale*\" } accept\n"
                      "        oifname { \"tun*\", \"wg*\", "
                      "\"ppp*\", \"tailscale*\" } accept")),
              QStringLiteral("vpn-killswitch forward chain "
                             "drops non-tunnel forwarding (")
                  + text + ")");
    }
    marker(QStringLiteral("unit-stop-ignored"), true);
    backend.setVpnKillSwitch(false);
    check(waitFor([&] { return !backend.networkBusy(); })
              && backend.networkError().contains(
                     QStringLiteral("is still running")),
          QStringLiteral("vpn-killswitch off still-active: "
                         "honest (")
              + backend.networkError() + ")");
    marker(QStringLiteral("unit-stop-ignored"), false);
    backend.setVpnKillSwitch(false);
    check(waitFor([&] { return !backend.networkBusy(); })
              && backend.networkError().isEmpty(),
          QStringLiteral("vpn-killswitch off inactive: clean (")
              + backend.networkError() + ")");
    { // pile batch78
    // Phase 9 (backend batch78): the last bare systemctl calls
    // inside pkexec root shells -- idle logout + lid/power-key
    // policy (kill -s HUP systemd-logind), journal storage
    // (restart systemd-journald) and guest shared folders
    // (reload smb, failure swallowed by `|| true`). Settle
    // re-read config only: journald/logind dying on the
    // restart/reload, or a running smb refusing the reload,
    // read clean while the running service kept the old
    // behaviour. Same stateful stub markers as phase 5, plus
    // logind-dies (HUP leaves logind inactive) and
    // smb-reload-fails.
    marker(QStringLiteral("unit-start-dies"), true);
    backend.setJournalStorage(QStringLiteral("Persistent"));
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().contains(
                     QStringLiteral("did not stay running")),
          QStringLiteral("journal-storage journald-not-active: "
                         "honest (")
              + backend.wiredError() + ")");
    marker(QStringLiteral("unit-start-dies"), false);
    backend.setJournalStorage(QStringLiteral("Volatile"));
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().isEmpty()
              && backend.journalStorage()
                     == QStringLiteral("Volatile"),
          QStringLiteral("journal-storage journald-active: "
                         "clean (")
              + backend.wiredError() + ")");

    marker(QStringLiteral("logind-dies"), true);
    backend.setIdleLogout(QStringLiteral("30 minutes"));
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().contains(
                     QStringLiteral("did not stay running")),
          QStringLiteral("idle-logout logind-not-active: "
                         "honest (")
              + backend.wiredError() + ")");
    marker(QStringLiteral("logind-dies"), false);
    backend.setIdleLogout(QStringLiteral("1 hour"));
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().isEmpty()
              && backend.idleLogout()
                     == QStringLiteral("1 hour"),
          QStringLiteral("idle-logout logind-active: clean (")
              + backend.wiredError() + ")");

    marker(QStringLiteral("logind-dies"), true);
    backend.setSleepPolicy(QStringLiteral("lid"),
                           QStringLiteral("Lock"));
    check(waitFor([&] { return !backend.powerBusy(); })
              && backend.powerError().contains(
                     QStringLiteral("did not stay running")),
          QStringLiteral("sleep-policy logind-not-active: "
                         "honest (")
              + backend.powerError() + ")");
    marker(QStringLiteral("logind-dies"), false);
    backend.setSleepPolicy(QStringLiteral("lid"),
                           QStringLiteral("Sleep"));
    check(waitFor([&] { return !backend.powerBusy(); })
              && backend.powerError().isEmpty(),
          QStringLiteral("sleep-policy logind-active: clean (")
              + backend.powerError() + ")");

    {
        const QString etc = QFileInfo(markers).absolutePath()
            + QStringLiteral("/etc");
        QDir().mkpath(etc + QStringLiteral("/samba"));
        QFile conf(etc + QStringLiteral("/samba/smb.conf"));
        if (conf.open(QIODevice::WriteOnly))
            conf.write("[global]\n");
        // smb is running, so the reload is load-bearing.
        QFile active(markers + QStringLiteral("/active/smb"));
        active.open(QIODevice::WriteOnly);
    }
    marker(QStringLiteral("smb-reload-fails"), true);
    backend.setGuestSharedFolders(true);
    check(waitFor([&] { return !backend.usersBusy(); })
              && !backend.usersError().isEmpty(),
          QStringLiteral("guest-folders smb-reload-fails: "
                         "honest (")
              + backend.usersError() + ")");
    marker(QStringLiteral("smb-reload-fails"), false);
    backend.setGuestSharedFolders(true);
    check(waitFor([&] { return !backend.usersBusy(); })
              && backend.usersError().isEmpty()
              && backend.guestSharedFolders(),
          QStringLiteral("guest-folders smb-reload-ok: clean (")
              + backend.usersError() + ")");
    backend.setGuestSharedFolders(false);
    check(waitFor([&] { return !backend.usersBusy(); })
              && backend.usersError().isEmpty()
              && !backend.guestSharedFolders(),
          QStringLiteral("guest-folders off reload-ok: clean (")
              + backend.usersError() + ")");

    }
    { // pile batch79

    // Phase 9 (backend batch79): personal-input pkexec root
    // shells still ran bare systemctl/firewall-cmd/ufw (backup
    // timer on, backup-on-battery reload, autotz on, firewall
    // block-all) and settle re-read file/is-enabled/zone only
    // -- a timer/firewall dying at once read clean on, and the
    // bare name resolved the real /usr/bin tool ahead of the
    // harness stub. The comm-limits user script likewise ran
    // bare `systemctl --user is-enabled` under a pinned PATH
    // (/usr/local first): a shadow/failure silently dropped
    // the Downtime level. Same stateful stub markers.
    {
        PersonalInputBackend personal(nullptr);
        QCoreApplication::processEvents();
        marker(QStringLiteral("unit-start-dies"), true);
        personal.setBackupAuto(QStringLiteral("Daily"));
        check(personal.error().contains(
                  QStringLiteral("did not stay running")),
              "backup-auto on not-active: honest ("
                  + personal.error() + ")");
        marker(QStringLiteral("unit-start-dies"), false);
        personal.setBackupAuto(QStringLiteral("Daily"));
        check(personal.error().isEmpty()
                  && personal.backupAuto()
                         == QStringLiteral("Daily"),
              "backup-auto on active: clean ("
                  + personal.error() + ")");
        personal.setBackupOnBattery(true);
        check(personal.error().isEmpty()
                  && personal.backupOnBattery(),
              "backup-on-battery reload: clean ("
                  + personal.error() + ")");
        marker(QStringLiteral("unit-start-dies"), true);
        personal.setAutoTimeZone(true);
        check(personal.error().contains(
                  QStringLiteral("did not stay running")),
              "autotz on not-active: honest ("
                  + personal.error() + ")");
        marker(QStringLiteral("unit-start-dies"), false);
        personal.setAutoTimeZone(true);
        check(personal.error().isEmpty()
                  && personal.autoTimeZone(),
              "autotz on active: clean (" + personal.error()
                  + ")");
        marker(QStringLiteral("unit-start-dies"), true);
        personal.setFirewallBlockAll(true);
        check(personal.error().contains(
                  QStringLiteral("did not stay running")),
              "firewall-block-all on not-active: honest ("
                  + personal.error() + ")");
        marker(QStringLiteral("unit-start-dies"), false);
        personal.setFirewallBlockAll(true);
        check(personal.error().isEmpty()
                  && personal.firewallBlockAll(),
              "firewall-block-all on active: clean ("
                  + personal.error() + ")");
        personal.setFirewallBlockAll(false);
        check(personal.error().isEmpty()
                  && !personal.firewallBlockAll(),
              "firewall-block-all off: clean ("
                  + personal.error() + ")");
    }
    backend.setCommLimits(true);
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().isEmpty(),
          "comm-limits on: clean (" + backend.wiredError()
              + ")");
    {
        QFile script(qEnvironmentVariable("XDG_DATA_HOME")
                     + "/vision-os/glass-comm-limits.sh");
        const QString body = script.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(script.readAll()) : QString();
        check(body.contains(QStringLiteral("systemctl='/"))
                  && body.contains(QStringLiteral(
                         "\"$systemctl\" --user is-enabled"))
                  && !body.contains(
                         QStringLiteral("if systemctl")),
              "comm-limits script: trusted systemctl, not bare");
    }
    backend.setCommLimits(false);
    waitFor([&] { return !backend.wiredBusy(); });

    }
    { // pile batch85
    // Phase 9 (backend batch85): generated unit/script bare
    // tools. Auto-empty-trash ExecStart ran bare find + rm -rf
    // under Environment PATH=/usr/local first and masked every
    // failure behind "; true"; the ask-to-join / ask-hotspots
    // watcher scripts embedded trusted nmcli/notify-send but ran
    // bare grep/mktemp/rm/awk/sort/mkdir/cksum/cut/date (+tr) and
    // bare glass-settings under the same pinned PATH. All must
    // embed trusted absolute paths; trash failure must surface.
    auto readGen = [](const QString& path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
    };
    const QString genBase = markers + QStringLiteral("/..");
    backend.setAutoEmptyTrash(true);
    check(waitFor([&] { return !backend.wiredBusy(); }),
          "batch85 auto-empty-trash settles");
    const QString trashUnit = readGen(
        genBase + QStringLiteral(
            "/config/systemd/user/glass-empty-trash.service"));
    check(trashUnit.contains(QStringLiteral("/find'"))
              && trashUnit.contains(QStringLiteral("/rm'"))
              && !trashUnit.contains(QStringLiteral(" find "))
              && !trashUnit.contains(QStringLiteral("; true")),
          "batch85 trash unit trusted find/rm, failure surfaces");
    backend.setAutoEmptyTrash(false);
    waitFor([&] { return !backend.wiredBusy(); });
    backend.setAskToJoinNetworks(QStringLiteral("Notify"));
    check(waitFor([&] { return !backend.networkBusy(); }),
          "batch85 ask-to-join settles");
    const QString joinScript = readGen(
        genBase + QStringLiteral(
            "/data/vision-os/glass-ask-join.sh"));
    check(joinScript.contains(QStringLiteral("cut='/"))
              && joinScript.contains(QStringLiteral("date='/"))
              && joinScript.contains(QStringLiteral("grep='"))
              && joinScript.contains(QStringLiteral("mktemp='"))
              && joinScript.contains(QStringLiteral("gs='"))
              && !joinScript.contains(QStringLiteral(" grep -"))
              && !joinScript.contains(QStringLiteral("$(mktemp)"))
              && !joinScript.contains(
                     QStringLiteral("(glass-settings")),
          "batch85 ask-join script trusted tools only");
    backend.setAskToJoinNetworks(QStringLiteral("Off"));
    waitFor([&] { return !backend.networkBusy(); });
    backend.setAskToJoinHotspots(QStringLiteral("Ask"));
    check(waitFor([&] { return !backend.networkBusy(); }),
          "batch85 ask-hotspots settles");
    const QString hotScript = readGen(
        genBase + QStringLiteral(
            "/data/vision-os/glass-ask-hotspots.sh"));
    check(hotScript.contains(QStringLiteral("grep='"))
              && hotScript.contains(QStringLiteral("tr='"))
              && hotScript.contains(QStringLiteral("gs='"))
              && !hotScript.contains(QStringLiteral(" grep -"))
              && !hotScript.contains(QStringLiteral("| tr "))
              && !hotScript.contains(
                     QStringLiteral("(glass-settings")),
          "batch85 ask-hotspots script trusted tools only");
    backend.setAskToJoinHotspots(QStringLiteral("Never"));
    waitFor([&] { return !backend.networkBusy(); });

    }
    { // pile batch86

    // Phase 10 (backend batch86): remaining generated scripts
    // embedded trusted main tools but ran bare helpers under
    // pinned PATH=/usr/local first: vpn-disconnect (awk),
    // vpn-metered (mktemp/rm), bt-autoswitch (grep),
    // video-battery (mkdir/cat/rm), app-limit (mkdir/date/id,
    // unquoted ExecStart), comm-limits (mkdir/touch/cat/cut/
    // sed/systemctl/grep/head/date/mktemp/rm/id/stat, unquoted
    // ExecStart), bt-pause (grep/awk/sleep, unquoted ExecStart).
    // Restrictions is a polkit JS file, no script -- not real.
    auto readGen = [](const QString& path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
    };
    const QString genBase = markers + QStringLiteral("/..");
    auto genScript = [&](const char* name) {
        return readGen(genBase + QStringLiteral("/data/vision-os/")
                       + QString::fromLatin1(name));
    };
    backend.setVpnDisconnectOnSwitch(true);
    check(waitFor([&] { return !backend.networkBusy(); }),
          "batch86 vpn-disconnect settles");
    const QString vd = genScript("glass-vpn-disconnect-on-lock.sh");
    check(vd.contains(QStringLiteral("nm='/"))
              && !vd.contains(QStringLiteral("awk")),
          "batch86 vpn-disconnect script trusted tools only");
    backend.setVpnDisconnectOnSwitch(false);
    waitFor([&] { return !backend.networkBusy(); });
    backend.setVpnOverMetered(false);
    check(waitFor([&] { return !backend.networkBusy(); }),
          "batch86 vpn-metered settles");
    const QString vm = genScript("glass-vpn-metered.sh");
    check(vm.contains(QStringLiteral("mktemp='/"))
              && vm.contains(QStringLiteral("rm='/"))
              && !vm.contains(QStringLiteral("$(mktemp)")),
          "batch86 vpn-metered script trusted tools only");
    backend.setVpnOverMetered(true);
    waitFor([&] { return !backend.networkBusy(); });
    backend.setBtAudioAutoSwitch(true);
    check(waitFor([&] { return !backend.networkBusy(); }),
          "batch86 bt-autoswitch settles");
    const QString ba = genScript("glass-bt-autoswitch.sh");
    check(ba.contains(QStringLiteral("grep='/"))
              && ba.contains(QStringLiteral("pactl='/"))
              && !ba.contains(QStringLiteral("| grep ")),
          "batch86 bt-autoswitch script trusted tools only");
    backend.setBtAudioAutoSwitch(false);
    waitFor([&] { return !backend.networkBusy(); });
    backend.setVideoStreamingOnBattery(true);
    check(waitFor([&] { return !backend.networkBusy(); }),
          "batch86 video-battery settles");
    const QString vb = genScript("glass-video-battery.sh");
    check(vb.contains(QStringLiteral("mkdir='/"))
              && vb.contains(QStringLiteral("cat='/"))
              && vb.contains(QStringLiteral("rm='/"))
              && !vb.contains(QStringLiteral("$(cat ")),
          "batch86 video-battery script trusted tools only");
    backend.setVideoStreamingOnBattery(false);
    waitFor([&] { return !backend.networkBusy(); });
    backend.setAppLimit(QStringLiteral("2 hours"));
    check(waitFor([&] { return !backend.wiredBusy(); }),
          "batch86 app-limit settles");
    const QString al = readGen(genBase + QStringLiteral(
        "/data/vision/app-limit.sh"));
    const QString alUnit = readGen(genBase + QStringLiteral(
        "/config/systemd/user/glass-app-limit.service"));
    check(al.contains(QStringLiteral("mkdir='/"))
              && al.contains(QStringLiteral("date='/"))
              && al.contains(QStringLiteral("id='/"))
              && !al.contains(QStringLiteral("$(date "))
              && alUnit.contains(QStringLiteral(
                     "ExecStart=/bin/sh \"")),
          "batch86 app-limit script+unit trusted, quoted");
    backend.setAppLimit(QStringLiteral("Off"));
    waitFor([&] { return !backend.wiredBusy(); });
    backend.setCommLimits(true);
    check(waitFor([&] { return !backend.wiredBusy(); }),
          "batch86 comm-limits settles");
    const QString cl = genScript("glass-comm-limits.sh");
    const QString clUnit = readGen(genBase + QStringLiteral(
        "/config/systemd/user/glass-comm-limits.service"));
    check(cl.contains(QStringLiteral("systemctl='/"))
              && cl.contains(QStringLiteral("sed='/"))
              && cl.contains(QStringLiteral("stat='/"))
              && cl.contains(QStringLiteral("mktemp='/"))
              && !cl.contains(QStringLiteral("if systemctl "))
              && !cl.contains(QStringLiteral("$(mktemp)"))
              && clUnit.contains(QStringLiteral(
                     "ExecStart=/bin/sh \"")),
          "batch86 comm-limits script+unit trusted, quoted");
    backend.setCommLimits(false);
    waitFor([&] { return !backend.wiredBusy(); });
    backend.setBtPauseOnDisconnect(true);
    check(waitFor([&] { return !backend.bluetoothBusy(); }),
          "batch86 bt-pause settles");
    const QString bp = genScript("glass-bt-pause.sh");
    const QString bpUnit = readGen(genBase + QStringLiteral(
        "/config/systemd/user/glass-bt-pause.service"));
    check(bp.contains(QStringLiteral("grep='/"))
              && bp.contains(QStringLiteral("awk='/"))
              && bp.contains(QStringLiteral("sleep='/"))
              && !bp.contains(QStringLiteral("| grep "))
              && bpUnit.contains(QStringLiteral(
                     "ExecStart=/bin/sh \"")),
          "batch86 bt-pause script+unit trusted, quoted");
    backend.setBtPauseOnDisconnect(false);
    waitFor([&] { return !backend.bluetoothBusy(); });

    }
    { // pile batch87
    // Phase hotspot (backend batch87): glass-hotspot-idle
    // ExecStart embedded trusted nmcli/ip but ran bare awk/grep
    // (systemd user PATH puts /usr/local/bin first, so a shadow
    // owned the idle check), masked nmcli-down failure behind
    // "; true", and an ip failure counted as 0 clients, which
    // brought the hotspot down. All tools must be trusted
    // absolute paths and failures must surface, never down.
    auto readGen87 = [](const QString& path) {
        QFile f(path);
        return f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
    };
    backend.setHotspotPowerSaving(true);
    check(waitFor([&] { return !backend.networkBusy(); }),
          "batch87 hotspot-idle settles");
    const QString hotspotUnit = readGen87(
        markers + QStringLiteral(
            "/../config/systemd/user/"
            "glass-hotspot-idle.service"));
    check(hotspotUnit.contains(QStringLiteral("/nmcli'"))
              && hotspotUnit.contains(QStringLiteral("/ip'"))
              && hotspotUnit.contains(QStringLiteral("/awk'"))
              && hotspotUnit.contains(QStringLiteral("/grep'"))
              && !hotspotUnit.contains(QStringLiteral(" awk "))
              && !hotspotUnit.contains(QStringLiteral(" grep "))
              && !hotspotUnit.contains(QStringLiteral("; true"))
              && !hotspotUnit.contains(QStringLiteral("|| true")),
          "batch87 hotspot-idle trusted tools only");
    check(hotspotUnit.contains(QStringLiteral("|| exit 1"))
              && hotspotUnit.contains(
                     QStringLiteral("case $$clients")),
          "batch87 hotspot-idle failure surfaces, no down");
    backend.setHotspotPowerSaving(false);
    waitFor([&] { return !backend.networkBusy(); });

    }
    { // pile batch88

    // Phase 8 (backend batch88): the daily update-check unit ran
    // `checkupdates > glass-updates.txt 2>/dev/null; true` -- a
    // network/tool failure (rc!=0,2) truncated the previous good
    // list to empty and the service still succeeded, so empty
    // read as up-to-date. The unit must write a temp file, only
    // replace the list on rc 0 (updates) / 2 (none), and exit
    // with checkupdates' rc otherwise, with trusted mv/rm.
    backend.setAutoUpdateCheck(true);
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().isEmpty(),
          QStringLiteral("auto-update-check on active: clean (")
              + backend.wiredError() + ")");
    {
        QFile f(qEnvironmentVariable("XDG_CONFIG_HOME")
                + "/systemd/user/glass-update-check.service");
        const QString unit = f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
        check(!unit.contains(QStringLiteral("; true"))
                  && unit.contains(QStringLiteral("glass-updates.txt.tmp"))
                  && unit.contains(QStringLiteral("rc=$$?"))
                  && unit.contains(QStringLiteral("-eq 2"))
                  && unit.contains(QStringLiteral("exit $$rc")),
              QStringLiteral("auto-update-check unit: failure "
                             "surfaces, list not truncated (")
                  + unit + ")");
        check(unit.contains(QStringLiteral("/mv'"))
                  && unit.contains(QStringLiteral("/rm'")),
              QStringLiteral("auto-update-check unit: trusted "
                             "mv/rm absolute (") + unit + ")");
    }
    backend.setAutoUpdateCheck(false);
    waitFor([&] { return !backend.wiredBusy(); });

    }
    { // pile batch89

    // Phase 9 (backend batch89): downtime start unit ran
    // `notify-send ...; loginctl lock-session` -- a failed
    // notification was masked whenever the lock succeeded
    // (locked with no warning, unit success), and exeOr baked
    // /usr/bin/notify-send|loginctl even when absent, so Block
    // could claim on yet never lock. Unit must capture notify
    // rc, still lock, exit the first failure; trusted paths.
    backend.setDowntime(true);
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().isEmpty(),
          QStringLiteral("downtime on active: clean (")
              + backend.wiredError() + ")");
    {
        QFile f(qEnvironmentVariable("XDG_CONFIG_HOME")
                + "/systemd/user/glass-downtime.service");
        const QString unit = f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
        const int rcAt = unit.indexOf(QStringLiteral("rc=$$?"));
        const int lockAt =
            unit.indexOf(QStringLiteral("lock-session"));
        check(rcAt >= 0 && lockAt > rcAt
                  && unit.contains(QStringLiteral("lrc=$$?"))
                  && unit.contains(QStringLiteral("exit $$rc"))
                  && unit.contains(QStringLiteral("exit $$lrc")),
              QStringLiteral("downtime unit: notify failure "
                             "surfaces, lock still runs (")
                  + unit + ")");
        check(unit.contains(QStringLiteral("/notify-send"))
                  && unit.contains(QStringLiteral("/loginctl")),
              QStringLiteral("downtime unit: trusted "
                             "notify-send/loginctl absolute (")
                  + unit + ")");
    }
    backend.setDowntime(false);
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().isEmpty(),
          QStringLiteral("downtime off inactive: clean (")
              + backend.wiredError() + ")");

    }
    { // pile batch90
    // Phase 9 (backend batch90): the app-limit watcher ran
    // notify-send, then set notified=1 unconditionally -- a
    // failed notification (no daemon) was never retried that
    // day, and a successful block lock masked it (unit
    // success). Script must mark notified only on notify
    // success, still lock, and exit the first failure so the
    // next minute's timer run retries the notification.
    backend.setAppLimit(QStringLiteral("2 hours"));
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().isEmpty(),
          QStringLiteral("app-limit on active: clean (")
              + backend.wiredError() + ")");
    {
        QFile f(qEnvironmentVariable("XDG_DATA_HOME")
                + "/vision/app-limit.sh");
        const QString script = f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
        const int nrcAt = script.indexOf(QStringLiteral("nrc=$?"));
        const int notifiedAt =
            script.indexOf(QStringLiteral("notified=1"));
        check(nrcAt >= 0 && notifiedAt > nrcAt
                  && script.contains(
                         QStringLiteral("if [ \"$nrc\" -eq 0 ]"))
                  && script.contains(QStringLiteral("rc=$nrc"))
                  && script.contains(QStringLiteral("lrc=$?"))
                  && script.contains(QStringLiteral("exit $rc"))
                  && !script.contains(QStringLiteral("%%s"))
                  && script.contains(
                         QStringLiteral("printf '%s %s %s\\n'")),
              QStringLiteral("app-limit script: notify failure "
                             "retries, lock still runs (")
                  + script + ")");
    }
    backend.setAppLimit(QStringLiteral("Off"));
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().isEmpty(),
          QStringLiteral("app-limit off inactive: clean (")
              + backend.wiredError() + ")");

    }
    { // pile batch91
    // Phase 9 (backend batch91): the app-limit watcher counted
    // a minute whenever IdleHint was not "yes" -- a failed
    // loginctl show-user (empty value, stderr discarded) or a
    // garbage value counted as active time, inflating Usage
    // today and reaching the notify/lock limit on no evidence,
    // with the unit reporting success. Only an explicit "no"
    // may count; unknown must not count and must fail the unit.
    backend.setAppLimit(QStringLiteral("2 hours"));
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().isEmpty(),
          QStringLiteral("app-limit on active: clean (")
              + backend.wiredError() + ")");
    {
        QFile f(qEnvironmentVariable("XDG_DATA_HOME")
                + "/vision/app-limit.sh");
        const QString script = f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
        check(script.contains(QStringLiteral("irc=$?"))
                  && script.contains(
                         QStringLiteral("[ \"$idle\" = \"no\" ]"))
                  && script.contains(
                         QStringLiteral("[ \"$idle\" != \"yes\" ]"))
                  && script.contains(QStringLiteral(
                         "if [ \"$rc\" -eq 0 ]; then"
                         " rc=$irc; fi"))
                  && script.contains(
                         QStringLiteral("exit $rc"))
                  && !script.contains(
                         QStringLiteral("if [ \"$idle\" != "
                                        "\"yes\" ]; then")),
              QStringLiteral("app-limit script: unknown idle "
                             "does not count, unit fails (")
                  + script + ")");
    }
    backend.setAppLimit(QStringLiteral("Off"));
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().isEmpty(),
          QStringLiteral("app-limit off inactive: clean (")
              + backend.wiredError() + ")");

    }
    { // pile batch92
    // Phase 9 (backend batch92): the comm-limits watcher masked
    // every failure -- resume cleared the frozen-PID record even
    // when SIGCONT failed (app stopped forever, no record), the
    // exempt path dropped the record the same way, a failed
    // downtime is-enabled read as "downtime off", and the script
    // ended `true`, so the unit and the Settings settle both
    // reported success. Failed resumes must keep their record
    // and fail the unit; unknown downtime must fail it too.
    backend.setCommLimits(true);
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().isEmpty(),
          QStringLiteral("comm-limits on: clean (")
              + backend.wiredError() + ")");
    {
        QFile f(qEnvironmentVariable("XDG_DATA_HOME")
                + "/vision-os/glass-comm-limits.sh");
        const QString script = f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
        check(script.contains(QStringLiteral("exit $rc"))
                  && script.contains(
                         QStringLiteral("dt_state="))
                  && script.contains(QStringLiteral(
                         "\"$mv\" \"$tmp\" \"$state\""))
                  && !script.contains(
                         QStringLiteral(": > \"$state\""))
                  && !script.contains(QStringLiteral("\ntrue\n")),
              QStringLiteral("comm-limits script: failures "
                             "surface, records kept (")
                  + script + ")");
    }
    backend.setCommLimits(false);
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().isEmpty(),
          QStringLiteral("comm-limits off: clean (")
              + backend.wiredError() + ")");


    // Phase 9 (security batch92, shell+Store batch91 twin):
    // planted XDG_RUNTIME_DIR/DBUS_SESSION_BUS_ADDRESS must
    // never reach Settings trusted tools or pkexec -- the
    // canonical logind runtime /run/user/<uid> + its bus, or
    // both absent when that dir does not exist (fail-closed).
    // The systemctl/pkexec stubs record the env they received.
    qputenv("XDG_RUNTIME_DIR", "/tmp/evil92/runtime");
    qputenv("DBUS_SESSION_BUS_ADDRESS",
            "unix:path=/tmp/evil92/bus");
    const QString canon92 = QStringLiteral("/run/user/%1")
        .arg(static_cast<qulonglong>(getuid()));
    const bool canon92Dir = QFileInfo(canon92).isDir();
    const QString expect92 =
        (canon92Dir ? canon92 : QString())
        + QLatin1Char('|')
        + (canon92Dir ? QStringLiteral("unix:path=") + canon92
                             + QStringLiteral("/bus")
                       : QString());
    auto readMarker = [&markers](const QString& name) {
        QFile f(markers + QLatin1Char('/') + name);
        return f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
    };
    QFile::remove(markers + "/systemctl-env");
    for (int attempt = 0; attempt < 3
         && !QFile::exists(markers + "/systemctl-env");
         ++attempt) {
        waitFor([&] { return !backend.wiredBusy(); });
        backend.setPreventSleep(attempt % 2 == 0);
        waitFor([&] {
            return QFile::exists(markers + "/systemctl-env");
        });
    }
    waitFor([&] { return !backend.wiredBusy(); });
    check(readMarker(QStringLiteral("systemctl-env"))
              == expect92,
          "planted session env pinned for systemctl ("
              + readMarker(QStringLiteral("systemctl-env"))
              + ")");
    QFile::remove(markers + "/pkexec-env");
    for (int attempt = 0; attempt < 3
         && !QFile::exists(markers + "/pkexec-env");
         ++attempt) {
        waitFor([&] { return !backend.wiredBusy(); });
        backend.setBackgroundUpdates(attempt % 2 == 0);
        waitFor([&] {
            return QFile::exists(markers + "/pkexec-env");
        });
    }
    waitFor([&] { return !backend.wiredBusy(); });
    check(readMarker(QStringLiteral("pkexec-env")) == expect92,
          "planted session env pinned for pkexec ("
              + readMarker(QStringLiteral("pkexec-env")) + ")");
    backend.setBackgroundUpdates(false);
    waitFor([&] { return !backend.wiredBusy(); });
    qunsetenv("XDG_RUNTIME_DIR");
    qunsetenv("DBUS_SESSION_BUS_ADDRESS");

    }
    { // pile batch93
    // Phase 10 (backend batch93): the video-on-battery watcher
    // masked every failure -- restore deleted the
    // previous-profile record even when powerprofilesctl set
    // failed (stuck on power-saver, nothing left to retry), a
    // failed `get` exited 0 (unknown counted as success), and
    // the script ended `true`, so the timer unit and the
    // Settings off settle both reported success. A failed
    // restore must keep the record and surface; a clean one
    // clears it.
    backend.setVideoStreamingOnBattery(true);
    check(waitFor([&] { return !backend.networkBusy(); })
              && backend.networkError().isEmpty(),
          QStringLiteral("video-battery on: clean (")
              + backend.networkError() + ")");
    {
        QFile f(qEnvironmentVariable("XDG_DATA_HOME")
                + "/vision-os/glass-video-battery.sh");
        const QString script = f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
        check(script.contains(QStringLiteral("exit $rc"))
                  && script.contains(QStringLiteral(
                         "cur=$($pp get) || exit 1"))
                  && !script.contains(QStringLiteral("\ntrue\n")),
              QStringLiteral("video-battery script: failures "
                             "surface, record kept (")
                  + script + ")");
    }
    const QString prevDir = qEnvironmentVariable("HOME")
        + "/.cache/vision-video-battery";
    QDir().mkpath(prevDir);
    { QFile f(prevDir + "/previous-profile");
      if (f.open(QIODevice::WriteOnly)) f.write("balanced"); }
    marker(QStringLiteral("pp-set-fails"), true);
    backend.setVideoStreamingOnBattery(false);
    check(waitFor([&] { return !backend.networkBusy(); })
              && !backend.networkError().isEmpty()
              && QFile::exists(prevDir + "/previous-profile"),
          QStringLiteral("video-battery restore fails: honest, "
                         "record kept (")
              + backend.networkError() + ")");
    marker(QStringLiteral("pp-set-fails"), false);
    backend.setVideoStreamingOnBattery(false);
    check(waitFor([&] { return !backend.networkBusy(); })
              && backend.networkError().isEmpty()
              && !QFile::exists(prevDir + "/previous-profile"),
          QStringLiteral("video-battery restore ok: clean, "
                         "record cleared (")
              + backend.networkError() + ")");

    }
    { // pile batch94

    // Phase 9 (backend batch94): ask-to-join + ask-hotspots
    // watcher scripts wrote the throttle state BEFORE notifying
    // and masked every failure (nmcli radio/scan failure read
    // as wifi-off/no-networks exit 0, notify failure exit 0 /
    // trailing true), so a failed notification was recorded as
    // shown and not retried for an hour, and a dead watcher
    // reported unit success every 5 minutes. The generated
    // scripts must check nmcli, notify before recording state,
    // and exit nonzero on failure. (Batch85 pile only made the
    // helper tools trusted in these scripts.)
    auto genScript = [](const QString& name) {
        QFile f(qEnvironmentVariable("XDG_DATA_HOME")
                + QStringLiteral("/vision-os/") + name);
        return f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
    };
    backend.setAskToJoinNetworks(QStringLiteral("Notify"));
    waitFor([&] { return !backend.networkBusy(); });
    const QString aj = genScript(
        QStringLiteral("glass-ask-join.sh"));
    check(!aj.isEmpty()
              && aj.contains(QStringLiteral(
                     "radio=$($nm -t -f WIFI radio) || exit 1"))
              && aj.contains(QStringLiteral(
                     "connection show > \"$raw\" || exit 1"))
              && aj.indexOf(QStringLiteral("Wi-Fi networks "
                                           "available"))
                     < aj.indexOf(QStringLiteral(
                           "> \"$dir/state\""))
              && !aj.contains(QStringLiteral("\ntrue\n")),
          "batch94 ask-join script failure surfaces, "
          "state after notify");
    backend.setAskToJoinHotspots(QStringLiteral("Ask"));
    waitFor([&] { return !backend.networkBusy(); });
    const QString ah = genScript(
        QStringLiteral("glass-ask-hotspots.sh"));
    check(!ah.isEmpty()
              && ah.contains(QStringLiteral(
                     "radio=$($nm -t -f WIFI radio) || exit 1"))
              && ah.contains(QStringLiteral(
                     "connection show > \"$raw\" || exit 1"))
              && ah.indexOf(QStringLiteral("Join hotspot?"))
                     < ah.indexOf(QStringLiteral(
                           "> \"$dir/state\""))
              && !ah.contains(QStringLiteral("\ntrue\n")),
          "batch94 ask-hotspots script failure surfaces, "
          "state after notify");

    }
    { // pile batch95

    // Phase 10 (backend batch95): the vpn-metered watcher masked
    // every failure -- nmcli active-list failure exited 0 (dead
    // NetworkManager read as "not metered", VPN stayed up on a
    // metered link while Settings said blocked), metered-probe
    // failures read as unmetered, connection-down failures were
    // swallowed and the user was still told "VPN disconnected",
    // and a notify failure was masked by a trailing true. The
    // generated script must exit nonzero on nmcli/notify failure
    // and only claim disconnected when every down succeeded.
    // (Batch86 pile only made mktemp/rm trusted in this script.)
    backend.setVpnOverMetered(false);
    waitFor([&] { return !backend.networkBusy(); });
    {
        QFile f(qEnvironmentVariable("XDG_DATA_HOME")
                + QStringLiteral("/vision-os/glass-vpn-metered.sh"));
        const QString vm = f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
        check(!vm.isEmpty()
                  && vm.contains(QStringLiteral(
                         "--active > \"$active\" || exit 1"))
                  && vm.contains(QStringLiteral("unknown=1"))
                  && vm.contains(QStringLiteral(
                         "connection down \"$name\" || failed=1"))
                  && vm.contains(QStringLiteral(
                         "VPN could not be disconnected"))
                  && !vm.contains(QStringLiteral("\ntrue\n"))
                  && !vm.contains(QStringLiteral("2>/dev/null || exit 0")),
              "batch95 vpn-metered script failure surfaces, "
              "no false disconnected claim");
    }
    backend.setVpnOverMetered(true);
    waitFor([&] { return !backend.networkBusy(); });

    }
    { // pile batch96
    // Phase 9 (backend batch96): the vpn-disconnect-on-lock
    // watcher masked every failure -- it is a long-running
    // Restart=on-failure service, but the dbus-monitor pipeline
    // exit status is the while loop's, so dbus-monitor dying
    // read as clean success and the watcher never restarted;
    // inside a Lock event the nmcli active-list failure was
    // masked by the awk/while pipeline (no names, no down, VPN
    // stayed up through user switching) and connection-down
    // failures were ignored with no notification. The generated
    // script must notify could-not + exit nonzero on list/down
    // failure and exit nonzero when the monitor stream ends.
    // (Batch86 pile only made awk trusted in this script.)
    backend.setVpnDisconnectOnSwitch(true);
    waitFor([&] { return !backend.networkBusy(); });
    {
        QFile f(qEnvironmentVariable("XDG_DATA_HOME")
                + QStringLiteral(
                      "/vision-os/glass-vpn-disconnect-on-lock.sh"));
        const QString vd = f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
        check(!vd.isEmpty()
                  && vd.contains(QStringLiteral(
                         "connection show --active) || failed=1"))
                  && vd.contains(QStringLiteral(
                         "connection down \"$name\" </dev/null"
                         " || failed=1"))
                  && vd.contains(QStringLiteral(
                         "VPN could not be disconnected"))
                  && vd.contains(QStringLiteral(
                         "monitor stream ended"))
                  && !vd.contains(QStringLiteral("| awk")),
              "batch96 vpn-disconnect-on-lock failures surface, "
              "watcher restarts");
    }
    backend.setVpnDisconnectOnSwitch(false);
    waitFor([&] { return !backend.networkBusy(); });

    }
    { // pile batch97
    // Phase 11 (backend batch97): the video-battery watcher
    // masked every failure -- pp get failure exited 0 (dead
    // power-profiles-daemon read as success, profile never
    // lowered on battery), pp set failures were masked by a
    // trailing true, and both restore paths deleted the
    // remembered previous profile even when restoring it
    // failed, so turning the row off (or plugging back in)
    // left the machine stuck on power-saver with the memory
    // of the old profile gone while Settings reported clean
    // (its readback only checks the timer, not the profile).
    // The generated script must exit nonzero on mkdir/get/set
    // failure and keep previous-profile until restore lands.
    // (Batch86 pile only made mkdir/cat/rm trusted here;
    // bt-autoswitch judged weaker -- its settle readback does
    // check the loaded module, so it is not this defect.)
    backend.setVideoStreamingOnBattery(false);
    waitFor([&] { return !backend.networkBusy(); });
    {
        QFile f(qEnvironmentVariable("XDG_DATA_HOME")
                + QStringLiteral(
                      "/vision-os/glass-video-battery.sh"));
        const QString vb = f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
        check(!vb.isEmpty()
                  && vb.contains(QStringLiteral(
                         "\"$mkdir\" -p \"$dir\""
                         " || exit 1"))
                  && vb.contains(QStringLiteral(
                         "cur=$($pp get) || exit 1"))
                  && vb.contains(QStringLiteral(
                         "$pp set power-saver || exit 1"))
                  && vb.contains(QStringLiteral(
                         "if $pp set \"$saved\"; then"))
                  && vb.contains(QStringLiteral(
                         "\"$rm\" -f \"$prev\""
                         " || rc=1"))
                  && !vb.contains(QStringLiteral("\ntrue\n"))
                  && !vb.contains(QStringLiteral(
                         "set \"$(cat")),
              "batch97 video-battery failures surface, "
              "previous profile kept until restore lands");
    }

    }
    { // pile batch98
    // Phase 12 (backend batch98): comm-limits named next was
    // already batch92 in the pile, so next real gap: the
    // bt-pause watcher counted Bluetooth sinks with
    // `pactl ... 2>/dev/null | grep -ci bluez` -- a pactl
    // failure (PulseAudio/PipeWire restart, bus hiccup) gave
    // grep empty input, count 0, and if a sink had been seen
    // the watcher paused every MPRIS player although nothing
    // disconnected. busctl list/call failures were likewise
    // discarded, so a real disconnect could silently miss
    // its pause and prev still cleared, losing the retry.
    // Failures must keep prev, log to the journal, and retry
    // next cycle; only a real 1->0 sink transition pauses.
    // (Batch86 pile only made pactl/busctl trusted here.)
    backend.setBtPauseOnDisconnect(false);
    waitFor([&] { return !backend.bluetoothBusy(); });
    {
        QFile f(qEnvironmentVariable("XDG_DATA_HOME")
                + QStringLiteral(
                      "/vision-os/glass-bt-pause.sh"));
        const QString bp = f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
        QProcess shn;
        shn.start(QStringLiteral("/bin/sh"),
                  {QStringLiteral("-n"),
                   qEnvironmentVariable("XDG_DATA_HOME")
                       + QStringLiteral(
                             "/vision-os/glass-bt-pause.sh")});
        const bool syntaxOk = shn.waitForFinished(5000)
            && shn.exitStatus() == QProcess::NormalExit
            && shn.exitCode() == 0;
        check(syntaxOk && !bp.isEmpty()
                  && bp.contains(QStringLiteral(
                         "sinks=$(\"$pactl\" list short sinks)"))
                  && bp.contains(QStringLiteral(
                         "pactl list failed"))
                  && bp.contains(QStringLiteral(
                         "names=$(\"$busctl\" --user list)"))
                  && bp.contains(QStringLiteral(
                         "busctl list failed"))
                  && bp.contains(QStringLiteral(
                         "Pause failed"))
                  && bp.contains(QStringLiteral(
                         "| \"$grep\" -ci bluez"))
                  && bp.contains(QStringLiteral(
                         "| \"$awk\""))
                  && bp.contains(QStringLiteral(
                         "\"$sleep\" 2"))
                  && !bp.contains(QStringLiteral("| grep "))
                  && !bp.contains(QStringLiteral("| awk "))
                  && !bp.contains(QStringLiteral(
                         "2>/dev/null")),
              "batch98 bt-pause failures keep prev, "
              "no false pause on pactl/busctl failure");
    }

    }
    { // pile batch99
    // Phase 13 (backend batch99): app-limit watcher state
    // persistence failures were masked -- mkdir failure,
    // empty date, corrupt minutes/notified, and state-write
    // failure all fell through to unit success, and the
    // state file was truncated in place (printf > file), so
    // a crash/full disk left usage reset or re-notifying
    // every minute with nothing in the journal. Batch90 pile
    // owns notify rc + %%s, batch91 idle rc, batch86 trusted
    // mkdir/date/id paths; this phase owns only persistence:
    // failures set rc / exit 1, writes swap by rename, and
    // the script ends exit $rc. Notify/lock still run.
    backend.setAppLimit(QStringLiteral("2 hours"));
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().isEmpty(),
          QStringLiteral("app-limit on active: clean (")
              + backend.wiredError() + ")");
    {
        QFile f(qEnvironmentVariable("XDG_DATA_HOME")
                + "/vision/app-limit.sh");
        const QString script = f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
        check(script.contains(QStringLiteral(
                  "\"$mkdir\" -p \"$state_dir\""
                  " || rc=1"))
                  && script.contains(QStringLiteral(
                         "if [ -z \"$today\" ]"))
                  && script.contains(QStringLiteral(
                         "case \"$minutes\" in"))
                  && script.contains(QStringLiteral(
                         "case \"$notified\" in"))
                  && script.contains(QStringLiteral(
                         "write_state() {"))
                  && script.contains(QStringLiteral(
                         "\"$mv\" \"$tmp\" \"$file\""))
                  && script.count(QStringLiteral(
                         "write_state || rc=1")) >= 2
                  && script.contains(QStringLiteral("exit $rc"))
                  && !script.contains(QStringLiteral(
                         "> \"$file\"")),
              QStringLiteral("app-limit script: state "
                             "persistence failures surface, "
                             "atomic rename (")
                  + script + ")");
    }
    backend.setAppLimit(QStringLiteral("Off"));
    check(waitFor([&] { return !backend.wiredBusy(); })
              && backend.wiredError().isEmpty(),
          QStringLiteral("app-limit off inactive: clean (")
              + backend.wiredError() + ")");

    }
    { // pile batch100
    {
        // Batch100: the installed watcher must surface ss/add/
        // remove failures and keep failed ports tracked, never
        // strip/orphan them under unit success. Phase 8
        // turned the row off (script removed), so turn it
        // back on to read the installed watcher.
        backend.setSignedAutoAllow(true);
        waitFor([&] { return !backend.wiredBusy(); });
        QFile sf(qEnvironmentVariable("GLASS_SETTINGS_ETC_ROOT")
                 + "/vision/signed-auto-allow.sh");
        const QString script = sf.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(sf.readAll()) : QString();
        check(script.contains(
                  QStringLiteral("listeners=$(ss -tulnpH"))
                  && script.contains(QStringLiteral(
                      "echo \"$pp\" >> \"$kept\" || rc=1"))
                  && script.contains(QStringLiteral(
                      "sort -u \"$kept\""
                      " > \"$state.tmp.$$\""))
                  && script.contains(QStringLiteral(
                      "mv \"$state.tmp.$$\" \"$state\""))
                  && !script.contains(QStringLiteral(
                      "sort -u \"$kept\" > \"$state\"")),
              "signed-auto-allow watcher failures surface, "
              "ports kept tracked");
        // Batch751: loopback-only listeners (CUPS 127.0.0.1:631,
        // resolved 127.0.0.53:53, [::1]) must never get a
        // permanent+runtime firewall opening -- the per-app
        // pane already excludes them as unreachable from the
        // network, but the watcher awk took only proto/port/pid
        // and opened the port in the default zone anyway, where
        // a later wildcard binder inherits it.
        check(script.contains(QStringLiteral("batch751"))
                  && script.contains(QStringLiteral(
                      "addr ~ /^127\\./"))
                  && script.contains(QStringLiteral(
                      "addr == \"[::1]\"")),
              "batch751 signed-auto-allow skips loopback-only "
              "listeners");
        backend.setSignedAutoAllow(false);
        waitFor([&] { return !backend.wiredBusy(); });
    }
    }
    { // pile batch101
    // Phase 9 (backend batch101): deleted-backup watcher.
    // Snapper list failure exited 0 and the seed run at turn-on
    // was ignored, so the row claimed hourly deletion notices
    // while nothing was ever checked; a notify failure still
    // advanced the seen state, losing the deletion forever.
    {
        PersonalInputBackend personal(nullptr);
        marker(QStringLiteral("snapper-fail"), true);
        personal.setBackupNotifyOldDeleted(true);
        check(personal.error().contains(
                  QStringLiteral("could not check")),
              "batch101 backup-watch seed failure surfaces ("
                  + personal.error() + ")");
        QFile sf(qEnvironmentVariable("XDG_DATA_HOME")
                 + "/vision-os/glass-backup-watch.sh");
        const QString watch = sf.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(sf.readAll()) : QString();
        check(watch.contains(QStringLiteral(
                  "backup-watch: snapper list failed"))
                  && !watch.contains(QStringLiteral("|| exit 0"))
                  && watch.indexOf(QStringLiteral("\"$ns\""))
                         < watch.indexOf(QStringLiteral(
                               "mv' \"$tmp\" \"$state\"")),
              "batch101 backup-watch script surfaces, state "
              "after notify");
        marker(QStringLiteral("snapper-fail"), false);
        personal.setBackupNotifyOldDeleted(true);
        check(personal.error().isEmpty()
                  && personal.backupNotifyOldDeleted(),
              "batch101 backup-watch seed ok clean ("
                  + personal.error() + ")");
    }

    }
    { // pile batch102
    // Phase 9 (backend batch102): warranty reminder. The
    // reminded year was written before notify-send, so a
    // failed notice was lost for that anniversary year, and
    // nothing checked at turn-on -- the monthly timer could
    // first run after the anniversary and miss it entirely.
    {
        PersonalInputBackend personal(nullptr);
        QString docs = QStandardPaths::writableLocation(
            QStandardPaths::DocumentsLocation);
        if (docs.isEmpty())
            docs = QDir::homePath() + QStringLiteral("/Documents");
        const QString care = docs + QStringLiteral("/Vision Care");
        QDir().mkpath(care);
        const QDate anniv = QDate::currentDate().addDays(10);
        QFile proof(care + QStringLiteral("/proof-of-purchase-")
                    + anniv.addYears(-1).toString(
                          QStringLiteral("yyyyMMdd"))
                    + QStringLiteral("-test"));
        proof.open(QIODevice::WriteOnly);
        proof.write("x");
        proof.close();
        const QString state = qEnvironmentVariable("HOME")
            + QStringLiteral(
                  "/.local/state/vision-warranty-reminded");
        QFile::remove(state);
        marker(QStringLiteral("notify-fail"), true);
        personal.setWarrantyRemind(true);
        check(personal.error().contains(
                  QStringLiteral(
                      "first warranty check failed")),
              "batch102 warranty first-check failure surfaces ("
                  + personal.error() + ")");
        check(!QFile::exists(state),
              "batch102 warranty year not recorded when the "
              "notice fails");
        QFile sf(qEnvironmentVariable("XDG_DATA_HOME")
                 + "/vision-os/glass-warranty-remind.sh");
        const QString script = sf.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(sf.readAll()) : QString();
        check(script.contains(QStringLiteral(
                  "warranty-remind: notice failed"))
                  && script.indexOf(
                         QStringLiteral("notice failed"))
                         < script.indexOf(QStringLiteral(
                               "mv' \"$state.new\""
                               " \"$state\"")),
              "batch102 warranty script records year after "
              "notify");
        marker(QStringLiteral("notify-fail"), false);
        personal.setWarrantyRemind(true);
        check(personal.error().isEmpty()
                  && personal.warrantyRemind()
                  && QFile::exists(state),
              "batch102 warranty first check notifies and "
              "records the year (" + personal.error() + ")");
        personal.setWarrantyRemind(true);
        QFile log(markers + QStringLiteral("/notify-log"));
        const int notices = log.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(log.readAll())
                  .count(QLatin1Char('\n'))
            : -1;
        check(personal.error().isEmpty() && notices == 1,
              "batch102 warranty already-reminded year does "
              "not notify twice");
    }

    }
    { // pile batch103
    // Phase 9 (backend batch103): diagnostics report write.
    // The generated script ended `{ ... } > "$out"; echo
    // "$out"`, so a failed report write (full/read-only
    // Documents, report path blocked) still exited 0: the
    // first-report check at turn-on read success and the pane
    // claimed weekly reports while no report existed, and the
    // weekly unit likewise reported success forever. Block
    // every report filename around now with a directory so
    // the write itself fails.
    {
        PersonalInputBackend personal(nullptr);
        QString docs = QStandardPaths::writableLocation(
            QStandardPaths::DocumentsLocation);
        if (docs.isEmpty())
            docs = QDir::homePath() + QStringLiteral("/Documents");
        const QString reportDir = docs
            + QStringLiteral("/Vision Diagnostics");
        QDir().mkpath(reportDir);
        const QDateTime now = QDateTime::currentDateTime();
        for (int i = -5; i <= 180; ++i)
            QDir().mkpath(reportDir + QStringLiteral(
                "/diagnostics-")
                + now.addSecs(i).toString(
                      QStringLiteral("yyyyMMdd-HHmmss"))
                + QStringLiteral(".txt"));
        personal.setDiagnosticsReport(true);
        check(personal.error().contains(QStringLiteral(
                  "first diagnostics report could not")),
              "batch103 diagnostics first-report write failure "
              "surfaces (" + personal.error() + ")");
        check(QDir(reportDir).entryList(
                  {QStringLiteral("diagnostics-*.txt")},
                  QDir::Files).isEmpty(),
              "batch103 diagnostics blocked write leaves no "
              "report file");
        QFile sf(qEnvironmentVariable("XDG_DATA_HOME")
                 + "/vision-os/glass-diagnostics.sh");
        const QString script = sf.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(sf.readAll()) : QString();
        check(script.contains(QStringLiteral(
                  "diagnostics: report not written")),
              "batch103 diagnostics script fails on write error");
        for (int i = -5; i <= 180; ++i)
            QDir(reportDir + QStringLiteral("/diagnostics-")
                 + now.addSecs(i).toString(
                       QStringLiteral("yyyyMMdd-HHmmss"))
                 + QStringLiteral(".txt")).removeRecursively();
        personal.setDiagnosticsReport(true);
        const QStringList reports = QDir(reportDir).entryList(
            {QStringLiteral("diagnostics-*.txt")}, QDir::Files);
        QFile rf(reportDir + QLatin1Char('/')
                 + (reports.isEmpty() ? QString() : reports.first()));
        check(personal.error().isEmpty()
                  && personal.diagnosticsReport()
                  && reports.size() == 1
                  && rf.open(QIODevice::ReadOnly)
                  && QString::fromUtf8(rf.readAll()).contains(
                         QStringLiteral(
                             "Vision diagnostics report")),
              "batch103 diagnostics first report written clean ("
                  + personal.error() + ")");
        personal.setDiagnosticsReport(false);
        check(personal.error().isEmpty()
                  && !personal.diagnosticsReport(),
              "batch103 diagnostics off clean");
    }

    }

    { // batch112: quoted-but-unescaped ExecStart scriptPath.
    // Nine settingsbackend units interpolated scriptPath (from
    // XDG_DATA_HOME/home) inside ExecStart quotes raw: systemd
    // still expands %specifiers and $variables inside quotes
    // and a quote/backslash breaks the quoted string, so the
    // service can never run (or runs a different path) while
    // the pane claims the row is on. Plant every char class.
    const QString planted = markers
        + QStringLiteral("/../data %$\"x\\y");
    qputenv("XDG_DATA_HOME", planted.toUtf8());
    auto readUnit112 = [&](const char* name) {
        QFile f(markers + QStringLiteral(
                    "/../config/systemd/user/")
                + QString::fromLatin1(name));
        return f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
    };
    auto escaped112 = [](QString v) {
        return v.replace(QLatin1Char('\\'),
                         QStringLiteral("\\\\"))
            .replace(QLatin1Char('"'),
                     QStringLiteral("\\\""))
            .replace(QLatin1Char('%'),
                     QStringLiteral("%%"))
            .replace(QLatin1Char('$'),
                     QStringLiteral("$$"));
    };
    auto expect112 = [&](const char* unit, const QString& rel,
                         const char* what) {
        check(readUnit112(unit).contains(
                  QStringLiteral("ExecStart=/bin/sh \"")
                  + escaped112(planted + rel)
                  + QLatin1Char('"')),
              QString::fromLatin1(what));
    };
    backend.setAskToJoinNetworks(QStringLiteral("Notify"));
    waitFor([&] { return !backend.networkBusy(); });
    expect112("glass-ask-join.service",
              QStringLiteral("/vision-os/glass-ask-join.sh"),
              "batch112 ask-join ExecStart quoted+escaped");
    backend.setAskToJoinNetworks(QStringLiteral("Off"));
    waitFor([&] { return !backend.networkBusy(); });
    backend.setVpnDisconnectOnSwitch(true);
    waitFor([&] { return !backend.networkBusy(); });
    expect112("glass-vpn-disconnect-on-lock.service",
              QStringLiteral(
                  "/vision-os/glass-vpn-disconnect-on-lock.sh"),
              "batch112 vpn-disconnect ExecStart quoted+escaped");
    backend.setVpnDisconnectOnSwitch(false);
    waitFor([&] { return !backend.networkBusy(); });
    backend.setAskToJoinHotspots(QStringLiteral("Ask"));
    waitFor([&] { return !backend.networkBusy(); });
    expect112("glass-ask-hotspots.service",
              QStringLiteral("/vision-os/glass-ask-hotspots.sh"),
              "batch112 ask-hotspots ExecStart quoted+escaped");
    backend.setAskToJoinHotspots(QStringLiteral("Never"));
    waitFor([&] { return !backend.networkBusy(); });
    backend.setVpnOverMetered(false);
    waitFor([&] { return !backend.networkBusy(); });
    expect112("glass-vpn-metered.service",
              QStringLiteral("/vision-os/glass-vpn-metered.sh"),
              "batch112 vpn-metered ExecStart quoted+escaped");
    backend.setVpnOverMetered(true);
    waitFor([&] { return !backend.networkBusy(); });
    backend.setBtAudioAutoSwitch(true);
    waitFor([&] { return !backend.networkBusy(); });
    expect112("glass-bt-audio-autoswitch.service",
              QStringLiteral("/vision-os/glass-bt-autoswitch.sh"),
              "batch112 bt-audio ExecStart quoted+escaped");
    backend.setBtAudioAutoSwitch(false);
    waitFor([&] { return !backend.networkBusy(); });
    backend.setVideoStreamingOnBattery(true);
    waitFor([&] { return !backend.networkBusy(); });
    expect112("glass-video-battery.service",
              QStringLiteral("/vision-os/glass-video-battery.sh"),
              "batch112 video-battery ExecStart quoted+escaped");
    backend.setVideoStreamingOnBattery(false);
    waitFor([&] { return !backend.networkBusy(); });
    backend.setAppLimit(QStringLiteral("2 hours"));
    waitFor([&] { return !backend.wiredBusy(); });
    expect112("glass-app-limit.service",
              QStringLiteral("/vision/app-limit.sh"),
              "batch112 app-limit ExecStart quoted+escaped");
    backend.setAppLimit(QStringLiteral("Off"));
    waitFor([&] { return !backend.wiredBusy(); });
    backend.setCommLimits(true);
    waitFor([&] { return !backend.wiredBusy(); });
    expect112("glass-comm-limits.service",
              QStringLiteral("/vision-os/glass-comm-limits.sh"),
              "batch112 comm-limits ExecStart quoted+escaped");
    backend.setCommLimits(false);
    waitFor([&] { return !backend.wiredBusy(); });
    backend.setBtPauseOnDisconnect(true);
    waitFor([&] { return !backend.bluetoothBusy(); });
    expect112("glass-bt-pause.service",
              QStringLiteral("/vision-os/glass-bt-pause.sh"),
              "batch112 bt-pause ExecStart quoted+escaped");
    backend.setBtPauseOnDisconnect(false);
    waitFor([&] { return !backend.bluetoothBusy(); });
    qputenv("XDG_DATA_HOME",
            (markers + QStringLiteral("/../data")).toUtf8());
    }

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
