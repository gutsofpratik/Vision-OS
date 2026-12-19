// Vision OS menu-bar compatibility layer: focus reporter.
// Wayland clients cannot see other apps' windows; the compositor can.
// On every activation -- and on caption / fullscreen / minimized
// changes of the ACTIVE window -- tell the shell menu bar which app
// is focused so its titles/menus switch like macOS, the window
// title stays live (browser tabs, document names), and the Window
// menu knows the real fullscreen/minimized state. Enable in kwinrc:
//   [Plugins] glass-focus-reporterEnabled=true
// and install this package to share/kwin/scripts/glass-focus-reporter.
//
// SetFocusedWindow(caption, resourceClass, resourceName, pid,
//                  fullScreen, minimized): the last two args are the
// deepened form. The shell keeps the original 4-arg slot, so an
// older reporter still works against a newer shell (D-Bus tells the
// overloads apart by signature); this reporter and the shell ship
// in the same glass-shell package, so they upgrade together.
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
             window.resourceName || "", window.pid || 0,
             !!window.fullScreen, !!window.minimized);
}

// Per-window hooks: caption/fullscreen/minimized only matter for
// the window the menu bar is currently describing, so a background
// window retitling itself (chat badge, download progress) must not
// steal the menu bar. Activation remains the only focus signal.
var hooked = [];
function hookWindow(window) {
    if (!window || hooked.indexOf(window) !== -1)
        return;
    hooked.push(window);
    function reportIfActive() {
        if (workspace.activeWindow === window)
            report(window);
    }
    // Guard each signal: special/layer windows and older KWin
    // builds may not expose all of them, and one missing signal
    // must not kill the whole script.
    if (window.captionChanged)
        window.captionChanged.connect(reportIfActive);
    if (window.fullScreenChanged)
        window.fullScreenChanged.connect(reportIfActive);
    if (window.minimizedChanged)
        window.minimizedChanged.connect(reportIfActive);
}

workspace.windowActivated.connect(report);
if (workspace.windowAdded) {
    workspace.windowAdded.connect(function (window) {
        hookWindow(window);
        // A window can open already-active without a separate
        // activation (or with its caption set only after adding);
        // captionChanged above covers the late-caption case.
        if (workspace.activeWindow === window)
            report(window);
    });
}
// Closing the active window does not always activate another one
// (e.g. it was the only window): re-report whatever is active now.
if (workspace.windowRemoved) {
    workspace.windowRemoved.connect(function (window) {
        var i = hooked.indexOf(window);
        if (i !== -1)
            hooked.splice(i, 1);
        report(workspace.activeWindow);
    });
}
// Windows that already exist when the script (re)loads get the
// same hooks as newly added ones, or their caption/state changes
// would never reach the menu bar until they are reopened.
var existing = workspace.windows
    || (workspace.windowList ? workspace.windowList() : []);
for (var i = 0; i < existing.length; ++i)
    hookWindow(existing[i]);
report(workspace.activeWindow);
