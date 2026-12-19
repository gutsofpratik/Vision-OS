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
    // The value an assistive tool announces; an unavailable
    // backend says so instead of reading its parked 0% as real.
    Accessible.description: root.enabled
        ? Math.round(root.shown) + " percent" : "Not available"
    Accessible.onIncreaseAction: root.step(5)
    Accessible.onDecreaseAction: root.step(-5)
    // Full Keyboard Access / Keyboard navigation (Theme, live).
    // macOS slider grammar: arrows step 5, Option+arrow is the
    // fine 1-point step, PageUp/PageDown jump 25, Home/End are
    // the ends of the track.
    activeFocusOnTab: root.enabled && Theme.keyboardNavigation
    Keys.onLeftPressed: event => root.step(
        event.modifiers & Qt.AltModifier ? -1 : -5)
    Keys.onRightPressed: event => root.step(
        event.modifiers & Qt.AltModifier ? 1 : 5)
    Keys.onDownPressed: event => root.step(
        event.modifiers & Qt.AltModifier ? -1 : -5)
    Keys.onUpPressed: event => root.step(
        event.modifiers & Qt.AltModifier ? 1 : 5)
    // No Keys.onPageUp/PageDown/Home/EndPressed handlers in
    // QtQuick (6.4 offscreen-smoke Qt verified): any one made
    // the whole shell fail to load. Generic handler for
    // those four keys only, everything else falls through.
    Keys.onPressed: event => {
        if (event.key === Qt.Key_PageUp) {
            root.step(25); event.accepted = true }
        else if (event.key === Qt.Key_PageDown) {
            root.step(-25); event.accepted = true }
        else if (event.key === Qt.Key_Home) {
            root.setTo(0); event.accepted = true }
        else if (event.key === Qt.Key_End) {
            root.setTo(100); event.accepted = true } }
    // Dwell control (Theme, live): sliders were click/drag/
    // keyboard only. Resting 1.2 s at a point sets the slider to
    // that point through the same moved/released commit as a
    // drag release; resting on the small leading glyph runs its
    // tap action (mute). Moving >8px restarts at the new point,
    // leaving cancels, once per entry, never while pressed (a
    // real drag owns the pointer) or disabled. Only arms when
    // Dwell control is on, so resting to read never moves a
    // slider for anyone else.
    property real dwellProgress: 0
    property bool dwellDone: false
    property real dwellX: 0
    property real dwellY: 0
    NumberAnimation { id: dwellAnim; target: root
        property: "dwellProgress"; from: 0; to: 1; duration: 1200
        onFinished: { root.dwellDone = true
            if (!Theme.dwellControl || !root.enabled
                    || area.pressed) return
            if (root.icon !== "" && root.dwellX < track.x - 8)
                root.leadingClicked()
            else {
                area.apply(root.dwellX)
                root.released(Math.round(root.shown)) } } }
    function dwellStart(x, y) {
        root.dwellX = x; root.dwellY = y
        if (Theme.dwellControl && root.enabled
                && !root.dwellDone && !area.pressed)
            dwellAnim.restart()
    }
    function dwellCancel() {
        dwellAnim.stop(); root.dwellProgress = 0
        root.dwellDone = false
    }
    function step(d) { root.setTo(root.shown + d) }
    function setTo(v) {
        if (!root.enabled) return
        var next = root.clamp(v)
        // Already at the end: no moved/released, so holding an
        // arrow at 100% does not re-run the backend CLI (and
        // replay the volume earcon) on every repeat.
        if (Math.round(next) === Math.round(root.shown)) return
        root.shown = next
        root.moved(Math.round(root.shown))
        root.released(Math.round(root.shown))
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
            Behavior on height { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springSnap
                damping: Theme.springDamping; epsilon: 0.05 } }
            color: Theme.light ? Qt.rgba(0, 0, 0, 0.18)
                               : Qt.rgba(1, 1, 1, 0.34)
            Rectangle { id: fill
                width: root.enabled ? parent.width * root.shown / 100 : 0
                height: parent.height; radius: height / 2
                color: Theme.light ? Theme.accent : "white"
                Behavior on width { enabled: !area.pressed
                    && !Theme.reduceMotion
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
            Behavior on scale { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springSnap
                damping: Theme.springDamping; epsilon: 0.002 } }
            border.color: root.activeFocus ? Theme.focusRing : Theme.hairline
            border.width: root.activeFocus ? 2 : 1
            Behavior on x { enabled: !area.pressed
                && !Theme.reduceMotion
                SpringAnimation { spring: Theme.springSnap
                damping: Theme.springDamping; epsilon: 0.1 } } }
    }
    // Dwell pause filling along the slider foot.
    Rectangle { height: 2; radius: 1; color: Theme.accent
        anchors.left: parent.left; anchors.leftMargin: 14
        anchors.bottom: parent.bottom
        width: (parent.width - 28) * root.dwellProgress
        visible: root.dwellProgress > 0 && !root.dwellDone }
    MouseArea { id: area; anchors.fill: parent; enabled: root.enabled
        hoverEnabled: true
        onEntered: root.dwellStart(mouseX, mouseY)
        onExited: root.dwellCancel()
        property real pressX: 0
        function apply(x) {
            var t = (x - track.x) / track.width
            root.shown = root.clamp(100 * t)
            root.moved(Math.round(root.shown))
        }
        onPressed: e => { root.dwellCancel()
                          root.forceActiveFocus(); area.pressX = e.x
                          if (e.x >= track.x - 8) apply(e.x) }
        onPositionChanged: e => { if (pressed && e.x >= track.x - 8)
                                      apply(e.x)
                                  else if (!pressed
                                      && (Math.abs(e.x - root.dwellX) > 8
                                          || Math.abs(e.y
                                                      - root.dwellY) > 8))
                                      root.dwellStart(e.x, e.y) }
        onReleased: e => {
            // A tap (no drag) on the small glyph is its own action.
            if (root.icon !== "" && e.x < track.x - 8
                    && Math.abs(e.x - area.pressX) < 6)
                root.leadingClicked()
            else
                root.released(Math.round(root.shown)) } }
}
