// Backend batch683 cellRef overflow harness: the formula parser
// accumulated column/row into plain int with no bound, so a
// reference past INT_MAX wrapped (signed overflow) instead of
// reading #REF -- =A4294967297 (2^32+1) silently read cell A1,
// and a SUM range over it summed A1. Non-ASCII letters/digits
// also entered cellRef (isLetter/isDigit), so =A<arabic-1>
// read A1 too. References are ASCII A-Z + 0-9 and out-of-grid
// is #REF, however many digits/letters the reference carries.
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

    // Normal references still compute (A1=42 at index 0).
    check("normal ref", run({"42", "=A1+1"})[1], "43");
    check("normal last cell", run({"42", "=L20"})[1], "0");
    check("normal range", run({"10", "20", "=SUM(A1:B1)"})[2], "30");
    check("lowercase ref", run({"42", "=a1+1"})[1], "43");
    check("out of grid col #REF", run({"42", "=M1"})[1], "#REF");
    check("out of grid row #REF", run({"42", "=A21"})[1], "#REF");
    check("row zero #REF", run({"42", "=A0"})[1], "#REF");

    // Overflow references are #REF, never a wrapped real cell.
    check("row 2^32+1 #REF not A1",
          run({"42", "=A4294967297"})[1], "#REF");
    check("row 2*2^32+1 #REF not A1",
          run({"42", "=A8589934593"})[1], "#REF");
    check("row INT_MAX+2 #REF",
          run({"42", "=A2147483649"})[1], "#REF");
    check("huge row digits #REF",
          run({"42", "=A99999999999999999999999999"})[1], "#REF");
    check("huge col letters #REF",
          run({"42", "=ZZZZZZZZZZZZZZZZZZ1"})[1], "#REF");
    check("range overflow #REF not A1 sum",
          run({"42", "=SUM(A4294967297:A4294967297)"})[1], "#REF");
    check("overflow ref in expr #REF",
          run({"42", "=1+A4294967297"})[1], "#REF");

    // Non-ASCII lookalikes are not references.
    check("arabic-indic digit not row 1",
          run({"42", QStringLiteral("=A\u0661")})[1], "#ERR");
    check("accented letter not a column",
          run({"42", QStringLiteral("=\u00c91")})[1], "#ERR");

    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
