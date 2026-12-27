// Security batch1085: Bluetooth sharing / Receive From (obex
// user service) toggles must cover sign-in enablement, not
// just the running process. Pure-logic harness for
// bluetoothsharing.h; harness is NOT VM proof.
#include "bluetoothsharing.h"
#include <cstdio>

static int checks = 0, failures = 0;
static void check(const char* name, bool ok) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++failures;
}

int main() {
    using namespace GlassBluetoothSharing;
    // Enabled for sign-in but stopped now: file receiving
    // WILL return at next sign-in, so the toggle must read
    // ON (the old is-active-only read said OFF / No One).
    State s = parse(QStringLiteral("inactive"),
                    QStringLiteral("enabled"));
    check("enabled+inactive known", s.known);
    check("enabled+inactive reads on", s.on());
    check("enabled+inactive not settled off", !settled(s, false));
    check("enabled+inactive not settled on", !settled(s, true));
    // Running now but not enabled: receiving now, reads ON,
    // but an ON settle must not pass until sign-in state
    // agrees (ON would vanish at sign-out).
    s = parse(QStringLiteral("active"),
              QStringLiteral("disabled"));
    check("active+disabled reads on", s.known && s.on());
    check("active+disabled not settled on", !settled(s, true));
    check("active+disabled not settled off", !settled(s, false));
    // Fully on / fully off settle.
    s = parse(QStringLiteral("active"),
              QStringLiteral("enabled"));
    check("active+enabled settled on", settled(s, true));
    s = parse(QStringLiteral("inactive"),
              QStringLiteral("disabled"));
    check("inactive+disabled settled off", settled(s, false));
    check("inactive+disabled reads off", s.known && !s.on());
    // Masked is a known off; failed+enabled still returns at
    // next sign-in.
    s = parse(QStringLiteral("inactive"),
              QStringLiteral("masked"));
    check("inactive+masked settled off", settled(s, false));
    s = parse(QStringLiteral("failed"),
              QStringLiteral("enabled"));
    check("failed+enabled reads on, unsettled",
          s.known && s.on() && !settled(s, true)
              && !settled(s, false));
    // Unknown words never guess a state.
    s = parse(QStringLiteral("bogus"),
              QStringLiteral("enabled"));
    check("bogus active unknown", !s.known && !settled(s, true));
    s = parse(QStringLiteral("inactive"),
              QStringLiteral("bogus"));
    check("bogus enabled unknown", !s.known && !settled(s, false));
    s = parse(QString(), QString());
    check("empty unknown", !s.known);
    // Setter argv: --user enable/disable --now (persistent +
    // now), never bare start/stop (runtime only). Both
    // surfaces (Bluetooth sharing, Receive From) use this.
    const QStringList on = systemctlArgs(true);
    check("on argv --user enable --now obex",
          on == QStringList{QStringLiteral("--user"),
                            QStringLiteral("enable"),
                            QStringLiteral("--now"),
                            QStringLiteral("obex")});
    const QStringList off = systemctlArgs(false);
    check("off argv --user disable --now obex",
          off == QStringList{QStringLiteral("--user"),
                             QStringLiteral("disable"),
                             QStringLiteral("--now"),
                             QStringLiteral("obex")});
    check("no start/stop verb",
          !on.contains(QStringLiteral("start"))
              && !off.contains(QStringLiteral("stop")));
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
