#pragma once
#include "glasswallpaper.h"
#include <QSettings>
#include <QString>
#include <QVariant>

// Security batch1010: Settings Privacy > Full Disk Access
// master switch ("Allow apps to request Full Disk
// Access"). It has no portal table in kPrivacyCaps, so
// Settings enforces OFF against nothing (saved choice
// only); Store's Permissions sheet never read the master,
// so with it OFF setPermission still granted an installed
// Flatpak app --filesystem=host ("Whole host filesystem --
// every file on this computer") or --filesystem=home
// ("Your home folder") via flatpak override -- exactly
// the full-disk grant the master governs. Mirror
// Settings' privacyMasterOn() exactly: shared store
// first, legacy Settings-local copy second, default on.
// Revoking host/home stays allowed while the master is
// off; only granting is gated. Other permission doors
// are not Full Disk Access and are not gated here.
namespace fulldiskprivacy {

inline bool fullDiskAccessMasterOn() {
    const QVariant v = GlassWallpaper::sharedGet(
        QStringLiteral(
            "customize/privacy-cap-allow-apps-to-request-app-"
            "full-disk-access"),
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
                       "full-disk-access"),
        true).toBool();
}

inline bool isFullDiskGrant(const QString& key, bool on) {
    return on && (key == QLatin1String("host")
                  || key == QLatin1String("home"));
}

} // namespace fulldiskprivacy
