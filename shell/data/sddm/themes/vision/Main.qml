// Vision OS greeter (SDDM theme) — the screen logout lands on.
//
// Why this exists: Log Out terminates the session, so the shell's
// own LockScreen.qml is gone with it and SDDM's greeter is what
// shows. That greeter was the stock SDDM theme, so logout never
// showed the Vision lock screen (Pratik, Dec 20: "Lockscreen aa
// hee nhi rahi logout par"). This theme is the same presentation
// as the shell lock, from the macOS video reference
// (round2 f-0003/f-0004): full-bleed wallpaper, small date over a
// huge white-glass clock top-centre, avatar + name + dark
// translucent password pill bottom-centre, nothing else — no
// session picker, no power discs, no branding text. Wrong
// password shakes the pill and clears it, like the shell lock.
//
// Standalone QtQuick only: the greeter runs as the sddm user
// before any session exists, so no GlassShell/GlassUI imports.
// Wallpaper: the effective lock picture the user chose, via the
// world-readable greeter mirror the session keeps at
// ~/.local/share/GlassOS/wallpapers/lock-greeter
// (common/glasswallpaper.h syncGreeterMirror; found through
// userModel homeDir). When the mirror is missing or unreadable
// (0700 home, never chosen) the packaged built-in from
// theme.conf background= shows instead — never a broken image.
// Auth is SDDM/PAM via sddm.login() — this file only presents it.
// qmllint disable unqualified
import QtQuick

Rectangle {
    id: root
    color: "#0d0d0f"

    // SDDM context properties (guarded so the proof harness and
    // linting can load this file without a greeter).
    readonly property var cfg: typeof config !== "undefined" ? config : null
    readonly property var dm: typeof sddm !== "undefined" ? sddm : null
    readonly property var users: typeof userModel !== "undefined" ? userModel : null
    readonly property var sessions: typeof sessionModel !== "undefined" ? sessionModel : null

    readonly property string packagedBackground: cfg && cfg.background
        ? String(cfg.background)
        : "/usr/share/backgrounds/glassos/glass-aurora-glass-dark.jpg"
    // Selected user's home (userModel homeDir role, captured in
    // the avatar delegate below) + mirror read state.
    property string userHome: ""
    property bool mirrorFailed: false
    property bool packagedFailed: false
    // F8: home with spaces/#/% must not break the mirror URL.
    function fileUrl(path) {
        return "file://" + String(path).split("/")
            .map(function (seg) { return encodeURIComponent(seg) })
            .join("/")
    }
    readonly property string background:
        userHome !== "" && !mirrorFailed
            ? fileUrl(userHome
              + "/.local/share/GlassOS/wallpapers/lock-greeter")
            : packagedBackground
    // F5: pre-session Reduce Motion signal (theme.conf
    // reduceMotion=true, synced by whoever writes theme.conf;
    // absent = motion as before). Gates entrance + shake.
    readonly property bool reduceMotion:
        !!(cfg && String(cfg.reduceMotion) === "true")
    property bool capsLockOn: false
    property string loginError: ""
    property int selectedIndex: 0
    readonly property int userCount: userRepeater.count
    // F6: many accounts shrink to fit instead of running off
    // both edges unreachable.
    readonly property real avatarSize: userCount <= 1
        ? Math.round(56 * u)
        : Math.max(Math.round(28 * u), Math.min(Math.round(56 * u),
            (width - 64 - (userCount - 1) * Math.round(16 * u))
            / userCount))
    function focusUser(i) {
        if (busy || userCount === 0) return
        var item = userRepeater.itemAt(
            Math.max(0, Math.min(userCount - 1, i)))
        if (item) { item.select(false); item.forceActiveFocus() }
    }
    // Design unit (Pratik Dec 23: clock yellow + "not
    // optimized for my screen, looking so big" on 1440p).
    // The old u = height/540 scaled LINEARLY with physical
    // height: at 1440p u was 2.67, a 181px clock, 88px
    // avatar and 405px pill. mac sizes the lock in logical
    // points -- a bigger display gets relatively smaller
    // lock UI. Sizes below are the 1080p-logical design
    // (same numbers as shell LockScreen.qml); u grows only
    // with sqrt(height), capped 1.18, so 1440p ~1.15x and
    // 4K stays 1.18x. HiDPI logical heights shrink u back
    // toward 1 (Qt devicePixelRatio does the rest).
    readonly property real u: Math.max(0.72,
        Math.min(1.18, Math.sqrt(Math.max(1, height) / 1080)))

    property string userName: ""
    property string displayName: ""
    property int sessionIndex: sessions ? sessions.lastIndex : 0
    property bool sessionExactFound: false
    property bool sessionFallbackFound: false
    property bool busy: false

    function submit() {
        if (root.busy || root.userName === "" || !root.dm) return
        root.loginError = ""
        root.busy = true
        busyTimer.restart()
        // Empty password is submitted too: the live account is
        // passwordless, and PAM — not this theme — decides.
        root.dm.login(root.userName, password.text, root.sessionIndex)
    }

    Connections {
        target: root.dm
        function onLoginFailed() {
            busyTimer.stop()
            root.busy = false
            password.text = ""
            root.loginError = qsTr("Incorrect password")
            if (!root.reduceMotion) shake.restart()
            password.forceActiveFocus()
        }
        function onLoginSucceeded() {
            busyTimer.stop(); root.busy = false
        }
    }

    // F3: PAM that never signals must not stick busy forever.
    Timer {
        id: busyTimer; interval: 60000
        onTriggered: {
            root.busy = false
            root.loginError = qsTr("Sign-in timed out. Try again.")
            password.forceActiveFocus()
        }
    }

    // Pick the Vision session when it exists (last-used is the
    // fallback): after logout lastIndex already is it, but a
    // first-ever greeter must not land in some other session.
    Repeater {
        model: root.sessions
        delegate: Item {
            required property int index
            required property string name
            required property string file
            Component.onCompleted: {
                // F4: exact Vision session (glass.desktop /
                // Name=Vision) first, first match wins; a
                // glass-*/vision* substring session is only a
                // fallback and never overwrites the exact one.
                // No picker (jo hai wahi kro).
                var base = file.split("/").pop()
                if (base === "glass.desktop" || name === "Vision") {
                    if (!root.sessionExactFound) {
                        root.sessionExactFound = true
                        root.sessionIndex = index
                    }
                } else if (!root.sessionExactFound
                        && !root.sessionFallbackFound
                        && (file.indexOf("glass") >= 0
                            || name.toLowerCase()
                                .indexOf("vision") >= 0)) {
                    root.sessionFallbackFound = true
                    root.sessionIndex = index
                }
            }
        }
    }

    Rectangle {
        id: fallbackGradient
        anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0; color: "#1b2436" }
            GradientStop { position: 1; color: "#0d0d0f" }
        }
    }
    Image {
        anchors.fill: parent
        source: root.packagedFailed ? ""
            : root.background.indexOf("/") === 0
            ? root.fileUrl(root.background) : root.background
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        // Mirror missing/unreadable (never chosen, 0700 home):
        // fall back to the packaged picture, once.
        onStatusChanged: {
            if (status !== Image.Error) return
            if (!root.mirrorFailed && root.userHome !== "")
                root.mirrorFailed = true
            else
                root.packagedFailed = true
        }
        // Entrance settles from a slight zoom, like waking to
        // the lock screen (shell LockScreen heroIn).
        NumberAnimation on scale {
            from: 1.04; to: 1.0; duration: root.reduceMotion ? 0 : 900
            easing.type: Easing.OutQuint; running: true
        }
    }

    // Date over huge white-glass clock, top-centre (f-0003:
    // "Sat 19 Dec" small semibold, "2:27" huge, wallpaper
    // showing through the glyphs, no scrim box).
    Column {
        anchors.top: parent.top
        anchors.topMargin: Math.max(28, Math.min(96, parent.height * 0.075))
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 2
        NumberAnimation on opacity {
            from: 0; to: 1; duration: root.reduceMotion ? 0 : 600
            easing.type: Easing.OutQuint; running: true
        }
        Text {
            id: dateText
            anchors.horizontalCenter: parent.horizontalCenter
            font.family: "Inter"
            font.pixelSize: Math.round(21 * root.u)
            font.weight: Font.DemiBold
            color: Qt.rgba(1, 1, 1, 0.92)
            // Halo parity with shell LockScreen date/name/clock
            // (batch53): floating directly on the wallpaper, the
            // greeter copies had no outline at all, so the pale
            // date/clock washed over bright bands (mustard on
            // the study wallpaper) and the white name softened
            // over pale ones. Name keeps the shell alpha; date/
            // clock need more than the shell's 0.12/0.07 here --
            // the greeter ink is denser cream (0.78/0.55 vs the
            // shell glass 0.55/0.18) and those alphas rendered
            // invisible on mustard in the batch53 proof.
            // no scrim/slab, pill untouched.
            style: Text.Outline
            styleColor: Qt.rgba(0, 0, 0, 0.45)
            Accessible.role: Accessible.StaticText
            Accessible.name: text
        }
        Text {
            id: timeText
            anchors.horizontalCenter: parent.horizontalCenter
            font.family: "Inter"
            font.pixelSize: Math.round(Math.min(108 * root.u, root.width * 0.16))
            font.weight: Font.Bold
            font.letterSpacing: -4 * root.u
            color: Qt.rgba(1, 1, 1, 0.55)
            style: Text.Outline
            styleColor: Qt.rgba(0, 0, 0, 0.20)
            Accessible.role: Accessible.StaticText
            Accessible.name: text + " " + meridiem
            property string meridiem: ""
        }
    }
    Timer {
        interval: 1000; running: true; repeat: true
        triggeredOnStart: true
        onTriggered: {
            var now = new Date()
            dateText.text = Qt.locale().toString(now, "ddd d MMM")
            timeText.meridiem = now.getHours() >= 12
                ? qsTr("PM") : qsTr("AM")
            // 12-hour without AM/PM, as in f-0003 ("2:27"):
            // Qt's "h" is 0-23, so fold it by hand.
            var h = now.getHours() % 12
            if (h === 0) h = 12
            var m = now.getMinutes()
            timeText.text = h + ":" + (m < 10 ? "0" : "") + m
        }
    }

    // Avatar + name + password pill, bottom-centre (f-0003).
    Column {
        id: authCol
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Math.max(32, Math.min(64, parent.height * 0.045))
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: Math.round(9 * root.u)
        LayoutMirroring.enabled:
            Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        NumberAnimation on opacity {
            from: 0; to: 1; duration: root.reduceMotion ? 0 : 600
            easing.type: Easing.OutQuint; running: true
        }
        transform: Translate { id: shakeOffset; x: 0 }
        SequentialAnimation {
            id: shake
            NumberAnimation { target: shakeOffset; property: "x"; to: -11; duration: 50 }
            NumberAnimation { target: shakeOffset; property: "x"; to: 11; duration: 80 }
            NumberAnimation { target: shakeOffset; property: "x"; to: -7; duration: 70 }
            NumberAnimation { target: shakeOffset; property: "x"; to: 0; duration: 60 }
        }

        // One avatar per account; with a single account this is
        // just the centred disc from the video. Clicking another
        // account selects it (mac login grammar, no extra UI).
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: Math.round(16 * root.u)
            Repeater {
                id: userRepeater
                model: root.users
                delegate: Item {
                    id: userItem
                    required property int index
                    required property string name
                    required property string realName
                    width: root.avatarSize; height: root.avatarSize
                    activeFocusOnTab: !root.busy
                    Accessible.role: Accessible.Button
                    Accessible.name: realName !== "" ? realName : name
                    Accessible.checkable: true
                    Accessible.checked: userItem.selected
                    Accessible.onPressAction: userItem.select()
                    Keys.onLeftPressed:
                        root.focusUser(index
                            - (LayoutMirroring.enabled ? -1 : 1))
                    Keys.onRightPressed:
                        root.focusUser(index
                            + (LayoutMirroring.enabled ? -1 : 1))
                    Keys.onReturnPressed: userItem.select()
                    Keys.onSpacePressed: userItem.select()
                    readonly property bool selected:
                        root.userName === name
                    function select(focusPassword) {
                        if (root.busy) return
                        root.selectedIndex = index
                        root.loginError = ""
                        root.userName = name
                        root.displayName = realName !== "" ? realName : name
                        // This user's lock-picture mirror (SDDM
                        // homeDir role; guarded so a harness
                        // model without it still loads).
                        var hd = (typeof model !== "undefined"
                                  && model) ? model.homeDir : ""
                        root.userHome = hd ? String(hd) : ""
                        root.mirrorFailed = false
                        root.packagedFailed = false
                        password.text = ""
                        if (focusPassword !== false)
                            password.forceActiveFocus()
                    }
                    Component.onCompleted: {
                        var last = root.users ? root.users.lastIndex : 0
                        if (index === last || root.userName === "")
                            select()
                    }
                    Rectangle {
                        anchors.fill: parent
                        radius: width / 2
                        color: Qt.rgba(0.32, 0.32, 0.34, 0.85)
                        scale: avatarArea.pressed && !root.reduceMotion
                            ? 0.96 : 1
                        border.width: userItem.selected
                            || userItem.activeFocus
                            || avatarArea.containsMouse ? 2 : 0
                        border.color: Qt.rgba(1, 1, 1,
                            userItem.activeFocus ? 1 : 0.85)
                        // Grey person silhouette, as in f-0003,
                        // clipped to the disc (Canvas clip path:
                        // Rectangle clip is rectangular).
                        Canvas {
                            anchors.fill: parent
                            onPaint: {
                                var ctx = getContext("2d")
                                ctx.reset()
                                ctx.beginPath()
                                ctx.arc(width / 2, height / 2,
                                        width / 2, 0, Math.PI * 2)
                                ctx.clip()
                                ctx.fillStyle = "rgba(41,41,43,0.92)"
                                ctx.beginPath()
                                ctx.arc(width / 2, height * 0.38,
                                        width * 0.17, 0, Math.PI * 2)
                                ctx.fill()
                                ctx.beginPath()
                                ctx.arc(width / 2, height * 0.98,
                                        width * 0.34, 0, Math.PI * 2)
                                ctx.fill()
                            }
                        }
                    }
                    Text {
                        id: hoverName
                        visible: (avatarArea.containsMouse
                            || userItem.activeFocus)
                            && !userItem.selected
                        anchors.top: parent.bottom
                        anchors.topMargin: 2
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: Math.round(96 * root.u)
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: realName !== "" ? realName : name
                        font.family: "Inter"
                        font.pixelSize: Math.round(12 * root.u)
                        color: "white"
                        style: Text.Outline
                        styleColor: Qt.rgba(0, 0, 0, 0.45)
                        Accessible.ignored: true
                    }
                    MouseArea {
                        id: avatarArea
                        anchors.fill: parent
                        hoverEnabled: true
                        enabled: !root.busy
                        cursorShape: Qt.PointingHandCursor
                        onClicked: userItem.select()
                    }
                }
            }
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(Math.round(420 * root.u),
                            root.width - 32)
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight
            text: root.userCount === 0
                ? qsTr("No user accounts available")
                : root.displayName
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            font.family: "Inter"
            font.pixelSize: Math.round(14 * root.u)
            font.weight: Font.DemiBold
            color: Qt.rgba(1, 1, 1, 0.95)
            style: Text.Outline
            styleColor: Qt.rgba(0, 0, 0, 0.35)
        }

        // Dark translucent password pill: darkens the wallpaper
        // behind it in both modes, never frosts light (same
        // pillGlass as shell LockScreen).
        Rectangle {
            id: pill
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.round(230 * root.u); height: Math.round(36 * root.u)
            radius: height / 2
            visible: root.userName !== ""
            color: Qt.rgba(0.07, 0.07, 0.13, 0.42)
            border.width: 1
            border.color: Qt.rgba(1, 1, 1,
                password.activeFocus || pillHover.hovered
                ? 0.55 : 0.28)
            HoverHandler {
                id: pillHover
                cursorShape: Qt.IBeamCursor
            }
            Text {
                anchors.centerIn: parent
                visible: password.text === ""
                text: root.busy ? qsTr("Verifying\u2026")
                    : qsTr("Enter Password")
                font.family: "Inter"
                font.pixelSize: Math.round(13.5 * root.u)
                color: Qt.rgba(1, 1, 1, 0.88)
                style: Text.Outline
                styleColor: Qt.rgba(0, 0, 0, 0.35)
                Accessible.ignored: true
            }
            TextInput {
                id: password
                anchors.fill: parent
                anchors.leftMargin: Math.round(16 * root.u)
                anchors.rightMargin: Math.round(16 * root.u)
                verticalAlignment: TextInput.AlignVCenter
                horizontalAlignment: TextInput.AlignHCenter
                echoMode: TextInput.Password
                passwordCharacter: "•"
                font.family: "Inter"
                font.pixelSize: Math.round(13.5 * root.u)
                color: "white"
                clip: true
                selectByMouse: true
                maximumLength: 256
                activeFocusOnTab: true
                Accessible.role: Accessible.EditableText
                Accessible.name: qsTr("Password")
                Accessible.description: root.busy
                    ? qsTr("Verifying")
                    : qsTr("Enter password, then Return")
                enabled: !root.busy
                focus: true
                onAccepted: root.submit()
                onTextChanged: root.loginError = ""
                Keys.onEscapePressed: {
                    if (!root.busy) {
                        password.text = ""
                        root.focusUser(root.selectedIndex)
                    }
                }
                Keys.onPressed: function (event) {
                    // F5 Caps Lock typing inference, LockScreen
                    // parity (no LED readable pre-session).
                    if (event.key === Qt.Key_CapsLock) {
                        root.capsLockOn = !root.capsLockOn
                    } else if (event.text.length === 1) {
                        var ch = event.text
                        var upper = ch.toUpperCase()
                        var lower = ch.toLowerCase()
                        if (upper !== lower) {
                            var shifted = (event.modifiers
                                & Qt.ShiftModifier) !== 0
                            root.capsLockOn =
                                (ch === upper) !== shifted
                        }
                    }
                }
                Component.onCompleted: forceActiveFocus()
            }
            Row {
                id: busyDots
                visible: root.busy
                anchors.right: parent.right
                anchors.rightMargin: Math.round(14 * root.u)
                anchors.verticalCenter: parent.verticalCenter
                spacing: 3
                Repeater {
                    model: 3
                    delegate: Rectangle {
                        required property int index
                        width: 4; height: 4; radius: 2
                        color: "white"
                        SequentialAnimation on opacity {
                            running: root.busy && !root.reduceMotion
                            loops: Animation.Infinite
                            PauseAnimation { duration: index * 160 }
                            NumberAnimation { from: 0.25; to: 1
                                duration: 320 }
                            NumberAnimation { from: 1; to: 0.25
                                duration: 320 }
                        }
                    }
                }
            }
        }
        // F3/F5 fixed slot: error / Caps Lock, no layout shift.
        Item {
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(Math.round(420 * root.u), root.width - 32)
            height: Math.round(22 * root.u)
            Text {
                anchors.centerIn: parent
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                visible: root.loginError !== "" || root.capsLockOn
                text: root.loginError !== "" ? root.loginError
                    : qsTr("Caps Lock is on")
                font.family: "Inter"
                font.pixelSize: Math.round(12.5 * root.u)
                color: Qt.rgba(1, 0.72, 0.35, 1)
                style: Text.Outline
                styleColor: Qt.rgba(0, 0, 0, 0.55)
                Accessible.role: Accessible.StaticText
                Accessible.name: text
            }
        }
    }

    Component.onCompleted: password.forceActiveFocus()
}
