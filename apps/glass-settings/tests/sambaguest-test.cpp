// Security batch1071: the generated vision-guest.conf must
// enable per-share guest access only. `guest ok = yes` inside
// [global] is Samba's default for every share, so it made
// authenticated-only shares (and [homes]/[printers])
// guest-reachable from the LAN. Run via
// tests/run-sambaguest-test.sh.
#include "sambaguest.h"
#include <QCoreApplication>
#include <cstdio>

static int failures = 0;
static int checks = 0;
static void check(bool ok, const char* what) {
    ++checks;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
    if (!ok) ++failures;
}

int main(int argc, char* argv[]) {
    QCoreApplication app(argc, argv);
    const QString c = GlassSambaGuest::guestConfContent();
    check(c.contains(QStringLiteral("[global]")),
          "global section present");
    check(c.contains(QStringLiteral("map to guest = Bad User")),
          "unknown users map to guest account");
    check(c.contains(
              QStringLiteral("usershare allow guests = yes")),
          "usershares may opt in to guest access");
    check(!c.contains(QStringLiteral("guest ok = yes")),
          "no blanket guest ok defaulting every share");
    check(!c.contains(QStringLiteral("guest ok=yes")),
          "no blanket guest ok (tight spelling)");
    check(c.count(QStringLiteral("\n[")) == 1,
          "only the [global] section is generated");
    std::printf("%d checks, %d failures\n", checks, failures);
    return failures ? 1 : 0;
}
