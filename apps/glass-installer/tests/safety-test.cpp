// Installer safety.h harness: password policy / chpasswd newline
// injection, GECOS cleaning, strict partition belonging,
// LUKS/LVM backing-disk resolution, mounted-disk refusal,
// sgdisk size formatting, and target pacman.conf composition.
#include "safety.h"
#include <QCoreApplication>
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
        // Unknown device: fail closed.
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
        // Mapper with no slaves recorded: fail closed.
        const QMap<QString, QStringList> broken{{"dm-0", {}}};
        CHECK(!backingDisks("dm-0", broken, {}).resolved);
        // md RAID with no slaves: fail closed.
        const QMap<QString, QStringList> md{{"md0", {}}};
        CHECK(!backingDisks("md0", md, {}).resolved);
        // Cycle in the graph: fail closed, no hang.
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
        // Partition whose parent disk is missing: fail closed.
        CHECK(!backingDisks("sda2", slaves, {{"sda2", "sdzz"}})
                   .resolved);
    }

    // Mounted-disk refusal: everything blocks except the
    // installer's own /mnt target tree (unmounted pre-step).
    CHECK(mountBlocksInstall("/"));
    CHECK(mountBlocksInstall("/boot/efi"));
    CHECK(mountBlocksInstall("/run/media/glass/USB"));
    CHECK(mountBlocksInstall("[SWAP]"));
    CHECK(!mountBlocksInstall("/mnt"));
    CHECK(!mountBlocksInstall("/mnt/home"));
    CHECK(!mountBlocksInstall(""));
    CHECK(mountBlocksInstall("/mnt2")); // not the target tree
    CHECK(isMntMount("/mnt") && isMntMount("/mnt/boot"));
    CHECK(!isMntMount("/mnt2") && !isMntMount("/"));
    // Stale VISION automounts from a failed attempt never block
    // the target disk on retry; other automounts still do.
    CHECK(!mountBlocksInstall("/run/media/glass/VISION_ROOT"));
    CHECK(!mountBlocksInstall("/run/media/glass/VISION_EFI"));
    CHECK(mountBlocksInstall("/run/media/glass/VISION_BACKUP"));
    CHECK(isStaleVisionMount("/run/media/glass/VISION_ROOT"));
    CHECK(!isStaleVisionMount("/run/media/glass/USB"));

    // Pratik VMware Dec 20 18:30 exact layout, live ISO retry
    // after a failed install: /dev/sda 40 GB with sda1
    // VISION_EFI (ESP automounted at /efi by systemd-gpt-auto)
    // and sda2 VISION_ROOT (desktop automount), ISO on sr0 at
    // /run/archiso/bootmnt, squashfs loop0, zram0 swap. Only
    // the ISO medium is protected; sda is selectable; zram0
    // is not a disk and never listed.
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
        const auto prot = protectedFromFacts(
            mounts, {"zram0"}, slaves, parent, true);
        CHECK(!prot.unresolved);
        CHECK(prot.disks == QSet<QString>{"sr0"});
        // sda selectable despite /efi + automount + stale tree
        CHECK(diskRefusalReason(
                  "/dev/sda", false, qint64(40) << 30,
                  {"/efi", "/run/media/glass/VISION_ROOT"},
                  prot, true)
              .isEmpty());
        CHECK(diskRefusalReason("/dev/sda", false,
                                qint64(40) << 30, {"/mnt", "/mnt/boot"},
                                prot, true)
              .isEmpty());
        // zram0: not listable at all, whatever lsblk TYPE says
        CHECK(!isListableDisk("disk", "zram0"));
        CHECK(!isListableDisk("disk", "ram0"));
        CHECK(!isListableDisk("disk", "loop0"));
        CHECK(!isListableDisk("rom", "sr0"));
        CHECK(isListableDisk("disk", "sda"));
        CHECK(isListableDisk("disk", "nvme0n1"));
        // Live mounts never block except the medium itself
        CHECK(!mountBlocksInstall("/efi", true));
        CHECK(!mountBlocksInstall("/boot", true));
        CHECK(!mountBlocksInstall("[SWAP]", true));
        CHECK(!mountBlocksInstall("/run/media/glass/USB", true));
        CHECK(mountBlocksInstall("/run/archiso/bootmnt", true));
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
            {"zram0", "sda2"}, usbSlaves, usbParent, true);
        CHECK(usbProt.disks == QSet<QString>{"sdb"});
        CHECK(diskRefusalReason("/dev/sdb", false,
                                qint64(32) << 30,
                                {"/run/archiso/bootmnt"}, usbProt,
                                true)
              == "live");
        CHECK(diskRefusalReason("/dev/sda", false,
                                qint64(40) << 30, {"/efi", "[SWAP]"},
                                usbProt, true)
              .isEmpty());
        // Unresolvable ISO medium still fails closed (live)
        const auto badProt = protectedFromFacts(
            {{"", "/run/archiso/bootmnt", false}}, {}, slaves,
            parent, true);
        CHECK(badProt.unresolved);
        // Installed system: same sda layout IS the system disk
        const auto instProt = protectedFromFacts(
            {{"sda2", "/", true}, {"sda1", "/boot", true}},
            {"zram0"}, slaves, parent, false);
        CHECK(instProt.disks == QSet<QString>{"sda"});
        CHECK(diskRefusalReason("/dev/sda", false,
                                qint64(40) << 30, {"/", "/boot"},
                                instProt, false)
              == "live");
        CHECK(mountBlocksInstall("/efi", false));
        CHECK(mountBlocksInstall("[SWAP]", false));
        // Installed data disk mounted elsewhere: in use
        CHECK(diskRefusalReason("/dev/sdc", false,
                                qint64(40) << 30,
                                {"/run/media/glass/USB"}, instProt,
                                false)
              == "inuse");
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

    // Disk identity (batch22 P1-1): twin same-model same-size
    // disks must read differently at the erase click, and a
    // missing serial/transport is stated, never dropped.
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
        CHECK(vm.contains("Transport unknown"));
        CHECK(vm.contains("Serial unavailable"));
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

    // Identity re-verification (batch22 P1-1, relaxed Dec 20
    // for VMware): the disk erased must be the disk selected.
    // Path + exact size always; model and serial/WWN/by-id
    // verified when reported at selection, never required —
    // a virtual disk with no serial/WWN must install.
    {
        const DiskIdentity sel{"/dev/nvme0n1", "S7KGNJ0W123456A",
                               "0x00014ee2b1234567",
                               "/dev/disk/by-id/wwn-0x00014ee2b1234567",
                               qint64(512) << 30, "Samsung SSD 990 PRO"};
        CHECK(identityRefusal(sel, sel).isEmpty());
        // Twin disk swapped onto the same path: refused.
        DiskIdentity twin = sel;
        twin.serial = "S7KGNJ0W654321B";
        CHECK(identityRefusal(sel, twin) == "mismatch-serial");
        twin = sel;
        twin.wwn = "0x00014ee2b7654321";
        CHECK(identityRefusal(sel, twin) == "mismatch-wwn");
        twin = sel;
        twin.byId = "/dev/disk/by-id/wwn-0x00014ee2b7654321";
        CHECK(identityRefusal(sel, twin) == "mismatch-by-id");
        twin = sel;
        twin.path = "/dev/nvme1n1";
        CHECK(identityRefusal(sel, twin) == "mismatch-path");
        // Size/model are always-present identity: a different
        // size or model on the same path is a different disk.
        twin = sel;
        twin.sizeBytes = qint64(256) << 30;
        CHECK(identityRefusal(sel, twin) == "mismatch-size");
        twin = sel;
        twin.model = "WD Black SN850X";
        CHECK(identityRefusal(sel, twin) == "mismatch-model");
        // No size frozen/read is the only unverifiable case
        // (never a missing serial/WWN).
        DiskIdentity noSize = sel;
        noSize.sizeBytes = 0;
        CHECK(identityRefusal(noSize, sel) == "unverifiable");
        CHECK(identityRefusal(sel, noSize) == "unverifiable");
        // Model not reported at selection: not a distinguisher.
        DiskIdentity noModel = sel;
        noModel.model = "Unknown disk";
        CHECK(identityRefusal(noModel, sel).isEmpty());
        // One frozen field vanishing from the probe is a
        // mismatch, not a pass on the remaining fields.
        twin = sel;
        twin.serial = "";
        CHECK(identityRefusal(sel, twin) == "mismatch-serial");
        // Serial absent at selection, WWN + by-id match: pass,
        // and a serial appearing on re-probe is not a mismatch.
        const DiskIdentity noSerial{"/dev/sda", "",
                                    "0x50014ee123456789",
                                    "/dev/disk/by-id/wwn-0x50014ee123456789",
                                    qint64(40) << 30, "VMware Virtual S"};
        CHECK(identityRefusal(noSerial, noSerial).isEmpty());
        DiskIdentity appeared = noSerial;
        appeared.serial = "WD-WCC1234567";
        CHECK(identityRefusal(noSerial, appeared).isEmpty());
        // by-id alone is a strong identity.
        const DiskIdentity byIdOnly{
            "/dev/vda", "", "",
            "/dev/disk/by-id/virtio-12345678-1234-12",
            qint64(64) << 30, ""};
        CHECK(identityRefusal(byIdOnly, byIdOnly).isEmpty());
        // Normalisation: WWN case/0x/leading zeros and stray
        // whitespace/trailing slash do not false-refuse.
        DiskIdentity norm = sel;
        norm.serial = "  S7KGNJ0W123456A  ";
        norm.wwn = "14EE2B1234567";
        norm.byId = "/dev/disk/by-id/wwn-0x00014ee2b1234567/";
        CHECK(identityRefusal(sel, norm).isEmpty());
        CHECK(normalizedWwn("0X000ABC") == "abc");
        CHECK(normalizedWwn("").isEmpty());
    }

    // Pratik VMware Dec 20, the exact blocked install: /dev/sda
    // 40 GB, partitions VISION_EFI/VISION_ROOT from the failed
    // attempt, NO serial, NO WWN, NO by-id (virtual disk), ISO
    // on sr0, zram0 swap. It must be selectable (row click sets
    // diskPath, which is what lights Continue at step 2), the
    // erase-path identity gate must pass, and the live medium
    // must stay protected. Path/size swaps still refuse.
    {
        const QMap<QString, QStringList> slaves{
            {"sda", {}}, {"sda1", {}}, {"sda2", {}},
            {"sr0", {}}, {"loop0", {}}, {"zram0", {}}};
        const QMap<QString, QString> parent{{"sda1", "sda"},
                                            {"sda2", "sda"}};
        const auto prot = protectedFromFacts(
            {{"sr0", "/run/archiso/bootmnt", true},
             {"loop0", "/run/archiso/airootfs", true},
             {"", "/", true},
             {"sda1", "/efi", true},
             {"sda2", "/run/media/glass/VISION_ROOT", true}},
            {"zram0"}, slaves, parent, true);
        CHECK(!prot.unresolved);
        CHECK(prot.disks == QSet<QString>{"sr0"});
        // Selectable => Continue can light; zram never listed;
        // live medium still refused.
        CHECK(diskRefusalReason(
                  "/dev/sda", false, qint64(40) << 30,
                  {"/efi", "/run/media/glass/VISION_ROOT"},
                  prot, true)
              .isEmpty());
        CHECK(!isListableDisk("disk", "zram0"));
        CHECK(diskRefusalReason("/dev/sr0", true,
                                qint64(4) << 30,
                                {"/run/archiso/bootmnt"}, prot,
                                true)
              == "live");
        // Contents named at Summary/erase confirmation.
        const QString contents = existingContentsText(
            {QStringLiteral("VISION_EFI (FAT32, 1 GB, /dev/sda1)"),
             QStringLiteral("VISION_ROOT (Vision, 39 GB, /dev/sda2)")});
        CHECK(contents.contains("VISION_EFI"));
        CHECK(contents.contains("VISION_ROOT"));
        // No serial/WWN/by-id on either side: erase gate passes
        // on path + exact size + model.
        const DiskIdentity vmware{"/dev/sda", "", "", "",
                                  qint64(40) << 30,
                                  "VMware Virtual S"};
        CHECK(identityRefusal(vmware, vmware).isEmpty());
        // A serial appearing on re-probe is not a mismatch.
        DiskIdentity appeared = vmware;
        appeared.serial = "VMware-564d1234";
        CHECK(identityRefusal(vmware, appeared).isEmpty());
        // ...but once frozen, a changed/vanished serial refuses.
        CHECK(identityRefusal(appeared, vmware)
              == "mismatch-serial");
        // Path and size mismatches still refuse, serial or not.
        DiskIdentity swapped = vmware;
        swapped.path = "/dev/sdb";
        CHECK(identityRefusal(vmware, swapped)
              == "mismatch-path");
        swapped = vmware;
        swapped.sizeBytes = qint64(60) << 30;
        CHECK(identityRefusal(vmware, swapped)
              == "mismatch-size");
        swapped = vmware;
        swapped.model = "VMware Virtual NVMe";
        CHECK(identityRefusal(vmware, swapped)
              == "mismatch-model");
        // Installed session: the same sda as mounted root disk
        // is protected, serial or not.
        const auto instProt = protectedFromFacts(
            {{"sda2", "/", true}, {"sda1", "/boot", true}},
            {"zram0"}, slaves, parent, false);
        CHECK(diskRefusalReason("/dev/sda", false,
                                qint64(40) << 30, {"/", "/boot"},
                                instProt, false)
              == "live");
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

    // Dry-run/preview gate: one env switch, parsed by value.
    // "=0" must never enable preview (batch-9 LOW).
    // Env on: simulation allowed, destructive refused outright.
    // gate it), simulation refused — never exposed in production.

    if (failures) {
        std::printf("%d failure(s)\n", failures);
        return 1;
    }
    std::printf("safety-test: all checks passed\n");
    return 0;
}
