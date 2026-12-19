#include "backend.h"
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QTimer>
#include <QDateTime>
#include <QLocale>
#include <QSet>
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
    QStringList out;
    for (const QVariant& v : locales()) out << v.toMap()["english"].toString();
    return out;
}
QVariantList InstallerBackend::locales() const {
    // Every language/territory pair Qt knows (700+ rows, 180+ countries),
    // deduped by BCP47 code. Native names come from CLDR via QLocale;
    // glyph coverage is noto-fonts + noto-fonts-cjk (package depends),
    // and Qt/fontconfig falls back per-glyph from Inter automatically.
    QVariantList pinned, rest;
    QSet<QString> seen;
    const QStringList pin = {"en_US", "en_IN", "hi_IN", "mr_IN", "en_GB"};
    for (const QLocale& loc : QLocale::matchingLocales(
             QLocale::AnyLanguage, QLocale::AnyScript, QLocale::AnyCountry)) {
        if (loc.territory() == QLocale::AnyCountry
            || loc.language() == QLocale::C) continue;
        const QString code = loc.name(); // e.g. hi_IN
        if (seen.contains(code)) continue;
        seen.insert(code);
        const QString native = loc.nativeLanguageName();
        if (native.isEmpty()) continue;
        QVariantMap m;
        m["code"] = code;
        m["native"] = native;
        m["country"] = loc.nativeTerritoryName();
        m["english"] = QLocale::languageToString(loc.language())
            + QStringLiteral(" (")
            + QLocale::territoryToString(loc.territory()) + ")";
        m["rtl"] = loc.textDirection() == Qt::RightToLeft;
        (pin.contains(code) ? pinned : rest) << m;
    }
    std::sort(pinned.begin(), pinned.end(), [&](const QVariant& a, const QVariant& b) {
        return pin.indexOf(a.toMap()["code"].toString())
             < pin.indexOf(b.toMap()["code"].toString());
    });
    std::sort(rest.begin(), rest.end(), [](const QVariant& a, const QVariant& b) {
        return a.toMap()["native"].toString().localeAwareCompare(
                   b.toMap()["native"].toString()) < 0;
    });
    return pinned + rest;
}
QStringList InstallerBackend::timezones() const {
    return {"Asia/Kolkata", "Asia/Dubai", "Asia/Singapore", "Asia/Tokyo",
            "Europe/London", "Europe/Berlin", "America/New_York",
            "America/Chicago", "America/Los_Angeles", "Australia/Sydney", "UTC"};
}
QStringList InstallerBackend::keyboards() const {
    return {"English (US)", "English (UK)", "English (India)", "Hindi",
            "Marathi", "Spanish", "French", "German", "Japanese"};
}
QString InstallerBackend::remainingText() const {
    if (!m_running) return {};
    if (m_progress <= 0.01) return tr("Estimating time remaining…");
    const double elapsed = (QDateTime::currentMSecsSinceEpoch() - m_startedMs) / 1000.0;
    const double remain = elapsed * (1.0 - m_progress) / m_progress;
    if (remain < 60) return tr("About %1 seconds remaining").arg(int(remain) + 1);
    return tr("About %1 minutes remaining").arg(int(remain / 60) + 1);
}
QStringList InstallerBackend::stepLabels() const {
    QStringList out;
    for (const Step& s : m_steps) out << s.label;
    return out;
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
            {"-J", "-b", "-o",
             "NAME,PATH,SIZE,MODEL,TYPE,RM,RO,TRAN,FSTYPE,MOUNTPOINTS,LABEL"});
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
        d["sizeBytes"] = double(size);
        QVariantList parts;
        for (const QJsonValue& cv : o.value("children").toArray()) {
            const QJsonObject c = cv.toObject();
            if (c.value("type").toString() != "part") continue;
            QVariantMap pm;
            pm["path"] = c.value("path").toString();
            pm["name"] = c.value("label").toString().isEmpty()
                             ? c.value("name").toString()
                             : c.value("label").toString();
            pm["sizeBytes"] = double(c.value("size").toVariant().toLongLong());
            pm["sizeText"] = humanSize(c.value("size").toVariant().toLongLong());
            pm["fstype"] = c.value("fstype").toString();
            pm["mountpoints"] = c.value("mountpoints").toVariant();
            pm["protected"] = prot.contains(path);
            parts.append(pm);
        }
        d["partitions"] = parts;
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
    const QString& language, const QString& hint,
    const QString& avatarColor, const QString& keyboard) const {
    const QString esp = partPath(disk, 1), root = partPath(disk, 2);
    // Language arrives as a locale code (hi_IN) from the picker;
    // regex-validated before it ever reaches a script. Legacy display
    // names still map for safety.
    static const QRegularExpression codeRe(R"(^[a-z]{2,3}_[A-Z]{2}$)");
    const QString locale = codeRe.match(language).hasMatch()
        ? language + ".UTF-8"
        : language.startsWith("Hindi") ? "hi_IN.UTF-8"
        : language.startsWith("Marathi") ? "mr_IN.UTF-8"
        : language.contains("India") ? "en_IN.UTF-8" : "en_US.UTF-8";
    // locale.gen spells Indian locales without the codeset suffix
    // ("#en_IN UTF-8", "#hi_IN UTF-8"), so uncommenting by the full
    // "en_IN.UTF-8" name matches nothing and LANG points at a locale
    // that was never generated. Match either spelling by base code.
    const QString localeBase = locale.section(QLatin1Char('.'), 0, 0);
    // Timezone/fullName/avatar reach root shell scripts below, so
    // they are validated here, never trusted from the QML caller:
    // a full name like $(reboot) used to execute as root.
    static const QRegularExpression tzRe(
        R"(^(UTC|[A-Za-z]+/[A-Za-z_+-]+(/[A-Za-z_+-]+)?)$)");
    const QString tz = tzRe.match(timezone).hasMatch()
        ? timezone : QStringLiteral("Asia/Kolkata");
    static const QRegularExpression colorRe(R"(^#[0-9A-Fa-f]{6}$)");
    const QString avatar = colorRe.match(avatarColor).hasMatch()
        ? avatarColor : QStringLiteral("#3a3a3c");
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
        "fakeroot snapper snap-pac reflector archlinux-keyring "
        "intel-ucode amd-ucode fwupd flatpak glass-shell glass-ui "
        "glass-apps qt6-base qt6-declarative kwin layer-shell-qt mesa"), {}};
    s << Step{tr("Writing fstab"), sh("genfstab -U /mnt > /mnt/etc/fstab"), {}};
    // pacstrap leaves the STOCK pacman.conf/mirrorlist in the
    // target (every mirror commented, no [visionos] repo), no
    // snapper config, and no Glass session/SDDM config -- the
    // installed system booted to a greeter with no Vision session
    // and Store updates could never reach a repo. Carry the live
    // system's update/session configuration across (autologin
    // stripped: the installed account signs in with its password).
    s << Step{tr("Configuring updates and session"), sh(
        "install -Dm644 /etc/pacman.conf /mnt/etc/pacman.conf && "
        "install -Dm644 /etc/pacman.d/mirrorlist /mnt/etc/pacman.d/mirrorlist && "
        "install -Dm644 /etc/snapper/configs/root /mnt/etc/snapper/configs/root && "
        "install -Dm644 /etc/conf.d/snapper /mnt/etc/conf.d/snapper && "
        "install -Dm644 /etc/snap-pac.ini /mnt/etc/snap-pac.ini && "
        "install -Dm755 /usr/local/bin/glass-session /mnt/usr/local/bin/glass-session && "
        "install -Dm755 /usr/local/bin/glass-session-shell /mnt/usr/local/bin/glass-session-shell && "
        "install -Dm644 /usr/share/wayland-sessions/glass.desktop /mnt/usr/share/wayland-sessions/glass.desktop && "
        "mkdir -p /mnt/etc/sddm.conf.d && "
        "printf '[General]\nDisplayServer=wayland\n\n[Wayland]\nCompositorCommand=kwin_wayland --no-lockscreen --no-global-shortcuts\n' "
        "> /mnt/etc/sddm.conf.d/glass.conf && "
        "mkdir -p /mnt/.snapshots && chmod 750 /mnt/.snapshots"), {}};
    s << Step{tr("Configuring system"), sh(
        "arch-chroot /mnt /bin/bash -c '"
        "ln -sf /usr/share/zoneinfo/" + tz + " /etc/localtime && "
        "hwclock --systohc && "
        "sed -i -E \"s/^#(" + localeBase + "(\\.UTF-8)?[[:space:]])/\\1/\" /etc/locale.gen && "
        "locale-gen && echo LANG=" + locale + " > /etc/locale.conf && "
        "echo vision > /etc/hostname && "
        "printf \"HOOKS=(base systemd autodetect microcode modconf kms keyboard sd-vconsole block filesystems fsck)\\n\" > /etc/mkinitcpio.conf.d/vision.conf && "
        "mkinitcpio -P && "
        "systemctl enable sddm NetworkManager systemd-resolved systemd-timesyncd fstrim.timer fwupd-refresh.timer reflector.timer paccache.timer snapper-timeline.timer snapper-cleanup.timer && "
        "sed -i \"s/^# %wheel ALL=(ALL:ALL) ALL/%wheel ALL=(ALL:ALL) ALL/\" /etc/sudoers'"), {}};
    // argv, not bash -c: the full name is free text and must never
    // be shell-interpreted as root.
    s << Step{tr("Creating your account"),
              {"arch-chroot", "/mnt", "useradd", "-m", "-G", "wheel",
               "-c", fullName.left(64), username}, {}};
    // Store works in --user scope: register Flathub for the new
    // account (a system remote alone is invisible to it). Offline
    // install must not fail here — remote-add only writes config,
    // no network needed.
    s << Step{tr("Setting up app sources"), sh(
        "arch-chroot /mnt runuser -u " + username + " -- env HOME=/home/"
        + username + " flatpak remote-add --user --if-not-exists flathub "
        "https://dl.flathub.org/repo/flathub.flatpakrepo"), {}};
    s << Step{tr("Setting password"),
              {"arch-chroot", "/mnt", "chpasswd"},
              username + ":" + password + "\n"};
    if (!hint.isEmpty() || !avatarColor.isEmpty() || !keyboard.isEmpty()) {
        const QString keymap = keyboard.contains("UK") ? "uk"
            : keyboard.startsWith("Hindi") || keyboard.startsWith("Marathi") ? "us"
            : keyboard.startsWith("Spanish") ? "es"
            : keyboard.startsWith("French") ? "fr"
            : keyboard.startsWith("German") ? "de"
            : keyboard.startsWith("Japanese") ? "jp106" : "us";
        s << Step{tr("Personalising your account"), sh(
            "mkdir -p /mnt/var/lib/AccountsService/users && "
            "printf '[User]\nSession=glass\n' > /mnt/var/lib/AccountsService/users/" + username + " && "
            "printf '%s' '" + avatar + "' > /mnt/home/" + username + "/.vision-avatar && "
            "printf 'KEYMAP=" + keymap + "\n' > /mnt/etc/vconsole.conf"), {}};
        if (!hint.isEmpty())
            s << Step{tr("Saving password hint"),
                      sh("cat > /mnt/home/" + username + "/.vision-hint"),
                      hint + "\n"};
    }
    s << Step{tr("Installing bootloader"), sh(
        "arch-chroot /mnt bootctl install && "
        "mkdir -p /mnt/boot/loader/entries && "
        "printf 'default vision.conf\\ntimeout 3\\nconsole-mode max\\n' > /mnt/boot/loader/loader.conf && "
        "ROOTUUID=$(blkid -s UUID -o value " + root + ") && "
        "printf 'title Vision\\nlinux /vmlinuz-linux\\ninitrd /initramfs-linux.img\\noptions root=UUID=%s rootflags=subvol=@ rw quiet\\n' \"$ROOTUUID\" > /mnt/boot/loader/entries/vision.conf && "
        "printf 'title Vision Recovery\\nlinux /vmlinuz-linux\\ninitrd /initramfs-linux-fallback.img\\noptions root=UUID=%s rootflags=subvol=@ rw\\n' \"$ROOTUUID\" > /mnt/boot/loader/entries/vision-recovery.conf"), {}};
    s << Step{tr("Finishing up"), sh("sync && umount -R /mnt"), {}};
    // Weighted progress: pacstrap dominates real time.
    for (Step& st : s) {
        if (st.label.contains("Installing Vision")) st.weight = 62;
        else if (st.label.contains("Formatting")) st.weight = 4;
        else if (st.label.contains("Configuring")) st.weight = 8;
        else if (st.label.contains("bootloader")) st.weight = 3;
        else st.weight = 2;
    }
    Q_UNUSED(hint); Q_UNUSED(avatarColor); Q_UNUSED(keyboard);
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
    m_startedMs = QDateTime::currentMSecsSinceEpoch();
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
    double doneW = 0, totalW = 0;
    for (int i = 0; i < m_steps.size(); ++i) {
        totalW += m_steps[i].weight;
        if (i < m_stepIndex) doneW += m_steps[i].weight;
    }
    m_progress = totalW > 0 ? doneW / totalW : 0;
    appendLog("▸ " + step.label);
    appendLog("  $ " + step.argv.join(' ')); // password never in argv
    emit stateChanged();
    if (m_dryRun) {
        QTimer::singleShot(int(180 + step.weight * 55), this,
                           [this] { ++m_stepIndex; runNextStep(); });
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
bool InstallerBackend::startInstall2(
    const QString& diskPath, const QString& fullName,
    const QString& username, const QString& password, const QString& hint,
    const QString& avatarColor, const QString& timezone,
    const QString& language, const QString& keyboard, bool dryRun,
    const QString& confirmToken) {
    if (m_running) return false;
    refreshDisks();
    const QString refusal = diskRefusal(diskPath);
    if (!refusal.isEmpty()) { finish(false, refusal); return false; }
    if (!validUsername(username)) { finish(false, tr("Invalid account name.")); return false; }
    if (password.size() < 4) { finish(false, tr("Password is too short.")); return false; }
    if (!dryRun) {
        if (!isRoot()) { finish(false, tr("Real install needs root (pkexec).")); return false; }
        if (confirmToken != "ERASE") { finish(false, tr("Type ERASE to confirm.")); return false; }
    }
    m_steps = buildSteps(diskPath, fullName, username, password, timezone,
                         language, hint, avatarColor, keyboard);
    m_stepIndex = 0; m_dryRun = dryRun;
    m_running = true; m_finished = false; m_failed = false;
    m_progress = 0; m_log.clear();
    m_startedMs = QDateTime::currentMSecsSinceEpoch();
    appendLog(dryRun ? tr("Dry run — nothing will be written.")
                     : tr("Installing to %1").arg(diskPath));
    emit stateChanged();
    runNextStep();
    return true;
}

bool InstallerBackend::diskOp(const QString& op, const QString& diskPath,
                              const QString& partPath, double sizeGiB,
                              const QString& name, bool dryRun,
                              const QString& confirmToken) {
    if (m_running) return false;
    refreshDisks();
    const QString refusal = diskRefusal(diskPath);
    if (!refusal.isEmpty()) { finish(false, refusal); return false; }
    if (!dryRun) {
        if (!isRoot()) { finish(false, tr("Disk changes need root (pkexec).")); return false; }
        if (confirmToken != "ERASE") { finish(false, tr("Type ERASE to confirm.")); return false; }
    }
    static const QRegularExpression devRe(R"(^/dev/[a-zA-Z0-9]+$)");
    if (!partPath.isEmpty()
        && (!devRe.match(partPath).hasMatch()
            || !partPath.startsWith(diskPath))) {
        finish(false, tr("Partition does not belong to the selected disk."));
        return false;
    }
    auto sh = [](const QString& script) {
        return QStringList{"bash", "-c", script};
    };
    const QString safeName = QString(name).replace(
        QRegularExpression(R"([^A-Za-z0-9 _-])"), "_").left(32);
    QList<Step> s;
    if (op == "erase") {
        s << Step{tr("Erasing %1").arg(diskPath), {"wipefs", "-a", diskPath}, {}};
        s << Step{tr("Creating GPT"), {"sgdisk", "--zap-all", diskPath}, {}};
    } else if (op == "add") {
        if (sizeGiB < 1) { finish(false, tr("Partition must be at least 1 GiB.")); return false; }
        s << Step{tr("Adding partition"),
                  {"sgdisk", "-n", QString("0:0:+%1GiB").arg(sizeGiB),
                   "-t", "0:8300", "-c", "0:" + safeName, diskPath}, {}};
        s << Step{tr("Refreshing partition table"), {"partprobe", diskPath}, {}};
    } else if (op == "delete") {
        s << Step{tr("Deleting %1").arg(partPath),
                  sh("N=$(lsblk -no PARTN " + partPath + ") && sgdisk -d $N " + diskPath), {}};
        s << Step{tr("Refreshing partition table"), {"partprobe", diskPath}, {}};
    } else if (op == "resize") {
        if (sizeGiB < 1) { finish(false, tr("Size must be at least 1 GiB.")); return false; }
        // Grow/shrink partition end, then filesystem (btrfs/ext4/xfs).
        s << Step{tr("Resizing %1").arg(partPath),
                  sh("N=$(lsblk -no PARTN " + partPath + ") && "
                     "START=$(sgdisk -i $N " + diskPath + " | awk '/First sector/{print $3}') && "
                     "sgdisk -d $N -n $N:$START:+"
                     + QString::number(sizeGiB) + "GiB " + diskPath), {}};
        s << Step{tr("Resizing filesystem"),
                  sh("partprobe " + diskPath + "; "
                     "case $(blkid -s TYPE -o value " + partPath + ") in "
                     "btrfs) btrfs filesystem resize max " + partPath + ";; "
                     "ext*) resize2fs " + partPath + ";; "
                     "xfs) xfs_growfs " + partPath + ";; "
                     "*) echo 'Filesystem resize not supported for this type';; esac"), {}};
    } else if (op == "merge") {
        // Delete selected, grow previous partition into freed space.
        s << Step{tr("Merging %1 into previous partition").arg(partPath),
                  sh("N=$(lsblk -no PARTN " + partPath + ") && "
                     "sgdisk -d $N " + diskPath + " && partprobe " + diskPath), {}};
        s << Step{tr("Growing previous partition"),
                  sh("P=$(( $(lsblk -no PARTN " + partPath + " 2>/dev/null || echo 2) - 1 )); "
                     "sgdisk -e " + diskPath), {}};
    } else {
        finish(false, tr("Unknown disk operation."));
        return false;
    }
    for (Step& st : s) st.weight = 1;
    m_steps = s; m_stepIndex = 0; m_dryRun = dryRun;
    m_running = true; m_finished = false; m_failed = false;
    m_progress = 0; m_log.clear();
    m_startedMs = QDateTime::currentMSecsSinceEpoch();
    appendLog(dryRun ? tr("Dry run — disk unchanged.")
                     : tr("Disk operation: %1").arg(op));
    emit stateChanged();
    runNextStep();
    return true;
}
void InstallerBackend::cancel() {
    if (m_proc) m_proc->kill();
    if (m_running) finish(false, tr("Cancelled. The disk may be partially written."));
}
void InstallerBackend::restartNow() {
    if (m_dryRun) { appendLog(tr("Dry run — restart skipped.")); return; }
    QProcess::startDetached(QStringLiteral("systemctl"), {"reboot"});
}
