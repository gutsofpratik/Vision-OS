// Backend harness: security batch22 P2-4 (carried in batch23).
// A snapshot failure before pacman -Syu must not be hidden and
// must not block the update (Pratik Dec 20: never blocked): the
// success status says "updated without snapshot", the failure
// status says no snapshot was taken either, and the internal
// vision-snapshot-failed marker never reaches the user copy.
// Fake pkexec/snapper/pacman live in a temp dir (harness opt-in);
// exit codes are steered through marker files the runner bakes
// into the fakes. The mounts file is faked via
// GLASS_SETTINGS_PROC_MOUNTS so both the installed
// (/.snapshots mounted) and live-session (not mounted) shapes
// run. Run via tests/run-update-snapshot-status-test.sh.
#include "settingsbackend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QSettings>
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
static QString markers;
static void steer(const QString& name, const QString& value) {
    QFile f(markers + QLatin1Char('/') + name);
    if (f.open(QIODevice::WriteOnly)) f.write(value.toUtf8());
}
static void clearRan() {
    QFile::remove(markers + QStringLiteral("/snapper-ran"));
    QFile::remove(markers + QStringLiteral("/pacman-ran"));
}
static bool ran(const QString& name) {
    return QFile::exists(markers + QLatin1Char('/') + name);
}
// The restart latch Store reads on launch (batch38 parity):
// QSettings("GlassOS","glass-store") restart/bootId.
static QString latchBoot() {
    return QSettings(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-store"))
        .value(QStringLiteral("restart/bootId")).toString();
}
static void clearLatch() {
    QSettings st(QStringLiteral("GlassOS"),
                 QStringLiteral("glass-store"));
    st.remove(QStringLiteral("restart/bootId"));
    st.sync();
}
static QString bootId() {
    QFile f(QStringLiteral("/proc/sys/kernel/random/boot_id"));
    return f.open(QIODevice::ReadOnly)
        ? QString::fromUtf8(f.readAll()).trimmed() : QString();
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);
    QGuiApplication::setOrganizationName("glass-test");
    QGuiApplication::setApplicationName(
        "glass-settings-update-snapshot-status-test");
    markers = qEnvironmentVariable("SNAPSHOT_TEST_MARKERS");
    SettingsBackend backend;
    QCoreApplication::processEvents();

    auto applyAndWait = [&] {
        clearRan();
        backend.applySystemUpdates();
        return waitFor([&] { return !backend.systemUpdateBusy(); });
    };
    const QString marker = QStringLiteral("vision-snapshot-failed");

    // 1. Snapshot ok + update ok (installed shape): status must
    //    not claim "without snapshot".
    steer(QStringLiteral("mounts"),
          QStringLiteral("/dev/sda2 /.snapshots btrfs rw 0 0\n"));
    steer(QStringLiteral("snapper-exit"), QStringLiteral("0"));
    steer(QStringLiteral("pacman-exit"), QStringLiteral("0"));
    steer(QStringLiteral("pkexec-exit"), QStringLiteral("0"));
    check(applyAndWait() && ran(QStringLiteral("snapper-ran"))
              && ran(QStringLiteral("pacman-ran")),
          "snapshot ok: snapper and pacman both ran");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("System updated"))
              && !backend.systemUpdateStatus().contains(
                     QStringLiteral("without snapshot"))
              && !backend.systemUpdateStatus().contains(marker),
          "snapshot ok: plain updated status ("
              + backend.systemUpdateStatus() + ")");

    // 2. Snapshot fails + update ok: update still runs (never
    //    blocked) and the success status says so plainly.
    steer(QStringLiteral("snapper-exit"), QStringLiteral("1"));
    check(applyAndWait() && ran(QStringLiteral("pacman-ran")),
          "snapshot failed: pacman still ran (never blocked)");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("updated without snapshot"))
              && !backend.systemUpdateStatus().contains(marker),
          "snapshot failed: status says updated without snapshot ("
              + backend.systemUpdateStatus() + ")");

    // 3. Snapshot fails + update fails: failure is honest about
    //    both, marker stripped from the shown detail.
    steer(QStringLiteral("pacman-exit"), QStringLiteral("1"));
    check(applyAndWait(), "update failed: apply settled");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("System update failed"))
              && backend.systemUpdateStatus().contains(
                     QStringLiteral("No snapshot was taken"))
              && !backend.systemUpdateStatus().contains(marker),
          "update failed: honest failure, no marker leak ("
              + backend.systemUpdateStatus() + ")");

    // 4. Live-session shape (/.snapshots not mounted): no
    //    snapshot is attempted, update still applies and the
    //    status says it ran without a snapshot.
    steer(QStringLiteral("mounts"),
          QStringLiteral("overlay / overlay rw 0 0\n"));
    steer(QStringLiteral("pacman-exit"), QStringLiteral("0"));
    check(applyAndWait() && !ran(QStringLiteral("snapper-ran"))
              && ran(QStringLiteral("pacman-ran")),
          "live shape: no snapshot attempted, pacman ran");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("updated without snapshot")),
          "live shape: status says updated without snapshot ("
              + backend.systemUpdateStatus() + ")");

    // 5. Authorisation fails (live pkexec auth_admin with no
    //    usable password): honest failure and pacman never
    //    starts, so nothing is half-applied. Code-level proof;
    //    the real live session still needs VM proof.
    steer(QStringLiteral("pkexec-exit"), QStringLiteral("126"));
    check(applyAndWait() && !ran(QStringLiteral("pacman-ran")),
          "auth failed: pacman never ran (not half-applied)");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("System update failed")),
          "auth failed: honest failure status ("
              + backend.systemUpdateStatus() + ")");

    // 6. Nothing to do (direct apply on an up-to-date system):
    //    pacman exits 0, but the status must not claim an update
    //    happened or that a restart is needed for a new kernel.
    steer(QStringLiteral("mounts"),
          QStringLiteral("/dev/sda2 /.snapshots btrfs rw 0 0\n"));
    steer(QStringLiteral("snapper-exit"), QStringLiteral("0"));
    steer(QStringLiteral("pacman-exit"), QStringLiteral("0"));
    steer(QStringLiteral("pkexec-exit"), QStringLiteral("0"));
    clearLatch();
    steer(QStringLiteral("pacman-out"),
          QStringLiteral(":: Synchronizing package databases...\n"
                         " there is nothing to do\n"));
    steer(QStringLiteral("pacman-err"), QString());
    check(applyAndWait() && ran(QStringLiteral("pacman-ran")),
          "nothing to do: pacman ran");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("Already up to date"))
              && backend.systemUpdateStatus().contains(
                     QStringLiteral("nothing was updated"))
              && !backend.systemUpdateStatus().contains(
                     QStringLiteral("Restart")),
          "nothing to do: honest status, no restart claim ("
              + backend.systemUpdateStatus() + ")");

    // 7. IgnorePkg holdback: pacman exits 0 and updates the
    //    rest, but ignored packages remain outdated — say so.
    steer(QStringLiteral("pacman-out"),
          QStringLiteral("Packages (1) foo-1-1\n"));
    steer(QStringLiteral("pacman-err"),
          QStringLiteral("warning: linux: ignoring package upgrade "
                         "(6.12-1 => 6.13-1)\n"));
    check(applyAndWait(), "ignored: apply settled");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("System updated"))
              && backend.systemUpdateStatus().contains(
                     QStringLiteral("1 package(s) were ignored")),
          "ignored: holdback surfaced (" + backend.systemUpdateStatus()
              + ")");

    clearLatch();
    // 8. Nothing to do + snapshot failed: both facts, still no
    //    update/restart claim, marker never leaks.
    steer(QStringLiteral("snapper-exit"), QStringLiteral("1"));
    steer(QStringLiteral("pacman-out"),
          QStringLiteral(" there is nothing to do\n"));
    steer(QStringLiteral("pacman-err"), QString());
    check(applyAndWait(), "nothing+snapshot fail: apply settled");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("nothing was updated"))
              && backend.systemUpdateStatus().contains(
                     QStringLiteral("No snapshot was taken"))
              && !backend.systemUpdateStatus().contains(marker),
          "nothing+snapshot fail: honest status ("
              + backend.systemUpdateStatus() + ")");

    // 9. Nothing to do + everything IgnorePkg-held (batch36):
    //    pacman did nothing but the system is NOT up to date --
    //    no "already up to date" claim, holdback surfaced.
    steer(QStringLiteral("snapper-exit"), QStringLiteral("0"));
    steer(QStringLiteral("pacman-out"),
          QStringLiteral(":: Synchronizing package databases...\n"
                         " there is nothing to do\n"));
    steer(QStringLiteral("pacman-err"),
          QStringLiteral("warning: linux: ignoring package upgrade "
                         "(6.12-1 => 6.13-1)\n"
                         "warning: glibc: ignoring package upgrade "
                         "(2.40-1 => 2.41-1)\n"));
    check(applyAndWait(), "nothing+ignored: apply settled");
    check(!backend.systemUpdateStatus().contains(
              QStringLiteral("Already up to date"))
              && backend.systemUpdateStatus().contains(
                     QStringLiteral("Nothing was updated"))
              && backend.systemUpdateStatus().contains(
                     QStringLiteral("2 package(s) were ignored"))
              && backend.systemUpdateStatus().contains(
                     QStringLiteral("remain outdated")),
          "nothing+ignored: holdback not hidden ("
              + backend.systemUpdateStatus() + ")");

    // 10. Phrase inside a longer hook/scriptlet line must not
    //     flip the verdict (batch36 anchored parsing): a real
    //     update whose output merely mentions the phrases still
    //     reads as updated, with no invented holdback.
    steer(QStringLiteral("pacman-out"),
          QStringLiteral("Packages (1) foo-1-1\n"
                         "(1/1) checking there is nothing to do here\n"));
    steer(QStringLiteral("pacman-err"),
          QStringLiteral("note: ignoring package upgrade is "
                         "configured elsewhere\n"));
    check(applyAndWait(), "phrase-in-line: apply settled");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("System updated"))
              && !backend.systemUpdateStatus().contains(
                     QStringLiteral("were ignored")),
          "phrase-in-line: anchored parse, updated ("
              + backend.systemUpdateStatus() + ")");

    // 11. pacman ran with LC_ALL=C (batch36) so the English
    //     outcome lines parse under any session locale.
    {
        QFile lc(markers + QStringLiteral("/pacman-lc"));
        const QString v = lc.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(lc.readAll()) : QString();
        check(v == QStringLiteral("C"),
              "pacman LC_ALL=C (got '" + v + "')");
    }

    clearLatch();
    // 12. Restart verdict from what pacman actually applied
    //     (backend batch36): a non-core-only upgrade must not
    //     claim a restart is needed for a new kernel/core.
    steer(QStringLiteral("snapper-exit"), QStringLiteral("0"));
    steer(QStringLiteral("pacman-out"),
          QStringLiteral("Packages (1) htop-3.3-1\n"
                         "(1/1) upgrading htop "
                         "[######################] 100%\n"));
    steer(QStringLiteral("pacman-err"), QString());
    check(applyAndWait(), "non-core update: apply settled");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("System updated"))
              && backend.systemUpdateStatus().contains(
                     QStringLiteral("No restart needed"))
              && !backend.systemUpdateStatus().contains(
                     QStringLiteral("Restart to use")),
          "non-core update: no restart claim ("
              + backend.systemUpdateStatus() + ")");

    // 13. A core package in the applied set keeps the restart
    //     advice.
    steer(QStringLiteral("pacman-out"),
          QStringLiteral("Packages (2) htop-3.3-1 linux-6.13-1\n"
                         "(1/2) upgrading htop "
                         "[######################] 100%\n"
                         "(2/2) upgrading linux "
                         "[######################] 100%\n"));
    check(applyAndWait(), "core update: apply settled");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("Restart to use the new kernel/core")),
          "core update: restart advice kept ("
              + backend.systemUpdateStatus() + ")");

    clearLatch();
    // 14. Firmware/headers-only update (backend batch37): a
    //     bare "linux-" prefix is not a kernel -- Store already
    //     refuses this cry-wolf; Settings must not claim a
    //     kernel restart for linux-firmware/linux-headers.
    steer(QStringLiteral("pacman-out"),
          QStringLiteral("Packages (2) linux-firmware-2026-1 "
                         "linux-headers-6.13-1\n"
                         "(1/2) upgrading linux-firmware "
                         "[######################] 100%\n"
                         "(2/2) upgrading linux-headers "
                         "[######################] 100%\n"));
    check(applyAndWait(), "firmware/headers update: apply settled");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("No restart needed"))
              && !backend.systemUpdateStatus().contains(
                     QStringLiteral("Restart to use")),
          "firmware/headers update: no restart claim ("
              + backend.systemUpdateStatus() + ")");

    // 15. Kernel variant / driver outside the old core list
    //     (nvidia-lts) still earns the restart advice.
    steer(QStringLiteral("pacman-out"),
          QStringLiteral("Packages (1) nvidia-lts-1-1\n"
                         "(1/1) upgrading nvidia-lts "
                         "[######################] 100%\n"));
    check(applyAndWait(), "nvidia-lts update: apply settled");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("Restart to use the new kernel/core")),
          "nvidia-lts update: restart advice kept ("
              + backend.systemUpdateStatus() + ")");

    // 16. Partial applied set (security batch37): output shows
    //     (1/3) only -- the kernel may be in the unseen tail
    //     (Store caps parse output; any truncation shape). A
    //     partial non-core set must NOT read "No restart needed".
    steer(QStringLiteral("pacman-out"),
          QStringLiteral("Packages (3) htop-3.3-1 linux-6.13-1 x-1-1\n"
                         "(1/3) upgrading htop "
                         "[######################] 100%\n"));
    check(applyAndWait(), "partial applied: apply settled");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("Restart to use"))
              && !backend.systemUpdateStatus().contains(
                     QStringLiteral("No restart needed")),
          "partial applied: conservative restart advice ("
              + backend.systemUpdateStatus() + ")");

    // 17. Restart latch parity (backend batch38): a kernel
    //     applied through Settings must latch the same
    //     restart/bootId Store reads on launch -- before this,
    //     Settings advice was transient status text only, so
    //     Store showed no restart banner after a Settings
    //     kernel update and reopening Settings forgot it.
    clearLatch();
    steer(QStringLiteral("pacman-out"),
          QStringLiteral("Packages (1) linux-6.13-1\n"
                         "(1/1) upgrading linux "
                         "[######################] 100%\n"));
    steer(QStringLiteral("pacman-err"), QString());
    check(applyAndWait(), "latch: kernel apply settled");
    check(!bootId().isEmpty() && latchBoot() == bootId(),
          "latch: Settings kernel update writes Store restart latch");

    // 18. A later non-core-only update in the same boot must
    //     not read "No restart needed" while that kernel
    //     restart is still pending (Store's status keys on the
    //     latch the same way).
    steer(QStringLiteral("pacman-out"),
          QStringLiteral("Packages (1) htop-3.3-1\n"
                         "(1/1) upgrading htop "
                         "[######################] 100%\n"));
    check(applyAndWait(), "latch: non-core apply settled");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("Restart to use"))
              && !backend.systemUpdateStatus().contains(
                     QStringLiteral("No restart needed")),
          "latch: pending kernel restart survives non-core update ("
              + backend.systemUpdateStatus() + ")");

    // 19. Reopening Settings (fresh backend) in the same boot
    //     still surfaces the pending restart; a latch from an
    //     older boot (machine rebooted) is cleared, not shown.
    {
        SettingsBackend reopened;
        check(reopened.systemUpdateStatus().contains(
                  QStringLiteral("Restart")),
              "latch: reopened Settings surfaces pending restart ("
                  + reopened.systemUpdateStatus() + ")");
    }
    {
        QSettings st(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-store"));
        st.setValue(QStringLiteral("restart/bootId"),
                    QStringLiteral("stale-boot-id"));
        st.sync();
        SettingsBackend afterReboot;
        check(!afterReboot.systemUpdateStatus().contains(
                  QStringLiteral("Restart"))
                  && latchBoot().isEmpty(),
              "latch: stale-boot latch cleared after reboot");
    }
    clearLatch();

    // 20. Failed apply after a kernel already applied
    //     (security batch38): pacman can install linux and then
    //     fail in a later scriptlet/hook (exit != 0). The failure
    //     status must still carry the restart advice and write
    //     the shared latch -- telling only "failed" hides that
    //     the running kernel no longer matches the installed one.
    clearLatch();
    steer(QStringLiteral("pacman-exit"), QStringLiteral("1"));
    steer(QStringLiteral("pacman-out"),
          QStringLiteral("Packages (2) htop-3.3-1 linux-6.13-1\n"
                         "(1/2) upgrading htop "
                         "[######################] 100%\n"
                         "(2/2) upgrading linux "
                         "[######################] 100%\n"));
    steer(QStringLiteral("pacman-err"), QString());
    check(applyAndWait(), "failed core apply: apply settled");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("System update failed"))
              && backend.systemUpdateStatus().contains(
                     QStringLiteral("already applied"))
              && backend.systemUpdateStatus().contains(
                     QStringLiteral("Restart to use"))
              && latchBoot() == bootId(),
          "failed core apply: restart advice + latch kept ("
              + backend.systemUpdateStatus() + ")");

    // 21. Failed apply, complete non-core set only: no restart
    //     claim is earned, and none may be invented.
    clearLatch();
    steer(QStringLiteral("pacman-out"),
          QStringLiteral("Packages (1) htop-3.3-1\n"
                         "(1/1) upgrading htop "
                         "[######################] 100%\n"));
    check(applyAndWait(), "failed non-core apply: apply settled");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("System update failed"))
              && !backend.systemUpdateStatus().contains(
                     QStringLiteral("Restart to use"))
              && latchBoot().isEmpty(),
          "failed non-core apply: no restart claim/latch ("
              + backend.systemUpdateStatus() + ")");

    // 22. Failed apply, partial set: a kernel may sit in the
    //     unseen tail, so the advice is conservative; a failure
    //     with nothing applied (auth shape, case 5) earns none.
    steer(QStringLiteral("pacman-out"),
          QStringLiteral("Packages (3) htop-3.3-1 linux-6.13-1 x-1-1\n"
                         "(1/3) upgrading htop "
                         "[######################] 100%\n"));
    check(applyAndWait(), "failed partial apply: apply settled");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("Restart to use")),
          "failed partial apply: conservative restart advice ("
              + backend.systemUpdateStatus() + ")");
    clearLatch();
    steer(QStringLiteral("pacman-out"), QString());
    check(applyAndWait(), "failed empty apply: apply settled");
    check(!backend.systemUpdateStatus().contains(
              QStringLiteral("Restart to use"))
              && latchBoot().isEmpty(),
          "failed empty apply: no restart claim/latch ("
              + backend.systemUpdateStatus() + ")");

    // 23. Earlier latch + later failed apply that applied
    //     nothing (security batch39): backend38 kept the latch
    //     note on the success/nothing-to-do paths but the
    //     failure path overwrote the status with plain
    //     "failed", hiding a still-pending kernel restart.
    {
        QSettings st(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-store"));
        st.setValue(QStringLiteral("restart/bootId"), bootId());
        st.sync();
    }
    steer(QStringLiteral("pacman-out"), QString());
    check(applyAndWait(), "latched failed empty: apply settled");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("System update failed"))
              && backend.systemUpdateStatus().contains(
                     QStringLiteral("earlier update"))
              && latchBoot() == bootId(),
          "latched failed empty: earlier restart still shown ("
              + backend.systemUpdateStatus() + ")");
    clearLatch();

    // 24. Earlier latch + failed update CHECK (backend
    //     batch39): security39 kept the note on the failed
    //     apply path, but a failed check still overwrote the
    //     status with plain "Update check failed", hiding the
    //     pending kernel restart the same way. No checkupdates
    //     fake exists, so the check runs the fake pacman -Qu;
    //     exit 1 with error text is a real failure, not the
    //     silent no-updates shape.
    {
        QSettings st(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-store"));
        st.setValue(QStringLiteral("restart/bootId"), bootId());
        st.sync();
    }
    steer(QStringLiteral("pacman-exit"), QStringLiteral("1"));
    steer(QStringLiteral("pacman-out"), QString());
    steer(QStringLiteral("pacman-err"),
          QStringLiteral("error: failed to synchronize all databases\n"));
    backend.checkSystemUpdates();
    check(waitFor([&] { return !backend.systemUpdateBusy(); }),
          "latched failed check: check settled");
    check(backend.systemUpdateStatus().contains(
              QStringLiteral("Update check failed"))
              && backend.systemUpdateStatus().contains(
                     QStringLiteral("earlier update"))
              && latchBoot() == bootId(),
          "latched failed check: earlier restart still shown ("
              + backend.systemUpdateStatus() + ")");
    clearLatch();
    steer(QStringLiteral("pacman-err"), QString());

    // 25. Earlier latch + preflight refusal (backend batch40):
    //     batch39 kept the note on failed check/apply, but the
    //     tool-missing preflights (check: no checkupdates/
    //     pacman; apply: no pkexec/pacman/sh) still overwrote
    //     the status plain, hiding the pending kernel restart.
    //     Stripping PATH hides the fakes; the runner already
    //     guarantees no real trusted pkexec/pacman exists.
    {
        QSettings st(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-store"));
        st.setValue(QStringLiteral("restart/bootId"), bootId());
        st.sync();
    }
    {
        const QByteArray savedPath = qgetenv("PATH");
        qputenv("PATH", "/nonexistent");
        backend.applySystemUpdates();
        check(backend.systemUpdateStatus().contains(
                  QStringLiteral("pkexec is not installed"))
                  && backend.systemUpdateStatus().contains(
                         QStringLiteral("earlier update"))
                  && latchBoot() == bootId(),
              "latched apply preflight: earlier restart still "
              "shown (" + backend.systemUpdateStatus() + ")");
        backend.checkSystemUpdates();
        check(backend.systemUpdateStatus().contains(
                  QStringLiteral("cannot be checked"))
                  && backend.systemUpdateStatus().contains(
                         QStringLiteral("earlier update"))
                  && latchBoot() == bootId(),
              "latched check preflight: earlier restart still "
              "shown (" + backend.systemUpdateStatus() + ")");
        qputenv("PATH", savedPath);
    }
    clearLatch();

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
