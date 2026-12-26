#include "backend.h"
#include "columns.h"
#include "gpu.h"
#include "sample.h"
#include <QSettings>
#include <QGuiApplication>
#include <QClipboard>
#include <QDir>
#include <QFile>
#include <QStorageInfo>
#include <QDateTime>
#include <QStandardPaths>
#include <algorithm>
#include <cerrno>
#include <csignal>
#include <cstring>
#include <pwd.h>
#include <unistd.h>

MonitorBackend::MonitorBackend(QObject* parent) : QObject(parent) {
    m_clock.start();
    QSettings settings;
    for (const QString& tab : monitorcolumns::tabs())
        m_visibleColumns.insert(tab, monitorcolumns::load(settings, tab));
    // Prime the delta baseline at construction (Pratik Dec 23:
    // figures must be live on first paint, never a sampling
    // placeholder). The QML Component.onCompleted refresh then
    // already has a real delta to show.
    refresh();
}

bool MonitorBackend::toggleColumn(const QString& tab, const QString& key) {
    const QStringList next = monitorcolumns::toggled(
        tab, m_visibleColumns.value(tab).toStringList(), key);
    if (next.isEmpty()) return false; // locked or unknown: refused
    m_visibleColumns.insert(tab, next);
    QSettings settings;
    monitorcolumns::save(settings, tab, next);
    emit columnsChanged();
    return true;
}

QStringList MonitorBackend::columnCatalog(const QString& tab) const {
    return monitorcolumns::catalog(tab);
}
QStringList MonitorBackend::defaultColumns(const QString& tab) const {
    return monitorcolumns::defaults(tab);
}

void MonitorBackend::resetColumns(const QString& tab) {
    if (!monitorcolumns::isKnownTab(tab)) return;
    m_visibleColumns.insert(tab, monitorcolumns::defaults(tab));
    QSettings settings;
    monitorcolumns::clear(settings, tab);
    emit columnsChanged();
}

static QString human(qint64 kb) { // input KiB
    if (kb >= 1024 * 1024) return QString::number(kb / 1048576.0, 'f', 2) + QStringLiteral(" GB");
    if (kb >= 1024) return QString::number(kb / 1024.0, 'f', 0) + QStringLiteral(" MB");
    return QString::number(kb) + QStringLiteral(" KB");
}
static QString humanBytes(qint64 b) {
    if (b < 0) return QStringLiteral("—");
    if (b >= qint64(1) << 30) return QString::number(b / 1073741824.0, 'f', 2) + QStringLiteral(" GB");
    if (b >= qint64(1) << 20) return QString::number(b / 1048576.0, 'f', 1) + QStringLiteral(" MB");
    if (b >= 1024) return QString::number(b / 1024.0, 'f', 0) + QStringLiteral(" KB");
    return QString::number(b) + QStringLiteral(" B");
}
static QString humanRate(double bytesPerSec) {
    if (bytesPerSec < 0) return QStringLiteral("0 B/s");
    return humanBytes(qint64(bytesPerSec)) + QStringLiteral("/s");
}
// Count-per-second footer figures (disk operations, packets):
// plain count, one decimal only while small enough to matter.
static QString humanPerSec(double perSec) {
    if (perSec < 0) return QStringLiteral("0");
    return perSec < 10 ? QString::number(perSec, 'f', 1)
                       : QString::number(qint64(perSec + 0.5));
}
static QString readTrim(const QString& path) {
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return QString();
    return QString::fromUtf8(f.readAll()).trimmed();
}
static void pushHistory(QVariantList& h, double v) {
    h.append(v);
    while (h.size() > 60) h.removeFirst();
}

void MonitorBackend::refresh() {
    m_elapsedSec = m_clock.restart() / 1000.0;
    const bool haveDelta = m_cpuReady || !m_prevCpu.isEmpty();

    // --- CPU total + per-core from /proc/stat deltas
    QFile sf(QStringLiteral("/proc/stat"));
    QHash<QString, CpuTimes> now;
    if (sf.open(QIODevice::ReadOnly)) {
        for (const QByteArray& line : sf.readAll().split('\n')) {
            if (!line.startsWith("cpu")) continue;
            QList<QByteArray> f = line.simplified().split(' ');
            if (f.size() < 5) continue;
            CpuTimes t;
            for (int i = 1; i < f.size() && i <= 8; i++) t.total += f[i].toLongLong(); // guest fields already in user/nice
            t.user = f[1].toLongLong() + f[2].toLongLong();          // user + nice
            t.system = f[3].toLongLong() + (f.size() > 6 ? f[6].toLongLong() : 0)
                     + (f.size() > 7 ? f[7].toLongLong() : 0);       // system+irq+softirq
            t.idle = f[4].toLongLong() + (f.size() > 5 ? f[5].toLongLong() : 0);
            now.insert(QString::fromLatin1(f[0]), t);
        }
    }
    m_perCore.clear();
    QStringList cores = now.keys();
    cores.removeAll(QStringLiteral("cpu"));
    std::sort(cores.begin(), cores.end(), [](const QString& a, const QString& b) {
        return a.mid(3).toInt() < b.mid(3).toInt(); });
    auto percent = [this](const QString& key, const CpuTimes& cur) -> double {
        auto it = m_prevCpu.find(key);
        if (it == m_prevCpu.end()) return -1;
        qint64 dTotal = cur.total - it->total, dIdle = cur.idle - it->idle;
        if (dTotal <= 0) return -1;
        return qBound(0.0, 100.0 * double(dTotal - dIdle) / double(dTotal), 100.0);
    };
    if (now.contains(QStringLiteral("cpu"))) {
        const CpuTimes& cur = now[QStringLiteral("cpu")];
        double p = percent(QStringLiteral("cpu"), cur);
        auto prev = m_prevCpu.find(QStringLiteral("cpu"));
        if (p >= 0 && prev != m_prevCpu.end()) {
            qint64 d = cur.total - prev->total;
            m_cpu = p; m_cpuReady = true;
            m_cpuUser = 100.0 * double(cur.user - prev->user) / double(d);
            m_cpuSystem = 100.0 * double(cur.system - prev->system) / double(d);
            m_cpuIdle = 100.0 * double(cur.idle - prev->idle) / double(d);
            pushHistory(m_history, p);
        }
    }
    for (const QString& core : cores) {
        double p = percent(core, now[core]);
        m_perCore.append(QVariantMap{{QStringLiteral("name"), core},
                                     {QStringLiteral("percent"), p < 0 ? 0.0 : p}});
    }
    qint64 totalTicks = now.contains(QStringLiteral("cpu")) ? now[QStringLiteral("cpu")].total : 0;
    qint64 dTotalTicks = totalTicks - m_prevTotalTicks;
    int coreCount = qMax(1, cores.size());

    // --- Memory / swap / pressure
    QHash<QString, qint64> mem;
    QFile mi(QStringLiteral("/proc/meminfo"));
    if (mi.open(QIODevice::ReadOnly)) {
        for (const QByteArray& line : mi.readAll().split('\n')) {
            int colon = line.indexOf(':');
            if (colon <= 0) continue;
            mem.insert(QString::fromLatin1(line.left(colon)),
                       line.mid(colon + 1).trimmed().split(' ').value(0).toLongLong());
        }
    }
    qint64 total = mem.value(QStringLiteral("MemTotal"));
    qint64 avail = mem.value(QStringLiteral("MemAvailable"));
    qint64 swapTotal = mem.value(QStringLiteral("SwapTotal"));
    qint64 swapFree = mem.value(QStringLiteral("SwapFree"));
    m_total = human(total); m_used = human(total - avail);
    m_memPercent = total > 0 ? 100.0 * double(total - avail) / double(total) : 0;
    pushHistory(m_memHistory, m_memPercent);
    m_swap = swapTotal > 0 ? human(swapTotal - swapFree) + QStringLiteral(" of ") + human(swapTotal)
                           : QStringLiteral("none configured");
    m_swapPercent = swapTotal > 0 ? 100.0 * double(swapTotal - swapFree) / double(swapTotal) : 0;
    // mac Memory footer, mapped honestly (see backend.h): Cached
    // Files, App Memory (anonymous pages), Compressed (zswap-held
    // pages at uncompressed size; absent line = not reported).
    m_memCached = human(mem.value(QStringLiteral("Cached")));
    m_memApp = human(mem.value(QStringLiteral("AnonPages")));
    m_memCompressed = mem.contains(QStringLiteral("Zswapped"))
        ? human(mem.value(QStringLiteral("Zswapped")))
        : QStringLiteral("Not reported");
    // Honest Linux breakdown (no macOS "wired/compressed" invention).
    auto row = [&mem](const QString& label, const QString& key, const QString& note) {
        qint64 v = mem.value(key);
        return QVariantMap{{QStringLiteral("label"), label},
                           {QStringLiteral("value"), human(v)},
                           {QStringLiteral("kb"), v},
                           {QStringLiteral("note"), note}};
    };
    m_memBreakdown = {
        row(QStringLiteral("Used"), QStringLiteral(""), QStringLiteral("total − available")),
        row(QStringLiteral("Cached"), QStringLiteral("Cached"), QStringLiteral("page cache, reclaimable")),
        row(QStringLiteral("Buffers"), QStringLiteral("Buffers"), QStringLiteral("block-device buffers")),
        row(QStringLiteral("Shared"), QStringLiteral("Shmem"), QStringLiteral("tmpfs + shared memory")),
        row(QStringLiteral("Active"), QStringLiteral("Active"), QStringLiteral("recently used pages")),
        row(QStringLiteral("Inactive"), QStringLiteral("Inactive"), QStringLiteral("candidates for reclaim")),
        row(QStringLiteral("Slab reclaimable"), QStringLiteral("SReclaimable"), QStringLiteral("kernel caches")),
    };
    m_memBreakdown[0] = QVariantMap{{QStringLiteral("label"), QStringLiteral("Used")},
        {QStringLiteral("value"), human(total - avail)}, {QStringLiteral("kb"), total - avail},
        {QStringLiteral("note"), QStringLiteral("total − available")}};
    QString psi = readTrim(QStringLiteral("/proc/pressure/memory"));
    m_memPressure = QStringLiteral("not reported by this kernel");
    for (const QString& line : psi.split(QLatin1Char('\n'))) {
        if (line.startsWith(QStringLiteral("some"))) {
            for (const QString& tok : line.split(QLatin1Char(' ')))
                if (tok.startsWith(QStringLiteral("avg10=")))
                    m_memPressure = QStringLiteral("some %1% of the last 10 s stalled on memory")
                                        .arg(tok.mid(6));
        }
    }
    QFile la(QStringLiteral("/proc/loadavg"));
    if (la.open(QIODevice::ReadOnly)) {
        QStringList f = QString::fromLatin1(la.readAll()).split(QLatin1Char(' '));
        if (f.size() >= 3) m_load = f[0] + QStringLiteral(", ") + f[1] + QStringLiteral(", ") + f[2];
    }
    QString up = readTrim(QStringLiteral("/proc/uptime")).split(QLatin1Char(' ')).value(0);
    qint64 upSec = qint64(up.toDouble());
    m_uptime = upSec >= 86400
        ? QStringLiteral("%1d %2h").arg(upSec / 86400).arg((upSec % 86400) / 3600)
        : QStringLiteral("%1h %2m").arg(upSec / 3600).arg((upSec % 3600) / 60);

    // --- Energy: battery / AC / cpufreq / thermals (absent stays absent)
    m_batteryPresent = false; m_batteryPercent = -1;
    m_batteryStatus = QStringLiteral("No battery reported");
    m_batteryDetail = QStringLiteral("This machine exposes no battery in /sys/class/power_supply (desktop or VM).");
    m_acStatus = QStringLiteral("AC state not reported");
    QDir psDir(QStringLiteral("/sys/class/power_supply"));
    for (const QString& e : psDir.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        QString base = psDir.path() + QLatin1Char('/') + e;
        QString type = readTrim(base + QStringLiteral("/type"));
        if (type == QStringLiteral("Mains")) {
            QString online = readTrim(base + QStringLiteral("/online"));
            if (!online.isEmpty())
                m_acStatus = online == QStringLiteral("1") ? QStringLiteral("Power adapter connected")
                                                            : QStringLiteral("Running on battery");
        } else if (type == QStringLiteral("Battery") && !m_batteryPresent) {
            m_batteryPresent = true;
            bool capOk = false;
            const int cap = readTrim(base + QStringLiteral("/capacity")).toInt(&capOk);
            m_batteryPercent = capOk ? qBound(0, cap, 100) : -1;
            QString st = readTrim(base + QStringLiteral("/status"));
            m_batteryStatus = st.isEmpty() ? QStringLiteral("Battery") : st;
            qint64 powerUw = readTrim(base + QStringLiteral("/power_now")).toLongLong();
            qint64 energyNow = readTrim(base + QStringLiteral("/energy_now")).toLongLong();
            qint64 energyFull = readTrim(base + QStringLiteral("/energy_full")).toLongLong();
            QStringList bits;
            if (powerUw > 0) bits << QStringLiteral("%1 W").arg(powerUw / 1e6, 0, 'f', 1);
            if (powerUw > 0 && energyNow > 0 && st == QStringLiteral("Discharging"))
                bits << QStringLiteral("about %1 h left").arg(double(energyNow) / double(powerUw), 0, 'f', 1);
            if (powerUw > 0 && energyFull > energyNow && st == QStringLiteral("Charging"))
                bits << QStringLiteral("about %1 h to full")
                            .arg(double(energyFull - energyNow) / double(powerUw), 0, 'f', 1);
            QString cycles = readTrim(base + QStringLiteral("/cycle_count"));
            if (!cycles.isEmpty() && cycles != QStringLiteral("0"))
                bits << QStringLiteral("%1 cycles").arg(cycles);
            m_batteryDetail = bits.isEmpty() ? QStringLiteral("No power draw reported by the battery.")
                                             : bits.join(QStringLiteral(" · "));
            pushHistory(m_batteryHistory, m_batteryPercent);
        }
    }
    {   // CPU frequency: cpufreq sysfs, else /proc/cpuinfo MHz
        m_governor.clear();
        qint64 sumKhz = 0; int n = 0;
        QDir cpuDir(QStringLiteral("/sys/devices/system/cpu"));
        for (const QString& e : cpuDir.entryList({QStringLiteral("cpu[0-9]*")}, QDir::Dirs)) {
            QString f = readTrim(cpuDir.path() + QLatin1Char('/') + e
                                 + QStringLiteral("/cpufreq/scaling_cur_freq"));
            if (!f.isEmpty()) { sumKhz += f.toLongLong(); n++; }
            if (m_governor.isEmpty())
                m_governor = readTrim(cpuDir.path() + QLatin1Char('/') + e
                                      + QStringLiteral("/cpufreq/scaling_governor"));
        }
        if (n > 0) m_cpuFreq = QStringLiteral("%1 GHz average").arg(sumKhz / double(n) / 1e6, 0, 'f', 2);
        else {
            QFile ci(QStringLiteral("/proc/cpuinfo"));
            double mhz = 0; int c = 0;
            if (ci.open(QIODevice::ReadOnly))
                for (const QByteArray& line : ci.readAll().split('\n'))
                    if (line.startsWith("cpu MHz")) { mhz += line.split(':').value(1).toDouble(); c++; }
            m_cpuFreq = c > 0 ? QStringLiteral("%1 GHz average").arg(mhz / c / 1000.0, 0, 'f', 2)
                              : QStringLiteral("frequency not reported");
        }
        if (m_governor.isEmpty()) m_governor = QStringLiteral("governor not reported");
    }
    m_thermals.clear();
    QDir thDir(QStringLiteral("/sys/class/thermal"));
    for (const QString& e : thDir.entryList({QStringLiteral("thermal_zone*")}, QDir::Dirs)) {
        QString base = thDir.path() + QLatin1Char('/') + e;
        QString temp = readTrim(base + QStringLiteral("/temp"));
        if (temp.isEmpty()) continue;
        m_thermals.append(QVariantMap{
            {QStringLiteral("name"), readTrim(base + QStringLiteral("/type"))},
            {QStringLiteral("temp"), QStringLiteral("%1 °C").arg(temp.toDouble() / 1000.0, 0, 'f', 0)}});
    }

    // --- Disk: /proc/diskstats deltas (whole disks for totals)
    auto isWholeDisk = [](const QString& name) {
        if (name.startsWith(QStringLiteral("loop")) || name.startsWith(QStringLiteral("ram")))
            return false;
        if (name.contains(QLatin1Char('p')) && (name.startsWith(QStringLiteral("nvme"))
            || name.startsWith(QStringLiteral("mmcblk")) || name.startsWith(QStringLiteral("pmem"))))
            return false; // partition of nvme/mmc/pmem
        // sdX / vdX / xvdX partitions end in a digit; whole disks do not
        if ((name.startsWith(QStringLiteral("sd")) || name.startsWith(QStringLiteral("vd"))
             || name.startsWith(QStringLiteral("xvd")) || name.startsWith(QStringLiteral("hd")))
            && name.back().isDigit())
            return false;
        return !name.startsWith(QStringLiteral("dm-"));
    };
    QHash<QString, IoPrev> diskNow, diskOpsNow;
    double diskReadRate = -1, diskWriteRate = -1;
    double diskReadsPerSec = -1, diskWritesPerSec = -1;
    QFile ds(QStringLiteral("/proc/diskstats"));
    if (ds.open(QIODevice::ReadOnly)) {
        for (const QByteArray& line : ds.readAll().split('\n')) {
            QList<QByteArray> f = line.simplified().split(' ');
            if (f.size() < 14) continue;
            QString name = QString::fromLatin1(f[2]);
            if (!isWholeDisk(name)) continue;
            // sectors read f[5], sectors written f[9]; sector = 512 B
            diskNow.insert(name, {f[5].toLongLong() * 512, f[9].toLongLong() * 512});
            // reads/writes completed f[3]/f[7] (mac Reads/Writes /s)
            diskOpsNow.insert(name, {f[3].toLongLong(), f[7].toLongLong()});
        }
    }
    m_disks.clear();
    {
        double rSum = 0, wSum = 0, rOps = 0, wOps = 0; bool any = false;
        QStringList names = diskNow.keys(); names.sort();
        for (const QString& name : names) {
            const IoPrev& cur = diskNow[name];
            double rr = -1, wr = -1;
            auto prev = m_prevDisk.find(name);
            if (prev != m_prevDisk.end() && m_elapsedSec > 0) {
                rr = qMax(0.0, double(cur.read - prev->read) / m_elapsedSec);
                wr = qMax(0.0, double(cur.write - prev->write) / m_elapsedSec);
                rSum += rr; wSum += wr; any = true;
                auto prevOps = m_prevDiskOps.find(name);
                if (prevOps != m_prevDiskOps.end()) {
                    rOps += qMax(0.0, double(diskOpsNow[name].read
                                             - prevOps->read) / m_elapsedSec);
                    wOps += qMax(0.0, double(diskOpsNow[name].write
                                             - prevOps->write) / m_elapsedSec);
                }
            }
            m_disks.append(QVariantMap{{QStringLiteral("name"), name},
                {QStringLiteral("readRate"), humanRate(rr)},
                {QStringLiteral("writeRate"), humanRate(wr)},
                {QStringLiteral("readTotal"), humanBytes(cur.read)},
                {QStringLiteral("writeTotal"), humanBytes(cur.write)},
                {QStringLiteral("rateKb"), rr < 0 ? 0.0 : (rr + wr) / 1024.0}});
        }
        if (any) { diskReadRate = rSum; diskWriteRate = wSum;
                   diskReadsPerSec = rOps; diskWritesPerSec = wOps;
                   pushHistory(m_diskHistory, (rSum + wSum) / 1024.0); }
    }
    m_diskReadRate = humanRate(diskReadRate);
    m_diskWriteRate = humanRate(diskWriteRate);
    m_diskReadsPerSec = humanPerSec(diskReadsPerSec);
    m_diskWritesPerSec = humanPerSec(diskWritesPerSec);
    m_prevDisk = diskNow;
    m_prevDiskOps = diskOpsNow;
    m_volumes.clear();
    {
        QSet<QString> seen;
        QList<QVariantMap> vols;
        for (const QStorageInfo& v : QStorageInfo::mountedVolumes()) {
            if (!v.isReady() || v.bytesTotal() <= 0) continue;
            QString fs = QString::fromLatin1(v.fileSystemType());
            if (fs == QStringLiteral("tmpfs") || fs == QStringLiteral("devtmpfs")
                || fs == QStringLiteral("squashfs") || fs == QStringLiteral("proc")
                || fs == QStringLiteral("sysfs") || fs.isEmpty())
                continue;
            if (seen.contains(v.rootPath())) continue;
            seen.insert(v.rootPath());
            double pct = 100.0 * double(v.bytesTotal() - v.bytesAvailable()) / double(v.bytesTotal());
            vols.append(QVariantMap{{QStringLiteral("name"), v.displayName()},
                {QStringLiteral("mount"), v.rootPath()},
                {QStringLiteral("used"), humanBytes(v.bytesTotal() - v.bytesAvailable())},
                {QStringLiteral("total"), humanBytes(v.bytesTotal())},
                {QStringLiteral("avail"), humanBytes(v.bytesAvailable())},
                {QStringLiteral("percent"), pct}});
        }
        std::sort(vols.begin(), vols.end(), [](const QVariantMap& a, const QVariantMap& b) {
            return a.value(QStringLiteral("percent")).toDouble()
                 > b.value(QStringLiteral("percent")).toDouble(); });
        for (int i = 0; i < qMin(6, vols.size()); i++) m_volumes.append(vols[i]);
    }

    // --- Network: /proc/net/dev deltas (loopback listed, excluded from totals)
    QHash<QString, IoPrev> netNow;
    QHash<QString, QPair<qint64, qint64>> netPackets;
    QHash<QString, QPair<qint64, qint64>> netErrors, netDropped;
    QFile nd(QStringLiteral("/proc/net/dev"));
    if (nd.open(QIODevice::ReadOnly)) {
        for (const QByteArray& line : nd.readAll().split('\n')) {
            int colon = line.indexOf(':');
            if (colon <= 0) continue;
            QString name = QString::fromLatin1(line.left(colon).trimmed());
            QList<QByteArray> f = line.mid(colon + 1).simplified().split(' ');
            if (f.size() < 16) continue;
            netNow.insert(name, {f[0].toLongLong(), f[8].toLongLong()}); // rx, tx bytes
            netPackets.insert(name, {f[1].toLongLong(), f[9].toLongLong()});
            netErrors.insert(name, {f[2].toLongLong(), f[10].toLongLong()});
            netDropped.insert(name, {f[3].toLongLong(), f[11].toLongLong()});
        }
    }
    m_interfaces.clear();
    {
        double rxSum = 0, txSum = 0, pktIn = 0, pktOut = 0; bool any = false;
        QStringList names = netNow.keys(); names.sort();
        for (const QString& name : names) {
            const IoPrev& cur = netNow[name];
            double rr = -1, tr = -1;
            auto prev = m_prevNet.find(name);
            if (prev != m_prevNet.end() && m_elapsedSec > 0) {
                rr = qMax(0.0, double(cur.read - prev->read) / m_elapsedSec);
                tr = qMax(0.0, double(cur.write - prev->write) / m_elapsedSec);
                if (name != QStringLiteral("lo")) {
                    rxSum += rr; txSum += tr; any = true;
                    auto prevPkt = m_prevNetPackets.find(name);
                    if (prevPkt != m_prevNetPackets.end()) {
                        pktIn += qMax(0.0, double(netPackets[name].first
                                                  - prevPkt->read) / m_elapsedSec);
                        pktOut += qMax(0.0, double(netPackets[name].second
                                                   - prevPkt->write) / m_elapsedSec);
                    }
                }
            }
            // MTU / link state from sysfs; absent stays absent ("—").
            const QString sysNet = QStringLiteral("/sys/class/net/") + name;
            bool mtuOk = false;
            const int mtu = readTrim(sysNet + QStringLiteral("/mtu")).toInt(&mtuOk);
            const QString oper = readTrim(sysNet + QStringLiteral("/operstate"));
            m_interfaces.append(QVariantMap{{QStringLiteral("name"), name},
                {QStringLiteral("rxRate"), humanRate(rr)},
                {QStringLiteral("txRate"), humanRate(tr)},
                {QStringLiteral("rxTotal"), humanBytes(cur.read)},
                {QStringLiteral("txTotal"), humanBytes(cur.write)},
                {QStringLiteral("packets"), QStringLiteral("%1 in · %2 out")
                    .arg(netPackets[name].first).arg(netPackets[name].second)},
                {QStringLiteral("errors"), QStringLiteral("%1 in · %2 out")
                    .arg(netErrors[name].first).arg(netErrors[name].second)},
                {QStringLiteral("dropped"), QStringLiteral("%1 in · %2 out")
                    .arg(netDropped[name].first).arg(netDropped[name].second)},
                {QStringLiteral("mtu"), mtuOk ? mtu : -1},
                {QStringLiteral("operstate"),
                 oper.isEmpty() ? QStringLiteral("—") : oper},
                // Numeric companions so header sorting is by value,
                // not by the humanised string ("9 KB/s" > "10 MB/s").
                {QStringLiteral("rxRateKb"), rr < 0 ? -1.0 : rr / 1024.0},
                {QStringLiteral("txRateKb"), tr < 0 ? -1.0 : tr / 1024.0},
                {QStringLiteral("rxTotalKb"), cur.read / 1024.0},
                {QStringLiteral("txTotalKb"), cur.write / 1024.0},
                {QStringLiteral("packetsTotal"),
                 double(netPackets[name].first + netPackets[name].second)},
                {QStringLiteral("errorsTotal"),
                 double(netErrors[name].first + netErrors[name].second)},
                {QStringLiteral("droppedTotal"),
                 double(netDropped[name].first + netDropped[name].second)},
                {QStringLiteral("rateKb"), rr < 0 ? 0.0 : (rr + tr) / 1024.0}});
        }
        m_netRxRate = humanRate(any ? rxSum : -1);
        m_netTxRate = humanRate(any ? txSum : -1);
        m_netPacketsInPerSec = humanPerSec(any ? pktIn : -1);
        m_netPacketsOutPerSec = humanPerSec(any ? pktOut : -1);
        if (any) pushHistory(m_netHistory, (rxSum + txSum) / 1024.0);
    }
    m_prevNet = netNow;
    m_prevNetPackets.clear();
    for (auto it = netPackets.constBegin(); it != netPackets.constEnd(); ++it)
        m_prevNetPackets.insert(it.key(), {it.value().first, it.value().second});

    // --- Processes
    struct Row { int pid; QString name, user, state; qint64 rss; double cpu;
                 QString processName, appName, iconPath, groupKey; bool isApp = false;
                 qint64 cpuTicks = 0; int threads = 0;
                 qint64 ioRead = -1, ioWrite = -1;
                 double ioReadRate = -1, ioWriteRate = -1;
                 int uid = -1; int ppid = 0;
                 double gpuPercent = -1; qint64 gpuMemBytes = -1;
                 qint64 swapKb = 0; double wakeUps = -1; };
    QList<Row> rows;
    QHash<int, qint64> procTicks, procStarts, procCtxt;
    QHash<int, IoPrev> procIo;
    // GPU fdinfo is scanned only while a GPU column is visible on
    // some tab: walking every process's fd table each refresh is
    // real work, and the columns are opt-in (not defaults). When
    // hidden, prev samples are dropped so re-enabling starts from
    // an honest first sample instead of a stale, inflated delta.
    bool gpuWanted = false;
    for (const QVariant& cols : m_visibleColumns) {
        const QStringList keys = cols.toStringList();
        if (keys.contains(QStringLiteral("gpuPercent"))
            || keys.contains(QStringLiteral("gpuMemKb")))
            gpuWanted = true;
    }
    if (!gpuWanted) m_prevProcGpuNs.clear();
    QHash<int, qint64> procGpuNs;
    QHash<int, QString> userCache;
    const long hz = sysconf(_SC_CLK_TCK) > 0 ? sysconf(_SC_CLK_TCK) : 100;
    m_threadCount = 0;
    int scannedProcesses = 0;
    for (const QString& e : QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool ok = false; int pid = e.toInt(&ok); if (!ok) continue;
        ++scannedProcesses;
        QFile st(QStringLiteral("/proc/") + e + QStringLiteral("/status"));
        if (!st.open(QIODevice::ReadOnly)) continue;
        QString name; qint64 rss = 0, swapKb = 0, ctxt = -1; int uid = -1;
        for (const QByteArray& line : st.readAll().split('\n')) {
            if (line.startsWith("Name:")) name = QString::fromUtf8(line.mid(5).trimmed());
            else if (line.startsWith("VmRSS:")) rss = line.split(':').value(1).trimmed().split(' ').value(0).toLongLong();
            // VmSwap: pages of this process held in swap — the
            // honest Linux figure for the mac Compressed Mem slot
            // (per-process zswap residency is not exposed).
            else if (line.startsWith("VmSwap:")) swapKb = line.split(':').value(1).trimmed().split(' ').value(0).toLongLong();
            else if (line.startsWith("Uid:")) uid = line.split(':').value(1).trimmed().split(' ').value(0).toInt();
            // Context switches (voluntary + nonvoluntary) feed the
            // Wake Ups /s column in the mac Idle Wake Ups slot;
            // labelled for what Linux actually counts, not "idle".
            else if (line.startsWith("voluntary_ctxt_switches:"))
                ctxt = qMax<qint64>(0, ctxt) + line.split(':').value(1).trimmed().toLongLong();
            else if (line.startsWith("nonvoluntary_ctxt_switches:"))
                ctxt = qMax<qint64>(0, ctxt) + line.split(':').value(1).trimmed().toLongLong();
        }
        qint64 ticks = 0; int threads = 0; int ppid = 0; QString state;
        qint64 startTicks = 0;
        QFile ps(QStringLiteral("/proc/") + e + QStringLiteral("/stat"));
        if (ps.open(QIODevice::ReadOnly)) {
            QByteArray raw = ps.readAll();
            int close = raw.lastIndexOf(')');
            if (close >= 0) {
                QList<QByteArray> f = raw.mid(close + 2).simplified().split(' ');
                if (f.size() > 17) {
                    state = QString::fromLatin1(f[0]);
                    ppid = f[1].toInt();
                    ticks = f[11].toLongLong() + f[12].toLongLong();
                    threads = f[17].toInt();
                    if (f.size() > 19) startTicks = f[19].toLongLong();
                }
            }
        }
        m_threadCount += threads;
        procTicks.insert(pid, ticks);
        // PID reused since last sample: deltas against the dead
        // process would be garbage (negative/huge), so treat the
        // new process as a first sample.
        const bool reused = m_procStartTicks.contains(pid)
            && startTicks != 0
            && m_procStartTicks.value(pid) != startTicks;
        if (startTicks != 0) procStarts.insert(pid, startTicks);
        double cpu = 0;
        auto prev = m_prevProcTicks.find(pid);
        if (!reused && prev != m_prevProcTicks.end() && dTotalTicks > 0)
            cpu = qBound(0.0, 100.0 * double(ticks - *prev) * coreCount / double(dTotalTicks),
                         100.0 * coreCount);
        double wakeUps = -1; // first sample / unreported: "—", not 0
        if (ctxt >= 0) {
            procCtxt.insert(pid, ctxt);
            auto prevCtxt = m_prevProcCtxt.find(pid);
            if (!reused && prevCtxt != m_prevProcCtxt.end()
                    && m_elapsedSec > 0 && ctxt >= *prevCtxt)
                wakeUps = double(ctxt - *prevCtxt) / m_elapsedSec;
        }
        qint64 ioRead = -1, ioWrite = -1;
        QFile io(QStringLiteral("/proc/") + e + QStringLiteral("/io"));
        if (io.open(QIODevice::ReadOnly)) {
            for (const QByteArray& line : io.readAll().split('\n')) {
                if (line.startsWith("read_bytes:")) ioRead = line.split(':').value(1).trimmed().toLongLong();
                else if (line.startsWith("write_bytes:")) ioWrite = line.split(':').value(1).trimmed().toLongLong();
            }
        }
        procIo.insert(pid, {ioRead, ioWrite});
        double ioRR = -1, ioWR = -1;
        auto prevIo = m_prevProcIo.find(pid);
        if (!reused && prevIo != m_prevProcIo.end() && m_elapsedSec > 0
            && ioRead >= 0 && prevIo->read >= 0) {
            ioRR = qMax(0.0, double(ioRead - prevIo->read) / m_elapsedSec);
            ioWR = qMax(0.0, double(ioWrite - prevIo->write) / m_elapsedSec);
        }
        double gpuPercent = -1;
        qint64 gpuMemBytes = -1;
        if (gpuWanted) {
            // DRM clients only: the fd symlink names the device
            // (/dev/dri/cardN, renderDN); fdinfo of anything else
            // carries no GPU stats and is not read. An unreadable
            // fd table (another user's process) stays unknown.
            const QString procDir = QStringLiteral("/proc/") + e;
            QDir fdDir(procDir + QStringLiteral("/fd"));
            if (fdDir.isReadable()) {
                QList<monitorgpu::Client> clients;
                for (const QString& fd : fdDir.entryList(
                         QDir::Files | QDir::System
                         | QDir::NoDotAndDotDot)) {
                    const QString target = QFileInfo(
                        fdDir.filePath(fd)).symLinkTarget();
                    if (!target.contains(QStringLiteral("/dri/")))
                        continue;
                    QFile info(procDir + QStringLiteral("/fdinfo/")
                               + fd);
                    if (info.open(QIODevice::ReadOnly))
                        clients.append(monitorgpu::parseFdinfo(
                            info.readAll()));
                }
                const monitorgpu::Totals gpu =
                    monitorgpu::aggregate(clients);
                gpuMemBytes = gpu.memoryBytes;
                if (gpu.clients == 0) {
                    gpuPercent = 0; // scanned: no GPU client
                } else if (gpu.engineNs >= 0) {
                    procGpuNs.insert(pid, gpu.engineNs);
                    auto prevGpu = m_prevProcGpuNs.find(pid);
                    if (!reused && prevGpu != m_prevProcGpuNs.end())
                        gpuPercent = monitorgpu::percent(
                            *prevGpu, gpu.engineNs, m_elapsedSec);
                }
                // Client present but engines unreported (driver
                // without fdinfo stats): percent stays unknown.
            }
        }
        QString user = userCache.value(uid);
        if (user.isEmpty() && uid >= 0) {
            if (passwd* pw = getpwuid(uid_t(uid))) user = QString::fromLocal8Bit(pw->pw_name);
            else user = QString::number(uid);
            userCache.insert(uid, user);
        }
        if (rss > 0) {
            // mac rows name the owning app: resolve exe/cmdline
            // against installed .desktop entries (src/appmap.*).
            // Unmatched processes keep their executable basename;
            // comm (15-char truncated) is the last resort only.
            const QString procDir = QStringLiteral("/proc/") + e;
            const QString exeTarget =
                QFileInfo(procDir + QStringLiteral("/exe")).symLinkTarget();
            QStringList cmdline;
            QFile cf(procDir + QStringLiteral("/cmdline"));
            if (cf.open(QIODevice::ReadOnly))
                for (const QByteArray& part : cf.readAll().split('\0'))
                    if (!part.isEmpty())
                        cmdline << QString::fromUtf8(part);
            const QString exeBase =
                monitorapp::exeBaseName(exeTarget, cmdline, name);
            // System-app identity needs the executable's real
            // location to vouch (trusted install path), not just
            // a matching basename: ~/glass-music is not Music.
            const monitorapp::AppInfo app = m_appMap.lookup(
                exeBase,
                monitorapp::exeIdentityPath(exeTarget, cmdline));
            Row row{pid, app.isApp ? app.appName : exeBase, user, state,
                    rss, cpu, name, app.appName, app.iconPath,
                    app.isApp ? QStringLiteral("app:") + app.appName
                              : QStringLiteral("exe:") + exeBase,
                    app.isApp};
            row.cpuTicks = ticks; row.threads = threads;
            row.ioRead = ioRead; row.ioWrite = ioWrite;
            row.ioReadRate = ioRR; row.ioWriteRate = ioWR;
            row.uid = uid; row.ppid = ppid;
            row.gpuPercent = gpuPercent; row.gpuMemBytes = gpuMemBytes;
            row.swapKb = swapKb; row.wakeUps = wakeUps;
            rows.append(row);
        }
    }
    // Footer Processes = every process on the system (kernel
    // threads included), not just the rss>0 rows listed/grouped.
    m_processCount = scannedProcesses;
    std::sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) {
        return a.cpu != b.cpu ? a.cpu > b.cpu : a.rss > b.rss; });
    m_procs.clear();
    for (int i = 0; i < qMin(600, rows.size()); i++) {
        const Row& r = rows[i];
        double cpuSec = double(r.cpuTicks) / double(hz);
        QString cpuTime = cpuSec >= 3600
            ? QStringLiteral("%1:%2:%3").arg(int(cpuSec) / 3600)
                  .arg((int(cpuSec) % 3600) / 60, 2, 10, QLatin1Char('0'))
                  .arg(int(cpuSec) % 60, 2, 10, QLatin1Char('0'))
            : QStringLiteral("%1:%2").arg(int(cpuSec) / 60)
                  .arg(int(cpuSec) % 60, 2, 10, QLatin1Char('0'));
        m_procs.append(QVariantMap{{QStringLiteral("pid"), r.pid},
            // batch907 F2: identity snapshot for selection/sheets.
            {QStringLiteral("startTicks"),
             QString::number(procStarts.value(r.pid))},
            {QStringLiteral("name"), r.name}, {QStringLiteral("user"), r.user},
            {QStringLiteral("processName"), r.processName},
            {QStringLiteral("appName"), r.appName},
            {QStringLiteral("iconPath"), r.iconPath},
            {QStringLiteral("groupKey"), r.groupKey},
            {QStringLiteral("isApp"), r.isApp},
            {QStringLiteral("state"), r.state}, {QStringLiteral("threads"), r.threads},
            {QStringLiteral("uid"), r.uid}, {QStringLiteral("ppid"), r.ppid},
            {QStringLiteral("rss"), human(r.rss)}, {QStringLiteral("rssKb"), r.rss},
            {QStringLiteral("swap"), human(r.swapKb)},
            {QStringLiteral("swapKb"), r.swapKb},
            {QStringLiteral("wakeUps"), r.wakeUps},
            {QStringLiteral("memPercent"), total > 0 ? 100.0 * double(r.rss) / double(total) : 0.0},
            {QStringLiteral("cpu"), r.cpu}, {QStringLiteral("cpuTime"), cpuTime},
            {QStringLiteral("cpuTimeSec"), cpuSec},
            {QStringLiteral("ioRead"), humanBytes(r.ioRead)},
            {QStringLiteral("ioWrite"), humanBytes(r.ioWrite)},
            {QStringLiteral("ioReadKb"), r.ioRead < 0 ? -1.0 : r.ioRead / 1024.0},
            {QStringLiteral("ioWriteKb"), r.ioWrite < 0 ? -1.0 : r.ioWrite / 1024.0},
            {QStringLiteral("ioRate"), (r.ioReadRate < 0 && r.ioWriteRate < 0)
                ? QStringLiteral("—")
                : humanRate(qMax(0.0, r.ioReadRate) + qMax(0.0, r.ioWriteRate))},
            {QStringLiteral("ioRateKb"), (r.ioReadRate < 0 && r.ioWriteRate < 0)
                ? -1.0
                : (qMax(0.0, r.ioReadRate) + qMax(0.0, r.ioWriteRate)) / 1024.0},
            {QStringLiteral("gpuPercent"), r.gpuPercent},
            {QStringLiteral("gpuMem"), humanBytes(r.gpuMemBytes)},
            {QStringLiteral("gpuMemKb"), r.gpuMemBytes < 0
                ? -1.0 : r.gpuMemBytes / 1024.0}});
    }
    (void)haveDelta;
    m_prevCpu = now; m_prevProcTicks = procTicks; m_prevProcIo = procIo;
    m_prevProcCtxt = procCtxt;
    m_procStartTicks = procStarts;
    if (gpuWanted) m_prevProcGpuNs = procGpuNs;
    m_prevTotalTicks = totalTicks;
    emit changed();
}

// A pid the user selected may have exited and been reused by an
// unrelated process before the click lands. Only signal a pid
// whose /proc starttime still matches the last refresh that
// listed it; anything else is refused, never guessed.
static qint64 procStartTicksNow(int pid) {
    QFile ps(QStringLiteral("/proc/%1/stat").arg(pid));
    if (!ps.open(QIODevice::ReadOnly)) return 0;
    const QByteArray raw = ps.readAll();
    const int close = raw.lastIndexOf(')');
    if (close < 0) return 0;
    const QList<QByteArray> f = raw.mid(close + 2).simplified().split(' ');
    return f.size() > 19 ? f[19].toLongLong() : 0;
}
void MonitorBackend::quitProcess(int pid, bool force) {
    if (pid <= 1 || pid == int(::getpid())) { m_status = QStringLiteral("refused: pid %1").arg(pid); emit changed(); return; }
    if (!m_procStartTicks.contains(pid)
            || procStartTicksNow(pid) != m_procStartTicks.value(pid)) {
        m_status = QStringLiteral("refused: pid %1 changed since it was listed (exited or reused) — refresh and try again").arg(pid);
        emit changed(); refresh(); return;
    }
    if (::kill(pid_t(pid), force ? SIGKILL : SIGTERM) != 0) {
        m_status = QStringLiteral("could not %1 pid %2: %3")
            .arg(force ? QStringLiteral("force-quit") : QStringLiteral("quit")).arg(pid)
            .arg(QString::fromLocal8Bit(std::strerror(errno)));
    } else {
        m_status = QStringLiteral("sent %1 to pid %2")
            .arg(force ? QStringLiteral("SIGKILL") : QStringLiteral("SIGTERM")).arg(pid);
    }
    emit changed();
    refresh();
}

int MonitorBackend::ownUid() const { return int(::getuid()); }
// Security batch826 consumer contract: process-controlled text
// (row name from argv0/.desktop Name, inspector command = full
// /proc cmdline verbatim, mount/interface/thermal/status text)
// is untrusted markup-shaped data. Main.qml pins every Text
// sink to textFormat: Text.PlainText so AutoText never parses
// or fetches <img> sources from it; keep that pin on any new
// sink, and never return pre-formatted rich text from here.
QVariantMap MonitorBackend::processInfo(int pid) const {
    QVariantMap m;
    const QString base = QStringLiteral("/proc/") + QString::number(pid);
    // batch907 F2: same pid-reuse identity guard as quit/signal.
    const bool identityMismatch = m_procStartTicks.contains(pid)
        && procStartTicksNow(pid) != m_procStartTicks.value(pid);
    if (identityMismatch) {
        m[QStringLiteral("error")] = QStringLiteral(
            "pid %1 changed since it was listed (exited or reused)").arg(pid);
        return m;
    }
    if (!QDir(base).exists()) {
        m[QStringLiteral("error")] = QStringLiteral("pid %1 is no longer running").arg(pid);
        return m;
    }
    m[QStringLiteral("pid")] = pid;
    const QString status = readTrim(base + QStringLiteral("/status"));
    for (const QString& line : status.split(QLatin1Char('\n'))) {
        if (line.startsWith(QStringLiteral("Name:"))) m[QStringLiteral("name")] = line.mid(5).trimmed();
        else if (line.startsWith(QStringLiteral("PPid:"))) m[QStringLiteral("ppid")] = line.mid(5).trimmed();
        else if (line.startsWith(QStringLiteral("VmRSS:"))) m[QStringLiteral("memory")] = line.mid(6).trimmed();
        else if (line.startsWith(QStringLiteral("Threads:"))) m[QStringLiteral("threads")] = line.mid(8).trimmed();
        else if (line.startsWith(QStringLiteral("State:"))) m[QStringLiteral("state")] = line.mid(6).trimmed();
    }
    QFile cmd(base + QStringLiteral("/cmdline"));
    if (cmd.open(QIODevice::ReadOnly)) {
        QString c = QString::fromUtf8(cmd.readAll());
        c.replace(QChar('\0'), QLatin1Char(' '));
        m[QStringLiteral("command")] = c.trimmed();
    }
    m[QStringLiteral("executable")] = QFileInfo(base + QStringLiteral("/exe")).symLinkTarget();
    m[QStringLiteral("cwd")] = QFileInfo(base + QStringLiteral("/cwd")).symLinkTarget();
    m[QStringLiteral("openFiles")] = int(QDir(base + QStringLiteral("/fd"))
        .entryList(QDir::AllEntries | QDir::NoDotAndDotDot).size());
    return m;
}
QVariantMap MonitorBackend::sampleProcess(int pid) const {
    QVariantMap m;
    const QString base = QStringLiteral("/proc/") + QString::number(pid);
    const bool identityMismatch = m_procStartTicks.contains(pid)
        && procStartTicksNow(pid) != m_procStartTicks.value(pid);
    if (pid <= 0 || identityMismatch || !QDir(base).exists()) {
        m[QStringLiteral("error")] = identityMismatch
            ? QStringLiteral("pid %1 changed since it was listed (exited or reused)").arg(pid)
            : QStringLiteral("pid %1 is no longer running").arg(pid);
        return m;
    }
    m[QStringLiteral("pid")] = pid;
    m[QStringLiteral("name")] = readTrim(base + QStringLiteral("/comm"));
    m[QStringLiteral("sampledAt")] =
        QDateTime::currentDateTime().toString(QStringLiteral("h:mm:ss AP"));
    const long hz = ::sysconf(_SC_CLK_TCK);
    QStringList tids = QDir(base + QStringLiteral("/task"))
        .entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    std::sort(tids.begin(), tids.end(),
              [](const QString& a, const QString& b) {
                  return a.toInt() < b.toInt();
              });
    m[QStringLiteral("threadTotal")] = tids.size();
    m[QStringLiteral("truncated")] = tids.size() > 256;
    QVariantList threads;
    for (const QString& tid : tids.mid(0, 256)) {
        const QString tbase = base + QStringLiteral("/task/") + tid;
        QString state;
        qint64 ticks = 0;
        int processor = -1;
        QFile stat(tbase + QStringLiteral("/stat"));
        if (stat.open(QIODevice::ReadOnly))
            ProcSample::parseStat(stat.readAll(), &state, &ticks,
                                  &processor);
        const double cpuSec = hz > 0 ? double(ticks) / double(hz) : 0;
        threads << QVariantMap{
            {QStringLiteral("tid"), tid.toInt()},
            {QStringLiteral("name"),
             readTrim(tbase + QStringLiteral("/comm"))},
            {QStringLiteral("state"), state},
            {QStringLiteral("cpuTime"),
             QStringLiteral("%1:%2").arg(int(cpuSec) / 60)
                 .arg(int(cpuSec) % 60, 2, 10, QLatin1Char('0'))},
            {QStringLiteral("processor"), processor},
            {QStringLiteral("wchan"), ProcSample::wchanLabel(
                 readTrim(tbase + QStringLiteral("/wchan")))},
            {QStringLiteral("syscall"), ProcSample::syscallLabel(
                 readTrim(tbase + QStringLiteral("/syscall")))}};
    }
    // Running threads first — that is what a sample is read for.
    std::stable_sort(threads.begin(), threads.end(),
                     [](const QVariant& a, const QVariant& b) {
                         return a.toMap().value(QStringLiteral("state"))
                                    .toString()
                                == QStringLiteral("R")
                             && b.toMap().value(QStringLiteral("state"))
                                    .toString()
                                != QStringLiteral("R");
                     });
    m[QStringLiteral("threads")] = threads;
    m[QStringLiteral("summary")] = ProcSample::stateSummary(threads);
    m[QStringLiteral("note")] = QStringLiteral(
        "Per-thread state from /proc. Stack traces are not shown: "
        "Linux exposes kernel stacks only to root/perf and user "
        "stacks only via ptrace unwinding, so no frames are invented. "
        "“—” means the kernel did not report it for that thread.");
    return m;
}
void MonitorBackend::signalProcess(int pid, const QString& verb) {
    if (pid <= 1 || pid == int(::getpid())) { m_status = QStringLiteral("refused: pid %1").arg(pid); emit changed(); return; }
    if (!m_procStartTicks.contains(pid)
            || procStartTicksNow(pid) != m_procStartTicks.value(pid)) {
        m_status = QStringLiteral("refused: pid %1 changed since it was listed (exited or reused) — refresh and try again").arg(pid);
        emit changed(); refresh(); return;
    }
    const int sig = verb == QStringLiteral("stop") ? SIGSTOP
                  : verb == QStringLiteral("continue") ? SIGCONT : 0;
    if (!sig) { m_status = QStringLiteral("unknown signal verb: %1").arg(verb); emit changed(); return; }
    if (::kill(pid_t(pid), sig) != 0)
        m_status = QStringLiteral("could not %1 pid %2: %3").arg(verb).arg(pid)
                       .arg(QString::fromLocal8Bit(std::strerror(errno)));
    else m_status = QStringLiteral("%1 pid %2").arg(verb == QStringLiteral("stop")
                       ? QStringLiteral("suspended") : QStringLiteral("resumed")).arg(pid);
    emit changed(); refresh();
}
bool MonitorBackend::copyText(const QString& text) {
    if (text.isEmpty() || !QGuiApplication::clipboard())
        return false;
    QGuiApplication::clipboard()->setText(text);
    m_status = tr("Copied.");
    emit changed();
    return true;
}
QString MonitorBackend::exportCsv() {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    if (dir.isEmpty() || !QDir(dir).exists()) dir = QDir::homePath();
    // Claim the first free name atomically with NewOnly
    // (O_CREAT|O_EXCL, security batch311): an exists() probe
    // follows symlinks, so a planted dangling link at this
    // predictable name read as free and the WriteOnly open
    // wrote the CSV through it, creating its target outside
    // Documents. NewOnly refuses any existing entry — file,
    // dangling link, or one planted after a probe — and the
    // next suffix is tried instead.
    const QString stamp = QDateTime::currentDateTime()
        .toString(QStringLiteral("yyyyMMdd-HHmmss"));
    QString path;
    QFile f;
    for (int i = 1;; ++i) {
        path = QDir(dir).filePath(QStringLiteral("activity-monitor-")
            + stamp
            + (i == 1 ? QStringLiteral(".csv")
                      : QStringLiteral("-%1.csv").arg(i)));
        f.setFileName(path);
        if (f.open(QIODevice::WriteOnly | QIODevice::NewOnly
                   | QIODevice::Text))
            break;
        const QFileInfo taken(path);
        if (!taken.exists() && !taken.isSymLink()) {
            m_status = QStringLiteral("could not write %1").arg(path);
            emit changed();
            return QString();
        }
    }
    auto esc = [](QString v) {
        // Spreadsheet formula injection: a process named "=cmd|…"
        // must stay text when the CSV is opened.
        if (!v.isEmpty() && QStringLiteral("=+-@\t\r").contains(v.at(0)))
            v.prepend(QLatin1Char('\''));
        v.replace(QLatin1Char('"'), QStringLiteral("\"\""));
        return QLatin1Char('"') + v + QLatin1Char('"'); };
    bool writeOk = f.write("pid,name,process_name,user,state,ppid,threads,cpu_percent,cpu_time,memory,swap,wake_ups_per_sec,bytes_read,bytes_written,gpu_percent,gpu_memory\n") >= 0;
    for (const QVariant& v : m_procs) {
        const QVariantMap r = v.toMap();
        const QStringList cells = {
            r.value(QStringLiteral("pid")).toString(),
            esc(r.value(QStringLiteral("name")).toString()),
            esc(r.value(QStringLiteral("processName")).toString()),
            esc(r.value(QStringLiteral("user")).toString()),
            r.value(QStringLiteral("state")).toString(),
            r.value(QStringLiteral("ppid")).toString(),
            r.value(QStringLiteral("threads")).toString(),
            QString::number(r.value(QStringLiteral("cpu")).toDouble(), 'f', 1),
            r.value(QStringLiteral("cpuTime")).toString(),
            esc(r.value(QStringLiteral("rss")).toString()),
            esc(r.value(QStringLiteral("swap")).toString()),
            // Unknown wake-ups (first sample) export empty, not 0.
            r.value(QStringLiteral("wakeUps")).toDouble() >= 0
                ? QString::number(
                      r.value(QStringLiteral("wakeUps")).toDouble(), 'f', 1)
                : QString(),
            esc(r.value(QStringLiteral("ioRead")).toString()),
            esc(r.value(QStringLiteral("ioWrite")).toString()),
            // Unknown GPU is an empty cell, not a fabricated 0;
            // populated only while a GPU column is visible.
            r.value(QStringLiteral("gpuPercent")).toDouble() >= 0
                ? QString::number(
                      r.value(QStringLiteral("gpuPercent")).toDouble(),
                      'f', 1)
                : QString(),
            r.value(QStringLiteral("gpuMemKb")).toDouble() >= 0
                ? esc(r.value(QStringLiteral("gpuMem")).toString())
                : QString()};
        writeOk = f.write(cells.join(QLatin1Char(',')).toUtf8() + '\n') >= 0 && writeOk;
    }
    if (!writeOk || !f.flush()) {
        f.close(); QFile::remove(path);
        m_status = QStringLiteral("could not write %1").arg(path);
        emit changed(); return QString();
    }
    m_status = QStringLiteral("exported %1 processes to %2").arg(m_procs.size()).arg(path);
    emit changed();
    return path;
}
