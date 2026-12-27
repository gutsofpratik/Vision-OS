// batch1090: Screen Sharing has two possible servers --
// gnome-remote-desktop.service and the Vision wayvnc fallback
// glass-screen-sharing.service. The toggle must cover BOTH:
// a fallback left running/enabled after gnome-remote-desktop
// was installed must read ON (never masked OFF), OFF must
// settle only when neither server runs or returns at sign-in,
// and ON must settle with exactly the chosen server on.
#include "../src/screensharing.h"
#include <cstdio>

static int failures = 0, checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    if (!ok) { ++failures; std::printf("FAIL %s\n", what); }
}
using namespace GlassScreenSharing;

int main() {
    const Unit absent{false, false, false};
    const Unit off{true, false, false};
    const Unit running{true, true, true};
    const Unit enabledStopped{true, false, true};
    const Unit runningNotEnabled{true, true, false};

    // The defect: gnome installed+off, fallback still running.
    State s = combine(off, running);
    check(s.known && s.on && s.fallbackOn && !s.gnomeOn,
          "fallback running reads ON, not masked OFF");
    // Fallback enabled but stopped resurrects at sign-in.
    s = combine(off, enabledStopped);
    check(s.known && s.on, "fallback enabled-stopped reads ON");
    // Symmetric: gnome running, fallback off/absent.
    s = combine(running, off);
    check(s.known && s.on && s.gnomeOn && !s.fallbackOn,
          "gnome running reads ON");
    s = combine(enabledStopped, absent);
    check(s.known && s.on, "gnome enabled-stopped reads ON");
    s = combine(runningNotEnabled, absent);
    check(s.known && s.on, "gnome running-not-enabled reads ON");
    // Both off / one absent = known OFF; neither present =
    // unknown, never a guessed OFF.
    s = combine(off, off);
    check(s.known && !s.on, "both off is known OFF");
    s = combine(off, absent);
    check(s.known && !s.on, "gnome off, fallback absent OFF");
    s = combine(absent, off);
    check(s.known && !s.on, "gnome absent, fallback off OFF");
    s = combine(absent, absent);
    check(!s.known && !s.on, "neither present is unknown");

    // Settle rules.
    check(settleOk(combine(off, off), false, true),
          "OFF settles when both off");
    check(!settleOk(combine(off, running), false, true),
          "OFF never settles with fallback running");
    check(!settleOk(combine(off, enabledStopped), false, true),
          "OFF never settles with fallback enabled");
    check(!settleOk(combine(running, off), false, true),
          "OFF never settles with gnome running");
    check(!settleOk(combine(absent, absent), false, true),
          "OFF never settles unknown");
    check(settleOk(combine(running, off), true, true),
          "ON via gnome settles gnome-only");
    check(!settleOk(combine(running, running), true, true),
          "ON via gnome never settles with fallback also on");
    check(!settleOk(combine(off, running), true, true),
          "ON via gnome never settles on fallback alone");
    check(settleOk(combine(absent, running), true, false),
          "ON via fallback settles fallback-only");
    check(!settleOk(combine(running, running), true, false),
          "ON via fallback never settles with gnome also on");

    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
