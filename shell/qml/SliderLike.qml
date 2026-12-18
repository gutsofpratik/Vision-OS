import QtQuick
import GlassShell
// Reference slider (Control Centre Display/Sound cards): small glyph
// left, thick filled track, oval white knob, large glyph right — all
// inside the caller's card. `value` is the bound backend input; `shown`
// renders, so dragging never breaks the binding. 0% and an unavailable
// backend render an empty track with the knob parked at the start
// (never a fake fill). Callers debounce `moved` (backend calls are
// synchronous CLI runs) and commit immediately on `released`.
// Clicking the small leading glyph emits `leadingClicked` (Sound uses
// it for mute); dragging from it still drags.
Item {
    id: root
    property int value: 50
    property real shown: 50
    property bool enabled: true
    property string icon: ""
    property string iconRight: ""
    property string label: ""
    signal moved(int v)
    signal released(int v)
    signal leadingClicked()
    height: 30
    opacity: root.enabled ? 1.0 : 0.45
    onValueChanged: if (!area.pressed) root.shown = root.clamp(root.value)
    Component.onCompleted: root.shown = root.clamp(root.value)
    function clamp(v) { return Math.max(0, Math.min(100, v)) }
    Accessible.role: Accessible.Slider
    Accessible.name: root.label
    // Full Keyboard Access / Keyboard navigation (Theme, live).
    activeFocusOnTab: root.enabled && Theme.keyboardNavigation
    Keys.onLeftPressed: root.step(-5)
    Keys.onRightPressed: root.step(5)
    Keys.onDownPressed: root.step(-5)
    Keys.onUpPressed: root.step(5)
    function step(d) {
        if (!root.enabled) return
        root.shown = root.clamp(root.shown + d)
        root.moved(root.shown)
        root.released(root.shown)
    }
    SystemIcon { id: smallIcon; visible: root.icon !== ""; name: root.icon
        width: 15; height: 15
        anchors.left: parent.left
        anchors.verticalCenter: parent.verticalCenter
        color: Theme.text }
    SystemIcon { visible: root.iconRight !== ""; name: root.iconRight
        width: 21; height: 21
        anchors.right: parent.right
        anchors.verticalCenter: parent.verticalCenter
        color: Theme.text }
    Item { id: track
        anchors.left: parent.left
        anchors.leftMargin: root.icon !== "" ? 26 : 14
        anchors.right: parent.right
        anchors.rightMargin: root.iconRight !== "" ? 32 : 14
        anchors.verticalCenter: parent.verticalCenter
        height: 30
        Rectangle { id: rail
            anchors.left: parent.left; anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            height: area.pressed ? 8 : 6; radius: height / 2
            Behavior on height { SpringAnimation { spring: Theme.springSnap
                damping: Theme.springDamping; epsilon: 0.05 } }
            color: Theme.light ? Qt.rgba(0, 0, 0, 0.18)
                               : Qt.rgba(1, 1, 1, 0.34)
            Rectangle { id: fill
                width: root.enabled ? parent.width * root.shown / 100 : 0
                height: parent.height; radius: height / 2
                color: Theme.light ? Theme.accent : "white"
                Behavior on width { enabled: !area.pressed
                    SpringAnimation { spring: Theme.springSnap
                    damping: Theme.springDamping; epsilon: 0.1 } } } }
        // Oval white knob riding the fill end, clamped inside the track.
        Rectangle { id: knob
            width: 27; height: 19; radius: 9.5
            anchors.verticalCenter: parent.verticalCenter
            x: Math.max(0, Math.min(track.width - width,
                (root.enabled ? track.width * root.shown / 100 : 0)
                - width / 2))
            color: "white"
            scale: area.pressed ? 1.14 : 1.0
            Behavior on scale { SpringAnimation { spring: Theme.springSnap
                damping: Theme.springDamping; epsilon: 0.002 } }
            border.color: root.activeFocus ? Theme.focusRing : Theme.hairline
            border.width: root.activeFocus ? 2 : 1
            Behavior on x { enabled: !area.pressed
                SpringAnimation { spring: Theme.springSnap
                damping: Theme.springDamping; epsilon: 0.1 } } }
    }
    MouseArea { id: area; anchors.fill: parent; enabled: root.enabled
        property real pressX: 0
        function apply(x) {
            var t = (x - track.x) / track.width
            root.shown = root.clamp(100 * t)
            root.moved(Math.round(root.shown))
        }
        onPressed: e => { root.forceActiveFocus(); area.pressX = e.x
                          if (e.x >= track.x - 8) apply(e.x) }
        onPositionChanged: e => { if (pressed && e.x >= track.x - 8)
                                      apply(e.x) }
        onReleased: e => {
            // A tap (no drag) on the small glyph is its own action.
            if (root.icon !== "" && e.x < track.x - 8
                    && Math.abs(e.x - area.pressX) < 6)
                root.leadingClicked()
            else
                root.released(Math.round(root.shown)) } }
}
