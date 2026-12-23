// Vision OS window tiling (Pratik Dec 23 2026: the prototype's
// align-left/right icon must exist on real windows). Persistent
// KWin script: a Wayland client cannot place its own window, so
// the compositor owns tile geometry for first-party AND foreign
// windows alike. Grammar is the prototype's exactly
// (glass-os-prototype App.tsx tileRect/tileSubmenu):
//   zones left/right halves, left/centre/right thirds, four
//   quarters, Fill, Centre; 8px inset from the work area, 8px
//   gaps; Pair with previous app; Restore previous size
//   (disabled until tiled); checkmark on the current zone;
//   Ctrl+Alt+Left/Right/Up shortcuts; drag-to-edge accent
//   preview with a label pill, committed on release.
// Work area = workspace.clientArea(KWin.MaximizeArea, w): the
// menu bar and Dock reserve layer-shell exclusive zones, so the
// area already excludes them (prototype top=36 / bottom=vh-96
// is that same reservation in web coordinates). The 8px inset
// then applies on every side, prototype left/right=8.
// State (pre-tile rect + zone) lives here per window; the shell
// menu bar is told the active window's zone/has-previous via
// org.glassos.ShellMenu.SetTileState so its Window > Tile
// submenu checkmark + Restore enablement are real, and the
// drag preview rect via SetTilePreview for the wallpaper-layer
// accent overlay. Menu/button clicks reach us as kglobalaccel
// invokeShortcut("glass-tile-<zone>") from the shell -- the
// same actions the keyboard shortcuts fire, one code path.
// Enable in kwinrc: [Plugins] glass-tile-managerEnabled=true
// and install to share/kwin/scripts/glass-tile-manager.

var LABELS = {
    "left": "Left half", "right": "Right half",
    "third-l": "Left third", "third-c": "Centre third",
    "third-r": "Right third",
    "tl": "Top-left quarter", "tr": "Top-right quarter",
    "bl": "Bottom-left quarter", "br": "Bottom-right quarter",
    "fill": "Fill", "center": "Centre"
};
var ZONES = ["left", "right", "third-l", "third-c", "third-r",
             "tl", "tr", "bl", "br", "fill", "center"];

// internalId -> {prev:{x,y,width,height}, zone, rect}
var state = {};
var hooked = [];

function keyOf(w) {
    return w && w.internalId ? String(w.internalId) : "";
}
function rectOf(w) {
    var g = w.frameGeometry;
    return { x: g.x, y: g.y, width: g.width, height: g.height };
}
function sameRect(a, b) {
    return a && b && Math.abs(a.x - b.x) <= 2
        && Math.abs(a.y - b.y) <= 2
        && Math.abs(a.width - b.width) <= 2
        && Math.abs(a.height - b.height) <= 2;
}
// Prototype tileRect, work-area relative: left/top inset 8,
// W/H span the inset area, halves W/2-4 (8px centre gap),
// thirds W/3-5/-6, quarters H/2-4, Fill the whole inset area,
// Centre keeps the current size (capped to the area) centred.
function tileRect(zone, area, cur) {
    var left = area.x + 8, top = area.y + 8;
    var W = area.width - 16, H = area.height - 16;
    switch (zone) {
    case "left":    return { x: left, y: top, width: W / 2 - 4, height: H };
    case "right":   return { x: left + W / 2 + 4, y: top, width: W / 2 - 4, height: H };
    case "third-l": return { x: left, y: top, width: W / 3 - 5, height: H };
    case "third-c": return { x: left + W / 3 + 3, y: top, width: W / 3 - 6, height: H };
    case "third-r": return { x: left + (2 * W) / 3 + 5, y: top, width: W / 3 - 5, height: H };
    case "tl": return { x: left, y: top, width: W / 2 - 4, height: H / 2 - 4 };
    case "tr": return { x: left + W / 2 + 4, y: top, width: W / 2 - 4, height: H / 2 - 4 };
    case "bl": return { x: left, y: top + H / 2 + 4, width: W / 2 - 4, height: H / 2 - 4 };
    case "br": return { x: left + W / 2 + 4, y: top + H / 2 + 4, width: W / 2 - 4, height: H / 2 - 4 };
    case "fill": return { x: left, y: top, width: W, height: H };
    case "center": {
        var w = Math.min(cur ? cur.width : 860, W);
        var h = Math.min(cur ? cur.height : 560, H);
        return { x: left + (W - w) / 2, y: top + (H - h) / 2,
                 width: w, height: h };
    }
    }
    return null;
}
function reportState(w) {
    if (!w || workspace.activeWindow !== w) return;
    var st = state[keyOf(w)];
    callDBus("org.glassos.ShellMenu", "/org/glassos/ShellMenu",
             "org.glassos.ShellMenu", "SetTileState",
             st && st.zone ? st.zone : "",
             !!(st && st.prev));
}
function reportPreview(zone, rect) {
    callDBus("org.glassos.ShellMenu", "/org/glassos/ShellMenu",
             "org.glassos.ShellMenu", "SetTilePreview",
             zone || "", zone ? (LABELS[zone] || "") : "",
             rect ? Math.round(rect.x) : 0,
             rect ? Math.round(rect.y) : 0,
             rect ? Math.round(rect.width) : 0,
             rect ? Math.round(rect.height) : 0);
}
function tileable(w) {
    return w && !w.specialWindow && !w.desktopWindow
        && !w.minimized && w.moveable !== false
        && w.resizeable !== false;
}
function applyTile(w, zone) {
    if (!tileable(w) || ZONES.indexOf(zone) === -1) return false;
    var k = keyOf(w);
    var st = state[k];
    // Pre-tile rect is captured once, from the untiled geometry:
    // re-tiling left->right keeps the ORIGINAL rect for Restore
    // (prototype: prev kept while tiled/max). If the window was
    // moved/resized by hand since tiling, its current rect is
    // the new untiled truth.
    if (!st || !st.zone || !sameRect(rectOf(w), st.rect))
        st = { prev: rectOf(w), zone: "", rect: null };
    if (w.fullScreen) w.fullScreen = false;
    if (w.maximizeMode && w.maximizeMode !== 0)
        w.setMaximize(false, false);
    var area = workspace.clientArea(KWin.MaximizeArea, w);
    var r = tileRect(zone, area, st.prev);
    if (!r) return false;
    r = { x: Math.round(r.x), y: Math.round(r.y),
          width: Math.round(r.width), height: Math.round(r.height) };
    w.frameGeometry = r;
    st.zone = zone;
    // Read back: min-size clamping may have adjusted the rect;
    // the checkmark/drag-out comparison uses what landed.
    st.rect = rectOf(w);
    state[k] = st;
    reportState(w);
    return true;
}
function restore(w) {
    if (!w || w.specialWindow || w.desktopWindow) return false;
    var k = keyOf(w);
    var st = state[k];
    if (!st || !st.prev) return false;
    if (w.fullScreen) w.fullScreen = false;
    if (w.maximizeMode && w.maximizeMode !== 0)
        w.setMaximize(false, false);
    w.frameGeometry = st.prev;
    delete state[k];
    reportState(w);
    return true;
}
// Pair with previous app (prototype pairView): this window
// left, the most recently active other normal window right.
var mru = [];
function pair(w) {
    if (!tileable(w)) return false;
    var other = null;
    for (var i = 0; i < mru.length; ++i) {
        var c = mru[i];
        if (c !== w && tileable(c) && c.onAllDesktops !== true
                && (c.desktops === undefined
                    || w.desktops === undefined
                    || c.desktops.indexOf(w.desktops[0]) !== -1)) {
            other = c; break;
        }
    }
    if (!other) {
        var wins = workspace.windows || [];
        for (var j = 0; j < wins.length; ++j)
            if (wins[j] !== w && tileable(wins[j])) {
                other = wins[j]; break;
            }
    }
    if (!other) return false;
    applyTile(w, "left");
    applyTile(other, "right");
    workspace.activeWindow = w;
    return true;
}
// Prototype zoneAtPointer: 16px edges, 90px corners, top edge
// Fill, left/right upper third -> thirds. Coordinates are the
// output's: KWin cursorPos is global, so normalise by the
// dragged window's output geometry.
function zoneAtPointer(w) {
    var p = workspace.cursorPos;
    var out = w.output;
    var geo = out && out.geometry ? out.geometry
        : workspace.clientArea(KWin.FullScreenArea, w);
    var px = p.x - geo.x, py = p.y - geo.y;
    var vw = geo.width, vh = geo.height;
    var edge = 16, corner = 90;
    var nearL = px < edge, nearR = px > vw - edge;
    var nearT = py < 44, nearB = py > vh - edge;
    if (nearT && px < corner) return "tl";
    if (nearT && px > vw - corner) return "tr";
    if (nearB && px < corner) return "bl";
    if (nearB && px > vw - corner) return "br";
    if (nearL) return py < vh / 3 ? "third-l" : "left";
    if (nearR) return py < vh / 3 ? "third-r" : "right";
    if (nearT) return "fill";
    return null;
}
function hookWindow(w) {
    if (!w || hooked.indexOf(w) !== -1) return;
    hooked.push(w);
    var dragging = false;
    var dragZone = null;
    var untiledOnDrag = false;
    // Drag-out of a tile restores the pre-tile SIZE under the
    // pointer (prototype onUntile, ratio-anchored); the move
    // itself continues from there. KWin owns the interactive
    // move, so we resize once at drag start when the pointer
    // has actually travelled -- moveResizedChanged steps are
    // that signal; geometry we set ourselves is not interactive
    // and does not re-enter here (dragging flag + zone check).
    if (w.interactiveMoveResizeStarted)
        w.interactiveMoveResizeStarted.connect(function () {
            dragging = true; dragZone = null;
            untiledOnDrag = false;
        });
    if (w.moveResizedChanged)
        w.moveResizedChanged.connect(function () {
            if (!dragging || !tileable(w)) return;
            // A resize drag is not a tile drag: no preview, no
            // drag-out untile, no commit on release. KWin
            // exposes move/resize on the window during the
            // interactive operation.
            if (w.resize === true && w.move !== true) {
                if (dragZone) {
                    dragZone = null;
                    reportPreview(null, null);
                }
                return;
            }
            var st = state[keyOf(w)];
            if (st && st.zone && st.prev && !untiledOnDrag
                    && !sameRect(rectOf(w), st.rect)) {
                // The window left its tile rect by hand: give
                // back the pre-tile size, keep the drag point
                // ratio, and forget the tile (Restore then has
                // nothing to return to -- it already happened).
                var p = workspace.cursorPos;
                var cur = rectOf(w);
                var ratio = cur.width > 0
                    ? Math.max(0.08, Math.min(0.92,
                        (p.x - cur.x) / cur.width)) : 0.5;
                delete state[keyOf(w)];
                untiledOnDrag = true;
                w.frameGeometry = {
                    x: Math.round(p.x - st.prev.width * ratio),
                    y: cur.y,
                    width: st.prev.width, height: st.prev.height
                };
                reportState(w);
                return;
            }
            var zone = zoneAtPointer(w);
            if (zone !== dragZone) {
                dragZone = zone;
                if (zone) {
                    var area = workspace.clientArea(
                        KWin.MaximizeArea, w);
                    reportPreview(zone,
                        tileRect(zone, area, rectOf(w)));
                } else {
                    reportPreview(null, null);
                }
            }
        });
    if (w.interactiveMoveResizeFinished)
        w.interactiveMoveResizeFinished.connect(function () {
            var zone = dragging ? dragZone : null;
            dragging = false; dragZone = null;
            reportPreview(null, null);
            // Commit on release only (preview first, prototype).
            // A resize (not move) ending at an edge must not
            // tile: KWin sets move vs resize via the geometry
            // delta -- if the size changed from the tile rect
            // and no zone preview was showing, zone is null.
            if (zone && tileable(w)) applyTile(w, zone);
            else reportState(w);
        });
}
workspace.windowActivated.connect(function (w) {
    if (w) {
        var i = mru.indexOf(w);
        if (i !== -1) mru.splice(i, 1);
        mru.unshift(w);
        if (mru.length > 16) mru.length = 16;
        hookWindow(w);
        reportState(w);
    }
});
if (workspace.windowAdded)
    workspace.windowAdded.connect(hookWindow);
if (workspace.windowRemoved)
    workspace.windowRemoved.connect(function (w) {
        var i = hooked.indexOf(w);
        if (i !== -1) hooked.splice(i, 1);
        var j = mru.indexOf(w);
        if (j !== -1) mru.splice(j, 1);
        delete state[keyOf(w)];
    });
var existing = workspace.windows || [];
for (var e = 0; e < existing.length; ++e) hookWindow(existing[e]);

// Keyboard: prototype Ctrl+Alt+arrows. The other zones are
// menu/button actions with no default chord (registerShortcut
// with an empty default still creates the kglobalaccel action
// the shell invokes for Window-menu / titlebar-button clicks).
var SHORTCUTS = {
    "left": "Ctrl+Alt+Left", "right": "Ctrl+Alt+Right",
    "fill": "Ctrl+Alt+Up"
};
ZONES.forEach(function (zone) {
    registerShortcut("glass-tile-" + zone,
                     "Tile window: " + LABELS[zone],
                     SHORTCUTS[zone] || "",
                     function () {
                         applyTile(workspace.activeWindow, zone);
                     });
});
registerShortcut("glass-tile-pair", "Tile window: Pair with previous app",
                 "", function () { pair(workspace.activeWindow); });
// Foreign-window Columns3 button (native decoration, inside
// KWin): it fires this action; we report the button anchor
// (active window right edge, below the 30px titlebar) so the
// shell overlay Tile menu opens at the window, and refresh
// checkmark/Restore state first.
registerShortcut("glass-tile-menu", "Tile window: open Tile menu",
                 "", function () {
                     var w = workspace.activeWindow;
                     if (!tileable(w)) return;
                     reportState(w);
                     var g = w.frameGeometry;
                     callDBus("org.glassos.ShellMenu",
                              "/org/glassos/ShellMenu",
                              "org.glassos.ShellMenu",
                              "OpenTileMenuAt",
                              Math.round(g.x + g.width - 268),
                              Math.round(g.y + 34));
                 });
registerShortcut("glass-tile-restore",
                 "Tile window: Restore previous size",
                 "", function () { restore(workspace.activeWindow); });
if (workspace.activeWindow) reportState(workspace.activeWindow);
