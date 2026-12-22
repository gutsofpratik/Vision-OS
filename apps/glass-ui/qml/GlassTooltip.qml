import QtQuick
// Shared toolbar tooltip (video-study 29 P1: icon-only controls
// had labels for Accessible only, nothing on hover). macOS help
// tag grammar (pattern studied in rask-project/rask HelpTag, MIT):
// plain rounded tag, NO tail/beak, 11px label, +16/+8 padding,
// shown after Theme.tooltipDelayMs of steady hover, static (no
// glide -- glide is Dock grammar, toolbar tooltips just appear).
// Usage: GlassTooltip { text: "Search"; shown: area.containsMouse }
// Anchors itself centred above its parent; parent must not clip.
Item {
    id: root
    property string text: ""
    property bool shown: false
    property int delayMs: Theme.tooltipDelayMs
    property bool above: true // false: pill below anchor (top bars)
    readonly property bool _wanted: root.shown && root.text.length > 0
    property bool _visible: false
    on_WantedChanged: {
        if (root._wanted) { if (root.delayMs === 0) root._visible = true; else delayTimer.restart() }
        else {
            delayTimer.stop()
            root._visible = false
        }
    }
    Timer {
        id: delayTimer
        interval: root.delayMs
        onTriggered: if (root._wanted) root._visible = true
    }
    anchors.fill: parent
    z: 30000
    visible: root._visible || pill.opacity > 0.01

    // Contact shadow (batch80): the pill fill is ~the content
    // surface in both appearances (light 251 on 255, dark 40 on
    // 38, study-wallpaper harness), so hairline-only read flat
    // pasted-on -- every other floating surface (popover, menu,
    // dialog, sheet) casts Theme.shadowSoft. Same recipe, sized
    // to the pill at the contact offset; fades with the pill.
    Rectangle {
        x: pill.x; y: pill.y + Theme.shadowContactY
        width: pill.width; height: pill.height; radius: pill.radius
        color: Theme.shadowSoft
        opacity: pill.opacity * Theme.shadowContactOpacity
    }
    Rectangle {
        id: pill
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.above ? -height - 10 : parent.height + 10
        width: Math.min(label.implicitWidth, 480) + 16
        height: label.implicitHeight + 8
        radius: 6
        color: Theme.menuGlass
        border.color: Theme.hairline
        border.width: 1
        opacity: root._visible ? 1 : 0
        Behavior on opacity {
            NumberAnimation {
                duration: Theme.reduceMotion
                          ? Theme.reduceMotionFadeMs : 60
            }
        }
        Text {
            id: label
            anchors.centerIn: parent
            text: root.text
            color: Theme.text
            font.family: Theme.font
            font.pixelSize: 11
            elide: Text.ElideMiddle
            width: Math.min(implicitWidth, 480)
        }
    }
}
