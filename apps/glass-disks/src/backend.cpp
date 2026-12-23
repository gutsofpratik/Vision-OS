#include "backend.h"
#include <QClipboard>
#include <QFile>
#include <QGuiApplication>
#include <QUrl>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QProcessEnvironment>
#include <QSet>
#include <QStandardPaths>
#include <QStringList>
#include <QVariantMap>
#include <algorithm>
#include <functional>
#include <sys/statvfs.h>

namespace {
QString formatBytes(qint64 bytes) {
    const char* units[] = {"B", "KB", "MB", "GB", "TB", "PB"};
    double v = double(bytes);
    int u = 0;
    while (v >= 1000.0 && u < 5) { v /= 1000.0; ++u; }
    return QString::number(v, 'f', u == 0 ? 0 : 1) + QLatin1Char(' ')
        + QString::fromLatin1(units[u]);
}
// /proc/mounts octal-escapes spaces etc. as \040, \011, \012, \134.
QString unescapeMount(const QString& s) {
    // Single pass: sequential replace() would turn the encoded
    // literal "\\134040" (backslash + "040") into a space.
    QString out;
    out.reserve(s.size());
    for (int i = 0; i < s.size(); ++i) {
        if (s[i] == QLatin1Char('\\') && i + 3 < s.size()) {
            const QString code = s.mid(i + 1, 3);
            const QChar decoded = code == QStringLiteral("040") ? QLatin1Char(' ')
                : code == QStringLiteral("011") ? QLatin1Char('\t')
                : code == QStringLiteral("012") ? QLatin1Char('\n')
                : code == QStringLiteral("134") ? QLatin1Char('\\')
                : QChar();
            if (!decoded.isNull()) { out += decoded; i += 3; continue; }
        }
        out += s[i];
    }
    return out;
}
bool isSystemMount(const QString& mountPoint) {
    static const QStringList roots = {
        QStringLiteral("/"), QStringLiteral("/usr"), QStringLiteral("/etc"),
        QStringLiteral("/var"), QStringLiteral("/home"), QStringLiteral("/boot"),
        QStringLiteral("/opt"), QStringLiteral("/srv"), QStringLiteral("/root")};
    for (const QString& r : roots)
        if (mountPoint == r || mountPoint.startsWith(r + QLatin1Char('/')))
            return true;
    return false;
}

// Trusted-tool resolution (security batch41): mount/unmount/eject
// success ("safe to remove") and the SMART verdict must come from
// the real system tools, never a PATH shadow (~/.local/bin early
// in PATH could fake exit 0 / "PASSED" while the volume stays
// mounted). Resolve only in trusted system dirs, run with a fixed
// trusted PATH and loader/shell hooks stripped; absent = honest
// "not installed" refusal, never a PATH fallback. Temp-dir fakes
// only under explicit GLASS_DISKS_TEST_HARNESS=1 (mirrors shell/
// Settings), a home shadow is never accepted.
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
    if (qEnvironmentVariable("GLASS_DISKS_TEST_HARNESS")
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
                            "PYTHONPATH", "PYTHONHOME",
                            "PYTHONSTARTUP", "PERL5LIB",
                            "PERL5OPT", "RUBYLIB", "RUBYOPT",
                            "NODE_OPTIONS", "GIT_SSH",
                            "GIT_SSH_COMMAND", "SUDO_ASKPASS",
                            "SSH_ASKPASS",
                            "QT_PLUGIN_PATH", "QML_IMPORT_PATH",
                            "QML2_IMPORT_PATH",
                            "QT_QPA_PLATFORM_PLUGIN_PATH",
                            "GLIBC_TUNABLES",
                            "OPENSSL_CONF", "OPENSSL_MODULES",
                            "OPENSSL_ENGINES", "GIO_EXTRA_MODULES",
                            "GTK_MODULES", "GTK_PATH",
                            "GST_PLUGIN_PATH", "GST_PLUGIN_SYSTEM_PATH",
                            "SPA_PLUGIN_DIR", "ALSA_PLUGIN_DIR",
                            "GCONV_PATH", "LOCPATH",
                            "LIBGL_DRIVERS_PATH", "VK_ICD_FILENAMES",
                            "VK_LAYER_PATH",
                            "GLIBC_TUNABLES", "FONTCONFIG_FILE",
                            "FONTCONFIG_PATH", "SSL_CERT_FILE",
                            "SSL_CERT_DIR"})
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
// Handler open (security batch66): revealVolume used
// QDesktopServices openUrl, handing the mount point to the
// user's file manager with the full inherited env
// (LD_PRELOAD/BASH_ENV, shadow-first PATH). Trusted xdg-open
// (xdg-utils declared) resolves the same mimeapps handler and
// spawns it with trustedToolEnv(); absent/unstartable is the
// honest false, never an env-inheriting fallback.
bool openUrlTrustedHandler(const QUrl& url) {
    const QString exe = trustedExe(QStringLiteral("xdg-open"));
    if (exe.isEmpty()) return false;
    QProcess proc;
    proc.setProgram(exe);
    proc.setArguments({url.toString(QUrl::FullyEncoded)});
    proc.setProcessEnvironment(trustedToolEnv(exe));
    return proc.startDetached();
}
} // namespace

DisksBackend::DisksBackend(QObject* parent) : QObject(parent) {
    m_lsblkTimer.setSingleShot(true);
    m_jobTimer.setSingleShot(true);
    connect(&m_proc, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart && m_busy) {
            disconnect(m_finishedConn);
            m_jobTimer.stop();
            m_busy = false; m_thenEject.clear();
            if (m_smartJob) {
                m_smartJob = false;
                m_smartStatus = QStringLiteral("Not available — smartctl could not start");
                m_smartDetail = m_proc.errorString();
            }
            setStatus(QStringLiteral("Could not start disk tool: ")
                          + m_proc.errorString(), true);
            emit changed();
        }
    });
    // lsblk landing: merge into the cache and rebuild. A failed or
    // timed-out run keeps the last good data — /proc/mounts volumes
    // stay listed either way, just without fresh labels.
    connect(&m_lsblkProc, &QProcess::finished, this,
            [this](int code, QProcess::ExitStatus es) {
        m_lsblkTimer.stop();
        m_lsblkRunning = false;
        if (es == QProcess::NormalExit && code == 0) {
            QJsonDocument doc = QJsonDocument::fromJson(
                m_lsblkProc.readAllStandardOutput());
            QMap<QString, BlockInfo> fresh;
            std::function<void(const QJsonArray&, const QString&,
                               const QString&)> collect =
                [&collect, &fresh](const QJsonArray& arr,
                                   const QString& parentPath,
                                   const QString& parentName) {
                for (const QJsonValue& v : arr) {
                    QJsonObject o = v.toObject();
                    BlockInfo info;
                    info.label = o.value(QStringLiteral("label")).toString();
                    info.fstype = o.value(QStringLiteral("fstype")).toString();
                    info.model = o.value(QStringLiteral("model")).toString().trimmed();
                    info.transport = o.value(QStringLiteral("tran")).toString();
                    info.type = o.value(QStringLiteral("type")).toString();
                    info.size = o.value(QStringLiteral("size")).toVariant().toLongLong();
                    info.removable = o.value(QStringLiteral("rm")).toBool();
                    info.readOnly = o.value(QStringLiteral("ro")).toBool();
                    info.mountPoint = o.value(QStringLiteral("mountpoint")).toString();
                    info.uuid = o.value(QStringLiteral("uuid")).toString();
                    info.parentPath = parentPath;
                    info.parentName = parentName;
                    QString path = o.value(QStringLiteral("path")).toString();
                    if (!path.isEmpty()) fresh.insert(path, info);
                    QString display = !info.model.isEmpty() ? info.model
                                    : !info.label.isEmpty() ? info.label
                                                            : path;
                    collect(o.value(QStringLiteral("children")).toArray(),
                            path, display);
                }
            };
            collect(doc.object().value(QStringLiteral("blockdevices"))
                        .toArray(),
                    QString(), QString());
            if (!fresh.isEmpty()) m_blocks = fresh;
        }
        rebuildMounts();
        if (m_lsblkPending) { m_lsblkPending = false; startLsblk(); }
    });
    connect(&m_lsblkProc, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart && m_lsblkRunning) {
            m_lsblkTimer.stop();
            m_lsblkRunning = false;
            emit changed();
        }
    });
    connect(&m_lsblkTimer, &QTimer::timeout, this, [this] {
        // Hung lsblk (stuck device probe): kill it; the finished
        // handler keeps the cached data and clears `refreshing`.
        if (m_lsblkRunning) m_lsblkProc.kill();
    });
    connect(&m_jobTimer, &QTimer::timeout, this, [this] {
        if (m_busy) { m_jobTimedOut = true; m_proc.kill(); }
    });
    refresh();
}
DisksBackend::~DisksBackend() {
    // Quitting mid-refresh or mid-job must not leave tool processes
    // behind (or QProcess "destroyed while running" warnings).
    for (QProcess* p : {&m_proc, &m_lsblkProc}) {
        if (p->state() != QProcess::NotRunning) {
            p->kill();
            p->waitForFinished(2000);
        }
    }
}
void DisksBackend::startLsblk() {
    if (m_lsblkRunning) { m_lsblkPending = true; return; }
    QString exe = trustedExe(QStringLiteral("lsblk"));
    if (exe.isEmpty()) return; // mounts still list from /proc/mounts
    m_lsblkRunning = true;
    emit changed();
    m_lsblkProc.setStandardInputFile(QProcess::nullDevice());
    m_lsblkProc.setProcessEnvironment(trustedToolEnv(exe));
    m_lsblkProc.start(exe, {QStringLiteral("-J"), QStringLiteral("-b"),
                            QStringLiteral("-o"),
                            QStringLiteral("NAME,PATH,TYPE,SIZE,FSTYPE,"
                                           "LABEL,MOUNTPOINT,RM,RO,TRAN,"
                                           "MODEL,UUID")});
    m_lsblkTimer.start(5000);
}
void DisksBackend::cancelAction() {
    if (!m_busy) return;
    m_jobCancelled = true;
    m_proc.kill();
}

void DisksBackend::setStatus(const QString& text, bool error) {
    m_status = text; m_isError = error;
}
QVariantMap DisksBackend::findVolume(const QString& device,
                                     const QString& mountHint) const {
    QVariantMap first;
    for (const QVariant& v : m_mounts) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("device")).toString() != device) continue;
        if (first.isEmpty()) first = m;
        // Exact mount match wins; unmounted rows carry "" and are
        // only chosen when the caller asked for "" explicitly via
        // a single-row device (first-match fallback below).
        if (!mountHint.isEmpty()
                && m.value(QStringLiteral("mountPoint")).toString() == mountHint)
            return m;
    }
    return first;
}
void DisksBackend::refresh() {
    // Instant rebuild from /proc/mounts + cached lsblk, then fresh
    // lsblk merges in asynchronously — never a UI-thread wait.
    rebuildMounts();
    startLsblk();
}
void DisksBackend::rebuildMounts() {
    m_mounts.clear();
    m_error.clear();
    const QMap<QString, BlockInfo>& blocks = m_blocks;
    QFile f(QStringLiteral("/proc/mounts"));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_error = QStringLiteral("Volumes could not be read on this machine.");
        emit changed();
        return;
    }
    // Pseudo-filesystems with no storage behind them are not disks.
    static const QSet<QString> pseudo = {
        QStringLiteral("proc"), QStringLiteral("sysfs"), QStringLiteral("cgroup"),
        QStringLiteral("cgroup2"), QStringLiteral("devpts"), QStringLiteral("mqueue"),
        QStringLiteral("debugfs"), QStringLiteral("tracefs"), QStringLiteral("securityfs"),
        QStringLiteral("pstore"), QStringLiteral("bpf"), QStringLiteral("configfs"),
        // Firmware variables are not a disk (Pratik Dec 23 photo:
        // "efivars" sat in Internal with duplicate volumes under it).
        QStringLiteral("efivarfs"), QStringLiteral("selinuxfs"),
        QStringLiteral("smackfs"), QStringLiteral("apparmorfs"),
        QStringLiteral("fusectl"), QStringLiteral("hugetlbfs"), QStringLiteral("autofs"),
        QStringLiteral("binfmt_misc"), QStringLiteral("ramfs"), QStringLiteral("nsfs"),
        QStringLiteral("rpc_pipefs"), QStringLiteral("devtmpfs"),
        QStringLiteral("tmpfs"), QStringLiteral("overlay")};
    QSet<QString> seenMountPoints, mountedDevices;
    const QStringList lines = QString::fromUtf8(f.readAll())
                                  .split(QLatin1Char('\n'), Qt::SkipEmptyParts);
    for (const QString& line : lines) {
        QStringList parts = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
        if (parts.size() < 4) continue;
        QString device = unescapeMount(parts.at(0));
        QString mountPoint = unescapeMount(parts.at(1));
        QString fsType = parts.at(2);
        QString options = parts.at(3);
        if (pseudo.contains(fsType) || seenMountPoints.contains(mountPoint))
            continue;
        // Kernel/firmware trees are never volumes, whatever fstype
        // a future kernel reports for them.
        if (mountPoint == QStringLiteral("/sys")
            || mountPoint.startsWith(QStringLiteral("/sys/"))
            || mountPoint == QStringLiteral("/proc")
            || mountPoint.startsWith(QStringLiteral("/proc/"))
            || mountPoint == QStringLiteral("/dev")
            || mountPoint.startsWith(QStringLiteral("/dev/")))
            continue;
        // Single-file bind mounts (/etc/hosts, resolv.conf) are not volumes.
        if (!QFileInfo(mountPoint).isDir()) continue;
        struct statvfs st {};
        if (::statvfs(mountPoint.toUtf8().constData(), &st) != 0) continue;
        qint64 total = qint64(st.f_blocks) * qint64(st.f_frsize);
        if (total <= 0) continue;
        qint64 avail = qint64(st.f_bavail) * qint64(st.f_frsize);
        qint64 freeAll = qint64(st.f_bfree) * qint64(st.f_frsize);
        qint64 used = qMax<qint64>(0, total - freeAll);
        seenMountPoints.insert(mountPoint);
        mountedDevices.insert(device);
        BlockInfo block = blocks.value(device);
        bool removable = block.removable
            || mountPoint.startsWith(QStringLiteral("/run/media/"))
            || mountPoint.startsWith(QStringLiteral("/media/"));
        // tmpfs/overlay mounts (dev, run, tmp…) are not volumes;
        // listing them as disks was audit noise.
        if (fsType == QStringLiteral("tmpfs")
            || fsType == QStringLiteral("overlay"))
            continue;
        QString group = removable ? QStringLiteral("External")
                                  : QStringLiteral("Internal");
        QString name = block.label;
        if (name.isEmpty())
            name = mountPoint == QStringLiteral("/") ? QStringLiteral("System")
                   : mountPoint.section(QLatin1Char('/'), -1);
        if (name.isEmpty()) name = device;
        bool system = isSystemMount(mountPoint);
        bool canUnmount = !system && (removable
            || mountPoint.startsWith(QStringLiteral("/mnt/"))
            || mountPoint == QStringLiteral("/mnt"));
        QString reason;
        if (system)
            reason = QStringLiteral("This is the system volume.");
        else if (!canUnmount)
            reason = QStringLiteral("This volume stays mounted while Vision is running.");
        m_mounts << QVariantMap{
            {QStringLiteral("name"), name},
            {QStringLiteral("group"), group},
            {QStringLiteral("device"), device},
            {QStringLiteral("mountPoint"), mountPoint},
            {QStringLiteral("fsType"), fsType},
            {QStringLiteral("subvol"), [&] {
                 for (const QString& o : options.split(QLatin1Char(',')))
                     if (o.startsWith(QStringLiteral("subvol=")))
                         return o.mid(7);
                 return QString(); }()},
            {QStringLiteral("mounted"), true},
            {QStringLiteral("readOnly"),
             options.split(QLatin1Char(',')).contains(QStringLiteral("ro"))},
            {QStringLiteral("removable"), removable},
            {QStringLiteral("canUnmount"), canUnmount},
            {QStringLiteral("unmountReason"), reason},
            {QStringLiteral("model"), block.model},
            {QStringLiteral("transport"), block.transport},
            {QStringLiteral("uuid"), block.uuid},
            {QStringLiteral("parentDevice"), block.parentPath},
            {QStringLiteral("parentName"), block.parentName},
            {QStringLiteral("kind"), block.type.isEmpty()
                 ? QStringLiteral("volume") : block.type},
            {QStringLiteral("role"), name.contains(QStringLiteral("snapshot"), Qt::CaseInsensitive)
                 ? QStringLiteral("snapshot")
                 : name.contains(QStringLiteral("recovery"), Qt::CaseInsensitive)
                 ? QStringLiteral("recovery")
                 : name.contains(QStringLiteral("installer"), Qt::CaseInsensitive)
                 ? QStringLiteral("installer")
                 : mountPoint == QStringLiteral("/home")
                 ? QStringLiteral("data") : QString()},
            {QStringLiteral("totalBytes"), total},
            {QStringLiteral("usedBytes"), used},
            {QStringLiteral("availBytes"), avail},
            {QStringLiteral("otherBytes"), qMax<qint64>(0, total - used - avail)},
            {QStringLiteral("otherText"), formatBytes(qMax<qint64>(0, total - used - avail))},
            {QStringLiteral("otherFraction"), total > 0 ? double(qMax<qint64>(0, total - used - avail)) / double(total) : 0.0},
            {QStringLiteral("freeFraction"), total > 0 ? double(avail) / double(total) : 0.0},
            {QStringLiteral("totalText"), formatBytes(total)},
            {QStringLiteral("usedText"), formatBytes(used)},
            {QStringLiteral("availText"), formatBytes(avail)},
            {QStringLiteral("usedPercent"),
             total > 0 ? int(qRound(100.0 * double(used) / double(total))) : 0},
            {QStringLiteral("usedFraction"),
             total > 0 ? double(used) / double(total) : 0.0}};
    }
    // One physical filesystem = ONE volume row (Pratik Dec 23
    // photo: VISION_ROOT appeared five times). Btrfs subvolumes
    // (@, @home, @snapshots, @var-log…) share one device/UUID and
    // one label; they are mount points of the same volume, not
    // separate volumes -- mac Disk Utility shows the volume once.
    // Same for bind aliases. Keep the best mount ("/" first, then
    // shortest) and record every subvolume mount on the kept row.
    {
        auto rank = [](const QVariantMap& m) {
            const QString mp = m.value(QStringLiteral("mountPoint")).toString();
            if (mp == QStringLiteral("/")) return 0;
            if (mp == QStringLiteral("/home")) return 1;
            return 2 + int(mp.size());
        };
        QMap<QString, int> bestByKey;
        QVariantList deduped;
        for (const QVariant& v : m_mounts) {
            QVariantMap m = v.toMap();
            const QString device = m.value(QStringLiteral("device")).toString();
            if (!device.startsWith(QStringLiteral("/dev/"))) {
                deduped << v; continue;
            }
            const QString uuid = m.value(QStringLiteral("uuid")).toString();
            const QString key = !uuid.isEmpty()
                ? QStringLiteral("uuid:") + uuid
                : QStringLiteral("dev:") + device;
            const QString sub = m.value(QStringLiteral("subvol")).toString();
            const QString mp = m.value(QStringLiteral("mountPoint")).toString();
            const QString entry = sub.isEmpty() ? mp
                : sub + QStringLiteral(" → ") + mp;
            if (!bestByKey.contains(key)) {
                m.insert(QStringLiteral("subvolumes"),
                         QStringList{entry});
                bestByKey.insert(key, deduped.size());
                deduped << m; continue;
            }
            const int idx = bestByKey.value(key);
            QVariantMap kept = deduped.at(idx).toMap();
            QStringList subs = kept.value(QStringLiteral("subvolumes"))
                                   .toStringList();
            if (!subs.contains(entry)) subs << entry;
            if (rank(m) < rank(kept)) {
                m.insert(QStringLiteral("subvolumes"), subs);
                // A merged system volume is not a "data" volume
                // just because @home was seen first.
                if (m.value(QStringLiteral("mountPoint")).toString()
                        == QStringLiteral("/"))
                    m.insert(QStringLiteral("role"), QString());
                deduped[idx] = m;
            } else {
                kept.insert(QStringLiteral("subvolumes"), subs);
                deduped[idx] = kept;
            }
        }
        m_mounts = deduped;
        // mountedDevices must reflect the merged rows too, so the
        // unmounted pass below cannot re-add a merged filesystem.
        mountedDevices.clear();
        for (const QVariant& v : m_mounts)
            mountedDevices.insert(
                v.toMap().value(QStringLiteral("device")).toString());
    }
    // Unmounted filesystems lsblk can see (real partitions only).
    // A filesystem already listed mounted (same device OR same
    // UUID via another path) must never reappear as unmounted.
    QSet<QString> listedUuids, listedDevices;
    for (const QVariant& v : m_mounts) {
        const QVariantMap m = v.toMap();
        listedDevices.insert(m.value(QStringLiteral("device")).toString());
        const QString u = m.value(QStringLiteral("uuid")).toString();
        if (!u.isEmpty()) listedUuids.insert(u);
    }
    for (auto it = blocks.constBegin(); it != blocks.constEnd(); ++it) {
        const BlockInfo& b = it.value();
        if (mountedDevices.contains(it.key())
            || listedDevices.contains(it.key())
            || (!b.uuid.isEmpty() && listedUuids.contains(b.uuid))
            || !b.mountPoint.isEmpty()
            || b.fstype.isEmpty() || b.fstype == QStringLiteral("swap")
            || b.size <= 0
            || (b.type != QStringLiteral("part")
                && b.type != QStringLiteral("disk")))
            continue;
        QString name = b.label.isEmpty()
            ? it.key().section(QLatin1Char('/'), -1) : b.label;
        m_mounts << QVariantMap{
            {QStringLiteral("name"), name},
            {QStringLiteral("group"), b.removable
                 ? QStringLiteral("External") : QStringLiteral("Internal")},
            {QStringLiteral("device"), it.key()},
            {QStringLiteral("mountPoint"), QString()},
            {QStringLiteral("fsType"), b.fstype},
            {QStringLiteral("mounted"), false},
            {QStringLiteral("readOnly"), b.readOnly},
            {QStringLiteral("removable"), b.removable},
            {QStringLiteral("canUnmount"), false},
            {QStringLiteral("unmountReason"),
             QStringLiteral("Not mounted.")},
            {QStringLiteral("model"), b.model},
            {QStringLiteral("transport"), b.transport},
            {QStringLiteral("uuid"), b.uuid},
            {QStringLiteral("parentDevice"), b.parentPath},
            {QStringLiteral("parentName"), b.parentName},
            {QStringLiteral("kind"), b.type},
            {QStringLiteral("role"), name.contains(QStringLiteral("snapshot"), Qt::CaseInsensitive)
                 ? QStringLiteral("snapshot")
                 : name.contains(QStringLiteral("recovery"), Qt::CaseInsensitive)
                 ? QStringLiteral("recovery")
                 : name.contains(QStringLiteral("installer"), Qt::CaseInsensitive)
                 ? QStringLiteral("installer") : QString()},
            {QStringLiteral("totalBytes"), b.size},
            {QStringLiteral("usedBytes"), qint64(0)},
            {QStringLiteral("availBytes"), qint64(0)},
            {QStringLiteral("otherBytes"), qint64(0)},
            {QStringLiteral("otherText"), QStringLiteral("—")},
            {QStringLiteral("otherFraction"), 0.0},
            {QStringLiteral("freeFraction"), 0.0},
            {QStringLiteral("totalText"), formatBytes(b.size)},
            {QStringLiteral("usedText"), QStringLiteral("—")},
            {QStringLiteral("availText"), QStringLiteral("—")},
            {QStringLiteral("usedPercent"), 0},
            {QStringLiteral("usedFraction"), 0.0}};
        listedDevices.insert(it.key());
        if (!b.uuid.isEmpty()) listedUuids.insert(b.uuid);
    }
    auto groupRank = [](const QString& g) {
        return g == QStringLiteral("Internal") ? 0
             : g == QStringLiteral("External") ? 1 : 2;
    };
    std::sort(m_mounts.begin(), m_mounts.end(),
              [&](const QVariant& a, const QVariant& b) {
                  QVariantMap ma = a.toMap(), mb = b.toMap();
                  int ga = groupRank(ma.value(QStringLiteral("group")).toString());
                  int gb = groupRank(mb.value(QStringLiteral("group")).toString());
                  if (ga != gb) return ga < gb;
                  // Siblings of one physical disk stay contiguous:
                  // the sidebar tree (disk > Volumes > volumes)
                  // must never re-emit a disk header mid-list.
                  const QString pa = ma.value(QStringLiteral("parentDevice")).toString();
                  const QString pb = mb.value(QStringLiteral("parentDevice")).toString();
                  if (pa != pb) return pa < pb;
                  QString ka = ma.value(QStringLiteral("mountPoint")).toString();
                  QString kb = mb.value(QStringLiteral("mountPoint")).toString();
                  if (ka.isEmpty()) ka = ma.value(QStringLiteral("device")).toString();
                  if (kb.isEmpty()) kb = mb.value(QStringLiteral("device")).toString();
                  return ka < kb;
              });
    if (m_mounts.isEmpty() && m_error.isEmpty())
        m_error = QStringLiteral("No storage filesystems are mounted right now "
                                 "(pseudo-filesystems like proc/sysfs are not shown).");
    emit changed();
}
bool DisksBackend::guardRemovable(const QVariantMap& vol, const QString& action) {
    if (vol.isEmpty()) {
        setStatus(QStringLiteral("That volume is no longer listed — refresh and try again."), true);
        emit changed(); return false;
    }
    if (!vol.value(QStringLiteral("canUnmount")).toBool()) {
        setStatus(QStringLiteral("Refused: %1 %2")
                      .arg(action,
                           vol.value(QStringLiteral("unmountReason")).toString()),
                  true);
        emit changed(); return false;
    }
    if (m_busy) {
        setStatus(QStringLiteral("Busy: %1 is still running.").arg(m_job), true);
        emit changed(); return false;
    }
    return true;
}
void DisksBackend::runAction(const QString& exe, const QStringList& args,
                             const QString& what, const QString& success,
                             const QString& thenEjectDevice,
                             const QString& thenEjectMount) {
    m_job = what; m_success = success; m_thenEject = thenEjectDevice;
    m_thenEjectMount = thenEjectMount;
    m_busy = true; m_jobCancelled = false; m_jobTimedOut = false;
    // SMART reads answer in seconds; mount/unmount can legitimately
    // wait on a slow device or an auth prompt, so they get longer.
    m_jobTimeoutSecs = m_smartJob ? 30 : 120;
    setStatus(what + QStringLiteral("…"), false);
    emit changed();
    disconnect(m_finishedConn);
    m_finishedConn = connect(&m_proc, &QProcess::finished, this,
                    [this](int code, QProcess::ExitStatus es) {
        disconnect(m_finishedConn);
        m_jobTimer.stop();
        m_busy = false;
        if (m_jobCancelled || m_jobTimedOut) {
            // The tool was killed mid-flight: it may or may not have
            // acted. Say exactly that and show refreshed state.
            QString why = m_jobTimedOut
                ? QStringLiteral("%1 timed out after %2 s and was stopped")
                      .arg(m_job).arg(m_jobTimeoutSecs)
                : QStringLiteral("%1 was cancelled").arg(m_job);
            m_jobCancelled = false; m_jobTimedOut = false;
            m_thenEject.clear();
            if (m_smartJob) {
                m_smartJob = false;
                m_smartStatus = QStringLiteral("Not available — SMART read did not finish");
                m_smartDetail = why + QStringLiteral(".");
            }
            setStatus(why + QStringLiteral(" — volume state refreshed; check before retrying."),
                      true);
            refresh();
            return;
        }
        QString out = QString::fromUtf8(m_proc.readAllStandardOutput()).trimmed();
        QString err = QString::fromUtf8(m_proc.readAllStandardError()).trimmed();
        if (m_smartJob) {
            m_smartJob = false;
            QString all = out + QLatin1Char('\n') + err;
            if (all.contains(QStringLiteral("PASSED")))
                m_smartStatus = QStringLiteral("Verified — SMART overall-health self-assessment: PASSED");
            else if (all.contains(QStringLiteral("FAILED")))
                m_smartStatus = QStringLiteral("SMART overall-health self-assessment: FAILED — back up this disk now");
            else
                m_smartStatus = QStringLiteral("Not available — smartctl could not read this device");
            // Keep the tool's own words, trimmed to the useful tail.
            QStringList keep;
            for (const QString& line : all.split(QLatin1Char('\n')))
                if (!line.trimmed().isEmpty()) keep << line.trimmed();
            m_smartDetail = keep.mid(qMax(0, keep.size() - 4)).join(QStringLiteral(" · "));
            setStatus(m_smartStatus, m_smartStatus.contains(QStringLiteral("FAILED")));
            emit changed();
            return;
        }
        if (es != QProcess::NormalExit || code != 0) {
            QString detail = !err.isEmpty() ? err : out;
            setStatus(QStringLiteral("%1 failed (exit %2)%3")
                          .arg(m_job).arg(code)
                          .arg(detail.isEmpty() ? QString()
                               : QStringLiteral(": ") + detail.left(400)),
                      true);
            m_thenEject.clear();
            refresh();
            return;
        }
        QString ejectDevice = m_thenEject;
        QString ejectMount = m_thenEjectMount;
        m_thenEject.clear(); m_thenEjectMount.clear();
        setStatus(m_success, false);
        refresh();
        if (!ejectDevice.isEmpty()) ejectVolume(ejectDevice, ejectMount);
    });
    m_proc.setStandardInputFile(QProcess::nullDevice());
    m_proc.setProcessEnvironment(trustedToolEnv(exe));
    m_proc.start(exe, args);
    m_jobTimer.start(m_jobTimeoutSecs * 1000);
}
void DisksBackend::mountVolume(const QString& device,
                               const QString& mountHint) {
    QVariantMap vol = findVolume(device, mountHint);
    if (vol.isEmpty() || vol.value(QStringLiteral("mounted")).toBool()) {
        setStatus(QStringLiteral("That volume is already mounted or no longer listed."), true);
        emit changed(); return;
    }
    if (m_busy) {
        setStatus(QStringLiteral("Busy: %1 is still running.").arg(m_job), true);
        emit changed(); return;
    }
    QString udisks = trustedExe(QStringLiteral("udisksctl"));
    QString gio = trustedExe(QStringLiteral("gio"));
    if (!udisks.isEmpty())
        runAction(udisks, {QStringLiteral("mount"), QStringLiteral("-b"), device},
                  QStringLiteral("Mounting %1").arg(device),
                  QStringLiteral("Mounted %1.").arg(device));
    else if (!gio.isEmpty())
        runAction(gio, {QStringLiteral("mount"), QStringLiteral("-d"), device},
                  QStringLiteral("Mounting %1").arg(device),
                  QStringLiteral("Mounted %1.").arg(device));
    else {
        setStatus(QStringLiteral("Cannot mount: neither udisksctl nor gio is installed, and mounting directly needs administrator rights. Nothing was changed."), true);
        emit changed();
    }
}
void DisksBackend::unmountVolume(const QString& device,
                                 const QString& mountHint) {
    QVariantMap vol = findVolume(device, mountHint);
    if (!guardRemovable(vol, QStringLiteral("unmount"))) return;
    QString mountPoint = vol.value(QStringLiteral("mountPoint")).toString();
    QString udisks = trustedExe(QStringLiteral("udisksctl"));
    QString gio = trustedExe(QStringLiteral("gio"));
    QString umount = trustedExe(QStringLiteral("umount"));
    if (!udisks.isEmpty())
        runAction(udisks, {QStringLiteral("unmount"), QStringLiteral("-b"), device},
                  QStringLiteral("Unmounting %1").arg(mountPoint),
                  QStringLiteral("Unmounted %1. It is safe to remove the device.").arg(mountPoint));
    else if (!gio.isEmpty())
        runAction(gio, {QStringLiteral("mount"), QStringLiteral("-u"), mountPoint},
                  QStringLiteral("Unmounting %1").arg(mountPoint),
                  QStringLiteral("Unmounted %1. It is safe to remove the device.").arg(mountPoint));
    else if (!umount.isEmpty())
        runAction(umount, {mountPoint},
                  QStringLiteral("Unmounting %1").arg(mountPoint),
                  QStringLiteral("Unmounted %1. It is safe to remove the device.").arg(mountPoint));
    else {
        setStatus(QStringLiteral("Cannot unmount: no udisksctl, gio or umount tool is installed. Nothing was changed."), true);
        emit changed();
    }
}
void DisksBackend::ejectVolume(const QString& device,
                               const QString& mountHint) {
    QVariantMap vol = findVolume(device, mountHint);
    if (vol.isEmpty()) {
        setStatus(QStringLiteral("That volume is no longer listed — refresh and try again."), true);
        emit changed(); return;
    }
    if (vol.value(QStringLiteral("mounted")).toBool()) {
        if (!guardRemovable(vol, QStringLiteral("eject"))) return;
        // Unmount first, then power off / eject (chained in runAction).
        QString mountPoint = vol.value(QStringLiteral("mountPoint")).toString();
        QString udisks = trustedExe(QStringLiteral("udisksctl"));
        QString gio = trustedExe(QStringLiteral("gio"));
        if (!udisks.isEmpty()) {
            runAction(udisks, {QStringLiteral("unmount"), QStringLiteral("-b"), device},
                      QStringLiteral("Unmounting %1 before eject").arg(mountPoint),
                      QStringLiteral("Unmounted %1.").arg(mountPoint), device,
                      mountPoint);
            return;
        }
        if (!gio.isEmpty()) {
            runAction(gio, {QStringLiteral("mount"), QStringLiteral("-u"), mountPoint},
                      QStringLiteral("Unmounting %1 before eject").arg(mountPoint),
                      QStringLiteral("Unmounted %1.").arg(mountPoint), device,
                      mountPoint);
            return;
        }
        setStatus(QStringLiteral("Cannot eject: the volume is mounted and neither udisksctl nor gio is installed to unmount it. Nothing was changed."), true);
        emit changed(); return;
    }
    if (!vol.value(QStringLiteral("removable")).toBool()
            && vol.value(QStringLiteral("kind")).toString()
                   != QStringLiteral("rom")) {
        // power-off/eject on an internal partition can spin down
        // the whole system disk; only removable media ejects here.
        setStatus(QStringLiteral("Refused: %1 is not removable media — eject is only for external/optical devices. Nothing was changed.")
                      .arg(vol.value(QStringLiteral("name")).toString()), true);
        emit changed(); return;
    }
    if (m_busy) {
        setStatus(QStringLiteral("Busy: %1 is still running.").arg(m_job), true);
        emit changed(); return;
    }
    QString udisks = trustedExe(QStringLiteral("udisksctl"));
    QString eject = trustedExe(QStringLiteral("eject"));
    if (!udisks.isEmpty())
        runAction(udisks, {QStringLiteral("power-off"), QStringLiteral("-b"), device},
                  QStringLiteral("Ejecting %1").arg(device),
                  QStringLiteral("Ejected %1. It is safe to remove the device.").arg(device));
    else if (!eject.isEmpty())
        runAction(eject, {device},
                  QStringLiteral("Ejecting %1").arg(device),
                  QStringLiteral("Ejected %1. It is safe to remove the device.").arg(device));
    else {
        setStatus(QStringLiteral("Cannot eject: neither udisksctl nor eject is installed. Nothing was changed."), true);
        emit changed();
    }
}
void DisksBackend::checkSmart(const QString& device,
                              const QString& mountHint) {
    Q_UNUSED(mountHint) // SMART is per physical device, not per mount
    m_smartDevice = device;
    if (!device.startsWith(QStringLiteral("/dev/"))) {
        m_smartStatus = QStringLiteral("Not applicable — this is not a physical disk device");
        m_smartDetail = QStringLiteral("%1 has no SMART data to read.").arg(device);
        emit changed(); return;
    }
    QString smartctl = trustedExe(QStringLiteral("smartctl"));
    if (smartctl.isEmpty()) {
        m_smartStatus = QStringLiteral("Not available — smartctl is not installed");
        m_smartDetail = QStringLiteral("Install smartmontools to read this disk's SMART health. No health claim is made without it.");
        emit changed(); return;
    }
    if (m_busy) {
        setStatus(QStringLiteral("Busy: %1 is still running.").arg(m_job), true);
        emit changed(); return;
    }
    m_smartJob = true;
    m_smartStatus = QStringLiteral("Reading SMART data…");
    m_smartDetail.clear();
    runAction(smartctl,
              {QStringLiteral("-n"), QStringLiteral("standby"),
               QStringLiteral("-H"), device},
              QStringLiteral("Reading SMART data from %1").arg(device),
              QString());
}

void DisksBackend::destructiveAction(const QString& action,
                                     const QString& device,
                                     const QString& mountHint) {
    QVariantMap vol = findVolume(device, mountHint);
    if (vol.isEmpty()) {
        setStatus(QStringLiteral("Refused: that volume is no longer listed."), true);
    } else if (!vol.value(QStringLiteral("canUnmount")).toBool()
               && vol.value(QStringLiteral("mounted")).toBool()) {
        setStatus(QStringLiteral("Refused: %1 on %2 — system volumes are never modified here. Nothing was changed.")
                      .arg(action, vol.value(QStringLiteral("name")).toString()), true);
    } else {
        setStatus(QStringLiteral("Refused: %1 is not available in Glass Disks yet, so %2 was not modified. Nothing was changed.")
                      .arg(action, vol.value(QStringLiteral("name")).toString()), true);
    }
    emit changed();
}

void DisksBackend::revealVolume(const QString& device,
                                const QString& mountHint) {
    const QVariantMap vol = findVolume(device, mountHint);
    if (vol.isEmpty()) {
        setStatus(QStringLiteral("That volume is no longer listed — refresh and try again."), true);
        emit changed(); return;
    }
    const QString mountPoint =
        vol.value(QStringLiteral("mountPoint")).toString();
    if (!vol.value(QStringLiteral("mounted")).toBool()
            || mountPoint.isEmpty()) {
        setStatus(QStringLiteral("%1 is not mounted, so there is no folder to open. Use Volume + to mount it first.")
                      .arg(vol.value(QStringLiteral("name")).toString()),
                  true);
        emit changed(); return;
    }
    if (!QFileInfo(mountPoint).isDir()) {
        setStatus(QStringLiteral("Mount point %1 no longer exists — refresh and try again.")
                      .arg(mountPoint), true);
        emit changed(); return;
    }
    if (openUrlTrustedHandler(QUrl::fromLocalFile(mountPoint)))
        setStatus(QStringLiteral("Opened %1 in Files.").arg(mountPoint),
                  false);
    else
        setStatus(QStringLiteral("No file manager answered for %1. The mount point is unchanged.")
                      .arg(mountPoint), true);
    emit changed();
}
void DisksBackend::copyText(const QString& text, const QString& what) {
    if (text.isEmpty()) {
        setStatus(QStringLiteral("Nothing to copy — %1 is not reported for this volume.")
                      .arg(what), true);
        emit changed(); return;
    }
    auto* gui = qobject_cast<QGuiApplication*>(QCoreApplication::instance());
    if (!gui || !QGuiApplication::clipboard()) {
        setStatus(QStringLiteral("Clipboard is not available in this session, so %1 was not copied.")
                      .arg(what), true);
        emit changed(); return;
    }
    QGuiApplication::clipboard()->setText(text);
    setStatus(QStringLiteral("Copied %1: %2").arg(what, text.left(120)),
              false);
    emit changed();
}
QString DisksBackend::volumeInfoText(const QString& device,
                                     const QString& mountHint) const {
    const QVariantMap vol = findVolume(device, mountHint);
    if (vol.isEmpty()) return QString();
    auto get = [&vol](const char* key) {
        return vol.value(QLatin1String(key)).toString();
    };
    QStringList lines;
    lines << get("name");
    lines << QStringLiteral("Device: ") + get("device");
    lines << QStringLiteral("Mount Point: ")
        + (vol.value(QStringLiteral("mounted")).toBool()
               ? get("mountPoint") : QStringLiteral("Not mounted"));
    lines << QStringLiteral("Type: ") + get("fsType").toUpper()
        + (get("role").isEmpty() ? QString()
                                 : QStringLiteral(" ") + get("role"));
    lines << QStringLiteral("Capacity: ") + get("totalText");
    if (vol.value(QStringLiteral("mounted")).toBool()) {
        lines << QStringLiteral("Used: ") + get("usedText");
        lines << QStringLiteral("Available: ") + get("availText");
    }
    const QStringList subs = vol.value(QStringLiteral("subvolumes"))
                                 .toStringList();
    if (subs.size() > 1)
        lines << QStringLiteral("Subvolumes: ")
            + subs.join(QStringLiteral(", "));
    if (!get("model").isEmpty())
        lines << QStringLiteral("Model: ") + get("model");
    if (!get("uuid").isEmpty())
        lines << QStringLiteral("Volume UUID: ") + get("uuid");
    return lines.join(QLatin1Char('\n'));
}
