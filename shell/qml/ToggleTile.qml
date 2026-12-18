import QtQuick
import GlassShell
// Prototype Control Centre tile: capsule glass card, circular glyph that
// turns blue glass when ON (grey when OFF), label + quiet subtitle. No
// switch pill. actionMode = one-shot action (chevron, never pretends to
// be a state). Unavailable stays grey, dimmed, inert.
Rectangle {
    id: root
    property string label: ""
    property string subtitle: ""
    property string icon: "check"
    property bool on: false
    property bool enabled: true
    property bool actionMode: false
    signal toggled(bool value)
    signal activated()
    height: 64; radius: height / 2
    color: hover.hovered && root.enabled ? Theme.cardHover : Theme.card
    border.color: root.activeFocus ? Theme.accent : Theme.hairline
    border.width: root.activeFocus ? 2 : 1
    opacity: root.enabled ? 1.0 : 0.5
    scale: area.pressed && root.enabled ? 0.98 : 1.0
    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
    Behavior on scale { SpringAnimation { spring: Theme.springSnap
        damping: Theme.springDamping; epsilon: 0.002 } }
    Accessible.role: root.actionMode ? Accessible.Button : Accessible.CheckBox
    Accessible.name: root.label
    Accessible.description: root.subtitle
    Accessible.checked: root.on
    activeFocusOnTab: root.enabled
    Keys.onSpacePressed: root.press()
    Keys.onReturnPressed: root.press()
    function press() {
        if (!root.enabled) return
        if (root.actionMode) root.activated()
        else root.toggled(!root.on)
    }
    Rectangle { id: circle; width: 38; height: 38; radius: 19
        anchors.left: parent.left; anchors.leftMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        color: root.on && root.enabled && !root.actionMode ? Theme.accent : Theme.off
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        SystemIcon { anchors.centerIn: parent; name: root.icon
               width: 19; height: 19
               color: root.on && root.enabled && !root.actionMode ? "white" : Theme.muted
               Behavior on color { ColorAnimation {
                   duration: Theme.fadeMs } } } }
    Column { anchors.left: circle.right; anchors.leftMargin: 10
             anchors.right: chevron.visible ? chevron.left : parent.right
             anchors.rightMargin: 10
             anchors.verticalCenter: parent.verticalCenter; spacing: 1
        Text { text: root.label; color: Theme.text; elide: Text.ElideRight
               width: parent.width
               font.family: Theme.font; font.pixelSize: Theme.fontSize; font.bold: true }
        Text { text: root.subtitle; visible: root.subtitle !== ""
               color: Theme.muted; elide: Text.ElideRight; width: parent.width
               font.family: Theme.font; font.pixelSize: Theme.subhead } }
    SystemIcon { id: chevron; visible: root.actionMode; name: "chevron-right"
        width: 16; height: 16; color: Theme.muted
        anchors.right: parent.right; anchors.rightMargin: 14
        anchors.verticalCenter: parent.verticalCenter }
    HoverHandler { id: hover }
    MouseArea { id: area; anchors.fill: parent; enabled: root.enabled
                onClicked: root.press() }
}
