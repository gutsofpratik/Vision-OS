// Backend harness: Math Notes graphs (y = ... / f(x) = ...) against
// the real parser. No QML, no fakes: asserts answers, sampled points,
// asymptote segment breaks, variable constants and y-range clipping.
// Run via tests/run-graph-test.sh.
#include "backend.h"
#include <QCoreApplication>
#include <QVariantList>
#include <QVariantMap>
#include <cmath>
#include <cstdio>
#include <limits>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QVariantMap graph(CalcBackend& c, const QString& text,
                         bool deg = false, double lo = -10, double hi = 10) {
    return c.graphNotes(text, deg, lo, hi).toMap();
}
static QVariantList series(const QVariantMap& g) {
    return g.value("series").toList();
}
static QVariantList points(const QVariantMap& g, int i = 0) {
    return series(g).at(i).toMap().value("points").toList();
}
static bool near(double a, double b) { return std::fabs(a - b) < 1e-9; }
// y of the sampled point at exactly x (NaN when absent). Look up by
// x value, never by index: undefined samples are dropped, so indices
// shift (DEG tan drops the +-90 endpoints: 239 points, not 241).
static double yAtX(const QVariantList& pts, double x) {
    for (const QVariant& v : pts) {
        const QVariantMap p = v.toMap();
        if (near(p.value("x").toDouble(), x))
            return p.value("y").toDouble();
    }
    return std::numeric_limits<double>::quiet_NaN();
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    QCoreApplication::setOrganizationName("glass-test");
    QCoreApplication::setApplicationName("glass-calculator-graph-test");
    CalcBackend calc;

    // Basic parabola: answer column says Graph, points are x^2.
    QStringList ans = calc.evaluateNotes("y = x^2", false);
    check(ans == QStringList{"Graph"}, "y=x^2 answers Graph");
    QVariantMap g = graph(calc, "y = x^2");
    check(series(g).size() == 1 && g.value("total").toInt() == 1,
          "one series");
    QVariantList pts = points(g);
    check(pts.size() == 241, "241 samples");
    check(near(pts.first().toMap().value("x").toDouble(), -10)
              && near(pts.first().toMap().value("y").toDouble(), 100)
              && near(pts.last().toMap().value("y").toDouble(), 100),
          "parabola endpoints are (-10,100)..(10,100)");
    check(g.value("ymax").toDouble() > 100
              && g.value("ymin").toDouble() < 0,
          "full parabola range kept (no Tukey clipping of x^2)");

    // f(x) form + implicit multiplication + variable constant above.
    g = graph(calc, "a = 3\nf(x) = a x + 1");
    check(series(g).size() == 1
              && series(g).first().toMap().value("label").toString()
                     == "f(x)",
          "f(x) label with variable constant");
    pts = points(g);
    check(near(pts.at(120).toMap().value("x").toDouble(), 0)
              && near(pts.at(120).toMap().value("y").toDouble(), 1),
          "3x+1 at x=0 is 1");

    // Unit-converted constant feeds a graph (shared notes pass).
    g = graph(calc, "a = 5 km in mi\ny = a * x");
    check(series(g).size() == 1, "unit-converted constant graphs");
    pts = points(g);
    check(std::fabs(pts.at(132).toMap().value("y").toDouble()
                    - 3.1068559611866697) < 1e-6,
          "a*x at x=1 is 5 km in miles");

    // x assigned a value above: arithmetic, not a graph.
    ans = calc.evaluateNotes("x = 3\ny = 2x", false);
    check(ans.size() == 2 && ans.at(1) == "= 6",
          "assigned x stays arithmetic (y=6)");
    check(graph(calc, "x = 3\ny = 2x").value("total").toInt() == 0,
          "no series when x is assigned");

    // Invalid / non-graph lines stay notes.
    ans = calc.evaluateNotes("y = x + nosuchname\ny = 5\nsin(x) = x", false);
    check(ans == QStringList{"", "= 5", ""},
          "unknown name / constant y / reserved lhs stay notes");
    check(graph(calc, "y = x + nosuchname").value("total").toInt() == 0,
          "invalid graph line yields no series");

    // Domain gaps break segments: ln(x) has no points for x <= 0.
    g = graph(calc, "y = ln(x)");
    pts = points(g);
    bool allPositive = !pts.isEmpty();
    for (const QVariant& v : pts)
        if (v.toMap().value("x").toDouble() <= 0) allPositive = false;
    check(allPositive && pts.first().toMap().value("brk").toBool(),
          "ln(x) only sampled for x>0, first point starts a segment");

    // Asymptote: 1/x breaks across x=0 instead of drawing through it.
    g = graph(calc, "y = 1/x");
    pts = points(g);
    int breaks = 0;
    for (const QVariant& v : pts)
        if (v.toMap().value("brk").toBool()) ++breaks;
    check(breaks >= 2, "1/x has a segment break at the asymptote");
    check(g.value("ymax").toDouble() < 50,
          "1/x y-range Tukey-clipped, not flattened by the pole");

    // tan in degrees vs radians really uses the angle mode.
    QVariantMap gd = graph(calc, "y = tan(x)", true, -90, 90);
    QVariantMap gr = graph(calc, "y = tan(x)", false, -90, 90);
    check(std::fabs(yAtX(points(gd), 30)
                    - std::tan(30 * M_PI / 180)) < 1e-6,
          "tan(x) honours DEG mode at x=30");
    check(std::fabs(yAtX(points(gr), 30) - std::tan(30.0)) < 1e-6,
          "tan(x) honours RAD mode at x=30");

    // Multiple series share one range; cap at 6 with honest total.
    QString many;
    for (int i = 1; i <= 8; ++i)
        many += QStringLiteral("y = %1x\n").arg(i);
    g = graph(calc, many);
    check(g.value("total").toInt() == 8 && series(g).size() == 6
              && g.value("truncated").toBool(),
          "8 graph lines: 6 series, total/truncated honest");

    // Digit-before-x counts as the variable (above: 1x..8x), also in
    // a conversion; x glued into a longer name does not.
    check(graph(calc, "y = 2x km in mi").value("total").toInt() == 1,
          "y=2x km in mi graphs (digit before x in a conversion)");
    check(graph(calc, "y = x2").value("total").toInt() == 0
              && graph(calc, "y = xy").value("total").toInt() == 0
              && graph(calc, "y = ax").value("total").toInt() == 0,
          "x2 / xy / ax are names, not the graph variable");

    // Bad domain falls back to [-10, 10].
    g = graph(calc, "y = x", false, 5, 5);
    check(near(g.value("xmin").toDouble(), -10)
              && near(g.value("xmax").toDouble(), 10),
          "empty domain falls back to [-10,10]");

    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
