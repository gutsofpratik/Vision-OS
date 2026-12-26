// Volume-merge harness (backend batch703): btrfs subvolumes and
// bind aliases of ONE device merge into one row, but two cloned
// drives that share a filesystem UUID on different devices are
// two volumes -- neither may vanish into the other's row.
#include "volumemerge.h"
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}
static QVariantMap row(const QString& device, const QString& uuid,
                       const QString& mountPoint,
                       const QString& subvol = QString()) {
    return {{QStringLiteral("device"), device},
            {QStringLiteral("uuid"), uuid},
            {QStringLiteral("mountPoint"), mountPoint},
            {QStringLiteral("subvol"), subvol},
            {QStringLiteral("role"), QString()}};
}

int main() {
    const QString uuid = QStringLiteral("11111111-2222-3333-4444-555555555555");

    // Btrfs subvolumes of one device: one row, root kept, every
    // subvolume mount recorded.
    {
        const QVariantList out = disksmerge::mergeMountedVolumes({
            row("/dev/sda2", uuid, "/home", "@home"),
            row("/dev/sda2", uuid, "/", "@"),
            row("/dev/sda2", uuid, "/var/log", "@var-log")});
        check(out.size() == 1, "subvolumes of one device merge to one row");
        if (out.size() == 1) {
            const QVariantMap m = out.at(0).toMap();
            check(m.value("mountPoint").toString() == "/",
                  "root mount is the kept row");
            check(m.value("subvolumes").toStringList().size() == 3,
                  "all subvolume mounts recorded");
        }
    }

    // Bind alias of the same device merges too.
    {
        const QVariantList out = disksmerge::mergeMountedVolumes({
            row("/dev/sdb1", uuid, "/run/media/user/DATA"),
            row("/dev/sdb1", uuid, "/mnt/data-bind")});
        check(out.size() == 1, "bind alias of one device merges");
    }

    // Cloned drives: same UUID, different devices, both mounted.
    // Both volumes must stay listed with their own mount point.
    {
        const QVariantList out = disksmerge::mergeMountedVolumes({
            row("/dev/sdb1", uuid, "/run/media/user/DATA"),
            row("/dev/sdc1", uuid, "/run/media/user/DATA1")});
        check(out.size() == 2,
              "cloned drives sharing a UUID stay two rows");
        if (out.size() == 2) {
            check(out.at(0).toMap().value("device").toString() == "/dev/sdb1"
                      && out.at(1).toMap().value("device").toString()
                             == "/dev/sdc1",
                  "each cloned row keeps its own device");
            check(out.at(1).toMap().value("mountPoint").toString()
                      == "/run/media/user/DATA1",
                  "second cloned row keeps its own mount point");
        }
    }

    // No UUID known yet (lsblk not landed): device still merges.
    {
        const QVariantList out = disksmerge::mergeMountedVolumes({
            row("/dev/sda2", "", "/"),
            row("/dev/sda2", "", "/home"),
            row("/dev/sdb1", "", "/run/media/user/USB")});
        check(out.size() == 2, "uuid-less rows merge by device only");
    }

    // Non-device rows pass through untouched.
    {
        const QVariantList out = disksmerge::mergeMountedVolumes({
            row("tmpfs", "", "/run/user/1000"),
            row("/dev/sda2", uuid, "/")});
        check(out.size() == 2, "non-device rows pass through");
    }

    std::printf(failures ? "%d failure(s)\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
