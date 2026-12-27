// Security batch1080: Remote Login (sshd) toggle must cover
// boot enablement, not just the running process. Pure-logic
// harness for remotelogin.h; harness is NOT VM proof.
#include "remotelogin.h"
#include <cstdio>

static int checks = 0, failures = 0;
static void check(const char* name, bool ok) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", name);
    if (!ok) ++failures;
}

int main() {
    using namespace GlassRemoteLogin;
    // Enabled at boot but stopped now: remote login WILL be
    // exposed after reboot, so the toggle must read ON (the
    // old is-active-only read said OFF).
    State s = parse(QStringLiteral("inactive"),
                    QStringLiteral("enabled"));
    check("enabled+inactive known", s.known);
    check("enabled+inactive reads on", s.on());
    check("enabled+inactive not settled off", !settled(s, false));
    check("enabled+inactive not settled on", !settled(s, true));
    // Running now but not enabled: exposed now, reads ON, but
    // an ON settle must not pass until boot state agrees.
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
    // Masked is a known off (cannot start at boot or now via
    // enable); failed+enabled still resurrects at boot.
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
    // Setter argv: enable/disable --now (persistent + now),
    // never bare start/stop (runtime only).
    const QStringList on = pkexecArgs(true);
    check("on argv enable --now sshd",
          on == QStringList{QStringLiteral("systemctl"),
                            QStringLiteral("enable"),
                            QStringLiteral("--now"),
                            QStringLiteral("sshd")});
    const QStringList off = pkexecArgs(false);
    check("off argv disable --now sshd",
          off == QStringList{QStringLiteral("systemctl"),
                             QStringLiteral("disable"),
                             QStringLiteral("--now"),
                             QStringLiteral("sshd")});
    check("no start/stop verb",
          !on.contains(QStringLiteral("start"))
              && !off.contains(QStringLiteral("stop")));
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
