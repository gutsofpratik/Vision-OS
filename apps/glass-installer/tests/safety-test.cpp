// Installer safety.h harness: password policy / chpasswd newline
// injection, GECOS cleaning, strict partition belonging,
// LUKS/LVM backing-disk resolution, live-medium-only disk
// protection, sgdisk size formatting, and target pacman.conf
// composition.
#include "safety.h"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <cstdio>
#include <limits>

using namespace installer_safety;
static int failures = 0;
#define CHECK(cond)                                                     \
    do {                                                                \
        if (!(cond)) {                                                  \
            std::printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #cond);  \
            ++failures;                                                 \
        }                                                               \
    } while (0)

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // Username
    CHECK(validUsername("pratik"));
    CHECK(validUsername("_svc-1"));
    CHECK(!validUsername("root"));
    CHECK(!validUsername("Pratik"));
    CHECK(!validUsername("a;reboot"));
    CHECK(!validUsername(""));

    // Password policy: floor 8, no control chars (newline would
    // inject a second chpasswd line, e.g. setting root's password)
    CHECK(passwordError("correct horse", "pratik").isEmpty());
    CHECK(passwordError("short", "pratik") == "short");
    CHECK(passwordError("1234567", "pratik") == "short");
    CHECK(passwordError("hunter2\nroot:pwned", "pratik") == "control");
    CHECK(passwordError("hunter2\rroot:pwned", "pratik") == "control");
    CHECK(passwordError(QString("hunter2") + QChar(0) + "x", "pratik")
          == "control");
    CHECK(passwordError(QString(129, 'a'), "pratik") == "long");
    CHECK(passwordError("Pratik", "pratik") == "short"); // <8 first
    CHECK(passwordError("pratik99", "pratik99") == "username");
    // Colons/spaces/shell metachars are fine: stdin + argv only.
    CHECK(passwordError("a:b $(reboot) `id`", "pratik").isEmpty());

    // Full name / GECOS
    CHECK(cleanFullName("Pratik Soni") == "Pratik Soni");
    CHECK(cleanFullName("  $(reboot)  ") == "$(reboot)"); // argv-safe
    CHECK(cleanFullName("Evil:root:0").isEmpty());
    CHECK(cleanFullName("Evil\nroot").isEmpty());
    CHECK(cleanFullName("").isEmpty());
    CHECK(cleanFullName(QString(100, 'x')).size() == 64);

    CHECK(validHint("first pet"));
    CHECK(!validHint("two\nlines"));
    CHECK(!validHint(QString(257, 'x')));
    CHECK(validTimezone("Asia/Kolkata"));
    CHECK(validTimezone("UTC"));
    CHECK(!validTimezone("../../etc/passwd"));
    CHECK(!validTimezone("Asia/Kolkata;reboot"));
    CHECK(validAvatarColor("#3a3a3c"));
    CHECK(!validAvatarColor("red;reboot"));

    // Partition belonging: exact disk only, no prefix lookalikes
    CHECK(partitionBelongs("/dev/sda", "/dev/sda1"));
    CHECK(partitionBelongs("/dev/sda", "/dev/sda12"));
    CHECK(!partitionBelongs("/dev/sda", "/dev/sdab1")); // other disk
    CHECK(!partitionBelongs("/dev/sda", "/dev/sda"));
    CHECK(!partitionBelongs("/dev/sda", "/dev/sda0"));
    CHECK(!partitionBelongs("/dev/sda", "/dev/sda01"));
    CHECK(partitionBelongs("/dev/nvme0n1", "/dev/nvme0n1p2"));
    CHECK(!partitionBelongs("/dev/nvme0n1", "/dev/nvme0n12p1"));
    CHECK(!partitionBelongs("/dev/nvme0n1", "/dev/nvme0n11"));
    CHECK(partitionBelongs("/dev/mmcblk0", "/dev/mmcblk0p1"));
    CHECK(!partitionBelongs("/dev/sda", "/dev/sda1;reboot"));
    CHECK(!partitionBelongs("/dev/sda", ""));

    // Backing-disk resolution through mapper layers. Graph shape
    // mirrors /sys/class/block: every device present in slaves
    // (empty = leaf), partitions map to their parent disk.
    {
        // LUKS root: dm-0 -> nvme0n1p2 -> nvme0n1
        const QMap<QString, QStringList> slaves{
            {"dm-0", {"nvme0n1p2"}}, {"nvme0n1p2", {}},
            {"nvme0n1p1", {}}, {"nvme0n1", {}}, {"sda", {}}};
        const QMap<QString, QString> parent{
            {"nvme0n1p1", "nvme0n1"}, {"nvme0n1p2", "nvme0n1"}};
        const auto luks = backingDisks("dm-0", slaves, parent);
        CHECK(luks.resolved);
        CHECK(luks.disks == QSet<QString>{"nvme0n1"});
        // Plain partition and whole disk resolve to themselves.
        CHECK(backingDisks("nvme0n1p1", slaves, parent).disks
              == QSet<QString>{"nvme0n1"});
        CHECK(backingDisks("sda", slaves, parent).disks
              == QSet<QString>{"sda"});
        // archiso squashfs loop: resolved, no disk (medium is
        // protected via its own bootmnt mount).
        const auto loop = backingDisks("loop0", slaves, parent);
        CHECK(loop.resolved && loop.disks.isEmpty());
        // Unknown device: unresolved (protects/blocks nothing).
        CHECK(!backingDisks("dm-9", slaves, parent).resolved);
    }
    {
        // LVM root spanning two PVs on two disks, LUKS on top:
        // dm-1 (crypt) -> dm-0 (LV) -> sda2 + sdb1 -> sda, sdb.
        // Both physical disks must be protected, not just one.
        const QMap<QString, QStringList> slaves{
            {"dm-1", {"dm-0"}}, {"dm-0", {"sda2", "sdb1"}},
            {"sda2", {}}, {"sdb1", {}}, {"sda", {}}, {"sdb", {}},
            {"sdc", {}}};
        const QMap<QString, QString> parent{{"sda2", "sda"},
                                            {"sdb1", "sdb"}};
        const auto lvm = backingDisks("dm-1", slaves, parent);
        CHECK(lvm.resolved);
        CHECK(lvm.disks == (QSet<QString>{"sda", "sdb"}));
        // Mapper with no slaves recorded: unresolved.
        const QMap<QString, QStringList> broken{{"dm-0", {}}};
        CHECK(!backingDisks("dm-0", broken, {}).resolved);
        // md RAID with no slaves: unresolved.
        const QMap<QString, QStringList> md{{"md0", {}}};
        CHECK(!backingDisks("md0", md, {}).resolved);
        // Cycle in the graph: unresolved, no hang.
        const QMap<QString, QStringList> cyc{{"dm-0", {"dm-1"}},
                                             {"dm-1", {"dm-0"}}};
        CHECK(!backingDisks("dm-0", cyc, {}).resolved);
        // Diamond graph (two legs converging on one disk) is
        // not a cycle: resolves to that disk.
        const QMap<QString, QStringList> diamond{
            {"dm-0", {"dm-1", "dm-2"}}, {"dm-1", {"sda1"}},
            {"dm-2", {"sda1"}}, {"sda1", {}}, {"sda", {}}};
        const auto dia = backingDisks("dm-0", diamond,
                                      {{"sda1", "sda"}});
        CHECK(dia.resolved);
        CHECK(dia.disks == QSet<QString>{"sda"});
        // Partition whose parent disk is missing: unresolved.
        CHECK(!backingDisks("sda2", slaves, {{"sda2", "sdzz"}})
                   .resolved);
    }

    // Only the live ISO medium mount protects its disk; every
    // other mountpoint (/, /boot, ESP, automounts, swap) does not.
    CHECK(mountProtectsDisk("/run/archiso/bootmnt"));
    CHECK(mountProtectsDisk("/run/archiso/bootmnt/efi"));
    CHECK(!mountProtectsDisk("/"));
    CHECK(!mountProtectsDisk("/boot/efi"));
    CHECK(!mountProtectsDisk("/efi"));
    CHECK(!mountProtectsDisk("/run/media/glass/USB"));
    CHECK(!mountProtectsDisk("[SWAP]"));
    CHECK(!mountProtectsDisk("/mnt"));
    CHECK(!mountProtectsDisk(""));
    CHECK(isMntMount("/mnt") && isMntMount("/mnt/boot"));
    CHECK(!isMntMount("/mnt2") && !isMntMount("/"));
    CHECK(isStaleVisionMount("/run/media/glass/VISION_ROOT"));
    CHECK(!isStaleVisionMount("/run/media/glass/USB"));

    // Pratik VMware Dec 20 exact layout, live ISO retry after a
    // failed install: /dev/sda 40 GB with NO serial/WWN/by-id,
    // sda1 VISION_EFI (ESP automounted at /efi by
    // systemd-gpt-auto) and sda2 VISION_ROOT (desktop
    // automount), ISO on sr0 at /run/archiso/bootmnt, squashfs
    // loop0, zram0 swap. Only the ISO medium is protected; sda
    // is selectable (Continue enabled, erase starts) with no
    // serial at all; zram0 is not a disk and never listed.
    {
        const QMap<QString, QStringList> slaves{
            {"sda", {}}, {"sda1", {}}, {"sda2", {}},
            {"sr0", {}}, {"loop0", {}}, {"zram0", {}}};
        const QMap<QString, QString> parent{{"sda1", "sda"},
                                            {"sda2", "sda"}};
        const QList<MountFact> mounts{
            {"sr0", "/run/archiso/bootmnt", true},
            {"loop0", "/run/archiso/airootfs", true},
            {"", "/", true}, // overlay
            {"sda1", "/efi", true},
            {"sda2", "/run/media/glass/VISION_ROOT", true}};
        const QString cmdline =
            "archisobasedir=glassos archisolabel=VISIONOS_202612 "
            "cow_spacesize=4G";
        CHECK(isLiveSession(cmdline, {"/run/archiso/bootmnt"}));
        CHECK(isLiveSession("", {"/run/archiso/bootmnt"}));
        CHECK(!isLiveSession("root=PARTLABEL=VISION_ROOT rw",
                             {"/", "/boot"}));
        const auto prot = protectedFromFacts(mounts, slaves, parent);
        CHECK(prot.disks == QSet<QString>{"sr0"});
        // sda selectable: no serial/WWN/by-id anywhere in the
        // decision, despite /efi + automount + stale tree.
        CHECK(diskRefusalReason("/dev/sda", prot).isEmpty());
        CHECK(diskRefusalReason("/dev/sr0", prot) == "live");
        // No other refusal exists: read-only, in-use, too-small
        // and unresolved-medium disks are all selectable; a
        // physically impossible erase fails at the real step.
        const ProtectedFacts none;
        CHECK(diskRefusalReason("/dev/sda", none).isEmpty());
        CHECK(diskRefusalReason("/dev/sdb", none).isEmpty());
        // Unresolvable ISO medium protects/blocks nothing.
        const auto badProt = protectedFromFacts(
            {{"", "/run/archiso/bootmnt", false}}, slaves, parent);
        CHECK(badProt.disks.isEmpty());
        CHECK(diskRefusalReason("/dev/sda", badProt).isEmpty());
        // Installed-system mounts protect nothing either: only
        // the live medium ever does.
        const auto instProt = protectedFromFacts(
            {{"sda2", "/", true}, {"sda1", "/boot", true}},
            slaves, parent);
        CHECK(instProt.disks.isEmpty());
        CHECK(diskRefusalReason("/dev/sda", instProt).isEmpty());
        // zram0/ram0/loop0: not listable, whatever lsblk TYPE says
        CHECK(!isListableDisk("disk", "zram0"));
        CHECK(!isListableDisk("disk", "ram0"));
        CHECK(!isListableDisk("disk", "loop0"));
        CHECK(!isListableDisk("rom", "sr0"));
        CHECK(isListableDisk("disk", "sda"));
        CHECK(isListableDisk("disk", "nvme0n1"));
        // USB-stick ISO: medium disk protected, target free
        const QMap<QString, QStringList> usbSlaves{
            {"sda", {}}, {"sda1", {}}, {"sda2", {}},
            {"sdb", {}}, {"sdb1", {}}, {"zram0", {}}};
        const QMap<QString, QString> usbParent{{"sda1", "sda"},
                                               {"sda2", "sda"},
                                               {"sdb1", "sdb"}};
        const auto usbProt = protectedFromFacts(
            {{"sdb1", "/run/archiso/bootmnt", true},
             {"sda1", "/efi", true}},
            usbSlaves, usbParent);
        CHECK(usbProt.disks == QSet<QString>{"sdb"});
        CHECK(diskRefusalReason("/dev/sdb", usbProt) == "live");
        CHECK(diskRefusalReason("/dev/sda", usbProt).isEmpty());
        // Stale VISION automount variants
        CHECK(isStaleVisionMount("/run/media/glass/VISION_ROOT1"));
        CHECK(isStaleVisionMount("/media/glass/VISION_EFI"));
        CHECK(!isStaleVisionMount("/run/media/glass/VISION_BACKUP"));
    }

    // sgdisk size formatting
    CHECK(sizeGiBArg(1) == "1");
    CHECK(sizeGiBArg(1.5) == "1.5");
    CHECK(sizeGiBArg(20.25) == "20.25");
    CHECK(sizeGiBArg(0.5).isEmpty());
    CHECK(sizeGiBArg(std::numeric_limits<double>::quiet_NaN()).isEmpty());
    CHECK(sizeGiBArg(std::numeric_limits<double>::infinity()).isEmpty());
    CHECK(sizeGiBArg(1e9).isEmpty());

    // Partition label
    CHECK(cleanPartitionName("My Data") == "My Data");
    CHECK(cleanPartitionName("a;rm -rf /") == "a_rm -rf _");
    CHECK(cleanPartitionName("") == "VISION");
    CHECK(cleanPartitionName(";;;") == "___");

    // Disk identity line: twin same-model same-size disks read
    // differently at the erase click; a missing serial/transport
    // is simply absent, never an error or a requirement.
    {
        const QString a = diskIdentityText(
            "Samsung SSD 990 PRO", "512 GB", "/dev/nvme0n1",
            "nvme", "S7KGNJ0W123456A");
        const QString b = diskIdentityText(
            "Samsung SSD 990 PRO", "512 GB", "/dev/nvme1n1",
            "nvme", "S7KGNJ0W654321B");
        CHECK(a != b);
        CHECK(a.contains("/dev/nvme0n1"));
        CHECK(a.contains("NVME"));
        CHECK(a.contains("Serial S7KGNJ0W123456A"));
        const QString vm = diskIdentityText(
            "", "40 GB", "/dev/vda", "", "");
        CHECK(vm.contains("Unknown disk 40 GB"));
        CHECK(vm.contains("/dev/vda"));
        CHECK(!vm.contains("Serial"));
        CHECK(!vm.contains("Transport"));
        CHECK(!vm.contains("unavailable"));
        // Crafted device strings cannot forge extra lines.
        CHECK(!diskIdentityText("Evil\nDisk", "1 GB", "/dev/sda",
                                "usb", "X\nY").contains('\n'));
        CHECK(existingContentsText({})
              == "Existing partitions: none");
        const QString contents = existingContentsText(
            {QStringLiteral("“Windows” (NTFS, 200 GB, /dev/nvme0n1p3)"),
             QStringLiteral("“EFI” (FAT32, 1 GB, /dev/nvme0n1p1)")});
        CHECK(contents.contains("Windows"));
        CHECK(contents.contains("EFI"));
        CHECK(contents.startsWith("Existing partitions: "));
    }


    // Target pacman.conf: [visionos] guaranteed, [glassos] dropped
    const QString stock = "[core]\nInclude = /etc/pacman.d/mirrorlist\n";
    const QString fixed = targetPacmanConf(stock);
    CHECK(fixed.contains("[visionos]"));
    CHECK(fixed.contains("gutsofpratik.github.io/Vision-OS"));
    CHECK(fixed.contains("SigLevel = Optional"));
    CHECK(fixed.indexOf("[visionos]") > fixed.indexOf("[core]"));
    const QString live = stock
        + "[glassos]\nServer = file:///build/repo\n"
        + "[visionos]\nSigLevel = Required TrustedOnly\n"
          "Server = https://gutsofpratik.github.io/Vision-OS/$arch\n";
    const QString kept = targetPacmanConf(live);
    CHECK(!kept.contains("[glassos]"));
    CHECK(!kept.contains("file:///build"));
    CHECK(kept.count("[visionos]") == 1);
    CHECK(kept.contains("[core]"));
    // Required live config must not lock fresh installs out:
    // packages are unsigned, [visionos] is always Optional.
    CHECK(kept.contains("SigLevel = Optional"));
    CHECK(!kept.contains("Required TrustedOnly"));
    // [visionos] with no SigLevel line must not inherit global
    // Required: Optional is inserted inside the section.
    const QString noSig = targetPacmanConf(
        stock + "[visionos]\n"
        "Server = https://gutsofpratik.github.io/Vision-OS/$arch\n"
        "[extra]\nInclude = /etc/pacman.d/mirrorlist\n");
    CHECK(noSig.contains("SigLevel = Optional"));
    CHECK(noSig.indexOf("SigLevel = Optional")
          < noSig.indexOf("[extra]"));
    // Trailing-comment headers count (batch23 P2-A): recognised,
    // forced Optional, never duplicated; [glassos] still dropped.
    const QString commented = targetPacmanConf(
        stock
        + "[glassos] # build repo\nServer = file:///build/repo\n"
        + "  [visionos] # mine\r\n"
          "SigLevel = Required TrustedOnly\n"
          "Server = https://gutsofpratik.github.io/Vision-OS/$arch\n");
    CHECK(commented.count("[visionos]") == 1);
    CHECK(commented.contains("[visionos] # mine"));
    CHECK(commented.contains("SigLevel = Optional"));
    CHECK(!commented.contains("Required"));
    CHECK(!commented.contains("[glassos]"));
    CHECK(!commented.contains("file:///build"));
    // Duplicate [visionos] (plain + commented): both forced
    // Optional, no third section appended.
    const QString dup = targetPacmanConf(
        "[visionos]\nSigLevel = Required\n"
        "[visionos]#again\nServer = https://example.invalid/$arch\n");
    CHECK(dup.count("[visionos]") == 2);
    CHECK(!dup.contains("Required"));
    CHECK(dup.count("SigLevel = Optional") == 2);
    // Include-only config: the included file may not exist on the
    // target, so an explicit [visionos] is still appended and the
    // Include line itself is preserved.
    const QString incOnly = targetPacmanConf(
        "[options]\nInclude = /etc/pacman.d/visionos.conf\n");
    CHECK(incOnly.contains("Include = /etc/pacman.d/visionos.conf"));
    CHECK(incOnly.count("[visionos]") == 1);
    CHECK(incOnly.contains("SigLevel = Optional"));

    // lsblk disk-list honesty (backend batch59): a failed,
    // timed-out, crashed or unreadable lsblk run must never
    // read as "no disks" -- only a clean run whose JSON really
    // carries a (possibly empty) blockdevices array may.
    const QByteArray goodJson =
        "{\"blockdevices\":[{\"name\":\"sda\",\"type\":\"disk\"}]}";
    const QByteArray emptyJson = "{\"blockdevices\":[]}";
    CHECK(lsblkDisksError(true, true, false, false, 0, goodJson)
              .isEmpty());
    CHECK(lsblkDisksError(true, true, false, false, 0, emptyJson)
              .isEmpty()); // genuinely no disks is not an error
    CHECK(lsblkDisksError(false, false, false, false, 0, {})
          == "missing");
    CHECK(lsblkDisksError(true, false, false, false, 0, {})
          == "start");
    CHECK(lsblkDisksError(true, true, true, false, 0, goodJson)
          == "timeout");
    CHECK(lsblkDisksError(true, true, false, true, 0, goodJson)
          == "crash");
    // Nonzero exit: even parseable output may be a partial list.
    CHECK(lsblkDisksError(true, true, false, false, 1, goodJson)
          == "exit");
    CHECK(lsblkDisksError(true, true, false, false, 0, {})
          == "parse");
    CHECK(lsblkDisksError(true, true, false, false, 0,
                          "{\"blockdevices\":[{\"name\":\"sd")
          == "parse"); // truncated/partial JSON
    CHECK(lsblkDisksError(true, true, false, false, 0, "{}")
          == "parse"); // no blockdevices key
    CHECK(lsblkDisksError(true, true, false, false, 0,
                          "{\"blockdevices\":{}}")
          == "parse"); // wrong shape
    CHECK(lsblkDisksError(true, true, false, false, 0, "[]")
          == "parse");

    // Dry-run/preview gate: one env switch, parsed by value.
    // "=0" must never enable preview (batch-9 LOW).
    // Env on: simulation allowed, destructive refused outright.
    // gate it), simulation refused — never exposed in production.


    // Dependency-manifest installation (Pratik, Dec 21): no
    // hardcoded package names/filenames in the installer; the
    // fetched list is the process. Simulated generation flip:
    // old glass-shell filename gone, new one in the re-fetched
    // manifest, unchanged files kept, install completes.
    {
        const QString shaA(64, 'a'), shaB(64, 'b'), shaC(64, 'c'),
            shaD(64, 'd');
        auto manifestJson = [&](const QString& shellFile,
                                const QString& shellSha,
                                qint64 shellSize) {
            return QStringLiteral(
                       "{\"schema\":1,\"generation\":\"561.1\","
                       "\"targets\":[\"base\",\"glass-shell\"],"
                       "\"database\":{\"file\":"
                       "\"visionos-install.db.tar.gz\",\"url\":"
                       "\"https://example.invalid/x86_64/"
                       "visionos-install.db.tar.gz\",\"sha256\":\"%1\","
                       "\"size\":100},\"packages\":["
                       "{\"name\":\"base\",\"file\":"
                       "\"base-3-2-any.pkg.tar.zst\",\"url\":"
                       "\"https://example.invalid/x86_64/"
                       "base-3-2-any.pkg.tar.zst\",\"sha256\":\"%2\","
                       "\"size\":1000},"
                       "{\"name\":\"glass-shell\",\"file\":\"%3\","
                       "\"url\":\"https://example.invalid/x86_64/%3\","
                       "\"sha256\":\"%4\",\"size\":%5}]}")
                .arg(shaA, shaB, shellFile, shellSha)
                .arg(shellSize)
                .toUtf8();
        };
        const InstallManifest m1 = parseInstallManifest(manifestJson(
            "glass-shell-0.1.0.561.1-1-x86_64.pkg.tar.zst", shaC,
            2000));
        CHECK(m1.error.isEmpty());
        CHECK(m1.generation == "561.1");
        CHECK(m1.targets == QStringList({"base", "glass-shell"}));
        CHECK(m1.packages.size() == 2);
        CHECK(fetchedManifestError(m1).isEmpty());
        // Fresh start: everything downloads.
        CHECK(planManifestDownloads(m1, {}).size() == 3);
        // Partial download, then generation flips: base + db
        // already on disk at exact size, old shell file partial.
        const QMap<QString, qint64> onDisk{
            {"visionos-install.db.tar.gz", 100},
            {"base-3-2-any.pkg.tar.zst", 1000},
            {"glass-shell-0.1.0.561.1-1-x86_64.pkg.tar.zst", 500}};
        const InstallManifest m2 = parseInstallManifest(manifestJson(
            "glass-shell-0.1.0.562.1-1-x86_64.pkg.tar.zst", shaD,
            2100));
        CHECK(m2.error.isEmpty());
        const auto need = planManifestDownloads(m2, onDisk);
        CHECK(need.size() == 1); // only the new shell file moves
        CHECK(need.first().file
              == "glass-shell-0.1.0.562.1-1-x86_64.pkg.tar.zst");
        CHECK(need.first().url.endsWith(need.first().file));
        // After downloading it, plan is empty: install completes.
        QMap<QString, qint64> done = onDisk;
        done.insert(need.first().file, need.first().size);
        CHECK(planManifestDownloads(m2, done).isEmpty());
        // Wrong-size existing file is re-downloaded, not trusted.
        done["base-3-2-any.pkg.tar.zst"] = 999;
        CHECK(planManifestDownloads(m2, done).size() == 1);
        // Checksum lines cover db + every package, exact paths.
        const QString lines =
            manifestChecksumLines(m2, "/repo");
        CHECK(lines.count('\n') == 3);
        CHECK(lines.contains(shaD + "  /repo/glass-shell-"
                                      "0.1.0.562.1-1-x86_64.pkg.tar.zst"));
        // Checksum mismatch detection (verify step semantics):
        // hash of corrupted bytes != manifest sha256.
        const QByteArray good = "package-bytes";
        const QString goodSha = QString::fromLatin1(
            QCryptographicHash::hash(good,
                                     QCryptographicHash::Sha256)
                .toHex());
        CHECK(validSha256Hex(goodSha));
        CHECK(QString::fromLatin1(QCryptographicHash::hash(
                  QByteArray("corrupted"),
                  QCryptographicHash::Sha256).toHex())
              != goodSha);

        // Packaging schema (build-dependency-manifest.py):
        // pacstrap_targets + filename/download_url/mirror_url,
        // no database entry.
        const QByteArray pkgSchema = QStringLiteral(
            "{\"schema\":1,\"generation\":\"562.1\","
            "\"pacstrap_targets\":[\"base\",\"glass-shell\"],"
            "\"packages\":["
            "{\"name\":\"base\",\"filename\":"
            "\"base-3-2-any.pkg.tar.zst\",\"download_url\":"
            "\"https://archive.archlinux.org/packages/b/base/"
            "base-3-2-any.pkg.tar.zst\",\"mirror_url\":"
            "\"https://mirror.example/base-3-2-any.pkg.tar.zst\","
            "\"sha256\":\"%1\",\"size\":1000,\"source\":\"arch\"},"
            "{\"name\":\"glass-shell\",\"filename\":"
            "\"glass-shell-0.1.0.562.1-1-x86_64.pkg.tar.zst\","
            "\"download_url\":\"https://gutsofpratik.github.io/"
            "Vision-OS/x86_64/"
            "glass-shell-0.1.0.562.1-1-x86_64.pkg.tar.zst\","
            "\"sha256\":\"%2\",\"size\":2100,"
            "\"source\":\"visionos\"}],"
            "\"package_count\":2,\"total_bytes\":3100}")
            .arg(shaB, shaD).toUtf8();
        const InstallManifest pm = parseInstallManifest(pkgSchema);
        CHECK(pm.error.isEmpty());
        CHECK(pm.database.file.isEmpty()); // repo-add locally
        CHECK(pm.targets == QStringList({"base", "glass-shell"}));
        CHECK(pm.packages.first().mirrorUrl.contains("mirror"));
        CHECK(fetchedManifestError(pm).isEmpty());
        CHECK(planManifestDownloads(pm, {}).size() == 2);
        CHECK(manifestChecksumLines(pm, "/repo").count('\n') == 2);
        // CONTRACT fixture from the REAL live manifest
        // (gen571.1, Dec 21): every entry variant packaging
        // actually publishes. Pratik's 1% failure: Arch epoch
        // filenames carry a colon (51 of 788 entries) and the
        // filename regex rejected them, while harness fixtures
        // only had colon-free names. Exact live entries below:
        // arch+mirror_url+epoch, arch+epoch target, visionos
        // without mirror_url.
        const QByteArray liveSchema = QStringLiteral(
            "{\"schema\":1,\"generation\":\"0.1.0.571.1\","
            "\"pacstrap_targets\":[\"avahi\",\"cups\","
            "\"glass-shell\"],\"packages\":["
            "{\"name\":\"alsa-card-profiles\",\"filename\":"
            "\"alsa-card-profiles-1:1.6.12-1-x86_64.pkg.tar.zst\","
            "\"download_url\":\"https://archive.archlinux.org/"
            "packages/a/alsa-card-profiles/"
            "alsa-card-profiles-1:1.6.12-1-x86_64.pkg.tar.zst\","
            "\"mirror_url\":\"https://fastly.mirror.pkgbuild.com/"
            "extra/os/x86_64/"
            "alsa-card-profiles-1:1.6.12-1-x86_64.pkg.tar.zst\","
            "\"sha256\":\"eee9adbaccc516a82f650ee92bfe4184224d99"
            "ba4f4097e907b66a8d866e83b6\",\"size\":28969,"
            "\"source\":\"arch\"},"
            "{\"name\":\"avahi\",\"filename\":"
            "\"avahi-1:0.9rc5-2-x86_64.pkg.tar.zst\","
            "\"download_url\":\"https://archive.archlinux.org/"
            "packages/a/avahi/avahi-1:0.9rc5-2-x86_64.pkg.tar.zst\","
            "\"mirror_url\":\"https://fastly.mirror.pkgbuild.com/"
            "extra/os/x86_64/avahi-1:0.9rc5-2-x86_64.pkg.tar.zst\","
            "\"sha256\":\"be55af7cf20701e6e9786d15cc20b36e6764b5d"
            "062261cad7954db34e9dd9408\",\"size\":435520,"
            "\"source\":\"arch\"},"
            "{\"name\":\"cups\",\"filename\":"
            "\"cups-2:2.4.21-1-x86_64.pkg.tar.zst\","
            "\"download_url\":\"https://archive.archlinux.org/"
            "packages/c/cups/cups-2:2.4.21-1-x86_64.pkg.tar.zst\","
            "\"mirror_url\":\"https://fastly.mirror.pkgbuild.com/"
            "extra/os/x86_64/cups-2:2.4.21-1-x86_64.pkg.tar.zst\","
            "\"sha256\":\"73af091f98c303bba474309399b1d2ddd81c3f5"
            "4264d5932b8c83a98bc501add\",\"size\":5438910,"
            "\"source\":\"arch\"},"
            "{\"name\":\"glass-shell\",\"filename\":"
            "\"glass-shell-0.1.0.571.1-1-x86_64.pkg.tar.zst\","
            "\"download_url\":\"https://gutsofpratik.github.io/"
            "Vision-OS/x86_64/"
            "glass-shell-0.1.0.571.1-1-x86_64.pkg.tar.zst\","
            "\"sha256\":\"0b099a82e1dd76753d70ec492849e82e51fbc8e"
            "3cc7a0cacfdaa2ac652673db9\",\"size\":3545822,"
            "\"source\":\"visionos\"}],"
            "\"package_count\":4,\"total_bytes\":9542821}")
            .toUtf8();
        const InstallManifest lm = parseInstallManifest(liveSchema);
        CHECK(lm.error.isEmpty());
        CHECK(lm.packages.size() == 4);
        CHECK(fetchedManifestError(lm).isEmpty());
        CHECK(planManifestDownloads(lm, {}).size() == 4);
        CHECK(manifestChecksumLines(lm, "/repo").count('\n') == 4);
        CHECK(manifestChecksumLines(lm, "/repo").contains(
            "/repo/alsa-card-profiles-1:1.6.12-1-"
            "x86_64.pkg.tar.zst"));
        // Tilde versions (valid Arch) parse too; traversal and
        // slash in a filename stay refused even with a colon.
        QByteArray tilde = liveSchema;
        tilde.replace("avahi-1:0.9rc5-2", "avahi-1:0.9~rc5-2");
        CHECK(parseInstallManifest(tilde).error.isEmpty());
        QByteArray slash = liveSchema;
        slash.replace("alsa-card-profiles-1:1.6.12-1",
                      "../alsa-card-profiles-1:1.6.12-1");
        CHECK(!parseInstallManifest(slash).error.isEmpty());
        // Invalid manifests are refused, never guessed at.
        CHECK(!parseInstallManifest("{}").error.isEmpty());
        CHECK(!parseInstallManifest("not json").error.isEmpty());
        CHECK(!parseInstallManifest(
                   manifestJson("../evil.pkg.tar.zst", shaC, 1))
                   .error.isEmpty());
        CHECK(!parseInstallManifest(manifestJson(
                   "glass-shell-1-1-x86_64.pkg.tar.zst", "xyz", 1))
                   .error.isEmpty());
        CHECK(!parseInstallManifest(manifestJson(
                   "glass-shell-1-1-x86_64.pkg.tar.zst", shaC, 0))
                   .error.isEmpty());
        // Target missing from closure: refused (would send
        // pacstrap back to a rolling repo).
        QByteArray noTarget = manifestJson(
            "glass-shell-1-1-x86_64.pkg.tar.zst", shaC, 10);
        noTarget.replace("\"glass-shell\"]", "\"glass-shell\",\"linux\"]");
        CHECK(!parseInstallManifest(noTarget).error.isEmpty());
        // Duplicate package: refused.
        QByteArray dup = manifestJson(
            "glass-shell-1-1-x86_64.pkg.tar.zst", shaC, 10);
        dup.replace("\"size\":10}]}",
                    "\"size\":10},{\"name\":\"glass-shell\","
                    "\"file\":\"glass-shell-2-1-x86_64.pkg.tar.zst\","
                    "\"url\":\"https://example.invalid/x86_64/"
                    "glass-shell-2-1-x86_64.pkg.tar.zst\","
                    "\"sha256\":\"" + shaD.toUtf8()
                        + "\",\"size\":10}]}");
        CHECK(!parseInstallManifest(dup).error.isEmpty());
        // Fetched-manifest URL rules: https + exact filename.
        QByteArray http = manifestJson(
            "glass-shell-1-1-x86_64.pkg.tar.zst", shaC, 10);
        http.replace("https://", "http://");
        CHECK(!fetchedManifestError(parseInstallManifest(http))
                   .isEmpty());
        QByteArray wrongName = manifestJson(
            "glass-shell-1-1-x86_64.pkg.tar.zst", shaC, 10);
        wrongName.replace("/glass-shell-1-1-x86_64.pkg.tar.zst\"",
                          "/other-1-1-x86_64.pkg.tar.zst\"");
        CHECK(!fetchedManifestError(parseInstallManifest(wrongName))
                   .isEmpty());
        // Install config: file:// only, no network repos.
        const QString conf = installPacmanConf("/repo");
        CHECK(conf.contains("[visionos-install]"));
        CHECK(conf.contains("Server = file:///repo"));
        CHECK(!conf.contains("https://"));
        CHECK(!conf.contains("[core]"));
        CHECK(!conf.contains("[visionos]\n"));
        // Retrieve-failure shapes from Pratik's Dec 21 log.
        CHECK(isRetrieveFailure(
            "requested URL returned error: 404\nwarning: failed "
            "to retrieve some files"));
        CHECK(isRetrieveFailure("error: failed retrieving file "
                                "'glass-shell.pkg.tar.zst'"));
        CHECK(!isRetrieveFailure("error: target not found: x"));
        CHECK(!isRetrieveFailure(""));
    }


    // ---- Progress / ETA (Pratik Dec 21 19:50 IST) ----
    // Live manifest that day: 788 packages, 1,805,287,994
    // bytes; his curl meter showed ~8 MB/s and 1.457 GB down
    // while the screen froze at 2% / 126->173 min. Simulate
    // that exact run through the new helpers.
    {
        const qint64 total = 1805287994LL;
        CHECK(byteFraction(0, total) == 0.0);
        CHECK(byteFraction(total, total) == 1.0);
        CHECK(byteFraction(total * 2, total) == 1.0);
        CHECK(byteFraction(-5, total) == 0.0);
        CHECK(byteFraction(100, 0) == 0.0);
        // 1.457 GB of 1.805 GB = ~81% of the download phase.
        const double f = byteFraction(1457000000LL, total);
        CHECK(f > 0.80 && f < 0.82);
        // At 8 MB/s the whole download is ~226 s, and from
        // 1.457 GB only ~44 s remain -- never 126 minutes.
        CHECK(total / 8000000.0 > 220 && total / 8000000.0 < 230);
        CHECK((total - 1457000000LL) / 8000000.0 < 60);
        CHECK(humanBytes(total) == "1.68 GB");
        CHECK(humanBytes(1457000000LL) == "1.36 GB");
        CHECK(humanBytes(8000000) == "8 MB");
        CHECK(humanBytes(512) == "512 B");
        CHECK(humanBytes(2048) == "2 KB");
        CHECK(humanBytes(-1) == "0 B");

        // Weighted progress: download (35) inside a ~130 total
        // must move the bar continuously, not freeze at 2%.
        const QList<double> w = {1, 2, 35, 3, 2, 1, 40, 46};
        const double atStart = weightedProgress(w, 2, 0.0);
        const double at81 = weightedProgress(w, 2, f);
        const double atEnd = weightedProgress(w, 2, 1.0);
        CHECK(atStart > 0.01 && atStart < 0.04);
        CHECK(at81 > 0.24 && at81 < 0.27);
        CHECK(atEnd > 0.28 && atEnd < 0.30);
        CHECK(weightedProgress(w, 0, 0.0) == 0.0);
        CHECK(weightedProgress(w, 7, 1.0) == 1.0);
        CHECK(weightedProgress({}, 0, 0.5) == 0.0);
        CHECK(weightedProgress(w, 2, 2.0) == atEnd); // clamped
        CHECK(weightedProgress(w, 2, -1.0) == atStart);
        // Monotonic across the whole simulated install.
        double prev = 0;
        bool mono = true;
        for (int step = 0; step < w.size(); ++step)
            for (double fr = 0; fr <= 1.001; fr += 0.1) {
                const double p = weightedProgress(w, step, fr);
                if (p < prev - 1e-9) mono = false;
                prev = p;
            }
        CHECK(mono);
        CHECK(prev == 1.0);

        // EMA rate + ETA: simulate 0.5 s polls at 8 MB/s.
        double rate = 0, prog = atStart, lastProg = prog;
        double etaAt81 = -1;
        for (int tick = 0; tick <= 452; ++tick) {
            const qint64 bytes = qMin<qint64>(
                total, qint64(tick * 0.5 * 8000000.0));
            prog = weightedProgress(
                w, 2, byteFraction(bytes, total));
            if (tick > 0) {
                double sample = (prog - lastProg) / 0.5;
                if (sample > 0.02) sample = 0.02;
                rate = emaRate(rate, sample, 0.08);
            }
            lastProg = prog;
            if (bytes >= 1457000000LL && etaAt81 < 0)
                etaAt81 = etaSeconds(prog, rate);
        }
        CHECK(rate > 0);
        // ETA at 81% downloaded: minutes, sane, and far below
        // the 126/173-minute climb in the photo.
        CHECK(etaAt81 > 60 && etaAt81 < 900);
        CHECK(etaSeconds(0.5, 0.0) == -1.0);
        CHECK(etaSeconds(0.5, -1.0) == -1.0);
        CHECK(etaSeconds(1.0, 0.001) == 0.0);
        CHECK(etaSeconds(0.02, 1e-9) == 10800.0); // capped
        CHECK(etaSeconds(0.9, 0.001) > 99
              && etaSeconds(0.9, 0.001) < 101);
        // ETA decreases as progress advances at a steady rate.
        CHECK(etaSeconds(0.3, 0.001) > etaSeconds(0.6, 0.001));
        CHECK(emaRate(0, 5.0, 0.08) == 5.0);   // seed
        CHECK(emaRate(5.0, 5.0, 0.08) == 5.0); // steady
        CHECK(emaRate(5.0, 0.0, 0.08) < 5.0);  // stall decays
        CHECK(emaRate(5.0, 10.0, 0.08) > 5.0
              && emaRate(5.0, 10.0, 0.08) < 10.0);
        CHECK(clamp01(-1) == 0.0 && clamp01(2) == 1.0
              && clamp01(0.5) == 0.5);

        // Checklist phases: duplicates collapse globally and
        // the row follows the label, not the raw step index.
        const QStringList labels = {
            "Preparing", "Preparing", "Downloading",
            "Verifying", "Preparing", "Erasing",
            "Configuring", "Configuring updates",
            "Configuring"};
        const QStringList phases = phaseLabels(labels);
        CHECK(phases.size() == 6);
        CHECK(phases[0] == "Preparing" && phases[1] == "Downloading"
              && phases[2] == "Verifying" && phases[3] == "Erasing");
        CHECK(phaseIndexFor(labels, 2) == 1); // Downloading
        CHECK(phaseIndexFor(labels, 3) == 2); // Verifying
        CHECK(phaseIndexFor(labels, 4) == 0); // Preparing again
        CHECK(phaseIndexFor(labels, 8) == 4); // Configuring
        CHECK(phaseIndexFor(labels, -1) == -1);
        CHECK(phaseIndexFor(labels, 99) == -1);
        CHECK(phaseLabels({}).isEmpty());

        // Log spam filters: Pratik's curl meter lines go,
        // real errors stay.
        CHECK(isCurlProgressLine(
            "  0 1805M    0 1457M    0     0  8089k      0  "
            "0:03:43  0:02:53  0:00:50 9050k"));
        CHECK(isCurlProgressLine(
            "% Total    % Received % Xferd  Average Speed"));
        CHECK(isCurlProgressLine(
            "Dload  Upload   Total   Spent    Left  Speed"));
        CHECK(!isCurlProgressLine(
            "curl: (22) The requested URL returned error: 404"));
        CHECK(!isCurlProgressLine("Downloading installation files"));
        CHECK(isChecksumOkLine(
            "/var/cache/glass-installer/install-repo/a.pkg: OK"));
        CHECK(!isChecksumOkLine(
            "/var/cache/glass-installer/install-repo/a.pkg: FAILED"));
        int done = 0, tot = 0;
        CHECK(parseInstallCount("(123/788) installing firefox",
                                done, tot)
              && done == 123 && tot == 788);
        CHECK(parseInstallCount("(788/788) installing x", done, tot)
              && done == 788);
        CHECK(!parseInstallCount("installing firefox", done, tot));
        CHECK(!parseInstallCount("(900/788) installing x", done, tot));
        CHECK(!parseInstallCount("(1/0) installing x", done, tot));
    }

    // Installer self-update + already-installed + EFI boot
    // preference (Pratik, Dec 21 19:52/19:54 IST).
    {
        // Version extraction from exact filenames.
        CHECK(packageVersionFromFilename(
                  "glass-installer",
                  "glass-installer-0.1.0.617.1-1-x86_64.pkg.tar.zst")
              == "0.1.0.617.1-1");
        CHECK(packageVersionFromFilename(
                  "glass-icon-theme",
                  "glass-icon-theme-0.1.0.617.1-1-any.pkg.tar.zst")
              == "0.1.0.617.1-1");
        CHECK(packageVersionFromFilename(
                  "avahi", "avahi-1:0.9rc5-2-x86_64.pkg.tar.zst")
              == "1:0.9rc5-2");
        CHECK(packageVersionFromFilename(
                  "glass-installer", "glass-shell-1-1-x86_64.pkg.tar.zst")
                  .isEmpty());
        CHECK(packageVersionFromFilename("glass-installer", "junk")
                  .isEmpty());
        CHECK(packageVersionFromFilename(
                  "glass-installer",
                  "glass-installer-1-1-unknownarch.pkg.tar.zst")
                  .isEmpty());
        // Version compare: generation ordering is numeric.
        CHECK(comparePackageVersions("0.1.0.617.1-1",
                                     "0.1.0.580.1-1") > 0);
        CHECK(comparePackageVersions("0.1.0.580.1-1",
                                     "0.1.0.617.1-1") < 0);
        CHECK(comparePackageVersions("0.1.0.617.1-1",
                                     "0.1.0.617.1-1") == 0);
        CHECK(comparePackageVersions("0.1.0.99.1-1",
                                     "0.1.0.617.1-1") < 0);
        CHECK(comparePackageVersions("0.1.0.617.1-2",
                                     "0.1.0.617.1-1") > 0);
        CHECK(comparePackageVersions("1:0.9-1", "9.9-9") > 0);
        CHECK(comparePackageVersions("0.1.0-1", "0.1.0.1-1") < 0);
        CHECK(comparePackageVersions("2.0-1", "10.0-1") < 0);

        const QString sha(64, 'e');
        auto suManifest = [&](const QString& installerFile) {
            return QStringLiteral(
                       "{\"schema\":1,\"generation\":\"617.1\","
                       "\"pacstrap_targets\":[\"base\"],"
                       "\"packages\":[{\"name\":\"base\","
                       "\"filename\":\"base-3-2-any.pkg.tar.zst\","
                       "\"download_url\":\"https://example.invalid/"
                       "base-3-2-any.pkg.tar.zst\",\"sha256\":\"%1\","
                       "\"size\":1000,\"source\":\"arch\"}],"
                       "\"installer_self_update\":["
                       "{\"name\":\"glass-installer\",\"filename\":"
                       "\"%2\",\"download_url\":"
                       "\"https://example.invalid/%2\","
                       "\"sha256\":\"%1\",\"size\":500,"
                       "\"source\":\"visionos\"},"
                       "{\"name\":\"glass-ui\",\"filename\":"
                       "\"glass-ui-0.1.0.617.1-1-x86_64.pkg.tar.zst\","
                       "\"download_url\":\"https://example.invalid/"
                       "glass-ui-0.1.0.617.1-1-x86_64.pkg.tar.zst\","
                       "\"sha256\":\"%1\",\"size\":900,"
                       "\"source\":\"visionos\"}]}")
                .arg(sha, installerFile)
                .toUtf8();
        };
        const InstallManifest newer = parseInstallManifest(
            suManifest(
                "glass-installer-0.1.0.617.1-1-x86_64.pkg.tar.zst"));
        CHECK(newer.error.isEmpty());
        CHECK(newer.selfUpdateError.isEmpty());
        CHECK(newer.selfUpdate.size() == 2);
        // Newer listed installer -> update; same -> current;
        // older listed -> current (never downgrade).
        CHECK(selfUpdateDecision("0.1.0.580.1-1", newer, false)
              == SelfUpdateDecision::Update);
        CHECK(selfUpdateDecision("0.1.0.617.1-1", newer, false)
              == SelfUpdateDecision::UpToDate);
        CHECK(selfUpdateDecision("0.1.0.999.1-1", newer, false)
              == SelfUpdateDecision::UpToDate);
        // Loop guard: once per boot, whatever the versions.
        CHECK(selfUpdateDecision("0.1.0.580.1-1", newer, true)
              == SelfUpdateDecision::AlreadyTried);
        // Unknown running version / no entry: proceed bundled.
        CHECK(selfUpdateDecision("", newer, false)
              == SelfUpdateDecision::UnknownVersion);
        const InstallManifest noSu = parseInstallManifest(
            suManifest(
                "glass-installer-0.1.0.617.1-1-x86_64.pkg.tar.zst")
                .replace("installer_self_update", "other_field"));
        CHECK(noSu.error.isEmpty());
        CHECK(selfUpdateDecision("0.1.0.580.1-1", noSu, false)
              == SelfUpdateDecision::NoEntry);
        // Malformed self-update set disables ONLY self-update;
        // the install manifest stays valid (in-flight safety).
        QByteArray badSu = suManifest(
            "glass-installer-0.1.0.617.1-1-x86_64.pkg.tar.zst");
        badSu.replace("https://example.invalid/glass-installer",
                      "http://example.invalid/glass-installer");
        const InstallManifest bad = parseInstallManifest(badSu);
        CHECK(bad.error.isEmpty());
        CHECK(!bad.selfUpdateError.isEmpty());
        CHECK(bad.selfUpdate.isEmpty());
        CHECK(selfUpdateDecision("0.1.0.580.1-1", bad, false)
              == SelfUpdateDecision::NoEntry);
        // Self-update set without glass-installer is unusable.
        QByteArray noInstaller = suManifest(
            "glass-installer-0.1.0.617.1-1-x86_64.pkg.tar.zst");
        noInstaller.replace("\"name\":\"glass-installer\"",
                            "\"name\":\"glass-other\"");
        const InstallManifest ni =
            parseInstallManifest(noInstaller);
        CHECK(ni.error.isEmpty());
        CHECK(!ni.selfUpdateError.isEmpty());

        // Already-installed detection: both labels required.
        CHECK(hasInstalledVision({"VISION_EFI", "VISION_ROOT"}));
        CHECK(hasInstalledVision(
            {"VISION_ROOT", "data", "VISION_EFI"}));
        CHECK(!hasInstalledVision({"VISION_EFI"}));
        CHECK(!hasInstalledVision({"VISION_ROOT"}));
        CHECK(!hasInstalledVision({}));
        CHECK(!hasInstalledVision({"EFI", "root"}));

        // EFI entry parsing + preference (VMware ISO-boot fix).
        const QString efiOut = QStringLiteral(
            "BootCurrent: 0002\n"
            "Timeout: 1 seconds\n"
            "BootOrder: 0002,0000,0001\n"
            "Boot0000* Linux Boot Manager\tHD(1,GPT,x)/"
            "\\EFI\\systemd\\systemd-bootx64.efi\n"
            "Boot0001* Vision\tHD(1,GPT,x)/\\EFI\\BOOT\\"
            "BOOTX64.EFI\n"
            "Boot0002* UEFI: VMware Virtual SATA CDROM Drive\n"
            "Boot0003  UiApp\n");
        const auto entries = parseEfiBootEntries(efiOut);
        CHECK(entries.size() == 4);
        CHECK(entries[0].number == "0000");
        CHECK(entries[0].label == "Linux Boot Manager");
        CHECK(entries[1].label == "Vision");
        CHECK(chooseInstalledBootEntry(entries) == "0001");
        CHECK(parseBootOrder(efiOut) == "0002,0000,0001");
        CHECK(bootOrderWithFirst("0002,0000,0001", "0001")
              == "0001,0002,0000");
        CHECK(bootOrderWithFirst("", "0001") == "0001");
        CHECK(bootOrderWithFirst("0001,0001,0002", "0001")
              == "0001,0002");
        // No Vision entry: systemd-boot entry is the fallback;
        // removable/network only: honest none.
        CHECK(chooseInstalledBootEntry(parseEfiBootEntries(
                  "Boot0000* Linux Boot Manager\n"
                  "Boot0002* UEFI: USB Drive\n"))
              == "0000");
        CHECK(chooseInstalledBootEntry(parseEfiBootEntries(
                  "Boot0002* UEFI: VMware Virtual SATA CDROM\n"
                  "Boot0003  UiApp\n"))
                  .isEmpty());
        CHECK(parseEfiBootEntries("").isEmpty());
        CHECK(parseBootOrder("").isEmpty());
    }

    // Firmware-aware bootloader (Pratik BIOS VM, Dec 21):
    // universal layout boots BIOS + UEFI, Secure Boot refused
    // pre-erase, no quiet black first boot.
    {
        CHECK(firmwareFromFacts(true) == Firmware::Uefi);
        CHECK(firmwareFromFacts(false) == Firmware::Bios);
        CHECK(!secureBootEnabled(QByteArray()));
        CHECK(!secureBootEnabled(QByteArray("\x07\x00\x00\x00\x00", 5)));
        CHECK(secureBootEnabled(QByteArray("\x07\x00\x00\x00\x01", 5)));
        CHECK(firmwareRefusal("x86_64", false).isEmpty());
        CHECK(firmwareRefusal("x86_64", true) == "secureboot");
        CHECK(firmwareRefusal("arm64", false) == "arch");
        CHECK(firmwareRefusal("arm64", true) == "arch");
        const QStringList sg = sgdiskLayoutArgs("/dev/sda");
        CHECK(sg.first() == "sgdisk" && sg.last() == "/dev/sda");
        CHECK(sg.contains("1:ef02"));   // bios_grub
        CHECK(sg.contains("1:0:+1MiB"));
        CHECK(sg.contains("2:ef00"));   // ESP retained
        CHECK(sg.contains("2:0:+1GiB"));
        CHECK(sg.contains("3:8304"));   // root
        CHECK(sg.contains("1:VISION_BIOS"));
        CHECK(sg.contains("2:VISION_EFI"));
        CHECK(sg.contains("3:VISION_ROOT"));
        CHECK(kBiosGrubPart == 1 && kEspPart == 2 && kRootPart == 3);
        const QString cmd = kernelCmdline(false);
        CHECK(cmd.contains("root=PARTLABEL=VISION_ROOT"));
        CHECK(cmd.contains("rootflags=subvol=@"));
        // Normal boot: no text lines (quiet+splash, status
        // hidden). Recovery: fully verbose error path.
        CHECK(cmd.contains("quiet"));
        CHECK(cmd.contains("splash"));
        CHECK(cmd.contains("systemd.show_status=false"));
        CHECK(kernelCmdline(true).contains("nomodeset"));
        CHECK(!kernelCmdline(true).contains("quiet"));
        CHECK(!kernelCmdline(true).contains("splash"));
        CHECK(kernelCmdline(true).contains(
            "systemd.show_status=true"));
        // Hidden menu: timeout 0, no cmdline editor.
        const QString lc = loaderConf();
        CHECK(lc.contains("default vision.conf"));
        CHECK(lc.contains("timeout 0"));
        CHECK(!lc.contains("timeout 3"));
        CHECK(lc.contains("editor no"));
        CHECK(lc.contains("console-mode keep"));
        const QString e = systemdBootEntry(false);
        CHECK(e.contains("linux /vmlinuz-linux"));
        CHECK(e.contains("initrd /initramfs-linux.img"));
        CHECK(e.contains("options " + cmd));
        const QString r = systemdBootEntry(true);
        CHECK(r.contains("Vision Recovery"));
        CHECK(r.contains("initramfs-linux-fallback.img"));
        const QString g = grubCfg();
        CHECK(g.contains("menuentry \"Vision\""));
        CHECK(g.contains("menuentry \"Vision Recovery\""));
        CHECK(g.contains("linux /vmlinuz-linux " + cmd));
        CHECK(g.contains("initrd /initramfs-linux.img"));
        CHECK(g.contains("initrd /initramfs-linux-fallback.img"));
        CHECK(g.contains("insmod part_gpt"));
        CHECK(g.contains("insmod fat"));
        // GRUB hidden menu + hold-Shift reveal; normal entry
        // quiet+splash, recovery line verbose.
        CHECK(g.contains("set timeout=0"));
        CHECK(g.contains("set timeout_style=hidden"));
        CHECK(g.contains("keystatus --shift"));
        CHECK(g.contains("linux /vmlinuz-linux " + cmd));
        CHECK(!g.contains("set timeout=3"));
        // MBR: protective-only (signature, no GRUB) must fail;
        // GRUB boot.img sector must pass.
        QByteArray prot(512, '\0');
        prot[510] = '\x55'; prot[511] = '\xaa';
        CHECK(!mbrHasGrubBootCode(prot));
        QByteArray grub = prot;
        grub.replace(0x180, 4, "GRUB");
        CHECK(mbrHasGrubBootCode(grub));
        QByteArray nosig = grub; nosig[511] = '\0';
        CHECK(!mbrHasGrubBootCode(nosig));
        CHECK(!mbrHasGrubBootCode(QByteArray(100, '\0')));
        CHECK(!mbrHasGrubBootCode(QByteArray()));
    }

    // Login verification parsers (Dec 21 20:03 IST: password
    // rejected at TTY, no login screen, install said Done).
    {
        const QString passwd =
            "root:x:0:0::/root:/bin/bash\n"
            "pratik:x:1000:1000:Pratik Soni:/home/pratik:/bin/bash\n";
        const auto pf = parsePasswdEntry(passwd, "pratik");
        CHECK(pf.found && pf.uid == 1000 && pf.gid == 1000);
        CHECK(pf.home == "/home/pratik");
        CHECK(pf.shell == "/bin/bash");
        CHECK(!parsePasswdEntry(passwd, "prati").found);
        CHECK(!parsePasswdEntry(passwd, "rootx").found);
        CHECK(!parsePasswdEntry("", "pratik").found);
        CHECK(parsePasswdEntry(passwd, "root").uid == 0);

        const qint64 today = 20400;
        const QString good =
            "root:!:20400:0:99999:7:::\n"
            "pratik:$6$rounds=5000$salt$hashvalue:20400:0:99999:7:::\n";
        const auto sf = parseShadowEntry(good, "pratik", today);
        CHECK(sf.found && sf.status == "P" && sf.hashPresent);
        CHECK(!sf.expired && !sf.passwordExpired);
        // Locked / no-password / star accounts are not P.
        CHECK(parseShadowEntry("u:!$6$s$h:20400:0:99999:7:::\n",
                               "u", today).status == "L");
        CHECK(parseShadowEntry("u::20400:0:99999:7:::\n",
                               "u", today).status == "NP");
        CHECK(parseShadowEntry("u:*:20400:0:99999:7:::\n",
                               "u", today).status == "L");
        CHECK(!parseShadowEntry("u:!:20400:0:99999:7:::\n",
                                "u", today).hashPresent);
        CHECK(!parseShadowEntry(good, "nobody", today).found);
        CHECK(!parseShadowEntry("", "pratik", today).found);
        // Exact user only, never a prefix neighbour.
        CHECK(!parseShadowEntry(good, "prati", today).found);
        // Account expiry day passed / still ahead / unset.
        CHECK(parseShadowEntry(
                  "u:$6$s$h:20000:0:99999:7::20399:\n", "u", today)
                  .expired);
        CHECK(!parseShadowEntry(
                   "u:$6$s$h:20000:0:99999:7::20401:\n", "u", today)
                   .expired);
        // Must-change (lastChange 0) and max-age passed.
        CHECK(parseShadowEntry("u:$6$s$h:0:0:99999:7:::\n",
                               "u", today).passwordExpired);
        CHECK(parseShadowEntry("u:$6$s$h:20000:0:90:7:::\n",
                               "u", today).passwordExpired);
        CHECK(!parseShadowEntry("u:$6$s$h:20350:0:90:7:::\n",
                                "u", today).passwordExpired);
        // yescrypt hash shape also counts.
        CHECK(parseShadowEntry(
                  "u:$y$j9T$salt$hash:20400:0:99999:7:::\n",
                  "u", today).hashPresent);

        CHECK(symlinkTargetEndsWith(
            "/usr/lib/systemd/system/sddm.service",
            "sddm.service"));
        CHECK(symlinkTargetEndsWith(
            "../sddm.service", "sddm.service"));
        CHECK(!symlinkTargetEndsWith(
            "/usr/lib/systemd/system/gdm.service",
            "sddm.service"));
        CHECK(!symlinkTargetEndsWith("", "sddm.service"));
        CHECK(symlinkTargetEndsWith(
            "/usr/lib/systemd/system/graphical.target",
            "graphical.target"));
        CHECK(!symlinkTargetEndsWith(
            "/usr/lib/systemd/system/multi-user.target",
            "graphical.target"));

        const QString conf =
            "[Autologin]\nRelogin=false\n\n[General]\n"
            "DisplayServer=wayland\n"
            "GreeterEnvironment=QT_WAYLAND_SHELL_INTEGRATION=layer-shell,QT_QUICK_BACKEND=software\n\n"
            "[Wayland]\n"
            "CompositorCommand=/usr/bin/env -u KWIN_COMPOSE "
            "/usr/bin/kwin_wayland "
            "--drm --no-lockscreen --no-global-shortcuts --locale1\n";
        CHECK(sddmGlassConfOk(conf));
        // Gen737: QPainter compositing segfaults KWin
        // 6.8.4 on DRM -- the scrub must be present and no
        // compose assignment may replace it.
        CHECK(!sddmGlassConfOk(QString(conf).remove(
            "-u KWIN_COMPOSE ")));
        CHECK(!sddmGlassConfOk(QString(conf).replace(
            "-u KWIN_COMPOSE",
            "KWIN_COMPOSE" "=Q")));
        CHECK(!sddmGlassConfOk(QString(conf).remove("--locale1")));
        CHECK(!sddmGlassConfOk(QString(conf).remove("--drm")));
        CHECK(!sddmGlassConfOk(QString(conf).remove(
            "QT_WAYLAND_SHELL_INTEGRATION=layer-shell")));
        CHECK(!sddmGlassConfOk(
            QString(conf).replace("/usr/bin/kwin_wayland",
                                  "kwin_wayland")));
        CHECK(!sddmGlassConfOk(
            QString(conf).replace("wayland\n", "x11\n")));
        CHECK(!sddmGlassConfOk(""));

        CHECK(keyboardLayoutFor("English (US)").xkbLayout == "us");
        CHECK(keyboardLayoutFor("English (UK)").xkbLayout == "gb");
        CHECK(keyboardLayoutFor("English (UK)").vconsole == "uk");
        CHECK(keyboardLayoutFor("English (India)").xkbLayout
              == "us");
        CHECK(keyboardLayoutFor("Hindi").xkbLayout == "us");
        CHECK(keyboardLayoutFor("Marathi").vconsole == "us");
        CHECK(keyboardLayoutFor("Spanish").xkbLayout == "es");
        CHECK(keyboardLayoutFor("French").xkbLayout == "fr");
        CHECK(keyboardLayoutFor("German").xkbLayout == "de");
        CHECK(keyboardLayoutFor("Japanese").vconsole == "jp106");
        CHECK(keyboardLayoutFor("Japanese").xkbLayout == "jp");
        CHECK(keyboardLayoutFor("").xkbLayout == "us");

        CHECK(passwordLayoutSensitive("Pass@word1"));
        CHECK(passwordLayoutSensitive("say\"hi\"123"));
        CHECK(passwordLayoutSensitive("pound£sign1"));
        CHECK(passwordLayoutSensitive("under_score1"));
        CHECK(passwordLayoutSensitive("dash-pass-1"));
        CHECK(!passwordLayoutSensitive("PlainPass123"));
        CHECK(!passwordLayoutSensitive(""));
    }

    if (failures) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("safety-test: all checks passed\n");
    return 0;
}
