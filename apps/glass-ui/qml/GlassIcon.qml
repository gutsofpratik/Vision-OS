import QtQuick
import QtQuick.Effects
import "IconMap.js" as IconMap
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
    readonly property bool _visionOriginal:
        name === "stage" || name === "backup" || name === "capslock"
    readonly property string _effectiveName:
        name === "battery" && level >= 0
            ? (level <= 5 ? "battery-empty"
               : level <= 25 ? "battery-low"
               : level <= 55 ? "battery-medium"
               : level <= 85 ? "battery-high" : "battery-full")
            : name
    readonly property string _glyph: IconMap.map[_effectiveName] || ""
    readonly property bool known: _visionOriginal || _glyph.length > 0
    readonly property string _weight:
        weight === "bold" || weight === "fill" || weight === "regular"
            ? weight
            : (Math.max(width, height) >= 24 ? "regular" : "bold")
    readonly property string _source: !known ? ""
        : _visionOriginal
            ? "qrc:/glass-ui/system-icons/vision/" + name + ".svg"
            : "qrc:/glass-ui/system-icons/" + _weight + "/" + _glyph + ".svg"

    // Warn once per unknown name: list delegates rebind name on
    // recycle, and the old pair warned on every rebind.
    property string _warnedName: ""
    function _warnUnknown() {
        if (name.length > 0 && !known && _warnedName !== name) {
            _warnedName = name
            console.warn("GlassIcon: unknown icon name", name,
                         "- add it to assets/system-icons/phosphor/manifest.json")
        }
    }
    onNameChanged: root._warnUnknown()
    Component.onCompleted: root._warnUnknown()

    Image {
        id: glyph
        anchors.fill: parent
        source: root._source
        fillMode: Image.PreserveAspectFit
        smooth: true
        asynchronous: true
        cache: true
        // Render the SVG at 2x the glyph box so HiDPI stays crisp,
        // quantised to 16px steps: a glyph inside a resizing/
        // animating parent used to re-rasterise the SVG every frame
        // as its box changed by fractions of a pixel.
        sourceSize.width: root._raster
        sourceSize.height: root._raster
        // Vendored SVGs are placeholder-white: a white icon needs no
        // MultiEffect shader pass at all (common on blue ON chips).
        visible: root.known && root._white
    }
    readonly property int _raster: Math.max(32,
        Math.ceil(Math.max(root.width, root.height) * 2 / 16) * 16)
    readonly property bool _white:
        color.r > 0.99 && color.g > 0.99 && color.b > 0.99
        && color.a > 0.99
    // Shader item exists only when tinting is actually needed:
    // white glyphs and unknown names carry no MultiEffect at all
    // (every icon in every list used to instantiate one).
    Loader {
        anchors.fill: parent
        active: root.known && !root._white
        // Alpha must ride on opacity, never inside colorizationColor:
        // a translucent tint (Theme.muted, alpha < 1) colourised to
        // nothing -- the empty Nearby/Mirroring/chevron circles and
        // missing Now Playing music glyph in the Dec 19 desktop
        // proof. Strip alpha for the shader, apply it as opacity.
        opacity: root.color.a
        sourceComponent: MultiEffect {
            source: glyph
            colorization: 1.0
            colorizationColor: Qt.rgba(root.color.r, root.color.g,
                                       root.color.b, 1.0)
        }
    }
    // Loud dev fallback: unknown names must never silently render as
    // a quiet ring/letter again (audit §2). Magenta ? = fix the name.
    // Loader: the fallback Rectangle+Text used to be instantiated
    // for every known icon too.
    Loader {
        anchors.fill: parent
        active: !root.known && root.name.length > 0
        sourceComponent: Rectangle {
            color: "transparent"
            border.color: "#ff00ff"; border.width: 2
            Text {
                anchors.centerIn: parent; text: "?"
                color: "#ff00ff"; font.bold: true
                font.pixelSize: Math.max(10, parent.height * 0.8)
            }
        }
    }
}
