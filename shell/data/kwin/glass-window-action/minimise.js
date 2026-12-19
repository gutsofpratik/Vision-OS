// Vision OS compat layer, one-shot KWin script: Window > Minimise
// for a foreign app (Linux/Wine/Waydroid/Darling). Loaded, run and
// unloaded per menu click by FocusedApp::runKwinWindowAction via
// org.kde.kwin.Scripting -- a Wayland shell cannot minimise another
// app's window itself; the compositor can.
(function () {
    var w = workspace.activeWindow;
    if (!w || w.specialWindow || w.desktopWindow) return;
    if (w.minimizable !== false) w.minimized = true;
})();
