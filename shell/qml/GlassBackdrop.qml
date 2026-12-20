// In-scene glass backdrop for the Dock plate (Pratik Dec 20:
// "blur or refraction alag hai unke or hamare isme sirf clear
// nhi hai" -- the video Dock blurs and bends the wallpaper,
// ours was a sharp alpha-0.04 plate). ShaderEffect/MultiEffect
// render nothing under the software RHI backend (GlassIcon
// trap, proven Dec 19), so this is Canvas: gaussian tap
// accumulation over the wallpaper region the plate covers
// (aligned to the desktop wallpaper, so stripes continue
// through the plate, softened), then rim strips sampled
// toward the plate centre with the OverShifted profile --
// the same bezel/rim recipe the KWin effect composites
// cross-window. Measured on video f-0010 (same wallpaper):
// stripe edge 10-90% width ~6px outside -> ~8-9px inside the
// top rim (added sigma ~2-3px), bottom-rim boundary displaced
// ~+9px where the stripe crosses the rim (rim sample shift
// ~10-12px), interior colours washed/desaturated vs the raw
// wallpaper. Tokens: Theme.dockBlurSigma/Bezel/RimShift/
// Saturation. When the KWin effect is actually painting the
// Dock (heartbeat file, ShellPrefs.glassEffectDockActive)
// Dock.qml disables this layer -- one blur, never double;
// the compositor path also blurs app windows behind the
// Dock, which a wallpaper copy cannot.
import QtQuick

Item {
    id: root
    // Wallpaper file:// URL ("" = no backdrop, plate veil only).
    property string source: ""
    // "fill" = PreserveAspectCrop like Wallpaper.qml, else stretch.
    property string fill: "fill"
    // Desktop geometry the wallpaper is aligned to, and where
    // this plate's top-left sits on that desktop (logical px).
    property real screenW: 0
    property real screenH: 0
    property real plateX: 0
    property real plateY: 0
    property real radius: 22
    property real blurSigma: Theme.dockBlurSigma
    property real bezel: Theme.dockBezel
    property real rimShift: Theme.dockRimShift
    property real saturation: Theme.dockSaturation
    property bool painted: false
    readonly property bool ready: root.source !== ""
        && root.screenW > 0 && root.screenH > 0
        && root.width > 4 && root.height > 4
        && probe.status === Image.Ready
    // Margin around the plate in the pre-blurred layer: blur
    // kernel reach + rim sample travel, so edge pixels blend
    // wallpaper from outside the plate like real glass.
    readonly property real margin: Math.ceil(root.rimShift
                                             + root.blurSigma * 2.5)
    visible: root.ready

    // Natural size probe: implicit size must be the image's
    // own pixels (Canvas drawImage source rects are natural
    // px; a sourceSize cap shrank the rect to a dark corner
    // stretched over the plate, Dec 20 proof). Same process
    // as the wallpaper window, so the decode is cache-shared.
    Image { id: probe; visible: false; asynchronous: true
        source: root.source
        onStatusChanged: root.schedule() }
    onSourceChanged: { if (root.source !== "")
                           blurCanvas.loadImage(root.source)
                       root.schedule() }
    // Initial source arrives with creation, no change signal.
    Component.onCompleted: { if (root.source !== "")
                                 blurCanvas.loadImage(root.source)
                             root.schedule() }
    onWidthChanged: root.schedule()
    onHeightChanged: root.schedule()
    onPlateXChanged: root.schedule()
    onPlateYChanged: root.schedule()
    onScreenWChanged: root.schedule()
    onScreenHChanged: root.schedule()
    onRadiusChanged: root.schedule()
    // Debounced: auto-hide slide / resize springs move the
    // plate every frame; the blurred copy riding along for
    // 120ms is invisible, repainting per frame is not.
    Timer { id: debounce; interval: 120
            onTriggered: root.repaint() }
    function schedule() { if (root.ready) debounce.restart() }
    function repaint() {
        if (!root.ready || !blurCanvas.isImageLoaded(root.source))
            return
        blurCanvas.requestPaint()
    }
    // OverShifted exponential profile, same as
    // glass_composite.frag: t=1 at the edge, 0 at bezel inner.
    function strength(t) {
        return (Math.exp(-2.6 * (1 - t)) - 0.07427358) / 0.92572642
    }
    // Wallpaper source rect (natural px) for a desktop rect.
    function sourceRect(dx, dy, dw, dh) {
        var iw = probe.implicitWidth, ih = probe.implicitHeight
        if (root.fill !== "fill")
            return [dx / root.screenW * iw, dy / root.screenH * ih,
                    dw / root.screenW * iw, dh / root.screenH * ih]
        var s = Math.max(root.screenW / iw, root.screenH / ih)
        var ox = (root.screenW - iw * s) / 2
        var oy = (root.screenH - ih * s) / 2
        return [(dx - ox) / s, (dy - oy) / s, dw / s, dh / s]
    }

    Canvas { id: blurCanvas; visible: false
        width: Math.max(1, root.width + 2 * root.margin)
        height: Math.max(1, root.height + 2 * root.margin)
        onImageLoaded: root.repaint()
        onPaint: {
            if (!root.ready) return
            var ctx = getContext("2d")
            ctx.reset()
            ctx.imageSmoothingEnabled = true
            ctx.imageSmoothingQuality = "high"
            try { ctx.filter = "saturate(" + root.saturation + ")" }
            catch (e) { /* older Canvas: veil still washes */ }
            var sr = root.sourceRect(root.plateX - root.margin,
                                     root.plateY - root.margin,
                                     width, height)
            // Clamp to the image: a source rect spilling past
            // the wallpaper edge (Dock at the screen bottom,
            // crop scale) makes Qt drop the whole drawImage.
            var iw = probe.implicitWidth, ih = probe.implicitHeight
            var dx = 0, dy = 0, dw = width, dh = height
            if (sr[0] < 0) { dx = -sr[0] / sr[2] * width
                             dw -= dx; sr[2] += sr[0]; sr[0] = 0 }
            if (sr[1] < 0) { dy = -sr[1] / sr[3] * height
                             dh -= dy; sr[3] += sr[1]; sr[1] = 0 }
            if (sr[0] + sr[2] > iw) { dw *= (iw - sr[0]) / sr[2]
                                      sr[2] = iw - sr[0] }
            if (sr[1] + sr[3] > ih) { dh *= (ih - sr[1]) / sr[3]
                                      sr[3] = ih - sr[1] }
            if (sr[2] <= 0 || sr[3] <= 0) return
            // Gaussian taps, exact weighted average via
            // remaining-weight alphas (alpha lands at 1).
            var sigma = Math.max(0.5, root.blurSigma)
            var step = Math.max(1.5, sigma * 0.7)
            var taps = []
            for (var ky = -3; ky <= 3; ++ky)
                for (var kx = -3; kx <= 3; ++kx) {
                    var tx = kx * step, ty = ky * step
                    var w = Math.exp(-(tx * tx + ty * ty)
                                     / (2 * sigma * sigma))
                    taps.push([tx, ty, w])
                }
            // alpha_i = w_i / cumulative(w_0..w_i): sequential
            // source-over then telescopes to the exact weighted
            // average at alpha 1. (Remaining-weight alphas let
            // the last tap overwrite everything -- Dec 20
            // proof: sharp stripes shifted by the corner tap.)
            var cumulative = 0
            for (var i = 0; i < taps.length; ++i) {
                cumulative += taps[i][2]
                ctx.globalAlpha = Math.min(1, taps[i][2] / cumulative)
                ctx.drawImage(root.source, sr[0], sr[1], sr[2], sr[3],
                              dx + taps[i][0], dy + taps[i][1],
                              dw, dh)
            }
            ctx.globalAlpha = 1
            mainCanvas.requestPaint()
        }
    }
    Canvas { id: mainCanvas; anchors.fill: parent; smooth: true
        onPaint: {
            if (!root.ready) return
            root.painted = true
            var ctx = getContext("2d")
            ctx.reset()
            ctx.imageSmoothingEnabled = true
            // Rounded-rect clip (arcTo path; roundRect is not
            // in every Qt Canvas).
            var w = width, h = height
            var r = Math.min(root.radius, w / 2, h / 2)
            ctx.beginPath()
            ctx.moveTo(r, 0)
            ctx.lineTo(w - r, 0); ctx.arcTo(w, 0, w, r, r)
            ctx.lineTo(w, h - r); ctx.arcTo(w, h, w - r, h, r)
            ctx.lineTo(r, h); ctx.arcTo(0, h, 0, h - r, r)
            ctx.lineTo(0, r); ctx.arcTo(0, 0, r, 0, r)
            ctx.closePath(); ctx.clip()
            var m = root.margin
            ctx.drawImage(blurCanvas, m, m, w, h, 0, 0, w, h)
            // Rim refraction: 2px strips sampled toward the
            // centre, displacement easing with the OverShifted
            // profile across the bezel. Top/bottom strips span
            // the full width, side strips the span between
            // them; corners take the top/bottom bend (the
            // stripe crossing a corner bends mostly vertically
            // in the video too).
            var bez = Math.min(root.bezel, h / 2 - 1)
            for (var inset = 0; inset < bez; inset += 2) {
                var t = 1 - (inset + 1) / bez
                var shift = root.strength(t) * root.rimShift
                var sh = Math.min(2, bez - inset)
                // top: sample below (toward centre)
                ctx.drawImage(blurCanvas, m, m + inset + shift,
                              w, sh, 0, inset, w, sh)
                // bottom: sample above
                ctx.drawImage(blurCanvas, m,
                              m + h - inset - sh - shift,
                              w, sh, 0, h - inset - sh, w, sh)
                // left/right between the horizontal bands
                var midY = bez, midH = h - 2 * bez
                if (midH > 0) {
                    ctx.drawImage(blurCanvas, m + inset + shift,
                                  m + midY, sh, midH,
                                  inset, midY, sh, midH)
                    ctx.drawImage(blurCanvas,
                                  m + w - inset - sh - shift,
                                  m + midY, sh, midH,
                                  w - inset - sh, midY, sh, midH)
                }
            }
        }
    }
}
