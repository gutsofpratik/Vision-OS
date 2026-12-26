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
// batch877 (Testing batch874 F1-F10): clamp a rect fully inside
// the current work area (Restore after unplug/resize, drag-out).
function clampRect(r, area) {
    var width = Math.min(r.width, area.width);
    var height = Math.min(r.height, area.height);
    return {
        x: Math.max(area.x, Math.min(r.x, area.x + area.width - width)),
        y: Math.max(area.y, Math.min(r.y, area.y + area.height - height)),
        width: width, height: height
    };
}
// F1: Settings "Hold Option while dragging to tile" -- the shell
// mirrors the row + live Option state into this script's kwinrc
// group (SystemController::applyHoldOptionTiling); drag tiling
// is inert while the row is on and Option is not held. Menu and
// keyboard tiling are unaffected (macOS grammar).
function dragTileAllowed() {
    try {
        if (String(readConfig("holdOption", "false")) === "true"
                && String(readConfig("optionHeld", "false")) !== "true")
            return false;
    } catch (e) { /* no config: row off, tiling allowed */ }
    return true;
}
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
// F9: a zone narrower/shorter than a usable window is refused
// instead of landing under min-size and overlapping neighbours.
// Centre keeps the current size, so it is exempt.
function tileRectUsable(zone, r) {
    if (!r) return false;
    if (zone === "center") return r.width > 0 && r.height > 0;
    return r.width >= 160 && r.height >= 120;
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
    // F2: fullscreen/modal/transient/utility windows are never
    // tiled (macOS disables Tile there) instead of silently
    // exiting fullscreen or forcing a dialog into a half.
    return w && !w.specialWindow && !w.desktopWindow
        && !w.minimized && !w.fullScreen
        && w.modal !== true && w.transient !== true
        && w.utility !== true
        && w.moveable !== false
        && w.resizeable !== false;
}
var applying = false;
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
    if (w.maximizeMode && w.maximizeMode !== 0)
        w.setMaximize(false, false);
    var area = workspace.clientArea(KWin.MaximizeArea, w);
    var r = tileRect(zone, area, st.prev);
    if (!tileRectUsable(zone, r)) return false;
    r = { x: Math.round(r.x), y: Math.round(r.y),
          width: Math.round(r.width), height: Math.round(r.height) };
    applying = true;
    w.frameGeometry = r;
    applying = false;
    st.zone = zone;
    // Read back: min-size clamping may have adjusted the rect;
    // the checkmark/drag-out comparison uses what landed.
    st.rect = rectOf(w);
    state[k] = st;
    reportState(w);
    return true;
}
function restore(w) {
    // F3: same gate as tiling (minimized/fullscreen/modal keep
    // their prev for later), and the pre-tile rect is clamped
    // into the CURRENT work area -- unplug/resolution change
    // must not strand the window off-screen.
    if (!tileable(w)) return false;
    var k = keyOf(w);
    var st = state[k];
    if (!st || !st.prev) return false;
    if (w.maximizeMode && w.maximizeMode !== 0)
        w.setMaximize(false, false);
    var area = workspace.clientArea(KWin.MaximizeArea, w);
    applying = true;
    w.frameGeometry = clampRect(st.prev, area);
    applying = false;
    delete state[k];
    reportState(w);
    return true;
}
// Pair with previous app (prototype pairView): this window
// left, the most recently active other normal window right.
var mru = [];
function pairPartner(w, c) {
    // F3: partner must share this Space AND this output, in the
    // MRU path and the fallback alike -- never yank a window
    // from another Space/monitor. On-all-Spaces counts as here.
    if (!c || c === w || !tileable(c)) return false;
    if (c.output && w.output && c.output !== w.output) {
        var cg = c.output.geometry, wg = w.output.geometry;
        if (!cg || !wg || cg.x !== wg.x || cg.y !== wg.y
                || cg.width !== wg.width || cg.height !== wg.height)
            return false;
    }
    if (c.onAllDesktops === true) return true;
    if (!c.desktops || !w.desktops || !w.desktops.length) return false;
    for (var i = 0; i < c.desktops.length; ++i)
        if (w.desktops.indexOf(c.desktops[i]) !== -1) return true;
    return false;
}
function pair(w) {
    if (!tileable(w)) return false;
    var other = null;
    for (var i = 0; i < mru.length; ++i)
        if (pairPartner(w, mru[i])) { other = mru[i]; break; }
    if (!other) {
        var wins = workspace.windows || [];
        for (var j = 0; j < wins.length; ++j)
            if (pairPartner(w, wins[j])) { other = wins[j]; break; }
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
    // F4: zones are measured on the WORK area (menu bar/Dock
    // reservations excluded, same rect tileRect lands in), all
    // four edges symmetric 16px, corners 90px, prototype
    // upper-third = third. An edge shared with another output
    // needs a 2px press so dragging across displays crosses
    // instead of previewing/committing a tile.
    var p = workspace.cursorPos;
    var area = workspace.clientArea(KWin.MaximizeArea, w);
    var px = p.x - area.x, py = p.y - area.y;
    var vw = area.width, vh = area.height;
    var edgeL = 16, edgeR = 16, edgeT = 16, edgeB = 16, corner = 90;
    var out = w.output;
    var geo = out && out.geometry ? out.geometry : area;
    var screens = workspace.screens || workspace.outputs || [];
    for (var i = 0; i < screens.length; ++i) {
        var g = screens[i] && screens[i].geometry;
        if (!g || g === geo) continue;
        var yOverlap = g.y < geo.y + geo.height && geo.y < g.y + g.height;
        var xOverlap = g.x < geo.x + geo.width && geo.x < g.x + g.width;
        if (yOverlap && g.x + g.width === geo.x) edgeL = 2;
        if (yOverlap && g.x === geo.x + geo.width) edgeR = 2;
        if (xOverlap && g.y + g.height === geo.y) edgeT = 2;
        if (xOverlap && g.y === geo.y + geo.height) edgeB = 2;
    }
    var nearL = px < edgeL, nearR = px >= vw - edgeR;
    var nearT = py < edgeT, nearB = py >= vh - edgeB;
    if (nearT && px < corner) return "tl";
    if (nearT && px >= vw - corner) return "tr";
    if (nearB && px < corner) return "bl";
    if (nearB && px >= vw - corner) return "br";
    if (nearL) return py < vh / 3 ? "third-l" : "left";
    if (nearR) return py < vh / 3 ? "third-r" : "right";
    if (nearT) return "fill";
    return null;
}
// F5: revalidate remembered state against live geometry. A
// manual resize/move/output change clears the stale zone
// (prev kept for Restore); a window already sitting exactly
// on a zone rect after a script restart adopts that zone for
// the checkmark (prev unknown, Restore stays disabled).
function validateState(w) {
    if (!w || applying) return;
    var k = keyOf(w);
    var st = state[k];
    if (st && st.zone && st.rect
            && !sameRect(rectOf(w), st.rect)) {
        st.zone = "";
        st.rect = null;
        reportState(w);
        return;
    }
    if (!st && tileable(w)) {
        var area = workspace.clientArea(KWin.MaximizeArea, w);
        for (var i = 0; i < ZONES.length; ++i) {
            if (ZONES[i] === "center") continue;
            var r = tileRect(ZONES[i], area, rectOf(w));
            if (r && sameRect(rectOf(w), {
                    x: Math.round(r.x), y: Math.round(r.y),
                    width: Math.round(r.width),
                    height: Math.round(r.height) })) {
                state[k] = { prev: null, zone: ZONES[i],
                             rect: rectOf(w) };
                reportState(w);
                return;
            }
        }
    }
}
function hookWindow(w) {
    if (!w || hooked.indexOf(w) !== -1) return;
    hooked.push(w);
    var dragging = false;
    var dragZone = null;
    var untiledOnDrag = false;
    var dragStart = null;
    var dragTravel = 0;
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
            dragStart = rectOf(w);
            dragTravel = 0;
        });
    if (w.moveResizedChanged)
        w.moveResizedChanged.connect(function () {
            if (!dragging || !tileable(w)) return;
            // A resize drag is not a tile drag: no preview, no
            // drag-out untile, no commit on release. KWin
            // exposes move/resize on the window during the
            // interactive operation.
            if (dragStart) {
                var cur0 = rectOf(w);
                dragTravel = Math.max(dragTravel,
                    Math.abs(cur0.x - dragStart.x)
                    + Math.abs(cur0.y - dragStart.y));
            }
            if (w.resize === true) {
                if (dragZone) {
                    dragZone = null;
                    reportPreview(null, null);
                }
                return;
            }
            var st = state[keyOf(w)];
            // F6: a nudge is not a drag-out -- require real
            // travel (>24px) before untile-resizing, so Restore
            // survives an accidental 3px move.
            if (st && st.zone && st.prev && !untiledOnDrag
                    && dragTravel > 24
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
                // F6: restored size clamped into the work area
                // (tiled-from-maximized prev must not spill
                // past the Dock/bottom edge under the pointer).
                var area2 = workspace.clientArea(
                    KWin.MaximizeArea, w);
                applying = true;
                w.frameGeometry = clampRect({
                    x: Math.round(p.x - st.prev.width * ratio),
                    y: Math.round(p.y - 16),
                    width: st.prev.width, height: st.prev.height
                }, area2);
                applying = false;
                reportState(w);
                return;
            }
            // F1: no preview at all while Hold Option gates it.
            var zone = dragTileAllowed() ? zoneAtPointer(w) : null;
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
            var cancelled = dragTravel > 24 && dragStart
                && sameRect(rectOf(w), dragStart);
            dragging = false; dragZone = null;
            dragStart = null; dragTravel = 0;
            reportPreview(null, null);
            // F2: Esc restores the start geometry while the
            // pointer still sits in the zone -- that is a
            // cancel, never a commit. Pointer must also still
            // be in the previewed zone, and F1 still gates.
            if (cancelled || !dragTileAllowed()
                    || (zone && zoneAtPointer(w) !== zone))
                zone = null;
            // Commit on release only (preview first, prototype).
            // A resize (not move) ending at an edge must not
            // tile: KWin sets move vs resize via the geometry
            // delta -- if the size changed from the tile rect
            // and no zone preview was showing, zone is null.
            if (zone && tileable(w)) applyTile(w, zone);
            else reportState(w);
        });
    // F5: any live geometry/output/Space change revalidates
    // the checkmark instead of reporting a stale zone.
    ["frameGeometryChanged", "geometryChanged", "outputChanged",
     "desktopsChanged", "minimizedChanged", "fullScreenChanged"]
        .forEach(function (name) {
            if (w[name]) w[name].connect(function () {
                if (!dragging) validateState(w);
            });
        });
}
workspace.windowActivated.connect(function (w) {
    if (w) {
        var i = mru.indexOf(w);
        if (i !== -1) mru.splice(i, 1);
        mru.unshift(w);
        if (mru.length > 16) mru.length = 16;
        hookWindow(w);
        validateState(w);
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
                     // F9: clamp the 268px menu into the work
                     // area (narrow window at the left edge).
                     var area = workspace.clientArea(
                         KWin.MaximizeArea, w);
                     var mx = Math.max(area.x + 8, Math.min(
                         g.x + g.width - 268,
                         area.x + area.width - 268 - 8));
                     var my = Math.max(area.y + 8, Math.min(
                         g.y + 34, area.y + area.height - 8));
                     callDBus("org.glassos.ShellMenu",
                              "/org/glassos/ShellMenu",
                              "org.glassos.ShellMenu",
                              "OpenTileMenuAt",
                              Math.round(mx), Math.round(my));
                 });
// F7: Ctrl+Alt+Down restores (macOS arrow grammar completed);
// other zones stay menu actions -- repeat-press cycling cannot
// be told apart from a menu re-click on the shared action, so
// duplicate apply keeps its checkmark meaning (F10 keep).
registerShortcut("glass-tile-restore",
                 "Tile window: Restore previous size",
                 "Ctrl+Alt+Down",
                 function () { restore(workspace.activeWindow); });
if (workspace.activeWindow) reportState(workspace.activeWindow);
