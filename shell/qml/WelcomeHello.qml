// qmllint disable unqualified
import QtQuick
import QtQuick.Window
import GlassShell
import GlassUI as GlassUI
// First-run hello (Pratik Dec 21 2026: "vision ka logo
// first time user ke liye hello wala animation"). Shown
// once per installed user, over the desktop, after first
// login: study wallpaper, hello cycling languages (नमस्ते
// first-class), Vision logo reveal, Light/Dark appearance
// pick (existing Theme/shared store only), Get Started.
// Marker ~/.local/state/glass/welcome-done is written only
// on finish (ShellPrefs.markWelcomeDone), so a shell crash
// mid-hello simply shows it again next login -- never a
// trap, never a half-done state. Click background proper
// (not the content column), Esc, or Space/Return with no
// pill focused skips; Tab always cycles Light/Dark/Get
// Started (batch542: first run is before the user could
// enable Keyboard navigation, so the pills are tabbable
// here regardless of that setting -- mac Setup Assistant
// grammar). Reduce Motion: static hello, no cycling.
Window {
    id: win
    objectName: "welcome"
    // batch542 F9: a broken/empty wallpaper source in Light
    // stranded dark hello text on a near-black window.
    color: Theme.light ? "#f5f5f7" : "#0d0d0f"
    property bool entered: false
    visible: entered
    flags: Qt.FramelessWindowHint
    property bool finished: false
    readonly property bool reduceMotion: Theme.reduceMotion
    property string wpSource: ShellPrefs.wallpaperSource(
        false, Theme.light, ShellPrefs.getString("qa/wallpaper-dir", ""))
    function finish() {
        if (win.finished) return
        win.finished = true
        ShellPrefs.markWelcomeDone()
        win.close()
    }
    // batch542 F2: Reduce Motion switched on mid-fade stopped
    // helloCycle between its ParallelAnimations, stranding the
    // hello half-invisible forever. Snap to the static state.
    onReduceMotionChanged: if (win.reduceMotion) {
        helloText.opacity = 1
        helloText.scale = 1
        logo.reveal = 1
    }
    // batch542 F4: the fixed ~395px column pushed Get Started
    // off-screen on small/scaled displays. Scale the whole
    // column to fit; mouse areas scale with the transform.
    readonly property real fitScale: {
        if (content.implicitHeight <= 0 || content.implicitWidth <= 0
                || win.width <= 0 || win.height <= 0)
            return 1
        return Math.max(0.15, Math.min(1,
            (win.height - 16) / content.implicitHeight,
            (win.width - 16) / content.implicitWidth))
    }
    // batch542 F6: visual (scaled) content bounds, so a stray
    // click on the logo/hello/pills area is not a background
    // click that permanently writes welcome-done.
    function insideContent(x, y) {
        var hw = content.width * win.fitScale / 2
        var hh = content.height * win.fitScale / 2
        return Math.abs(x - win.width / 2) <= hw
            && Math.abs(y - win.height / 2) <= hh
    }
    function pickAppearance(light) {
        ShellPrefs.setAppearanceLight(light)
        Theme.light = light
        win.wpSource = ShellPrefs.wallpaperSource(
            false, light, ShellPrefs.getString("qa/wallpaper-dir", ""))
    }
    Image {
        anchors.fill: parent
        source: win.wpSource
        fillMode: Image.PreserveAspectCrop
        asynchronous: true
    }
    Rectangle {
        anchors.fill: parent
        // batch542 F7 material law: Clear veil as before,
        // Tinted firms via Theme.tintT (milky white only
        // light+Tinted, dark+Tinted is charcoal, never
        // white), Reduce Transparency / Increase Contrast
        // go near-solid like every other glass surface.
        color: (Theme.reduceTransparency || Theme.increaseContrast)
               ? (Theme.light ? Qt.rgba(1, 1, 1, 0.97)
                              : Qt.rgba(0.05, 0.05, 0.06, 0.97))
               : Theme.light
                 ? Qt.rgba(1, 1, 1, 0.18 + 0.60 * Theme.tintT)
                 : Qt.rgba(0.05, 0.05, 0.06,
                           0.34 + 0.44 * Theme.tintT)
    }
    MouseArea {
        anchors.fill: parent
        // batch542 F6: finish only when press AND release are
        // both on background proper -- a press on background
        // dragged onto Get Started, or a click on the hello/
        // logo, must not permanently skip the appearance pick.
        property real pressX: -1
        property real pressY: -1
        onPressed: (mouse) => { pressX = mouse.x; pressY = mouse.y }
        onClicked: (mouse) => {
            if (!win.insideContent(pressX, pressY)
                    && !win.insideContent(mouse.x, mouse.y))
                win.finish()
        }
    }
    Column {
        id: content
        anchors.centerIn: parent
        spacing: 22
        transform: Scale {
            origin.x: content.width / 2
            origin.y: content.height / 2
            xScale: win.fitScale
            yScale: win.fitScale
        }
        // Esc finishes even while a pill holds keyboard focus
        // (unhandled keys propagate up from the focused pill).
        Keys.onEscapePressed: win.finish()
        GlassUI.VisionLogo {
            id: logo
            width: 132; height: 132
            anchors.horizontalCenter: parent.horizontalCenter
            dark: !Theme.light
            NumberAnimation on reveal {
                id: logoRevealAnim
                from: 0; to: 1; duration: 1400
                easing.type: Easing.OutQuint
                // batch542 F3: never run unseen -- the async
                // loader / lock delay ate the reveal (and the
                // first hello word) before entered. Paused, not
                // stopped, so a hide/show resumes mid-reveal.
                running: !win.reduceMotion
                paused: logoRevealAnim.running
                        && (!win.entered || !win.visible)
            }
        }
        Item {
            width: Math.min(win.width - 80, 720); height: 92
            anchors.horizontalCenter: parent.horizontalCenter
            Text {
                id: helloText
                anchors.centerIn: parent
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                // batch542 F8: plain text only, bounded width
                // with shrink/elide -- markup was interpreted
                // and a long word overflowed both sides.
                textFormat: Text.PlainText
                elide: Text.ElideRight
                fontSizeMode: Text.HorizontalFit
                minimumPixelSize: 24
                text: "नमस्ते"
                color: Theme.light ? "#1d1d1f" : "white"
                font.family: Theme.font
                font.pixelSize: 76
                font.weight: Font.Bold
                opacity: 1
                scale: 1
                Accessible.role: Accessible.StaticText
                // batch542 F5: AT hears the actual word shown.
                Accessible.name: helloText.text
            }
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: qsTr("Welcome to Vision")
            color: Theme.light ? Qt.rgba(0, 0, 0, 0.72)
                               : Qt.rgba(1, 1, 1, 0.85)
            font.family: Theme.font
            font.pixelSize: 19
            font.weight: Font.DemiBold
        }
        Row {
            anchors.horizontalCenter: parent.horizontalCenter
            spacing: 12
            PillButton {
                id: lightPill
                label: qsTr("Light")
                primary: Theme.light
                floating: true
                activeFocusOnTab: true
                // batch542 F5: selected appearance is not
                // accent-colour-only; expose it to AT.
                Accessible.checkable: true
                Accessible.checked: Theme.light
                onClicked: win.pickAppearance(true)
            }
            PillButton {
                id: darkPill
                label: qsTr("Dark")
                primary: !Theme.light
                floating: true
                activeFocusOnTab: true
                Accessible.checkable: true
                Accessible.checked: !Theme.light
                onClicked: win.pickAppearance(false)
            }
        }
        PillButton {
            id: startPill
            anchors.horizontalCenter: parent.horizontalCenter
            label: qsTr("Get Started")
            primary: true
            floating: true
            activeFocusOnTab: true
            onClicked: win.finish()
        }
    }
    // Hello cycle: fade+scale out, swap word, fade+scale in.
    // Reduce Motion keeps the first word static.
    property var hellos: ["नमस्ते", "Hello", "Hola", "Bonjour",
                          "こんにちは", "Ciao", "Olá", "Hallo"]
    property int helloIndex: 0
    SequentialAnimation {
        id: helloCycle
        running: !win.reduceMotion && !win.finished
        // batch542 F3: paused until entered/visible (see logo).
        paused: helloCycle.running
                && (!win.entered || !win.visible)
        loops: Animation.Infinite
        PauseAnimation { duration: 1500 }
        ParallelAnimation {
            NumberAnimation { target: helloText; property: "opacity"
                              to: 0; duration: 320
                              easing.type: Easing.InQuad }
            NumberAnimation { target: helloText; property: "scale"
                              to: 0.94; duration: 320
                              easing.type: Easing.InQuad }
        }
        ScriptAction { script: {
            // batch542 F8: empty list must not assign undefined
            // (QWARN every cycle, index -2147483648).
            if (!win.hellos || win.hellos.length === 0)
                return
            win.helloIndex = (win.helloIndex + 1) % win.hellos.length
            helloText.text = win.hellos[win.helloIndex]
        } }
        ParallelAnimation {
            NumberAnimation { target: helloText; property: "opacity"
                              to: 1; duration: 420
                              easing.type: Easing.OutQuint }
            NumberAnimation { target: helloText; property: "scale"
                              to: 1; duration: 420
                              easing.type: Easing.OutQuint }
        }
    }
    Item {
        anchors.fill: parent
        focus: true
        Keys.onPressed: (event) => {
            // batch542 F1: this handler used to accept EVERY
            // key, swallowing Tab/Backtab before focus
            // navigation -- keyboard users could never reach
            // the appearance pick. Tab/Backtab now move into
            // the pill cycle; letters/arrows are not accepted
            // (and do not skip); only Esc/Space/Return/Enter
            // with no pill focused finish.
            if (event.key === Qt.Key_Tab) {
                lightPill.forceActiveFocus()
                event.accepted = true
            } else if (event.key === Qt.Key_Backtab) {
                startPill.forceActiveFocus()
                event.accepted = true
            } else if (event.key === Qt.Key_Escape
                    || event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter
                    || event.key === Qt.Key_Space) {
                win.finish()
                event.accepted = true
            } else {
                event.accepted = false
            }
        }
    }
    Component.onCompleted: {
        // Assignment, not a binding: a declarative reveal
        // value cannot combine with the NumberAnimation.
        logo.reveal = win.reduceMotion ? 1 : 0
        win.requestActivate()
    }
}
