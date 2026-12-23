// Backend harness: async lsblk refresh (mounts list immediately,
// fresh lsblk merges in), guard refusals, and cancel of a running
// job via a fake smartctl on PATH (the only fake: a sleep script,
// so cancel/timeout kill a real child process). Real /proc/mounts
// and lsblk data otherwise. Run via tests/run-backend-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QSet>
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
// Security batch68 (testing67 race): the fake redirection
// creates the record before printf flushes, so existence alone
// read an empty receipt under load. Wait for the complete
// record: trailing BASH_ENV line present and newline-ended.
static bool waitForRecord(const QString& path) {
    auto complete = [&] {
        QFile rf(path);
        const QString c = rf.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(rf.readAll()) : QString();
        return c.contains("BASH_ENV=") && c.endsWith("\n");
    };
    for (int i = 0; i < 300 && !complete(); ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    return complete();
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
        fake.write("#!/bin/sh\ntouch \"$GLASS_FAKE_MARKER\"\nsleep 60\n");
        fake.close();
        QFile::setPermissions(fakeBin + "/smartctl",
                              QFileDevice::ReadOwner
                                  | QFileDevice::WriteOwner
                                  | QFileDevice::ExeOwner);
    }
    qputenv("PATH", (fakeBin + ":"
                     + QString::fromLocal8Bit(qgetenv("PATH"))).toLocal8Bit());
    const QString marker = tmp.path() + "/fake-smartctl-ran";
    qputenv("GLASS_FAKE_MARKER", marker.toLocal8Bit());
    qunsetenv("GLASS_DISKS_TEST_HARNESS");

    DisksBackend disks;
    // Constructor refresh is non-blocking: mounts are already listed
    // from /proc/mounts before lsblk lands.
    check(!disks.mounts().isEmpty(),
          "mounts listed immediately (async lsblk, no UI block)");
    check(waitFor([](DisksBackend& d) { return !d.refreshing(); }, disks),
          "lsblk merge finishes and clears refreshing");
    check(!disks.mounts().isEmpty(),
          "mounts still listed after lsblk merge");

    // Dec 23 photo regression: one row per device/UUID (btrfs
    // subvolumes merged), no efivars/kernel trees as disks.
    {
        QSet<QString> seenDev, seenUuid;
        bool dup = false, pseudo = false;
        for (const QVariant& v : disks.mounts()) {
            QVariantMap m = v.toMap();
            const QString dev = m.value("device").toString();
            const QString uuid = m.value("uuid").toString();
            if (dev.startsWith("/dev/")) {
                if (seenDev.contains(dev)) dup = true;
                seenDev.insert(dev);
            }
            if (!uuid.isEmpty()) {
                if (seenUuid.contains(uuid)) dup = true;
                seenUuid.insert(uuid);
            }
            const QString mp = m.value("mountPoint").toString();
            const QString fs = m.value("fsType").toString();
            if (fs == "efivarfs" || m.value("name").toString() == "efivars"
                || mp.startsWith("/sys/") || mp.startsWith("/proc/")
                || mp.startsWith("/dev/"))
                pseudo = true;
        }
        check(!dup, "no duplicate volume rows per device/UUID");
        check(!pseudo, "efivars/kernel trees are not listed as disks");
    }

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

    // PATH shadow refused (security batch41): without the harness
    // opt-in the temp-dir fake smartctl must never run and no
    // health claim may come from it.
    disks.checkSmart("/dev/fake-disk");
    waitFor([](DisksBackend& d) { return !d.busy(); }, disks);
    pump(200);
    check(!QFile::exists(marker)
              && !disks.smartStatus().contains("PASSED"),
          "PATH-shadow smartctl never runs without harness opt-in ("
              + disks.smartStatus() + ")");

    // SMART cancel: busy, then cancelled status + honest SMART state.
    qputenv("GLASS_DISKS_TEST_HARNESS", "1");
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

    // Reveal/copy/info: unknown and unmounted are refused exactly,
    // info text carries real fields, copy without a GUI clipboard
    // (this harness is a QCoreApplication) claims nothing.
    disks.revealVolume("/dev/no-such-volume-glass-test");
    check(disks.isError() && disks.status().contains("no longer listed"),
          "reveal unknown volume refused (" + disks.status() + ")");
    check(disks.volumeInfoText("/dev/no-such-volume-glass-test").isEmpty(),
          "info text empty for unknown volume");
    if (!rootDevice.isEmpty()) {
        const QString info = disks.volumeInfoText(rootDevice);
        check(info.contains("Device: " + rootDevice)
                  && info.contains("Mount Point: /")
                  && info.contains("Capacity: "),
              "info text has device/mount/capacity");
        disks.copyText(rootDevice, "device");
        check(disks.isError()
                  && disks.status().contains("Clipboard is not available"),
              "copy without GUI clipboard refused honestly");
        disks.copyText(QString(), "volume UUID");
        check(disks.isError()
                  && disks.status().contains("Nothing to copy"),
              "copy of unreported field refused");
    }
    for (const QVariant& v : disks.mounts()) {
        QVariantMap m = v.toMap();
        if (!m.value("mounted").toBool()) {
            disks.revealVolume(m.value("device").toString());
            check(disks.isError()
                      && disks.status().contains("not mounted"),
                  "reveal unmounted volume refused");
            break;
        }
    }

    // Handler open (security batch66): revealVolume used
    // QDesktopServices::openUrl, handing the mount point to the
    // user's file manager with the full env. Trusted xdg-open
    // (harness fake here) + scrubbed env instead.
    QString revealDevice, revealMount;
    for (const QVariant& v : disks.mounts()) {
        QVariantMap m = v.toMap();
        if (m.value("mounted").toBool()
                && !m.value("mountPoint").toString().isEmpty()) {
            revealDevice = m.value("device").toString();
            revealMount = m.value("mountPoint").toString();
            break;
        }
    }
    if (!revealDevice.isEmpty()) {
        const QString record = tmp.path() + "/xdg-record.txt";
        QFile xo(fakeBin + "/xdg-open");
        if (xo.open(QIODevice::WriteOnly)) {
            xo.write(("#!/bin/sh\n{ printf 'args:%s\\n' \"$*\"; "
                      "printf 'PATH=%s\\n' \"$PATH\"; "
                      "printf 'LD_PRELOAD=%s\\n' \"${LD_PRELOAD-}\"; "
                      "printf 'QT_PLUGIN_PATH=%s\\n' \"${QT_PLUGIN_PATH-}\"; "
                      "printf 'QML2_IMPORT_PATH=%s\\n' \"${QML2_IMPORT_PATH-}\"; "
                      "printf 'GLIBC_TUNABLES=%s\\n' \"${GLIBC_TUNABLES-}\"; "
                      "printf 'BASH_ENV=%s\\n' \"${BASH_ENV-}\"; "
                      "} > \"" + record + "\"\n").toUtf8());
            xo.close();
            QFile::setPermissions(fakeBin + "/xdg-open",
                                  QFileDevice::ReadOwner
                                      | QFileDevice::WriteOwner
                                      | QFileDevice::ExeOwner);
        }
        qputenv("GLASS_DISKS_TEST_HARNESS", "1");
        qputenv("LD_PRELOAD", "/tmp/evil.so");
        qputenv("BASH_ENV", "/tmp/evil.sh");
        qputenv("QT_PLUGIN_PATH", "/tmp/evil-plugins");
        qputenv("QML2_IMPORT_PATH", "/tmp/evil-qml");
        qputenv("GLIBC_TUNABLES", "glibc.malloc.check=3");
        disks.revealVolume(revealDevice, revealMount);
        waitForRecord(record);
        QFile rf(record);
        const QString rec = rf.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(rf.readAll()) : QString();
        check(!disks.isError()
                  && disks.status().contains(
                         "Opened " + revealMount + " in Files"),
              "disks handler reveal reports opened (" + disks.status() + ")");
        check(rec.contains("args:file://"),
              "disks handler xdg-open received mount point");
        check(rec.contains("PATH=/usr/local/sbin:/usr/local/bin:"
                           "/usr/sbin:/usr/bin:/sbin:/bin"),
              "disks handler PATH starts trusted");
        check(rec.contains("LD_PRELOAD=\n")
                  && rec.contains("BASH_ENV=\n"),
              "disks handler LD_PRELOAD/BASH_ENV stripped");
        check(rec.contains("QT_PLUGIN_PATH=\n")
                  && rec.contains("QML2_IMPORT_PATH=\n")
                  && rec.contains("GLIBC_TUNABLES=\n"),
              "disks trusted env scrubs qt plugin env");
    }

    std::printf("%s (%d failure(s))\n",
                failures == 0 ? "ALL PASS" : "FAILURES", failures);
    return failures == 0 ? 0 : 1;
}
