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
// Dry-run/preview is a dev/QA opt-in with ONE switch:
// VISION_INSTALLER_DRY_RUN, parsed by value in the backend (the
// single source of truth QML reads). Only an explicit truthy
// value enables it — "=0", empty, or junk never does. The root
// launch wrapper (glass-installer-root) refuses to start with
// the variable set, and pkexec scrubs the environment anyway,
// so the shipped root installer can never enter preview.
inline bool dryRunEnvEnabled(const QString& value) {
    const QString v = value.trimmed().toLower();
    return v == QStringLiteral("1") || v == QStringLiteral("true")
        || v == QStringLiteral("yes") || v == QStringLiteral("on");
}

// Backend gate for every destructive entry point
// (startInstall/startInstall2/diskOp), checked before anything
// else so no caller can talk the backend out of the env state:
//  - preview env on + real run requested: refuse the destructive
//    op outright (preview session writes nothing, period — a
//    real install relaunches without the variable);
//  - preview env off + simulation requested: refuse the
//    simulation (dry-run is never exposed in a real install,
//    and simulation skips the root/ERASE checks).
enum class DryRunGate { Allow, RefuseDestructive, RefuseSimulation };

inline DryRunGate dryRunGate(bool envEnabled, bool requestedDryRun) {
    if (envEnabled && !requestedDryRun)
        return DryRunGate::RefuseDestructive;
    if (!envEnabled && requestedDryRun)
        return DryRunGate::RefuseSimulation;
    return DryRunGate::Allow;
}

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
    return mountpoint != QStringLiteral("/mnt")
        && !mountpoint.startsWith(QStringLiteral("/mnt/"));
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

// Compose the TARGET /etc/pacman.conf from the live system's:
// drop any [glassos] section (build-time file:// repo that does
// not exist on the installed system) and guarantee a [visionos]
// section is present and last, so Store/System Update can always
// reach the Vision repo even if the live config was stock.
inline QString targetPacmanConf(const QString& liveConf) {
    QStringList kept;
    bool skipping = false;
    bool hasVisionos = false;
    for (const QString& line : liveConf.split(QLatin1Char('\n'))) {
        const QString t = line.trimmed();
        if (t.startsWith(QLatin1Char('[')) && t.endsWith(QLatin1Char(']'))) {
            skipping = (t == QStringLiteral("[glassos]"));
            if (t == QStringLiteral("[visionos]")) hasVisionos = true;
        }
        if (!skipping) kept << line;
    }
    QString out = kept.join(QLatin1Char('\n'));
    if (!out.endsWith(QLatin1Char('\n'))) out += QLatin1Char('\n');
    if (!hasVisionos) {
        out += QStringLiteral(
            "\n# Vision OS updates (Actions-built pacman repo on\n"
            "# GitHub Pages), last so it never shadows official repos.\n"
            "[visionos]\n"
            "SigLevel = Required TrustedOnly\n"
            "Server = https://gutsofpratik.github.io/Vision-OS/$arch\n");
    }
    return out;
}

} // namespace installer_safety
