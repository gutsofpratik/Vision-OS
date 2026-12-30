// NO pragma ComponentBehavior: Bound here (GlassWindow/GlassIcon
// trap, glass-ui bdc695f): on Qt 6.4 a Loader cannot instantiate
// ANY bound sourceComponent -- "Cannot instantiate bound
// component outside its creation context", item stays null.
// Under Bound the launch-bounce animation and the
// app/stack-cell dwell bars silently never existed. Unbound, Loader captures of id.*
// work and delegates' required modelData/index still bind.
// Accesses stay id-qualified; the captures are what qmllint
// calls unqualified without Bound, so silence only that check.
// qmllint disable unqualified
import QtQuick
import QtQml
import QtQuick.Window
import GlassShell
import GlassUI as GlassUI
// Prototype Dock: floating clear-glass plate centred on the edge
// Settings > Desktop & Dock > Position on screen chose (bottom /
// left / right, shared customize/*, live; main.cpp re-anchors the
// layer surface to match), real app icons, separator before
// Downloads/Trash, running dots, warped-ruler magnification inward
// from a fixed plate (Dec 16 rule: plate thickness/edge never
// move). Video f-0010 is a 1280x720 frame: plate 984x57px
// (7.9% of frame height), icon 38px, pitch 45px, padding
// ~10px, radius ~17px, bottom margin ~3px. Those are
// PROPORTIONS, not fixed px: shipped as fixed 56/38/45 the
// Dock read chota on a taller VM screen (Pratik Dec 20
// 18:33 "Dock chota ho gaya hai"), so geometry scales by
// screen height / 720 (uiScale, floored 1, capped 1.6):
// 1080p -> plate 85, icon 57, pitch 68, radius 27. Dot band
// lives INSIDE the plate padding (video dot never touches
// the plate edge). All geometry below is
// along-axis (cellCentre/pointerX/hoverCentre run along the plate,
// whichever edge it is on) with the cross-axis derived from
// vertical/dockLeft, so one delegate set serves all three edges.
Window {
    id: win
    objectName: "dock"; visible: false; color: "transparent"
    opacity: ShellState.locked ? 0 : 1
    flags: Qt.FramelessWindowHint
    // Along-axis length; cross-axis surface grows inward (away
    // from the anchored edge) for tooltip/context menu while the
    // plate stays glued to its edge, never moving on screen.
    // 112: plate (56) + edge margin (8) + room for the tooltip
    // beside a fully magnified icon without clipping.
    // Length: row ((entries+2) cells at pitch + 1px separator)
    // + 8px plate end padding each side + 4px surface margins.
    // Screen-height proportion scale (see header): the
    // video frame is 720 tall; a 1080 VM gets 1.5x geometry
    // so the Dock occupies the same share of the screen.
    readonly property real uiScale: Math.max(1, Math.min(1.6,
        (win.bdScreenH > 0 ? win.bdScreenH : 720) / 720))
    // Fit-to-screen (batch719 F1): macOS shrinks Dock icons
    // when kept/running apps would overflow the edge; the
    // plate length was unbounded and end icons clipped off
    // -surface. fitScale only ever shrinks below the pref
    // size, exactly enough for the along-axis screen size.
    readonly property real fitScale: {
        var along = win.vertical ? win.bdScreenH : win.bdScreenW
        var avail = Math.max(120, along - 16 * win.uiScale)
        var needed = 25 * win.uiScale
            + (win.entries.length + 2) * 45 * win.uiScale
            * (win.baseIconSize + 7) / 45
        return Math.min(1, avail / Math.max(1, needed))
    }
    readonly property real dockLength:
        25 * win.uiScale * win.fitScale
        + (win.entries.length + 2) * win.pitch
    // Stay expanded while the context/stack exit fade runs
    // (opacity > 0.01), MenuBar grammar: keying thickness to
    // contextName/stackOpen alone collapsed the surface the
    // instant the dialog closed, clipping the still-fading
    // panel off-surface while publishRects kept publishing
    // its rect -- the KWin effect painted dark glass over
    // the band above the plate with no panel over it (black
    // trail behind the Dock right-click dialog, Pratik VM
    // Dec 20; the snap fix 30906e9 left this close path).
    // Imperative shown booleans (gen664): thickness and
    // publishRects keyed to opacity>0.01 kept the surface
    // expanded / rect published through the exit fade and
    // could stick if the fade never advanced (VM software
    // backend). contextShown/stackShown flip in
    // open/close, visible follows them directly.
    property bool contextShown: false
    property bool stackShown: false
    property bool previewShown: false
    readonly property bool tooltipShown: win.hoverLabel !== ""
        && (win.tipReady || win.hoverLarge)
        && win.contextName === ""
    // While dragging OUT, grow the surface inward so the
    // drag-out icon (and poof) stay on-surface past the
    // plate edge; plate stays glued to its edge. A plain
    // reorder drag must NOT resize the layer surface (or
    // churn the input mask via onHeightChanged) at drag
    // start: that resize lands mid-implicit-grab, and a
    // compositor grab cancel there kills the drag before
    // the first reorder move (gen727.1 QEMU: reorder and
    // drag-out both dead, tooltip/magnify alive). The
    // idle band already fits the icon until dragOut.
    readonly property real dockThickness: win.dragging
            && win.dragOut
            ? Math.max(112 * win.uiScale
                       + win.iconSize * 2.6,
                       win.contextShown || win.stackShown
                       || win.previewShown ? 340 * win.uiScale : 0)
            : win.contextShown
            || win.stackShown || win.previewShown
            ? Math.max(244 * win.uiScale, (win.vertical
                             ? Math.max(contextPanel.width,
                                        stackPanel.width,
                                        previewPanel.width)
                             : Math.max(contextPanel.height,
                                        stackPanel.height,
                                        previewPanel.height))
                            + win.iconSize + 54 * win.uiScale)
            : win.vertical && win.tooltipShown
              ? Math.max(112 * win.uiScale,
                         tooltip.width + win.iconSize
                         + 30 * win.uiScale)
              : 112 * win.uiScale
    width: win.vertical ? win.dockThickness : win.dockLength
    height: win.vertical ? win.dockLength : win.dockThickness
    // Surface size SNAPS: spring-animating the layer surface
    // left the context dialog + shadow trailing behind the
    // growing surface at VM frame rates (black trail behind
    // the Dock right-click dialog, Pratik Dec 20).
    // Per-rect refraction: the surface is 112px thick (plate 56 +
    // tooltip room) and grows for the context menu, so whole-surface
    // glass veiled/blurred the transparent band above the plate and
    // bent at the surface edge. Publish plate (+ tooltip/context
    // panel while shown) so Clear glass lives only on the plate,
    // wallpaper colour straight through everywhere else. Auto-hide
    // publishes the slid-out plate as-is: glass follows the sliver.
    property string _lastRectKey: ""
    // Returns true only when geometry actually changed
    // (0.5px quantised, matching ShellPrefs): rect timer
    // stops after unchanged ticks instead of spinning
    // 16x33ms re-publishing identical rects, and a
    // publish->resize->publish loop cannot sustain itself.
    function publishRects() {
        var out = []
        // Opposite corners: auto-hide slide, tooltip/context
        // scale springs move the QML geometry; unscaled width
        // left the bend behind for the whole animation.
        var pp = plate.mapToItem(null, 0, 0)
        var pq = plate.mapToItem(null, plate.width, plate.height)
        out.push([pp.x, pp.y, pq.x - pp.x, pq.y - pp.y,
                  plate.radius * (pq.x - pp.x) / plate.width])
        if (win.tooltipShown) {
            var tp = tooltip.mapToItem(null, 0, 0)
            var tq = tooltip.mapToItem(null, tooltip.width,
                                       tooltip.height)
            out.push([tp.x, tp.y, tq.x - tp.x, tq.y - tp.y,
                      tooltip.radius * (tq.x - tp.x) / tooltip.width])
        }
        if (win.contextShown) {
            var cp = contextPanel.mapToItem(null, 0, 0)
            var cq = contextPanel.mapToItem(null, contextPanel.width,
                                            contextPanel.height)
            out.push([cp.x, cp.y, cq.x - cp.x, cq.y - cp.y,
                      contextPanel.radius * (cq.x - cp.x)
                      / contextPanel.width])
        }
        if (win.previewShown) {
            var vp = previewPanel.mapToItem(null, 0, 0)
            var vq = previewPanel.mapToItem(null, previewPanel.width,
                                            previewPanel.height)
            out.push([vp.x, vp.y, vq.x - vp.x, vq.y - vp.y,
                      previewPanel.radius * (vq.x - vp.x)
                      / previewPanel.width])
        }
        if (win.stackShown) {
            var sp = stackPanel.mapToItem(null, 0, 0)
            var sq = stackPanel.mapToItem(null, stackPanel.width,
                                          stackPanel.height)
            out.push([sp.x, sp.y, sq.x - sp.x, sq.y - sp.y,
                      stackPanel.radius * (sq.x - sp.x)
                      / stackPanel.width])
        }
        var key = JSON.stringify(out.map(function(r) {
            return r.map(function(v) {
                return Math.round(v * 2) / 2 }) }))
        if (key === win._lastRectKey) return false
        win._lastRectKey = key
        ShellPrefs.publishGlassRects("dock", out)
        return true
    }
    // In-scene glass backdrop (GlassBackdrop): blurred +
    // refracted wallpaper inside the plate, video f-0010
    // recipe (Theme.dock*). The KWin effect is the correct
    // cross-window layer and paints the same recipe when it
    // actually renders the Dock -- its heartbeat file flips
    // effectPaintingDock and this layer stands down, so the
    // blur never doubles and app windows behind the Dock
    // refract through the compositor instead of being covered
    // by a wallpaper copy. QA overrides (desktop-proof):
    // backdropWallpaper/Screen/Surface pin the geometry the
    // harness composites at; empty/0/-1 = live session values.
    property string backdropWallpaper: ""
    property real backdropScreenW: 0
    property real backdropScreenH: 0
    property real backdropSurfaceX: -1
    property real backdropSurfaceY: -1
    property bool effectPaintingDock: false
    // Proof/diagnostics: in-scene backdrop actually painted.
    readonly property bool backdropPainted: plate.backdropPainted
    property string liveWallpaper: ""
    function refreshBackdrop() {
        win.liveWallpaper = ShellPrefs.wallpaperSource(
            false, Theme.light, "")
        win.effectPaintingDock =
            ShellPrefs.glassEffectDockActive()
    }
    // Gated on !locked (bug hunt Dec 22): refreshBackdrop does
    // prefs/file reads; polling every 15 s behind the lock
    // (Lane G gen647: 1.5 s poll forever on VM CPU; prefs/
    // theme/unlock Connections below refresh immediately,
    // this timer is only a fallback)
    // screen forever is pure wakeup. Unlock refreshes below.
    Timer { interval: 15000; repeat: true
            running: !ShellState.locked
            triggeredOnStart: true
            onTriggered: win.refreshBackdrop() }
    Connections { target: ShellState
                  function onLockedChanged() {
                      if (!ShellState.locked)
                          win.refreshBackdrop() } }
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() {
                      win.refreshBackdrop() } }
    // Built-in wallpaper pair follows appearance.
    Connections { target: Theme
                  function onLightChanged() {
                      win.refreshBackdrop() } }
    readonly property real bdScreenW: win.backdropScreenW > 0
        ? win.backdropScreenW : Screen.width
    readonly property real bdScreenH: win.backdropScreenH > 0
        ? win.backdropScreenH : Screen.height
    // Layer surface anchor (main.cpp): single edge anchor
    // centres the surface on the other axis.
    readonly property real bdSurfaceX: win.backdropSurfaceX >= 0
        ? win.backdropSurfaceX
        : win.vertical
          ? (win.dockLeft ? 0 : win.bdScreenW - win.width)
          : (win.bdScreenW - win.width) / 2
    readonly property real bdSurfaceY: win.backdropSurfaceY >= 0
        ? win.backdropSurfaceY
        : win.vertical
          ? (win.bdScreenH - win.height) / 2
          : win.bdScreenH - win.height
    property int rectTrackTicks: 0
    property int _rectUnchanged: 0
    // Input mask while grown (context/stack/preview): the
    // expanded invisible band must not swallow clicks meant
    // for the desktop/app behind it -- band clicks pass
    // through and dismiss via overlay-owner/activation,
    // mac grammar. Idle Dock keeps no mask (full surface),
    // so plate hover/auto-hide behaviour is unchanged.
    // Rects = plate + whichever panel is shown, window
    // coordinates, small margin for shadow-edge clicks.
    function updateInputMask() {
        // Auto-hidden (batch1017 F1): plate slid out but the
        // full invisible band still swallowed clicks meant
        // for the app/desktop behind it. Mask to the 6px
        // reveal strip only, mac grammar.
        if (win.autoHide && !win.revealed
                && win.contextName === "" && !win.stackOpen
                && !win.previewShown) {
            SurfaceHost.setInputRects(win, [win.vertical
                ? Qt.rect(win.dockLeft ? 0 : win.width - 6, 0,
                          6, win.height)
                : Qt.rect(0, win.height - 6, win.width, 6)])
            return
        }
        if (!win.contextShown && !win.stackShown
                && !win.previewShown) {
            SurfaceHost.setInputRects(win, [])
            return
        }
        var rects = []
        var items = [plate]
        if (win.contextShown) items.push(contextPanel)
        if (win.stackShown) items.push(stackPanel)
        if (win.previewShown) items.push(previewPanel)
        if (win.tooltipShown) items.push(tooltip)
        for (var i = 0; i < items.length; ++i) {
            var it = items[i]
            var pt = it.mapToItem(null, 0, 0)
            rects.push(Qt.rect(pt.x - 2, pt.y - 2,
                               it.width + 4, it.height + 4))
        }
        SurfaceHost.setInputRects(win, rects)
    }
    function trackRects() { win.updateInputMask()
                            win.rectTrackTicks = Theme.rectTrackTicks
                            win._rectUnchanged = 0
                            // Publish now, not in 33ms; only
                            // keep ticking while geometry moves.
                            if (win.publishRects())
                                rectTimer.restart()
                            else rectTimer.stop() }
    Timer { id: rectTimer; interval: Theme.rectTrackMs; repeat: true
            onTriggered: {
                if (win.publishRects()) win._rectUnchanged = 0
                else if (++win._rectUnchanged >= 2) { stop(); return }
                if (--win.rectTrackTicks <= 0) stop() } }
    onWidthChanged: win.trackRects()
    onHeightChanged: win.trackRects()
    onContextCentreChanged: win.updateInputMask()
    onStackPanelCentreChanged: win.updateInputMask()
    onContextNameChanged: { win.trackRects()
        if (win.contextName !== "") {
            win._ctxWasActive = win.active
            win._ctxOpenedAtMs = Date.now() } }
    onRevealedChanged: { win.trackRects()
                         if (win.revealed) Apps.refreshRunning()
                         // Plate slid away under a stationary
                         // pointer: no leave event may follow.
                         else win.clearHover() }
    // Settings ▸ Desktop & Dock (shared customize/*, live via watcher).
    // Default = video f-0010 density at the 720 reference:
    // 38px icon, 45px pitch (7px gap), 56px plate, scaled by
    // uiScale on taller screens. Slider maps 28..48px icons
    // at the reference height.
    property real baseIconSize: 38
    readonly property real prefIconSize: win.baseIconSize * win.uiScale
    readonly property real iconSize: win.prefIconSize * win.fitScale
    readonly property real pitch: win.iconSize
        + 7 * win.uiScale * win.fitScale
    // Cell = icon + 4, Grid spacing 3: cell + spacing = pitch.
    readonly property real cellWidth: win.iconSize
        + 4 * win.uiScale * win.fitScale
    readonly property real cellSpacing: 3 * win.uiScale * win.fitScale
    readonly property real plateThick: win.iconSize
        + 18 * win.uiScale * win.fitScale
    property bool magnify: true
    property real magAmount: 0.5
    property bool autoHide: false
    property bool indicators: true
    property bool animateOpening: true
    // Minimise windows into application icon: clicking the
    // front app's icon minimises its window into the icon
    // (System.minimiseFocusedWindow); clicking again launches/
    // raises it as usual.
    property bool minimiseIntoIcon: false
    // Trackpad > Force click and haptic feedback + Click
    // pressure: press-and-hold (force click) a Dock icon to
    // open its menu; the pressure slider sets how long the
    // press must be held (firmer = shorter). No haptic motor
    // is claimed -- the Settings row says so.
    property bool prefsApplied: false
    property bool showRecent: true
    property bool forceClick: true
    property real clickPressure: 0.5
    property bool forceClicked: false
    // Position on screen: "bottom" | "left" | "right" (picker
    // values). Unknown values fall back to bottom, never a
    // half-anchored plate.
    property string position: "bottom"
    readonly property bool vertical: win.position !== "bottom"
    readonly property bool dockLeft: win.position === "left"
    // Deferred: applying anchors in the change handler itself
    // raced the vertical/dockLeft and margin bindings settling
    // (offscreen smoke: "Cannot anchor to a null item" on side
    // edges, gone when the apply ran a tick later).
    onPositionChanged: { Qt.callLater(win.applyPlateAnchors)
                         win.clearHover()
                         win.trackRects() }
    // Settings > Appearance > Folder colour (Downloads stack).
    property string folderColour: "Automatic"
    property bool revealed: false
    function asBool(v, fallback) {
        if (v === undefined || v === null || v === "") return fallback
        return v === true || v === "true" || v === 1 || v === "1"
    }
    // Finite clamp: Math.min/max pass NaN through, and a
    // corrupt size/magnification/pressure pref poisoned
    // iconSize (whole Dock geometry NaN) until fixed by hand.
    function clamp01(v, fallback) {
        var n = Number(v)
        return isFinite(n) ? Math.min(1, Math.max(0, n)) : fallback
    }
    function refreshPrefs() {
        win.baseIconSize = 28 + 20 * win.clamp01(ShellPrefs.sharedGet(
            "customize/desktop-dock-size", 0.5), 0.5)
        win.magnify = win.asBool(ShellPrefs.sharedGet(
            "customize/desktop-dock-magnification", ""), true)
        win.magAmount = win.clamp01(ShellPrefs.sharedGet(
            "customize/desktop-dock-magnification-amount", 0.5), 0.5)
        // A stale pointerX would re-magnify around a ghost
        // point the moment the pref flips back on.
        if (!win.magnify) win.clearHover()
        win.autoHide = win.asBool(ShellPrefs.sharedGet(
            "customize/desktop-dock-automatically-hide-and-show-the-dock",
            ""), false)
        win.indicators = win.asBool(ShellPrefs.sharedGet(
            "customize/desktop-dock-show-indicators-for-open-applications",
            ""), true)
        win.animateOpening = win.asBool(ShellPrefs.sharedGet(
            "customize/desktop-dock-animate-opening-applications",
            ""), true)
        if (!win.animateOpening) win.launchingExec = ""
        if (!win.autoHide) win.revealed = false
        win.folderColour = String(ShellPrefs.sharedGet(
            "customize/appearance-folder-colour", "Automatic"))
        var pos = String(ShellPrefs.sharedGet(
            "customize/desktop-dock-position-on-screen", "bottom"))
        win.position = (pos === "left" || pos === "right")
                       ? pos : "bottom"
        // Accessibility > Hover text (a11y/*): holding Option
        // while hovering a Dock icon shows its label large.
        win.hoverTextOn = win.asBool(ShellPrefs.sharedGet(
            "a11y/accessibility-hover-text", ""), false)
        if (!win.hoverTextOn) win.hoverLarge = false
        win.minimiseIntoIcon = win.asBool(ShellPrefs.sharedGet(
            "customize/desktop-dock-minimise-windows-into-"
            + "application-icon", ""), false)
        win.forceClick = win.asBool(ShellPrefs.sharedGet(
            "customize/trackpad-force-click-and-haptic-feedback",
            ""), true)
        win.clickPressure = win.clamp01(ShellPrefs.sharedGet(
            "customize/trackpad-click-pressure", 0.5), 0.5)
        // Recent-apps membership is read in Apps.dock(); re-read
        // it when that toggle flips. refreshRunning() forces a
        // dock rebuild + /proc scan, and refreshPrefs runs on
        // EVERY shared-store write (Settings slider drags), so
        // gate it on the one value dock() actually depends on.
        var showRecent = win.asBool(ShellPrefs.sharedGet(
            "customize/desktop-dock-show-suggested-and-recent-apps-in-dock",
            ""), true)
        if (!win.prefsApplied || showRecent !== win.showRecent) {
            win.showRecent = showRecent
            Apps.refreshRunning()
        }
        win.prefsApplied = true
    }
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() { win.refreshPrefs() } }
    property real pointerX: -9999
    property string hoverLabel: ""
    // Exact hovered identity (batch719 F10): prefix compares
    // cleared "Mailbox" when "Mail" exited. Key = kind+id.
    property string hoverKey: ""
    // Keyboard focus ring (batch719 F4): index over entries
    // then Downloads/Trash; -1 = pointer-only. Stack/preview
    // grids carry their own index while open.
    property int kbIndex: -1
    property int kbStackIndex: -1
    property int kbCardIndex: -1
    property double menuPressAt: 0
    function kbCount() { return win.entries.length + 2 }
    function kbMove(dir) {
        if (win.stackOpen) {
            var n = win.stackItems.length
            if (n > 0) win.kbStackIndex = Math.max(0, Math.min(
                n - 1, (win.kbStackIndex < 0 ? 0
                        : win.kbStackIndex + dir)))
            return }
        if (win.previewShown) {
            var m = win.previewWindows.length
            if (m > 0) win.kbCardIndex = Math.max(0, Math.min(
                m - 1, (win.kbCardIndex < 0 ? 0
                        : win.kbCardIndex + dir)))
            return }
        win.kbIndex = Math.max(0, Math.min(win.kbCount() - 1,
            (win.kbIndex < 0 ? 0 : win.kbIndex + dir)))
        win.revealed = true
    }
    function kbJump(toEnd) {
        if (win.stackOpen)
            win.kbStackIndex = toEnd
                ? win.stackItems.length - 1 : 0
        else if (win.previewShown)
            win.kbCardIndex = toEnd
                ? win.previewWindows.length - 1 : 0
        else win.kbIndex = toEnd ? win.kbCount() - 1 : 0
    }
    function kbActivate() {
        if (win.stackOpen) {
            var it = win.stackItems[win.kbStackIndex]
            if (it) { win.closeStack(); Apps.openPath(it.path) }
            return }
        if (win.previewShown) {
            var w = win.previewWindows[win.kbCardIndex]
            if (w) { FocusedApp.focusWindow(w.internalId)
                     win.closePreview() }
            return }
        if (win.kbIndex < 0) return
        if (win.kbIndex >= win.entries.length)
            win.activateStack(win.kbIndex === win.entries.length
                              ? "Downloads" : "Trash")
        else { var e = win.entries[win.kbIndex]
               win.activateEntry(e.name, e.exec,
                   win.runningExecs[e.exec || e.name] === true) }
    }
    function kbContext() {
        if (win.kbIndex < 0 || win.stackOpen
                || win.previewShown) return
        if (win.kbIndex >= win.entries.length) {
            var nm = win.kbIndex === win.entries.length
                     ? "Downloads" : "Trash"
            win.openContext(nm, "", false,
                win.stackCentre(win.kbIndex - win.entries.length)
                + (win.vertical ? plate.y : plate.x),
                nm === "Trash" ? "trash" : "downloads")
        } else { var e = win.entries[win.kbIndex]
            win.openContext(e.name, e.exec || "",
                win.runningExecs[e.exec || e.name] === true,
                win.cellCentre(win.kbIndex)
                + (win.vertical ? plate.y : plate.x),
                "app", e.recent === true) }
    }
    property real hoverCentre: 0
    // Magnification reset (Pratik Dec 24: "dock me app open
    // krne ke baad bhi woh upar magnification dikhta").
    // Root: pointerX had exactly ONE reset -- plateHover
    // hovered->false -- but cellMouse.onPositionChanged
    // re-wrote pointerX on every move over the MAGNIFIED
    // icon, whose scaled hit area extends above the plate.
    // Moving up into the opened app crossed that extended
    // area: plateHover cleared pointerX, the next cell move
    // re-armed it, and once the pointer left the extended
    // area no further event ever cleared it -- enlarged
    // icon stuck up forever. Fixes: cell/stack pointer
    // writes are gated on plateHover.hovered (pointer
    // really over the plate), and every path that can lose
    // the pointer without a leave event (focus loss, lock,
    // overlay claim, auto-hide slide, drag end/cancel,
    // window map over the pointer) funnels through here.
    // Idempotent; next real move over the plate re-arms.
    function clearHover() {
        // Dec 27 gen734 weird selection after hover: mouse
        // press set kbIndex and nothing cleared it, so the
        // blue keyboard ring stayed on the icon forever.
        // Pointer leaving / launch / focus loss = no selection;
        // only kbMove/kbJump (keyboard) may set it again.
        win.kbIndex = -1
        win.pointerX = -9999
        win.hoverLabel = ""; win.hoverStack = ""
        win.hoverKey = ""
        win.hoverLarge = false
        previewHoverTimer.stop()
        if (win.dwellKey !== "") win.dwellCancel(win.dwellKey)
    }
    // Launcher drag-to-pin preview (ShellState channel):
    // global pointer -> plate along/cross coordinates.
    readonly property real extAlong: win.vertical
        ? ShellState.dockDragGlobalY - win.bdSurfaceY - plate.y
        : ShellState.dockDragGlobalX - win.bdSurfaceX - plate.x
    readonly property real extCross: win.vertical
        ? ShellState.dockDragGlobalX - win.bdSurfaceX - plate.x
        : ShellState.dockDragGlobalY - win.bdSurfaceY - plate.y
    readonly property bool extOverPlate:
        ShellState.dockDragActive && !win.dragging
        && win.extAlong >= -6
        && win.extAlong <= (win.vertical ? plate.height
                                         : plate.width) + 6
        && win.extCross >= -12
        && win.extCross <= (win.vertical ? plate.width
                                         : plate.height) + 12
    // Insertion slot among entries: cells whose centre is
    // left of the pointer, clamped to the pinned group
    // (never before Files, never into recents/stack).
    readonly property int extInsertIndex: Math.max(1, Math.min(
        win.lastPinnedIndex() + 1,
        Math.floor((win.extAlong - win.rowOrigin) / win.pitch
                   + 0.5)))
    function extShift(idx) {
        if (!win.extOverPlate) return 0
        return idx < win.extInsertIndex ? -win.pitch / 2
                                        : win.pitch / 2
    }
    function stackShift() {
        if (win.extOverPlate) return win.pitch / 2
        if (win.dragging && win.dragOut) return -win.pitch
        return 0
    }
    property bool _extWasOver: false
    function syncExternalHover() {
        // Auto-hide: dragging to the Dock edge reveals the
        // plate before the pointer can be over it.
        if (ShellState.dockDragActive && win.autoHide
                && !win.revealed) {
            var gx = ShellState.dockDragGlobalX
            var gy = ShellState.dockDragGlobalY
            if (win.vertical
                    ? (win.dockLeft ? gx < 24
                                    : gx > Screen.width - 24)
                    : gy > Screen.height - 24)
                win.revealed = true
        }
        if (win.extOverPlate) {
            win._extWasOver = true
            win.pointerX = Math.round(win.extAlong * 2) / 2
            if (win.autoHide) win.revealed = true
        } else if (win._extWasOver) {
            win._extWasOver = false
            if (!plateHover.hovered) {
                win.clearHover()
                if (win.autoHide) hideTimer.restart()
            }
        }
    }
    Connections { target: ShellState
        function onDockDragGlobalXChanged() {
            win.syncExternalHover() }
        function onDockDragGlobalYChanged() {
            win.syncExternalHover() }
        function onDockDragActiveChanged() {
            win.syncExternalHover() }
        function onDockDropRequested(exec, gx, gy) {
            ShellState.dockDropAccepted =
                win.dropExternal(exec, gx, gy) } }
    // Drop from the Launcher: pin at the insertion slot and
    // persist the order (setDockPinned + setDockOrder both
    // sync to disk; see appsmodel). Returns acceptance for
    // the Launcher's close-vs-stay decision.
    function dropExternal(exec, gx, gy) {
        if (!exec || win.execBin(exec) === "glass-files")
            return false
        var along = win.vertical ? gy - win.bdSurfaceY - plate.y
                                 : gx - win.bdSurfaceX - plate.x
        var cross = win.vertical ? gx - win.bdSurfaceX - plate.x
                                 : gy - win.bdSurfaceY - plate.y
        var alongMax = win.vertical ? plate.height : plate.width
        var crossMax = win.vertical ? plate.width : plate.height
        if (along < -6 || along > alongMax + 6
                || cross < -12 || cross > crossMax + 12)
            return false
        var insert = Math.max(1, Math.min(
            win.lastPinnedIndex() + 1,
            Math.floor((along - win.rowOrigin) / win.pitch
                       + 0.5)))
        // Order position counted BEFORE pinning (entries
        // refresh synchronously inside setDockPinned).
        var pos = 0
        for (var i = 0; i < insert && i < win.entries.length; ++i)
            if (win.isPinnedCell(win.entries[i])
                    && win.entries[i].exec !== exec)
                ++pos
        if (!Apps.setDockPinned(exec, true)) return false
        var list = []
        for (var j = 0; j < win.entries.length; ++j) {
            var e = win.entries[j]
            if (win.isPinnedCell(e) && e.exec !== exec)
                list.push(e.exec)
        }
        list.splice(Math.min(pos, list.length), 0, exec)
        Apps.setDockOrder(list)
        win._extWasOver = false
        win.clearHover()
        if (win.autoHide) hideTimer.restart()
        return true
    }
    property bool hoverTextOn: false
    property bool hoverLarge: false
    // Dwell control (Accessibility > Pointer Control, Theme live):
    // resting the pointer on an icon clicks it after a pause;
    // moving more than a few px restarts the pause, leaving
    // cancels, once per entry, never while the context menu is
    // open. The bar under the icon shows the pause filling.
    property string dwellKey: ""
    property real dwellProgress: 0
    property bool dwellDone: false
    property real dwellX: 0
    property real dwellY: 0
    property var dwellAction: null
    NumberAnimation { id: dwellAnim; target: win
        property: "dwellProgress"; from: 0; to: 1; duration: Theme.dwellMs
        onFinished: { win.dwellDone = true
            var action = win.dwellAction
            if (Theme.dwellControl && win.contextName === ""
                    && !win.stackOpen && !win.previewShown
                    && action)
                action() } }
    function dwellStart(key, x, y, action) {
        if (win.dwellKey !== key) win.dwellDone = false
        win.dwellKey = key; win.dwellX = x; win.dwellY = y
        win.dwellAction = action
        // Never under an open stack/preview either
        // (batch1017 F8: dwell toggled Downloads shut /
        // launched apps under the panel).
        if (Theme.dwellControl && !win.dwellDone
                && win.contextName === "" && !win.stackOpen
                && !win.previewShown)
            dwellAnim.restart()
    }
    function dwellMove(x, y) {
        if (win.dwellKey === "") return
        if (Math.abs(x - win.dwellX) > 8
                || Math.abs(y - win.dwellY) > 8)
            win.dwellStart(win.dwellKey, x, y, win.dwellAction)
    }
    function dwellCancel(key) {
        if (win.dwellKey !== key) return
        dwellAnim.stop(); win.dwellProgress = 0
        win.dwellKey = ""; win.dwellDone = false
        win.dwellAction = null
    }
    // Double-click coalescing (batch1017 F5): a mac-habit
    // double-click on Apps/Downloads toggled open->closed
    // and read as "click did nothing". Second toggle of
    // the same surface inside 600ms is swallowed.
    property string _lastToggleKey: ""
    property double _lastToggleAt: 0
    function toggleCoalesced(key) {
        var now = Date.now()
        if (win._lastToggleKey === key
                && now - win._lastToggleAt < 600) return true
        win._lastToggleKey = key; win._lastToggleAt = now
        return false
    }
    function activateEntry(name, exec, running) {
        win.closePreview()
        win.closeContext()
        // Launch settles magnification at once (Pratik
        // Dec 25: opened app, icon stayed scaled up, click
        // outside crashed the shell). Pointer still over
        // the plate re-arms on its next move; nothing stale
        // is left for the click-away/focus-loss paths.
        win.clearHover()
        if (exec === "glass-launcher") {
            if (!win.toggleCoalesced("launcher"))
                ShellState.toggleLauncher()
            return }
        if (!exec) return
        if (win.minimiseIntoIcon && running === true
                && FocusedApp.appName === name
                && System.minimiseFocusedWindow())
            return // minimised into its icon; next click raises
        // Running foreign app: raise its windows instead of
        // spawning another instance. First-party glass-*
        // apps are resident single-instance: launchExec
        // forwards "show" to the resident process (instant
        // reopen, and the only route when its window is
        // hidden/unmapped after a red-dot close).
        if (win.execBin(exec).indexOf("glass-") !== 0
                && Apps.isRunningApp(exec) && Apps.raiseApp(exec))
            return
        if (running !== true && win.animateOpening) {
            win.launchingExec = exec; launchTimer.restart() }
        Apps.launchExec(exec)
    }
    // Downloads stack popover (macOS stack grammar, DomiLuebben
    // dock reference): click shows newest items in a grid above
    // the plate; click an item to open it, footer opens folder.
    property bool stackOpen: false
    property var stackItems: []
    property real stackPanelCentre: 0
    function closeStack() {
                            win.stackOpen = false
                            if (win.contextName === "")
                                ShellState.releaseOverlay("dock")
                            // Deferred collapse (see keyboardHold):
                            // surface stays expanded through the
                            // exit fade, shrinks on the timer --
                            // never inside click delivery.
                            if (win.stackShown)
                                stackDismissTimer.restart()
                            win.trackRects() }
    Timer { id: stackDismissTimer
            interval: Theme.popOutMs + 50
            onTriggered: { if (!win.stackOpen) {
                               win.stackShown = false
                               win.trackRects() } } }
    function activateStack(name) {
        win.closePreview()
        win.closeContext()
        if (name === "Trash") { win.closeStack(); Apps.openTrash(); return }
        if (win.toggleCoalesced("stack")) return
        if (win.stackOpen) { win.closeStack(); return }
        // Single overlay owner (ShellState, Dec 23 crash
        // family): stack/context claim "dock", closing menu /
        // panel / desktop menus before mapping.
        ShellState.claimOverlay("dock")
        win.stackItems = Apps.downloadsItems(12)
        if (win.stackItems.length === 0) {
            ShellState.releaseOverlay("dock")
            Apps.openDownloads(); return }
        if (win.dwellKey !== "") win.dwellCancel(win.dwellKey)
        win.revealed = true; hideTimer.stop()
        win.kbStackIndex = win.stackItems.length > 0 ? 0 : -1
        win.stackPanelCentre = win.stackCentreFor(0)
        win.hoverLabel = ""; win.hoverStack = ""
        stackDismissTimer.stop()
        win.stackShown = true
        win.stackOpen = true
        win.trackRects()
    }
    function stackCentreFor(index) {
        return win.stackCentre(index)
               + (win.vertical ? plate.y : plate.x)
    }
    // Drag grammar (Pratik Dec 24: "i cannot unpin apps
    // and drags app in the dock"). Three stacked roots:
    // (1) the move handler gated on mouse.button ===
    // Qt.LeftButton, but positionChanged events carry
    // button === Qt.NoButton (pressedButtons holds the
    // state) -- every move returned early, drag NEVER
    // started; (2) delta was computed in the scaled,
    // translated icon's LOCAL coords, so the icon chasing
    // the pointer cancelled its own delta (feedback
    // jitter) -- delta is plate-coordinate now; (3) no
    // drag-out unpin, no Launcher drag source, Files/
    // launcher excluded but recents could not be dragged
    // into the pinned group either. Mac grammar now:
    // press+move lifts the icon, neighbours spring aside,
    // drop settles + persists order; drag far out of the
    // plate and release = unpin with poof (drag back in
    // cancels); drag a running-only icon into the pinned
    // group = Keep in Dock at that slot. Files (Finder)
    // and Apps (Launchpad) stay fixed, like macOS.
    property bool dragging: false
    property bool dragJustEnded: false
    property double dragEndedAt: 0
    property int dragIndex: -1
    property int dragTarget: -1
    property real dragDelta: 0
    property real dragCrossShift: 0
    property bool dragOut: false
    // The release click after a drag must not launch; but
    // a release OUTSIDE the cell delivers no click, and
    // the stale flag used to eat the next genuine click.
    Timer { id: dragJustEndedTimer; interval: 400
            onTriggered: win.dragJustEnded = false }
    // Poof on drag-out unpin (mac smoke puff): plate-level
    // so it survives the delegate leaving the model.
    property real poofAlong: 0
    property real poofCross: 0
    property real poofProgress: 1
    NumberAnimation { id: poofAnim; target: win
        property: "poofProgress"; from: 0; to: 1; duration: 420
        easing.type: Easing.OutQuad }
    function startPoof(along, cross) {
        if (Theme.reduceMotion) return
        win.poofAlong = along
        win.poofCross = win.vertical && win.dockLeft
            ? Math.min(cross, plate.width + 44 * win.uiScale)
            : Math.max(cross, -44 * win.uiScale)
        poofAnim.restart()
    }
    function isPinnedCell(e) {
        return e && e.exec && e.exec !== "glass-launcher"
               && e.recent !== true
    }
    function isDraggableCell(e) {
        return e && e.exec && e.exec !== "glass-launcher"
               && win.execBin(e.exec) !== "glass-files"
    }
    function lastPinnedIndex() {
        for (var i = win.entries.length - 1; i >= 0; --i)
            if (win.isPinnedCell(win.entries[i])) return i
        return 0
    }
    function dragShift(idx) {
        if (!win.dragging) return win.extShift(idx)
        if (idx === win.dragIndex) return win.dragDelta
        // Dragged out: neighbours close the gap (unpin
        // preview); dragging back in reopens it.
        if (win.dragOut)
            return idx > win.dragIndex ? -win.pitch : 0
        if (win.dragIndex < win.dragTarget
                && idx > win.dragIndex && idx <= win.dragTarget)
            return -win.pitch
        if (win.dragTarget < win.dragIndex
                && idx < win.dragIndex && idx >= win.dragTarget)
            return win.pitch
        return 0
    }
    function resetDrag() {
        win.dragging = false
        win.dragIndex = -1; win.dragTarget = -1
        win.dragDelta = 0; win.dragCrossShift = 0
        win.dragOut = false
    }
    function commitDrag(di, dt) {
        if (di < 0 || dt < 0 || di >= win.entries.length) return
        var dragged = win.entries[di]
        if (!win.isDraggableCell(dragged)) return
        if (dragged.recent === true) {
            // Running-only icon dropped in the pinned
            // group: Keep in Dock at that slot, persist
            // both lists. Dropped back in recents: no-op.
            if (dt < 1 || dt > win.lastPinnedIndex() + 1) return
            var posR = 0
            for (var k = 0; k < dt && k < win.entries.length; ++k)
                if (win.isPinnedCell(win.entries[k])) ++posR
            if (!Apps.setDockPinned(dragged.exec, true)) return
            var kept = []
            for (var m = 0; m < win.entries.length; ++m) {
                var ke = win.entries[m]
                if (win.isPinnedCell(ke)
                        && ke.exec !== dragged.exec)
                    kept.push(ke.exec)
            }
            kept.splice(Math.min(posR, kept.length), 0,
                        dragged.exec)
            Apps.setDockOrder(kept)
            return
        }
        if (dt === di) return
        var list = [], pos = 0
        for (var i = 0; i < win.entries.length; ++i) {
            var e = win.entries[i]
            if (!win.isPinnedCell(e) || i === di)
                continue
            list.push(e.exec)
            if (dt > di ? i <= dt : i < dt)
                ++pos
        }
        list.splice(pos, 0, dragged.exec)
        Apps.setDockOrder(list)
    }
    // Right-click context menu (mac Dock grammar, batch32):
    // apps get Open / Show in Files / Keep-or-Remove in Dock /
    // Hide + Quit when running -- every row backed by
    // AppsModel (quitApp SIGTERM, hideApp KWin minimise by
    // PID, setDockPinned persistence, showInFiles .desktop
    // folder). Running is re-checked fresh at right-click
    // (Apps.isRunningApp): the 15 s dot timer left just-opened
    // apps with no Quit/Hide at all (Pratik Dec 23). Trash keeps its
    // real count + Empty confirm; Downloads/Apps are Open-only
    // (their old disabled info rows said nothing actionable).
    property string contextName: ""
    // Keyboard-interactivity hold (context-dismiss crash
    // audit Dec 23): C++ watcher flips OnDemand<->None on
    // THIS, not contextName. Open sets it with the name;
    // close clears contextName logically at once but holds
    // keyboard + expanded surface until the exit fade ends
    // (dismiss timer), so dismiss is never a synchronous
    // shrink + keyboard flip + rect publish inside click
    // delivery -- Dock was the only dialog that collapsed
    // its layer surface in the click handler. Timer-based,
    // never opacity-keyed: gen664 removed opacity>0.01
    // stay-expanded because a stuck fade stuck the surface;
    // a timer always fires.
    property string keyboardHold: ""
    property string contextExec: ""
    property bool contextRunning: false
    property bool contextRecent: false
    // Name for labels, set BEFORE rebuild: contextName itself
    // must stay last (thickness/publishRects, trail fix).
    property string contextLabel: ""
    property real contextCentre: 0
    property string contextKind: "app" // app | downloads | trash
    property bool contextConfirmEmpty: false
    property string contextMessage: ""
    property var contextItems: []
    property int contextHighlight: -1
    property string contextLongest: ""
    TextMetrics { id: ctxMetrics; font.family: Theme.font
                  font.pixelSize: Theme.fontSize
                  text: win.contextLongest }
    function moveContext(dir) {
        var items = win.contextItems
        if (items.length === 0) return
        // From no selection Up = last row, Down = first
        // (batch1017 F3: -1-1 wrapped to second-last).
        var i = win.contextHighlight < 0
            ? (dir < 0 ? 0 : -1) : win.contextHighlight
        for (var step = 0; step < items.length; ++step) {
            i = (i + dir + items.length) % items.length
            if (items[i].enabled !== false) {
                win.contextHighlight = i; return }
        }
    }
    // Home/End jump to the first/last usable context row,
    // matching the menu bar's menu grammar.
    function jumpContext(toEnd) {
        var items = win.contextItems
        for (var step = 0; step < items.length; ++step) {
            var i = toEnd ? items.length - 1 - step : step
            if (items[i].enabled !== false) {
                win.contextHighlight = i; return }
        }
    }
    // Type-ahead (mac menu grammar, same as the menu bar):
    // typing "emp" highlights Empty Trash; the buffer decays
    // after a pause and a repeated letter cycles its matches
    // instead of searching for "eee". Disabled rows skip.
    property string typeBuffer: ""
    property double typeLastAt: 0
    function typeAhead(ch) {
        var now = Date.now()
        if (now - win.typeLastAt > 800) win.typeBuffer = ""
        win.typeLastAt = now
        win.typeBuffer += ch
        var buf = win.typeBuffer
        var cycle = buf.length > 1
        for (var k = 1; k < buf.length; ++k)
            if (buf.charAt(k) !== buf.charAt(0)) cycle = false
        var needle = cycle ? buf.charAt(0) : buf
        var items = win.contextItems
        var start = win.contextHighlight
        // A fresh multi-letter search includes the current row;
        // cycling / a first letter moves to the NEXT match.
        if (!(buf.length > 1 && !cycle)) start += 1
        for (var step = 0; step < items.length; ++step) {
            var i = (start + step + items.length) % items.length
            var it = items[i]
            if (it.enabled === false || !it.label) continue
            if ((it.labelLower || "").indexOf(needle) === 0) {
                win.contextHighlight = i
                return
            }
        }
    }
    function trashStatus() {
        return Apps.trashEmpty ? "Empty"
            : Apps.trashCount + (Apps.trashCount === 1 ? " item" : " items")
    }
    function rebuildContext() {
        win.rebuildContextItems()
        // Cache lowercase labels once per rebuild: type-ahead
        // lowercased every row label on every keystroke.
        win.contextLongest = ""
        for (var i = 0; i < win.contextItems.length; ++i) {
            win.contextItems[i].labelLower =
                (win.contextItems[i].label || "").toLowerCase()
            if ((win.contextItems[i].label || "").length
                    > win.contextLongest.length)
                win.contextLongest = win.contextItems[i].label }
    }
    function rebuildContextItems() {
        if (win.contextKind === "trash") {
            win.contextItems = [
                { label: "Open", action: "open", glyph: "folder-open" },
                { label: win.contextMessage !== "" ? win.contextMessage
                         : win.trashStatus(),
                  action: "", enabled: false, glyph: "info" },
                { label: win.contextConfirmEmpty
                         ? "Empty Trash permanently?" : "Empty Trash…",
                  action: win.contextConfirmEmpty ? "confirm-empty" : "empty",
                  glyph: "trash",
                  enabled: !Apps.trashEmpty } ]
        } else if (win.contextKind === "downloads"
                   || win.contextExec === "glass-launcher") {
            win.contextItems = [
                { label: "Open", action: "open", glyph: "folder-open" } ]
        } else {
            var items = [
                { label: "Open", action: "open", glyph: "folder-open" } ]
            if (win.windowsForExec(win.contextExec).length >= 2)
                items.push({ label: "Show All Windows",
                             action: "windows", glyph: "folder" })
            if (win.contextExec !== "") {
                items.push({ label: "Show in Files",
                             action: "show", glyph: "folder" })
                // Files is fixed in the Dock like Finder.
                // Compare by BIN: Exec is "/usr/bin/glass-files
                // %f" now, so the old bare-name check offered
                // Keep/Remove on Files itself.
                // Options > Open at Login (batch1017 F9):
                // mac primary route, same autostart file
                // Settings > Startup lists.
                items.push({ label: "Open at Login",
                             action: "login", glyph: "check",
                             checked: Apps.opensAtLogin(
                                 win.contextExec) })
                if (win.execBin(win.contextExec) !== "glass-files")
                    items.push(win.contextRecent
                        ? { label: "Keep in Dock", action: "keep",
                            glyph: "plus" }
                        : { label: "Remove from Dock",
                            action: "remove", glyph: "minus" })
                if (win.contextRunning) {
                    items.push({ label: "Hide " + win.contextLabel,
                                 action: "hide", glyph: "minus" })
                    items.push({ label: "Quit " + win.contextLabel,
                                 action: "quit", glyph: "x" })
                }
            }
            if (win.contextMessage !== "")
                items.unshift({ label: win.contextMessage,
                                action: "", enabled: false,
                                glyph: "info" })
            win.contextItems = items
        }
    }
    // Window previews (App Exposé grammar, Pratik Dec 23):
    // hovering an icon with 2+ open windows shows preview
    // cards above the Dock; click focuses that window, the
    // card's close button closes it. Window list comes from
    // the KWin reporter (FocusedApp.windows), matched to the
    // app by PID (Apps.pidsForApp) -- never by caption.
    property string previewName: ""
    property string previewExec: ""
    property string previewIcon: ""
    property real previewCentre: 0
    property var previewWindows: []
    // Preview wrap (batch719 F3): all windows, cards wrap
    // into rows/columns bounded by the surface/screen --
    // never slice(0,6) with a header claiming the total.
    readonly property int previewCols: {
        var n = Math.max(1, win.previewWindows.length)
        if (win.vertical) {
            var maxRows = Math.max(1, Math.floor(
                (win.dockLength - 40) / (114 * win.uiScale)))
            var byScreen = Math.max(1, Math.floor(
                (win.bdScreenW - win.plateThick - 60) / (166 * win.uiScale)))
            return Math.max(1, Math.min(n, byScreen,
                Math.ceil(n / maxRows))) }
        var byDock = Math.max(1, Math.floor(
            (win.dockLength - 16 + 10) / (166 * win.uiScale)))
        return Math.max(1, Math.min(n, 6, byDock))
    }
    readonly property int previewRows: Math.max(1, Math.ceil(
        win.previewWindows.length / win.previewCols))
    readonly property real previewCardH: {
        if (win.vertical) return 104 * win.uiScale
        var avail = win.bdScreenH - win.plateThick - 90
        return Math.max(56, Math.min(104 * win.uiScale,
            (avail - 30) / win.previewRows - 10))
    }
    function windowsForExec(exec) {
        if (!exec || exec === "glass-launcher") return []
        var pids = Apps.pidsForApp(exec)
        if (pids.length === 0) return []
        var out = []
        var wins = FocusedApp.windows
        for (var i = 0; i < wins.length; ++i)
            if (pids.indexOf(wins[i].pid) >= 0) out.push(wins[i])
        return out
    }
    function openPreview(name, exec, icon, centre, keyboard) {
        var wins = win.windowsForExec(exec)
        if (wins.length < 2) { win.closePreview(); return }
        win.previewName = name; win.previewExec = exec
        win.previewIcon = icon || ""; win.previewCentre = centre
        win.previewWindows = wins
        win.hoverLabel = ""; win.hoverKey = ""
        win.revealed = true; hideTimer.stop()
        win.kbCardIndex = 0
        win.previewShown = true
        // Opened from the context menu (Show All Windows):
        // hold keyboard so Esc/AT route works (F7). Hover
        // previews never steal typing from the app.
        if (keyboard) win.keyboardHold = name
        if (win.dwellKey !== "") win.dwellCancel(win.dwellKey)
        win.trackRects()
    }
    function closePreview() {
        var wasShown = win.previewShown
        win.previewShown = false
        if (win.contextName === "" && !win.stackOpen)
            win.keyboardHold = ""
        win.previewName = ""; win.previewExec = ""
        // Deferred: the preview card's own MouseArea delivers
        // through a previewWindows delegate; clearing the list
        // synchronously destroyed it mid-click (Dec 25 audit).
        Qt.callLater(function() {
            if (!win.previewShown) win.previewWindows = [] })
        // Republish glass rects + input mask: without this
        // the expanded band kept the preview rect/mask
        // until an unrelated geometry change (click-away
        // after launch hit a stale expanded surface).
        if (wasShown) win.trackRects()
    }
    Connections { target: FocusedApp
        function onWindowsChanged() {
            // App window mapped/raised: if the pointer is no
            // longer over the plate, magnification must not
            // survive on a stale pointerX (Dec 24).
            if (!plateHover.hovered && !win.dragging
                    && win.pointerX !== -9999)
                win.clearHover()
            if (!win.previewShown) return
            var wins = win.windowsForExec(win.previewExec)
            if (wins.length < 1) win.closePreview()
            else win.previewWindows = wins
        } }
    function execBin(exec) {
        var first = (exec || "").trim().split(/\s+/)[0] || ""
        var slash = first.lastIndexOf("/")
        return slash >= 0 ? first.substring(slash + 1) : first
    }
    function openContext(name, exec, running, centre, kind, recent) {
        // Fresh running state at click time, never the stale
        // dot-timer snapshot the delegate captured.
        if ((kind || "app") === "app" && exec
                && exec !== "glass-launcher")
            running = Apps.isRunningApp(exec)
        win.closePreview()
        win.closeStack()
        // Claim before mapping: top-bar menu / panel / desktop
        // menus close synchronously before this dialog shows.
        // Dock right-click dialog + click anywhere was a
        // Dec 23 crash report; two live overlays was the
        // mechanism. (After closeStack: its idle-release must
        // not clear the fresh claim.)
        ShellState.claimOverlay("dock")
        // Geometry/items first, contextName LAST: name drives
        // dockThickness + onContextNameChanged->publishRects,
        // so setting it first resized the surface twice (old
        // panel height, then rebuilt height) and published
        // the glass rect at the previous icon -- dark rect
        // trailing behind the dialog on open/switch.
        win.revealed = true; hideTimer.stop()
        win.contextExec = exec; win.contextLabel = name
        win.contextRunning = running; win.contextCentre = centre
        win.contextRecent = recent === true
        win.contextKind = kind || "app"
        win.contextConfirmEmpty = false; win.contextMessage = ""
        win.contextHighlight = -1; win.typeBuffer = ""
        win.hoverLabel = ""; win.hoverStack = ""
        if (win.contextKind === "trash") Apps.refreshTrash()
        win.rebuildContext()
        contextDismissTimer.stop()
        win.contextShown = true
        win.contextName = name
        win.keyboardHold = name
    }
    function closeContext() {
        // Logical close now (name/highlight/hover/overlay);
        // surface collapse + keyboard flip deferred to the
        // dismiss timer, after the exit fade and outside
        // click delivery (context-dismiss crash audit).
        win.contextName = ""; win.contextConfirmEmpty = false
        win.contextMessage = ""; win.contextHighlight = -1
        win.typeBuffer = ""
        win.hoverLabel = ""; win.hoverStack = ""
        if (!win.stackOpen) ShellState.releaseOverlay("dock")
        if (win.contextShown) contextDismissTimer.restart()
        else win.keyboardHold = ""
    }
    Timer { id: contextDismissTimer
            interval: Theme.popOutMs + 50
            // Never collapse the surface / flip keyboard
            // mid-drag (hold-then-drag closed the menu at
            // drag start): the resize + keyboard change
            // would land inside the implicit grab. The
            // timer re-fires after release (resetDrag
            // clears dragging; this restart chain ends
            // then), same pattern as hideTimer.
            onTriggered: { if (win.dragging) { restart(); return }
                           if (win.contextName === "") {
                               win.contextShown = false
                               win.keyboardHold = ""
                               win.trackRects() } } }
    function contextAction(action) {
        if (action === "empty") {
            // First click only arms the confirm row; nothing deleted.
            win.contextConfirmEmpty = true; win.contextMessage = ""
            win.rebuildContext(); return
        }
        if (action === "confirm-empty") {
            if (Apps.emptyTrash()) { win.closeContext(); return }
            win.contextConfirmEmpty = false
            win.contextMessage = "Couldn't empty Trash"
            win.rebuildContext(); return
        }
        var kind = win.contextKind, exec = win.contextExec
        if (action === "login") {
            if (Apps.setOpensAtLogin(exec,
                    !Apps.opensAtLogin(exec))) {
                win.closeContext(); return }
            win.contextMessage = "Couldn't update login items"
            win.rebuildContext(); return
        }
        if (action === "quit" || action === "keep"
                || action === "hide"
                || action === "remove" || action === "show") {
            var ok = action === "quit" ? Apps.quitApp(exec)
                : action === "hide" ? Apps.hideApp(exec)
                : action === "show" ? Apps.showInFiles(exec)
                : Apps.setDockPinned(exec, action === "keep")
            if (ok) { win.closeContext(); return }
            // Honest failure stays in the menu (Trash grammar),
            // never a silent dead click.
            win.contextMessage = action === "quit"
                ? "Couldn't quit " + win.contextLabel
                : action === "hide"
                ? "Couldn't hide " + win.contextLabel
                : action === "show" ? "Couldn't show in Files"
                : "Couldn't update Dock"
            win.rebuildContext(); return
        }
        if (action === "windows") {
            var nm = win.contextLabel, ex = win.contextExec
            var ct = win.contextCentre
            var ic = ""
            for (var i = 0; i < win.entries.length; ++i)
                if (win.entries[i].exec === ex)
                    ic = win.entries[i].icon || ""
            win.closeContext()
            win.openPreview(nm, ex, ic, ct, true)
            return
        }
        if (action !== "open") return
        win.closeContext()
        if (kind === "trash") Apps.openTrash()
        else if (kind === "downloads") Apps.openDownloads()
        else if (exec === "glass-launcher") ShellState.toggleLauncher()
        else if (exec) Apps.launchExec(exec)
    }
    property string hoverStack: ""
    Connections { target: Apps
        function onTrashChanged() {
            if (win.hoverStack === "Trash")
                win.hoverLabel = "Trash — " + win.trashStatus()
            if (win.contextName !== "" && win.contextKind === "trash")
                win.rebuildContext()
        } }
    // QA only (sandbox has no installed Glass apps / icon theme): when
    // qa/icon-dir points at the MacTahoe tree, show the pinned set with
    // those icons so the desktop can be screenshot-judged. Inert in a
    // real session, where Apps.dock resolves installed apps + theme.
    readonly property string qaIconDir: ShellPrefs.getString("qa/icon-dir", "")
    readonly property var qaPinned: [
        { name: "Files", icon: "apps/scalable/file-manager.svg" },
        { name: "Settings", icon: "apps/scalable/preferences-system.svg" },
        { name: "Terminal", icon: "apps/scalable/utilities-terminal.svg" },
        { name: "Text Editor", icon: "apps/scalable/text-editor.svg" },
        { name: "Calculator", icon: "apps/scalable/accessories-calculator.svg" },
        { name: "Photos", icon: "apps/scalable/photo.svg" },
        { name: "Store", icon: "apps/scalable/softwarecenter.svg" },
        { name: "Activity Monitor", icon: "apps/scalable/utilities-system-monitor.svg" } ]
    // App-menu (Launchpad) entry, mac Dock order: right after
    // Finder/Files. Synthetic shell entry, not an installed app:
    // MacTahoe app icon (view-app-grid via org.glassos.Launchpad
    // alias), click/dwell/Accessible toggles the Launcher.
    // running is NOT baked in: it flipped with the Launcher,
    // recreating this object, the entries array and therefore
    // every Dock delegate (icons re-decoded) on each toggle.
    // The delegate derives it live from ShellState instead.
    // Icon resolution must never strand this cell on the grey
    // letter tile (Pratik Dec 23 photo: "A" beside Files).
    // Real apps carry icon paths resolved during the async
    // scan; this synthetic entry resolves live, so it alone
    // broke when resolution raced the scan / the alias was
    // absent from the installed theme. Chain: alias ->
    // upstream name -> the shipped theme file by direct path
    // (stackIcon's proven fallback shape). The direct path
    // also paints correctly on first frame, before the icon
    // index lands.
    function launchpadIcon() {
        // Unconditional dependency on the async scan: the old
        // binding read Apps.dock only behind the qaIconDir
        // short-circuit, so in a real session it evaluated
        // once pre-scan and froze icon="" all session.
        var scanTick = Apps.count
        if (win.qaIconDir !== "" && Apps.dock.length === 0)
            return win.qaIconDir
                   + "/apps/scalable/view-app-grid.svg"
        var resolved = Apps.resolveIconName(
            "org.glassos.Launchpad")
        if (resolved === "")
            resolved = Apps.resolveIconName("view-app-grid")
        return resolved !== "" ? resolved
            : "/usr/share/icons/MacTahoe/apps/scalable/"
              + "view-app-grid.svg"
    }
    readonly property var launchpadEntry: ({
        name: "Apps", exec: "glass-launcher",
        running: false, recent: false,
        icon: win.launchpadIcon() })
    // Late resolution (scan lands after first paint) creates
    // a fresh entry object; entries[] still holds the old
    // one unless refreshed. Signal order between the binding
    // re-evaluation and onCountChanged is not guaranteed, so
    // refresh on the entry change itself (sig gate makes a
    // no-op refresh free).
    onLaunchpadEntryChanged: win.refreshEntries()
    // Running state lives outside the entries array: baking
    // it in meant any app start/quit handed the Repeater a
    // fresh model identity and recreated every cell delegate
    // (icons re-decoded) -- the launchpadEntry comment above
    // fixed this for launcherOpen, running was left. Delegates
    // read runningNow from this map; only its binding flips.
    readonly property var runningExecs: {
        var map = {}
        var dock = Apps.dock
        for (var i = 0; i < dock.length; ++i)
            if (dock[i].running)
                map[dock[i].exec || dock[i].name] = true
        if (dock.length === 0 && win.qaIconDir !== "")
            map["Files"] = true // QA fixture pinned set
        return map
    }
    property var entries: []
    property string _entriesSig: "\u0000"
    // Imperative refresh (Apps.countChanged / prefs): writing
    // the cache inside the entries binding was a binding loop
    // (render log Dec 19).
    function refreshEntries() {
        var base = Apps.dock.length > 0 ? Apps.dock
            : (win.qaIconDir !== "" ? win.qaPinned.map(function(p) {
                   return { name: p.name, exec: "",
                            running: p.name === "Files",
                            icon: win.qaIconDir + "/" + p.icon } })
               : [])
        // Signature over identity fields only (running is
        // excluded on purpose, see runningExecs): identical
        // dock = same array identity = delegates survive.
        var sig = win.launchpadEntry.icon
        for (var i = 0; i < base.length; ++i)
            sig += "\u0001" + base[i].name + "\u0002"
                + (base[i].exec || "") + "\u0002"
                + (base[i].icon || "") + "\u0002"
                + (base[i].recent ? "1" : "0")
        if (sig === win._entriesSig) return
        var out = base.slice()
        out.splice(Math.min(1, out.length), 0, win.launchpadEntry)
        win._entriesSig = sig
        win.entries = out
    }
    Connections { target: Apps
                  function onCountChanged() {
                      win.refreshEntries() } }
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() {
                      win.refreshEntries() } }
    // Magnification constants, computed once per size/amount
    // change instead of per icon per pointer move (scaleFor +
    // shiftFor run for every cell on every mouse pixel).
    // Measured (10fps sweep): default peak 1.22x, neighbours
    // ~1.1/1.03x; slider max peak 2.5x (25:53 wave). Piecewise
    // so amount 0.5 (default) = 1.22x and 1.0 = 2.5x exactly.
    // Mac peak: ~1.5x at the default amount (the old 1.22x
    // read as "magnification not working", Pratik Dec 23),
    // 2.5x at slider max, still visible at slider min.
    readonly property real magAmp: win.magAmount <= 0.5
        ? 0.15 + 0.7 * win.magAmount
        : 0.5 + 2.0 * (win.magAmount - 0.5)
    readonly property real magSigma: win.pitch
                                     * (0.85 + 0.35 * win.magAmount)
    // Neighbour displacement must clear the magnified icon's
    // extra half-width, or the peak overlaps its neighbours.
    readonly property real magPeak: win.magAmp * win.iconSize * 0.5
    readonly property real magShiftSigma: win.pitch * 1.6
    function scaleFor(centreX) {
        if (!win.magnify || Theme.reduceMotion) return 1
        var d = centreX - win.pointerX
        // Beyond 4 pitches the Gaussian is <0.001 of peak: skip
        // the exp for the far half of the Dock entirely.
        if (d > win.pitch * 4 || d < -win.pitch * 4) return 1
        var q = d / win.magSigma
        return 1 + win.magAmp * Math.exp(-q * q)
    }
    // Warped-ruler displacement: neighbours ease outward from the
    // magnified peak instead of being overlapped by it. Zero at the
    // peak and far away, max one pitch out; plate never moves.
    function shiftFor(centreX) {
        if (!win.magnify || Theme.reduceMotion) return 0
        var d = centreX - win.pointerX
        if (Math.abs(d) < 1 || Math.abs(d) > win.pitch * 3.2) return 0
        var q = (Math.abs(d) - win.pitch) / win.magShiftSigma
        var fall = Math.exp(-q * q)
        return Math.sign(d) * win.magPeak * fall
               * Math.min(1, Math.abs(d) / win.pitch)
    }
    // Identity is exec, never display name (batch1017
    // F10: duplicate Names shared dwell/bounce/badge).
    property string launchingExec: ""
    // Per-app notification badge count (video: red "1" on
    // Settings, scaling with magnification). Matched on
    // the notification desktop-entry when present; the
    // app-name fallback only when that name is unique in
    // the Dock, so duplicates never show each other's
    // count. Focus hide-badges honoured.
    function badgeFor(name, exec, desktopId) {
        if (Notifications.hideBadges) return 0
        var dup = 0
        for (var j = 0; j < win.entries.length; ++j)
            if (String(win.entries[j].name).toLowerCase()
                    === String(name).toLowerCase()) ++dup
        var n = 0, items = Notifications.items || []
        for (var i = 0; i < items.length; ++i) {
            var de = String(items[i].desktopEntry || "")
                .replace(/\.desktop$/, "").toLowerCase()
            if (de !== "") {
                if (de === String(desktopId || "").toLowerCase()
                        || de === win.execBin(exec).toLowerCase())
                    ++n
            } else if (dup <= 1
                    && String(items[i].app).toLowerCase()
                       === String(name).toLowerCase()) ++n
        }
        return n
    }
    Timer { id: launchTimer; interval: 2400
            onTriggered: win.launchingExec = "" }
    // Along-axis centres in plate coordinates (x for bottom,
    // y for left/right); scaleFor/shiftFor/pointerX share the axis.
    // Row origin along the plate, shared by every centre lookup
    // (was plate/row length reads + arithmetic per cell per
    // binding: scale, translate x and y each recomputed it).
    readonly property real rowOrigin:
        ((win.vertical ? plate.height : plate.width)
         - (win.vertical ? row.height : row.width)) / 2
         + win.cellWidth / 2
    function cellCentre(index) {
        return win.rowOrigin + index * win.pitch
    }
    function stackCentre(index) {
        return win.rowOrigin + win.entries.length * win.pitch
               + 1 + 2 * win.cellSpacing
               + index * win.pitch
    }
    // Plate cross-axis thickness per edge (anchors themselves
    // are declarative on the plate): imperative because opposing
    // anchors own the along-axis dimension and kill any
    // width/height binding on it (verified: a bound width stayed
    // at the bottom-dock length after switching to a side edge).
    // Read position directly: onPositionChanged can fire before
    // the vertical/dockLeft bindings re-evaluate.
    function applyPlateAnchors() {
        if (!plate) return
        if (win.position !== "bottom")
            plate.width = win.plateThick
        else plate.height = win.plateThick
    }
    onIconSizeChanged: {
        if (!plate) return
        if (win.vertical) plate.width = win.plateThick
        else plate.height = win.plateThick
    }
    function stackIcon(name) {
        if (win.qaIconDir !== "" && Apps.dock.length === 0)
            return "file://" + win.qaIconDir + "/places/scalable/"
                   + (name === "Trash" ? "user-trash.svg" : "folder-download.svg")
        // Trash artwork: base theme keeps user-trash-dark.svg;
        // MacTahoe-dark renames it to user-trash.svg and
        // MacTahoe-light has no places/ of its own, so the old
        // variant-dir fallback pointed at files that do not exist.
        // Resolve the theme name, fall back to the base theme path.
        var resolved = Apps.resolveIconName(name === "Trash"
            ? (Theme.light ? "user-trash" : "user-trash-dark")
            : "org.glassos.Downloads")
        return resolved !== "" ? "file://" + resolved
            : "file:///usr/share/icons/MacTahoe/places/scalable/"
              + (name === "Trash"
                 ? (Theme.light ? "user-trash.svg" : "user-trash-dark.svg")
                 : "folder-download.svg")
    }
    // Full-trash variant, layered over the empty icon only when it
    // actually loads: a theme without user-trash-full must degrade to
    // the empty icon + count badge, never a letter tile.
    function stackIconFull(name) {
        if (name !== "Trash" || Apps.trashEmpty) return ""
        if (win.qaIconDir !== "" && Apps.dock.length === 0)
            return "file://" + win.qaIconDir
                   + "/places/scalable/user-trash-full.svg"
        var resolved = Apps.resolveIconName(Theme.light
            ? "user-trash-full" : "user-trash-full-dark")
        return resolved !== "" ? "file://" + resolved
            : "file:///usr/share/icons/MacTahoe/places/scalable/"
              + (Theme.light ? "user-trash-full.svg"
                             : "user-trash-full-dark.svg")
    }
    function stackLabel(name) {
        return name === "Trash" ? "Trash — " + win.trashStatus() : name
    }
    // Running dots only; Trash is QFileSystemWatcher-driven in
    // AppsModel, and nobody sees the Dock while locked -- or
    // while auto-hide has it off-screen (reveal refreshes
    // immediately above, so dots are never stale when seen).
    // The /proc scan behind this was a permanent 3 s wakeup
    // even with the Dock hidden all day.
    Timer { interval: 15000; repeat: true // Lane H: was 3 s /proc scan
            running: !ShellState.locked
                     && (!win.autoHide || win.revealed
                         || win.contextName !== "")
            onTriggered: Apps.refreshRunning() }
    // Tooltip: hover 0 (Pratik Dec 20; video label <=200ms,
    // sweep switches instantly; hiding re-arms).
    property bool tipReady: false
    Timer { id: tipTimer; interval: Theme.dockTipMs
            onTriggered: if (win.hoverLabel !== "") win.tipReady = true }
    property string previewHoverName: ""
    property string previewHoverExec: ""
    property string previewHoverIcon: ""
    property real previewHoverCentre: 0
    property bool previewPanelHovered: false
    Timer { id: previewHoverTimer; interval: 650
            onTriggered: if (win.contextName === "")
                win.openPreview(win.previewHoverName,
                                win.previewHoverExec,
                                win.previewHoverIcon,
                                win.previewHoverCentre) }
    Timer { id: previewCloseTimer; interval: 450
            onTriggered: if (!win.previewPanelHovered)
                win.closePreview() }
    onHoverLabelChanged: {
        if (win.hoverLabel === "") { win.tipReady = false; tipTimer.stop() }
        else if (!win.tipReady) { if (Theme.dockTipMs === 0) win.tipReady = true; else tipTimer.restart() }
        win.trackRects()
    }
    // z above the plate (declared after, would cover the
    // batch100 shadow strip where it falls on the plate top);
    // context/stack clear the label, so no panel overlap.
    Rectangle { id: tooltip; z: 1; visible: win.tooltipShown
        opacity: 1
        scale: 1
        transformOrigin: win.vertical
                         ? (win.dockLeft ? Item.Left : Item.Right)
                         : Item.Bottom
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : 80
            easing.type: Easing.OutQuint } }
        // Bottom: centred over the icon. Side: beside the plate,
        // on the inward side (surface grows to fit, see
        // dockThickness).
        x: win.vertical
           ? (win.dockLeft ? plate.x + plate.width + 10
                           : plate.x - width - 10)
           : Math.max(2, Math.min(win.hoverCentre - width / 2,
                                  win.width - width - 2))
        // Snaps icon to icon (sweep switches instantly, above);
        // a spring glide trailed behind the hover.
        // Bottom: above the magnified icon top, whatever the
        // magnification. Side: centred on the icon along the
        // plate, clamped inside the surface with room for the
        // piece-shadow strip below (batch100: slack was 2, the
        // 10px strip would clip at the surface bottom for the
        // bottom-most icon; beak still tracks the icon centre).
        y: win.vertical
           ? Math.max(2, Math.min(win.hoverCentre - height / 2,
                                  win.height - height - 10))
           : plate.y + (plate.height + win.iconSize) / 2
             - win.iconSize * win.scaleFor(win.hoverCentre - plate.x)
             - 30 - (win.hoverLarge ? 22 : 0)
        readonly property real tipMaxWidth: win.vertical
            ? Math.max(80, win.bdScreenW - win.iconSize - 60)
            : Math.max(80, win.width - 4)
        width: Math.min(tipText.implicitWidth
                        + (win.hoverLarge ? 36 : 20) * win.uiScale,
                        tooltip.tipMaxWidth)
        height: (win.hoverLarge ? 46 : 24) * win.uiScale
        radius: height / 2
        color: Theme.glassStrong; border.color: Theme.hairline; border.width: 1
        Behavior on height { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
        // No tooltip shadow (Pratik Dec 24): pill + beak,
        // rim/hairline only, plate already shadowless.
        GlassEdge { anchors.fill: parent; radius: parent.radius; strong: true }
        // Beak: small triangle pointing at the hovered icon
        // (video tooltip), clipped to the outward half so no
        // border line crosses the pill. Tracks the icon centre
        // even when the pill clamps at a surface edge.
        Item { width: 12; height: 6; clip: true
            x: win.vertical
               ? (win.dockLeft ? tooltip.width - 1 : -5)
               : Math.max(10, Math.min(
                     win.hoverCentre - tooltip.x - 6,
                     tooltip.width - 22))
            y: win.vertical
               ? Math.max(6, Math.min(
                     win.hoverCentre - tooltip.y - 6,
                     tooltip.height - 18))
               : tooltip.height - 1
            rotation: win.vertical ? (win.dockLeft ? -90 : 90) : 0
            transformOrigin: Item.Center
            Rectangle { width: 9; height: 9; radius: 1.5
                x: 1.5; y: -5; rotation: 45
                color: Theme.glassStrong
                border.color: Theme.hairline; border.width: 1 } }
        // Batch58: pill floats on glassStrong over arbitrary
        // wallpaper; unhaloed white washed where the Trash
        // pill's right end crosses the lavender band in Dark
        // (same study-wallpaper harness; Light clean). Halo
        // recipe shared with the context panel below.
        // batch856: hover/context/preview/stack text is
        // attacker-controlled (app name, window caption,
        // Downloads file name) -- PlainText, never AutoText
        // markup that would fetch an <img> URL on hover.
        Text { id: tipText; anchors.centerIn: parent
               width: Math.min(implicitWidth,
                   tooltip.tipMaxWidth
                   - (win.hoverLarge ? 36 : 20) * win.uiScale)
               elide: Text.ElideRight
               horizontalAlignment: Text.AlignHCenter
               text: win.hoverLabel
               textFormat: Text.PlainText
               color: Theme.text; style: win.ctxTextStyle
               styleColor: win.ctxHalo; font.family: Theme.font
               font.pixelSize: (win.hoverLarge ? 28 : Theme.callout) * win.uiScale
               font.bold: win.hoverLarge } }
    // Dock plate casts NO shadow of its own (Pratik Dec 20,
    // video f-0010/f-0232): app windows and toolbar buttons
    // cast shadows, the clear Dock plate does not. Context /
    // stack panels below keep theirs.
    GlassPanel { id: plate; clearPlate: true; shadow: false
        backdropSource: win.effectPaintingDock ? ""
            : win.backdropWallpaper !== "" ? win.backdropWallpaper
            : win.liveWallpaper
        backdropFill: ShellPrefs.wallpaperFill(false)
        backdropScreenW: win.bdScreenW
        backdropScreenH: win.bdScreenH
        backdropPlateX: win.bdSurfaceX + plate.x
        backdropPlateY: win.bdSurfaceY + plate.y
        backdropSigma: Theme.dockBlurSigma * win.uiScale
        backdropBezel: Theme.dockBezel * win.uiScale
        backdropRimShift: Theme.dockRimShift * win.uiScale
        backdropSaturation: Theme.dockSaturation
        backdropRimExponent: Theme.dockRimExponent
        backdropRimSharp: Theme.dockRimSharp
        backdropSmooth: false // calibrated unsoftened rim (batch13)
        // Stretched along the chosen edge, fixed thickness
        // across it (applyPlateAnchors sets that dimension).
        anchors.left: (!win.vertical || win.dockLeft)
                      ? parent.left : undefined
        anchors.right: (!win.vertical || !win.dockLeft)
                       ? parent.right : undefined
        anchors.top: win.vertical ? parent.top : undefined
        anchors.bottom: parent.bottom
        // Along-edge end margins 4; edge margin 8, or auto-hide
        // slides the plate past its edge and the 6px reveal strip
        // on that edge brings it back. (The layer exclusive zone
        // stays reserved — main.cpp owns that; noted honestly in
        // Settings, windows don't reclaim the space yet.)
        readonly property bool plateHidden: win.autoHide
            && !win.revealed && win.contextName === ""
            && !win.stackOpen && !win.previewShown
        anchors.leftMargin: win.vertical && win.dockLeft
            ? (plate.plateHidden ? -(plate.width + 6)
                                 : 4 * win.uiScale)
            : 4 * win.uiScale
        anchors.rightMargin: win.vertical && !win.dockLeft
            ? (plate.plateHidden ? -(plate.width + 6)
                                 : 4 * win.uiScale)
            : 4 * win.uiScale
        anchors.topMargin: 4 * win.uiScale
        anchors.bottomMargin: win.vertical ? 4 * win.uiScale
            : plate.plateHidden ? -(plate.height + 6)
                                : 4 * win.uiScale
        Behavior on anchors.bottomMargin { enabled: !Theme.reduceMotion
            SpringAnimation {
            spring: Theme.springPanel; damping: Theme.springDamping
            epsilon: 0.25 } }
        Behavior on anchors.leftMargin { enabled: !Theme.reduceMotion
            SpringAnimation {
            spring: Theme.springPanel; damping: Theme.springDamping
            epsilon: 0.25 } }
        Behavior on anchors.rightMargin { enabled: !Theme.reduceMotion
            SpringAnimation {
            spring: Theme.springPanel; damping: Theme.springDamping
            epsilon: 0.25 } }
        // Cross-axis thickness for the bottom starting state;
        // applyPlateAnchors()/onIconSizeChanged keep it exact
        // on side edges (see there for why it is imperative).
        height: win.plateThick
        radius: Math.min(Theme.radiusDock * win.uiScale,
                         win.plateThick / 3)
        // Clear plate always (Theme.dockGlass): stylePlate's
        // Dark 0.92 slab / wallpaper wash made the VM Dock
        // dark in both modes; icon-widget style styles the
        // icons/widgets, not this glass (video f-0010).
        // Clear fallback (Pratik Dec 21 23:20 IST "Dock
        // transparent nahi ho rahi"): when neither the KWin
        // effect nor the in-scene backdrop is painting (VM
        // GPU/effect down, wallpaper unresolved), the 0.04
        // Clear whisper alone reads as NO plate at all --
        // icons floating on wallpaper. Firm the veil to a
        // visible clear-glass step until real glass paints;
        // still translucent, still mode-true (white whisper
        // Light, charcoal whisper Dark, never milky/slab).
        // Lane A Dec 22: fallback was a 0.30/0.34 slab -- in VM
        // (effect+Canvas both down) that IS the Dock, grey/opaque
        // vs f-0010 clear stripes-through. Whisper step only:
        // wallpaper shows even before blur lands, edge+icons
        // still read as a plate.
        color: (win.effectPaintingDock || plate.backdropPainted)
            ? Theme.dockGlass
            : Theme.light ? Qt.rgba(1, 1, 1, 0.08)
                          : Qt.rgba(0.08, 0.09, 0.11, 0.10)
        HoverHandler { id: plateHover
            // Plate coords along the plate, same space as
            // cellCentre()/stackCentre(): adding the plate offset
            // shifted the magnification peak 4px along.
            onPointChanged: {
                // Only while really over the plate: a point
                // update delivered on the way out (or while
                // an external drag owns the pointer) must
                // not re-arm magnification after clearHover.
                if (!hovered || win.dragging) return
                // Quantise to half px: sub-pixel pointer jitter
                // re-ran scaleFor/shiftFor for every cell.
                var v = Math.round((win.vertical
                    ? point.position.y : point.position.x) * 2) / 2
                if (v !== win.pointerX) win.pointerX = v
            }
            onHoveredChanged: { if (hovered) {
                                    win.revealed = true
                                    hideTimer.stop() }
                                else { if (!win.dragging)
                                           win.clearHover()
                                       hideTimer.restart() } } }
        Timer { id: hideTimer; interval: Theme.autoHideGraceMs
                onTriggered: {
                    // Never slide the plate away mid-drag;
                    // release/cancel re-arms the timer.
                    if (win.dragging) { restart(); return }
                    // Never slide away under an open stack/
                    // preview/context (batch719 F2).
                    if (win.stackOpen || win.previewShown
                            || win.contextName !== "") {
                        restart(); return }
                    if (!plateHover.hovered) {
                        win.revealed = false
                        win.clearHover() } } }
        // One column on a side edge, one row on the bottom;
        // delegates are square cells either way.
        Grid { id: row; anchors.centerIn: parent
            spacing: win.cellSpacing
            columns: win.vertical ? 1 : 100
            Repeater { model: win.entries
                delegate: Item { id: cell; required property var modelData
                    required property int index
                    width: win.cellWidth; height: win.iconSize + 2
                    // Screen-reader route to the icon click: the
                    // Dock surface takes no keyboard while idle
                    // (menu-bar grammar), so Accessible press --
                    // not Tab -- is how assistive tech launches.
                    Accessible.role: Accessible.Button
                    Accessible.name: cell.modelData.name
                        + (cell.modelData.recent === true
                           ? qsTr(", recent") : "")
                    readonly property bool runningNow:
                        cell.modelData.exec === "glass-launcher"
                            ? ShellState.launcherOpen
                            : win.runningExecs[cell.modelData.exec
                                               || cell.modelData.name]
                              === true
                    readonly property int badgeCount:
                        win.badgeFor(cell.modelData.name,
                                     cell.modelData.exec,
                                     cell.modelData.desktopId)
                    Accessible.description: {
                        var badge = cell.badgeCount
                        var note = badge > 0
                            ? qsTr("%1 notifications. ").arg(badge)
                            : ""
                        if (cell.modelData.exec === "glass-launcher")
                            return note + qsTr(
                                "Press to toggle the Apps launcher.")
                        if (win.minimiseIntoIcon && cell.runningNow
                                && FocusedApp.appName
                                   === cell.modelData.name)
                            return note + qsTr(
                                "Running, frontmost. Press to "
                                + "minimise into its icon.")
                        return note + (cell.runningNow
                            ? qsTr("Running. Press to open.")
                            : qsTr("Not running. Press to open."))
                    }
                    Rectangle { anchors.fill: parent; radius: 8
                        color: "transparent"; border.width: 2
                        border.color: Theme.focusRing
                        visible: win.kbIndex === cell.index }
                    Accessible.onPressAction: win.activateEntry(
                        cell.modelData.name, cell.modelData.exec,
                        cell.runningNow)
                    // Separator before the recent-apps group,
                    // across the plate at the group's first cell.
                    Rectangle {
                        width: win.vertical ? win.iconSize : 1
                        height: win.vertical ? 1 : win.iconSize
                        x: win.vertical ? (parent.width - width) / 2 : -4
                        y: win.vertical ? -4
                                        : (parent.height - height) / 2
                        color: Theme.chromeHairline; opacity: 1.0
                        visible: cell.modelData.recent === true
                            && (cell.index === 0
                                || win.entries[cell.index - 1].recent
                                   !== true) }
                    // One centre eval per delegate, shared by the
                    // scale + shift bindings below.
                    readonly property real centre:
                        win.cellCentre(cell.index)
                    // Cached once per delegate: the dwell bar's
                    // visible/width bindings used to rebuild
                    // "app:"+name and re-evaluate for EVERY cell
                    // on every dwell-progress tick.
                    readonly property string dwellKeyStr:
                        "app:" + (cell.modelData.exec || cell.modelData.name)
                    readonly property bool dwellTarget:
                        win.dwellKey === cell.dwellKeyStr
                    z: Math.round(iconRect.scale * 100)
                       + (win.dragging
                          && cell.index === win.dragIndex
                          ? 1000 : 0)
                    Rectangle { id: iconRect; anchors.centerIn: parent
                        width: win.iconSize; height: win.iconSize
                        radius: Theme.radiusMedia
                        // Plate while the icon loads/errors: never
                        // an empty hole in the Dock.
                        color: iconImg.status === Image.Ready
                               ? "transparent" : Theme.off
                        scale: win.scaleFor(cell.centre)
                               * (cellMouse.pressed && !win.dragging
                                  ? Theme.pressScale : 1.0)
                               * (win.dragging
                                  && cell.index === win.dragIndex
                                  ? (win.dragOut ? 0.85 : 1.08)
                                  : 1.0)
                        opacity: win.dragging
                                 && cell.index === win.dragIndex
                                 && win.dragOut ? 0.75 : 1
                        Behavior on opacity { NumberAnimation {
                            duration: Theme.reduceMotion ? 0 : 120 } }
                        transformOrigin: win.vertical
                            ? (win.dockLeft ? Item.Left : Item.Right)
                            : Item.Bottom
                        transform: Translate {
                            // Shift runs along the plate; bounce
                            // hops inward from the edge (bounce.y
                            // is the signed hop, negative = inward
                            // for bottom/right, flipped for left).
                            x: win.vertical
                               ? (win.dockLeft ? -bounce.y : bounce.y)
                                 + (win.dragging
                                    && cell.index === win.dragIndex
                                    ? win.dragCrossShift : 0)
                               : win.shiftFor(cell.centre)
                                 + win.dragShift(cell.index)
                            y: win.vertical
                               ? win.shiftFor(cell.centre)
                                 + win.dragShift(cell.index)
                               : bounce.y
                                 + (win.dragging
                                    && cell.index === win.dragIndex
                                    ? win.dragCrossShift : 0)
                            Behavior on x { enabled: !Theme.reduceMotion
                                && !win.vertical
                                && !(win.dragging
                                     && cell.index === win.dragIndex)
                                SpringAnimation {
                                spring: Theme.springDock
                                damping: Theme.springDamping
                                epsilon: 0.1 } }
                            // Side Dock shifts along y: it had
                            // NO spring, neighbours snapped.
                            Behavior on y { enabled: !Theme.reduceMotion
                                && win.vertical
                                && !(win.dragging
                                     && cell.index === win.dragIndex)
                                SpringAnimation {
                                spring: Theme.springDock
                                damping: Theme.springDamping
                                epsilon: 0.1 } } }
                        // Launch bounce until the app reports running
                        // (or the timer gives up): mac grammar, and
                        // honest feedback the click landed.
                        QtObject { id: bounce; property real y: 0 }
                        // Settings > Animate opening applications
                        // gates the bounce; clearing it (or the app
                        // reporting running) settles the icon back
                        // instead of freezing it mid-bounce.
                        readonly property bool bouncing:
                            win.animateOpening === true
                            && win.launchingExec === cell.modelData.exec
                            && cell.runningNow !== true
                            && Theme.reduceMotion !== true
                        onBouncingChanged: if (!bouncing) bounce.y = 0
                        Loader { active: iconRect.bouncing
                            sourceComponent: SequentialAnimation {
                            running: true
                            loops: Animation.Infinite
                            NumberAnimation { target: bounce; property: "y"
                                to: -win.iconSize * 0.55; duration: Theme.dockBounceUpMs
                                easing.type: Easing.OutQuad }
                            NumberAnimation { target: bounce; property: "y"
                                to: 0; duration: Theme.dockBounceDownMs
                                easing.type: Easing.OutBounce } } }
                        Behavior on scale { enabled: !Theme.reduceMotion
                            SpringAnimation {
                            spring: Theme.springDock
                            damping: Theme.springDamping; epsilon: 0.002 } }
                        // No icon shadow (Dec 24, f-0010:
                        // icons sit flat on the clear plate).
                        Text { textFormat: Text.PlainText; anchors.centerIn: parent
                               visible: iconImg.status === Image.Error || !cell.modelData.icon
                               text: visible
                                   ? cell.modelData.name.charAt(0) : ""
                               color: Theme.chromeInk; font.family: Theme.font
                               font.pixelSize: Theme.dockLetterSize * win.uiScale; font.bold: true }
                        Image { id: iconImg; anchors.centerIn: parent
                                width: win.iconSize; height: win.iconSize
                                source: cell.modelData.icon
                                        ? "file://" + cell.modelData.icon : ""
                                // 128 covers max size (48) at max
                                // magnification (2.5x = 120); the old
                                // 184 raster was software-scaled down
                                // to ~38-46 px every hover frame.
                                sourceSize.width: 128; sourceSize.height: 128
                                asynchronous: true }
                        Rectangle { id: appBadge
                            readonly property int badge:
                                cell.badgeCount
                            // Batch112: fade/scale in/out like
                            // CC/Widgets edit badges (109/111)
                            // instead of a one-frame pop when
                            // the count crosses 0. shownBadge
                            // retains the last count so the
                            // exit fade never reads "0".
                            property int shownBadge: 0
                            property real enter: 0
                            visible: opacity > 0.01
                            opacity: enter
                            scale: Theme.reduceMotion
                                ? 1 : 0.6 + 0.4 * enter
                            transformOrigin: Item.Center
                            Behavior on enter { NumberAnimation {
                                duration: appBadge.badge > 0
                                    ? Theme.popInMs
                                    : Theme.popOutMs
                                easing.type: Easing.OutQuint } }
                            onBadgeChanged: {
                                if (badge > 0) shownBadge = badge
                                enter = badge > 0 ? 1 : 0 }
                            Component.onCompleted: {
                                if (badge > 0) {
                                    shownBadge = badge; enter = 1 } }
                            anchors.right: parent.right
                            anchors.top: parent.top
                            anchors.rightMargin: -3
                            anchors.topMargin: -3
                            width: Math.max(16 * win.uiScale,
                                appBadgeText.implicitWidth + 8 * win.uiScale)
                            height: 16 * win.uiScale; radius: 8 * win.uiScale; color: "#ff3b30"
                            border.color: Theme.dockGlass
                            border.width: 1
                            Text { textFormat: Text.PlainText; id: appBadgeText
                                   anchors.centerIn: parent
                                   text: parent.shownBadge > 99
                                         ? "99+"
                                         : parent.shownBadge
                                   color: "white"
                                   font.family: Theme.font
                                   font.pixelSize: Theme.caption * win.uiScale
                                   font.bold: true } }
                        MouseArea { id: cellMouse; anchors.fill: parent
                            hoverEnabled: true
                            // A drag owns the pointer until
                            // release: no ancestor area may
                            // steal the grab mid-drag.
                            preventStealing: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            pressAndHoldInterval: win.forceClick
                                ? Math.round(950 - 650
                                             * win.clickPressure)
                                : 800
                            onPressAndHold: mouse => {
                                // A press that became a drag (or
                                // moved at all) must not pop the
                                // menu mid-drag.
                                if (!win.forceClick || win.dragging
                                        || pressMoved
                                        || mouse.button
                                           !== Qt.LeftButton)
                                    return
                                win.forceClicked = true
                                win.openContext(cell.modelData.name,
                                    cell.modelData.exec || "",
                                    cell.runningNow,
                                    win.cellCentre(cell.index)
                                    + (win.vertical ? plate.y
                                                    : plate.x),
                                    "app",
                                    cell.modelData.recent === true) }
                            // Press point in PLATE coordinates:
                            // local coords live inside the
                            // scaled/translated icon and cancel
                            // the drag delta (see drag grammar).
                            property real pressPlateAlong: 0
                            property bool pressMoved: false
                            onPressed: mouse => {
                                var pp = cellMouse.mapToItem(plate,
                                    mouse.x, mouse.y)
                                pressPlateAlong = win.vertical
                                    ? pp.y : pp.x
                                pressMoved = false
                                // Menu on PRESS, Ctrl-click =
                                // right-click (batch719 F5, mac
                                // grammar); release click is
                                // suppressed via menuPressAt.
                                if (mouse.button === Qt.RightButton
                                        || (mouse.button
                                            === Qt.LeftButton
                                            && (mouse.modifiers
                                                & Qt.ControlModifier)
                                               !== 0)) {
                                    win.menuPressAt = Date.now()
                                    win.openContext(
                                        cell.modelData.name,
                                        cell.modelData.exec || "",
                                        cell.runningNow,
                                        win.cellCentre(cell.index)
                                        + (win.vertical ? plate.y
                                                        : plate.x),
                                        "app",
                                        cell.modelData.recent
                                            === true)
                                    return }
                                // Holding an icon must not let
                                // the dwell timer launch it.
                                win.dwellCancel(
                                    "app:" + (cell.modelData.exec || cell.modelData.name))
                                previewHoverTimer.stop() }
                            onPositionChanged: mouse => {
                                var pp = cellMouse.mapToItem(plate,
                                    mouse.x, mouse.y)
                                var along = win.vertical ? pp.y : pp.x
                                var cross = win.vertical ? pp.x : pp.y
                                // Magnification pointer from the
                                // cell too (plate HoverHandler
                                // alone can be starved by child
                                // MouseAreas) -- but ONLY while
                                // the pointer is really over the
                                // plate. The magnified icon's
                                // scaled hit area extends above
                                // the plate; ungated writes from
                                // that band re-armed pointerX
                                // after plateHover cleared it and
                                // magnification stuck up after
                                // launching an app (Dec 24).
                                if (win.dragging
                                        && cell.index
                                           === win.dragIndex)
                                    win.pointerX = along
                                else if (plateHover.hovered)
                                    win.pointerX = Math.round(
                                        along * 2) / 2
                                win.hoverLarge = win.hoverTextOn
                                    && (mouse.modifiers
                                        & Qt.AltModifier) !== 0
                                if (!pressed) {
                                    win.dwellMove(mouse.x, mouse.y)
                                    return }
                                // positionChanged carries
                                // button === NoButton; the held
                                // state is pressedButtons. The
                                // old mouse.button gate returned
                                // on EVERY move: drag never
                                // started (Dec 24 root).
                                if ((mouse.pressedButtons
                                        & Qt.LeftButton) === 0
                                        || win.contextName !== ""
                                        || !win.isDraggableCell(
                                               cell.modelData))
                                    return
                                var delta = along - pressPlateAlong
                                // Distance dragged OUT of the
                                // plate on the inward side, and
                                // the icon's cross-axis follow.
                                var outDist = win.vertical
                                    ? (win.dockLeft
                                       ? cross - plate.width
                                       : -cross)
                                    : -cross
                                var crossShift = win.vertical
                                    ? (win.dockLeft
                                       ? Math.max(0, outDist)
                                       : Math.min(0, cross))
                                    : Math.min(0, cross)
                                if (Math.abs(delta) > 4
                                        || outDist > 4)
                                    pressMoved = true
                                if (!win.dragging
                                        && (Math.abs(delta) > 10
                                            || outDist > 10)) {
                                    // Hold-then-drag: the
                                    // press-and-hold (force
                                    // click, ~625 ms at the
                                    // default pressure) may
                                    // already have opened the
                                    // context menu before the
                                    // first move -- a slow
                                    // human, a laggy VM timer,
                                    // or a scripted drag that
                                    // holds before moving.
                                    // Dragging wins: close
                                    // the menu (its grown
                                    // surface / input mask /
                                    // keyboard flip must not
                                    // fight the grab) and
                                    // clear the force-click
                                    // flag so the release
                                    // click is judged as a
                                    // drag, not a menu hold.
                                    if (win.contextName !== "")
                                        win.closeContext()
                                    win.forceClicked = false
                                    win.dragging = true
                                    win.dragIndex = cell.index
                                    win.dragTarget = cell.index
                                    win.dragOut = false
                                    win.hoverLabel = ""
                                    win.closePreview()
                                    win.dwellCancel(
                                        "app:" + (cell.modelData.exec || cell.modelData.name))
                                }
                                if (win.dragging
                                        && win.dragIndex
                                           === cell.index) {
                                    win.dragDelta = delta
                                    win.dragCrossShift = crossShift
                                    win.dragOut = outDist
                                        > win.iconSize * 1.1
                                    var t = Math.round(cell.index
                                        + delta / win.pitch)
                                    if (win.entries[t]
                                            && win.entries[t].exec
                                               === "glass-launcher")
                                        t += t > win.dragIndex
                                             ? 1 : -1
                                    var tMax = cell.modelData.recent
                                            === true
                                        ? win.lastPinnedIndex() + 1
                                        : win.lastPinnedIndex()
                                    win.dragTarget = Math.max(1,
                                        Math.min(tMax, t))
                                } }
                            onReleased: mouse => {
                                // Release outside the cell
                                // delivers no click to clear
                                // forceClicked; clear it here
                                // or it eats the next genuine
                                // click (batch1017 F4).
                                if (mouse.x < 0 || mouse.y < 0
                                        || mouse.x > width
                                        || mouse.y > height)
                                    win.forceClicked = false
                                if (win.dragging
                                        && win.dragIndex
                                           === cell.index) {
                                    var di = win.dragIndex
                                    var dt = win.dragTarget
                                    var wasOut = win.dragOut
                                    var entry = cell.modelData
                                    var pp = cellMouse.mapToItem(
                                        plate, mouse.x, mouse.y)
                                    win.resetDrag()
                                    win.dragJustEnded = true
                                    win.dragEndedAt = Date.now()
                                    dragJustEndedTimer.restart()
                                    if (wasOut) {
                                        // Drag-out unpin + poof;
                                        // running apps stay as
                                        // running-only, not-running
                                        // leave. Recents snap back.
                                        if (win.isPinnedCell(entry)
                                                && Apps.setDockPinned(
                                                    entry.exec,
                                                    false))
                                            win.startPoof(
                                                win.vertical
                                                    ? pp.y : pp.x,
                                                win.vertical
                                                    ? pp.x : pp.y)
                                    } else win.commitDrag(di, dt)
                                }
                                if (!plateHover.hovered) {
                                    win.clearHover()
                                    if (win.autoHide)
                                        hideTimer.restart() } }
                            onCanceled: {
                                win.forceClicked = false
                                // Grab lost (window mapped over
                                // the pointer, surface hid, or
                                // the drag-out surface grow
                                // itself): never strand
                                // drag/hover state. Past the
                                // drag-out threshold the icon
                                // was already leaving the
                                // Dock; a cancel there is a
                                // release-out with no release
                                // event, so unpin instead of
                                // silently snapping back
                                // (gen727.1 drag-out FAIL).
                                // Inside the plate a cancel
                                // stays a plain abort.
                                if (win.dragging
                                        && win.dragIndex
                                           === cell.index) {
                                    if (win.dragOut
                                            && win.isPinnedCell(
                                                cell.modelData))
                                        Apps.setDockPinned(
                                            cell.modelData.exec,
                                            false)
                                    win.resetDrag()
                                    win.dragJustEnded = true
                                    win.dragEndedAt = Date.now()
                                    dragJustEndedTimer.restart()
                                }
                                if (!plateHover.hovered) {
                                    win.clearHover()
                                    if (win.autoHide)
                                        hideTimer.restart() } }
                            onEntered: {
                                if (win.dragging) return
                                win.previewHoverName = cell.modelData.name
                                win.previewHoverExec = cell.modelData.exec || ""
                                win.previewHoverIcon = cell.modelData.icon || ""
                                win.previewHoverCentre = win.cellCentre(cell.index)
                                    + (win.vertical ? plate.y : plate.x)
                                previewHoverTimer.restart()
                                win.hoverKey = "app:"
                                    + (cell.modelData.exec
                                       || cell.modelData.name)
                                win.hoverLabel = cell.modelData.name
                                + (cell.modelData.recent === true
                                   ? " (Recent)" : "")
                                win.hoverCentre = win.cellCentre(cell.index)
                                    + (win.vertical ? plate.y : plate.x)
                                if (cellMouse.pressed) return
                                var dwellName = cell.modelData.name
                                var dwellExec = cell.modelData.exec
                                var dwellRunning = cell.runningNow
                                win.dwellStart(
                                    "app:" + (dwellExec || dwellName),
                                    mouseX, mouseY, function() {
                                        win.activateEntry(
                                            dwellName, dwellExec,
                                            dwellRunning) }) }
                            // Clear in gaps/separator, not only on plate
                            // exit (tooltip stuck). Guarded so entering
                            // the next icon first is not undone.
                            onExited: { previewHoverTimer.stop()
                                previewCloseTimer.restart()
                                win.dwellCancel(
                                              "app:" + (cell.modelData.exec || cell.modelData.name))
                                if (win.hoverKey === "app:"
                                        + (cell.modelData.exec
                                           || cell.modelData.name)) {
                                    win.hoverKey = ""
                                    win.hoverLabel = "" }
                                // Left through the magnified
                                // icon's extended hit area:
                                // plateHover already cleared,
                                // make sure nothing re-armed.
                                if (!plateHover.hovered
                                        && !win.dragging)
                                    win.clearHover() }
                            onClicked: mouse => {
                                if (Date.now() - win.menuPressAt < 600
                                        && (mouse.button
                                            === Qt.RightButton
                                            || (mouse.modifiers
                                                & Qt.ControlModifier)
                                               !== 0))
                                    return
                                if (win.dragging) return
                                if (win.dragJustEnded
                                        && Date.now()
                                           - win.dragEndedAt < 400) {
                                    win.dragJustEnded = false
                                    return }
                                if (win.forceClicked) {
                                    // The press-and-hold already
                                    // opened the menu; the release
                                    // click must not also launch.
                                    win.forceClicked = false
                                    return }
                                if (mouse.button === Qt.RightButton)
                                    win.openContext(cell.modelData.name,
                                        cell.modelData.exec || "",
                                        cell.runningNow,
                                        win.cellCentre(cell.index)
                                        + (win.vertical ? plate.y
                                                        : plate.x),
                                        "app",
                                        cell.modelData.recent === true)
                                else win.activateEntry(
                                    cell.modelData.name,
                                    cell.modelData.exec,
                                    cell.runningNow) } }
                    }
                    // Running dot: fixed size/place, never magnified.
                    Rectangle { id: runDot
                        // Differentiate without colour: running is a
                        // bar, not just a dot. Sits in the edge gap
                        // beside the icon, never magnified.
                        // Batch114: fade/scale in/out like the
                        // app badge (112) instead of a one-frame
                        // pop when an app starts/quits or the
                        // indicators pref flips.
                        readonly property bool shown:
                            win.indicators && cell.runningNow
                        property real runEnter: 0
                        visible: opacity > 0.01
                        opacity: Theme.dockIndicatorOpacity * runEnter
                        scale: Theme.reduceMotion
                            ? 1 : 0.6 + 0.4 * runEnter
                        transformOrigin: Item.Center
                        Behavior on runEnter { NumberAnimation {
                            duration: runDot.shown
                                ? Theme.popInMs : Theme.popOutMs
                            easing.type: Easing.OutQuint } }
                        onShownChanged: runEnter = shown ? 1 : 0
                        Component.onCompleted:
                            if (shown) runEnter = 1
                        width: win.vertical ? 5
                            : Theme.differentiateWithoutColour ? 14 : 5
                        height: win.vertical
                            ? (Theme.differentiateWithoutColour
                               ? 14 : 5) : 5
                        radius: 2.5
                        color: Theme.chromeInk
                        x: win.vertical
                           ? (win.dockLeft ? -5 : parent.width + 1)
                           : (parent.width - width) / 2
                        y: win.vertical
                           ? (parent.height - height) / 2
                           : parent.height + 1 }
                    // Dwell pause filling under the icon.
                    // Loader-built only on the dwell target cell:
                    // every other cell carried the rectangle and
                    // its progress bindings for the whole session.
                    Loader { anchors.fill: parent
                        active: cell.dwellTarget
                        sourceComponent: Item { Rectangle { radius: 1.5
                            color: Theme.focusRing
                            width: win.vertical ? 3
                                   : win.iconSize * win.dwellProgress
                            height: win.vertical
                                    ? win.iconSize * win.dwellProgress : 3
                            x: win.vertical
                               ? (win.dockLeft ? -5 : parent.width + 1)
                               : (parent.width - width) / 2
                            y: win.vertical
                               ? (parent.height - height) / 2
                               : parent.height + 2
                            visible: win.dwellProgress > 0
                                     && !win.dwellDone } } }
                }
            }
            Rectangle { width: win.vertical ? win.iconSize : 1
                        height: win.vertical ? 1 : win.iconSize
                        // Separator must read on clear glass
                        // (batch4: hairline alpha vanished).
                        color: Theme.chromeHairline }
            Repeater { model: ["Downloads", "Trash"]
                delegate: Item { id: stackCell; required property string modelData
                    required property int index
                    width: win.cellWidth; height: win.iconSize + 2
                    Accessible.role: Accessible.Button
                    Accessible.name: win.stackLabel(stackCell.modelData)
                    Accessible.description: stackCell.modelData === "Trash"
                        ? qsTr("Press to open Trash in Files.")
                        : qsTr("Press to show recent Downloads.")
                    Rectangle { anchors.fill: parent; radius: 8
                        color: "transparent"; border.width: 2
                        border.color: Theme.focusRing
                        visible: win.kbIndex
                            === win.entries.length + stackCell.index }
                    Accessible.onPressAction:
                        win.activateStack(stackCell.modelData)
                    readonly property real centre:
                        win.stackCentre(stackCell.index)
                    readonly property string dwellKeyStr:
                        "stack:" + stackCell.modelData
                    readonly property bool dwellTarget:
                        win.dwellKey === stackCell.dwellKeyStr
                    z: Math.round(stackRect.scale * 100)
                    Rectangle { id: stackRect; anchors.centerIn: parent
                        width: win.iconSize; height: win.iconSize
                        radius: Theme.radiusMedia
                        color: stackIcon.status === Image.Ready
                               ? "transparent" : Theme.off
                        // No icon shadow (Dec 24, f-0010:
                        // icons sit flat on the clear plate).
                        Image { id: stackIcon; anchors.centerIn: parent
                                width: win.iconSize; height: win.iconSize
                                source: win.stackIcon(stackCell.modelData)
                                sourceSize.width: 128; sourceSize.height: 128
                                asynchronous: true }
                        // Folder colour: tint wash over the Downloads
                        // folder (Accent / Graphite; Automatic = none).
                        Rectangle { anchors.centerIn: parent
                            width: win.iconSize; height: win.iconSize
                            radius: Theme.radiusMedia
                            visible: stackCell.modelData === "Downloads"
                                && win.folderColour !== "Automatic"
                            color: win.folderColour === "Accent"
                                ? Qt.rgba(Theme.accent.r, Theme.accent.g,
                                          Theme.accent.b, 0.35)
                                : Qt.rgba(0.46, 0.46, 0.46, 0.45) } // neutral graphite
                        // Full state: full-trash icon when the theme
                        // ships one (see stackIconFull), count badge
                        // always -- empty vs full is never ambiguous.
                        Image { anchors.centerIn: parent
                                width: win.iconSize; height: win.iconSize
                                source: win.stackIconFull(stackCell.modelData)
                                sourceSize.width: 128; sourceSize.height: 128
                                asynchronous: true
                                visible: status === Image.Ready }
                        Rectangle { visible: stackCell.modelData === "Trash"
                                             && !Apps.trashEmpty
                            anchors.right: parent.right; anchors.top: parent.top
                            anchors.rightMargin: -3; anchors.topMargin: -3
                            width: Math.max(16 * win.uiScale, badgeText.implicitWidth + 8 * win.uiScale)
                            height: 16 * win.uiScale; radius: 8 * win.uiScale; color: "#ff3b30"
                            border.color: Theme.dockGlass; border.width: 1
                            Text { textFormat: Text.PlainText; id: badgeText; anchors.centerIn: parent
                                   text: Apps.trashCount > 99 ? "99+"
                                                              : Apps.trashCount
                                   color: "white"; font.family: Theme.font
                                   font.pixelSize: Theme.caption * win.uiScale; font.bold: true } }
                        Text { textFormat: Text.PlainText; anchors.centerIn: parent
                               text: stackCell.modelData.charAt(0)
                               color: Theme.text
                               visible: stackIcon.status === Image.Error
                               font.family: Theme.font; font.pixelSize: Theme.dockLetterSize * win.uiScale }
                        scale: win.scaleFor(stackCell.centre)
                               * (stackMouse.pressed ? Theme.pressScale : 1.0)
                        transformOrigin: win.vertical
                            ? (win.dockLeft ? Item.Left : Item.Right)
                            : Item.Bottom
                        transform: Translate {
                            x: win.vertical ? 0
                               : win.shiftFor(stackCell.centre)
                                 + win.stackShift()
                            y: win.vertical
                               ? win.shiftFor(stackCell.centre)
                                 + win.stackShift()
                               : 0
                            Behavior on x { enabled: !Theme.reduceMotion
                                && !win.vertical
                                SpringAnimation {
                                spring: Theme.springDock
                                damping: Theme.springDamping
                                epsilon: 0.1 } }
                            Behavior on y { enabled: !Theme.reduceMotion
                                && win.vertical
                                SpringAnimation {
                                spring: Theme.springDock
                                damping: Theme.springDamping
                                epsilon: 0.1 } } }
                        Behavior on scale { enabled: !Theme.reduceMotion
                            SpringAnimation {
                            spring: Theme.springDock
                            damping: Theme.springDamping; epsilon: 0.002 } }
                        // Dwell pause filling under the icon
                        // (Loader-built on the target only, as
                        // the app cells above).
                        Loader { anchors.fill: parent
                            active: stackCell.dwellTarget
                            sourceComponent: Item { Rectangle { radius: 1.5
                                color: Theme.focusRing
                                width: win.vertical ? 3
                                       : win.iconSize
                                         * win.dwellProgress
                                height: win.vertical
                                        ? win.iconSize
                                          * win.dwellProgress : 3
                                x: win.vertical
                                   ? (win.dockLeft ? -5
                                                   : parent.width + 1)
                                   : (parent.width - width) / 2
                                y: win.vertical
                                   ? (parent.height - height) / 2
                                   : parent.height + 2
                                visible: win.dwellProgress > 0
                                         && !win.dwellDone } } }
                        MouseArea { id: stackMouse; anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            pressAndHoldInterval: win.forceClick
                                ? Math.round(950 - 650
                                             * win.clickPressure)
                                : 800
                            onPressAndHold: mouse => {
                                if (!win.forceClick
                                        || mouse.button
                                           !== Qt.LeftButton)
                                    return
                                win.forceClicked = true
                                win.openContext(stackCell.modelData,
                                    "", false,
                                    win.stackCentre(stackCell.index)
                                    + (win.vertical ? plate.y
                                                    : plate.x),
                                    stackCell.modelData === "Trash"
                                        ? "trash" : "downloads") }
                            onPressed: mouse => {
                                win.dwellCancel(
                                    "stack:" + stackCell.modelData)
                                if (mouse.button === Qt.RightButton
                                        || (mouse.button
                                            === Qt.LeftButton
                                            && (mouse.modifiers
                                                & Qt.ControlModifier)
                                               !== 0)) {
                                    win.menuPressAt = Date.now()
                                    win.openContext(
                                        stackCell.modelData, "",
                                        false,
                                        win.stackCentre(
                                            stackCell.index)
                                        + (win.vertical ? plate.y
                                                        : plate.x),
                                        stackCell.modelData
                                            === "Trash"
                                            ? "trash" : "downloads")
                                } }
                            onPositionChanged: mouse => {
                                // Same gated pointer write as
                                // app cells (magnification over
                                // Downloads/Trash relied on
                                // plateHover alone before).
                                if (plateHover.hovered
                                        && !win.dragging) {
                                    var pp = stackMouse.mapToItem(
                                        plate, mouse.x, mouse.y)
                                    win.pointerX = Math.round(
                                        (win.vertical ? pp.y : pp.x)
                                        * 2) / 2 }
                                win.hoverLarge = win.hoverTextOn
                                    && (mouse.modifiers
                                        & Qt.AltModifier) !== 0
                                if (!pressed)
                                    win.dwellMove(mouse.x, mouse.y) }
                            onCanceled: {
                                if (!plateHover.hovered)
                                    win.clearHover() }
                            onEntered: {
                                if (stackCell.modelData === "Trash")
                                    Apps.refreshTrash()
                                win.hoverStack = stackCell.modelData
                                win.hoverKey = "stack:"
                                    + stackCell.modelData
                                win.hoverLabel =
                                    win.stackLabel(stackCell.modelData)
                                win.hoverCentre =
                                    win.stackCentre(stackCell.index)
                                    + (win.vertical ? plate.y : plate.x)
                                var dwellStack = stackCell.modelData
                                win.dwellStart(
                                    "stack:" + dwellStack,
                                    mouseX, mouseY, function() {
                                        win.activateStack(
                                            dwellStack) }) }
                            onExited: { win.dwellCancel(
                                            "stack:"
                                            + stackCell.modelData)
                                if (win.hoverKey === "stack:"
                                        + stackCell.modelData) {
                                          win.hoverKey = ""
                                          win.hoverStack = ""
                                          win.hoverLabel = "" }
                                if (!plateHover.hovered
                                        && !win.dragging)
                                    win.clearHover() }
                            onClicked: mouse => {
                                if (win.forceClicked) {
                                    win.forceClicked = false
                                    return }
                                if (Date.now() - win.menuPressAt < 600
                                        && (mouse.button
                                            === Qt.RightButton
                                            || (mouse.modifiers
                                                & Qt.ControlModifier)
                                               !== 0))
                                    return
                                if (mouse.button === Qt.RightButton
                                        || (mouse.modifiers
                                            & Qt.ControlModifier) !== 0)
                                    win.openContext(stackCell.modelData,
                                        "", false,
                                        win.stackCentre(stackCell.index)
                                        + (win.vertical ? plate.y
                                                        : plate.x),
                                        stackCell.modelData === "Trash"
                                            ? "trash" : "downloads")
                                // Real locations, not Files home:
                                // Trash -> trash:// in Files,
                                // Downloads -> the folder itself.
                                else win.activateStack(
                                    stackCell.modelData) } }
                    }
                }
            }
            // Launcher drag-to-pin ghost in the insertion
            // gap (neighbours part by pitch/2 via extShift).
            Item { id: extGhost; z: 2000
                visible: win.extOverPlate
                width: win.iconSize; height: win.iconSize
                readonly property real gapCentre: win.rowOrigin
                    + (win.extInsertIndex - 0.5) * win.pitch
                x: win.vertical ? (plate.width - width) / 2
                                : gapCentre - width / 2
                y: win.vertical ? gapCentre - height / 2
                                : (plate.height - height) / 2
                scale: 1.35; opacity: 0.92
                transformOrigin: win.vertical
                    ? (win.dockLeft ? Item.Left : Item.Right)
                    : Item.Bottom
                Image { anchors.centerIn: parent
                    width: win.iconSize; height: win.iconSize
                    source: ShellState.dockDragIcon
                        ? "file://" + encodeURI(ShellState.dockDragIcon) : ""
                    sourceSize.width: 128; sourceSize.height: 128
                    asynchronous: true }
                Text { textFormat: Text.PlainText; anchors.centerIn: parent
                    visible: !ShellState.dockDragIcon
                    text: ShellState.dockDragName.length > 0 ? String.fromCodePoint(ShellState.dockDragName.codePointAt(0)) : ""
                    color: Theme.chromeInk; font.family: Theme.font
                    font.pixelSize: Theme.dockLetterSize
                                    * win.uiScale
                    font.bold: true } }
            // Drag-out unpin poof: three smoke puffs expanding
            // and fading at the release point.
            Item { id: poof; z: 2001
                visible: poofAnim.running
                width: win.iconSize; height: win.iconSize
                x: win.vertical ? win.poofCross - width / 2
                                : win.poofAlong - width / 2
                y: win.vertical ? win.poofAlong - height / 2
                                : win.poofCross - height / 2
                Repeater { model: 3
                    Rectangle { required property int index
                        anchors.centerIn: parent
                        anchors.horizontalCenterOffset:
                            (index - 1) * win.iconSize * 0.28
                            * (0.4 + win.poofProgress)
                        anchors.verticalCenterOffset:
                            (index === 1 ? -1 : 1)
                            * win.iconSize * 0.14
                            * win.poofProgress
                        width: win.iconSize
                               * (0.45 + 0.75 * win.poofProgress)
                        height: width; radius: width / 2
                        color: Theme.chromeInk
                        opacity: (1 - win.poofProgress) * 0.4 } } }
        }
    }

    // Batch57: context panel floats on glassStrong (dark 0.42
    // Clear) over arbitrary wallpaper, but header + disabled
    // rows sat unhaloed at muted white 0.72 -- washed
    // grey-on-pale where the Trash menu's right edge crosses
    // the lavender band in Dark (same study-wallpaper harness;
    // Light clean; batch48/56 scouted it legible over indigo,
    // the pale-edge crossing is the gap). Same float recipe
    // as MenuBar dropdowns batch48: Dark muted ink white 0.88
    // (Increase Contrast / Light keep Theme.muted) +
    // Text.Outline black 0.65 halo on header/row ink +
    // DemiBold disabled rows in Dark only; Light dark ink +
    // Raised white halo + regular. Highlight rows keep
    // white-on-accent with no halo. No scrim/slab/invented
    // options, Clear/Tinted veil untouched, MacTahoe
    // unchanged.
    readonly property color ctxMuted: Theme.increaseContrast
        || Theme.light ? Theme.muted : Qt.rgba(1, 1, 1, 0.88)
    readonly property int ctxTextStyle: Theme.light
        ? Text.Raised : Text.Outline
    readonly property color ctxHalo: Theme.light
        ? Theme.menuTextHalo : Qt.rgba(0, 0, 0, 0.65)
    readonly property int ctxMutedWeight: Theme.light
        ? Font.Normal : Font.DemiBold
    // Context menu panel inward of the plate (above it on the
    // bottom edge, beside it on a side edge), spring in, Esc
    // closes.
    GlassPanel { id: contextPanel
        backdropSource: win.effectPaintingDock ? ""
            : win.backdropWallpaper !== "" ? win.backdropWallpaper
            : win.liveWallpaper
        backdropFill: ShellPrefs.wallpaperFill(false)
        backdropScreenW: win.bdScreenW
        backdropScreenH: win.bdScreenH
        backdropPlateX: win.bdSurfaceX + contextPanel.x
        backdropPlateY: win.bdSurfaceY + contextPanel.y
        visible: win.contextShown
        opacity: Theme.softwareGlass ? 1
                 : (win.contextName !== "" ? 1 : 0)
        scale: Theme.softwareGlass || win.contextName !== ""
               ? 1 : 0.96
        transformOrigin: win.vertical
                         ? (win.dockLeft ? Item.Left : Item.Right)
                         : Item.Bottom
        Behavior on opacity { NumberAnimation { duration: Theme.popInMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            NumberAnimation { duration: win.contextName !== ""
                              ? Theme.popInMs : Theme.popOutMs
                              easing.type: Easing.OutQuint } }
        // Menu metrics are LOGICAL px, never uiScale: uiScale
        // is the Dock plate's screen-height proportion only.
        // Multiplying the menu by it made right-click dialogs
        // balloon on tall screens (Pratik Dec 30: "dialog sare
        // bade aare hai scale ke hisab se set nhi hai") --
        // 1080p gave 300px wide, 42px rows, 19.5px font vs
        // MenuBar's fixed 13px/28px rows. Same fixed menu
        // grammar as MenuBar; Qt logical px already carry the
        // display scale. Width fits longest label + glyph
        // gutter (32) + margins (24), capped 360.
        width: Math.max(200, Math.min(
            ctxMetrics.width + 56,
            Math.min(360, win.vertical
                ? win.bdScreenW - win.plateThick - 40
                : win.bdScreenW - 16)))
        height: contextCol.implicitHeight + 12; radius: Theme.radiusMenu
        color: Theme.glassStrong
        x: win.vertical
           ? (win.dockLeft ? plate.x + plate.width + 10
                           : plate.x - width - 10)
           : Math.max(2, Math.min(win.contextCentre - width / 2,
                                  win.width - width - 2))
        // x/y snap to the icon (no glide trail behind dialog).
        // Side Dock bottom clamp leaves 14px, not 2: the
        // GlassPanel shadow stack falls 14px below the panel
        // (batch94-98 class), so a bottom icon's menu cut its
        // falloff hard at the surface edge. Bottom Dock is
        // unchanged -- there the shadow falls into the gap
        // over the plate inside the same surface (batch96).
        y: win.vertical
           ? Math.max(2, Math.min(win.contextCentre - height / 2,
                                  win.height - height - 14))
           : plate.y - height - 10
        Column { id: contextCol; anchors.left: parent.left
                 anchors.right: parent.right; anchors.top: parent.top
                 anchors.margins: 6; spacing: 0
            Repeater { model: win.contextItems
                Item { id: ctxItem; required property var modelData
                    required property int index
                    width: contextCol.width; height: 28
                    // Disabled options fade as a whole row
                    // (Pratik Dec 22); inert already.
                    opacity: ctxItem.modelData.enabled === false
                             ? Theme.menuDisabledOpacity : 1
                    // Menu rows for assistive tech: name + state,
                    // press runs the same action as click/Return.
                    // Disabled status rows stay readable, inert.
                    Accessible.role: Accessible.MenuItem
                    Accessible.name: ctxItem.modelData.label
                    Accessible.description:
                        ctxItem.modelData.enabled === false
                        ? qsTr("Unavailable")
                        : ctxItem.modelData.action === "login"
                          ? (ctxItem.modelData.checked
                             ? qsTr("On") : qsTr("Off"))
                          : (win.contextHighlight === ctxItem.index
                             ? qsTr("Highlighted") : "")
                    Accessible.onPressAction: {
                        if (ctxItem.modelData.enabled !== false)
                            win.contextAction(ctxItem.modelData.action)
                    }
                    Rectangle { anchors.fill: parent; radius: Theme.radiusChip
                        color: (ctxHover.hovered
                                || win.contextHighlight === ctxItem.index)
                               && ctxItem.modelData.enabled !== false
                               ? Theme.accent : "transparent"
                        Behavior on color { ColorAnimation {
                            duration: Theme.hoverMs } } }
                    Text { anchors.left: parent.left
                           anchors.leftMargin: 9
                           anchors.verticalCenter: parent.verticalCenter
                           visible: ctxItem.modelData.checked === true
                           text: "✓"; textFormat: Text.PlainText
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.fontSize }
                    GlassUI.GlassIcon { anchors.left: parent.left
                           visible: ctxItem.modelData.checked !== true
                           anchors.leftMargin: 9
                           anchors.verticalCenter: parent.verticalCenter
                           name: ctxItem.modelData.glyph || "info"
                           width: 15; height: 15
                           color: ctxItem.modelData.enabled !== false
                                  && (ctxHover.hovered
                                     || win.contextHighlight === ctxItem.index)
                                    ? "white" : Theme.text }
                    Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 32
                           anchors.right: parent.right; anchors.rightMargin: 10
                           elide: Text.ElideRight
                           anchors.verticalCenter: parent.verticalCenter
                           text: ctxItem.modelData.label
                           color: ctxItem.modelData.enabled !== false
                                  && (ctxHover.hovered
                                     || win.contextHighlight === ctxItem.index)
                                    ? "white" : Theme.text
                           style: (ctxHover.hovered
                                   || win.contextHighlight === ctxItem.index)
                                  && ctxItem.modelData.enabled !== false
                                  ? Text.Normal : win.ctxTextStyle
                           styleColor: win.ctxHalo
                           Behavior on color { ColorAnimation {
                               duration: Theme.hoverMs } }
                           font.family: Theme.font; font.pixelSize: Theme.fontSize
                           font.weight: Font.Normal }
                    HoverHandler { id: ctxHover
                        onHoveredChanged: if (hovered
                                && ctxItem.modelData.enabled !== false)
                            win.contextHighlight = ctxItem.index }
                    MouseArea { anchors.fill: parent
                        enabled: ctxItem.modelData.enabled !== false
                        onClicked: win.contextAction(
                                       ctxItem.modelData.action) } } }
        }
    }

    // Window preview panel (App Exposé): cards for the
    // hovered app's open windows, clear glass like the
    // context menu, no black trail (imperative shown +
    // published rect, same recipe as context/stack).
    GlassPanel { id: previewPanel
        backdropSource: win.effectPaintingDock ? ""
            : win.backdropWallpaper !== "" ? win.backdropWallpaper
            : win.liveWallpaper
        backdropFill: ShellPrefs.wallpaperFill(false)
        backdropScreenW: win.bdScreenW
        backdropScreenH: win.bdScreenH
        backdropPlateX: win.bdSurfaceX + previewPanel.x
        backdropPlateY: win.bdSurfaceY + previewPanel.y
        visible: win.previewShown
        opacity: Theme.softwareGlass ? 1
                 : (win.previewShown ? 1 : 0)
        scale: Theme.softwareGlass || win.previewShown ? 1 : 0.96
        transformOrigin: win.vertical
                         ? (win.dockLeft ? Item.Left : Item.Right)
                         : Item.Bottom
        Behavior on opacity { NumberAnimation { duration: Theme.popInMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            NumberAnimation { duration: Theme.popInMs
                              easing.type: Easing.OutQuint } }
        width: previewCol.implicitWidth + 16 * win.uiScale
        height: previewCol.implicitHeight + 16 * win.uiScale
        radius: Theme.radiusMenu * win.uiScale
        color: Theme.glassStrong
        x: win.vertical
           ? (win.dockLeft ? plate.x + plate.width + 10
                           : plate.x - width - 10)
           : Math.max(2, Math.min(win.previewCentre - width / 2,
                                  win.width - width - 2))
        y: win.vertical
           ? Math.max(2, Math.min(win.previewCentre - height / 2,
                                  win.height - height - 14))
           : plate.y - height - 10
        HoverHandler { onHoveredChanged: {
            win.previewPanelHovered = hovered
            if (!hovered) previewCloseTimer.restart()
            else previewCloseTimer.stop() } }
        Column { id: previewCol; anchors.centerIn: parent
                 spacing: 8
            Text { textFormat: Text.PlainText; text: win.previewName + " — "
                         + win.previewWindows.length + " windows"
                   color: win.ctxMuted
                   style: win.ctxTextStyle; styleColor: win.ctxHalo
                   font.family: Theme.font
                   font.pixelSize: Theme.subhead * win.uiScale; font.bold: true }
            Grid { columns: win.previewCols; spacing: 10 * win.uiScale
                Repeater { model: win.previewWindows
                    Item { id: card; required property var modelData
                        required property int index
                        width: 156 * win.uiScale; height: win.previewCardH
                        Rectangle { anchors.fill: parent; radius: 8
                            color: "transparent"; border.width: 2
                            border.color: Theme.focusRing
                            visible: win.kbCardIndex === card.index
                            z: 5 }
                        Accessible.role: Accessible.Button
                        Accessible.name: card.modelData.caption
                            || win.previewName
                        Accessible.onPressAction: {
                            FocusedApp.focusWindow(
                                card.modelData.internalId)
                            win.closePreview() }
                        Rectangle { anchors.fill: parent
                            radius: Theme.radiusChip
                            color: cardHover.hovered
                                ? Theme.accent : Theme.glassStrong
                            border.color: Theme.chromeHairline
                            border.width: 1
                            Behavior on color { ColorAnimation {
                                duration: Theme.hoverMs } } }
                        Image { anchors.top: parent.top
                                anchors.topMargin: 10
                                anchors.horizontalCenter:
                                    parent.horizontalCenter
                                width: 40 * win.uiScale; height: 40 * win.uiScale
                                source: win.previewIcon
                                    ? "file://" + win.previewIcon : ""
                                sourceSize.width: 80
                                sourceSize.height: 80
                                asynchronous: true }
                        Text { textFormat: Text.PlainText; anchors.left: parent.left
                               anchors.right: parent.right
                               anchors.bottom: parent.bottom
                               anchors.margins: 8
                               anchors.bottomMargin: 22
                               horizontalAlignment: Text.AlignHCenter
                               elide: Text.ElideRight
                               maximumLineCount: 2
                               wrapMode: Text.Wrap
                               text: card.modelData.caption
                                     || win.previewName
                               color: cardHover.hovered
                                   ? "white" : Theme.text
                               style: cardHover.hovered
                                   ? Text.Normal : win.ctxTextStyle
                               styleColor: win.ctxHalo
                               font.family: Theme.font
                               font.pixelSize: Theme.caption * win.uiScale }
                        Text { textFormat: Text.PlainText; anchors.bottom: parent.bottom
                               anchors.bottomMargin: 6
                               anchors.horizontalCenter:
                                   parent.horizontalCenter
                               visible: card.modelData.minimized
                                        === true
                               text: qsTr("Minimised")
                               color: win.ctxMuted
                               style: win.ctxTextStyle
                               styleColor: win.ctxHalo
                               font.family: Theme.font
                               font.pixelSize: Theme.caption * win.uiScale }
                        HoverHandler { id: cardHover }
                        MouseArea { anchors.fill: parent
                            onClicked: {
                                FocusedApp.focusWindow(
                                    card.modelData.internalId)
                                win.closePreview() } }
                        // Close this window only.
                        Rectangle { id: cardClose
                            anchors.top: parent.top
                            anchors.left: parent.left
                            anchors.margins: 6
                            width: 18 * win.uiScale; height: 18 * win.uiScale; radius: 9 * win.uiScale
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("Close ")
                                + (card.modelData.caption
                                   || win.previewName)
                            Accessible.onPressAction:
                                FocusedApp.closeWindow(
                                    card.modelData.internalId)
                            color: closeHover.hovered
                                ? "#ff5f57" : Theme.glassStrong
                            border.color: Theme.chromeHairline
                            border.width: 1
                            // AT-exposed always (batch1017 F7);
                            // sighted hover reveal via opacity.
                            visible: true
                            opacity: cardHover.hovered
                                     || closeHover.hovered
                                     || win.kbCardIndex
                                        === card.index ? 1 : 0
                            Text { textFormat: Text.PlainText; anchors.centerIn: parent
                                   text: "×"; color: Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: 12 * win.uiScale }
                            HoverHandler { id: closeHover }
                            MouseArea { anchors.centerIn: parent
                                width: 28; height: 28
                                onClicked:
                                    FocusedApp.closeWindow(
                                        card.modelData.internalId) } }
                    } }
            }
        }
    }
    // Downloads stack popover panel (grid of newest items).
    GlassPanel { id: stackPanel
        backdropSource: win.effectPaintingDock ? ""
            : win.backdropWallpaper !== "" ? win.backdropWallpaper
            : win.liveWallpaper
        backdropFill: ShellPrefs.wallpaperFill(false)
        backdropScreenW: win.bdScreenW
        backdropScreenH: win.bdScreenH
        backdropPlateX: win.bdSurfaceX + stackPanel.x
        backdropPlateY: win.bdSurfaceY + stackPanel.y
        visible: win.stackShown
        opacity: Theme.softwareGlass ? 1
                 : (win.stackOpen ? 1 : 0)
        scale: Theme.softwareGlass || win.stackOpen ? 1 : 0.96
        transformOrigin: win.vertical
                         ? (win.dockLeft ? Item.Left : Item.Right)
                         : Item.Bottom
        Behavior on opacity { NumberAnimation { duration: Theme.popInMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            NumberAnimation { duration: win.stackOpen
                              ? Theme.popInMs : Theme.popOutMs
                              easing.type: Easing.OutQuint } }
        width: 272 * win.uiScale; radius: Theme.radiusMenu * win.uiScale
        height: stackCol.implicitHeight + 16 * win.uiScale
        color: Theme.glassStrong
        x: win.vertical
           ? (win.dockLeft ? plate.x + plate.width + 10
                           : plate.x - width - 10)
           : Math.max(2, Math.min(win.stackPanelCentre - width / 2,
                                  win.width - width - 2))
        // 14px side-Dock bottom clamp: shadow falloff fits
        // the surface, same as the context panel above.
        y: win.vertical
           ? Math.max(2, Math.min(win.stackPanelCentre - height / 2,
                                  win.height - height - 14))
           : plate.y - height - 10
        Column { id: stackCol; anchors.left: parent.left
                 anchors.right: parent.right; anchors.top: parent.top
                 anchors.margins: 8; spacing: 6
            // Batch58: stack panel is the same floating
            // glassStrong as the context panel; header/item/
            // footer ink takes the same halo (caption names
            // are the smallest floating text in the Dock).
            // Hover rows keep white-on-accent, no halo.
            Text { textFormat: Text.PlainText; text: qsTr("Downloads"); color: Theme.text
                   style: win.ctxTextStyle; styleColor: win.ctxHalo
                   font.family: Theme.font
                   font.pixelSize: Theme.subhead * win.uiScale; font.bold: true
                   leftPadding: 4 }
            Grid { columns: 4; spacing: 4 * win.uiScale
                Repeater { model: win.stackItems
                    delegate: Item { id: stackItem
                        required property var modelData
                        required property int index
                        width: 60 * win.uiScale; height: 72 * win.uiScale
                        Accessible.role: Accessible.Button
                        Accessible.name: stackItem.modelData.name
                        Accessible.onPressAction: {
                            win.closeStack()
                            Apps.openPath(stackItem.modelData.path) }
                        Rectangle { anchors.fill: parent; radius: 8
                            color: "transparent"; border.width: 2
                            border.color: Theme.focusRing; z: 5
                            visible: win.kbStackIndex
                                === stackItem.index }
                        Rectangle { anchors.fill: parent
                            radius: Theme.radiusChip
                            color: stackItemHover.hovered
                                   ? Theme.accent : "transparent"
                            Behavior on color { ColorAnimation {
                                duration: Theme.hoverMs } } }
                        GlassUI.GlassIcon {
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.top: parent.top; anchors.topMargin: 6
                            name: stackItem.modelData.isDir
                                  ? "folder" : "document"
                            width: 32 * win.uiScale; height: 32 * win.uiScale
                            color: stackItemHover.hovered
                                   ? "white" : Theme.text }
                        Text { textFormat: Text.PlainText; anchors.left: parent.left
                               anchors.right: parent.right
                               anchors.bottom: parent.bottom
                               anchors.margins: 3
                               horizontalAlignment: Text.AlignHCenter
                               elide: Text.ElideMiddle
                               maximumLineCount: 2
                               wrapMode: Text.WrapAnywhere
                               text: stackItem.modelData.name
                               color: stackItemHover.hovered
                                      ? "white" : Theme.text
                               style: stackItemHover.hovered
                                      ? Text.Normal : win.ctxTextStyle
                               styleColor: win.ctxHalo
                               font.family: Theme.font
                               font.pixelSize: Theme.caption * win.uiScale }
                        HoverHandler { id: stackItemHover }
                        MouseArea { anchors.fill: parent
                            onClicked: { win.closeStack()
                                Apps.openPath(
                                    stackItem.modelData.path) } }
                    } } }
            Item { width: stackCol.width; height: 28 * win.uiScale
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Open Downloads folder")
                Accessible.onPressAction: {
                    win.closeStack(); Apps.openDownloads() }
                Rectangle { anchors.fill: parent
                    radius: Theme.radiusChip
                    color: stackFootHover.hovered
                           ? Theme.accent : "transparent" }
                Text { textFormat: Text.PlainText; anchors.centerIn: parent
                       text: qsTr("Open Downloads folder")
                       color: stackFootHover.hovered
                              ? "white" : Theme.text
                       style: stackFootHover.hovered
                              ? Text.Normal : win.ctxTextStyle
                       styleColor: win.ctxHalo
                       font.family: Theme.font
                       font.pixelSize: Theme.fontSize * win.uiScale }
                HoverHandler { id: stackFootHover }
                MouseArea { anchors.fill: parent
                    onClicked: { win.closeStack()
                                 Apps.openDownloads() } } }
        }
    }
    // Auto-hide reveal strip along the dock's edge (only while
    // hidden, so it never eats Dock clicks).
    MouseArea { hoverEnabled: true
        x: win.vertical && !win.dockLeft ? win.width - 6 : 0
        y: win.vertical ? 0 : win.height - 6
        width: win.vertical ? 6 : win.width
        height: win.vertical ? win.height : 6
        visible: win.autoHide && !win.revealed
        onEntered: win.revealed = true }
    Shortcut { sequence: "Escape"
               enabled: win.contextName !== "" || win.stackOpen
                        || win.previewShown
                        || win.previewShown || win.kbIndex >= 0
               onActivated: { win.closeContext(); win.closeStack()
                              win.closePreview(); win.kbIndex = -1 } }
    // Dock keyboard route (batch719 F4): arrows along the
    // edge (grid-aware in stack/preview), Home/End, Return/
    // Space activate, Menu/context key opens the menu.
    // Enabled while a panel is open or the ring is active;
    // the idle surface still takes no global keyboard.
    readonly property bool kbActive: win.contextName === ""
        && (win.stackOpen || win.previewShown
            || win.kbIndex >= 0)
    Shortcut { sequence: "Tab"
               enabled: win.contextName === ""
                        && (win.stackOpen || win.previewShown)
               onActivated: win.kbMove(1) }
    Shortcut { sequence: win.vertical ? "Down" : "Right"
               enabled: win.kbActive
               onActivated: win.kbMove(win.stackOpen ? 1
                   : win.previewShown ? 1 : 1) }
    Shortcut { sequence: win.vertical ? "Up" : "Left"
               enabled: win.kbActive
               onActivated: win.kbMove(-1) }
    Shortcut { sequence: win.vertical ? "Right" : "Down"
               enabled: win.kbActive
                   && (win.stackOpen || win.previewShown)
               onActivated: win.kbMove(win.stackOpen ? 4
                   : win.previewCols) }
    Shortcut { sequence: win.vertical ? "Left" : "Up"
               enabled: win.kbActive
                   && (win.stackOpen || win.previewShown)
               onActivated: win.kbMove(win.stackOpen ? -4
                   : -win.previewCols) }
    Shortcut { sequence: "Home"; enabled: win.kbActive
               onActivated: win.kbJump(false) }
    Shortcut { sequence: "End"; enabled: win.kbActive
               onActivated: win.kbJump(true) }
    Shortcut { sequence: "Return"; enabled: win.kbActive
               onActivated: win.kbActivate() }
    Shortcut { sequence: "Enter"; enabled: win.kbActive
               onActivated: win.kbActivate() }
    Shortcut { sequence: "Space"; enabled: win.kbActive
               onActivated: win.kbActivate() }
    Shortcut { sequence: "Menu"; enabled: win.kbActive
               onActivated: win.kbContext() }
    Shortcut { sequence: "Delete"
               enabled: win.previewShown
               onActivated: { var w = win.previewWindows[
                                  win.kbCardIndex]
                   if (w) FocusedApp.closeWindow(w.internalId) } }
    // Alt hover-text while stationary (batch719 F10):
    // pointer-move modifiers alone never fired on Alt
    // press/release over a still pointer.
    Item { focus: win.hoverLabel !== ""
        Keys.onPressed: event => {
            if (event.key === Qt.Key_Alt && win.hoverTextOn)
                win.hoverLarge = true }
        Keys.onReleased: event => {
            if (event.key === Qt.Key_Alt)
                win.hoverLarge = false } }
    Shortcut { sequence: "Down"; enabled: win.contextName !== ""
               onActivated: win.moveContext(1) }
    Shortcut { sequence: "Up"; enabled: win.contextName !== ""
               onActivated: win.moveContext(-1) }
    Shortcut { sequence: "Home"; enabled: win.contextName !== ""
               onActivated: win.jumpContext(false) }
    Shortcut { sequence: "End"; enabled: win.contextName !== ""
               onActivated: win.jumpContext(true) }
    function activateContextHighlight() {
        var it = win.contextItems[win.contextHighlight]
        if (it && it.enabled !== false)
            win.contextAction(it.action)
    }
    Shortcut { sequence: "Return"; enabled: win.contextName !== ""
               onActivated: win.activateContextHighlight() }
    // Keypad Enter is the same key to a menu (Launcher grammar).
    Shortcut { sequence: "Enter"; enabled: win.contextName !== ""
               onActivated: win.activateContextHighlight() }
    // Type-ahead keys: only while the context menu is open.
    Shortcut { sequence: "a"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("a") }
    Shortcut { sequence: "b"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("b") }
    Shortcut { sequence: "c"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("c") }
    Shortcut { sequence: "d"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("d") }
    Shortcut { sequence: "e"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("e") }
    Shortcut { sequence: "f"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("f") }
    Shortcut { sequence: "g"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("g") }
    Shortcut { sequence: "h"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("h") }
    Shortcut { sequence: "i"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("i") }
    Shortcut { sequence: "j"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("j") }
    Shortcut { sequence: "k"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("k") }
    Shortcut { sequence: "l"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("l") }
    Shortcut { sequence: "m"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("m") }
    Shortcut { sequence: "n"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("n") }
    Shortcut { sequence: "o"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("o") }
    Shortcut { sequence: "p"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("p") }
    Shortcut { sequence: "q"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("q") }
    Shortcut { sequence: "r"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("r") }
    Shortcut { sequence: "s"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("s") }
    Shortcut { sequence: "t"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("t") }
    Shortcut { sequence: "u"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("u") }
    Shortcut { sequence: "v"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("v") }
    Shortcut { sequence: "w"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("w") }
    Shortcut { sequence: "x"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("x") }
    Shortcut { sequence: "y"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("y") }
    Shortcut { sequence: "z"; enabled: win.contextName !== ""
               onActivated: win.typeAhead("z") }
    // While the context menu is open the surface holds keyboard
    // focus (main.cpp flips interactivity with contextName);
    // clicking into an app takes focus away and closes it,
    // instead of leaving it floating with no Escape path.
    // Never-activated guard (Lane A Dec 22): Dock is keyboard-
    // None while idle; right-click opens context unfocused and
    // KWin may never grant (or instantly revoke) activation --
    // closing on any focus loss made Dock right-click dead.
    // Only a context that WAS active past 600ms grace closes
    // on focus loss; click-away/timeout/Esc remain backstops.
    property bool _ctxWasActive: false
    property double _ctxOpenedAtMs: 0
    onStackOpenChanged: if (win.stackOpen) {
        win._ctxWasActive = win.active
        win._ctxOpenedAtMs = Date.now() }
    onActiveChanged: {
        if (active) win._ctxWasActive = true
        else if (!active && !win.dragging) {
            // Focus taken by the opened app / click outside:
            // hover + preview state is no longer trustworthy
            // even while context/stack are open (their close
            // below stays grace-gated); next plate move
            // re-arms magnification.
            win.clearHover(); win.closePreview() }
        if (!active && (win.contextName !== "" || win.stackOpen)
                 && win._ctxWasActive
                 && Date.now() - win._ctxOpenedAtMs > 600) {
            win.closeContext(); win.closeStack() } }
    // Locking closes the context menu and cancels any dwell /
    // tooltip state, so nothing is mid-gesture after unlock.
    Connections { target: ShellState
                  function onLockedChanged() {
                      if (!ShellState.locked) return
                      win.closeContext(); win.closeStack()
                      win.resetDrag()
                      win.clearHover() }
                  // Another overlay claimed ownership (menu,
                  // panel, desktop context) or desktop
                  // click-away dismissed all: close cleanly,
                  // regardless of the activation grace below.
                  function onCloseOverlayRequested(owner) {
                      if (owner === "dock") {
                          win.closeContext(); win.closeStack()
                          win.closePreview()
                          if (!plateHover.hovered)
                              win.clearHover() } } }
    // Click-away inside the surface + a quiet timeout remain as
    // backstops (e.g. focus never granted). BOTH buttons:
    // right-click on empty Dock surface dismisses too (icon
    // right-clicks sit above this area and switch context).
    MouseArea { anchors.fill: parent; z: -1
        // Visible through the exit fade (shown booleans),
        // enabled only while logically open: the area that
        // delivered the dismiss click must not hide itself
        // mid-delivery (context-dismiss crash audit).
        visible: win.contextShown || win.stackShown
        enabled: win.contextName !== "" || win.stackOpen
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: { win.closeContext(); win.closeStack() } }
    // No auto-close timers (batch719 F6): mac menus/popovers
    // do not time out under the user; Esc/click-away/focus
    // -loss/overlay-claim already dismiss.
    Component.onCompleted: {
        win.refreshEntries()
        win.refreshPrefs()
        win.trackRects()
        // QA only: screenshot one context-menu state enlarged
        // (batch33 re-test PARTIAL: the old gate hardcoded
        // entries[0] running, so pinned-not-running / recent /
        // Trash states were code-verified only, never shot).
        // qa/dock-context selects the state; menu opens only,
        // no action runs, product grammar untouched. Trash
        // empty/full comes from the real Apps trashCount (the
        // proof harness stubs it per GLASS_QA_DOCK_CONTEXT).
        //   1|files-running  Files, running (legacy)
        //   pinned           pinned app, not running
        //   pinned-running   pinned app, running
        //   recent           recent app, not running
        //   recent-running   recent app, running
        //   downloads|apps   Open-only menus
        //   trash-empty|trash-full|trash
        //   stack            Downloads stack panel (batch58:
        //                    proof stub seeds downloadsItems)
        //   tooltip          hover pill over Trash cell (pale edge)
        var qaCtx = ShellPrefs.getString("qa/dock-context", "")
        if (qaCtx !== "" && win.entries.length > 0) {
            var along = win.vertical ? plate.y : plate.x
            // First real app entry that is not Files/launcher:
            // its menu carries Remove/Quit, Files never does.
            var appIdx = -1
            for (var i = 0; i < win.entries.length; ++i) {
                var ex = win.entries[i].exec || ""
                if (ex !== "" && ex !== "glass-files"
                        && ex !== "glass-launcher") {
                    appIdx = i; break } }
            if (qaCtx === "stack")
                win.activateStack("Downloads")
            else if (qaCtx === "tooltip") {
                win.hoverCentre = win.stackCentre(1) + along
                win.hoverLabel = "Trash — Empty"
                win.tipReady = true
            } else if (qaCtx === "trash" || qaCtx === "trash-empty"
                    || qaCtx === "trash-full")
                win.openContext("Trash", "", false,
                                win.stackCentre(1) + along, "trash")
            else if (qaCtx === "downloads")
                win.openContext("Downloads", "", false,
                                win.stackCentre(0) + along,
                                "downloads")
            else if (qaCtx === "apps")
                win.openContext("Apps", "glass-launcher", false,
                                win.cellCentre(1) + along)
            else if (appIdx >= 0 && (qaCtx === "pinned"
                    || qaCtx === "pinned-running"
                    || qaCtx === "recent"
                    || qaCtx === "recent-running"))
                win.openContext(win.entries[appIdx].name,
                                win.entries[appIdx].exec || "",
                                qaCtx.indexOf("-running") > 0,
                                win.cellCentre(appIdx) + along,
                                "app", qaCtx.indexOf("recent") === 0)
            else // "1" / "files-running" / unknown: legacy shot
                win.openContext(win.entries[0].name,
                                win.entries[0].exec || "", true,
                                win.cellCentre(0) + along)
        }
    }
}
