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

// ---- Dependency-manifest installation (Pratik, Dec 21, 2026) ----
// "Fix name mat rakho, ek dependency list banao GitHub me, usse
// fetch krte rahega": the installer hardcodes NO package names,
// filenames or versions. At install start it fetches the
// dependency manifest fresh from GitHub (well-known URL in
// backend.cpp); the manifest lists the pacstrap targets and
// the full closure with exact current filename + URL + sha256
// + size per file. The installer downloads exactly that list
// into a local repo directory, checksum-verifies every file,
// and pacstraps from file:// only. If a generation flips
// mid-install and a download 404s, it re-fetches the manifest
// and resumes from the new list automatically (unchanged files
// already on disk are kept) -- the user never sees the 404
// failure that killed installs at 18% on Dec 20/21.
// Offline fallback (trivial, already present): a complete
// install repo carried on the ISO/live medium with the same
// manifest.json layout; used only when the manifest cannot be
// fetched. Contract: docs/INSTALL_MANIFEST.md.
enum class InstallSourceKind { None, LocalRepo, Manifest };

struct InstallSource {
    InstallSourceKind kind = InstallSourceKind::None;
    // Directory holding manifest.json, SHA256SUMS (local repo),
    // visionos-install.db.tar.gz and every package file.
    QString repoDir;
    QString manifestUrl; // Manifest only
    QString error;       // why None, for the honest refusal
};

inline bool validSha256Hex(const QString& s) {
    static const QRegularExpression re(R"(^[0-9a-f]{64}$)");
    return re.match(s).hasMatch();
}

struct InstallManifestEntry {
    QString name; // package name (database entry: "")
    QString file; // exact filename, basename only
    QString url;  // exact download URL (fetched manifest)
    QString mirrorUrl; // fallback URL (Arch mirror), may be ""
    QString sha256;
    qint64 size = 0;
};

struct InstallManifest {
    QString generation; // informational, e.g. "561.1"
    QStringList targets; // pacstrap targets, from the manifest
    InstallManifestEntry database;
    QList<InstallManifestEntry> packages; // full closure
    // Installer self-update set (Pratik, Dec 21 19:52 IST:
    // "installer me jab install ho usme system update bhi daal
    // do taki future installer me woh khudse update hojaye"):
    // additive schema-1 field listing glass-installer + its
    // Vision deps at this generation. NOT pacstrap targets --
    // the installed system never gets the installer. Optional:
    // older manifests lack it, older installers ignore it, and
    // a malformed set never fails the install manifest (it is
    // reported in selfUpdateError and simply not used).
    QList<InstallManifestEntry> selfUpdate;
    QString selfUpdateError; // "" = usable (or absent)
    QString error; // "" = valid
};

// Parse + validate the dependency manifest. Exact filenames +
// sha256 + size for the database and every package in the
// closure; duplicates and path traversal are rejected so
// downloads/checksums can never be aimed outside the repo dir.
// URLs are validated separately (fetched manifest only; a
// local ISO repo manifest needs none).
inline InstallManifest parseInstallManifest(const QByteArray& json) {
    InstallManifest out;
    const QJsonDocument doc = QJsonDocument::fromJson(json);
    if (!doc.isObject()) {
        out.error = QStringLiteral("manifest is not a JSON object");
        return out;
    }
    const QJsonObject o = doc.object();
    if (o.value(QStringLiteral("schema")).toInt(-1) != 1) {
        out.error = QStringLiteral("manifest schema is not 1");
        return out;
    }
    out.generation = o.value(QStringLiteral("generation")).toString();
    // Packaging publishes "pacstrap_targets"
    // (scripts/build-dependency-manifest.py); accept "targets"
    // too so a local ISO repo manifest can use either spelling.
    QJsonArray targetArray =
        o.value(QStringLiteral("pacstrap_targets")).toArray();
    if (targetArray.isEmpty())
        targetArray = o.value(QStringLiteral("targets")).toArray();
    for (const QJsonValue& v : targetArray) {
        const QString t = v.toString();
        static const QRegularExpression nameRe(
            R"(^[a-z0-9][a-z0-9@._+-]*$)");
        if (!nameRe.match(t).hasMatch()
            || out.targets.contains(t)) {
            out.error = QStringLiteral("manifest target invalid");
            return out;
        }
        out.targets << t;
    }
    if (out.targets.isEmpty()) {
        out.error = QStringLiteral("manifest has no targets");
        return out;
    }
    auto entry = [](const QJsonValue& v, InstallManifestEntry& e,
                    bool needName) {
        if (!v.isObject()) return false;
        const QJsonObject eo = v.toObject();
        e.name = eo.value(QStringLiteral("name")).toString();
        e.file = eo.value(QStringLiteral("filename")).toString();
        if (e.file.isEmpty())
            e.file = eo.value(QStringLiteral("file")).toString();
        e.url = eo.value(QStringLiteral("download_url")).toString();
        if (e.url.isEmpty())
            e.url = eo.value(QStringLiteral("url")).toString();
        e.mirrorUrl =
            eo.value(QStringLiteral("mirror_url")).toString();
        e.sha256 =
            eo.value(QStringLiteral("sha256")).toString().toLower();
        e.size = eo.value(QStringLiteral("size")).toVariant()
                     .toLongLong();
        // Arch filenames carry the epoch colon and may carry
        // a tilde in the version (alsa-card-profiles-1:1.6.12-1,
        // Pratik's Dec 21 1% failure: 51 of 788 live entries
        // were epoch files this regex rejected). Colon/tilde
        // are safe local filename chars; slash, leading dot
        // and ".." stay refused below.
        static const QRegularExpression fileRe(
            R"(^[A-Za-z0-9][A-Za-z0-9@._+:~-]*$)");
        static const QRegularExpression nameRe(
            R"(^[a-z0-9][a-z0-9@._+-]*$)");
        return fileRe.match(e.file).hasMatch()
            && !e.file.contains(QStringLiteral(".."))
            && (!needName || nameRe.match(e.name).hasMatch())
            && validSha256Hex(e.sha256) && e.size > 0;
    };
    // Database entry is optional: packaging's manifest lists
    // files only, and the installer repo-adds them locally
    // after checksum verification. If present it must be the
    // install database.
    if (o.contains(QStringLiteral("database"))
        && (!entry(o.value(QStringLiteral("database")),
                   out.database, false)
            || out.database.file
                   != QStringLiteral(
                          "visionos-install.db.tar.gz"))) {
        out.error = QStringLiteral("manifest database entry invalid");
        return out;
    }
    const QJsonArray pkgs =
        o.value(QStringLiteral("packages")).toArray();
    if (pkgs.isEmpty()) {
        out.error = QStringLiteral("manifest has no packages");
        return out;
    }
    QSet<QString> seenFiles{out.database.file};
    QSet<QString> seenNames;
    for (const QJsonValue& v : pkgs) {
        InstallManifestEntry e;
        if (!entry(v, e, true)
            || !(e.file.endsWith(QStringLiteral(".pkg.tar.zst"))
                 || e.file.endsWith(QStringLiteral(".pkg.tar.xz")))) {
            // Name the entry: a bare "invalid" hid which of
            // 788 live entries the parser rejected (Dec 21).
            out.error = QStringLiteral(
                            "manifest package entry invalid: %1")
                            .arg(e.file.isEmpty() ? e.name : e.file);
            return out;
        }
        if (seenFiles.contains(e.file) || seenNames.contains(e.name)) {
            out.error = QStringLiteral("manifest lists a package twice");
            return out;
        }
        seenFiles.insert(e.file);
        seenNames.insert(e.name);
        out.packages << e;
    }
    // Every target must be in the closure the manifest carries:
    // a target with no file would send pacstrap back to a
    // rolling repo, which is the race this design removes.
    for (const QString& t : out.targets)
        if (!seenNames.contains(t)) {
            out.error =
                QStringLiteral("manifest target missing from closure");
            return out;
        }
    // Self-update set: same entry validation, but a bad set
    // only disables self-update -- it must never block an
    // install (offline/older-manifest installs proceed with
    // the bundled installer, honestly).
    if (o.contains(QStringLiteral("installer_self_update"))) {
        const QJsonArray su =
            o.value(QStringLiteral("installer_self_update"))
                .toArray();
        QSet<QString> suNames;
        for (const QJsonValue& v : su) {
            InstallManifestEntry e;
            if (!entry(v, e, true)
                || !(e.file.endsWith(
                         QStringLiteral(".pkg.tar.zst"))
                     || e.file.endsWith(
                            QStringLiteral(".pkg.tar.xz")))
                || suNames.contains(e.name)
                || !e.url.startsWith(QStringLiteral("https://"))
                || !e.url.endsWith(QLatin1Char('/') + e.file)
                || hasControl(e.url)
                || e.url.contains(QLatin1Char(' '))) {
                out.selfUpdate.clear();
                out.selfUpdateError = QStringLiteral(
                    "installer self-update entry invalid: %1")
                    .arg(e.file.isEmpty() ? e.name : e.file);
                break;
            }
            suNames.insert(e.name);
            out.selfUpdate << e;
        }
        if (out.selfUpdateError.isEmpty()
            && !suNames.contains(
                   QStringLiteral("glass-installer"))) {
            out.selfUpdate.clear();
            out.selfUpdateError = QStringLiteral(
                "installer self-update set has no glass-installer");
        }
    }
    return out;
}

// ---- Installer self-update (Pratik, Dec 21 19:52 IST) ----
// On launch in the live session the installer fetches the same
// dependency manifest, compares the glass-installer version it
// lists against the running package, and if newer downloads
// exactly the listed self-update files (sha256-verified),
// pacman -U installs them, and re-execs itself -- no manual
// sudo pacman -Syu + logout-login ever again. At most once per
// boot (marker file), offline proceeds with the bundled build.

// "glass-installer-0.1.0.617.1-1-x86_64.pkg.tar.zst" +
// "glass-installer" -> "0.1.0.617.1-1". "" when the filename
// does not carry that package's version.
inline QString packageVersionFromFilename(const QString& name,
                                          const QString& file) {
    const QString prefix = name + QLatin1Char('-');
    if (!file.startsWith(prefix)) return {};
    QString rest = file.mid(prefix.size());
    for (const char* suffix :
         {".pkg.tar.zst", ".pkg.tar.xz"})
        if (rest.endsWith(QLatin1String(suffix)))
            rest.chop(int(qstrlen(suffix)));
    // Drop the arch tail (-x86_64 / -any): version-pkgrel-arch.
    const int dash = rest.lastIndexOf(QLatin1Char('-'));
    if (dash <= 0) return {};
    const QString arch = rest.mid(dash + 1);
    if (arch != QStringLiteral("x86_64")
        && arch != QStringLiteral("any")
        && arch != QStringLiteral("aarch64"))
        return {};
    const QString ver = rest.left(dash);
    static const QRegularExpression verRe(
        R"(^[0-9][0-9A-Za-z._+:~-]*$)");
    return verRe.match(ver).hasMatch() ? ver : QString();
}

// Numeric-segment version compare (epoch:pkgver-pkgrel shapes
// Vision/Arch use): -1 a<b, 0 equal, 1 a>b. Non-numeric tails
// compare lexically per segment; a missing segment is 0.
inline int comparePackageVersions(const QString& a,
                                  const QString& b) {
    auto segments = [](const QString& v) {
        QStringList out;
        QString cur;
        for (const QChar c : v) {
            if (c.isDigit() || c.isLetter()) {
                cur += c;
            } else if (!cur.isEmpty()) {
                out << cur;
                cur.clear();
            }
        }
        if (!cur.isEmpty()) out << cur;
        return out;
    };
    // Epoch dominates everything after it.
    auto epoch = [](const QString& v) {
        const int colon = int(v.indexOf(QLatin1Char(':')));
        return colon > 0 ? v.left(colon).toLongLong() : 0LL;
    };
    if (epoch(a) != epoch(b))
        return epoch(a) < epoch(b) ? -1 : 1;
    const QStringList sa = segments(a), sb = segments(b);
    const int n = qMax(sa.size(), sb.size());
    for (int i = 0; i < n; ++i) {
        const QString x = i < sa.size() ? sa[i] : QStringLiteral("0");
        const QString y = i < sb.size() ? sb[i] : QStringLiteral("0");
        bool xNum = false, yNum = false;
        const qlonglong xn = x.toLongLong(&xNum);
        const qlonglong yn = y.toLongLong(&yNum);
        if (xNum && yNum) {
            if (xn != yn) return xn < yn ? -1 : 1;
        } else {
            const int c = x.compare(y);
            if (c != 0) return c < 0 ? -1 : 1;
        }
    }
    return 0;
}

enum class SelfUpdateDecision {
    UpToDate,       // running >= manifest installer
    Update,         // manifest installer is newer: self-update
    AlreadyTried,   // once-per-boot marker present: proceed
    NoEntry,        // manifest has no usable self-update set
    UnknownVersion, // running version unreadable: proceed
};

inline SelfUpdateDecision selfUpdateDecision(
    const QString& runningVersion, const InstallManifest& m,
    bool alreadyTried) {
    if (alreadyTried) return SelfUpdateDecision::AlreadyTried;
    if (runningVersion.isEmpty())
        return SelfUpdateDecision::UnknownVersion;
    if (!m.selfUpdateError.isEmpty() || m.selfUpdate.isEmpty())
        return SelfUpdateDecision::NoEntry;
    for (const InstallManifestEntry& e : m.selfUpdate) {
        if (e.name != QStringLiteral("glass-installer"))
            continue;
        const QString listed =
            packageVersionFromFilename(e.name, e.file);
        if (listed.isEmpty()) return SelfUpdateDecision::NoEntry;
        return comparePackageVersions(listed, runningVersion) > 0
            ? SelfUpdateDecision::Update
            : SelfUpdateDecision::UpToDate;
    }
    return SelfUpdateDecision::NoEntry;
}

// ---- Already-installed detection + EFI boot preference ----
// Pratik, Dec 21 19:54 IST: install completed, restart landed
// back in the live installer because VMware booted the still-
// attached ISO. The installer creates VISION_EFI/VISION_ROOT
// GPT partition labels; both present in the live session means
// a Vision system is already on a disk.
inline bool hasInstalledVision(const QStringList& partLabels) {
    return partLabels.contains(QStringLiteral("VISION_EFI"))
        && partLabels.contains(QStringLiteral("VISION_ROOT"));
}

struct EfiBootEntry {
    QString number; // "0001"
    QString label;
};

// Parse `efibootmgr -v` Boot#### lines.
inline QList<EfiBootEntry> parseEfiBootEntries(
    const QString& output) {
    QList<EfiBootEntry> out;
    static const QRegularExpression re(
        R"(^Boot([0-9A-Fa-f]{4})\*?\s+(.+?)\s*$)");
    for (const QString& line : output.split('\n')) {
        const auto m = re.match(line.trimmed());
        if (!m.hasMatch()) continue;
        QString label = m.captured(2).trimmed();
        // -v appends the device path after a tab.
        const int tab = int(label.indexOf('\t'));
        if (tab >= 0) label = label.left(tab).trimmed();
        out << EfiBootEntry{m.captured(1).toUpper(), label};
    }
    return out;
}

// The entry firmware should prefer after install: our "Vision"
// entry (efibootmgr --create in the install steps), else the
// systemd-boot "Linux Boot Manager". Never removable-media /
// network / setup entries. "" = none found (honest no-op).
inline QString chooseInstalledBootEntry(
    const QList<EfiBootEntry>& entries) {
    for (const EfiBootEntry& e : entries)
        if (e.label.compare(QStringLiteral("Vision"),
                            Qt::CaseInsensitive) == 0)
            return e.number;
    for (const EfiBootEntry& e : entries)
        if (e.label.contains(
                QStringLiteral("Linux Boot Manager"),
                Qt::CaseInsensitive))
            return e.number;
    return {};
}

// BootOrder with the installed entry first, existing order
// preserved after it, duplicates dropped.
inline QString bootOrderWithFirst(const QString& currentOrder,
                                  const QString& first) {
    QStringList out{first};
    for (const QString& n :
         currentOrder.split(',', Qt::SkipEmptyParts)) {
        const QString t = n.trimmed().toUpper();
        if (!t.isEmpty() && t != first && !out.contains(t))
            out << t;
    }
    return out.join(',');
}

inline QString parseBootOrder(const QString& output) {
    static const QRegularExpression re(
        R"(^BootOrder:\s*([0-9A-Fa-f,]+)\s*$)");
    for (const QString& line : output.split('\n')) {
        const auto m = re.match(line.trimmed());
        if (m.hasMatch()) return m.captured(1).toUpper();
    }
    return {};
}

// A fetched manifest must carry an https URL per file, and the
// URL must end with the exact filename it claims to fetch.
inline QString fetchedManifestError(const InstallManifest& m) {
    if (!m.error.isEmpty()) return m.error;
    QList<InstallManifestEntry> all = m.packages;
    if (!m.database.file.isEmpty()) all.prepend(m.database);
    for (const InstallManifestEntry& e : all) {
        if (!e.mirrorUrl.isEmpty()
            && (!e.mirrorUrl.startsWith(QStringLiteral("https://"))
                || !e.mirrorUrl.endsWith(
                       QLatin1Char('/') + e.file)))
            return QStringLiteral("manifest mirror url invalid "
                                  "for %1").arg(e.file);
        if (!e.url.startsWith(QStringLiteral("https://"))
            || !e.url.endsWith(QLatin1Char('/') + e.file)
            || hasControl(e.url)
            || e.url.contains(QLatin1Char(' ')))
            return QStringLiteral("manifest url invalid for %1")
                .arg(e.file);
    }
    return {};
}

// Files still to download for this manifest given what is
// already in the repo dir (file -> size on disk). Exact-size
// files are kept (sha256 step verifies them); missing or
// wrong-size files are (re)downloaded. This is the resume
// rule after a generation flip: re-fetch manifest, plan again,
// only the changed files move.
inline QList<InstallManifestEntry> planManifestDownloads(
    const InstallManifest& m, const QMap<QString, qint64>& onDisk) {
    QList<InstallManifestEntry> need;
    QList<InstallManifestEntry> all = m.packages;
    if (!m.database.file.isEmpty()) all.prepend(m.database);
    for (const InstallManifestEntry& e : all)
        if (onDisk.value(e.file, -1) != e.size) need << e;
    return need;
}

// sha256sum -c input for every file in the manifest.
inline QString manifestChecksumLines(const InstallManifest& m,
                                     const QString& repoDir) {
    QString out;
    QList<InstallManifestEntry> all = m.packages;
    if (!m.database.file.isEmpty()) all.prepend(m.database);
    for (const InstallManifestEntry& e : all)
        out += e.sha256 + QStringLiteral("  ") + repoDir
            + QLatin1Char('/') + e.file + QLatin1Char('\n');
    return out;
}

// The pacman config pacstrap runs with: ONE file:// repo, no
// network repos at all. SigLevel Optional matches the unsigned
// Vision packages (signing deferred, Pratik Dec 20); integrity
// comes from the manifest sha256 verification.
inline QString installPacmanConf(const QString& repoDir) {
    return QStringLiteral(
               "# Vision OS install config, generated by\n"
               "# glass-installer: local repo only, no network,\n"
               "# no rolling generation repo.\n"
               "[options]\n"
               "Architecture = x86_64\n"
               "SigLevel = Optional\n"
               "LocalFileSigLevel = Optional\n"
               "\n"
               "[visionos-install]\n"
               "SigLevel = Optional\n"
               "Server = file://%1\n")
        .arg(repoDir);
}

// Pacman/curl retrieve-failure shapes (Pratik's Dec 21 log
// verbatim: "requested URL returned error: 404", "warning:
// failed to retrieve some files"). A download step failing
// this way means the generation flipped: re-fetch the
// manifest and resume, never surface it as install failure
// while retries remain.
inline bool isRetrieveFailure(const QString& output) {
    const QString o = output.toLower();
    return o.contains(QStringLiteral("requested url returned error: 404"))
        || o.contains(QStringLiteral("failed to retrieve some files"))
        || o.contains(QStringLiteral("failed retrieving file"))
        || o.contains(QStringLiteral("failed to retrieve file"))
        || o.contains(QStringLiteral("the requested url returned error"));
}


// ---- Install progress / ETA (Pratik, Dec 21 19:50 IST) ----
// The Installing screen froze at 2% with the ETA climbing
// 126 -> 173 minutes while curl was happily pulling ~8 MB/s:
// progress was only recomputed at step boundaries (download
// weight 20 of ~155 total = the frozen 2%) and the ETA was
// elapsed*(1-p)/p, which grows linearly forever when p is
// frozen. Progress is now byte-based inside the long phases
// (download bytes / manifest total, verified files, pacstrap
// package count) and the ETA comes from a smoothed rate of
// progress, never from elapsed/percent. Pure helpers so the
// harness can simulate the live manifest end to end.
inline double clamp01(double v) {
    if (!(v > 0.0)) return 0.0; // also NaN
    return v > 1.0 ? 1.0 : v;
}

// Weighted overall progress with an intra-step fraction:
// steps before `current` count in full, the current step
// counts weight*fraction, later steps not at all.
inline double weightedProgress(const QList<double>& weights,
                               int current, double fraction) {
    double total = 0, done = 0;
    for (int i = 0; i < weights.size(); ++i) {
        total += weights[i];
        if (i < current) done += weights[i];
        else if (i == current) done += weights[i] * clamp01(fraction);
    }
    return total > 0 ? clamp01(done / total) : 0.0;
}

inline double byteFraction(qint64 doneBytes, qint64 totalBytes) {
    if (totalBytes <= 0) return 0.0;
    if (doneBytes <= 0) return 0.0;
    return clamp01(double(doneBytes) / double(totalBytes));
}

// Exponentially smoothed rate. First positive sample seeds it;
// later samples blend with alpha. Non-positive samples (a poll
// with no movement) decay the rate toward zero instead of
// freezing a stale optimistic value.
inline double emaRate(double prev, double sample, double alpha) {
    if (!(sample >= 0.0)) return prev;
    if (!(prev > 0.0)) return sample;
    const double a = alpha < 0.0 ? 0.0 : (alpha > 1.0 ? 1.0 : alpha);
    return prev + a * (sample - prev);
}

// Seconds remaining from progress + smoothed progress rate.
// -1 = not estimable yet (caller shows "Estimating...").
// Capped at 3 hours so a near-zero rate never prints a
// three-digit minute count that climbs every minute.
inline double etaSeconds(double progress, double ratePerSec) {
    if (!(ratePerSec > 0.0) || progress >= 1.0)
        return progress >= 1.0 ? 0.0 : -1.0;
    const double eta = (1.0 - clamp01(progress)) / ratePerSec;
    return eta > 10800.0 ? 10800.0 : eta;
}

inline QString humanBytes(qint64 bytes) {
    if (bytes < 0) bytes = 0;
    if (bytes < 1024) return QStringLiteral("%1 B").arg(bytes);
    if (bytes < 1024 * 1024)
        return QStringLiteral("%1 KB").arg(bytes / 1024.0, 0, 'f', 0);
    if (bytes < qint64(1024) * 1024 * 1024)
        return QStringLiteral("%1 MB")
            .arg(bytes / (1024.0 * 1024.0), 0, 'f', 0);
    return QStringLiteral("%1 GB")
        .arg(bytes / (1024.0 * 1024.0 * 1024.0), 0, 'f', 2);
}

// One row per phase for the checklist: global de-duplication
// preserving first-seen order. Consecutive-only de-dup left
// "Preparing installation files" and "Configuring the system"
// on screen twice (inserted manifest steps + later config
// steps share labels non-consecutively).
inline QStringList phaseLabels(const QStringList& stepLabels) {
    QStringList out;
    for (const QString& l : stepLabels)
        if (!out.contains(l)) out << l;
    return out;
}

// Checklist row for a raw step: index of its label in the
// de-duplicated phase list. The QML used to compare the label
// row index against the RAW step index, so checkmarks ran
// ahead of reality (Verifying showed active while the status
// line still said Downloading).
inline int phaseIndexFor(const QStringList& stepLabels, int step) {
    if (step < 0 || step >= stepLabels.size()) return -1;
    return phaseLabels(stepLabels).indexOf(stepLabels[step]);
}

// curl's progress meter (the spam in Pratik's log photo:
// "1425M ... 8089k ... 00:02:49"). Downloads now run -sS so
// it should never appear; filter defensively so it can never
// flood the user log again. Real curl errors ("curl: (22)
// ...") do not match and stay visible.
inline bool isCurlProgressLine(const QString& line) {
    static const QRegularExpression meter(
        R"(^\s*\d+\s+\d+(\.\d+)?[kMG]?\s+\d+\s+\d+(\.\d+)?[kMG]?\s+.*\d+:\d+:\d+\s+\d+:\d+:\d+)");
    static const QRegularExpression header(
        R"(^\s*%\s+Total\s+%\s+Received)");
    static const QRegularExpression columns(
        R"(^\s*Dload\s+Upload\s+Total\s+Spent\s+Left\s+Speed\s*$)");
    return meter.match(line).hasMatch()
        || header.match(line).hasMatch()
        || columns.match(line).hasMatch();
}

// sha256sum -c per-file success line ("<path>: OK"): counted
// for verify progress, kept out of the log (788 lines).
// FAILED lines do not match and stay visible.
inline bool isChecksumOkLine(const QString& line) {
    return line.trimmed().endsWith(QStringLiteral(": OK"));
}

// pacman/pacstrap install counter "(123/788) installing x":
// parsed for pacstrap progress, kept out of the log.
inline bool parseInstallCount(const QString& line, int& done,
                              int& total) {
    static const QRegularExpression re(
        R"(^\s*\((\d+)/(\d+)\)\s)");
    const auto m = re.match(line);
    if (!m.hasMatch()) return false;
    done = m.captured(1).toInt();
    total = m.captured(2).toInt();
    return total > 0 && done >= 0 && done <= total;
}

// --- Firmware-aware bootloader (Pratik VM, Dec 21 19:58 IST) ---
// His VM was BIOS firmware: the installer wrote a GPT with only
// an ESP and ran UEFI-only bootctl, so after removing the ISO
// the firmware found nothing ("Operating System not found" PXE
// screen). Root fix: ONE universal layout that boots under
// BOTH firmwares -- 1MiB bios_grub (ef02) for GRUB i386-pc,
// 1GiB ESP (ef00) for systemd-boot, root -- and BOTH
// bootloaders installed on every install, so switching VM
// firmware either way still boots the installed disk.
enum class Firmware { Uefi, Bios };

// /sys/firmware/efi exists only when booted via UEFI.
inline Firmware firmwareFromFacts(bool efiDirExists) {
    return efiDirExists ? Firmware::Uefi : Firmware::Bios;
}

// SecureBoot efivar payload: 4 attribute bytes + 1 value byte.
inline bool secureBootEnabled(const QByteArray& efivar) {
    return efivar.size() >= 5 && efivar.at(4) != 0;
}

// Unsupported firmware posture, checked BEFORE any destructive
// step: returns "" when installable, else a reason key.
// Secure Boot with an unsigned systemd-boot/GRUB would install
// "successfully" and then refuse to boot -- refuse up front
// with a clear message instead. Non-x86_64 cannot run the
// x86_64 closure at all.
inline QString firmwareRefusal(const QString& machineArch,
                               bool secureBoot) {
    if (machineArch != QStringLiteral("x86_64"))
        return QStringLiteral("arch");
    if (secureBoot)
        return QStringLiteral("secureboot");
    return {};
}

// Universal GPT layout argv for sgdisk (see header comment).
// Partition numbers are part of the contract: 1 bios_grub,
// 2 ESP, 3 root, on every firmware.
inline QStringList sgdiskLayoutArgs(const QString& disk) {
    return {QStringLiteral("sgdisk"), QStringLiteral("--zap-all"),
            QStringLiteral("-n"), QStringLiteral("1:0:+1MiB"),
            QStringLiteral("-t"), QStringLiteral("1:ef02"),
            QStringLiteral("-c"), QStringLiteral("1:VISION_BIOS"),
            QStringLiteral("-n"), QStringLiteral("2:0:+1GiB"),
            QStringLiteral("-t"), QStringLiteral("2:ef00"),
            QStringLiteral("-c"), QStringLiteral("2:VISION_EFI"),
            QStringLiteral("-n"), QStringLiteral("3:0:0"),
            QStringLiteral("-t"), QStringLiteral("3:8304"),
            QStringLiteral("-c"), QStringLiteral("3:VISION_ROOT"),
            disk};
}
inline constexpr int kBiosGrubPart = 1;
inline constexpr int kEspPart = 2;
inline constexpr int kRootPart = 3;

// Kernel command line shared by systemd-boot and GRUB entries
// so both firmwares boot the identical system. Normal boot is
// Apple-like (Pratik, Dec 26 22:02 IST): NO text lines --
// quiet + splash (Plymouth "vision" theme: centred logo slot
// + progress bar on black), systemd status hidden, cursor
// off. Errors stay reachable, never hidden forever: Esc
// during Plymouth toggles the details console, and the
// hidden boot menu's Recovery entry (below) boots fully
// verbose -- no quiet, no splash, loglevel=7, status shown,
// nomodeset. (Dec 21's silent-black first boot was quiet
// WITHOUT a splash theme or a verbose recovery path; both
// exist now, and the theme ships in glass-shell so updates
// carry it to existing installs -- see glass-shell.install
// _sync_boot_animation.)
inline QString kernelCmdline(bool recovery) {
    if (recovery)
        return QStringLiteral(
            "root=PARTLABEL=VISION_ROOT rootflags=subvol=@ rw "
            "loglevel=7 systemd.show_status=true nomodeset");
    return QStringLiteral(
        "root=PARTLABEL=VISION_ROOT rootflags=subvol=@ rw "
        "quiet splash loglevel=3 systemd.show_status=false "
        "rd.udev.log_level=3 vt.global_cursor_default=0");
}

// systemd-boot loader.conf: zero visible menu by default
// (Pratik, Dec 26: straight into Vision; options only on a
// continuous key press). timeout 0 hides the menu; holding a
// key (e.g. Space) while systemd-boot starts reveals it,
// including Vision Recovery. F2/F11/F12 are firmware keys
// (setup/boot-device), not systemd-boot's -- the firmware
// decides what they open. editor no: the revealed menu must
// not become a kernel-cmdline editor (root= bypass); the
// verbose Recovery entry is the supported error path.
// console-mode keep, NOT max: forcing the firmware GOP to
// its max mode can leave VMware on a black screen with no
// text at all (Pratik, Dec 21 20:00 IST).
inline QString loaderConf() {
    return QStringLiteral("default vision.conf\n"
                          "timeout 0\n"
                          "editor no\n"
                          "console-mode keep\n");
}

inline QString systemdBootEntry(bool recovery) {
    return QStringLiteral("title Vision%1\n"
                          "linux /vmlinuz-linux\n"
                          "initrd /initramfs-linux%2.img\n"
                          "options %3\n")
        .arg(recovery ? QStringLiteral(" Recovery") : QString(),
             recovery ? QStringLiteral("-fallback") : QString(),
             kernelCmdline(recovery));
}

// GRUB config on the ESP (/boot/grub/grub.cfg; /boot IS the
// ESP mount). Kernel/initramfs live at the ESP root, same
// files systemd-boot loads. insmod part_gpt/fat: core.img
// embeds them via grub-install --modules, listed again here
// so a hand-repaired core still finds the config's fs.
inline QString grubCfg() {
    // Hidden menu, same contract as loader.conf: timeout 0 +
    // timeout_style hidden (the grub.cfg spelling of
    // GRUB_TIMEOUT=0 / GRUB_TIMEOUT_STYLE=hidden; this file
    // is hand-written, not grub-mkconfig output). Holding
    // Shift continuously from power-on reveals the menu
    // (keystatus is the only pre-menu key GRUB script can
    // read; F2/F11/F12 belong to the firmware). Recovery
    // stays in the revealed menu, verbose.
    return QStringLiteral(
               "set timeout=0\n"
               "set timeout_style=hidden\n"
               "set default=0\n"
               "insmod part_gpt\n"
               "insmod fat\n"
               "insmod keystatus\n"
               "if keystatus --shift; then set timeout=-1; "
               "set timeout_style=menu; fi\n"
               "menuentry \"Vision\" {\n"
               "    linux /vmlinuz-linux %1\n"
               "    initrd /initramfs-linux.img\n"
               "}\n"
               "menuentry \"Vision Recovery\" {\n"
               "    linux /vmlinuz-linux %2\n"
               "    initrd /initramfs-linux-fallback.img\n"
               "}\n")
        .arg(kernelCmdline(false), kernelCmdline(true));
}

// MBR boot signature check (bytes 510-511 = 0x55 0xAA) plus
// non-zero boot code: a GPT protective MBR written by sgdisk
// alone has the signature but no GRUB boot.img code, which is
// exactly the unbootable state Pratik hit. GRUB boot.img
// carries "GRUB" at offset 0x200-ish in the first sector's
// data area; the reliable in-sector marker is the string
// "GRUB" within the first 512 bytes.
inline bool mbrHasGrubBootCode(const QByteArray& sector) {
    if (sector.size() < 512) return false;
    if (static_cast<unsigned char>(sector.at(510)) != 0x55
        || static_cast<unsigned char>(sector.at(511)) != 0xAA)
        return false;
    return sector.left(512).contains(QByteArrayLiteral("GRUB"));
}

// ---- Login verification (Pratik, Dec 21 20:03 IST: install
// "complete", TTY reached, created username/password rejected
// and no login screen). Verification used to prove only that
// the user existed and was in wheel -- never that the password
// was set/unlocked/unexpired, the home was owned, or SDDM was
// actually enabled. These parsers let the backend prove the
// installed system can really sign in before saying Done.

struct PasswdFact {
    bool found = false;
    int uid = -1, gid = -1;
    QString home, shell;
};

inline PasswdFact parsePasswdEntry(const QString& passwdText,
                                   const QString& username) {
    PasswdFact f;
    for (const QString& line : passwdText.split('\n')) {
        const QStringList c = line.split(':');
        if (c.size() < 7 || c[0] != username) continue;
        f.found = true;
        f.uid = c[2].toInt();
        f.gid = c[3].toInt();
        f.home = c[5];
        f.shell = c[6].trimmed();
        return f;
    }
    return f;
}

struct ShadowFact {
    bool found = false;
    // passwd -S status letter: P = usable password,
    // L = locked, NP = no password.
    QString status;
    bool hashPresent = false;
    bool expired = false;       // account expiry day passed
    bool passwordExpired = false; // max age passed / must change
};

// todayDays = days since epoch (shadow day fields).
inline ShadowFact parseShadowEntry(const QString& shadowText,
                                   const QString& username,
                                   qint64 todayDays) {
    ShadowFact f;
    for (const QString& line : shadowText.split('\n')) {
        const QStringList c = line.split(':');
        if (c.size() < 2 || c[0] != username) continue;
        f.found = true;
        const QString hash = c[1];
        static const QRegularExpression hashRe(
            R"(^\$[0-9a-zA-Z]+\$[^:]+$)");
        f.hashPresent = hashRe.match(hash).hasMatch();
        if (hash.startsWith('!') || hash == QStringLiteral("*"))
            f.status = QStringLiteral("L");
        else if (hash.isEmpty())
            f.status = QStringLiteral("NP");
        else
            f.status = QStringLiteral("P");
        auto dayField = [&c](int i) -> qint64 {
            return c.size() > i && !c[i].trimmed().isEmpty()
                ? c[i].trimmed().toLongLong() : -1;
        };
        const qint64 lastChange = dayField(2);
        const qint64 maxAge = dayField(4);
        const qint64 expireDay = dayField(7);
        if (expireDay >= 0 && todayDays > expireDay)
            f.expired = true;
        // lastChange 0 = must change at next login; a max age
        // already passed means the password is expired.
        if (lastChange == 0
            || (lastChange > 0 && maxAge > 0
                && todayDays > lastChange + maxAge))
            f.passwordExpired = true;
        return f;
    }
    return f;
}

// A symlink (display-manager.service, default.target) points
// where we expect. Targets may be absolute (host-resolved, so
// never test -e them from the live system) or relative.
inline bool symlinkTargetEndsWith(const QString& target,
                                  const QString& suffix) {
    return !target.isEmpty() && target.endsWith(suffix);
}

// The SDDM drop-in the installer writes must select the
// Wayland greeter with an absolute compositor that reads the
// system keymap (--locale1), or the greeter can come up blank
// or with the wrong keyboard for password symbols. It must
// also scrub KWIN_COMPOSE (gen737): the QPainter value is
// refused by KWin 6.8.4 on DRM and segfaults the greeter,
// and no compose assignment may ride in after the scrub.
inline bool sddmGlassConfOk(const QString& conf) {
    return conf.contains(QStringLiteral("DisplayServer=wayland"))
        && conf.contains(QStringLiteral(
               "CompositorCommand=/usr/bin/env -u KWIN_COMPOSE "
               "/usr/bin/kwin_wayland"))
        && !conf.contains(QStringLiteral("KWIN_COMPOSE="))
        && conf.contains(QStringLiteral("--drm"))
        && conf.contains(QStringLiteral(
               "QT_WAYLAND_SHELL_INTEGRATION=layer-shell"))
        && conf.contains(QStringLiteral("--locale1"))
        && conf.contains(QStringLiteral("Relogin=false"));
}

struct KeyboardLayout {
    QString vconsole;  // /etc/vconsole.conf KEYMAP
    QString xkbLayout; // locale1 / X11 layout (greeter)
    QString xkbVariant;
};

inline KeyboardLayout keyboardLayoutFor(const QString& keyboard) {
    if (keyboard.contains(QStringLiteral("UK")))
        return {QStringLiteral("uk"), QStringLiteral("gb"), {}};
    if (keyboard.startsWith(QStringLiteral("Spanish")))
        return {QStringLiteral("es"), QStringLiteral("es"), {}};
    if (keyboard.startsWith(QStringLiteral("French")))
        return {QStringLiteral("fr"), QStringLiteral("fr"), {}};
    if (keyboard.startsWith(QStringLiteral("German")))
        return {QStringLiteral("de"), QStringLiteral("de"), {}};
    if (keyboard.startsWith(QStringLiteral("Japanese")))
        return {QStringLiteral("jp106"), QStringLiteral("jp"), {}};
    // Hindi/Marathi type Latin passwords on a US layout.
    return {QStringLiteral("us"), QStringLiteral("us"), {}};
}

// Symbols whose key position changes between layouts (UK @/"
// swap, DE/FR punctuation, non-ASCII): a password containing
// them can be typed "correctly" in the installer and still
// fail at a greeter/TTY using another layout.
inline bool passwordLayoutSensitive(const QString& password) {
    for (const QChar c : password) {
        if (c.unicode() > 0x7f) return true;
        if (QStringLiteral("@\"#~`\\|<>[]{};:'^&*()_+-=/")
                .contains(c))
            return true;
    }
    return false;
}

} // namespace installer_safety
