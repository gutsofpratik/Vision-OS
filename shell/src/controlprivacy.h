#pragma once
#include "glasswallpaper.h"
#include <QSettings>
#include <QString>
#include <QVariant>

// Security batch995: Settings Privacy > Accessibility (control)
// master switch ("Allow apps to request Accessibility
// (control)"). It has no portal table in kPrivacyCaps, so
// Settings enforces OFF against nothing (saved choice only);
// the shell -- whose Voice Control is the one native surface
// that controls the computer (lock, Wi-Fi/Bluetooth, volume,
// brightness, spaces, launching apps from a transcript) --
// never read the master, so with it OFF Voice Control still
// opened the microphone and executed those commands. Mirror
// Settings' privacyMasterOn() exactly: shared store first,
// legacy Settings-local copy second, default on. The slug
// keeps its trailing hyphen ("Accessibility (control)" ->
// "accessibility-control-"), so the key ends in '-'. Plain
// dictation (typing what you say) is not control and stays
// gated only by its own Keyboard row.
namespace controlprivacy {

inline bool accessibilityControlMasterOn() {
    const QVariant v = GlassWallpaper::sharedGet(
        QStringLiteral(
            "customize/privacy-cap-allow-apps-to-request-app-"
            "accessibility-control-"),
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
                       "accessibility-control-"),
        true).toBool();
}

} // namespace controlprivacy
