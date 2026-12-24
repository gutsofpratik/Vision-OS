// Backend batch413 formulanonfinite harness: a formula whose result overflows to inf (or
// inf-inf = nan) displayed the raw "inf"/"nan" as if it were a
// number, and a plain "inf"/"nan"/"1e999" cell counted as numeric,
// so references propagated a non-finite value instead of erroring.
// Non-finite results are #ERR (the existing error vocabulary);
// non-finite plain cells stay text labels (#VALUE on reference).
#include "backend.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0;
static void check(const char* name, const QString& got, const QString& want) {
    const bool ok = got == want;
    std::printf("%s %s (got %s want %s)\n", ok ? "PASS" : "FAIL", name,
                qPrintable(got), qPrintable(want));
    std::fflush(stdout);
    if (!ok) ++failures;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    SpreadsheetBackend b;
    // 12x20 grid, row-major: A1..L1, A2...
    auto run = [&](const QVariantList& cells) {
        QVariantList full(240, QString());
        for (int i = 0; i < cells.size() && i < 240; ++i) full[i] = cells[i];
        return b.compute(full, 12, 20);
    };

    // Normal formulas still compute.
    check("normal arithmetic", run({"=1+2*3"})[0], "7");
    check("normal sum range", run({"10", "20", "=SUM(A1:B1)"})[2], "30");
    check("finite large halved", run({"1e308", "=A1/2"})[1], "5e+307");
    check("div by zero still #DIV/0", run({"=1/0"})[0], "#DIV/0");
    check("label ref still #VALUE", run({"hello", "=A1+1"})[1], "#VALUE");

    // Overflow / nan formula results are errors, never inf/nan text.
    check("multiply overflow #ERR", run({"1e308", "=A1*A1"})[1], "#ERR");
    check("overflow minus overflow #ERR",
          run({"1e308", "=A1*A1", "=B1-B1"})[2], "#ERR");
    check("sum overflow #ERR", run({"1e308", "=SUM(A1,A1)"})[1], "#ERR");
    check("divide overflow #ERR", run({"1e308", "=A1/0.001"})[1], "#ERR");
    check("huge literal masked by MIN #ERR",
          run({QStringLiteral("=MIN(") + QString(400, QLatin1Char('9'))
               + QStringLiteral(",5)")})[0],
          "#ERR");
    check("error propagates to dependent",
          run({"1e308", "=A1*A1", "=B1+1"})[2], "#ERR");

    // Plain non-finite cells are text labels, not numbers.
    check("plain inf stays label", run({"inf"})[0], "inf");
    check("plain inf ref #VALUE", run({"inf", "=A1+1"})[1], "#VALUE");
    check("plain nan ref #VALUE", run({"nan", "=A1+1"})[1], "#VALUE");
    check("plain 1e999 stays raw label", run({"1e999"})[0], "1e999");
    check("plain 1e999 ref #VALUE", run({"1e999", "=A1+1"})[1], "#VALUE");
    check("plain -inf ref #VALUE", run({"-inf", "=A1+1"})[1], "#VALUE");

    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
