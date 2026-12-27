// Backend batch1198 scalaragg harness: a bare cell reference as an
// aggregate argument was evaluated as a plain expression, so an
// empty cell counted as a numeric 0 (COUNT(empty)=1,
// AVERAGE(10,empty)=5, COUNTA(empty)=1) and a label cell made
// SUM/COUNT/COUNTA #VALUE -- while the same cells inside a range
// are ignored by SUM/AVERAGE/MIN/MAX/COUNT and counted only by
// COUNTA when non-empty (batch592/899). A bare reference argument
// must follow range semantics; real expressions still count.
#include "backend.h"
#include <QCoreApplication>
#include <cstdio>
static int failures = 0, total = 0;
static void check(const char* n, const QString& got, const QString& want) {
    ++total; bool ok = got == want;
    std::printf("%s %s (got %s want %s)\n", ok?"PASS":"FAIL", n,
                qPrintable(got), qPrintable(want)); std::fflush(stdout);
    if (!ok) ++failures;
}
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    SpreadsheetBackend b;
    // A1=10 B1=label C1 empty D1 formula; A2=20
    auto sheet = [&](const QString& f) {
        QVariantList c(240, QString());
        c[0]="10"; c[1]="label"; c[12]="20"; c[3]=f;
        return b.compute(c,12,20)[3];
    };
    // Empty bare ref: ignored like in a range.
    check("COUNT empty ref", sheet("=COUNT(C1)"), "0");
    check("COUNTA empty ref", sheet("=COUNTA(C1)"), "0");
    check("AVERAGE with empty ref", sheet("=AVERAGE(A1,C1)"), "10");
    check("AVERAGE only empty ref", sheet("=AVERAGE(C1)"), "#DIV/0");
    check("MIN only empty ref", sheet("=MIN(C1)"), "#VALUE");
    check("SUM empty ref", sheet("=SUM(C1)"), "0");
    check("COUNT mixed empty", sheet("=COUNT(A1,C1,A2)"), "2");
    // Label bare ref: ignored except COUNTA counts it.
    check("SUM label ref", sheet("=SUM(B1)"), "0");
    check("SUM number+label", sheet("=SUM(A1,B1)"), "10");
    check("COUNT label ref", sheet("=COUNT(B1)"), "0");
    check("COUNTA label ref", sheet("=COUNTA(B1)"), "1");
    check("COUNTA label+empty", sheet("=COUNTA(B1,C1)"), "1");
    check("AVERAGE number+label", sheet("=AVERAGE(A1,B1)"), "10");
    check("MAX label+number", sheet("=MAX(B1,A2)"), "20");
    // Absolute/mixed bare refs same semantics.
    check("COUNT $C$1 empty", sheet("=COUNT($C$1)"), "0");
    check("SUM $B1 label", sheet("=SUM($B1)"), "0");
    // Numeric bare refs and expressions unchanged.
    check("SUM numeric ref", sheet("=SUM(A1)"), "10");
    check("COUNT numeric refs", sheet("=COUNT(A1,A2)"), "2");
    check("COUNT expression", sheet("=COUNT(1+1)"), "1");
    check("COUNT empty+0 expr", sheet("=COUNT(C1+0)"), "1");
    check("AVERAGE expr", sheet("=AVERAGE(A1,30)"), "20");
    check("range unchanged", sheet("=AVERAGE(A1:C1)"), "10");
    check("range COUNT unchanged", sheet("=COUNT(A1:C1)"), "1");
    // Errors still propagate, never silently skipped.
    check("out-of-grid bare ref", sheet("=SUM(M1)"), "#REF");
    check("label arithmetic still #VALUE", sheet("=B1+1"), "#VALUE");
    check("SUM label expr still #VALUE", sheet("=SUM(B1+0)"), "#VALUE");
    std::printf("%d/%d passed\n", total-failures, total);
    return failures ? 1 : 0;
}
