// Panel data layer proof (panel rebuild Dec 22 2026):
// parsers, refresh policy (coalesce/backoff/staleness),
// present-watch decision, and cache-read latency. The
// async probe wiring itself is proven by the shell build +
// consumer harness; here the pure policy in paneldata.h is
// exercised directly, including the setter-revert rule the
// controller applies (stale generation must not revert).
#include "../src/paneldata.h"
#include <QCoreApplication>
#include <chrono>
#include <cstdio>

static int failures = 0;
static void check(bool ok, const char* name) {
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++failures;
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    using namespace GlassPanel;

    // Wi-Fi list: active first, dup SSID merged strongest,
    // hidden dropped, escaped colon in SSID survives.
    const QVariantList wifi = parseWifiList(QStringLiteral(
        ":HomeNet:55:WPA2\n"
        "*:Cafe\\:5G:80:WPA3\n"
        ":HomeNet:70:WPA2\n"
        ": :90:--\n"
        "::40:WPA2\n"
        ":OpenNet:30:--\n"));
    check(wifi.size() == 3, "wifi rows merged/hidden dropped");
    check(wifi.at(0).toMap().value("ssid") == "Cafe:5G"
              && wifi.at(0).toMap().value("active").toBool(),
          "wifi active first, escaped colon");
    check(wifi.at(1).toMap().value("signal").toInt() == 70,
          "wifi dup keeps strongest");
    check(!wifi.at(2).toMap().value("secured").toBool(),
          "wifi open network unsecured");

    // Bluetooth list: names with spaces, malformed dropped.
    const QVariantList bt = parseBluetoothDevices(QStringLiteral(
        "Device AA:BB:CC:DD:EE:FF My Headphones\n"
        "Device 11:22:33:44:55:66\n"
        "Device not-an-address Junk\n"
        "random line\n"));
    check(bt.size() == 2
              && bt.at(0).toMap().value("name") == "My Headphones"
              && bt.at(1).toMap().value("name")
                     == "11:22:33:44:55:66",
          "bluetooth devices parsed");

    bool muted = false;
    check(parseWpctlVolume("Volume: 0.45 [MUTED]", &muted) == 45
              && muted,
          "wpctl volume+muted");
    check(parseWpctlVolume("garbage", &muted) == -1,
          "wpctl garbage is -1, never faked");

    // Policy: staleness, coalesce, backoff ladder + cap.
    check(isStale(0, 100000) && isStale(1000, 61000)
              && !isStale(1000, 60999),
          "stale at 60s, never-landed is stale");
    check(ageMs(0, 5000) == -1 && ageMs(1000, 3500) == 2500,
          "age -1 unknown");
    check(!onDemandDue(1000, 10999) && onDemandDue(1000, 11000),
          "panel-open coalesce 10s");
    check(backoffMs(0) == 0 && backoffMs(1) == 60000
              && backoffMs(2) == 120000 && backoffMs(3) == 240000
              && backoffMs(4) == 300000 && backoffMs(9) == 300000,
          "failure backoff 60->300s cap");
    check(!backgroundDue(0, 100000, 2, 100000 + 119999)
              && backgroundDue(0, 100000, 2, 100000 + 120000),
          "background respects backoff");
    check(!backgroundDue(100000, 0, 0, 100000 + 59999),
          "background skips fresh slice");
    // Clock stepped backwards after a slice landed/tried:
    // future timestamps must refresh once on the new clock,
    // not stay fresh/coalesced/backed-off for the whole skew
    // (batch573).
    check(isStale(100000 + 3600000, 100000)
              && onDemandDue(100000 + 3600000, 100000)
              && backgroundDue(100000 + 3600000,
                               100000 + 3600000, 2, 100000),
          "future timestamps refresh after clock step back");

    // Present watch Dec 27: remap only, never restart --
    // ticking on the GUI thread proves heartbeat advances.
    check(presentWatchStep(0) == PresentAction::None
              && presentWatchStep(1) == PresentAction::Remap
              && presentWatchStep(2) == PresentAction::Remap
              && presentWatchStep(99) == PresentAction::Remap,
          "present-watch remap only, never restart");
    // Black-desktop P0 Dec 25: per-surface proof timing and
    // the none-exposed (VT-return) stall, fullscreen exempt.
    check(!presentProofDue(1000, 0, 5999)
              && presentProofDue(1000, 0, 6000)
              && !presentProofDue(1000, 5000, 99999)
              && !presentStalled(1000, 5000, 14999)
              && presentStalled(1000, 5000, 15000)
              && !presentStalled(6000, 5000, 99999)
              && !presentNoneExposedStall(1000, 20999, false)
              && presentNoneExposedStall(1000, 21000, false)
              && !presentNoneExposedStall(1000, 99999, true)
              && !presentNoneExposedStall(0, 99999, false),
          "present-watch proof/stall/none-exposed timing");
    // Boot-blank P0 Dec 26: first paint never arrives ->
    // restart; none-exposed escalates only with no swap
    // at all (QEMU painted state is exposed=0 + swapping);
    // overlay open defers stall counting, bounded.
    check(!presentFirstPaintStalled(1000, false, 120999, false)
              && presentFirstPaintStalled(1000, false, 121000, false)
              && !presentFirstPaintStalled(1000, true, 999999, false)
              && !presentFirstPaintStalled(1000, false, 999999, true)
              && !presentNoSwapStall(1000, 20999, false)
              && presentNoSwapStall(1000, 21000, false)
              && !presentNoSwapStall(1000, 999999, true)
              && presentOverlayDefers(1000, 60999)
              && !presentOverlayDefers(1000, 61000)
              && !presentOverlayDefers(0, 1000),
          "boot-blank first-paint/no-swap/overlay-defer");

    // Cache-read latency: the panel-open path is property
    // reads of already-parsed QVariantLists. 10k reads of a
    // 50-row list (copy-on-write) must stay far under a
    // frame; report the number, assert <1 ms per read.
    QVariantList cache;
    for (int i = 0; i < 50; ++i)
        cache.append(QVariantMap{{"ssid", QString("net%1").arg(i)},
                                 {"signal", i}});
    const auto t0 = std::chrono::steady_clock::now();
    qint64 sink = 0;
    for (int i = 0; i < 10000; ++i) {
        const QVariantList read = cache;
        sink += read.size()
            + read.at(0).toMap().value("signal").toInt();
    }
    const double usPerRead = std::chrono::duration<double,
        std::micro>(std::chrono::steady_clock::now() - t0).count()
        / 10000.0;
    std::printf("cache read latency: %.2f us/read (sink %lld)\n",
                usPerRead, (long long)sink);
    check(usPerRead < 1000.0, "cache read under 1ms");

    std::printf(failures ? "%d FAILURE(S)\n" : "all panel-data tests pass\n",
                failures);
    return failures ? 1 : 0;
}
