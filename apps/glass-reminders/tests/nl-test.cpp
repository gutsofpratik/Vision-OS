// Backend harness: natural-language quick add. Deterministic clock
// (Sat 2026-12-19 10:00) via parseQuickAddAt; addQuickItem exercised
// against real JSON in a temp XDG_DATA_HOME (runner sets it).
// Run via tests/run-nl-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#include <cstdio>

static int failures = 0, total = 0;
static void check(bool ok, const QString& what) {
    ++total;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static RemindersBackend* rem = nullptr;
static const char* NOW = "2026-12-19T10:00:00"; // Saturday
static QVariantMap parse(const QString& text) {
    return rem->parseQuickAddAt(text, QString::fromLatin1(NOW));
}
static void expectAt(const QString& text, const char* now,
                     const QString& title, const QString& due) {
    const QVariantMap p = rem->parseQuickAddAt(
        text, QString::fromLatin1(now));
    const bool ok = p.value("title").toString() == title
        && p.value("due").toString() == due;
    if (!ok)
        std::printf("  got title='%s' due='%s' summary='%s'\n",
                    qPrintable(p.value("title").toString()),
                    qPrintable(p.value("due").toString()),
                    qPrintable(p.value("summary").toString()));
    check(ok, text + " @" + QString::fromLatin1(now) + "  ->  " + title
              + " @ " + (due.isEmpty() ? "-" : due));
}
static void expect(const QString& text, const QString& title,
                   const QString& due) {
    const QVariantMap p = parse(text);
    const bool ok = p.value("title").toString() == title
        && p.value("due").toString() == due;
    if (!ok)
        std::printf("  got title='%s' due='%s' summary='%s'\n",
                    qPrintable(p.value("title").toString()),
                    qPrintable(p.value("due").toString()),
                    qPrintable(p.value("summary").toString()));
    check(ok, text + "  ->  " + title + " @ " + (due.isEmpty() ? "-" : due));
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-reminders-nl-test");
    QDir().mkpath(QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation));
    RemindersBackend backend;
    rem = &backend;

    // Core date/time phrases.
    expect("Buy milk tomorrow 9am", "Buy milk", "2026-12-20 09:00");
    expect("Buy milk tomorrow", "Buy milk", "2026-12-20"); // date-only
    expect("Call mom today", "Call mom", "2026-12-19");
    expect("Call mom tonight", "Call mom", "2026-12-19 20:00");
    // Backend batch653: "tonight" is a date with a default time,
    // not an explicit 20:00 -- an explicit time beside it wins in
    // either order, and the date stays today even once that time
    // has passed (never rolled to tomorrow like a bare time).
    expect("Call mom tonight 9pm", "Call mom", "2026-12-19 21:00");
    expect("Call mom 9pm tonight", "Call mom", "2026-12-19 21:00");
    expect("Call mom tonight at 21:30", "Call mom",
           "2026-12-19 21:30");
    expect("Tonight: call mom 9pm", "call mom", "2026-12-19 21:00");
    expectAt("Call mom tonight 9pm", "2026-12-19T22:00:00",
             "Call mom", "2026-12-19 21:00");
    expectAt("Call mom 9pm tonight", "2026-12-19T22:00:00",
             "Call mom", "2026-12-19 21:00");
    expect("Submit report day after tomorrow", "Submit report",
           "2026-12-21");
    expect("Dentist next Friday 3:30pm", "Dentist", "2026-12-25 15:30");
    expect("Gym Saturday", "Gym", "2026-12-19"); // bare weekday = today
    expect("Gym next Saturday", "Gym", "2026-12-26"); // next = strictly
    expect("Pay rent on Jan 15", "Pay rent", "2027-01-15"); // rolls year
    expect("Pay rent 15 January 2027", "Pay rent", "2027-01-15");
    expect("Party Dec 25 2026", "Party", "2026-12-25");
    expect("Party on 2026-12-25 at 17:45", "Party", "2026-12-25 17:45");
    expect("Review in 3 days", "Review", "2026-12-22");
    expect("Review in 2 weeks", "Review", "2027-01-02");
    expect("Review in an hour", "Review", "2026-12-19 11:00");
    expect("Review in 45 minutes", "Review", "2026-12-19 10:45");
    expect("Review next week", "Review", "2026-12-26");
    expect("Review next month", "Review", "2027-01-19");
    expect("Brunch this weekend", "Brunch", "2026-12-19"); // Saturday
    // Backend batch983: Sunday is this weekend too -- it must not
    // jump six days to next Saturday. Weekdays aim at Saturday.
    expectAt("Brunch this weekend", "2026-12-20T10:00:00",
             "Brunch", "2026-12-20"); // Sunday = today
    expectAt("Brunch this weekend", "2026-12-21T10:00:00",
             "Brunch", "2026-12-26"); // Monday -> Saturday
    expectAt("Brunch this weekend", "2026-12-25T10:00:00",
             "Brunch", "2026-12-26"); // Friday -> Saturday
    expectAt("This weekend: brunch", "2026-12-20T10:00:00",
             "brunch", "2026-12-20"); // leading phrase, Sunday
    expect("Standup tomorrow morning", "Standup", "2026-12-20 09:00");
    expect("Standup tomorrow afternoon", "Standup", "2026-12-20 15:00");
    expect("Call bank at noon tomorrow", "Call bank", "2026-12-20 12:00");
    // Bare time: today if still ahead, tomorrow once past.
    expect("Call bank at 11am", "Call bank", "2026-12-19 11:00");
    expect("Call bank at 9am", "Call bank", "2026-12-20 09:00");
    expect("Call bank at 9", "Call bank", "2026-12-20 09:00");
    // Leading phrase + remind-me instruction.
    expect("Tomorrow: buy milk", "buy milk", "2026-12-20");
    expect("Remind me to call mom next Friday", "call mom", "2026-12-25");
    expect("Remind me buy milk tomorrow 9am", "buy milk",
           "2026-12-20 09:00");

    // Repeat / flag / priority / tags chain.
    {
        const QVariantMap p = parse("Water plants every Friday 6pm");
        check(p.value("title").toString() == "Water plants"
                  && p.value("due").toString() == "2026-12-25 18:00"
                  && p.value("repeat").toString() == "Weekly",
              "every Friday -> Weekly, first occurrence upcoming");
    }
    {
        // Today is Saturday; "every Saturday 9am" slot already passed.
        const QVariantMap p = parse("Water plants every Saturday 9am");
        check(p.value("due").toString() == "2026-12-26 09:00"
                  && p.value("repeat").toString() == "Weekly",
              "every Saturday 9am rolls a week once past");
    }
    {
        const QVariantMap p = parse("Take vitamins daily");
        check(p.value("repeat").toString() == "Daily"
                  && p.value("due").toString() == "2026-12-19",
              "daily -> Daily, first occurrence today date-only");
    }
    // batch853: a generic repeat with an explicit time already
    // past today rolls its FIRST occurrence by one repeat period
    // (like "every Saturday 9am" rolls a week), never by the
    // bare-time one-day rule -- that shifted the anchor weekday /
    // day-of-month every later occurrence inherits. Now is
    // Saturday 10:00, so 9am today is past; 11am is still ahead.
    expect("Take vitamins daily 9am", "Take vitamins",
           "2026-12-20 09:00");
    expect("Gym every week 9am", "Gym", "2026-12-26 09:00");
    expect("Gym weekly 9am", "Gym", "2026-12-26 09:00");
    expect("Pay rent monthly 9am", "Pay rent", "2027-01-19 09:00");
    expect("Renew yearly 9am", "Renew", "2027-12-19 09:00");
    expect("Gym weekly 11am", "Gym", "2026-12-19 11:00");
    expect("Pay rent monthly 11am", "Pay rent", "2026-12-19 11:00");
    {
        const QVariantMap p =
            parse("Buy milk tomorrow 9am flagged #groceries #home");
        check(p.value("title").toString() == "Buy milk"
                  && p.value("flagged").toBool()
                  && p.value("tags").toString() == "groceries,home"
                  && p.value("summary").toString().contains("Flagged"),
              "flag + tags chain, summary names them");
    }
    check(parse("Fix bug high priority").value("priority").toInt() == 3,
          "high priority -> 3");
    check(parse("Fix bug !!").value("priority").toInt() == 2,
          "spaced !! -> medium");
    {
        const QVariantMap p = parse("Fix bug urgent");
        check(p.value("priority").toInt() == 3 && p.value("flagged").toBool(),
              "urgent -> high + flagged");
    }

    // Conservative: nothing stripped, nothing invented.
    expect("Tomorrowland tickets", "Tomorrowland tickets", "");
    expect("Buy milk tomorrow for the party",
           "Buy milk tomorrow for the party", "");
    expect("Party Feb 30", "Party Feb 30", "");
    expect("Party Apr 31", "Party Apr 31", "");
    // Feb 29 with no year is the next leap day, never dropped as
    // invalid in a non-leap year and never clamped to Feb 28 after
    // this year's leap day has passed. An explicit non-leap year
    // stays unpeeled.
    expect("Party Feb 29", "Party", "2028-02-29");
    expect("Party 29 February", "Party", "2028-02-29");
    expectAt("Party Feb 29", "2024-03-01T10:00:00", "Party",
             "2028-02-29");
    expectAt("Party Feb 29", "2028-01-15T10:00:00", "Party",
             "2028-02-29");
    expectAt("Party Feb 29", "2028-02-29T10:00:00", "Party",
             "2028-02-29");
    expect("Party Feb 29 2026", "Party Feb 29 2026", "");
    expect("Call bank at 25:00", "Call bank at 25:00", "");
    expect("Call bank 13pm", "Call bank 13pm", "");
    expect("Water plants every other week",
           "Water plants every other week", "");
    expect("Read chapter 9", "Read chapter 9", "");
    expect("Call mom!", "Call mom!", ""); // title's own bang kept
    check(!parse("Buy milk").value("matched").toBool(),
          "plain title unmatched");
    {
        // Second date phrase conflicts: first wins, rest stays.
        const QVariantMap p = parse("Meet Friday tomorrow");
        check(p.value("due").toString() == "2026-12-20"
                  && p.value("title").toString() == "Meet Friday",
              "conflicting second date stays in title");
    }
    {
        const QVariantMap p = parse("tomorrow 9am");
        check(p.value("title").toString().isEmpty()
                  && p.value("matched").toBool(),
              "date-only text: empty title, matched");
    }

    // addQuickItem: parsed fields land in real JSON; defaults fill
    // only the gaps; date-only text is refused with an honest error.
    const QString id = rem->addQuickItem(
        "Buy milk tomorrow 9am flagged #groceries", "2026-12-19 09:00",
        "", false);
    check(!id.isEmpty(), "addQuickItem created");
    QVariantMap row;
    for (const QVariant& v : rem->filtered("all", "", "Buy milk"))
        row = v.toMap();
    check(row.value("title").toString() == "Buy milk"
              && row.value("flagged").toBool()
              && row.value("tags").toString() == "groceries"
              && !row.value("due").toString().isEmpty()
              && row.value("due").toString().endsWith("09:00"),
          "stored title/flag/tags/due from NL text");
    const QString id2 = rem->addQuickItem("Plain task", "2026-12-19 09:00",
                                          "", true);
    row.clear();
    for (const QVariant& v : rem->filtered("all", "", "Plain task"))
        row = v.toMap();
    check(!id2.isEmpty() && row.value("due").toString() == "2026-12-19 09:00"
              && row.value("flagged").toBool(),
          "no NL phrase: smart-list defaults apply");
    const QString id3 = rem->addQuickItem("Water plants every week", "", "",
                                          false);
    row.clear();
    for (const QVariant& v : rem->filtered("all", "", "Water plants"))
        row = v.toMap();
    check(!id3.isEmpty() && row.value("repeat").toString() == "Weekly",
          "repeat persisted via extras");
    check(rem->addQuickItem("tomorrow 9am", "", "", false).isEmpty()
              && rem->error().contains("only a date"),
          "date-only quick add refused with error");
    // Persistence reload.
    RemindersBackend rem2;
    bool found = false;
    for (const QVariant& v : rem2.filtered("flagged", "", ""))
        if (v.toMap().value("title").toString() == "Buy milk") found = true;
    check(found, "NL-created reminder survives reload in Flagged");

    std::printf("%d/%d %s\n", total - failures, total,
                failures ? "FAIL" : "PASS");
    return failures ? 1 : 0;
}
