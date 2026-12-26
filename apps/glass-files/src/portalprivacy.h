#pragma once
#include "glasswallpaper.h"
#include <QSettings>
#include <QString>
#include <QVariant>

// Security batch985: Settings Privacy > Files and Folders master
// switch ("Allow apps to request Files and Folders"). Its portal
// table (documents/documents in kPrivacyCaps) only lets Settings
// deny recorded flatpak apps in the permission ledger; the native
// file-chooser portal backend -- the surface every foreign app's
// Open/Save request actually arrives on -- never read the master,
// so with it OFF an app could still raise the picker and receive
// file URIs (the document-portal grant) from the user's pick.
// Mirror Settings' privacyMasterOn() exactly: shared store first,
// legacy Settings-local copy second, default on. The user's own
// Files app is not gated; only app requests through the portal.
namespace portalprivacy {

inline bool filesAndFoldersMasterOn() {
    const QVariant v = GlassWallpaper::sharedGet(
        QStringLiteral(
            "customize/privacy-cap-allow-apps-to-request-app-files-and-folders"),
        QVariant());
    if (v.isValid() && !v.toString().isEmpty())
        return v.toBool()
            || v.toString() == QLatin1String("true")
            || v.toString() == QLatin1String("1");
    QSettings legacy(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-settings"));
    return legacy.value(
        QStringLiteral("glass-settings-team1/"
                       "privacy-cap-allow-apps-to-request-app-files-and-folders"),
        true).toBool();
}

} // namespace portalprivacy
