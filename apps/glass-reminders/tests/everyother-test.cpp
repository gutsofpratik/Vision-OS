// Backend batch914 harness: "every other <weekday>" quick add.
// A fortnightly repeat cannot be represented (repeat is only
// Daily|Weekly|Monthly|Yearly), and the parser's own contract
// is that "every other ..." is not peeled -- "Water plants
// every other week" already stays whole in nl-test. But the
// bare-weekday peel ate the weekday out of "every other
// Friday", mangling the title to "Gym every other" and
// inventing a one-off due date with no repeat. The whole
// phrase must stay in the title, exactly like every other
// week/day/month/year. Deterministic clock Sat 2026-12-19
// 10:00 via parseQuickAddAt. Run via run-everyother-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QDir>
#include <QStandardPaths>
#include <cstdio>

static int failures = 0, total = 0;
static RemindersBackend* rem = nullptr;
static const char* NOW = "2026-12-19T10:00:00"; // Saturday

static void expect(const QString& text, const QString& title,
                   const QString& due) {
    const QVariantMap p = rem->parseQuickAddAt(
        text, QString::fromLatin1(NOW));
    const bool ok = p.value("title").toString() == title
        && p.value("due").toString() == due
        && p.value("repeat").toString().isEmpty();
    ++total;
    std::printf("%s %s -> %s @ %s\n", ok ? "PASS" : "FAIL",
                qPrintable(text), qPrintable(title),
                due.isEmpty() ? "-" : qPrintable(due));
    if (!ok) {
        std::printf("  got title='%s' due='%s' repeat='%s'\n",
                    qPrintable(p.value("title").toString()),
                    qPrintable(p.value("due").toString()),
                    qPrintable(p.value("repeat").toString()));
        ++failures;
    }
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName(
        "glass-reminders-everyother-test");
    QDir().mkpath(QStandardPaths::writableLocation(
        QStandardPaths::AppDataLocation));
    RemindersBackend backend;
    rem = &backend;

    // The defect: weekday eaten, title mangled, one-off due.
    expect("Gym every other Friday", "Gym every other Friday", "");
    expect("Gym every other Fri", "Gym every other Fri", "");
    expect("Gym every other Saturday", "Gym every other Saturday",
           "");
    expect("Gym every other Monday.", "Gym every other Monday.",
           "");
    // Chain suffixes still peel; the phrase itself stays whole.
    {
        const QVariantMap p = rem->parseQuickAddAt(
            QStringLiteral("Gym every other Friday flagged #health"),
            QString::fromLatin1(NOW));
        const bool ok =
            p.value("title").toString()
                == QStringLiteral("Gym every other Friday")
            && p.value("due").toString().isEmpty()
            && p.value("repeat").toString().isEmpty()
            && p.value("flagged").toBool()
            && p.value("tags").toString()
                   == QStringLiteral("health");
        ++total;
        std::printf("%s flagged/tag chain keeps phrase whole\n",
                    ok ? "PASS" : "FAIL");
        if (!ok) {
            std::printf("  got title='%s' due='%s' repeat='%s'\n",
                        qPrintable(p.value("title").toString()),
                        qPrintable(p.value("due").toString()),
                        qPrintable(p.value("repeat").toString()));
            ++failures;
        }
    }
    // Already-correct forms stay unpeeled.
    expect("Water plants every other week",
           "Water plants every other week", "");
    expect("Water plants every other day",
           "Water plants every other day", "");
    // Representable repeats and bare weekdays unchanged.
    {
        const QVariantMap p = rem->parseQuickAddAt(
            QStringLiteral("Water plants every Friday 6pm"),
            QString::fromLatin1(NOW));
        const bool ok =
            p.value("title").toString()
                == QStringLiteral("Water plants")
            && p.value("due").toString()
                   == QStringLiteral("2026-12-25 18:00")
            && p.value("repeat").toString()
                   == QStringLiteral("Weekly");
        ++total;
        std::printf("%s every Friday still Weekly\n",
                    ok ? "PASS" : "FAIL");
        if (!ok) ++failures;
    }
    {
        const QVariantMap p = rem->parseQuickAddAt(
            QStringLiteral("Gym Friday"), QString::fromLatin1(NOW));
        const bool ok = p.value("title").toString()
                            == QStringLiteral("Gym")
            && p.value("due").toString()
                   == QStringLiteral("2026-12-25");
        ++total;
        std::printf("%s bare Friday still a date\n",
                    ok ? "PASS" : "FAIL");
        if (!ok) ++failures;
    }

    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
