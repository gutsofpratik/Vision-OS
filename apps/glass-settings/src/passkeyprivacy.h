#pragma once
#include "glasswallpaper.h"
#include <QSettings>
#include <QString>
#include <QVariant>

// Security batch1000: Settings Privacy > Passkeys master
// switch ("Allow apps to request Passkeys"). It has no
// portal table in kPrivacyCaps, so Settings enforces OFF
// against nothing (saved choice only); the AutoFill
// passkeys row -- the one native surface that switches
// passkey sign-in on, by writing security.webauth.webauthn
// into every Firefox profile's user.js -- never read the
// master, so with it OFF that row still re-enabled
// WebAuthn (passkeys and security keys) in Firefox.
// Mirror Settings' privacyMasterOn() exactly: shared store
// first, legacy Settings-local copy second, default on.
// Turning passkeys OFF stays allowed while the master is
// off; only enabling is gated.
namespace passkeyprivacy {

inline bool passkeysMasterOn() {
    const QVariant v = GlassWallpaper::sharedGet(
        QStringLiteral(
            "customize/privacy-cap-allow-apps-to-request-app-"
            "passkeys"),
        QVariant());
    if (v.isValid() && !v.toString().isEmpty())
        return v.toBool()
            || v.toString() == QLatin1String("true")
            || v.toString() == QLatin1String("1");
    QSettings legacy(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-settings"));
    return legacy.value(
        QStringLiteral("glass-settings-team1/"
                       "privacy-cap-allow-apps-to-request-app-"
                       "passkeys"),
        true).toBool();
}

} // namespace passkeyprivacy
