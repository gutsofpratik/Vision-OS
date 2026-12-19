pragma ComponentBehavior: Bound
import QtQuick
import QtQml
import QtQuick.Window
import GlassShell
import GlassUI as GlassUI
// Lock screen — desktop Mac grammar, wallpaper as hero.
// The hero is the picture chosen in Settings ▸ Wallpaper (desktop
// choice, or the separate lock choice when lockSame is off), read
// from the shared store; the original procedural ribbon-glass art is
// only the fallback when no real picture resolves. The lock design
// itself is the login/time/date UI below, not the background.
// short date + huge glyph-glass clock top-centre (translucent interior,
// wallpaper shows through, thin white hairline, no box, no OS name),
// avatar + name + glass password capsule bottom-centre, notifications
// bottom-left with bodies hidden, accessibility/power bottom-right.
// Unlock is real PAM (System.authenticate); only without PAM does the
// labelled non-authentication fallback appear. Escape never unlocks.
Window {
    id: win
    objectName: "lock"; color: "#0d0d0f" // neutral: material holds no colour
    visible: ShellState.locked || opacity > 0.01
    opacity: ShellState.locked ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: win.reduceMotion ? 0 : 450; easing.type: Easing.OutQuint } }
    flags: Qt.FramelessWindowHint
    property string error: ""
    property int attempts: 0
    property bool revealed: false
    property bool light: ShellPrefs.appearanceLight()
    property string wpSource: ""
    property string wpFill: "fill"
    function refreshWallpaper() {
        win.wpSource = ShellPrefs.wallpaperSource(
            true, win.light, ShellPrefs.getString("qa/wallpaper-dir", ""))
        win.wpFill = ShellPrefs.wallpaperFill(true)
    }
    onLightChanged: win.refreshWallpaper()
    // Settings > Lock Screen (shared customize/*, live via watcher).
    property string clockAppearance: "Glass"
    property string showNamePhoto: "Name and photo"
    property bool showLockMessage: false
    property string lockMessage: ""
    property bool showHints: false
    property bool showPowerButtons: true
    // Settings > Users > Display login window as (shared
    // customize/*, live): "List of users" shows the signed-in
    // account's avatar/name above the password field (the
    // pre-existing behaviour); "Name and password" hides both
    // and requires typing the account name as well -- the
    // lock can only unlock the signed-in session, so a name
    // that is not that account (or its full name) is refused
    // with the same generic error as a wrong password.
    property string loginWindowStyle: "List of users"
    readonly property bool nameAndPassword:
        win.loginWindowStyle === "Name and password"
    // Settings > Screen Saver (shared customize/*): style + clock.
    // Photos = chosen picture (the pre-existing behaviour, and the
    // unset default); Glass Drift = procedural ribbons only;
    // Aerials = picture with a slow zoom drift; Clock = plain
    // field, clock is the hero.
    property string saverStyle: "Photos"
    property bool showSaverClock: true
    property bool clock24: false
    function lockPref(key, fallback) {
        var v = ShellPrefs.sharedGet("customize/" + key, "")
        return v === undefined || v === null || v === "" ? fallback : v
    }
    function refreshLockPrefs() {
        win.clockAppearance = String(win.lockPref(
            "lock-screen-clock-appearance", "Glass"))
        win.showNamePhoto = String(win.lockPref(
            "lock-screen-show-user-name-and-photo", "Name and photo"))
        var slm = win.lockPref(
            "lock-screen-show-a-message-when-locked", false)
        win.showLockMessage = slm === true || slm === "true"
        win.lockMessage = String(win.lockPref(
            "lock-screen-lock-message", "")).trim()
        var sh = win.lockPref("lock-screen-show-password-hints", false)
        win.showHints = sh === true || sh === "true"
        var pw = win.lockPref(
            "lock-screen-show-the-sleep-restart-and-shut-down-buttons",
            true)
        win.showPowerButtons = pw === true || pw === "true"
        if (!win.showPowerButtons) win.confirmAction = ""
        win.loginWindowStyle = String(win.lockPref(
            "users-display-login-window-as", "List of users"))
        win.saverStyle = String(win.lockPref(
            "screensaver-style", "Photos"))
        var sc = win.lockPref(
            "screensaver-show-clock-on-screen-saver", true)
        win.showSaverClock = sc === true || sc === "true"
        // Cached for the minute tick: it re-read the shared
        // store every minute all night for one boolean.
        var c24 = win.lockPref("datetime-24-hour-time", false)
        win.clock24 = !(c24 === false || c24 === "false")
    }
    // While unlocked this surface is invisible: re-reading the
    // wallpaper + a dozen lock prefs on every shared-store
    // write (Settings slider drags) is invisible work. Refresh
    // once on show (onVisibleChanged below) instead; while
    // locked, changes still apply live.
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() {
                      if (!win.visible) return
                      win.light = ShellPrefs.appearanceLight()
                      win.refreshWallpaper()
                      win.refreshLockPrefs() } }
    Component.onCompleted: { win.refreshLockPrefs()
        System.setCapsLockPolling(ShellState.locked) }
    // Mirrors Theme (shared a11y/* applied in Main.qml); the lock's own
    // accessibility toggles write the shared keys back below.
    property bool reduceMotion: Theme.reduceMotion
    property bool reduceTransparency: Theme.reduceTransparency
    property string confirmAction: ""
    property bool moreOpen: false
    property bool a11yOpen: false
    readonly property string displayName: System.userName !== "" ? System.userName
        : ShellPrefs.getString("qa/user", "")
    readonly property color ink: light ? Qt.rgba(0.11,0.11,0.12,0.92) : Qt.rgba(1,1,1,0.95)
    readonly property color inkSoft: light ? Qt.rgba(0.11,0.11,0.12,0.58) : Qt.rgba(1,1,1,0.68)
    // Increase Contrast solidifies like Reduce Transparency
    // (was RT-only: lock capsules stayed Clear under IC while
    // every other surface went solid).
    readonly property color panelGlass:
        reduceTransparency || Theme.increaseContrast
        ? (light ? Qt.rgba(1,1,1,0.94) : Qt.rgba(0.13,0.13,0.13,0.96))
        : Qt.rgba(1,1,1,light ? 0.34 + Theme.glassAlpha * 0.40
                              : 0.10 + Theme.glassAlpha * 0.20)
        // Clear veil follows the slider; wallpaper supplies colour
    readonly property color glassEdge: Theme.increaseContrast
        ? (light ? Qt.rgba(0,0,0,0.45) : Qt.rgba(1,1,1,0.55))
        : light ? Qt.rgba(1,1,1,0.75) : Qt.rgba(1,1,1,0.38)
    // Liquid Glass capsule material for lock fields/buttons: top
    // light falloff + fading specular rim, same recipe as shell
    // GlassPanel. Flat under Reduce Transparency. Zero Vision
    // text on lock is untouched.
    component LockGlassSheen: Item {
        anchors.fill: parent
        visible: !win.reduceTransparency
        Rectangle { anchors.fill: parent; anchors.margins: 1
            radius: Math.max(0, parent.parent.radius - 1)
            gradient: Gradient {
                GradientStop { position: 0.0
                    color: win.light ? Qt.rgba(1,1,1,0.22)
                                     : Qt.rgba(1,1,1,0.10) }
                GradientStop { position: 0.45
                    color: "transparent" }
                GradientStop { position: 1.0
                    color: win.light ? Qt.rgba(0,0,0,0.03)
                                     : Qt.rgba(0,0,0,0.10) }
            } }
        Rectangle { anchors.top: parent.top; anchors.topMargin: 1
            anchors.left: parent.left; anchors.leftMargin: 28
            anchors.right: parent.right; anchors.rightMargin: 28
            height: 1
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.0; color: "transparent" }
                GradientStop { position: 0.2
                    color: win.light ? Qt.rgba(1,1,1,0.85)
                                     : Qt.rgba(1,1,1,0.45) }
                GradientStop { position: 0.8
                    color: win.light ? Qt.rgba(1,1,1,0.85)
                                     : Qt.rgba(1,1,1,0.45) }
                GradientStop { position: 1.0; color: "transparent" }
            } }
    }
    property var topNotifs: []
    property var notifBuffer: []
    function refreshNotifs() {
        var items = Notifications.lockItems
        win.notifBuffer = []
        for (var i = 0; i < items.length && i < 3; ++i)
            win.notifBuffer.push(items[i])
        win.topNotifs = win.notifBuffer
    }
    Connections { target: Notifications
                  function onItemsChanged() { if (ShellState.locked) win.refreshNotifs() } }
    // Caps Lock LED polling runs only while locked; the state
    // is refreshed immediately on lock (System.setCapsLockPolling).
    Connections { target: ShellState
                  function onLockedChanged() {
                      System.setCapsLockPolling(ShellState.locked) } }
    function focusAuth() {
        if (win.nameAndPassword && System.authAvailable)
            userNameInput.forceActiveFocus()
        else password.forceActiveFocus()
    }
    function submit() {
        if (System.authenticating || password.text === "") return
        if (win.nameAndPassword && System.authAvailable) {
            var entered = userNameInput.text.trim().toLowerCase()
            var full = ShellPrefs.userFullName().toLowerCase()
            if (entered === ""
                    || (entered !== System.userName.toLowerCase()
                        && entered !== win.displayName.toLowerCase()
                        && (full === "" || entered !== full))) {
                // Generic error: do not reveal whether the name
                // or the password was wrong, and do not spend a
                // PAM attempt on an account this lock cannot
                // unlock.
                win.attempts += 1
                win.error = "Incorrect name or password"
                password.text = ""
                if (!win.reduceMotion) shake.restart()
                userNameInput.selectAll()
                userNameInput.forceActiveFocus()
                return
            }
        }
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
        // Loader-built only while the ribbons actually show:
        // the oversized Canvas FBO (and its 26 s drift
        // animation, which ran whenever the lock was visible
        // even with the art hidden behind a ready picture)
        // now exist only in the styles that paint them.
        Loader {
            id: artLoader
            // Visible gate: unlocked, this allocated an
            // oversized Canvas FBO and painted the whole scene
            // at shell startup for a surface nobody sees.
            active: win.visible && win.saverStyle !== "Clock"
                     && (win.saverStyle === "Glass Drift"
                         || wpImage.status !== Image.Ready
                         || win.wpFill === "fit"
                         || win.wpFill === "centre")
            width: parent.width * 1.12; height: parent.height * 1.12
            x: -parent.width * 0.06; y: -parent.height * 0.06
            SequentialAnimation on x {
                running: !win.reduceMotion && win.visible
                         && artLoader.active
                loops: Animation.Infinite
                NumberAnimation { from: -hero.width * 0.06; to: -hero.width * 0.035
                    duration: 26000; easing.type: Easing.InOutSine }
                NumberAnimation { from: -hero.width * 0.035; to: -hero.width * 0.06
                    duration: 26000; easing.type: Easing.InOutSine }
            }
            sourceComponent: Canvas {
            anchors.fill: parent
            property bool lightSnapshot: win.light
            onLightSnapshotChanged: requestPaint()
            onWidthChanged: requestPaint(); onHeightChanged: requestPaint()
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
                               + Math.sin(x / W * 9.1 + phase * 2.3) * amp * 0.28
                               - (x / W - 0.5) * H * 0.16
                    }
                    ctx.beginPath()
                    for (var x1 = -40; x1 <= W + 40; x1 += 24)
                        x1 === -40 ? ctx.moveTo(x1, edgeY(x1, -thick/2))
                                   : ctx.lineTo(x1, edgeY(x1, -thick/2))
                    for (var x2 = W + 40; x2 >= -40; x2 -= 24)
                        ctx.lineTo(x2, edgeY(x2, thick/2))
                    ctx.closePath()
                    var rg = ctx.createLinearGradient(0, cy - thick, W, cy + thick)
                    rg.addColorStop(0, "rgba(" + rb[2] + "," + rb[4] + ")")
                    rg.addColorStop(0.55, "rgba(" + rb[3] + "," + (rb[4] * 0.75) + ")")
                    rg.addColorStop(1, "rgba(" + rb[2] + ",0.06)")
                    ctx.fillStyle = rg; ctx.fill()
                    // Specular top edge — the glass rim catching light.
                    ctx.beginPath()
                    for (var x3 = -40; x3 <= W + 40; x3 += 24)
                        x3 === -40 ? ctx.moveTo(x3, edgeY(x3, -thick/2))
                                   : ctx.lineTo(x3, edgeY(x3, -thick/2))
                    ctx.strokeStyle = L ? "rgba(255,255,255,0.85)" : "rgba(255,255,255,0.55)"
                    ctx.lineWidth = 2.2; ctx.stroke()
                    ctx.beginPath()
                    for (var x4 = -40; x4 <= W + 40; x4 += 24)
                        x4 === -40 ? ctx.moveTo(x4, edgeY(x4, -thick/2) + 5)
                                   : ctx.lineTo(x4, edgeY(x4, -thick/2) + 5)
                    ctx.strokeStyle = "rgba(255,255,255,0.18)"
                    ctx.lineWidth = 7; ctx.stroke()
                    // Shadow under-edge for layered depth.
                    ctx.beginPath()
                    for (var x5 = -40; x5 <= W + 40; x5 += 24)
                        x5 === -40 ? ctx.moveTo(x5, edgeY(x5, thick/2))
                                   : ctx.lineTo(x5, edgeY(x5, thick/2))
                    ctx.strokeStyle = L ? "rgba(90,60,110,0.16)" : "rgba(0,0,10,0.34)"
                    ctx.lineWidth = 10; ctx.stroke()
                }
                // Fine deterministic grain so gradients never band flat.
                ctx.fillStyle = L ? "rgba(255,255,255,0.05)" : "rgba(255,255,255,0.045)"
                var seed = 1234567
                for (var g = 0; g < 2600; ++g) {
                    seed = (seed * 1103515245 + 12345) % 2147483648
                    var gx = seed % Math.max(1, Math.floor(W))
                    seed = (seed * 1103515245 + 12345) % 2147483648
                    var gy = seed % Math.max(1, Math.floor(H))
                    ctx.fillRect(gx, gy, 1.4, 1.4)
                }
            }
            } }
        // Chosen picture over the ribbons (see header comment).
        AnimatedImage { id: wpImage; anchors.fill: parent
            asynchronous: true; cache: false
            // Playing gate + display-size decode (Wallpaper's
            // pattern): unlocked, an animated picture decoded
            // frames forever invisibly, and a still was held
            // at native resolution instead of display size.
            playing: Theme.autoPlayAnimated && win.visible
            sourceSize.width: win.width
            sourceSize.height: win.height
            source: win.wpSource
            visible: status === Image.Ready
                     && win.saverStyle !== "Glass Drift"
                     && win.saverStyle !== "Clock"
            // Aerials: slow zoom drift over the picture.
            SequentialAnimation on scale {
                running: win.saverStyle === "Aerials"
                         && win.visible && !win.reduceMotion
                onRunningChanged: if (!running) wpImage.scale = 1
                loops: Animation.Infinite
                NumberAnimation { from: 1; to: 1.08; duration: 30000
                                  easing.type: Easing.InOutSine }
                NumberAnimation { from: 1.08; to: 1; duration: 30000
                                  easing.type: Easing.InOutSine }
            }
            fillMode: win.wpFill === "fit" ? Image.PreserveAspectFit
                    : win.wpFill === "stretch" ? Image.Stretch
                    : win.wpFill === "centre" ? Image.Pad
                    : Image.PreserveAspectCrop }
        // Focus dimLockScreen: extra scrim while a Focus mode with
    // "Dim Lock Screen" is effective (shell-enforced, Settings-set).
    Rectangle { anchors.fill: parent; color: "black"
                opacity: Notifications.dimLockScreen ? 0.45 : 0
                Behavior on opacity { NumberAnimation {
                    duration: win.reduceMotion ? 0 : 450 } } }
    // Legibility vignettes: top for clock, bottom for login cluster.
        Rectangle { anchors.top: parent.top; width: parent.width; height: parent.height * 0.34
            gradient: Gradient {
                GradientStop { position: 0; color: win.light ? Qt.rgba(0,0,0,0.18) : Qt.rgba(0,0,0,0.30) }
                GradientStop { position: 1; color: "transparent" } } }
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: parent.height * 0.36
            gradient: Gradient {
                GradientStop { position: 0; color: "transparent" }
                GradientStop { position: 1; color: win.light ? Qt.rgba(0,0,0,0.14) : Qt.rgba(0,0,0,0.40) } } }
    }
    // Quiet status capsule, top-right.
    Rectangle {
        anchors.top: parent.top; anchors.topMargin: 16
        anchors.right: parent.right; anchors.rightMargin: 18
        width: statusRow.implicitWidth + 26; height: 32; radius: Theme.radiusCapsule
        color: win.panelGlass; border.color: win.glassEdge; border.width: 1
        visible: System.wifiAvailable || System.battery >= 0
        Row { id: statusRow; anchors.centerIn: parent; spacing: 9
            GlassUI.GlassIcon { name: System.wifiOn ? "wifi" : "wifi-off"; width: 16; height: 16
                         anchors.verticalCenter: parent.verticalCenter
                         color: win.ink; visible: System.wifiAvailable }
            GlassUI.GlassIcon { name: "battery"; width: 21; height: 16; color: win.ink
                         level: System.battery
                         anchors.verticalCenter: parent.verticalCenter
                         visible: System.battery >= 0 }
            Text { text: System.battery >= 0 ? System.battery + "%" : ""
                   visible: System.battery >= 0; color: win.ink
                   anchors.verticalCenter: parent.verticalCenter
                   font.family: Theme.font; font.pixelSize: Theme.callout; font.weight: Font.Medium } }
    }
    MouseArea { anchors.fill: parent
        onClicked: { win.revealed = true; win.focusAuth() } }
    // ---- Clock: date over huge glyph-glass time, top-centre.
    Column { id: clockCol; anchors.top: parent.top
        anchors.topMargin: Math.max(28, win.height * 0.055)
        readonly property int clockSize: Math.max(72, Math.min(172,
            win.width * 0.13, win.height * 0.23))
        anchors.horizontalCenter: parent.horizontalCenter; spacing: 0
        property real entered: 0
        opacity: entered
        transform: Translate { y: (1 - clockCol.entered) * -16 }
        NumberAnimation { id: clockIn; target: clockCol; property: "entered"
            from: 0; to: 1; duration: win.reduceMotion ? 0 : 650
            easing.type: Easing.OutQuint }
        Item { anchors.horizontalCenter: parent.horizontalCenter
               visible: win.showSaverClock
               width: Math.min(520, win.width - 32)
               height: date.implicitHeight + 4
            Text { text: date.text; x: 1; y: 2; width: parent.width
                   Accessible.ignored: true // shadow copy
                   horizontalAlignment: Text.AlignHCenter
                   visible: !win.reduceTransparency
                   color: win.light ? Qt.rgba(1,1,1,0.55) : Qt.rgba(0,0,0,0.35)
                   font.family: Theme.font; font.pixelSize: 23
                   font.weight: Font.DemiBold; font.letterSpacing: 0.4 }
            Text { id: date; width: parent.width
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text
                   horizontalAlignment: Text.AlignHCenter
                   color: win.reduceTransparency ? win.ink
                        : win.light ? Qt.rgba(0.10,0.10,0.10,0.78) // neutral ink
                                    : Qt.rgba(1,1,1,0.88)
                   style: Text.Outline
                   styleColor: win.light ? Qt.rgba(1,1,1,0.65) : Qt.rgba(1,1,1,0.35)
                   font.family: Theme.font; font.pixelSize: 23
                   font.weight: Font.DemiBold; font.letterSpacing: 0.4 } }
        Item { anchors.horizontalCenter: parent.horizontalCenter
               visible: win.showSaverClock
               width: Math.min(640, win.width - 32)
               height: time.implicitHeight
            // Refraction ghost: displaced tinted copy under translucent fill.
            Text { text: time.text; x: 3; y: 3; width: parent.width
                   Accessible.ignored: true // refraction ghost
                   horizontalAlignment: Text.AlignHCenter
                   visible: !win.reduceTransparency
                   // Neutral displaced copy: fixed pink/blue ghosts
                   // tinted the glass its own colour; Clear material
                   // takes colour only from the wallpaper behind it.
                   color: win.light ? Qt.rgba(0,0,0,0.28)
                                    : Qt.rgba(1,1,1,0.20)
                   font.family: Theme.font; font.pixelSize: clockCol.clockSize
                   font.weight: win.clockAppearance === "Bold" ? Font.Bold
                        : win.clockAppearance === "Thin" ? Font.Light
                        : Font.Medium
                   font.letterSpacing: -clockCol.clockSize * 0.04 }
            Text { text: time.text; x: -2; y: -2; width: parent.width
                   Accessible.ignored: true // refraction ghost
                   horizontalAlignment: Text.AlignHCenter
                   visible: !win.reduceTransparency
                   color: Qt.rgba(1,1,1, win.light ? 0.35 : 0.10)
                   font.family: Theme.font; font.pixelSize: clockCol.clockSize
                   font.weight: win.clockAppearance === "Bold" ? Font.Bold
                        : win.clockAppearance === "Thin" ? Font.Light
                        : Font.Medium
                   font.letterSpacing: -clockCol.clockSize * 0.04 }
            Text { id: time; width: parent.width
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text
                   horizontalAlignment: Text.AlignHCenter
                   color: win.reduceTransparency ? win.ink
                        : win.light ? Qt.rgba(0.12,0.12,0.13,0.72) // neutral ink, wallpaper is colour
                                    : Qt.rgba(1,1,1,0.82)
                   style: Text.Outline
                   styleColor: Qt.rgba(1,1,1, win.light ? 0.45 : 0.35)
                   font.family: Theme.font; font.pixelSize: clockCol.clockSize
                   font.weight: win.clockAppearance === "Bold" ? Font.Bold
                        : win.clockAppearance === "Thin" ? Font.Light
                        : Font.Medium
                   font.letterSpacing: -clockCol.clockSize * 0.04 } }
        Text { visible: win.showLockMessage
               Accessible.role: Accessible.StaticText
               Accessible.name: text
               anchors.horizontalCenter: parent.horizontalCenter
               width: Math.min(implicitWidth, parent.width - 80)
               horizontalAlignment: Text.AlignHCenter
               elide: Text.ElideRight
               text: win.lockMessage !== "" ? win.lockMessage
                     : "This computer is locked"
               color: win.inkSoft; font.family: Theme.font
               font.pixelSize: Theme.callout; font.weight: Font.Medium }
        function tick() { var n = new Date()
            date.text = Qt.formatDateTime(n, "dddd, MMMM d")
            time.text = Qt.formatDateTime(n,
                win.clock24 ? "HH:mm" : "h:mm") }
        Component.onCompleted: { tick(); clockIn.restart() }
        // Minute-aligned: the lock clock shows HH:mm, so wake on
        // the boundary instead of polling every 10 s all night.
        Timer { interval: 1000; running: ShellState.locked; repeat: true
                onTriggered: { parent.tick()
                               var now = new Date()
                               interval = 60000
                                   - (now.getSeconds() * 1000
                                      + now.getMilliseconds()) + 50 } }
    }
    // ---- Login cluster, bottom-centre.
    Column { id: authBox
        anchors.bottom: parent.bottom; anchors.bottomMargin: 46
        anchors.horizontalCenter: parent.horizontalCenter; spacing: 9
        property real entered: 0
        opacity: entered
        transform: [ Translate { id: shakeOffset; x: 0 },
                     Translate { y: (1 - authBox.entered) * 22 } ]
        NumberAnimation { id: authIn; target: authBox; property: "entered"
            from: 0; to: 1; duration: win.reduceMotion ? 0 : 700
            easing.type: Easing.OutQuint }
        SequentialAnimation {
            id: shake
            NumberAnimation { target: shakeOffset; property: "x"; to: -11; duration: 50 }
            NumberAnimation { target: shakeOffset; property: "x"; to: 11; duration: 80 }
            NumberAnimation { target: shakeOffset; property: "x"; to: -7; duration: 70 }
            NumberAnimation { target: shakeOffset; property: "x"; to: 0; duration: 60 }
        }
        Item { width: 92
               height: win.showNamePhoto === "Name and photo"
                       && !win.nameAndPassword ? 92 : 0
               visible: win.showNamePhoto === "Name and photo"
                        && !win.nameAndPassword
               anchors.horizontalCenter: parent.horizontalCenter
            scale: win.revealed ? 1.0 : 0.97
            Behavior on scale { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springGentle
                damping: Theme.springDamping; epsilon: 0.002 } }
            Rectangle { anchors.fill: parent; radius: 46
                color: "transparent"; border.color: win.glassEdge; border.width: 1.5 }
            Rectangle { anchors.fill: parent; anchors.margins: 4; radius: 42
                gradient: Gradient { GradientStop { position: 0; color: "#4d8fe8" }
                                     GradientStop { position: 0.55; color: "#6a4fd0" }
                                     GradientStop { position: 1; color: "#b04fc0" } }
                Rectangle { anchors.top: parent.top; anchors.topMargin: 9
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 40; height: 21; radius: 10
                    color: Qt.rgba(1,1,1,0.22) }
                Text { anchors.centerIn: parent; color: "white"
                       Accessible.ignored: true // initial, name below
                       text: win.displayName !== "" ? win.displayName.charAt(0).toUpperCase() : "?"
                       font.family: Theme.font; font.pixelSize: 34; font.weight: Font.DemiBold } }
            MouseArea { anchors.fill: parent
                onClicked: { win.revealed = true; win.focusAuth() } } }
        Text { visible: win.showNamePhoto !== "Hidden"
                        && !win.nameAndPassword
               Accessible.role: Accessible.StaticText
               Accessible.name: text
               text: win.displayName; color: win.ink
               style: Text.Outline
               styleColor: win.light ? Qt.rgba(1,1,1,0.45) : Qt.rgba(0,0,0,0.30)
               font.family: Theme.font; font.pixelSize: Theme.title2; font.weight: Font.DemiBold
               anchors.horizontalCenter: parent.horizontalCenter }
        // Name field, only in "Name and password" login-window
        // style (see loginWindowStyle above); Enter moves to
        // the password field, submit() checks the name.
        Rectangle { visible: System.authAvailable
                             && win.nameAndPassword
            opacity: win.revealed ? 1 : 0
            height: win.revealed ? 46 : 0
            Behavior on height { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springPanel
                damping: Theme.springDamping; epsilon: 0.1 } }
            Behavior on opacity { NumberAnimation {
                duration: win.reduceMotion ? 0 : 280; easing.type: Easing.OutQuint } }
            width: 292; radius: Theme.radiusControlCard; color: win.panelGlass
            border.color: userNameInput.activeFocus ? Theme.focusRing : win.glassEdge
            border.width: userNameInput.activeFocus ? 1.5 : 1
            anchors.horizontalCenter: parent.horizontalCenter
            LockGlassSheen { }
            GlassUI.GlassIcon { anchors.left: parent.left; anchors.leftMargin: 15
                anchors.verticalCenter: parent.verticalCenter
                name: "user"; width: 15; height: 15; color: win.inkSoft }
            TextInput { id: userNameInput; anchors.fill: parent
                Accessible.role: Accessible.EditableText
                Accessible.name: "Name"
                anchors.leftMargin: 42; anchors.rightMargin: 42
                horizontalAlignment: TextInput.AlignHCenter
                onTextChanged: if (text !== "") win.revealed = true
                verticalAlignment: TextInput.AlignVCenter
                color: win.ink; clip: true
                font.family: Theme.font; font.pixelSize: Theme.title3
                enabled: !System.authenticating
                onAccepted: password.forceActiveFocus() }
            Text { anchors.centerIn: parent
                   Accessible.ignored: true // placeholder
                   visible: userNameInput.text === ""
                   text: "Name"
                   color: win.inkSoft; font.family: Theme.font; font.pixelSize: 14 } }
        Rectangle { visible: System.authAvailable
            opacity: win.revealed ? 1 : 0
            height: win.revealed ? 46 : 0
            Behavior on height { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springPanel
                damping: Theme.springDamping; epsilon: 0.1 } }
            Behavior on opacity { NumberAnimation {
                duration: win.reduceMotion ? 0 : 280; easing.type: Easing.OutQuint } }
            width: 292; radius: Theme.radiusControlCard; color: win.panelGlass
            border.color: password.activeFocus ? Theme.focusRing : win.glassEdge
            border.width: password.activeFocus ? 1.5 : 1
            anchors.horizontalCenter: parent.horizontalCenter
            LockGlassSheen { }
            GlassUI.GlassIcon { anchors.left: parent.left; anchors.leftMargin: 15
                anchors.verticalCenter: parent.verticalCenter
                name: "lock"; width: 15; height: 15; color: win.inkSoft }
            TextInput { id: password; anchors.fill: parent
                Accessible.role: Accessible.EditableText
                Accessible.name: "Password"
                Accessible.description: System.authenticating
                    ? "Verifying" : "Enter password, then Return"
                anchors.leftMargin: 42; anchors.rightMargin: 48
                horizontalAlignment: TextInput.AlignHCenter
                onTextChanged: if (text !== "") win.revealed = true
                verticalAlignment: TextInput.AlignVCenter
                echoMode: TextInput.Password; color: win.ink; clip: true
                font.family: Theme.font; font.pixelSize: Theme.title3
                enabled: !System.authenticating
                onAccepted: win.submit()
                // Caps Lock inference fallback (only used when no
                // keyboard LED is readable -- System decides): a
                // letter's case XOR Shift is the Caps state, and the
                // CapsLock key flips a previously inferred state.
                // Qt has no Caps Lock keyboard modifier to read.
                // Events are never accepted here; typing proceeds.
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_CapsLock) {
                        win.revealed = true
                        if (System.capsLockKnown
                                && System.capsLockSource
                                   === "inferred from typing")
                            System.noteCapsLockInference(!System.capsLock)
                        System.refreshCapsLock()
                    } else if (event.text.length === 1) {
                        var ch = event.text
                        var upper = ch.toUpperCase(), lower = ch.toLowerCase()
                        if (upper !== lower) {
                            var shifted = (event.modifiers
                                           & Qt.ShiftModifier) !== 0
                            System.noteCapsLockInference(
                                (ch === upper) !== shifted)
                        }
                    }
                } }
            Text { anchors.centerIn: parent; visible: password.text === ""
                   Accessible.ignored: true // placeholder
                   text: System.authenticating ? "Verifying…" : "Enter Password"
                   color: win.inkSoft; font.family: Theme.font; font.pixelSize: 14 }
            GlassUI.GlassIcon { id: eyeToggle
                anchors.right: parent.right; anchors.rightMargin: 44
                anchors.verticalCenter: parent.verticalCenter
                visible: password.text !== ""
                name: "eye"; width: 17; height: 17
                Accessible.role: Accessible.CheckBox
                Accessible.name: "Show password"
                Accessible.checked:
                    password.echoMode === TextInput.Normal
                Accessible.onPressAction: eyeToggle.toggle()
                function toggle() {
                    password.echoMode =
                        password.echoMode === TextInput.Password
                        ? TextInput.Normal : TextInput.Password }
                color: password.echoMode === TextInput.Password ? win.inkSoft : Theme.accent
                MouseArea { anchors.fill: parent; anchors.margins: -7
                    onClicked: eyeToggle.toggle() } }
            Rectangle { id: submitButton
                visible: password.text !== "" && !System.authenticating
                width: 32; height: 32; radius: Theme.radiusCapsule; color: Theme.accent
                Accessible.role: Accessible.Button
                Accessible.name: "Log in"
                Accessible.onPressAction: win.submit()
                scale: submitArea.pressed ? Theme.pressScaleIcon : 1
                Behavior on scale { enabled: !win.reduceMotion
                    SpringAnimation { spring: Theme.springSnap
                    damping: Theme.springDamping; epsilon: 0.002 } }
                anchors.right: parent.right; anchors.rightMargin: 7
                anchors.verticalCenter: parent.verticalCenter
                GlassUI.GlassIcon { anchors.centerIn: parent; name: "chevron-right"
                    width: 16; height: 16; color: "white" }
                MouseArea { id: submitArea; anchors.fill: parent
                            onClicked: win.submit() } } }
        Text { opacity: win.revealed ? 0 : 1
               height: win.revealed ? 0 : implicitHeight
               Behavior on height { enabled: !win.reduceMotion
                   SpringAnimation { spring: Theme.springPanel
                   damping: Theme.springDamping; epsilon: 0.1 } }
               Behavior on opacity { NumberAnimation {
                   duration: win.reduceMotion ? 0 : 200
                   easing.type: Easing.OutQuint } }
               Accessible.role: Accessible.StaticText
               Accessible.name: text
               text: "Click or press any key to log in"
               color: win.inkSoft; font.family: Theme.font; font.pixelSize: Theme.fontSize
               anchors.horizontalCenter: parent.horizontalCenter }
        Rectangle { visible: opacity > 0.01
               opacity: System.authAvailable && win.revealed
                        && win.error !== "" ? 1 : 0
               Behavior on opacity { NumberAnimation {
                   duration: win.reduceMotion ? 0 : 200
                   easing.type: Easing.OutQuint } }
               width: errText.implicitWidth + 28
               height: opacity > 0.01 ? 28 : 0
               Behavior on height { enabled: !win.reduceMotion
                   SpringAnimation { spring: Theme.springPanel
                   damping: Theme.springDamping; epsilon: 0.1 } }
               radius: Theme.radiusCard
               color: win.panelGlass; border.color: Qt.rgba(1,0.62,0.04,0.55); border.width: 1
               anchors.horizontalCenter: parent.horizontalCenter
               Text { id: errText; anchors.centerIn: parent; text: win.error
                      Accessible.role: Accessible.StaticText
                      Accessible.name: text
                      color: win.light ? Theme.warningOnLight : Theme.warning
                      font.family: Theme.font; font.pixelSize: Theme.callout; font.weight: Font.Medium } }
        Text { visible: win.showHints && win.attempts > 0
               Accessible.role: Accessible.StaticText
               Accessible.name: text
                        && System.passwordHint !== ""
               text: "Hint: " + System.passwordHint
               color: win.inkSoft; font.family: Theme.font
               font.pixelSize: Theme.callout
               anchors.horizontalCenter: parent.horizontalCenter }
        // Caps Lock indicator: real LED state when readable, labelled
        // typing inference otherwise, and an honest "couldn't detect"
        // after repeated failures when neither source reports. Fixed
        // height slot so it never shifts the login cluster.
        Item { visible: height > 0.5
               width: 320
               height: System.authAvailable && win.revealed ? 24 : 0
               Behavior on height { enabled: !win.reduceMotion
                   SpringAnimation { spring: Theme.springPanel
                   damping: Theme.springDamping; epsilon: 0.1 } }
               anchors.horizontalCenter: parent.horizontalCenter
            Rectangle { anchors.centerIn: parent
                width: capsRow.implicitWidth + 24; height: 24; radius: 12
                color: win.panelGlass; border.width: 1
                border.color: Qt.rgba(1, 0.62, 0.04, 0.55)
                opacity: (System.capsLockKnown && System.capsLock)
                         || (!System.capsLockKnown && win.attempts >= 2)
                         ? 1 : 0
                Behavior on opacity { NumberAnimation {
                    duration: win.reduceMotion ? 0 : 200
                    easing.type: Easing.OutQuint } }
                Row { id: capsRow; anchors.centerIn: parent; spacing: 6
GlassUI.GlassIcon { name: "capslock"; width: 14; height: 14
                        color: win.light ? Theme.warningOnLight : Theme.warning
                        anchors.verticalCenter: parent.verticalCenter
                        visible: System.capsLockKnown && System.capsLock }
                    Text { anchors.verticalCenter: parent.verticalCenter
                        Accessible.role: Accessible.StaticText
                        Accessible.name: text
                        text: System.capsLockKnown && System.capsLock
                              ? "Caps Lock is on"
                                + (System.capsLockSource
                                   === "inferred from typing"
                                   ? " (from typing)" : "")
                              : "Caps Lock state couldn't be detected"
                        color: win.light ? Theme.warningOnLight : Theme.warning
                        font.family: Theme.font; font.pixelSize: Theme.callout
                        font.weight: Font.Medium } } } }
        Rectangle { id: prototypeUnlock
            visible: !System.authAvailable && win.revealed
            width: 292; height: 46; radius: Theme.radiusControlCard; color: win.panelGlass
            border.color: prototypeUnlock.activeFocus ? Theme.focusRing
                                                      : win.glassEdge
            border.width: prototypeUnlock.activeFocus ? 2 : 1
            anchors.horizontalCenter: parent.horizontalCenter
            LockGlassSheen { }
            activeFocusOnTab: true
            Accessible.role: Accessible.Button
            Accessible.name: "Unlock"
            Accessible.description:
                "Password check isn't available in this build"
            Accessible.onPressAction: ShellState.locked = false
            Keys.onSpacePressed: ShellState.locked = false
            Keys.onReturnPressed: ShellState.locked = false
            Keys.onEnterPressed: ShellState.locked = false // keypad
            Text { anchors.centerIn: parent; text: "Unlock"; color: win.ink
                   font.family: Theme.font; font.pixelSize: 14; font.weight: Font.Medium }
            MouseArea { anchors.fill: parent; onClicked: ShellState.locked = false } }
        Text { visible: !System.authAvailable && win.revealed
               Accessible.role: Accessible.StaticText
               Accessible.name: text
               text: "Password check isn't available in this build"
               color: win.inkSoft; font.family: Theme.font; font.pixelSize: Theme.callout
               anchors.horizontalCenter: parent.horizontalCenter }
    }
    Shortcut { sequence: "Escape"
               enabled: win.visible && (win.revealed || win.moreOpen)
               onActivated: {
                   if (win.moreOpen) { win.moreOpen = false; win.a11yOpen = false
                                       win.confirmAction = ""
                                       win.focusAuth() }
                   else { win.revealed = false; password.text = ""
                          userNameInput.text = ""
                          password.echoMode = TextInput.Password } } }
    // Notifications bottom-left, bodies hidden while locked.
    Column { anchors.left: parent.left; anchors.leftMargin: 20
             anchors.bottom: parent.bottom; anchors.bottomMargin: 20; spacing: 8
        Repeater { model: win.topNotifs
            Rectangle { id: notifItem; required property var modelData
                required property int index
                property real entered: 0
                opacity: entered
                transform: Translate { x: (1 - notifItem.entered) * -24 }
                SequentialAnimation {
                    PauseAnimation { duration: win.reduceMotion ? 0 : notifItem.index * 60 }
                    NumberAnimation { target: notifItem; property: "entered"
                        from: 0; to: 1; duration: win.reduceMotion ? 0 : 420
                        easing.type: Easing.OutQuint }
                    running: true }
                width: 330; height: 58; radius: Theme.cardRadius
                Accessible.role: Accessible.StaticText
                Accessible.name: notifItem.modelData.app + ": "
                    + notifItem.modelData.summary
                color: win.panelGlass; border.color: win.glassEdge; border.width: 1
                Rectangle { anchors.left: parent.left; anchors.leftMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
width: 34; height: 34; radius: Theme.radiusTile; color: Theme.accent
                    GlassUI.GlassIcon { anchors.centerIn: parent; name: "bell"
                        width: 17; height: 17; color: "white" } }
                Column { anchors.left: parent.left; anchors.leftMargin: 58
                         anchors.verticalCenter: parent.verticalCenter; spacing: 1
                    Text { text: notifItem.modelData.app; color: win.inkSoft
                           Accessible.ignored: true
                           width: 256; elide: Text.ElideRight
                           font.family: Theme.font; font.pixelSize: Theme.subhead; font.weight: Font.DemiBold }
                    Text { text: notifItem.modelData.summary; color: win.ink; elide: Text.ElideRight
                           Accessible.ignored: true
                           width: 256; font.family: Theme.font; font.pixelSize: Theme.fontSize } } } } }
    // Bottom-right: accessibility + power glass circles (mac corners),
    // expanding to Sleep / Restart / Shut Down / Accessibility pills.
    Column { anchors.right: parent.right; anchors.rightMargin: 20
             anchors.bottom: parent.bottom; anchors.bottomMargin: 20; spacing: 8
        Repeater { model: win.moreOpen ? (win.showPowerButtons
                    ? ["Sleep", "Restart", "Shut Down", "Accessibility"]
                    : ["Accessibility"]) : []
            Rectangle { id: moreItem; required property string modelData
                required property int index
                property real entered: 0
                opacity: entered
                transform: Translate { x: (1 - moreItem.entered) * 20 }
                SequentialAnimation {
                    PauseAnimation { duration: win.reduceMotion ? 0 : moreItem.index * 45 }
                    NumberAnimation { target: moreItem; property: "entered"
                        from: 0; to: 1; duration: win.reduceMotion ? 0 : 340
                        easing.type: Easing.OutQuint }
                    running: true }
                width: win.confirmAction === moreItem.modelData ? 208 : 144
                Behavior on width { enabled: !Theme.reduceMotion
                    SpringAnimation { spring: Theme.springPanel
                    damping: Theme.springDamping; epsilon: 0.1 } }
                scale: moreArea.pressed ? Theme.pressScale : 1.0
                Behavior on scale { enabled: !Theme.reduceMotion
                    SpringAnimation { spring: Theme.springSnap
                    damping: Theme.springDamping; epsilon: 0.002 } }
                height: 36; radius: Theme.cardRadius; color: win.panelGlass
                border.color: moreItem.activeFocus ? Theme.focusRing
                                                   : win.glassEdge
                border.width: moreItem.activeFocus ? 2 : 1
                anchors.right: parent.right
                // Keyboard route (Tab from the password field):
                // the power/accessibility pills were mouse-only,
                // so a keyboard user could not sleep, restart or
                // reach the Reduce Motion toggle at the lock.
                // Always tabbable here, not gated on Keyboard
                // navigation -- the lock is where that user may
                // first need it. One activate() for mouse, keys
                // and Accessible press, confirm step included.
                activeFocusOnTab: true
                function activate() {
                    if (moreItem.modelData === "Accessibility") {
                        win.a11yOpen = !win.a11yOpen
                    } else if (moreItem.modelData === "Sleep") {
                        Apps.launchExec("systemctl suspend")
                    } else if (win.confirmAction !== moreItem.modelData) {
                        win.confirmAction = moreItem.modelData
                    } else {
                        win.confirmAction = ""
                        Apps.launchExec(moreItem.modelData === "Restart"
                            ? "systemctl reboot" : "systemctl poweroff")
                    }
                }
                Accessible.role: Accessible.Button
                Accessible.name: win.confirmAction === moreItem.modelData
                    ? "Confirm " + moreItem.modelData
                    : moreItem.modelData
                Accessible.onPressAction: moreItem.activate()
                Keys.onSpacePressed: moreItem.activate()
                Keys.onReturnPressed: moreItem.activate()
                Keys.onEnterPressed: moreItem.activate() // keypad
                Text { anchors.centerIn: parent; color: win.ink
                       text: win.confirmAction === moreItem.modelData
                             ? "Confirm " + moreItem.modelData + "?" : moreItem.modelData
                       font.family: Theme.font; font.pixelSize: Theme.fontSize }
                MouseArea { id: moreArea; anchors.fill: parent
                    onClicked: moreItem.activate() } } }
        Repeater { model: (win.moreOpen && win.a11yOpen)
                          ? ["Reduce Motion", "Reduce Transparency"] : []
            Rectangle { id: a11yItem; required property string modelData
                required property int index
                property real entered: 0
                opacity: entered
                transform: Translate { x: (1 - a11yItem.entered) * 16 }
                SequentialAnimation {
                    PauseAnimation { duration: win.reduceMotion ? 0 : a11yItem.index * 45 }
                    NumberAnimation { target: a11yItem; property: "entered"
                        from: 0; to: 1; duration: win.reduceMotion ? 0 : 320
                        easing.type: Easing.OutQuint }
                    running: true }
                width: 208; height: 36; radius: Theme.cardRadius; color: win.panelGlass
                border.color: a11yItem.activeFocus ? Theme.focusRing
                                                   : win.glassEdge
                border.width: a11yItem.activeFocus ? 2 : 1
                anchors.right: parent.right
                property bool on: a11yItem.modelData === "Reduce Motion"
                    ? win.reduceMotion : win.reduceTransparency
                activeFocusOnTab: true
                Accessible.role: Accessible.CheckBox
                Accessible.name: a11yItem.modelData
                Accessible.checked: a11yItem.on
                Accessible.onPressAction: a11yItem.activate()
                Keys.onSpacePressed: a11yItem.activate()
                Keys.onReturnPressed: a11yItem.activate()
                Keys.onEnterPressed: a11yItem.activate() // keypad
                Text { anchors.left: parent.left; anchors.leftMargin: 15
                       anchors.verticalCenter: parent.verticalCenter
                       text: a11yItem.modelData; color: win.ink
                       font.family: Theme.font; font.pixelSize: Theme.callout }
                Text { anchors.right: parent.right; anchors.rightMargin: 15
                       anchors.verticalCenter: parent.verticalCenter
                       text: a11yItem.on ? "On" : "Off"
                       color: a11yItem.on ? Theme.accent : win.inkSoft
                       font.family: Theme.font; font.pixelSize: Theme.callout; font.bold: a11yItem.on }
                function activate() {
                    var next = !a11yItem.on
                    ShellPrefs.sharedSet(
                        a11yItem.modelData === "Reduce Motion"
                            ? "a11y/reduceMotion" : "a11y/reduceTransparency",
                        next)
                    ShellPrefs.setString(
                        a11yItem.modelData === "Reduce Motion"
                            ? "a11y/reduce-motion" : "a11y/reduce-transparency",
                        next ? "1" : "0")
                    // Via Theme, not win.*: win mirrors Theme by
                    // binding and assigning would break it.
                    if (a11yItem.modelData === "Reduce Motion")
                        Theme.reduceMotion = next
                    else Theme.reduceTransparency = next
                }
                MouseArea { anchors.fill: parent
                    onClicked: a11yItem.activate() } } }
        Row { anchors.right: parent.right; spacing: 10
            Rectangle { id: a11yCircle
                width: 42; height: 42; radius: 21; color: win.panelGlass
                border.color: a11yCircle.activeFocus ? Theme.focusRing
                                                     : win.glassEdge
                border.width: a11yCircle.activeFocus ? 2 : 1
                activeFocusOnTab: true
                function activate() {
                    win.moreOpen = true; win.a11yOpen = !win.a11yOpen }
                Accessible.onPressAction: a11yCircle.activate()
                Keys.onSpacePressed: a11yCircle.activate()
                Keys.onReturnPressed: a11yCircle.activate()
                Keys.onEnterPressed: a11yCircle.activate() // keypad
                scale: a11yBtnArea.pressed ? Theme.pressScaleIcon : 1.0
                Behavior on scale { enabled: !Theme.reduceMotion
                    SpringAnimation { spring: Theme.springSnap
                    damping: Theme.springDamping; epsilon: 0.002 } }
                Accessible.role: Accessible.Button; Accessible.name: "Accessibility options"
                Canvas { anchors.centerIn: parent; width: 20; height: 20
                    property color stroke: win.ink
                    onStrokeChanged: requestPaint()
                    onPaint: { var ctx = getContext("2d"); ctx.reset()
                        ctx.strokeStyle = stroke; ctx.fillStyle = stroke
                        ctx.lineWidth = 1.8; ctx.lineCap = "round"
                        ctx.beginPath(); ctx.arc(10, 3.6, 2.1, 0, Math.PI * 2); ctx.fill()
                        ctx.beginPath(); ctx.moveTo(3.5, 7.5); ctx.lineTo(16.5, 7.5); ctx.stroke()
                        ctx.beginPath(); ctx.moveTo(10, 7.5); ctx.lineTo(10, 12.5)
                        ctx.lineTo(6.8, 18); ctx.moveTo(10, 12.5); ctx.lineTo(13.2, 18); ctx.stroke() } }
                MouseArea { id: a11yBtnArea; anchors.fill: parent
                    onClicked: a11yCircle.activate() } }
            Rectangle { id: powerCircle
                width: 42; height: 42; radius: 21; color: win.panelGlass
                border.color: powerCircle.activeFocus ? Theme.focusRing
                                                      : win.glassEdge
                border.width: powerCircle.activeFocus ? 2 : 1
                activeFocusOnTab: true
                function activate() {
                    win.moreOpen = !win.moreOpen
                    if (!win.moreOpen) {
                        win.a11yOpen = false; win.confirmAction = "" } }
                Accessible.onPressAction: powerCircle.activate()
                Keys.onSpacePressed: powerCircle.activate()
                Keys.onReturnPressed: powerCircle.activate()
                Keys.onEnterPressed: powerCircle.activate() // keypad
                scale: powerBtnArea.pressed ? Theme.pressScaleIcon : 1.0
                Behavior on scale { enabled: !Theme.reduceMotion
                    SpringAnimation { spring: Theme.springSnap
                    damping: Theme.springDamping; epsilon: 0.002 } }
                Accessible.role: Accessible.Button
                Accessible.name: win.moreOpen ? "Close power options" : "Power options"
                Canvas { anchors.centerIn: parent; width: 20; height: 20
                    property color stroke: win.ink
                    onStrokeChanged: requestPaint()
                    onPaint: { var ctx = getContext("2d"); ctx.reset()
                        ctx.strokeStyle = stroke; ctx.lineWidth = 1.9; ctx.lineCap = "round"
                        ctx.beginPath(); ctx.arc(10, 11, 6.4, -Math.PI * 0.35, Math.PI * 1.35); ctx.stroke()
                        ctx.beginPath(); ctx.moveTo(10, 2.4); ctx.lineTo(10, 9.4); ctx.stroke() } }
                MouseArea { id: powerBtnArea; anchors.fill: parent
                    onClicked: powerCircle.activate() } } }
    }
    onVisibleChanged: if (visible) {
        System.refreshCapsLock()
        heroIn.restart(); clockIn.restart(); authIn.restart()
        win.error = ""; win.revealed = false
        win.moreOpen = false; win.a11yOpen = false; win.confirmAction = ""
        win.refreshNotifs()
        win.light = ShellPrefs.appearanceLight()
        win.refreshWallpaper()
        win.refreshLockPrefs()
        if (ShellPrefs.getString("qa/lock-revealed", "") === "1") win.revealed = true
        if (ShellPrefs.getString("qa/lock-more", "") === "1") {
            win.moreOpen = true; win.a11yOpen = true }
        password.text = ""; password.echoMode = TextInput.Password
        userNameInput.text = ""
        win.focusAuth()
    }
}
