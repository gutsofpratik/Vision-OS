#include "columns.h"
#include <QSettings>

namespace monitorcolumns {

QStringList tabs() {
    return {QStringLiteral("cpu"), QStringLiteral("memory"),
            QStringLiteral("energy"), QStringLiteral("disk"),
            QStringLiteral("network")};
}

// Process tabs share one catalog (every key is a real field the
// sampler collects per process; the GPU keys are collected only
// while visible, see backend.cpp); only the defaults differ,
// matching what each tab emphasises. Network rows are interfaces,
// so they get their own catalog.
static QStringList processCatalog(const QString& tab) {
    // Energy leads with CPU Time (its shipped order); other process
    // tabs lead with % CPU. Catalog order is display order, and the
    // defaults must filter out of it unchanged.
    const bool energy = tab == QStringLiteral("energy");
    // mac order per tab: CPU % CPU/CPU Time/Threads/Wake Ups,
    // Memory Memory/Swap (Compressed Mem slot)/Threads.
    return {QStringLiteral("name"),
            energy ? QStringLiteral("cpuTimeSec") : QStringLiteral("cpu"),
            energy ? QStringLiteral("cpu") : QStringLiteral("cpuTimeSec"),
            QStringLiteral("rssKb"),      QStringLiteral("swapKb"),
            QStringLiteral("memPercent"), QStringLiteral("threads"),
            QStringLiteral("wakeUps"),
            QStringLiteral("ioReadKb"),   QStringLiteral("ioWriteKb"),
            QStringLiteral("ioRate"),     QStringLiteral("gpuPercent"),
            QStringLiteral("gpuMemKb"),   QStringLiteral("state"),
            QStringLiteral("pid"),        QStringLiteral("user"),
            QStringLiteral("ppid")};
}

QStringList catalog(const QString& tab) {
    if (tab == QStringLiteral("network"))
        // mac Network order: Bytes Sent before Bytes Received.
        return {QStringLiteral("name"),   QStringLiteral("txRate"),
                QStringLiteral("rxRate"), QStringLiteral("txTotal"),
                QStringLiteral("rxTotal"), QStringLiteral("packets"),
                QStringLiteral("errors"), QStringLiteral("dropped"),
                QStringLiteral("mtu"),    QStringLiteral("operstate")};
    if (isKnownTab(tab)) return processCatalog(tab);
    return {};
}

QStringList defaults(const QString& tab) {
    // mac-shaped defaults: CPU gains Wake Ups (Idle Wake Ups slot),
    // Memory gains Swap (Compressed Mem slot), Network leads with
    // Sent. Stored user choices are untouched by a defaults change.
    if (tab == QStringLiteral("cpu"))
        return {QStringLiteral("name"), QStringLiteral("cpu"),
                QStringLiteral("cpuTimeSec"), QStringLiteral("threads"),
                QStringLiteral("wakeUps"), QStringLiteral("pid"),
                QStringLiteral("user")};
    if (tab == QStringLiteral("memory"))
        return {QStringLiteral("name"), QStringLiteral("rssKb"),
                QStringLiteral("swapKb"), QStringLiteral("memPercent"),
                QStringLiteral("threads"),
                QStringLiteral("pid"), QStringLiteral("user")};
    if (tab == QStringLiteral("energy"))
        return {QStringLiteral("name"), QStringLiteral("cpuTimeSec"),
                QStringLiteral("cpu"), QStringLiteral("threads"),
                QStringLiteral("pid"), QStringLiteral("user")};
    if (tab == QStringLiteral("disk"))
        return {QStringLiteral("name"), QStringLiteral("ioReadKb"),
                QStringLiteral("ioWriteKb"), QStringLiteral("ioRate"),
                QStringLiteral("pid"), QStringLiteral("user")};
    if (tab == QStringLiteral("network"))
        return {QStringLiteral("name"), QStringLiteral("txRate"),
                QStringLiteral("rxRate"), QStringLiteral("txTotal"),
                QStringLiteral("rxTotal"), QStringLiteral("packets")};
    return {};
}

bool isKnownTab(const QString& tab) { return tabs().contains(tab); }

QString lockedKey(const QString& tab) {
    return isKnownTab(tab) ? QStringLiteral("name") : QString();
}

bool isKnownColumn(const QString& tab, const QString& key) {
    return catalog(tab).contains(key);
}

QStringList sanitize(const QString& tab, const QStringList& keys) {
    QStringList out;
    for (const QString& key : catalog(tab))
        if (key == lockedKey(tab) || keys.contains(key)) out.append(key);
    return out;
}

QStringList toggled(const QString& tab, const QStringList& current,
                    const QString& key) {
    if (!isKnownColumn(tab, key) || key == lockedKey(tab)) return {};
    QStringList next = sanitize(tab, current);
    if (next.contains(key)) next.removeAll(key);
    else next.append(key);
    return sanitize(tab, next);
}

static QString settingsKey(const QString& tab) {
    return QStringLiteral("columns/") + tab;
}

QStringList load(QSettings& settings, const QString& tab) {
    if (!isKnownTab(tab)) return {};
    if (!settings.contains(settingsKey(tab))) return defaults(tab);
    return sanitize(tab, settings.value(settingsKey(tab)).toStringList());
}

void save(QSettings& settings, const QString& tab, const QStringList& keys) {
    if (!isKnownTab(tab)) return;
    settings.setValue(settingsKey(tab), sanitize(tab, keys));
    settings.sync();
}

void clear(QSettings& settings, const QString& tab) {
    if (!isKnownTab(tab)) return;
    settings.remove(settingsKey(tab));
    settings.sync();
}

} // namespace monitorcolumns
