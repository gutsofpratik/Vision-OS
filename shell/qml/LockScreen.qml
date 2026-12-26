// NO pragma ComponentBehavior: Bound here (GlassWindow/GlassIcon
// trap, glass-ui bdc695f): on Qt 6.4 a Loader cannot instantiate
// ANY bound sourceComponent -- "Cannot instantiate bound
// component outside its creation context", item stays null.
// Under Bound the hero glass-ribbon Canvas
// silently never existed. Unbound, Loader captures of id.*
// work and delegates' required modelData/index still bind.
// Accesses stay id-qualified; the captures are what qmllint
// calls unqualified without Bound, so silence only that check.
// qmllint disable unqualified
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
// Round 2 C: date over huge bold wallpaper-tinted glass clock
// top-centre (no scrim/blur box, no OS name), avatar + name +
// dark translucent password pill bottom-centre VISIBLE FROM
// THE START (no click-to-reveal, no hint line), notifications
// bottom-left with bodies hidden, EMPTY bottom corners (no
// accessibility/power discs; both stay reachable by keyboard
// shortcut + a screen-reader/tab stop, see moreStop below).
// Unlock is real PAM (System.authenticate) only: without PAM,
// locking is refused at entry (ShellState.requestLock) and there
// is no click-to-unlock fallback. Escape never unlocks.
Window {
    id: win
    objectName: "lock"; color: win.saverStyle === "Clock" && win.light ? "#f2f2f4" : "#0d0d0f" // batch887 F2 Clock follows Light
    visible: ShellState.locked || opacity > 0.01
    opacity: ShellState.locked ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: win.reduceMotion ? 0 : 450; easing.type: Easing.OutQuint } }
    flags: Qt.FramelessWindowHint
    // batch887 F1: one login state mirrored across outputs
    // (mac grammar) -- shared via ShellState singleton, not
    // per-output copies that desync typing/error/confirm.
    readonly property bool isPrimary: !win.screen
        || Qt.application.screens.length === 0
        || win.screen === Qt.application.screens[0]
    readonly property bool authBusy: System.authenticating
        || System.sessionActionPending
    property double retryAt: 0
    property bool revealed: true // pill always visible (round 2 C P0-1)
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
        if (!win.showPowerButtons) ShellState.lockConfirmAction = ""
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
    Component.onCompleted: {
        // batch887 F10 RTL mirror (contentItem, not Window).
        win.contentItem.LayoutMirroring.enabled =
            Qt.application.layoutDirection === Qt.RightToLeft
        win.contentItem.LayoutMirroring.childrenInherit = true
        win.refreshWallpaper()
        win.refreshLockPrefs()
        System.setCapsLockPolling(ShellState.locked) }
    // Mirrors Theme (shared a11y/* applied in Main.qml); the lock's own
    // accessibility toggles write the shared keys back below.
    property bool reduceMotion: Theme.reduceMotion
    property bool reduceTransparency: Theme.reduceTransparency
    // QA only (batch70): qa/lock-auth seeds a typed password
    // so the submit chevron + Caps Lock pill render in the
    // proof harness (GLASS_QA_LOCK_AUTH, runner stub also
    // sets capsLock); the pref is never set live, inert like
    // qa/banner-hover. Authenticate is never called.
    readonly property bool qaLockAuth:
        ShellPrefs.getString("qa/lock-auth", "") === "1"
    // QA only (batch74): qa/lock-error seeds the auth-error
    // pill so its warning text renders in the proof harness
    // (GLASS_QA_LOCK_ERROR, runner stub also seeds the
    // session-action pill); never set live, inert like
    // qa/lock-auth. Authenticate is never called.
    readonly property bool qaLockError:
        ShellPrefs.getString("qa/lock-error", "") === "1"
    readonly property string displayName: System.userName !== "" && System.userName !== "root" ? System.userName
        : ShellPrefs.getString("qa/user", "")
    readonly property color ink: light ? Qt.rgba(0.11,0.11,0.12,0.92) : Qt.rgba(1,1,1,0.95)
    readonly property color inkSoft: light ? Qt.rgba(0.11,0.11,0.12,0.58) : Qt.rgba(1,1,1,0.68)
    // Lock scale unit (Pratik Dec 23: "not optimized for my
    // screen, looking so big" on 1440p). mac sizes the lock
    // in logical points, NOT as a fraction of physical
    // height: a bigger display gets relatively smaller
    // lock UI, never proportionally giant glyphs. Sizes
    // below are the 1080p-logical design; u grows only
    // with sqrt(height) and caps at 1.18, so 1440p logical
    // is ~1.15x and 4K logical stays 1.18x, while HiDPI
    // (smaller logical height, Qt devicePixelRatio handles
    // the rest) shrinks back toward 1. Floor keeps small
    // laptop panels legible.
    readonly property real u: Math.max(0.72,
        Math.min(1.18, Math.sqrt(Math.max(1, win.height) / 1080)))
    // Floating small lines (lock message, password hint,
    // auth-unavailable) sit directly on the wallpaper with
    // no veil -- inkSoft white 0.68 / dark 0.58 with no halo
    // washed over pale/saturated bands (batch47, same class
    // NC38/41 Widgets42 CC43 Accessibility44 Launcher45
    // desktop46; date/name/pill already haloed/dark). CC
    // recipe: Dark ink white 0.88 + Text.Outline black 0.65
    // halo + DemiBold; Light keeps inkSoft + Raised white
    // halo. No scrim/slab invented, veil untouched.
    readonly property color floatInk: Theme.increaseContrast
        || light ? inkSoft : Qt.rgba(1, 1, 1, 0.88)
    readonly property int floatStyle: light
        ? Text.Raised : Text.Outline
    readonly property color floatHalo: light
        ? Qt.rgba(1, 1, 1, 0.65) : Qt.rgba(0, 0, 0, 0.65)
    readonly property int floatWeight: light
        ? Font.Medium : Font.DemiBold
    // Increase Contrast solidifies like Reduce Transparency
    // (was RT-only: lock capsules stayed Clear under IC while
    // every other surface went solid).
    // Milky rule (Pratik Dec 19): light Clear = white whisper
    // 0.30, light Tinted = milky white 0.82; dark Clear =
    // DARK translucent 0.34, dark Tinted = dark tint 0.76 --
    // never a white veil in Dark. RT/IC solid per mode.
    readonly property color panelGlass:
        reduceTransparency || Theme.increaseContrast
        ? (light ? Qt.rgba(1,1,1,0.94) : Qt.rgba(0.13,0.13,0.13,0.96))
        : light ? Qt.rgba(1,1,1,0.24 + 0.58 * Theme.tintT)
                : Qt.rgba(0.08,0.09,0.11,0.30 + 0.46 * Theme.tintT)
    readonly property color glassEdge: Theme.increaseContrast
        ? (light ? Qt.rgba(0,0,0,0.45) : Qt.rgba(1,1,1,0.55))
        : light ? Qt.rgba(1,1,1,0.75) : Qt.rgba(1,1,1,0.38)
    // White glass ink, ONE family for date + clock (Pratik
    // Dec 23: "why the lock screen clock is yellow"). The old
    // fallback base was a hardcoded pale yellow
    // Qt.rgba(0.98, 0.90, 0.52) -- that, not the wallpaper,
    // is why the clock read yellow on every screen. mac
    // grammar is white glass: glyphs are translucent WHITE,
    // the wallpaper shows through the strokes and supplies
    // any hue; the ink itself carries none. A wallpaper tint
    // pref, when set, is desaturated toward white the same
    // way so it can never reintroduce a yellow/cream cast.
    // Reduce Transparency / Increase Contrast go solid ink.
    readonly property color clockInk: {
        if (reduceTransparency || Theme.increaseContrast) return win.ink
        // batch887 F2: Light+Clear over a pale band washed the
        // white clock out; light glass ink is dark, same alpha.
        if (win.light) return Qt.rgba(0.11, 0.11, 0.12, 0.55)
        var b = Theme.tintWithWallpaper && Theme.tintColour.a > 0
                ? Theme.tintColour : Qt.rgba(1, 1, 1, 1)
        // Lift 0.82 toward white: at most a whisper of tint,
        // never a coloured clock. Alpha 0.55 = glass, the
        // band behind each stroke still shifts its hue.
        return Qt.rgba(b.r * 0.18 + 0.82,
                       b.g * 0.18 + 0.82,
                       b.b * 0.18 + 0.82, 0.55) }
    // Date is small type: same glass family, denser alpha so
    // it stays legible over pale bands.
    readonly property color dateInk: {
        var c = win.clockInk
        return Qt.rgba(c.r, c.g, c.b,
                       (reduceTransparency
                        || Theme.increaseContrast) ? c.a : 0.85) }
    // Dark translucent password pill (round 2 C): darkens the
    // wallpaper behind it in BOTH modes, never frosts light.
    readonly property color pillGlass:
        reduceTransparency || Theme.increaseContrast
        ? Qt.rgba(0.10, 0.10, 0.13, 0.97)
        : Qt.rgba(0.07, 0.07, 0.13, 0.42)
    readonly property color pillInk: "white"
    readonly property color pillPlaceholder: Qt.rgba(1, 1, 1, 0.72)
    // Liquid Glass capsule material for lock fields/buttons: top
    // light falloff + fading specular rim, same recipe as shell
    // GlassPanel. Flat under Reduce Transparency AND Increase
    // Contrast (pillGlass goes solid under both, batch514 F3).
    // Zero Vision text on lock is untouched. Decorative only:
    // ignored by AT, never a tab stop, steals no clicks.
    // Callers pass hostRadius (their capsule radius) and
    // hostActive (false while authenticating, to dim with the
    // disabled field); both have finite fallbacks so a plain
    // Item host or a tiny field can never paint NaN/negative
    // geometry over the wallpaper (batch514 F2/F4/F5).
    component LockGlassSheen: Item {
        id: sheen
        anchors.fill: parent
        clip: true
        Accessible.ignored: true
        property real hostRadius: -1
        property bool hostActive: true
        readonly property real _hostR: {
            var r = sheen.hostRadius
            if (!isFinite(r) || r < 0)
                r = sheen.parent && isFinite(sheen.parent.radius)
                    ? sheen.parent.radius
                    : Math.min(sheen.width, sheen.height) / 2
            return Math.max(0, Math.min(r,
                Math.min(sheen.width, sheen.height) / 2)) }
        // Specular inset scales with capsule radius (2r at the
        // 230x36 design size, so the rim starts well inside the
        // capsule's straight top run, never over bare wallpaper
        // at the curve) and with width on wide fields; capped
        // so tiny fields keep a non-negative rim width.
        readonly property real _specMargin: sheen.width <= 0 ? 0
            : Math.max(0, Math.min(
                Math.max(2 * sheen._hostR, sheen.width * 0.156),
                Math.min(sheen.width * 0.35,
                         Math.max(0, (sheen.width - 8) / 2))))
        visible: !win.reduceTransparency && !Theme.increaseContrast
        opacity: sheen.enabled && sheen.hostActive ? 1 : 0.35
        Rectangle { anchors.fill: parent; anchors.margins: 1
            Accessible.ignored: true
            radius: Math.max(0, sheen._hostR - 1)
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
        Rectangle { anchors.top: parent.top
            anchors.topMargin: Math.max(1, sheen.height * 0.028)
            anchors.left: parent.left
            anchors.leftMargin: sheen._specMargin
            anchors.right: parent.right
            anchors.rightMargin: sheen._specMargin
            Accessible.ignored: true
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
        // batch887 F7: body-only cards rendered blank (bodies
        // hidden for privacy), duplicates stacked ungrouped.
        var items = Notifications.lockItems
        win.notifBuffer = []
        for (var i = 0; i < items.length; ++i) {
            if (!items[i].summary) continue
            var found = null
            for (var j = 0; j < win.notifBuffer.length; ++j)
                if (win.notifBuffer[j].app === items[i].app
                        && win.notifBuffer[j].summary === items[i].summary)
                    found = win.notifBuffer[j]
            if (found) found.count += 1
            else if (win.notifBuffer.length < 3)
                win.notifBuffer.push({ app: items[i].app,
                    summary: items[i].summary, count: 1 })
        }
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
        if (!ShellState.locked) return // batch887 F9 fade ghost
        if (!System.authAvailable) { moreStop.forceActiveFocus(); return }
        if (win.nameAndPassword) userNameInput.forceActiveFocus()
        else password.forceActiveFocus()
    }
    // batch887 F10: caps inference shared by name + password.
    function noteCaps(event) {
        if (event.key === Qt.Key_CapsLock) {
            if (System.capsLockKnown
                    && System.capsLockSource === "inferred from typing")
                System.noteCapsLockInference(!System.capsLock)
            System.refreshCapsLock()
        } else if (event.text.length === 1) {
            var ch = event.text
            var upper = ch.toUpperCase(), lower = ch.toLowerCase()
            if (upper !== lower) {
                var shifted = (event.modifiers & Qt.ShiftModifier) !== 0
                System.noteCapsLockInference((ch === upper) !== shifted)
            }
        }
    }
    function submit() {
        if (System.authenticating) return
        // batch887 F5: progressive local delay after failures.
        if (Date.now() < win.retryAt) {
            ShellState.lockError = "Try again in "
                + Math.ceil((win.retryAt - Date.now()) / 1000) + "s"
            return
        }
        // Passwordless account (live session): empty Enter is
        // the unlock and PAM (nullok) decides -- refusing it
        // here made locking the live session a one-way trap.
        // Passworded account: empty Enter must not spend a
        // PAM/faillock attempt, so it still does nothing.
        if (password.text === ""
                && !System.passwordlessAccount()) return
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
                // batch887 F5: name typo spends no PAM attempt
                // and must not arm hint/caps on its own.
                ShellState.lockError = "Incorrect name or password"
                password.text = ""
                if (!win.reduceMotion) shake.restart()
                userNameInput.selectAll()
                userNameInput.forceActiveFocus()
                return
            }
        }
        ShellState.lockError = ""
        System.authenticate(password.text)
        password.text = ""
    }
    Connections {
        target: System
        function onAuthFinished(ok, message) {
            if (ok) {
                ShellState.lockAttempts = 0; ShellState.lockError = ""
                ShellState.forceUnlock()
            } else {
                ShellState.lockAttempts += 1
                if (ShellState.lockAttempts >= 3)
                    win.retryAt = Date.now() + Math.min(30,
                        5 * Math.pow(2, ShellState.lockAttempts - 3)) * 1000
                ShellState.lockError = message !== "" ? message : "Incorrect password"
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
            // Procedural art ONLY when no user picture resolves
            // (or Glass Drift is chosen): fit/centre letterbox
            // used to show this aurora around the user's
            // wallpaper -- the same picture fills it now below.
            active: win.visible && win.saverStyle !== "Clock"
                     && (win.saverStyle === "Glass Drift"
                         || wpImage.status !== Image.Ready)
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
        // Letterbox fill for fit/centre: the SAME chosen
        // picture, cropped + dimmed, never the procedural art.
        Image { anchors.fill: parent; source: win.wpSource
            asynchronous: true; cache: false
            fillMode: Image.PreserveAspectCrop
            opacity: 0.55
            visible: status === Image.Ready
                     && (win.wpFill === "fit"
                         || win.wpFill === "centre")
                     && win.saverStyle !== "Glass Drift"
                     && win.saverStyle !== "Clock" }
        // Chosen picture over the ribbons (see header comment).
        AnimatedImage { id: wpImage; anchors.fill: parent
            asynchronous: true; cache: false
            // Playing gate: unlocked, an animated picture
            // decoded frames forever invisibly. No sourceSize
            // cap -- read-only on Qt 6.4 AnimatedImage
            // (Wallpaper.qml note); assigning fails type load.
            playing: Theme.autoPlayAnimated && win.visible && !win.reduceMotion // batch887 F10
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
    // No scrim/vignette/blur over the lock wallpaper (round 2
    // C: full-bleed, undimmed; legibility is tinted clock +
    // dark pill + shadowed name). The Focus "Dim Lock Screen"
    // rectangle above is a user setting, not a scrim.
    }
    // Sparse top-right status (round 2 C P1-6): battery glyph
    // only, white, no capsule/wifi/percentage. No input-source
    // label: the shell has no layout backend, and a hard-coded
    // "ABC" would be fake data -- gap reported, not faked.
    GlassUI.GlassIcon { anchors.top: parent.top; anchors.topMargin: 14
        anchors.right: parent.right; anchors.rightMargin: 18
        name: "battery"; width: 22; height: 16; color: "white"
        // White glyph floats on wallpaper (pale band washed
        // it out): dark halo copy, menu-bar icon grammar.
        haloColor: Qt.rgba(0, 0, 0, win.light ? 0.6 : 0.45)
        level: System.battery; visible: System.battery >= 0
        Accessible.role: Accessible.StaticText
        Accessible.name: System.battery >= 0
            ? "Battery " + System.battery + "%" : ""
        activeFocusOnTab: ShellState.locked && System.battery >= 0 }
    MouseArea { anchors.fill: parent
        enabled: ShellState.locked // batch887 F9 fade ghost
        acceptedButtons: Qt.AllButtons // batch887 F6
        onClicked: win.focusAuth()
        onWheel: win.focusAuth() }
    // ---- Clock: date over huge glyph-glass time, top-centre.
    Column { id: clockCol; anchors.top: parent.top
        anchors.topMargin: Math.max(28, Math.min(96, win.height * 0.075))
        // 108pt at 1080p logical (mac lock grammar), scaled
        // by win.u only -- never a fraction of screen height,
        // which is what made it giant on 1440p. Width guard
        // keeps narrow/portrait outputs inside the frame.
        readonly property int clockSize: Math.round(Math.max(48,
            Math.min(108 * win.u, win.width * 0.16)))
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
            Text { textFormat: Text.PlainText; text: date.text; x: 1; y: 2; width: parent.width
                   Accessible.ignored: true // shadow copy
                   horizontalAlignment: Text.AlignHCenter
                   visible: !win.reduceTransparency
                   color: Qt.rgba(0,0,0,0.18)
                   font.family: Theme.font; font.pixelSize: Math.round(21 * win.u)
                   font.weight: Font.DemiBold; font.letterSpacing: 0.4 }
            Text { textFormat: Text.PlainText; id: date; width: parent.width
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text
                   horizontalAlignment: Text.AlignHCenter
                   color: win.dateInk
                   style: Text.Outline
                   styleColor: Qt.rgba(0,0,0,0.12)
                   font.family: Theme.font; font.pixelSize: Math.round(21 * win.u)
                   font.weight: Font.DemiBold; font.letterSpacing: 0.4 } }
        Item { anchors.horizontalCenter: parent.horizontalCenter
               visible: win.showSaverClock
               width: Math.min(640, win.width - 32)
               height: time.implicitHeight
            // Refraction ghost: displaced tinted copy under translucent fill.
            Text { textFormat: Text.PlainText; text: time.text; x: 3; y: 3; width: parent.width
                   Accessible.ignored: true // refraction ghost
                   horizontalAlignment: Text.AlignHCenter
                   visible: !win.reduceTransparency
                   // Neutral displaced copy: fixed pink/blue ghosts
                   // tinted the glass its own colour; Clear material
                   // takes colour only from the wallpaper behind it.
                   color: win.light ? Qt.rgba(0,0,0,0.04)
                                    : Qt.rgba(0,0,0,0.05)
                   font.family: Theme.font; font.pixelSize: clockCol.clockSize
                   font.weight: win.clockAppearance === "Thin" ? Font.Light
                        : Font.Bold
                   font.letterSpacing: -clockCol.clockSize * 0.04 }
            Text { textFormat: Text.PlainText; text: time.text; x: -2; y: -2; width: parent.width
                   Accessible.ignored: true // refraction ghost
                   horizontalAlignment: Text.AlignHCenter
                   visible: !win.reduceTransparency
                   color: Qt.rgba(1,1,1, win.light ? 0.14 : 0.10)
                   font.family: Theme.font; font.pixelSize: clockCol.clockSize
                   font.weight: win.clockAppearance === "Thin" ? Font.Light
                        : Font.Bold
                   font.letterSpacing: -clockCol.clockSize * 0.04 }
            Text { textFormat: Text.PlainText; id: time; width: parent.width
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text
                   horizontalAlignment: Text.AlignHCenter
                   color: win.clockInk
                   style: Text.Outline
                   styleColor: Qt.rgba(0,0,0, win.light ? 0.06 : 0.07)
                   font.family: Theme.font; font.pixelSize: clockCol.clockSize
                   font.weight: win.clockAppearance === "Thin" ? Font.Light
                        : Font.Bold
                   font.letterSpacing: -clockCol.clockSize * 0.04 } }
        Text { textFormat: Text.PlainText; visible: win.showLockMessage
               Accessible.role: Accessible.StaticText
               Accessible.name: text
               anchors.horizontalCenter: parent.horizontalCenter
               width: Math.min(implicitWidth, parent.width - 80)
               horizontalAlignment: Text.AlignHCenter
               elide: Text.ElideRight
               text: win.lockMessage !== "" ? win.lockMessage
                     : "This computer is locked"
               color: win.floatInk; font.family: Theme.font
               style: win.floatStyle; styleColor: win.floatHalo
               font.pixelSize: Theme.callout; font.weight: win.floatWeight }
        function tick() { var n = new Date()
            date.text = Qt.formatDateTime(n, "ddd d MMM") // Sat 19 Dec
            time.text = Qt.formatDateTime(n,
                win.clock24 ? "HH:mm" : "h:mm AP") }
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
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Math.max(32, Math.min(64, win.height * 0.045))
        anchors.horizontalCenter: parent.horizontalCenter; spacing: Math.round(9 * win.u)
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
        Item { width: Math.round(56 * win.u)
               height: win.showNamePhoto === "Name and photo"
                       && !win.nameAndPassword ? Math.round(56 * win.u) : 0
               visible: win.showNamePhoto === "Name and photo"
                        && !win.nameAndPassword
               anchors.horizontalCenter: parent.horizontalCenter
            // Flat matte grey disc + generic silhouette (round 2
            // C P1-5): ~6% of height, no gloss pill, no ring, no
            // initial letter, no gradient.
            Rectangle { anchors.fill: parent; radius: width / 2
                color: Qt.rgba(0.42, 0.42, 0.44, 0.88) // batch29: video mid-grey, was near-black disc
                GlassUI.GlassIcon { anchors.centerIn: parent
                    name: "user"; width: Math.round(32 * win.u); height: Math.round(32 * win.u)
                    Accessible.ignored: true
                    color: Qt.rgba(0.88, 0.88, 0.90, 1) } }
            MouseArea { anchors.fill: parent
                onClicked: win.focusAuth() } }
        Text { textFormat: Text.PlainText; visible: win.showNamePhoto !== "Hidden"
                        && !win.nameAndPassword
               Accessible.role: Accessible.StaticText
               Accessible.name: text
               width: Math.min(implicitWidth, win.width - 32)
               elide: Text.ElideRight; horizontalAlignment: Text.AlignHCenter
               text: win.displayName; color: "white"
               style: Text.Outline
               styleColor: Qt.rgba(0,0,0,0.35)
               font.family: Theme.font; font.pixelSize: Math.round(14 * win.u); font.weight: Font.DemiBold
               anchors.horizontalCenter: parent.horizontalCenter }
        // Name field, only in "Name and password" login-window
        // style; same dark pill grammar as the password field.
        Rectangle { visible: System.authAvailable
                             && win.nameAndPassword
            height: visible ? Math.round(36 * win.u) : 0
            width: Math.min(Math.round(230 * win.u), win.width - 32); radius: height / 2; color: win.pillGlass
            LockGlassSheen {} // batch887 F2 glass, not flat
            border.color: userNameInput.activeFocus
                          ? Qt.rgba(1,1,1,0.55) : Qt.rgba(1,1,1,0.22)
            border.width: 1
            anchors.horizontalCenter: parent.horizontalCenter
            LockGlassSheen { hostRadius: parent.radius
                             hostActive: !System.authenticating }
            TextInput { id: userNameInput; anchors.fill: parent
                Accessible.role: Accessible.EditableText
                Accessible.name: "Name"
                anchors.leftMargin: 18; anchors.rightMargin: 18
                horizontalAlignment: TextInput.AlignLeft
                verticalAlignment: TextInput.AlignVCenter
                color: win.pillInk; clip: true
                font.family: Theme.font; font.pixelSize: Math.round(13.5 * win.u)
                enabled: !System.authenticating
                maximumLength: 256
                Keys.onPressed: event => win.noteCaps(event)
                onAccepted: password.forceActiveFocus() }
            Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 18
                   anchors.verticalCenter: parent.verticalCenter
                   Accessible.ignored: true // placeholder
                   visible: userNameInput.text === ""
                   text: "Name"
                   color: win.pillPlaceholder
                   font.family: Theme.font; font.pixelSize: Math.round(13.5 * win.u) } }
        // Password pill: ALWAYS visible from the first lock
        // frame, focused, caret in field (round 2 C P0-1).
        // Dark translucent, fully rounded, placeholder/dots
        // left-aligned, circled-arrow submit only when
        // non-empty. No lock glyph, no eye, no hint line.
        Rectangle { visible: System.authAvailable
            height: visible ? Math.round(36 * win.u) : 0
            width: Math.min(Math.round(230 * win.u), win.width - 32); radius: height / 2; color: win.pillGlass
            LockGlassSheen {} // batch887 F2 glass, not flat
            border.color: password.activeFocus
                          ? Qt.rgba(1,1,1,0.55) : Qt.rgba(1,1,1,0.22)
            border.width: 1
            anchors.horizontalCenter: parent.horizontalCenter
            LockGlassSheen { hostRadius: parent.radius
                             hostActive: !System.authenticating }
            TextInput { id: password; anchors.fill: parent
                Accessible.role: Accessible.EditableText
                Accessible.name: "Password"
                Accessible.description: ShellState.lockError !== "" ? ShellState.lockError
                    : System.authenticating
                    ? "Verifying" : "Enter password, then Return"
                anchors.leftMargin: 18; anchors.rightMargin: password.text !== "" ? 38 : 18 // batch887 F10 dots clear chevron
                maximumLength: 256
                horizontalAlignment: TextInput.AlignHCenter
                verticalAlignment: TextInput.AlignVCenter
                echoMode: TextInput.Password; color: win.pillInk
                clip: true
                font.family: Theme.font; font.pixelSize: Math.round(13.5 * win.u)
                enabled: !System.authenticating
                onAccepted: win.submit()
                Keys.onPressed: event => win.noteCaps(event) }
            Text { textFormat: Text.PlainText; anchors.centerIn: parent
                   visible: password.text === ""
                   Accessible.ignored: true // placeholder
                   text: System.authenticating ? "Verifying\u2026"
                                               : "Enter Password"
                   color: win.pillPlaceholder
                   font.family: Theme.font; font.pixelSize: Math.round(13.5 * win.u) }
            Rectangle { id: submitButton
                visible: password.text !== "" && !System.authenticating
                width: 26; height: 26; radius: 13
                color: Qt.rgba(1,1,1,0.16)
                border.color: Qt.rgba(1,1,1,0.55); border.width: 1
                Accessible.role: Accessible.Button
                Accessible.name: "Log in"
                activeFocusOnTab: ShellState.locked && password.text !== ""
                Keys.onSpacePressed: win.submit()
                Keys.onReturnPressed: win.submit()
                Accessible.onPressAction: win.submit()
                scale: submitArea.pressed ? Theme.pressScaleIcon : 1
                Behavior on scale { enabled: !win.reduceMotion
                    SpringAnimation { spring: Theme.springSnap
                    damping: Theme.springDamping; epsilon: 0.002 } }
                anchors.right: parent.right; anchors.rightMargin: 6
                anchors.verticalCenter: parent.verticalCenter
                GlassUI.GlassIcon { anchors.centerIn: parent
                    name: "chevron-right"
                    width: 14; height: 14; color: "white" }
                MouseArea { id: submitArea; anchors.fill: parent
                            onClicked: win.submit() } } }
        // Batch74: warning pills (error/session/caps below)
        // were the lock's one unhaloed small text -- warning
        // orange Medium on Clear panelGlass (dark 0.30 /
        // light 0.24) washed over the teal/purple bands in
        // Light, thin in Dark, beside haloed hint/name.
        // Same float recipe: Outline black 0.65 Dark /
        // Raised white 0.65 Light + floatWeight. Pill glass,
        // border, warning ink untouched; no scrim/slab.
        Rectangle { visible: opacity > 0.01
               opacity: ShellState.lockError !== "" ? 1 : 0 // batch887 F4
               Behavior on opacity { NumberAnimation {
                   duration: win.reduceMotion ? 0 : 200
                   easing.type: Easing.OutQuint } }
               width: Math.min(errText.implicitWidth + 28, win.width - 32)
               height: opacity > 0.01 ? 28 : 0
               Behavior on height { enabled: !win.reduceMotion
                   SpringAnimation { spring: Theme.springPanel
                   damping: Theme.springDamping; epsilon: 0.1 } }
               radius: Theme.radiusCard
               color: win.panelGlass; border.color: Qt.rgba(1,0.62,0.04,0.55); border.width: 1
               anchors.horizontalCenter: parent.horizontalCenter
               LockGlassSheen {}
               Text { textFormat: Text.PlainText; id: errText; anchors.centerIn: parent; text: ShellState.lockError
                      width: Math.min(implicitWidth, win.width - 60)
                      wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter
                      Accessible.role: Accessible.StaticText
                      Accessible.name: text
                      color: win.light ? Theme.warningOnLight : Theme.warning
                      style: win.floatStyle; styleColor: win.floatHalo
                      font.family: Theme.font; font.pixelSize: Theme.callout; font.weight: win.floatWeight } }
        // Session-action line (batch25 P1-A): "Logging out…"
        // while loginctl runs behind this lock, and the
        // failure ("Couldn't log out — you're still signed
        // in…") if it exits non-zero. The lock never drops
        // on its own after a confirmed Log Out; the password
        // pill above is the way back in. Same warning-pill
        // grammar as the auth error, wider wrap for the
        // automatic-login caveat.
        Rectangle { visible: opacity > 0.01
               opacity: System.sessionActionMessage !== "" ? 1 : 0
               Behavior on opacity { NumberAnimation {
                   duration: win.reduceMotion ? 0 : 200
                   easing.type: Easing.OutQuint } }
               width: Math.min(sessionText.implicitWidth + 28, 520, win.width - 32)
               height: opacity > 0.01
                       ? sessionText.implicitHeight + 14 : 0
               Behavior on height { enabled: !win.reduceMotion
                   SpringAnimation { spring: Theme.springPanel
                   damping: Theme.springDamping; epsilon: 0.1 } }
               radius: Theme.radiusCard
               color: win.panelGlass
               border.color: Qt.rgba(1,0.62,0.04,0.55); border.width: 1
               anchors.horizontalCenter: parent.horizontalCenter
               Text { textFormat: Text.PlainText; id: sessionText; anchors.centerIn: parent
                      width: Math.min(implicitWidth, 492, win.width - 60)
                      wrapMode: Text.Wrap
                      horizontalAlignment: Text.AlignHCenter
                      text: System.sessionActionMessage
                            + (System.sessionActionName === "logout"
                               && System.autoLoginUser() !== ""
                               ? " Automatic login is on, so this may sign straight back in."
                               : "")
                      Accessible.role: Accessible.StaticText
                      Accessible.name: text
                      color: win.light ? Theme.warningOnLight : Theme.warning
                      style: win.floatStyle; styleColor: win.floatHalo
                      font.family: Theme.font; font.pixelSize: Theme.callout; font.weight: win.floatWeight } }
        Text { textFormat: Text.PlainText; visible: win.showHints && ShellState.lockAttempts > 0
               Accessible.role: Accessible.StaticText
               Accessible.name: text
                        && System.passwordHint !== ""
               width: Math.min(implicitWidth, win.width - 32)
               wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter
               text: "Hint: " + System.passwordHint
               color: win.floatInk; font.family: Theme.font
               style: win.floatStyle; styleColor: win.floatHalo
               font.pixelSize: Theme.callout; font.weight: win.floatWeight
               anchors.horizontalCenter: parent.horizontalCenter }
        // Caps Lock indicator: real LED state when readable, labelled
        // typing inference otherwise, and an honest "couldn't detect"
        // after repeated failures when neither source reports. Fixed
        // height slot so it never shifts the login cluster.
        Item { visible: height > 0.5
               width: 320
               height: System.authAvailable ? 24 : 0
               Behavior on height { enabled: !win.reduceMotion
                   SpringAnimation { spring: Theme.springPanel
                   damping: Theme.springDamping; epsilon: 0.1 } }
               anchors.horizontalCenter: parent.horizontalCenter
            Rectangle { anchors.centerIn: parent
                width: capsRow.implicitWidth + 24; height: 24; radius: 12
                color: win.panelGlass; border.width: 1
                border.color: Qt.rgba(1, 0.62, 0.04, 0.55)
                opacity: (System.capsLockKnown && System.capsLock)
                         || (!System.capsLockKnown && ShellState.lockAttempts >= 2)
                         ? 1 : 0
                Behavior on opacity { NumberAnimation {
                    duration: win.reduceMotion ? 0 : 200
                    easing.type: Easing.OutQuint } }
                Row { id: capsRow; anchors.centerIn: parent; spacing: 6
GlassUI.GlassIcon { name: "capslock"; width: 14; height: 14
                        haloColor: win.floatHalo
                        color: win.light ? Theme.warningOnLight : Theme.warning
                        anchors.verticalCenter: parent.verticalCenter
                        visible: System.capsLockKnown && System.capsLock }
                    Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                        Accessible.role: Accessible.StaticText
                        Accessible.name: text
                        text: System.capsLockKnown && System.capsLock
                              ? "Caps Lock is on"
                                + (System.capsLockSource
                                   === "inferred from typing"
                                   ? " (from typing)" : "")
                              : "Caps Lock state couldn't be detected"
                        color: win.light ? Theme.warningOnLight : Theme.warning
                        style: win.floatStyle; styleColor: win.floatHalo
                        font.family: Theme.font; font.pixelSize: Theme.callout
                        font.weight: win.floatWeight } } } }
        Text { textFormat: Text.PlainText; visible: !System.authAvailable
               Accessible.role: Accessible.StaticText
               Accessible.name: text
               width: Math.min(implicitWidth, win.width - 32)
               wrapMode: Text.Wrap; horizontalAlignment: Text.AlignHCenter
               text: "Password check isn't available in this build, so this screen cannot be unlocked here"
               color: win.floatInk; font.family: Theme.font; font.pixelSize: Theme.callout
               style: win.floatStyle; styleColor: win.floatHalo
               font.weight: win.floatWeight
               anchors.horizontalCenter: parent.horizontalCenter }
    }
    Shortcut { sequence: "Escape"
               enabled: win.visible && ShellState.locked && win.isPrimary
               onActivated: { // batch887 F6 layered Esc
                   if (ShellState.lockConfirmAction !== "") ShellState.lockConfirmAction = ""
                   else if (ShellState.lockA11yOpen) ShellState.lockA11yOpen = false
                   else if (ShellState.lockMoreOpen) { ShellState.lockMoreOpen = false; win.focusAuth() }
                   else { password.text = ""; win.focusAuth() }
               } }
    // Notifications bottom-left, bodies hidden while locked.
    // batch886: app/summary (and every Text here) PlainText --
    // stripMarkup un-escapes &lt;img&gt; to a literal tag and
    // appName is verbatim; AutoText would fetch it pre-auth.
    Column { visible: win.width >= 860 && win.height >= 600 // batch887 F3 yield on narrow/short
             anchors.left: parent.left; anchors.leftMargin: 20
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
                width: Math.min(330, win.width - 40); height: 58; radius: Theme.cardRadius
                Accessible.role: Accessible.StaticText
                Accessible.name: "Notification from " + notifItem.modelData.app // batch887 F7 no summary leak to AT pre-auth
                color: win.panelGlass; border.color: win.glassEdge; border.width: 1
                LockGlassSheen {}
                MouseArea { anchors.fill: parent; enabled: ShellState.locked
                            onClicked: win.focusAuth() }
                Rectangle { anchors.left: parent.left; anchors.leftMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
width: 34; height: 34; radius: Theme.radiusTile; color: Theme.accent
                    GlassUI.GlassIcon { anchors.centerIn: parent; name: "bell"
                        width: 17; height: 17; color: "white" } }
                Column { anchors.left: parent.left; anchors.leftMargin: 58
                         anchors.verticalCenter: parent.verticalCenter; spacing: 1
                    Text { textFormat: Text.PlainText; text: notifItem.modelData.app; color: win.inkSoft
                           Accessible.ignored: true
                           width: 256; elide: Text.ElideRight
                           font.family: Theme.font; font.pixelSize: Theme.subhead; font.weight: Font.DemiBold }
                    Text { textFormat: Text.PlainText; text: notifItem.modelData.summary
                                 + (notifItem.modelData.count > 1
                                    ? " (" + notifItem.modelData.count + ")" : "")
                           color: win.ink; elide: Text.ElideRight
                           Accessible.ignored: true
                           width: 256; font.family: Theme.font; font.pixelSize: Theme.fontSize } } } } }
    // Power/accessibility pills, summoned only by keyboard
    // (Ctrl+Alt+P / Ctrl+Alt+A) or the invisible tab stop
    // below: bottom corners stay EMPTY (round 2 C P0-2, no
    // discs on camera in 2:04 of lock footage).
    Column { anchors.right: parent.right; anchors.rightMargin: 20
             anchors.bottom: parent.bottom; anchors.bottomMargin: 20; spacing: 8
        Repeater { model: ShellState.lockMoreOpen ? (win.showPowerButtons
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
                width: ShellState.lockConfirmAction === moreItem.modelData ? 208 : 144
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
                border.width: moreItem.activeFocus ? 1 : 1
                anchors.right: parent.right
                // Keyboard route (Tab from the password field):
                // the power/accessibility pills were mouse-only,
                // so a keyboard user could not sleep, restart or
                // reach the Reduce Motion toggle at the lock.
                // Always tabbable here, not gated on Keyboard
                // navigation -- the lock is where that user may
                // first need it. One activate() for mouse, keys
                // and Accessible press, confirm step included.
                activeFocusOnTab: ShellState.locked
                opacity: win.authBusy ? 0.45 : 1 // batch887 F4
                Keys.onDownPressed: nextItemInFocusChain().forceActiveFocus()
                Keys.onUpPressed: nextItemInFocusChain(false).forceActiveFocus()
                function activate() {
                    if (win.authBusy) return // batch887 F4 never mid-PAM/session
                    if (moreItem.modelData === "Accessibility") {
                        ShellState.lockA11yOpen = !ShellState.lockA11yOpen
                    } else if (moreItem.modelData === "Sleep") {
                        // Checked path (batch25 P1-A): failure
                        // surfaces on this lock, never silent.
                        System.sessionAction("sleep")
                    } else if (ShellState.lockConfirmAction !== moreItem.modelData) {
                        ShellState.lockConfirmAction = moreItem.modelData
                    } else {
                        ShellState.lockConfirmAction = ""
                        System.sessionAction(
                            moreItem.modelData === "Restart"
                            ? "restart" : "shutdown")
                    }
                }
                Accessible.role: Accessible.Button
                Accessible.name: ShellState.lockConfirmAction === moreItem.modelData
                    ? "Confirm " + moreItem.modelData
                    : moreItem.modelData
                Accessible.onPressAction: moreItem.activate()
                Keys.onSpacePressed: moreItem.activate()
                Keys.onReturnPressed: moreItem.activate()
                Keys.onEnterPressed: moreItem.activate() // keypad
                LockGlassSheen {}
                Text { textFormat: Text.PlainText; anchors.centerIn: parent; color: win.ink
                       text: ShellState.lockConfirmAction === moreItem.modelData
                             ? "Confirm " + moreItem.modelData + "?" : moreItem.modelData
                       font.family: Theme.font; font.pixelSize: Theme.fontSize }
                MouseArea { id: moreArea; anchors.fill: parent
                    onClicked: moreItem.activate() } } }
        Repeater { model: (ShellState.lockMoreOpen && ShellState.lockA11yOpen)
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
                border.width: a11yItem.activeFocus ? 1 : 1
                anchors.right: parent.right
                property bool on: a11yItem.modelData === "Reduce Motion"
                    ? win.reduceMotion : win.reduceTransparency
                activeFocusOnTab: ShellState.locked
                Keys.onDownPressed: nextItemInFocusChain().forceActiveFocus()
                Keys.onUpPressed: nextItemInFocusChain(false).forceActiveFocus()
                Accessible.role: Accessible.CheckBox
                Accessible.name: a11yItem.modelData
                Accessible.checked: a11yItem.on
                Accessible.onPressAction: a11yItem.activate()
                Keys.onSpacePressed: a11yItem.activate()
                Keys.onReturnPressed: a11yItem.activate()
                Keys.onEnterPressed: a11yItem.activate() // keypad
                Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 15
                       anchors.verticalCenter: parent.verticalCenter
                       text: a11yItem.modelData; color: win.ink
                       font.family: Theme.font; font.pixelSize: Theme.callout }
                Text { textFormat: Text.PlainText; anchors.right: parent.right; anchors.rightMargin: 15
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
        // Invisible keyboard/screen-reader stop: Tab from the
        // password field lands here (focus ring only while
        // focused), Space/Return opens the pills above. No
        // disc, no label at rest -- corner stays empty.
        Item { id: moreStop; width: 28; height: 28
            anchors.right: parent.right
            activeFocusOnTab: ShellState.locked
            Accessible.role: Accessible.Button
            Accessible.name: "Power and accessibility options"
            Accessible.description: ShellState.lockMoreOpen ? "Expanded" : "Collapsed"
            Accessible.onPressAction: moreStop.activate()
            function activate() {
                ShellState.lockMoreOpen = !ShellState.lockMoreOpen
                if (!ShellState.lockMoreOpen) {
                    ShellState.lockA11yOpen = false; ShellState.lockConfirmAction = "" } }
            Keys.onSpacePressed: moreStop.activate()
            Keys.onReturnPressed: moreStop.activate()
            Keys.onEnterPressed: moreStop.activate()
            Rectangle { anchors.fill: parent; radius: 14
                color: win.panelGlass
                border.color: Theme.focusRing; border.width: 2
                visible: moreStop.activeFocus
                Text { textFormat: Text.PlainText
                       anchors.right: parent.left; anchors.rightMargin: 8
                       anchors.verticalCenter: parent.verticalCenter
                       text: "Power and accessibility"; color: win.ink
                       font.family: Theme.font; font.pixelSize: Theme.callout } } }
    }
    Shortcut { sequence: "Ctrl+Alt+P"; enabled: win.visible && ShellState.locked && win.isPrimary && !win.authBusy
        onActivated: { ShellState.lockMoreOpen = !ShellState.lockMoreOpen
            if (!ShellState.lockMoreOpen) {
                ShellState.lockA11yOpen = false; ShellState.lockConfirmAction = "" } } }
    Shortcut { sequence: "Ctrl+Alt+A"; enabled: win.visible && ShellState.locked && win.isPrimary
        onActivated: { ShellState.lockMoreOpen = true
            ShellState.lockA11yOpen = !ShellState.lockA11yOpen } }
    // Lock-ready proof (security P2-2): this output's surface
    // has actually swapped a frame to the compositor. Report
    // per output; System upgrades the marker (guard unmaps)
    // only when every current output has reported. A surface
    // that never maps/presents never reports, so the guard
    // keeps covering that output -- fail-closed.
    onFrameSwapped: if (ShellState.locked && win.visible)
        System.noteLockSurfacePresented(
            win.screen ? win.screen.name : "")
    onVisibleChanged: if (visible) {
        System.refreshCapsLock()
        heroIn.restart(); clockIn.restart(); authIn.restart()
        ShellState.lockError = win.qaLockError ? "Incorrect password" : ""
        if (win.isPrimary) { ShellState.lockMoreOpen = false; ShellState.lockA11yOpen = false
            ShellState.lockConfirmAction = ""; ShellState.lockAttempts = 0; win.retryAt = 0 } // batch887 F5
        win.refreshNotifs()
        win.light = ShellPrefs.appearanceLight()
        win.refreshWallpaper()
        win.refreshLockPrefs()
        if (ShellPrefs.getString("qa/lock-more", "") === "1") {
            ShellState.lockMoreOpen = true; ShellState.lockA11yOpen = true }
        password.text = win.qaLockAuth ? "password" : ""
        password.echoMode = TextInput.Password
        userNameInput.text = ""
        if (win.isPrimary) win.focusAuth() // batch887 F1
    }
}
