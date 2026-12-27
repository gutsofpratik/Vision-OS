#include "backend.h"
#include "glasswallpaper.h"
#include <QDateTime>
#include <algorithm>

#include <QDir>
#include <QFile>
#include <QSaveFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSet>
#include <climits>
#include <QSettings>
#include <QStandardPaths>
#include <QUuid>
#include <cerrno>
#include <fcntl.h>
#include <sys/stat.h>
#include <unistd.h>
#ifdef GLASS_HAVE_QTDBUS
#include <QDBusConnection>
#include <QDBusMessage>
#endif
namespace {
QString dataFile(const QString& name) {
    QString dir = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    return dir + QLatin1Char('/') + name;
}

// Settings > Privacy > Reminders master switch (batch945).
// Reminders has no portal table in Settings' kPrivacyCaps, so
// the master switch is enforced against nothing there; the
// native app must read it itself, mirroring Settings'
// privacyMasterOn() exactly: shared store first, legacy
// Settings-local copy second, default on.
bool remindersMasterOn() {
    const QString key = QStringLiteral(
        "customize/privacy-cap-allow-apps-to-request-app-reminders");
    const QVariant v = GlassWallpaper::sharedGet(key, QVariant());
    if (v.isValid()) return v.toBool();
    QSettings st(QStringLiteral("GlassOS"),
                 QStringLiteral("glass-settings"));
    return st.value(QStringLiteral("glass-settings-team1/")
                        + key.mid(10),
                    true)
        .toBool();
}
const QString kRemindersOffNote = QStringLiteral(
    "Reminders is off in Settings, so Reminders can't read your "
    "reminders. Turn it on in Settings, under Privacy, then try "
    "again. Nothing was read or changed.");
// Lists/items/smart-lists never need more than this (batch401).
constexpr qint64 kMaxRemindersStoreBytes = 8 * 1024 * 1024;
// Bounded regular-file-only read of a Reminders store: a planted
// FIFO must not block the constructor's open, a symlink to
// /dev/zero must not stream forever, and a huge store must not
// be read whole. O_NONBLOCK lets fstat refuse non-regular
// files; the cap is checked on the fd and again while reading.
// *moveAside only for a regular oversize/unreadable store, so it
// can be preserved as .corrupt-*; FIFO/device/symlink-to-one is
// left exactly in place, never renamed or followed.
bool readBoundedList(const QString& path, QByteArray* out,
                     bool* moveAside) {
    *moveAside = false;
    const int fd = ::open(path.toUtf8().constData(),
                          O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) return false;
    struct stat st {};
    if (::fstat(fd, &st) != 0 || !S_ISREG(st.st_mode)) {
        ::close(fd);
        return false;
    }
    if (st.st_size > kMaxRemindersStoreBytes) {
        ::close(fd);
        *moveAside = true;
        return false;
    }
    QByteArray data;
    bool ok = true;
    while (ok) {
        char buf[16384];
        const ssize_t n = ::read(fd, buf, sizeof buf);
        if (n > 0) {
            data.append(buf, int(n));
            if (data.size() > kMaxRemindersStoreBytes) ok = false;
        } else if (n == 0) {
            break;
        } else if (errno != EINTR) {
            ok = false;
        }
    }
    ::close(fd);
    if (!ok) {
        *moveAside = true;
        return false;
    }
    *out = data;
    return true;
}
QVariantList loadList(const QString& name) {
    const QString path = dataFile(name);
    QByteArray raw;
    bool moveAside = false;
    if (!readBoundedList(path, &raw, &moveAside)) {
        if (moveAside)
            QFile::rename(path, path + QStringLiteral(".corrupt-")
                + QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd-HHmmss")));
        return {};
    }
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
QByteArray serializeStore(const QVariantList& list) {
    return QJsonDocument(QJsonArray::fromVariantList(list)).toJson();
}
bool storeFits(const QVariantList& list) {
    return serializeStore(list).size() <= kMaxRemindersStoreBytes;
}
bool saveList(const QString& name, const QVariantList& list) {
    // Backend batch1153 (remind1153): never persist a store the
    // loader would refuse whole. readBoundedList caps each store
    // at kMaxRemindersStoreBytes and moves an oversize one aside
    // as .corrupt-*, but saveList wrote unbounded -- one pasted
    // 9 MiB notes value saved "successfully" and every reminder
    // vanished on the next launch. Refuse before touching the
    // file so the previous store stays byte-exact.
    const QByteArray bytes = serializeStore(list);
    if (bytes.size() > kMaxRemindersStoreBytes) return false;
    // Never replace a planted FIFO/device/symlink store path
    // (batch401): the bounded load left it in place on purpose;
    // surface the write error instead of silently swapping it.
    const QString path = dataFile(name);
    struct stat st {};
    if (::lstat(path.toUtf8().constData(), &st) == 0
            && !S_ISREG(st.st_mode))
        return false;
    // Atomic replace: a crash/power loss mid-write keeps the old file.
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly)) return false;
    // A short write (full disk / size limit) must never rename
    // the truncated temp over reminders.json (or the lists /
    // smart-lists stores) and report success: cancel, keep the
    // previous file byte-exact, and let persist() surface the
    // error so addItem & friends report failure instead of a
    // fake id (backend118; same shape as Writer backend114 /
    // Messages backend117).
    if (f.write(bytes) != bytes.size()) {
        f.cancelWriting();
        return false;
    }
    // Security batch1060: reminders.json (titles, notes, due
    // dates, locations), reminder-lists.json and
    // reminder-smartlists.json are private. QSaveFile with no
    // permissions set landed default-umask (0644), readable
    // by other local accounts wherever the home directory is
    // traversable; Messages (batch1025), Contacts (batch1030),
    // Calendar (batch1035), Mail (batch1040) and Browser
    // (batch1045) already save 0600. Set owner-only on the
    // open temp so the renamed store is 0600 from birth (a
    // pre-existing loose store tightens on this save), and
    // again after commit in case the rename kept old modes.
    f.setPermissions(QFileDevice::ReadOwner
                     | QFileDevice::WriteOwner);
    if (!f.commit()) return false;
    QFile::setPermissions(path, QFileDevice::ReadOwner
                                    | QFileDevice::WriteOwner);
    return true;
}
QString newId() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }

// Manual order helpers. sortOrder is one global sequence; new
// reminders append at the end (macOS grammar), a reorder renumbers
// the whole sequence 0..n-1 so values never collide or drift.
int sortOrderOf(const QVariantMap& m) {
    const QVariant v = m.value(QStringLiteral("sortOrder"));
    switch (v.typeId()) {
    case QMetaType::Int: case QMetaType::UInt:
    case QMetaType::LongLong: case QMetaType::ULongLong:
    case QMetaType::Double: case QMetaType::Float:
        return v.toInt();
    default:
        return INT_MAX; // missing/hand-edited: sorts last, then seeded
    }
}
int nextSortOrder(const QVariantList& items) {
    int next = 0;
    for (const QVariant& v : items) {
        const int so = sortOrderOf(v.toMap());
        if (so != INT_MAX) next = qMax(next, so + 1);
    }
    return next;
}

// "2026-12-20" means end of that day for overdue purposes.
QDateTime dueMoment(const QString& due) {
    if (due.isEmpty()) return {};
    if (due.size() == 10)
        return QDateTime(QDate::fromString(due, Qt::ISODate), QTime(23, 59));
    return QDateTime::fromString(due, QStringLiteral("yyyy-MM-dd HH:mm"));
}
// One repeat cycle forward, keeping the anchor day-of-month
// (batch798): plain addMonths/addYears clamp Jan 31 to Feb 28
// and the clamped day then sticks, so a monthly 31st reminder
// drifted to the 28th forever (yearly Feb 29 likewise). The
// anchor is the stored repeatAnchorDay when present, else the
// due day itself; short months clamp for that cycle only.
int repeatAnchorDay(const QVariantMap& m, const QDateTime& due) {
    const int stored =
        m.value(QStringLiteral("repeatAnchorDay")).toInt();
    return (stored >= 1 && stored <= 31) ? stored : due.date().day();
}
QDateTime advanceRepeat(const QDateTime& from, const QString& repeat,
                        int anchorDay) {
    if (repeat == QStringLiteral("Daily")) return from.addDays(1);
    if (repeat == QStringLiteral("Weekly")) return from.addDays(7);
    if (repeat != QStringLiteral("Monthly")
        && repeat != QStringLiteral("Yearly"))
        return from;
    const QDate first(from.date().year(), from.date().month(), 1);
    const QDate target = repeat == QStringLiteral("Monthly")
        ? first.addMonths(1)
        : first.addYears(1);
    QDateTime out = from;
    out.setDate(QDate(target.year(), target.month(),
                      qMin(anchorDay, target.daysInMonth())));
    return out;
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
    bool tonight = false; // date is today; 20:00 only if no time said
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

// Month-name date: an explicit year is exact (invalid stays
// invalid); with no year it is the next occurrence, so Feb 29
// scans forward to the next leap year instead of being dropped
// in a non-leap year or clamped to Feb 28 by addYears(1) once
// this year's leap day has passed. Feb 30 / Apr 31 never occur
// and stay invalid. The 8-year scan covers the 2096->2104 gap.
QDate monthDayDate(int mon, int day, const QString& yearText,
                   const QDate& today) {
    if (!yearText.isEmpty())
        return QDate(yearText.toInt(), mon, day);
    for (int y = today.year(); y <= today.year() + 8; ++y) {
        const QDate d(y, mon, day);
        if (d.isValid() && d >= today) return d;
    }
    return QDate();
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

    // Backend batch914: "every other <weekday>" is a fortnightly
    // repeat, which cannot be represented -- the repeat peel
    // below already leaves "every other week/day/..." whole,
    // but the bare-weekday peel further down ate the weekday
    // out of "every other Friday", mangling the title to
    // "Gym every other" and inventing a one-off due date with
    // no repeat. Stop peeling here so the phrase stays in the
    // title verbatim; chain suffixes after it (flagged/#tag/
    // time) were peeled by earlier iterations, when the text
    // did not yet end with the weekday.
    if (tryPat(QStringLiteral("every\\s+other\\s+(?:")
               + weekdayPat() + QStringLiteral(")s?"))
            .hasMatch())
        return -1;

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
            // Backend batch653: tonight anchors the date to today
            // and only defaults the time (20:00, applied in
            // parseQuick). Stamping 20:00 here made it look like
            // an explicit time, so "tonight 9pm" kept "tonight"
            // in the title and rolled the bare 9pm to tomorrow
            // once past, and "9pm tonight" kept "9pm" in the
            // title at 20:00. An explicit time either side wins.
            qp.date = today;
            qp.tonight = true;
        } else if (w.contains(QLatin1String("today"))) qp.date = today;
        else if (w.contains(QLatin1String("weekend")))
            // Backend batch983: Saturday AND Sunday are this
            // weekend. Aiming only at Saturday sent a Sunday
            // "this weekend" six days out to next Saturday,
            // skipping the weekend day it was said on (the bare
            // weekday phrase already includes today the same way).
            qp.date = today.dayOfWeek() >= 6
                ? today : nextWeekday(today, 6, false);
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
    // next occurrence, Feb 29 included). A day that never
    // occurs (Feb 30) is never peeled.
    if (auto m = tryPat(QStringLiteral("(") + monthPat()
                        + QStringLiteral(
            ")\\s+(\\d{1,2})(?:st|nd|rd|th)?(?:,?\\s+(\\d{4}))?"));
        m.hasMatch()) {
        if (qp.date.isValid()) return -1;
        const QDate d = monthDayDate(monthNumber(m.captured(1)),
                                     m.captured(2).toInt(),
                                     m.captured(3), today);
        if (!d.isValid()) return -1;
        qp.date = d;
        return cut(m);
    }
    if (auto m = tryPat(QStringLiteral(
            "(\\d{1,2})(?:st|nd|rd|th)?\\s+(") + monthPat()
            + QStringLiteral(")(?:,?\\s+(\\d{4}))?"));
        m.hasMatch()) {
        if (qp.date.isValid()) return -1;
        const QDate d = monthDayDate(monthNumber(m.captured(2)),
                                     m.captured(1).toInt(),
                                     m.captured(3), today);
        if (!d.isValid()) return -1;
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
                           "tonight|this\\s+weekend|"
                           "next\\s+(?:week|month|year|")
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
                qp.tonight = probe.tonight;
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
    if (qp.tonight && !qp.time.isValid())
        qp.time = QTime(20, 0); // tonight's default, explicit wins
    if (!qp.date.isValid() && qp.time.isValid()) {
        qp.date = now.date();
        qp.timeOnly = true;
        if (QDateTime(qp.date, qp.time) <= now) {
            // batch853: a generic repeat ("weekly 9am" said at
            // 10:00) rolls its first occurrence by one repeat
            // period, like "every Saturday 9am" rolls a week
            // below -- the bare-time one-day roll shifted the
            // anchor weekday/day-of-month every later occurrence
            // inherits (weekly landed Sunday, monthly the 20th).
            if (qp.repeat == QStringLiteral("Weekly"))
                qp.date = qp.date.addDays(7);
            else if (qp.repeat == QStringLiteral("Monthly"))
                qp.date = qp.date.addMonths(1);
            else if (qp.repeat == QStringLiteral("Yearly"))
                qp.date = qp.date.addYears(1);
            else
                qp.date = qp.date.addDays(1); // bare time / Daily
        }
    }
    if (!qp.date.isValid() && !qp.repeat.isEmpty())
        qp.date = now.date(); // first occurrence today (date-only)
    if (qp.repeatWeekday && qp.time.isValid()
        && QDateTime(qp.date, qp.time) <= now)
        qp.date = qp.date.addDays(7); // this week's slot already passed
    return qp;
}
bool hasSmartRules(const QVariantMap& sl) {
    return sl.value(QStringLiteral("flaggedOnly")).toBool()
        || sl.value(QStringLiteral("priorityMin")).toInt() > 0
        || !sl.value(QStringLiteral("tag")).toString().isEmpty()
        || sl.value(QStringLiteral("dueMode")).toString()
               != QStringLiteral("any")
        || !sl.value(QStringLiteral("listId")).toString().isEmpty();
}
// Item tags are free text ("groceries,home", "#work home"): tokenise
// on commas/space, strip '#', compare whole tokens case-insensitively
// so #work never matches #workshop.
bool itemHasTag(const QVariantMap& item, const QString& tag) {
    const QStringList tokens = item.value(QStringLiteral("tags"))
        .toString().split(QRegularExpression(QStringLiteral("[,\\s]+")),
                          Qt::SkipEmptyParts);
    for (QString token : tokens) {
        while (token.startsWith(QLatin1Char('#'))) token.remove(0, 1);
        if (token.compare(tag, Qt::CaseInsensitive) == 0) return true;
    }
    return false;
}
QString quickDue(const QuickParse& qp) {
    if (!qp.date.isValid()) return QString();
    return qp.time.isValid()
        ? QDateTime(qp.date, qp.time).toString(
              QStringLiteral("yyyy-MM-dd HH:mm"))
        : qp.date.toString(Qt::ISODate);
}
} // namespace

bool RemindersBackend::ensureLoaded() const {
    if (!remindersMasterOn()) { m_error = kRemindersOffNote; return false; }
    if (m_loaded) return true;
    // Flag first: persist() below refuses while !m_loaded, and
    // re-entry must not reload over in-memory edits.
    m_loaded = true;
    m_lists = loadList(QStringLiteral("reminder-lists.json"));
    m_items = loadList(QStringLiteral("reminders.json"));
    bool dirty = false;
    // Drifted list rows addList() would refuse (blank id/name,
    // duplicate id, non-map) never become blank lists (batch401).
    {
        QVariantList clean;
        QSet<QString> seenIds;
        for (const QVariant& v : m_lists) {
            const QVariantMap m = v.toMap();
            const QString id = m.value(QStringLiteral("id")).toString();
            if (id.isEmpty() || seenIds.contains(id)
                    || m.value(QStringLiteral("name")).toString()
                           .trimmed().isEmpty())
                continue;
            seenIds.insert(id);
            clean << v;
        }
        if (clean.size() != m_lists.size()) dirty = true;
        m_lists = clean;
    }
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
            QSet<QString> seenSubIds;
            for (const QVariant& sv :
                 m.value(QStringLiteral("subtasks")).toList()) {
                QVariantMap s = sv.toMap();
                if (s.value(QStringLiteral("title")).toString()
                        .trimmed().isEmpty())
                    continue;
                // Duplicate ids within one reminder shadow every
                // copy after the first (subtaskIndex returns the
                // first match), so toggle/rename/remove aimed at
                // a later copy hit the first instead. Re-id later
                // duplicates; the first keeps its id, and ids stay
                // scoped per parent (batch373).
                QString subId =
                    s.value(QStringLiteral("id")).toString();
                if (subId.isEmpty() || seenSubIds.contains(subId)) {
                    subId = newId();
                    s[QStringLiteral("id")] = subId;
                }
                seenSubIds.insert(subId);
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
    // Manual order: files predating sortOrder (or hand-edited into
    // duplicates/gaps of the wrong type) are seeded from the stored
    // order -- previously the due-date order persist() maintained --
    // so the list looks exactly as it did before the upgrade.
    {
        QSet<int> seen;
        bool valid = true;
        for (const QVariant& v : m_items) {
            const int so = sortOrderOf(v.toMap());
            if (so == INT_MAX || seen.contains(so)) valid = false;
            seen.insert(so);
        }
        if (!valid) {
            for (int i = 0; i < m_items.size(); ++i) {
                QVariantMap m = m_items[i].toMap();
                m[QStringLiteral("sortOrder")] = i;
                m_items[i] = m;
            }
            dirty = true;
        }
        // Display order is manual order even if a hand-edited file
        // stored the rows scrambled with valid sortOrders.
        std::stable_sort(m_items.begin(), m_items.end(),
                         [](const QVariant& a, const QVariant& b) {
                             return sortOrderOf(a.toMap())
                                  < sortOrderOf(b.toMap());
                         });
    }
    // Custom smart lists, normalised like everything else: invalid
    // or duplicate entries dropped, a rule pointing at a vanished
    // list cleared (and a rule-less result dropped with it).
    for (const QVariant& v :
         loadList(QStringLiteral("reminder-smartlists.json"))) {
        QString error;
        const QVariantMap sl = cleanSmartList(v.toMap(), &error, true);
        if (sl.isEmpty()) continue;
        bool dup = false;
        for (const QVariant& e : m_smartLists) {
            const QVariantMap em = e.toMap();
            dup = dup
                || em.value(QStringLiteral("id")).toString()
                       == sl.value(QStringLiteral("id")).toString()
                || em.value(QStringLiteral("name")).toString().compare(
                       sl.value(QStringLiteral("name")).toString(),
                       Qt::CaseInsensitive) == 0;
        }
        if (!dup) m_smartLists << sl;
    }
    // ensureLoaded() is const (read paths): defer the load-time
    // normalisation save to the ctor / first write, which persist
    // anyway. Re-deriving it next load is harmless meanwhile.
    if (dirty) m_dirtyPending = true;
    if (m_error == kRemindersOffNote) m_error.clear();
    return true;
}
RemindersBackend::RemindersBackend(QObject* parent) : QObject(parent) {
    // Master OFF: do not even read the reminder stores.
    if (!remindersMasterOn()) { m_error = kRemindersOffNote; return; }
    if (ensureLoaded() && m_dirtyPending) persist();
}
QVariantList RemindersBackend::items() const {
    if (!remindersMasterOn() || !ensureLoaded()) return {};
    return m_items;
}

QString RemindersBackend::firstListId() const {
    return m_lists.isEmpty()
        ? QString()
        : m_lists.first().toMap().value(QStringLiteral("id")).toString();
}

void RemindersBackend::persist() {
    // Never write a store that was gated off / never loaded:
    // that would overwrite reminders.json with an empty list.
    if (!remindersMasterOn() || !m_loaded) return;
    m_dirtyPending = false;
    // Stored order IS the manual order. Due/title/priority sorting
    // is a view concern (QML sortedRows); persist() must never
    // re-sort by due again or every edit would silently undo a
    // drag reorder.
    std::stable_sort(m_items.begin(), m_items.end(),
                     [](const QVariant& a, const QVariant& b) {
                         return sortOrderOf(a.toMap())
                              < sortOrderOf(b.toMap());
                     });
    // Evaluate all three: one refused/blocked store must not
    // starve the others of their save (batch401).
    const bool okItems = saveList(QStringLiteral("reminders.json"), m_items);
    const bool okLists = saveList(QStringLiteral("reminder-lists.json"), m_lists);
    const bool okSmart = saveList(QStringLiteral("reminder-smartlists.json"),
                                  m_smartLists);
    const bool ok = okItems && okLists && okSmart;
    // Backend batch1153 (remind1153): name the size refusal
    // honestly instead of a generic write failure.
    const bool oversize = !storeFits(m_items) || !storeFits(m_lists)
        || !storeFits(m_smartLists);
    m_error = ok ? QString()
        : oversize ? QStringLiteral(
              "That change is too large to save (the reminders "
              "store is limited to 8 MB), so the previous "
              "reminders were left unchanged. Shorten it and "
              "try again.")
                 : QStringLiteral("Could not write reminders in the app data folder.");
    emit changed();
}

QVariantList RemindersBackend::lists() const {
    if (!remindersMasterOn() || !ensureLoaded()) return {};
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
    if (!remindersMasterOn() || !ensureLoaded()) return {};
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
    // batch586: screenshot QA state is armed only offscreen
    // with GLASS_SCREENSHOT (scripts/screenshots.sh); a leaked
    // session env must never preselect a production UI state.
    if (qEnvironmentVariable("QT_QPA_PLATFORM")
            != QLatin1String("offscreen")
        || qgetenv("GLASS_SCREENSHOT").isEmpty())
        return QString();
    return QString::fromLocal8Bit(qgetenv("GLASS_REM_STATE"));
}
QString RemindersBackend::setting(const QString& key,
                                  const QString& fallback) const {
    return QSettings().value(key, fallback).toString();
}
void RemindersBackend::setSetting(const QString& key,
                                  const QString& value) {
    QSettings s; s.setValue(key, value); s.sync();
}
bool RemindersBackend::notificationDaemonRunning() const {
#ifdef GLASS_HAVE_QTDBUS
    QDBusConnection bus = QDBusConnection::sessionBus();
    if (!bus.isConnected()) return false;
    // ListNames, deliberately not isServiceRegistered: checking
    // must never D-Bus-activate the daemon (same rule as Calendar).
    const QDBusMessage reply = bus.call(
        QDBusMessage::createMethodCall(
            QStringLiteral("org.freedesktop.DBus"),
            QStringLiteral("/org/freedesktop/DBus"),
            QStringLiteral("org.freedesktop.DBus"),
            QStringLiteral("ListNames")),
        QDBus::Block, 300);
    if (reply.type() != QDBusMessage::ReplyMessage
        || reply.arguments().isEmpty())
        return false;
    return reply.arguments().first().toStringList()
        .contains(QStringLiteral("org.glassos.RemindersDaemon"));
#else
    return false;
#endif
}
QString RemindersBackend::addItem(const QString& title, const QString& due,
                               int priority, const QString& listId,
                               bool flagged, const QString& notes) {
    if (!ensureLoaded()) { emit changed(); return QString(); }
    if (title.trimmed().isEmpty()) {
        m_error = QStringLiteral("Give the reminder a title first.");
        emit changed();
        return QString();
    }
    if (!validDue(due)) return QString();
    const QString id = newId();
    QVariantList candidate = m_items;
    candidate << QVariantMap{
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
        {QStringLiteral("sortOrder"), nextSortOrder(m_items)},
        {QStringLiteral("subtasks"), QVariantList{}}};
    // Backend batch1153 (remind1153): refuse before mutating
    // memory or disk when the candidate store would pass the
    // loader's 8 MiB bound (saveList is the backstop for every
    // other mutator).
    if (!storeFits(candidate)) {
        m_error = QStringLiteral(
            "That reminder is too large to save (the reminders "
            "store is limited to 8 MB). Shorten the notes and "
            "try again.");
        emit changed();
        return QString();
    }
    m_items = candidate;
    persist();
    return m_error.isEmpty() ? id : QString();
}
void RemindersBackend::setItemExtras(const QString& id, const QString& repeat,
                                     const QString& early,
                                     const QString& location,
                                     const QString& tags, const QString& url) {
    if (!ensureLoaded()) { emit changed(); return; }
    for (QVariant& v : m_items) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            if (m.value(QStringLiteral("repeat")).toString() != repeat)
                m.remove(QStringLiteral("repeatAnchorDay"));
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
    if (!ensureLoaded()) { emit changed(); return; }
    if (title.trimmed().isEmpty()) {
        m_error = QStringLiteral("Give the reminder a title first.");
        emit changed();
        return;
    }
    if (!validDue(due)) return;
    QVariantList candidate = m_items;
    for (QVariant& v : candidate) {
        QVariantMap m = v.toMap();
        if (m.value(QStringLiteral("id")).toString() == id) {
            m[QStringLiteral("title")] = title.trimmed();
            m[QStringLiteral("notes")] = notes.trimmed();
            // A hand-edited due date re-anchors the repeat; the
            // stored anchor belongs to the old date (batch798).
            if (m.value(QStringLiteral("due")).toString()
                != due.trimmed())
                m.remove(QStringLiteral("repeatAnchorDay"));
            m[QStringLiteral("due")] = due.trimmed();
            m[QStringLiteral("priority")] = qBound(0, priority, 3);
            m[QStringLiteral("flagged")] = flagged;
            if (!listId.isEmpty()) m[QStringLiteral("listId")] = listId;
            v = m;
            break;
        }
    }
    // Backend batch1153 (remind1153): same candidate bound as
    // addItem -- an oversize edit must not poison the in-memory
    // list so every later save keeps failing.
    if (!storeFits(candidate)) {
        m_error = QStringLiteral(
            "That reminder is too large to save (the reminders "
            "store is limited to 8 MB). Shorten the notes and "
            "try again.");
        emit changed();
        return;
    }
    m_items = candidate;
    persist();
}

void RemindersBackend::toggleDone(const QString& id) {
    if (!ensureLoaded()) { emit changed(); return; }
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
                const int anchorDay = repeatAnchorDay(m, next);
                int cycles = 0;
                for (int guard = 0; next.isValid() && next <= now && guard < 10000; ++guard) {
                    const QDateTime advanced =
                        advanceRepeat(next, repeat, anchorDay);
                    if (advanced == next) break; // unknown repeat
                    next = advanced;
                    ++cycles;
                }
                if (next.isValid() && next > now) {
                    spawn = m;
                    // Remember the anchor so a clamped cycle
                    // (Feb 28 for a 31st monthly) restores the
                    // original day next cycle (batch798).
                    if (repeat == QStringLiteral("Monthly")
                        || repeat == QStringLiteral("Yearly"))
                        spawn[QStringLiteral("repeatAnchorDay")] =
                            anchorDay;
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
                            const int subAnchor =
                                repeatAnchorDay(s, shifted);
                            for (int c = 0; c < cycles; ++c)
                                shifted = advanceRepeat(
                                    shifted, repeat, subAnchor);
                            if (repeat == QStringLiteral("Monthly")
                                || repeat == QStringLiteral("Yearly"))
                                s[QStringLiteral("repeatAnchorDay")] =
                                    subAnchor;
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
    if (!spawn.isEmpty()) {
        // The copy inherits the parent's sortOrder; the next
        // occurrence is a new reminder, so it appends at the end
        // instead of colliding with the completed instance.
        spawn[QStringLiteral("sortOrder")] = nextSortOrder(m_items);
        m_items.append(spawn);
    }
    persist();
}

bool RemindersBackend::reorderItem(const QString& id,
                                   const QString& targetId,
                                   bool placeAfter) {
    if (!ensureLoaded()) { emit changed(); return false; }
    int from = -1, target = -1;
    for (int i = 0; i < m_items.size(); ++i) {
        const QString itemId =
            m_items[i].toMap().value(QStringLiteral("id")).toString();
        if (itemId == id) from = i;
        if (!targetId.isEmpty() && itemId == targetId) target = i;
    }
    if (from < 0 || (!targetId.isEmpty() && target < 0)) {
        m_error = QStringLiteral("That reminder no longer exists.");
        emit changed();
        return false;
    }
    if (id == targetId) return true; // dropped onto itself
    // Work in manual order (m_items is kept sorted by persist(),
    // but sort defensively so a hand-edited file cannot skew it).
    QVariantList ordered = m_items;
    std::stable_sort(ordered.begin(), ordered.end(),
                     [](const QVariant& a, const QVariant& b) {
                         return sortOrderOf(a.toMap())
                              < sortOrderOf(b.toMap());
                     });
    int src = -1, dst = -1;
    for (int i = 0; i < ordered.size(); ++i) {
        const QString itemId =
            ordered[i].toMap().value(QStringLiteral("id")).toString();
        if (itemId == id) src = i;
        if (!targetId.isEmpty() && itemId == targetId) dst = i;
    }
    const QVariant moving = ordered.takeAt(src);
    int insertAt;
    if (targetId.isEmpty())
        insertAt = placeAfter ? int(ordered.size()) : 0;
    else {
        if (dst > src) --dst; // removal shifted the target left
        insertAt = placeAfter ? dst + 1 : dst;
    }
    ordered.insert(insertAt, moving);
    bool same = ordered.size() == m_items.size();
    for (int i = 0; same && i < ordered.size(); ++i)
        same = ordered[i].toMap().value(QStringLiteral("id")).toString()
            == m_items[i].toMap().value(QStringLiteral("id")).toString();
    if (same) return true; // already in that slot: no write, no churn
    for (int i = 0; i < ordered.size(); ++i) {
        QVariantMap m = ordered[i].toMap();
        m[QStringLiteral("sortOrder")] = i;
        ordered[i] = m;
    }
    m_items = ordered;
    persist();
    return m_error.isEmpty();
}
void RemindersBackend::toggleFlag(const QString& id) {
    if (!ensureLoaded()) { emit changed(); return; }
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
    if (!ensureLoaded()) { emit changed(); return; }
    for (int i = 0; i < m_items.size(); ++i)
        if (m_items[i].toMap().value(QStringLiteral("id")).toString() == id) {
            m_items.removeAt(i);
            break;
        }
    persist();
}
void RemindersBackend::clearDone() {
    if (!ensureLoaded()) { emit changed(); return; }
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
    if (!remindersMasterOn() || !ensureLoaded()) return {};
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
    if (!ensureLoaded()) { emit changed(); return QString(); }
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
    if (!ensureLoaded()) { emit changed(); return; }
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
    if (!ensureLoaded()) { emit changed(); return; }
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
    if (!ensureLoaded()) { emit changed(); return; }
    editSubtasks(m_items, parentId, [&](QVariantList& subs) {
        const int i = subtaskIndex(subs, subtaskId);
        if (i >= 0) subs.removeAt(i);
    });
    persist();
}
void RemindersBackend::moveSubtask(const QString& parentId,
                                   const QString& subtaskId, int delta) {
    if (!ensureLoaded()) { emit changed(); return; }
    editSubtasks(m_items, parentId, [&](QVariantList& subs) {
        const int i = subtaskIndex(subs, subtaskId);
        const int j = qBound(0, i + delta, int(subs.size()) - 1);
        if (i >= 0 && i != j) subs.move(i, j);
    });
    persist();
}
bool RemindersBackend::reorderSubtask(const QString& parentId,
                                      const QString& subtaskId,
                                      const QString& targetId,
                                      bool placeAfter) {
    if (!ensureLoaded()) { emit changed(); return false; }
    QString problem;
    const bool found = editSubtasks(m_items, parentId,
        [&](QVariantList& subs) {
            const int from = subtaskIndex(subs, subtaskId);
            if (from < 0) {
                problem = QStringLiteral(
                    "That subtask no longer exists.");
                return;
            }
            if (targetId == subtaskId) return; // onto itself: no-op
            int insertAt;
            if (targetId.isEmpty()) {
                insertAt = placeAfter ? int(subs.size()) : 0;
            } else {
                const int target = subtaskIndex(subs, targetId);
                if (target < 0) {
                    problem = QStringLiteral(
                        "That subtask no longer exists.");
                    return;
                }
                insertAt = target + (placeAfter ? 1 : 0);
            }
            // Removing the subtask first shifts every slot after
            // its old position down by one.
            if (insertAt > from) --insertAt;
            if (insertAt != from) subs.move(from, insertAt);
        });
    if (!found)
        problem = QStringLiteral("That reminder no longer exists.");
    if (!problem.isEmpty()) {
        m_error = problem;
        emit changed();
        return false;
    }
    persist();
    return m_error.isEmpty();
}
void RemindersBackend::setSubtaskDue(const QString& parentId,
                                     const QString& subtaskId,
                                     const QString& due) {
    if (!ensureLoaded()) { emit changed(); return; }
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
    if (!ensureLoaded()) { emit changed(); return; }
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
    if (!ensureLoaded()) { emit changed(); return; }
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
    if (!ensureLoaded()) { emit changed(); return; }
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
    if (!ensureLoaded()) { emit changed(); return; }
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
    if (!ensureLoaded()) { emit changed(); return; }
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
    // Smart lists pointing at the deleted list lose that rule; one
    // left rule-less is removed rather than matching everything.
    QVariantList keptSmart;
    for (const QVariant& v : m_smartLists) {
        QVariantMap sl = v.toMap();
        if (sl.value(QStringLiteral("listId")).toString() == id)
            sl[QStringLiteral("listId")] = QString();
        if (hasSmartRules(sl)) keptSmart << sl;
    }
    m_smartLists = keptSmart;
    persist();
}

// ---- custom smart lists ---------------------------------------------
QVariantMap RemindersBackend::cleanSmartList(const QVariantMap& in,
                                             QString* error,
                                             bool lenient) const {
    const auto fail = [&](const QString& e) {
        if (error) *error = e;
        return QVariantMap{};
    };
    const QString name = in.value(QStringLiteral("name")).toString().trimmed();
    if (name.isEmpty() || name.size() > 40)
        return fail(QStringLiteral("A smart list name is 1 to 40 characters."));
    static const QStringList kBuiltins = {
        QStringLiteral("today"), QStringLiteral("scheduled"),
        QStringLiteral("all"), QStringLiteral("flagged"),
        QStringLiteral("completed"), QStringLiteral("overdue")};
    if (kBuiltins.contains(name.toLower()))
        return fail(QStringLiteral(
            "That name is already a built-in list."));
    const int priorityMin = in.value(QStringLiteral("priorityMin")).toInt();
    if (priorityMin < 0 || priorityMin > 3)
        return fail(QStringLiteral("Priority must be any, low, medium or high."));
    QString tag = in.value(QStringLiteral("tag")).toString().trimmed();
    while (tag.startsWith(QLatin1Char('#'))) tag.remove(0, 1);
    if (tag.size() > 40
        || tag.contains(QRegularExpression(QStringLiteral("[,\\s]"))))
        return fail(QStringLiteral("A tag rule is one word, up to 40 characters."));
    QString dueMode = in.value(QStringLiteral("dueMode")).toString()
                          .trimmed().toLower();
    if (dueMode.isEmpty()) dueMode = QStringLiteral("any");
    static const QStringList kDueModes = {
        QStringLiteral("any"), QStringLiteral("overdue"),
        QStringLiteral("today"), QStringLiteral("week"),
        QStringLiteral("month"), QStringLiteral("none")};
    if (!kDueModes.contains(dueMode)) {
        if (!lenient)
            return fail(QStringLiteral("Unknown due-date rule."));
        dueMode = QStringLiteral("any");
    }
    QString listId = in.value(QStringLiteral("listId")).toString().trimmed();
    if (!listId.isEmpty()) {
        bool known = false;
        for (const QVariant& lv : m_lists)
            known = known || lv.toMap().value(QStringLiteral("id"))
                                     .toString() == listId;
        if (!known) {
            if (!lenient)
                return fail(QStringLiteral("That list no longer exists."));
            listId.clear();
        }
    }
    QString color = in.value(QStringLiteral("color")).toString().trimmed();
    if (!QRegularExpression(QStringLiteral("^#[0-9a-fA-F]{6}$"))
             .match(color).hasMatch())
        color = QStringLiteral("#bf5af2");
    QVariantMap sl{
        {QStringLiteral("id"), in.value(QStringLiteral("id")).toString().trimmed()},
        {QStringLiteral("name"), name},
        {QStringLiteral("color"), color},
        {QStringLiteral("flaggedOnly"),
         in.value(QStringLiteral("flaggedOnly")).toBool()},
        {QStringLiteral("priorityMin"), priorityMin},
        {QStringLiteral("tag"), tag},
        {QStringLiteral("dueMode"), dueMode},
        {QStringLiteral("listId"), listId},
        {QStringLiteral("includeCompleted"),
         in.value(QStringLiteral("includeCompleted")).toBool()}};
    if (!hasSmartRules(sl))
        return fail(QStringLiteral("Choose at least one rule for this smart list."));
    if (error) error->clear();
    return sl;
}
QVariantMap RemindersBackend::smartListById(const QString& id) const {
    for (const QVariant& v : m_smartLists)
        if (v.toMap().value(QStringLiteral("id")).toString() == id)
            return v.toMap();
    return {};
}
bool RemindersBackend::matchesSmartList(const QVariantMap& sl,
                                        const QVariantMap& m) const {
    const bool done = m.value(QStringLiteral("done")).toBool();
    if (done && !sl.value(QStringLiteral("includeCompleted")).toBool())
        return false;
    if (sl.value(QStringLiteral("flaggedOnly")).toBool()
        && !m.value(QStringLiteral("flagged")).toBool()) {
        // An open flagged subtask surfaces its parent, like Flagged.
        bool subFlagged = false;
        for (const QVariant& sv : m.value(QStringLiteral("subtasks")).toList()) {
            const QVariantMap sub = sv.toMap();
            subFlagged = subFlagged
                || (!sub.value(QStringLiteral("done")).toBool()
                    && sub.value(QStringLiteral("flagged")).toBool());
        }
        if (!subFlagged) return false;
    }
    const int priorityMin = sl.value(QStringLiteral("priorityMin")).toInt();
    if (priorityMin > 0
        && m.value(QStringLiteral("priority")).toInt() < priorityMin)
        return false;
    const QString tag = sl.value(QStringLiteral("tag")).toString();
    if (!tag.isEmpty() && !itemHasTag(m, tag)) return false;
    const QString listId = sl.value(QStringLiteral("listId")).toString();
    if (!listId.isEmpty()
        && m.value(QStringLiteral("listId")).toString() != listId)
        return false;
    const QString dueMode = sl.value(QStringLiteral("dueMode")).toString();
    if (dueMode != QStringLiteral("any")) {
        // Candidate due moments: the reminder's own plus open
        // subtasks' (completed subtasks no longer surface it).
        QList<QDateTime> dues;
        const QDateTime own = dueMoment(
            m.value(QStringLiteral("due")).toString());
        if (own.isValid()) dues << own;
        for (const QVariant& sv : m.value(QStringLiteral("subtasks")).toList()) {
            const QVariantMap sub = sv.toMap();
            if (sub.value(QStringLiteral("done")).toBool()) continue;
            const QDateTime sd = dueMoment(
                sub.value(QStringLiteral("due")).toString());
            if (sd.isValid()) dues << sd;
        }
        const QDateTime now = QDateTime::currentDateTime();
        const QDate today = QDate::currentDate();
        bool hit = false;
        for (const QDateTime& d : dues) {
            if (dueMode == QStringLiteral("overdue")) hit = hit || d < now;
            else if (dueMode == QStringLiteral("today"))
                hit = hit || d.date() <= today;
            else if (dueMode == QStringLiteral("week"))
                hit = hit || d.date() <= today.addDays(7);
            else if (dueMode == QStringLiteral("month"))
                hit = hit || d.date() <= today.addDays(30);
        }
        if (dueMode == QStringLiteral("none")) hit = dues.isEmpty();
        if (!hit) return false;
    }
    return true;
}
QVariantList RemindersBackend::smartLists() const {
    if (!remindersMasterOn() || !ensureLoaded()) return {};
    QVariantList out;
    for (const QVariant& v : m_smartLists) {
        QVariantMap sl = v.toMap();
        int n = 0;
        for (const QVariant& iv : m_items)
            if (matchesSmartList(sl, iv.toMap())) ++n;
        sl[QStringLiteral("count")] = n;
        out << sl;
    }
    return out;
}
static QVariantMap smartResult(bool ok, const QString& error,
                               const QString& id = QString()) {
    QVariantMap r{{QStringLiteral("ok"), ok},
                  {QStringLiteral("error"), error}};
    if (!id.isEmpty()) r[QStringLiteral("id")] = id;
    return r;
}
QVariantMap RemindersBackend::createSmartList(
        const QString& name, const QString& color,
        const QVariantMap& criteria) {
    if (!ensureLoaded()) { emit changed(); return smartResult(false, m_error); }
    QVariantMap in = criteria;
    in[QStringLiteral("name")] = name;
    in[QStringLiteral("color")] = color;
    in[QStringLiteral("id")] = newId();
    QString error;
    const QVariantMap sl = cleanSmartList(in, &error, false);
    if (sl.isEmpty()) return smartResult(false, error);
    for (const QVariant& e : m_smartLists)
        if (e.toMap().value(QStringLiteral("name")).toString().compare(
                sl.value(QStringLiteral("name")).toString(),
                Qt::CaseInsensitive) == 0)
            return smartResult(false, QStringLiteral(
                "A smart list with that name already exists."));
    m_smartLists << sl;
    persist();
    return m_error.isEmpty()
        ? smartResult(true, QString(), sl.value(QStringLiteral("id")).toString())
        : smartResult(false, m_error);
}
QVariantMap RemindersBackend::updateSmartList(
        const QString& id, const QString& name, const QString& color,
        const QVariantMap& criteria) {
    if (!ensureLoaded()) { emit changed(); return smartResult(false, m_error); }
    for (QVariant& v : m_smartLists) {
        if (v.toMap().value(QStringLiteral("id")).toString() != id) continue;
        QVariantMap in = criteria;
        in[QStringLiteral("name")] = name;
        in[QStringLiteral("color")] = color;
        in[QStringLiteral("id")] = id;
        QString error;
        const QVariantMap sl = cleanSmartList(in, &error, false);
        if (sl.isEmpty()) return smartResult(false, error);
        for (const QVariant& e : m_smartLists)
            if (e.toMap().value(QStringLiteral("id")).toString() != id
                && e.toMap().value(QStringLiteral("name")).toString()
                           .compare(sl.value(QStringLiteral("name")).toString(),
                                    Qt::CaseInsensitive) == 0)
                return smartResult(false, QStringLiteral(
                    "A smart list with that name already exists."));
        v = sl;
        persist();
        return m_error.isEmpty() ? smartResult(true, QString())
                                 : smartResult(false, m_error);
    }
    return smartResult(false,
                       QStringLiteral("That smart list no longer exists."));
}
QVariantMap RemindersBackend::deleteSmartList(const QString& id) {
    if (!ensureLoaded()) { emit changed(); return smartResult(false, m_error); }
    const int before = m_smartLists.size();
    m_smartLists.removeIf([&id](const QVariant& v) {
        return v.toMap().value(QStringLiteral("id")).toString() == id;
    });
    if (m_smartLists.size() == before)
        return smartResult(false,
                           QStringLiteral("That smart list no longer exists."));
    persist(); // reminders themselves are never touched
    return m_error.isEmpty() ? smartResult(true, QString())
                             : smartResult(false, m_error);
}
QString RemindersBackend::describeSmartList(const QString& id) const {
    if (!remindersMasterOn() || !ensureLoaded()) return QString();
    const QVariantMap sl = smartListById(id);
    if (sl.isEmpty()) return QString();
    QStringList parts;
    if (sl.value(QStringLiteral("flaggedOnly")).toBool())
        parts << QStringLiteral("flagged");
    const int p = sl.value(QStringLiteral("priorityMin")).toInt();
    if (p == 3) parts << QStringLiteral("high priority");
    else if (p == 2) parts << QStringLiteral("medium priority or higher");
    else if (p == 1) parts << QStringLiteral("any priority set");
    const QString tag = sl.value(QStringLiteral("tag")).toString();
    if (!tag.isEmpty()) parts << QStringLiteral("#%1").arg(tag);
    const QString dueMode = sl.value(QStringLiteral("dueMode")).toString();
    if (dueMode == QStringLiteral("overdue")) parts << QStringLiteral("overdue");
    else if (dueMode == QStringLiteral("today"))
        parts << QStringLiteral("due today or overdue");
    else if (dueMode == QStringLiteral("week"))
        parts << QStringLiteral("due within 7 days");
    else if (dueMode == QStringLiteral("month"))
        parts << QStringLiteral("due within 30 days");
    else if (dueMode == QStringLiteral("none"))
        parts << QStringLiteral("no due date");
    const QString listId = sl.value(QStringLiteral("listId")).toString();
    for (const QVariant& lv : m_lists)
        if (lv.toMap().value(QStringLiteral("id")).toString() == listId)
            parts << QStringLiteral("in %1")
                         .arg(lv.toMap().value(QStringLiteral("name")).toString());
    if (sl.value(QStringLiteral("includeCompleted")).toBool())
        parts << QStringLiteral("including completed");
    return parts.join(QStringLiteral(" · "));
}

// Backend batch1073: search matched the whole query as one
// substring of one field, case-insensitively only -- "cafe" never
// found "Café", "budget report" (title + notes) found nothing.
// Fold case + Latin diacritics (combining marks after Latin bases
// only, so Hindi/Thai marks survive) and require every query word
// to match some visible field, in any order.
static QString reminderSearchKey(const QString& in) {
    const QString decomposed =
        in.toCaseFolded().normalized(QString::NormalizationForm_D);
    QString out;
    out.reserve(decomposed.size());
    ushort lastBase = 0;
    for (const QChar c : decomposed) {
        const QChar::Category cat = c.category();
        if (cat == QChar::Mark_NonSpacing
            || cat == QChar::Mark_SpacingCombining
            || cat == QChar::Mark_Enclosing) {
            const bool latinBase =
                (lastBase >= 0x41 && lastBase <= 0x5a)
                || (lastBase >= 0x61 && lastBase <= 0x7a)
                || (lastBase >= 0xc0 && lastBase <= 0x24f)
                || (lastBase >= 0x1e00 && lastBase <= 0x1eff)
                || (lastBase >= 0xff21 && lastBase <= 0xff5a);
            if (!latinBase) out += c;
            continue;
        }
        lastBase = c.unicode();
        switch (c.unicode()) {
        case 0x00e6: out += QStringLiteral("ae"); break; // æ
        case 0x0153: out += QStringLiteral("oe"); break; // œ
        case 0x00df: out += QStringLiteral("ss"); break; // ß
        case 0x00f8: out += QLatin1Char('o'); break;     // ø
        case 0x0111: out += QLatin1Char('d'); break;     // đ
        case 0x0142: out += QLatin1Char('l'); break;     // ł
        case 0x00fe: out += QStringLiteral("th"); break; // þ
        case 0x00f0: out += QLatin1Char('d'); break;     // ð
        case 0x0131: out += QLatin1Char('i'); break;     // ı
        default: out += c; break;
        }
    }
    return out;
}

QVariantList RemindersBackend::filtered(const QString& mode,
                                        const QString& listId,
                                        const QString& query) const {
    if (!remindersMasterOn() || !ensureLoaded()) return {};
    const QDateTime now = QDateTime::currentDateTime();
    const QString today = QDate::currentDate().toString(Qt::ISODate);
    const QStringList qTokens = reminderSearchKey(query).split(
        QRegularExpression(QStringLiteral("\\s+")),
        Qt::SkipEmptyParts);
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
        QStringList searchFields;
        if (!qTokens.isEmpty()) {
            searchFields << reminderSearchKey(
                m.value(QStringLiteral("title")).toString())
                << reminderSearchKey(
                       m.value(QStringLiteral("notes")).toString())
                << reminderSearchKey(
                       m.value(QStringLiteral("tags")).toString())
                << reminderSearchKey(
                       m.value(QStringLiteral("location")).toString())
                << reminderSearchKey(listName);
        }
        int subtaskDone = 0, subtaskFlagged = 0, subtaskOverdue = 0;
        bool subtaskToday = false, subtaskScheduled = false;
        QString subtaskNextDue;
        const QVariantList subs = m.value(QStringLiteral("subtasks")).toList();
        for (const QVariant& sv : subs) {
            const QVariantMap s = sv.toMap();
            const bool sDone = s.value(QStringLiteral("done")).toBool();
            if (sDone) ++subtaskDone;
            if (!qTokens.isEmpty())
                searchFields << reminderSearchKey(
                    s.value(QStringLiteral("title")).toString());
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
        bool searchOk = true;
        for (const QString& token : qTokens) {
            bool hit = false;
            for (const QString& f : searchFields)
                if (f.contains(token)) { hit = true; break; }
            if (!hit) { searchOk = false; break; }
        }
        if (!searchOk) continue;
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
        else if (mode == QStringLiteral("smart")) {
            const QVariantMap sl = smartListById(listId);
            keep = !sl.isEmpty() && matchesSmartList(sl, m);
        }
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
    if (!ensureLoaded()) { emit changed(); return QString(); }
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
