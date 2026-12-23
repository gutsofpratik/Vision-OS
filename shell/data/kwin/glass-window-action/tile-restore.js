// Vision OS one-shot KWin script: Tile > Restore previous size
// fallback. The pre-tile rect lives in the persistent
// glass-tile-manager; without it there is nothing honest to
// restore to beyond un-maximising, so that is all this does.
(function () {
    var w = workspace.activeWindow;
    if (!w || w.specialWindow || w.desktopWindow) return;
    if (w.fullScreen) w.fullScreen = false;
    if (w.maximizeMode && w.maximizeMode !== 0)
        w.setMaximize(false, false);
})();
