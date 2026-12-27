#pragma once
// Security batch1085: Bluetooth file receiving (the obex
// user service) was a runtime-only toggle on BOTH surfaces
// that control it -- Settings "Bluetooth sharing"
// (setBluetoothSharing) and "Receive From" (setReceiveFrom,
// No One / Contacts Only / Everyone for 10 Minutes). Both
// ran bare `systemctl --user start|stop obex` and the
// readback looked at is-active alone, so an obex enabled
// for sign-in but stopped now read OFF / No One yet came
// back at next sign-in -- file receiving resurrecting after
// the user turned it off (every other sharing toggle --
// file/media/screen/remote-management -- already uses
// enable/disable --now). The toggles must cover both
// dimensions: running now AND enabled at sign-in. Pure
// helpers so the semantics are testable without a live
// obex (tests/bluetoothsharing-test.cpp).
#include <QString>
#include <QStringList>

namespace GlassBluetoothSharing {

struct State {
    bool known = false;
    bool running = false;     // is-active == active
    bool bootEnabled = false; // is-enabled == enabled
    // Receiving now or at next sign-in either way reads ON;
    // OFF / No One must mean neither.
    bool on() const { return running || bootEnabled; }
};

inline State parse(const QString& activeWord,
                   const QString& enabledWord) {
    State s;
    const QString a = activeWord.trimmed();
    const QString e = enabledWord.trimmed();
    const bool activeKnown = a == QStringLiteral("active")
        || a == QStringLiteral("inactive")
        || a == QStringLiteral("failed")
        || a == QStringLiteral("activating")
        || a == QStringLiteral("deactivating");
    // Words systemctl is-enabled can print for a real unit;
    // anything else (empty, error text) is unknown, never a
    // guessed off.
    const bool enabledKnown = e == QStringLiteral("enabled")
        || e == QStringLiteral("enabled-runtime")
        || e == QStringLiteral("disabled")
        || e == QStringLiteral("masked")
        || e == QStringLiteral("masked-runtime")
        || e == QStringLiteral("static")
        || e == QStringLiteral("indirect")
        || e == QStringLiteral("linked")
        || e == QStringLiteral("linked-runtime")
        || e == QStringLiteral("alias")
        || e == QStringLiteral("generated")
        || e == QStringLiteral("transient");
    s.known = activeKnown && enabledKnown;
    s.running = a == QStringLiteral("active");
    // Only a persistent enable resurrects obex at sign-in;
    // enabled-runtime/linked-runtime are runtime-only.
    s.bootEnabled = e == QStringLiteral("enabled");
    return s;
}

// A settle passes only when BOTH dimensions agree with the
// requested state: ON = running and sign-in-enabled, OFF =
// neither running nor sign-in-enabled.
inline bool settled(const State& s, bool on) {
    return s.known && s.running == on && s.bootEnabled == on;
}

// Arguments for systemctl (same shape as media sharing):
// --user enable/disable --now, never bare start/stop.
inline QStringList systemctlArgs(bool on) {
    return {QStringLiteral("--user"),
            on ? QStringLiteral("enable")
               : QStringLiteral("disable"),
            QStringLiteral("--now"),
            QStringLiteral("obex")};
}

} // namespace GlassBluetoothSharing
