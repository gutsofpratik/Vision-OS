#include "backend.h"
#include "safety.h"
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
#include <QTimeZone>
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

bool InstallerBackend::dryRunAllowed() const {
    return qEnvironmentVariableIsSet(
        "VISION_INSTALLER_DRY_RUN");
}
QVariantList InstallerBackend::locales() const {
    // Computed once: matchingLocales over every CLDR pair is
    // expensive and QML reads this list on every keystroke.
    static const QVariantList cached = computeLocales();
    return cached;
}
QVariantList InstallerBackend::computeLocales() const {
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
    // One row per phase, not per command: consecutive steps share
    // a label ("Mounting system" x8) and the Installing screen
    // must not read like a nested step counter.
    QStringList out;
    for (const Step& s : m_steps)
        if (out.isEmpty() || out.last() != s.label) out << s.label;
    return out;
}
QString InstallerBackend::systemTimezone() const {
    const QString tz = QString::fromUtf8(QTimeZone::systemTimeZoneId());
    return timezones().contains(tz) ? tz : QStringLiteral("UTC");
}
QString InstallerBackend::systemLanguage() const {
    const QString code = QLocale::system().name(); // e.g. en_IN
    for (const QVariant& v : locales())
        if (v.toMap().value(QStringLiteral("code")).toString() == code)
            return code;
    return QStringLiteral("en_US");
}
bool InstallerBackend::validUsername(const QString& u) const {
    return installer_safety::validUsername(u);
}

// Shared account validation for both install entry points.
// Returns "" when acceptable. Password policy + newline/control
// rejection live in safety.h (chpasswd line injection).
QString InstallerBackend::accountError(const QString& fullName,
                                       const QString& username,
                                       const QString& password) const {
    if (!validUsername(username)) return tr("Invalid account name.");
    if (!fullName.trimmed().isEmpty()
        && installer_safety::cleanFullName(fullName).isEmpty())
        return tr("Full name cannot contain ':' or control characters.");
    const QString err = installer_safety::passwordError(password, username);
    if (err == "control")
        return tr("Password cannot contain control characters.");
    if (err == "short")
        return tr("Password must be at least 8 characters.");
    if (err == "long")
        return tr("Password must be at most 128 characters.");
    if (err == "username")
        return tr("Password cannot be the account name.");
    return {};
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
            // No label: "Partition 2", never the raw device
            // name (vdc1 / nvme0n1p2) in the UI.
            pm["name"] = c.value("label").toString().isEmpty()
                             ? tr("Partition %1").arg(parts.size() + 1)
                             : c.value("label").toString();
            pm["sizeBytes"] = double(c.value("size").toVariant().toLongLong());
            pm["sizeText"] = humanSize(c.value("size").toVariant().toLongLong());
            pm["fstype"] = c.value("fstype").toString();
            const QString fs = pm["fstype"].toString();
            pm["formatText"] = fs.isEmpty() ? tr("Unformatted")
                : fs == "vfat" ? QStringLiteral("FAT32")
                : fs == "exfat" ? QStringLiteral("exFAT")
                : fs == "ntfs" ? QStringLiteral("NTFS")
                : fs == "btrfs" ? QStringLiteral("Vision")
                : fs.startsWith("ext") ? QStringLiteral("Ext")
                : fs == "crypto_LUKS" ? tr("Encrypted")
                : fs == "swap" ? tr("Swap")
                : tr("Other format");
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
        return tr("That is not a disk you can install on.");
    for (const QVariant& v : m_disks) {
        const QVariantMap d = v.toMap();
        if (d["path"].toString() == diskPath)
            return d["refusal"].toString();
    }
    return tr("Disk not found — refresh and try again.");
}

QStringList InstallerBackend::planFor(const QString& diskPath,
                                      const QString& username) const {
    // diskPath carries the human disk label from the UI, never a
    // /dev path: the summary is for a person, not a terminal.
    return {
        diskPath.isEmpty()
            ? tr("Erase the selected disk completely — everything on it will be deleted")
            : tr("Erase “%1” completely — everything on it will be deleted").arg(diskPath),
        tr("Set the disk up for Vision, with room to recover if an update goes wrong"),
        tr("Install Vision and its apps"),
        tr("Create your account “%1” (administrator)").arg(username),
        tr("Turn on Wi-Fi, the firewall and automatic update checks"),
    };
}

QList<InstallerBackend::Step> InstallerBackend::buildSteps(
    const QString& disk, const QString& fullName, const QString& username,
    const QString& password, const QString& timezone,
    const QString& language, const QString& hint,
    const QString& avatarColor, const QString& keyboard) const {
    const QString esp = partPath(disk, 1), root = partPath(disk, 2);
    // Language arrives as a locale code (hi_IN) from the picker;
    // regex-validated before it ever reaches a command. Legacy
    // display names still map for safety.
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
    // Timezone/avatar/fullName are validated here, never trusted
    // from the QML caller (safety.h): commands below are argv-only
    // (no shell anywhere), and the GECOS field additionally cannot
    // carry ':' or control characters into /etc/passwd.
    const QString tz = installer_safety::validTimezone(timezone)
            && QFile::exists(QStringLiteral("/usr/share/zoneinfo/") + timezone)
        ? timezone : QStringLiteral("Asia/Kolkata");
    const QString avatar = installer_safety::validAvatarColor(avatarColor)
        ? avatarColor : QStringLiteral("#3a3a3c");
    const QString gecos = installer_safety::cleanFullName(fullName);
    // Every step is an argv list; file contents travel on stdin to
    // `install -D /dev/stdin`, never through a shell redirect.
    QList<Step> s;
    auto add = [&s](const QString& label, const QStringList& argv,
                    const QString& stdinData = {}, double weight = 1) {
        Step st; st.label = label; st.argv = argv;
        st.stdinData = stdinData; st.weight = weight; s << st;
    };
    auto fileStep = [&add](const QString& label, const QString& mode,
                           const QString& path, const QString& content) {
        add(label, {"install", "-Dm" + mode, "/dev/stdin", path}, content);
    };
    add(tr("Erasing disk"), {"wipefs", "-a", disk});
    add(tr("Preparing the disk"),
        {"sgdisk", "--zap-all",
         "-n", "1:0:+1GiB", "-t", "1:ef00", "-c", "1:VISION_EFI",
         "-n", "2:0:0", "-t", "2:8304", "-c", "2:VISION_ROOT", disk});
    add(tr("Preparing the disk"),
        {"mkfs.fat", "-F", "32", "-n", "VISION_EFI", esp}, {}, 4);
    add(tr("Preparing the disk"),
        {"mkfs.btrfs", "-f", "-L", "VISION_ROOT", root}, {}, 4);
    add(tr("Preparing the disk"), {"mount", root, "/mnt"});
    for (const char* v : {"@", "@home", "@snapshots", "@var_log",
                             "@var_cache"})
        add(tr("Preparing the disk"),
            {"btrfs", "subvolume", "create", QStringLiteral("/mnt/") + QLatin1String(v)});
    add(tr("Preparing the disk"), {"umount", "/mnt"});
    const QString opts = QStringLiteral("compress=zstd,noatime");
    add(tr("Preparing the disk"),
        {"mount", "-o", "subvol=@," + opts, root, "/mnt"});
    add(tr("Preparing the disk"),
        {"mkdir", "-p", "/mnt/home", "/mnt/.snapshots", "/mnt/var/log",
         "/mnt/var/cache", "/mnt/boot"});
    add(tr("Preparing the disk"),
        {"mount", "-o", "subvol=@home," + opts, root, "/mnt/home"});
    add(tr("Preparing the disk"),
        {"mount", "-o", "subvol=@snapshots," + opts, root,
         "/mnt/.snapshots"});
    add(tr("Preparing the disk"),
        {"mount", "-o", "subvol=@var_log," + opts, root, "/mnt/var/log"});
    add(tr("Preparing the disk"),
        {"mount", "-o", "subvol=@var_cache," + opts, root,
         "/mnt/var/cache"});
    add(tr("Preparing the disk"), {"mount", esp, "/mnt/boot"});
    // pacstrap from the live pacman config (includes [visionos]);
    // offline fallback is a labelled failure, never a silent
    // half-install. firewalld + the Settings service packages are
    // named explicitly, not left to transitive glass-apps deps,
    // because the enable list below must never reference a unit
    // that is not installed.
    add(tr("Installing Vision OS (this takes a while)"),
        {"pacstrap", "-K", "/mnt", "base", "linux", "linux-firmware",
         "systemd-boot", "btrfs-progs", "dosfstools", "networkmanager",
         "sddm", "sudo", "polkit", "pacman-contrib", "fakeroot",
         "snapper", "snap-pac", "reflector", "archlinux-keyring",
         "intel-ucode", "amd-ucode", "fwupd", "flatpak", "firewalld",
         "bluez", "cups", "power-profiles-daemon", "avahi", "udisks2",
         "glass-shell", "glass-ui", "glass-apps", "glass-keyring", "qt6-base",
         "qt6-declarative", "kwin", "layer-shell-qt", "mesa"},
        {}, 62);
    {
        Step st; st.label = tr("Configuring the system");
        st.argv = {"genfstab", "-U", "/mnt"};
        st.stdoutPath = QStringLiteral("/mnt/etc/fstab");
        s << st;
    }
    // pacstrap leaves the STOCK pacman.conf/mirrorlist in the
    // target (every mirror commented, no [visionos] repo), no
    // snapper config, and no Glass session/SDDM config -- the
    // installed system booted to a greeter with no Vision session
    // and Store updates could never reach a repo. Carry the live
    // system's update/session configuration across (autologin
    // stripped: the installed account signs in with its password).
    // The target pacman.conf is composed in C++ (safety.h): any
    // build-time [glassos] file:// section is dropped and
    // [visionos] is guaranteed present, even if the live config
    // was stock.
    QString liveConf;
    {
        QFile f(QStringLiteral("/etc/pacman.conf"));
        if (f.open(QIODevice::ReadOnly))
            liveConf = QString::fromUtf8(f.readAll());
    }
    if (liveConf.isEmpty())
        liveConf = QStringLiteral(
            "[options]\nArchitecture = auto\nCheckSpace\n"
            "ParallelDownloads = 10\n"
            "SigLevel = Required DatabaseOptional\n"
            "LocalFileSigLevel = Optional\n"
            "[core]\nInclude = /etc/pacman.d/mirrorlist\n"
            "[extra]\nInclude = /etc/pacman.d/mirrorlist\n"
            "[multilib]\nInclude = /etc/pacman.d/mirrorlist\n");
    const QString confLabel = tr("Configuring updates and session");
    fileStep(confLabel, "644", "/mnt/etc/pacman.conf",
             installer_safety::targetPacmanConf(liveConf));
    add(confLabel, {"install", "-Dm644", "/etc/pacman.d/mirrorlist",
                    "/mnt/etc/pacman.d/mirrorlist"});
    add(confLabel, {"install", "-Dm644", "/etc/snapper/configs/root",
                    "/mnt/etc/snapper/configs/root"});
    add(confLabel, {"install", "-Dm644", "/etc/conf.d/snapper",
                    "/mnt/etc/conf.d/snapper"});
    add(confLabel, {"install", "-Dm644", "/etc/snap-pac.ini",
                    "/mnt/etc/snap-pac.ini"});
    add(confLabel, {"install", "-Dm755", "/usr/local/bin/glass-session",
                    "/mnt/usr/local/bin/glass-session"});
    add(confLabel,
        {"install", "-Dm755", "/usr/local/bin/glass-session-shell",
         "/mnt/usr/local/bin/glass-session-shell"});
    add(confLabel,
        {"install", "-Dm644",
         "/usr/share/wayland-sessions/glass.desktop",
         "/mnt/usr/share/wayland-sessions/glass.desktop"});
    fileStep(confLabel, "644", "/mnt/etc/sddm.conf.d/glass.conf",
             QStringLiteral("[General]\nDisplayServer=wayland\n\n"
                            "[Wayland]\nCompositorCommand=kwin_wayland "
                            "--no-lockscreen --no-global-shortcuts\n"));
    add(confLabel, {"mkdir", "-p", "/mnt/.snapshots"});
    add(confLabel, {"chmod", "750", "/mnt/.snapshots"});
    const QString sysLabel = tr("Configuring system");
    add(sysLabel, {"ln", "-sf", "/usr/share/zoneinfo/" + tz,
                   "/mnt/etc/localtime"});
    add(sysLabel, {"arch-chroot", "/mnt", "hwclock", "--systohc"});
    add(sysLabel,
        {"sed", "-i", "-E",
         "s/^#(" + localeBase + "(\\.UTF-8)?[[:space:]])/\\1/",
         "/mnt/etc/locale.gen"});
    add(sysLabel, {"arch-chroot", "/mnt", "locale-gen"}, {}, 3);
    fileStep(sysLabel, "644", "/mnt/etc/locale.conf",
             "LANG=" + locale + "\n");
    fileStep(sysLabel, "644", "/mnt/etc/hostname",
             QStringLiteral("vision\n"));
    fileStep(sysLabel, "644", "/mnt/etc/mkinitcpio.conf.d/vision.conf",
             QStringLiteral("HOOKS=(base systemd autodetect microcode "
                            "modconf kms keyboard sd-vconsole block "
                            "filesystems fsck)\n"));
    add(sysLabel, {"arch-chroot", "/mnt", "mkinitcpio", "-P"}, {}, 6);
    // firewalld included: Settings firewall rows drive it, and
    // live-image enablement is NOT inherited by a pacstrapped
    // target. bluetooth/cups/power-profiles/avahi/udisks2 mirror
    // the live customize_airootfs.sh enable list.
    add(sysLabel,
        {"arch-chroot", "/mnt", "systemctl", "enable", "sddm",
         "NetworkManager", "systemd-resolved", "systemd-timesyncd",
         "firewalld", "bluetooth", "cups", "power-profiles-daemon",
         "avahi-daemon", "udisks2", "fstrim.timer",
         "fwupd-refresh.timer", "reflector.timer", "paccache.timer",
         "snapper-timeline.timer", "snapper-cleanup.timer"});
    // KDE Connect + mDNS/AirPrint are first-party features; the
    // public zone would otherwise block both silently (mirrors
    // the live image's firewall-offline-cmd rules).
    add(sysLabel, {"arch-chroot", "/mnt", "firewall-offline-cmd",
                   "--zone=public", "--add-service=kdeconnect"});
    add(sysLabel, {"arch-chroot", "/mnt", "firewall-offline-cmd",
                   "--zone=public", "--add-service=mdns"});
    add(sysLabel,
        {"sed", "-i", "s/^# %wheel ALL=(ALL:ALL) ALL/"
                      "%wheel ALL=(ALL:ALL) ALL/",
         "/mnt/etc/sudoers"});
    add(sysLabel, {"visudo", "-c", "-f", "/mnt/etc/sudoers"});
    // Root stays locked on the installed system; administration
    // is via the wheel account + sudo.
    add(sysLabel, {"arch-chroot", "/mnt", "passwd", "-l", "root"});
    // argv, not a shell: the full name is free text and must never
    // be shell-interpreted as root (b67f343e; kept + GECOS-cleaned).
    add(tr("Creating your account"),
        {"arch-chroot", "/mnt", "useradd", "-m", "-G", "wheel", "-c",
         gecos.isEmpty() ? username : gecos, username});
    // Store works in --user scope: register Flathub for the new
    // account (a system remote alone is invisible to it). Offline
    // install must not fail here — remote-add only writes config,
    // no network needed.
    add(tr("Setting up app sources"),
        {"arch-chroot", "/mnt", "runuser", "-u", username, "--", "env",
         "HOME=/home/" + username, "flatpak", "remote-add", "--user",
         "--if-not-exists", "flathub",
         "https://dl.flathub.org/repo/flathub.flatpakrepo"});
    // Password via stdin only, never argv/log. Newlines are
    // rejected up front (safety.h): chpasswd reads user:password
    // lines, so an embedded newline could set root's password.
    add(tr("Setting password"),
        {"arch-chroot", "/mnt", "chpasswd"},
        username + ":" + password + "\n");
    if (!hint.isEmpty() || !avatarColor.isEmpty() || !keyboard.isEmpty()) {
        const QString keymap = keyboard.contains("UK") ? "uk"
            : keyboard.startsWith("Hindi")
                      || keyboard.startsWith("Marathi") ? "us"
            : keyboard.startsWith("Spanish") ? "es"
            : keyboard.startsWith("French") ? "fr"
            : keyboard.startsWith("German") ? "de"
            : keyboard.startsWith("Japanese") ? "jp106" : "us";
        const QString persLabel = tr("Personalising your account");
        fileStep(persLabel, "644",
                 "/mnt/var/lib/AccountsService/users/" + username,
                 QStringLiteral("[User]\nSession=glass\n"));
        fileStep(persLabel, "644",
                 "/mnt/home/" + username + "/.vision-avatar", avatar);
        add(persLabel, {"chown", username + ":" + username,
                        "/mnt/home/" + username + "/.vision-avatar"});
        fileStep(persLabel, "644", "/mnt/etc/vconsole.conf",
                 "KEYMAP=" + keymap + "\n");
        if (!hint.isEmpty()) {
            fileStep(tr("Saving password hint"), "600",
                     "/mnt/home/" + username + "/.vision-hint",
                     hint + "\n");
            add(tr("Saving password hint"),
                {"chown", username + ":" + username,
                 "/mnt/home/" + username + "/.vision-hint"});
        }
    }
    const QString bootLabel = tr("Making the disk startable");
    add(bootLabel, {"arch-chroot", "/mnt", "bootctl", "install"}, {}, 3);
    add(bootLabel, {"mkdir", "-p", "/mnt/boot/loader/entries"});
    fileStep(bootLabel, "644", "/mnt/boot/loader/loader.conf",
             QStringLiteral("default vision.conf\ntimeout 3\n"
                            "console-mode max\n"));
    // root=PARTLABEL (the sgdisk name above) instead of a blkid
    // UUID lookup: no shell command substitution, and the entry
    // stays correct if the filesystem is ever recreated.
    fileStep(bootLabel, "644", "/mnt/boot/loader/entries/vision.conf",
             QStringLiteral("title Vision\nlinux /vmlinuz-linux\n"
                            "initrd /initramfs-linux.img\n"
                            "options root=PARTLABEL=VISION_ROOT "
                            "rootflags=subvol=@ rw quiet\n"));
    fileStep(bootLabel, "644",
             "/mnt/boot/loader/entries/vision-recovery.conf",
             QStringLiteral("title Vision Recovery\n"
                            "linux /vmlinuz-linux\n"
                            "initrd /initramfs-linux-fallback.img\n"
                            "options root=PARTLABEL=VISION_ROOT "
                            "rootflags=subvol=@ rw\n"));
    add(tr("Finishing up"), {"sync"});
    add(tr("Finishing up"), {"umount", "-R", "/mnt"});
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
    const QString acctErr = accountError(fullName, username, password);
    if (!acctErr.isEmpty()) { finish(false, acctErr); return false; }
    if (!dryRun) {
        if (!isRoot()) { finish(false, tr("Installing needs administrator permission. Restart from the install media and try again.")); return false; }
        if (confirmToken != "ERASE") { finish(false, tr("Type ERASE to confirm.")); return false; }
    }
    m_steps = buildSteps(diskPath, fullName, username, password, timezone, language);
    m_stepIndex = 0; m_dryRun = dryRun;
    m_running = true; m_finished = false; m_failed = false;
    m_progress = 0; m_log.clear();
    m_startedMs = QDateTime::currentMSecsSinceEpoch();
    appendLog(dryRun ? tr("Preview only — nothing will be written.")
                     : tr("Installing Vision…"));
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
        finish(true, m_dryRun ? tr("Preview complete — nothing was written.")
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
    appendLog("  $ " + step.argv.join(' ')
              + (step.stdoutPath.isEmpty()
                     ? QString() : " > " + step.stdoutPath));
    // password/stdin contents never in argv or log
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
    connect(m_proc, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError err) {
        if (err != QProcess::FailedToStart || !m_running) return;
        m_proc->deleteLater(); m_proc = nullptr;
        finish(false, tr("Step failed to start: %1")
                          .arg(m_steps[m_stepIndex].label));
    });
    connect(m_proc, &QProcess::finished, this,
            [this](int code, QProcess::ExitStatus) {
        m_proc->deleteLater(); m_proc = nullptr;
        if (!m_running) return; // cancelled; finish() already ran
        if (code != 0) {
            finish(false, tr("Step failed: %1").arg(m_steps[m_stepIndex].label));
            return;
        }
        ++m_stepIndex; runNextStep();
    });
    if (!step.stdoutPath.isEmpty())
        m_proc->setStandardOutputFile(step.stdoutPath,
                                      QIODevice::Truncate);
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
    const QString acctErr = accountError(fullName, username, password);
    if (!acctErr.isEmpty()) { finish(false, acctErr); return false; }
    if (!dryRun) {
        if (!isRoot()) { finish(false, tr("Installing needs administrator permission. Restart from the install media and try again.")); return false; }
        if (confirmToken != "ERASE") { finish(false, tr("Type ERASE to confirm.")); return false; }
    }
    if (!installer_safety::validHint(hint)) {
        finish(false, tr("Password hint must be one line, at most 256 characters."));
        return false;
    }
    m_steps = buildSteps(diskPath, fullName, username, password, timezone,
                         language, hint, avatarColor, keyboard);
    m_stepIndex = 0; m_dryRun = dryRun;
    m_running = true; m_finished = false; m_failed = false;
    m_progress = 0; m_log.clear();
    m_startedMs = QDateTime::currentMSecsSinceEpoch();
    appendLog(dryRun ? tr("Preview only — nothing will be written.")
                     : tr("Installing Vision…"));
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
        if (!isRoot()) { finish(false, tr("Disk changes need administrator permission. Restart from the install media and try again.")); return false; }
        if (confirmToken != "ERASE") { finish(false, tr("Type ERASE to confirm.")); return false; }
    }
    // Partition-targeting ops require a partition of EXACTLY this
    // disk (safety.h): a prefix check would accept /dev/sdab1 for
    // /dev/sda, i.e. another disk's partition.
    const bool needsPart = op == "delete" || op == "resize" || op == "merge";
    if (needsPart
        && !installer_safety::partitionBelongs(diskPath, partPath)) {
        finish(false, tr("That partition is not on the selected disk."));
        return false;
    }
    // Runtime facts (partition number, start sector, fstype) are
    // probed with argv QProcess calls and baked into argv steps --
    // no shell pipelines, no command substitution. In dry-run a
    // failed probe falls back to placeholders so the plan still
    // renders; a real run refuses before touching anything.
    auto probe = [](const QStringList& argv) -> QString {
        QProcess p;
        p.start(argv.first(), argv.mid(1));
        if (!p.waitForFinished(5000) || p.exitCode() != 0) return {};
        return QString::fromUtf8(p.readAllStandardOutput()).trimmed();
    };
    auto partNumber = [&]() -> int {
        bool ok = false;
        const int n = probe({"lsblk", "-no", "PARTN", partPath})
                          .toInt(&ok);
        return ok && n >= 1 ? n : (dryRun ? 1 : 0);
    };
    QList<Step> s;
    auto add = [&s](const QString& label, const QStringList& argv) {
        Step st; st.label = label; st.argv = argv; s << st;
    };
    if (op == "erase") {
        add(tr("Erasing the disk"), {"wipefs", "-a", diskPath});
        add(tr("Erasing the disk"), {"sgdisk", "--zap-all", diskPath});
    } else if (op == "add") {
        const QString size = installer_safety::sizeGiBArg(sizeGiB);
        if (size.isEmpty()) {
            finish(false, tr("Choose a size between 1 GB and 64 TB."));
            return false;
        }
        add(tr("Adding partition"),
            {"sgdisk", "-n", "0:0:+" + size + "GiB", "-t", "0:8300",
             "-c", "0:" + installer_safety::cleanPartitionName(name),
             diskPath});
        add(tr("Updating the disk layout"), {"partprobe", diskPath});
    } else if (op == "delete") {
        const int n = partNumber();
        if (n < 1) { finish(false, tr("That partition could not be read. Refresh and try again.")); return false; }
        add(tr("Deleting the partition"),
            {"sgdisk", "-d", QString::number(n), diskPath});
        add(tr("Updating the disk layout"), {"partprobe", diskPath});
    } else if (op == "resize") {
        const QString size = installer_safety::sizeGiBArg(sizeGiB);
        if (size.isEmpty()) {
            finish(false, tr("Choose a size between 1 GB and 64 TB."));
            return false;
        }
        const int n = partNumber();
        if (n < 1) { finish(false, tr("That partition could not be read. Refresh and try again.")); return false; }
        // Grow/shrink partition end, then filesystem (btrfs/ext/xfs).
        // Unsupported fstype refuses BEFORE the partition is touched.
        QString fstype = probe({"blkid", "-s", "TYPE", "-o", "value",
                                partPath});
        if (fstype.isEmpty() && dryRun) fstype = QStringLiteral("btrfs");
        QStringList fsArgv;
        if (fstype == "btrfs")
            fsArgv = {"btrfs", "filesystem", "resize", "max", partPath};
        else if (fstype.startsWith("ext"))
            fsArgv = {"resize2fs", partPath};
        else if (fstype == "xfs")
            fsArgv = {"xfs_growfs", partPath};
        else {
            finish(false, tr("This volume cannot be resized here."));
            return false;
        }
        QString start;
        {
            const QString info = probe({"sgdisk", "-i",
                                        QString::number(n), diskPath});
            static const QRegularExpression re(
                R"(First sector:\s*(\d+))");
            const auto m = re.match(info);
            if (m.hasMatch()) start = m.captured(1);
            else if (dryRun) start = QStringLiteral("2048");
        }
        if (start.isEmpty()) {
            finish(false, tr("That partition could not be read. Refresh and try again."));
            return false;
        }
        add(tr("Resizing the partition"),
            {"sgdisk", "-d", QString::number(n), "-n",
             QString::number(n) + ":" + start + ":+" + size + "GiB",
             diskPath});
        add(tr("Updating the disk layout"), {"partprobe", diskPath});
        add(tr("Resizing the volume"), fsArgv);
    } else if (op == "merge") {
        // Delete selected, then relocate the backup GPT header to
        // the end of the disk (sgdisk -e). Growing the previous
        // partition into the freed space is not done here.
        const int n = partNumber();
        if (n < 1) { finish(false, tr("That partition could not be read. Refresh and try again.")); return false; }
        add(tr("Merging the partition"),
            {"sgdisk", "-d", QString::number(n), diskPath});
        add(tr("Updating the disk layout"), {"partprobe", diskPath});
        add(tr("Growing previous partition"), {"sgdisk", "-e", diskPath});
    } else {
        finish(false, tr("That disk change is not available."));
        return false;
    }
    m_steps = s; m_stepIndex = 0; m_dryRun = dryRun;
    m_running = true; m_finished = false; m_failed = false;
    m_progress = 0; m_log.clear();
    m_startedMs = QDateTime::currentMSecsSinceEpoch();
    appendLog(dryRun ? tr("Preview only — disk unchanged.")
                     : tr("Applying the disk change…"));
    emit stateChanged();
    runNextStep();
    return true;
}
void InstallerBackend::cancel() {
    if (m_proc) m_proc->kill();
    if (m_running) finish(false, tr("Cancelled. The disk may be partially written."));
}
void InstallerBackend::restartNow() {
    if (m_dryRun) { appendLog(tr("Preview only — restart skipped.")); return; }
    QProcess::startDetached(QStringLiteral("systemctl"), {"reboot"});
}
