// Backend batch768 groupednumber harness: CalcBackend::format()
// displays grouped numbers ("1,234,567.5"), but the expression
// number scanner stopped at the first comma, so pasting the
// calculator's own result back ("1,000 + 1", Math Notes
// "1,000 km in mi") was an error. Properly grouped literals
// (first group 1-3 digits, then groups of exactly three, as
// format() emits) must parse; malformed comma forms ("1,00",
// "1,0000", ",100", "100,", "1,,000", "1,000.5.5") stay errors
// rather than being guessed (a comma is a decimal separator in
// other locales, so only unambiguous grouping is accepted).
#include "backend.h"
#include <QCoreApplication>
#include <QVariantMap>
#include <cmath>
#include <cstdio>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const QString& what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    CalcBackend c;
    auto eval = [&](const QString& e) {
        return c.evaluateEx(e, false, false).toMap();
    };
    auto expectVal = [&](const QString& e, double want) {
        const QVariantMap r = eval(e);
        const bool ok = r.value("ok").toBool()
            && std::fabs(r.value("value").toDouble() - want)
                   <= 1e-9 * qMax(1.0, std::fabs(want));
        check(ok, QStringLiteral("%1 -> ok=%2 value=%3 text=%4 (want %5)")
                      .arg(e).arg(r.value("ok").toBool())
                      .arg(r.value("value").toDouble())
                      .arg(r.value("text").toString()).arg(want));
    };
    auto expectErr = [&](const QString& e) {
        const QVariantMap r = eval(e);
        check(!r.value("ok").toBool(),
              QStringLiteral("%1 -> ok=%2 text=%3 (want error)")
                  .arg(e).arg(r.value("ok").toBool())
                  .arg(r.value("text").toString()));
    };

    // format() output must read back exactly.
    check(c.format(1234567.5) == QStringLiteral("1,234,567.5"),
          QStringLiteral("format groups: %1").arg(c.format(1234567.5)));
    expectVal(c.format(1234567.5), 1234567.5);
    expectVal(QStringLiteral("1,000"), 1000);
    expectVal(QStringLiteral("1,000 + 1"), 1001);
    expectVal(QStringLiteral("12,345,678"), 12345678);
    expectVal(QStringLiteral("1,234.5 * 2"), 2469);
    expectVal(QStringLiteral("-1,000 + 1"), -999);
    expectVal(QStringLiteral("2 * 1,000"), 2000);
    expectVal(QStringLiteral("(1,000 + 500) / 3"), 500);
    expectVal(QStringLiteral("1,000%"), 10);
    expectVal(QStringLiteral("1,000 km in m"), 1000000);
    // Math Notes line form.
    {
        const QStringList a = c.evaluateNotes(
            QStringLiteral("1,000 + 1"), false);
        check(!a.isEmpty() && a.first() == QStringLiteral("= 1,001"),
              QStringLiteral("notes 1,000 + 1 -> %1")
                  .arg(a.isEmpty() ? QStringLiteral("<none>") : a.first()));
    }
    // Malformed grouping stays an honest error, never a guess.
    expectErr(QStringLiteral("1,00"));
    expectErr(QStringLiteral("1,0000"));
    expectErr(QStringLiteral("1234,567"));
    expectErr(QStringLiteral(",100"));
    expectErr(QStringLiteral("100,"));
    expectErr(QStringLiteral("1,,000"));
    expectErr(QStringLiteral("1,000.5.5"));
    expectVal(QStringLiteral("1,000e3"), 1000000);
    // Plain numbers unchanged.
    expectVal(QStringLiteral("1000 + 1"), 1001);
    expectVal(QStringLiteral("1.5 + 1"), 2.5);
    expectVal(QStringLiteral("1e3 + 1"), 1001);

    if (failures) std::printf("%d/%d FAIL\n", failures, checks);
    else std::printf("ALL PASS (%d checks)\n", checks);
    return failures ? 1 : 0;
}
