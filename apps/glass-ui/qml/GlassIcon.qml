import QtQuick
// Self-import: forces the GlassUI plugin (C++ singleton IconTint)
// to load inside this module-internal file; without it every
// non-white glyph died with "IconTint is not defined" and rendered
// blank (Calculator backspace, light-mode toolbar icons) -- same
// trap GlassWindow's self-import fixes for GlassAppMenu/Prefs.
import GlassUI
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
// Exception: share/export/more/menu draw as primitives at mac
// weight (their vendored SVGs are 1px strokes / r=1 dots and
// washed out near-white on light glass at toolbar size).
// Hit areas are the parent's job (glyph box != hit box).
Item {
    id: root
    property string name: "search"
    property string weight: ""
    property color color: Theme.text
    // Optional legibility halo (menu bar over pale wallpaper,
    // batch10 P1): dark underlay copies offset 1px each way.
    // Transparent (default) = no underlay, zero cost.
    property color haloColor: "transparent"
    property real size: 16
    // Battery fill level 0-100 for name "battery"; -1 = full glyph.
    property int level: -1
    // Deprecated: old Canvas stroke width, kept for call sites.
    property real strokeWidth: 2.0
    width: size; height: size
    // batch1187 (Testing1184 F1/F5/F6/F8): normalise centrally --
    // trim/case/underscore -- never at 505 call sites; empty after
    // normalisation is silent-empty, whitespace no longer magenta.
    readonly property string _normName:
        name.trim().toLowerCase().replace(/_/g, "-")
    // Level families share one threshold table (battery/wifi/sound)
    // so menu bar, Control Centre and Settings cannot disagree.
    readonly property string _effectiveName:
        level < 0 ? _normName
        : _normName === "battery"
            ? (level <= 5 ? "battery-empty"
               : level <= 25 ? "battery-low"
               : level <= 55 ? "battery-medium"
               : level <= 85 ? "battery-high" : "battery-full")
        : _normName === "wifi"
            ? (level <= 5 ? "wifi-none"
               : level <= 35 ? "wifi-low"
               : level <= 70 ? "wifi-medium" : "wifi-high")
        : _normName === "sound"
            ? (level <= 0 ? "sound-mute"
               : level <= 40 ? "sound-low" : "sound")
            : _normName
    // hasOwnProperty: inherited JS names (toString/constructor/
    // __proto__) must be unknown -> loud magenta, never blank.
    readonly property string _glyph:
        Object.prototype.hasOwnProperty.call(IconMap.map, _effectiveName)
            ? IconMap.map[_effectiveName] : ""
    readonly property bool known: _glyph.length > 0
    readonly property bool _hasName: _normName.length > 0
    // Directional navigation glyphs mirror centrally in RTL
    // (IconMap.directional); media next/prev never flip. Callers
    // must not hand-flip names or rotation (double-flip).
    readonly property bool _rtlMirror:
        Qt.application.layoutDirection === Qt.RightToLeft
        && IconMap.directional.indexOf(_effectiveName) >= 0
    scale: _rtlMirror ? -1 : 1
    transformOrigin: Item.Center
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
                         "- add it to assets/system-icons/manifest.json, then run"
                         + " assets/system-icons/generate_icon_map.py")
        }
    }
    // Guard inline: known icons (nearly all, hundreds at startup)
    // skip the function call entirely.
    onNameChanged: if (root._unknown) root._warnUnknown()
    Component.onCompleted: if (root._unknown) root._warnUnknown()

    readonly property int _raster: Math.max(32,
        Math.ceil(root._box * 2 / 16) * 16)
    // Exact white only: the old >0.99 test silently promoted
    // near-white tints (#fefefe) to pure white. Near-white now
    // goes through IconTint and renders the tint asked for.
    readonly property bool _white:
        color.r > 0.999 && color.g > 0.999 && color.b > 0.999
    // Share/menu are drawn primitives, not the vendored SVGs:
    // share.svg strokes are 1px rects and more.svg dots are r=1
    // in a 16 box, so at toolbar size (17px) both washed out to
    // near-white on light glass next to bolder glyphs (search,
    // edit). Primitives draw at mac weight (1.6px stroke, 3.2px
    // dots in the same 16 grid) in the exact tint, alpha included.
    // "export"/"menu" are aliases for the same primitives (no
    // vendored SVG file exists for either name).
    readonly property bool _shareGlyph:
        _effectiveName === "share" || _effectiveName === "export"
    readonly property bool _moreGlyph:
        _effectiveName === "more" || _effectiveName === "menu"
    readonly property bool _primitive: _shareGlyph || _moreGlyph
    // "#rrggbb" = last 6 of the colour's string form (opaque
    // colours stringify as #rrggbb, translucent as #aarrggbb --
    // verified Qt 6.4). The array+map+closure version allocated
    // on every tint flip; white glyphs skip it entirely.
    readonly property string _hex: root._white ? ""
        : "#" + root.color.toString().slice(-6)
    Repeater {
        model: root.haloColor.a > 0.01 && root.known && !root._primitive
            ? [[0, 1], [0, -1], [1, 0], [-1, 0]] : []
        Image {
            required property var modelData
            x: modelData[0]; y: modelData[1]
            width: root.width; height: root.height
            source: IconTint.tintedSource(root._source,
                        "#" + root.haloColor.toString().slice(-6))
            opacity: root.haloColor.a
            fillMode: Image.PreserveAspectFit
            smooth: true; asynchronous: true; cache: true
            sourceSize.width: root._raster
            sourceSize.height: root._raster
        }
    }
    Image {
        id: glyph
        anchors.fill: parent
        // White glyphs (blue ON chips, dark text) load the vendored
        // file directly; any other tint loads the cached recolour.
        // Alpha rides on opacity either way (Theme.muted is
        // translucent white/black).
        source: !root.known || root._primitive ? ""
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
        visible: root.known && !root._primitive
    }
    // Drawn share/menu primitives (see _primitive above). Loader:
    // only share/export/more/menu instances pay for the rects;
    // every other glyph stays on the cached SVG path.
    Loader {
        anchors.fill: parent
        active: root.known && root._primitive
        // Self-contained component + onLoaded bindings: capturing
        // root.* inside sourceComponent is unqualified access, and
        // pragma ComponentBehavior: Bound makes the Loader fail
        // to instantiate it at runtime (verified Qt 6.4).
        onLoaded: {
            item.ink = Qt.binding(function() { return root.color })
            item.share = Qt.binding(function() { return root._shareGlyph })
            item.more = Qt.binding(function() { return root._moreGlyph })
        }
        sourceComponent: Item {
            id: prim
            property color ink: "black"
            property bool share: false
            property bool more: false
            readonly property real u: Math.min(width, height) / 16
            readonly property real ox: (width - 16 * u) / 2
            readonly property real oy: (height - 16 * u) / 2
            readonly property real stroke: Math.max(1.2, 1.6 * u)
            // Menu/ellipsis: three 3.2-unit dots (SVG was r=1).
            Rectangle {
                visible: prim.more
                width: 3.2 * prim.u; height: width; radius: width / 2
                x: prim.ox + 3.2 * prim.u - width / 2
                y: prim.oy + 8 * prim.u - height / 2
                color: prim.ink }
            Rectangle {
                visible: prim.more
                width: 3.2 * prim.u; height: width; radius: width / 2
                x: prim.ox + 8 * prim.u - width / 2
                y: prim.oy + 8 * prim.u - height / 2
                color: prim.ink }
            Rectangle {
                visible: prim.more
                width: 3.2 * prim.u; height: width; radius: width / 2
                x: prim.ox + 12.8 * prim.u - width / 2
                y: prim.oy + 8 * prim.u - height / 2
                color: prim.ink }
            // Share: open-top box + up arrow, mac grammar.
            Item {
                visible: prim.share
                anchors.fill: parent
                // Box: left/right/bottom + two top segments with a
                // gap where the arrow shaft exits.
                Rectangle { // left wall
                    x: prim.ox + 2.5 * prim.u; y: prim.oy + 7 * prim.u
                    width: prim.stroke; height: 6.5 * prim.u
                    radius: prim.stroke / 2; color: prim.ink }
                Rectangle { // right wall
                    x: prim.ox + 13.5 * prim.u - prim.stroke
                    y: prim.oy + 7 * prim.u
                    width: prim.stroke; height: 6.5 * prim.u
                    radius: prim.stroke / 2; color: prim.ink }
                Rectangle { // bottom
                    x: prim.ox + 2.5 * prim.u
                    y: prim.oy + 13.5 * prim.u - prim.stroke
                    width: 11 * prim.u; height: prim.stroke
                    radius: prim.stroke / 2; color: prim.ink }
                Rectangle { // top-left segment
                    x: prim.ox + 2.5 * prim.u; y: prim.oy + 7 * prim.u
                    width: 3 * prim.u; height: prim.stroke
                    radius: prim.stroke / 2; color: prim.ink }
                Rectangle { // top-right segment
                    x: prim.ox + 10.5 * prim.u; y: prim.oy + 7 * prim.u
                    width: 3 * prim.u; height: prim.stroke
                    radius: prim.stroke / 2; color: prim.ink }
                Rectangle { // arrow shaft
                    x: prim.ox + 8 * prim.u - prim.stroke / 2
                    y: prim.oy + 2.2 * prim.u
                    width: prim.stroke; height: 7.8 * prim.u
                    radius: prim.stroke / 2; color: prim.ink }
                Rectangle { // arrow head, left arm
                    width: 4.4 * prim.u; height: prim.stroke
                    radius: prim.stroke / 2; color: prim.ink
                    x: prim.ox + 8 * prim.u - width + prim.stroke / 2
                    y: prim.oy + 2.2 * prim.u
                    rotation: -45
                    transformOrigin: Item.Right }
                Rectangle { // arrow head, right arm
                    width: 4.4 * prim.u; height: prim.stroke
                    radius: prim.stroke / 2; color: prim.ink
                    x: prim.ox + 8 * prim.u - prim.stroke / 2
                    y: prim.oy + 2.2 * prim.u
                    rotation: 45
                    transformOrigin: Item.Left }
            }
        }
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
                color: "#ff00ff"; font.bold: true; font.family: Theme.font
                font.pixelSize: Math.max(10, parent.height * 0.8)
            }
        }
    }
}
