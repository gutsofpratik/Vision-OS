import QtQuick
// Vision logo -- original glass V aperture / prism mark
// (Pratik Dec 21 2026: "vision ka logo first time user ke
// liye hello wala animation"). Two translucent blades meet
// at the focal point; the aperture dot is the light the V
// gathers. Drawn, not an image, so it stays crisp at any
// size and re-tints with appearance. Geometry mirrors
// assets/logo/vision-logo.svg (256 grid) -- keep in sync.
// First-run hello + About only: never installer (clean, no
// logo), never lock screen (minimal, no OS name).
Canvas {
    id: root
    // mono: single-ink mark (white on dark, ink on light).
    property bool mono: false
    property bool dark: true
    // Reveal 0..1 for the hello animation; 1 = settled.
    property real reveal: 1
    implicitWidth: 96
    implicitHeight: 96
    Accessible.role: Accessible.Graphic
    Accessible.name: qsTr("Vision logo")
    onMonoChanged: requestPaint()
    onDarkChanged: requestPaint()
    onRevealChanged: requestPaint()
    onWidthChanged: requestPaint()
    onHeightChanged: requestPaint()
    onPaint: {
        var ctx = getContext("2d")
        ctx.reset()
        var s = Math.min(width, height) / 256
        ctx.translate((width - 256 * s) / 2, (height - 256 * s) / 2)
        ctx.scale(s, s)
        var r = Math.max(0, Math.min(1, reveal))
        // Blades slide in from their own side as reveal grows.
        var slide = (1 - r) * 26
        ctx.globalAlpha = r
        function blade(points, fill) {
            ctx.beginPath()
            ctx.moveTo(points[0], points[1])
            for (var i = 2; i < points.length; i += 2)
                ctx.lineTo(points[i], points[i + 1])
            ctx.closePath()
            ctx.fillStyle = fill
            ctx.fill()
        }
        var ink = dark ? "#ffffff" : "#1d1d1f"
        if (mono) {
            ctx.save(); ctx.translate(-slide, 0)
            blade([28,44, 96,44, 128,128, 112,168], ink)
            ctx.restore()
            ctx.save(); ctx.translate(slide, 0)
            ctx.globalAlpha = r * 0.62
            blade([228,44, 160,44, 128,128, 144,168], ink)
            ctx.restore()
        } else {
            var gl = ctx.createLinearGradient(28, 44, 128, 168)
            gl.addColorStop(0, "#64d2ff"); gl.addColorStop(1, "#0a84ff")
            var gr = ctx.createLinearGradient(228, 44, 128, 168)
            gr.addColorStop(0, "#bf5af2"); gr.addColorStop(1, "#5e5ce6")
            ctx.save(); ctx.translate(-slide, 0)
            ctx.globalAlpha = r * 0.92
            blade([28,44, 96,44, 128,128, 112,168], gl)
            ctx.globalAlpha = r * 0.28
            blade([96,44, 128,128, 112,168, 84,84], "#ffffff")
            ctx.restore()
            ctx.save(); ctx.translate(slide, 0)
            ctx.globalAlpha = r * 0.92
            blade([228,44, 160,44, 128,128, 144,168], gr)
            ctx.restore()
        }
        // Aperture dot pops in last.
        var dotT = Math.max(0, Math.min(1, (r - 0.55) / 0.45))
        if (dotT > 0) {
            ctx.globalAlpha = dotT
            ctx.beginPath()
            ctx.arc(128, 196, 17 * (0.4 + 0.6 * dotT), 0, Math.PI * 2)
            ctx.fillStyle = mono ? ink : "#ffd60a"
            ctx.fill()
        }
        ctx.globalAlpha = 1
    }
}
