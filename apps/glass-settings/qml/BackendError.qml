import QtQuick
import GlassUI
// Exact backend failure, verbatim from the tool (nmcli/bluetoothctl/
// wpctl/sysfs), in a quiet danger card. Never paraphrased away.
Rectangle {
    id: root
    property string message: ""
    visible: message.length > 0
    width: parent ? parent.width : 520
    implicitHeight: msg.implicitHeight + 20
    radius: 12
    color: Qt.rgba(Theme.danger.r, Theme.danger.g, Theme.danger.b, 0.12)
    border.color: Qt.rgba(Theme.danger.r, Theme.danger.g, Theme.danger.b, 0.45)
    border.width: 1
    Text { id: msg; anchors.fill: parent; anchors.margins: 10
           text: root.message
           // Danger red on its own tint fails contrast at 12px in
           // light mode; body text colour, tint + border carry it.
           color: Theme.text
           font.family: Theme.font; font.pixelSize: Theme.callout
           wrapMode: Text.WordWrap }
}
