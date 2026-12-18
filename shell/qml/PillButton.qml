import QtQuick
import GlassShell
// Small glass pill action (notification/widget cards). Blue = primary.
Rectangle {
    id: root
    property string label: ""
    property bool primary: false
    signal clicked()
    width: labelText.implicitWidth + 20; height: 24; radius: 12
    color: root.primary ? Theme.accent
         : area.containsMouse ? Theme.cardHover : Theme.off
    border.color: root.activeFocus ? Theme.accent : Theme.hairline
    border.width: root.activeFocus ? 2 : 1
    scale: area.pressed ? 0.94 : 1.0
    Behavior on scale { SpringAnimation { spring: Theme.springSnap
        damping: Theme.springDamping; epsilon: 0.002 } }
    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
    Accessible.role: Accessible.Button
    Accessible.name: root.label
    activeFocusOnTab: true
    Keys.onSpacePressed: root.clicked()
    Keys.onReturnPressed: root.clicked()
    Text { id: labelText; anchors.centerIn: parent; text: root.label
           color: root.primary ? "white" : Theme.text; font.family: Theme.font; font.pixelSize: Theme.subhead
           font.bold: root.primary }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
                onClicked: root.clicked() }
}
