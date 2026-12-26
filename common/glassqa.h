#pragma once
// Dev/QA env hooks (security batch481): GLASS_SCREENSHOT,
// GLASS_SHOT_STEP/DISK, GLASS_QA_FOCUSED exist for offscreen
// screenshot QA (scripts/screenshots.sh sets
// QT_QPA_PLATFORM=offscreen). They used to arm on ANY platform
// whenever the variable was present, so a value leaked into the
// session environment (environment.d, an autostart entry, a
// .desktop Environment= line) made every production launch --
// shell incl. lock surfaces, Passwords, Installer, portal --
// force-show its windows, grab them to an env-named path
// (following symlinks), and exit ~1s after start; the installer
// hooks preselected a step + target disk, and GLASS_QA_FOCUSED
// spoofed the shell's focused app/menus. QA hooks now arm only
// on the offscreen platform, which a real Wayland/X11 session
// never reports; leaked env in production is inert.
#include <QGuiApplication>
#include <QString>

inline bool glassQaHooksArmed() {
    return QGuiApplication::platformName()
        == QStringLiteral("offscreen");
}
inline bool glassScreenshotHookArmed() {
    return glassQaHooksArmed()
        && !qgetenv("GLASS_SCREENSHOT").isEmpty();
}
