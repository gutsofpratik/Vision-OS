import QtQuick
import QtQml
import QtQuick.Window
import GlassShell
import GlassUI as GlassUI
// Stage strip: its OWN layer surface above the wallpaper
// (was inside the opaque fullscreen wallpaper surface, so
// the KWin glass effect -- de81ed9 Stage kind, stem
// "stage", rect-defined -- composited under the wallpaper
// image and the strip could never refract). Direct child
// of Main root like every surface; main.cpp configure()
// registers it "glass-stage" (the role string the effect
// matches) on LayerBottom + AnchorLeft + exclusiveZone -1,
// and surfaces.h gives it keyboard None -- clicks never
// steal keys from the app. No show() in main.cpp: visible
// below drives mapping like the panels. Extracted verbatim
// from Main.qml's inline component (58db874) once the
// CMake QML_FILES entry landed; DwellArea moved with it.
Window {
    // Stage strip cells (below) are click targets on a surface
    // that must never take keyboard focus (surfaces.h spec in
    // the StageStrip header), so their non-pointer routes
    // are Accessible press and dwell. DwellArea is the same
    // grammar as MenuBar's: rest 1.2 s to click, >8px move
    // restarts, leaving cancels, once per entry, a physical
    // press supersedes the pause, and nothing fires while
    // locked or after Stage is switched off mid-pause.
    // Root is an Item wrapping the MouseArea, not a MouseArea
    // with handler children: on Qt 6.4 ANY PointerHandler child
    // (Hover/Tap/Wheel) flips its parent MouseArea to AllButtons
    // and overrides acceptedButtons, so right/middle clicks fired
    // the primary action at ~27 sites (testing419 F1; probe:
    // bare MouseArea acceptedButtons=1, +any handler=134217727,
    // re-asserting in onCompleted/onChanged does not stick).
    // Handlers therefore sit on the Item beside the MouseArea,
    // and clicked/wheel/entered are forwarded signals with the
    // same site grammar (onClicked/onWheel/onEntered/enabled/
    // acceptedButtons/dwellArmed/dwellBarColor).
    component DwellArea: Item {
        id: dwellArea
        // F5: parent carries the Accessible.Button; the area and
        // its progress bar are AT noise unnamed under it.
        Accessible.ignored: true
        property bool dwellArmed: true
        signal dwellActivated()
        signal clicked(var mouse)
        signal wheel(var wheel)
        signal entered()
        signal exited()
        // Batch732 F4: right/Ctrl-click + long-press route to
        // the cell context menu instead of doing nothing.
        signal secondary()
        property alias acceptedButtons: dwellMouse.acceptedButtons
        property alias cursorShape: dwellMouse.cursorShape
        readonly property alias containsMouse: dwellMouse.containsMouse
        readonly property alias containsPress: dwellMouse.containsPress
        property real dwellProgress: 0
        property bool dwellDone: false
        property bool suppressClick: false
        property real dwellX: 0
        property real dwellY: 0
        // F2: hover ignores enabled/ancestor opacity in the old
        // HoverHandler form, so a disabled/faded-out area still
        // dwell-fired. Gate start AND finish on both (effective
        // opacity walks the parent chain; a fade to 0 mid-pause
        // blocks the fire).
        function dwellEffectiveOpacity() {
            var o = 1, it = dwellArea
            while (it) { o *= it.opacity; it = it.parent }
            return o
        }
        function dwellGate() {
            return Theme.dwellControl && dwellArea.dwellArmed
                && dwellArea.enabled && !ShellState.locked
                && dwellArea.dwellEffectiveOpacity() > 0.01
        }
        NumberAnimation { id: dwellAnim; target: dwellArea
            property: "dwellProgress"; from: 0; to: 1; duration: Theme.dwellMs
            onFinished: { dwellArea.dwellDone = true
                if (dwellArea.dwellGate())
                    dwellArea.dwellActivated() } }
        function dwellStart(x, y) {
            dwellArea.dwellX = x; dwellArea.dwellY = y
            if (dwellArea.dwellGate() && !dwellArea.dwellDone)
                dwellAnim.restart()
        }
        function dwellCancel() {
            dwellAnim.stop(); dwellArea.dwellProgress = 0
            dwellArea.dwellDone = false
        }
        function dwellSupersede() {
            dwellAnim.stop(); dwellArea.dwellProgress = 0
            dwellArea.dwellDone = true
        }
        // F3: arming / dwell-on / unlock / enable under a resting
        // pointer starts the pause at the current hover point --
        // dwell users are exactly those who cannot make a precise
        // extra move to trigger a position change.
        function dwellStartIfHovered() {
            if (dwellMouse.containsMouse && !dwellArea.dwellDone
                    && !dwellAnim.running)
                dwellArea.dwellStart(dwellMouse.mouseX,
                                     dwellMouse.mouseY)
        }
        onDwellArmedChanged: dwellArmed ? dwellStartIfHovered()
                                        : dwellCancel()
        onEnabledChanged: enabled ? dwellStartIfHovered()
                                  : dwellCancel()
        onOpacityChanged: if (opacity <= 0.01) dwellCancel()
        Connections { target: ShellState
            function onLockedChanged() {
                if (ShellState.locked) dwellArea.dwellCancel()
                else dwellArea.dwellStartIfHovered() } }
        Connections { target: Theme
            function onDwellControlChanged() {
                if (!Theme.dwellControl) dwellArea.dwellCancel()
                else dwellArea.dwellStartIfHovered() } }
        // Right/middle supersede the pause (they are not accepted
        // by the MouseArea, so resting after one cannot dwell-
        // fire the primary action either).
        TapHandler {
            acceptedButtons: Qt.RightButton | Qt.MiddleButton
            onPressedChanged: if (pressed) {
                dwellArea.dwellSupersede()
                // Middle stays a no-op supersede; right opens
                // the context menu (batch732 F4).
                if (point.pressedButtons & Qt.RightButton)
                    dwellArea.secondary() } }
        // F4: scrolling during the pause supersedes this entry;
        // the wheel is forwarded so site onWheel (tray scroll)
        // still receives it.
        WheelHandler {
            onWheel: function(event) {
                dwellArea.dwellSupersede()
                dwellArea.wheel(event) } }
        MouseArea {
            id: dwellMouse
            anchors.fill: parent
            hoverEnabled: true
            // F1: left only; the tray site's L|R override wins
            // through the acceptedButtons alias. F6: arrow in
            // both definitions (mac menu titles/rows/Stage cells
            // are arrow; the Stage hand was the odd one out).
            acceptedButtons: Qt.LeftButton
            cursorShape: Qt.ArrowCursor
            Accessible.ignored: true
            onPressed: { dwellArea.suppressClick = false
                         dwellArea.dwellSupersede() }
            onPressAndHold: { dwellArea.suppressClick = true
                              dwellArea.secondary() }
            onClicked: function(mouse) {
                if (!dwellArea.suppressClick) dwellArea.clicked(mouse)
                dwellArea.suppressClick = false }
            onEntered: { dwellArea.dwellStart(mouseX, mouseY)
                          dwellArea.entered() }
            onExited: { dwellArea.dwellCancel(); dwellArea.exited() }
            onPositionChanged: function(mouse) {
                if (!containsMouse || dwellArea.dwellDone) return
                if (!dwellAnim.running
                        || Math.abs(mouse.x - dwellArea.dwellX) > 8
                        || Math.abs(mouse.y - dwellArea.dwellY) > 8)
                    dwellArea.dwellStart(mouse.x, mouse.y) } }
        // F7: RT/IC solidify the bar (full-alpha, 3px) like every
        // other surface; narrow (<=16px) targets get a centred
        // min-track instead of the old zero-width bar.
        Rectangle { Accessible.ignored: true
            readonly property bool dwellSolid:
                Theme.reduceTransparency || Theme.increaseContrast
            readonly property real dwellTrack:
                parent.width > 16 ? parent.width - 12
                                  : Math.max(4, parent.width - 2)
            height: dwellSolid ? 3 : 2; radius: height / 2
            color: dwellSolid
                ? Qt.rgba(Theme.focusRing.r, Theme.focusRing.g, Theme.focusRing.b, 1)
                : Theme.focusRing
            anchors.left: parent.left
            anchors.leftMargin: (parent.width - dwellTrack) / 2
            anchors.bottom: parent.bottom; anchors.bottomMargin: 1
            width: Math.max(2, dwellTrack * dwellArea.dwellProgress)
            visible: dwellArea.dwellProgress > 0
                     && !dwellArea.dwellDone }
    }
    id: win
    objectName: "stage"
    // Mapped through the exit fade, unmapped once it lands;
    // locked keeps it mapped but transparent under the lock
    // surface (strip opacity gates on !locked below).
    visible: win.stageOn || stageStrip.opacity > 0.01
    color: "transparent"; flags: Qt.FramelessWindowHint
    // 96 = 12 inset + 84 strip; grows only while a tooltip /
    // context menu (batch732 F4) needs room beside the strip,
    // strip inset unchanged so it never jumps.
    width: 96 + (win.contextKind !== "" ? 196
                 : win.tooltipText !== "" ? 168 : 0)
    // Floor 160: the effect's Stage geometry needs h>=160;
    // a short strip centres inside the taller surface and
    // its rect publishes at that surface-local offset.
    // +12 (batch91): 6px room under the centred strip for
    // its piece shadow (extent pieceShadowOffsetY), which
    // the surface edge clipped before; strip stays centred
    // on screen exactly as before.
    height: Math.max(160, stageStrip.height + 12)
    // Settings > Desktop & Dock > Stage + Show recent apps /
    // items / widgets in Stage (shared customize/*, live).
    // It is a recent-apps strip, not window grouping, and
    // the Settings rows say exactly that.
    property bool stageOn: false
    property bool stageRecent: true
    property bool stageItems: false
    property bool stageWidgets: false
    // batch900 (security): recent-app name is the .desktop
    // Name= verbatim (appsmodel scan -> Apps.dock); every Text
    // sink in this file is PlainText so AutoText never parses
    // an <img src=...> name and fetches a loopback/LAN URL
    // merely because the strip is shown on the desktop.
    readonly property var stageRecents: {
        // Stage off (the default): don't walk the Dock list
        // on every dock change for a strip not on screen.
        if (!win.stageOn) return []
        var out = [], list = Apps.dock
        for (var i = 0; i < list.length; ++i)
            if (list[i].recent === true) out.push(list[i])
        return out }
    property string stageClock: ""
    // Batch732 (testing729 F1/F3/F4/F5): cells are live only
    // while Stage is on, unlocked AND mostly faded in -- a
    // click/AT-press/dwell on the exit fade used to launch
    // from a surface just switched off (dwell gated, click
    // did not).
    readonly property bool cellsLive: win.stageOn
        && !ShellState.locked && stageStrip.opacity > 0.5
    // F5: a left Dock covers a left strip (Dock LayerTop over
    // strip LayerBottom); macOS moves Stage to the opposite
    // edge. RTL mirrors the same way when Dock is not right.
    property string dockPosition: "bottom"
    readonly property bool stageRight: win.dockPosition === "left"
        || (Qt.application.layoutDirection === Qt.RightToLeft
            && win.dockPosition !== "right")
    // F3/F4 keyboard + context + tooltip state. keyboardHold
    // is the Dock grammar: surfaces.h flips stage to
    // OnDemand only while it is non-empty (menu open or a
    // keyboard ring is showing); idle strip takes no keys.
    property int kbIndex: -1
    property string kbTypeBuffer: ""
    property string contextKind: "" // app|trash|downloads|widgets
    property string contextName: ""
    property string contextExec: ""
    property bool contextRunning: false
    property bool contextConfirmEmpty: false
    property int contextHighlight: -1
    property string tooltipText: ""
    property real tooltipY: 0
    readonly property string keyboardHold:
        win.contextKind !== "" || win.kbIndex >= 0 ? "stage" : ""
    function cellList() {
        var out = []
        if (win.stageRecent)
            for (var i = 0; i < win.stageRecents.length; ++i)
                out.push({ kind: "app",
                    name: win.stageRecents[i].name,
                    exec: win.stageRecents[i].exec,
                    running: win.stageRecents[i].running === true })
        if (win.stageItems) {
            out.push({ kind: "downloads", name: qsTr("Downloads") })
            out.push({ kind: "trash", name: qsTr("Trash") }) }
        if (win.stageWidgets)
            out.push({ kind: "widgets", name: qsTr("Widgets") })
        return out
    }
    function activateCell(cell) {
        if (!win.cellsLive || !cell) return
        if (cell.kind === "app") Apps.launchExec(cell.exec)
        else if (cell.kind === "trash") Apps.openTrash()
        else if (cell.kind === "downloads") Apps.openDownloads()
        else if (cell.kind === "widgets") ShellState.toggleWidgets()
    }
    function kbMove(delta) {
        var cells = win.cellList()
        if (!cells.length) return
        win.kbIndex = win.kbIndex < 0 ? (delta > 0 ? 0 : cells.length - 1)
            : Math.max(0, Math.min(cells.length - 1, win.kbIndex + delta))
    }
    // F2: wheel over strip/cells scrolls the column (mac
    // thumbnail-strip grammar), clamped, dwell supersede is
    // already handled inside DwellArea.
    function scrollStage(event) {
        var maxY = Math.max(0, stageFlick.contentHeight - stageFlick.height)
        if (maxY <= 0) { event.accepted = false; return }
        var delta = event.pixelDelta.y !== 0 ? event.pixelDelta.y
            : event.angleDelta.y / 120 * 56
        stageFlick.contentY = Math.max(0, Math.min(maxY,
            stageFlick.contentY - delta))
        event.accepted = true
    }
    function showTooltip(text, item) {
        if (!win.cellsLive || win.contextKind !== "") return
        win.tooltipText = text
        var p = item.mapToItem(null, 0, item.height / 2)
        win.tooltipY = p.y
    }
    function hideTooltip() { win.tooltipText = "" }
    // F4 context items: inapplicable rows are REMOVED, never
    // faded (Pratik rule) -- no Empty Trash on an empty
    // Trash, no Hide/Quit on a closed app.
    function contextItems() {
        if (win.contextKind === "trash") {
            var t = [{ label: qsTr("Open"), action: "open" }]
            if (!Apps.trashEmpty)
                t.push({ label: win.contextConfirmEmpty
                             ? qsTr("Empty Trash permanently?")
                             : qsTr("Empty Trash…"),
                         action: win.contextConfirmEmpty
                             ? "confirm-empty" : "empty" })
            return t }
        if (win.contextKind === "app") {
            var a = [{ label: qsTr("Open"), action: "open" },
                     { label: qsTr("Show in Files"), action: "show" },
                     { label: qsTr("Keep in Dock"), action: "keep" }]
            if (win.contextRunning) {
                a.push({ label: qsTr("Hide"), action: "hide" })
                a.push({ label: qsTr("Quit"), action: "quit" }) }
            return a }
        return [{ label: qsTr("Open"), action: "open" }]
    }
    function openContext(kind, name, exec, running) {
        if (!win.cellsLive) return
        win.hideTooltip()
        win.contextKind = kind; win.contextName = name || ""
        win.contextExec = exec || ""
        win.contextRunning = kind === "app"
            ? Apps.isRunningApp(exec) : running === true
        win.contextConfirmEmpty = false; win.contextHighlight = 0
        if (kind === "trash") Apps.refreshTrash()
        stageStrip.forceActiveFocus()
    }
    function closeContext() {
        win.contextKind = ""; win.contextName = ""
        win.contextExec = ""; win.contextConfirmEmpty = false
        win.contextHighlight = -1
    }
    function runContext(action) {
        var kind = win.contextKind, exec = win.contextExec
        if (action === "empty") { win.contextConfirmEmpty = true; return }
        win.closeContext()
        if (!win.cellsLive) return
        if (action === "open")
            win.activateCell({ kind: kind, exec: exec })
        else if (action === "confirm-empty") Apps.emptyTrash()
        else if (action === "show") Apps.showInFiles(exec)
        else if (action === "keep") Apps.setDockPinned(exec, true)
        else if (action === "hide") Apps.hideApp(exec)
        else if (action === "quit") Apps.quitApp(exec)
    }
    // Batch67: the strip is a single glassStrong veil
    // (dark 0.42 Clear) floating over arbitrary wallpaper
    // and every line in it sat unhaloed at caption size
    // (10px, the smallest text in the shell) -- muted
    // lines washed pale over the pink band in Dark beside
    // the haloed NC/CC lines (batch38/43/56, same study
    // wallpaper; Light dark ink crisp). Same float recipe:
    // muted ink white 0.88 (Increase Contrast / Light keep
    // Theme.muted) + Text.Outline black 0.8 halo (NC/card
    // strength at this size; CC 0.65 is for larger text) +
    // DemiBold muted lines in Dark only; white labels/
    // clock/glyphs halo only, ink kept. Light keeps dark
    // ink + Raised white halo + regular. No scrim/slab,
    // Clear/Tinted and the veil untouched.
    readonly property color stageMuted: Theme.increaseContrast
        || Theme.light ? Theme.muted : Qt.rgba(1, 1, 1, 0.88)
    readonly property int stageTextStyle: Theme.light
        ? Text.Raised : Text.Outline
    readonly property color stageHalo: Theme.light
        ? Theme.menuTextHalo : Qt.rgba(0, 0, 0, 0.8)
    readonly property int stageMutedWeight: Theme.light
        ? Font.Normal : Font.DemiBold
    function prefBool(key, fallback) {
        var v = ShellPrefs.sharedGet("customize/" + key, "")
        if (v === "" || v === undefined || v === null)
            return fallback
        return v === true || v === "true" || v === 1 || v === "1"
    }
    function refresh() {
        win.stageOn = win.prefBool(
            "desktop-dock-stage-manager", false)
        win.stageRecent = win.prefBool(
            "desktop-dock-show-recent-apps-in-stage-manager",
            true)
        win.stageItems = win.prefBool(
            "desktop-dock-show-items-in-stage-manager", false)
        win.stageWidgets = win.prefBool(
            "desktop-dock-show-widgets-in-stage-manager", false)
        var dp = ShellPrefs.sharedGet(
            "customize/desktop-dock-position-on-screen", "bottom")
        win.dockPosition = dp ? String(dp) : "bottom"
        if (win.stageOn) Apps.refreshRunning()
    }
    Component.onCompleted: win.refresh()
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() {
                      win.refresh() } }
    // Stage glass rect, SURFACE-LOCAL now that the strip is
    // its own surface: mapToItem(null) inside this window is
    // the 96-wide strip surface, not the fullscreen wallpaper
    // (whose local rects the effect's fit filter rejected, so
    // the strip could not refract). Published under its own
    // stem with claimIdentity false -- Stage coexists with
    // the top-right overlays and must never steal their
    // identity marker -- and tracked through the entrance/
    // exit spring and height changes (Theme.rectTrackMs
    // grammar), releasing with an empty publish once the
    // exit fade is actually done.
    property string _lastRectKey: ""
    function publishStageRects() {
        if (!win.stageOn && stageStrip.opacity <= 0.01)
            return false
        var p = stageStrip.mapToItem(null, 0, 0)
        var q = stageStrip.mapToItem(null, stageStrip.width,
                                     stageStrip.height)
        var out = [[p.x, p.y, q.x - p.x, q.y - p.y,
              stageStrip.radius * (q.x - p.x)
              / stageStrip.width]]
        var key = JSON.stringify(out.map(function(r) {
            return r.map(function(v) {
                return Math.round(v * 2) / 2 }) }))
        if (key === win._lastRectKey) return false
        win._lastRectKey = key
        ShellPrefs.publishGlassRects("stage", out, false)
        return true
    }
    property int stageRectTicks: 0
    property int _rectUnchanged: 0
    function trackStageRects() {
        win.stageRectTicks = Theme.rectTrackTicks
        win._rectUnchanged = 0
        stageRectTimer.restart() }
    Timer { id: stageRectTimer; interval: Theme.rectTrackMs
            repeat: true
            onTriggered: {
                if (win.publishStageRects())
                    win._rectUnchanged = 0
                else if (++win._rectUnchanged >= 2
                         && win.stageOn
                         && !ShellState.locked) { stop(); return }
                if (--win.stageRectTicks <= 0) { stop()
                    if (!win.stageOn || ShellState.locked) {
                        win._lastRectKey = "[]"
                        ShellPrefs.publishGlassRects(
                            "stage", [], false) } } } }
    onStageOnChanged: { if (!win.stageOn) { win.closeContext()
                            win.kbIndex = -1; win.hideTooltip() }
                        win.publishStageRects()
                        win.trackStageRects() }
    Connections { target: ShellState
                  function onLockedChanged() {
                      if (ShellState.locked) { win.closeContext()
                          win.kbIndex = -1; win.hideTooltip() }
                      win.trackStageRects() } }
    // Stage strip (see stageOn above): recent apps launch on
    // click, items open Downloads/Trash, the widget card shows
    // the real clock/battery and opens the Widgets panel.
    // Sections appear only while their Settings check is on;
    // with every section off the strip says so instead of
    // vanishing while Stage itself is on.
    // Minute-aligned: hh:mm changes once a minute, so wake on
    // the boundary instead of polling every 20 s (3x the wakeups
    // for the same text, and up to 20 s late at the flip).
    Timer { id: stageClockTimer; repeat: true
            running: win.stageOn && win.stageWidgets && !ShellState.locked
            triggeredOnStart: true
            onTriggered: { var now = new Date()
                           // F10: menu-bar Clock Options own
                           // 24h; locale format otherwise.
                           var h24 = ShellPrefs.sharedGet(
                               "customize/datetime-24-hour-time", "")
                           win.stageClock = Qt.formatDateTime(now,
                               (h24 === true || h24 === "true")
                                   ? "HH:mm" : "h:mm AP")
                           interval = 60000
                               - (now.getSeconds() * 1000
                                  + now.getMilliseconds()) + 50 } }
    Item { id: stageStrip
        // F8: locked/fading strip leaves the AT tree entirely
        // (names/trash count/clock were readable on lock).
        Accessible.ignored: !win.cellsLive
        property int radius: Theme.windowRadius
        // Entrance/exit: slide+scale from the left edge with
        // the panel spring grammar; visible through the exit
        // (visible: stageOn cut the fade-out dead) and hidden
        // while locked, so recent apps never sit under the
        // lock surface waiting to reappear.
        visible: win.stageOn || opacity > 0.01
        // F5: inset from whichever edge the surface anchors
        // to (right when Dock is left / RTL).
        anchors.left: win.stageRight ? undefined : parent.left
        anchors.leftMargin: 12
        anchors.right: win.stageRight ? parent.right : undefined
        anchors.rightMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        width: 84
        // Cap by the desktop height (menu bar + Dock reserve):
        // a long recents list centred itself off both screen
        // edges with the end cells unreachable. The column
        // scrolls inside the cap.
        height: Math.min(stageCol.implicitHeight + 24,
                         Math.max(180, (Screen.height > 0 ? Screen.height : 1000) - 128))
        Behavior on height { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.25 } }
        onHeightChanged: win.trackStageRects()
        onYChanged: win.trackStageRects()
        // F7: Liquid Glass material stack (specular rim /
        // inner glow / shade via GlassPanel) on the Dock
        // chrome Clear whisper -- glassStrong was a flat
        // 0.26/0.24 veil, Clear near-identical to Tinted.
        // KWin effect still refracts the published rect;
        // pieceShadow below stays. RT/IC solid via chromeBase.
        GlassPanel { anchors.fill: parent; z: -2
            radius: stageStrip.radius
            color: Theme.chromeBase; clearPlate: true }
        opacity: win.stageOn && !ShellState.locked ? 1 : 0
        scale: win.stageOn && !ShellState.locked ? 1 : 0.96
        transformOrigin: win.stageRight ? Item.Right : Item.Left
        transform: Translate {
            x: win.stageOn && !ShellState.locked ? 0
               : win.stageRight ? 18 : -18
            Behavior on x { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springPanel
                damping: Theme.springDamping; epsilon: 0.1 } } }
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? 0
                : win.stageOn ? Theme.panelInMs : Theme.panelOutMs
            easing.type: Easing.OutCubic } }
        Behavior on scale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.002 } }
        // Batch91: the strip floated hairline-only on the
        // wallpaper, flat pasted-on in both modes, while the
        // video's floating pieces (f-0090) and every other
        // panel-less piece (batch85-90) cast a soft underside
        // shadow. Theme.pieceShadow is the token for exactly
        // this. Three layers clipped to the strip below the
        // bottom edge (batch85-90 recipe), so the translucent
        // glassStrong interior is never greyed by its own
        // shadow. Child of the strip: rides its opacity/
        // scale/slide entrance and locked fade for free.
        Loader { z: -1
            anchors.left: parent.left; anchors.right: parent.right
            anchors.top: parent.bottom
            height: Theme.pieceShadowOffsetY + 4
            sourceComponent: Item { anchors.fill: parent; clip: true
                Repeater { model: Theme.pieceShadowOpacities
                    Rectangle { required property var modelData
                                required property int index
                        readonly property int _inset: [10, 6, 2][index]
                        x: _inset; width: parent.width - _inset * 2
                        height: stageStrip.height
                        y: -stageStrip.height + [6, 4, 2][index]
                        radius: Math.max(0,
                                         stageStrip.radius - _inset)
                        color: Theme.pieceShadow
                        opacity: modelData } } } }
        // F3: arrows/Home/End/type-ahead/Return/Space/Esc
        // while the ring or context menu holds the keyboard;
        // idle surface is Keyboard None (surfaces.h).
        focus: win.keyboardHold !== ""
        Keys.onPressed: function(event) {
            var cells = win.cellList()
            if (event.key === Qt.Key_Escape) {
                if (win.contextKind !== "") win.closeContext()
                else win.kbIndex = -1
                event.accepted = true; return }
            if (win.contextKind !== "") {
                if (event.key === Qt.Key_Tab
                        || event.key === Qt.Key_Backtab) {
                    // Keyboard entry to the cell ring.
                    win.closeContext(); win.kbMove(
                        event.key === Qt.Key_Tab ? 1 : -1)
                    event.accepted = true; return }
                var items = win.contextItems()
                if (event.key === Qt.Key_Down)
                    win.contextHighlight = Math.min(items.length - 1,
                        win.contextHighlight + 1)
                else if (event.key === Qt.Key_Up)
                    win.contextHighlight = Math.max(0,
                        win.contextHighlight - 1)
                else if (event.key === Qt.Key_Return
                         || event.key === Qt.Key_Enter
                         || event.key === Qt.Key_Space) {
                    if (items[win.contextHighlight])
                        win.runContext(items[win.contextHighlight].action) }
                else return
                event.accepted = true; return }
            if (event.key === Qt.Key_Down || event.key === Qt.Key_Right
                    || event.key === Qt.Key_Tab) win.kbMove(1)
            else if (event.key === Qt.Key_Up || event.key === Qt.Key_Left
                    || event.key === Qt.Key_Backtab) win.kbMove(-1)
            else if (event.key === Qt.Key_Home) win.kbIndex = cells.length ? 0 : -1
            else if (event.key === Qt.Key_End) win.kbIndex = cells.length - 1
            else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                    || event.key === Qt.Key_Space) {
                win.activateCell(cells[win.kbIndex]); win.kbIndex = -1 }
            else if (event.text && event.text.length === 1) {
                win.kbTypeBuffer = (win.kbTypeBuffer + event.text).toLowerCase()
                kbTypeTimer.restart()
                for (var i = 0; i < cells.length; ++i)
                    if (cells[i].name.toLowerCase().indexOf(win.kbTypeBuffer) === 0) {
                        win.kbIndex = i; break } }
            else return
            event.accepted = true }
        Timer { id: kbTypeTimer; interval: 900
                onTriggered: win.kbTypeBuffer = "" }
        Flickable { id: stageFlick; anchors.fill: parent
            anchors.margins: 12; clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentHeight: stageCol.implicitHeight
            // F2: wheel on the strip background scrolls too
            // (cells forward theirs via DwellArea.onWheel).
            WheelHandler { onWheel: function(event) {
                win.scrollStage(event) } }
        Column { id: stageCol
            width: stageFlick.width
            spacing: 10
            Text { textFormat: Text.PlainText; width: parent.width; text: qsTr("Stage")
                   textFormat: Text.PlainText
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text
                   color: win.stageMuted
                   style: win.stageTextStyle
                   styleColor: win.stageHalo
                   font.family: Theme.font
                   font.pixelSize: Theme.caption; font.bold: true
                   horizontalAlignment: Text.AlignHCenter }
            Text { textFormat: Text.PlainText; width: parent.width
                   visible: !win.stageRecent && !win.stageItems
                            && !win.stageWidgets
                   text: qsTr("Nothing shown — turn on recent apps, items or widgets in Settings.")
                   textFormat: Text.PlainText
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text
                   wrapMode: Text.WordWrap
                   color: win.stageMuted
                   style: win.stageTextStyle
                   styleColor: win.stageHalo
                   font.family: Theme.font
                   font.pixelSize: Theme.caption
                   font.weight: win.stageMutedWeight
                   horizontalAlignment: Text.AlignHCenter }
            Column { width: parent.width; spacing: 8
                visible: win.stageRecent
                Text { textFormat: Text.PlainText; width: parent.width
                       visible: win.stageRecents.length === 0
                       text: qsTr("No recent apps yet")
                       textFormat: Text.PlainText
                       Accessible.role: Accessible.StaticText
                       Accessible.name: text
                       wrapMode: Text.WordWrap
                       color: win.stageMuted
                       style: win.stageTextStyle
                       styleColor: win.stageHalo
                       font.family: Theme.font
                       font.pixelSize: Theme.caption
                       font.weight: win.stageMutedWeight
                       horizontalAlignment: Text.AlignHCenter }
                Repeater { model: win.stageRecents
                    delegate: Item { id: stageApp
                        required property var modelData
                        required property int index
                        width: stageCol.width
                        height: stageAppCol.implicitHeight
                        Column { id: stageAppCol
                            anchors.fill: parent; spacing: 2
                            Item { width: 40; height: 40
                                anchors.horizontalCenter:
                                    parent.horizontalCenter
                                // Broken/missing icon: initial
                                // plate, never an empty slot
                                // (Launcher/Dock parity).
                                Rectangle { anchors.fill: parent
                                    radius: Theme.radiusMedia
                                    color: Theme.off
                                    visible: stageIcon.status
                                             !== Image.Ready
                                    Text { textFormat: Text.PlainText; anchors.centerIn: parent
                                        textFormat: Text.PlainText
                                        // F10: codePointAt, not
                                        // charAt (surrogate pairs).
                                        text: stageApp.modelData.name
                                            ? String.fromCodePoint(
                                                stageApp.modelData.name
                                                    .codePointAt(0))
                                                .toUpperCase() : "?"
                                        color: Theme.text
                                        style: win.stageTextStyle
                                        styleColor: win.stageHalo
                                        font.family: Theme.font
                                        font.pixelSize: Theme.title3
                                        font.bold: true } }
                                Image { id: stageIcon
                                    anchors.fill: parent
                                    source: stageApp.modelData.icon
                                        ? "file://" + encodeURI(
                                              stageApp.modelData.icon)
                                        : ""
                                    sourceSize.width: 80
                                    sourceSize.height: 80
                                    asynchronous: true
                                    visible: status === Image.Ready } }
                            // F9 running dot (Dock grammar).
                            Rectangle { id: runningDot
                                width: 4; height: 4; radius: 2
                                anchors.horizontalCenter: parent.horizontalCenter
                                color: Theme.chromeInk
                                visible: stageApp.modelData.running === true }
                            Text { textFormat: Text.PlainText; width: parent.width
                                   Accessible.ignored: true
                                   textFormat: Text.PlainText
                                   text: stageApp.modelData.name
                                   elide: Text.ElideRight
                                   color: Theme.text
                                   style: win.stageTextStyle
                                   styleColor: win.stageHalo
                                   font.family: Theme.font
                                   font.pixelSize: Theme.caption
                                   horizontalAlignment:
                                       Text.AlignHCenter } }
                        Rectangle { anchors.fill: parent; radius: Theme.radiusMedia
                            color: stageAppArea.containsPress
                                   ? Theme.pressedShade : Theme.cardHover
                            border.width: win.kbIndex === stageApp.index
                                          && win.stageRecent ? 2 : 0
                            border.color: Theme.focusRing
                            opacity: (stageAppArea.containsMouse
                                      || stageAppArea.containsPress
                                      || border.width > 0)
                                     && win.cellsLive ? 1 : 0
                            Behavior on opacity { NumberAnimation {
                                duration: Theme.reduceMotion
                                          ? 0 : Theme.fadeMs } } }
                        Timer { id: appTipTimer; interval: 650
                            onTriggered: win.showTooltip(
                                stageApp.modelData.name, stageApp) }
                        DwellArea { id: stageAppArea
                            anchors.fill: parent
                            dwellArmed: win.cellsLive
                            onEntered: appTipTimer.restart()
                            onExited: { appTipTimer.stop()
                                        win.hideTooltip() }
                            onWheel: function(event) {
                                win.scrollStage(event) }
                            onSecondary: win.openContext("app",
                                stageApp.modelData.name,
                                stageApp.modelData.exec,
                                stageApp.modelData.running)
                            onClicked: if (win.cellsLive)
                                Apps.launchExec(
                                    stageApp.modelData.exec)
                            onDwellActivated: if (win.cellsLive)
                                Apps.launchExec(
                                    stageApp.modelData.exec) }
                        Accessible.role: Accessible.Button
                        Accessible.name: stageApp.modelData.name
                        Accessible.description:
                            stageApp.modelData.running === true
                            ? qsTr("Recent app, running")
                            : qsTr("Recent app")
                        Accessible.onPressAction:
                            if (win.cellsLive)
                                Apps.launchExec(
                                    stageApp.modelData.exec) } } }
            Column { width: parent.width; spacing: 8
                visible: win.stageItems
                Repeater { model: ["Downloads", "Trash"]
                    delegate: Item { id: stageItem
                        required property string modelData
                        required property int index
                        readonly property int kbCellIndex:
                            (win.stageRecent ? win.stageRecents.length : 0)
                            + stageItem.index
                        width: stageCol.width
                        height: stageItemCol.implicitHeight
                        Column { id: stageItemCol
                            anchors.fill: parent; spacing: 2
                            GlassUI.GlassIcon {
                                anchors.horizontalCenter:
                                    parent.horizontalCenter
                                name: stageItem.modelData === "Trash"
                                      ? "trash" : "download"
                                width: 28; height: 28
                                color: Theme.text
                                haloColor: win.stageHalo }
                            // F9: full Trash gets a filled
                            // badge (vendored MacTahoe set has
                            // no trash-full glyph to swap to).
                            Rectangle { width: 6; height: 6; radius: 3
                                anchors.horizontalCenter: parent.horizontalCenter
                                color: Theme.chromeInk
                                visible: stageItem.modelData === "Trash"
                                         && !Apps.trashEmpty }
                            Text { textFormat: Text.PlainText; width: parent.width
                                   Accessible.ignored: true
                                   textFormat: Text.PlainText
                                   text: stageItem.modelData
                                         === "Trash"
                                         && !Apps.trashEmpty
                                       ? qsTr("Trash (%1)").arg(
                                             Apps.trashCount)
                                       : stageItem.modelData
                                   elide: Text.ElideRight
                                   color: Theme.text
                                   style: win.stageTextStyle
                                   styleColor: win.stageHalo
                                   font.family: Theme.font
                                   font.pixelSize: Theme.caption
                                   horizontalAlignment:
                                       Text.AlignHCenter } }
                        Rectangle { anchors.fill: parent; radius: Theme.radiusMedia
                            color: stageItemArea.containsPress
                                   ? Theme.pressedShade : Theme.cardHover
                            border.width: (win.kbIndex === stageItem.kbCellIndex
                                           || stageDrop.containsDrag) ? 2 : 0
                            border.color: Theme.focusRing
                            opacity: (stageItemArea.containsMouse
                                      || stageItemArea.containsPress
                                      || border.width > 0)
                                     && win.cellsLive ? 1 : 0
                            Behavior on opacity { NumberAnimation {
                                duration: Theme.reduceMotion
                                          ? 0 : Theme.fadeMs } } }
                        // F6: drag files onto Trash/Downloads
                        // (mac reflex); drop ring = border above.
                        DropArea { id: stageDrop
                            anchors.fill: parent
                            enabled: win.cellsLive
                            onDropped: function(drop) {
                                if (!win.cellsLive) return
                                for (var i = 0; i < drop.urls.length; ++i) {
                                    var url = String(drop.urls[i])
                                    var path = decodeURIComponent(
                                        url.indexOf("file://") === 0
                                            ? url.slice(7) : url)
                                    if (stageItem.modelData === "Trash")
                                        Apps.moveToTrash(path)
                                    else Apps.moveToDownloads(path) }
                                drop.acceptProposedAction() } }
                        Timer { id: itemTipTimer; interval: 650
                            onTriggered: win.showTooltip(
                                stageItem.modelData, stageItem) }
                        DwellArea { id: stageItemArea
                            anchors.fill: parent
                            dwellArmed: win.cellsLive
                            onEntered: itemTipTimer.restart()
                            onExited: { itemTipTimer.stop()
                                        win.hideTooltip() }
                            onWheel: function(event) {
                                win.scrollStage(event) }
                            onSecondary: win.openContext(
                                stageItem.modelData === "Trash"
                                    ? "trash" : "downloads",
                                stageItem.modelData, "", false)
                            onClicked: if (win.cellsLive)
                                stageItem.activate()
                            onDwellActivated: if (win.cellsLive)
                                stageItem.activate() }
                        function activate() {
                            if (stageItem.modelData === "Trash")
                                Apps.openTrash()
                            else Apps.openDownloads()
                        }
                        Accessible.role: Accessible.Button
                        Accessible.name: stageItem.modelData === "Trash"
                            && !Apps.trashEmpty
                            ? qsTr("Trash, %1 items").arg(Apps.trashCount)
                            : stageItem.modelData
                        Accessible.onPressAction:
                            if (win.cellsLive) stageItem.activate()
                        } } }
            Item { id: stageWidget
                width: parent.width
                height: stageWidgetCol.implicitHeight
                visible: win.stageWidgets
                Column { id: stageWidgetCol
                    anchors.fill: parent; spacing: 2
                    Text { textFormat: Text.PlainText; width: parent.width
                           Accessible.ignored: true
                           textFormat: Text.PlainText
                           text: win.stageClock
                           color: Theme.text
                           style: win.stageTextStyle
                           styleColor: win.stageHalo
                           font.family: Theme.font
                           font.pixelSize: Theme.title3
                           font.bold: true
                           horizontalAlignment: Text.AlignHCenter }
                    // Battery: real readings only; battery < 0 means
                    // no Battery supply found/readable, never a
                    // fabricated mains/plugged-in claim (WidgetsPanel
                    // parity).
                    Text { textFormat: Text.PlainText; width: parent.width
                           Accessible.ignored: true
                           textFormat: Text.PlainText
                           text: System.battery >= 0
                               ? (System.batteryCharging
                                  ? qsTr("Battery %1%, charging").arg(
                                        System.battery)
                                  : qsTr("Battery %1%").arg(
                                        System.battery))
                               : qsTr("No battery")
                           color: win.stageMuted
                           style: win.stageTextStyle
                           styleColor: win.stageHalo
                           font.family: Theme.font
                           font.pixelSize: Theme.caption
                           font.weight: win.stageMutedWeight
                           horizontalAlignment: Text.AlignHCenter } }
                Rectangle { anchors.fill: parent; radius: Theme.radiusMedia
                    color: stageWidgetArea.containsPress
                           ? Theme.pressedShade : Theme.cardHover
                    border.width: win.kbIndex >= 0
                        && win.kbIndex === win.cellList().length - 1
                        && win.stageWidgets ? 2 : 0
                    border.color: Theme.focusRing
                    opacity: (stageWidgetArea.containsMouse
                              || stageWidgetArea.containsPress
                              || border.width > 0)
                             && win.cellsLive ? 1 : 0
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.reduceMotion
                                  ? 0 : Theme.fadeMs } } }
                DwellArea { id: stageWidgetArea
                    anchors.fill: parent
                    dwellArmed: win.cellsLive && win.stageWidgets
                    onWheel: function(event) { win.scrollStage(event) }
                    onSecondary: win.openContext("widgets",
                        qsTr("Widgets"), "", false)
                    onClicked: if (win.cellsLive)
                        ShellState.toggleWidgets()
                    onDwellActivated: if (win.cellsLive)
                        ShellState.toggleWidgets() }
                Accessible.role: Accessible.Button
                Accessible.checkable: true
                Accessible.checked: ShellState.widgetsOpen
                Accessible.name: qsTr("Widgets")
                Accessible.description: (win.stageClock !== ""
                    ? win.stageClock + ", " : "")
                    + (System.battery >= 0
                       ? (System.batteryCharging
                          ? qsTr("Battery %1%, charging").arg(System.battery)
                          : qsTr("Battery %1%").arg(System.battery))
                       : qsTr("No battery"))
                Accessible.onPressAction:
                    if (win.cellsLive)
                        ShellState.toggleWidgets() }
        }
        }
        GlassScrollBar { target: stageFlick
            surfaceName: qsTr("Stage Manager scroll bar")
            anchors.right: Qt.application.layoutDirection === Qt.RightToLeft ? undefined : parent.right; anchors.rightMargin: 0
            anchors.left: Qt.application.layoutDirection === Qt.RightToLeft ? parent.left : undefined; anchors.leftMargin: 0
            anchors.top: parent.top; anchors.topMargin: 12
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 12 }
    }
    // F4 tooltip: full (unelided) name beside the strip,
    // Dock 650ms delay; surface widens to hold it (width).
    GlassPanel { id: stageTooltip; z: 3
        visible: win.tooltipText !== "" && win.cellsLive
        radius: Theme.radiusMedia
        color: Theme.tooltipGlass
        width: Math.min(160, tipText.implicitWidth + 20)
        height: tipText.implicitHeight + 12
        x: win.stageRight ? stageStrip.x - width - 8
                          : stageStrip.x + stageStrip.width + 8
        y: Math.max(4, Math.min(win.height - height - 4,
                                win.tooltipY - height / 2))
        Text { id: tipText; anchors.centerIn: parent
            width: Math.min(140, implicitWidth)
            textFormat: Text.PlainText
            text: win.tooltipText; elide: Text.ElideRight
            color: Theme.text; font.family: Theme.font
            font.pixelSize: Theme.caption } }
    // F4 context menu beside the strip; rows removed when
    // inapplicable (contextItems), keyboard via strip Keys.
    GlassPanel { id: stageContext; z: 4
        visible: win.contextKind !== "" && win.cellsLive
        radius: Theme.radiusMedia
        color: Theme.menuGlass
        width: 188
        height: ctxCol.implicitHeight + 12
        x: win.stageRight ? stageStrip.x - width - 8
                          : stageStrip.x + stageStrip.width + 8
        y: Math.max(4, Math.min(win.height - height - 4,
                                stageStrip.y + 12))
        Column { id: ctxCol; anchors.fill: parent
            anchors.margins: 6; spacing: 2
            Repeater { model: win.contextItems()
                delegate: Rectangle { required property var modelData
                    required property int index
                    width: ctxCol.width; height: 26
                    radius: Theme.radiusMedia
                    color: win.contextHighlight === index
                           || ctxArea.containsMouse
                           ? Theme.cardHover : "transparent"
                    Text { anchors.left: parent.left
                        anchors.leftMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        textFormat: Text.PlainText
                        text: modelData.label
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    MouseArea { id: ctxArea; anchors.fill: parent
                        hoverEnabled: true
                        onEntered: win.contextHighlight = index
                        onClicked: win.runContext(modelData.action) }
                    Accessible.role: Accessible.MenuItem
                    Accessible.name: modelData.label
                    Accessible.onPressAction:
                        win.runContext(modelData.action) } } } }
    // Click-away dismisses the context menu (keyboard Esc
    // also does); only mapped while the menu is open.
    MouseArea { z: 2; anchors.fill: parent
        visible: win.contextKind !== ""
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: win.closeContext() }

}
