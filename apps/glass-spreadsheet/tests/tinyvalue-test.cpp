// Backend batch778 tiny-value harness: formatNum treated any
// value within 1e-9 of an integer as that integer, so a real
// nonzero cell (0.0000000001, =1/3000000000, -1e-10) displayed
// "0" while dependents still computed with the true value --
// the sheet contradicted itself. Only an exact integer (or a
// value the 10-significant-digit display itself rounds to one)
// may display as an integer; tiny nonzero values keep their
// scientific display, like large ones already do (5e+307).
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

    // Tiny nonzero values are not zero.
    check("plain tiny", run({"0.0000000001"})[0], "1e-10");
    check("plain tiny negative", run({"-0.0000000001"})[0], "-1e-10");
    check("formula tiny", run({"=1/3000000000"})[0], "3.333333333e-10");
    check("tiny near one", run({"1.0000000005"})[0], "1.000000001");
    check("dependent still true value",
          run({"0.0000000001", "=A1*10000000000"})[1], "1");

    // Exact integers and ordinary values unchanged.
    check("zero", run({"0"})[0], "0");
    check("negative zero", run({"-0"})[0], "0");
    check("integer", run({"42"})[0], "42");
    check("formula integer", run({"=1+2*3"})[0], "7");
    check("ordinary decimal", run({"0.5"})[0], "0.5");
    check("float noise rounds", run({"=0.1+0.2"})[0], "0.3");
    check("large integer exact", run({"1234567890123"})[0], "1234567890123");
    check("large scientific kept", run({"1e308", "=A1/2"})[1], "5e+307");

    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
