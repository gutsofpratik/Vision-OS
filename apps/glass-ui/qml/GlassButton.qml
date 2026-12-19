pragma ComponentBehavior: Bound
import QtQuick
// Glass button: blue primary, red danger, translucent secondary.
// Disabled (mac grammar): prominent fills desaturate to grey and the
// label drops to Theme.disabledText — never a blanket opacity fade,
// which washed the label to ~2:1 against the window body.
// Keyboard-focusable (Tab) with subtle neutral focus edge; Space/Return activate.
// Press feedback is a 0.97 scale (80ms) + instant slight dim, interruptible
// (Behavior retargets mid-flight); Reduce Motion removes the scale.
// Original component, no Apple/Microsoft assets.
Rectangle {
    id: root
    property string label: ""
    property bool primary: false
    property bool danger: false
    // Small pill for sheet footers (24px, callout label);
    // regular 30px elsewhere (alerts, forms).
    property bool small: false
    // enabled is Item.enabled (no shadow property): a
    // disabled ancestor greys + deactivates this control
    // too; the shadow stayed true inside disabled
    // subtrees and Tab+Space still fired.
    signal clicked()
    // Shared gates: prominent/focused each fed three bindings.
    readonly property bool _prominent: root.primary || root.danger
    readonly property bool _focused: root.activeFocus && root.enabled
                                     && Theme.keyboardFocus
    readonly property bool _pressed: root.enabled && area.pressed
    implicitWidth: text.implicitWidth + (root.small ? 24 : 30)
    implicitHeight: root.small ? Theme.buttonHSmall : Theme.buttonH
    radius: implicitHeight / 2
    opacity: root._pressed ? 0.82 : 1
    scale: root._pressed && !Theme.reduceMotion ? Theme.pressScale : 1
    color: !root.enabled ? (root._prominent ? Theme.disabledFill
                                                           : Theme.disabledCapsule)
         : root.danger ? Theme.dangerFill
         : root.primary ? Theme.accentFill
         : (area.containsMouse ? Theme.capsuleHover : Theme.capsule)
    border.color: root._focused ? Theme.focusRing : Theme.hairline
    border.width: Theme.hairlineWidth
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    Behavior on scale { enabled: !Theme.reduceMotion
                        NumberAnimation { duration: Theme.pressMs
                                          easing.type: Easing.OutCubic } }
    activeFocusOnTab: root.enabled
    // One key handler for Space/Return/Enter (was three).
    Keys.onPressed: event => {
        Theme.keyboardFocus = true
        if (!root.enabled || event.isAutoRepeat) return
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                || event.key === Qt.Key_Enter) {
            root.clicked(); event.accepted = true
        }
    }
    // Rim pair exists only when it can show (enabled + transparency
    // on); disabled / Reduce Transparency buttons carry neither rect.
    // Rim pair as direct rects (was Loader+Item+2 rects per button).
    readonly property bool _rims: root.enabled && Theme.edgesOn
    // Rim width shared: both strips recomputed it per resize.
    readonly property real _rimW: isFinite(root.width)
        ? Math.max(0, root.width - Theme.specularInset * 2) : 0
    readonly property real _labelMax: root.width - 16
    // Rim geometry as x/width bindings: four anchor lines per rim
    // re-evaluated on every button resize for the same inset math.
    Rectangle { // specular top rim, fades at corners via inset
                visible: root._rims
                x: Theme.specularInset; y: 1
                width: root._rimW
                height: 1; radius: 0.5; color: Theme.specular }
    Rectangle { // bottom rim shade
                visible: root._rims
                x: Theme.specularInset; y: root.height - 2
                width: root._rimW
                height: 1; radius: 0.5; color: Theme.rimBottom }
    Text { id: text; x: (root.width - width) / 2
           y: (root.height - height) / 2; text: root.label
           width: Math.max(0, Math.min(implicitWidth, root._labelMax))
           elide: Text.ElideRight; horizontalAlignment: Text.AlignHCenter
           // Danger wins over primary, matching the fill above:
           // primary+danger used to paint accentInk (dark on
           // pale accents) on the red dangerFill.
           color: !root.enabled ? Theme.disabledText
                : root.danger ? "white"
                : root.primary ? Theme.accentInk : Theme.text
           font.family: Theme.font
           font.pixelSize: root.small ? Theme.callout : Theme.fontSize
           font.weight: Font.DemiBold }
    MouseArea { id: area; width: root.width; height: root.height
                hoverEnabled: root.enabled // no hover delivery while disabled
                enabled: root.enabled
                onPressed: Theme.keyboardFocus = false
                onClicked: { if (!root.activeFocus) root.forceActiveFocus(); root.clicked() } }
    Accessible.role: Accessible.Button
    Accessible.name: root.label.length > 0 ? root.label : qsTr("Button")
    Accessible.focusable: root.enabled
    Accessible.onPressAction: if (root.enabled) root.clicked()
}
