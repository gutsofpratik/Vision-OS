#include "sample.h"
#include <QMap>
#include <QVariantMap>

namespace ProcSample {

bool parseStat(const QByteArray& raw, QString* state,
               qint64* cpuTicks, int* processor) {
    const int close = raw.lastIndexOf(')');
    if (close < 0) return false;
    // After ") ": state ppid pgrp session tty tpgid flags minflt
    // cminflt majflt cmajflt utime stime … processor is field 39
    // overall, index 36 here (state is field 3, index 0).
    const QList<QByteArray> f =
        raw.mid(close + 2).simplified().split(' ');
    if (f.size() < 37) return false;
    if (state) *state = QString::fromLatin1(f[0]);
    if (cpuTicks)
        *cpuTicks = f[11].toLongLong() + f[12].toLongLong();
    if (processor) *processor = f[36].toInt();
    return true;
}

QString wchanLabel(const QString& raw) {
    const QString w = raw.trimmed();
    if (w.isEmpty() || w == QStringLiteral("0")
            || w == QStringLiteral("-"))
        return QStringLiteral("—");
    return w;
}

QString syscallLabel(const QString& raw) {
    const QString s = raw.trimmed();
    if (s.isEmpty()) return QStringLiteral("—");
    if (s == QStringLiteral("running")) return QStringLiteral("running");
    const QString nr = s.section(QLatin1Char(' '), 0, 0);
    bool ok = false;
    const qint64 n = nr.toLongLong(&ok);
    if (!ok || n < 0) return QStringLiteral("—");
    return QStringLiteral("syscall %1").arg(n);
}

QString stateSummary(const QVariantList& threads) {
    if (threads.isEmpty()) return QStringLiteral("No threads");
    static const QMap<QString, QString> words = {
        {QStringLiteral("R"), QStringLiteral("Running")},
        {QStringLiteral("S"), QStringLiteral("Sleeping")},
        {QStringLiteral("D"), QStringLiteral("Disk sleep")},
        {QStringLiteral("Z"), QStringLiteral("Zombie")},
        {QStringLiteral("T"), QStringLiteral("Stopped")},
        {QStringLiteral("t"), QStringLiteral("Tracing stop")},
        {QStringLiteral("X"), QStringLiteral("Dead")},
        {QStringLiteral("I"), QStringLiteral("Idle")}};
    QMap<QString, int> counts;
    for (const QVariant& v : threads) {
        const QString code =
            v.toMap().value(QStringLiteral("state")).toString();
        counts[words.value(code, code.isEmpty()
                                     ? QStringLiteral("Unknown")
                                     : code)]++;
    }
    // Running first, then the rest by count: what a sample is for.
    QStringList parts;
    if (counts.contains(QStringLiteral("Running")))
        parts << QStringLiteral("%1 Running")
                     .arg(counts.take(QStringLiteral("Running")));
    QList<QPair<int, QString>> rest;
    for (auto it = counts.constBegin(); it != counts.constEnd(); ++it)
        rest << qMakePair(it.value(), it.key());
    std::sort(rest.begin(), rest.end(),
              [](const QPair<int, QString>& a,
                 const QPair<int, QString>& b) {
                  return a.first != b.first ? a.first > b.first
                                            : a.second < b.second;
              });
    for (const auto& r : rest)
        parts << QStringLiteral("%1 %2").arg(r.first).arg(r.second);
    return parts.join(QStringLiteral(" · "));
}

} // namespace ProcSample
