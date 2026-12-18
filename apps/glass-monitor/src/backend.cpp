#include "backend.h"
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

MonitorBackend::MonitorBackend(QObject* parent) : QObject(parent) { m_clock.start(); }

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
    if (bytesPerSec < 0) return QStringLiteral("sampling…");
    return humanBytes(qint64(bytesPerSec)) + QStringLiteral("/s");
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
        if (f.size() >= 3) m_load = f[0] + QStringLiteral(" · ") + f[1] + QStringLiteral(" · ") + f[2];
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
    QHash<QString, IoPrev> diskNow;
    double diskReadRate = -1, diskWriteRate = -1;
    QFile ds(QStringLiteral("/proc/diskstats"));
    if (ds.open(QIODevice::ReadOnly)) {
        for (const QByteArray& line : ds.readAll().split('\n')) {
            QList<QByteArray> f = line.simplified().split(' ');
            if (f.size() < 14) continue;
            QString name = QString::fromLatin1(f[2]);
            if (!isWholeDisk(name)) continue;
            // sectors read f[5], sectors written f[9]; sector = 512 B
            diskNow.insert(name, {f[5].toLongLong() * 512, f[9].toLongLong() * 512});
        }
    }
    m_disks.clear();
    {
        double rSum = 0, wSum = 0; bool any = false;
        QStringList names = diskNow.keys(); names.sort();
        for (const QString& name : names) {
            const IoPrev& cur = diskNow[name];
            double rr = -1, wr = -1;
            auto prev = m_prevDisk.find(name);
            if (prev != m_prevDisk.end() && m_elapsedSec > 0) {
                rr = qMax(0.0, double(cur.read - prev->read) / m_elapsedSec);
                wr = qMax(0.0, double(cur.write - prev->write) / m_elapsedSec);
                rSum += rr; wSum += wr; any = true;
            }
            m_disks.append(QVariantMap{{QStringLiteral("name"), name},
                {QStringLiteral("readRate"), humanRate(rr)},
                {QStringLiteral("writeRate"), humanRate(wr)},
                {QStringLiteral("readTotal"), humanBytes(cur.read)},
                {QStringLiteral("writeTotal"), humanBytes(cur.write)},
                {QStringLiteral("rateKb"), rr < 0 ? 0.0 : (rr + wr) / 1024.0}});
        }
        if (any) { diskReadRate = rSum; diskWriteRate = wSum;
                   pushHistory(m_diskHistory, (rSum + wSum) / 1024.0); }
    }
    m_diskReadRate = humanRate(diskReadRate);
    m_diskWriteRate = humanRate(diskWriteRate);
    m_prevDisk = diskNow;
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
        }
    }
    m_interfaces.clear();
    {
        double rxSum = 0, txSum = 0; bool any = false;
        QStringList names = netNow.keys(); names.sort();
        for (const QString& name : names) {
            const IoPrev& cur = netNow[name];
            double rr = -1, tr = -1;
            auto prev = m_prevNet.find(name);
            if (prev != m_prevNet.end() && m_elapsedSec > 0) {
                rr = qMax(0.0, double(cur.read - prev->read) / m_elapsedSec);
                tr = qMax(0.0, double(cur.write - prev->write) / m_elapsedSec);
                if (name != QStringLiteral("lo")) { rxSum += rr; txSum += tr; any = true; }
            }
            m_interfaces.append(QVariantMap{{QStringLiteral("name"), name},
                {QStringLiteral("rxRate"), humanRate(rr)},
                {QStringLiteral("txRate"), humanRate(tr)},
                {QStringLiteral("rxTotal"), humanBytes(cur.read)},
                {QStringLiteral("txTotal"), humanBytes(cur.write)},
                {QStringLiteral("packets"), QStringLiteral("%1 in · %2 out")
                    .arg(netPackets[name].first).arg(netPackets[name].second)},
                {QStringLiteral("rateKb"), rr < 0 ? 0.0 : (rr + tr) / 1024.0}});
        }
        m_netRxRate = humanRate(any ? rxSum : -1);
        m_netTxRate = humanRate(any ? txSum : -1);
        if (any) pushHistory(m_netHistory, (rxSum + txSum) / 1024.0);
    }
    m_prevNet = netNow;

    // --- Processes
    struct Row { int pid; QString name, user, state; qint64 rss; double cpu;
                 qint64 cpuTicks; int threads; qint64 ioRead, ioWrite;
                 double ioReadRate, ioWriteRate; int uid = -1; int ppid = 0; };
    QList<Row> rows;
    QHash<int, qint64> procTicks;
    QHash<int, IoPrev> procIo;
    QHash<int, QString> userCache;
    const long hz = sysconf(_SC_CLK_TCK) > 0 ? sysconf(_SC_CLK_TCK) : 100;
    m_threadCount = 0;
    for (const QString& e : QDir(QStringLiteral("/proc")).entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        bool ok = false; int pid = e.toInt(&ok); if (!ok) continue;
        QFile st(QStringLiteral("/proc/") + e + QStringLiteral("/status"));
        if (!st.open(QIODevice::ReadOnly)) continue;
        QString name; qint64 rss = 0; int uid = -1;
        for (const QByteArray& line : st.readAll().split('\n')) {
            if (line.startsWith("Name:")) name = QString::fromUtf8(line.mid(5).trimmed());
            else if (line.startsWith("VmRSS:")) rss = line.split(':').value(1).trimmed().split(' ').value(0).toLongLong();
            else if (line.startsWith("Uid:")) uid = line.split(':').value(1).trimmed().split(' ').value(0).toInt();
        }
        qint64 ticks = 0; int threads = 0; int ppid = 0; QString state;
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
                }
            }
        }
        m_threadCount += threads;
        procTicks.insert(pid, ticks);
        double cpu = 0;
        auto prev = m_prevProcTicks.find(pid);
        if (prev != m_prevProcTicks.end() && dTotalTicks > 0)
            cpu = qBound(0.0, 100.0 * double(ticks - *prev) * coreCount / double(dTotalTicks),
                         100.0 * coreCount);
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
        if (prevIo != m_prevProcIo.end() && m_elapsedSec > 0
            && ioRead >= 0 && prevIo->read >= 0) {
            ioRR = qMax(0.0, double(ioRead - prevIo->read) / m_elapsedSec);
