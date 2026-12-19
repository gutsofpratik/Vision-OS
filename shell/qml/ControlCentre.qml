pragma ComponentBehavior: Bound
import QtQuick
import QtQml
import QtQuick.Window
import GlassShell
import GlassUI as GlassUI
// Control Centre, composed to the reference: clear translucent glass
// panel (~340px, wallpaper through, no grey slab). Row 1: Wi-Fi capsule
// (blue circle + white glyph when ON, grey OFF, name + status) beside a
// tall Now Playing card spanning rows 1-2 (artwork tile, title, artist,
// prev/play/next). Row 2 under Wi-Fi: two large glyph-only circles
// (Bluetooth, Nearby). Row 3: Focus capsule + Stage/Mirroring circles.
// Display and Sound are cards with the label INSIDE top-left and the
// slider (small glyph / thick filled track / oval knob / large glyph)
// inside the same card; Sound adds a round AirPlay button at the right.
// Then four glyph-only quick circles and a centred Edit Controls
// capsule. Short click toggles; HOLD Wi-Fi/Bluetooth/Nearby(=Hotspot)/
// Mirroring replaces the panel content with that control's settings
// (everything else hidden, left-to-right slide, back/Esc returns) —
// never a card inside the panel. Blue ON / grey OFF, white filled
// circles for ON connectivity, thin white hairline, no coloured curve.
// Missing backend = dimmed honest "Not available", never fake ON.
Window {
    id: win
    objectName: "controlcentre"; property bool open: ShellState.controlCentreOpen
    visible: open || panel.opacity > 0.01; color: "transparent"
    flags: Qt.FramelessWindowHint; width: 356
    // Height follows content (hidden tiles / detail views shrink the
    // panel, no dead slab): topMargin 40 + bottom margin 8 + column
    // margins 28. The hidden status line still counts in mainCol's
    // implicitHeight, so subtract it while empty.
    height: win.view === "main"
            ? 76 + mainCol.implicitHeight - (win.status === "" ? 12 : 0)
            : 76 + detailCol.implicitHeight
    Behavior on height { enabled: !Theme.reduceMotion
        SpringAnimation { spring: Theme.springPanel
        damping: Theme.springDamping; epsilon: 0.25 } }
    property string status: ""
    property string view: "main" // main | wifi | bluetooth | hotspot | cast | focus | display | sound | edit
    // Staggered content cascade on open / pane change (interruptible:
    // restarting mid-flight continues from the current value).
    property real cascade: 1
    property real detailCascade: 1
    // Stage values cached as arrays: stage(i) was called twice
    // per row (opacity + transform) on every cascade frame.
    // One array rebuild per cascade tick serves every row.
    readonly property var stages: {
        var out = []
        for (var i = 0; i < 6; ++i)
            out.push(Math.max(0, Math.min(1,
                (win.cascade - i * 0.08) / 0.6)))
        return out
    }
    readonly property var detailStages: {
        var out = []
        for (var i = 0; i < 8; ++i)
            out.push(Math.max(0, Math.min(1,
                (win.detailCascade - i * 0.1) / 0.6)))
        return out
    }
    NumberAnimation { id: cascadeAnim; target: win; property: "cascade"
        from: 0; to: 1; duration: Theme.cascadeMs; easing.type: Easing.OutQuint }
    NumberAnimation { id: detailCascadeAnim; target: win
        property: "detailCascade"; from: 0; to: 1
        duration: Theme.cascadeMs; easing.type: Easing.OutQuint }
    onViewChanged: { win.trackRects(); if (win.open) {
        if (win.view === "main") cascadeAnim.restart()
        else detailCascadeAnim.restart() } }
    // Publish pill rects for per-pill refraction (effect reads
    // glass-rects-controlcentre.json). Walk visible glassPill items.
    function publishPills() {
        if (!win.open && !win.visible) return
        var out = []
        function walk(item) {
            for (var i = 0; i < item.children.length; ++i) {
                var c = item.children[i]
                if (c.glassPill && c.visible && c.width > 4) {
                    var p = c.mapToItem(null, 0, 0)
                    var q = c.mapToItem(null, c.width, c.height)
                    out.push([p.x, p.y, q.x - p.x, q.y - p.y,
                              (c.radius !== undefined ? c.radius : 20)
                              * (q.x - p.x) / c.width])
                }
                walk(c)
            }
        }
        walk(panel)
        ShellPrefs.publishGlassRects("controlcentre", out, win.open)
    }
    property int rectTrackTicks: 0
    function trackRects() { win.rectTrackTicks = Theme.rectTrackTicks
                            pillTimer.restart() }
    Timer { id: pillTimer; interval: Theme.rectTrackMs; repeat: true
            onTriggered: { if (win.open || win.visible)
                               win.publishPills()
                           if (--win.rectTrackTicks <= 0) { stop()
                               if (!win.open)
                                   ShellPrefs.publishGlassRects(
                                       "controlcentre", []) } } }
    onOpenChanged: { win.publishPills(); win.trackRects() }
    onHeightChanged: win.trackRects()
    property bool showNearby: true
    property bool showStage: true
    property bool showMirror: true
    function pref(key, fallback) {
        return ShellPrefs.getString("cc/" + key, fallback ? "1" : "0") === "1"
    }
    function setPref(key, v) { ShellPrefs.setString("cc/" + key, v ? "1" : "0") }
    // Settings > Desktop & Dock > Stage (shared customize/*):
    // the circle below toggles the desktop Stage strip for real
    // (Wallpaper.qml renders it); re-read on open + watcher.
    property bool stageOn: false
    function loadPrefs() {
        win.showNearby = win.pref("show-nearby", true)
        win.showStage = win.pref("show-stage", true)
        win.showMirror = win.pref("show-mirror", true)
        var st = ShellPrefs.sharedGet(
            "customize/desktop-dock-stage-manager", "")
        win.stageOn = st === true || st === "true" || st === 1
                      || st === "1"
    }
    // Closed panel: loadPrefs on show (onVisibleChanged)
    // covers it; don't re-read prefs for invisible tiles on
    // every shared-store change.
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() {
                      if (win.open) win.loadPrefs() } }
    Timer { id: brightTimer; interval: 180; property int pending: 0
            onTriggered: win.status = System.setBrightness(pending)
                         ? "" : "Brightness couldn't change" }
    Timer { id: volTimer; interval: 180; property int pending: 0
            onTriggered: {
                var ok = System.setVolume(pending)
                win.status = ok ? "" : "Volume couldn't change"
                if (ok) System.playEarcon("volume") } }
    function openSettings(pane) {
        ShellState.closeOverlays()
        Apps.launchExec("glass-settings --pane=" + pane)
    }

    // Glyph kinds GlassIcon carries under Vision names
    // (nearby/stage/mirror/music/transport): thin wrapper keeping the
    // kind/tint API; rendering is Phosphor via GlassUI.GlassIcon.
    component Glyph: GlassUI.GlassIcon {
        property string kind: "music"
        property color tint: Theme.text
        name: kind
        color: tint
        width: 24; height: 24
    }

    // Glyph-only glass circle (connectivity / stage / quick controls).
    // ON = blue filled + white glyph; OFF/unavailable = grey + muted.
    component CircleBtn: Rectangle {
        id: circ
        property bool glassPill: true
        property string icon: ""        // GlassIcon name, or…
        property string glyph: ""       // …original Glyph kind
        property bool on: false
        property bool available: true
        property bool holdable: false
        property bool checkable: true
        property string name: ""
        property string description: ""
        signal clicked()
        signal held()
        width: 66; height: 66; radius: width / 2
        color: circ.on && circ.available ? Theme.accent
               : (circArea.containsMouse ? Theme.cardHover : Theme.off)
        border.color: circ.activeFocus ? Theme.focusRing : Theme.hairline
        border.width: circ.activeFocus ? 2 : 1
        opacity: circ.available ? 1.0 : 0.55
        scale: circArea.pressed ? Theme.pressScale : 1.0
        Behavior on scale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springSnap
            damping: Theme.springDamping; epsilon: 0.002 } }
        property real holdP: 0
        NumberAnimation { id: holdAnim; target: circ; property: "holdP"
            from: 0; to: 1; duration: Theme.holdMs; easing.type: Easing.Linear }
        NumberAnimation { id: holdReset; target: circ; property: "holdP"
            to: 0; duration: Theme.holdResetMs; easing.type: Easing.OutCubic }
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        Accessible.role: circ.checkable ? Accessible.CheckBox
                                        : Accessible.Button
        Accessible.name: circ.name
        Accessible.description: circ.holdable
                && circ.description.indexOf("Hold") < 0
            ? (circ.description !== "" ? circ.description + ". " : "")
              + "Hold, or press Right when focused, for details."
            : circ.description
        Accessible.checked: circ.on
        Accessible.onPressAction: circ.clicked()
        // Hold-for-detail must be keyboard-reachable too: an
        // unavailable-but-holdable circle (Nearby, Mirroring)
        // still takes focus, Space reports the honest status,
        // and Right opens the detail the hold would (menu
        // submenu grammar). Without this Hotspot had no
        // keyboard route at all.
        activeFocusOnTab: Theme.keyboardNavigation
            && (circ.available || circ.holdable)
        Keys.onSpacePressed: circ.clicked()
        Keys.onReturnPressed: circ.clicked()
        Keys.onEnterPressed: circ.clicked() // keypad Enter
        Keys.onRightPressed: event => {
            if (circ.holdable) circ.held()
            else event.accepted = false }
        // Dwell control (Theme, live): circles/capsules were the
        // panel's click/keyboard-only controls (PillButton and
        // ToggleTile already dwell). Resting 1.2 s clicks through
        // the same clicked() as tap/Space/Accessible press --
        // unavailable circles report their honest status, exactly
        // as a click does. Moving >8px restarts, leaving cancels,
        // once per entry; the open guard stops a pause outliving
        // the panel from toggling into a closed Control Centre.
        property real dwellProgress: 0
        property bool dwellDone: false
        property real dwellX: 0
        property real dwellY: 0
        NumberAnimation { id: circDwellAnim; target: circ
            property: "dwellProgress"; from: 0; to: 1; duration: Theme.dwellMs
            onFinished: { circ.dwellDone = true
                if (Theme.dwellControl
                        && ShellState.controlCentreOpen)
                    circ.clicked() } }
        function dwellStart(x, y) {
            circ.dwellX = x; circ.dwellY = y
            if (Theme.dwellControl && !circ.dwellDone)
                circDwellAnim.restart()
        }
        function dwellCancel() {
            circDwellAnim.stop(); circ.dwellProgress = 0
            circ.dwellDone = false
        }
        property color glyphColor: circ.on && circ.available ? "white"
            : (circ.available ? Theme.text : Theme.muted)
        Item { anchors.fill: parent
            scale: circ.on && circ.available ? 1.0 : 0.9
            Behavior on scale { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springSnap
                damping: Theme.springDamping; epsilon: 0.002 } }
            GlassUI.GlassIcon { visible: circ.icon !== ""; name: circ.icon
                weight: circ.on && circ.available ? "fill" : "bold"
                anchors.centerIn: parent
                width: circ.width * 0.42; height: circ.height * 0.42
                color: circ.glyphColor }
            Glyph { visible: circ.glyph !== ""; kind: circ.glyph
                anchors.centerIn: parent
                width: circ.width * 0.46; height: circ.height * 0.46
                tint: circ.glyphColor } }
        // Hold-progress ring: fills over the 550ms hold so the
        // hold-for-details grammar is discoverable, never a surprise.
        // Loader-built while holding only: every circle carried
        // a Canvas (FBO) for the whole session to show a ring
        // for 550 ms.
        Loader { anchors.fill: parent; active: circ.holdP > 0.01
            sourceComponent: Canvas { anchors.fill: parent
                antialiasing: true
                property real p: circ.holdP
                onPChanged: requestPaint()
                onPaint: { var ctx = getContext("2d"); ctx.reset()
                    ctx.strokeStyle = Theme.accent; ctx.lineWidth = 3
                    ctx.lineCap = "round"; ctx.beginPath()
                    ctx.arc(width / 2, height / 2, width / 2 - 2,
                            -Math.PI / 2,
                            -Math.PI / 2 + circ.holdP * Math.PI * 2)
                    ctx.stroke() } } }
        // Dwell pause bar along the circle's lower chord (white
        // on the blue ON fill, like the Search chip).
        Rectangle { height: 2; radius: 1
            color: circ.on && circ.available ? "white" : Theme.accent
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom; anchors.bottomMargin: 9
            width: 34 * circ.dwellProgress
            visible: circ.dwellProgress > 0 && !circ.dwellDone }
        MouseArea { id: circArea; anchors.fill: parent
            hoverEnabled: true
            onEntered: circ.dwellStart(mouseX, mouseY)
            onExited: circ.dwellCancel()
            onPositionChanged: mouse => {
                if (Math.abs(mouse.x - circ.dwellX) > 8
                        || Math.abs(mouse.y - circ.dwellY) > 8)
                    circ.dwellStart(mouse.x, mouse.y) }
            pressAndHoldInterval: 550
            property bool didHold: false
            onPressed: { didHold = false
                         if (circ.holdable) holdAnim.restart() }
            onReleased: { holdAnim.stop(); holdReset.restart() }
            onCanceled: { holdAnim.stop(); holdReset.restart() }
            onPressAndHold: if (circ.holdable) { didHold = true
                holdAnim.stop(); circ.holdP = 0; circ.held() }
            onClicked: if (!didHold) circ.clicked() }
    }

    // Labelled capsule (Wi-Fi / Focus / detail + edit rows): glass pill,
    // filled circle left, bold name + muted status. Hold-aware.
    component Capsule: Rectangle {
        id: tile
        property bool glassPill: true
        property string label: ""
        property string subtitle: ""
        property string icon: "check"
        property bool on: false
        property bool available: true
        property bool holdable: false
        signal clicked()
        signal held()
        height: 62; radius: height / 2
        color: tileArea.containsMouse ? Theme.cardHover : Theme.card
        border.color: tile.activeFocus ? Theme.focusRing : Theme.hairline
        border.width: tile.activeFocus ? 2 : 1
        opacity: tile.available ? 1.0 : 0.62
        scale: tileArea.pressed ? Theme.pressScale : 1.0
        Behavior on scale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springSnap
            damping: Theme.springDamping; epsilon: 0.002 } }
        property real holdP: 0
        NumberAnimation { id: tileHoldAnim; target: tile; property: "holdP"
            from: 0; to: 1; duration: Theme.holdMs; easing.type: Easing.Linear }
        NumberAnimation { id: tileHoldReset; target: tile; property: "holdP"
            to: 0; duration: Theme.holdResetMs; easing.type: Easing.OutCubic }
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        Accessible.role: Accessible.CheckBox
        Accessible.name: tile.label
        Accessible.description: tile.holdable
            ? (tile.subtitle !== "" ? tile.subtitle + ". " : "")
              + "Hold, or press Right when focused, for details."
            : tile.subtitle
        Accessible.checked: tile.on
        Accessible.onPressAction: tile.clicked()
        // Same hold-for-detail keyboard route as CircleBtn.
        activeFocusOnTab: Theme.keyboardNavigation
            && (tile.available || tile.holdable)
        Keys.onSpacePressed: tile.clicked()
        Keys.onReturnPressed: tile.clicked()
        Keys.onEnterPressed: tile.clicked() // keypad Enter
        Keys.onRightPressed: event => {
            if (tile.holdable) tile.held()
            else event.accepted = false }
        // Dwell control: same 1.2 s rest-to-click as CircleBtn
        // above (see its comment); hold-for-detail stays a press.
        property real dwellProgress: 0
        property bool dwellDone: false
        property real dwellX: 0
        property real dwellY: 0
        NumberAnimation { id: tileDwellAnim; target: tile
            property: "dwellProgress"; from: 0; to: 1; duration: Theme.dwellMs
            onFinished: { tile.dwellDone = true
                if (Theme.dwellControl
                        && ShellState.controlCentreOpen)
                    tile.clicked() } }
        function dwellStart(x, y) {
            tile.dwellX = x; tile.dwellY = y
            if (Theme.dwellControl && !tile.dwellDone)
                tileDwellAnim.restart()
        }
        function dwellCancel() {
            tileDwellAnim.stop(); tile.dwellProgress = 0
            tile.dwellDone = false
        }
        Rectangle { id: circle; width: 42; height: 42; radius: 21
            anchors.left: parent.left; anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            color: tile.on && tile.available ? Theme.accent : Theme.off
            border.color: Theme.hairline; border.width: 1
            scale: tile.on && tile.available ? 1.0 : 0.92
            Behavior on scale { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springSnap
                damping: Theme.springDamping; epsilon: 0.002 } }
            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
            GlassUI.GlassIcon { anchors.centerIn: parent; name: tile.icon
                   weight: tile.on && tile.available ? "fill" : "bold"
                   width: 21; height: 21
                   color: tile.on && tile.available ? "white"
                          : (tile.available ? Theme.text : Theme.muted) } }
        Column { anchors.left: circle.right; anchors.leftMargin: 10
                 anchors.right: parent.right; anchors.rightMargin: 8
                 anchors.verticalCenter: parent.verticalCenter; spacing: 1
            Text { text: tile.label; color: Theme.text; elide: Text.ElideRight
                   Accessible.ignored: true // name/description on tile
                   width: parent.width
                   font.family: Theme.font; font.pixelSize: 14; font.bold: true }
            Text { text: tile.subtitle; visible: tile.subtitle !== ""
                   Accessible.ignored: true
                   color: Theme.muted; elide: Text.ElideRight; width: parent.width
                   font.family: Theme.font; font.pixelSize: Theme.callout } }
        Loader { width: 50; height: 50
            x: 6; anchors.verticalCenter: parent.verticalCenter
            active: tile.holdP > 0.01
            sourceComponent: Canvas { anchors.fill: parent
                antialiasing: true
                property real p: tile.holdP
                onPChanged: requestPaint()
                onPaint: { var ctx = getContext("2d"); ctx.reset()
                    ctx.strokeStyle = Theme.accent; ctx.lineWidth = 3
                    ctx.lineCap = "round"; ctx.beginPath()
                    ctx.arc(25, 25, 23, -Math.PI / 2,
                            -Math.PI / 2 + tile.holdP * Math.PI * 2)
                    ctx.stroke() } } }
        // Dwell pause filling along the capsule foot.
        Rectangle { height: 2; radius: 1; color: Theme.accent
            anchors.left: parent.left; anchors.leftMargin: 18
            anchors.bottom: parent.bottom; anchors.bottomMargin: 4
            width: (parent.width - 36) * tile.dwellProgress
            visible: tile.dwellProgress > 0 && !tile.dwellDone }
        MouseArea { id: tileArea; anchors.fill: parent
            hoverEnabled: true
            onEntered: tile.dwellStart(mouseX, mouseY)
            onExited: tile.dwellCancel()
            onPositionChanged: mouse => {
                if (Math.abs(mouse.x - tile.dwellX) > 8
                        || Math.abs(mouse.y - tile.dwellY) > 8)
                    tile.dwellStart(mouse.x, mouse.y) }
            pressAndHoldInterval: 550
            property bool didHold: false
            onPressed: { didHold = false
                         if (tile.holdable) tileHoldAnim.restart() }
            onReleased: { tileHoldAnim.stop(); tileHoldReset.restart() }
            onCanceled: { tileHoldAnim.stop(); tileHoldReset.restart() }
            onPressAndHold: if (tile.holdable) { didHold = true
                tileHoldAnim.stop(); tile.holdP = 0; tile.held() }
            onClicked: if (!didHold) tile.clicked() }
    }

    // Clear CC: pills float directly on wallpaper, no panel slab
    // behind them (screenshot study); each pill is its own glass.
    GlassPanel { id: panel; color: "transparent"; borderColor: "transparent"; shadow: false; material: false
        // Settings > Mouse > Swipe between pages: horizontal
        // scrolling pages to the neighbouring shell panel
        // (ShellState.noteHorizontalScroll); vertical wheel is
        // left unaccepted so lists keep scrolling.
        WheelHandler { enabled: win.open && Theme.mouseSwipePages
            onWheel: event => {
                var horizontal = Math.abs(event.angleDelta.x)
                    > Math.abs(event.angleDelta.y)
                event.accepted = horizontal
                if (horizontal)
                    ShellState.noteHorizontalScroll(
                        event.angleDelta.x) } }
        opacity: win.open ? 1 : 0
        scale: win.open ? 1 : 0.96
        transformOrigin: Item.TopRight
        transform: Translate { y: win.open ? 0 : -14
            Behavior on y { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springPanel
                damping: Theme.springDamping; epsilon: 0.1 } } }
        Behavior on opacity { NumberAnimation {
            duration: win.open ? Theme.panelInMs : Theme.panelOutMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.002 } }
        anchors.fill: parent; anchors.margins: 8; anchors.topMargin: 40

        Item { id: viewport; anchors.fill: parent; clip: true
            // Main pane slides left out; detail slides in from the right.
            Item { id: mainPane; width: viewport.width; height: viewport.height
                // Receded pane is scenery: without this its controls
                // still took tab focus and clicks under the detail.
                enabled: win.view === "main"
                // Parallax recession, not a full-width exit: the
                // main pane stays partly present under the detail.
                x: win.view === "main" ? 0 : -viewport.width * 0.28
                opacity: win.view === "main" ? 1 : 0.35
                scale: win.view === "main" || Theme.reduceMotion ? 1 : 0.97
                transformOrigin: Item.Left
                Behavior on scale { enabled: !Theme.reduceMotion
                    SpringAnimation { spring: Theme.springPanel
                    damping: Theme.springDamping; epsilon: 0.002 } }
                Behavior on x { enabled: !Theme.reduceMotion
                    SpringAnimation { spring: Theme.springPanel
                    damping: Theme.springDamping; epsilon: 0.25 } }
                Behavior on opacity { NumberAnimation {
                    duration: Theme.reduceMotion ? 0 : 240
                    easing.type: Easing.OutQuint } }
                Column { id: mainCol; anchors.fill: parent; anchors.margins: 14; spacing: 10
                    // Rows 1-2: Wi-Fi + Bluetooth/Nearby circles left,
                    // tall Now Playing card right spanning both rows.
                    Row { id: rowTop; width: parent.width; spacing: 10
                        opacity: win.stages[0]
                        transform: Translate { y: (1 - win.stages[0]) * 12 }
                        Column { id: leftTop; spacing: 10
                            width: 160
                            Capsule { width: parent.width; height: 62
                                label: "Wi-Fi"; icon: "wifi"; holdable: true
                                on: System.wifiOn; available: System.wifiAvailable
                                subtitle: !System.wifiAvailable ? "Not available"
                                          : System.wifiOn ? "On" : "Off"
                                onClicked: win.status = System.wifiAvailable
                                    ? (System.setWifi(!System.wifiOn) ? ""
                                       : "Wi-Fi couldn't change")
                                    : "Wi-Fi isn't available"
                                onHeld: win.view = "wifi" }
                            Row { spacing: 10
                                CircleBtn { width: 75; height: 75
                                    icon: "bluetooth"; holdable: true
                                        name: "Bluetooth"
                                    description: !System.bluetoothAvailable
                                        ? "Not available"
                                        : System.bluetoothOn ? "On" : "Off"
                                    on: System.bluetoothOn
                                    available: System.bluetoothAvailable
                                    onClicked: win.status = System.bluetoothAvailable
                                        ? (System.setBluetooth(!System.bluetoothOn) ? ""
                                           : "Bluetooth couldn't change")
                                        : "Bluetooth isn't available"
                                    onHeld: win.view = "bluetooth" }
                                // Nearby: no sharing backend yet — honest
                                // unavailable. HOLD opens Hotspot (the
                                // reference has no Hotspot tile, so its
                                // detail lives here).
                                CircleBtn { width: 75; height: 75
                                    visible: win.showNearby
                                    glyph: "nearby"; holdable: true
                                        name: "Nearby sharing"
                                    description: "Not available. Hold, or press Right when focused, for Hotspot."
                                    on: false; available: false
                                    onClicked: win.status =
                                        "Nearby sharing isn't available yet"
                                    onHeld: win.view = "hotspot" }
                            }
                        }
                        // Now Playing: live MPRIS backend (src/mpris.*,
                        // org.mpris.MediaPlayer2.* on the session bus).
                        // No player = honest "Nothing playing" + Open
                        // Music; a player shows its real title/artist/
                        // artwork and transport drives that player.
                        Rectangle { id: nowPlaying
                            property bool glassPill: true
                            width: parent.width - leftTop.width - 10
                            height: leftTop.height
                            radius: Theme.radiusControlCard; color: Theme.card
                            border.color: nowPlaying.activeFocus
                                ? Theme.focusRing : Theme.hairline
                            border.width: nowPlaying.activeFocus ? 2 : 1
                            Accessible.role: Accessible.Button
                            Accessible.name: Mpris.available
                                ? "Now Playing. " + (Mpris.title !== ""
                                      ? Mpris.title : "Unknown title")
                                  + (Mpris.artist !== ""
                                      ? " by " + Mpris.artist : "")
                                  + ". " + Mpris.playbackStatus + "."
                                : "Now Playing. Nothing playing. Open Music."
                            Accessible.onPressAction: nowPlaying.activate()
                            activeFocusOnTab: Theme.keyboardNavigation
                            Keys.onSpacePressed: nowPlaying.activate()
                            Keys.onReturnPressed: nowPlaying.activate()
                            Keys.onEnterPressed: nowPlaying.activate()
                            function activate() {
                                if (Mpris.available) {
                                    if (Mpris.canPlayPause) Mpris.playPause()
                                    else win.status =
                                        "This player can't play or pause"
                                } else { ShellState.closeOverlays()
                                         Apps.launchExec("glass-music") } }
                            GlassEdge { anchors.fill: parent; radius: Theme.radiusControlCard }
                            Column { anchors.fill: parent; anchors.margins: 14
                                     spacing: 7
                                Rectangle { width: 46; height: 46; radius: 11
                                    color: Theme.off; clip: true
                                    border.color: Theme.hairline; border.width: 1
                                    Image { id: artImg; anchors.fill: parent
                                        source: Mpris.artUrl
                                        fillMode: Image.PreserveAspectCrop
                                        sourceSize.width: 92
                                        sourceSize.height: 92
                                        asynchronous: true
                                        visible: status === Image.Ready }
                                    Glyph { anchors.centerIn: parent
                                        kind: "music"; width: 24; height: 24
                                        tint: Theme.muted
                                        visible: artImg.status
                                                 !== Image.Ready } }
                                Text { text: !Mpris.available
                                           ? "Nothing playing"
                                           : Mpris.title !== "" ? Mpris.title
                                           : "Unknown title"
                                       color: Theme.text; elide: Text.ElideRight
                                       width: parent.width
                                       font.family: Theme.font; font.pixelSize: 14
                                       font.bold: true }
                                Text { text: !Mpris.available ? "Open Music"
                                           : Mpris.artist !== "" ? Mpris.artist
                                           : Mpris.album !== "" ? Mpris.album
                                           : Mpris.playerName
                                       color: Mpris.available ? Theme.muted
                                                              : Theme.accent
                                       elide: Text.ElideRight
                                       width: parent.width
                                       font.family: Theme.font; font.pixelSize: Theme.callout }
                                Row { spacing: 18; topPadding: 2
                                    Repeater {
                                        model: ["prev", "play", "next"]
                                        Item { id: transport
                                            required property string modelData
                                            readonly property bool usable:
                                                transport.modelData === "prev"
                                                ? Mpris.canPrev
                                                : transport.modelData === "next"
                                                ? Mpris.canNext
                                                : Mpris.canPlayPause
                                            width: 26; height: 26
                                            opacity: transport.usable ? 1 : 0.38
                                            Behavior on opacity {
                                                NumberAnimation {
                                                    duration: Theme.fadeMs } }
                                            scale: transportArea.pressed
                                                   && transport.usable
                                                   ? 0.88 : 1.0
                                            Behavior on scale {
                                                enabled: !Theme.reduceMotion
                                                SpringAnimation {
                                                    spring: Theme.springSnap
                                                    damping: Theme.springDamping
                                                    epsilon: 0.002 } }
                                            Accessible.role: Accessible.Button
                                            Accessible.name: transport.modelData
                                                === "prev" ? "Previous track"
                                                : transport.modelData === "next"
                                                ? "Next track"
                                                : Mpris.playbackStatus
                                                  === "Playing" ? "Pause"
                                                : "Play"
                                            Accessible.description:
                                                transport.usable ? ""
                                                : Mpris.available
                                                  ? "Not available for this player"
                                                  : "Nothing playing"
                                            // Keyboard/AT route to the
                                            // same action (and the same
                                            // honest status when the
                                            // control is unusable);
                                            // focusable even then so
                                            // the reason is discoverable.
                                            Accessible.onPressAction:
                                                transport.activate()
                                            activeFocusOnTab:
                                                Theme.keyboardNavigation
                                            Keys.onSpacePressed:
                                                transport.activate()
                                            Keys.onReturnPressed:
                                                transport.activate()
                                            Keys.onEnterPressed:
                                                transport.activate()
                                            function activate() {
                                                if (!transport.usable) {
                                                    win.status = Mpris.available
                                                        ? "That control isn't available for this player"
                                                        : "Nothing is playing"
                                                } else if (transport.modelData
                                                               === "prev")
                                                    Mpris.previous()
                                                else if (transport.modelData
                                                             === "next")
                                                    Mpris.next()
                                                else Mpris.playPause() }
                                            Rectangle {
                                                anchors.fill: parent
                                                anchors.margins: -3
                                                radius: Theme.radiusSmall; color: "transparent"
                                                visible: transport.activeFocus
                                                border.color: Theme.focusRing
                                                border.width: Theme.focusBorderWidth }
                                            Glyph { anchors.centerIn: parent
                                                kind: transport.modelData
                                                      === "play"
                                                      && Mpris.playbackStatus
                                                         === "Playing"
                                                      ? "pause"
                                                      : transport.modelData
                                                width: transport.modelData === "play"
                                                       ? 24 : 21
                                                height: width
                                                tint: Theme.text }
                                            MouseArea { id: transportArea
                                                anchors.fill: parent
                                                anchors.margins: -4
                                                onClicked:
                                                    transport.activate() } }
                                    }
                                }
                            }
                            MouseArea { id: npArea; anchors.fill: parent; z: -1
                                onClicked: if (!Mpris.available) {
                                    ShellState.closeOverlays()
                                    Apps.launchExec("glass-music") } }
                        }
                    }
                    // Row 3: Focus capsule + Stage / Mirroring circles.
                    Row { id: rowFocus; width: parent.width; spacing: 10
                        opacity: win.stages[1]
                        transform: Translate { y: (1 - win.stages[1]) * 12 }
                        Capsule { width: leftTop.width; height: 66
                            label: "Focus"; icon: "focus"; holdable: true
                            on: Notifications.focusMode
                            subtitle: Notifications.focusMode ? Notifications.focusModeName : "Off"
                            onClicked: Notifications.setFocusMode(
                                           !Notifications.focusMode)
                            onHeld: win.view = "focus" }
                        // Stage strip on the desktop (Wallpaper):
                        // a real toggle of the shared Settings key.
                        CircleBtn { width: 66; height: 66
                            visible: win.showStage
                            glyph: "stage"
                            name: "Stage"
                            description: win.stageOn
                                ? "On. Recent-apps strip on the desktop."
                                : "Off"
                            on: win.stageOn
                            onClicked: {
                                ShellPrefs.sharedSet(
                                    "customize/desktop-dock-stage-manager",
                                    !win.stageOn)
                                win.loadPrefs() } }
                        CircleBtn { width: 66; height: 66
                            visible: win.showMirror
                            glyph: "mirror"; holdable: true
                            name: "Screen mirroring"
                            description: "Not available. Hold, or press Right when focused, for Screen Cast."
                            on: false; available: false
                            onClicked: win.status =
                                "Screen mirroring isn't available yet"
                            onHeld: win.view = "cast" }
                    }
                    // Display card: label inside top-left, slider inside.
                    Rectangle { id: displayCard; width: parent.width; height: 74
                        property bool glassPill: true
                        radius: Theme.radiusControlCard; color: Theme.card
                        border.color: Theme.hairline; border.width: 1
                        opacity: win.stages[2]
                        transform: Translate { y: (1 - win.stages[2]) * 12 }
                        GlassEdge { anchors.fill: parent; radius: Theme.radiusControlCard }
                        Text { anchors.left: parent.left; anchors.leftMargin: 16
                               anchors.top: parent.top; anchors.topMargin: 11
                               text: "Display"; color: Theme.text
                               font.family: Theme.font; font.pixelSize: Theme.fontSize
                               font.bold: true }
                        Text { anchors.right: parent.right; anchors.rightMargin: 44
                               anchors.top: parent.top; anchors.topMargin: 12
                               text: System.brightness >= 0
                                     ? System.brightness + "%" : "Not available"
                               color: Theme.muted
                               font.family: Theme.font; font.pixelSize: Theme.subhead }
                        Rectangle { width: 24; height: 24; radius: 12
                            anchors.right: parent.right; anchors.rightMargin: 10
                            anchors.top: parent.top; anchors.topMargin: 8
                            color: dispExpandHover.hovered ? Theme.cardHover : Theme.off
                            Behavior on color { ColorAnimation {
                                duration: Theme.hoverMs } }
                            border.color: activeFocus ? Theme.focusRing
                                                      : Theme.hairline
                            border.width: activeFocus ? 2 : 1
                            scale: dispExpandArea.pressed ? Theme.pressScaleIcon : 1
                            Behavior on scale { enabled: !Theme.reduceMotion
                                SpringAnimation {
                                spring: Theme.springSnap
                                damping: Theme.springDamping; epsilon: 0.002 } }
                            Accessible.role: Accessible.Button
                            Accessible.name: "Display details"
                            Accessible.onPressAction: win.view = "display"
                            activeFocusOnTab: Theme.keyboardNavigation
                            Keys.onSpacePressed: win.view = "display"
                            Keys.onReturnPressed: win.view = "display"
                            Keys.onEnterPressed: win.view = "display"
                            GlassUI.GlassIcon { anchors.centerIn: parent
                                name: "chevron-down"; width: 13; height: 13
                                color: Theme.muted }
                            HoverHandler { id: dispExpandHover }
                            MouseArea { id: dispExpandArea
                                anchors.fill: parent; anchors.margins: -6
                                onClicked: win.view = "display" } }
                        SliderLike { anchors.left: parent.left
                            anchors.leftMargin: 16
                            anchors.right: parent.right; anchors.rightMargin: 16
                            anchors.bottom: parent.bottom; anchors.bottomMargin: 7
                            icon: "sun"; iconRight: "sun"
                            label: "Display brightness"
                            enabled: System.brightness >= 0
                            value: System.brightness >= 0 ? System.brightness : 0
                            // Backend set*() runs CLIs synchronously;
                            // debounce drags, commit on release.
                            onMoved: v => { brightTimer.pending = v; brightTimer.restart() }
                            onReleased: v => { brightTimer.stop()
                                win.status = System.setBrightness(v)
                                    ? "" : "Brightness couldn't change" } }
                    }
                    // Sound card: same, plus round AirPlay button right.
                    Rectangle { id: soundCard; width: parent.width; height: 74
                        property bool glassPill: true
                        radius: Theme.radiusControlCard; color: Theme.card
                        border.color: Theme.hairline; border.width: 1
                        opacity: win.stages[3]
                        transform: Translate { y: (1 - win.stages[3]) * 12 }
                        GlassEdge { anchors.fill: parent
                                    radius: Theme.radiusControlCard }
                        Text { anchors.left: parent.left; anchors.leftMargin: 16
                               anchors.top: parent.top; anchors.topMargin: 11
                               text: "Sound"; color: Theme.text
                               font.family: Theme.font; font.pixelSize: Theme.fontSize
                               font.bold: true }
                        Text { anchors.right: parent.right; anchors.rightMargin: 44
                               anchors.top: parent.top; anchors.topMargin: 12
                               text: System.volume < 0 ? "Not available"
                                     : System.volumeMuted ? "Muted"
                                     : System.volume + "%"
                               color: Theme.muted
                               font.family: Theme.font; font.pixelSize: Theme.subhead }
                        Rectangle { width: 24; height: 24; radius: 12
                            anchors.right: parent.right; anchors.rightMargin: 10
                            anchors.top: parent.top; anchors.topMargin: 8
                            color: sndExpandHover.hovered ? Theme.cardHover : Theme.off
                            Behavior on color { ColorAnimation {
                                duration: Theme.hoverMs } }
                            border.color: activeFocus ? Theme.focusRing
                                                      : Theme.hairline
                            border.width: activeFocus ? 2 : 1
                            scale: sndExpandArea.pressed ? Theme.pressScaleIcon : 1
                            Behavior on scale { enabled: !Theme.reduceMotion
                                SpringAnimation {
                                spring: Theme.springSnap
                                damping: Theme.springDamping; epsilon: 0.002 } }
                            Accessible.role: Accessible.Button
                            Accessible.name: "Sound details"
                            Accessible.onPressAction: win.view = "sound"
                            activeFocusOnTab: Theme.keyboardNavigation
                            Keys.onSpacePressed: win.view = "sound"
                            Keys.onReturnPressed: win.view = "sound"
                            Keys.onEnterPressed: win.view = "sound"
                            GlassUI.GlassIcon { anchors.centerIn: parent
                                name: "chevron-down"; width: 13; height: 13
                                color: Theme.muted }
                            HoverHandler { id: sndExpandHover }
                            MouseArea { id: sndExpandArea
                                anchors.fill: parent; anchors.margins: -6
                                onClicked: win.view = "sound" } }
                        SliderLike { id: volSlider
                            anchors.left: parent.left; anchors.leftMargin: 16
                            anchors.right: mirrorBtn.left; anchors.rightMargin: 10
                            anchors.bottom: parent.bottom; anchors.bottomMargin: 7
                            label: System.volumeMuted ? "Sound volume, muted"
                                                       : "Sound volume"
                            icon: System.volumeMuted ? "sound-mute" : "sound"
                            iconRight: "sound"
                            enabled: System.volume >= 0
                            value: System.volume >= 0 ? System.volume : 0
                            onMoved: v => { volTimer.pending = v; volTimer.restart() }
                            onReleased: v => { volTimer.stop()
                                win.status = System.setVolume(v)
                                    ? "" : "Volume couldn't change" }
                            // Tap small speaker = mute toggle.
                            onLeadingClicked: win.status =
                                System.setMuted(!System.volumeMuted)
                                ? "" : "Sound couldn't change" }
                        CircleBtn { id: mirrorBtn; width: 34; height: 34
                            anchors.right: parent.right; anchors.rightMargin: 12
                            anchors.bottom: parent.bottom; anchors.bottomMargin: 5
                            glyph: "mirror"; checkable: false
                            name: "Screen mirroring options"
                            description: "Screen mirroring isn't available yet"
                            onClicked: win.view = "cast" }
                    }
                    // Quick controls: four glyph-only glass circles.
                    Row { id: quickRow
                          anchors.horizontalCenter: parent.horizontalCenter
                          spacing: 14; topPadding: 2
                          opacity: win.stages[4]
                          transform: Translate { y: (1 - win.stages[4]) * 12 }
                        Repeater {
                            model: [
                                { icon: "lock", name: "Lock" },
                                { icon: "gear", name: "Settings" },
                                { icon: "search", name: "Search" },
                                { icon: Theme.light ? "focus" : "sun",
                                  name: Theme.light
                                        ? "Switch to dark appearance"
                                        : "Switch to light appearance" } ]
                            CircleBtn { id: quick
                                required property var modelData
                                required property int index
                                width: 62; height: 62
                                icon: quick.modelData.icon
                                name: quick.modelData.name
                                checkable: false
                                onClicked: {
                                    if (quick.index === 0) {
                                        ShellState.locked = true
                                        ShellState.closeOverlays()
                                    } else if (quick.index === 1) {
                                        win.openSettings("General")
                                    } else if (quick.index === 2) {
                                        ShellState.toggleSearch()
                                    } else {
                                        Theme.light = !Theme.light
                                        ShellPrefs.setAppearanceLight(
                                            Theme.light)
                                    } } }
                        }
                    }
                    Text { text: win.status; color: Theme.muted
                           Accessible.role: Accessible.StaticText
                           Accessible.name: text
                           visible: win.status !== ""
                           opacity: win.stages[5]
                           anchors.horizontalCenter: parent.horizontalCenter
                           horizontalAlignment: Text.AlignHCenter
                           width: parent.width; elide: Text.ElideRight
                           font.family: Theme.font; font.pixelSize: Theme.subhead }
                    // Edit Controls: small capsule, centred.
                    Rectangle { id: editBtn
                        property bool glassPill: true
                        opacity: win.stages[5]
                        transform: Translate { y: (1 - win.stages[5]) * 12 }
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: editText.implicitWidth + 28; height: 30
                        radius: Theme.radiusButton; color: editHover.hovered
                                              ? Theme.cardHover : Theme.card
                        border.color: editBtn.activeFocus ? Theme.focusRing
                                                          : Theme.hairline
                        border.width: editBtn.activeFocus ? 2 : 1
                        scale: editArea.pressed ? Theme.pressScaleIcon : 1.0
                        Behavior on scale { enabled: !Theme.reduceMotion
                            SpringAnimation {
                            spring: Theme.springSnap
                            damping: Theme.springDamping; epsilon: 0.002 } }
                        Behavior on color { ColorAnimation {
                            duration: Theme.fadeMs } }
                        Accessible.role: Accessible.Button
                        Accessible.name: "Edit Controls"
                        Accessible.onPressAction: win.view = "edit"
                        activeFocusOnTab: Theme.keyboardNavigation
                        Keys.onSpacePressed: win.view = "edit"
                        Keys.onReturnPressed: win.view = "edit"
                        Keys.onEnterPressed: win.view = "edit"
                        Text { id: editText; anchors.centerIn: parent
                               text: "Edit Controls"; color: Theme.text
                               font.family: Theme.font; font.pixelSize: Theme.callout }
                        HoverHandler { id: editHover }
                        MouseArea { id: editArea; anchors.fill: parent
                            onClicked: win.view = "edit" } }
                }
            }

            // Detail pane: replaces panel content, slides in from right.
            Item { id: detailPane; width: viewport.width; height: viewport.height
                enabled: win.view !== "main"
                x: win.view === "main" ? viewport.width : 0
                opacity: win.view === "main" ? 0.35 : 1
                Behavior on x { enabled: !Theme.reduceMotion
                    SpringAnimation { spring: Theme.springPanel
                    damping: Theme.springDamping; epsilon: 0.25 } }
                Behavior on opacity { NumberAnimation {
                    duration: Theme.reduceMotion ? 0 : 240
                    easing.type: Easing.OutQuint } }
                Column { id: detailCol; anchors.fill: parent; anchors.margins: 14; spacing: 12
                    Row { spacing: 10
                        opacity: win.detailStages[0]
                        transform: Translate { x: (1 - win.detailStages[0]) * 10 }
                        Rectangle { width: 30; height: 30; radius: 15
                            color: backHover.hovered ? Theme.cardHover : Theme.card
                            Behavior on color { ColorAnimation {
                                duration: Theme.hoverMs } }
                            scale: backArea.pressed ? Theme.pressScaleIcon : 1
                            Behavior on scale { enabled: !Theme.reduceMotion
                                SpringAnimation {
                                spring: Theme.springSnap
                                damping: Theme.springDamping; epsilon: 0.002 } }
                            Accessible.role: Accessible.Button
                            Accessible.name: "Back to Control Centre"
                            Accessible.onPressAction: win.view = "main"
                            activeFocusOnTab: Theme.keyboardNavigation
                            border.color: activeFocus ? Theme.focusRing
                                                      : Theme.hairline
                            border.width: activeFocus ? 2 : 1
                            Keys.onSpacePressed: win.view = "main"
                            Keys.onReturnPressed: win.view = "main"
                            Keys.onEnterPressed: win.view = "main"
                            GlassUI.GlassIcon { anchors.centerIn: parent
                                name: "chevron-left"; width: 16; height: 16
                                color: Theme.text }
                            HoverHandler { id: backHover }
                            MouseArea { id: backArea; anchors.fill: parent
                                anchors.margins: -4
                                onClicked: win.view = "main" } }
                        Text { anchors.verticalCenter: parent.verticalCenter
                               Accessible.role: Accessible.StaticText
                               Accessible.name: text
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.title2; font.bold: true
                               opacity: win.detailStages[2]
                           transform: Translate { y: (1 - win.detailStages[2]) * 10 }
                           text: win.view === "wifi" ? "Wi-Fi"
                                   : win.view === "bluetooth" ? "Bluetooth"
                                   : win.view === "hotspot" ? "Hotspot"
                                   : win.view === "cast" ? "Screen Cast"
                                   : win.view === "focus" ? "Focus"
                                   : win.view === "display" ? "Display"
                                   : win.view === "sound" ? "Sound"
                                   : "Edit Controls" } }
                    // Wi-Fi / Bluetooth detail: real toggle + Settings deep link.
                    Capsule { width: parent.width
                        opacity: win.detailStages[1]
                        transform: Translate { y: (1 - win.detailStages[1]) * 10 }
                        visible: win.view === "wifi" || win.view === "bluetooth"
                                 || win.view === "focus"
                        label: win.view === "wifi" ? "Wi-Fi"
                             : win.view === "bluetooth" ? "Bluetooth" : "Focus"
                        icon: win.view === "wifi" ? "wifi"
                            : win.view === "bluetooth" ? "bluetooth" : "focus"
                        on: win.view === "wifi" ? System.wifiOn
                          : win.view === "bluetooth" ? System.bluetoothOn
                          : Notifications.focusMode
                        available: win.view === "wifi" ? System.wifiAvailable
                                 : win.view === "bluetooth"
                                   ? System.bluetoothAvailable : true
                        subtitle: !available ? "Not available"
                                  : on ? "On" : "Off"
                        onClicked: {
                            if (win.view === "focus")
                                Notifications.setFocusMode(
                                    !Notifications.focusMode)
                            else win.status = win.view === "wifi"
                                ? (System.setWifi(!System.wifiOn) ? ""
                                   : "Wi-Fi couldn't change")
                                : (System.setBluetooth(!System.bluetoothOn)
                                   ? "" : "Bluetooth couldn't change") } }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           Accessible.role: Accessible.StaticText
                           Accessible.name: text
                           opacity: win.detailStages[2]
                           transform: Translate {
                               y: (1 - win.detailStages[2]) * 10 }
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout; lineHeight: 1.35
                           text: win.view === "wifi"
                               ? "Choose a network, see known networks and advanced options in Settings."
                               : win.view === "bluetooth"
                               ? "Pair and manage nearby devices in Settings."
                               : win.view === "hotspot"
                               ? "Hotspot isn't available on this device yet. Nothing is being shared."
                               : win.view === "cast"
                               ? "Screen mirroring isn't available yet. No display is being shared."
                               : win.view === "focus"
                               ? "Focus holds banners and quiets Notification Centre until you turn it off. Notifications are kept, never deleted."
                               : win.view === "display"
                               ? "Brightness applies immediately. Resolution, refresh rate and colour live in Settings."
                               : win.view === "sound"
                               ? "Volume and mute apply immediately. Output devices live in Settings."
                               : "Choose which controls appear in Control Centre. Changes save immediately." }
                    Rectangle { width: parent.width; height: 74
                        visible: win.view === "display" || win.view === "sound"
                        opacity: win.detailStages[2]
                        transform: Translate { y: (1 - win.detailStages[2]) * 10 }
                        radius: Theme.radiusControlCard; color: Theme.card
                        border.color: Theme.hairline; border.width: 1
                        GlassEdge { anchors.fill: parent
                                    radius: Theme.radiusControlCard }
                        Text { anchors.left: parent.left; anchors.leftMargin: 16
                               anchors.top: parent.top; anchors.topMargin: 11
                               text: win.view === "display" ? "Brightness" : "Volume"
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.fontSize; font.bold: true }
                        Text { anchors.right: parent.right; anchors.rightMargin: 16
                               anchors.top: parent.top; anchors.topMargin: 12
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               text: win.view === "display"
                                   ? (System.brightness >= 0
                                      ? System.brightness + "%" : "Not available")
                                   : (System.volume < 0 ? "Not available"
                                      : System.volumeMuted ? "Muted"
                                      : System.volume + "%") }
                        SliderLike { anchors.left: parent.left
                            anchors.leftMargin: 16
                            anchors.right: parent.right; anchors.rightMargin: 16
                            anchors.bottom: parent.bottom; anchors.bottomMargin: 7
                            icon: win.view === "display" ? "sun"
                                  : System.volumeMuted ? "sound-mute" : "sound"
                            iconRight: win.view === "display" ? "sun" : "sound"
                            label: win.view === "display"
                                   ? "Display brightness" : "Sound volume"
                            enabled: win.view === "display"
                                     ? System.brightness >= 0 : System.volume >= 0
                            value: win.view === "display"
                                   ? Math.max(0, System.brightness)
                                   : Math.max(0, System.volume)
                            onMoved: v => {
                                if (win.view === "display") {
                                    brightTimer.pending = v; brightTimer.restart()
                                } else { volTimer.pending = v
                                         volTimer.restart() } }
                            onReleased: v => {
                                if (win.view === "display") {
                                    brightTimer.stop()
                                    win.status = System.setBrightness(v)
                                        ? "" : "Brightness couldn't change"
                                } else { volTimer.stop()
                                    win.status = System.setVolume(v)
                                        ? "" : "Volume couldn't change" } }
                            onLeadingClicked: if (win.view === "sound")
                                win.status = System.setMuted(!System.volumeMuted)
                                    ? "" : "Sound couldn't change" } }
                    Repeater {
                        model: win.view === "wifi" ? [
                            { k: "Current network", v: System.wifiOn ? "Connected" : "—" },
                            { k: "Known networks", v: "In Settings" } ]
                            : win.view === "bluetooth" ? [
                            { k: "This device", v: System.bluetoothOn ? "Discoverable in Settings" : "Off" },
                            { k: "Paired devices", v: "In Settings" } ]
                            : win.view === "hotspot" ? [
                            { k: "Sharing", v: "Off" },
                            { k: "Connected devices", v: "None" } ]
                            : win.view === "cast" ? [
                            { k: "Displays", v: "None found" },
                            { k: "Mirroring", v: "Off" } ]
                            : win.view === "focus" ? [
                            { k: "Banners", v: Notifications.focusMode
                                               ? "Held" : "Shown" },
                            { k: "Waiting", v: Notifications.count + "" } ]
                            : win.view === "display" ? [
                            { k: "Appearance", v: Theme.light ? "Light" : "Dark" },
                            { k: "Night Shift", v: "In Settings" } ]
                            : win.view === "sound" ? [
                            { k: "Output", v: "In Settings" },
                            { k: "AirPlay", v: "Not available yet" } ] : []
                        Rectangle { id: infoRow; required property var modelData
                            required property int index
                            opacity: win.detailStages[3 + infoRow.index]
                            transform: Translate {
                                y: (1 - win.detailStages[3 + infoRow.index]) * 10 }
                            width: parent.width; height: 44
                            Accessible.role: Accessible.StaticText
                            Accessible.name: infoRow.modelData.k
                                + ": " + infoRow.modelData.v
                            radius: Theme.cardRadius; color: Theme.card
                            border.color: Theme.hairline; border.width: 1
                            Text { anchors.left: parent.left; anchors.leftMargin: 14
                                   Accessible.ignored: true
                                   anchors.verticalCenter: parent.verticalCenter
                                   width: parent.width * 0.42
                                   elide: Text.ElideRight
                                   text: infoRow.modelData.k; color: Theme.text
                                   font.family: Theme.font; font.pixelSize: Theme.fontSize }
                            Text { anchors.right: parent.right; anchors.rightMargin: 14
                                   Accessible.ignored: true
                                   anchors.verticalCenter: parent.verticalCenter
                                   width: parent.width * 0.52
                                   elide: Text.ElideRight
                                   horizontalAlignment: Text.AlignRight
                                   text: infoRow.modelData.v; color: Theme.muted
                                   font.family: Theme.font; font.pixelSize: Theme.callout } } }
                    PillButton { visible: win.view !== "edit"
                        opacity: win.detailStages[5]
                        label: "Open Settings"
                        onClicked: win.openSettings(
                            win.view === "wifi" ? "Wi-Fi"
                            : win.view === "bluetooth" ? "Bluetooth"
                            : win.view === "hotspot" ? "Network"
                            : win.view === "focus" ? "Notifications"
                            : win.view === "sound" ? "Sound" : "Displays") }
                    PillButton { visible: win.view === "edit"
                        opacity: win.detailStages[5]
                        label: "Done"; primary: true
                        onClicked: win.view = "main" }
                    // Edit Controls: show/hide persisted tiles.
                    Repeater {
                        model: win.view === "edit" ? [
                            { key: "show-nearby", label: "Nearby" },
                            { key: "show-stage", label: "Stage" },
                            { key: "show-mirror", label: "Mirroring" } ] : []
                        Capsule { id: editTile; required property var modelData
                            required property int index
                            opacity: win.detailStages[2 + editTile.index]
                            transform: Translate {
                                y: (1 - win.detailStages[2 + editTile.index]) * 10 }
                            width: parent.width
                            label: editTile.modelData.label
                            icon: editTile.on ? "check" : "x"
                            on: editTile.modelData.key === "show-nearby"
                                ? win.showNearby
                                : editTile.modelData.key === "show-stage"
                                ? win.showStage : win.showMirror
                            subtitle: on ? "Shown" : "Hidden"
                            onClicked: {
                                var v = !editTile.on
                                win.setPref(editTile.modelData.key, v)
                                win.loadPrefs() } }
                    }
                }
            }
        }
    }
    Shortcut { sequence: "Escape"; enabled: win.open
               onActivated: if (win.view !== "main") win.view = "main"
                            else ShellState.controlCentreOpen = false }
    Component.onCompleted: {
        Theme.light = ShellPrefs.appearanceLight()
        win.loadPrefs()
        var qa = ShellPrefs.getString("qa/cc-view", "")
        if (qa !== "") win.view = qa
    }
    onVisibleChanged: {
        if (visible) {
            win.status = ""; win.loadPrefs(); System.refresh()
            cascadeAnim.restart()
        } else if (ShellPrefs.getString("qa/cc-view", "") === "") {
            win.view = "main"; win.status = ""
        }
    }
}
