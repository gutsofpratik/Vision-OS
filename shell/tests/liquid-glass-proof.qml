// Liquid Glass screenshot proof harness (shell/tests).
//
// Renders the REAL GlassPanel + Theme tokens + NotificationCard
// (imported as GlassShell from the current shell/qml sources by
// run-liquid-glass-proof.sh) over a deliberately saturated backdrop,
// so translucency, sheen, specular edge, hairline and shadow are
// visible -- or, under Reduce Transparency, visibly absent/opaque.
// Dock plate, menu bar, Control Centre, Search, Launcher, Widgets
// and Lock are labelled lookalikes built from the same GlassPanel /
// Theme tokens: the real surfaces are layer-shell Windows bound to
// backends (System/FocusedApp/AppsModel) and cannot be instantiated
// in a proof scene. This proves the material, not compositor
// refraction, layer-shell placement, or frame pacing.
//
// Theme is a singleton, so dark / light / Reduce Transparency cannot
// coexist in one scene: the runner invokes this file once per
// variant and each run grabs one PNG.
//
//   qml -I <import-root> liquid-glass-proof.qml -- \
//       --variant=dark|light|reduce-transparency --out=/path/out.png
import QtQuick
import QtQuick.Window
import GlassShell

Window {
    id: root
    width: 1440
    height: 960
    visible: true
    color: "#101018"
    title: "Liquid Glass proof"

    property string variant: "dark"
    property string outPath: ""
    readonly property string variantLabel:
        variant === "light" ? "Light"
        : variant === "reduce-transparency"
          ? "Reduce Transparency (dark base)" : "Dark"

    Component.onCompleted: {
        var args = Qt.application.arguments
        for (var i = 0; i < args.length; ++i) {
            if (args[i].indexOf("--variant=") === 0)
                root.variant = args[i].substring(10)
            else if (args[i].indexOf("--out=") === 0)
                root.outPath = args[i].substring(6)
        }
        Theme.light = root.variant === "light"
        Theme.reduceTransparency =
            root.variant === "reduce-transparency"
        Theme.reduceMotion = true
        Theme.dwellControl = false
        Theme.keyboardNavigation = false
        Theme.captionStyle = "Default"
        Theme.tintWithWallpaper = false
        if (root.outPath === "") {
            console.error("liquid-glass-proof: missing --out=/path.png")
            Qt.exit(2)
            return
        }
        grabTimer.start()
    }

    Timer {
        id: grabTimer
        interval: 700 // bindings, Canvas icons and layout settle
        onTriggered: {
            var result = root.contentItem.grabToImage(
                        Qt.size(root.width, root.height))
            result.ready.connect(function() {
                if (result.saveToFile(root.outPath)) {
                    console.log("liquid-glass-proof: saved "
                                + root.variant + " -> " + root.outPath)
                    Qt.exit(0)
                } else {
                    console.error("liquid-glass-proof: save failed: "
                                  + root.outPath)
                    Qt.exit(2)
                }
            })
        }
    }

    // ---- small building blocks (Theme tokens only) ----
    component T: Text {
        font.family: Theme.font
        font.pixelSize: Theme.fontSize
        color: Theme.text
    }
    component SectionLabel: T {
        font.pixelSize: Theme.caption
        font.bold: true
        color: Theme.muted
    }
    component IconTile: Rectangle {
        id: tileRoot
        property string label: ""
        property color c1: "#0a84ff"
        property color c2: "#5e5ce6"
        width: 52; height: 52; radius: 13
        gradient: Gradient {
            GradientStop { position: 0; color: tileRoot.c1 }
            GradientStop { position: 1; color: tileRoot.c2 }
        }
        border.width: 1
        border.color: Qt.rgba(1, 1, 1, 0.35)
        T {
            anchors.centerIn: parent
            text: parent.label
            color: "white"
            font.pixelSize: Theme.title2
            font.bold: true
        }
    }
    component ResultRow: Rectangle {
        property string label: ""
        property string detail: ""
        property color c1: "#0a84ff"
        property bool selected: false
        width: parent ? parent.width : 380
        height: 40; radius: Theme.radiusRow
        color: selected ? Theme.selection : "transparent"
        IconTile {
            x: 6; anchors.verticalCenter: parent.verticalCenter
            width: 28; height: 28; radius: 8
            c1: parent.c1; c2: parent.c1
            label: parent.label.charAt(0)
        }
        T {
            x: 44; y: 5; text: parent.label
            font.bold: parent.selected
        }
        T {
            x: 44; y: 21; text: parent.detail
            font.pixelSize: Theme.caption; color: Theme.muted
        }
    }
    component ToggleLook: Rectangle {
        property string label: ""
        property string state: ""
        property bool on: false
        width: 188; height: 64; radius: Theme.cardRadius
        color: Theme.card
        border.width: 1; border.color: Theme.hairline
        Rectangle {
            x: 12; anchors.verticalCenter: parent.verticalCenter
            width: 36; height: 36; radius: 18
            color: parent.on ? Theme.accent : Theme.off
            T {
                anchors.centerIn: parent
                text: parent.parent.label.charAt(0)
                color: "white"; font.bold: true
            }
        }
        T { x: 58; y: 13; text: parent.label; font.bold: true }
        T {
            x: 58; y: 33; text: parent.state
            font.pixelSize: Theme.subhead; color: Theme.muted
        }
    }
    component SliderLook: Item {
        id: sliderRoot
        property string label: ""
        property real value: 0.6
        width: parent ? parent.width : 380
        height: 34
        T { text: sliderRoot.label; font.pixelSize: Theme.subhead }
        Rectangle {
            y: 20; width: parent.width; height: 6; radius: 3
            color: Theme.off
            Rectangle {
                width: parent.width * sliderRoot.value
                height: parent.height; radius: 3
                color: Theme.accent
            }
            Rectangle {
                x: parent.width * sliderRoot.value - 9
                anchors.verticalCenter: parent.verticalCenter
                width: 18; height: 18; radius: 9
                color: "white"
                border.width: 1; border.color: Theme.hairline
            }
        }
    }

    // ---- saturated backdrop: every surface sits over colour ----
    Rectangle {
        anchors.fill: parent
        gradient: Gradient {
            orientation: Gradient.Horizontal
            GradientStop { position: 0.0; color: "#ff2d92" }
            GradientStop { position: 0.28; color: "#ff9500" }
            GradientStop { position: 0.52; color: "#ffd60a" }
            GradientStop { position: 0.74; color: "#00c7be" }
            GradientStop { position: 1.0; color: "#0a84ff" }
        }
    }
    Repeater {
        model: [
            { x: -120, y: 120, s: 420, c: "#bf5af2" },
            { x: 360, y: -160, s: 460, c: "#ff375f" },
            { x: 820, y: 90, s: 380, c: "#64d2ff" },
            { x: 1180, y: 430, s: 480, c: "#30d158" },
            { x: 120, y: 640, s: 440, c: "#0a84ff" },
            { x: 620, y: 700, s: 420, c: "#ff9f0a" }
        ]
        Rectangle {
            required property var modelData
            x: modelData.x; y: modelData.y
            width: modelData.s; height: modelData.s
            radius: modelData.s / 2
            color: modelData.c; opacity: 0.55
        }
    }
    // Diagonal stripes so blur/translucency steps are unmissable.
    Repeater {
        model: 24
        Rectangle {
            required property int index
            x: index * 72 - 240; y: -320
            width: 26; height: 1700
            rotation: 24
            color: index % 2 ? "#000000" : "#ffffff"
            opacity: 0.10
        }
    }

    // ---- menu-bar-like strip (Theme.chrome, hairline foot) ----
    Rectangle {
        width: parent.width; height: 34
        color: Theme.chrome
        Rectangle {
            anchors.bottom: parent.bottom
            width: parent.width; height: 1
            color: Theme.hairline
        }
        Row {
            x: 16; anchors.verticalCenter: parent.verticalCenter
            spacing: 18
            T { text: "Vision"; font.bold: true }
            T { text: "Finder"; font.bold: true }
            T { text: "File" }
            T { text: "Edit" }
            T { text: "View" }
            T { text: "Window" }
            T { text: "Help" }
        }
        T {
            anchors.right: parent.right; anchors.rightMargin: 16
            anchors.verticalCenter: parent.verticalCenter
            text: "Wi-Fi   100%   Sat 19 Dec  09:41"
        }
    }

    // ---- variant title ----
    T {
        x: 24; y: 48
        text: "Liquid Glass — " + root.variantLabel
        font.pixelSize: Theme.largeTitle; font.bold: true
        color: "white"
        style: Text.Outline; styleColor: Qt.rgba(0, 0, 0, 0.45)
    }
    T {
        x: 24; y: 82
        text: "Real GlassPanel / Theme / NotificationCard over a saturated backdrop. "
              + "Dock, menu bar, CC, Search, Launcher, Widgets, Lock: labelled lookalikes on the same tokens."
        font.pixelSize: Theme.subhead; color: "white"
        style: Text.Outline; styleColor: Qt.rgba(0, 0, 0, 0.45)
    }

    // ================= left column =================
    GlassPanel {
        x: 24; y: 112; width: 430; height: 150
        Column {
            anchors.fill: parent; anchors.margins: 18; spacing: 8
            SectionLabel { text: "GLASSPANEL (REAL)" }
            T {
                text: "Clear glass, specular top edge"
                font.pixelSize: Theme.title3; font.bold: true
            }
            T {
                width: parent.width; wrapMode: Text.Wrap
                text: "Wallpaper colour reads through the fill; the card below is one glass step lighter, never an opaque slab."
                color: Theme.muted
            }
            Row {
                spacing: 10
                Rectangle {
                    width: 190; height: 34; radius: Theme.cardRadius
                    color: Theme.card
                    border.width: 1; border.color: Theme.hairline
                    T { anchors.centerIn: parent; text: "Inner card" }
                }
                PillButton { label: "Primary"; primary: true }
                PillButton { label: "Pill" }
            }
        }
    }

    GlassPanel {
        x: 24; y: 278; width: 430; height: 196
        Column {
            anchors.fill: parent; anchors.margins: 18; spacing: 8
            SectionLabel { text: "SEARCH (LOOKALIKE)" }
            Rectangle {
                width: parent.width; height: 40; radius: 12
                color: Theme.card
                border.width: 1; border.color: Theme.hairline
                Rectangle {
                    x: 12; anchors.verticalCenter: parent.verticalCenter
                    width: 14; height: 14; radius: 7
                    color: "transparent"
                    border.width: 2; border.color: Theme.muted
                }
                T {
                    x: 38; anchors.verticalCenter: parent.verticalCenter
                    text: "glass"; font.pixelSize: Theme.title3
                }
                T {
                    anchors.right: parent.right; anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    text: "a: apps   f: files   = calc"
                    font.pixelSize: Theme.caption; color: Theme.muted
                }
            }
            ResultRow {
                label: "GlassPanel.qml"; detail: "shell/qml — material"
                c1: "#0a84ff"; selected: true
            }
            ResultRow {
                label: "Theme.qml"; detail: "shell/qml — tokens"
                c1: "#bf5af2"
            }
            ResultRow {
                label: "Control Centre"; detail: "c: controls"
                c1: "#30d158"
            }
        }
    }

    GlassPanel {
        x: 24; y: 490; width: 430; height: 252
        Column {
            anchors.fill: parent; anchors.margins: 18; spacing: 10
            SectionLabel { text: "LAUNCHER (LOOKALIKE)" }
            Grid {
                anchors.horizontalCenter: parent.horizontalCenter
                columns: 4; spacing: 18
                Repeater {
                    model: [
                        { n: "Files", a: "#64d2ff", b: "#0a84ff" },
                        { n: "Photos", a: "#ffd60a", b: "#ff9500" },
                        { n: "Music", a: "#ff375f", b: "#bf5af2" },
                        { n: "Store", a: "#30d158", b: "#00c7be" },
                        { n: "Notes", a: "#ffd60a", b: "#ff9f0a" },
                        { n: "Clock", a: "#48484a", b: "#1c1c1e" },
                        { n: "Weather", a: "#64d2ff", b: "#5e5ce6" },
                        { n: "Settings", a: "#98989d", b: "#48484a" },
                        { n: "Terminal", a: "#30d158", b: "#1c1c1e" },
                        { n: "Text", a: "#ffffff", b: "#98989d" },
                        { n: "Calendar", a: "#ff453a", b: "#ff9500" },
                        { n: "Camera", a: "#48484a", b: "#000000" }
                    ]
                    Column {
                        required property var modelData
                        spacing: 4
                        IconTile {
                            anchors.horizontalCenter: parent.horizontalCenter
                            c1: parent.modelData.a; c2: parent.modelData.b
                            label: parent.modelData.n.charAt(0)
                        }
                        T {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: parent.modelData.n
                            font.pixelSize: Theme.caption
                        }
                    }
                }
            }
        }
    }

    GlassPanel {
        x: 24; y: 758; width: 430; height: 186
        Column {
            anchors.fill: parent; anchors.margins: 18; spacing: 4
            SectionLabel { text: "MENU DROPDOWN (LOOKALIKE)" }
            ResultRow { label: "About This Mac"; detail: ""; c1: "#98989d" }
            ResultRow {
                label: "System Settings..."; detail: "Cmd+,"
                c1: "#48484a"; selected: true
            }
            ResultRow { label: "Sleep"; detail: ""; c1: "#5e5ce6" }
        }
    }

    // ================= middle column =================
    GlassPanel {
        x: 478; y: 112; width: 430; height: 272
        Column {
            anchors.fill: parent; anchors.margins: 18; spacing: 10
            SectionLabel { text: "CONTROL CENTRE (LOOKALIKE)" }
            Grid {
                columns: 2; spacing: 10
                ToggleLook { label: "Wi-Fi"; state: "HomeNet"; on: true }
                ToggleLook { label: "Bluetooth"; state: "On"; on: true }
                ToggleLook { label: "Airplane"; state: "Off"; on: false }
                ToggleLook { label: "Focus"; state: "Do Not Disturb"; on: false }
            }
            SliderLook { label: "Brightness"; value: 0.72 }
            SliderLook { label: "Sound"; value: 0.45 }
        }
    }

    GlassPanel {
        x: 478; y: 400; width: 430; height: 252
        Column {
            anchors.fill: parent; anchors.margins: 18; spacing: 10
            SectionLabel { text: "WIDGETS (LOOKALIKE)" }
            Row {
                spacing: 10
                Rectangle {
                    width: 188; height: 96; radius: Theme.cardRadius
                    color: Theme.card
                    border.width: 1; border.color: Theme.hairline
                    Column {
                        anchors.centerIn: parent; spacing: 2
                        T {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: "09:41"
                            font.pixelSize: Theme.largeTitle; font.bold: true
                        }
                        T {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: "Saturday 19 December"
                            font.pixelSize: Theme.subhead; color: Theme.muted
                        }
                    }
                }
                Rectangle {
                    width: 188; height: 96; radius: Theme.cardRadius
                    color: Theme.card
                    border.width: 1; border.color: Theme.hairline
                    Column {
                        anchors.centerIn: parent; spacing: 2
                        T {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: "72° Sunny"
                            font.pixelSize: Theme.title1; font.bold: true
                        }
                        T {
                            anchors.horizontalCenter: parent.horizontalCenter
                            text: "H 75°  L 61°"
                            font.pixelSize: Theme.subhead; color: Theme.muted
                        }
                    }
                }
            }
            Rectangle {
                width: parent.width; height: 76
                radius: Theme.cardRadius
                color: Theme.card
                border.width: 1; border.color: Theme.hairline
                Grid {
                    anchors.centerIn: parent
                    columns: 7; spacing: 4
                    Repeater {
                        model: 28
                        Rectangle {
                            required property int index
                            width: 30; height: 14; radius: 7
                            color: index === 18 ? Theme.accent : "transparent"
                            T {
                                anchors.centerIn: parent
                                text: index + 1
                                font.pixelSize: Theme.caption
                                color: index === 18 ? "white" : Theme.muted
                            }
                        }
                    }
                }
            }
        }
    }

    // Real notification card (banner mode), demo item labelled as such.
    NotificationCard {
        x: 478; y: 668; width: 430
        bannerMode: true
        item: ({
            app: "Messages (demo)",
            summary: "Liquid Glass proof",
            body: "Real NotificationCard on Theme.glassStrong over the backdrop.",
            time: "now",
            urgency: 1,
            actions: [
                { key: "default", label: "Open" },
                { key: "reply", label: "Reply" }
            ]
        })
    }
    SectionLabel {
        x: 478; y: 648; text: "NOTIFICATIONCARD (REAL)"
        color: "white"
        style: Text.Outline; styleColor: Qt.rgba(0, 0, 0, 0.45)
    }

    GlassPanel {
        x: 478; y: 812; width: 430; height: 124
        Column {
            anchors.fill: parent; anchors.margins: 18; spacing: 8
            SectionLabel { text: "EDGE CLOSE-UP" }
            GlassPanel {
                width: parent.width; height: 56
                radius: Theme.cardRadius
                T {
                    anchors.centerIn: parent
                    text: "Nested panel — rim, sheen, hairline, shadow"
                    font.pixelSize: Theme.subhead
                }
            }
        }
    }

    // ================= right column =================
    GlassPanel {
        x: 932; y: 112; width: 484; height: 330
        Column {
            anchors.fill: parent; anchors.margins: 20; spacing: 8
            SectionLabel { text: "LOCK (LOOKALIKE — NO BRANDING, AS SHIPPED)" }
            T {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "Saturday, 19 December"; color: Theme.muted
                font.pixelSize: Theme.title3
            }
            T {
                anchors.horizontalCenter: parent.horizontalCenter
                text: "09:41"
                font.pixelSize: 56; font.bold: true
            }
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 64; height: 64; radius: 32
                color: Theme.accent
                T {
                    anchors.centerIn: parent; text: "P"
                    color: "white"; font.pixelSize: Theme.largeTitle
                    font.bold: true
                }
            }
            Rectangle {
                anchors.horizontalCenter: parent.horizontalCenter
                width: 240; height: 36; radius: 18
                color: Theme.card
                border.width: 1; border.color: Theme.hairline
                Row {
                    anchors.centerIn: parent; spacing: 10
                    Repeater {
                        model: 6
                        Rectangle {
                            width: 8; height: 8; radius: 4
                            color: Theme.muted
                        }
                    }
                }
            }
            PillButton {
                anchors.horizontalCenter: parent.horizontalCenter
                label: "Unlock"; primary: true
            }
        }
    }

    SectionLabel {
        x: 932; y: 458; text: "DOCK PLATE (LOOKALIKE)"
        color: "white"
        style: Text.Outline; styleColor: Qt.rgba(0, 0, 0, 0.45)
    }
    GlassPanel {
        x: 932; y: 478; width: 484; height: 92
        radius: 28
        Row {
            anchors.centerIn: parent; spacing: 8
            Repeater {
                model: [
                    { a: "#64d2ff", b: "#0a84ff", r: true },
                    { a: "#ff375f", b: "#bf5af2", r: true },
                    { a: "#30d158", b: "#00c7be", r: false },
                    { a: "#ffd60a", b: "#ff9500", r: true },
                    { a: "#98989d", b: "#48484a", r: false },
                    { a: "#ff9f0a", b: "#ff453a", r: false }
                ]
                Column {
                    required property var modelData
                    spacing: 4
                    IconTile {
                        width: 48; height: 48; radius: 12
                        c1: parent.modelData.a; c2: parent.modelData.b
                        label: ""
                    }
                    Rectangle {
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 5; height: 5; radius: 2.5
                        color: Theme.text
                        opacity: parent.modelData.r ? 0.9 : 0
                    }
                }
            }
            Rectangle {
                width: 1; height: 48
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.hairline
            }
            IconTile { width: 48; height: 48; radius: 12
                       c1: "#64d2ff"; c2: "#5e5ce6"; label: "" }
            IconTile { width: 48; height: 48; radius: 12
                       c1: "#e5e5ea"; c2: "#98989d"; label: "" }
        }
    }

    GlassPanel {
        x: 932; y: 586; width: 484; height: 350
        Column {
            anchors.fill: parent; anchors.margins: 18; spacing: 10
            SectionLabel { text: "WHAT TO CHECK" }
            T {
                width: parent.width; wrapMode: Text.Wrap
                text: "Dark / Light: backdrop colour and stripes read through every panel; top specular edge and diagonal sheen present; text stays readable on the brightest art."
            }
            T {
                width: parent.width; wrapMode: Text.Wrap
                text: "Reduce Transparency: panels go near-opaque and flat — no sheen, no specular edge, firmer border. If colour still reads through, the material is not honouring the flag."
                color: Theme.muted
            }
            Row {
                spacing: 10
                Rectangle {
                    width: 140; height: 64; radius: Theme.cardRadius
                    color: Theme.glass
                    border.width: 1; border.color: Theme.hairline
                    T {
                        anchors.centerIn: parent; text: "Theme.glass"
                        font.pixelSize: Theme.subhead
                    }
                }
                Rectangle {
                    width: 140; height: 64; radius: Theme.cardRadius
                    color: Theme.glassStrong
                    border.width: 1; border.color: Theme.hairline
                    T {
                        anchors.centerIn: parent; text: "glassStrong"
                        font.pixelSize: Theme.subhead
                    }
                }
                Rectangle {
                    width: 140; height: 64; radius: Theme.cardRadius
                    color: Theme.chrome
                    border.width: 1; border.color: Theme.hairline
                    T {
                        anchors.centerIn: parent; text: "Theme.chrome"
                        font.pixelSize: Theme.subhead
                    }
                }
            }
            T {
                width: parent.width; wrapMode: Text.Wrap
                text: "Software-rendered offscreen proof of the QML material only — compositor refraction and layer-shell placement are not proven here."
                font.pixelSize: Theme.subhead; color: Theme.muted
            }
        }
    }
}
