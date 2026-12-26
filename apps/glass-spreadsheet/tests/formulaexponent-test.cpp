// Backend batch763 formulaexponent harness: plain cells parse
// scientific notation (1e3 -> 1000, and formatNum itself emits
// e.g. 5e+307), but the formula number-literal scanner stopped
// at 'e', so =1e3 / =2.5e-2 / =1E+3 were #ERR. A formula must
// read back the notation the sheet itself displays. Incomplete
// exponents (=1e, =1e+) stay #ERR, and E3 stays a cell reference.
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
    auto run = [&](const QVariantList& cells) {
        QVariantList full(240, QString());
        for (int i = 0; i < cells.size() && i < 240; ++i) full[i] = cells[i];
        return b.compute(full, 12, 20);
    };

    check("plain 1e3", run({"1e3"})[0], "1000");
    check("formula =1e3", run({"=1e3"})[0], "1000");
    check("formula =1E3", run({"=1E3"})[0], "1000");
    check("formula =1e+3", run({"=1e+3"})[0], "1000");
    check("formula =2.5e-2", run({"=2.5e-2"})[0], "0.025");
    check("formula =.5e2", run({"=.5e2"})[0], "50");
    check("formula =1e3+1", run({"=1e3+1"})[0], "1001");
    check("formula =2*1e3", run({"=2*1e3"})[0], "2000");
    check("formula SUM(1e2,2e2)", run({"=SUM(1e2,2e2)"})[0], "300");
    check("displayed notation round-trips",
          run({"=5e+307/5e+307"})[0], "1");
    // E3 is still the cell E3 (row 3, col 5 -> index 28), not 0e3.
    {
        QVariantList cells(240, QString());
        cells[28] = QStringLiteral("7");
        cells[0] = QStringLiteral("=E3+1");
        check("E3 still cell ref", b.compute(cells, 12, 20)[0], "8");
        cells[0] = QStringLiteral("=2*E3");
        check("2*E3 still cell ref", b.compute(cells, 12, 20)[0], "14");
    }
    // Incomplete / overflowing exponents stay errors.
    check("=1e #ERR", run({"=1e"})[0], "#ERR");
    check("=1e+ #ERR", run({"=1e+"})[0], "#ERR");
    check("=1e999 #ERR", run({"=1e999"})[0], "#ERR");
    check("=1e3x #ERR", run({"=1e3x"})[0], "#ERR");
    check("normal arithmetic", run({"=1+2*3"})[0], "7");

    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
