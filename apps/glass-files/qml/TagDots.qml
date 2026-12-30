import QtQuick
import GlassUI
// Finder-style tag dots (batch712, Testing batch709 F1-F10).
// Decoration, not a control: no MouseArea/focus, clicks pass
// through to the host row/cell. Colours come from the one
// table on Theme (Theme.tagColor); custom tags are grey.
// Tags are canonicalised here -- deduped case-insensitively
// (Grey = Gray), presets first in Finder order, customs after
// alphabetically -- the same definition grouping.cpp uses, so
// dots, group headers and the sidebar agree for one file.
Row {
    id: root
    property var tags: []
    // Hosts with a known width pass it; 0 = hard cap only.
    // Dots never paint over neighbours or starve the name:
    // past the cap an overflow "+n" names the rest on hover.
    property real maxWidth: 0
    // Host row is selected: dots take a stronger rim so e.g.
    // the blue dot survives accent selection (F5).
    property bool selected: false
    property bool tooltipEnabled: true
    readonly property var names: canonicalTags(root.tags)
    readonly property int count: root.names.length
    readonly property int dotSize:
        Math.max(8, Math.round(Theme.fontSize * 0.7))
    readonly property int shown:
        visibleDotCount(root.count, root.maxWidth,
                        root.dotSize, root.spacing)
    readonly property int overflow: root.count - root.shown
    visible: root.count > 0
    spacing: 3
    layoutDirection: Qt.application.layoutDirection
    Accessible.ignored: true

    // BEGIN pure tag helpers
    // Mirrors grouping.cpp cleanTag: bidi/format characters
    // stripped (ZWJ/ZWNJ kept, they carry real joining),
    // control/line-break characters become a space, and a tag
    // with nothing visible left is no tag at all.
    function cleanTag(raw) {
        var s = String(raw)
            .replace(/[\u200e\u200f\u202a-\u202e\u2066-\u2069\ufeff]/g, "")
            .replace(/[\u0000-\u001f\u007f\u2028\u2029]/g, " ")
            .replace(/\s+/g, " ").trim()
        return s
    }
    function canonicalTags(input) {
        if (!Array.isArray(input)) return []
        var presets = ["Red", "Orange", "Yellow", "Green",
                       "Blue", "Purple", "Grey"]
        var seen = {}, presetOut = [], customOut = []
        for (var i = 0; i < input.length; ++i) {
            if (typeof input[i] !== "string") continue
            var tag = cleanTag(input[i])
            if (tag.length === 0) continue
            var key = tag.toLowerCase()
            if (key === "gray") key = "grey"
            if (seen[key]) continue
            seen[key] = true
            var pi = -1
            for (var j = 0; j < presets.length; ++j)
                if (presets[j].toLowerCase() === key) pi = j
            if (pi >= 0) presetOut.push([pi, presets[pi]])
            else customOut.push(tag)
        }
        presetOut.sort(function (a, b) { return a[0] - b[0] })
        customOut.sort(function (a, b) {
            var x = a.toLowerCase(), y = b.toLowerCase()
            return x < y ? -1 : x > y ? 1 : (a < b ? -1 : a > b ? 1 : 0)
        })
        return presetOut.map(function (p) { return p[1] })
                        .concat(customOut)
    }
    // Dots that fit: hard cap 8, then the host width, keeping
    // room for the "+n" overflow label when tags are hidden.
    function visibleDotCount(count, maxWidth, dot, spacing) {
        var shown = Math.min(count, 8)
        if (maxWidth <= 0) return shown
        while (shown > 0) {
            var w = shown * dot + (shown - 1) * spacing
            if (count > shown) w += spacing + 20
            if (w <= maxWidth) break
            --shown
        }
        return shown
    }
    // END pure tag helpers

    Repeater {
        model: root.names.slice(0, root.shown)
        delegate: Rectangle {
            id: dot
            required property string modelData
            width: root.dotSize; height: root.dotSize
            radius: root.dotSize / 2
            color: Theme.tagColor(dot.modelData)
            border.color: root.selected || Theme.increaseContrast
                ? (Theme.dark ? Qt.rgba(1, 1, 1, 0.9)
                              : Qt.rgba(0, 0, 0, 0.75))
                : Theme.hairline
            border.width: root.selected ? 1.5 : 1
            Accessible.ignored: true
            Behavior on color {
                ColorAnimation { duration: Theme.fadeMs } }
            Behavior on border.color {
                ColorAnimation { duration: Theme.fadeMs } }
        }
    }
    Text {
        visible: root.overflow > 0
        text: "+" + root.overflow
        color: Theme.muted
        font.family: Theme.font; font.pixelSize: Theme.caption
        height: root.dotSize
        verticalAlignment: Text.AlignVCenter
        Accessible.ignored: true
    }
    // F4: dots are colour-only (customs all grey); hovering
    // names the tags. Passive handler -- host selection,
    // context and drag grammar is untouched.
    HoverHandler { id: hover }
    GlassTooltip {
        anchors.fill: undefined // unmanaged child of Row
        width: 0; height: 0
        text: root.names.join(", ")
        shown: hover.hovered && root.tooltipEnabled
    }
}
