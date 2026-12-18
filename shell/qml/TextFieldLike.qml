import QtQuick
import GlassShell
// Glass search capsule: magnifier glyph + field, prototype grammar.
Rectangle {
    id: root
    property alias text: input.text
    property string placeholder: "Search"
    property bool showIcon: true
    signal accepted()
    signal navigate(int dir)
    signal escapePressed()
    height: 44; radius: 22; color: Theme.card
    border.color: input.activeFocus ? Theme.accent : Theme.hairline
    border.width: input.activeFocus ? 2 : 1
    Behavior on border.color { ColorAnimation { duration: Theme.fadeMs } }
    Behavior on border.width { NumberAnimation { duration: Theme.fadeMs
        easing.type: Easing.OutQuint } }
    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
    function forceActiveFocus() { input.forceActiveFocus() }
    function clear() { input.text = "" }
    SystemIcon { id: glyph; visible: root.showIcon; name: "search"
        width: 17; height: 17; color: Theme.muted
        anchors.left: parent.left; anchors.leftMargin: 15
        anchors.verticalCenter: parent.verticalCenter }
    TextInput { id: input; clip: true; color: Theme.text
        anchors.left: root.showIcon ? glyph.right : parent.left
        anchors.leftMargin: root.showIcon ? 9 : 16
        anchors.right: parent.right; anchors.rightMargin: 16
        anchors.verticalCenter: parent.verticalCenter
        font.family: Theme.font; font.pixelSize: 16
        onAccepted: root.accepted()
        Keys.onUpPressed: root.navigate(-1)
        Keys.onDownPressed: root.navigate(1)
        Keys.onEscapePressed: root.escapePressed() }
    Text { anchors.left: input.left; anchors.verticalCenter: parent.verticalCenter
        text: root.placeholder; color: Theme.muted
        font.family: Theme.font; font.pixelSize: 16
        visible: input.text === "" }
    MouseArea { anchors.fill: parent
                onClicked: input.forceActiveFocus() }
}
