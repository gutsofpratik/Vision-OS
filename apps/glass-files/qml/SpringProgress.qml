pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
// Spring-loading countdown: a 3px accent bar along the foot of
// the hovered folder filling over the spring delay, so the
// coming open is visible before it happens (same informational
// bar as the shell dwell pause; not decorative motion, so it
// runs under Reduce Motion too). Inactive = empty, instantly.
Item {
    id: root
    property bool active: false
    property int delayMs: 700
    height: 3
    property real fraction: root.active ? 1 : 0
    Behavior on fraction {
        NumberAnimation {
            duration: root.active ? root.delayMs : 0
            easing.type: Easing.Linear } }
    Rectangle { anchors.left: parent.left
                anchors.bottom: parent.bottom
                height: parent.height; radius: 1.5
                width: parent.width * root.fraction
                color: Theme.accentText
                visible: root.fraction > 0 }
}
