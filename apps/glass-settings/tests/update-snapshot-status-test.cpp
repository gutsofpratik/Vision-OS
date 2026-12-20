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

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
