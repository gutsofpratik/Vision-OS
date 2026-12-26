import QtQuick
// Columns3, the prototype's Tile icon (glass-os-prototype,
// lucide Columns3): viewBox 0 0 24 24, fill none, stroke
// currentColor, stroke-width 2, round caps/joins; rect
// x3 y3 w18 h18 rx2; path M9 3v18; path M15 3v18. Drawn
// exactly -- Pratik Dec 23: "that same icon should be added
// here", no invented align glyphs.
Canvas {
    id: root
    property color color: Theme.text
    width: 18; height: 18
    // Disabled ancestor fades the glyph with its host
    // (testing389 F5); fixed-size/inactive mute via the
    // host colour binding, generic disabled via opacity.
    opacity: enabled ? 1 : 0.45
    onColorChanged: root.requestPaint()
    // Negative size clamps to 0, never a negative paint
    // scale (testing389 F6).
    onWidthChanged: {
        if (root.width < 0) root.width = 0
        root.requestPaint()
    }
    onHeightChanged: {
        if (root.height < 0) root.height = 0
        root.requestPaint()
    }
    onPaint: {
        const ctx = root.getContext("2d")
        ctx.reset()
        const s = Math.max(0,
            Math.min(root.width, root.height) / 24)
        if (s <= 0) return
        // Centre the square glyph in a non-square cell
        // (testing389 F2): translate in device px BEFORE
        // scaling, so the offset is not itself scaled.
        ctx.translate((root.width - 24 * s) / 2,
                      (root.height - 24 * s) / 2)
        ctx.scale(s, s)
        ctx.strokeStyle = root.color
        ctx.lineWidth = 2
        ctx.lineCap = "round"
        ctx.lineJoin = "round"
        ctx.beginPath()
        ctx.moveTo(5, 3)
        ctx.lineTo(19, 3); ctx.arcTo(21, 3, 21, 5, 2)
        ctx.lineTo(21, 19); ctx.arcTo(21, 21, 19, 21, 2)
        ctx.lineTo(5, 21); ctx.arcTo(3, 21, 3, 19, 2)
        ctx.lineTo(3, 5); ctx.arcTo(3, 3, 5, 3, 2)
        ctx.closePath(); ctx.stroke()
        ctx.beginPath()
        ctx.moveTo(9, 3); ctx.lineTo(9, 21)
        ctx.moveTo(15, 3); ctx.lineTo(15, 21)
        ctx.stroke()
    }
}
