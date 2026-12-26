// Vision OS Mission Control -- declarative KWin effect (KWin 6.x).
//
// Replaces the stock KWin Overview, which Pratik photographed
// Dec 23 2026 as an ugly white wash, a black void and tiny desktop
// thumbnails. Root cause: stock Overview paints Plasma's theme
// background colour at 0.75 opacity over Plasma's containment
// wallpaper (DesktopBackground). Vision OS runs no Plasma
// containment and ships no Plasma colour scheme, so the backdrop
// resolved to near-white and the window heap sat on black.
//
// This effect is macOS Mission Control in Vision OS material:
//   * the user's own Vision wallpaper, blurred (never white,
//     never a black void), read from the WallpaperPath effect
//     config the shell syncs before invoking; appearance
//     (Dark/Light, Clear/Tinted glassAlpha, Reduce
//     Transparency, Increase Contrast, Reduce Motion) is synced
//     the same way (batch817, Testing batch814 F7): Clear is
//     truly clear -- wallpaper colour carries the surface, blur
//     only, no veil/gradient/dim; Tinted firms with the milky
//     rule (white veil light+Tinted, charcoal dark+Tinted);
//   * a Spaces strip across the top: live desktop previews with
//     their windows in place, the current Space ringed, and a
//     "+" tile that creates a new Space;
//   * the selected Space's windows as large live thumbnails,
//     arranged in a centred grid with captions;
//   * drag a window thumbnail onto a Space (or the "+") to move
//     it there; click a Space to switch to it (click again to
//     land), click a window to focus it; Esc or a backdrop click
//     exits; four-finger swipe up / Meta+W toggles;
//   * a snap-layout picker row along the bottom (Windows-style
//     zones, mac look): click a zone to tile the named target
//     window, or drag a thumbnail onto a zone.
//
// KWin 6 declarative-effect API (org.kde.kwin): SceneEffect with a
// per-screen delegate, SceneView.screen, Workspace (windows,
// desktops, currentDesktop, activeWindow, createDesktop,
// removeDesktop, clientArea), WindowThumbnail.client,
// ShortcutHandler, SwipeGestureHandler. Every Workspace/Window
// call that is not load-bearing is feature-guarded so one missing
// property on a KWin point release degrades a nicety, never the
// whole dashboard. No Plasma/Kirigami imports: Vision OS does not
// ship a Plasma theme, and depending on one is what broke the
// stock effect here.
import QtQuick
import QtQuick.Effects
import org.kde.kwin

SceneEffect {
    id: effect

    // 0 = hidden, 1 = fully presented. Delegates bind opacity /
    // scale / strip offset to this so entry and exit both animate;
    // `visible` itself flips instantly, so hide() animates first
    // and only then drops visibility (see hideTimer).
    property real present: 0
    property int animMs: 240
    // Space whose windows the grid shows. Null until first show,
    // then follows Workspace.currentDesktop unless the user picks
    // another Space in the strip.
    property var selectedDesktop: null
    // Window the snap row acts on: last hovered/dragged thumbnail,
    // falling back to the active window.
    property var snapTarget: null
    property int keyboardIndex: -1
    // Bumped to force delegate models to re-read Workspace state
    // (windows/desktops are plain arrays, not QML models).
    property int revision: 0
    // Appearance synced by the shell into effect config before
    // invoking (SystemController::missionControl), same contract
    // as WallpaperPath. Defaults = shipped dark Clear.
    property bool darkAppearance: true
    property real glassAlpha: 0.2
    property bool reduceTransparency: false
    property bool increaseContrast: false
    property bool reduceMotion: false
    // Thumbnail currently being dragged (Esc cancels it first,
    // batch814 F1) and the last tiled window's pre-tile geometry
    // (Fill again restores it, F6).
    property var draggingThumb: null
    property var savedGeometry: null
    // Double-fire guards (F5): a second click landing inside the
    // effect right after hide/switch/create must not re-act.
    property real hideGuardUntil: 0
    property real lastCreateMs: 0
    property real lastSwitchMs: 0

    readonly property bool clearGlass:
        glassAlpha <= 0.25 && !reduceTransparency
    readonly property color ink: darkAppearance ? "#ffffff" : "#1c1c1e"
    readonly property color inkMuted: darkAppearance
        ? Qt.rgba(1, 1, 1, increaseContrast ? 0.95 : 0.85)
        : Qt.rgba(0.11, 0.11, 0.12, increaseContrast ? 0.95 : 0.8)
    readonly property color hairline: darkAppearance
        ? Qt.rgba(1, 1, 1, increaseContrast ? 0.9 : 0.45)
        : Qt.rgba(0, 0, 0, increaseContrast ? 0.75 : 0.35)
    readonly property color labelOutline: darkAppearance
        ? Qt.rgba(0, 0, 0, 0.45) : Qt.rgba(1, 1, 1, 0.55)
    // Backdrop veil: Clear = none (wallpaper carries it);
    // Tinted = milky white in light, charcoal in dark (never
    // white in dark); Reduce Transparency = solid appearance
    // colour, no blur (delegate gates blurEnabled on it).
    readonly property color veil: reduceTransparency
        ? (darkAppearance ? "#232329" : "#f2f2f4")
        : clearGlass ? "transparent"
        : darkAppearance ? Qt.rgba(0.04, 0.05, 0.09, 0.34)
                         : Qt.rgba(1, 1, 1, 0.38)
    readonly property color stripBg: reduceTransparency
        ? (darkAppearance ? "#2c2c30" : "#e9e9ec")
        : clearGlass ? "transparent"
        : darkAppearance ? Qt.rgba(0, 0, 0, 0.22)
                         : Qt.rgba(1, 1, 1, 0.30)
    readonly property color panelBg: reduceTransparency
        ? (darkAppearance ? "#2c2c30" : "#ffffff")
        : clearGlass ? Qt.rgba(0, 0, 0, darkAppearance ? 0.18 : 0.08)
        : darkAppearance ? Qt.rgba(0.08, 0.09, 0.13, 0.55)
                         : Qt.rgba(1, 1, 1, 0.55)

    function readAppearance() {
        try {
            var c = effect.configuration;
            if (c.DarkAppearance !== undefined)
                effect.darkAppearance = c.DarkAppearance !== false;
            var a = Number(c.GlassAlpha);
            if (isFinite(a)) effect.glassAlpha =
                Math.max(0, Math.min(1, a));
            effect.reduceTransparency =
                c.ReduceTransparency === true;
            effect.increaseContrast = c.IncreaseContrast === true;
            effect.reduceMotion = c.ReduceMotion === true;
            var ms = Number(c.AnimationDuration);
            effect.animMs = effect.reduceMotion ? 0
                : (ms >= 0 && ms <= 1000 ? ms : 240);
        } catch (e) {}
    }

    readonly property string wallpaperUrl: {
        var p = "";
        try { p = String(effect.configuration.WallpaperPath || ""); }
        catch (e) { p = ""; }
        if (p === "")
            p = effect.darkAppearance
                ? "/usr/share/backgrounds/glassos/glass-first-light-dark.jpg"
                : "/usr/share/backgrounds/glassos/glass-first-light-light.jpg";
        if (p.indexOf("://") >= 0) return p;
        // Encode per segment: spaces/# in a custom path must not
        // break the URL (F7).
        return "file://" + p.split("/").map(
            function (s) { return encodeURIComponent(s); }).join("/");
    }

    function desktops() {
        try { return Workspace.desktops || []; } catch (e) { return []; }
    }
    function currentDesktop() {
        try { return Workspace.currentDesktop || null; }
        catch (e) { return null; }
    }
    function sameDesktop(a, b) {
        if (!a || !b) return false;
        if (a === b) return true;
        try { return a.id !== undefined && a.id === b.id; }
        catch (e) { return false; }
    }
    function desktopIndex(d) {
        var ds = effect.desktops();
        for (var i = 0; i < ds.length; ++i)
            if (effect.sameDesktop(ds[i], d)) return i;
        return -1;
    }
    function onAllSpaces(w) {
        try { return !w.desktops || w.desktops.length === 0; }
        catch (e) { return false; }
    }
    // A window belongs to a Space when its desktops list names it,
    // or is empty (on all Spaces).
    function windowOnDesktop(w, d) {
        if (!w || !d) return false;
        var list = [];
        try { list = w.desktops || []; } catch (e) { list = []; }
        if (list.length === 0) return true;
        for (var i = 0; i < list.length; ++i)
            if (effect.sameDesktop(list[i], d)) return true;
        return false;
    }
    // Real app windows only: no Dock/menu-bar layer surfaces, no
    // desktop, notifications, splash or utility palettes, and
    // never the shell itself.
    function isAppWindow(w) {
        if (!w) return false;
        try {
            if (w.dock || w.desktopWindow || w.notification
                    || w.criticalNotification || w.splash)
                return false;
            var cls = String(w.resourceClass || "").toLowerCase();
            if (cls === "glass-shell" || cls === "org.glassos.shell")
                return false;
            return !!(w.normalWindow || w.dialog);
        } catch (e) { return false; }
    }
    function windowsFor(d, screenName) {
        var out = [];
        var all = [];
        try { all = Workspace.windows || []; } catch (e) { all = []; }
        for (var i = 0; i < all.length; ++i) {
            var w = all[i];
            if (!effect.isAppWindow(w)) continue;
            if (!effect.windowOnDesktop(w, d)) continue;
            if (screenName && w.output && w.output.name
                    && w.output.name !== screenName)
                continue;
            out.push(w);
        }
        return out;
    }
    // Caption with app-name fallback: untitled windows are never
    // anonymous in the grid or to AT (F8).
    function captionFor(w) {
        if (!w) return "";
        var cap = "";
        try { cap = String(w.caption || "").trim(); } catch (e) {}
        if (cap !== "") return cap;
        var cls = "";
        try { cls = String(w.resourceClass || ""); } catch (e) {}
        if (cls !== "") {
            var tail = cls.split(".").pop().replace(/[-_]+/g, " ");
            return tail.charAt(0).toUpperCase() + tail.slice(1);
        }
        return "Window";
    }
    function windowAlive(w) {
        if (!w) return false;
        var all = [];
        try { all = Workspace.windows || []; } catch (e) { return false; }
        for (var i = 0; i < all.length; ++i)
            if (all[i] === w) return true;
        return false;
    }
    // F4: after close/remove/move/switch, keyboard and snap
    // targets must never name a dead or off-Space window.
    function pruneTargets(gridCount) {
        if (effect.snapTarget
                && (!effect.windowAlive(effect.snapTarget)
                    || !effect.windowOnDesktop(
                        effect.snapTarget,
                        effect.selectedDesktop
                            || effect.currentDesktop())))
            effect.snapTarget = null;
        if (gridCount !== undefined) {
            if (gridCount <= 0) effect.keyboardIndex = -1;
            else if (effect.keyboardIndex >= gridCount)
                effect.keyboardIndex = gridCount - 1;
        }
        if (effect.savedGeometry
                && !effect.windowAlive(effect.savedGeometry.win))
            effect.savedGeometry = null;
    }
    function closeWindow(w) {
        if (effect.snapTarget === w) effect.snapTarget = null;
        try { w.closeWindow(); } catch (e) {}
        effect.refresh();
        effect.pruneTargets();
    }
    function refresh() { effect.revision++; }

    function show() {
        effect.readAppearance();
        effect.selectedDesktop = effect.currentDesktop();
        effect.snapTarget = null;
        effect.keyboardIndex = -1;
        effect.draggingThumb = null;
        effect.refresh();
        hideTimer.stop();
        effect.visible = true;
        effect.present = 1;
    }
    function hide() {
        effect.hideGuardUntil = Date.now() + 350;
        effect.present = 0;
        hideTimer.restart();
    }
    function toggle() {
        if (effect.visible && effect.present > 0) effect.hide();
        else effect.show();
    }
    Timer {
        id: hideTimer
        interval: effect.animMs + 30
        onTriggered: effect.visible = false
    }
    Behavior on present {
        NumberAnimation {
            duration: effect.animMs
            easing.type: Easing.OutCubic
        }
    }

    function switchToDesktop(d) {
        if (!d) return;
        try { Workspace.currentDesktop = d; } catch (e) {}
        effect.selectedDesktop = d;
        effect.keyboardIndex = -1;
        effect.snapTarget = null;
        effect.lastSwitchMs = Date.now();
        effect.refresh();
    }
    function switchBy(delta) {
        var ds = effect.desktops();
        if (ds.length < 2) return;
        var i = effect.desktopIndex(
            effect.selectedDesktop || effect.currentDesktop());
        if (i < 0) i = 0;
        var next = Math.max(0, Math.min(ds.length - 1, i + delta));
        if (next !== i) effect.switchToDesktop(ds[next]);
    }
    function createDesktop() {
        var ds = effect.desktops();
        if (ds.length >= 16) return null;
        // Double-click on "+" creates one Space, not two (F5).
        if (Date.now() - effect.lastCreateMs < 400) return null;
        effect.lastCreateMs = Date.now();
        try {
            Workspace.createDesktop(ds.length,
                                    "Desktop " + (ds.length + 1));
        } catch (e) { return null; }
        var after = effect.desktops();
        effect.refresh();
        return after.length > ds.length ? after[after.length - 1] : null;
    }
    function removeDesktop(d) {
        if (effect.desktops().length <= 1) return;
        try { Workspace.removeDesktop(d); } catch (e) { return; }
        if (effect.sameDesktop(effect.selectedDesktop, d))
            effect.selectedDesktop = effect.currentDesktop();
        effect.keyboardIndex = -1;
        effect.snapTarget = null;
        effect.refresh();
    }
    function moveWindowToDesktop(w, d) {
        if (!w || !d) return;
        try { w.desktops = [d]; } catch (e) { return; }
        effect.pruneTargets();
        effect.refresh();
    }
    function activateWindow(w) {
        if (!w || Date.now() < effect.hideGuardUntil) return;
        var ds = [];
        try { ds = w.desktops || []; } catch (e) { ds = []; }
        if (ds.length > 0
                && !effect.sameDesktop(ds[0], effect.currentDesktop()))
            effect.switchToDesktop(ds[0]);
        try { w.minimized = false; } catch (e) {}
        try { Workspace.activeWindow = w; } catch (e) {}
        effect.hide();
    }
    // Snap zones as fractions of the work area:
    // [x, y, w, h] -- halves, quarters, thirds, centre, full.
    readonly property var snapZones: [
        { label: "Left half",    rect: [0,    0,   0.5,  1] },
        { label: "Right half",   rect: [0.5,  0,   0.5,  1] },
        { label: "Top half",     rect: [0,    0,   1,    0.5] },
        { label: "Bottom half",  rect: [0,    0.5, 1,    0.5] },
        { label: "Top-left",     rect: [0,    0,   0.5,  0.5] },
        { label: "Top-right",    rect: [0.5,  0,   0.5,  0.5] },
        { label: "Bottom-left",  rect: [0,    0.5, 0.5,  0.5] },
        { label: "Bottom-right", rect: [0.5,  0.5, 0.5,  0.5] },
        { label: "Left third",   rect: [0,    0,   1/3,  1] },
        { label: "Centre third", rect: [1/3,  0,   1/3,  1] },
        { label: "Right third",  rect: [2/3,  0,   1/3,  1] },
        { label: "Left two-thirds",  rect: [0,   0, 2/3, 1] },
        { label: "Right two-thirds", rect: [1/3, 0, 2/3, 1] },
        { label: "Centre",       rect: [0.15, 0.1, 0.7,  0.8] },
        { label: "Fill",         rect: [0,    0,   1,    1] }
    ]
    // F6: dialogs, fixed-size, minimized and fullscreen windows
    // are not tileable; zones disable instead of force-tiling.
    function isTileable(w) {
        if (!w || !effect.isAppWindow(w)) return false;
        try {
            if (w.dialog || w.minimized || w.fullScreen) return false;
            if (w.moveable === false || w.resizeable === false)
                return false;
        } catch (e) { return false; }
        return effect.windowAlive(w);
    }
    function restoreGeometry(w) {
        var s = effect.savedGeometry;
        if (!s || s.win !== w) return false;
        try {
            w.frameGeometry = Qt.rect(s.x, s.y, s.width, s.height);
        } catch (e) { return false; }
        effect.savedGeometry = null;
        try { Workspace.activeWindow = w; } catch (e) {}
        effect.hide();
        return true;
    }
    function applySnap(w, zone, screen) {
        if (!zone || !effect.isTileable(w)) return false;
        var area = null;
        try {
            area = Workspace.clientArea(Workspace.MaximizeArea,
                                        w.output || screen,
                                        effect.selectedDesktop
                                            || effect.currentDesktop());
        } catch (e) { area = null; }
        if (!area || area.width <= 0) {
            var g = screen && screen.geometry
                ? screen.geometry : Qt.rect(0, 0, 1920, 1080);
            area = Qt.rect(g.x, g.y + 28, g.width, g.height - 28 - 84);
        }
        var r = zone.rect;
        var isFill = r[0] === 0 && r[1] === 0
            && r[2] === 1 && r[3] === 1;
        // Fill is the whole work area, no gap (F6); Fill again on
        // an already-filled window restores pre-tile geometry.
        var gap = isFill ? 0 : 8;
        var target = Qt.rect(
            Math.round(area.x + r[0] * area.width) + gap,
            Math.round(area.y + r[1] * area.height) + gap,
            Math.round(r[2] * area.width) - gap * 2,
            Math.round(r[3] * area.height) - gap * 2);
        try {
            var cur = w.frameGeometry;
            if (isFill && effect.savedGeometry
                    && effect.savedGeometry.win === w
                    && Math.abs(cur.x - target.x) <= 2
                    && Math.abs(cur.y - target.y) <= 2
                    && Math.abs(cur.width - target.width) <= 2
                    && Math.abs(cur.height - target.height) <= 2)
                return effect.restoreGeometry(w);
            if (!effect.savedGeometry
                    || effect.savedGeometry.win !== w)
                effect.savedGeometry = {
                    win: w, x: cur.x, y: cur.y,
                    width: cur.width, height: cur.height };
        } catch (e) {}
        try { w.frameGeometry = target; } catch (e) { return false; }
        try { Workspace.activeWindow = w; } catch (e) {}
        effect.hide();
        return true;
    }
    function snapWindow() {
        effect.pruneTargets();
        if (effect.snapTarget) return effect.snapTarget;
        try {
            var w = Workspace.activeWindow || null;
            return (w && effect.windowOnDesktop(
                w, effect.selectedDesktop
                    || effect.currentDesktop())) ? w : null;
        } catch (e) { return null; }
    }

    ShortcutHandler {
        name: "Mission Control"
        text: "Mission Control"
        sequence: "Meta+W"
        onActivated: effect.toggle()
    }
    ShortcutHandler {
        name: "Mission Control (Control-Up)"
        text: "Mission Control"
        sequence: "Ctrl+Up"
        onActivated: effect.toggle()
    }
    onVisibleChanged: {
        if (effect.visible && effect.present === 0) {
            effect.readAppearance();
            effect.selectedDesktop = effect.currentDesktop();
            effect.keyboardIndex = -1;
            effect.snapTarget = null;
            effect.refresh();
            effect.present = 1;
        }
    }
    SwipeGestureHandler {
        direction: SwipeGestureHandler.Direction.Up
        fingerCount: 4
        // No "enabled" property on SwipeGestureHandler in
        // KWin 6.8: assigning it failed the whole effect
        // QML load (guest log Dec 26). Gate in the handler.
        onActivated: {
            if (effect.configuration.GestureEnabled !== false)
                effect.toggle()
        }
    }
    Connections {
        target: Workspace
        function onWindowAdded() { if (effect.visible) effect.refresh(); }
        function onWindowRemoved() {
            if (effect.visible) {
                effect.pruneTargets();
                effect.refresh();
            }
        }
        function onCurrentDesktopChanged() {
            if (effect.visible) effect.refresh();
        }
    }

    delegate: FocusScope {
        id: screen
        readonly property var targetScreen: SceneView.screen
        readonly property string screenName:
            targetScreen && targetScreen.name ? targetScreen.name : ""
        readonly property rect geo: targetScreen && targetScreen.geometry
            ? targetScreen.geometry : Qt.rect(0, 0, 1920, 1080)
        width: geo.width
        height: geo.height
        focus: true
        opacity: effect.present
        // RTL locales mirror strip/grid/snap rows (F8); Left/Right
        // keys follow visual order via rtlSign below.
        LayoutMirroring.enabled:
            Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        readonly property int rtlSign: LayoutMirroring.enabled ? -1 : 1

        readonly property var desktopList: {
            effect.revision; return effect.desktops();
        }
        readonly property var gridWindows: {
            effect.revision;
            return effect.windowsFor(
                effect.selectedDesktop || effect.currentDesktop(),
                screen.screenName);
        }
        // Spaces strip metrics: previews keep the screen aspect,
        // sized like macOS (small, centred, labels under), and
        // shrink then scroll as Spaces multiply (F3) instead of
        // running offscreen at the 16-Space cap.
        readonly property real tileH: Math.max(64, Math.min(104, height * 0.11))
        readonly property real tileW: tileH * geo.width / Math.max(1, geo.height)
        readonly property real stripTileW: Math.min(tileW, Math.max(72,
            (width - 72) / Math.max(1, desktopList.length + 1) - 18))
        readonly property real stripTileH: Math.min(tileH,
            stripTileW * geo.height / Math.max(1, geo.width))
        readonly property real stripH: stripTileH + 46
        readonly property bool atDesktopCap: desktopList.length >= 16

        // Keyboard focus model (F2): Tab cycles strip -> grid ->
        // snap; arrows move inside the focused zone; Return/Space
        // activate. One owner per screen delegate; keyboardIndex
        // is clamped to this screen's grid on every refresh.
        property string focusZone: "grid"
        property int stripIndex: 0
        property int snapIndex: 0
        property real wheelAccum: 0
        onGridWindowsChanged: effect.pruneTargets(gridWindows.length)

        function moveGrid(dx, dy) {
            var n = screen.gridWindows.length;
            if (n <= 0) return;
            if (effect.keyboardIndex < 0) {
                // First Left wraps to the last window (F2).
                effect.keyboardIndex =
                    dx < 0 ? (effect.keyboardIndex < 0 ? n - 1 : 0) : 0;
                return;
            }
            var cols = Math.max(1, gridArea.cols);
            var next = effect.keyboardIndex + dx + dy * cols;
            effect.keyboardIndex =
                Math.max(0, Math.min(n - 1, next));
        }
        function activateFocused() {
            if (screen.focusZone === "strip") {
                if (screen.stripIndex < screen.desktopList.length)
                    effect.switchToDesktop(
                        screen.desktopList[screen.stripIndex]);
                else if (!screen.atDesktopCap) {
                    var d = effect.createDesktop();
                    if (d) effect.switchToDesktop(d);
                }
            } else if (screen.focusZone === "snap") {
                effect.applySnap(effect.snapWindow(),
                    effect.snapZones[screen.snapIndex],
                    screen.targetScreen);
            } else if (effect.keyboardIndex >= 0
                    && effect.keyboardIndex < screen.gridWindows.length) {
                effect.activateWindow(
                    screen.gridWindows[effect.keyboardIndex]);
            }
        }
        Keys.onEscapePressed: {
            // Esc cancels an in-flight drag first (F1).
            if (effect.draggingThumb) {
                effect.draggingThumb.cancelDrag();
                effect.draggingThumb = null;
            } else {
                effect.hide();
            }
        }
        Keys.onLeftPressed: event => {
            if (event.modifiers & Qt.ControlModifier) {
                effect.switchBy(-screen.rtlSign);
            } else if (screen.focusZone === "strip") {
                screen.stripIndex = Math.max(0, Math.min(
                    screen.desktopList.length,
                    screen.stripIndex - screen.rtlSign));
            } else if (screen.focusZone === "snap") {
                screen.snapIndex = Math.max(0, Math.min(
                    effect.snapZones.length - 1,
                    screen.snapIndex - screen.rtlSign));
            } else {
                screen.moveGrid(-screen.rtlSign, 0);
            }
        }
        Keys.onRightPressed: event => {
            if (event.modifiers & Qt.ControlModifier) {
                effect.switchBy(screen.rtlSign);
            } else if (screen.focusZone === "strip") {
                screen.stripIndex = Math.max(0, Math.min(
                    screen.desktopList.length,
                    screen.stripIndex + screen.rtlSign));
            } else if (screen.focusZone === "snap") {
                screen.snapIndex = Math.max(0, Math.min(
                    effect.snapZones.length - 1,
                    screen.snapIndex + screen.rtlSign));
            } else {
                screen.moveGrid(screen.rtlSign, 0);
            }
        }
        Keys.onUpPressed: {
            if (screen.focusZone === "grid") screen.moveGrid(0, -1);
            else screen.focusZone =
                screen.focusZone === "snap" ? "grid" : "strip";
        }
        Keys.onDownPressed: {
            if (screen.focusZone === "grid"
                    && effect.keyboardIndex >= 0
                    && effect.keyboardIndex + gridArea.cols
                        < screen.gridWindows.length)
                screen.moveGrid(0, 1);
            else if (screen.focusZone === "strip")
                screen.focusZone = "grid";
            else if (screen.focusZone === "grid")
                screen.focusZone = "snap";
        }
        Keys.onTabPressed: {
            screen.focusZone = screen.focusZone === "strip" ? "grid"
                : screen.focusZone === "grid" ? "snap" : "strip";
            if (screen.focusZone === "grid"
                    && effect.keyboardIndex < 0
                    && screen.gridWindows.length > 0)
                effect.keyboardIndex = 0;
        }
        Keys.onBacktabPressed: {
            screen.focusZone = screen.focusZone === "strip" ? "snap"
                : screen.focusZone === "snap" ? "grid" : "strip";
        }
        Keys.onReturnPressed: screen.activateFocused()
        Keys.onEnterPressed: screen.activateFocused()
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Space) {
                screen.activateFocused();
                event.accepted = true;
                return;
            }
            // 1..9 jump straight to that Space.
            if (event.key >= Qt.Key_1 && event.key <= Qt.Key_9) {
                var idx = event.key - Qt.Key_1;
                if (idx < screen.desktopList.length) {
                    effect.switchToDesktop(screen.desktopList[idx]);
                    event.accepted = true;
                }
                return;
            }
            // Type-ahead: first window whose caption starts with
            // the typed character (F2).
            if (event.text && event.text.length === 1
                    && !(event.modifiers & Qt.ControlModifier)) {
                var ch = event.text.toLowerCase();
                for (var i = 0; i < screen.gridWindows.length; ++i) {
                    if (effect.captionFor(screen.gridWindows[i])
                            .toLowerCase().indexOf(ch) === 0) {
                        screen.focusZone = "grid";
                        effect.keyboardIndex = i;
                        event.accepted = true;
                        break;
                    }
                }
            }
        }
        Connections {
            target: effect
            function onVisibleChanged() {
                if (effect.visible) {
                    screen.focusZone = "grid";
                    screen.forceActiveFocus();
                }
            }
        }

        // ---- Backdrop: blurred Vision wallpaper, never white ----
        Rectangle {
            anchors.fill: parent
            visible: effect.reduceTransparency || !wall.visible
            gradient: Gradient {
                GradientStop { position: 0
                    color: effect.darkAppearance ? "#232b3d" : "#e8ecf4" }
                GradientStop { position: 1
                    color: effect.darkAppearance ? "#12151f" : "#d6dce8" }
            }
        }
        Image {
            id: wall
            anchors.fill: parent
            source: effect.wallpaperUrl
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            cache: true
            visible: status === Image.Ready
                && !effect.reduceTransparency
        }
        MultiEffect {
            anchors.fill: parent
            source: wall
            visible: wall.visible
            scale: 1.08
            blurEnabled: !effect.reduceTransparency
            blur: effect.clearGlass ? 0.85 : 1.0
            blurMax: 56
            // Clear keeps the wallpaper's own colour (F7).
            saturation: effect.clearGlass ? 0 : -0.12
            brightness: effect.clearGlass ? 0
                : effect.darkAppearance ? -0.10 : 0.05
        }
        Rectangle {
            anchors.fill: parent
            color: effect.veil
            TapHandler { onTapped: effect.hide() }
            // Wheel travels Spaces, mac grammar (F5).
            WheelHandler {
                onWheel: event => {
                    screen.wheelAccum += event.angleDelta.y;
                    if (Math.abs(screen.wheelAccum) >= 120) {
                        effect.switchBy(screen.wheelAccum > 0 ? -1 : 1);
                        screen.wheelAccum = 0;
                    }
                    event.accepted = true;
                }
            }
        }

        // ---- Spaces strip ----
        Item {
            id: strip
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.right: parent.right
            height: screen.stripH
            transform: Translate {
                y: (1 - effect.present) * -screen.stripH * 0.6
            }
            Rectangle {
                anchors.fill: parent
                color: effect.stripBg
            }
            Flickable {
                anchors.fill: parent
                contentWidth: stripRow.width
                contentHeight: height
                clip: true
                interactive: stripRow.width > width
                flickableDirection: Flickable.HorizontalFlick
                Row {
                    id: stripRow
                    anchors.verticalCenter: parent.verticalCenter
                    x: Math.max(0, (strip.width - width) / 2)
                    spacing: 18
                    Repeater {
                        model: screen.desktopList
                        delegate: Item {
                            id: spaceTile
                            required property var modelData
                            required property int index
                            readonly property bool isCurrent:
                                effect.sameDesktop(modelData,
                                                   effect.currentDesktop())
                            readonly property bool isSelected:
                                effect.sameDesktop(modelData,
                                                   effect.selectedDesktop)
                            readonly property string spaceName:
                                modelData.name
                                    || ("Desktop " + (index + 1))
                            width: screen.stripTileW
                            height: screen.stripTileH + 24
                            activeFocusOnTab: true
                            Accessible.role: Accessible.Button
                            Accessible.name: spaceName
                            Accessible.description: isCurrent
                                ? "Current Space"
                                : isSelected ? "Selected Space" : "Space"
                            Accessible.checkable: true
                            Accessible.checked: isSelected
                            Accessible.onPressAction:
                                effect.switchToDesktop(modelData)

                            Item {
                                id: preview
                                width: screen.stripTileW
                                height: screen.stripTileH
                                clip: true
                                Image {
                                    anchors.fill: parent
                                    source: effect.wallpaperUrl
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                    cache: true
                                }
                                Rectangle {
                                    anchors.fill: parent
                                    color: effect.clearGlass
                                        ? "transparent"
                                        : Qt.rgba(0.05, 0.06, 0.10, 0.18)
                                }
                                Repeater {
                                    model: {
                                        effect.revision;
                                        return effect.windowsFor(
                                            spaceTile.modelData,
                                            screen.screenName);
                                    }
                                    delegate: WindowThumbnail {
                                        required property var modelData
                                        client: modelData
                                        readonly property real sx:
                                            screen.stripTileW
                                                / Math.max(1, screen.geo.width)
                                        readonly property real sy:
                                            screen.stripTileH
                                                / Math.max(1, screen.geo.height)
                                        x: (modelData.x - screen.geo.x) * sx
                                        y: (modelData.y - screen.geo.y) * sy
                                        width: Math.max(6, modelData.width * sx)
                                        height: Math.max(5, modelData.height * sy)
                                        visible: !modelData.minimized
                                    }
                                }
                                // Selected ring (solid) vs current
                                // ring (offset double, F5): the
                                // Space you came from stays
                                // distinguishable after one click.
                                Rectangle {
                                    id: currentRing
                                    anchors.fill: parent
                                    anchors.margins: -4
                                    radius: 10
                                    visible: spaceTile.isCurrent
                                    color: "transparent"
                                    border.width:
                                        effect.increaseContrast ? 3 : 2
                                    border.color: effect.hairline
                                }
                                Rectangle {
                                    anchors.fill: parent
                                    radius: 8
                                    color: "transparent"
                                    border.width: spaceTile.isSelected
                                        || (screen.focusZone === "strip"
                                            && screen.stripIndex
                                                === spaceTile.index)
                                        ? 3 : 1
                                    border.color: spaceTile.isSelected
                                        ? effect.ink : effect.hairline
                                }
                                MouseArea {
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: {
                                        // Second click of a
                                        // double-click right after
                                        // switching must not land/
                                        // hide (F5).
                                        if (Date.now()
                                                - effect.lastSwitchMs < 350
                                                && !spaceTile.isSelected)
                                            return;
                                        if (spaceTile.isCurrent
                                                && spaceTile.isSelected
                                                && Date.now()
                                                    - effect.lastSwitchMs
                                                        >= 350)
                                            effect.hide();
                                        else if (!spaceTile.isSelected)
                                            effect.switchToDesktop(
                                                spaceTile.modelData);
                                        else
                                            effect.hide();
                                    }
                                }
                                DropArea {
                                    anchors.fill: parent
                                    keys: ["glass-mission-window"]
                                    onDropped: drop => {
                                        if (drop.source && drop.source.win) {
                                            effect.moveWindowToDesktop(
                                                drop.source.win,
                                                spaceTile.modelData);
                                            drop.accepted = true;
                                        } else {
                                            drop.accepted = false;
                                        }
                                    }
                                }
                                Rectangle {
                                    visible: spaceHover.hovered
                                        && screen.desktopList.length > 1
                                    anchors.top: parent.top
                                    anchors.left: parent.left
                                    anchors.margins: 4
                                    width: 24; height: 24; radius: 12
                                    z: 20
                                    color: Qt.rgba(0, 0, 0, 0.55)
                                    Accessible.role: Accessible.Button
                                    Accessible.name: "Remove "
                                        + spaceTile.spaceName
                                    Text {
                                        anchors.centerIn: parent
                                        text: "×"
                                        textFormat: Text.PlainText
                                        color: "white"
                                        font.family: "Inter"
                                        font.pixelSize: 14
                                    }
                                    MouseArea {
                                        anchors.fill: parent
                                        anchors.margins: -4
                                        onClicked:
                                            effect.removeDesktop(
                                                spaceTile.modelData)
                                    }
                                }
                                HoverHandler { id: spaceHover }
                            }
                            Text {
                                id: spaceNameText
                                anchors.top: preview.bottom
                                anchors.topMargin: 5
                                anchors.horizontalCenter:
                                    parent.horizontalCenter
                                width: screen.stripTileW + 12
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight
                                text: spaceTile.spaceName
                                textFormat: Text.PlainText
                                color: effect.ink
                                font.family: "Inter"
                                font.pixelSize: 12
                                font.weight: spaceTile.isCurrent
                                    ? Font.DemiBold : Font.Normal
                                style: Text.Outline
                                styleColor: effect.labelOutline
                            }
                        }
                    }
                    // "+" new Space; disabled at the 16 cap (F3),
                    // also a drop target like macOS.
                    Item {
                        width: screen.stripTileW
                        height: screen.stripTileH + 24
                        opacity: screen.atDesktopCap ? 0.35 : 1
                        activeFocusOnTab: !screen.atDesktopCap
                        Accessible.role: Accessible.Button
                        Accessible.name: "New Space"
                        Accessible.description: screen.atDesktopCap
                            ? "Maximum number of Spaces reached" : ""
                        Rectangle {
                            id: plusTile
                            width: screen.stripTileW
                            height: screen.stripTileH
                            radius: 8
                            color: plusHover.hovered
                                    || plusDrop.containsDrag
                                ? Qt.rgba(1, 1, 1, 0.28)
                                : Qt.rgba(1, 1, 1, 0.14)
                            border.width: screen.focusZone === "strip"
                                    && screen.stripIndex
                                        === screen.desktopList.length
                                ? 3 : 1
                            border.color: effect.hairline
                            Text {
                                anchors.centerIn: parent
                                text: "+"
                                textFormat: Text.PlainText
                                color: effect.ink
                                font.family: "Inter"
                                font.pixelSize: 34
                                font.weight: Font.Light
                            }
                            MouseArea {
                                anchors.fill: parent
                                enabled: !screen.atDesktopCap
                                onClicked: {
                                    var d = effect.createDesktop();
                                    if (d) effect.switchToDesktop(d);
                                }
                            }
                            DropArea {
                                id: plusDrop
                                anchors.fill: parent
                                keys: ["glass-mission-window"]
                                onDropped: drop => {
                                    var d = screen.atDesktopCap
                                        ? null : effect.createDesktop();
                                    if (d && drop.source
                                            && drop.source.win) {
                                        effect.moveWindowToDesktop(
                                            drop.source.win, d);
                                        drop.accepted = true;
                                    } else {
                                        // Refuse: the window springs
                                        // back, never swallowed (F3).
                                        drop.accepted = false;
                                    }
                                }
                            }
                            HoverHandler { id: plusHover }
                        }
                        Text {
                            anchors.top: plusTile.bottom
                            anchors.topMargin: 5
                            anchors.horizontalCenter:
                                parent.horizontalCenter
                            width: screen.stripTileW + 12
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: "New Space"
                            textFormat: Text.PlainText
                            color: effect.inkMuted
                            font.family: "Inter"
                            font.pixelSize: 12
                            style: Text.Outline
                            styleColor: effect.labelOutline
                        }
                    }
                }
            }
        }

        // ---- Window grid ----
        Item {
            id: gridArea
            anchors.top: strip.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: snapRow.top
            anchors.margins: 36
            scale: 0.97 + 0.03 * effect.present
            transformOrigin: Item.Center

            readonly property int count: screen.gridWindows.length
            readonly property int cols: count <= 1 ? 1
                : Math.ceil(Math.sqrt(count * width / Math.max(1, height)))
            readonly property int rows:
                Math.max(1, Math.ceil(count / Math.max(1, cols)))
            readonly property real cellW: width / Math.max(1, cols)
            // Floor cell height (F3): many windows scroll instead
            // of shrinking thumbnails to negative sizes.
            readonly property real cellH:
                Math.max(150, height / Math.max(1, rows))
            readonly property real minThumbW: 120

            Text {
                anchors.centerIn: parent
                visible: gridArea.count === 0
                text: "No windows on this Space"
                textFormat: Text.PlainText
                color: effect.inkMuted
                font.family: "Inter"
                font.pixelSize: 20
                style: Text.Outline
                styleColor: effect.labelOutline
            }

            Flickable {
                anchors.fill: parent
                contentWidth: width
                contentHeight: gridArea.rows * gridArea.cellH
                clip: true
                interactive: contentHeight > height
                flickableDirection: Flickable.VerticalFlick

                Repeater {
                    model: screen.gridWindows
                    delegate: Item {
                        id: thumb
                        required property var modelData
                        required property int index
                        readonly property var win: modelData
                        readonly property real aspect:
                            Math.max(0.3, Math.min(3.2,
                                (win.width || 800)
                                    / Math.max(1, win.height || 600)))
                        readonly property real maxW:
                            Math.max(gridArea.minThumbW,
                                     gridArea.cellW - 40)
                        readonly property real maxH:
                            Math.max(80, gridArea.cellH - 64)
                        width: Math.min(maxW, maxH * aspect)
                        height: width / aspect
                        readonly property real homeX:
                            (index % gridArea.cols) * gridArea.cellW
                            + (gridArea.cellW - width) / 2
                        readonly property real homeY:
                            Math.floor(index / gridArea.cols)
                                * gridArea.cellH
                            + (gridArea.cellH - height - 30) / 2
                        x: homeX
                        y: homeY
                        z: dragArea.drag.active ? 10 : 1
                        scale: dragArea.drag.active ? 1.04
                            : (thumbHover.hovered
                                && !effect.reduceMotion ? 1.02 : 1)
                        activeFocusOnTab: true
                        Accessible.role: Accessible.Button
                        Accessible.name: effect.captionFor(win)
                        Accessible.description:
                            (effect.onAllSpaces(win)
                                ? "On all Spaces. " : "")
                            + "Return to focus, Delete closes"
                        Accessible.checkable: true
                        Accessible.checked:
                            effect.keyboardIndex === index
                        Accessible.onPressAction:
                            effect.activateWindow(win)
                        // F1: a cancelled/failed drop restores the
                        // grid bindings drag.target broke.
                        function restoreHome() {
                            thumb.x = Qt.binding(
                                function () { return thumb.homeX; });
                            thumb.y = Qt.binding(
                                function () { return thumb.homeY; });
                        }
                        function cancelDrag() {
                            dragArea.dragged = false;
                            dragArea.cancelled = true;
                            thumb.restoreHome();
                        }
                        Behavior on scale {
                            NumberAnimation {
                                duration: effect.reduceMotion ? 0 : 140
                                easing.type: Easing.OutCubic }
                        }
                        Behavior on x {
                            enabled: !dragArea.drag.active
                            NumberAnimation { duration: effect.animMs
                                              easing.type: Easing.OutCubic }
                        }
                        Behavior on y {
                            enabled: !dragArea.drag.active
                            NumberAnimation { duration: effect.animMs
                                              easing.type: Easing.OutCubic }
                        }

                        Drag.active: dragArea.drag.active
                        Drag.keys: ["glass-mission-window"]
                        Drag.hotSpot.x: width / 2
                        Drag.hotSpot.y: height / 2

                        Rectangle {
                            anchors.fill: parent
                            anchors.margins: -6
                            radius: 14
                            color: Qt.rgba(0, 0, 0, 0.35)
                        }
                        Item {
                            anchors.fill: parent
                            clip: true
                            WindowThumbnail {
                                anchors.fill: parent
                                client: thumb.win
                            }
                            Rectangle {
                                anchors.fill: parent
                                radius: 10
                                color: "transparent"
                                border.width: thumbHover.hovered
                                    ? 3 : 1
                                border.color: thumbHover.hovered
                                    ? effect.ink : effect.hairline
                            }
                            // Distinct keyboard ring (F2): double
                            // ring, never the hover ring.
                            Rectangle {
                                id: keyboardRing
                                anchors.fill: parent
                                anchors.margins: -5
                                radius: 13
                                visible: screen.focusZone === "grid"
                                    && effect.keyboardIndex
                                        === thumb.index
                                color: "transparent"
                                border.width: 3
                                border.color: effect.ink
                                Rectangle {
                                    anchors.fill: parent
                                    anchors.margins: 3
                                    radius: 10
                                    color: "transparent"
                                    border.width: 1
                                    border.color: effect.labelOutline
                                }
                            }
                        }
                        // On-all-Spaces badge (F4): dragging one to
                        // a Space unpins it, so say so up front.
                        Rectangle {
                            visible: effect.onAllSpaces(thumb.win)
                            anchors.bottom: parent.bottom
                            anchors.right: parent.right
                            anchors.margins: 6
                            width: allSpacesText.width + 14
                            height: 20; radius: 10
                            color: Qt.rgba(0, 0, 0, 0.55)
                            Text {
                                id: allSpacesText
                                anchors.centerIn: parent
                                text: "All Spaces"
                                textFormat: Text.PlainText
                                color: "white"
                                font.family: "Inter"
                                font.pixelSize: 11
                            }
                        }
                        MouseArea {
                            id: dragArea
                            anchors.fill: parent
                            acceptedButtons:
                                Qt.LeftButton | Qt.MiddleButton
                            drag.target: thumb
                            drag.threshold: 10
                            property bool dragged: false
                            property bool cancelled: false
                            onPressed: {
                                dragArea.dragged = false;
                                dragArea.cancelled = false;
                                effect.snapTarget = thumb.win;
                                effect.keyboardIndex = thumb.index;
                                screen.focusZone = "grid";
                                effect.draggingThumb = thumb;
                            }
                            onPositionChanged:
                                if (dragArea.drag.active)
                                    dragArea.dragged = true
                            onClicked: mouse => {
                                if (dragArea.cancelled) return;
                                if (mouse.button === Qt.MiddleButton) {
                                    effect.closeWindow(thumb.win);
                                } else if (!dragArea.dragged) {
                                    effect.activateWindow(thumb.win);
                                }
                            }
                            onReleased: {
                                effect.draggingThumb = null;
                                if (dragArea.cancelled) {
                                    thumb.restoreHome();
                                    return;
                                }
                                if (thumb.Drag.target) {
                                    var accepted = thumb.Drag.drop();
                                    if (!accepted) thumb.restoreHome();
                                } else if (dragArea.dragged) {
                                    // Released over empty backdrop:
                                    // spring back (F1).
                                    thumb.restoreHome();
                                }
                            }
                            onCanceled: {
                                effect.draggingThumb = null;
                                thumb.restoreHome();
                            }
                        }
                        // Close on hover / keyboard selection.
                        // Declared after dragArea with z above it
                        // so the whole button is clickable (F1).
                        Rectangle {
                            id: closeBtn
                            visible: thumbHover.hovered
                                || effect.keyboardIndex === thumb.index
                            anchors.top: parent.top
                            anchors.left: parent.left
                            anchors.margins: -8
                            width: 28; height: 28; radius: 14
                            z: 20
                            color: Qt.rgba(0.25, 0.25, 0.28, 0.92)
                            border.width: 1
                            border.color: effect.hairline
                            Accessible.role: Accessible.Button
                            Accessible.name: "Close "
                                + effect.captionFor(thumb.win)
                            Text {
                                anchors.centerIn: parent
                                text: "×"; color: "white"
                                textFormat: Text.PlainText
                                font.family: "Inter"
                                font.pixelSize: 16
                            }
                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -4
                                onClicked:
                                    effect.closeWindow(thumb.win)
                            }
                        }
                        Text {
                            anchors.top: parent.bottom
                            anchors.topMargin: 8
                            anchors.horizontalCenter:
                                parent.horizontalCenter
                            width: Math.max(thumb.width, 160)
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: effect.captionFor(thumb.win)
                            textFormat: Text.PlainText
                            color: effect.ink
                            font.family: "Inter"
                            font.pixelSize: 13
                            style: Text.Outline
                            styleColor: effect.labelOutline
                            MouseArea {
                                anchors.fill: parent
                                onClicked:
                                    effect.activateWindow(thumb.win)
                            }
                        }
                        HoverHandler {
                            id: thumbHover
                            onHoveredChanged: if (hovered) {
                                effect.snapTarget = thumb.win;
                                effect.keyboardIndex = thumb.index;
                            }
                        }
                        Keys.onDeletePressed:
                            effect.closeWindow(thumb.win)
                    }
                }
            }
        }

        // ---- Snap-layout picker ----
        Item {
            id: snapRow
            anchors.bottom: parent.bottom
            anchors.left: parent.left
            anchors.right: parent.right
            height: 112
            // No live snap row behind the empty state (F8).
            visible: gridArea.count > 0
            transform: Translate {
                y: (1 - effect.present)
                    * (effect.reduceMotion ? 0 : 40)
            }
            readonly property var target: {
                effect.revision; return effect.snapWindow();
            }
            readonly property bool tileable:
                effect.isTileable(target)
            readonly property string snapTargetName: target
                ? effect.captionFor(target) : ""
            // Zones scale to narrow screens (F3).
            readonly property real zoneW: Math.min(52, Math.max(36,
                (width - 72) / 15 - 8))

            Rectangle {
                anchors.centerIn: parent
                width: snapFlow.width + 36
                height: 96
                radius: 20
                color: effect.panelBg
                border.width: 1
                border.color: effect.hairline
            }
            Text {
                anchors.top: parent.top
                anchors.topMargin: 10
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(parent.width - 72, 560)
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: snapRow.target
                    ? (snapRow.tileable
                        ? "Tile: " + snapRow.snapTargetName
                        : snapRow.snapTargetName
                            + " cannot be tiled")
                    : "No window to tile"
                textFormat: Text.PlainText
                color: effect.inkMuted
                font.family: "Inter"
                font.pixelSize: 12
                style: Text.Outline
                styleColor: effect.labelOutline
            }
            Row {
                id: snapFlow
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 10
                anchors.horizontalCenter: parent.horizontalCenter
                spacing: 8
                opacity: snapRow.tileable ? 1 : 0.4
                Repeater {
                    model: effect.snapZones
                    delegate: Item {
                        id: zone
                        required property var modelData
                        required property int index
                        width: snapRow.zoneW; height: 56
                        activeFocusOnTab: snapRow.tileable
                        Accessible.role: Accessible.Button
                        Accessible.name: modelData.label
                            + (snapRow.snapTargetName
                                ? " — " + snapRow.snapTargetName : "")
                        Accessible.description: snapRow.tileable
                            ? "" : "Window cannot be tiled"
                        Accessible.onPressAction: effect.applySnap(
                            snapRow.target, modelData,
                            screen.targetScreen)
                        Rectangle {
                            anchors.horizontalCenter:
                                parent.horizontalCenter
                            width: snapRow.zoneW - 4; height: 34
                            radius: 6
                            color: Qt.rgba(1, 1, 1, 0.12)
                            border.width: zoneHover.hovered
                                    || zoneDrop.containsDrag
                                    || (screen.focusZone === "snap"
                                        && screen.snapIndex
                                            === zone.index)
                                ? 3 : 1
                            border.color: zoneHover.hovered
                                    || zoneDrop.containsDrag
                                    || (screen.focusZone === "snap"
                                        && screen.snapIndex
                                            === zone.index)
                                ? effect.ink : effect.hairline
                            Rectangle {
                                x: 3 + zone.modelData.rect[0]
                                    * (snapRow.zoneW - 10)
                                y: 3 + zone.modelData.rect[1] * 28
                                width: Math.max(5,
                                    zone.modelData.rect[2]
                                        * (snapRow.zoneW - 10) - 2)
                                height: Math.max(5,
                                    zone.modelData.rect[3] * 28 - 2)
                                radius: 3
                                color: zoneHover.hovered
                                        || zoneDrop.containsDrag
                                    ? Qt.rgba(1, 1, 1, 0.95)
                                    : Qt.rgba(1, 1, 1, 0.75)
                            }
                        }
                        Text {
                            anchors.bottom: parent.bottom
                            anchors.horizontalCenter:
                                parent.horizontalCenter
                            width: snapRow.zoneW + 12
                            horizontalAlignment: Text.AlignHCenter
                            elide: Text.ElideRight
                            text: zone.modelData.label
                            textFormat: Text.PlainText
                            color: effect.inkMuted
                            font.family: "Inter"
                            font.pixelSize:
                                effect.increaseContrast ? 11 : 10
                            style: Text.Outline
                            styleColor: effect.labelOutline
                        }
                        MouseArea {
                            anchors.fill: parent
                            hoverEnabled: true
                            enabled: snapRow.tileable
                            onClicked: effect.applySnap(
                                snapRow.target, zone.modelData,
                                screen.targetScreen)
                        }
                        DropArea {
                            id: zoneDrop
                            anchors.fill: parent
                            keys: ["glass-mission-window"]
                            onDropped: drop => {
                                if (drop.source && drop.source.win
                                        && effect.applySnap(
                                            drop.source.win,
                                            zone.modelData,
                                            screen.targetScreen))
                                    drop.accepted = true;
                                else
                                    drop.accepted = false;
                            }
                        }
                        HoverHandler { id: zoneHover }
                    }
                }
            }
        }
    }
}
