#include "sample.h"
#include <QMap>
#include <QVariantMap>
#include <limits>

namespace ProcSample {
namespace {

// Kernel thread-state letters (proc_pid_stat(5)): R S D Z T t W
// X x K P I. Anything else is not a state the kernel reported.
bool isStateChar(char c) {
    switch (c) {
    case 'R': case 'S': case 'D': case 'Z': case 'T': case 't':
    case 'W': case 'X': case 'x': case 'K': case 'P': case 'I':
        return true;
    default:
        return false;
    }
}

} // namespace

bool parseStat(const QByteArray& raw, QString* state,
               qint64* cpuTicks, int* processor) {
    // A real stat line is well under a KiB (comm is 16 bytes);
    // refuse oversize input instead of splitting it whole.
    if (raw.size() > 8192) return false;
    const int close = raw.lastIndexOf(')');
    // The delimiter is exactly ") ": without the space the field
    // offsets below would silently shift by one character.
    if (close < 0 || close + 1 >= raw.size()
            || raw.at(close + 1) != ' ')
        return false;
    // After ") ": state ppid pgrp session tty tpgid flags minflt
    // cminflt majflt cmajflt utime stime … processor is field 39
    // overall, index 36 here (state is field 3, index 0).
    const QList<QByteArray> f =
        raw.mid(close + 2).simplified().split(' ');
    if (f.size() < 37) return false;
    if (f[0].size() != 1 || !isStateChar(f[0].at(0))) return false;
    // Validate before writing any output: a malformed tick or
    // processor field must not silently read as 0 (CPU 0, 0:00),
    // and utime+stime must not signed-overflow.
    bool uOk = false, sOk = false, pOk = false;
    const qint64 utime = f[11].toLongLong(&uOk);
    const qint64 stime = f[12].toLongLong(&sOk);
    const int cpu = f[36].toInt(&pOk);
    if (!uOk || !sOk || !pOk || utime < 0 || stime < 0 || cpu < 0)
        return false;
    if (utime > std::numeric_limits<qint64>::max() - stime)
        return false;
    if (state) *state = QString::fromLatin1(f[0]);
    if (cpuTicks) *cpuTicks = utime + stime;
    if (processor) *processor = cpu;
    return true;
}

QString wchanLabel(const QString& raw) {
    const QString w = raw.trimmed();
    if (w.isEmpty() || w == QStringLiteral("0")
            || w == QStringLiteral("-"))
        return QStringLiteral("—");
    // A wchan is one kernel symbol name. Anything else (spaces,
    // control/bidi characters, an unbounded string) is not a
    // symbol and must not reach the row verbatim.
    if (w.size() > 128) return QStringLiteral("—");
    for (const QChar c : w) {
        if (!(c.isLetterOrNumber() && c.unicode() < 0x80)
                && c != QLatin1Char('_') && c != QLatin1Char('.')
                && c != QLatin1Char('$'))
            return QStringLiteral("—");
    }
    return w;
}

QString syscallLabel(const QString& raw) {
    const QString s = raw.trimmed();
    if (s.isEmpty()) return QStringLiteral("—");
    if (s == QStringLiteral("running")) return QStringLiteral("running");
    const QString nr = s.section(QLatin1Char(' '), 0, 0);
    // Canonical unsigned decimal only: "-0"/"+5" are sentinel or
    // malformed forms, not syscall 0/5, and no architecture has
    // a six-figure syscall number.
    if (nr.isEmpty() || nr.size() > 6) return QStringLiteral("—");
    for (const QChar c : nr)
        if (!c.isDigit()) return QStringLiteral("—");
    bool ok = false;
    const qint64 n = nr.toLongLong(&ok);
    if (!ok || n < 0 || n > 100000) return QStringLiteral("—");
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
        {QStringLiteral("W"), QStringLiteral("Paging")},
        {QStringLiteral("X"), QStringLiteral("Dead")},
        {QStringLiteral("x"), QStringLiteral("Dead")},
        {QStringLiteral("K"), QStringLiteral("Wakekill")},
        {QStringLiteral("P"), QStringLiteral("Parked")},
        {QStringLiteral("I"), QStringLiteral("Idle")}};
    QMap<QString, int> counts;
    for (const QVariant& v : threads) {
        const QString code =
            v.toMap().value(QStringLiteral("state")).toString();
        // An unknown code is kept only as a single ASCII letter;
        // a long/control/bidi string reads Unknown, never verbatim.
        const bool singleLetter = code.size() == 1
            && code.at(0).isLetter() && code.at(0).unicode() < 0x80;
        counts[words.value(code, singleLetter
                                     ? code
                                     : QStringLiteral("Unknown"))]++;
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
