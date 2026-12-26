// Security batch1005: Settings Privacy > Automation master.
// Automation has no portal table in kPrivacyCaps, so Settings
// enforces OFF against nothing (saved choice only);
// SettingsBackend::addLoginItem / setLoginItemEnabled(true)
// never read customize/privacy-cap-allow-apps-to-request-app-
// automation, so with the master OFF a login item could still
// be added/enabled -- an app set to run at every login without
// being opened by hand, exactly what Automation governs (its
// own summary counts login items). Mode arg = scenario.
#include "automationprivacy.h"
#include <QCoreApplication>
#include <cstdio>
static int fails = 0, total = 0;
static void expect(bool ok, const char* what) {
    ++total; if (!ok) ++fails;
    std::printf("%s %s\n", ok ? "PASS" : "FAIL", what);
}
int main(int argc, char** argv) {
    QCoreApplication app(argc, argv);
    const QString mode = argc > 1 ? QString::fromLatin1(argv[1]) : QString();
    const bool on = automationprivacy::automationMasterOn();
    if (mode == QStringLiteral("on") || mode == QStringLiteral("unset")
        || mode == QStringLiteral("shared-on-legacy-off"))
        expect(on, "automation allowed (login item may be enabled)");
    else
        expect(!on, "automation refused (master OFF, no login enable)");
    std::printf("%d/%d %s\n", total - fails, total,
                fails ? "FAIL" : "ALL PASS");
    return fails ? 1 : 0;
}
