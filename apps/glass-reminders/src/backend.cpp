#include "backend.h"
#include <QDateTime>
#include <algorithm>

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <QUuid>
namespace {
QString dataFile(const QString& name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}
QVariantList loadList(const QString& name) {
    const QString path = dataFile(name);
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) return {};
    const QByteArray raw = f.readAll();
    QJsonParseError e;
    auto doc = QJsonDocument::fromJson(raw, &e);
    if (e.error != QJsonParseError::NoError || !doc.isArray()) {
        // Never let a later save silently destroy a corrupt-but-recoverable
        // file: move it aside first (empty file = fresh start, no backup).
        if (!raw.trimmed().isEmpty())
            QFile::rename(path, path + QStringLiteral(".corrupt-")
                + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
        return {};
    }
    return doc.array().toVariantList();
}
bool saveList(const QString& name, const QVariantList& list) {
    // Atomic replace: a crash/power loss mid-write keeps the old file.
    QSaveFile f(dataFile(name));
    if (!f.open(QIODevice::WriteOnly)) return false;
    f.write(QJsonDocument(QJsonArray::fromVariantList(list)).toJson());
    return f.commit();
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

// "2026-12-20" means end of that day for overdue purposes.
QDateTime dueMoment(const QString& due) {
    if (due.isEmpty()) return {};
    if (due.size() == 10)
        return QDateTime(QDate::fromString(due, Qt::ISODate), QTime(23, 59));
    return QDateTime::fromString(due, QStringLiteral("yyyy-MM-dd HH:mm"));
}
QString dueLabel(const QString& due, bool overdue) {
    if (due.isEmpty()) return QString();
    const QDate date = QDate::fromString(due.left(10), Qt::ISODate);
    const QDate today = QDate::currentDate();
    const int diff = int(today.daysTo(date));
    QString day;
    if (diff == 0) day = QStringLiteral("Today");
    else if (diff == 1) day = QStringLiteral("Tomorrow");
    else if (diff == -1) day = QStringLiteral("Yesterday");
    else if (date.year() == today.year())
        day = date.toString(QStringLiteral("ddd d MMM"));
    else
        day = date.toString(QStringLiteral("ddd d MMM yyyy"));
    QString out = day;
    if (due.size() > 10) out += QLatin1Char(' ') + due.mid(11, 5);
    if (overdue) out = QStringLiteral("Overdue · ") + out;
    return out;
}
} // namespace

RemindersBackend::RemindersBackend(QObject* parent) : QObject(parent) {
    m_lists = loadList(QStringLiteral("reminder-lists.json"));
    m_items = loadList(QStringLiteral("reminders.json"));
    bool dirty = false;
    if (m_lists.isEmpty()) {
        m_lists << QVariantMap{{QStringLiteral("id"), newId()},
                               {QStringLiteral("name"), QStringLiteral("Reminders")},
                               {QStringLiteral("color"), QStringLiteral("#0a84ff")}};
        dirty = true;
    }
    const QString home = firstListId();
    for (QVariant& v : m_items) {
        QVariantMap m = v.toMap();
        // Pre-lists schema (no flagged/listId): priority was 0 low,
        // 1 normal, 2 high -> shift onto 0 none, 1 low, 2 med, 3 high.
        if (!m.contains(QStringLiteral("flagged"))) {
            m[QStringLiteral("priority")] =
                qBound(0, m.value(QStringLiteral("priority")).toInt() + 1, 3);
            m[QStringLiteral("flagged")] = false;
            m[QStringLiteral("notes")] = QString();
            dirty = true;
        }
        const QString lid = m.value(QStringLiteral("listId")).toString();
        bool known = false;
        for (const QVariant& lv : m_lists)
            if (lv.toMap().value(QStringLiteral("id")).toString() == lid)
                known = true;
        if (!known) {
            m[QStringLiteral("listId")] = home;
            dirty = true;
        }
        v = m;
    }
    if (dirty) persist();
}

QString RemindersBackend::firstListId() const {
    return m_lists.isEmpty()
        ? QString()
        : m_lists.first().toMap().value(QStringLiteral("id")).toString();
}

void RemindersBackend::persist() {
    std::stable_sort(m_items.begin(), m_items.end(),
                     [](const QVariant& a, const QVariant& b) {
                         const QVariantMap ma = a.toMap(), mb = b.toMap();
                         const bool da = ma.value(QStringLiteral("done")).toBool();
                         const bool db = mb.value(QStringLiteral("done")).toBool();
                         if (da != db) return !da;
                         const QString dueA = ma.value(QStringLiteral("due")).toString();
                         const QString dueB = mb.value(QStringLiteral("due")).toString();
                         if (dueA.isEmpty() != dueB.isEmpty()) return !dueA.isEmpty();
                         if (dueA != dueB) return dueA < dueB;
                         const int pa = ma.value(QStringLiteral("priority")).toInt();
                         const int pb = mb.value(QStringLiteral("priority")).toInt();
                         if (pa != pb) return pa > pb;
                         return ma.value(QStringLiteral("created")).toString()
                              < mb.value(QStringLiteral("created")).toString();
                     });
    const bool ok = saveList(QStringLiteral("reminders.json"), m_items)
                 && saveList(QStringLiteral("reminder-lists.json"), m_lists);
    m_error = ok ? QString()
                 : QStringLiteral("Could not write reminders in the app data folder.");
    emit changed();
}

QVariantList RemindersBackend::lists() const {
    QVariantList out;
    for (const QVariant& lv : m_lists) {
        QVariantMap row = lv.toMap();
        int open = 0;
        for (const QVariant& v : m_items) {
            const QVariantMap m = v.toMap();
            if (m.value(QStringLiteral("listId")).toString()
                    == row.value(QStringLiteral("id")).toString()
                && !m.value(QStringLiteral("done")).toBool())
                ++open;
        }
        row[QStringLiteral("openCount")] = open;
        out << row;
    }
    return out;
}

QVariantMap RemindersBackend::counts() const {
    const QDateTime now = QDateTime::currentDateTime();
    const QString today = QDate::currentDate().toString(Qt::ISODate);
    int cToday = 0, cScheduled = 0, cFlagged = 0, cAll = 0, cDone = 0,
        cOverdue = 0;
    for (const QVariant& v : m_items) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("done")).toBool()) {
            ++cDone;
            continue;
        }
        ++cAll;
        const QString due = m.value(QStringLiteral("due")).toString();
        const bool overdue = !due.isEmpty() && dueMoment(due) < now;
        if (overdue) ++cOverdue;
        if (!due.isEmpty()) {
            ++cScheduled;
            if (due.left(10) == today || overdue) ++cToday;
        }
        if (m.value(QStringLiteral("flagged")).toBool()) ++cFlagged;
    }
    return {{QStringLiteral("today"), cToday},
            {QStringLiteral("scheduled"), cScheduled},
            {QStringLiteral("flagged"), cFlagged},
            {QStringLiteral("all"), cAll},
            {QStringLiteral("completed"), cDone},
