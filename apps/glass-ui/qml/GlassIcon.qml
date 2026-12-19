import QtQuick
import QtQuick.Effects
// Glass system glyph: Phosphor Icons (MIT, pinned subset vendored in
// assets/system-icons/phosphor/, embedded as Qt resources by
// glass-ui CMake). One component for shell + apps; Vision names are
// the API, glyphs are Phosphor (docs/LIQUID_GLASS_AND_ICONS_RESEARCH
// §3). Vendored SVGs carry placeholder-white fill because Qt SVG
// ignores currentColor; MultiEffect colorization tints the white
// glyph to the exact `color` (dark/light/blue-ON/white-on-chip).
// Weight: "" = by size (bold <24px, regular >=24px); pass "fill" for
// status/selected/ON and Settings chips, "bold"/"regular" to force.
// Hit areas are the parent's job (glyph box != hit box).
Item {
    id: root
    property string name: "search"
    property string weight: ""
    property color color: Theme.text
    property real size: 16
    // Battery fill level 0-100 for name "battery"; -1 = full glyph.
    property int level: -1
    // Deprecated: old Canvas stroke width. Kept so existing call
    // sites keep loading; Phosphor weights replace it.
    property real strokeWidth: 2.0
    width: size; height: size

    readonly property var _map: ({
        "accessibility": "person-arms-spread", "airplane": "airplane", "app-window": "app-window", "appearance": "circle-half",
        "archive": "archive", "at": "at", "battery": "battery-full", "battery-charging": "battery-charging",
        "battery-empty": "battery-empty", "battery-full": "battery-full", "battery-high": "battery-high", "battery-low": "battery-low",
        "battery-medium": "battery-medium", "battery-warning": "battery-warning", "bell": "bell", "bell-off": "bell-slash",
        "bluetooth": "bluetooth", "bluetooth-off": "bluetooth-slash", "brightness": "sun-dim", "calculator": "calculator",
        "calendar": "calendar", "camera": "camera", "check": "check", "chevron-down": "caret-down",
        "chevron-left": "caret-left", "chevron-right": "caret-right", "chevron-up": "caret-up", "clock": "clock",
        "cloud": "cloud", "collections": "squares-four", "columns": "columns", "control-centre": "sliders-horizontal",
        "copy": "copy", "copy-stack": "files", "cursor-click": "cursor-click", "devices": "devices",
        "disc": "disc", "disk": "hard-drive", "display": "monitor", "download": "download-simple",
        "downloads": "download-simple", "drag": "hand-grabbing", "duplicates": "files", "edit": "pencil-simple",
        "eject": "eject", "expand": "arrows-out", "eye": "eye", "eye-off": "eye-slash",
        "file": "file", "filter": "funnel", "first-aid": "first-aid", "flag": "flag",
        "flashlight": "flashlight", "focus": "moon", "folder": "folder", "gallery": "images",
        "gear": "gear", "gear-six": "gear-six", "globe": "globe", "grid": "squares-four",
        "heart": "heart", "help": "question", "home": "house", "hourglass": "hourglass",
        "image": "image", "import": "download-simple", "info": "info", "key": "key",
        "keyboard": "keyboard", "library": "books", "lightning": "lightning", "list": "list",
        "livetext": "scan", "lock": "lock", "lyrics": "list-dashes", "map": "map-trifold",
        "mic": "microphone", "mini": "picture-in-picture", "minus": "minus", "mirror": "screencast",
        "monitor": "pulse", "more": "dots-three", "mouse": "mouse", "music": "music-note",
        "mute": "speaker-simple-slash", "nearby": "broadcast", "next": "skip-forward", "note": "note",
        "paste": "clipboard-text", "pause": "pause", "pen": "pen", "people": "users",
        "play": "play", "plus": "plus", "power": "power", "prev": "skip-back",
        "printer": "printer", "privacy": "shield-check", "queue": "queue", "radio": "radio",
        "recents": "clock-counter-clockwise", "redo": "arrow-clockwise", "refresh": "arrows-clockwise", "repeat": "repeat",
        "save": "floppy-disk", "screenshot": "frame-corners", "search": "magnifying-glass", "share": "export",
        "shield": "shield", "shuffle": "shuffle", "sidebar": "sidebar-simple", "sort": "sort-ascending",
        "sort-ascending": "sort-ascending", "sort-descending": "sort-descending", "sound": "speaker-simple-high", "sound-low": "speaker-simple-low",
        "sound-mute": "speaker-simple-slash", "split-below": "split-horizontal", "split-right": "split-vertical", "star": "star",
        "stop": "stop", "store": "storefront", "sun": "sun", "tag": "tag",
        "terminal": "terminal-window", "translate": "translate", "trash": "trash", "undo": "arrow-counter-clockwise",
        "user": "user", "users": "users", "video": "video-camera", "vpn": "shield",
        "warning": "warning", "weather": "cloud-sun", "widgets": "squares-four", "wifi": "wifi-high",
        "wifi-high": "wifi-high", "wifi-low": "wifi-low", "wifi-medium": "wifi-medium", "wifi-none": "wifi-none",
        "wifi-off": "wifi-slash", "wrench": "wrench", "x": "x"
    })
    readonly property bool _visionOriginal:
        name === "stage" || name === "backup" || name === "capslock"
    readonly property string _effectiveName:
        name === "battery" && level >= 0
            ? (level <= 5 ? "battery-empty"
               : level <= 25 ? "battery-low"
               : level <= 55 ? "battery-medium"
               : level <= 85 ? "battery-high" : "battery-full")
            : name
    readonly property string _glyph: _map[_effectiveName] || ""
    readonly property bool known: _visionOriginal || _glyph.length > 0
    readonly property string _weight:
        weight === "bold" || weight === "fill" || weight === "regular"
            ? weight
            : (Math.max(width, height) >= 24 ? "regular" : "bold")
    readonly property string _source: !known ? ""
        : _visionOriginal
            ? "qrc:/glass-ui/system-icons/vision/" + name + ".svg"
            : "qrc:/glass-ui/system-icons/" + _weight + "/" + _glyph + ".svg"

    onNameChanged: if (name.length > 0 && !known)
        console.warn("GlassIcon: unknown icon name", name,
                     "- add it to assets/system-icons/phosphor/manifest.json")
    Component.onCompleted: if (name.length > 0 && !known)
        console.warn("GlassIcon: unknown icon name", name)

    Image {
        id: glyph
        anchors.fill: parent
        source: root._source
        fillMode: Image.PreserveAspectFit
        smooth: true
        // Render the SVG at 2x the glyph box so HiDPI stays crisp.
        sourceSize.width: Math.max(32, root.width * 2)
        sourceSize.height: Math.max(32, root.height * 2)
        visible: false
    }
    MultiEffect {
        anchors.fill: parent
        source: glyph
        visible: root.known
        colorization: 1.0
        colorizationColor: root.color
    }
    // Loud dev fallback: unknown names must never silently render as
    // a quiet ring/letter again (audit §2). Magenta ? = fix the name.
    Rectangle {
        anchors.fill: parent
        visible: !root.known && root.name.length > 0
        color: "transparent"
        border.color: "#ff00ff"; border.width: 2
        Text {
            anchors.centerIn: parent; text: "?"
            color: "#ff00ff"; font.bold: true
            font.pixelSize: Math.max(10, parent.height * 0.8)
        }
    }
}
