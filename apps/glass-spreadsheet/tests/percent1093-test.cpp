// Backend batch1093 percent1093: percent values were #ERR /
// text labels.
// Testing589 F8 noted =50% -> #ERR (its exponent half was
// taken by batch763; percent was not). A spreadsheet percent
// is a postfix /100 on any primary -- literal, cell ref,
// parenthesised expression, function call, repeated -- and a
// plain "50%" cell is the number 0.5, not a label that reads
// #VALUE when referenced. Excel/Numbers grammar: 200+10% is
// 200.1 (percent-of-base is Calculator grammar, not sheet).
#include "backend.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0;
static int checks = 0;
static void check(const char* name, const QString& got,
                  const QString& want) {
    ++checks;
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

    // Formula percent postfix.
    check("=50% is 0.5", run({"=50%"})[0], "0.5");
    check("=200+10% is 200.1 not percent-of-base",
          run({"=200+10%"})[0], "200.1");
    check("=200*10% is 20", run({"=200*10%"})[0], "20");
    check("decimal percent", run({"=12.5%"})[0], "0.125");
    check("repeated percent =50%%", run({"=50%%"})[0], "0.005");
    check("space before percent", run({"=50 %"})[0], "0.5");
    check("unary minus percent", run({"=-50%"})[0], "-0.5");
    check("parenthesised percent", run({"=(20+30)%"})[0], "0.5");
    check("cell ref percent", run({"80", "=A1%"})[1], "0.8");
    check("function percent", run({"10", "40", "=SUM(A1:B1)%"})[2],
          "0.5");
    check("percent inside aggregate arg",
          run({"=SUM(50%,25%)"})[0], "0.75");
    check("percent of percent cell",
          run({"50%", "=A1"})[1], "0.5");

    // Plain percent cells are numbers.
    check("plain 50% displays 0.5", run({"50%"})[0], "0.5");
    check("plain -25% displays -0.25", run({"-25%"})[0], "-0.25");
    check("plain 12.5% in arithmetic",
          run({"12.5%", "=A1*800"})[1], "100");
    check("plain percent counted in range",
          run({"50%", "1", "=SUM(A1:B1)"})[2], "1.5");

    // Malformed percent stays an error / label, never a guess.
    check("bare % formula #ERR", run({"=%"})[0], "#ERR");
    check("percent then junk #ERR", run({"=50%2"})[0], "#ERR");
    check("label percent stays label", run({"abc%"})[0], "abc%");
    check("label percent ref #VALUE",
          run({"abc%", "=A1+1"})[1], "#VALUE");
    check("double percent plain stays label",
          run({"50%%"})[0], "50%%");
    check("inf percent stays label", run({"inf%"})[0], "inf%");
    check("normal formula unchanged", run({"=1+2*3"})[0], "7");
    check("modulo is not percent", run({"=10%3"})[0], "#ERR");

    std::printf("%d checks, %d failure(s)\n", checks, failures);
    return failures ? 1 : 0;
}
