import QtQuick
import GlassUI
// Sidebar icon chip: white MacTahoe symbolic glyph on a coloured
// rounded square, same optical size for every pane (Theme sidebarChip
// tokens; spec §3 Settings chips = fill white-on-colour). Every pane
// maps to a real glyph, no generic-gear fallthrough.
Rectangle {
    id: root
    property string pane: ""
    // Settings sidebar passes 24 (audit target, 30px row);
    // other callers keep the shared Theme chip.
    property int chipSize: Theme.sidebarChip
    width: chipSize; height: chipSize
    radius: Math.round(chipSize * 0.29)
    readonly property color chip: ({
        "Appearance": "#48484a", "Accessibility": "#0a84ff",
        "Wi-Fi": "#0a84ff", "Bluetooth": "#3a6ff7",
        "Sound": "#e5484d", "Displays": "#2fb457",
        "Network": "#0a84ff", "Energy": "#34c759",
        "Menu Bar": "#636366", "Desktop & Dock": "#48484a",
        "Search": "#5e5ce6", "Wallpaper": "#30b0c7",
        "Users": "#8e8e93", "Privacy": "#30b0c7",
        "General": "#636366", "Notifications": "#e5484d",
        "Focus": "#5e5ce6", "Screen Time": "#30b0c7",
        "Lock Screen": "#48484a", "Internet Accounts": "#0a84ff",
        "Keyboard": "#636366", "Mouse": "#8e8e93",
        "Printers & Scanners": "#48484a", "VPN": "#0a84ff",
        "Family": "#ff9f0a", "Apps": "#5e5ce6",
        "Passwords & Keys": "#48484a", "Trackpad": "#8e8e93",
        "Devices": "#30b0c7", "Security": "#e5484d",
        "Advanced": "#636366"
    })[root.pane] || "#636366"
    gradient: Gradient {
        GradientStop { position: 0; color: Qt.lighter(root.chip, 1.18) }
        GradientStop { position: 1; color: root.chip }
    }
    border.color: Qt.rgba(1, 1, 1, 0.28); border.width: 1
    Rectangle { anchors.top: parent.top; anchors.topMargin: 1
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: 6; anchors.rightMargin: 6
        height: 1; radius: 0.5
        color: Theme.reduceTransparency ? "transparent"
                                        : Qt.rgba(1, 1, 1, 0.45) }
    // Glyph ink on the chip colour: white washed out on the
    // orange/green/teal chips. Same luminance rule as
    // Theme.accentInk, applied to the chip colour.
    readonly property color glyphInk: {
        function lin(v) {
            return v <= 0.03928 ? v / 12.92
                                : Math.pow((v + 0.055) / 1.055, 2.4)
        }
        var y = 0.2126 * lin(chip.r) + 0.7152 * lin(chip.g)
              + 0.0722 * lin(chip.b)
        return y > 0.30 ? "#1c1c20" : "white"
    }
    readonly property string iconName: ({
        "Appearance": "appearance", "Accessibility": "accessibility",
        "Wi-Fi": "wifi", "Bluetooth": "bluetooth", "Sound": "sound",
        "Displays": "display", "Network": "globe", "Energy": "lightning",
        "Menu Bar": "sidebar", "Desktop & Dock": "grid",
        "Search": "search", "Wallpaper": "image", "Users": "users",
        "Privacy": "privacy", "General": "gear-six",
        "Notifications": "bell", "Focus": "focus",
        "Screen Time": "hourglass", "Lock Screen": "lock",
        "Internet Accounts": "at", "Keyboard": "keyboard",
        "Mouse": "mouse", "Printers & Scanners": "printer",
        "VPN": "vpn", "Family": "users", "Apps": "grid",
        "Passwords & Keys": "key", "Trackpad": "cursor-click",
        "Devices": "devices", "Security": "shield",
        "Advanced": "wrench"
    })[root.pane] || "gear-six"
    GlassIcon { anchors.centerIn: parent
        name: root.iconName; weight: "fill"; color: root.glyphInk
        width: Math.round(root.width * 0.66)
        height: Math.round(root.height * 0.66) }
}
