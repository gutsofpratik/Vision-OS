#include "backend.h"
#include <QDateTime>
#include <algorithm>

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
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

// ---- Natural-language quick add ------------------------------------
// Phrases are stripped only from the ends of the text (a chain like
// "tomorrow 9am flagged #food" peels one phrase at a time), so a
// date word inside a title is never eaten. First phrase found for a
// field wins; a second one stops the peel and stays in the title.
struct QuickParse {
    QString title;
    QDate date;          // invalid = no date phrase
    QTime time;          // invalid = date-only
    bool timeOnly = false;   // bare time: roll to tomorrow once past
    bool repeatWeekday = false; // "every Friday": roll a week if past
    QString repeat;      // Daily|Weekly|Monthly|Yearly|""
    bool flagged = false;
    int priority = -1;   // -1 = not said
    QStringList tags;
    bool matched = false;
};

int weekdayNumber(const QString& w) { // Qt: Mon=1..Sun=7, 0 = no
    static const QHash<QString, int> map = {
        {"monday", 1}, {"mon", 1}, {"tuesday", 2}, {"tue", 2},
        {"tues", 2}, {"wednesday", 3}, {"wed", 3}, {"thursday", 4},
        {"thu", 4}, {"thur", 4}, {"thurs", 4}, {"friday", 5},
        {"fri", 5}, {"saturday", 6}, {"sat", 6}, {"sunday", 7},
        {"sun", 7}};
    return map.value(w.toLower(), 0);
}
int monthNumber(const QString& w) {
    static const QHash<QString, int> map = {
        {"january", 1}, {"jan", 1}, {"february", 2}, {"feb", 2},
        {"march", 3}, {"mar", 3}, {"april", 4}, {"apr", 4},
        {"may", 5}, {"june", 6}, {"jun", 6}, {"july", 7}, {"jul", 7},
        {"august", 8}, {"aug", 8}, {"september", 9}, {"sep", 9},
        {"sept", 9}, {"october", 10}, {"oct", 10}, {"november", 11},
        {"nov", 11}, {"december", 12}, {"dec", 12}};
    return map.value(w.toLower(), 0);
}
const QString& weekdayPat() {
    static const QString p = QStringLiteral(
        "monday|tuesday|wednesday|thursday|friday|saturday|sunday|"
        "mon|tues|tue|wed|thurs|thur|thu|fri|sat|sun");
    return p;
}
const QString& monthPat() {
    static const QString p = QStringLiteral(
        "january|february|march|april|may|june|july|august|"
        "september|october|november|december|jan|feb|mar|apr|jun|"
        "jul|aug|sept|sep|oct|nov|dec");
    return p;
}
// Upcoming `weekday` (Qt numbering); strictlyFuture skips today.
QDate nextWeekday(QDate from, int weekday, bool strictlyFuture) {
    int delta = (weekday - from.dayOfWeek() + 7) % 7;
    if (delta == 0 && strictlyFuture) delta = 7;
    return from.addDays(delta);
}

// Try to peel ONE phrase off the end of `work` into `qp`.
// Returns 1 = peeled, 0 = no phrase, -1 = phrase-shaped but invalid
// or conflicting (stop peeling; leave the text as the title).
int peelSuffix(QString& work, QuickParse& qp, const QDateTime& now) {
    const QDate today = now.date();
    auto tryPat = [&](const QString& body) {
        // Optional separator/preposition before the phrase, optional
        // trailing full stop. The phrase must not be glued to a word.
        QRegularExpression re(
            QStringLiteral("(?:^|[\\s,]+)(?:on\\s+|at\\s+|by\\s+|due\\s+)?(?:")
            + body + QStringLiteral(")\\s*\\.?\\s*$"),
            QRegularExpression::CaseInsensitiveOption);
        return re.match(work);
    };
    auto cut = [&](const QRegularExpressionMatch& m) {
        work = work.left(m.capturedStart()).trimmed();
        qp.matched = true;
        return 1;
    };

    // #tag (accumulates)
    if (auto m = tryPat(QStringLiteral("#([\\p{L}0-9][\\p{L}0-9_-]*)"));
        m.hasMatch()) {
        qp.tags.prepend(m.captured(1));
        return cut(m);
    }
    // " !!": spaced bangs = priority (a title's own "!" is untouched)
    {
        QRegularExpression re(QStringLiteral("\\s(!{1,3})\\s*$"));
        if (auto m = re.match(work); m.hasMatch()) {
            if (qp.priority >= 0) return -1;
            qp.priority = int(m.captured(1).size());
            return cut(m);
        }
    }
    if (auto m = tryPat(QStringLiteral(
            "(?:(high|medium|med|low)\\s+priority|priority\\s*:?\\s*"
            "(high|medium|med|low)|urgent)"));
        m.hasMatch()) {
        if (qp.priority >= 0) return -1;
        const QString w = (m.captured(1) + m.captured(2)).toLower();
        qp.priority = w == QLatin1String("high") ? 3
                    : w.startsWith(QLatin1String("med")) ? 2
                    : w == QLatin1String("low") ? 1 : 3; // urgent
        if (w.isEmpty()) qp.flagged = true;               // urgent
        return cut(m);
    }
    if (auto m = tryPat(QStringLiteral("flagged|starred")); m.hasMatch())
        { qp.flagged = true; return cut(m); }

    // Repeat. "every other ..." cannot be represented -> not peeled.
    if (auto m = tryPat(QStringLiteral(
            "every\\s+(day|week|month|year)|daily|weekly|monthly|"
            "yearly|annually"));
        m.hasMatch()) {
        if (!qp.repeat.isEmpty()) return -1;
        const QString w = m.captured(0).toLower();
        qp.repeat = w.contains(QLatin1String("daily"))
                        || w.contains(QLatin1String("day"))
                        ? QStringLiteral("Daily")
                  : w.contains(QLatin1String("week")) ? QStringLiteral("Weekly")
                  : w.contains(QLatin1String("month")) ? QStringLiteral("Monthly")
                  : QStringLiteral("Yearly");
        return cut(m);
    }
    if (auto m = tryPat(QStringLiteral("every\\s+(") + weekdayPat()
                        + QStringLiteral(")"));
        m.hasMatch()) {
        if (!qp.repeat.isEmpty() || qp.date.isValid()) return -1;
        qp.repeat = QStringLiteral("Weekly");
        qp.repeatWeekday = true;
        qp.date = nextWeekday(today, weekdayNumber(m.captured(1)), false);
        return cut(m);
    }

    // Relative: in N minutes/hours (datetime) or days/weeks/months/
    // years (date-only).
    if (auto m = tryPat(QStringLiteral(
            "in\\s+(\\d+|an?)\\s+(minute|hour|day|week|month|year)s?"));
        m.hasMatch()) {
        if (qp.date.isValid()) return -1;
        const QString n = m.captured(1).toLower();
        const qint64 num = (n == QLatin1String("a")
                            || n == QLatin1String("an")) ? 1 : n.toLongLong();
        if (num <= 0 || num > 100000) return -1;
        if ((m.captured(2).toLower() == QLatin1String("month") && num > 1200)
            || (m.captured(2).toLower() == QLatin1String("year") && num > 100))
            return -1;
        const QString unit = m.captured(2).toLower();
        if (unit == QLatin1String("minute") || unit == QLatin1String("hour")) {
            if (qp.time.isValid()) return -1;
            const QDateTime when = now.addSecs(
                num * (unit == QLatin1String("hour") ? 3600 : 60));
            qp.date = when.date();
            qp.time = when.time();
        } else if (unit == QLatin1String("day")) qp.date = today.addDays(num);
        else if (unit == QLatin1String("week")) qp.date = today.addDays(7 * num);
        else if (unit == QLatin1String("month")) qp.date = today.addMonths(int(num));
        else qp.date = today.addYears(int(num));
        return cut(m);
    }

    // Named days.
    if (auto m = tryPat(QStringLiteral(
            "day\\s+after\\s+tomorrow|tomorrow|today|tonight|"
            "next\\s+(week|month|year)|this\\s+weekend"));
        m.hasMatch()) {
        if (qp.date.isValid()) return -1;
        const QString w = m.captured(0).toLower().simplified();
        if (w.contains(QLatin1String("after"))) qp.date = today.addDays(2);
        else if (w.contains(QLatin1String("tomorrow"))) qp.date = today.addDays(1);
        else if (w.contains(QLatin1String("tonight"))) {
            if (qp.time.isValid()) return -1;
            qp.date = today;
            qp.time = QTime(20, 0);
        } else if (w.contains(QLatin1String("today"))) qp.date = today;
        else if (w.contains(QLatin1String("weekend")))
            qp.date = nextWeekday(today, 6, false); // Saturday
        else if (m.captured(1).toLower() == QLatin1String("week"))
            qp.date = today.addDays(7);
        else if (m.captured(1).toLower() == QLatin1String("month"))
            qp.date = today.addMonths(1);
        else qp.date = today.addYears(1);
        return cut(m);
    }
    // Weekday, bare (includes today) or "next" (strictly future).
    if (auto m = tryPat(QStringLiteral("(next\\s+)?(") + weekdayPat()
                        + QStringLiteral(")"));
        m.hasMatch()) {
        if (qp.date.isValid()) return -1;
        qp.date = nextWeekday(today, weekdayNumber(m.captured(2)),
                              !m.captured(1).isEmpty());
        return cut(m);
    }
    // Month-name dates, either order, optional year (no year: the
    // next occurrence). Invalid day-of-month is never peeled.
    if (auto m = tryPat(QStringLiteral("(") + monthPat()
                        + QStringLiteral(
            ")\\s+(\\d{1,2})(?:st|nd|rd|th)?(?:,?\\s+(\\d{4}))?"));
        m.hasMatch()) {
        if (qp.date.isValid()) return -1;
        const int mon = monthNumber(m.captured(1));
        const int day = m.captured(2).toInt();
        const int year = m.captured(3).isEmpty() ? today.year()
                                                 : m.captured(3).toInt();
        QDate d(year, mon, day);
        if (!d.isValid()) return -1;
        if (m.captured(3).isEmpty() && d < today) d = d.addYears(1);
        qp.date = d;
        return cut(m);
    }
    if (auto m = tryPat(QStringLiteral(
            "(\\d{1,2})(?:st|nd|rd|th)?\\s+(") + monthPat()
            + QStringLiteral(")(?:,?\\s+(\\d{4}))?"));
        m.hasMatch()) {
        if (qp.date.isValid()) return -1;
        const int day = m.captured(1).toInt();
        const int mon = monthNumber(m.captured(2));
        const int year = m.captured(3).isEmpty() ? today.year()
                                                 : m.captured(3).toInt();
        QDate d(year, mon, day);
        if (!d.isValid()) return -1;
        if (m.captured(3).isEmpty() && d < today) d = d.addYears(1);
        qp.date = d;
        return cut(m);
    }
    if (auto m = tryPat(QStringLiteral("(\\d{4})-(\\d{2})-(\\d{2})"));
        m.hasMatch()) {
        if (qp.date.isValid()) return -1;
        const QDate d(m.captured(1).toInt(), m.captured(2).toInt(),
                      m.captured(3).toInt());
        if (!d.isValid()) return -1;
        qp.date = d;
        return cut(m);
    }

    // Times: 9am / 9:30 pm / at 17:45 / at 9 / noon / morning...
    if (auto m = tryPat(QStringLiteral(
            "(\\d{1,2})(?::(\\d{2}))?\\s*(am|pm)"));
        m.hasMatch()) {
        if (qp.time.isValid()) return -1;
        int hour = m.captured(1).toInt();
        const int min = m.captured(2).isEmpty() ? 0 : m.captured(2).toInt();
        if (hour < 1 || hour > 12 || min > 59) return -1;
        const bool pm = m.captured(3).toLower() == QLatin1String("pm");
        if (pm && hour != 12) hour += 12;
        if (!pm && hour == 12) hour = 0;
        qp.time = QTime(hour, min);
        return cut(m);
    }
    {
        // 24h / bare hour need the explicit "at" (a trailing number
        // alone is far more likely part of the title).
        QRegularExpression re(
            QStringLiteral("(?:^|[\\s,]+)at\\s+(\\d{1,2})"
                           "(?::(\\d{2}))?\\s*\\.?\\s*$"),
            QRegularExpression::CaseInsensitiveOption);
        if (auto m = re.match(work); m.hasMatch()) {
            if (qp.time.isValid()) return -1;
            const int hour = m.captured(1).toInt();
            const int min = m.captured(2).isEmpty()
                                ? 0 : m.captured(2).toInt();
            if (hour > 23 || min > 59) return -1;
            qp.time = QTime(hour, min);
            return cut(m);
        }
    }
    if (auto m = tryPat(QStringLiteral(
            "(?:in\\s+the\\s+)?(morning|afternoon|evening|night)|"
            "noon|midnight"));
        m.hasMatch()) {
        if (qp.time.isValid()) return -1;
        const QString w = m.captured(0).toLower();
        qp.time = w.contains(QLatin1String("morning")) ? QTime(9, 0)
                : w.contains(QLatin1String("afternoon")) ? QTime(15, 0)
                : w.contains(QLatin1String("evening")) ? QTime(18, 0)
                : w.contains(QLatin1String("night"))
                      && !w.contains(QLatin1String("midnight"))
                    ? QTime(21, 0)
                : w.contains(QLatin1String("noon")) ? QTime(12, 0)
                : QTime(0, 0); // midnight
        return cut(m);
    }
    return 0;
}

QuickParse parseQuick(const QString& text, const QDateTime& now) {
    QuickParse qp;
    QString work = text.trimmed();
    // "Remind me to ..." is an instruction, not part of the title.
    {
        QRegularExpression re(QStringLiteral("^remind\\s+me\\s+(?:to\\s+)?"),
                              QRegularExpression::CaseInsensitiveOption);
        if (auto m = re.match(work); m.hasMatch() && m.capturedEnd() < work.size()) {
            work = work.mid(m.capturedEnd()).trimmed();
            qp.matched = true;
        }
    }
    // Leading date phrase: "Tomorrow: buy milk", "Next Friday call mom".
    {
        QRegularExpression re(
            QStringLiteral("^(day\\s+after\\s+tomorrow|tomorrow|today|"
                           "tonight|next\\s+(?:week|month|year|")
            + weekdayPat() + QStringLiteral(")|")
            + weekdayPat()
            + QStringLiteral(")(?:\\s*[:,\\-]\\s*|\\s+)"),
            QRegularExpression::CaseInsensitiveOption);
        if (auto m = re.match(work);
            m.hasMatch() && m.capturedEnd() < work.size()) {
            // Reuse the suffix peeler on the phrase alone.
            QString phrase = m.captured(1);
            QuickParse probe;
            if (peelSuffix(phrase, probe, now) == 1 && phrase.isEmpty()
                && probe.date.isValid()) {
                qp.date = probe.date;
                qp.time = probe.time;
                qp.matched = true;
                work = work.mid(m.capturedEnd()).trimmed();
            }
        }
    }
    for (int guard = 0; guard < 10 && !work.isEmpty(); ++guard)
        if (peelSuffix(work, qp, now) != 1) break;
    // A trailing separator left by peeling ("Buy milk, tomorrow").
    while (work.endsWith(QLatin1Char(',')) || work.endsWith(QLatin1Char(':')))
        work.chop(1);
    qp.title = work.trimmed();

    // Resolve date/time into the stored due string.
    if (!qp.date.isValid() && qp.time.isValid()) {
        qp.date = now.date();
        qp.timeOnly = true;
        if (QDateTime(qp.date, qp.time) <= now) qp.date = qp.date.addDays(1);
    }
    if (!qp.date.isValid() && !qp.repeat.isEmpty())
        qp.date = now.date(); // first occurrence today (date-only)
    if (qp.repeatWeekday && qp.time.isValid()
        && QDateTime(qp.date, qp.time) <= now)
        qp.date = qp.date.addDays(7); // this week's slot already passed
    return qp;
}
QString quickDue(const QuickParse& qp) {
    if (!qp.date.isValid()) return QString();
    return qp.time.isValid()
        ? QDateTime(qp.date, qp.time).toString(
              QStringLiteral("yyyy-MM-dd HH:mm"))
        : qp.date.toString(Qt::ISODate);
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

QVariantMap RemindersBackend::parseQuickAddAt(const QString& text,
                                              const QString& nowIso) const {
    QDateTime now = QDateTime::fromString(nowIso, Qt::ISODate);
    if (!now.isValid()) now = QDateTime::currentDateTime();
    const QuickParse qp = parseQuick(text, now);
    const QString due = quickDue(qp);
    QStringList bits;
    if (!due.isEmpty()) bits << dueLabel(due, false);
    if (!qp.repeat.isEmpty())
        bits << QStringLiteral("↻ ") + qp.repeat;
    if (qp.flagged) bits << QStringLiteral("★ Flagged");
    if (qp.priority > 0)
        bits << (qp.priority == 3 ? QStringLiteral("High priority")
               : qp.priority == 2 ? QStringLiteral("Medium priority")
                                  : QStringLiteral("Low priority"));
    for (const QString& t : qp.tags) bits << QLatin1Char('#') + t;
    return {{QStringLiteral("title"), qp.title},
            {QStringLiteral("due"), due},
            {QStringLiteral("repeat"), qp.repeat},
            {QStringLiteral("flagged"), qp.flagged},
            {QStringLiteral("priority"), qMax(0, qp.priority)},
            {QStringLiteral("tags"), qp.tags.join(QLatin1Char(','))},
            {QStringLiteral("matched"), qp.matched},
            {QStringLiteral("summary"), bits.join(QStringLiteral(" · "))}};
}
QVariantMap RemindersBackend::parseQuickAdd(const QString& text) const {
    return parseQuickAddAt(text, QString());
}
QString RemindersBackend::addQuickItem(const QString& text,
                                       const QString& defaultDue,
                                       const QString& defaultListId,
                                       bool defaultFlagged) {
    const QVariantMap p = parseQuickAdd(text);
    const QString title = p.value(QStringLiteral("title")).toString();
    if (title.isEmpty()) {
        const QString summary = p.value(QStringLiteral("summary")).toString();
        m_error = summary.isEmpty()
            ? QStringLiteral("Give the reminder a title first.")
            : QStringLiteral("That was only a date (%1) — add a title.")
                  .arg(summary);
        emit changed();
        return QString();
    }
    const QString due = p.value(QStringLiteral("due")).toString();
    const QString id = addItem(
        title, due.isEmpty() ? defaultDue : due,
        p.value(QStringLiteral("priority")).toInt(), defaultListId,
        p.value(QStringLiteral("flagged")).toBool() || defaultFlagged,
        QString());
    if (id.isEmpty()) return id;
    const QString repeat = p.value(QStringLiteral("repeat")).toString();
    const QString tags = p.value(QStringLiteral("tags")).toString();
    if (!repeat.isEmpty() || !tags.isEmpty())
        setItemExtras(id,
                      repeat.isEmpty() ? QStringLiteral("Never") : repeat,
                      QStringLiteral("None"), QString(), tags, QString());
    return m_error.isEmpty() ? id : QString();
}
