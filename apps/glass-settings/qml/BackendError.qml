import QtQuick
import GlassUI
// Backend failure, mac grammar: one human line, never a
// developer banner. Raw tool text (nmcli/bluetoothctl/pkexec…,
// "is not installed", "Install …") is suppressed and replaced
// with an honest unavailable line; an already-human reason
// (e.g. a wrong password) is shown as-is.
Rectangle {
    id: root
    property string message: ""
    // Stacked slots pass every candidate here; exactly one banner
    // shows (first real failure). Background-refresh timeouts
    // ("This is taking too long. Try again.") never banner: the
    // probe was slow, not failed, the next refresh re-reads, and
    // parallel chains used to stack identical copies (Dec 23 VM
    // proof: General showed the same line up to 3x). Real
    // failures (non-zero exit, missing tool, wrong password)
    // still show verbatim/humanised below.
    property var messages: []
    readonly property string picked: {
        var list = root.messages.length > 0 ? root.messages
                                            : [root.message]
        for (var i = 0; i < list.length; i++) {
            // Multi-line errors (sequential probe chains join one
            // line per probe): drop timeout lines and duplicate
            // lines, keep real failures once each.
            var lines = (list[i] || "").split("\n")
            var kept = []
            for (var j = 0; j < lines.length; j++) {
                var line = lines[j].trim()
                if (line.length > 0
                        && line !== qsTr("This is taking too long. Try again.")
                        && kept.indexOf(line) < 0)
                    kept.push(line)
            }
            if (kept.length > 0) return kept.join("\n")
        }
        return ""
    }
    visible: picked.length > 0
    width: parent ? parent.width : 520
    implicitHeight: errCol.implicitHeight + 20
    radius: Theme.radiusCard
    Accessible.role: Accessible.AlertMessage // Accessible.Alert is QAccessible::Event, not a Role (sets MenuBar)
    Accessible.name: root.shown
    color: Qt.rgba(Theme.danger.r, Theme.danger.g, Theme.danger.b, 0.12)
    border.color: Qt.rgba(Theme.danger.r, Theme.danger.g, Theme.danger.b, 0.45)
    border.width: 1
    readonly property bool devLeak: {
        var m = root.picked.toLowerCase()
        var tools = ["nmcli", "networkmanager", "bluetoothctl", "bluez",
                     "wpctl", "pipewire", "pactl", "pkexec", "busctl",
                     "systemctl", "is not installed", "connect to bus",
                     "no such file or directory", "dbus",
                     "could not be started", "did not answer within"]
        for (var i = 0; i < tools.length; i++)
            if (m.indexOf(tools[i]) >= 0) return true
        return false
    }
    readonly property string headline: {
        if (!root.devLeak) return ""
        var m = root.picked.toLowerCase()
        if (m.indexOf("nmcli") >= 0 || m.indexOf("networkmanager") >= 0
                || m.indexOf("network") >= 0)
            return qsTr("Wi-Fi is unavailable on this computer.")
        if (m.indexOf("bluetoothctl") >= 0 || m.indexOf("bluez") >= 0
                || m.indexOf("bluetooth") >= 0)
            return qsTr("Bluetooth is unavailable on this computer.")
        if (m.indexOf("wpctl") >= 0 || m.indexOf("pipewire") >= 0
                || m.indexOf("pactl") >= 0)
            return qsTr("Sound is unavailable on this computer.")
        return qsTr("This setting is unavailable on this computer.")
    }
    readonly property string shown: root.devLeak ? root.headline
                                                  : root.picked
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
        Text { width: parent.width; wrapMode: Text.WordWrap
               text: root.shown
               color: Theme.text
               font.family: Theme.font
               font.pixelSize: Theme.callout } }
}
