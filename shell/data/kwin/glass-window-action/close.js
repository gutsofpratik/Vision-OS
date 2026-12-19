// Vision OS compat layer, one-shot KWin script: Close Window for a
// foreign app (Linux/Wine/Waydroid/Darling). Loaded, run and
// unloaded per menu click by FocusedApp::runKwinWindowAction via
// org.kde.kwin.Scripting. closeWindow() asks the app to close, so
// unsaved-work prompts still belong to the app.
(function () {
    var w = workspace.activeWindow;
    if (!w || w.specialWindow || w.desktopWindow) return;
    if (w.closeable !== false) w.closeWindow();
})();
