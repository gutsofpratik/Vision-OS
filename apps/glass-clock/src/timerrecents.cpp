#include "timerrecents.h"
#include <QVariantMap>

namespace TimerRecents {

QString cleanLabel(const QString& label) {
    QString out = label.simplified();
    if (out.size() > kMaxLabel) out = out.left(kMaxLabel).trimmed();
    return out;
}

namespace {
bool validSeconds(int seconds) {
    return seconds > 0 && seconds <= kMaxSeconds;
}
QString keyOf(int seconds, const QString& label) {
    return QString::number(seconds) + QLatin1Char('|')
        + cleanLabel(label).toCaseFolded();
}
QVariantMap row(int seconds, const QString& label) {
    return {{QStringLiteral("seconds"), seconds},
            {QStringLiteral("label"), cleanLabel(label)}};
}
} // namespace

QVariantList sanitize(const QVariantList& stored) {
    QVariantList out;
    QStringList seen;
    for (const QVariant& v : stored) {
        const QVariantMap m = v.toMap();
        const int seconds = m.value(QStringLiteral("seconds")).toInt();
        const QString label =
            m.value(QStringLiteral("label")).toString();
        if (!validSeconds(seconds)) continue;
        const QString key = keyOf(seconds, label);
        if (seen.contains(key)) continue;
        seen << key;
        out << row(seconds, label);
        if (out.size() >= kMaxRecents) break;
    }
    return out;
}

QVariantList record(const QVariantList& stored, int seconds,
                    const QString& label) {
    QVariantList out = sanitize(stored);
    if (!validSeconds(seconds)) return out;
    const QString key = keyOf(seconds, label);
    QVariantList kept;
    for (const QVariant& v : out) {
        const QVariantMap m = v.toMap();
        if (keyOf(m.value(QStringLiteral("seconds")).toInt(),
                  m.value(QStringLiteral("label")).toString()) != key)
            kept << v;
    }
    kept.prepend(row(seconds, label));
    while (kept.size() > kMaxRecents) kept.removeLast();
    return kept;
}

QVariantList remove(const QVariantList& stored, int seconds,
                    const QString& label) {
    const QString key = keyOf(seconds, label);
    QVariantList out;
    for (const QVariant& v : sanitize(stored)) {
        const QVariantMap m = v.toMap();
        if (keyOf(m.value(QStringLiteral("seconds")).toInt(),
                  m.value(QStringLiteral("label")).toString()) != key)
            out << v;
    }
    return out;
}

} // namespace TimerRecents
