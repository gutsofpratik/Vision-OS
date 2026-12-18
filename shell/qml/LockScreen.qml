pragma ComponentBehavior: Bound
import QtQuick
import QtQml
import QtQuick.Window
import GlassShell
// Lock screen — desktop Mac grammar, wallpaper as hero.
// Full-bleed original ribbon-glass art (procedural, no copied assets),
// short date + huge glyph-glass clock top-centre (translucent interior,
// wallpaper shows through, thin white hairline, no box, no OS name),
// avatar + name + glass password capsule bottom-centre, notifications
// bottom-left with bodies hidden, accessibility/power bottom-right.
// Unlock is real PAM (System.authenticate); only without PAM does the
// labelled non-authentication fallback appear. Escape never unlocks.
Window {
    id: win
    objectName: "lock"; color: "#0b1020"
    visible: ShellState.locked || opacity > 0.01
    opacity: ShellState.locked ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: win.reduceMotion ? 0 : 450; easing.type: Easing.OutQuint } }
    flags: Qt.FramelessWindowHint
    property string error: ""
    property int attempts: 0
    property bool revealed: false
    property bool light: ShellPrefs.getString("appearance/light", "0") === "1"
    property bool reduceMotion: ShellPrefs.getString("a11y/reduce-motion", "0") === "1"
    property bool reduceTransparency: ShellPrefs.getString("a11y/reduce-transparency", "0") === "1"
    property string confirmAction: ""
    property bool moreOpen: false
    property bool a11yOpen: false
    readonly property string displayName: System.userName !== "" ? System.userName
        : ShellPrefs.getString("qa/user", "")
    readonly property color ink: light ? Qt.rgba(0.07,0.09,0.16,0.92) : Qt.rgba(1,1,1,0.95)
    readonly property color inkSoft: light ? Qt.rgba(0.07,0.09,0.16,0.58) : Qt.rgba(1,1,1,0.68)
    readonly property color panelGlass: reduceTransparency
        ? (light ? Qt.rgba(1,1,1,0.94) : Qt.rgba(0.12,0.12,0.16,0.96))
        : (light ? Qt.rgba(1,1,1,0.42) : Qt.rgba(0.10,0.11,0.16,0.42))
    readonly property color glassEdge: light ? Qt.rgba(1,1,1,0.75) : Qt.rgba(1,1,1,0.38)
    property var topNotifs: []
    property var notifBuffer: []
    function refreshNotifs() {
        var items = Notifications.items
        win.notifBuffer = []
        for (var i = 0; i < items.length && i < 3; ++i)
            win.notifBuffer.push(items[i])
        win.topNotifs = win.notifBuffer
    }
    Connections { target: Notifications
                  function onItemsChanged() { win.refreshNotifs() } }
    function submit() {
        if (System.authenticating || password.text === "") return
        win.error = ""
        System.authenticate(password.text)
        password.text = ""
    }
    Connections {
        target: System
        function onAuthFinished(ok, message) {
            if (ok) {
                win.attempts = 0; win.error = ""
                ShellState.locked = false
            } else {
                win.attempts += 1
                win.error = message !== "" ? message : "Incorrect password"
                if (!win.reduceMotion) shake.restart()
                password.forceActiveFocus()
            }
        }
    }
    // ---- Hero wallpaper: layered flowing glass ribbons over deep field.
    // Oversized + slow drift (parallax life, not a flat wash); entrance
    // settles from a slight zoom like macOS waking to the lock screen.
    Item {
        id: hero; anchors.fill: parent; clip: true
        property real entered: 0
        scale: 1.07 - 0.07 * entered
        NumberAnimation { id: heroIn; target: hero; property: "entered"
            from: 0; to: 1; duration: win.reduceMotion ? 0 : 1100
            easing.type: Easing.OutQuint }
        Canvas {
            id: art
            width: parent.width * 1.12; height: parent.height * 1.12
            x: -parent.width * 0.06; y: -parent.height * 0.06
            property bool lightSnapshot: win.light
            onLightSnapshotChanged: requestPaint()
            onWidthChanged: requestPaint(); onHeightChanged: requestPaint()
            SequentialAnimation on x {
                running: !win.reduceMotion && win.visible
                loops: Animation.Infinite
                NumberAnimation { from: -hero.width * 0.06; to: -hero.width * 0.035
                    duration: 26000; easing.type: Easing.InOutSine }
                NumberAnimation { from: -hero.width * 0.035; to: -hero.width * 0.06
                    duration: 26000; easing.type: Easing.InOutSine }
            }
            onPaint: {
                var ctx = getContext("2d"); ctx.reset()
                var W = width, H = height, L = win.light
                // Base field: deep indigo -> plum -> teal (dark);
                // dawn peach -> lilac -> sky (light).
                var base = ctx.createLinearGradient(0, 0, W * 0.85, H)
                if (L) {
                    base.addColorStop(0, "#f7e3c8"); base.addColorStop(0.38, "#eec9d8")
                    base.addColorStop(0.72, "#c3cdea"); base.addColorStop(1, "#a8c8e4")
                } else {
                    base.addColorStop(0, "#131a3d"); base.addColorStop(0.36, "#2a1b4d")
                    base.addColorStop(0.70, "#123a52"); base.addColorStop(1, "#081426")
                }
                ctx.fillStyle = base; ctx.fillRect(0, 0, W, H)
                // Glow orbs behind ribbons for depth.
                var orbs = L
                    ? [[0.20,0.16,0.42,"255,214,170",0.85],[0.84,0.22,0.40,"255,183,213",0.75],
                       [0.62,0.88,0.50,"165,205,255",0.80],[0.10,0.82,0.36,"190,235,215",0.70]]
                    : [[0.20,0.14,0.44,"64,110,255",0.80],[0.86,0.20,0.42,"190,70,220",0.70],
                       [0.64,0.90,0.52,"0,180,220",0.65],[0.08,0.84,0.38,"40,220,180",0.55]]
                for (var o = 0; o < orbs.length; ++o) {
                    var ob = orbs[o], orad = Math.max(W, H) * ob[2]
                    var og = ctx.createRadialGradient(W*ob[0], H*ob[1], 0, W*ob[0], H*ob[1], orad)
                    og.addColorStop(0, "rgba(" + ob[3] + "," + ob[4] + ")")
                    og.addColorStop(1, "rgba(" + ob[3] + ",0)")
                    ctx.fillStyle = og; ctx.fillRect(0, 0, W, H)
                }
                // Glass ribbons: sine bands sweeping diagonally, each a
                // translucent gradient fill + bright specular top edge +
                // soft shadow under-edge. This is the hero structure the
                // old flat blur wash lacked.
                var ribbons = L
                    ? [[0.30,0.16,"255,170,140","255,120,170",0.50],
                       [0.46,0.20,"255,205,160","190,160,255",0.46],
                       [0.62,0.18,"170,220,255","140,190,255",0.48],
                       [0.78,0.22,"190,245,220","150,215,255",0.44],
                       [0.16,0.12,"255,225,190","255,180,200",0.42]]
                    : [[0.28,0.17,"90,140,255","200,80,255",0.52],
                       [0.45,0.21,"255,110,190","120,80,255",0.46],
                       [0.62,0.19,"0,210,255","60,120,255",0.50],
                       [0.79,0.23,"40,240,200","0,160,255",0.44],
                       [0.14,0.12,"150,120,255","255,90,200",0.40]]
                for (var r = 0; r < ribbons.length; ++r) {
                    var rb = ribbons[r], cy = H * rb[0], thick = H * rb[1]
                    var phase = r * 1.7, amp = H * (0.055 + r * 0.012)
                    function edgeY(x, off) {
                        return cy + off + Math.sin(x / W * 4.4 + phase) * amp
