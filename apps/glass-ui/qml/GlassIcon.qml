import QtQuick
import "IconMap.js" as IconMap
// Glass system glyph: Phosphor Icons (MIT, pinned subset vendored in
// assets/system-icons/phosphor/, embedded as Qt resources by
// glass-ui CMake). One component for shell + apps; Vision names are
// the API, glyphs are Phosphor (docs/LIQUID_GLASS_AND_ICONS_RESEARCH
// §3). Vendored SVGs carry placeholder-white fill because Qt SVG
// ignores currentColor; the tint swaps that white for the exact
// `color` in the SVG text (IconMap.tintedSource, cached). NOT a
// MultiEffect colorization: the shader renders nothing under the
// software RHI backend, so every non-white glyph (muted Nearby /
// Mirroring / chevrons, Now Playing music) vanished on VM/no-GPU
// sessions -- proven in the Dec 19 desktop proof re-render.
// Weight: "" = by size (bold <24px, regular >=24px); pass "fill" for
// status/selected/ON and Settings chips, "bold"/"regular" to force.
// Hit areas are the parent's job (glyph box != hit box).
Item {
    id: root
    // Decorative: the parent control/row carries the name
    // (icon-only buttons label themselves); an unnamed Image
    // in the AT tree was pure noise per row.
    Accessible.ignored: true
    property string name: "search"
    property string weight: ""
    property color color: Theme.text
    property real size: 16
    // Battery fill level 0-100 for name "battery"; -1 = full glyph.
    property int level: -1
    // Deprecated: old Canvas stroke width. Kept so existing call
    // sites keep loading; Phosphor weights replace it.
    property real strokeWidth: 2.0
    // Finite size: size:NaN/negative poisoned width/height
    // (layout NaN in every parent row). Explicit width/
    // height from callers still override these bindings.
    width: isFinite(size) ? Math.max(0, size) : 16
    height: isFinite(size) ? Math.max(0, size) : 16
    // Names/weights are a lower-case API; a caller "Search" /
    // "Fill" used to miss the map and render the magenta ?.
    readonly property string _name: name.trim().toLowerCase()
    readonly property string _weightIn: weight.trim().toLowerCase()
    readonly property bool _visionOriginal:
        _name === "stage" || _name === "backup" || _name === "capslock"
    // Level clamped: a caller 140 / -40 (percent math upstream)
    // picked full/empty by accident of the comparisons, not intent.
    readonly property int _level: isFinite(level)
        ? Math.max(0, Math.min(100, level)) : 100
    readonly property string _effectiveName:
        _name === "battery" && isFinite(level) && level >= 0
            ? (_level <= 5 ? "battery-empty"
               : _level <= 25 ? "battery-low"
               : _level <= 55 ? "battery-medium"
               : _level <= 85 ? "battery-high" : "battery-full")
            : _name
    readonly property string _glyph: IconMap.map[_effectiveName] || ""
    readonly property bool known: _visionOriginal || _glyph.length > 0
    readonly property bool _hasName: _name.length > 0
    readonly property bool _unknown: !known && _hasName
    // One box measure shared by weight choice + raster size (both
    // used to re-run Math.max(width, height) per resize tick).
    readonly property real _box: isFinite(width) && isFinite(height)
        ? Math.max(0, width, height) : 0
    readonly property string _weight:
        _weightIn === "bold" || _weightIn === "fill"
                || _weightIn === "regular"
            ? _weightIn
            : (_box >= 24 ? "regular" : "bold")
    readonly property string _source: !known ? ""
        : _visionOriginal
            ? "qrc:/glass-ui/system-icons/vision/" + _name + ".svg"
            : "qrc:/glass-ui/system-icons/" + _weight + "/" + _glyph + ".svg"

    // Warn once per unknown name: list delegates rebind name on
    // recycle, and the old pair warned on every rebind.
    property string _warnedName: ""
    function _warnUnknown() {
        if (_hasName && !known && _warnedName !== name) {
            _warnedName = name
            console.warn("GlassIcon: unknown icon name", name,
                         "- add it to assets/system-icons/phosphor/manifest.json")
        }
    }
    // Guard inline: known icons (nearly all, hundreds at startup)
    // skip the function call entirely.
    onNameChanged: if (root._unknown) root._warnUnknown()
    Component.onCompleted: if (root._unknown) root._warnUnknown()

    // ceil(box/8)*16 == 2x box quantised to 16px steps.
    // Capped: a caller passing size:4000 rasterised an 8000px SVG.
    readonly property int _raster: Math.min(512, Math.max(32,
        Math.ceil(root._box / 8) * 16))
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
        width: parent.width; height: parent.height
        // White glyphs (blue ON chips, dark text) load the vendored
        // file directly; any other tint loads the cached recolour.
        // Alpha rides on opacity either way (Theme.muted is
        // translucent white/black).
        // Zero-size box (collapsed row): do not decode at all.
        source: !root.known || root._box <= 0 ? ""
            : root._white ? root._source
            : IconMap.tintedSource(root._source, root._hex)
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
        visible: root.known && root._box > 0
        Accessible.ignored: true
    }
    // Loud dev fallback: unknown names must never silently render as
    // a quiet ring/letter again (audit §2). Magenta ? = fix the name.
    // Loader: the fallback Rectangle+Text used to be instantiated
    // for every known icon too.
    Loader {
        width: parent.width; height: parent.height
        active: root._unknown
        sourceComponent: Rectangle {
            color: "transparent"
            border.color: "#ff00ff"; border.width: 2
            Text {
                x: (parent.width - width) / 2
                y: (parent.height - height) / 2; text: "?"
                color: "#ff00ff"; font.bold: true
                font.pixelSize: Math.max(10,
                    (isFinite(parent.height) ? parent.height : 0) * 0.8)
            }
        }
    }
}
