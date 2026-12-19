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
    radius: Theme.radiusMedia
    Accessible.role: Accessible.Alert
    Accessible.name: root.message
    color: Qt.rgba(Theme.danger.r, Theme.danger.g, Theme.danger.b, 0.12)
    border.color: Qt.rgba(Theme.danger.r, Theme.danger.g, Theme.danger.b, 0.45)
    border.width: 1
    GlassIcon { name: "warning"; width: 16; height: 16
                // Danger red glyph on its own tint misses contrast
                // in light mode (same fix as the message text).
                color: Theme.dark ? Theme.danger : "#c62f35"
                anchors.left: parent.left; anchors.leftMargin: 12
                anchors.top: parent.top; anchors.topMargin: 12 }
    Text { id: msg; anchors.fill: parent
           anchors.leftMargin: 38; anchors.rightMargin: 12
           anchors.topMargin: 10; anchors.bottomMargin: 10
           text: root.message
           // Danger red on its own tint fails contrast at 12px in
           // light mode; body text colour, tint + border carry it.
           color: Theme.text
           font.family: Theme.font; font.pixelSize: Theme.callout
           wrapMode: Text.WordWrap }
}
