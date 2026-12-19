// Harness for the playback-speed ladder (src/playbackrate.h).
#include "playbackrate.h"
#include <QCoreApplication>
#include <cmath>
#include <cstdio>
#include <limits>

static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}
static void expectRate(double in, double want, const char* what) {
    ++checks;
    const double got = PlaybackRate::snap(in);
    if (got != want) {
        ++failures;
        std::printf("FAIL %s: snap(%g) = %g, want %g\n",
                    what, in, got, want);
    }
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    using namespace PlaybackRate;

    int n = 0;
    const double* s = steps(&n);
    expect(n == 6 && s[0] == 0.5 && s[5] == 2.0, "ladder shape");
    for (int i = 0; i < n; ++i)
        expectRate(s[i], s[i], "step snaps to itself");

    expectRate(1.0, 1.0, "normal speed");
    expectRate(1.1, 1.0, "near 1 snaps down");
    expectRate(1.2, 1.25, "near 1.25 snaps up");
    expectRate(0.6, 0.5, "near 0.5");
    expectRate(0.65, 0.75, "near 0.75");
    expectRate(1.8, 2.0, "near 2");
    expectRate(99.0, 2.0, "clamps high");
    expectRate(0.01, 0.5, "clamps low");
    expectRate(0.0, 1.0, "zero falls back to 1x");
    expectRate(-1.5, 1.0, "negative falls back to 1x");
    expectRate(std::numeric_limits<double>::quiet_NaN(), 1.0,
               "NaN falls back to 1x");
    expectRate(std::numeric_limits<double>::infinity(), 1.0,
               "inf falls back to 1x");

    expect(label(0.5) == QStringLiteral("0.5×"), "label 0.5");
    expect(label(0.75) == QStringLiteral("0.75×"), "label 0.75");
    expect(label(1.0) == QStringLiteral("1×"), "label 1");
    expect(label(1.25) == QStringLiteral("1.25×"), "label 1.25");
    expect(label(1.5) == QStringLiteral("1.5×"), "label 1.5");
    expect(label(2.0) == QStringLiteral("2×"), "label 2");
    expect(label(1.13) == QStringLiteral("1.25×"),
           "label snaps first");

    std::printf("%s (%d/%d checks)\n",
                failures == 0 ? "ALL PASS" : "FAILURES",
                checks - failures, checks);
    return failures == 0 ? 0 : 1;
}
