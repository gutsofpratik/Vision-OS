#pragma once
#include "glasswallpaper.h"
#include <QSettings>
#include <QString>
#include <QVariant>

// Security batch990: Settings Privacy > Input Monitoring master
// switch ("Allow apps to request Input Monitoring"). Input
// Monitoring has no portal table in kPrivacyCaps, so Settings
// enforces OFF against nothing (saved choice only); the shell --
// the one component that actually monitors input, opening every
// readable /dev/input keyboard to drain global fn/Control/Option
// key events for its fn/dictation/tiling rows -- never read the
// master, so with it OFF the watcher still opened the keyboards
// and read key events system-wide. Mirror Settings'
// privacyMasterOn() exactly: shared store first, legacy
// Settings-local copy second, default on. Normal typing into the
// focused app is unaffected; only the shell's global key watch
// is gated (the idle-autolock activity clock, which reads event
// timestamps only, stays -- locking is a security feature).
namespace inputprivacy {

inline bool inputMonitoringMasterOn() {
    const QVariant v = GlassWallpaper::sharedGet(
        QStringLiteral(
            "customize/privacy-cap-allow-apps-to-request-app-input-monitoring"),
        QVariant());
    if (v.isValid() && !v.toString().isEmpty())
        return v.toBool()
            || v.toString() == QLatin1String("true")
            || v.toString() == QLatin1String("1");
    QSettings legacy(QStringLiteral("GlassOS"),
                     QStringLiteral("glass-settings"));
    return legacy.value(
        QStringLiteral("glass-settings-team1/"
                       "privacy-cap-allow-apps-to-request-app-input-monitoring"),
        true).toBool();
}

} // namespace inputprivacy
