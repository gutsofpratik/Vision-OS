import QtQuick
import GlassUI
// Backend failure in human language first (video grammar: no
// developer banner on the user's face), exact tool text kept as
// the smaller detail line underneath — never paraphrased away.
Rectangle {
    id: root
    property string message: ""
    visible: message.length > 0
    width: parent ? parent.width : 520
    implicitHeight: errCol.implicitHeight + 20
    radius: Theme.radiusCard
    Accessible.role: Accessible.AlertMessage // Accessible.Alert is QAccessible::Event, not a Role (sets MenuBar)
    Accessible.name: root.message
    color: Qt.rgba(Theme.danger.r, Theme.danger.g, Theme.danger.b, 0.12)
    border.color: Qt.rgba(Theme.danger.r, Theme.danger.g, Theme.danger.b, 0.45)
    border.width: 1
    readonly property string headline: {
        var m = root.message.toLowerCase()
        if (m.indexOf("nmcli") >= 0 || m.indexOf("networkmanager") >= 0)
            return qsTr("Wi-Fi is unavailable on this computer.")
        if (m.indexOf("bluetoothctl") >= 0 || m.indexOf("bluez") >= 0)
            return qsTr("Bluetooth is unavailable on this computer.")
        if (m.indexOf("wpctl") >= 0 || m.indexOf("pipewire") >= 0
                || m.indexOf("pactl") >= 0)
            return qsTr("Sound is unavailable on this computer.")
        return ""
    }
    GlassIcon { name: "warning"; width: 16; height: 16
                // Danger red glyph on its own tint misses contrast
                // in light mode (same fix as the message text).
                color: Theme.dangerText
                anchors.left: parent.left; anchors.leftMargin: 12
                anchors.top: parent.top; anchors.topMargin: 12 }
    Column { id: errCol
             anchors.left: parent.left; anchors.right: parent.right
             anchors.leftMargin: 38; anchors.rightMargin: 12
             anchors.top: parent.top; anchors.topMargin: 10
             spacing: 2
        Text { visible: root.headline.length > 0
               width: parent.width; wrapMode: Text.WordWrap
               text: root.headline; color: Theme.text
               font.family: Theme.font; font.pixelSize: Theme.fontSize
               font.weight: Font.DemiBold }
        Text { visible: root.headline.length === 0
               width: parent.width; wrapMode: Text.WordWrap
               text: root.message
               color: root.headline.length > 0 ? Theme.muted : Theme.text
               font.family: Theme.font
               font.pixelSize: root.headline.length > 0
                               ? Theme.subhead : Theme.callout } }
}
