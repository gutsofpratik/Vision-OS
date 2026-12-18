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
        // Pre-subtasks schema (or hand-edited JSON): normalise to a
        // list of {id, title, done, created, completedAt} maps.
        {
            QVariantList subs;
            for (const QVariant& sv :
                 m.value(QStringLiteral("subtasks")).toList()) {
                QVariantMap s = sv.toMap();
                if (s.value(QStringLiteral("title")).toString()
                        .trimmed().isEmpty())
                    continue;
                if (s.value(QStringLiteral("id")).toString().isEmpty())
                    s[QStringLiteral("id")] = newId();
                s[QStringLiteral("title")] =
                    s.value(QStringLiteral("title")).toString().trimmed();
                s[QStringLiteral("done")] =
                    s.value(QStringLiteral("done")).toBool();
                if (!s.contains(QStringLiteral("created")))
                    s[QStringLiteral("created")] = QString();
                if (!s.contains(QStringLiteral("completedAt")))
                    s[QStringLiteral("completedAt")] = QString();
                // Per-subtask due/flag (pre-existing files lack both;
                // a hand-edited invalid due is cleared, never trusted).
                const QString sdue =
                    s.value(QStringLiteral("due")).toString().trimmed();
                s[QStringLiteral("due")] =
                    (QDateTime::fromString(
                         sdue, QStringLiteral("yyyy-MM-dd HH:mm")).isValid()
                     || QDate::fromString(sdue, Qt::ISODate).isValid())
                        ? sdue : QString();
                s[QStringLiteral("flagged")] =
                    s.value(QStringLiteral("flagged")).toBool();
                subs << s;
            }
            if (subs != m.value(QStringLiteral("subtasks")).toList())
                dirty = true;
            m[QStringLiteral("subtasks")] = subs;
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
        bool overdue = !due.isEmpty() && dueMoment(due) < now;
        bool scheduled = !due.isEmpty();
        bool todayHit = scheduled && (due.left(10) == today || overdue);
        bool flagged = m.value(QStringLiteral("flagged")).toBool();
        // Open subtasks carry their own due/flag: they surface the
        // parent in Today/Scheduled/Flagged/overdue like its own.
        for (const QVariant& sv :
             m.value(QStringLiteral("subtasks")).toList()) {
            const QVariantMap sub = sv.toMap();
            if (sub.value(QStringLiteral("done")).toBool()) continue;
            if (sub.value(QStringLiteral("flagged")).toBool())
                flagged = true;
            const QString sdue = sub.value(QStringLiteral("due")).toString();
            if (!sdue.isEmpty()) {
                scheduled = true;
                const bool sOverdue = dueMoment(sdue) < now;
                if (sOverdue) overdue = true;
                if (sdue.left(10) == today || sOverdue) todayHit = true;
            }
        }
        if (overdue) ++cOverdue;
        if (scheduled) ++cScheduled;
        if (todayHit) ++cToday;
        if (flagged) ++cFlagged;
    }
    return {{QStringLiteral("today"), cToday},
            {QStringLiteral("scheduled"), cScheduled},
            {QStringLiteral("flagged"), cFlagged},
            {QStringLiteral("all"), cAll},
            {QStringLiteral("completed"), cDone},
            {QStringLiteral("overdue"), cOverdue}};
}

bool RemindersBackend::validDue(const QString& due) {
    const QString d = due.trimmed();
    if (d.isEmpty()
        || QDateTime::fromString(d, QStringLiteral("yyyy-MM-dd HH:mm")).isValid()
        || QDate::fromString(d, Qt::ISODate).isValid())
        return true;
    m_error = QStringLiteral("Due date must look like 2026-12-20 or 2026-12-20 09:30.");
    emit changed();
    return false;
}

QString RemindersBackend::initialState() const {
    return QString::fromLocal8Bit(qgetenv("GLASS_REM_STATE"));
}
QString RemindersBackend::addItem(const QString& title, const QString& due,
                               int priority, const QString& listId,
                               bool flagged, const QString& notes) {
    if (title.trimmed().isEmpty()) {
        m_error = QStringLiteral("Give the reminder a title first.");
        emit changed();
        return QString();
    }
    if (!validDue(due)) return QString();
    const QString id = newId();
    m_items << QVariantMap{
        {QStringLiteral("id"), id},
        {QStringLiteral("title"), title.trimmed()},
        {QStringLiteral("notes"), notes.trimmed()},
        {QStringLiteral("due"), due.trimmed()},
        {QStringLiteral("priority"), qBound(0, priority, 3)},
        {QStringLiteral("flagged"), flagged},
        {QStringLiteral("done"), false},
        {QStringLiteral("listId"), listId.isEmpty() ? firstListId() : listId},
        {QStringLiteral("created"),
         QDateTime::currentDateTime().toString(Qt::ISODate)},
        {QStringLiteral("completedAt"), QString()},
        {QStringLiteral("repeat"), QStringLiteral("Never")},
        {QStringLiteral("early"), QStringLiteral("None")},
        {QStringLiteral("location"), QString()},
        {QStringLiteral("tags"), QString()},
        {QStringLiteral("url"), QString()},
        {QStringLiteral("subtasks"), QVariantList{}}};
    persist();
    return m_error.isEmpty() ? id : QString();
}
void RemindersBackend::setItemExtras(const QString& id, const QString& repeat,
                                     const QString& early,
                                     const QString& location,
                                     const QString& tags, const QString& url) {
    for (QVariant& v : m_items) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("repeat")] = repeat;
            m[QStringLiteral("early")] = early;
            m[QStringLiteral("location")] = location.trimmed();
            m[QStringLiteral("tags")] = tags.trimmed();
            m[QStringLiteral("url")] = url.trimmed();
            v = m;
            break;
        }
    }
    persist();
}

void RemindersBackend::updateItem(const QString& id, const QString& title,
                                  const QString& due, int priority,
                                  const QString& listId, bool flagged,
                                  const QString& notes) {
    if (title.trimmed().isEmpty()) {
        m_error = QStringLiteral("Give the reminder a title first.");
        emit changed();
        return;
    }
    if (!validDue(due)) return;
    for (QVariant& v : m_items) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("title")] = title.trimmed();
            m[QStringLiteral("notes")] = notes.trimmed();
            m[QStringLiteral("due")] = due.trimmed();
            m[QStringLiteral("priority")] = qBound(0, priority, 3);
            m[QStringLiteral("flagged")] = flagged;
            if (!listId.isEmpty()) m[QStringLiteral("listId")] = listId;
            v = m;
            break;
        }
    }
    persist();
}

void RemindersBackend::toggleDone(const QString& id) {
    QVariantMap spawn;
    for (QVariant& v : m_items) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            const bool done = !m.value(QStringLiteral("done")).toBool();
            m[QStringLiteral("done")] = done;
            m[QStringLiteral("completedAt")] =
                done ? QDateTime::currentDateTime().toString(Qt::ISODate)
                     : QString();
            // Completing a reminder completes its subtasks (macOS).
            // Reopening the parent leaves subtasks as they are, so a
            // checklist finished earlier is not silently un-finished.
            if (done) {
                QVariantList subs =
                    m.value(QStringLiteral("subtasks")).toList();
                for (QVariant& sv : subs) {
                    QVariantMap s = sv.toMap();
                    if (!s.value(QStringLiteral("done")).toBool()) {
                        s[QStringLiteral("done")] = true;
                        s[QStringLiteral("completedAt")] =
                            QDateTime::currentDateTime().toString(Qt::ISODate);
                        sv = s;
                    }
                }
                m[QStringLiteral("subtasks")] = subs;
            }
            v = m;
            // Repeating reminder: completing it spawns the next occurrence
            // (due advanced past now, missed cycles skipped) and keeps the
            // completed instance in Completed, like macOS Reminders.
            const QString repeat = m.value(QStringLiteral("repeat")).toString();
            const QString due = m.value(QStringLiteral("due")).toString();
            if (done && !due.isEmpty() && repeat != QStringLiteral("Never")
                && !repeat.isEmpty()) {
                const bool dateOnly = due.size() == 10;
                QDateTime next = dueMoment(due);
                if (dateOnly) next.setTime(QTime(9, 0));
                const QDateTime now = QDateTime::currentDateTime();
                int cycles = 0;
                for (int guard = 0; next.isValid() && next <= now && guard < 10000; ++guard) {
                    if (repeat == QStringLiteral("Daily")) next = next.addDays(1);
                    else if (repeat == QStringLiteral("Weekly")) next = next.addDays(7);
                    else if (repeat == QStringLiteral("Monthly")) next = next.addMonths(1);
                    else if (repeat == QStringLiteral("Yearly")) next = next.addYears(1);
                    else break;
                    ++cycles;
                }
                if (next.isValid() && next > now) {
                    spawn = m;
                    spawn[QStringLiteral("id")] = newId();
                    spawn[QStringLiteral("done")] = false;
                    spawn[QStringLiteral("completedAt")] = QString();
                    spawn[QStringLiteral("due")] = dateOnly
                        ? next.date().toString(Qt::ISODate)
                        : next.toString(QStringLiteral("yyyy-MM-dd HH:mm"));
                    spawn[QStringLiteral("created")] =
                        QDateTime::currentDateTime().toString(Qt::ISODate);
                    // The next occurrence gets the checklist fresh:
                    // same subtasks, all open, new ids, flags kept,
                    // due dates shifted by the same repeat cycles
                    // (date-only stays date-only).
                    QVariantList subs =
                        spawn.value(QStringLiteral("subtasks")).toList();
                    for (QVariant& sv : subs) {
                        QVariantMap s = sv.toMap();
                        s[QStringLiteral("id")] = newId();
                        s[QStringLiteral("done")] = false;
                        s[QStringLiteral("completedAt")] = QString();
                        const QString sdue =
                            s.value(QStringLiteral("due")).toString();
                        if (!sdue.isEmpty() && cycles > 0) {
                            QDateTime shifted = dueMoment(sdue);
                            if (sdue.size() == 10)
                                shifted.setTime(QTime(9, 0));
                            for (int c = 0; c < cycles; ++c) {
                                if (repeat == QStringLiteral("Daily"))
                                    shifted = shifted.addDays(1);
                                else if (repeat == QStringLiteral("Weekly"))
                                    shifted = shifted.addDays(7);
                                else if (repeat == QStringLiteral("Monthly"))
                                    shifted = shifted.addMonths(1);
                                else if (repeat == QStringLiteral("Yearly"))
                                    shifted = shifted.addYears(1);
                            }
                            s[QStringLiteral("due")] = sdue.size() == 10
                                ? shifted.date().toString(Qt::ISODate)
                                : shifted.toString(
                                      QStringLiteral("yyyy-MM-dd HH:mm"));
                        }
                        sv = s;
                    }
                    spawn[QStringLiteral("subtasks")] = subs;
                }
            }
            break;
        }
    }
    if (!spawn.isEmpty()) m_items.append(spawn);
    persist();
}
void RemindersBackend::toggleFlag(const QString& id) {
    for (QVariant& v : m_items) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("flagged")] =
                !m.value(QStringLiteral("flagged")).toBool();
            v = m;
            break;
        }
    }
    persist();
}
void RemindersBackend::removeItem(const QString& id) {
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items[i].toMap().value(QStringLiteral("id")).toString() == id) {
            m_items.removeAt(i);
            break;
        }
    persist();
}
void RemindersBackend::clearDone() {
    QVariantList keep;
    for (const QVariant& v : m_items)
        if (!v.toMap().value(QStringLiteral("done")).toBool()) keep << v;
    m_items = keep;
    persist();
}

// Runs `fn` on the subtask list of the item with `parentId`, then
// persists. Returns false (with `error` set) when there is no such
// reminder, so callers never silently edit nothing.
namespace {
template <typename Fn>
bool editSubtasks(QVariantList& items, const QString& parentId, Fn fn) {
    for (QVariant& v : items) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == parentId) {
            QVariantList subs = m.value(QStringLiteral("subtasks")).toList();
            fn(subs);
            m[QStringLiteral("subtasks")] = subs;
            v = m;
            return true;
        }
    }
    return false;
}
int subtaskIndex(const QVariantList& subs, const QString& subtaskId) {
    for (int i = 0; i < subs.size(); ++i)
        if (subs[i].toMap().value(QStringLiteral("id")).toString()
            == subtaskId)
            return i;
    return -1;
}
} // namespace

QVariantList RemindersBackend::subtasks(const QString& parentId) const {
    const QDateTime now = QDateTime::currentDateTime();
    const QString today = QDate::currentDate().toString(Qt::ISODate);
    for (const QVariant& v : m_items) {
        const QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() != parentId)
            continue;
        QVariantList out;
        for (const QVariant& sv :
             m.value(QStringLiteral("subtasks")).toList()) {
            QVariantMap s = sv.toMap();
            const QString due = s.value(QStringLiteral("due")).toString();
            const bool overdue = !s.value(QStringLiteral("done")).toBool()
                && !due.isEmpty() && dueMoment(due) < now;
            s[QStringLiteral("overdue")] = overdue;
            s[QStringLiteral("dueToday")] =
                !due.isEmpty() && due.left(10) == today;
            s[QStringLiteral("dueLabel")] = dueLabel(due, overdue);
            out << s;
        }
        return out;
    }
    return {};
}
QString RemindersBackend::addSubtask(const QString& parentId,
                                     const QString& title) {
    if (title.trimmed().isEmpty()) {
        m_error = QStringLiteral("Give the subtask a title first.");
        emit changed();
        return QString();
    }
    const QString id = newId();
    const bool found = editSubtasks(m_items, parentId,
        [&](QVariantList& subs) {
            subs << QVariantMap{
                {QStringLiteral("id"), id},
                {QStringLiteral("title"), title.trimmed()},
                {QStringLiteral("done"), false},
                {QStringLiteral("created"),
                 QDateTime::currentDateTime().toString(Qt::ISODate)},
                {QStringLiteral("completedAt"), QString()},
                {QStringLiteral("due"), QString()},
                {QStringLiteral("flagged"), false}};
        });
    if (!found) {
        m_error = QStringLiteral("That reminder no longer exists.");
        emit changed();
        return QString();
    }
    persist();
    return m_error.isEmpty() ? id : QString();
}
void RemindersBackend::toggleSubtask(const QString& parentId,
                                     const QString& subtaskId) {
    editSubtasks(m_items, parentId, [&](QVariantList& subs) {
        const int i = subtaskIndex(subs, subtaskId);
        if (i < 0) return;
        QVariantMap s = subs[i].toMap();
        const bool done = !s.value(QStringLiteral("done")).toBool();
        s[QStringLiteral("done")] = done;
        s[QStringLiteral("completedAt")] =
            done ? QDateTime::currentDateTime().toString(Qt::ISODate)
                 : QString();
        subs[i] = s;
    });
    persist();
}
void RemindersBackend::renameSubtask(const QString& parentId,
                                     const QString& subtaskId,
                                     const QString& title) {
    if (title.trimmed().isEmpty()) {
        m_error = QStringLiteral("Give the subtask a title first.");
        emit changed();
        return;
    }
    editSubtasks(m_items, parentId, [&](QVariantList& subs) {
        const int i = subtaskIndex(subs, subtaskId);
        if (i < 0) return;
        QVariantMap s = subs[i].toMap();
        s[QStringLiteral("title")] = title.trimmed();
        subs[i] = s;
    });
    persist();
}
void RemindersBackend::removeSubtask(const QString& parentId,
                                     const QString& subtaskId) {
    editSubtasks(m_items, parentId, [&](QVariantList& subs) {
        const int i = subtaskIndex(subs, subtaskId);
        if (i >= 0) subs.removeAt(i);
    });
    persist();
}
void RemindersBackend::moveSubtask(const QString& parentId,
                                   const QString& subtaskId, int delta) {
    editSubtasks(m_items, parentId, [&](QVariantList& subs) {
        const int i = subtaskIndex(subs, subtaskId);
        const int j = qBound(0, i + delta, int(subs.size()) - 1);
        if (i >= 0 && i != j) subs.move(i, j);
    });
    persist();
}
void RemindersBackend::setSubtaskDue(const QString& parentId,
                                     const QString& subtaskId,
                                     const QString& due) {
    if (!validDue(due)) return;
    editSubtasks(m_items, parentId, [&](QVariantList& subs) {
        const int i = subtaskIndex(subs, subtaskId);
        if (i < 0) return;
        QVariantMap s = subs[i].toMap();
        s[QStringLiteral("due")] = due.trimmed();
        subs[i] = s;
    });
    persist();
}
void RemindersBackend::toggleSubtaskFlag(const QString& parentId,
                                         const QString& subtaskId) {
    editSubtasks(m_items, parentId, [&](QVariantList& subs) {
        const int i = subtaskIndex(subs, subtaskId);
        if (i < 0) return;
        QVariantMap s = subs[i].toMap();
        s[QStringLiteral("flagged")] =
            !s.value(QStringLiteral("flagged")).toBool();
        subs[i] = s;
    });
    persist();
}
void RemindersBackend::clearCompletedSubtasks(const QString& parentId) {
    editSubtasks(m_items, parentId, [](QVariantList& subs) {
        QVariantList keep;
        for (const QVariant& sv : subs)
            if (!sv.toMap().value(QStringLiteral("done")).toBool())
                keep << sv;
        subs = keep;
    });
    persist();
}

void RemindersBackend::addList(const QString& name, const QString& color) {
    if (name.trimmed().isEmpty()) {
        m_error = QStringLiteral("Give the list a name first.");
        emit changed();
        return;
    }
    m_lists << QVariantMap{{QStringLiteral("id"), newId()},
                           {QStringLiteral("name"), name.trimmed()},
                           {QStringLiteral("color"),
                            color.isEmpty() ? QStringLiteral("#0a84ff") : color}};
    persist();
}
void RemindersBackend::editList(const QString& id, const QString& name,
                                const QString& color) {
    if (name.trimmed().isEmpty()) {
        m_error = QStringLiteral("Give the list a name first.");
        emit changed();
        return;
    }
    for (QVariant& v : m_lists) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("name")] = name.trimmed();
            if (!color.isEmpty()) m[QStringLiteral("color")] = color;
            v = m;
            break;
        }
    }
    persist();
}
void RemindersBackend::removeList(const QString& id) {
    if (m_lists.size() <= 1) {
        m_error = QStringLiteral("The last list cannot be deleted.");
        emit changed();
        return;
    }
    QString fallback;
    for (const QVariant& lv : m_lists) {
        const QString lid = lv.toMap().value(QStringLiteral("id")).toString();
        if (lid != id) { fallback = lid; break; }
    }
    for (QVariant& v : m_items) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("listId")).toString() == id) {
            m[QStringLiteral("listId")] = fallback;
            v = m;
        }
    }
    for (int i = 0; i < m_lists.size(); ++i)
        if (m_lists[i].toMap().value(QStringLiteral("id")).toString() == id) {
            m_lists.removeAt(i);
            break;
        }
    persist();
}

QVariantList RemindersBackend::filtered(const QString& mode,
                                        const QString& listId,
                                        const QString& query) const {
    const QDateTime now = QDateTime::currentDateTime();
    const QString today = QDate::currentDate().toString(Qt::ISODate);
    const QString q = query.trimmed().toLower();
    const QString wantList = listId.isEmpty() ? firstListId() : listId;
    QVariantList out;
    for (const QVariant& v : m_items) {
        const QVariantMap m = v.toMap();
        const bool done = m.value(QStringLiteral("done")).toBool();
        const QString due = m.value(QStringLiteral("due")).toString();
        const bool overdue = !done && !due.isEmpty() && dueMoment(due) < now;
        QString listName, listColor = QStringLiteral("#0a84ff");
        for (const QVariant& lv : m_lists) {
            const QVariantMap lm = lv.toMap();
            if (lm.value(QStringLiteral("id")).toString()
                == m.value(QStringLiteral("listId")).toString()) {
                listName = lm.value(QStringLiteral("name")).toString();
                listColor = lm.value(QStringLiteral("color")).toString();
                break;
            }
        }
        bool subtaskMatch = false;
        int subtaskDone = 0, subtaskFlagged = 0, subtaskOverdue = 0;
        bool subtaskToday = false, subtaskScheduled = false;
        QString subtaskNextDue;
        const QVariantList subs = m.value(QStringLiteral("subtasks")).toList();
        for (const QVariant& sv : subs) {
            const QVariantMap s = sv.toMap();
            const bool sDone = s.value(QStringLiteral("done")).toBool();
            if (sDone) ++subtaskDone;
            if (!q.isEmpty()
                && s.value(QStringLiteral("title")).toString()
                       .toLower().contains(q))
                subtaskMatch = true;
            if (sDone) continue;
            if (s.value(QStringLiteral("flagged")).toBool())
                ++subtaskFlagged;
            const QString sdue = s.value(QStringLiteral("due")).toString();
            if (!sdue.isEmpty()) {
                subtaskScheduled = true;
                const bool sOverdue = dueMoment(sdue) < now;
                if (sOverdue) ++subtaskOverdue;
                if (sdue.left(10) == today || sOverdue)
                    subtaskToday = true;
                if (subtaskNextDue.isEmpty() || sdue < subtaskNextDue)
                    subtaskNextDue = sdue;
            }
        }
        if (!q.isEmpty() && !subtaskMatch
            && !m.value(QStringLiteral("title")).toString().toLower().contains(q)
            && !m.value(QStringLiteral("notes")).toString().toLower().contains(q)
            && !m.value(QStringLiteral("tags")).toString().toLower().contains(q)
            && !m.value(QStringLiteral("location")).toString().toLower().contains(q)
            && !listName.toLower().contains(q))
            continue;
        bool keep = false;
        if (mode == QStringLiteral("today"))
            keep = !done && ((!due.isEmpty()
                              && (due.left(10) == today || overdue))
                             || subtaskToday);
        else if (mode == QStringLiteral("scheduled"))
            keep = !done && (!due.isEmpty() || subtaskScheduled);
        else if (mode == QStringLiteral("flagged"))
            keep = !done && (m.value(QStringLiteral("flagged")).toBool()
                             || subtaskFlagged > 0);
        else if (mode == QStringLiteral("completed"))
            keep = done;
        else if (mode == QStringLiteral("overdue"))
            keep = overdue || (!done && subtaskOverdue > 0);
        else if (mode == QStringLiteral("list"))
            keep = m.value(QStringLiteral("listId")).toString() == wantList;
        else // all
            keep = !done;
        if (!keep) continue;
        QVariantMap row = m;
        row[QStringLiteral("overdue")] = overdue;
        row[QStringLiteral("dueToday")] = !due.isEmpty() && due.left(10) == today;
        row[QStringLiteral("dueLabel")] = dueLabel(due, overdue);
        row[QStringLiteral("listName")] = listName;
        row[QStringLiteral("listColor")] = listColor;
        row[QStringLiteral("subtaskTotal")] = int(subs.size());
        row[QStringLiteral("subtaskDone")] = subtaskDone;
        row[QStringLiteral("subtaskOpen")] = int(subs.size()) - subtaskDone;
        row[QStringLiteral("subtaskFlagged")] = subtaskFlagged;
        row[QStringLiteral("subtaskOverdue")] = subtaskOverdue;
        row[QStringLiteral("subtaskNextDueLabel")] =
            subtaskNextDue.isEmpty()
                ? QString()
                : dueLabel(subtaskNextDue,
                           dueMoment(subtaskNextDue) < now);
        out << row;
    }
    return out;
}

QString RemindersBackend::dueToday() const {
    QDateTime t(QDate::currentDate(), QTime(9, 0));
    if (t <= QDateTime::currentDateTime())
        t = QDateTime::currentDateTime().addSecs(3600);
    return t.toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}
QString RemindersBackend::dueTomorrow() const {
    return QDateTime(QDate::currentDate().addDays(1), QTime(9, 0))
        .toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}
QString RemindersBackend::dueNextWeek() const {
    return QDateTime(QDate::currentDate().addDays(7), QTime(9, 0))
        .toString(QStringLiteral("yyyy-MM-dd HH:mm"));
}
