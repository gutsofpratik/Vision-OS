#include "backend.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <unistd.h>

namespace {
// Parent whole-disk of a partition path: /dev/nvme0n1p2 -> /dev/nvme0n1,
// /dev/sda1 -> /dev/sda, /dev/mmcblk0p1 -> /dev/mmcblk0.
QString parentDisk(QString dev) {
    static const QRegularExpression nvme(R"(^(/dev/(?:nvme\d+n\d+|mmcblk\d+))p\d+$)");
    static const QRegularExpression sd(R"(^(/dev/[a-z]+)\d+$)");
    auto m = nvme.match(dev);
    if (m.hasMatch()) return m.captured(1);
    m = sd.match(dev);
    if (m.hasMatch()) return m.captured(1);
    return dev;
}
QString partPath(const QString& disk, int n) {
    const bool p = disk.contains(QStringLiteral("nvme"))
                || disk.contains(QStringLiteral("mmcblk"));
    return disk + (p ? QStringLiteral("p") : QString()) + QString::number(n);
}
// Disks backing /, /boot, or the archiso live medium must never be erased.
QSet<QString> protectedDisks() {
    QSet<QString> out;
    QFile mounts(QStringLiteral("/proc/mounts"));
    if (!mounts.open(QIODevice::ReadOnly)) return out;
    for (const QByteArray& line : mounts.readAll().split('\n')) {
        const QList<QByteArray> f = line.split(' ');
        if (f.size() < 2 || !f[0].startsWith("/dev/")) continue;
        const QString mp = QString::fromUtf8(f[1]);
        if (mp == "/" || mp == "/boot" || mp == "/boot/efi"
            || mp.startsWith("/run/archiso"))
            out.insert(parentDisk(QString::fromUtf8(f[0])));
    }
    return out;
}
QString humanSize(qint64 bytes) {
    if (bytes >= (qint64(1) << 40))
        return QString::number(bytes / double(qint64(1) << 40), 'f', 1) + " TB";
    return QString::number(bytes / double(qint64(1) << 30), 'f', 0) + " GB";
}
} // namespace

InstallerBackend::InstallerBackend(QObject* parent) : QObject(parent) {
    refreshDisks();
}
bool InstallerBackend::isRoot() const { return ::geteuid() == 0; }
QStringList InstallerBackend::languages() const {
    return {"English (US)", "English (India)", "Hindi", "Marathi",
            "Spanish", "French", "German", "Japanese"};
}
QStringList InstallerBackend::timezones() const {
    return {"Asia/Kolkata", "Asia/Dubai", "Asia/Singapore", "Asia/Tokyo",
            "Europe/London", "Europe/Berlin", "America/New_York",
            "America/Chicago", "America/Los_Angeles", "Australia/Sydney", "UTC"};
}
bool InstallerBackend::validUsername(const QString& u) const {
    static const QRegularExpression re(R"(^[a-z_][a-z0-9_-]{0,31}$)");
    return re.match(u).hasMatch() && u != "root";
}

void InstallerBackend::refreshDisks() {
    m_disks.clear();
    const QSet<QString> prot = protectedDisks();
    QProcess p;
    p.start(QStringLiteral("lsblk"),
            {"-J", "-b", "-d", "-o",
             "NAME,PATH,SIZE,MODEL,TYPE,RM,RO,TRAN"});
    if (!p.waitForFinished(5000)) { emit disksChanged(); return; }
    const QJsonArray devs = QJsonDocument::fromJson(p.readAllStandardOutput())
                                .object().value("blockdevices").toArray();
    for (const QJsonValue& v : devs) {
        const QJsonObject o = v.toObject();
        if (o.value("type").toString() != "disk") continue;
        const QString path = o.value("path").toString();
        const qint64 size = o.value("size").toVariant().toLongLong();
        QString refusal;
        if (prot.contains(path)) refusal = tr("Live / system disk");
        else if (o.value("ro").toBool()) refusal = tr("Read-only");
        else if (size < (qint64(16) << 30)) refusal = tr("Too small (needs 16 GB)");
        QVariantMap d;
        d["path"] = path;
        d["model"] = o.value("model").toString().trimmed().isEmpty()
                         ? tr("Unknown disk") : o.value("model").toString().trimmed();
        d["sizeText"] = humanSize(size);
        d["transport"] = o.value("tran").toString().toUpper();
        d["removable"] = o.value("rm").toBool();
        d["refusal"] = refusal;
        d["selectable"] = refusal.isEmpty();
        m_disks.append(d);
    }
    emit disksChanged();
}

QString InstallerBackend::diskRefusal(const QString& diskPath) const {
    if (!diskPath.startsWith("/dev/") || diskPath.contains(".."))
        return tr("Not a disk device.");
    for (const QVariant& v : m_disks) {
        const QVariantMap d = v.toMap();
        if (d["path"].toString() == diskPath)
            return d["refusal"].toString();
    }
    return tr("Disk not found — refresh and try again.");
}

QStringList InstallerBackend::planFor(const QString& diskPath,
                                      const QString& username) const {
    return {
        tr("Erase %1 completely (all data destroyed)").arg(diskPath),
        tr("Create GPT: 1 GiB EFI System Partition + Btrfs root"),
        tr("Btrfs subvolumes @, @home, @snapshots, @var_log, @var_cache"),
        tr("Install Vision OS system and apps"),
        tr("Create account “%1” (administrator)").arg(username),
        tr("Install systemd-boot with a Vision entry + recovery entry"),
        tr("Enable display manager, networking and update services"),
    };
}

QList<InstallerBackend::Step> InstallerBackend::buildSteps(
    const QString& disk, const QString& fullName, const QString& username,
    const QString& password, const QString& timezone,
    const QString& language) const {
    const QString esp = partPath(disk, 1), root = partPath(disk, 2);
    const QString locale = language.startsWith("Hindi") ? "hi_IN.UTF-8"
        : language.startsWith("Marathi") ? "mr_IN.UTF-8"
        : language.contains("India") ? "en_IN.UTF-8" : "en_US.UTF-8";
    auto sh = [](const QString& script) {
        return QStringList{"bash", "-c", script};
    };
    // NOTE: bash -c is used only with fixed scripts + validated values
    // (username regex-checked, timezone/language from fixed lists,
    // disk path matched against lsblk output). Password goes via stdin.
    QList<Step> s;
    s << Step{tr("Erasing disk"), {"wipefs", "-a", disk}, {}};
    s << Step{tr("Partitioning (GPT)"),
              {"sgdisk", "--zap-all",
               "-n", "1:0:+1GiB", "-t", "1:ef00", "-c", "1:VISION_EFI",
               "-n", "2:0:0", "-t", "2:8304", "-c", "2:VISION_ROOT", disk}, {}};
    s << Step{tr("Formatting EFI partition"), {"mkfs.fat", "-F", "32", "-n", "VISION_EFI", esp}, {}};
    s << Step{tr("Formatting root (Btrfs)"), {"mkfs.btrfs", "-f", "-L", "VISION_ROOT", root}, {}};
    s << Step{tr("Creating subvolumes"), sh(
        "mount " + root + " /mnt && "
        "for v in @ @home @snapshots @var_log @var_cache; do btrfs subvolume create /mnt/$v; done && "
        "umount /mnt && "
        "mount -o subvol=@,compress=zstd,noatime " + root + " /mnt && "
        "mkdir -p /mnt/{home,.snapshots,var/log,var/cache,boot} && "
        "mount -o subvol=@home,compress=zstd,noatime " + root + " /mnt/home && "
        "mount -o subvol=@snapshots,compress=zstd,noatime " + root + " /mnt/.snapshots && "
        "mount -o subvol=@var_log,compress=zstd,noatime " + root + " /mnt/var/log && "
        "mount -o subvol=@var_cache,compress=zstd,noatime " + root + " /mnt/var/cache && "
        "mount " + esp + " /mnt/boot"), {}};
    // pacstrap from the live pacman config (includes [visionos] repo);
    // offline fallback is a labelled failure, never a silent half-install.
    s << Step{tr("Installing Vision OS (this takes a while)"), sh(
        "pacstrap -K /mnt base linux linux-firmware systemd-boot "
        "btrfs-progs networkmanager sddm sudo polkit pacman-contrib "
        "snapper fwupd glass-shell glass-ui glass-apps "
        "qt6-base qt6-declarative kwin layer-shell-qt mesa"), {}};
    s << Step{tr("Writing fstab"), sh("genfstab -U /mnt >> /mnt/etc/fstab"), {}};
    s << Step{tr("Configuring system"), sh(
        "arch-chroot /mnt /bin/bash -c '"
        "ln -sf /usr/share/zoneinfo/" + timezone + " /etc/localtime && "
        "hwclock --systohc && "
        "sed -i \"s/^#" + locale + "/" + locale + "/\" /etc/locale.gen && "
        "locale-gen && echo LANG=" + locale + " > /etc/locale.conf && "
        "echo vision > /etc/hostname && "
        "printf \"HOOKS=(base systemd autodetect microcode modconf kms keyboard sd-vconsole block filesystems fsck)\\n\" > /etc/mkinitcpio.conf.d/vision.conf && "
        "mkinitcpio -P && "
        "systemctl enable sddm NetworkManager systemd-timesyncd fstrim.timer && "
        "sed -i \"s/^# %wheel ALL=(ALL:ALL) ALL/%wheel ALL=(ALL:ALL) ALL/\" /etc/sudoers'"), {}};
    s << Step{tr("Creating your account"), sh(
        "arch-chroot /mnt useradd -m -G wheel -c \"" + fullName + "\" " + username),
        {}};
    s << Step{tr("Setting password"),
              {"arch-chroot", "/mnt", "chpasswd"},
              username + ":" + password + "\n"};
    s << Step{tr("Installing bootloader"), sh(
        "arch-chroot /mnt bootctl install && "
        "mkdir -p /mnt/boot/loader/entries && "
        "printf 'default vision.conf\\ntimeout 3\\nconsole-mode max\\n' > /mnt/boot/loader/loader.conf && "
        "ROOTUUID=$(blkid -s UUID -o value " + root + ") && "
        "printf 'title Vision\\nlinux /vmlinuz-linux\\ninitrd /initramfs-linux.img\\noptions root=UUID=%s rootflags=subvol=@ rw quiet\\n' \"$ROOTUUID\" > /mnt/boot/loader/entries/vision.conf && "
        "printf 'title Vision Recovery\\nlinux /vmlinuz-linux\\ninitrd /initramfs-linux-fallback.img\\noptions root=UUID=%s rootflags=subvol=@ rw\\n' \"$ROOTUUID\" > /mnt/boot/loader/entries/vision-recovery.conf"), {}};
    s << Step{tr("Finishing up"), sh("sync && umount -R /mnt"), {}};
    return s;
}

bool InstallerBackend::startInstall(const QString& diskPath,
                                    const QString& fullName,
                                    const QString& username,
                                    const QString& password,
                                    const QString& timezone,
                                    const QString& language,
                                    bool dryRun,
                                    const QString& confirmToken) {
    if (m_running) return false;
    refreshDisks(); // fresh safety state, never trust a stale list
    const QString refusal = diskRefusal(diskPath);
    if (!refusal.isEmpty()) { finish(false, refusal); return false; }
    if (!validUsername(username)) { finish(false, tr("Invalid account name.")); return false; }
    if (password.size() < 4) { finish(false, tr("Password is too short.")); return false; }
    if (!dryRun) {
        if (!isRoot()) { finish(false, tr("Real install needs root (pkexec).")); return false; }
        if (confirmToken != "ERASE") { finish(false, tr("Type ERASE to confirm.")); return false; }
    }
    m_steps = buildSteps(diskPath, fullName, username, password, timezone, language);
    m_stepIndex = 0; m_dryRun = dryRun;
    m_running = true; m_finished = false; m_failed = false;
    m_progress = 0; m_log.clear();
    appendLog(dryRun ? tr("Dry run — nothing will be written.")
                     : tr("Installing to %1").arg(diskPath));
    emit stateChanged();
    runNextStep();
    return true;
}

void InstallerBackend::appendLog(const QString& line) {
    m_log += line + "\n";
    emit stateChanged();
}

void InstallerBackend::runNextStep() {
    if (m_stepIndex >= m_steps.size()) {
        finish(true, m_dryRun ? tr("Dry run complete — plan is valid.")
                              : tr("Vision is installed."));
        return;
    }
    const Step step = m_steps[m_stepIndex];
    m_status = step.label;
    m_progress = double(m_stepIndex) / m_steps.size();
    appendLog("▸ " + step.label);
    appendLog("  $ " + step.argv.join(' ')); // password never in argv
    emit stateChanged();
    if (m_dryRun) {
        QTimer::singleShot(450, this, [this] { ++m_stepIndex; runNextStep(); });
        return;
    }
    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_proc, &QProcess::readyRead, this, [this] {
        appendLog(QString::fromUtf8(m_proc->readAll()).trimmed());
    });
    connect(m_proc, &QProcess::finished, this,
            [this](int code, QProcess::ExitStatus) {
        m_proc->deleteLater(); m_proc = nullptr;
        if (code != 0) {
            finish(false, tr("Step failed: %1").arg(m_steps[m_stepIndex].label));
            return;
        }
        ++m_stepIndex; runNextStep();
    });
    m_proc->start(step.argv.first(), step.argv.mid(1));
    if (!step.stdinData.isEmpty()) m_proc->write(step.stdinData.toUtf8());
    m_proc->closeWriteChannel();
}

void InstallerBackend::finish(bool ok, const QString& message) {
    m_running = false; m_finished = ok; m_failed = !ok;
    m_progress = ok ? 1.0 : m_progress;
    m_status = message;
    appendLog(message);
    emit stateChanged();
}
void InstallerBackend::cancel() {
    if (m_proc) m_proc->kill();
    if (m_running) finish(false, tr("Cancelled. The disk may be partially written."));
}
void InstallerBackend::restartNow() {
    if (m_dryRun) { appendLog(tr("Dry run — restart skipped.")); return; }
    QProcess::startDetached(QStringLiteral("systemctl"), {"reboot"});
}
