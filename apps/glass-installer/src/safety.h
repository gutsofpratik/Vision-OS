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

// A mountpoint that blocks erasing/partitioning its disk. Every
// real mount blocks, including active swap ("[SWAP]" in lsblk):
// wipefs/sgdisk on a disk with a live filesystem or swap area is
// exactly the wrong-disk accident the refusal list exists to
// stop. The one exception is the installer's own target tree
// (/mnt, /mnt/*): a previous attempt may have left it mounted,
// and the installer unmounts it before any destructive step (and
// on cancel/failure), so it must not make the disk unselectable
// forever. A disk with mounts both inside and outside /mnt
// still blocks via the outside mount.
inline bool mountBlocksInstall(const QString& mountpoint) {
    if (mountpoint.isEmpty()) return false;
    if (mountpoint == QStringLiteral("/mnt")
        || mountpoint.startsWith(QStringLiteral("/mnt/")))
        return false;
    // A previous attempt's VISION_EFI/VISION_ROOT partitions
    // automounted by the desktop under /run/media/<user>/ are
    // stale target mounts, not user data: the installer
    // unmounts them before any destructive step, so they must
    // not make the target disk unselectable on retry.
    static const QRegularExpression staleVision(
        R"(^/run/media/[^/]+/VISION_(EFI|ROOT)(/.*)?$)");
    if (staleVision.match(mountpoint).hasMatch()) return false;
    return true;
}

inline bool isStaleVisionMount(const QString& mountpoint) {
    static const QRegularExpression staleVision(
        R"(^/run/media/[^/]+/VISION_(EFI|ROOT)(/.*)?$)");
    return staleVision.match(mountpoint).hasMatch();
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

// Fail-closed disk identity (security batch22 P1-1 remainder):
// showing the serial at the erase click is not enough — the
// erase target itself must be the disk that was selected. The
// UI freezes the strong identity (serial / WWN / /dev/disk/by-id
// link) at selection time and passes it back; the backend
// re-probes and refuses on any mismatch, so a device rename or
// swap between selection and wipefs can never erase the wrong
// disk. No strong field on either side is unverifiable and
// refuses too (stated in the UI as "Serial unavailable", never
// silently path-only): a disk that exposes no identity at all
// cannot be erased until it does. Returns "" when the fresh
// probe is the selected disk, else a key the backend maps to a
// user-facing message: "unverifiable", "mismatch-path",
// "mismatch-serial", "mismatch-wwn", "mismatch-by-id".
struct DiskIdentity {
    QString path;
    QString serial;
    QString wwn;
    QString byId;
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
    const bool expectedStrong = !expSerial.isEmpty()
        || !expWwn.isEmpty() || !expById.isEmpty();
    const bool freshStrong = !freshSerial.isEmpty()
        || !freshWwn.isEmpty() || !freshById.isEmpty();
    if (!expectedStrong || !freshStrong)
        return QStringLiteral("unverifiable");
    // Every frozen strong field must still be present and equal;
    // a field that vanished from the fresh probe is a mismatch,
    // not a pass. Extra fresh fields are fine (a serial that
    // only appears on re-probe does not change the disk).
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
