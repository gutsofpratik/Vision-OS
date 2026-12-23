// Vision OS one-shot KWin script: Tile > Bottom-right quarter fallback, used
// only when the persistent glass-tile-manager script is not
// loaded (its kglobalaccel action did not answer). Same
// prototype geometry as the manager; no pre-tile memory here
// (that is exactly what the persistent script adds).
(function () {
    var w = workspace.activeWindow;
    if (!w || w.specialWindow || w.desktopWindow || w.minimized) return;
    if (w.moveable === false || w.resizeable === false) return;
    var zone = "br";
    var cur = w.frameGeometry;
    if (w.fullScreen) w.fullScreen = false;
    if (w.maximizeMode && w.maximizeMode !== 0) w.setMaximize(false, false);
    var area = workspace.clientArea(KWin.MaximizeArea, w);
    var left = area.x + 8, top = area.y + 8;
    var W = area.width - 16, H = area.height - 16, r = null;
    if (zone === "left") r = {x:left,y:top,width:W/2-4,height:H};
    else if (zone === "right") r = {x:left+W/2+4,y:top,width:W/2-4,height:H};
    else if (zone === "third-l") r = {x:left,y:top,width:W/3-5,height:H};
    else if (zone === "third-c") r = {x:left+W/3+3,y:top,width:W/3-6,height:H};
    else if (zone === "third-r") r = {x:left+2*W/3+5,y:top,width:W/3-5,height:H};
    else if (zone === "tl") r = {x:left,y:top,width:W/2-4,height:H/2-4};
    else if (zone === "tr") r = {x:left+W/2+4,y:top,width:W/2-4,height:H/2-4};
    else if (zone === "bl") r = {x:left,y:top+H/2+4,width:W/2-4,height:H/2-4};
    else if (zone === "br") r = {x:left+W/2+4,y:top+H/2+4,width:W/2-4,height:H/2-4};
    else if (zone === "fill") r = {x:left,y:top,width:W,height:H};
    else if (zone === "center") {
        var cw = Math.min(cur.width, W), ch = Math.min(cur.height, H);
        r = {x:left+(W-cw)/2,y:top+(H-ch)/2,width:cw,height:ch};
    }
    if (r) w.frameGeometry = {x:Math.round(r.x),y:Math.round(r.y),
        width:Math.round(r.width),height:Math.round(r.height)};
})();
