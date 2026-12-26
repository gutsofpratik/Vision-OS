// Backend batch934: Disks size text must promote to the next
// unit when one-decimal rounding reaches 1000.0 -- a volume of
// 999,999 B read "1000.0 KB" and 999.96 MB read "1000.0 MB"
// instead of "1.0 MB" / "1.0 GB". Real DisksBackend fed by a
// fake lsblk (harness gate) listing unmounted partitions of
// boundary sizes; totalText is the user-visible size.
#include "backend.h"
#include <QDir>
#include <QFile>
#include <QGuiApplication>
#include <QTemporaryDir>
#include <QThread>
#include <cstdio>

static int failures = 0;
static void check(const char* name, bool ok) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    std::fflush(stdout);
    if (!ok) ++failures;
}

int main(int argc, char** argv) {
    QGuiApplication app(argc, argv);
    QTemporaryDir tmp;
    if (!tmp.isValid()) return 2;
    const QString fakeBin = tmp.path() + QStringLiteral("/bin");
    QDir().mkpath(fakeBin);
    // Unmounted ext4 partitions; sizes chosen on/near the
    // rounding boundary of each unit.
    const char* json =
        "{\"blockdevices\":["
        "{\"path\":\"/dev/fake1\",\"type\":\"part\",\"size\":999,"
        "\"fstype\":\"ext4\",\"label\":\"B999\"},"
        "{\"path\":\"/dev/fake2\",\"type\":\"part\",\"size\":1000,"
        "\"fstype\":\"ext4\",\"label\":\"KB1\"},"
        "{\"path\":\"/dev/fake3\",\"type\":\"part\",\"size\":999999,"
        "\"fstype\":\"ext4\",\"label\":\"KBEdge\"},"
        "{\"path\":\"/dev/fake4\",\"type\":\"part\",\"size\":1500000,"
        "\"fstype\":\"ext4\",\"label\":\"MB15\"},"
        "{\"path\":\"/dev/fake5\",\"type\":\"part\",\"size\":999949999,"
        "\"fstype\":\"ext4\",\"label\":\"MB999\"},"
        "{\"path\":\"/dev/fake6\",\"type\":\"part\",\"size\":999960000,"
        "\"fstype\":\"ext4\",\"label\":\"GBEdge\"},"
        "{\"path\":\"/dev/fake7\",\"type\":\"part\","
        "\"size\":999999999999,\"fstype\":\"ext4\",\"label\":\"TBEdge\"}"
        "]}";
    QFile fake(fakeBin + QStringLiteral("/lsblk"));
    if (!fake.open(QIODevice::WriteOnly)) return 2;
    fake.write("#!/bin/sh\ncat <<'JSON'\n");
    fake.write(json);
    fake.write("\nJSON\n");
    fake.close();
    QFile::setPermissions(fakeBin + QStringLiteral("/lsblk"),
                          QFileDevice::ReadOwner
                              | QFileDevice::WriteOwner
                              | QFileDevice::ExeOwner);
    qputenv("GLASS_DISKS_TEST_HARNESS", "1");
    qputenv("PATH", (fakeBin + QStringLiteral(":")
                     + QString::fromLocal8Bit(qgetenv("PATH")))
                        .toLocal8Bit());

    DisksBackend disks;
    auto totalFor = [&](const QString& label) {
        for (const QVariant& v : disks.mounts()) {
            const QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("name")).toString() == label)
                return m.value(QStringLiteral("totalText")).toString();
        }
        return QStringLiteral("<missing>");
    };
    for (int i = 0; i < 500 && totalFor(QStringLiteral("B999"))
                                    == QStringLiteral("<missing>");
         ++i) {
        QCoreApplication::processEvents();
        QThread::msleep(10);
    }
    auto expect = [&](const char* label, const char* want) {
        const QString got = totalFor(QString::fromLatin1(label));
        std::printf("  %s -> %s (want %s)\n", label,
                    qPrintable(got), want);
        check(label, got == QString::fromLatin1(want));
    };
    expect("B999", "999 B");
    expect("KB1", "1.0 KB");
    expect("KBEdge", "1.0 MB");
    expect("MB15", "1.5 MB");
    expect("MB999", "999.9 MB");
    expect("GBEdge", "1.0 GB");
    expect("TBEdge", "1.0 TB");
    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
