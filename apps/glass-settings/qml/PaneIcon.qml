import QtQuick
import GlassUI
// Sidebar icon chip: white MacTahoe symbolic glyph on a coloured
// rounded square, same optical size for every pane (Theme sidebar
// chip tokens; macOS Settings grammar is white-on-colour for every
// chip). `pane` is the stable untranslated pane id (backend
// panes()/paneGroups() identity, never the localised label), so a
// non-English locale cannot collapse every chip to the fallback.
// An unknown id warns loudly instead of silently impersonating
// General. Decorative: the owning row carries the accessible name.
Rectangle {
    id: root
    property string pane: ""
    // Settings sidebar passes 24 (audit target, 30px row);
    // other callers keep the shared Theme chip. One size input:
    // width/height/radius/strip/glyph all derive from it, clamped
    // so a tiny or huge request cannot break the geometry.
    property int chipSize: Theme.sidebarChip
    // Row is the current pane: the selection fill can equal the
    // chip colour (default accent = blue chips), so the chip
    // carries its own ring + slight darkening to stay readable.
    property bool selected: false
    // Inactive window / disabled row mute the chip in step with
    // the label (mac grammar); no disabled pane exists yet, the
    // input is ready for one.
    property bool windowActive: true
    property bool chipEnabled: true
    readonly property bool _muted: !windowActive || !chipEnabled
    readonly property int _size: Math.max(16, Math.min(64, chipSize))
    width: _size; height: _size
    radius: Math.max(2, Math.round(
        _size * Theme.sidebarChipRadius / Theme.sidebarChip))
    antialiasing: true
    Accessible.ignored: true
    opacity: _muted ? 0.55 : 1.0

    // Hoisted readonly maps (batch857): the object literals used
    // to rebuild on every pane rebind across 31+ delegates.
    // Chip grounds are darkened so the white glyph holds
    // >= 4.5:1 even at the lighter gradient top; no per-pane
    // dark-ink flip (mac chips are white-on-colour throughout).
    readonly property var _colours: ({
        "Appearance": "#3a3a3c", "Accessibility": "#0057b8",
        "Wi-Fi": "#0057b8", "Bluetooth": "#244fd0",
        "Sound": "#b81c28", "Displays": "#17652c",
        "Network": "#005f8f", "Energy": "#17652c",
        "Menu Bar": "#48484a", "Desktop & Dock": "#3a3a3c",
        "Search": "#403eb0", "Wallpaper": "#0a6575",
        "Users": "#5f5f66", "Privacy": "#0a6575",
        "General": "#48484a", "Notifications": "#b81c28",
        "Focus": "#403eb0", "Screen Time": "#0a6575",
        "Lock Screen": "#3a3a3c", "Internet Accounts": "#0057b8",
        "Keyboard": "#48484a", "Mouse": "#5f5f66",
        "Printers & Scanners": "#3a3a3c", "VPN": "#0057b8",
        "Family": "#964d00", "Apps": "#403eb0",
        "Passwords & Keys": "#3a3a3c", "Trackpad": "#5f5f66",
        "Devices": "#0a6575", "Security": "#b81c28",
        "Advanced": "#48484a", "Software Update": "#48484a"
    })
    readonly property var _glyphs: ({
        "Appearance": "appearance", "Accessibility": "accessibility",
        "Wi-Fi": "wifi", "Bluetooth": "bluetooth", "Sound": "sound",
        "Displays": "display", "Network": "globe", "Energy": "lightning",
        "Menu Bar": "sidebar", "Desktop & Dock": "app-window",
        "Search": "search", "Wallpaper": "image", "Users": "user",
        "Privacy": "privacy", "General": "gear-six",
        "Notifications": "bell", "Focus": "focus",
        "Screen Time": "hourglass", "Lock Screen": "lock",
        "Internet Accounts": "at", "Keyboard": "keyboard",
        "Mouse": "mouse", "Printers & Scanners": "printer",
        "VPN": "vpn", "Family": "users", "Apps": "grid",
        "Passwords & Keys": "key", "Trackpad": "cursor-click",
        "Devices": "devices", "Security": "shield",
        "Advanced": "wrench", "Software Update": "downloads"
    })
    readonly property bool _known: _colours[pane] !== undefined
    readonly property color chip: _known ? _colours[pane] : "#48484a"
    // Muted chips desaturate toward grey as well as fading, so an
    // inactive window does not keep full-saturation chips.
    readonly property color _base: {
        var c = selected ? Qt.darker(chip, 1.12) : chip
        if (!_muted) return c
        var g = 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b
        return Qt.rgba(c.r + (g - c.r) * 0.65,
                       c.g + (g - c.g) * 0.65,
                       c.b + (g - c.b) * 0.65, 1)
    }
    // Reduce Transparency flattens the chip to its solid ground
    // (no lighter-top gradient, no specular strip); the opaque
    // chip itself is untouched by Tinted/Clear (material law).
    gradient: Gradient {
        GradientStop { position: 0
            color: Theme.reduceTransparency ? root._base
                                            : Qt.lighter(root._base, 1.18) }
        GradientStop { position: 1; color: root._base }
    }
    // Selected: strong white ring delineates the chip against an
    // accent selection of the same colour. Increase Contrast:
    // a real edge in both appearances instead of the faint white
    // border that vanished on a light sidebar.
    border.width: selected || Theme.increaseContrast ? 1.5 : 1
    border.color: selected ? Qt.rgba(1, 1, 1, 0.9)
                  : Theme.increaseContrast
                    ? (Theme.dark ? Qt.rgba(1, 1, 1, 0.8)
                                  : Qt.rgba(0, 0, 0, 0.55))
                    : Qt.rgba(1, 1, 1, 0.28)
    Rectangle { anchors.top: parent.top; anchors.topMargin: 1
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: Math.round(root._size * 0.25)
        anchors.rightMargin: Math.round(root._size * 0.25)
        height: 1; radius: 0.5; antialiasing: true
        color: Theme.edgesOn ? Qt.rgba(1, 1, 1, 0.45) : "transparent" }
    readonly property color glyphInk: "white"
    readonly property string iconName:
        _known ? _glyphs[pane] : "gear-six"
    property string _warnedFor: ""
    function _warnUnknown() {
        if (_known || pane.length === 0 || _warnedFor === pane) return
        _warnedFor = pane
        console.warn("PaneIcon: unknown pane id '" + pane
                     + "' -- chip identity missing, add it to"
                     + " PaneIcon maps (stable untranslated id)")
    }
    Component.onCompleted: _warnUnknown()
    onPaneChanged: _warnUnknown()
    GlassIcon { anchors.centerIn: parent
        Accessible.ignored: true
        name: root.iconName; color: root.glyphInk
        width: Math.min(root._size - 4, Math.round(root._size * 0.66))
        height: Math.min(root._size - 4, Math.round(root._size * 0.66)) }
}
