pragma ComponentBehavior: Bound
import QtQuick
// Shared toolbar tooltip (video-study 29 P1: icon-only controls
// had labels for Accessible only, nothing on hover). Frosted
// menu-material pill with a small tail toward the anchor, shown
// after Theme.tooltipDelayMs of steady hover, static (no glide --
// glide is Dock grammar, toolbar tooltips just appear).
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
        if (root._wanted)
            delayTimer.restart()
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

    Rectangle {
        id: pill
        anchors.horizontalCenter: parent.horizontalCenter
        y: root.above ? -height - 10 : parent.height + 10
        width: label.implicitWidth + 16
        height: 24
        radius: 8
        color: Theme.menuGlass
        border.color: Theme.hairline
        border.width: 1
        opacity: root._visible ? 1 : 0
        Behavior on opacity {
            NumberAnimation {
                duration: Theme.reduceMotion
                          ? Theme.reduceMotionFadeMs : 120
            }
        }
        Text {
            id: label
            anchors.centerIn: parent
            text: root.text
            color: Theme.text
            font.family: Theme.font
            font.pixelSize: Theme.callout
        }
        // Tail: rotated square in the same material, pointing down
        // at the anchor control.
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: root.above ? parent.height - 5 : -3
            width: 8; height: 8
            rotation: 45
            radius: 1
            color: Theme.menuGlass
            border.color: Theme.hairline
            border.width: 1
            z: -1
        }
    }
}
