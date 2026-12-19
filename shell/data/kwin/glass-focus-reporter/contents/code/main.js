// Vision OS menu-bar compatibility layer: focus reporter.
// Wayland clients cannot see other apps' windows; the compositor can.
// On every activation, tell the shell menu bar which app is focused so
// its titles/menus switch like macOS. Enable in kwinrc:
//   [Plugins] glass-focus-reporterEnabled=true
// and install this package to share/kwin/scripts/glass-focus-reporter.
function report(window) {
    if (!window) {
        // Last window closed / desktop focused: clear, or the menu
        // bar keeps the closed app's name and menus forever.
        callDBus("org.glassos.ShellMenu", "/org/glassos/ShellMenu",
                 "org.glassos.ShellMenu", "ClearFocusedWindow");
        return;
    }
    callDBus("org.glassos.ShellMenu", "/org/glassos/ShellMenu",
             "org.glassos.ShellMenu", "SetFocusedWindow",
             window.caption || "", window.resourceClass || "",
             window.resourceName || "", window.pid || 0);
}
workspace.windowActivated.connect(report);
// Closing the active window does not always activate another one
// (e.g. it was the only window): re-report whatever is active now.
if (workspace.windowRemoved) {
    workspace.windowRemoved.connect(function () {
        report(workspace.activeWindow);
    });
}
report(workspace.activeWindow);
