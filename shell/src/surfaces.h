#pragma once
#include <QStringView>
// Keyboard-interactivity policy for the shell's layer-shell
// surfaces, kept pure so the consumer harness can pin it.
//
// Menu bar and Dock are the subtle pair: their QML implements a
// full menu keyboard flow (arrows / Return / Escape), but the
// surfaces were configured KeyboardInteractivityNone, so in a
// real layer-shell session they could never receive a key and
// that flow was dead -- Escape did not even close an open menu.
// Permanently OnDemand is wrong too: clicking a title would
// steal keyboard focus from the app and keep it after the menu
// closed, so typing went nowhere until the user clicked back.
// So both are None while idle (focus stays with the app, as
// before) and OnDemand only while a menu / context menu is
// open; main.cpp flips the mode on the QML state change and
// requests activation, and closing returns the surface to
// None so the compositor hands focus back.
namespace ShellSurfaces {
enum class KeyboardMode { None, OnDemand, Exclusive };

inline KeyboardMode keyboardModeFor(QStringView name, bool menuOpen) {
    if (name == u"wallpaper" || name == u"banners")
        return KeyboardMode::None;
    if (name == u"lock" || name == u"welcome"
        || name == u"systemdialog")
        // Welcome: first-run hello owns keys until Get
        // Started / skip, like the lock owns them until auth.
        // SystemDialog: modal power alert owns keys (Esc
        // cancels, Return confirms) until answered.
        return KeyboardMode::Exclusive;
    // Stage (batch732 F3/F4): None while idle so clicks
    // never steal keys; OnDemand only while its context
    // menu / keyboard ring holds focus (keyboardHold),
    // same flip as menubar/dock menus.
    if (name == u"menubar" || name == u"dock" || name == u"stage")
        return menuOpen ? KeyboardMode::OnDemand : KeyboardMode::None;
    // Panels (search, launcher, notifications, widgets,
    // controlcentre, accessibility): Exclusive while open,
    // OnDemand while closed. Gen741 gate: OnDemand +
    // requestActivate from the menu-bar click never gave
    // CC/Spotlight keyboard focus -- Escape (WindowShortcut,
    // needs an active window) did nothing in 3/3 tests and
    // desktop-click dismiss never fired because a panel
    // that never activated produces no deactivation
    // transition for Main.qml's outside-close. Exclusive
    // is the layer-shell guarantee that the open panel
    // owns keys (macOS panel grammar); closing flips back
    // to OnDemand so focus returns to the app. main.cpp
    // watches each panel's openChanged and flips the mode
    // (menuOpen carries the panel open state here).
    return menuOpen ? KeyboardMode::Exclusive
                    : KeyboardMode::OnDemand;
}

} // namespace ShellSurfaces
