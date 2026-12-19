// Vision OS compat layer, one-shot KWin script: Window > Zoom
// (toggle maximise, mac grammar) for a foreign app
// (Linux/Wine/Waydroid/Darling). Loaded, run and unloaded per menu
// click by FocusedApp::runKwinWindowAction via
// org.kde.kwin.Scripting.
(function () {
    var w = workspace.activeWindow;
    if (!w || w.specialWindow || w.desktopWindow) return;
    if (w.maximizable === false) return;
    // maximizeMode: 0 restore, 1 vertical, 2 horizontal, 3 full.
    var full = w.maximizeMode === 3;
    w.setMaximize(!full, !full);
})();
