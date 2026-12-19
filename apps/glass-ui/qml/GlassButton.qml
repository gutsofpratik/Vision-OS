pragma ComponentBehavior: Bound
import QtQuick
// Glass button: blue primary, red danger, translucent secondary.
// Disabled (mac grammar): prominent fills desaturate to grey and the
// label drops to Theme.disabledText — never a blanket opacity fade,
// which washed the label to ~2:1 against the window body.
// Keyboard-focusable (Tab) with accent focus ring; Space/Return activate.
// Press feedback is a 0.97 scale (80ms) + instant slight dim, interruptible
// (Behavior retargets mid-flight); Reduce Motion removes the scale.
// Original component, no Apple/Microsoft assets.
Rectangle {
    id: root
    property string label: ""
    property bool primary: false
    property bool danger: false
    property bool enabled: true
    signal clicked()
    // Shared gates: prominent/focused each fed three bindings.
    readonly property bool _prominent: root.primary || root.danger
    readonly property bool _focused: root.activeFocus && root.enabled
    readonly property bool _pressed: root.enabled && area.pressed
    implicitWidth: text.implicitWidth + 30; implicitHeight: Theme.buttonH
    radius: Theme.radiusButton
    opacity: root._pressed ? 0.82 : 1
    scale: root._pressed && !Theme.reduceMotion ? Theme.pressScale : 1
    color: !root.enabled ? (root._prominent ? Theme.disabledFill
                                                           : Theme.disabledCapsule)
         : root.danger ? Theme.danger
         : root.primary ? Theme.accent
         : (area.containsMouse ? Theme.capsuleHover : Theme.capsule)
    border.color: root._focused ? Theme.accent : Theme.hairline
    border.width: root._focused ? 2 : 1
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    Behavior on scale { enabled: !Theme.reduceMotion
                        NumberAnimation { duration: Theme.pressMs
                                          easing.type: Easing.OutCubic } }
    activeFocusOnTab: root.enabled
    // One key handler for Space/Return/Enter (was three).
    Keys.onPressed: event => {
        if (!root.enabled) return
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                || event.key === Qt.Key_Enter) {
            root.clicked(); event.accepted = true
        }
    }
    // Rim pair exists only when it can show (enabled + transparency
    // on); disabled / Reduce Transparency buttons carry neither rect.
    // Rim pair as direct rects (was Loader+Item+2 rects per button).
    readonly property bool _rims: root.enabled && Theme.edgesOn
    Rectangle { // specular top rim, fades at corners via inset
                visible: root._rims
                anchors.top: parent.top; anchors.topMargin: 1
                anchors.left: parent.left; anchors.right: parent.right
                anchors.leftMargin: Theme.specularInset; anchors.rightMargin: Theme.specularInset
                height: 1; radius: 0.5; color: Theme.specular }
    Rectangle { // bottom rim shade
                visible: root._rims
                anchors.bottom: parent.bottom; anchors.bottomMargin: 1
                anchors.left: parent.left; anchors.right: parent.right
                anchors.leftMargin: Theme.specularInset; anchors.rightMargin: Theme.specularInset
                height: 1; radius: 0.5; color: Theme.rimBottom }
    Text { id: text; anchors.centerIn: parent; text: root.label
           width: Math.max(0, Math.min(implicitWidth, root.width - 16))
           elide: Text.ElideRight; horizontalAlignment: Text.AlignHCenter
           color: !root.enabled ? Theme.disabledText
                : root.primary ? Theme.accentInk
                : root.danger ? "white" : Theme.text
           font.family: Theme.font; font.pixelSize: Theme.fontSize
           font.weight: Font.DemiBold }
    MouseArea { id: area; anchors.fill: parent
                hoverEnabled: root.enabled // no hover delivery while disabled
                enabled: root.enabled
                onClicked: { root.forceActiveFocus(); root.clicked() } }
    Accessible.role: Accessible.Button; Accessible.name: root.label
    Accessible.onPressAction: if (root.enabled) root.clicked()
}
