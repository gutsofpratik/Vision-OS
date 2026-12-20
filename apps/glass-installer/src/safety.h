#pragma once
// Installer input safety: every value that reaches a root command,
// a passwd/shadow field, or a target config file is validated here,
// never trusted from the QML caller. Header-only + QtCore-only so
// tests/safety-test.cpp can exercise it without the full backend.
//
// Contract: commands are argv lists end to end (no shell anywhere
// in the installer). These helpers are the second line of defence
// for the places argv alone is not enough:
//  - chpasswd reads "user:password" LINES on stdin, so a newline
//    in the password would inject a second line (e.g. root:...).
//  - useradd -c writes the full name into /etc/passwd, where ':'
//    and control characters corrupt the field structure.
//  - diskOp partition paths must belong to the selected disk
//    exactly, not merely share a string prefix (/dev/sda is a
//    prefix of /dev/sdab1, a different disk's partition).
#include <QMap>
#include <QRegularExpression>
#include <QSet>
#include <QString>
#include <QStringList>
#include <cmath>
#include <functional>

namespace installer_safety {

inline bool hasControl(const QString& s) {
    for (const QChar c : s)
        if (c.unicode() < 0x20 || c.unicode() == 0x7f) return true;
    return false;
}

inline bool validUsername(const QString& u) {
    static const QRegularExpression re(R"(^[a-z_][a-z0-9_-]{0,31}$)");
    return re.match(u).hasMatch() && u != QStringLiteral("root");
}

// Password policy: at least 8 characters (NIST SP 800-63B floor;
// no composition rules), at most 128, no control characters
// (newline = chpasswd line injection, see header), and not the
// account name itself. Returns "" when acceptable, else a
// user-facing reason. The caller wraps it in tr() contexts by
// matching on the returned key strings below.
inline QString passwordError(const QString& password,
                             const QString& username) {
    if (hasControl(password))
        return QStringLiteral("control");
    if (password.size() < 8)
        return QStringLiteral("short");
    if (password.size() > 128)
        return QStringLiteral("long");
    if (!username.isEmpty()
        && password.compare(username, Qt::CaseInsensitive) == 0)
        return QStringLiteral("username");
    return {};
}

// Full name for the GECOS field: free text, but ':' is the passwd
// field separator and control characters (incl. newline) corrupt
// /etc/passwd. Returns the trimmed name capped at 64 chars, or ""
// when the input is unusable (caller falls back to the username).
inline QString cleanFullName(const QString& fullName) {
    const QString name = fullName.trimmed();
    if (name.isEmpty() || hasControl(name)
        || name.contains(QLatin1Char(':')))
        return {};
    return name.left(64);
}

// Password hint: shown on the login screen, stored in a file in
// the new home. Single line, bounded.
inline bool validHint(const QString& hint) {
    return hint.size() <= 256 && !hasControl(hint);
}

inline bool validTimezone(const QString& tz) {
    static const QRegularExpression re(
        R"(^(UTC|[A-Za-z]+/[A-Za-z_+-]+(/[A-Za-z_+-]+)?)$)");
    return re.match(tz).hasMatch();
}

inline bool validAvatarColor(const QString& color) {
    static const QRegularExpression re(R"(^#[0-9A-Fa-f]{6}$)");
    return re.match(color).hasMatch();
}

// Whole-disk device path shape (/dev/sda, /dev/nvme0n1,
// /dev/mmcblk0, /dev/vda). Membership in the lsblk list is checked
// separately by the backend; this only rejects shell/path junk.
inline bool validDiskPath(const QString& disk) {
    static const QRegularExpression re(
        R"(^/dev/(nvme\d+n\d+|mmcblk\d+|[a-z]+)$)");
    return re.match(disk).hasMatch();
}

// True only when `part` is partition N>=1 of exactly `disk`:
// /dev/sda1 of /dev/sda, /dev/nvme0n1p2 of /dev/nvme0n1.
// Prefix lookalikes (/dev/sdab1, /dev/nvme0n12p1) are rejected.
inline bool partitionBelongs(const QString& disk, const QString& part) {
    if (!validDiskPath(disk) || !part.startsWith(disk)) return false;
    QString rest = part.mid(disk.size());
    const bool pSep = disk.contains(QStringLiteral("nvme"))
                   || disk.contains(QStringLiteral("mmcblk"));
    if (pSep) {
        if (!rest.startsWith(QLatin1Char('p'))) return false;
        rest = rest.mid(1);
    }
    if (rest.isEmpty() || rest.size() > 3) return false;
    for (const QChar c : rest)
        if (!c.isDigit()) return false;
    return rest.toInt() >= 1 && !rest.startsWith(QLatin1Char('0'));
}

// Resolve a mounted device to the physical whole disk(s) under
// it, through device-mapper layers: a LUKS root is /dev/mapper/*
// (canonical /dev/dm-N) whose slave is the LUKS partition; an LVM
// root's slaves are every PV (possibly on several disks); LUKS on
// LVM and md RAID nest the same way. The backend builds the graph
// from /sys/class/block (slaves/ + partition parents); this walk
// is pure so the test harness can exercise it. Names are bare
// kernel names ("dm-0", "nvme0n1p2"), not /dev paths.
//
// resolved=false means the walk hit a device it cannot account
// for (unknown name, mapper with no slaves, cycle): the caller
// must fail closed and refuse every disk, because the live/system
// disk might be any of them. Loop/ram/zram leaves (the archiso
// squashfs is /dev/loop0) resolve to no disk: they are not
// erasable hardware and the medium under them is protected via
// its own mount.
struct BackingDisks {
    QSet<QString> disks; // bare whole-disk names, e.g. "nvme0n1"
    bool resolved = false;
};

inline BackingDisks backingDisks(
    const QString& name, const QMap<QString, QStringList>& slaves,
    const QMap<QString, QString>& partitionParent) {
    BackingDisks out;
    out.resolved = true;
    // DFS with grey/black marking: revisiting a finished node
    // (diamond graph, e.g. two legs over one disk) is fine;
    // revisiting a node on the current path is a cycle.
    QSet<QString> onPath, done;
    std::function<void(const QString&)> walk =
        [&](const QString& cur) {
            if (done.contains(cur)) return;
            if (onPath.contains(cur)) {
                out.resolved = false;
                return;
            }
            static const QRegularExpression loopLike(
                R"(^(loop|ram|zram)\d+$)");
            if (loopLike.match(cur).hasMatch()) {
                done.insert(cur);
                return;
            }
            onPath.insert(cur);
            const QStringList sl = slaves.value(cur);
            if (!sl.isEmpty()) {
                for (const QString& s : sl) walk(s);
            } else if (partitionParent.contains(cur)) {
                walk(partitionParent.value(cur));
            } else if (!slaves.contains(cur)
                       || cur.startsWith(QStringLiteral("dm-"))
                       || QRegularExpression(R"(^md\d+$)")
                              .match(cur)
                              .hasMatch()) {
                // Leaf the graph cannot account for: unknown
                // name, or mapper/md with no slaves recorded.
                out.resolved = false;
            } else {
                out.disks.insert(cur);
            }
            onPath.remove(cur);
            done.insert(cur);
        };
    walk(name);
    return out;
}

// Pseudo-disks lsblk reports with TYPE=disk that are not disks
// at all: zram/ram (compressed-RAM swap, Pratik VMware Dec 20:
// /dev/zram0 4 GB listed as a "Protected" install target) and
// loop devices. They never belong in the disk list, whatever
// lsblk calls them.
inline bool isPseudoDisk(const QString& nameOrPath) {
    const QString name = nameOrPath.section(QLatin1Char('/'), -1);
    static const QRegularExpression pseudo(
        R"(^(zram|ram|loop)\d+$)");
    return pseudo.match(name).hasMatch();
}

inline bool isListableDisk(const QString& type, const QString& name) {
    return type == QStringLiteral("disk") && !isPseudoDisk(name);
}

// Live ISO session? The kernel cmdline archiso boots with
// (archisolabel=/archisobasedir=, profile/efiboot entries) or
// the archiso mount tree itself. This distinction is the whole
// protected-disk rule:
//  - LIVE: the running system is the ISO medium + RAM overlay.
//    ONLY the actual ISO medium (/run/archiso/bootmnt backing
//    disk) is protected. A stale target disk from a failed
//    attempt is a valid erase target even when the desktop or
//    systemd-gpt-auto has automounted its partitions (ESP at
//    /efi, VISION_ROOT under /run/media/<user>/, swap active):
//    the installer unmounts/swapoffs the target before any
//    destructive step. Protecting /efi in live mode is what
//    kept Pratik's 40 GB /dev/sda "Protected: Live / system
//    disk" after 30c9b51b, which only exempted /run/archiso/*
//    and /run/media VISION_* mounts.
//  - INSTALLED (installer run from a real system): /, /boot,
//    the ESP and real-disk swap protect their disks and fail
//    closed when unresolvable, exactly as before.
inline bool isLiveSession(const QString& cmdline,
                          const QStringList& mountpoints) {
    if (cmdline.contains(QStringLiteral("archisolabel="))
        || cmdline.contains(QStringLiteral("archisobasedir=")))
        return true;
    for (const QString& mp : mountpoints)
        if (mp == QStringLiteral("/run/archiso")
            || mp.startsWith(QStringLiteral("/run/archiso/")))
            return true;
    return false;
}

// Does a mount at this mountpoint protect its backing disk?
inline bool mountProtectsDisk(const QString& mountpoint, bool live) {
    if (live)
        return mountpoint == QStringLiteral("/run/archiso/bootmnt")
            || mountpoint.startsWith(
                   QStringLiteral("/run/archiso/bootmnt/"));
    return mountpoint == QStringLiteral("/")
        || mountpoint == QStringLiteral("/boot")
        || mountpoint == QStringLiteral("/boot/efi")
        || mountpoint == QStringLiteral("/efi");
}

// Does an active swap area protect its backing disk? Live: no
// (zram swap is RAM; a stale swap partition on the target is
// swapoff'd before erasing). Installed: real disks yes,
// pseudo-disks have no disk to protect.
inline bool swapProtectsDisk(const QString& sourceName, bool live) {
    return !live && !sourceName.isEmpty()
        && !isPseudoDisk(sourceName);
}

// One /proc/mounts fact, already canonicalised by the backend:
// sourceName is the bare kernel name ("sda1", "sr0", "dm-0") or
// "" for a non-device source (overlay/tmpfs); sourceResolved is
// false when a /dev source could not be canonicalised.
struct MountFact {
    QString sourceName;
    QString mountpoint;
    bool sourceResolved = true;
};

struct ProtectedFacts {
    QSet<QString> disks; // bare whole-disk names
    bool unresolved = false;
};

// The protected set, pure over mount/swap facts + the block
// graph so the exact VMware layout (sda1 VISION_EFI at /efi,
// sda2 VISION_ROOT automounted, sr0 ISO at bootmnt, zram0 swap)
// is a unit fixture, not a hope. Unresolved only when a mount
// that protects (per above) cannot be accounted for: in live
// mode that is the ISO medium alone, never a stale target.
inline ProtectedFacts protectedFromFacts(
    const QList<MountFact>& mounts,
    const QStringList& swapSourceNames,
    const QMap<QString, QStringList>& slaves,
    const QMap<QString, QString>& partitionParent, bool live) {
    ProtectedFacts out;
    auto protect = [&](const QString& name) {
        const BackingDisks backing =
            backingDisks(name, slaves, partitionParent);
        if (!backing.resolved) out.unresolved = true;
        out.disks.unite(backing.disks);
    };
    for (const MountFact& m : mounts) {
        if (!mountProtectsDisk(m.mountpoint, live)) continue;
        if (!m.sourceResolved) {
            out.unresolved = true;
            continue;
        }
        if (m.sourceName.isEmpty()) continue; // overlay/tmpfs
        protect(m.sourceName);
    }
    for (const QString& name : swapSourceNames)
        if (swapProtectsDisk(name, live)) protect(name);
    return out;
}

// A previous attempt's VISION_EFI/VISION_ROOT partitions
// automounted by the desktop (/run/media/<user>/, /media/<user>/,
// udisks appends a digit on label collision: VISION_ROOT1).
inline bool isStaleVisionMount(const QString& mountpoint) {
    static const QRegularExpression staleVision(
        R"(^/(run/)?media/[^/]+/VISION_(EFI|ROOT)\d*(/.*)?$)");
    return staleVision.match(mountpoint).hasMatch();
}

// A mountpoint that blocks erasing/partitioning its disk.
// Live: only the ISO medium mount blocks (its disk is also in
// the protected set; this is the second line if resolution
// missed it). Every other mount on a target — stale /efi ESP,
// /run/media VISION_*, /mnt tree, active [SWAP] — is unmounted
// or swapoff'd before the destructive steps, never a refusal.
// Installed: every real mount blocks, including active swap
// ("[SWAP]" in lsblk), except the installer's own /mnt target
// tree and stale VISION automounts, which are unmounted first.
inline bool mountBlocksInstall(const QString& mountpoint, bool live) {
    if (mountpoint.isEmpty()) return false;
    if (live)
        return mountpoint == QStringLiteral("/run/archiso/bootmnt")
            || mountpoint.startsWith(
                   QStringLiteral("/run/archiso/bootmnt/"));
    if (mountpoint == QStringLiteral("/mnt")
        || mountpoint.startsWith(QStringLiteral("/mnt/")))
        return false;
    if (isStaleVisionMount(mountpoint)) return false;
    return true;
}

inline bool mountBlocksInstall(const QString& mountpoint) {
    return mountBlocksInstall(mountpoint, false);
}

// Why a listed disk cannot be selected, as a stable key the
// backend maps to a translated string; "" = selectable.
// mountpoints is every mountpoint in the disk's lsblk tree.
inline QString diskRefusalReason(
    const QString& path, bool readOnly, qint64 sizeBytes,
    const QStringList& mountpoints, const ProtectedFacts& prot,
    bool live) {
    const QString name = path.section(QLatin1Char('/'), -1);
    if (prot.unresolved || prot.disks.contains(name))
        return QStringLiteral("live");
    if (readOnly) return QStringLiteral("readonly");
    for (const QString& mp : mountpoints)
        if (mountBlocksInstall(mp, live))
            return QStringLiteral("inuse");
    if (sizeBytes < (qint64(16) << 30))
        return QStringLiteral("small");
    return {};
}

inline bool isMntMount(const QString& mountpoint) {
    return mountpoint == QStringLiteral("/mnt")
        || mountpoint.startsWith(QStringLiteral("/mnt/"));
}

// Partition size from QML is a double: reject NaN/inf/absurd
// values and format it for sgdisk without locale or scientific
// notation ("+1.50GiB" style input sgdisk accepts; we emit the
// bare number). Returns "" when out of range.
inline QString sizeGiBArg(double sizeGiB) {
    if (!std::isfinite(sizeGiB) || sizeGiB < 1.0 || sizeGiB > 65536.0)
        return {};
    QString s = QString::number(sizeGiB, 'f', 2);
    while (s.endsWith(QLatin1Char('0'))) s.chop(1);
    if (s.endsWith(QLatin1Char('.'))) s.chop(1);
    return s;
}

// Partition label for sgdisk -c: keep it to a conservative set.
inline QString cleanPartitionName(const QString& name) {
    QString out = QString(name).replace(
        QRegularExpression(R"([^A-Za-z0-9 _-])"), QStringLiteral("_"));
    out = out.trimmed().left(32);
    return out.isEmpty() ? QStringLiteral("VISION") : out;
}

// Disk identity for the irreversible erase click (batch22 P1-1):
// model + size alone cannot tell twin same-model same-size disks
// apart, and there is deliberately no typed confirmation
// (Pratik, Dec 20). Every surface that names the target — disk
// row, summary, erase sheet — carries path + transport + serial
// too. Missing facts are stated, never invented or silently
// dropped: a VM disk with no serial reads "Serial unavailable",
// so the user knows that distinguisher is absent and must rely
// on path/transport/contents. Control characters from device
// strings are stripped so a crafted label cannot forge lines.
inline QString cleanIdentityField(const QString& v, int cap = 96) {
    QString out;
    for (const QChar c : v.trimmed())
        if (c.unicode() >= 0x20 && c.unicode() != 0x7f) out += c;
    return out.trimmed().left(cap);
}

inline QString diskIdentityText(const QString& model,
                                const QString& sizeText,
                                const QString& path,
                                const QString& transport,
                                const QString& serial) {
    const QString m = cleanIdentityField(model);
    const QString sz = cleanIdentityField(sizeText, 32);
    const QString dev = cleanIdentityField(path, 64);
    const QString tran = cleanIdentityField(transport, 32);
    const QString ser = cleanIdentityField(serial, 64);
    QStringList parts;
    parts << (m.isEmpty() ? QStringLiteral("Unknown disk") : m)
          + (sz.isEmpty() ? QString() : QStringLiteral(" ") + sz);
    if (!dev.isEmpty()) parts << dev;
    parts << (tran.isEmpty() ? QStringLiteral("Transport unknown")
                             : tran.toUpper());
    parts << (ser.isEmpty() ? QStringLiteral("Serial unavailable")
                            : QStringLiteral("Serial ") + ser);
    return parts.join(QStringLiteral("  ·  "));
}

// Existing-contents line for summary/erase sheet: what is on the
// disk right now, by partition label, so "the one with Windows
// on it" is recognisable before it is erased. Empty list is
// stated as none, not left blank.
inline QString existingContentsText(const QStringList& partitions) {
    QStringList clean;
    for (const QString& part : partitions) {
        const QString c = cleanIdentityField(part, 160);
        if (!c.isEmpty()) clean << c;
    }
    if (clean.isEmpty())
        return QStringLiteral("Existing partitions: none");
    return QStringLiteral("Existing partitions: ")
        + clean.join(QStringLiteral("; "));
}

// Disk identity re-verification (security batch22 P1-1,
// relaxed Dec 20 for VMware): showing the serial at the erase
// click is not enough — the erase target itself must be the
// disk that was selected. The UI freezes the identity at
// selection time and passes it back; the backend re-probes
// and refuses on any mismatch, so a device rename or swap
// between selection and wipefs can never erase the wrong disk.
//
// Serial/WWN/by-id are verified ONLY when the disk reported
// them at selection: VMware/virtual disks often report none
// ("This disk does not have a serial wwn etc" blocked Pratik's
// install), and absence must never make a disk uninstallable.
// Safety without them rests on what is always present and
// always checked: the explicitly selected device path, the
// exact size frozen at selection, the model when reported,
// the protected live/system-disk refusal, the mounted-root
// refusal, and the Summary "Erase and Install" confirmation.
// A serial/WWN/by-id that WAS present and then changes or
// vanishes is still a mismatch, never a pass; one that only
// appears on re-probe is fine. Returns "" when the fresh
// probe is the selected disk, else a key the backend maps to
// a user-facing message: "unverifiable" (no path, or no size
// frozen/read — never a missing serial), "mismatch-path",
// "mismatch-size", "mismatch-model", "mismatch-serial",
// "mismatch-wwn", "mismatch-by-id".
struct DiskIdentity {
    QString path;
    QString serial;
    QString wwn;
    QString byId;
    qint64 sizeBytes = 0; // exact lsblk size frozen at selection
    QString model;        // "" / "Unknown disk" = not reported
};

inline QString normalizedWwn(const QString& v) {
    QString s = cleanIdentityField(v, 64).toLower()
                    .remove(QLatin1Char('-'))
                    .remove(QLatin1Char(':'))
                    .remove(QLatin1Char(' '));
    if (s.startsWith(QStringLiteral("0x"))) s = s.mid(2);
    while (s.size() > 1 && s.startsWith(QLatin1Char('0')))
        s = s.mid(1);
    return s;
}

inline QString identityRefusal(const DiskIdentity& expected,
                               const DiskIdentity& fresh) {
    const QString expPath = cleanIdentityField(expected.path, 64);
    const QString freshPath = cleanIdentityField(fresh.path, 64);
    if (expPath.isEmpty() || freshPath.isEmpty())
        return QStringLiteral("unverifiable");
    if (expPath != freshPath)
        return QStringLiteral("mismatch-path");
    const QString expSerial = cleanIdentityField(expected.serial, 64);
    const QString freshSerial = cleanIdentityField(fresh.serial, 64);
    const QString expWwn = normalizedWwn(expected.wwn);
    const QString freshWwn = normalizedWwn(fresh.wwn);
    QString expById = cleanIdentityField(expected.byId, 256);
    QString freshById = cleanIdentityField(fresh.byId, 256);
    while (expById.endsWith(QLatin1Char('/'))) expById.chop(1);
    while (freshById.endsWith(QLatin1Char('/'))) freshById.chop(1);
    // Path + exact size are the always-present identity: both
    // must have been frozen/read, and the size must still
    // match byte for byte. (A fresh size of 0 also fails the
    // >= 16 GiB selectable check before this is reached.)
    if (expected.sizeBytes <= 0 || fresh.sizeBytes <= 0)
        return QStringLiteral("unverifiable");
    if (expected.sizeBytes != fresh.sizeBytes)
        return QStringLiteral("mismatch-size");
    // Model, when the disk reported one at selection, must
    // still match; "Unknown disk" is the backend's placeholder
    // for not-reported and is never a distinguisher.
    const QString expModel = cleanIdentityField(expected.model);
    const QString freshModel = cleanIdentityField(fresh.model);
    if (!expModel.isEmpty()
        && expModel != QStringLiteral("Unknown disk")
        && expModel.compare(freshModel, Qt::CaseInsensitive) != 0)
        return QStringLiteral("mismatch-model");
    // Serial/WWN/by-id: verified only when present at
    // selection (VMware disks report none and must install).
    // A frozen field that changed or vanished from the fresh
    // probe is a mismatch, not a pass. Extra fresh fields are
    // fine (a serial that only appears on re-probe does not
    // change the disk).
    if (!expSerial.isEmpty() && expSerial != freshSerial)
        return QStringLiteral("mismatch-serial");
    if (!expWwn.isEmpty() && expWwn != freshWwn)
        return QStringLiteral("mismatch-wwn");
    if (!expById.isEmpty() && expById != freshById)
        return QStringLiteral("mismatch-by-id");
    return {};
}

// Compose the TARGET /etc/pacman.conf from the live system's:
// drop any [glassos] section (build-time file:// repo that does
// not exist on the installed system) and guarantee a [visionos]
// section is present and last, so Store/System Update can always
// reach the Vision repo even if the live config was stock.
inline QString targetPacmanConf(const QString& liveConf) {
    // Section name of a header line, or "" if the line is not one.
    // A trailing "# comment" after the bracket still counts
    // ("[visionos] # mine"), matching the keyring scriptlet
    // (security batch23 P2-A): missing it left the section's
    // Required in place and appended a duplicate [visionos].
    // Known limit: a [visionos] defined only in an Include'd file
    // is invisible in this string; the explicit section appended
    // below still guarantees the target can reach the repo (the
    // included file may not exist on the installed system).
    const auto sectionName = [](const QString& t) -> QString {
        if (!t.startsWith(QLatin1Char('['))) return {};
        const int close = t.indexOf(QLatin1Char(']'));
        if (close < 0) return {};
        const QString rest = t.mid(close + 1).trimmed();
        if (!rest.isEmpty() && !rest.startsWith(QLatin1Char('#')))
            return {};
        return t.mid(1, close - 1).trimmed();
    };
    QStringList kept;
    bool skipping = false;
    bool hasVisionos = false;
    bool inVisionos = false;
    bool visionosSigSeen = false;
    for (const QString& line : liveConf.split(QLatin1Char('\n'))) {
        const QString t = line.trimmed();
        const QString section = sectionName(t);
        if (!section.isEmpty()) {
            // [visionos] without its own SigLevel would inherit the
            // global Required level and lock updates out: insert
            // Optional before the next section starts.
            if (inVisionos && !visionosSigSeen)
                kept << QStringLiteral("SigLevel = Optional");
            skipping = (section == QStringLiteral("glassos"));
            if (section == QStringLiteral("visionos")) hasVisionos = true;
            inVisionos = (section == QStringLiteral("visionos"));
            if (inVisionos) visionosSigSeen = false;
        }
        // Never install a Required [visionos] config: packages are
        // unsigned (signing deferred, Pratik Dec 20, 2026) and
        // Required would lock fresh installs out of updates
        // (docs/SECURITY_SIGNING.md). Force Optional.
        if (!skipping && inVisionos
            && (t.startsWith(QStringLiteral("SigLevel "))
                || t.startsWith(QStringLiteral("SigLevel\t"))
                || t.startsWith(QStringLiteral("SigLevel=")))) {
            kept << QStringLiteral("SigLevel = Optional");
            visionosSigSeen = true;
        } else if (!skipping) kept << line;
    }
    if (inVisionos && !visionosSigSeen)
        kept << QStringLiteral("SigLevel = Optional");
    QString out = kept.join(QLatin1Char('\n'));
    if (!out.endsWith(QLatin1Char('\n'))) out += QLatin1Char('\n');
    if (!hasVisionos) {
        out += QStringLiteral(
            "\n# Vision OS updates (Actions-built pacman repo on\n"
            "# GitHub Pages), last so it never shadows official repos.\n"
            "[visionos]\n"
            "SigLevel = Optional\n"
            "Server = https://gutsofpratik.github.io/Vision-OS/$arch\n");
    }
    return out;
}

} // namespace installer_safety
