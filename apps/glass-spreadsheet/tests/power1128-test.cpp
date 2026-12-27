// Backend batch1128 power1128 harness: the formula parser had
// + - * / and percent but no ^ operator, so the standard
// spreadsheet spelling =2^3 (and =A1^2, =(1+1)^3, =SUM(A1:B1)^2)
// all showed #ERR. ^ now binds tighter than * / + -, unary
// minus binds tighter than ^ and ^ is left-associative, the
// Excel/Sheets grammar: =-2^2 is 4, =2^3^2 is 64, =2^-2 is 0.25.
#include "backend.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0;
static int total = 0;
static void check(const char* name, const QString& got,
                  const QString& want) {
    ++total;
    const bool ok = got == want;
    std::printf("%s %s (got %s want %s)\n", ok ? "PASS" : "FAIL",
                name, qPrintable(got), qPrintable(want));
    std::fflush(stdout);
    if (!ok) ++failures;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    SpreadsheetBackend b;
    auto one = [&](const QString& formula) {
        QVariantList cells(240, QString());
        cells[0] = QStringLiteral("3");   // A1
        cells[1] = QStringLiteral("4");   // B1
        cells[3] = formula;               // D1
        return b.compute(cells, 12, 20)[3];
    };

    // The defect: every ^ formula was #ERR.
    check("literal power", one("=2^3"), "8");
    check("cell power", one("=A1^2"), "9");
    check("paren power", one("=(1+1)^3"), "8");
    check("function power", one("=SUM(A1:B1)^2"), "49");
    check("power of function", one("=2^SUM(A1:B1)"), "128");

    // Grammar: precedence, associativity, unary, percent.
    check("power before multiply", one("=2*3^2"), "18");
    check("power before add", one("=1+2^3"), "9");
    check("left associative", one("=2^3^2"), "64");
    check("unary binds tighter", one("=-2^2"), "4");
    check("negated power", one("=-(2^2)"), "-4");
    check("negative exponent", one("=2^-2"), "0.25");
    check("percent base", one("=50%^2"), "0.25");
    check("fraction exponent", one("=9^(1/2)"), "3");
    check("zero power zero", one("=0^0"), "1");
    check("spaces tolerated", one("= 2 ^ 3 "), "8");

    // Existing grammar unchanged.
    check("plain arithmetic", one("=1+2*3"), "7");
    check("percent unchanged", one("=50%"), "0.5");
    check("range sum unchanged", one("=SUM(A1:B1)"), "7");

    // Errors stay errors, never a guessed number.
    check("missing exponent #ERR", one("=2^"), "#ERR");
    check("missing base #ERR", one("=^3"), "#ERR");
    check("overflow #ERR", one("=10^400"), "#ERR");
    check("zero negative power #ERR", one("=0^-1"), "#ERR");
    check("fractional root of negative #ERR",
          one("=(-8)^(1/3)"), "#ERR");
    check("out of grid base #REF", one("=M1^2"), "#REF");

    std::printf(failures ? "%d FAIL of %d\n" : "ALL PASS %d/%d\n",
                failures ? failures : total, total);
    return failures ? 1 : 0;
}
