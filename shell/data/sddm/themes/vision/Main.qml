// Vision OS greeter (SDDM theme) — the screen logout lands on.
//
// Why this exists: Log Out terminates the session, so the shell's
// own LockScreen.qml is gone with it and SDDM's greeter is what
// shows. That greeter was the stock SDDM theme, so logout never
// showed the Vision lock screen (Pratik, Dec 20: "Lockscreen aa
// hee nhi rahi logout par"). This theme is the same presentation
// as the shell lock, from the macOS video reference
// (round2 f-0003/f-0004): full-bleed wallpaper, small date over a
// huge pale-glass clock top-centre, avatar + name + dark
// translucent password pill bottom-centre, nothing else — no
// session picker, no power discs, no branding text. Wrong
// password shakes the pill and clears it, like the shell lock.
//
// Standalone QtQuick only: the greeter runs as the sddm user
// before any session exists, so no GlassShell/GlassUI imports and
// no reading the user's home. The wallpaper is the packaged
// built-in (world-readable under /usr/share/backgrounds/glassos);
// theme.conf may point background= elsewhere. Auth is SDDM/PAM
// via sddm.login() — this file only presents it.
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

    readonly property string background: cfg && cfg.background
        ? String(cfg.background)
        : "/usr/share/backgrounds/glassos/glass-aurora-glass-dark.jpg"
    // Design unit: sizes below are read off f-0003 at 540p and
    // scale with the output, so every monitor SDDM puts a greeter
    // view on gets the same proportions.
    readonly property real u: Math.max(0.6, height / 540)

    property string userName: ""
    property string displayName: ""
    property int sessionIndex: sessions ? sessions.lastIndex : 0
    property bool busy: false

    function submit() {
        if (root.busy || root.userName === "" || !root.dm) return
        root.busy = true
        // Empty password is submitted too: the live account is
        // passwordless, and PAM — not this theme — decides.
        root.dm.login(root.userName, password.text, root.sessionIndex)
    }

    Connections {
        target: root.dm
        function onLoginFailed() {
            root.busy = false
            password.text = ""
            shake.restart()
            password.forceActiveFocus()
        }
        function onLoginSucceeded() { root.busy = false }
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
                if (file.indexOf("glass") >= 0
                        || name.toLowerCase().indexOf("vision") >= 0)
                    root.sessionIndex = index
            }
        }
    }

    Image {
        anchors.fill: parent
        source: root.background.indexOf("/") === 0
            ? "file://" + root.background : root.background
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
        // Entrance settles from a slight zoom, like waking to
        // the lock screen (shell LockScreen heroIn).
        NumberAnimation on scale {
            from: 1.04; to: 1.0; duration: 900
            easing.type: Easing.OutQuint; running: true
        }
    }

    // Date over huge pale-glass clock, top-centre (f-0003:
    // "Sat 19 Dec" small semibold, "2:27" huge, wallpaper
    // showing through the glyphs, no scrim box).
    Column {
        anchors.top: parent.top
        anchors.topMargin: parent.height * 0.075
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 2 * root.u
        NumberAnimation on opacity {
            from: 0; to: 1; duration: 600
            easing.type: Easing.OutQuint; running: true
        }
        Text {
            id: dateText
            anchors.horizontalCenter: parent.horizontalCenter
            font.family: "Inter"
            font.pixelSize: 15 * root.u
            font.weight: Font.DemiBold
            color: Qt.rgba(0.99, 0.95, 0.78, 0.78)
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
        }
        Text {
            id: timeText
            anchors.horizontalCenter: parent.horizontalCenter
            font.family: "Inter"
            font.pixelSize: 68 * root.u
            font.weight: Font.Bold
            font.letterSpacing: -2.5 * root.u
            color: Qt.rgba(0.99, 0.95, 0.78, 0.55)
            style: Text.Outline
            styleColor: Qt.rgba(0, 0, 0, 0.20)
        }
    }
    Timer {
        interval: 1000; running: true; repeat: true
        triggeredOnStart: true
        onTriggered: {
            var now = new Date()
            dateText.text = Qt.formatDateTime(now, "ddd d MMM")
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
        anchors.bottomMargin: parent.height * 0.045
        anchors.horizontalCenter: parent.horizontalCenter
        spacing: 7 * root.u
        NumberAnimation on opacity {
            from: 0; to: 1; duration: 600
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
            spacing: 14 * root.u
            Repeater {
                model: root.users
                delegate: Item {
                    id: userItem
                    required property int index
                    required property string name
                    required property string realName
                    width: 33 * root.u; height: 33 * root.u
                    readonly property bool selected:
                        root.userName === name
                    function select() {
                        root.userName = name
                        root.displayName = realName !== "" ? realName : name
                        password.text = ""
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
                        border.width: userItem.selected ? 2 : 0
                        border.color: Qt.rgba(1, 1, 1, 0.85)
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
                    MouseArea {
                        anchors.fill: parent
                        onClicked: userItem.select()
                    }
                }
            }
        }

        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: root.displayName
            font.family: "Inter"
            font.pixelSize: 13 * root.u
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
            width: 152 * root.u; height: 26 * root.u
            radius: height / 2
            color: Qt.rgba(0.07, 0.07, 0.13, 0.42)
            border.width: 1
            border.color: Qt.rgba(1, 1, 1, 0.28)
            Text {
                anchors.centerIn: parent
                visible: password.text === ""
                text: qsTr("Enter Password")
                font.family: "Inter"
                font.pixelSize: 12 * root.u
                color: Qt.rgba(0.88, 0.86, 0.96, 0.72)
            }
            TextInput {
                id: password
                anchors.fill: parent
                anchors.leftMargin: 14 * root.u
                anchors.rightMargin: 14 * root.u
                verticalAlignment: TextInput.AlignVCenter
                horizontalAlignment: TextInput.AlignHCenter
                echoMode: TextInput.Password
                passwordCharacter: "•"
                font.family: "Inter"
                font.pixelSize: 13 * root.u
                color: "white"
                enabled: !root.busy
                focus: true
                onAccepted: root.submit()
                Component.onCompleted: forceActiveFocus()
            }
            MouseArea {
                anchors.fill: parent
                onClicked: password.forceActiveFocus()
            }
        }
    }

    Component.onCompleted: password.forceActiveFocus()
}
