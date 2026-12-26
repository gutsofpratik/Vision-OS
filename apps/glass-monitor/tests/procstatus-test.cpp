// Harness for /proc/<pid>/status parsing (src/procstatus.h).
// Regression (Pratik Dec 26 photo): tab-separated Uid parsed as 0
// for every process, so "My Processes" on a uid-1000 VM matched
// nothing and the table was empty. activity-batch: keep the tab
// cases verbatim from a real kernel status file.
#include "procstatus.h"
#include <QCoreApplication>
#include <cstdio>

static int checks = 0, failures = 0;
static void expect(bool cond, const char* what) {
    ++checks;
    if (!cond) { ++failures; std::printf("FAIL %s\n", what); }
}

int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    using namespace procstatus;

    // Verbatim kernel shape: tabs after every label, Uid fields
    // tab-separated (real, effective, saved, fs).
    const Status user = parse(
        "Name:\tglass-monitor\n"
        "State:\tS (sleeping)\n"
        "Uid:\t1000\t1000\t1000\t1000\n"
        "VmRSS:\t   48256 kB\n"
        "VmSwap:\t       0 kB\n"
        "voluntary_ctxt_switches:\t1234\n"
        "nonvoluntary_ctxt_switches:\t56\n");
    expect(user.name == QStringLiteral("glass-monitor"), "name");
    expect(user.hasUid && user.uid == 1000, "tab Uid is 1000, not 0");
    expect(user.rssKb == 48256, "rss");
    expect(user.swapKb == 0, "swap");
    expect(user.ctxtSwitches == 1290, "ctxt sum");

    // System service + kernel thread shapes.
    const Status root = parse("Name:\tsystemd\nUid:\t0\t0\t0\t0\n"
                              "VmRSS:\t   12000 kB\n");
    expect(root.hasUid && root.uid == 0, "root uid");
    const Status kernel = parse("Name:\tkthreadd\nUid:\t0\t0\t0\t0\n");
    expect(kernel.name == QStringLiteral("kthreadd")
               && kernel.rssKb == 0,
           "kernel thread rss 0 still a row");

    // Name with spaces survives; missing/garbage Uid is unknown,
    // never a fabricated 0 that would alias root.
    const Status spaced = parse("Name:\tWeb Content\nUid:\t1001 1001\n");
    expect(spaced.name == QStringLiteral("Web Content"), "spaced name");
    expect(spaced.hasUid && spaced.uid == 1001, "space Uid");
    const Status noUid = parse("Name:\tx\nVmRSS:\t 10 kB\n");
    expect(!noUid.hasUid && noUid.uid == -1, "missing Uid unknown");
    const Status badUid = parse("Name:\tx\nUid:\tabc\tdef\n");
    expect(!badUid.hasUid, "garbage Uid unknown");
    const Status empty = parse("");
    expect(empty.name.isEmpty() && !empty.hasUid
               && empty.ctxtSwitches == -1,
           "empty status");

    std::printf("procstatus-test: %d checks, %d failures\n",
                checks, failures);
    return failures ? 1 : 0;
}
