pragma ComponentBehavior: Bound
import QtQuick
import GlassShell
// Overlay scroll bar for shell lists (Settings > Appearance >
// Show scroll bars / Click in the scroll bar to, via Theme).
// Automatic: visible while scrolling or hovering the track.
// When scrolling: only while the list is moving. Always: whenever
// the content overflows. Track click pages, or jumps to the spot
// clicked, per Theme.scrollBarClick. Dragging the thumb scrubs.
Item {
    id: bar
    property Flickable target: null
    width: 12
    readonly property bool scrollable: bar.target !== null
        && bar.target.contentHeight > bar.target.height + 1
    readonly property bool moving: bar.target !== null
        && (bar.target.moving || bar.target.flicking)
    readonly property bool shown: bar.scrollable
        && (Theme.scrollBars === "Always" || bar.moving
            || barArea.containsMouse || barArea.pressed
            || (Theme.scrollBars !== "When scrolling"
                && bar.hovering))
    property bool hovering: false
    opacity: bar.shown ? 1 : 0
    visible: opacity > 0.01
    Behavior on opacity { NumberAnimation {
        duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
    // Assistive-tech route: the bar takes no Tab focus (the list
    // owns keyboard scrolling), but a screen reader can page the
    // same target the track click pages, and hear how far through
    // the content it is. Ignored entirely when nothing overflows,
    // so a non-scrollable list announces no phantom bar.
    Accessible.role: Accessible.ScrollBar
    Accessible.name: qsTr("Scroll bar")
    Accessible.ignored: !bar.scrollable
    Accessible.description: bar.scrollable
        ? qsTr("%1 percent scrolled").arg(Math.round(
              100 * bar.target.contentY
              / Math.max(1, bar.target.contentHeight
                            - bar.target.height)))
        : ""
    Accessible.onIncreaseAction: if (bar.target)
        bar.target.contentY = bar.clampY(
            bar.target.contentY + bar.target.height * 0.9)
    Accessible.onDecreaseAction: if (bar.target)
        bar.target.contentY = bar.clampY(
            bar.target.contentY - bar.target.height * 0.9)
    function clampY(y) {
        if (!bar.target) return 0
        return Math.max(0, Math.min(
            bar.target.contentHeight - bar.target.height, y))
    }
    Rectangle {
        id: thumb
        anchors.horizontalCenter: parent.horizontalCenter
        width: barArea.containsMouse || barArea.pressed ? 8 : 5
        Behavior on width { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
        radius: width / 2
        color: Theme.muted
        opacity: Theme.ghostOpacity
        height: bar.target
            ? Math.max(36, bar.height * bar.target.height
                       / Math.max(1, bar.target.contentHeight)) : 36
        y: bar.target && bar.target.contentHeight > bar.target.height
            ? (bar.height - height) * bar.target.contentY
              / (bar.target.contentHeight - bar.target.height) : 0
    }
    MouseArea {
        id: barArea
        anchors.fill: parent
        hoverEnabled: true
        property real dragOffset: -1
        onEntered: bar.hovering = true
        onExited: bar.hovering = false
        onPressed: mouse => {
            if (!bar.target) return
            if (mouse.y >= thumb.y && mouse.y <= thumb.y + thumb.height) {
                dragOffset = mouse.y - thumb.y
            } else if (Theme.scrollBarClick
                       === "Jump to the spot that's clicked") {
                var frac = bar.height > thumb.height
                    ? (mouse.y - thumb.height / 2)
                      / (bar.height - thumb.height) : 0
                bar.target.contentY = bar.clampY(
                    frac * (bar.target.contentHeight
                            - bar.target.height))
                dragOffset = thumb.height / 2
            } else {
                var page = bar.target.height * 0.9
                bar.target.contentY = bar.clampY(
                    bar.target.contentY
                    + (mouse.y < thumb.y ? -page : page))
                dragOffset = -1
            }
        }
        onPositionChanged: mouse => {
            if (!pressed || dragOffset < 0 || !bar.target) return
            var frac = bar.height > thumb.height
                ? (mouse.y - dragOffset) / (bar.height - thumb.height)
                : 0
            bar.target.contentY = bar.clampY(
                frac * (bar.target.contentHeight - bar.target.height))
        }
        onReleased: dragOffset = -1
    }
}
