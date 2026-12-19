import QtQuick
import "IconMap.js" as IconMap
// Glass system glyph: MacTahoe symbolic icons (GPL-3.0, vendored
// subset assets/system-icons/mactahoe/, embedded as Qt resources by
// glass-ui CMake). ONE family with the MacTahoe app icons — sidebar,
// menu bar, Control Centre, Settings, toolbars, dialogs all draw
// MacTahoe symbolic; no second icon set. Vision names are the API. Vendored SVGs carry placeholder-white fill because Qt SVG
// ignores currentColor; the tint swaps that white for the exact
// `color` in the SVG text (IconTint C++ singleton, cached; the
// old JS XHR-to-qrc read always failed and fell back to white --
// invisible in light mode). Failure is a loud magenta "?", never
// white. NOT a
// MultiEffect colorization: the shader renders nothing under the
// software RHI backend, so every non-white glyph (muted Nearby /
// Mirroring / chevrons, Now Playing music) vanished on VM/no-GPU
// sessions -- proven in the Dec 19 desktop proof re-render.
// Weight: accepted for API compatibility; MacTahoe symbolic ships
// one weight, so it no longer selects a different glyph file.
// Hit areas are the parent's job (glyph box != hit box).
Item {
    id: root
    property string name: "search"
    property string weight: ""
    property color color: Theme.text
    property real size: 16
    // Battery fill level 0-100 for name "battery"; -1 = full glyph.
    property int level: -1
    // Deprecated: old Canvas stroke width, kept for call sites.
    property real strokeWidth: 2.0
    width: size; height: size
    readonly property string _effectiveName:
        name === "battery" && level >= 0
            ? (level <= 5 ? "battery-empty"
               : level <= 25 ? "battery-low"
               : level <= 55 ? "battery-medium"
               : level <= 85 ? "battery-high" : "battery-full")
            : name
    readonly property string _glyph: IconMap.map[_effectiveName] || ""
    readonly property bool known: _glyph.length > 0
    readonly property bool _hasName: name.length > 0
    readonly property bool _unknown: !known && _hasName
    readonly property real _box: Math.max(width, height)
    readonly property string _source: !known ? ""
        : "qrc:/glass-ui/system-icons/" + _effectiveName + ".svg"

    // Warn once per unknown name: list delegates rebind name on
    // recycle, and the old pair warned on every rebind.
    property string _warnedName: ""
    function _warnUnknown() {
        if (_hasName && !known && _warnedName !== name) {
            _warnedName = name
            console.warn("GlassIcon: unknown icon name", name,
                         "- add it to assets/system-icons/manifest.json")
        }
    }
    // Guard inline: known icons (nearly all, hundreds at startup)
    // skip the function call entirely.
    onNameChanged: if (root._unknown) root._warnUnknown()
    Component.onCompleted: if (root._unknown) root._warnUnknown()

    readonly property int _raster: Math.max(32,
        Math.ceil(root._box * 2 / 16) * 16)
    readonly property bool _white:
        color.r > 0.99 && color.g > 0.99 && color.b > 0.99
    // "#rrggbb" = last 6 of the colour's string form (opaque
    // colours stringify as #rrggbb, translucent as #aarrggbb --
    // verified Qt 6.4). The array+map+closure version allocated
    // on every tint flip; white glyphs skip it entirely.
    readonly property string _hex: root._white ? ""
        : "#" + root.color.toString().slice(-6)
    Image {
        id: glyph
        anchors.fill: parent
        // White glyphs (blue ON chips, dark text) load the vendored
        // file directly; any other tint loads the cached recolour.
        // Alpha rides on opacity either way (Theme.muted is
        // translucent white/black).
        source: !root.known ? ""
            : root._white ? root._source
            : IconTint.tintedSource(root._source, root._hex)
        opacity: root.color.a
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
        visible: root.known
    }
    // Loud dev fallback: unknown names must never silently render as
    // a quiet ring/letter again (audit §2). Magenta ? = fix the name.
    // Loader: the fallback Rectangle+Text used to be instantiated
    // for every known icon too.
    Loader {
        anchors.fill: parent
        active: root._unknown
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
