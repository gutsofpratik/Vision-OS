#pragma once
#include <QObject>
#include <QtQml/qqmlregistration.h>
#include <QElapsedTimer>
#include <QHash>
#include <QVariantList>
#include "appmap.h"
// Real /proc + /sys sampling, macOS Activity Monitor tabs mapped honestly
// onto Linux sources (never invented numbers). Layout/column/footer
// patterns follow macOS Activity Monitor grammar as also reflected in
// wieslawsoltes/ActivityMonitor; this is an original implementation.
//  CPU     /proc/stat deltas (user/system/idle), per-core, load, uptime
//  Memory  /proc/meminfo breakdown + /proc/pressure/memory (PSI)
//  Energy  /sys/class/power_supply (battery/AC), cpufreq, thermal zones;
//          absent hardware is reported absent, not faked. Per-process
//          "energy" is CPU time — Linux exposes no per-process watts.
//  Disk    /proc/diskstats sector deltas + QStorageInfo volumes;
//          per-process /proc/<pid>/io (— when the kernel denies it)
//  Network /proc/net/dev byte deltas per interface. Per-process network
//          needs eBPF/root accounting: not claimed, interfaces shown.
//  GPU     per-process DRM fdinfo (/proc/<pid>/fdinfo, src/gpu.*):
//          engine busy time + resident memory, only scanned while a
//          GPU column is visible; unreadable/unreported reads "—".
// Constructor primes the baseline so first paint is live (Dec 23).
class MonitorBackend : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(Mon)
    QML_SINGLETON
    Q_PROPERTY(QString memUsed READ memUsed NOTIFY changed)
    Q_PROPERTY(QString memTotal READ memTotal NOTIFY changed)
    Q_PROPERTY(double memPercent READ memPercent NOTIFY changed)
    Q_PROPERTY(QString swapUsed READ swapUsed NOTIFY changed)
    // mac Memory footer figures, Linux-honest: Cached Files = Cached,
    // App Memory = AnonPages, Compressed = Zswapped (the uncompressed
    // size of pages held in zswap; "Not reported" when the kernel
    // exposes no Zswapped line, never a fake 0).
    Q_PROPERTY(QString memCached READ memCached NOTIFY changed)
    Q_PROPERTY(QString memApp READ memApp NOTIFY changed)
    Q_PROPERTY(QString memCompressed READ memCompressed NOTIFY changed)
    Q_PROPERTY(double swapPercent READ swapPercent NOTIFY changed)
    Q_PROPERTY(QVariantList memBreakdown READ memBreakdown NOTIFY changed)
    Q_PROPERTY(QString memPressure READ memPressure NOTIFY changed)
    Q_PROPERTY(QVariantList memHistory READ memHistory NOTIFY changed)
    Q_PROPERTY(double cpuPercent READ cpuPercent NOTIFY changed)
    Q_PROPERTY(double cpuUser READ cpuUser NOTIFY changed)
    Q_PROPERTY(double cpuSystem READ cpuSystem NOTIFY changed)
    Q_PROPERTY(double cpuIdle READ cpuIdle NOTIFY changed)
    Q_PROPERTY(QVariantList cpuHistory READ cpuHistory NOTIFY changed)
    Q_PROPERTY(QVariantList perCore READ perCore NOTIFY changed)
    Q_PROPERTY(QVariantList processes READ processes NOTIFY changed)
    Q_PROPERTY(QString loadAverage READ loadAverage NOTIFY changed)
    Q_PROPERTY(QString uptime READ uptime NOTIFY changed)
    Q_PROPERTY(int processCount READ processCount NOTIFY changed)
    Q_PROPERTY(int threadCount READ threadCount NOTIFY changed)
    Q_PROPERTY(QString status READ status NOTIFY changed)
    Q_PROPERTY(bool cpuReady READ cpuReady NOTIFY changed)
    // Energy
    Q_PROPERTY(bool batteryPresent READ batteryPresent NOTIFY changed)
    Q_PROPERTY(int batteryPercent READ batteryPercent NOTIFY changed)
    Q_PROPERTY(QString batteryStatus READ batteryStatus NOTIFY changed)
    Q_PROPERTY(QString batteryDetail READ batteryDetail NOTIFY changed)
    Q_PROPERTY(QString acStatus READ acStatus NOTIFY changed)
    Q_PROPERTY(QString cpuFreq READ cpuFreq NOTIFY changed)
    Q_PROPERTY(QString governor READ governor NOTIFY changed)
    Q_PROPERTY(QVariantList thermals READ thermals NOTIFY changed)
    Q_PROPERTY(QVariantList batteryHistory READ batteryHistory NOTIFY changed)
    // Disk
    Q_PROPERTY(QString diskReadRate READ diskReadRate NOTIFY changed)
    Q_PROPERTY(QString diskWriteRate READ diskWriteRate NOTIFY changed)
    // mac Disk footer "Reads/Writes in/sec": completed-operation
    // deltas from /proc/diskstats, whole disks only, as diskReadRate.
    Q_PROPERTY(QString diskReadsPerSec READ diskReadsPerSec NOTIFY changed)
    Q_PROPERTY(QString diskWritesPerSec READ diskWritesPerSec NOTIFY changed)
    Q_PROPERTY(QVariantList diskHistory READ diskHistory NOTIFY changed)
    Q_PROPERTY(QVariantList disks READ disks NOTIFY changed)
    Q_PROPERTY(QVariantList volumes READ volumes NOTIFY changed)
    // Network
    Q_PROPERTY(QString netRxRate READ netRxRate NOTIFY changed)
    Q_PROPERTY(QString netTxRate READ netTxRate NOTIFY changed)
    // mac Network footer "Packets in/out per sec": packet deltas
    // from /proc/net/dev, loopback excluded as for the byte rates.
    Q_PROPERTY(QString netPacketsInPerSec READ netPacketsInPerSec NOTIFY changed)
    Q_PROPERTY(QString netPacketsOutPerSec READ netPacketsOutPerSec NOTIFY changed)
    Q_PROPERTY(QVariantList netHistory READ netHistory NOTIFY changed)
    Q_PROPERTY(QVariantList interfaces READ interfaces NOTIFY changed)
    // Column chooser: tab id -> visible column keys (src/columns.*).
    // Right-click a column header in QML; choices persist in QSettings.
    Q_PROPERTY(QVariantMap visibleColumns READ visibleColumns NOTIFY columnsChanged)
public:
    explicit MonitorBackend(QObject* parent = nullptr);
    QString memUsed() const { return m_used; }
    QString memTotal() const { return m_total; }
    double memPercent() const { return m_memPercent; }
    QString swapUsed() const { return m_swap; }
    QString memCached() const { return m_memCached; }
    QString memApp() const { return m_memApp; }
    QString memCompressed() const { return m_memCompressed; }
    double swapPercent() const { return m_swapPercent; }
    QVariantList memBreakdown() const { return m_memBreakdown; }
    QString memPressure() const { return m_memPressure; }
    QVariantList memHistory() const { return m_memHistory; }
    double cpuPercent() const { return m_cpu; }
    double cpuUser() const { return m_cpuUser; }
    double cpuSystem() const { return m_cpuSystem; }
    double cpuIdle() const { return m_cpuIdle; }
    QVariantList cpuHistory() const { return m_history; }
    QVariantList perCore() const { return m_perCore; }
    QVariantList processes() const { return m_procs; }
    QString loadAverage() const { return m_load; }
    QString uptime() const { return m_uptime; }
    int processCount() const { return m_processCount; }
    int threadCount() const { return m_threadCount; }
    QString status() const { return m_status; }
    bool cpuReady() const { return m_cpuReady; }
    bool batteryPresent() const { return m_batteryPresent; }
    int batteryPercent() const { return m_batteryPercent; }
    QString batteryStatus() const { return m_batteryStatus; }
    QString batteryDetail() const { return m_batteryDetail; }
    QString acStatus() const { return m_acStatus; }
    QString cpuFreq() const { return m_cpuFreq; }
    QString governor() const { return m_governor; }
    QVariantList thermals() const { return m_thermals; }
    QVariantList batteryHistory() const { return m_batteryHistory; }
    QString diskReadRate() const { return m_diskReadRate; }
    QString diskWriteRate() const { return m_diskWriteRate; }
    QString diskReadsPerSec() const { return m_diskReadsPerSec; }
    QString diskWritesPerSec() const { return m_diskWritesPerSec; }
    QVariantList diskHistory() const { return m_diskHistory; }
    QVariantList disks() const { return m_disks; }
    QVariantList volumes() const { return m_volumes; }
    QString netRxRate() const { return m_netRxRate; }
    QString netTxRate() const { return m_netTxRate; }
    QString netPacketsInPerSec() const { return m_netPacketsInPerSec; }
    QString netPacketsOutPerSec() const { return m_netPacketsOutPerSec; }
    QVariantList netHistory() const { return m_netHistory; }
    QVariantList interfaces() const { return m_interfaces; }
    QVariantMap visibleColumns() const { return m_visibleColumns; }
    // Toggle one column on a tab; false when refused (locked/unknown).
    Q_INVOKABLE bool toggleColumn(const QString& tab, const QString& key);
    Q_INVOKABLE void resetColumns(const QString& tab);
    // Catalog/defaults from src/columns.* so QML never mirrors the list.
    Q_INVOKABLE QStringList columnCatalog(const QString& tab) const;
    Q_INVOKABLE QStringList defaultColumns(const QString& tab) const;
    Q_INVOKABLE void refresh();
    Q_INVOKABLE void quitProcess(int pid, bool force);
    // Team-2: inspector + suspend/resume + CSV export + own uid.
    Q_PROPERTY(int ownUid READ ownUid CONSTANT)
    int ownUid() const;
    Q_INVOKABLE QVariantMap processInfo(int pid) const;
    // Sample Process: per-thread state/CPU/processor/wchan/syscall
    // from /proc/<pid>/task (src/sample.* parsers). No stack frames
    // are claimed — Linux needs root/perf or ptrace unwinding for
    // those, and the returned note says so. Capped at 256 threads
    // with `truncated` set when the cap bites.
    Q_INVOKABLE QVariantMap sampleProcess(int pid) const;
    Q_INVOKABLE void signalProcess(int pid, const QString& verb); // stop|continue
    Q_INVOKABLE QString exportCsv(); // ~/Documents, returns path or "" 
    // Stats-card StatRow click/right-click copy (batch492):
    // full value verbatim; empty refused, no false status.
    Q_INVOKABLE bool copyText(const QString& text);
signals:
    void changed();
    void columnsChanged();
private:
    struct CpuTimes { qint64 idle = 0, total = 0, user = 0, system = 0; };
    struct IoPrev { qint64 read = -1, write = -1; };
    QHash<QString, CpuTimes> m_prevCpu;
    QHash<int, qint64> m_prevProcTicks;
    QHash<int, qint64> m_procStartTicks; // pid -> /proc starttime, PID-reuse guard
    QHash<int, IoPrev> m_prevProcIo;
    QHash<int, qint64> m_prevProcCtxt; // pid -> voluntary+nonvoluntary switches
    QHash<QString, IoPrev> m_prevDiskOps, m_prevNetPackets;
    QHash<int, qint64> m_prevProcGpuNs; // pid -> summed engine ns
    QHash<QString, IoPrev> m_prevDisk, m_prevNet;
    qint64 m_prevTotalTicks = 0;
    QElapsedTimer m_clock;
    double m_elapsedSec = 0;
    QString m_used, m_total, m_swap, m_load, m_status, m_uptime, m_memPressure;
    QString m_memCached, m_memApp, m_memCompressed;
    double m_cpu = 0, m_memPercent = 0, m_swapPercent = 0;
    double m_cpuUser = 0, m_cpuSystem = 0, m_cpuIdle = 0;
    bool m_cpuReady = false;
    int m_processCount = 0, m_threadCount = 0;
    int m_refreshCount = 0; // volumes recompute cadence
    bool m_batteryPresent = false;
    int m_batteryPercent = -1;
    QString m_batteryStatus, m_batteryDetail, m_acStatus, m_cpuFreq, m_governor;
    QString m_diskReadRate, m_diskWriteRate, m_netRxRate, m_netTxRate;
    QString m_diskReadsPerSec, m_diskWritesPerSec;
    QString m_netPacketsInPerSec, m_netPacketsOutPerSec;
    QVariantList m_history, m_perCore, m_procs, m_memBreakdown, m_memHistory;
    QVariantList m_thermals, m_batteryHistory, m_diskHistory, m_disks, m_volumes;
    QVariantList m_netHistory, m_interfaces;
    QVariantMap m_visibleColumns; // tab -> QStringList, sanitized
    monitorapp::AppMap m_appMap; // desktop-entry scan, once at startup
};
