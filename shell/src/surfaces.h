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
    if (name == u"wallpaper" || name == u"banners"
        || name == u"stage")
        // Never take keys. Stage cells are click targets;
        // Accessible press + dwell are their non-pointer routes,
        // so a click must not steal focus from the app.
        return KeyboardMode::None;
    if (name == u"lock" || name == u"welcome"
        || name == u"systemdialog")
        // Welcome: first-run hello owns keys until Get
        // Started / skip, like the lock owns them until auth.
        // SystemDialog: modal power alert owns keys (Esc
        // cancels, Return confirms) until answered.
        return KeyboardMode::Exclusive;
    if (name == u"menubar" || name == u"dock")
        return menuOpen ? KeyboardMode::OnDemand : KeyboardMode::None;
    // search, launcher, notifications, widgets, controlcentre,
    // accessibility, and any future panel: focus on interaction.
    return KeyboardMode::OnDemand;
}

} // namespace ShellSurfaces
