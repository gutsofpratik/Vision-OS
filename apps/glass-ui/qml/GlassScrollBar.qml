import QtQuick
// Overlay scrollbar for app lists (video-study 29 P1-15: the shell
// had one, apps had none -- scrollable Files/Settings/Store
// content showed no thumb at all). Thin thumb, invisible track,
// widens on hover, auto-hides per `mode`:
//   "automatic" (default): while scrolling or hovering the track
//   "scrolling": only while the target moves
//   "always": whenever content overflows
//   GlassScrollBar { target: flick; anchors.right: parent.right
//                    anchors.top: parent.top; anchors.bottom: parent.bottom }
Item {
    id: bar
    property Flickable target: null
    property string mode: "automatic"
    width: 12
    readonly property bool scrollable: bar.target !== null
        && bar.target.contentHeight > bar.target.height + 1
    readonly property bool _moving: bar.target !== null
        && (bar.target.moving || bar.target.flicking)
    readonly property bool _shown: bar.scrollable
        && (bar.mode === "always" || bar._moving
            || bar._recentlyScrolled
            || barArea.containsMouse || barArea.pressed
            || (bar.mode !== "scrolling" && bar._hovering))
    property bool _hovering: false
    // Settings panes scroll by setting contentY directly from a
    // WheelHandler (interactive:false), which never sets
    // moving/flicking -- keying visibility off those alone meant
    // the thumb never appeared there and, with visible bound to
    // opacity, its MouseArea could never be hovered either:
    // scrollbar drag was unreachable. Show on any contentY
    // change, and stay visible (opacity 0) while scrollable so
    // the track hover/drag area is always live.
    property bool _recentlyScrolled: false
    Connections {
        target: bar.target
        function onContentYChanged() {
            if (!bar.scrollable) return
            bar._recentlyScrolled = true
            hideTimer.restart()
        }
    }
    Timer { id: hideTimer; interval: 1200
            onTriggered: bar._recentlyScrolled = false }
    opacity: bar._shown ? 1 : 0
    visible: bar.scrollable
    Behavior on opacity {
        NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.fadeMs
        }
    }
    readonly property real _maxY: bar.target
        ? Math.max(0, bar.target.contentHeight - bar.target.height) : 0
    function _clampY(y) { return Math.max(0, Math.min(bar._maxY, y)) }
    Accessible.role: Accessible.ScrollBar
    Accessible.name: qsTr("Scroll bar")
    Accessible.ignored: !bar.scrollable
    Accessible.description: bar.scrollable && bar._maxY > 0
        ? qsTr("%1 percent scrolled")
              .arg(Math.round(100 * bar.target.contentY / bar._maxY))
        : ""
    Accessible.onIncreaseAction: if (bar.target)
        bar.target.contentY = bar._clampY(
            bar.target.contentY + bar.target.height * 0.9)
    Accessible.onDecreaseAction: if (bar.target)
        bar.target.contentY = bar._clampY(
            bar.target.contentY - bar.target.height * 0.9)

    Rectangle {
        id: thumb
        anchors.horizontalCenter: parent.horizontalCenter
        width: barArea.containsMouse || barArea.pressed ? 9 : 7 // video f-0232 thumb ~7px solid
        Behavior on width {
            NumberAnimation {
                duration: Theme.reduceMotion ? 0 : Theme.fadeMs
            }
        }
        radius: width / 2
        color: Qt.rgba(Theme.text.r, Theme.text.g, Theme.text.b, 0.42)
        height: bar.target
            ? Math.max(36, bar.height * bar.target.height
                       / Math.max(1, bar.target.contentHeight))
            : 36
        y: bar._maxY > 0
           ? (bar.height - height) * bar.target.contentY / bar._maxY
           : 0
    }
    MouseArea {
        id: barArea
        anchors.fill: parent
        hoverEnabled: true
        cursorShape: Qt.ArrowCursor
        property real _dragOffset: -1
        onEntered: bar._hovering = true
        onExited: bar._hovering = false
        onPressed: mouse => {
            if (!bar.target)
                return
            if (mouse.y >= thumb.y && mouse.y <= thumb.y + thumb.height) {
                _dragOffset = mouse.y - thumb.y
            } else {
                // Track click pages toward the click (mac default).
                _dragOffset = -1
                bar.target.contentY = bar._clampY(
                    bar.target.contentY
                    + (mouse.y < thumb.y ? -1 : 1)
                      * bar.target.height * 0.9)
            }
        }
        onPositionChanged: mouse => {
            if (!pressed || _dragOffset < 0 || !bar.target
                    || bar.height <= thumb.height)
                return
            const frac = (mouse.y - _dragOffset)
                         / (bar.height - thumb.height)
            bar.target.contentY = bar._clampY(frac * bar._maxY)
        }
        onReleased: _dragOffset = -1
        onCanceled: _dragOffset = -1
    }
}
