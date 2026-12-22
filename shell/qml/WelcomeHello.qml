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
// trap, never a half-done state. Click background or any
// key skips. Reduce Motion: static hello, no cycling.
Window {
    id: win
    objectName: "welcome"
    color: "#0d0d0f"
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
        color: Theme.light ? Qt.rgba(1, 1, 1, 0.18)
                           : Qt.rgba(0, 0, 0, 0.34)
    }
    MouseArea {
        anchors.fill: parent
        onClicked: win.finish()
    }
    Column {
        anchors.centerIn: parent
        spacing: 22
        GlassUI.VisionLogo {
            id: logo
            width: 132; height: 132
            anchors.horizontalCenter: parent.horizontalCenter
            dark: !Theme.light
            reveal: win.reduceMotion ? 1 : 0
            NumberAnimation on reveal {
                from: 0; to: 1; duration: 1400
                easing.type: Easing.OutQuint
                running: !win.reduceMotion
            }
        }
        Item {
            width: Math.min(win.width - 80, 720); height: 92
            anchors.horizontalCenter: parent.horizontalCenter
            Text {
                id: helloText
                anchors.centerIn: parent
                text: "नमस्ते"
                color: Theme.light ? "#1d1d1f" : "white"
                font.family: Theme.font
                font.pixelSize: 76
                font.weight: Font.Bold
                opacity: 1
                scale: 1
                Accessible.role: Accessible.StaticText
                Accessible.name: qsTr("Hello")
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
                label: qsTr("Light")
                primary: Theme.light
                floating: true
                onClicked: win.pickAppearance(true)
            }
            PillButton {
                label: qsTr("Dark")
                primary: !Theme.light
                floating: true
                onClicked: win.pickAppearance(false)
            }
        }
        PillButton {
            anchors.horizontalCenter: parent.horizontalCenter
            label: qsTr("Get Started")
            primary: true
            floating: true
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
            if (event.key === Qt.Key_Escape
                    || event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter
                    || event.key === Qt.Key_Space)
                win.finish()
            event.accepted = true
        }
    }
    Component.onCompleted: win.requestActivate()
}
