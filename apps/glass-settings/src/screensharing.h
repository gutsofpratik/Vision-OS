// batch1090: Screen Sharing dual-server state.
//
// Two servers can serve the one Screen Sharing toggle:
// gnome-remote-desktop.service when installed, else the
// Vision wayvnc fallback glass-screen-sharing.service.
// The old read consulted the fallback ONLY when the gnome
// unit was absent, and the old setter touched only one of
// them, so a fallback enabled before gnome-remote-desktop
// was installed (or by an update adding it) kept running /
// returning at sign-in while the toggle read OFF, and
// turning the toggle OFF disabled only the gnome unit,
// leaving the fallback exposed. One toggle must cover
// both servers: ON means either server runs now or returns
// at sign-in, OFF settles only when neither does, and ON
// settles with exactly the chosen server on.
#pragma once

namespace GlassScreenSharing {

struct Unit {
    bool known = false;   // unit present (loaded/masked/enabled)
    bool active = false;  // running now
    bool enabled = false; // returns at sign-in
    bool on() const { return active || enabled; }
};

struct State {
    bool known = false; // at least one server present
    bool on = false;    // either server on
    bool gnomeOn = false;
    bool fallbackOn = false;
};

inline State combine(const Unit& gnome, const Unit& fallback) {
    State s;
    s.known = gnome.known || fallback.known;
    s.gnomeOn = gnome.on();
    s.fallbackOn = fallback.on();
    s.on = s.gnomeOn || s.fallbackOn;
    return s;
}

// OFF settles only when known and neither server is on.
// ON settles only when exactly the chosen server is on --
// the other one still running is a second exposed server
// behind one toggle, never a clean ON.
inline bool settleOk(const State& s, bool on, bool viaGnome) {
    if (!s.known) return false;
    if (!on) return !s.on;
    return viaGnome ? (s.gnomeOn && !s.fallbackOn)
                    : (s.fallbackOn && !s.gnomeOn);
}

} // namespace GlassScreenSharing
