pragma ComponentBehavior: Bound
import QtQuick
// Glass button: blue primary, red danger, translucent secondary.
// Disabled (mac grammar): prominent fills desaturate to grey and the
// label drops to Theme.disabledText — never a blanket opacity fade,
// which washed the label to ~2:1 against the window body.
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
    opacity: root.enabled && area.pressed ? 0.82 : 1
    scale: area.pressed && root.enabled && !Theme.reduceMotion ? Theme.pressScale : 1
    color: !root.enabled ? ((root.primary || root.danger) ? Theme.disabledFill
                                                           : Theme.disabledCapsule)
         : root.danger ? Theme.danger
         : root.primary ? Theme.accent
         : (area.containsMouse ? Theme.capsuleHover : Theme.capsule)
    border.color: root.activeFocus && root.enabled ? Theme.accent : Theme.hairline
    border.width: root.activeFocus && root.enabled ? 2 : 1
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    Behavior on opacity { NumberAnimation { duration: Theme.pressMs } }
    Behavior on scale { NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.pressMs
                                          easing.type: Easing.OutCubic } }
    activeFocusOnTab: root.enabled
    Keys.onSpacePressed: if (root.enabled) root.clicked()
    Keys.onReturnPressed: if (root.enabled) root.clicked()
    Keys.onEnterPressed: if (root.enabled) root.clicked()
    // Rim pair exists only when it can show (enabled + transparency
    // on); disabled / Reduce Transparency buttons carry neither rect.
    Loader {
        anchors.fill: parent
        active: root.enabled && !Theme.reduceTransparency
        sourceComponent: Item {
            Rectangle { // specular top rim, fades at corners via inset
                anchors.top: parent.top; anchors.topMargin: 1
                anchors.left: parent.left; anchors.right: parent.right
                anchors.leftMargin: Theme.specularInset; anchors.rightMargin: Theme.specularInset
                height: 1; radius: 0.5; color: Theme.specular }
            Rectangle { // bottom rim shade
                anchors.bottom: parent.bottom; anchors.bottomMargin: 1
                anchors.left: parent.left; anchors.right: parent.right
                anchors.leftMargin: Theme.specularInset; anchors.rightMargin: Theme.specularInset
                height: 1; radius: 0.5; color: Theme.rimBottom }
        }
    }
    Text { id: text; anchors.centerIn: parent; text: root.label
           width: Math.max(0, Math.min(implicitWidth, root.width - 16))
           elide: Text.ElideRight; horizontalAlignment: Text.AlignHCenter
           color: !root.enabled ? Theme.disabledText
                : (root.primary || root.danger) ? "white" : Theme.text
           Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
           font.family: Theme.font; font.pixelSize: Theme.fontSize
           font.weight: Font.DemiBold }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
                enabled: root.enabled
                onClicked: { root.forceActiveFocus(); root.clicked() } }
    Accessible.role: Accessible.Button; Accessible.name: root.label
    Accessible.onPressAction: if (root.enabled) root.clicked()
}
