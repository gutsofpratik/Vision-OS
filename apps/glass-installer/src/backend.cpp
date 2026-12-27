#include "backend.h"
#include "safety.h"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QSysInfo>
#include <QTimer>
#include <QDateTime>
#include <QLocale>
#include <QTimeZone>
#include <QSet>
#include <functional>
#include <sys/stat.h>
#include <unistd.h>
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QVector>

namespace {
QString partPath(const QString& disk, int n) {
    const bool p = disk.contains(QStringLiteral("nvme"))
                || disk.contains(QStringLiteral("mmcblk"));
    return disk + (p ? QStringLiteral("p") : QString()) + QString::number(n);
}
// Protected disks (safety.h protectedFromFacts has the rule):
// ONLY the actual live ISO medium (/run/archiso/bootmnt backing
// disk). Everything else is selectable (Pratik, Dec 20: all
// useless safety checks removed) — a stale target disk whose
// VISION_EFI ESP systemd-gpt-auto mounted at /efi and whose
// VISION_ROOT the desktop automounted stays selectable and is
// unmounted before erasing. Mount sources are often
// /dev/mapper/*, which never equals an lsblk whole-disk path,
// so facts carry canonical bare names and resolution walks the
// /sys/class/block slaves graph to the physical disk(s).
struct ProtectedDisks {
    QSet<QString> disks; // /dev paths (ISO medium only)
};

struct BlockGraph {
    QMap<QString, QStringList> slaves;
    QMap<QString, QString> partitionParent;
};

BlockGraph blockGraph() {
    BlockGraph g;
    const QDir blockDir(QStringLiteral("/sys/class/block"));
    const QStringList names = blockDir.entryList(
        QDir::Dirs | QDir::NoDotAndDotDot);
    const QSet<QString> known(names.begin(), names.end());
    for (const QString& name : names) {
        const QString base = blockDir.filePath(name);
        g.slaves.insert(name, QDir(base + QStringLiteral("/slaves"))
                                  .entryList(QDir::Dirs
                                             | QDir::NoDotAndDotDot));
        const QString canon = QFileInfo(base).canonicalFilePath();
        const QString parent = QFileInfo(canon).dir().dirName();
        if (known.contains(parent) && parent != name
            && QFileInfo(canon).fileName() == name)
            g.partitionParent.insert(name, parent);
    }
    return g;
}

// /dev/mapper/vg-root, /dev/disk/by-uuid/*, /dev/root all
// canonicalise to the real device (/dev/dm-0, /dev/sda2).
// Returns the bare kernel name, or "" when unresolvable.
QString canonicalDeviceName(const QString& source) {
    const QString canon = QFileInfo(source).canonicalFilePath();
    return canon.isEmpty() ? QString()
                           : QFileInfo(canon).fileName();
}

ProtectedDisks protectedDisks() {
    ProtectedDisks out;
    QString cmdline;
    QFile cmd(QStringLiteral("/proc/cmdline"));
    if (cmd.open(QIODevice::ReadOnly))
        cmdline = QString::fromUtf8(cmd.readAll());
    QList<installer_safety::MountFact> facts;
    QStringList mountpoints;
    QFile mounts(QStringLiteral("/proc/mounts"));
    if (!mounts.open(QIODevice::ReadOnly)) return out;
    for (const QByteArray& line : mounts.readAll().split('\n')) {
        const QList<QByteArray> f = line.split(' ');
        if (f.size() < 2) continue;
        const QString mp = QString::fromUtf8(f[1])
                               .replace(QStringLiteral("\\040"),
                                        QStringLiteral(" "));
        mountpoints << mp;
        installer_safety::MountFact fact;
        fact.mountpoint = mp;
        const QString source = QString::fromUtf8(f[0]);
        if (source.startsWith(QStringLiteral("/dev/"))) {
            fact.sourceName = canonicalDeviceName(source);
            fact.sourceResolved = !fact.sourceName.isEmpty();
        }
        facts << fact;
    }
    const BlockGraph g = blockGraph();
    if (installer_safety::isLiveSession(cmdline, mountpoints)) {
        // Second route to the ISO medium when the bootmnt
        // mount source did not canonicalise: the archisolabel
        // the kernel booted with names it in /dev/disk/by-label.
        // "Resolved" must mean a real backing disk was found
        // (security batch29): a bootmnt source that
        // canonicalises to a loop/ram/zram leaf or a mapper
        // with no slaves yields no protected disk, and
        // treating it as resolved defeated this fallback --
        // the one disk Pratik kept protected was erasable.
        // Still never fail closed: if the label route also
        // finds nothing, nothing is protected and nothing
        // else is refused.
        bool bootmntResolved = false;
        for (const auto& fact : facts)
            if (fact.mountpoint
                    == QStringLiteral("/run/archiso/bootmnt")
                && fact.sourceResolved
                && !fact.sourceName.isEmpty()
                && !installer_safety::backingDisks(
                        fact.sourceName, g.slaves,
                        g.partitionParent)
                        .disks.isEmpty())
                bootmntResolved = true;
        if (!bootmntResolved) {
            static const QRegularExpression labelRe(
                R"(archisolabel=([A-Za-z0-9_.\-]+))");
            const auto m = labelRe.match(cmdline);
            if (m.hasMatch()) {
                const QString name = canonicalDeviceName(
                    QStringLiteral("/dev/disk/by-label/")
                    + m.captured(1));
                if (!name.isEmpty()) {
                    facts.removeIf([](const auto& fact) {
                        return fact.mountpoint
                            == QStringLiteral(
                                   "/run/archiso/bootmnt");
                    });
                    facts << installer_safety::MountFact{
                        name,
                        QStringLiteral("/run/archiso/bootmnt"),
                        true};
                }
            }
        }
    }
    const auto prot = installer_safety::protectedFromFacts(
        facts, g.slaves, g.partitionParent);
    for (const QString& d : prot.disks)
        out.disks.insert(QStringLiteral("/dev/") + d);
    return out;
}

// Is anything mounted at /mnt or under it (a previous attempt's
// target tree, or something the operator mounted there)?
bool mntTreeMounted() {
    QFile mounts(QStringLiteral("/proc/mounts"));
    if (!mounts.open(QIODevice::ReadOnly)) return false;
    for (const QByteArray& line : mounts.readAll().split('\n')) {
        const QList<QByteArray> f = line.split(' ');
        if (f.size() >= 2
            && installer_safety::isMntMount(QString::fromUtf8(f[1])))
            return true;
    }
    return false;
}
// Trusted-tool resolution (backend batch59, mirrors Disks
// security batch41): the disk list the erase click is chosen
// from must come from the real system lsblk, never a PATH
// shadow that could hide the live medium or invent a target.
// Resolve only in trusted system dirs, run with a fixed trusted
// PATH and loader/shell hooks stripped; absent = honest error,
// never a PATH fallback. Temp-dir fakes only under explicit
// GLASS_INSTALLER_TEST_HARNESS=1, a home shadow is never accepted.
bool exeIsHarnessFake(const QString& exe) {
    return exe.startsWith(QStringLiteral("/tmp/"))
        || exe.startsWith(QStringLiteral("/var/tmp/"))
        || exe.startsWith(QStringLiteral("/dev/shm/"));
}
QString trustedExe(const QString& name) {
    static const QStringList dirs = {
        QStringLiteral("/usr/local/sbin"), QStringLiteral("/usr/local/bin"),
        QStringLiteral("/usr/sbin"), QStringLiteral("/usr/bin"),
        QStringLiteral("/sbin"), QStringLiteral("/bin")};
    if (qEnvironmentVariable("GLASS_INSTALLER_TEST_HARNESS")
        == QStringLiteral("1")) {
        const QString found = QStandardPaths::findExecutable(name);
        if (!found.isEmpty()) {
            const QString canon = QFileInfo(found).canonicalFilePath();
            if (exeIsHarnessFake(canon)) return canon;
        }
    }
    for (const QString& d : dirs) {
        const QString cand = d + QLatin1Char('/') + name;
        if (QFileInfo(cand).isExecutable()) return cand;
    }
    return QString();
}
QProcessEnvironment trustedToolEnv(const QString& exe) {
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    for (const QString& key : env.keys())
        if (key.startsWith(QStringLiteral("LD_"))
            || key.startsWith(QStringLiteral("DYLD_")))
            env.remove(key);
    for (const char* key : {"BASH_ENV", "ENV", "SHELLOPTS",
                            "BASHOPTS", "IFS", "CDPATH",
                            "QT_PLUGIN_PATH", "QML_IMPORT_PATH",
                            "QML2_IMPORT_PATH",
                            "QT_QPA_PLATFORM_PLUGIN_PATH",
                            "GLIBC_TUNABLES"})
        env.remove(QLatin1String(key));
    const QString trustedPath = QStringLiteral(
        "/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin");
    env.insert(QStringLiteral("PATH"),
               exeIsHarnessFake(exe)
                   ? trustedPath + QLatin1Char(':')
                         + qEnvironmentVariable("PATH")
                   : trustedPath);
    return env;
}
QString humanSize(qint64 bytes) {
    if (bytes >= (qint64(1) << 40))
        return QString::number(bytes / double(qint64(1) << 40), 'f', 1) + " TB";
    return QString::number(bytes / double(qint64(1) << 30), 'f', 0) + " GB";
}

} // namespace

InstallerBackend::InstallerBackend(QObject* parent) : QObject(parent) {
    refreshDisks();
    // Stale-installer-after-live-update: autostart+flock keeps
    // this (old) window as the single instance even after
    // pacman replaces /usr/bin/glass-installer, so a relaunch
    // just exits "already running" and the user keeps driving
    // the old build. Poll for the binary being replaced and
    // re-exec self (same process, flock fd preserved).
    auto* updateTimer = new QTimer(this);
    updateTimer->setInterval(5000);
    connect(updateTimer, &QTimer::timeout, this,
            &InstallerBackend::checkForUpdatedBinary);
    updateTimer->start();
    m_pollTimer = new QTimer(this);
    m_pollTimer->setInterval(500);
    connect(m_pollTimer, &QTimer::timeout, this,
            &InstallerBackend::pollProgress);
    refreshInstalledDetection();
    // Self-update before the user picks a disk (async; the
    // language screen shows the honest state). Deferred one
    // tick so the window paints first.
    QTimer::singleShot(0, this,
                       &InstallerBackend::startSelfUpdateCheck);
}

void InstallerBackend::setSelfUpdate(const QString& state,
                                     const QString& text) {
    m_selfUpdateState = state;
    m_selfUpdateText = text;
    appendLog(text);
    emit stateChanged();
}

void InstallerBackend::refreshInstalledDetection() {
    // Partition labels the installer itself creates. Both
    // present while booted live = Vision is already installed
    // on a disk (restart booted the attached ISO again --
    // Pratik, Dec 21 19:54 IST). Live medium = archiso bootmnt
    // mounted / archisolabel on the kernel cmdline.
    QStringList labels;
    const QDir byLabel(QStringLiteral("/dev/disk/by-partlabel"));
    if (byLabel.exists())
        labels = byLabel.entryList(QDir::NoDotAndDotDot);
    QString cmdline;
    QFile cmd(QStringLiteral("/proc/cmdline"));
    if (cmd.open(QIODevice::ReadOnly))
        cmdline = QString::fromUtf8(cmd.readAll());
    QStringList mountpoints;
    QFile mounts(QStringLiteral("/proc/mounts"));
    if (mounts.open(QIODevice::ReadOnly))
        for (const QByteArray& line : mounts.readAll().split('\n')) {
            const QList<QByteArray> f = line.split(' ');
            if (f.size() >= 2)
                mountpoints << QString::fromUtf8(f[1]);
        }
    m_liveMediumPresent =
        installer_safety::isLiveSession(cmdline, mountpoints);
    m_alreadyInstalled = m_liveMediumPresent
        && installer_safety::hasInstalledVision(labels);
    emit disksChanged();
}

// Installer self-update (Pratik, Dec 21 19:52 IST). Root
// process, not a band-aid: the same dependency manifest that
// drives installs carries the current glass-installer set;
// the live installer fetches it on launch, and a newer listed
// installer is downloaded (exact files, sha256-verified),
// installed with pacman -U, and re-exec'd via the existing
// inode-change path -- single instance, flock/socket intact.
// Once per boot (marker in /run, tmpfs): a generation flip or
// a failed update can never relaunch-loop. Offline/failure
// proceeds with the bundled installer and says so.
void InstallerBackend::startSelfUpdateCheck() {
    if (m_running || m_finished || !isRoot()) return;
    if (!m_liveMediumPresent) return; // installed system: no-op
    const bool harness =
        qEnvironmentVariable("GLASS_INSTALLER_TEST_HARNESS")
        == QStringLiteral("1");
    QString marker = QStringLiteral(
        "/run/glass-installer-selfupdate-attempted");
    if (harness) {
        const QString testMarker = qEnvironmentVariable(
            "GLASS_INSTALLER_SELFUPDATE_MARKER");
        if (!testMarker.isEmpty()) marker = testMarker;
    }
    if (QFileInfo::exists(marker)) {
        setSelfUpdate(QStringLiteral("current"),
                      tr("Installer already checked for updates "
                         "this session."));
        return;
    }
    setSelfUpdate(QStringLiteral("checking"),
                  tr("Checking for an installer update…"));
    runSelfUpdateStep(0, marker);
}

void InstallerBackend::runSelfUpdateStep(int phase,
                                         const QString& detail) {
    // Phases: 0 fetch manifest, 1 download set, 2 pacman -U.
    // detail carries the marker path (phase 0) / work dir.
    const bool harness =
        qEnvironmentVariable("GLASS_INSTALLER_TEST_HARNESS")
        == QStringLiteral("1");
    QString manifestUrl = QStringLiteral(
        "https://gutsofpratik.github.io/Vision-OS/x86_64/"
        "install-dependencies.json");
    if (harness) {
        const QString testUrl = qEnvironmentVariable(
            "GLASS_INSTALLER_MANIFEST_URL");
        if (!testUrl.isEmpty()) manifestUrl = testUrl;
    }
    const QString workDir =
        QStringLiteral("/run/glass-installer-selfupdate");
    auto fail = [this](const QString& why) {
        setSelfUpdate(
            QStringLiteral("offline"),
            tr("Could not update the installer (%1). "
               "Continuing with this version — installing "
               "still works.").arg(why));
    };
    // Security batch631: every curl below starts with -q
    // (ignore ~/.curlrc, which could add insecure/proxy/output)
    // and pins --proto/--proto-redir to https: the manifest is
    // unsigned and carries the package sha256 values, so TLS is
    // the only authenticity; bare -L would follow an https ->
    // http/ftp redirect downgrade. Same pinning at the install
    // fetch/download steps and the Settings autotz root script.
    QString exe;
    QStringList args;
    if (phase == 0) {
        exe = trustedExe(QStringLiteral("curl"));
        args = {"-q", "-fsSL", "--proto", "=https",
                "--proto-redir", "=https", "--connect-timeout", "10",
                "--max-time", "30", "-o",
                workDir + QStringLiteral("/manifest.json"),
                manifestUrl};
        QDir().mkpath(workDir);
    } else if (phase == 1) {
        // detail = newline-joined "file\turl" pairs, validated
        // by safety.h parsing before they reach here.
        exe = trustedExe(QStringLiteral("curl"));
        args = {"-q", "-fsSL", "--proto", "=https",
                "--proto-redir", "=https", "--parallel", "--parallel-max", "3",
                "--connect-timeout", "10", "--max-time", "300"};
        for (const QString& pair :
             detail.split('\n', Qt::SkipEmptyParts)) {
            const QStringList fu = pair.split('\t');
            if (fu.size() != 2) continue;
            args << QStringLiteral("-o")
                 << workDir + QLatin1Char('/') + fu[0] << fu[1];
        }
    } else {
        exe = trustedExe(QStringLiteral("pacman"));
        args = {"-U", "--noconfirm"};
        for (const QString& file :
             detail.split('\n', Qt::SkipEmptyParts))
            args << workDir + QLatin1Char('/') + file;
    }
    if (exe.isEmpty()) {
        fail(tr("a required tool is missing"));
        return;
    }
    auto* proc = new QProcess(this);
    m_selfUpdateProc = proc;
    proc->setProcessEnvironment(trustedToolEnv(exe));
    proc->setProcessChannelMode(QProcess::MergedChannels);
    connect(proc, &QProcess::finished, this,
            [this, proc, phase, detail, workDir, fail](
                int code, QProcess::ExitStatus) {
        const QString out =
            QString::fromUtf8(proc->readAll()).trimmed();
        proc->deleteLater();
        if (m_selfUpdateProc == proc) m_selfUpdateProc = nullptr;
        if (m_running || m_finished) return; // install took over
        if (phase == 0) {
            if (code != 0) {
                fail(tr("no connection"));
                return;
            }
            QFile mf(workDir
                     + QStringLiteral("/manifest.json"));
            if (!mf.open(QIODevice::ReadOnly)) {
                fail(tr("update list unreadable"));
                return;
            }
            const auto manifest =
                installer_safety::parseInstallManifest(
                    mf.readAll());
            // Running version from the package database.
            QString running;
            const QString pacman =
                trustedExe(QStringLiteral("pacman"));
            if (!pacman.isEmpty()) {
                QProcess q;
                q.setProcessEnvironment(trustedToolEnv(pacman));
                q.start(pacman, {"-Q", "glass-installer"});
                if (q.waitForFinished(10000)
                    && q.exitCode() == 0) {
                    const QStringList parts =
                        QString::fromUtf8(q.readAllStandardOutput())
                            .trimmed()
                            .split(' ', Qt::SkipEmptyParts);
                    if (parts.size() == 2) running = parts[1];
                }
            }
            const bool tried = QFileInfo::exists(detail);
            const auto decision =
                installer_safety::selfUpdateDecision(
                    running, manifest, tried);
            using installer_safety::SelfUpdateDecision;
            if (decision == SelfUpdateDecision::UpToDate
                || decision == SelfUpdateDecision::AlreadyTried) {
                setSelfUpdate(
                    QStringLiteral("current"),
                    tr("Installer is up to date (%1).")
                        .arg(running));
                return;
            }
            if (decision != SelfUpdateDecision::Update) {
                fail(manifest.selfUpdateError.isEmpty()
                         ? tr("update list has no installer")
                         : manifest.selfUpdateError);
                return;
            }
            // Loop guard FIRST: mark the attempt before
            // touching the installed package, so even a
            // crash/re-exec cycle cannot update twice a boot.
            QFile markerFile(detail);
            if (markerFile.open(QIODevice::WriteOnly))
                markerFile.write("attempted\n");
            QString pairs;
            for (const auto& e : manifest.selfUpdate)
                pairs += e.file + QLatin1Char('\t') + e.url
                    + QLatin1Char('\n');
            setSelfUpdate(
                QStringLiteral("updating"),
                tr("Updating the installer to the latest "
                   "version…"));
            // Stash the manifest for sha256 verification.
            QFile stash(workDir
                        + QStringLiteral("/selfupdate.json"));
            if (stash.open(QIODevice::WriteOnly))
                stash.write(QJsonDocument(
                                QJsonObject{
                                    {"files", pairs}})
                                .toJson());
            runSelfUpdateStep(1, pairs);
            return;
        }
        if (phase == 1) {
            if (code != 0) {
                fail(tr("download failed"));
                return;
            }
            // Verify every downloaded file against the
            // manifest sha256 before pacman sees it.
            QFile mf(workDir
                     + QStringLiteral("/manifest.json"));
            if (!mf.open(QIODevice::ReadOnly)) {
                fail(tr("update list unreadable"));
                return;
            }
            const auto manifest =
                installer_safety::parseInstallManifest(
                    mf.readAll());
            QString files;
            for (const auto& e : manifest.selfUpdate) {
                QFile f(workDir + QLatin1Char('/') + e.file);
                if (!f.open(QIODevice::ReadOnly)
                    || f.size() != e.size) {
                    fail(tr("download incomplete: %1")
                             .arg(e.file));
                    return;
                }
                QCryptographicHash hash(
                    QCryptographicHash::Sha256);
                if (!hash.addData(&f)
                    || QString::fromLatin1(
                           hash.result().toHex())
                           != e.sha256) {
                    fail(tr("checksum mismatch: %1")
                             .arg(e.file));
                    return;
                }
                files += e.file + QLatin1Char('\n');
            }
            runSelfUpdateStep(2, files);
            return;
        }
        // Phase 2: pacman -U done. The binary inode changed;
        // re-exec into the new installer (same process slot,
        // flock + Wayland session preserved).
        if (code != 0) {
            fail(tr("package install failed"));
            return;
        }
        setSelfUpdate(QStringLiteral("updating"),
                      tr("Installer updated — restarting it…"));
        checkForUpdatedBinary();
        // If exec did not happen (inode unchanged / failed),
        // say so honestly instead of spinning.
        if (m_selfUpdateState == QStringLiteral("updating"))
            setSelfUpdate(
                QStringLiteral("current"),
                tr("Installer update installed; it will be "
                   "used next time the installer opens."));
    });
    proc->start(exe, args);
    // Hard timeout: a hung network must never hold the
    // installer hostage; the bundled build proceeds.
    QTimer::singleShot(phase == 0 ? 35000 : 310000, proc,
                       [proc] {
        if (proc->state() != QProcess::NotRunning)
            proc->kill();
    });
}

void InstallerBackend::checkForUpdatedBinary() {
    if (m_running || m_finished) return;
    // /proc/self/exe stats the RUNNING inode (the replaced old
    // file); applicationFilePath() stats what is on disk now.
    // Different inode/device = pacman swapped the binary under
    // us. Missing path = mid-transaction; wait for next tick.
    struct stat running {}, onDisk {};
    if (::stat("/proc/self/exe", &running) != 0) return;
    const QByteArray path =
        QCoreApplication::applicationFilePath().toLocal8Bit();
    if (path.isEmpty() || ::stat(path.constData(), &onDisk) != 0)
        return;
    if (running.st_ino == onDisk.st_ino
        && running.st_dev == onDisk.st_dev)
        return;
    appendLog(tr("Installer was updated — restarting it…"));
    // In-place re-exec: same argv/env/fds (Wayland session and
    // the autostart flock stay held, no duplicate window).
    const QStringList args = QCoreApplication::arguments();
    QVector<QByteArray> storage;
    QVector<char*> argv;
    storage.reserve(args.size());
    argv.reserve(args.size() + 1);
    for (const QString& a : args) {
        storage << a.toLocal8Bit();
        argv << storage.last().data();
    }
    argv << nullptr;
    ::execv(path.constData(), argv.data());
    // exec failed: keep the old window rather than dying.
    appendLog(tr("Could not restart the updated installer; "
                 "continuing with this version."));
}
bool InstallerBackend::isRoot() const { return ::geteuid() == 0; }
QStringList InstallerBackend::languages() const {
    QStringList out;
    for (const QVariant& v : locales()) out << v.toMap()["english"].toString();
    return out;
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
    // batch1002 F4: full IANA list (pinned first), not 11 zones --
    // a system zone outside the old list showed no checkmark.
    QStringList out{"Asia/Kolkata", "Asia/Dubai", "Asia/Singapore",
                    "Asia/Tokyo", "Europe/London", "Europe/Berlin",
                    "America/New_York", "America/Chicago",
                    "America/Los_Angeles", "Australia/Sydney", "UTC"};
    QStringList rest;
    for (const QByteArray& raw : QTimeZone::availableTimeZoneIds()) {
        const QString id = QString::fromUtf8(raw);
        if (!out.contains(id)) rest << id;
    }
    rest.sort(Qt::CaseInsensitive);
    return out + rest;
}
QStringList InstallerBackend::keyboards() const {
    return {"English (US)", "English (UK)", "English (India)", "Hindi",
            "Marathi", "Spanish", "French", "German", "Japanese"};
}
QString InstallerBackend::remainingText() const {
    if (!m_running) return {};
    // Smoothed progress-rate ETA. The old elapsed*(1-p)/p grew
    // forever while p sat frozen at a step boundary (126 -> 173
    // minutes in Pratik's Dec 21 photo at a healthy 8 MB/s).
    // Until the rate has a few seconds of samples, say so.
    if (m_rateSamples < 8 || m_progressRate <= 0)
        return tr("Estimating time remaining…");
    const double remain =
        installer_safety::etaSeconds(m_progress, m_progressRate);
    if (remain < 0) return tr("Estimating time remaining…");
    if (remain < 60)
        return tr("About %1 seconds remaining").arg(int(remain) + 1);
    if (remain >= 10800) return tr("More than 3 hours remaining");
    return tr("About %1 minutes remaining").arg(int(remain / 60) + 1);
}

void InstallerBackend::resetProgress() {
    m_progress = 0;
    m_stepFraction = 0;
    m_phaseIndex = -1;
    m_dlBytes = m_dlTotalBytes = m_lastDlBytes = 0;
    m_byteRate = m_progressRate = m_lastPollProgress = 0;
    m_rateSamples = 0;
    m_lastPollMs = 0;
    m_verifiedFiles = 0;
    m_lineBuffer.clear();
    m_statusDetail.clear();
}

void InstallerBackend::recomputeProgress() {
    QList<double> weights;
    QStringList labels;
    for (const Step& st : m_steps) {
        weights << st.weight;
        labels << st.label;
    }
    const double p = installer_safety::weightedProgress(
        weights, m_stepIndex, m_stepFraction);
    // Monotonic within a run: a manifest re-fetch/retry inserts
    // steps and must never send the percent backwards.
    if (p > m_progress) m_progress = p;
    const int phase =
        installer_safety::phaseIndexFor(labels, m_stepIndex);
    if (phase > m_phaseIndex) m_phaseIndex = phase;
}

void InstallerBackend::pollProgress() {
    if (!m_running || m_stepIndex >= m_steps.size()) return;
    const qint64 now = QDateTime::currentMSecsSinceEpoch();
    const int kind = m_steps[m_stepIndex].kind;
    if (kind == 2 && m_dlTotalBytes > 0) {
        // Byte-true download progress: sum what is actually on
        // disk for the manifest closure (each file capped at
        // its manifest size), not curl's meter and not a step
        // boundary. Exact-size files kept from a previous
        // attempt count too, so a resume starts where it left.
        qint64 bytes = 0;
        QList<installer_safety::InstallManifestEntry> all =
            m_lastManifest.packages;
        if (!m_lastManifest.database.file.isEmpty())
            all.prepend(m_lastManifest.database);
        for (const auto& e : all) {
            const QFileInfo fi(m_installSource.repoDir
                               + QLatin1Char('/') + e.file);
            if (fi.isFile())
                bytes += qMin(fi.size(), e.size);
        }
        m_dlBytes = bytes;
        m_stepFraction =
            installer_safety::byteFraction(bytes, m_dlTotalBytes);
        if (m_lastPollMs > 0 && now > m_lastPollMs) {
            const double dt = (now - m_lastPollMs) / 1000.0;
            const double rate =
                double(qMax<qint64>(0, bytes - m_lastDlBytes)) / dt;
            m_byteRate = installer_safety::emaRate(
                m_byteRate, rate, 0.25);
        }
        m_lastDlBytes = bytes;
        m_statusDetail = tr("%1 of %2")
            .arg(installer_safety::humanBytes(bytes),
                 installer_safety::humanBytes(m_dlTotalBytes));
        if (m_byteRate > 0)
            m_statusDetail += QStringLiteral(" · ")
                + tr("%1/s").arg(
                      installer_safety::humanBytes(
                          qint64(m_byteRate)));
    } else if (kind == 3
               && !m_lastManifest.packages.isEmpty()) {
        m_stepFraction = installer_safety::byteFraction(
            m_verifiedFiles, m_lastManifest.packages.size());
        m_statusDetail = tr("%1 of %2 files")
            .arg(m_verifiedFiles)
            .arg(m_lastManifest.packages.size());
    }
    recomputeProgress();
    // Smoothed progress rate for the ETA, sampled every poll.
    // Step-boundary jumps are clamped so one boundary cannot
    // make the ETA collapse; a stalled phase decays the rate
    // (etaSeconds caps the display instead of climbing).
    if (m_lastPollMs > 0 && now > m_lastPollMs) {
        const double dt = (now - m_lastPollMs) / 1000.0;
        double sample = (m_progress - m_lastPollProgress) / dt;
        if (sample < 0) sample = 0;
        if (sample > 0.02) sample = 0.02;
        m_progressRate = installer_safety::emaRate(
            m_progressRate, sample, 0.08);
        ++m_rateSamples;
    }
    m_lastPollMs = now;
    m_lastPollProgress = m_progress;
    emit stateChanged();
}

// Split step output into lines, harvest progress signals, and
// keep machine spam (curl meter, 788 checksum-OK lines,
// pacstrap counters) out of the user log. Real errors stay.
void InstallerBackend::noteOutputLines(const QString& chunk,
                                       bool flush) {
    m_lineBuffer += chunk;
    QStringList lines = m_lineBuffer.split(QLatin1Char('\n'));
    if (flush) {
        m_lineBuffer.clear();
    } else {
        m_lineBuffer = lines.takeLast();
        // A progress bar without newlines must not grow forever.
        if (m_lineBuffer.size() > 8192)
            m_lineBuffer = m_lineBuffer.right(8192);
    }
    const int kind = (m_stepIndex < m_steps.size())
        ? m_steps[m_stepIndex].kind : 0;
    QStringList keep;
    for (QString line : lines) {
        line.remove(QLatin1Char('\r'));
        const QString t = line.trimmed();
        if (t.isEmpty()) continue;
        if (installer_safety::isCurlProgressLine(t)) continue;
        if (kind == 3 && installer_safety::isChecksumOkLine(t)) {
            ++m_verifiedFiles;
            continue;
        }
        int done = 0, total = 0;
        if (kind == 4
            && installer_safety::parseInstallCount(t, done, total)) {
            m_stepFraction =
                installer_safety::byteFraction(done, total);
            m_statusDetail = tr("%1 of %2 packages")
                .arg(done).arg(total);
            recomputeProgress();
            continue;
        }
        keep << t;
    }
    if (!keep.isEmpty()) appendLog(keep.join(QLatin1Char('\n')));
    else emit stateChanged();
}
QStringList InstallerBackend::stepLabels() const {
    // One row per phase, not per command, de-duplicated
    // globally: inserted manifest steps and later config steps
    // reuse labels non-consecutively, and consecutive-only
    // de-dup showed "Preparing installation files" /
    // "Configuring the system" twice (Dec 21 photo).
    QStringList labels;
    for (const Step& s : m_steps) labels << s.label;
    return installer_safety::phaseLabels(labels);
}
QString InstallerBackend::systemTimezone() const {
    const QString tz = QString::fromUtf8(QTimeZone::systemTimeZoneId());
    return tz.isEmpty() ? QStringLiteral("UTC") : tz;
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

bool InstallerBackend::passwordLayoutSensitive(
    const QString& password) const {
    return installer_safety::passwordLayoutSensitive(password);
}

QString InstallerBackend::verifyLogin(
    const QString& username) const {
    const QString root = QStringLiteral("/mnt");
    auto readTarget = [&root](const QString& path) {
        QFile f(root + path);
        return f.open(QIODevice::ReadOnly)
            ? QString::fromUtf8(f.readAll()) : QString();
    };
    auto targetFile = [&root](const QString& path) {
        return QFileInfo(root + path).isFile();
    };
    QStringList problems;
    const auto passwd = installer_safety::parsePasswdEntry(
        readTarget(QStringLiteral("/etc/passwd")), username);
    if (!passwd.found)
        problems << tr("account “%1” is missing").arg(username);
    else {
        if (passwd.uid < 1000)
            problems << tr("account id is not a user id");
        if (passwd.home != QStringLiteral("/home/") + username)
            problems << tr("home directory is not /home/%1")
                            .arg(username);
        if (passwd.shell.isEmpty()
            || !targetFile(passwd.shell))
            problems << tr("login shell %1 is missing")
                            .arg(passwd.shell);
        struct stat st {};
        const QByteArray homePath =
            (root + passwd.home).toUtf8();
        if (::stat(homePath.constData(), &st) != 0
            || !S_ISDIR(st.st_mode))
            problems << tr("home directory is missing");
        else {
            if (int(st.st_uid) != passwd.uid)
                problems << tr("home directory is not owned "
                               "by %1").arg(username);
            if (!(st.st_mode & S_IWUSR))
                problems << tr("home directory is not "
                               "writable by %1").arg(username);
        }
    }
    const qint64 todayDays =
        QDateTime::currentDateTimeUtc().toSecsSinceEpoch()
        / 86400;
    const auto shadow = installer_safety::parseShadowEntry(
        readTarget(QStringLiteral("/etc/shadow")), username,
        todayDays);
    if (!shadow.found)
        problems << tr("password entry is missing");
    else {
        if (shadow.status != QStringLiteral("P")
            || !shadow.hashPresent)
            problems << tr("password is not set (status %1)")
                            .arg(shadow.status);
        if (shadow.expired)
            problems << tr("account is expired");
        if (shadow.passwordExpired)
            problems << tr("password is expired");
    }
    // Symlink targets are absolute in the target system;
    // read the link itself, never resolve it on the live host.
    auto linkTarget = [&root](const QString& path) {
        return QFileInfo(root + path).symLinkTarget();
    };
    if (!installer_safety::symlinkTargetEndsWith(
            linkTarget(QStringLiteral(
                "/etc/systemd/system/display-manager.service")),
            QStringLiteral("sddm.service")))
        problems << tr("login screen service is not enabled");
    if (!installer_safety::symlinkTargetEndsWith(
            linkTarget(QStringLiteral(
                "/etc/systemd/system/default.target")),
            QStringLiteral("graphical.target")))
        problems << tr("default target is not graphical");
    if (!installer_safety::sddmGlassConfOk(readTarget(
            QStringLiteral("/etc/sddm.conf.d/glass.conf"))))
        problems << tr("login screen configuration is wrong");
    if (!readTarget(QStringLiteral(
             "/etc/sddm.conf.d/vision-theme.conf"))
             .contains(QStringLiteral("Current=vision")))
        problems << tr("login screen theme is not selected");
    if (!targetFile(QStringLiteral(
            "/usr/share/sddm/themes/vision/Main.qml"))
        || !targetFile(QStringLiteral(
               "/usr/share/sddm/themes/vision/"
               "metadata.desktop")))
        problems << tr("login screen theme files are missing");
    if (!targetFile(QStringLiteral(
            "/usr/share/wayland-sessions/glass.desktop")))
        problems << tr("desktop session file is missing");
    if (!targetFile(QStringLiteral(
            "/etc/systemd/system/"
            "glass-greeter-fallback.service"))
        || !targetFile(QStringLiteral(
               "/etc/systemd/system/sddm.service.d/"
               "vision-fallback.conf")))
        problems << tr("login screen fallback is missing");
    if (!readTarget(QStringLiteral("/etc/vconsole.conf"))
             .contains(QStringLiteral("KEYMAP="))
        || !readTarget(QStringLiteral(
               "/etc/X11/xorg.conf.d/00-keyboard.conf"))
                .contains(QStringLiteral("XkbLayout")))
        problems << tr("keyboard layout is not configured "
                       "for sign-in");
    return problems.join(QStringLiteral("; "));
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
    m_disksError.clear();
    const ProtectedDisks prot = protectedDisks();
    // Trusted lsblk only, and every failure is a surfaced
    // disksError with an empty list -- never a silent empty
    // list that reads as "no disks" (backend batch59). The
    // list is cleared first, so a failed refresh can never
    // leave a stale disk selectable for erase.
    const QString exe = trustedExe(QStringLiteral("lsblk"));
    QProcess p;
    bool started = false, timedOut = false;
    QByteArray output;
    if (!exe.isEmpty()) {
        p.setProcessEnvironment(trustedToolEnv(exe));
        p.start(exe,
                {"-J", "-b", "-o",
                 "NAME,PATH,SIZE,MODEL,TYPE,RM,RO,TRAN,SERIAL,FSTYPE,MOUNTPOINTS,LABEL,PARTLABEL"});
        started = p.waitForStarted(3000);
        if (!started) {
            if (p.error() != QProcess::FailedToStart) {
                p.kill();
                p.waitForFinished(1000);
            }
        } else if (!p.waitForFinished(5000)) {
            timedOut = true;
            p.kill();
            p.waitForFinished(1000);
        } else {
            output = p.readAllStandardOutput();
        }
    }
    const QString errKey = installer_safety::lsblkDisksError(
        !exe.isEmpty(), started, timedOut,
        started && !timedOut
            && p.exitStatus() != QProcess::NormalExit,
        started && !timedOut ? p.exitCode() : 0, output);
    if (!errKey.isEmpty()) {
        const QString detail = installer_safety::cleanIdentityField(
            QString::fromUtf8(p.readAllStandardError())
                .section(QLatin1Char('\n'), 0, 0),
            160);
        m_disksError =
            errKey == QStringLiteral("missing")
                ? tr("Could not read disks: lsblk is not available "
                     "on this system. Restart from the install "
                     "media and try again.")
            : errKey == QStringLiteral("start")
                ? tr("Could not read disks: lsblk could not start "
                     "(%1).").arg(p.errorString())
            : errKey == QStringLiteral("timeout")
                ? tr("Could not read disks: lsblk did not answer "
                     "in time. Try Refresh.")
            : errKey == QStringLiteral("crash")
                ? tr("Could not read disks: lsblk crashed. "
                     "Try Refresh.")
            : errKey == QStringLiteral("exit")
                ? tr("Could not read disks: lsblk failed "
                     "(exit %1%2). Try Refresh.")
                      .arg(p.exitCode())
                      .arg(detail.isEmpty()
                               ? QString()
                               : QStringLiteral(": ") + detail)
                : tr("Could not read disks: lsblk returned "
                     "unreadable disk data. Try Refresh.");
        appendLog(m_disksError);
        emit disksChanged();
        return;
    }
    const QJsonArray devs = QJsonDocument::fromJson(output)
                                .object().value("blockdevices").toArray();
    for (const QJsonValue& v : devs) {
        const QJsonObject o = v.toObject();
        // zram/ram/loop are TYPE=disk in lsblk but are not
        // disks: never list them (zram0 showed as a Protected
        // 4 GB target in Pratik's VMware, Dec 20).
        if (!installer_safety::isListableDisk(
                o.value("type").toString(),
                o.value("name").toString()))
            continue;
        const QString path = o.value("path").toString();
        const qint64 size = o.value("size").toVariant().toLongLong();
        bool mountedAtMnt = false;
        std::function<void(const QJsonObject&)> scanMounts =
            [&](const QJsonObject& node) {
                for (const QJsonValue& mv
                     : node.value("mountpoints").toArray())
                    if (installer_safety::isMntMount(mv.toString()))
                        mountedAtMnt = true;
                for (const QJsonValue& cv
                     : node.value("children").toArray())
                    scanMounts(cv.toObject());
            };
        scanMounts(o);
        installer_safety::ProtectedFacts protFacts;
        for (const QString& d : prot.disks)
            protFacts.disks.insert(d.section(QLatin1Char('/'), -1));
        const QString reason = installer_safety::diskRefusalReason(
            path, protFacts);
        const QString refusal =
            reason == QStringLiteral("live")
                ? tr("This is the live install medium — it cannot be erased")
                : QString();
        QVariantMap d;
        d["path"] = path;
        d["model"] = o.value("model").toString().trimmed().isEmpty()
                         ? tr("Unknown disk") : o.value("model").toString().trimmed();
        d["sizeText"] = humanSize(size);
        d["transport"] = o.value("tran").toString().toUpper();
        d["serial"] = installer_safety::cleanIdentityField(
            o.value("serial").toString(), 64);
        // Identity line: model+size+path (+transport/serial when
        // reported). Row, summary and erase sheet show it.
        d["identityText"] = installer_safety::diskIdentityText(
            d["model"].toString(), d["sizeText"].toString(), path,
            d["transport"].toString(), d["serial"].toString());
        d["removable"] = o.value("rm").toBool();
        d["refusal"] = refusal;
        d["selectable"] = refusal.isEmpty();
        // Internal (not shown): this disk backs the /mnt tree, so
        // a disk operation must unmount it before touching it.
        d["mntMounted"] = mountedAtMnt;
        d["sizeBytes"] = double(size);
        QVariantList parts;
        for (const QJsonValue& cv : o.value("children").toArray()) {
            const QJsonObject c = cv.toObject();
            if (c.value("type").toString() != "part") continue;
            QVariantMap pm;
            pm["path"] = c.value("path").toString();
            // No label: "Partition 2", never the raw device
            // name (vdc1 / nvme0n1p2) in the UI.
            // Filesystem label first, GPT partition label
            // second ("Windows" / "EFI system partition"):
            // either one is how a person recognises what is
            // about to be erased.
            pm["label"] = installer_safety::cleanIdentityField(
                c.value("label").toString());
            pm["partLabel"] = installer_safety::cleanIdentityField(
                c.value("partlabel").toString());
            pm["name"] = !pm["label"].toString().isEmpty()
                             ? pm["label"].toString()
                             : !pm["partLabel"].toString().isEmpty()
                             ? pm["partLabel"].toString()
                             : tr("Partition %1").arg(parts.size() + 1);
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
            pm["protected"] = prot.disks.contains(path);
            parts.append(pm);
        }
        d["partitions"] = parts;
        // Existing contents, named, for summary + erase sheet:
        // label, format, size and partition path per partition.
        QStringList contents;
        for (const QVariant& pv : parts) {
            const QVariantMap pm = pv.toMap();
            QString desc = tr("“%1” (%2, %3, %4)")
                               .arg(pm["name"].toString(),
                                    pm["formatText"].toString(),
                                    pm["sizeText"].toString(),
                                    pm["path"].toString());
            const QString fsLabel = pm["label"].toString();
            const QString gptLabel = pm["partLabel"].toString();
            if (!fsLabel.isEmpty() && !gptLabel.isEmpty()
                && fsLabel != gptLabel)
                desc += tr(", partition label “%1”").arg(gptLabel);
            contents << desc;
        }
        d["contentsText"] =
            installer_safety::existingContentsText(contents);
        m_disks.append(d);
    }
    refreshInstalledDetection(); // also emits disksChanged
}

QString InstallerBackend::diskRefusal(const QString& diskPath) const {
    if (!diskPath.startsWith("/dev/") || diskPath.contains(".."))
        return tr("That is not a disk you can install on.");
    for (const QVariant& v : m_disks) {
        const QVariantMap d = v.toMap();
        if (d["path"].toString() == diskPath)
            return d["refusal"].toString();
    }
    // A failed lsblk refresh is the real reason the disk is
    // not listed -- say that, not a bare "not found".
    if (!m_disksError.isEmpty()) return m_disksError;
    return tr("Disk not found — refresh and try again.");
}

bool InstallerBackend::diskMntMounted(const QString& diskPath) const {
    for (const QVariant& v : m_disks) {
        const QVariantMap d = v.toMap();
        if (d["path"].toString() == diskPath)
            return d["mntMounted"].toBool();
    }
    return false;
}

void InstallerBackend::prependMntUnmount(const QString& diskPath) {
    // Before any destructive step, detach everything of the
    // TARGET disk that a previous attempt or an automounter
    // left attached: the /mnt target tree, stale VISION_*
    // automounts, the ESP systemd-gpt-auto mounted at /efi
    // (or /boot), any other mount whose backing disk is the
    // target, and active swap on the target. Never the live
    // medium (/run/archiso/*), never / itself, never another
    // disk's mounts.
    const QString target =
        diskPath.section(QLatin1Char('/'), -1);
    const BlockGraph g = blockGraph();
    auto backsTarget = [&](const QString& source) {
        if (!source.startsWith(QStringLiteral("/dev/")))
            return false;
        const QString name = canonicalDeviceName(source);
        if (name.isEmpty()) return false;
        return installer_safety::backingDisks(
                   name, g.slaves, g.partitionParent)
            .disks.contains(target);
    };
    QStringList unmount;
    QFile mounts(QStringLiteral("/proc/mounts"));
    if (mounts.open(QIODevice::ReadOnly)) {
        for (const QByteArray& line : mounts.readAll().split('\n')) {
            const QList<QByteArray> f = line.split(' ');
            if (f.size() < 2) continue;
            const QString source = QString::fromUtf8(f[0]);
            const QString mp = QString::fromUtf8(f[1])
                                   .replace(QStringLiteral("\\040"),
                                            QStringLiteral(" "));
            if (mp == QStringLiteral("/")
                || mp.startsWith(QStringLiteral("/run/archiso")))
                continue;
            if (installer_safety::isMntMount(mp)
                || installer_safety::isStaleVisionMount(mp)
                || backsTarget(source)) {
                // /mnt itself covers its whole tree via -R;
                // nested target mounts elsewhere go deepest
                // first (sorted below).
                if (!unmount.contains(mp)) unmount << mp;
            }
        }
    }
    // /mnt -R subsumes /mnt/* entries.
    if (unmount.contains(QStringLiteral("/mnt")))
        unmount.removeIf([](const QString& mp) {
            return mp.startsWith(QStringLiteral("/mnt/"));
        });
    std::sort(unmount.begin(), unmount.end(),
              [](const QString& a, const QString& b) {
                  return a.size() > b.size();
              });
    QList<Step> pre;
    auto addPre = [&pre](const QStringList& argv) {
        Step st;
        st.label = tr("Unmounting previous attempt");
        st.argv = argv;
        pre << st;
    };
    // Active swap on the target (stale swap partition
    // auto-activated on live boot): swapoff that area only,
    // never zram or another disk's swap.
    QFile swaps(QStringLiteral("/proc/swaps"));
    if (swaps.open(QIODevice::ReadOnly)) {
        const QList<QByteArray> lines = swaps.readAll().split('\n');
        for (int i = 1; i < lines.size(); ++i) {
            const QList<QByteArray> f = lines[i].split('\t');
            if (f.isEmpty()) continue;
            const QString source =
                QString::fromUtf8(f[0].trimmed());
            if (backsTarget(source))
                addPre({QStringLiteral("swapoff"), source});
        }
    }
    for (const QString& mp : unmount)
        addPre({QStringLiteral("umount"), QStringLiteral("-R"), mp});
    m_steps = pre + m_steps;
}

QStringList InstallerBackend::planFor(const QString& diskPath,
                                      const QString& username) const {
    // diskPath carries the full disk identity from the UI
    // (model, size, /dev path, transport, serial — batch22
    // P1-1), so the plan names the exact physical disk.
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

installer_safety::InstallSource
InstallerBackend::resolveInstallSource() {
    using namespace installer_safety;
    // Primary process (Pratik, Dec 21): fetch the dependency
    // manifest fresh from GitHub at install start and install
    // exactly what it lists. No package name, filename or
    // version is hardcoded in this installer.
    InstallSource out;
    out.kind = InstallSourceKind::Manifest;
    out.repoDir =
        QStringLiteral("/var/cache/glass-installer/install-repo");
    out.manifestUrl = QStringLiteral(
        "https://gutsofpratik.github.io/Vision-OS/x86_64/"
        "install-dependencies.json");
    const QProcessEnvironment env =
        QProcessEnvironment::systemEnvironment();
    const bool harness =
        env.value(QStringLiteral("GLASS_INSTALLER_TEST_HARNESS"))
        == QStringLiteral("1");
    if (harness) {
        const QString testUrl = env.value(
            QStringLiteral("GLASS_INSTALLER_MANIFEST_URL"));
        if (!testUrl.isEmpty()) out.manifestUrl = testUrl;
    }
    // Offline fallback only: a complete install repo carried
    // on the ISO/live medium (same manifest layout). Used
    // only if the manifest cannot be fetched; verified here
    // (manifest parses, every file present at exact size) and
    // checksum-verified as a step before the disk is touched.
    m_localRepoDir.clear();
    m_localManifest = InstallManifest{};
    QStringList localDirs;
    if (harness) {
        const QString testDir = env.value(
            QStringLiteral("GLASS_INSTALLER_INSTALL_REPO"));
        if (!testDir.isEmpty()) localDirs << testDir;
    }
    localDirs << QStringLiteral(
                     "/run/archiso/bootmnt/glassos/install-repo/x86_64")
              << QStringLiteral(
                     "/usr/share/glass-installer/install-repo/x86_64");
    for (const QString& dir : localDirs) {
        QFile mf(dir + QStringLiteral("/install-dependencies.json"));
        if (!mf.open(QIODevice::ReadOnly)) continue;
        const InstallManifest manifest =
            parseInstallManifest(mf.readAll());
        if (!manifest.error.isEmpty()) continue;
        bool complete = true;
        QList<InstallManifestEntry> all = manifest.packages;
        if (!manifest.database.file.isEmpty())
            all.prepend(manifest.database);
        for (const InstallManifestEntry& e : all) {
            const QFileInfo fi(dir + QLatin1Char('/') + e.file);
            if (!fi.isFile() || fi.size() != e.size) {
                complete = false;
                break;
            }
        }
        if (!complete) continue;
        m_localRepoDir = dir;
        m_localManifest = manifest;
        break;
    }
    return out;
}

QList<InstallerBackend::Step> InstallerBackend::buildSteps(
    const QString& disk, const QString& fullName, const QString& username,
    const QString& password, const QString& timezone,
    const QString& language, const QString& hint,
    const QString& avatarColor, const QString& keyboard) const {
    // Universal layout (safety.h): 1 bios_grub, 2 ESP, 3 root,
    // bootable under BIOS and UEFI alike (Pratik, Dec 21).
    const QString esp = partPath(disk, installer_safety::kEspPart),
                  root = partPath(disk, installer_safety::kRootPart);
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
                    const QString& stdinData = {}, double weight = 1,
                    bool destructive = false) {
        Step st; st.label = label; st.argv = argv;
        st.stdinData = stdinData; st.weight = weight;
        st.destructive = destructive; s << st;
    };
    auto fileStep = [&add](const QString& label, const QString& mode,
                           const QString& path, const QString& content) {
        add(label, {"install", "-Dm" + mode, "/dev/stdin", path}, content);
    };
    // Dependency manifest first, BEFORE any destructive step
    // (Pratik, Dec 21): fetch the list fresh from GitHub, then
    // download + checksum-verify exactly what it says, and only
    // then erase. A generation flip re-fetches and resumes
    // (runNextStep); the disk is untouched until every file is
    // verified. Local ISO repo is offline fallback only.
    {
        Step st;
        st.label = tr("Preparing installation files");
        st.argv = {"mkdir", "-p",
                   "/var/cache/glass-installer/install-repo",
                   "/run/glass-installer"};
        s << st;
        Step fetch;
        fetch.label = tr("Preparing installation files");
        fetch.argv = {"curl", "-q", "-fsSL", "--proto", "=https",
                      "--proto-redir", "=https", "--retry", "3",
                      "--retry-all-errors", "--retry-delay", "3",
                      "--connect-timeout", "10", "-o",
                      "/var/cache/glass-installer/install-dependencies.json",
                      m_installSource.manifestUrl};
        fetch.kind = 1; // fetch manifest, handled dynamically
        fetch.weight = 2;
        s << fetch;
    }
    add(tr("Erasing disk"), {"wipefs", "-a", disk}, {}, 1, true);
    add(tr("Preparing the disk"),
        installer_safety::sgdiskLayoutArgs(disk), {}, 1, true);
    add(tr("Preparing the disk"),
        {"mkfs.fat", "-F", "32", "-n", "VISION_EFI", esp}, {}, 4, true);
    add(tr("Preparing the disk"),
        {"mkfs.btrfs", "-f", "-L", "VISION_ROOT", root}, {}, 4, true);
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
    // pacstrap ONLY from the local repo the manifest filled
    // (-C file://-only config), targets exactly as the fetched
    // manifest lists them (planManifestSteps fills them in;
    // zero hardcoded package names here). No pacman -Sy, no
    // rolling mirrors/generation repo: that race 404'd
    // Pratik's install at 18% (Dec 20/21). The rolling repo is
    // for post-install updates only (target pacman.conf
    // below). NO -K: copying the host keyring carries the Arch
    // keys into the target.
    {
        // kind 4: "(n/788) installing" lines drive intra-step
        // progress so this long phase cannot freeze the percent
        // either. Weight rebalanced with download (35): the two
        // long phases carry the bar, quick config steps do not.
        Step st;
        st.label = tr("Installing Vision OS (this takes a while)");
        st.argv = {"pacstrap", "-C",
                   "/run/glass-installer/pacman-install.conf",
                   "/mnt"};
        st.kind = 4;
        st.weight = 40;
        s << st;
    }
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
    const QString confLabel = tr("Configuring the system");
    fileStep(confLabel, "644", "/mnt/etc/pacman.conf",
             installer_safety::targetPacmanConf(liveConf));
    add(confLabel, {"install", "-Dm644", "/etc/pacman.d/mirrorlist",
                    "/mnt/etc/pacman.d/mirrorlist"});
    add(confLabel, {"install", "-Dm644", "/etc/snapper/configs/root",
                    "/mnt/etc/snapper/configs/root"});
    add(confLabel, {"install", "-Dm644", "/etc/conf.d/snapper",
                    "/mnt/etc/conf.d/snapper"});
    // Installed Btrfs system gets snapshot hooks ON; live session
    // ships them OFF so pacman updates are never blocked there.
    fileStep(confLabel, "644", "/mnt/etc/snap-pac.ini",
             QStringLiteral("[root]\nsnapshot = True\n"
                            "cleanup_algorithm = number\n"
                            "important_packages = [\"linux\", \"linux-lts\", "
                            "\"systemd\", \"glibc\", \"pacman\", \"snapper\", "
                            "\"kwin\", \"sddm\"]\n"));
    // NO session/config copies from the live ISO here. The
    // glass-shell package owns all of it: kwinrc/kwinrulesrc/
    // kdeglobals/kscreenlockerrc/mimeapps.list + gtk settings at
    // their real /etc/xdg paths (backup= files), and the session
    // launcher, supervisor, glass.desktop, session target and
    // portals conf staged under /usr/share/glassos/defaults and
    // placed by its .install scriptlet, which pacstrap runs in
    // the target. Copying the live ISO's (older) versions over
    // them downgraded the supervisor on first boot and turned
    // every later package update of the backup= files into a
    // .pacnew that never applied (Dec 20 audit). The
    // verification steps at the end prove the package placed
    // them instead.
    fileStep(confLabel, "644", "/mnt/etc/sddm.conf.d/glass.conf",
             // No autologin user on the installed system;
             // Relogin=false pinned anyway so a later
             // autologin drop-in cannot make logout bounce
             // back to the desktop instead of the greeter.
             // CompositorCommand absolute: the root SDDM
             // daemon must never PATH-resolve the greeter
             // compositor (batch70, mirrors live profile).
             // env -u KWIN_COMPOSE (gen737): QPainter
             // compositing segfaults KWin 6.8.4 on DRM;
             // scrub any inherited compose override.
             QStringLiteral("[Autologin]\nRelogin=false\n\n"
                            "[General]\nDisplayServer=wayland\n"
                            "GreeterEnvironment=QT_WAYLAND_SHELL_INTEGRATION=layer-shell,QT_QUICK_BACKEND=software\n\n"
                            "[Wayland]\nCompositorCommand=/usr/bin/env -u KWIN_COMPOSE "
                            "/usr/bin/kwin_wayland "
                            "--drm --no-lockscreen --no-global-shortcuts --locale1\n"));
    // Greeter failure must never be a silent blank screen
    // (Pratik, Dec 21 20:01 IST: installed system booted,
    // lock screen never appeared, only Ctrl+Alt+F3 worked).
    // If sddm fails, say so on tty1 and offer a text login
    // there instead of leaving a black display.
    fileStep(confLabel, "644",
             "/mnt/etc/systemd/system/"
             "glass-greeter-fallback.service",
             QStringLiteral(
                 "[Unit]\n"
                 "Description=Vision: login screen fallback\n"
                 "After=sddm.service\n\n"
                 "[Service]\nType=oneshot\n"
                 "ExecStart=/bin/sh -c \"printf '\\\\nVision "
                 "login screen could not start. Sign in "
                 "below, then run: systemctl status sddm"
                 "\\\\n' > /dev/tty1; /usr/bin/systemctl "
                 "start getty@tty1.service\"\n"));
    fileStep(confLabel, "644",
             "/mnt/etc/systemd/system/sddm.service.d/"
             "vision-fallback.conf",
             QStringLiteral(
                 "[Unit]\n"
                 "OnFailure=glass-greeter-fallback.service\n"));
    add(confLabel, {"mkdir", "-p", "/mnt/.snapshots"});
    add(confLabel, {"chmod", "750", "/mnt/.snapshots"});
    const QString sysLabel = tr("Configuring the system");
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
    fileStep(sysLabel, "644", "/mnt/etc/hosts",
             QStringLiteral("127.0.0.1 localhost\n"
                            "::1 localhost\n"
                            "127.0.1.1 vision.localdomain vision\n"));
    fileStep(sysLabel, "644",
             "/mnt/etc/systemd/zram-generator.conf",
             QStringLiteral("[zram0]\n"
                            "zram-size = min(ram / 2, 8192)\n"
                            "compression-algorithm = zstd\n"));
    // NO autodetect: it bakes in only the hardware visible from
    // the live session, so a VM storage/GPU controller change
    // (or installing from a different machine than the target)
    // can leave the installed initramfs without the driver it
    // needs to find root or light the display -- silent black
    // first boot (Pratik, Dec 21 20:00 IST). Generic image,
    // ESP is 1GiB, size is not a constraint.
    // plymouth hook before block/filesystems: the splash
    // (logo slot + progress bar, no text lines) must be up
    // before root mounts. Theme files ship in glass-shell
    // (pacstrap closure); plymouthd.conf selects the theme
    // and must land BEFORE mkinitcpio embeds it.
    fileStep(sysLabel, "644", "/mnt/etc/plymouth/plymouthd.conf",
             QStringLiteral("[Daemon]\nTheme=vision\n"
                            "ShowDelay=0\n"));
    fileStep(sysLabel, "644", "/mnt/etc/mkinitcpio.conf.d/vision.conf",
             QStringLiteral("HOOKS=(base systemd microcode "
                            "modconf kms keyboard sd-vconsole "
                            "plymouth block filesystems fsck)\n"));
    add(sysLabel, {"arch-chroot", "/mnt", "mkinitcpio", "-P"}, {}, 6);
    // Automatic system updates ON by default in the installed
    // system (Pratik, Dec 21 19:52 IST: "system update bhi
    // daal do taki khudse update hojaye"). The Settings
    // toggles only created these units when a user flipped
    // them, so a fresh install never updated itself. Same
    // unit names Settings manages
    // (glass-update-install / glass-update-check), so the
    // toggles read the true state and can turn them off.
    // The install units ship in the glass-shell package
    // (/usr/lib/systemd/system, script-backed
    // glass-auto-update); writing raw-pacman /etc copies
    // here shadowed them and held db.lck invisibly,
    // blocking manual updates (Pratik VM Dec 21 23:10 IST).
    // Only the enable symlink is created below. Snapshot is
    // best-effort inside the script, never a blocker
    // (Dec 20); no Confirm step anywhere.
    fileStep(sysLabel, "644",
             "/mnt/etc/systemd/user/glass-update-check.service",
             QStringLiteral(
                 "[Unit]\n"
                 "Description=Vision: check for system "
                 "updates\n\n"
                 "[Service]\nType=oneshot\n"
                 "Environment=PATH=/usr/local/sbin:"
                 "/usr/local/bin:/usr/sbin:/usr/bin:/sbin:/bin\n"
                 "ExecStartPre=/bin/mkdir -p %h/.cache\n"
                 "ExecStart=/bin/sh -c \"/usr/bin/checkupdates "
                 "> %h/.cache/glass-updates.txt 2>/dev/null; "
                 "true\"\n"));
    fileStep(sysLabel, "644",
             "/mnt/etc/systemd/user/glass-update-check.timer",
             QStringLiteral(
                 "[Unit]\n"
                 "Description=Vision: daily update check\n\n"
                 "[Timer]\nOnCalendar=daily\nPersistent=true\n\n"
                 "[Install]\nWantedBy=timers.target\n"));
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
         "snapper-timeline.timer", "snapper-cleanup.timer",
         "glass-update-install.timer",
         "glass-pacman-lock-cleanup.service",
         "cpupower", "vmtoolsd", "qemu-guest-agent"});
    // First boot must land on the login screen, not a text
    // console: graphical target is the default, explicitly.
    add(sysLabel, {"arch-chroot", "/mnt", "systemctl",
                   "set-default", "graphical.target"});
    // Daily update check for every account (global user unit).
    add(sysLabel,
        {"arch-chroot", "/mnt", "systemctl", "--global",
         "enable", "glass-update-check.timer"});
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
    // NO "input" group (security batch29 P2): membership is a
    // persistent /dev/input/event* read grant -- any process of
    // the user can keylog every keyboard, locked or not, on any
    // seat. It was never what makes keyboard/mouse work: KWin
    // gets devices from logind as session controller, and the
    // shell's evdev readers (Caps LED, fn/Control, idle) open
    // the same nodes through logind's seat ACL (uaccess) while
    // this session is the active seat -- and every one of them
    // already degrades honestly without a readable device
    // (sysfs LED first, logind IdleHint, fn rows never fire).
    add(tr("Creating your account"),
        {"arch-chroot", "/mnt", "useradd", "-m", "-G",
         "wheel,render,video", "-c",
         gecos.isEmpty() ? username : gecos, username});
    // Store works in --user scope: register Flathub for the new
    // account (a system remote alone is invisible to it). Offline
    // install must not fail here — remote-add only writes config,
    // no network needed.
    {
        // Non-fatal: a failed remote-add (no session bus in the
        // chroot) must not fail the whole install at the end --
        // Store reports the missing remote honestly and Sources
        // can re-add it. Fallback logs via the step output.
        Step st; st.label = tr("Setting up app sources");
        st.argv = {"arch-chroot", "/mnt", "runuser", "-u", username,
                   "--", "env", "HOME=/home/" + username, "flatpak",
                   "remote-add", "--user", "--if-not-exists", "flathub",
                   "https://dl.flathub.org/repo/flathub.flatpakrepo"};
        st.fallbackArgv = {"true"};
        s << st;
    }
    // Password via stdin only, never argv/log. Newlines are
    // rejected up front (safety.h): chpasswd reads user:password
    // lines, so an embedded newline could set root's password.
    add(tr("Setting password"),
        {"arch-chroot", "/mnt", "chpasswd"},
        username + ":" + password + "\n");
    const QString bootLabel = tr("Making the disk startable");
    // BOTH bootloaders, every install (safety.h universal
    // layout): systemd-boot on the ESP for UEFI, GRUB i386-pc
    // in the MBR + bios_grub for BIOS. Pratik's BIOS VM got
    // only the UEFI half and booted to PXE "Operating System
    // not found" (Dec 21 19:58 IST). Firmware the user boots
    // the ISO with must not decide whether the disk boots.
    {
        // bootctl install writes EFI variables; booted via BIOS
        // or without writable efivars that fails. --no-variables
        // still installs systemd-boot to the ESP fallback path
        // (EFI/BOOT/BOOTX64.EFI), so retry with it.
        Step st; st.label = bootLabel;
        st.argv = {"arch-chroot", "/mnt", "bootctl", "install"};
        st.fallbackArgv = {"arch-chroot", "/mnt", "bootctl",
                           "install", "--no-variables"};
        st.weight = 3;
        s << st;
    }
    add(bootLabel, {"mkdir", "-p", "/mnt/boot/loader/entries",
                    "/mnt/boot/grub"});
    // Hidden menu + splash boot (safety.h loaderConf /
    // kernelCmdline): timeout 0, editor no, console-mode
    // keep; normal entry quiet+splash, Recovery verbose.
    fileStep(bootLabel, "644", "/mnt/boot/loader/loader.conf",
             installer_safety::loaderConf());
    // root=PARTLABEL (the sgdisk name above) instead of a blkid
    // UUID lookup: no shell command substitution, and the entry
    // stays correct if the filesystem is ever recreated.
    // Entries + grub.cfg share safety.h kernelCmdline.
    fileStep(bootLabel, "644", "/mnt/boot/loader/entries/vision.conf",
             installer_safety::systemdBootEntry(false));
    fileStep(bootLabel, "644",
             "/mnt/boot/loader/entries/vision-recovery.conf",
             installer_safety::systemdBootEntry(true));
    fileStep(bootLabel, "644", "/mnt/boot/grub/grub.cfg",
             installer_safety::grubCfg());
    // GRUB BIOS: boot.img into the MBR, core.img into the
    // bios_grub partition, modules+config on the ESP (/boot).
    // --modules embeds part_gpt/fat so core.img can read the
    // ESP before loading the rest from /boot/grub/i386-pc.
    add(bootLabel,
        {"arch-chroot", "/mnt", "grub-install",
         "--target=i386-pc", "--boot-directory=/boot",
         "--modules=part_gpt fat normal linux echo", disk},
        {}, 3);
    // Firmware must prefer the installed disk over the still-
    // attached install media (Pratik, Dec 21 19:54 IST:
    // restart booted the ISO again, "same old installer").
    // Create a "Vision" EFI entry for the target ESP, then
    // (kind 5) set BootNext + BootOrder head to it. Both are
    // non-fatal: a VM without writable efivars still installs,
    // and the Done screen tells the user to remove the media.
    {
        Step st; st.label = bootLabel;
        st.argv = {"efibootmgr", "--create", "--disk", disk,
                   "--part",
                   QString::number(installer_safety::kEspPart), "--label", "Vision",
                   "--loader", "\\EFI\\BOOT\\BOOTX64.EFI"};
        st.fallbackArgv = {"true"};
        s << st;
        Step next; next.label = bootLabel;
        next.argv = {"efibootmgr", "-v"};
        next.kind = 5; // parse + BootNext/BootOrder, non-fatal
        s << next;
    }
    {
        // Session + keyboard are NOT optional personalisation:
        // the greeter reads the system keymap (--locale1 ->
        // 00-keyboard.conf) and the TTY reads vconsole, so a
        // password typed in the installer must produce the
        // same characters at sign-in. Always write them.
        const auto layout =
            installer_safety::keyboardLayoutFor(keyboard);
        const QString persLabel = tr("Personalising your account");
        fileStep(persLabel, "644",
                 "/mnt/var/lib/AccountsService/users/" + username,
                 QStringLiteral("[User]\nSession=glass\n"));
        fileStep(persLabel, "644", "/mnt/etc/vconsole.conf",
                 "KEYMAP=" + layout.vconsole + "\n");
        fileStep(persLabel, "644",
                 "/mnt/etc/X11/xorg.conf.d/00-keyboard.conf",
                 QStringLiteral(
                     "Section \"InputClass\"\n"
                     "    Identifier \"system-keyboard\"\n"
                     "    MatchIsKeyboard \"on\"\n"
                     "    Option \"XkbLayout\" \"")
                     + layout.xkbLayout
                     + QStringLiteral("\"\nEndSection\n"));
        if (!avatarColor.isEmpty()) {
            fileStep(persLabel, "644",
                     "/mnt/home/" + username + "/.vision-avatar",
                     avatar);
            // arch-chroot, NEVER host-side chown: the new
            // account exists only in the target, not on the
            // live system (live user is "glass"), so host
            // `chown <newuser>` failed with "invalid user"
            // and killed the install before bootctl ever ran
            // -- no bootloader, ~93% (Pratik, Dec 20).
            add(persLabel, {"arch-chroot", "/mnt", "chown",
                            username + ":" + username,
                            "/home/" + username
                                + "/.vision-avatar"});
        }
        if (!hint.isEmpty()) {
            fileStep(tr("Saving password hint"), "600",
                     "/mnt/home/" + username + "/.vision-hint",
                     hint + "\n");
            add(tr("Saving password hint"),
                {"arch-chroot", "/mnt", "chown",
                 username + ":" + username,
                 "/home/" + username + "/.vision-hint"});
        }
    }
    // Honest post-install verification: several steps above
    // can "succeed" while doing nothing (sed exits 0 on no
    // match, genfstab can write an empty file, a scriptlet can
    // be skipped). Prove the installed system is bootable and
    // updatable before calling it done; the failing argv is
    // named in the error (runNextStep).
    const QString verifyLabel = tr("Verifying the installation");
    add(verifyLabel, {"grep", "-q", "^%wheel ALL=(ALL:ALL) ALL",
                      "/mnt/etc/sudoers"});
    add(verifyLabel, {"grep", "-q", "^LANG=" + locale,
                      "/mnt/etc/locale.conf"});
    add(verifyLabel, {"grep", "-q", "^" + localeBase,
                      "/mnt/etc/locale.gen"});
    add(verifyLabel, {"test", "-s", "/mnt/etc/fstab"});
    add(verifyLabel, {"grep", "-qE", "[[:space:]]/[[:space:]]",
                      "/mnt/etc/fstab"});
    add(verifyLabel, {"grep", "-qE", "[[:space:]]/boot[[:space:]]",
                      "/mnt/etc/fstab"});
    add(verifyLabel, {"test", "-f",
                      "/mnt/boot/EFI/BOOT/BOOTX64.EFI"});
    add(verifyLabel, {"test", "-f", "/mnt/boot/vmlinuz-linux"});
    add(verifyLabel,
        {"test", "-f", "/mnt/boot/initramfs-linux.img"});
    add(verifyLabel,
        {"test", "-f", "/mnt/boot/initramfs-linux-fallback.img"});
    add(verifyLabel, {"grep", "-q", "root=PARTLABEL=VISION_ROOT",
                      "/mnt/boot/loader/entries/vision.conf"});
    add(verifyLabel, {"grep", "-q", "root=PARTLABEL=VISION_ROOT",
                      "/mnt/boot/loader/entries/vision-recovery.conf"});
    // BIOS half, verified as loudly as the UEFI half: GRUB
    // config wired to the same root, bios_grub + ESP partition
    // types on disk, and real GRUB boot code in the MBR (a
    // protective MBR alone is the unbootable state Pratik hit).
    add(verifyLabel, {"grep", "-q", "root=PARTLABEL=VISION_ROOT",
                      "/mnt/boot/grub/grub.cfg"});
    add(verifyLabel, {"grep", "-q", "initramfs-linux-fallback",
                      "/mnt/boot/grub/grub.cfg"});
    add(verifyLabel, {"test", "-f",
                      "/mnt/boot/grub/i386-pc/core.img"});
    // Partition-type proof, argv-only: lsblk stdout to a file
    // (Step::stdoutPath), grep the file. No shell anywhere.
    {
        Step st; st.label = verifyLabel;
        st.argv = {"lsblk", "-no", "PARTTYPE",
                   partPath(disk, installer_safety::kBiosGrubPart)};
        st.stdoutPath =
            QStringLiteral("/run/glass-installer/bios-parttype");
        s << st;
        Step st2; st2.label = verifyLabel;
        st2.argv = {"lsblk", "-no", "PARTTYPE", esp};
        st2.stdoutPath =
            QStringLiteral("/run/glass-installer/esp-parttype");
        s << st2;
        Step st3; st3.label = verifyLabel;
        st3.argv = {"dd", "if=" + disk, "bs=512", "count=1",
                    "status=none"};
        st3.stdoutPath =
            QStringLiteral("/run/glass-installer/mbr.bin");
        s << st3;
        Step st4; st4.label = verifyLabel;
        st4.argv = {"od", "-An", "-tx1", "-j510", "-N2",
                    "/run/glass-installer/mbr.bin"};
        st4.stdoutPath =
            QStringLiteral("/run/glass-installer/mbr-sig");
        s << st4;
    }
    add(verifyLabel,
        {"grep", "-qi", "21686148-6449-6e6f-744e-656564454649",
         "/run/glass-installer/bios-parttype"}); // bios_grub GUID
    add(verifyLabel,
        {"grep", "-qi", "c12a7328-f81f-11d2-ba4b-00a0c93ec93b",
         "/run/glass-installer/esp-parttype"}); // ESP GUID
    add(verifyLabel, {"grep", "-aq", "GRUB",
                      "/run/glass-installer/mbr.bin"});
    add(verifyLabel, {"grep", "-q", "55 aa",
                      "/run/glass-installer/mbr-sig"});
    add(verifyLabel,
        {"awk",
         "/^\\[visionos\\]/{f=1} "
         "f&&/^SigLevel = Optional/{ok=1} "
         "/^\\[/&&!/^\\[visionos\\]/{f=0} "
         "END{exit !ok}",
         "/mnt/etc/pacman.conf"});
    add(verifyLabel, {"arch-chroot", "/mnt", "id", username});
    add(verifyLabel, {"grep", "-qE",
                      "^wheel:.*\\b" + username + "\\b",
                      "/mnt/etc/group"});
    add(verifyLabel, {"test", "-x",
                      "/mnt/usr/local/bin/glass-session"});
    add(verifyLabel, {"test", "-x",
                      "/mnt/usr/local/bin/glass-session-shell"});
    add(verifyLabel,
        {"test", "-f",
         "/mnt/usr/share/wayland-sessions/glass.desktop"});
    add(verifyLabel, {"test", "-f", "/mnt/etc/xdg/kwinrc"});
    add(verifyLabel, {"grep", "-q", "vision", "/mnt/etc/hosts"});
    // Automatic updates really enabled by default, not just
    // written: package unit files + enable symlinks must
    // exist, and the service must be script-backed (raw
    // pacman held db.lck invisibly, Pratik Dec 21 23:10).
    add(verifyLabel,
        {"test", "-f",
         "/mnt/usr/lib/systemd/system/glass-update-install.timer"});
    add(verifyLabel,
        {"test", "-L",
         "/mnt/etc/systemd/system/timers.target.wants/"
         "glass-update-install.timer"});
    add(verifyLabel,
        {"test", "-f",
         "/mnt/etc/systemd/user/glass-update-check.timer"});
    add(verifyLabel,
        {"grep", "-q", "glass-auto-update install",
         "/mnt/usr/lib/systemd/system/glass-update-install.service"});
    // The installer exists ONLY on the live ISO (Pratik
    // Dec 21 23:17 IST): it must never be in the installed
    // system, neither package nor autostart.
    add(verifyLabel,
        {"sh", "-c",
         "! ls -d /mnt/var/lib/pacman/local/glass-installer-* "
         ">/dev/null 2>&1"});
    add(verifyLabel,
        {"test", "!", "-e",
         "/mnt/etc/xdg/autostart/org.glassos.Installer.desktop"});
    {
        // Prove sign-in will work (kind 6, in-process):
        // password set/unlocked/unexpired, home owned,
        // display-manager + graphical target + greeter
        // theme/session/keymap present. Fail loudly here,
        // never Done on a system nobody can log into
        // (Pratik, Dec 21 20:03 IST).
        Step st; st.label = verifyLabel;
        st.argv = {"verify-login", username};
        st.kind = 6;
        s << st;
    }
    add(tr("Finishing up"), {"sync"});
    add(tr("Finishing up"), {"umount", "-R", "/mnt"});
    return s;
}

bool InstallerBackend::startInstall(const QString& diskPath,
                                    const QString& fullName,
                                    const QString& username,
                                    const QString& password,
                                    const QString& timezone,
                                    const QString& language) {
    if (m_running) return false;
    if (m_selfUpdateState == QStringLiteral("updating")) {
        // Never erase while the installer is replacing
        // itself; it restarts into the new build in moments.
        finish(false, tr("The installer is updating itself — "
                         "wait for it to restart, then install."));
        return false;
    }
    refreshDisks(); // fresh disk list, never trust a stale one
    const QString refusal = diskRefusal(diskPath);
    if (!refusal.isEmpty()) { finish(false, refusal); return false; }
    const QString acctErr = accountError(fullName, username, password);
    if (!acctErr.isEmpty()) { finish(false, acctErr); return false; }
    if (!isRoot()) { finish(false, tr("Installing needs administrator permission. Restart from the install media and try again.")); return false; }
    // Firmware posture BEFORE any destructive step: both BIOS
    // and UEFI install bootable (universal layout), but Secure
    // Boot would reject the unsigned bootloaders after a
    // "successful" install, and non-x86_64 cannot run the
    // closure. Refuse clearly, disk untouched.
    {
        QByteArray sb;
        QFile f(QStringLiteral(
            "/sys/firmware/efi/efivars/"
            "SecureBoot-8be4df61-93ca-11d2-aa0d-00e098032b8c"));
        if (f.open(QIODevice::ReadOnly)) sb = f.readAll();
        const QString fw = installer_safety::firmwareRefusal(
            QSysInfo::currentCpuArchitecture(),
            installer_safety::secureBootEnabled(sb));
        if (fw == QStringLiteral("secureboot")) {
            finish(false, tr("Secure Boot is on. Vision cannot start with Secure Boot yet — turn it off in your firmware settings, then install again. Your disk was not touched."));
            return false;
        }
        if (!fw.isEmpty()) {
            finish(false, tr("Vision needs a 64-bit x86 computer. Your disk was not touched."));
            return false;
        }
        appendLog(installer_safety::firmwareFromFacts(
                      QFileInfo::exists(
                          QStringLiteral("/sys/firmware/efi")))
                      == installer_safety::Firmware::Uefi
                  ? tr("Firmware: UEFI (disk will also boot via BIOS)")
                  : tr("Firmware: BIOS (disk will also boot via UEFI)"));
    }
    m_installSource = resolveInstallSource();
    m_steps = buildSteps(diskPath, fullName, username, password, timezone, language);
    prependMntUnmount(diskPath); // detach target before wipefs
    m_stepIndex = 0; m_targetMounted = false;
    m_manifestAttempts = 0; m_triedMirror = false;
    m_running = true; m_finished = false; m_failed = false;
    resetProgress(); m_log.clear();
    m_startedMs = QDateTime::currentMSecsSinceEpoch();
    appendLog(tr("Installing Vision…"));
    emit stateChanged();
    runNextStep();
    return true;
}

void InstallerBackend::appendLog(const QString& line) {
    m_log += line + "\n";
    emit stateChanged();
}

void InstallerBackend::insertFetchManifestStep() {
    Step fetch;
    fetch.label = tr("Preparing installation files");
    fetch.argv = {"curl", "-q", "-fsSL", "--proto", "=https",
                      "--proto-redir", "=https", "--retry", "3",
                  "--retry-all-errors", "--retry-delay", "3",
                  "--connect-timeout", "10", "-o",
                  "/var/cache/glass-installer/install-dependencies.json",
                  m_installSource.manifestUrl};
    fetch.kind = 1;
    fetch.weight = 2;
    m_steps.insert(m_stepIndex + 1, fetch);
}

void InstallerBackend::planManifestSteps(
    const installer_safety::InstallManifest& manifest,
    const QString& repoDir, bool download) {
    using namespace installer_safety;
    if (download) {
        m_lastManifest = manifest;
        m_dlTotalBytes = 0;
        for (const auto& e : manifest.packages)
            m_dlTotalBytes += e.size;
        if (!manifest.database.file.isEmpty())
            m_dlTotalBytes += manifest.database.size;
        m_verifiedFiles = 0;
    }
    QList<Step> insert;
    if (download) {
        QMap<QString, qint64> onDisk;
        QList<InstallManifestEntry> all = manifest.packages;
        if (!manifest.database.file.isEmpty())
            all.prepend(manifest.database);
        for (const InstallManifestEntry& e : all) {
            const QFileInfo fi(repoDir + QLatin1Char('/') + e.file);
            if (fi.isFile()) onDisk.insert(e.file, fi.size());
        }
        const QList<InstallManifestEntry> need =
            planManifestDownloads(manifest, onDisk);
        appendLog(tr("Installation list: %1 packages, %2 to "
                     "download.")
                      .arg(manifest.packages.size())
                      .arg(need.size()));
        if (!need.isEmpty()) {
            Step dl;
            dl.label = tr("Downloading installation files");
            // -sS: no progress meter in the user log (progress
            // is byte-polled); stall detection aborts a dead
            // connection (<1 KB/s for 30 s) into --retry
            // instead of hanging forever.
            dl.argv = {"curl", "-q", "-fsSL", "--proto", "=https",
                      "--proto-redir", "=https", "--parallel",
                       "--parallel-max", "10", "--retry", "3",
                       "--retry-all-errors", "--retry-delay", "3",
                       "--connect-timeout", "10",
                       "--speed-limit", "1024",
                       "--speed-time", "30"};
            for (const InstallManifestEntry& e : need)
                dl.argv << QStringLiteral("-o")
                        << repoDir + QLatin1Char('/') + e.file
                        << e.url;
            dl.kind = 2; // download: 404 = re-fetch + resume
            dl.weight = 35;
            insert << dl;
        }
    }
    Step verify;
    verify.label = tr("Verifying installation files");
    verify.argv = {"sha256sum", "-c", "-"};
    verify.stdinData = manifestChecksumLines(manifest, repoDir);
    verify.kind = 3; // checksum: mismatch = re-fetch + repair
    verify.weight = 3;
    insert << verify;
    if (manifest.database.file.isEmpty()) {
        // Packaging manifest lists files only: build the local
        // repo database from the verified files (repo-add is
        // pacman-contrib, present on the live medium).
        Step repoAdd;
        repoAdd.label = tr("Preparing installation files");
        repoAdd.argv = {"repo-add",
                        repoDir + "/visionos-install.db.tar.gz"};
        for (const InstallManifestEntry& e : manifest.packages)
            repoAdd.argv << repoDir + QLatin1Char('/') + e.file;
        repoAdd.weight = 2;
        insert << repoAdd;
    }
    Step conf;
    conf.label = tr("Preparing installation files");
    conf.argv = {"install", "-Dm644", "/dev/stdin",
                 "/run/glass-installer/pacman-install.conf"};
    conf.stdinData = installPacmanConf(repoDir);
    insert << conf;
    for (int i = insert.size() - 1; i >= 0; --i)
        m_steps.insert(m_stepIndex + 1, insert[i]);
    // Pacstrap targets come from the manifest, never hardcoded.
    for (Step& st : m_steps) {
        if (!st.argv.isEmpty()
            && st.argv.first() == QStringLiteral("pacstrap")) {
            st.argv = {"pacstrap", "-C",
                       "/run/glass-installer/pacman-install.conf",
                       "/mnt"};
            st.argv += manifest.targets;
        }
    }
}

void InstallerBackend::runNextStep() {
    if (!m_running) return; // cancelled
    if (m_stepIndex >= m_steps.size()) {
        finish(true, tr("Vision is installed."));
        return;
    }
    const Step step = m_steps[m_stepIndex];
    m_status = step.label;
    m_statusDetail.clear();
    m_stepFraction = 0;
    if (step.kind == 3) m_verifiedFiles = 0;
    m_lineBuffer.clear();
    recomputeProgress();
    if (m_pollTimer && !m_pollTimer->isActive())
        m_pollTimer->start();
    appendLog("▸ " + step.label);
    appendLog("  $ " + step.argv.join(' ')
              + (step.stdoutPath.isEmpty()
                     ? QString() : " > " + step.stdoutPath));
    // password/stdin contents never in argv or log
    emit stateChanged();
    // From the first real mount into /mnt, cancel/failure owes an
    // unmount (finish()): a retry must never wipefs a disk whose
    // filesystems are still mounted under /mnt.
    if (step.argv.first() == QStringLiteral("mount")
        && installer_safety::isMntMount(step.argv.last()))
        m_targetMounted = true;
    if (step.kind == 6) {
        const QString err = verifyLogin(step.argv.value(1));
        if (!err.isEmpty()) {
            appendLog(tr("Sign-in verification failed: %1")
                          .arg(err));
            finish(false,
                   tr("Installation stopped before finishing: "
                      "sign-in could not be verified (%1). "
                      "Your account would not have been able "
                      "to log in.").arg(err));
            return;
        }
        appendLog(tr("Sign-in verified for account “%1”: "
                     "password set, home owned, login screen "
                     "enabled.")
                      .arg(step.argv.value(1)));
        ++m_stepIndex;
        runNextStep();
        return;
    }
    m_proc = new QProcess(this);
    m_proc->setProcessChannelMode(QProcess::MergedChannels);
    m_stepOutput.clear();
    connect(m_proc, &QProcess::readyRead, this, [this] {
        const QString chunk =
            QString::fromUtf8(m_proc->readAll());
        m_stepOutput += chunk;
        if (m_stepOutput.size() > 65536)
            m_stepOutput = m_stepOutput.right(65536);
        noteOutputLines(chunk, false);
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
        // Drain anything still buffered: the real error line
        // often arrives with process exit, after the last
        // readyRead, and used to be lost entirely.
        const QString rest =
            QString::fromUtf8(m_proc->readAll())
            + QString::fromUtf8(
                  m_proc->readAllStandardError());
        if (!rest.isEmpty()) {
            m_stepOutput += rest;
            if (m_stepOutput.size() > 65536)
                m_stepOutput = m_stepOutput.right(65536);
            noteOutputLines(rest, true);
        } else {
            noteOutputLines(QString(), true);
        }
        m_proc->deleteLater(); m_proc = nullptr;
        if (!m_running) return; // cancelled; finish() already ran
        // Dependency-manifest flow (Pratik, Dec 21): fetch ->
        // download exactly the listed files -> verify sha256 ->
        // pacstrap its targets. A generation flip (404) or a
        // checksum mismatch re-fetches the manifest and resumes
        // from the new list; the user never sees that failure.
        // All of this runs before the erase steps.
        const int stepKind = m_steps[m_stepIndex].kind;
        if (stepKind == 1) { // fetch manifest
            installer_safety::InstallManifest manifest;
            QString manifestError;
            if (code == 0) {
                QFile mf(QStringLiteral(
                    "/var/cache/glass-installer/"
                    "install-dependencies.json"));
                if (mf.open(QIODevice::ReadOnly)) {
                    manifest = installer_safety::
                        parseInstallManifest(mf.readAll());
                    manifestError = installer_safety::
                        fetchedManifestError(manifest);
                } else {
                    manifestError =
                        QStringLiteral("manifest unreadable");
                }
            } else {
                manifestError = QStringLiteral("fetch failed");
            }
            if (manifestError.isEmpty()) {
                m_triedMirror = false;
                planManifestSteps(manifest,
                                  m_installSource.repoDir, true);
                ++m_stepIndex; runNextStep();
                return;
            }
            appendLog(tr("Could not fetch the installation list "
                         "(%1).")
                          .arg(manifestError));
            if (!m_localRepoDir.isEmpty()
                && m_manifestAttempts == 0) {
                appendLog(tr("Using the installation files on "
                             "this medium instead."));
                planManifestSteps(m_localManifest, m_localRepoDir,
                                  false);
                ++m_stepIndex; runNextStep();
                return;
            }
            finish(false, tr("Could not fetch the installation "
                             "list. Check the internet connection "
                             "and try again. Your disk was not "
                             "touched."));
            return;
        }
        if (stepKind == 5) {
            // EFI BootNext/BootOrder (non-fatal): prefer the
            // installed disk over the attached install media.
            const QString chosen =
                installer_safety::chooseInstalledBootEntry(
                    installer_safety::parseEfiBootEntries(
                        m_stepOutput));
            if (chosen.isEmpty()) {
                appendLog(tr("Could not set the firmware boot "
                             "preference — remove the install "
                             "media before restarting."));
            } else {
                const QString order =
                    installer_safety::bootOrderWithFirst(
                        installer_safety::parseBootOrder(
                            m_stepOutput),
                        chosen);
                const QString exe =
                    trustedExe(QStringLiteral("efibootmgr"));
                bool ok = false;
                if (!exe.isEmpty()) {
                    QProcess p;
                    p.setProcessEnvironment(trustedToolEnv(exe));
                    p.start(exe, {"--bootnext", chosen,
                                  "--bootorder", order});
                    ok = p.waitForFinished(10000)
                        && p.exitCode() == 0;
                }
                appendLog(ok
                    ? tr("Firmware will boot the installed "
                         "Vision first (entry %1).").arg(chosen)
                    : tr("Could not set the firmware boot "
                         "preference — remove the install "
                         "media before restarting."));
            }
            ++m_stepIndex; runNextStep();
            return;
        }
        if (code != 0 && stepKind == 2 && !m_triedMirror) {
            // Arch files carry a mirror fallback URL in the
            // manifest: try it for whatever is still missing
            // before re-fetching the whole list.
            QMap<QString, qint64> onDisk;
            for (const auto& e : m_lastManifest.packages) {
                const QFileInfo fi(m_installSource.repoDir
                                   + QLatin1Char('/') + e.file);
                if (fi.isFile()) onDisk.insert(e.file, fi.size());
            }
            const auto need = installer_safety::
                planManifestDownloads(m_lastManifest, onDisk);
            bool anyMirror = false;
            for (const auto& e : need)
                if (!e.mirrorUrl.isEmpty()) anyMirror = true;
            if (anyMirror && !need.isEmpty()) {
                m_triedMirror = true;
                Step dl;
                dl.label = tr("Downloading installation files");
                dl.argv = {"curl", "-q", "-fsSL", "--proto", "=https",
                      "--proto-redir", "=https", "--parallel",
                           "--parallel-max", "10", "--retry", "3",
                           "--retry-all-errors", "--retry-delay",
                           "3", "--connect-timeout", "10",
                           "--speed-limit", "1024",
                           "--speed-time", "30"};
                for (const auto& e : need)
                    dl.argv << QStringLiteral("-o")
                            << m_installSource.repoDir
                                   + QLatin1Char('/') + e.file
                            << (e.mirrorUrl.isEmpty() ? e.url
                                                      : e.mirrorUrl);
                dl.kind = 2;
                dl.weight = 35;
                appendLog(tr("Retrying downloads from the "
                             "fallback mirror."));
                m_steps.insert(m_stepIndex + 1, dl);
                ++m_stepIndex; runNextStep();
                return;
            }
        }
        if (code != 0 && (stepKind == 2 || stepKind == 3)
            && m_manifestAttempts < 5) {
            // Download 404 (generation flipped) or checksum
            // mismatch: drop any file sha256sum named FAILED,
            // re-fetch the manifest, resume from the new list.
            // Unchanged exact-size files are kept by the plan.
            if (stepKind == 3) {
                for (const QString& line :
                     m_stepOutput.split('\n')) {
                    const QString t = line.trimmed();
                    if (t.endsWith(QStringLiteral(": FAILED")))
                        QFile::remove(t.left(t.size() - 8));
                }
            }
            ++m_manifestAttempts;
            appendLog(tr("Installation files changed while "
                         "downloading — refreshing the list and "
                         "resuming (attempt %1).")
                          .arg(m_manifestAttempts));
            insertFetchManifestStep();
            ++m_stepIndex; runNextStep();
            return;
        }
        if (code != 0) {
            // One fallback argv per step (bootctl/flatpak): run
            // it in place; only its failure fails the install.
            if (!m_steps[m_stepIndex].fallbackArgv.isEmpty()) {
                appendLog(tr("Step failed (exit %1) — retrying "
                             "fallback: %2")
                              .arg(code)
                              .arg(m_steps[m_stepIndex]
                                       .fallbackArgv.join(' ')));
                m_steps[m_stepIndex].argv =
                    m_steps[m_stepIndex].fallbackArgv;
                m_steps[m_stepIndex].fallbackArgv.clear();
                runNextStep();
                return;
            }
            // Surface the REAL error line from the step output
            // (e.g. pacman's "error: target not found: X"),
            // never just repeat the argv (Pratik, Dec 20).
            QString realError;
            const QStringList outLines =
                m_stepOutput.split('\n');
            for (const QString& raw : outLines) {
                const QString line = raw.trimmed();
                if (line.contains(QStringLiteral("error"),
                                  Qt::CaseInsensitive)
                    || line.contains(QStringLiteral("failed"),
                                     Qt::CaseInsensitive)
                    || line.contains(QStringLiteral("not found"),
                                     Qt::CaseInsensitive))
                    realError = line;
            }
            if (realError.isEmpty())
                for (int i = outLines.size() - 1; i >= 0; --i)
                    if (!outLines[i].trimmed().isEmpty()) {
                        realError = outLines[i].trimmed();
                        break;
                    }
            // Batch35: one output line can be megabytes
            // (progress bars without newlines); the status
            // string must stay a line, not a dump.
            if (realError.size() > 300)
                realError = realError.left(300)
                    + QStringLiteral("…");
            finish(false, realError.isEmpty()
                ? tr("Step failed: %1 (exit %2)")
                      .arg(m_steps[m_stepIndex].label)
                      .arg(code)
                : tr("Step failed: %1 (exit %2) — %3")
                      .arg(m_steps[m_stepIndex].label)
                      .arg(code)
                      .arg(realError));
            return;
        }
        ++m_stepIndex; runNextStep();
    });
    if (!step.stdoutPath.isEmpty()) {
        // MergedChannels + setStandardOutputFile conflict: the
        // merged channel wins and genfstab output landed in the
        // log instead of /mnt/etc/fstab (empty fstab = home/
        // snapshots subvolumes never mount on the installed
        // system). Separate channels for file-output steps;
        // stderr still streams to the log via readyRead.
        m_proc->setProcessChannelMode(QProcess::SeparateChannels);
        m_proc->setStandardOutputFile(step.stdoutPath,
                                      QIODevice::Truncate);
    }
    if (!step.cwd.isEmpty()) m_proc->setWorkingDirectory(step.cwd);
    m_proc->start(step.argv.first(), step.argv.mid(1));
    if (!step.stdinData.isEmpty()) m_proc->write(step.stdinData.toUtf8());
    m_proc->closeWriteChannel();
}

void InstallerBackend::finish(bool ok, const QString& message) {
    if (m_pollTimer) m_pollTimer->stop();
    m_statusDetail.clear();
    m_running = false; m_finished = ok; m_failed = !ok;
    m_progress = ok ? 1.0 : m_progress;
    m_status = message;
    appendLog(message);
    // Cancel/failure (and any success that somehow skipped the
    // final umount step) must not leave the target tree mounted:
    // a retry would wipefs a disk with live filesystems under
    // /mnt. Synchronous and argv-only, before stateChanged, so
    // no retry can start while the unmount is still pending.
    // Never lazy (-l): detaching the namespace while the fs is
    // still busy underneath would hide exactly that hazard. If
    // it is busy, say so; the pre-step unmount detaches it on retry.
    if (m_targetMounted) {
        m_targetMounted = false;
        if (mntTreeMounted()) {
            appendLog(tr("Unmounting the target disk…"));
            QProcess um;
            um.start(QStringLiteral("umount"),
                     {QStringLiteral("-R"), QStringLiteral("/mnt")});
            if (!um.waitForFinished(30000)) {
                um.kill();
                um.waitForFinished(5000);
            }
            if (mntTreeMounted())
                appendLog(tr("Could not unmount /mnt — unmount it "
                             "before trying again."));
            else
                appendLog(tr("Target disk unmounted."));
        }
    }
    emit stateChanged();
}
bool InstallerBackend::startInstall2(
    const QString& diskPath, const QString& fullName,
    const QString& username, const QString& password, const QString& hint,
    const QString& avatarColor, const QString& timezone,
    const QString& language, const QString& keyboard) {
    if (m_running) return false;
    refreshDisks();
    const QString refusal = diskRefusal(diskPath);
    if (!refusal.isEmpty()) { finish(false, refusal); return false; }
    const QString acctErr = accountError(fullName, username, password);
    if (!acctErr.isEmpty()) { finish(false, acctErr); return false; }
    if (!isRoot()) { finish(false, tr("Installing needs administrator permission. Restart from the install media and try again.")); return false; }
    if (!installer_safety::validHint(hint)) {
        finish(false, tr("Password hint must be one line, at most 256 characters."));
        return false;
    }
    m_installSource = resolveInstallSource();
    m_steps = buildSteps(diskPath, fullName, username, password, timezone,
                         language, hint, avatarColor, keyboard);
    prependMntUnmount(diskPath); // detach target before wipefs
    m_stepIndex = 0; m_targetMounted = false;
    m_manifestAttempts = 0; m_triedMirror = false;
    m_running = true; m_finished = false; m_failed = false;
    resetProgress(); m_log.clear();
    m_startedMs = QDateTime::currentMSecsSinceEpoch();
    appendLog(tr("Installing Vision…"));
    emit stateChanged();
    runNextStep();
    return true;
}

bool InstallerBackend::diskOp(const QString& op, const QString& diskPath,
                              const QString& partPath, double sizeGiB,
                              const QString& name) {
    if (m_running) return false;
    refreshDisks();
    const QString refusal = diskRefusal(diskPath);
    if (!refusal.isEmpty()) { finish(false, refusal); return false; }
    if (!isRoot()) { finish(false, tr("Disk changes need administrator permission. Restart from the install media and try again.")); return false; }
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
    // no shell pipelines, no command substitution. A failed probe
    // refuses before touching anything.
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
        return ok && n >= 1 ? n : 0;
    };
    QList<Step> s;
    auto add = [&s](const QString& label, const QStringList& argv,
                    bool destructive = false) {
        Step st; st.label = label; st.argv = argv;
        st.destructive = destructive; s << st;
    };
    if (op == "erase") {
        add(tr("Erasing the disk"), {"wipefs", "-a", diskPath}, true);
        add(tr("Erasing the disk"), {"sgdisk", "--zap-all", diskPath},
            true);
    } else if (op == "add") {
        const QString size = installer_safety::sizeGiBArg(sizeGiB);
        if (size.isEmpty()) {
            finish(false, tr("Choose a size between 1 GB and 64 TB."));
            return false;
        }
        add(tr("Adding partition"),
            {"sgdisk", "-n", "0:0:+" + size + "GiB", "-t", "0:8300",
             "-c", "0:" + installer_safety::cleanPartitionName(name),
             diskPath},
            true);
        add(tr("Updating the disk layout"), {"partprobe", diskPath});
    } else if (op == "delete") {
        const int n = partNumber();
        if (n < 1) { finish(false, tr("That partition could not be read. Refresh and try again.")); return false; }
        add(tr("Deleting the partition"),
            {"sgdisk", "-d", QString::number(n), diskPath}, true);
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
        }
        if (start.isEmpty()) {
            finish(false, tr("That partition could not be read. Refresh and try again."));
            return false;
        }
        add(tr("Resizing the partition"),
            {"sgdisk", "-d", QString::number(n), "-n",
             QString::number(n) + ":" + start + ":+" + size + "GiB",
             diskPath},
            true);
        add(tr("Updating the disk layout"), {"partprobe", diskPath});
        add(tr("Resizing the volume"), fsArgv, true);
    } else if (op == "merge") {
        // Delete selected, then relocate the backup GPT header to
        // the end of the disk (sgdisk -e). Growing the previous
        // partition into the freed space is not done here.
        const int n = partNumber();
        if (n < 1) { finish(false, tr("That partition could not be read. Refresh and try again.")); return false; }
        add(tr("Merging the partition"),
            {"sgdisk", "-d", QString::number(n), diskPath}, true);
        add(tr("Updating the disk layout"), {"partprobe", diskPath});
        add(tr("Growing previous partition"), {"sgdisk", "-e", diskPath},
            true);
    } else {
        finish(false, tr("That disk change is not available."));
        return false;
    }
    m_steps = s;
    // Detach only this disk's mounts/swap first.
    prependMntUnmount(diskPath); // detach target first
    m_stepIndex = 0; m_targetMounted = false;
    m_manifestAttempts = 0; m_triedMirror = false;
    m_running = true; m_finished = false; m_failed = false;
    resetProgress(); m_log.clear();
    m_startedMs = QDateTime::currentMSecsSinceEpoch();
    appendLog(tr("Applying the disk change…"));
    emit stateChanged();
    runNextStep();
    return true;
}
void InstallerBackend::cancel() {
    if (m_proc) {
        // Disconnect first: the killed step's finished() must not
        // race finish() below, and the process must actually be
        // dead before finish() unmounts /mnt under it.
        disconnect(m_proc, nullptr, this, nullptr);
        m_proc->kill();
        m_proc->waitForFinished(5000);
        m_proc->deleteLater();
        m_proc = nullptr;
    }
    if (m_running) finish(false, tr("Cancelled. The disk may be partially written."));
}
void InstallerBackend::restartNow() {
    // Synchronous so a failed reboot is surfaced on the Done
    // screen instead of the button silently doing nothing.
    // The QML Done screen warns first when the live medium is
    // still attached (firmware may boot it again).
    refreshInstalledDetection();
    if (m_liveMediumPresent)
        appendLog(tr("Install media is still attached — if "
                     "the installer appears again after "
                     "restart, remove the media and restart."));
    const QString exe = trustedExe(QStringLiteral("systemctl"));
    QProcess p;
    if (!exe.isEmpty()) {
        p.setProcessEnvironment(trustedToolEnv(exe));
        p.start(exe, {"reboot"});
    }
    if (!p.waitForFinished(10000) || p.exitCode() != 0) {
        m_restartError = tr("Restart failed. Remove the install "
                            "media and restart the computer "
                            "manually.");
        appendLog(m_restartError);
        emit stateChanged();
    }
}
