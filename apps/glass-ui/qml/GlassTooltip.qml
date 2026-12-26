import QtQuick
import QtQuick.Window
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
    // batch1052 F9: shift the pill inside the window instead
    // of clipping at the edge (toggle centre ~x97, long
    // localised labels). Recomputed when shown / resized.
    function _place() {
        var desired = root.width / 2 - pill.width / 2
        var gx = root.mapToItem(null, 0, 0).x
        var winW = root.Window.window ? root.Window.window.width : 0
        var lo = 8 - gx
        var hi = winW > 0 ? winW - 8 - gx - pill.width : desired
        pill.x = Math.max(lo, Math.min(desired, Math.max(lo, hi)))
    }
    on_VisibleChanged: if (root._visible) root._place()
    visible: root._visible || pill.opacity > 0.01

    // No tooltip shadow (Pratik Dec 24): hairline pill only.
    Rectangle {
        id: pill
        onWidthChanged: root._place()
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
        // batch866: tooltip text can be app-controlled
        // (tray item Title in the menu bar) -- PlainText,
        // never AutoText markup/img fetch on hover.
        Text {
            textFormat: Text.PlainText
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
