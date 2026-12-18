pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassSettings
// Panes Pratik found missing (Dec 18) vs deep-study area 08:
// VPN, Family, Apps, Passwords & Keys, Trackpad, Devices,
// Security, Advanced. Grouped inset mac grammar; preferences
// persist via Backend QSettings; rows whose backend is not wired
// say so in their detail — nothing fakes an effect.
Flickable {
    id: root
    property string pane: "VPN"
    contentHeight: col.implicitHeight + 48; clip: true
    boundsBehavior: Flickable.StopAtBounds

    // Row: [label, detail, kind, key, optionsOrDefault]
    // kind: toggle | picker | info
    readonly property var data: ({
        "VPN": [
            ["Configurations", [
                ["No VPN configurations", "Add WireGuard, OpenVPN or IKEv2 — import backend pending", "info", "", ""],
                ["Add VPN Configuration…", "WireGuard / OpenVPN / IKEv2 — backend pending", "info", "", ""],
                ["Show VPN status in menu bar", "Saved preference", "toggle", "vpnMenuBar", false],
                ["Disconnect when switching users", "Saved preference", "toggle", "vpnDisconnectSwitch", true]]],
            ["Safety", [
                ["Block traffic if VPN drops (kill switch)", "Saved preference; enforcement backend pending", "toggle", "vpnKillSwitch", false],
                ["Allow VPN over metered connections", "Saved preference", "toggle", "vpnMetered", false],
                ["Per-app VPN", "Choose apps that use the tunnel — backend pending", "info", "", ""]]]],
        "Family": [
            ["Family", [
                ["No family members yet", "Invite people to share purchases, location and Screen Time", "info", "", ""],
                ["Add Member…", "Account backend pending", "info", "", ""],
                ["Purchase sharing", "Saved preference", "toggle", "familyPurchase", false],
                ["Location sharing", "Per-member, off by default", "toggle", "familyLocation", false]]],
            ["Children", [
                ["Child account controls", "Screen Time, communication limits, ask-to-buy — backend pending", "info", "", ""],
                ["Ask to buy", "Saved preference", "toggle", "familyAskBuy", true]]]],
        "Apps": [
            ["Installed", [
                ["Installed applications", "Full list lives in the Store › Installed", "info", "", ""],
                ["Sort by", "Saved preference", "picker", "appsSort", ["Name", "Size", "Recently added"]],
                ["Archive unused apps", "Saved preference; archiver backend pending", "toggle", "appsArchive", false]]],
            ["Default apps", [
                ["Web browser", "Saved preference", "picker", "defaultBrowser", ["System default", "Ask every time"]],
                ["Mail", "Saved preference", "picker", "defaultMail", ["System default", "None"]],
                ["Music", "Saved preference", "picker", "defaultMusic", ["Glass Music", "System default"]],
                ["Photos", "Saved preference", "picker", "defaultPhotos", ["Glass Photos", "System default"]],
                ["Terminal", "Saved preference", "picker", "defaultTerminal", ["Glass Terminal", "System default"]],
                ["Reset all defaults", "Backend pending", "info", "", ""]]],
            ["Startup & background", [
                ["Open at login", "Login items list — backend pending", "info", "", ""],
                ["Allow apps in background", "Per-app list — backend pending", "info", "", ""],
                ["Removable media action", "Saved preference", "picker", "removableAction", ["Ask", "Open in Files", "Do nothing"]]]]],
        "Passwords & Keys": [
            ["Vault", [
                ["Passwords are locked", "Unlock with your login password — keyring backend pending, nothing stored here", "info", "", ""],
                ["Passkeys", "None yet", "info", "", ""],
                ["Verification codes", "None yet", "info", "", ""],
                ["Wi-Fi passwords", "Reveal needs authentication — backend pending", "info", "", ""]]],
            ["Safety", [
                ["Security recommendations", "Weak or reused passwords — checked only after unlock", "info", "", ""],
                ["AutoFill passwords", "Saved preference", "toggle", "autofill", true],
                ["Import / Export", "Encrypted export only — backend pending", "info", "", ""]]]],
        "Trackpad": [
            ["Point & Click", [
                ["Tracking speed", "Saved preference; libinput backend pending", "picker", "trackSpeed", ["Slow", "Medium", "Fast"]],
                ["Tap to click", "Saved preference", "toggle", "trackTap", false],
                ["Secondary click", "Saved preference", "picker", "trackSecondary", ["Two-finger click", "Bottom-right corner", "Off"]],
                ["Force click", "Saved preference", "toggle", "trackForce", true]]],
            ["Scroll & Zoom", [
                ["Natural scrolling", "Saved preference", "toggle", "trackNatural", true],
                ["Pinch to zoom", "Saved preference", "toggle", "trackPinch", true],
                ["Smart zoom", "Saved preference", "toggle", "trackSmartZoom", true],
                ["Rotate", "Saved preference", "toggle", "trackRotate", true]]],
            ["More gestures", [
                ["Swipe between pages", "Saved preference", "picker", "trackSwipePages", ["Two fingers", "Three fingers", "Off"]],
                ["Swipe between full-screen apps", "Saved preference", "picker", "trackSwipeApps", ["Three fingers", "Four fingers", "Off"]],
                ["Mission Control", "Saved preference", "picker", "trackMission", ["Three fingers up", "Four fingers up", "Off"]],
                ["Show desktop", "Saved preference", "toggle", "trackDesktop", true]]]],
        "Devices": [
            ["Nearby devices", [
                ["No paired phone or tablet", "Pair by QR code — continuity backend pending", "info", "", ""],
                ["Pair a device…", "Local network only, no cloud relay", "info", "", ""]]],
            ["Continuity", [
                ["Shared clipboard", "Saved preference; off until a device is paired", "toggle", "devClipboard", false],
                ["Notifications from phone", "Saved preference", "toggle", "devNotifications", false],
                ["File transfer", "Saved preference", "toggle", "devFiles", false],
                ["Cast / mirror targets", "None found — backend pending", "info", "", ""]]],
            ["Cameras", [
                ["Cameras", "Per-camera controls appear when a camera is connected", "info", "", ""]]]],
        "Security": [
            ["Firewall", [
                ["Firewall", "Saved preference; firewall backend pending", "toggle", "secFirewall", false],
                ["Block all incoming connections", "Saved preference", "toggle", "secBlockAll", false],
                ["Stealth mode", "Saved preference", "toggle", "secStealth", false],
                ["Per-app rules", "Backend pending", "info", "", ""]]],
            ["Disk encryption", [
                ["Encryption (LUKS)", "Status is read at install time — not available in this session", "info", "", ""],
                ["Recovery key", "Rotate after authentication — backend pending", "info", "", ""]]],
            ["Protection", [
                ["Allow apps from", "Saved preference", "picker", "secAppSource", ["Store & known developers", "Store only", "Anywhere"]],
                ["USB accessories", "Saved preference", "picker", "secUsb", ["Ask", "Allow", "Deny"]],
                ["Lockdown mode", "Saved preference; enforcement backend pending", "toggle", "secLockdown", false],
                ["Background security updates", "Saved preference", "toggle", "secBgUpdates", true],
                ["Find this device", "Off — no account, nothing leaves this computer", "info", "", ""]]]],
        "Advanced": [
            ["Developer", [
                ["Developer mode", "Saved preference; sideload/inspect backend pending", "toggle", "advDeveloper", false],
                ["Diagnostics & usage data", "Off by default; payload is viewable before any send", "toggle", "advDiagnostics", false],
                ["View diagnostics payload", "Nothing collected while diagnostics are off", "info", "", ""]]],
            ["Settings data", [
                ["Export settings", "Human-readable file, secrets excluded — backend pending", "info", "", ""],
                ["Import settings", "Diff preview before applying — backend pending", "info", "", ""],
                ["Settings history", "Who changed what, with undo — backend pending", "info", "", ""],
                ["Device management profiles", "None installed", "info", "", ""]]],
            ["Reset", [
                ["Reset all settings", "Keeps your files — backend pending, nothing resets yet", "info", "", ""],
                ["Transfer or reset this computer", "Migration and erase live in the installer — not available here", "info", "", ""]]]]
    })

    component Picker: Rectangle {
        id: pk
        property var options: []
        property string value: ""
        signal picked(string v)
        implicitWidth: pkText.implicitWidth + 34; implicitHeight: 28
        radius: 14; color: Theme.capsule
        border.color: Theme.hairline; border.width: 1
        Text { id: pkText; anchors.centerIn: parent
               anchors.horizontalCenterOffset: -6
               text: pk.value; color: Theme.text
               font.family: Theme.font; font.pixelSize: Theme.fontSize }
        GlassIcon { anchors.right: parent.right; anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    name: "chevron-down"; width: 11; height: 11
                    color: Theme.muted }
        MouseArea { anchors.fill: parent
            onClicked: {
                var i = pk.options.indexOf(pk.value)
                pk.picked(pk.options[(i + 1) % pk.options.length])
            } }
    }

    Column { id: col; anchors.left: parent.left; anchors.right: parent.right
             anchors.leftMargin: 28; anchors.rightMargin: 28
             y: 6; spacing: 22
        Repeater { model: root.data[root.pane] || []
            delegate: GroupedSection { id: sec
                required property var modelData
                required property int index
                title: sec.modelData[0]
                Repeater { model: sec.modelData[1]
                    delegate: SettingsRow { id: row
                        required property var modelData
                        required property int index
                        label: row.modelData[0]
                        detail: row.modelData[1]
                        last: row.index === sec.modelData[1].length - 1
                        GlassToggle {
                            visible: row.modelData[2] === "toggle"
                            on: visible && Backend.prefGet("glass-settings-missing",
                                    row.modelData[3], row.modelData[4])
                            onToggled: v => {
                                Backend.prefSet("glass-settings-missing",
                                                row.modelData[3], v)
                                on = v } }
                        Picker {
                            visible: row.modelData[2] === "picker"
                            options: visible ? row.modelData[4] : []
                            value: visible ? Backend.prefGet("glass-settings-missing",
                                    row.modelData[3], row.modelData[4][0]) : ""
                            onPicked: v => {
                                Backend.prefSet("glass-settings-missing",
                                                row.modelData[3], v)
                                value = v } }
                        GlassIcon {
                            visible: row.modelData[2] === "info"
                            name: "chevron-right"; width: 13; height: 13
                            color: Theme.muted } } } } } }
}
