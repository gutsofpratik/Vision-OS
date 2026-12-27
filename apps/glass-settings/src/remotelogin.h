#pragma once
// Security batch1080: Settings "Remote login" (sshd) was a
// runtime-only toggle. setSshActive ran bare
// `systemctl start|stop sshd` and the readback looked at
// is-active alone, so an sshd enabled at boot but stopped now
// read OFF in Settings yet came back after reboot -- remote
// login resurrecting after the user turned it off (every
// other sharing toggle already uses enable/disable --now).
// The toggle must cover both dimensions: running now AND
// enabled at boot. Pure helpers so the semantics are testable
// without root or a live sshd (tests/remotelogin-test.cpp).
#include <QString>
#include <QStringList>

namespace GlassRemoteLogin {

struct State {
    bool known = false;
    bool running = false;     // is-active == active
    bool bootEnabled = false; // is-enabled == enabled
    // Exposed now or at next boot either way reads ON; OFF
    // must mean neither.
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
    // Only a persistent enable resurrects sshd at boot;
    // enabled-runtime/linked-runtime are runtime-only.
    s.bootEnabled = e == QStringLiteral("enabled");
    return s;
}

// A settle passes only when BOTH dimensions agree with the
// requested state: ON = running and boot-enabled, OFF =
// neither running nor boot-enabled.
inline bool settled(const State& s, bool on) {
    return s.known && s.running == on && s.bootEnabled == on;
}

// Arguments for pkexec (same shape as file sharing / remote
// management): enable/disable --now, never bare start/stop.
inline QStringList pkexecArgs(bool on) {
    return {QStringLiteral("systemctl"),
            on ? QStringLiteral("enable")
               : QStringLiteral("disable"),
            QStringLiteral("--now"),
            QStringLiteral("sshd")};
}

} // namespace GlassRemoteLogin
