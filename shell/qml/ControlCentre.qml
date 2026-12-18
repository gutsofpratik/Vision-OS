pragma ComponentBehavior: Bound
import QtQuick
import QtQml
import QtQuick.Window
import GlassShell
// Control Centre, composed to the reference: clear translucent glass
// panel (~340px, wallpaper through, no grey slab). Row 1: Wi-Fi capsule
// (white filled circle + blue glyph when ON, name + status) beside a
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
    Behavior on height { SpringAnimation { spring: Theme.springPanel
        damping: Theme.springDamping; epsilon: 0.25 } }
    property string status: ""
    property string view: "main" // main | wifi | bluetooth | hotspot | cast | focus | display | sound | edit
    // Staggered content cascade on open / pane change (interruptible:
    // restarting mid-flight continues from the current value).
    property real cascade: 1
    property real detailCascade: 1
    function stage(i) { return Math.max(0, Math.min(1,
        (win.cascade - i * 0.08) / 0.6)) }
    function detailStage(i) { return Math.max(0, Math.min(1,
        (win.detailCascade - i * 0.1) / 0.6)) }
    NumberAnimation { id: cascadeAnim; target: win; property: "cascade"
        from: 0; to: 1; duration: Theme.cascadeMs; easing.type: Easing.OutQuint }
    NumberAnimation { id: detailCascadeAnim; target: win
        property: "detailCascade"; from: 0; to: 1
        duration: Theme.cascadeMs; easing.type: Easing.OutQuint }
    onViewChanged: if (win.open) {
        if (win.view === "main") cascadeAnim.restart()
        else detailCascadeAnim.restart() }
    property bool showNearby: true
    property bool showStage: true
    property bool showMirror: true
    function pref(key, fallback) {
        return ShellPrefs.getString("cc/" + key, fallback ? "1" : "0") === "1"
    }
    function setPref(key, v) { ShellPrefs.setString("cc/" + key, v ? "1" : "0") }
    function loadPrefs() {
        win.showNearby = win.pref("show-nearby", true)
        win.showStage = win.pref("show-stage", true)
        win.showMirror = win.pref("show-mirror", true)
    }
    Timer { id: brightTimer; interval: 180; property int pending: 0
            onTriggered: win.status = System.setBrightness(pending)
                         ? "" : "Brightness couldn't change" }
    Timer { id: volTimer; interval: 180; property int pending: 0
            onTriggered: win.status = System.setVolume(pending)
                         ? "" : "Volume couldn't change" }
    function openSettings(pane) {
        ShellState.closeOverlays()
        Apps.launchExec("glass-settings --pane=" + pane)
    }

    // Original glyphs SystemIcon doesn't carry (nearby/stage/mirror/
    // airplay/music/transport), drawn on the same 24-unit grid.
    component Glyph: Canvas {
        id: glyph
        property string kind: "music"
        property color tint: Theme.text
        width: 24; height: 24; antialiasing: true
        onKindChanged: requestPaint()
        onTintChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            var ctx = getContext("2d")
            ctx.reset()
            var s = Math.min(width, height) / 24
            ctx.scale(s, s)
            ctx.strokeStyle = glyph.tint
            ctx.fillStyle = glyph.tint
            ctx.lineWidth = 2.0
            ctx.lineCap = "round"
            ctx.lineJoin = "round"
            function A(cx, cy, r) { ctx.beginPath()
                ctx.arc(cx, cy, r, Math.PI * 1.08, Math.PI * 1.92)
                ctx.stroke() }
            function RR(x, y, w, h, r) { ctx.beginPath()
                ctx.moveTo(x + r, y); ctx.lineTo(x + w - r, y)
                ctx.arcTo(x + w, y, x + w, y + r, r)
                ctx.lineTo(x + w, y + h - r)
                ctx.arcTo(x + w, y + h, x + w - r, y + h, r)
                ctx.lineTo(x + r, y + h)
                ctx.arcTo(x, y + h, x, y + h - r, r)
                ctx.lineTo(x, y + r)
                ctx.arcTo(x, y, x + r, y, r); ctx.closePath(); ctx.stroke() }
            function Tri(x1, y1, x2, y2, x3, y3) { ctx.beginPath()
                ctx.moveTo(x1, y1); ctx.lineTo(x2, y2); ctx.lineTo(x3, y3)
                ctx.closePath(); ctx.fill() }
            function D(cx, cy, r) { ctx.beginPath()
                ctx.arc(cx, cy, r, 0, Math.PI * 2); ctx.fill() }
            var n = glyph.kind
            if (n === "nearby") { A(12, 13, 9); A(12, 13, 6); A(12, 13, 3.2)
                Tri(12, 13.5, 8.8, 20, 15.2, 20) }
            else if (n === "stage") { RR(9.5, 4.5, 11, 15, 2.6)
                D(5.2, 8, 1.3); D(5.2, 12, 1.3); D(5.2, 16, 1.3) }
            else if (n === "mirror") { RR(3.5, 3.5, 12.5, 12.5, 2.6)
                RR(8, 8, 12.5, 12.5, 2.6) }
            else if (n === "airplay") { A(12, 11, 8.5); A(12, 11, 5.2)
                Tri(12, 11.5, 6.8, 20, 17.2, 20) }
            else if (n === "music") {
                ctx.beginPath(); ctx.moveTo(9.5, 17.5); ctx.lineTo(9.5, 6)
                ctx.lineTo(17.5, 4.2); ctx.lineTo(17.5, 15.5); ctx.stroke()
                D(7.2, 17.8, 2.4); D(15.2, 15.8, 2.4) }
            else if (n === "prev") { ctx.fillRect(4.5, 6, 2.4, 12)
                Tri(19.5, 6, 19.5, 18, 10, 12) }
            else if (n === "next") { ctx.fillRect(17.1, 6, 2.4, 12)
                Tri(4.5, 6, 4.5, 18, 14, 12) }
            else if (n === "play") { Tri(8, 5, 8, 19, 19, 12) }
            else if (n === "pause") { ctx.fillRect(6.5, 5, 3.6, 14)
                ctx.fillRect(13.9, 5, 3.6, 14) }
        }
    }

    // Glyph-only glass circle (connectivity / stage / quick controls).
    // ON connectivity = white filled + blue glyph (reference); other ON
    // = blue filled + white glyph; OFF/unavailable = glass + muted.
    component CircleBtn: Rectangle {
        id: circ
        property string icon: ""        // SystemIcon name, or…
        property string glyph: ""       // …original Glyph kind
        property bool on: false
        property bool available: true
        property bool whiteOn: false
        property bool holdable: false
