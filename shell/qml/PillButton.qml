import QtQuick
import GlassShell
// Small glass pill action (notification/widget cards). Blue = primary.
Rectangle {
    id: root
    property string label: ""
    // Contextual Accessible name when the visible label repeats
    // (Clear / Remove / Dismiss per row): a screen-reader user
    // tabbing pills must hear which row the pill acts on.
    // Empty keeps the label as the name.
    property string accessibleName: ""
    property string accessibleDescription: ""
    property bool primary: false
    signal clicked()
    width: labelText.implicitWidth + 20; height: 24; radius: 12
    color: root.primary ? Theme.accent
         : area.containsMouse ? Theme.cardHover : Theme.off
    border.color: root.activeFocus ? Theme.focusRing : Theme.hairline
    border.width: root.activeFocus ? 1 : 1
    // Jelly press: squash Y, stretch X (volume-preserving).
    transform: Scale { origin.x: root.width / 2; origin.y: root.height / 2
        xScale: area.pressed && !Theme.reduceMotion ? 1.0 + Theme.jellySquash : 1.0
        yScale: area.pressed && !Theme.reduceMotion ? 1.0 - Theme.jellySquash : 1.0
        Behavior on xScale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springJelly
            damping: Theme.jellyDamping; epsilon: 0.002 } }
        Behavior on yScale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springJelly
            damping: Theme.jellyDamping; epsilon: 0.002 } } }
    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
    Accessible.role: Accessible.Button
    Accessible.name: root.accessibleName !== ""
                     ? root.accessibleName : root.label
    Accessible.description: root.accessibleDescription
    Accessible.onPressAction: root.clicked()
    // Full Keyboard Access / Keyboard navigation (Theme, live).
    activeFocusOnTab: Theme.keyboardNavigation
    Keys.onSpacePressed: root.clicked()
    Keys.onReturnPressed: root.clicked()
    Keys.onEnterPressed: root.clicked() // keypad Enter
    // Dwell control (Theme, live): resting the pointer here clicks
    // after a pause; moving restarts it, leaving cancels, once per
    // entry. Same pattern as ToggleTile/Dock.
    property real dwellProgress: 0
    property bool dwellDone: false
    property real dwellX: 0
    property real dwellY: 0
    NumberAnimation { id: dwellAnim; target: root
        property: "dwellProgress"; from: 0; to: 1; duration: Theme.dwellMs
        onFinished: { root.dwellDone = true
            if (Theme.dwellControl) root.clicked() } }
    function dwellStart(x, y) {
        root.dwellX = x; root.dwellY = y
        if (Theme.dwellControl && !root.dwellDone)
            dwellAnim.restart()
    }
    function dwellCancel() {
        dwellAnim.stop(); root.dwellProgress = 0
        root.dwellDone = false
    }
    GlassEdge { anchors.fill: parent; radius: root.radius }
    // Pressed shade: colour feedback, not scale alone.
    // Loader-built: every pill carried the invisible rect.
    Loader { anchors.fill: parent; active: area.pressed
        sourceComponent: Rectangle { anchors.fill: parent
            radius: root.radius; color: Theme.pressedShade } }
    Text { id: labelText; anchors.centerIn: parent; text: root.label
           Accessible.ignored: true // name lives on the pill
           color: root.primary ? "white" : Theme.text; font.family: Theme.font; font.pixelSize: Theme.subhead
           font.bold: root.primary }
    // Dwell bar Loader-built on the resting pill only: its
    // width binding re-evaluated on every pill resize.
    Loader { anchors.fill: parent
        active: root.dwellProgress > 0 && !root.dwellDone
        sourceComponent: Rectangle { height: 2; radius: 1
            color: root.primary ? "white" : Theme.accent
            x: 10; y: parent.height - 4
            width: (parent.width - 20) * root.dwellProgress } }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
                onEntered: root.dwellStart(mouseX, mouseY)
                onExited: root.dwellCancel()
                onPositionChanged: mouse => {
                    if (Math.abs(mouse.x - root.dwellX) > 8
                            || Math.abs(mouse.y - root.dwellY) > 8)
                        root.dwellStart(mouse.x, mouse.y) }
                onClicked: root.clicked() }
}
