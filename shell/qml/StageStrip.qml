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
        property alias acceptedButtons: dwellMouse.acceptedButtons
        property alias cursorShape: dwellMouse.cursorShape
        readonly property alias containsMouse: dwellMouse.containsMouse
        property real dwellProgress: 0
        property bool dwellDone: false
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
            onPressedChanged: if (pressed) dwellArea.dwellSupersede() }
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
            onPressed: dwellArea.dwellSupersede()
            onClicked: function(mouse) { dwellArea.clicked(mouse) }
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
    width: 96 // 12 left inset + 84 strip (see header)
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
    readonly property var stageRecents: {
        // Stage off (the default): don't walk the Dock list
        // on every dock change for a strip not on screen.
        if (!win.stageOn) return []
        var out = [], list = Apps.dock
        for (var i = 0; i < list.length; ++i)
            if (list[i].recent === true) out.push(list[i])
        return out }
    property string stageClock: ""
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
    onStageOnChanged: { win.publishStageRects()
                        win.trackStageRects() }
    Connections { target: ShellState
                  function onLockedChanged() {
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
                           win.stageClock = Qt.formatDateTime(
                               now, "hh:mm")
                           interval = 60000
                               - (now.getSeconds() * 1000
                                  + now.getMilliseconds()) + 50 } }
    Rectangle { id: stageStrip
        // Entrance/exit: slide+scale from the left edge with
        // the panel spring grammar; visible through the exit
        // (visible: stageOn cut the fade-out dead) and hidden
        // while locked, so recent apps never sit under the
        // lock surface waiting to reappear.
        visible: win.stageOn || opacity > 0.01
        anchors.left: parent.left; anchors.leftMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        width: 84; radius: Theme.windowRadius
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
        color: Theme.glassStrong
        border.color: Theme.hairline; border.width: 1
        opacity: win.stageOn && !ShellState.locked ? 1 : 0
        scale: win.stageOn && !ShellState.locked ? 1 : 0.96
        transformOrigin: Item.Left
        transform: Translate {
            x: win.stageOn && !ShellState.locked ? 0 : -18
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
        Flickable { id: stageFlick; anchors.fill: parent
            anchors.margins: 12; clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentHeight: stageCol.implicitHeight
        Column { id: stageCol
            width: stageFlick.width
            spacing: 10
            Text { width: parent.width; text: qsTr("Stage")
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text
                   color: win.stageMuted
                   style: win.stageTextStyle
                   styleColor: win.stageHalo
                   font.family: Theme.font
                   font.pixelSize: Theme.caption; font.bold: true
                   horizontalAlignment: Text.AlignHCenter }
            Text { width: parent.width
                   visible: !win.stageRecent && !win.stageItems
                            && !win.stageWidgets
                   text: qsTr("Nothing shown — turn on recent apps, items or widgets in Settings.")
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
                Text { width: parent.width
                       visible: win.stageRecents.length === 0
                       text: qsTr("No recent apps yet")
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
                                    Text { anchors.centerIn: parent
                                        text: stageApp.modelData.name
                                              .charAt(0).toUpperCase()
                                        color: Theme.text
                                        style: win.stageTextStyle
                                        styleColor: win.stageHalo
                                        font.family: Theme.font
                                        font.pixelSize: Theme.title3
                                        font.bold: true } }
                                Image { id: stageIcon
                                    anchors.fill: parent
                                    source: stageApp.modelData.icon
                                        ? "file://"
                                          + stageApp.modelData.icon : ""
                                    sourceSize.width: 80
                                    sourceSize.height: 80
                                    asynchronous: true
                                    visible: status === Image.Ready } }
                            Text { width: parent.width
                                   Accessible.ignored: true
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
                            color: Theme.cardHover
                            opacity: stageAppArea.containsMouse
                                     && !ShellState.locked ? 1 : 0
                            Behavior on opacity { NumberAnimation {
                                duration: Theme.reduceMotion
                                          ? 0 : Theme.fadeMs } } }
                        DwellArea { id: stageAppArea
                            anchors.fill: parent
                            dwellArmed: win.stageOn
                            onClicked: if (!ShellState.locked)
                                Apps.launchExec(
                                    stageApp.modelData.exec)
                            onDwellActivated: Apps.launchExec(
                                stageApp.modelData.exec) }
                        Accessible.role: Accessible.Button
                        Accessible.name: stageApp.modelData.name
                        Accessible.description: qsTr("Recent app")
                        Accessible.onPressAction:
                            if (!ShellState.locked)
                                Apps.launchExec(
                                    stageApp.modelData.exec) } } }
            Column { width: parent.width; spacing: 8
                visible: win.stageItems
                Repeater { model: ["Downloads", "Trash"]
                    delegate: Item { id: stageItem
                        required property string modelData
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
                            Text { width: parent.width
                                   Accessible.ignored: true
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
                            color: Theme.cardHover
                            opacity: stageItemArea.containsMouse
                                     && !ShellState.locked ? 1 : 0
                            Behavior on opacity { NumberAnimation {
                                duration: Theme.reduceMotion
                                          ? 0 : Theme.fadeMs } } }
                        DwellArea { id: stageItemArea
                            anchors.fill: parent
                            dwellArmed: win.stageOn
                            onClicked: if (!ShellState.locked)
                                stageItem.activate()
                            onDwellActivated: stageItem.activate() }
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
                            if (!ShellState.locked) stageItem.activate()
                        } } }
            Item { id: stageWidget
                width: parent.width
                height: stageWidgetCol.implicitHeight
                visible: win.stageWidgets
                Column { id: stageWidgetCol
                    anchors.fill: parent; spacing: 2
                    Text { width: parent.width
                           Accessible.ignored: true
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
                    Text { width: parent.width
                           Accessible.ignored: true
                           text: System.battery >= 0
                               ? qsTr("Battery %1%").arg(
                                     System.battery)
                               : qsTr("No battery")
                           color: win.stageMuted
                           style: win.stageTextStyle
                           styleColor: win.stageHalo
                           font.family: Theme.font
                           font.pixelSize: Theme.caption
                           font.weight: win.stageMutedWeight
                           horizontalAlignment: Text.AlignHCenter } }
                Rectangle { anchors.fill: parent; radius: Theme.radiusMedia
                    color: Theme.cardHover
                    opacity: stageWidgetArea.containsMouse
                             && !ShellState.locked ? 1 : 0
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.reduceMotion
                                  ? 0 : Theme.fadeMs } } }
                DwellArea { id: stageWidgetArea
                    anchors.fill: parent
                    dwellArmed: win.stageOn && win.stageWidgets
                    onClicked: if (!ShellState.locked)
                        ShellState.toggleWidgets()
                    onDwellActivated: ShellState.toggleWidgets() }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Widgets")
                Accessible.description: (win.stageClock !== ""
                    ? win.stageClock + ", " : "")
                    + (System.battery >= 0
                       ? qsTr("Battery %1%").arg(System.battery)
                       : qsTr("No battery"))
                Accessible.onPressAction:
                    if (!ShellState.locked)
                        ShellState.toggleWidgets() }
        }
        }
        GlassScrollBar { target: stageFlick
            anchors.right: parent.right; anchors.rightMargin: 2
            anchors.top: parent.top; anchors.topMargin: 12
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 12 }
    }

}
