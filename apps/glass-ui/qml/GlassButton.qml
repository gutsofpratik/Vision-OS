pragma ComponentBehavior: Bound
import QtQuick
// Glass button: blue primary, red danger, translucent secondary.
// Keyboard-focusable (Tab) with accent focus ring; Space/Return activate.
// Press feedback is a 0.97 scale + slight dim, 80ms, interruptible
// (Behavior retargets mid-flight); Reduce Motion removes the scale.
// Original component, no Apple/Microsoft assets.
Rectangle {
    id: root
    property string label: ""
    property bool primary: false
    property bool danger: false
    property bool enabled: true
    signal clicked()
    implicitWidth: text.implicitWidth + 30; implicitHeight: Theme.buttonH
    radius: Theme.radiusButton
    opacity: root.enabled ? (area.pressed ? 0.82 : 1) : 0.45
    scale: area.pressed && root.enabled && !Theme.reduceMotion ? Theme.pressScale : 1
    color: root.danger ? Theme.danger
         : root.primary ? Theme.accent
         : (area.containsMouse ? Theme.capsuleHover : Theme.capsule)
    border.color: root.activeFocus ? Theme.accent : Theme.hairline
    border.width: root.activeFocus ? 2 : 1
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    Behavior on opacity { NumberAnimation { duration: Theme.pressMs } }
    Behavior on scale { NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.pressMs
                                          easing.type: Easing.OutCubic } }
    activeFocusOnTab: root.enabled
    Keys.onSpacePressed: if (root.enabled) root.clicked()
    Keys.onReturnPressed: if (root.enabled) root.clicked()
    Keys.onEnterPressed: if (root.enabled) root.clicked()
    Text { id: text; anchors.centerIn: parent; text: root.label
           width: Math.min(implicitWidth, root.width - 16)
           elide: Text.ElideRight; horizontalAlignment: Text.AlignHCenter
           color: (root.primary || root.danger) ? "white" : Theme.text
           font.family: Theme.font; font.pixelSize: Theme.fontSize
           font.weight: Font.DemiBold }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
                enabled: root.enabled
                onClicked: { root.forceActiveFocus(); root.clicked() } }
    Accessible.role: Accessible.Button; Accessible.name: root.label
    Accessible.onPressAction: if (root.enabled) root.clicked()
}
