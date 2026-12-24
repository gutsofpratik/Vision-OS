// Harness for src/gpu.* — DRM fdinfo parsing (amdgpu/i915/xe
// spellings, capacity lines excluded, resident preferred over
// total/shared, unknown stays unknown), client dedupe by
// drm-client-id, and the busy-percent delta rules.
#include "gpu.h"
#include <QCoreApplication>
#include <cmath>
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    checks++;
    if (!ok) { failures++; std::printf("FAIL: %s\n", what); }
}
static bool near(double a, double b) { return std::abs(a - b) < 1e-9; }
using namespace monitorgpu;

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);

    // amdgpu spelling: engines in ns, memory-* regions in KiB,
    // capacity line is not busy time.
    const Client amd = parseFdinfo(
        "pos:\t0\nflags:\t02000002\nmnt_id:\t19\nino:\t1044\n"
        "drm-driver:\tamdgpu\n"
        "drm-pdev:\t0000:06:00.0\n"
        "drm-client-id:\t42\n"
        "drm-engine-gfx:\t1500000000 ns\n"
        "drm-engine-compute:\t500000000 ns\n"
        "drm-engine-capacity-gfx:\t1\n"
        "drm-total-vram:\t204800 KiB\n"
        "drm-shared-vram:\t102400 KiB\n"
        "drm-resident-vram:\t102400 KiB\n"
        "drm-resident-gtt:\t51200 KiB\n");
    check(amd.isDrm && amd.driver == "amdgpu", "amdgpu identity");
    check(amd.pdev == "0000:06:00.0" && amd.clientId == "42",
          "amdgpu pdev/client-id");
    check(amd.engineNs == 2000000000LL,
          "engines summed, capacity excluded");
    check(amd.memoryBytes == (102400LL + 51200LL) * 1024,
          "resident regions summed, total/shared ignored");

    // amdgpu without resident lines falls back to memory-*.
    const Client amdMem = parseFdinfo(
        "drm-driver:\tamdgpu\ndrm-client-id:\t7\n"
        "drm-memory-vram:\t65536 KiB\n"
        "drm-memory-gtt:\t32768 KiB\n"
        "drm-memory-cpu:\t0 KiB\n");
    check(amdMem.memoryBytes == (65536LL + 32768LL) * 1024,
          "memory-* fallback when no resident");
    check(amdMem.engineNs == -1, "unreported engines stay unknown");

    // i915 spelling: render/copy/video engines, resident regions.
    const Client intel = parseFdinfo(
        "drm-driver:\ti915\n"
        "drm-pdev:\t0000:00:02.0\n"
        "drm-client-id:\t9\n"
        "drm-engine-render:\t250 ms\n"
        "drm-engine-copy:\t0 ns\n"
        "drm-engine-video:\t1 s\n"
        "drm-total-stolen:\t32768 KiB\n"
        "drm-resident-stolen:\t16384 KiB\n"
        "drm-resident-gtt:\t8192 KiB\n");
    check(intel.engineNs == 1250000000LL,
          "ms/s engine units converted to ns");
    check(intel.memoryBytes == (16384LL + 8192LL) * 1024,
          "i915 resident summed");

    // Driver with no stats at all: DRM, but unknown — not zero.
    const Client bare = parseFdinfo(
        "drm-driver:\tsimpledrm\ndrm-client-id:\t1\n");
    check(bare.isDrm && bare.engineNs == -1 && bare.memoryBytes == -1,
          "stat-less driver reports unknown, not zero");

    // Non-DRM fdinfo and garbage.
    check(!parseFdinfo("pos:\t0\nflags:\t00\n").isDrm,
          "plain fdinfo is not DRM");
    check(!parseFdinfo("").isDrm, "empty fdinfo is not DRM");
    const Client junk = parseFdinfo(
        "drm-driver:\tamdgpu\n"
        "drm-engine-gfx:\tlots ns\n"
        "drm-engine-compute:\t-5 ns\n"
        "drm-resident-vram:\t12 parsecs\n"
        "no colon here\n");
    check(junk.isDrm && junk.engineNs == -1 && junk.memoryBytes == -1,
          "malformed values skipped, not guessed");

    // MiB/GiB memory units.
    const Client big = parseFdinfo(
        "drm-driver:\txe\ndrm-client-id:\t3\n"
        "drm-resident-vram0:\t2 GiB\n"
        "drm-resident-gtt:\t512 MiB\n");
    check(big.memoryBytes == 2LL * 1024 * 1024 * 1024
              + 512LL * 1024 * 1024,
          "GiB/MiB units converted");

    // Dedupe: same client via two fds counts once; a second
    // client on the same device and an id-less client both count.
    const Totals t = aggregate({amd, amd, intel, bare,
                                parseFdinfo("pos:\t0\n")});
    check(t.clients == 3, "duplicate client-id deduped, non-DRM ignored");
    check(t.engineNs == amd.engineNs + intel.engineNs,
          "engine total over distinct clients");
    check(t.memoryBytes == amd.memoryBytes + intel.memoryBytes,
          "memory total skips unknown clients");
    const Client noId = parseFdinfo(
        "drm-driver:\tamdgpu\ndrm-engine-gfx:\t100 ns\n");
    check(aggregate({noId, noId}).clients == 2,
          "id-less clients cannot dedupe, each counts");
    check(aggregate({}).clients == 0
              && aggregate({}).engineNs == -1,
          "no clients: unknown, not zero");

    // Percent: delta over wall time, parallel engines may pass 100.
    check(near(percent(1000000000LL, 1500000000LL, 1.0), 50.0),
          "0.5s engine in 1s = 50%");
    check(near(percent(0, 3000000000LL, 2.0), 150.0),
          "parallel engines exceed 100 honestly");
    check(percent(-1, 100, 1.0) == -1, "first sample unknown");
    check(percent(200, 100, 1.0) == -1, "counter backwards unknown");
    check(percent(0, 100, 0) == -1, "no elapsed time unknown");
    check(near(percent(100, 100, 1.0), 0.0), "idle client is 0%");

    // Overflow / non-finite: sums past INT64_MAX and inf/nan/huge
    // values read unknown, never wrap to a plausible figure.
    const Client engWrap = parseFdinfo(
        "drm-driver:\tx\n"
        "drm-engine-a:\t7000000000000000000 ns\n"
        "drm-engine-b:\t7000000000000000000 ns\n"
        "drm-engine-c:\t7000000000000000000 ns\n");
    check(engWrap.isDrm && engWrap.engineNs == -1,
          "engine sum overflow is unknown, not wrapped");
    const Client resWrap = parseFdinfo(
        "drm-driver:\tx\n"
        "drm-resident-a:\t7000000000000000 KiB\n"
        "drm-resident-b:\t7000000000000000 KiB\n"
        "drm-resident-c:\t7000000000000000 KiB\n"
        "drm-memory-vram:\t1024 KiB\n");
    check(resWrap.memoryBytes == -1,
          "resident sum overflow unknown, no memory-* fallback");
    check(parseFdinfo("drm-driver:\tx\ndrm-engine-a:\tinf ns\n")
                  .engineNs == -1
              && parseFdinfo("drm-driver:\tx\n"
                             "drm-engine-a:\tnan ns\n")
                         .engineNs == -1
              && parseFdinfo("drm-driver:\tx\n"
                             "drm-engine-a:\t1e30 ns\n")
                         .engineNs == -1
              && parseFdinfo("drm-driver:\tx\n"
                             "drm-engine-a:\t5 ns junk\n")
                         .engineNs == -1,
          "inf/nan/huge/trailing-junk values skipped");
    Client big1; big1.isDrm = true; big1.clientId = "1";
    big1.engineNs = 7000000000000000000LL;
    big1.memoryBytes = 7000000000000000000LL;
    Client big2 = big1; big2.clientId = "2";
    Client big3 = big1; big3.clientId = "3";
    const Totals bigT = aggregate({big1, big2, big3});
    check(bigT.clients == 3 && bigT.engineNs == -1
              && bigT.memoryBytes == -1,
          "aggregate overflow unknown, sentinel never restarts");
    check(percent(0, 1000000000LL, NAN) == -1
              && percent(0, 1000000000LL, INFINITY) == -1
              && percent(0, 9000000000000000000LL, 1e-300) == -1,
          "non-finite elapsed/result percent unknown");

    std::printf("gpu-test: %d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
