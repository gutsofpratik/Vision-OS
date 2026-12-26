// Security batch995: Settings Privacy > Accessibility (control)
// master. It has no portal table in kPrivacyCaps, so Settings
// enforces OFF against nothing (saved choice only); the shell
// never read customize/privacy-cap-allow-apps-to-request-app-
// accessibility-control- (trailing hyphen: the slug keeps it),
// so with the master OFF Voice Control still opened the mic and
// runVoiceCommand still locked the screen, toggled Wi-Fi/
// Bluetooth, changed volume/brightness and launched apps.
// Mode arg selects the scenario; runner gives throwaway HOME.
#include "controlprivacy.h"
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
    const bool on = controlprivacy::accessibilityControlMasterOn();
    if (mode == QStringLiteral("on") || mode == QStringLiteral("unset")
        || mode == QStringLiteral("shared-on-legacy-off"))
        expect(on, "accessibility control allowed (voice commands may run)");
    else
        expect(!on, "accessibility control refused (master OFF, no control)");
    std::printf("%d/%d %s\n", total - fails, total,
                fails ? "FAIL" : "ALL PASS");
    return fails ? 1 : 0;
}
