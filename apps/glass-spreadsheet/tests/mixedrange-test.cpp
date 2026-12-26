// Backend batch899 mixedrange harness: aggregate functions accepted
// either ONE range or a comma list of expressions, never a mix, so
// standard formulas like =SUM(A1:B2,C1), =SUM(C1,A1:B2) and
// =SUM(A1:A2,B1:B2) all showed #ERR even though every argument is
// valid on its own. Each argument may now be a range or an
// expression; single-range and scalar-list semantics are unchanged.
#include "backend.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0;
static int total = 0;
static void check(const char* name, const QString& got, const QString& want) {
    ++total;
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
    // A1=10 B1=20 C1=5 / A2=1 B2=2 (indices 0,1,2,12,13); formula in D1 (3).
    auto sheet = [&](const QString& formula) {
        QVariantList cells(240, QString());
        cells[0] = QStringLiteral("10"); cells[1] = QStringLiteral("20");
        cells[2] = QStringLiteral("5");
        cells[12] = QStringLiteral("1"); cells[13] = QStringLiteral("2");
        cells[3] = formula;
        return b.compute(cells, 12, 20)[3];
    };

    // Existing shapes unchanged.
    check("single range SUM", sheet("=SUM(A1:B2)"), "33");
    check("scalar list SUM", sheet("=SUM(A1,B1,5)"), "35");
    check("single cell SUM", sheet("=SUM(C1)"), "5");
    check("plain arithmetic", run({"=1+2*3"})[0], "7");

    // Mixed range + scalar / cell / expression arguments.
    check("range then cell", sheet("=SUM(A1:B2,C1)"), "38");
    check("cell then range", sheet("=SUM(C1,A1:B2)"), "38");
    check("two ranges", sheet("=SUM(A1:A2,B1:B2)"), "33");
    check("range then expr", sheet("=SUM(A1:B1,C1*2)"), "40");
    check("range semicolon cell", sheet("=SUM(A1:B2;C1)"), "38");
    check("AVERAGE mixed", sheet("=AVERAGE(A1:B1,C1)"), "11.66666667");
    check("MIN mixed", sheet("=MIN(A1:B2,C1)"), "1");
    check("MAX mixed", sheet("=MAX(C1,A1:B2)"), "20");
    check("COUNT mixed", sheet("=COUNT(A1:B2,C1)"), "5");
    check("nested aggregate arg", sheet("=SUM(A1:B1,SUM(C1,5))"), "40");

    // Errors still errors, never silently partial.
    check("out-of-grid range end #REF", sheet("=SUM(A1:M1,C1)"), "#REF");
    check("out-of-grid single ref #REF", sheet("=SUM(M1,A1:B1)"), "#REF");
    check("trailing comma #ERR", sheet("=SUM(A1:B1,)"), "#ERR");
    check("empty arg #ERR", sheet("=SUM(A1,,B1)"), "#ERR");
    check("range plus expr #ERR", sheet("=SUM(A1:B1+5)"), "#ERR");
    check("label in range still counted as before",
          [&] {
              QVariantList cells(240, QString());
              cells[0] = QStringLiteral("10");
              cells[1] = QStringLiteral("label");
              cells[2] = QStringLiteral("5");
              cells[3] = QStringLiteral("=SUM(A1:B1,C1)");
              return b.compute(cells, 12, 20)[3];
          }(), "15");

    std::printf(failures ? "%d FAIL of %d\n" : "ALL PASS %d/%d\n",
                failures ? failures : total, total);
    return failures ? 1 : 0;
}
