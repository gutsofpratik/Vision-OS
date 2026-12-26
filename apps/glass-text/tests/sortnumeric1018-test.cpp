// Backend batch1018: sort-numeric number grammar. The old
// regex -?\d+(\.\d+)? read ".5" as 5, "-.5" as +5, "1,000"
// as 1 and "1e3" as 1, so those lines sorted by a number
// that is not on the line.
#include "depth3.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
using namespace textdepth3;
static QString applied(const QString& text, const EditResult& r) {
    return text.left(r.rangeStart) + r.replacement
        + text.mid(r.rangeEnd);
}
static QString sorted(const QString& t, bool desc = false) {
    return applied(t, applyDepth3(t, 0, 0,
        desc ? QStringLiteral("sort-numeric-desc")
             : QStringLiteral("sort-numeric"), 0, QString()));
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    // Leading-dot fractions keep their sign and magnitude.
    check(sorted(QStringLiteral(".5 kg\n2 kg\n-.5 kg\n-2 kg"))
              == QStringLiteral("-2 kg\n-.5 kg\n.5 kg\n2 kg"),
          "leading-dot fractions");
    // Thousands groups.
    check(sorted(QStringLiteral("a 1,000\nb 999\nc 1,000.5\nd 2,000,000"))
              == QStringLiteral("b 999\na 1,000\nc 1,000.5\nd 2,000,000"),
          "thousands groups");
    // A comma that is not a thousands group stays a separator:
    // "1, 5" and "1,25" read as 1, as before.
    check(sorted(QStringLiteral("b 2\na 1, 5")) == QStringLiteral("a 1, 5\nb 2"),
          "comma-space not a group");
    check(sorted(QStringLiteral("b 2\na 1,25")) == QStringLiteral("a 1,25\nb 2"),
          "short comma tail not a group");
    // Exponent form.
    check(sorted(QStringLiteral("a 1e3\nb 999\nc 1.5e3\nd 1e-2\ne 0"))
              == QStringLiteral("e 0\nd 1e-2\nb 999\na 1e3\nc 1.5e3"),
          "exponents");
    // Incomplete exponent is not swallowed: "1e" reads as 1.
    check(sorted(QStringLiteral("b 2\na 1e")) == QStringLiteral("a 1e\nb 2"),
          "bare e not exponent");
    // Explicit plus sign and trailing dot.
    check(sorted(QStringLiteral("a +5\nb 4\nc 5.\nd 4.5"))
              == QStringLiteral("b 4\nd 4.5\na +5\nc 5."),
          "plus sign and trailing dot, stable on tie");
    // Existing behaviour: unnumbered last both ways, stable.
    check(sorted(QStringLiteral("item 10\nplain\nitem 2\nitem -3"), true)
              == QStringLiteral("item 10\nitem 2\nitem -3\nplain"),
          "desc unnumbered last");
    check(sorted(QStringLiteral("x .5\ny .50\nz .25"))
              == QStringLiteral("z .25\nx .5\ny .50"),
          "stable on equal leading-dot values");
    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
