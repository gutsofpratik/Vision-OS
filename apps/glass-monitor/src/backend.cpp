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
