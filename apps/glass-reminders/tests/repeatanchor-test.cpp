// Backend harness (batch798): a Monthly reminder due on the 31st
// must keep its anchor day across short months (Jan 31 -> Feb 28
// -> Mar 31, not Mar 28 forever), and a Yearly Feb 29 reminder
// must remember the 29th through non-leap years. Step-wise
// QDateTime::addMonths/addYears clamps once and the clamped day
// then becomes the new anchor, so rent-on-the-31st silently
// drifted to the 28th permanently. Real backend, real JSON file
// in a temp XDG_DATA_HOME. Run via run-repeatanchor-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QStandardPaths>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QJsonArray readItems(const QString& dir) {
    QFile f(dir + "/reminders.json");
    if (!f.open(QIODevice::ReadOnly)) return {};
    return QJsonDocument::fromJson(f.readAll()).array();
}
static QJsonObject openByTitle(const QJsonArray& items,
                               const QString& title) {
    for (const QJsonValue& v : items) {
        const QJsonObject o = v.toObject();
        if (o.value("title").toString() == title
            && !o.value("done").toBool())
            return o;
    }
    return {};
}
// Spec: advance whole months/years from the seed, clamping the
// anchor day only for months that lack it, first slot past now
// (date-only dues count as 09:00, matching the backend).
static QDate expectedMonthly(QDate seed, int anchor,
                             const QDateTime& now) {
    QDate d = seed;
    for (int i = 0; i < 240; ++i) {
        const QDate first(d.year(), d.month(), 1);
        const QDate next = first.addMonths(1);
        d = QDate(next.year(), next.month(),
                  qMin(anchor, next.daysInMonth()));
        if (QDateTime(d, QTime(9, 0)) > now) return d;
    }
    return {};
}
static QDate expectedYearly(QDate seed, int anchor,
                            const QDateTime& now) {
    QDate d = seed;
    for (int i = 0; i < 40; ++i) {
        const QDate next(d.year() + 1, d.month(), 1);
        d = QDate(next.year(), next.month(),
                  qMin(anchor, next.daysInMonth()));
        if (QDateTime(d, QTime(9, 0)) > now) return d;
    }
    return {};
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName(
        "glass-reminders-repeatanchor-test");
    const QString dir = QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation);
    QDir().mkpath(dir);
    const QDate today = QDate::currentDate();
    const QDateTime now = QDateTime::currentDateTime();

    const QDate monthlySeed(today.year() - 1, 1, 31);
    int leapYear = today.year() - 2;
    while (!QDate::isLeapYear(leapYear)) --leapYear;
    const QDate yearlySeed(leapYear, 2, 29);
    const QDate plainSeed = today.addMonths(-2);
    const QDate plainDue(plainSeed.year(), plainSeed.month(), 15);

    auto item = [](const QString& id, const QString& title,
                   const QDate& due, const QString& repeat) {
        return QStringLiteral(
                   "{\"id\":\"%1\",\"title\":\"%2\",\"notes\":\"\","
                   "\"due\":\"%3\",\"priority\":0,\"flagged\":false,"
                   "\"done\":false,\"listId\":\"\","
                   "\"created\":\"2026-01-01\",\"completedAt\":\"\","
                   "\"repeat\":\"%4\",\"subtasks\":[]}")
            .arg(id, title, due.toString(Qt::ISODate), repeat);
    };
    {
        QFile f(dir + "/reminders.json");
        f.open(QIODevice::WriteOnly);
        f.write(("[" + item("m31", "Rent", monthlySeed, "Monthly")
                 + "," + item("y29", "Leap day", yearlySeed, "Yearly")
                 + "," + item("p15", "Plain", plainDue, "Monthly")
                 + "]")
                    .toUtf8());
    }

    RemindersBackend rem;
    rem.toggleDone("m31");
    rem.toggleDone("y29");
    rem.toggleDone("p15");
    const QJsonArray items = readItems(dir);

    const QJsonObject rent = openByTitle(items, "Rent");
    const QDate rentWant = expectedMonthly(monthlySeed, 31, now);
    check(rent.value("due").toString()
              == rentWant.toString(Qt::ISODate),
          QStringLiteral("monthly 31st keeps anchor (got %1 want %2)")
              .arg(rent.value("due").toString(),
                   rentWant.toString(Qt::ISODate)));
    check(rent.value("repeatAnchorDay").toInt() == 31,
          "monthly spawn records anchor day 31");

    const QJsonObject leap = openByTitle(items, "Leap day");
    const QDate leapWant = expectedYearly(yearlySeed, 29, now);
    check(leap.value("due").toString()
              == leapWant.toString(Qt::ISODate),
          QStringLiteral("yearly Feb 29 clamps only in non-leap "
                         "years (got %1 want %2)")
              .arg(leap.value("due").toString(),
                   leapWant.toString(Qt::ISODate)));
    check(leap.value("repeatAnchorDay").toInt() == 29,
          "yearly spawn records anchor day 29");

    const QJsonObject plain = openByTitle(items, "Plain");
    const QDate plainWant = expectedMonthly(plainDue, 15, now);
    check(plain.value("due").toString()
              == plainWant.toString(Qt::ISODate),
          "plain monthly 15th unchanged");

    // Editing the due date by hand re-anchors: a stale anchor
    // must not resurrect the old day on the next completion.
    const QString rentId = rent.value("id").toString();
    rem.updateItem(rentId, "Rent", "2030-03-15", 0, "", false, "");
    const QJsonObject edited =
        openByTitle(readItems(dir), "Rent");
    check(edited.value("due").toString() == "2030-03-15"
              && !edited.contains("repeatAnchorDay"),
          "manual due edit clears the stored anchor");

    std::printf("%s\n", failures ? "FAILURES" : "ALL PASS");
    return failures ? 1 : 0;
}
