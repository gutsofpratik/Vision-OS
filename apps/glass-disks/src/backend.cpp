#include "backend.h"
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QSet>
#include <QStandardPaths>
#include <QStringList>
#include <QVariantMap>
#include <algorithm>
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
    QString out = s;
    out.replace(QStringLiteral("\\040"), QStringLiteral(" "));
    out.replace(QStringLiteral("\\011"), QStringLiteral("\t"));
    out.replace(QStringLiteral("\\012"), QStringLiteral("\n"));
    out.replace(QStringLiteral("\\134"), QStringLiteral("\\"));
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
struct BlockInfo {
    QString label, fstype, model, transport, type, uuid, parentPath, parentName;
    qint64 size = 0;
    bool removable = false, readOnly = false;
    QString mountPoint;
};
void collectBlocks(const QJsonArray& arr, QMap<QString, BlockInfo>& out,
                   const QString& parentPath = QString(),
                   const QString& parentName = QString()) {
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
        if (!path.isEmpty()) out.insert(path, info);
        QString display = !info.model.isEmpty() ? info.model
                        : !info.label.isEmpty() ? info.label : path;
        collectBlocks(o.value(QStringLiteral("children")).toArray(), out,
                      path, display);
    }
}
QMap<QString, BlockInfo> lsblkInfo() {
    QMap<QString, BlockInfo> out;
    QString exe = QStandardPaths::findExecutable(QStringLiteral("lsblk"));
    if (exe.isEmpty()) return out;
    QProcess p;
    p.start(exe, {QStringLiteral("-J"), QStringLiteral("-b"),
                  QStringLiteral("-o"),
                  QStringLiteral("NAME,PATH,TYPE,SIZE,FSTYPE,LABEL,"
                                 "MOUNTPOINT,RM,RO,TRAN,MODEL,UUID")});
    if (!p.waitForFinished(5000) || p.exitCode() != 0) return out;
    QJsonDocument doc = QJsonDocument::fromJson(p.readAllStandardOutput());
    collectBlocks(doc.object().value(QStringLiteral("blockdevices")).toArray(), out);
    return out;
}
} // namespace

DisksBackend::DisksBackend(QObject* parent) : QObject(parent) {
    connect(&m_proc, &QProcess::errorOccurred, this,
            [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart && m_busy) {
            disconnect(m_finishedConn);
            m_busy = false; m_smartJob = false;
            setStatus(QStringLiteral("Could not start disk tool: ")
                          + m_proc.errorString(), true);
            emit changed();
        }
    });
    refresh();
}

void DisksBackend::setStatus(const QString& text, bool error) {
    m_status = text; m_isError = error;
}
QVariantMap DisksBackend::findVolume(const QString& device) const {
    for (const QVariant& v : m_mounts) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("device")).toString() == device) return m;
    }
    return QVariantMap();
}
void DisksBackend::refresh() {
    m_mounts.clear();
    m_error.clear();
    QMap<QString, BlockInfo> blocks = lsblkInfo();
    QFile f(QStringLiteral("/proc/mounts"));
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_error = QStringLiteral("Could not read /proc/mounts, so mounted "
                                 "filesystems cannot be listed.");
        emit changed();
        return;
    }
    // Pseudo-filesystems with no storage behind them are not disks.
    static const QSet<QString> pseudo = {
        QStringLiteral("proc"), QStringLiteral("sysfs"), QStringLiteral("cgroup"),
        QStringLiteral("cgroup2"), QStringLiteral("devpts"), QStringLiteral("mqueue"),
        QStringLiteral("debugfs"), QStringLiteral("tracefs"), QStringLiteral("securityfs"),
        QStringLiteral("pstore"), QStringLiteral("bpf"), QStringLiteral("configfs"),
        QStringLiteral("fusectl"), QStringLiteral("hugetlbfs"), QStringLiteral("autofs"),
        QStringLiteral("binfmt_misc"), QStringLiteral("ramfs"), QStringLiteral("nsfs"),
        QStringLiteral("rpc_pipefs"), QStringLiteral("devtmpfs")};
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
        bool temporary = fsType == QStringLiteral("tmpfs")
            || fsType == QStringLiteral("overlay");
        QString group = temporary ? QStringLiteral("System & temporary")
