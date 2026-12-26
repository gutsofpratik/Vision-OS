import QtQuick
import GlassUI
// Backend failure, mac grammar: one human line, never a
// developer banner. Raw tool text (nmcli/bluetoothctl/pkexec…,
// "is not installed", "Install …", D-Bus names, polkit,
// tracebacks, paths) is suppressed and replaced with an honest
// unavailable line; an already-human reason (e.g. a wrong
// password) is shown as-is, as plain text, selectable for
// support. batch847 (Testing batch844 F1-F10).
Rectangle {
    id: root
    property string message: ""
    // Optional structured kind from the caller ("wifi",
    // "bluetooth", "sound"); when set it, not substring guessing
    // on prose, picks the unavailable headline (F2).
    property string kind: ""
    // Stacked slots pass every candidate here; exactly one banner
    // shows (first real failure). `message` is always also a
    // candidate, never masked by a non-empty `messages` (F5).
    // Background-refresh timeouts never banner: the probe was
    // slow, not failed, the next refresh re-reads (Dec 23 VM
    // proof: General showed the same line up to 3x).
    property var messages: []
    readonly property string picked: {
        var list = root.messages.slice()
        list.push(root.message)
        for (var i = 0; i < list.length; i++) {
            var lines = (list[i] || "").split("\n")
            var kept = []
            var seen = {}
            for (var j = 0; j < lines.length; j++) {
                var line = lines[j].trim()
                var norm = line.toLowerCase()
                    .replace(/[.!\s]+$/, "")
                // Timeout in any punctuation/case/locale shape
                // that still says so, not one exact string (F6).
                if (line.length === 0
                        || norm.indexOf("taking too long") >= 0
                        || seen[norm])
                    continue
                seen[norm] = true
                kept.push(line)
            }
            if (kept.length > 0) return kept.join("\n")
        }
        return ""
    }
    readonly property bool devLeak: {
        var m = root.picked.toLowerCase()
        var tools = ["nmcli", "networkmanager", "bluetoothctl", "bluez",
                     "wpctl", "pipewire", "pactl", "pkexec", "busctl",
                     "systemctl", "is not installed", "connect to bus",
                     "no such file or directory", "dbus",
                     "org.freedesktop", "command not found", "polkit",
                     "permission denied", "traceback", "exit code",
                     "could not be started", "did not answer within",
                     "/usr/bin/", "/usr/lib/", "segmentation fault"]
        for (var i = 0; i < tools.length; i++)
            if (m.indexOf(tools[i]) >= 0) return true
        return false
    }
    readonly property string headline: {
        if (!root.devLeak) return ""
        var m = root.picked.toLowerCase()
        if (root.kind === "wifi" || m.indexOf("nmcli") >= 0
                || m.indexOf("networkmanager") >= 0)
            return qsTr("Wi-Fi is unavailable on this computer.")
        if (root.kind === "bluetooth"
                || m.indexOf("bluetoothctl") >= 0
                || m.indexOf("bluez") >= 0)
            return qsTr("Bluetooth is unavailable on this computer.")
        if (root.kind === "sound" || m.indexOf("wpctl") >= 0
                || m.indexOf("pipewire") >= 0
                || m.indexOf("pactl") >= 0)
            return qsTr("Sound is unavailable on this computer.")
        return qsTr("This setting is unavailable on this computer.")
    }
    // Cap what renders so a long raw error cannot push the pane
    // controls hundreds of px down (F4); full text stays in
    // `picked` for anyone debugging, banner stays one glance.
    readonly property string shown: {
        var t = root.devLeak ? root.headline : root.picked
        var lines = t.split("\n").slice(0, 3).join("\n")
        return lines.length > 360 ? lines.slice(0, 359) + "…" : lines
    }
    // Debounce churn (A -> B -> A on refresh) so the banner does
    // not flicker under the reader; first appearance is instant
    // (F10).
    property string _displayed: ""
    onShownChanged: {
        if (root._displayed.length === 0 || root.shown.length === 0)
            root._displayed = root.shown
        else
            churn.restart()
    }
    Timer { id: churn; interval: 250
            onTriggered: root._displayed = root.shown }
    visible: _displayed.length > 0
    width: parent && parent.width > 0 ? parent.width : 520
    implicitHeight: errCol.implicitHeight + 20
    Behavior on implicitHeight {
        NumberAnimation { duration: Theme.reduceMotion ? 0 : 160
                          easing.type: Easing.OutCubic } }
    radius: Theme.radiusCard
    LayoutMirroring.enabled:
        Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    activeFocusOnTab: root.visible
    Accessible.role: Accessible.AlertMessage // Accessible.Alert is QAccessible::Event, not a Role (sets MenuBar)
    Accessible.name: root._displayed
    color: Qt.rgba(Theme.danger.r, Theme.danger.g, Theme.danger.b,
                   Theme.solidGlass ? 0.22 : 0.12)
    border.color: root.activeFocus ? Theme.focusRing
        : Qt.rgba(Theme.danger.r, Theme.danger.g, Theme.danger.b,
                  Theme.increaseContrast ? 1
                  : Theme.solidGlass ? 0.8 : 0.45)
    border.width: root.activeFocus || Theme.increaseContrast ? 2 : 1
    GlassIcon { name: "warning"; width: 16; height: 16
                Accessible.ignored: true
                color: Theme.dangerText
                anchors.left: parent.left; anchors.leftMargin: 12
                anchors.verticalCenter: parent.verticalCenter }
    Column { id: errCol
             anchors.left: parent.left; anchors.right: parent.right
             anchors.leftMargin: 38; anchors.rightMargin: 12
             anchors.top: parent.top; anchors.topMargin: 10
             spacing: 2
        TextEdit { width: parent.width
               wrapMode: TextEdit.Wrap
               textFormat: TextEdit.PlainText
               readOnly: true
               selectByMouse: true
               activeFocusOnTab: false
               text: root._displayed
               color: Theme.text
               selectionColor: Theme.selection
               selectedTextColor: Theme.text
               font.family: Theme.font
               font.pixelSize: Theme.callout } }
}
