// Vision OS menu-bar compatibility layer: focus reporter.
// Wayland clients cannot see other apps' windows; the compositor can.
// On every activation, tell the shell menu bar which app is focused so
// its titles/menus switch like macOS. Enable in kwinrc:
//   [Plugins] glass-focus-reporterEnabled=true
// and install this package to share/kwin/scripts/glass-focus-reporter.
function report(window) {
    if (!window) return;
    callDBus("org.glassos.ShellMenu", "/org/glassos/ShellMenu",
             "org.glassos.ShellMenu", "SetFocusedWindow",
             window.caption || "", window.resourceClass || "",
             window.resourceName || "", window.pid || 0);
}
workspace.windowActivated.connect(report);
report(workspace.activeWindow);
