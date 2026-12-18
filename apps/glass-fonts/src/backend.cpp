#include "backend.h"
#include <QHash>
#include <QProcess>
#include <QStandardPaths>

FontsBackend::FontsBackend(QObject* parent) : QObject(parent) { refresh(); }
void FontsBackend::refresh() {
    m_families.clear(); m_error.clear();
    QString fc = QStandardPaths::findExecutable(QStringLiteral("fc-list"));
    if (fc.isEmpty()) {
        m_error = QStringLiteral("fontconfig's fc-list is not installed, so installed "
                                 "fonts cannot be listed.");
        emit changed(); return;
    }
    QProcess p;
    p.start(fc, {QStringLiteral("--format=%{family[0]}\n")});
    if (!p.waitForFinished(10000)) {
        m_error = QStringLiteral("fc-list did not finish in time.");
        emit changed(); return;
    }
    QHash<QString, int> counts;
    const QString out = QString::fromUtf8(p.readAllStandardOutput());
    for (const QString& line : out.split(QLatin1Char('\n'), Qt::SkipEmptyParts))
        counts[line.trimmed()]++;
    QStringList names = counts.keys();
    names.sort(Qt::CaseInsensitive);
    for (const QString& n : names)
        m_families << QVariantMap{{QStringLiteral("family"), n},
                                  {QStringLiteral("styles"), counts.value(n)}};
    if (m_families.isEmpty())
        m_error = QStringLiteral("fc-list returned no fonts on this device.");
    emit changed();
}
QVariantList FontsBackend::search(const QString& query) const {
    if (query.trimmed().isEmpty()) return m_families;
    QVariantList out;
    for (const QVariant& v : m_families)
        if (v.toMap().value(QStringLiteral("family")).toString()
                .contains(query.trimmed(), Qt::CaseInsensitive)) out << v;
    return out;
}
