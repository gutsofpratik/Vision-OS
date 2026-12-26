#pragma once
#include <QMap>
#include <QString>
#include <QStringList>
#include <QVariantList>
#include <QVariantMap>

// One physical filesystem = ONE volume row (Pratik Dec 23 photo:
// VISION_ROOT appeared five times). Btrfs subvolumes (@, @home,
// @snapshots, @var-log…) share one device/UUID and one label;
// they are mount points of the same volume, not separate volumes
// -- mac Disk Utility shows the volume once. Same for bind
// aliases. Keep the best mount ("/" first, then shortest) and
// record every subvolume mount on the kept row. Pure (QtCore
// only) so the harness can prove the merge without real mounts.
//
// Identity is device + UUID, never UUID alone (backend batch703):
// a cloned drive carries the same filesystem UUID as its source,
// so two cloned volumes mounted side by side (/dev/sdb1 and
// /dev/sdc1, both DATA) merged into one row and the second volume
// vanished from Disks entirely -- its mount point listed only as
// a "subvolume" of the first, so Unmount/Eject acted on the
// wrong drive. Subvolumes and bind aliases share the device
// string /proc/mounts reports, so device+UUID still merges them.
namespace disksmerge {

inline QVariantList mergeMountedVolumes(const QVariantList& mounts) {
    auto rank = [](const QVariantMap& m) {
        const QString mp = m.value(QStringLiteral("mountPoint")).toString();
        if (mp == QStringLiteral("/")) return 0;
        if (mp == QStringLiteral("/home")) return 1;
        return 2 + int(mp.size());
    };
    QMap<QString, int> bestByKey;
    QVariantList deduped;
    for (const QVariant& v : mounts) {
        QVariantMap m = v.toMap();
        const QString device = m.value(QStringLiteral("device")).toString();
        if (!device.startsWith(QStringLiteral("/dev/"))) {
            deduped << v; continue;
        }
        const QString uuid = m.value(QStringLiteral("uuid")).toString();
        const QString key = QStringLiteral("dev:") + device
            + QStringLiteral("|uuid:") + uuid;
        const QString sub = m.value(QStringLiteral("subvol")).toString();
        const QString mp = m.value(QStringLiteral("mountPoint")).toString();
        const QString entry = sub.isEmpty() ? mp
            : sub + QStringLiteral(" → ") + mp;
        if (!bestByKey.contains(key)) {
            m.insert(QStringLiteral("subvolumes"),
                     QStringList{entry});
            bestByKey.insert(key, deduped.size());
            deduped << m; continue;
        }
        const int idx = bestByKey.value(key);
        QVariantMap kept = deduped.at(idx).toMap();
        QStringList subs = kept.value(QStringLiteral("subvolumes"))
                               .toStringList();
        if (!subs.contains(entry)) subs << entry;
        if (rank(m) < rank(kept)) {
            m.insert(QStringLiteral("subvolumes"), subs);
            // A merged system volume is not a "data" volume
            // just because @home was seen first.
            if (m.value(QStringLiteral("mountPoint")).toString()
                    == QStringLiteral("/"))
                m.insert(QStringLiteral("role"), QString());
            deduped[idx] = m;
        } else {
            kept.insert(QStringLiteral("subvolumes"), subs);
            deduped[idx] = kept;
        }
    }
    return deduped;
}

} // namespace disksmerge
