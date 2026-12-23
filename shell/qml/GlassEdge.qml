import QtQuick
import GlassShell
// Liquid Glass edge for controls/cards inside a GlassPanel:
// weaker specular top rim + inner glow + bottom shade, all from
// Theme tokens, fading before corners. Flat under Reduce
// Transparency. Fill the parent; radius mirrors the parent.
// Loader-built: under Reduce Transparency every control in the
// shell carried four invisible rects + three Gradient objects;
// now the whole edge exists only when it can show. Geometry is
// x/y/width bindings (anchor sets re-evaluated inset math on
// every resize of every control).
Item {
    id: root
    property int radius: Theme.cardRadius
    property bool strong: false
    readonly property int _r1: Math.max(0, root.radius - 1)
    readonly property int _rimMargin: Math.max(6, root.radius)
    Loader { anchors.fill: parent
        active: !Theme.reduceTransparency
        sourceComponent: Item {
            Rectangle { x: 1; y: 1
                width: parent.width - 2; height: parent.height - 2
                radius: root._r1
                gradient: Gradient {
                    GradientStop { position: 0.0; color: Theme.cardSheen }
                    GradientStop { position: 0.45; color: "transparent" }
                    GradientStop { position: 1.0; color: Theme.controlShade }
                } }
            Rectangle { x: 1; y: 1
                width: parent.width - 2; height: parent.height - 2
                radius: root._r1; color: "transparent"
                border.width: 1; border.color: Theme.innerGlow }
            Rectangle { x: root._rimMargin; y: 1
                width: parent.width - root._rimMargin * 2
                height: 1
                gradient: Gradient { orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "transparent" }
                    GradientStop { position: 0.2
                        color: root.strong ? Theme.specular
                                           : Theme.controlSpecular }
                    GradientStop { position: 0.8
                        color: root.strong ? Theme.specular
                                           : Theme.controlSpecular }
                    GradientStop { position: 1.0; color: "transparent" } } }
            // Bottom rim shade, same fade as the top rim (GlassPanel
            // parity: a card lit only from above reads flat-bottomed).
            Rectangle { x: root._rimMargin
                y: parent.height - 2
                width: parent.width - root._rimMargin * 2
                height: 1
                gradient: Gradient { orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "transparent" }
                    GradientStop { position: 0.2; color: Theme.rimBottom }
                    GradientStop { position: 0.8; color: Theme.rimBottom }
                    GradientStop { position: 1.0; color: "transparent" } } }
                // Corner reflection (Pratik Dec 23: Dock corners
                // flat clear, no reflection): specular arcs
                // wrapping all four corners, brightest top,
                // fading down sides, faint bottom counter-arc.
                // Static Canvas, resize paint only -- Dock
                // magnification/panel springs cannot jank on it.
                Canvas { anchors.fill: parent
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()
                    onPaint: {
                        var ctx = getContext("2d"); ctx.reset()
                        var r = Math.max(2, root.radius - 1)
                        var w = width, h = height
                        if (w < 8 || h < 8) return
                        ctx.lineWidth = 1.4; ctx.lineCap = "round"
                        var corners = [
                            [r + 1, r + 1, Math.PI, 0.55],
                            [w - r - 1, r + 1, -Math.PI / 2, 0.55],
                            [w - r - 1, h - r - 1, 0, 0.16],
                            [r + 1, h - r - 1, Math.PI / 2, 0.16]]
                        for (var c = 0; c < 4; ++c)
                            for (var i = 0; i < 10; ++i) {
                                var t0 = i / 10
                                var fade = c < 2
                                    ? 1 - 0.75 * Math.abs(t0 - 0.25)
                                    : 1 - 0.6 * t0
                                ctx.strokeStyle = "rgba(255,255,255,"
                                    + (corners[c][3] * fade
                                       * (Theme.light ? 1 : 0.75)) + ")"
                                ctx.beginPath()
                                ctx.arc(corners[c][0], corners[c][1], r,
                                        corners[c][2] + t0 * Math.PI / 2,
                                        corners[c][2]
                                        + (t0 + 0.1) * Math.PI / 2)
                                ctx.stroke() } } }
        } }
}
