// Security batch1000: Settings Privacy > Passkeys master.
// Passkeys has no portal table in kPrivacyCaps, so Settings
// enforces OFF against nothing (saved choice only);
// PersonalInputBackend::setAutofillPasskeys never read
// customize/privacy-cap-allow-apps-to-request-app-passkeys,
// so with the master OFF the AutoFill passkeys row still
// wrote security.webauth.webauthn=true into every Firefox
// profile's user.js, re-enabling passkey/security-key
// sign-in for an app the master says may not request it.
// Mode arg selects the scenario; runner gives throwaway HOME.
#include "passkeyprivacy.h"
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
    const bool on = passkeyprivacy::passkeysMasterOn();
    if (mode == QStringLiteral("on") || mode == QStringLiteral("unset")
        || mode == QStringLiteral("shared-on-legacy-off"))
        expect(on, "passkeys allowed (AutoFill may enable WebAuthn)");
    else
        expect(!on, "passkeys refused (master OFF, no WebAuthn enable)");
    std::printf("%d/%d %s\n", total - fails, total,
                fails ? "FAIL" : "ALL PASS");
    return fails ? 1 : 0;
}
