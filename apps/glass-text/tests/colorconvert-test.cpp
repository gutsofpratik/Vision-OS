// Harness for depth2 colorConvert (backend batch1013): a
// malformed alpha ("1.2.3", "..") matched [0-9.]+ and
// toDouble() silently yielded 0, so the colour became fully
// transparent instead of being refused; CSS percent channels
// / percent alpha and #rgba were refused outright though the
// cursor tokeniser already admits '%'. Invalid input must
// fail with a reason and change nothing.
#include "depth2.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
using namespace textdepth2;

static EditResult op(const QString& text) {
    return applyDepth2(text, 0, int(text.size()),
                       QStringLiteral("color-convert"), 0, QString());
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // Malformed alpha refused, never silently transparent.
    check(!op(QStringLiteral("rgba(58, 123, 213, 1.2.3)")).ok,
          "batch1013 alpha 1.2.3 refused");
    check(!op(QStringLiteral("rgba(58, 123, 213, ..)")).ok,
          "batch1013 alpha .. refused");
    check(!op(QStringLiteral("rgba(58, 123, 213, .)")).ok,
          "batch1013 alpha . refused");

    // Percent alpha and percent channels (CSS rgb()).
    check(op(QStringLiteral("rgba(255, 0, 0, 50%)")).replacement
              == QStringLiteral("#ff000080"),
          "batch1013 percent alpha");
    check(op(QStringLiteral("rgb(100%, 0%, 0%)")).replacement
              == QStringLiteral("#ff0000"),
          "batch1013 percent channels");
    check(op(QStringLiteral("rgb(50%, 50%, 50%)")).replacement
              == QStringLiteral("#808080"),
          "batch1013 percent channel rounds half up");
    check(op(QStringLiteral("rgba(0, 0, 0, 12.5%)")).replacement
              == QStringLiteral("#00000020"),
          "batch1013 decimal percent alpha");

    // Short hex with alpha.
    check(op(QStringLiteral("#f008")).replacement
              == QStringLiteral("rgba(255, 0, 0, 0.53)"),
          "batch1013 #rgba expands");

    // Regressions: plain forms and clamping unchanged.
    check(op(QStringLiteral("#3a7bd5")).replacement
              == QStringLiteral("rgb(58, 123, 213)"),
          "hex to rgb unchanged");
    check(op(QStringLiteral("rgb(58, 123, 213)")).replacement
              == QStringLiteral("#3a7bd5"),
          "rgb to hex unchanged");
    check(op(QStringLiteral("#f00")).replacement
              == QStringLiteral("rgb(255, 0, 0)"),
          "short hex unchanged");
    check(op(QStringLiteral("rgba(255, 0, 0, 0.50)")).replacement
              == QStringLiteral("#ff000080"),
          "numeric alpha unchanged");
    check(op(QStringLiteral("rgba(255, 0, 0, .5)")).replacement
              == QStringLiteral("#ff000080"),
          "leading-dot alpha unchanged");
    check(op(QStringLiteral("rgba(999, 0, 0, 2)")).replacement
              == QStringLiteral("#ff0000ff"),
          "out-of-range still clamps");
    check(!op(QStringLiteral("purple")).ok,
          "colour name refused honestly");

    std::printf("%d/%d checks passed\n", checks - failures, checks);
    return failures ? 1 : 0;
}
