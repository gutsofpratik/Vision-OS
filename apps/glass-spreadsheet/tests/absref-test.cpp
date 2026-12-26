// Backend batch909 absref harness: absolute/mixed cell references
// ($A$1, $A1, A$1) -- the standard spelling every other
// spreadsheet writes, and what an imported CSV formula carries --
// were all #ERR because cellRef accepted only bare letters+digits.
// Anchors are spelling only here (no fill/copy to anchor against),
// so $A$1 must read exactly A1, in scalar refs and range ends.
#include "backend.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0;
static void check(const char* name, const QString& got,
                  const QString& want) {
    const bool ok = got == want;
    std::printf("%s %s (got %s want %s)\n", ok ? "PASS" : "FAIL",
                name, qPrintable(got), qPrintable(want));
    std::fflush(stdout);
    if (!ok) ++failures;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    SpreadsheetBackend b;
    auto run = [&](const QVariantList& cells) {
        QVariantList full(240, QString());
        for (int i = 0; i < cells.size() && i < 240; ++i)
            full[i] = cells[i];
        return b.compute(full, 12, 20);
    };

    // Absolute and mixed anchors read the same cell as bare refs.
    check("absolute $A$1", run({"10", "=$A$1"})[1], "10");
    check("mixed $A1", run({"10", "=$A1"})[1], "10");
    check("mixed A$1", run({"10", "=A$1"})[1], "10");
    check("lowercase $a$1", run({"10", "=$a$1"})[1], "10");
    check("absolute in arithmetic",
          run({"10", "20", "=$A$1+$B$1*2"})[2], "50");
    check("absolute range SUM",
          run({"10", "20", "=SUM($A$1:$B$1)"})[2], "30");
    check("mixed-anchor range SUM",
          run({"10", "20", "=SUM($A1:B$1)"})[2], "30");
    check("absolute single-arg SUM",
          run({"10", "=SUM($A$1)"})[1], "10");
    check("absolute label ref #VALUE",
          run({"hello", "=$A$1+1"})[1], "#VALUE");

    // Bare refs and ranges unchanged.
    check("bare ref still works", run({"10", "=A1"})[1], "10");
    check("bare range still works",
          run({"10", "20", "=SUM(A1:B1)"})[2], "30");

    // Malformed anchors stay errors, never a guessed cell.
    check("double anchor $$A1 #ERR", run({"10", "=$$A1"})[1], "#ERR");
    check("anchor no column $1 #ERR", run({"10", "=$1"})[1], "#ERR");
    check("anchor no row $A #ERR", run({"10", "=$A"})[1], "#ERR");
    check("double row anchor A$$1 #ERR",
          run({"10", "=A$$1"})[1], "#ERR");
    check("absolute row 0 #REF", run({"10", "=$A$0"})[1], "#REF");
    check("absolute out of grid #REF",
          run({"10", "=$M$1"})[1], "#REF");
    check("range outside function #ERR",
          run({"10", "20", "=$A$1:$B$1"})[2], "#ERR");

    std::printf(failures ? "%d FAIL\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
