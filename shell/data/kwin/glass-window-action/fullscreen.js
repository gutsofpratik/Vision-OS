// Vision OS compat layer, one-shot KWin script: Window > Full
// Screen (toggle) for a foreign app (Linux/Wine/Waydroid/Darling).
// Loaded, run and unloaded per menu click by
// FocusedApp::runKwinWindowAction via org.kde.kwin.Scripting.
(function () {
    var w = workspace.activeWindow;
    if (!w || w.specialWindow || w.desktopWindow) return;
    if (w.fullScreenable !== false) w.fullScreen = !w.fullScreen;
})();
