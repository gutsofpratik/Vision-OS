// Backend harness: async lsblk refresh (mounts list immediately,
// fresh lsblk merges in), guard refusals, and cancel of a running
// job via a fake smartctl on PATH (the only fake: a sleep script,
// so cancel/timeout kill a real child process). Real /proc/mounts
// and lsblk data otherwise. Run via tests/run-backend-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static void pump(int ms) {
    for (int i = 0; i < ms / 10; ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    QCoreApplication::processEvents();
}
static bool waitFor(bool (*pred)(DisksBackend&), DisksBackend& d,
                    int timeoutMs = 8000) {
    for (int i = 0; i < timeoutMs / 10; ++i) {
        if (pred(d)) return true;
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    return pred(d);
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) { std::printf("FAIL temp dir\n"); return 1; }

    // Fake smartctl that hangs: cancel must kill it and report
    // honestly instead of leaving "Reading SMART data…" forever.
    const QString fakeBin = tmp.path() + "/bin";
    QDir().mkpath(fakeBin);
    QFile fake(fakeBin + "/smartctl");
    if (fake.open(QIODevice::WriteOnly)) {
        fake.write("#!/bin/sh\nsleep 60\n");
        fake.close();
        QFile::setPermissions(fakeBin + "/smartctl",
                              QFileDevice::ReadOwner
                                  | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner);
    }
    qputenv("PATH", (fakeBin + ":"
                     + QString::fromLocal8Bit(qgetenv("PATH"))).toLocal8Bit());

    DisksBackend disks;
    // Constructor refresh is non-blocking: mounts are already listed
    // from /proc/mounts before lsblk lands.
    check(!disks.mounts().isEmpty(),
          "mounts listed immediately (async lsblk, no UI block)");
    check(waitFor([](DisksBackend& d) { return !d.refreshing(); }, disks),
          "lsblk merge finishes and clears refreshing");
    check(!disks.mounts().isEmpty(),
          "mounts still listed after lsblk merge");

    // Refresh again (also exercises the pending-refresh path).
    disks.refresh();
    disks.refresh();
    check(waitFor([](DisksBackend& d) { return !d.refreshing(); }, disks)
              && !disks.mounts().isEmpty(),
          "repeated refresh settles with mounts listed");

    // Guard: unmounting the root volume is refused in the backend.
    QString rootDevice;
    for (const QVariant& v : disks.mounts()) {
        QVariantMap m = v.toMap();
        if (m.value("mountPoint").toString() == "/")
            rootDevice = m.value("device").toString();
    }
    if (!rootDevice.isEmpty()) {
        disks.unmountVolume(rootDevice);
        check(disks.isError()
                  && disks.status().contains("Refused"),
              "root volume unmount refused (" + disks.status() + ")");
        disks.destructiveAction("Erase", rootDevice);
        check(disks.isError()
                  && disks.status().contains("never modified"),
              "root volume erase refused (" + disks.status() + ")");
    } else {
        check(true, "no / mount in this environment (guard checks skipped)");
    }

    // Cancel with nothing running is a harmless no-op.
    disks.cancelAction();
    check(!disks.busy(), "cancel while idle is a no-op");

    // SMART cancel: busy, then cancelled status + honest SMART state.
    disks.checkSmart("/dev/fake-disk");
    check(disks.busy(), "SMART job running (fake smartctl sleeping)");
    disks.cancelAction();
    check(waitFor([](DisksBackend& d) { return !d.busy(); }, disks),
          "cancel kills the running job");
    check(disks.status().contains("cancelled")
              && disks.smartStatus().contains("did not finish"),
          "cancel reported honestly (" + disks.status() + " / "
              + disks.smartStatus() + ")");

    // Non-device SMART is refused without running anything.
    disks.checkSmart("tmpfs");
    check(!disks.busy()
              && disks.smartStatus().contains("Not applicable"),
          "SMART on non-device refused");

    std::printf("%s (%d failure(s))\n",
                failures == 0 ? "ALL PASS" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
