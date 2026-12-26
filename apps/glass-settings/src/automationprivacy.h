#pragma once
#include "glasswallpaper.h"
#include <QSettings>
#include <QString>
#include <QVariant>

// Security batch1005: Settings Privacy > Automation master
// switch ("Allow apps to request Automation"). It has no
// portal table in kPrivacyCaps, so Settings enforces OFF
// against nothing (saved choice only); login items -- apps
// set to run at every login without being opened by hand,
// counted in Automation's own summary -- never read the
// master, so with it OFF addLoginItem /
// setLoginItemEnabled(true) still wrote an enabled
// ~/.config/autostart entry. Mirror Settings'
// privacyMasterOn() exactly: shared store first, legacy
// Settings-local copy second, default on. Disabling or
// removing a login item stays allowed while the master is
// off; only adding/enabling is gated.
namespace automationprivacy {

inline bool automationMasterOn() {
    const QVariant v = GlassWallpaper::sharedGet(
        QStringLiteral(
            "customize/privacy-cap-allow-apps-to-request-app-"
            "automation"),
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
                       "automation"),
        true).toBool();
}

} // namespace automationprivacy
