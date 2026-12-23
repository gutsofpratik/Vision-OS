// Vision OS one-shot KWin script: Tile > Pair with previous app
// fallback (glass-tile-manager not loaded). Active window left,
// next normal window right, prototype geometry.
(function () {
    var w = workspace.activeWindow;
    if (!w || w.specialWindow || w.desktopWindow) return;
    var wins = workspace.windows || [], other = null;
    for (var i = 0; i < wins.length; ++i)
        if (wins[i] !== w && !wins[i].specialWindow
                && !wins[i].desktopWindow && !wins[i].minimized) {
            other = wins[i]; break;
        }
    function tile(win, right) {
        if (win.fullScreen) win.fullScreen = false;
        if (win.maximizeMode && win.maximizeMode !== 0)
            win.setMaximize(false, false);
        var area = workspace.clientArea(KWin.MaximizeArea, win);
        var W = area.width - 16;
        win.frameGeometry = {
            x: Math.round(area.x + 8 + (right ? W / 2 + 4 : 0)),
            y: area.y + 8, width: Math.round(W / 2 - 4),
            height: area.height - 16 };
    }
    tile(w, false);
    if (other) tile(other, true);
    workspace.activeWindow = w;
})();
