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
#include <QByteArray>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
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
// for (unknown name, mapper with no slaves, cycle). That only
// means this mount contributes no protected disk; it never
// refuses other disks (Pratik, Dec 20: no fail-closed safety
// checks blocking the installer). Loop/ram/zram leaves (the archiso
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

// Did the lsblk disk-list run actually produce a trustworthy
// list? Returns "" only for a clean run (tool found, started,
// finished in time, normal exit 0) whose output is a JSON
// object carrying a blockdevices array -- an empty array then
// honestly means no disks. Anything else is a stable error key
// the backend maps to a surfaced message, so a missing /
// timed-out / crashed / nonzero / partial-JSON lsblk can never
// silently read as "No disks found." (backend batch59). A
// nonzero exit is an error even when the output parses: the
// list may be partial.
inline QString lsblkDisksError(bool toolFound, bool started,
                               bool timedOut, bool crashed,
                               int exitCode,
                               const QByteArray& output) {
    if (!toolFound) return QStringLiteral("missing");
    if (!started) return QStringLiteral("start");
    if (timedOut) return QStringLiteral("timeout");
    if (crashed) return QStringLiteral("crash");
    if (exitCode != 0) return QStringLiteral("exit");
    const QJsonDocument doc = QJsonDocument::fromJson(output);
    if (!doc.isObject()
        || !doc.object().value(QStringLiteral("blockdevices"))
                .isArray())
        return QStringLiteral("parse");
    return {};
}

// Live ISO session? The kernel cmdline archiso boots with
// (archisolabel=/archisobasedir=, profile/efiboot entries) or
// the archiso mount tree itself. Used to find the ISO medium
// via /dev/disk/by-label when the bootmnt source does not
// canonicalise. It does NOT gate disk selection: the only
// protected disk is the actual live ISO medium below, in any
// session (Pratik, Dec 20: "Ye bin faltu ka safety check sare
// hata do").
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

// The ONLY protected disk is the actual live ISO medium: the
// backing disk of /run/archiso/bootmnt. Nothing else protects
// a disk — not /, /boot, the ESP, swap, automounts, read-only
// or size (Pratik, Dec 20). A stale target disk from a failed
// attempt (VISION_EFI at /efi, VISION_ROOT automounted, swap
// active) is a valid erase target; the installer unmounts /
// swapoffs it before any destructive step.
inline bool mountProtectsDisk(const QString& mountpoint) {
    return mountpoint == QStringLiteral("/run/archiso/bootmnt")
        || mountpoint.startsWith(
               QStringLiteral("/run/archiso/bootmnt/"));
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
    QSet<QString> disks; // bare whole-disk names (ISO medium only)
};

// The protected set, pure over mount facts + the block graph so
// the exact VMware layout (sda1 VISION_EFI at /efi, sda2
// VISION_ROOT automounted, sr0 ISO at bootmnt, zram0 swap) is a
// unit fixture, not a hope. An unresolvable bootmnt source
// protects nothing and blocks nothing — never fail closed.
inline ProtectedFacts protectedFromFacts(
    const QList<MountFact>& mounts,
    const QMap<QString, QStringList>& slaves,
    const QMap<QString, QString>& partitionParent) {
    ProtectedFacts out;
    for (const MountFact& m : mounts) {
        if (!mountProtectsDisk(m.mountpoint)) continue;
        if (!m.sourceResolved || m.sourceName.isEmpty()) continue;
        out.disks.unite(backingDisks(m.sourceName, slaves,
                                     partitionParent)
                            .disks);
    }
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

// Why a listed disk cannot be selected, as a stable key the
// backend maps to a translated string; "" = selectable. The
// live ISO medium is the only refusal there is: no serial/WWN/
// by-id requirement, no read-only / in-use / too-small /
// unresolved-medium refusal (Pratik, Dec 20). Erasing a disk
// that physically cannot take the install fails at the real
// step with the real error, not at a pre-check.
inline QString diskRefusalReason(const QString& path,
                                 const ProtectedFacts& prot) {
    const QString name = path.section(QLatin1Char('/'), -1);
    if (prot.disks.contains(name))
        return QStringLiteral("live");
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

// Disk identity shown at the erase click: model + size + path,
// plus transport/serial when the disk reports them. A VM disk
// with no serial simply has no serial part — it is never a
// requirement and never stated as a defect (Pratik, Dec 20:
// "This disk does not have a serial wwn etc etc error why u
// add this bruh?"). Control characters from device strings are
// stripped so a crafted label cannot forge lines.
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
    if (!tran.isEmpty()) parts << tran.toUpper();
    if (!ser.isEmpty()) parts << QStringLiteral("Serial ") + ser;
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

// No disk-identity re-verification (serial/WWN/by-id) exists:
// Pratik ordered every such safety check removed Dec 20, 2026.
// The disk at the selected path is the disk that gets erased;
// only the live ISO medium is protected (above).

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
