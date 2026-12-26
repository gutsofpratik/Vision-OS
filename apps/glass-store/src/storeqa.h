#pragma once
#include <QGuiApplication>
#include <QString>

// Store QA env hooks (security batch491): GLASS_STORE_VAR_ROOT,
// GLASS_AUTO_UPDATE_STATUS, GLASS_STORE_OFFLINE,
// GLASS_STORE_METERED and GLASS_STORE_PAGE exist for fixtures and
// offscreen screenshot QA. Read directly, a value leaked into the
// session environment (environment.d, autostart, a .desktop
// Environment= line) armed them on every production launch: fake
// family-shared purchases, a forged auto-update status (a real
// failure hidden, or a fake one shown), forced offline/metered
// download blocking, and a preselected Store page. Arm them only
// under the explicit test harness opt-in or the offscreen
// platform (scripts/screenshots.sh); a real Wayland/X11 session
// never reports "offscreen", so production ignores leaked values.
inline bool storeQaHooksArmed() {
    return qEnvironmentVariable("GLASS_STORE_TEST_HARNESS")
               == QStringLiteral("1")
        || QGuiApplication::platformName()
               == QStringLiteral("offscreen");
}
inline QString storeQaEnv(const char* name) {
    return storeQaHooksArmed() ? qEnvironmentVariable(name)
                               : QString();
}
