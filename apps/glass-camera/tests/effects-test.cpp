// Harness: photo-effect pixel maths (effects.h), no camera needed.
// Exact channel values, alpha preservation, grey stability under
// Vivid, unknown-name and null-image honesty.
// Run via tests/run-effects-test.sh.
#include "effects.h"
#include <QGuiApplication>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const QString& what) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", qPrintable(what));
    if (!ok) ++failures;
}
static QImage onePixel(QRgb px) {
    QImage img(1, 1, QImage::Format_ARGB32);
    img.setPixel(0, 0, px);
    return img;
}
static QRgb applied(QRgb px, const QString& effect) {
    return PhotoEffect::apply(onePixel(px), effect).pixel(0, 0);
}

int main(int argc, char* argv[]) {
    QGuiApplication app(argc, argv);

    check(applied(qRgba(255, 0, 0, 255), "mono") == qRgba(76, 76, 76, 255),
          "mono red is BT.601 luma 76");
    check(applied(qRgba(10, 200, 90, 128), "mono")
              == qRgba(131, 131, 131, 128),
          "mono keeps alpha exactly");
    check(applied(qRgba(255, 255, 255, 255), "sepia")
              == qRgba(255, 255, 238, 255),
          "sepia white clamps to (255,255,238)");
    const QRgb sepia = applied(qRgba(100, 150, 200, 255), "sepia");
    check(qRed(sepia) > qGreen(sepia) && qGreen(sepia) > qBlue(sepia),
          "sepia warms: r > g > b");
    check(applied(qRgba(200, 100, 50, 255), "vivid")
              == qRgba(233, 90, 17, 255),
          "vivid saturates + contrasts to exact values");
    check(applied(qRgba(128, 128, 128, 255), "vivid")
              == qRgba(128, 128, 128, 255),
          "vivid leaves mid-grey alone");
    check(applied(qRgba(12, 34, 56, 200), "")
              == qRgba(12, 34, 56, 200),
          "no effect is identity");
    check(applied(qRgba(12, 34, 56, 200), "sparkles")
              == qRgba(12, 34, 56, 200),
          "unknown effect name is identity, never invented");
    check(PhotoEffect::apply(QImage(), "mono").isNull(),
          "null image stays null");
    check(PhotoEffect::name(PhotoEffect::fromName("SEPIA"))
              == QStringLiteral("Sepia"),
          "effect names parse case-insensitively");

    // A multi-pixel image: every pixel filtered, size unchanged.
    QImage img(4, 3, QImage::Format_RGB32);
    img.fill(qRgb(255, 0, 0));
    const QImage mono = PhotoEffect::apply(img, "mono");
    bool allGrey = mono.size() == img.size();
    for (int y = 0; y < mono.height() && allGrey; ++y)
        for (int x = 0; x < mono.width(); ++x)
            allGrey = mono.pixel(x, y) == qRgba(76, 76, 76, 255);
    check(allGrey, "whole image filtered, size preserved");

    std::printf(failures ? "FAILURES: %d\n" : "ALL PASS\n", failures);
    return failures ? 1 : 0;
}
