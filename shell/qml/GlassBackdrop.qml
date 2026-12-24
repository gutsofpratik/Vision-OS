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
import QtQuick.Window
import GlassShell

Item {
    id: root
    // Wallpaper file:// URL ("" = resolve from surface, below).
    property string source: ""
    // Self-resolving mode: set surface to the surface stem
    // (controlcentre, search, launcher, notifications,
    // widgets, menubar, dock, wallpaper) and anchorKind to
    // the layer-shell placement; the backdrop resolves the
    // live wallpaper, screen size and its own plate position.
    // Panel rebuild Dec 22 2026: panels NEVER stand down for
    // the KWin effect -- shell Canvas/veil is their only
    // glass, no heartbeat dependency, no rect publishing.
    // Only core surfaces (Dock/menu bar/stage/banners, kept
    // intact) still stand down while the effect paints them,
    // so their blur never doubles.
    // QA proof overrides ride ShellPrefs qa/* strings (same
    // precedent as qa/icon-dir): qa/wallpaper, qa/screen
    // ("1600x1000"), qa/surface-offset-<surface> ("x,y" where
    // the harness composites the surface). Inert in sessions.
    // Software/VM graphics (llvmpipe/vmwgfx/bochs): the
    // multi-tap Canvas paint starved the GUI thread and
    // panels never mapped (gen647/648), so it stood down
    // entirely -- but the KWin effect ALSO stands down on
    // VM renderers, so glass had NO blur and NO refraction
    // on Pratik's VMware (Dec 23: "glass is not even
    // refracting", dark opaque Spotlight/CC). VM then got
    // a quarter-res one-draw layer -- but Pratik Dec 24:
    // "Refraction is not like mac tbh and liquid glass".
    // Quarter-res was the root: hatch pitch ~14px became
    // ~3.5 layer px (centre mush, nothing left to bend),
    // the saturation filter was cleared to "none", rim
    // strips sampled that mush in 2px steps, and the
    // rimSharp lens copy never loads on VM. Mac Clear
    // (f-0010/f-0053/f-0208, same wallpaper) is the
    // opposite: centre near-sharp and saturated, strong
    // bend ONLY at the rim, bright specular top rim
    // wrapping the corners, almost no shadow. VM recipe
    // now: ONE downscale drawImage into a HALF-res layer
    // (same layer size as hardware, still no taps),
    // saturation filter KEPT, 1px rim strips with a
    // stronger/wider profile (effRimShift/effRimExponent
    // below), a wallpaper-derived chromatic fringe strip
    // at the outer edge, and specular rim + inner shade
    // stroked in the mainCanvas composite. The half-res
    // layer IS the sharp lens copy on VM (identical single
    // draw), so sharp/temp canvases stay 1x1 unloaded.
    // One layer paint per surface per settle, staggered
    // like hardware; panels still map instantly on the
    // veil, backdrop lands behind it. Hardware unchanged.
    readonly property bool vmCheap: ShellPrefs.softwareGlass()
    readonly property bool canvasEnabled: true
    property string surface: ""
    property string anchorKind: ""
    readonly property bool coreSurface:
        surface === "dock" || surface === "menubar"
        || surface === "stage" || surface === "banners"
        || surface === "wallpaper"
    property string liveSource: ""
    property bool effectPainting: false
    readonly property string effSource: root.source !== ""
        ? root.source
        : (root.effectPainting ? "" : root.liveSource)
    function refreshLive() {
        if (root.surface === "") return
        var qa = ShellPrefs.getString("qa/wallpaper", "")
        var src = qa !== "" ? qa
            : ShellPrefs.wallpaperSource(false, Theme.light, "")
        var painting = qa !== "" || !root.coreSurface ? false
            : ShellPrefs.glassEffectActive(root.surface)
        // Repaint only on a real change. Event-driven only
        // (visible / prefs / appearance): the old 1.5 s poll
        // per backdrop instance (~15 in CC) was a probe storm
        // on the GUI thread -- deleted in the panel rebuild.
        if (src === root.liveSource
                && painting === root.effectPainting)
            return
        root.liveSource = src
        root.effectPainting = painting
        root.schedule()
    }
    readonly property bool winVisible: root.Window.window
        ? root.Window.window.visible : true
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() {
                      root.refreshLive() } }
    Connections { target: Theme
                  function onLightChanged() {
                      root.refreshLive() } }
    // Plate position can move under us (entrance springs,
    // cascade transforms, window resize): re-check the
    // mapped position a few times a second while visible and
    // repaint only when it actually moved >1px. Settled
    // surfaces cost one mapToItem per tick, no repaint.
    property real lastPlateX: -99999
    property real lastPlateY: -99999
    // 50ms, not 400: a snapped menu/dialog otherwise kept the
    // old-position backdrop sample (dark patch) for up to
    // 400ms behind it -- the black trail (Pratik Dec 20).
    // mapToItem per tick is cheap; repaint only on >1px move.
    // Settle-stop (Lane F Dec 22): this 100 ms timer ran
    // forever per backdrop instance (~15 in CC = 150 GUI
    // wakeups/s at idle, each a mapToItem). It now stops
    // after 20 unchanged ticks (2 s settled) and re-arms on
    // window-visible / geometry change, which is when the
    // plate can actually move. Entrance springs move every
    // tick, so tracking during animation is unchanged.
    property int _plateSettleTicks: 0
    Timer { id: plateTimer; interval: 100; repeat: true
            running: root.canvasEnabled && root.surface !== ""
                     && root.visible && root.winVisible
            onTriggered: {
                root.refreshPlate()
                var px = root.effPlateX, py = root.effPlateY
                if (Math.abs(px - root.lastPlateX) > 1
                        || Math.abs(py - root.lastPlateY) > 1) {
                    root.lastPlateX = px; root.lastPlateY = py
                    root._plateSettleTicks = 0
                    root.schedule()
                } else if (++root._plateSettleTicks >= 20) {
                    stop() } } }
    function rearmPlateTimer() {
        root._plateSettleTicks = 0
        if (root.surface !== "" && root.visible && root.winVisible)
            plateTimer.restart() }
    onWinVisibleChanged: { if (root.winVisible) {
                               root.refreshLive()
                               root.loadImages()
                               root.schedule() }
                           else root.releaseImages()
                           root.rearmPlateTimer() }
    onXChanged: root.rearmPlateTimer()
    onYChanged: root.rearmPlateTimer()
    readonly property var qaScreen: {
        var s = ShellPrefs.getString("qa/screen", "")
        var p = s.split("x")
        return p.length === 2 ? [Number(p[0]), Number(p[1])]
                              : [0, 0] }
    readonly property real effScreenW: root.screenW > 0
        ? root.screenW
        : root.qaScreen[0] > 0 ? root.qaScreen[0] : Screen.width
    readonly property real effScreenH: root.screenH > 0
        ? root.screenH
        : root.qaScreen[1] > 0 ? root.qaScreen[1] : Screen.height
    readonly property var surfaceOffset: {
        if (root.surface === "") return [0, 0]
        var qa = ShellPrefs.getString(
            "qa/surface-offset-" + root.surface, "")
        var p = qa.split(",")
        if (p.length === 2) return [Number(p[0]), Number(p[1])]
        var win = root.Window.window
        var ww = win ? win.width : 0, wh = win ? win.height : 0
        if (root.anchorKind === "top-right")
            return [root.effScreenW - ww, 0]
        if (root.anchorKind === "top-centre")
            return [(root.effScreenW - ww) / 2, 0]
        if (root.anchorKind === "centre")
            return [(root.effScreenW - ww) / 2,
                    (root.effScreenH - wh) / 2]
        if (root.anchorKind === "bottom-centre")
            return [(root.effScreenW - ww) / 2,
                    root.effScreenH - wh]
        return [0, 0] }
    // NOT bindings: mapToItem() is a function call, not a
    // reactive dependency, so a binding evaluated once
    // before layout settled (mapToItem ~0,0) and never
    // updated -- every CC pill sampled the wallpaper's
    // top-right corner (flat lavender, hatch stripes never
    // inside pills at any sigma/veil, batch12). Refreshed
    // imperatively by the movement timer + repaint().
    property real effPlateX: 0
    property real effPlateY: 0
    function refreshPlate() {
        if (root.surface !== "") {
            var p = root.mapToItem(null, 0, 0)
            root.effPlateX = root.surfaceOffset[0] + p.x
            root.effPlateY = root.surfaceOffset[1] + p.y
        } else {
            root.effPlateX = root.plateX
            root.effPlateY = root.plateY
        }
    }
    // "fill" = PreserveAspectCrop like Wallpaper.qml, else stretch.
    property string fill: "fill"
    readonly property string effFill: root.surface !== ""
        ? ShellPrefs.wallpaperFill(false) : root.fill
    // Desktop geometry the wallpaper is aligned to, and where
    // this plate's top-left sits on that desktop (logical px).
    property real screenW: 0
    property real screenH: 0
    property real plateX: 0
    property real plateY: 0
    property real radius: 22
    property real blurSigma: Theme.panelBlurSigma
    property real bezel: Theme.panelBezel
    property real rimShift: Theme.panelRimShift
    // >0: rim strips additionally sample an unblurred copy
    // of the backdrop at this alpha (edge lens reads
    // clearer than the frosted centre). Default 0 = the
    // shared recipe, unchanged for every other surface.
    property real rimSharp: 0
    // Separable two-pass gaussian (13+13 taps, reach 3 sigma)
    // instead of the shared 7x7 tap grid. The grid truncates
    // at 1.65 sigma with edge weight 0.26 -- a boxy kernel
    // that rings the hatch into blocky segments inside CC
    // pills at 2x vs f-0057 smooth faint frost (batch20).
    // Default since delay round 3: separable 13+13 taps is
    // half the drawImage work of the 7x7 grid (49) AND the
    // smoother kernel (batch20); every panel/Search/Launcher
    // plate was paying 49 filtered taps on EVERY open. The
    // Dock opts out (GlassPanel.backdropSmooth:false): its
    // rimSharp copy is calibrated unsoftened (batch13).
    property bool smoothBlur: true
    property real saturation: Theme.panelSaturation
    // OverShifted profile exponent; 2.6 = panel recipe,
    // Dock passes Theme.dockRimExponent, CC Theme.ccRimCurve
    // (gentler, wider bend).
    property real rimExponent: 2.6
    property bool painted: false
    readonly property bool ready: root.canvasEnabled
        && root.effSource !== ""
        && root.effScreenW > 0 && root.effScreenH > 0
        && root.width > 4 && root.height > 4
        && probe.status === Image.Ready
    // Margin around the plate in the pre-blurred layer: blur
    // kernel reach + rim sample travel, so edge pixels blend
    // wallpaper from outside the plate like real glass.
    readonly property real margin: Math.ceil(root.rimShift
        + (root.vmCheap ? 6 : root.blurSigma * 2.5))
    visible: root.ready

    // Natural size probe: implicit size must be the image's
    // own pixels (Canvas drawImage source rects are natural
    // px; a sourceSize cap shrank the rect to a dark corner
    // stretched over the plate, Dec 20 proof). Same process
    // as the wallpaper window, so the decode is cache-shared.
    Image { id: probe; visible: false; asynchronous: true
        source: root.winVisible ? root.effSource : ""
        onStatusChanged: root.schedule() }
    // Lane H: loadImage decodes the FULL wallpaper into
    // each canvas. Prewarmed hidden panels (Search/CC at
    // 45/65 s) paid that for ~17 instances x 3 canvases
    // before any click -- the idle RSS climb. Load only
    // while the window is actually visible, and release
    // every canvas image + bitmap on hide so a closed
    // panel holds no backdrop memory.
    function loadImages() {
        if (!root.winVisible || root.effSource === "") return
        blurCanvas.loadImage(root.effSource)
        if (!root.vmCheap) {
            sharpCanvas.loadImage(root.effSource)
            tempCanvas.loadImage(root.effSource) } }
    function releaseImages() {
        if (root.effSource !== "") {
            blurCanvas.unloadImage(root.effSource)
            sharpCanvas.unloadImage(root.effSource)
            tempCanvas.unloadImage(root.effSource) }
        root.painted = false
        root.lastPaintKey = ""
        root.paintInFlight = false }
    onEffSourceChanged: { root.loadImages(); root.schedule() }
    // Initial source arrives with creation, no change signal.
    Component.onCompleted: { root.refreshLive()
                             root.loadImages()
                             root.schedule() }
    // Large jumps (menu switch, context dialog open at a new
    // icon) repaint NOW; small per-frame moves (Dock slide)
    // keep the debounce so the canvas is not repainted every
    // frame. A debounced repaint after a snap showed the
    // stale dark sample behind the panel (black trail).
    property real lastSchedX: -99999
    property real lastSchedY: -99999
    property real lastSchedW: -1
    property real lastSchedH: -1
    function scheduleJump() {
        var jump = Math.abs(root.plateX - root.lastSchedX) > 8
            || Math.abs(root.plateY - root.lastSchedY) > 8
            || Math.abs(root.width - root.lastSchedW) > 8
            || Math.abs(root.height - root.lastSchedH) > 8
        root.lastSchedX = root.plateX; root.lastSchedY = root.plateY
        root.lastSchedW = root.width; root.lastSchedH = root.height
        // VM cheap: magnification/panel springs resize the
        // plate every frame; immediate repaint per jump
        // janked Dock animation (Pratik Dec 23). Bitmap
        // stretches during spring, debounce lands settled.
        if (jump && root.painted && !root.vmCheap) root.repaint()
        else root.schedule() }
    // Paint-key cache (delay round 3, Pratik Dec 20 "koi cheez
    // fast nahi khul rahi, same delay pehle ka"): every panel
    // open flipped winVisible -> refreshLive -> schedule ->
    // debounced FULL Canvas repaint of every pill/plate
    // (CC = 12 backdrops x 52 taps), even though wallpaper,
    // size and settled plate position were identical to the
    // last paint. That repaint -- not the 110ms entrance --
    // was the open delay, every single open. Now a repaint
    // whose key matches the last completed paint is skipped;
    // reopening a settled panel costs zero backdrop work.
    // Resize clears Canvas content, so a size excursion
    // invalidates even if it springs back to the keyed size.
    property string lastPaintKey: ""
    property string pendingPaintKey: ""
    // First paint fired 2-3x per backdrop (onCompleted +
    // probe-ready + imageLoaded all schedule before the async
    // Canvas paint lands): measured 28 paints for 14 backdrops.
    // One in-flight paint per key; retry only if it is lost
    // (>1s, e.g. software-backend Canvas never paints).
    property bool paintInFlight: false
    property double paintStartedMs: 0
    // Layer size at the last completed blur paint. A resize
    // clears every Canvas bitmap, and mainCanvas auto-paints
    // on resize BEFORE the debounced blur repaint lands:
    // compositing then drew the cleared blur/sharp layers
    // (QImage::scaled null-image warnings, blank backdrop)
    // and marked painted/key, so a <=1px resize whose rounded
    // key was unchanged key-skipped the fixing repaint and
    // stayed blank. Main composite is gated on this size.
    property real layerPaintedW: -1
    property real layerPaintedH: -1
    property real sharpPaintedW: -1
    property real sharpPaintedH: -1
    function markLayerPainted() {
        root.layerPaintedW = blurCanvas.width
        root.layerPaintedH = blurCanvas.height }
    property real lastPaintW: -1
    property real lastPaintH: -1
    function paintKey() {
        return root.effSource + "|" + Math.round(root.width)
            + "x" + Math.round(root.height)
            + "|" + Math.round(root.effPlateX)
            + "," + Math.round(root.effPlateY)
            + "|" + Math.round(root.effScreenW)
            + "x" + Math.round(root.effScreenH)
            + "|" + root.blurSigma + "|" + root.bezel
            + "|" + root.rimShift + "|" + root.rimSharp
            + "|" + root.saturation + "|" + root.radius
            + "|" + root.effFill + "|" + root.smoothBlur
            // VM composite paints specular/shade from Theme
            // tokens: a light/dark or Reduce Transparency
            // flip must repaint even at identical geometry
            // (the old key skipped it, stale rim). rimExponent
            // was likewise missing from the key.
            + "|" + root.rimExponent + "|" + root.vmCheap
            + "|" + Theme.light
            + "|" + Theme.reduceTransparency }
    onWidthChanged: { if (root.painted
            && Math.abs(root.width - root.lastPaintW) > 1)
            root.painted = false
        root.scheduleJump() }
    onHeightChanged: { if (root.painted
            && Math.abs(root.height - root.lastPaintH) > 1)
            root.painted = false
        root.scheduleJump() }
    onPlateXChanged: root.scheduleJump()
    onPlateYChanged: root.scheduleJump()
    onScreenWChanged: root.schedule()
    onScreenHChanged: root.schedule()
    onRadiusChanged: root.schedule()
    // Debounced: auto-hide slide / resize springs move the
    // plate every frame; the blurred copy riding along for
    // Theme.backdropDebounceMs is invisible, per-frame is not.
    Timer { id: debounce; interval: root.vmCheap ? 320
                                     : Theme.backdropDebounceMs
            onTriggered: root.repaint() }
    function schedule() { if (!root.ready || !root.winVisible) return
        // Settled reopen / 4s refreshLive / prefs poke with an
        // unchanged key: the painted canvas is already correct.
        if (root.painted) { root.refreshPlate()
            if (root.paintKey() === root.lastPaintKey) return }
        // First paint: immediate once startup is over
        // (debouncing it landed the blur ~120ms after the
        // 110ms entrance ended, visible pop-in); during the
        // startup window it takes a staggered slot so a dozen
        // Canvas blur paints never block the GUI thread (and
        // the watchdog heartbeat) in the same first frames.
        if (!root.painted) {
            if (root.firstPaintQueued) return
            var delay = Theme.nextBackdropDelay()
            if (delay <= 0) root.repaint()
            else { root.firstPaintQueued = true
                   firstPaintTimer.interval = delay
                   firstPaintTimer.restart() }
        } else debounce.restart() }
    property bool firstPaintQueued: false
    Timer { id: firstPaintTimer
            onTriggered: { root.firstPaintQueued = false
                           root.repaint() } }
    function repaint() {
        if (!root.winVisible) return
        if (!root.ready || !blurCanvas.isImageLoaded(root.effSource))
            return
        root.refreshPlate()
        // Re-check after refreshPlate: the movement timer may
        // have scheduled mid-spring, but by debounce time the
        // plate is back at the keyed settled position.
        var key = root.paintKey()
        if (root.painted && key === root.lastPaintKey) return
        if (root.paintInFlight && key === root.pendingPaintKey
                && Date.now() - root.paintStartedMs < 1000)
            return
        // Paint-storm cap (Lane A Dec 22 crash/black on panel
        // open): entrance springs move every pill >1px per
        // movement tick, so CC's ~15 backdrops each repainted
        // 26-tap software blur repeatedly through the spring.
        // One repaint per backdrop per 200ms; the debounce
        // re-fires for the settled position. First paint
        // (painted=false) is never capped.
        if (root.painted
                && Date.now() - root.paintStartedMs
                   < (root.vmCheap ? 400 : 200)) {
            debounce.restart(); return }
        root.pendingPaintKey = key
        root.paintInFlight = true
        root.paintStartedMs = Date.now()
        blurCanvas.requestPaint()
    }
    // VM rim profile: gentler exponent (bend spread across
    // the whole bezel like the video rim, centre neutral)
    // and 1.25x shift, because the VM layer has no tap
    // blur to soften the displaced band and the old
    // quarter-res mush erased the kink entirely. Peak
    // edge shift: Dock 18.4 -> 23.0px, panel 8.2 -> 10.9,
    // CC 13.7 -> 17.1; strength(0)=0 either way, so the
    // centre stays unbent. Hardware values pass through.
    readonly property real effRimExponent: root.vmCheap
        ? Math.min(root.rimExponent, 1.4) : root.rimExponent
    readonly property real effRimShift: root.rimShift
        * (root.vmCheap ? 1.25 : 1)
    // OverShifted exponential profile, same as
    // glass_composite.frag: t=1 at the edge, 0 at bezel inner.
    function strength(t) {
        var k = Math.max(0.2, root.effRimExponent)
        var e = Math.exp(-k)
        return (Math.exp(-k * (1 - t)) - e) / (1 - e)
    }
    // Wallpaper source rect (natural px) for a desktop rect.
    function sourceRect(dx, dy, dw, dh) {
        var iw = probe.implicitWidth, ih = probe.implicitHeight
        if (root.effFill !== "fill")
            return [dx / root.effScreenW * iw, dy / root.effScreenH * ih,
                    dw / root.effScreenW * iw, dh / root.effScreenH * ih]
        var s = Math.max(root.effScreenW / iw, root.effScreenH / ih)
        var ox = (root.effScreenW - iw * s) / 2
        var oy = (root.effScreenH - ih * s) / 2
        return [(dx - ox) / s, (dy - oy) / s, dw / s, dh / s]
    }

    // Half-resolution offscreen layers (Dec 20 perf: 49 full-size
    // drawImage taps per surface froze VMware software rendering;
    // a blurred layer at 0.5x is visually identical, 4x cheaper).
    // VM was 0.25x until Dec 24: 4x upscale turned the centre
    // to frosted mush and erased the rim bend (see header).
    // Half-res single draw keeps the centre near-sharp like
    // Mac Clear; the veil above still supplies panel frost /
    // Tinted milk, so Clear stays clear in both modes. VM
    // layer px = hardware layer px, but ONE draw, no taps,
    // and sharp/temp stay 1x1 (below) -- one bitmap total.
    readonly property real layerScale: 0.5
    // Layer sizes are integer-ceiled: pill widths are
    // fractional (label implicitWidth), so a fractional
    // Canvas width left tempCanvas.width (74.4375) wider
    // than its integer bitmap and the vertical-pass
    // drawImage source rect threw index-size on first
    // paint / pill resize (batch38 re-test: NC Clear-all
    // open x2, Edit->Done x1; final paint correct).
    // VM: sharp/temp are 1x1 and never loaded -- the VM
    // blur layer is itself the unblurred half-res lens
    // copy, so a second identical bitmap would only cost
    // memory (no RAM cap; this is one bitmap per surface
    // instead of hardware's three).
    Canvas { id: sharpCanvas; visible: false
        width: root.vmCheap ? 1
            : Math.max(1, Math.ceil((root.width + 2 * root.margin) * root.layerScale))
        height: root.vmCheap ? 1
            : Math.max(1, Math.ceil((root.height + 2 * root.margin) * root.layerScale))
        onImageLoaded: root.repaint() }
    // Horizontal-pass target for smoothBlur (1x1 when off/VM).
    Canvas { id: tempCanvas; visible: false
        width: root.smoothBlur && !root.vmCheap
            ? Math.max(1, Math.ceil((root.width + 2 * root.margin) * root.layerScale)) : 1
        height: root.smoothBlur && !root.vmCheap
            ? Math.max(1, Math.ceil((root.height + 2 * root.margin) * root.layerScale)) : 1
        onImageLoaded: root.repaint() }
    Canvas { id: blurCanvas; visible: false
        width: Math.max(1, Math.ceil((root.width + 2 * root.margin) * root.layerScale))
        height: Math.max(1, Math.ceil((root.height + 2 * root.margin) * root.layerScale))
        onImageLoaded: root.repaint()
        onPaint: {
            if (!root.ready) return
            // Qt also auto-paints a Canvas on creation/resize
            // without requestPaint: that paint used to leave
            // pendingPaintKey empty, so the next schedule()
            // repainted everything a second time (measured
            // exactly 2 paints per backdrop on first open).
            // Adopt the current key so it counts as the paint.
            // Auto-paint can fire before the wallpaper image
            // is loaded into the Canvas: adopting that empty
            // paint poisoned the key cache with a dark/blank
            // backdrop (measured mean -16..-32/channel).
            if (!blurCanvas.isImageLoaded(root.effSource)) return
            root.refreshPlate()
            if (!root.paintInFlight)
                root.pendingPaintKey = root.paintKey()
            var ctx = getContext("2d")
            ctx.reset()
            ctx.scale(root.layerScale, root.layerScale)
            ctx.imageSmoothingEnabled = true
            ctx.imageSmoothingQuality = "medium"
            try { ctx.filter = "saturate(" + root.saturation + ")" } catch (e) {}
            var lw = width / root.layerScale
            var lh = height / root.layerScale
            var sr = root.sourceRect(root.effPlateX - root.margin,
                                     root.effPlateY - root.margin,
                                     lw, lh)
            // Clamp to the image: a source rect spilling past
            // the wallpaper edge (Dock at the screen bottom,
            // crop scale) makes Qt drop the whole drawImage.
            var iw = probe.implicitWidth, ih = probe.implicitHeight
            var dx = 0, dy = 0, dw = lw, dh = lh
            if (sr[0] < 0) { dx = -sr[0] / sr[2] * lw
                             dw -= dx; sr[2] += sr[0]; sr[0] = 0 }
            if (sr[1] < 0) { dy = -sr[1] / sr[3] * lh
                             dh -= dy; sr[3] += sr[1]; sr[1] = 0 }
            if (sr[0] + sr[2] > iw) { dw *= (iw - sr[0]) / sr[2]
                                      sr[2] = iw - sr[0] }
            if (sr[1] + sr[3] > ih) { dh *= (ih - sr[1]) / sr[3]
                                      sr[3] = ih - sr[1] }
            if (sr[2] <= 0 || sr[3] <= 0 || dw <= 0 || dh <= 0) {
                root.paintInFlight = false; return }
            if (root.rimSharp > 0
                    && sharpCanvas.isImageLoaded(root.effSource)) {
                var sctx = sharpCanvas.getContext("2d")
                sctx.reset()
                sctx.scale(root.layerScale, root.layerScale)
                sctx.imageSmoothingEnabled = true
                sctx.imageSmoothingQuality = "medium"
                try { sctx.filter = "saturate(" + root.saturation + ")" } catch (e) {}
                sctx.drawImage(root.effSource, sr[0], sr[1],
                               sr[2], sr[3], dx, dy, dw, dh)
                root.sharpPaintedW = sharpCanvas.width
                root.sharpPaintedH = sharpCanvas.height
            }
            var sigma = Math.max(0.5, root.blurSigma)
            if (root.vmCheap) {
                // One draw into the half-res layer: the 2x
                // downscale + mainCanvas upscale is the only
                // softening (centre near-sharp, Mac Clear),
                // rim strips bend it. No taps. Saturation
                // filter set above is KEPT (was cleared to
                // "none": VM colour then ignored the token
                // every other renderer honours). One filtered
                // draw at layer px, settled + staggered only.
                ctx.drawImage(root.effSource, sr[0], sr[1],
                              sr[2], sr[3], dx, dy, dw, dh)
                root.markLayerPainted()
                mainCanvas.requestPaint()
                return
            }
            if (root.smoothBlur
                    && tempCanvas.isImageLoaded(root.effSource)) {
                // Separable gaussian: horizontal taps into
                // tempCanvas, vertical taps temp -> here.
                // Step 0.5 sigma, 13 taps reach 3 sigma
                // (edge weight 0.011, no truncation ring);
                // 26 half-res draws, cheaper than 49.
                var sstep = Math.max(1.0, sigma * 0.5)
                var weights = [], cum = 0
                for (var k = -6; k <= 6; ++k) {
                    var off = k * sstep
                    weights.push([off, Math.exp(-off * off
                        / (2 * sigma * sigma))])
                }
                var tctx = tempCanvas.getContext("2d")
                tctx.reset()
                tctx.scale(root.layerScale, root.layerScale)
                tctx.imageSmoothingEnabled = true
                tctx.imageSmoothingQuality = "medium"
                try { tctx.filter = "saturate(" + root.saturation + ")" } catch (e) {}
                for (var i = 0; i < weights.length; ++i) {
                    cum += weights[i][1]
                    tctx.globalAlpha = Math.min(1,
                        weights[i][1] / cum)
                    tctx.drawImage(root.effSource, sr[0], sr[1],
                                   sr[2], sr[3],
                                   dx + weights[i][0], dy, dw, dh)
                }
                tctx.globalAlpha = 1
                // Vertical pass: temp pixels are layer px,
                // dest coords here are full-size (ctx scaled).
                // Saturation already applied in pass 1.
                try { ctx.filter = "none" } catch (e) {}
                if (tempCanvas.canvasSize.width <= 0
                        || tempCanvas.canvasSize.height <= 0) {
                    root.paintInFlight = false; return }
                cum = 0
                for (var j = 0; j < weights.length; ++j) {
                    cum += weights[j][1]
                    ctx.globalAlpha = Math.min(1,
                        weights[j][1] / cum)
                    ctx.drawImage(tempCanvas, 0, 0,
                                  Math.min(tempCanvas.width,
                                      Math.floor(
                                          tempCanvas.canvasSize.width)),
                                  Math.min(tempCanvas.height,
                                      Math.floor(
                                          tempCanvas.canvasSize.height)),
                                  0, weights[j][0], lw, lh)
                }
                ctx.globalAlpha = 1
                if (root.rimSharp > 0
                        && sharpCanvas.isImageLoaded(
                               root.effSource)) {
                    // Rim copy softened, not raw: the 2px rim
                    // strips sample it at easing shifts, and
                    // a raw sharp hatch stair-steps into
                    // segments along the rim (batch20 2x).
                    // Sigma ~0.6x frost keeps the rim clearer
                    // than the centre and the bend readable;
                    // rimShift/rimSharp/bezel unchanged.
                    var rsigma = Math.max(1.2, sigma * 0.6)
                    var rstep = Math.max(0.8, rsigma * 0.5)
                    var rw = []
                    for (var rk = -6; rk <= 6; ++rk) {
                        var roff = rk * rstep
                        rw.push([roff, Math.exp(-roff * roff
                            / (2 * rsigma * rsigma))])
                    }
                    tctx.reset()
                    tctx.scale(root.layerScale, root.layerScale)
                    tctx.imageSmoothingEnabled = true
                    tctx.imageSmoothingQuality = "medium"
                    try { tctx.filter = "saturate(" + root.saturation + ")" } catch (e) {}
                    cum = 0
                    for (var ri = 0; ri < rw.length; ++ri) {
                        cum += rw[ri][1]
                        tctx.globalAlpha = Math.min(1,
                            rw[ri][1] / cum)
                        tctx.drawImage(root.effSource, sr[0],
                                       sr[1], sr[2], sr[3],
                                       dx + rw[ri][0], dy,
                                       dw, dh)
                    }
                    tctx.globalAlpha = 1
                    var sctx2 = sharpCanvas.getContext("2d")
                    sctx2.reset()
                    sctx2.scale(root.layerScale, root.layerScale)
                    sctx2.imageSmoothingEnabled = true
                    sctx2.imageSmoothingQuality = "medium"
                    try { sctx2.filter = "none" } catch (e) {}
                    if (tempCanvas.canvasSize.width <= 0
                            || tempCanvas.canvasSize.height <= 0) {
                        root.markLayerPainted()
                        mainCanvas.requestPaint(); return }
                    cum = 0
                    for (var rj = 0; rj < rw.length; ++rj) {
                        cum += rw[rj][1]
                        sctx2.globalAlpha = Math.min(1,
                            rw[rj][1] / cum)
                        sctx2.drawImage(tempCanvas, 0, 0,
                                        Math.min(tempCanvas.width,
                                            Math.floor(
                                                tempCanvas.canvasSize.width)),
                                        Math.min(tempCanvas.height,
                                            Math.floor(
                                                tempCanvas.canvasSize.height)),
                                        0, rw[rj][0], lw, lh)
                    }
                    sctx2.globalAlpha = 1
                    root.sharpPaintedW = sharpCanvas.width
                    root.sharpPaintedH = sharpCanvas.height
                }
                root.markLayerPainted()
                mainCanvas.requestPaint()
                return
            }
            // Gaussian taps, exact weighted average via
            // remaining-weight alphas (alpha lands at 1).
            // Denser taps (7x7, step 0.55 sigma): 5x5 at
            // 0.9 sigma left dotted tap ghosts of the hatch
            // stripes inside CC pills vs f-0057 smooth faint
            // frost. Still half-res layers, so 49 taps cost
            // less than the old 49 full-res taps (9e25e66).
            var step = Math.max(1.2, sigma * 0.55)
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
                ctx.drawImage(root.effSource, sr[0], sr[1], sr[2], sr[3],
                              dx + taps[i][0], dy + taps[i][1],
                              dw, dh)
            }
            ctx.globalAlpha = 1
            root.markLayerPainted()
            mainCanvas.requestPaint()
        }
    }
    Canvas { id: mainCanvas; anchors.fill: parent; smooth: true
        onPaint: {
            if (!root.ready || width <= 0 || height <= 0
                    || blurCanvas.canvasSize.width <= 0
                    || blurCanvas.canvasSize.height <= 0)
                return
            // Resize auto-paint before the blur repaint: the
            // layer bitmaps are cleared, compositing them is
            // null-image warnings + a blank plate, and marking
            // painted here poisons the key cache. Skip, force
            // the blur repaint, composite when it lands.
            if (blurCanvas.width !== root.layerPaintedW
                    || blurCanvas.height !== root.layerPaintedH) {
                root.painted = false
                root.schedule()
                return }
            root.painted = true
            root.paintInFlight = false
            root.lastPaintKey = root.pendingPaintKey
            root.lastPaintW = root.width
            root.lastPaintH = root.height
            var ctx = getContext("2d")
            ctx.reset()
            // NO layerScale here: mainCanvas is full-size and
            // every dest rect below is in full-size coords
            // (only the source rects into the half-res layers
            // carry ls). Scaling the context too (9e25e66)
            // painted the blurred backdrop into the top-left
            // half of every pill and left the rest sharp
            // wallpaper under the veil -- CC hatch ghosts
            // sharper than outside, Dock band sharp at right.
            ctx.imageSmoothingEnabled = true
            if (root.vmCheap)
                ctx.imageSmoothingQuality = "medium"
            // Saturation stays per-tap in the blur passes:
            // moving it to this composite darkened every pill
            // (measured MAD 17-20, mean -16..-32/channel --
            // Qt Canvas filter over alpha-blended rim strips
            // is not the same operation). Delay round 3 keeps
            // the calibrated colour path byte-identical.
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
            var m = root.margin * root.layerScale
            var ls = root.layerScale
            // Rim source rects are >=2 layer px in both
            // dimensions: a 2-logical-px strip is 1 layer px
            // at a fractional origin, Qt's integer subrect
            // extraction then yields a null image
            // (QImage::scaled null-image warnings on every
            // pill resize, strip dropped). Sampling 2 layer
            // px into the same dest strip only softens the
            // rim sample; margin covers the extra px.
            var srcW = Math.max(2, w * ls)
            ctx.drawImage(blurCanvas, m, m, srcW,
                          Math.max(2, h * ls), 0, 0, w, h)
            // Rim refraction: 1px strips sampled toward the
            // centre, displacement easing with the OverShifted
            // profile across the bezel. Top/bottom strips span
            // the full width, side strips the span between
            // them; corners take the top/bottom bend (the
            // stripe crossing a corner bends mostly vertically
            // in the video too).
            var bez = Math.min(root.bezel, h / 2 - 1)
            // VM strips are 1px (hardware 2px): the bend
            // gradient then steps every pixel instead of
            // banding in 2px stairs over a mush sample.
            // Rim-band dest area is unchanged; only the
            // draw count doubles, settled paints only.
            // Source band stays >=2 layer px (st below):
            // a sub-layer-px source rect at a fractional
            // origin extracts a null image in Qt.
            var stripStep = root.vmCheap ? 1 : 2
            for (var inset = 0; inset < bez; inset += stripStep) {
                var t = 1 - (inset + 1) / bez
                var shift = root.strength(t) * root.effRimShift
                var sh = Math.min(stripStep, bez - inset)
                var st = Math.max(2, sh * ls)
                // top: sample below (toward centre)
                ctx.drawImage(blurCanvas, m, m + (inset + shift) * ls,
                              srcW, st, 0, inset, w, sh)
                // bottom: sample above
                ctx.drawImage(blurCanvas, m,
                              m + (h - inset - sh - shift) * ls,
                              srcW, st, 0, h - inset - sh, w, sh)
                if (root.rimSharp > 0 && sharpCanvas.width === root.sharpPaintedW
                        && sharpCanvas.height === root.sharpPaintedH) {
                    ctx.globalAlpha = root.rimSharp
                    ctx.drawImage(sharpCanvas, m,
                                  m + (inset + shift) * ls,
                                  srcW, st, 0, inset, w, sh)
                    ctx.drawImage(sharpCanvas, m,
                                  m + (h - inset - sh - shift) * ls,
                                  srcW, st, 0, h - inset - sh, w, sh)
                    ctx.globalAlpha = 1
                }
                // left/right between the horizontal bands
                var midY = bez, midH = h - 2 * bez
                var midSrcH = Math.max(2, midH * ls)
                if (midH > 0) {
                    ctx.drawImage(blurCanvas, m + (inset + shift) * ls,
                                  m + midY * ls, st, midSrcH,
                                  inset, midY, sh, midH)
                    ctx.drawImage(blurCanvas,
                                  m + (w - inset - sh - shift) * ls,
                                  m + midY * ls, st, midSrcH,
                                  w - inset - sh, midY, sh, midH)
                    if (root.rimSharp > 0 && sharpCanvas.width === root.sharpPaintedW
                        && sharpCanvas.height === root.sharpPaintedH) {
                        ctx.globalAlpha = root.rimSharp
                        ctx.drawImage(sharpCanvas,
                                      m + (inset + shift) * ls,
                                      m + midY * ls, st, midSrcH,
                                      inset, midY, sh, midH)
                        ctx.drawImage(sharpCanvas,
                                      m + (w - inset - sh - shift) * ls,
                                      m + midY * ls, st, midSrcH,
                                      w - inset - sh, midY, sh, midH)
                        ctx.globalAlpha = 1
                    }
                }
            }
            if (root.vmCheap && bez >= 4 && w > 8 && h > 8) {
                // Chromatic fringe, wallpaper-derived: the
                // outer 1px re-sampled 3px further inward
                // at low alpha -- a displaced ghost edge
                // (dispersion reads as colour separation on
                // band boundaries) with no tinted curve and
                // no filter pass. Four thin draws total.
                var edgeShift = root.strength(1 - 1 / bez)
                    * root.effRimShift + 3
                var fst = Math.max(2, ls)
                ctx.globalAlpha = 0.20
                ctx.drawImage(blurCanvas, m, m + edgeShift * ls,
                              srcW, fst, 0, 0, w, 1)
                ctx.drawImage(blurCanvas, m,
                              m + (h - 1 - edgeShift) * ls,
                              srcW, fst, 0, h - 1, w, 1)
                var fMidH = h - 2 * bez
                if (fMidH > 0) {
                    var fMidSrcH = Math.max(2, fMidH * ls)
                    ctx.drawImage(blurCanvas,
                                  m + edgeShift * ls,
                                  m + bez * ls, fst, fMidSrcH,
                                  0, bez, 1, fMidH)
                    ctx.drawImage(blurCanvas,
                                  m + (w - 1 - edgeShift) * ls,
                                  m + bez * ls, fst, fMidSrcH,
                                  w - 1, bez, 1, fMidH)
                }
                ctx.globalAlpha = 1
                // Specular rim + inner shade, stroked in
                // this composite so the bright top rim
                // wraps the corners and fades down the
                // sides into the bottom shade (f-0010/
                // f-0053), instead of a straight ruled
                // line stopping before the corners. Alphas
                // come from the Theme tokens, so Dark/Light,
                // Increase Contrast and Reduce Transparency
                // (token alpha 0 = no stroke) all hold;
                // this layer sits under the veil, hence
                // 0.85x token at the very top. Two 1px
                // perimeter strokes, settled paint only.
                var specA = Theme.specular.a
                var shadeA = Theme.rimBottom.a
                if (!Theme.reduceTransparency
                        && (specA > 0 || shadeA > 0)) {
                    function rimPath(insetPx) {
                        var rr = Math.max(0, r - insetPx)
                        ctx.beginPath()
                        ctx.moveTo(insetPx + rr, insetPx)
                        ctx.lineTo(w - insetPx - rr, insetPx)
                        ctx.arcTo(w - insetPx, insetPx,
                                  w - insetPx, insetPx + rr, rr)
                        ctx.lineTo(w - insetPx,
                                   h - insetPx - rr)
                        ctx.arcTo(w - insetPx, h - insetPx,
                                  w - insetPx - rr,
                                  h - insetPx, rr)
                        ctx.lineTo(insetPx + rr, h - insetPx)
                        ctx.arcTo(insetPx, h - insetPx,
                                  insetPx, h - insetPx - rr, rr)
                        ctx.lineTo(insetPx, insetPx + rr)
                        ctx.arcTo(insetPx, insetPx,
                                  insetPx + rr, insetPx, rr)
                        ctx.closePath()
                    }
                    var rimGrad = ctx.createLinearGradient(0, 0, 0, h)
                    rimGrad.addColorStop(0,
                        "rgba(255,255,255," + (specA * 0.85) + ")")
                    rimGrad.addColorStop(0.18,
                        "rgba(255,255,255," + (specA * 0.38) + ")")
                    rimGrad.addColorStop(0.55,
                        "rgba(255,255,255," + (specA * 0.12) + ")")
                    rimGrad.addColorStop(0.82,
                        "rgba(0,0,0," + (shadeA * 0.40) + ")")
                    rimGrad.addColorStop(1,
                        "rgba(0,0,0," + (shadeA * 0.70) + ")")
                    ctx.lineWidth = 1
                    ctx.strokeStyle = rimGrad
                    rimPath(0.5); ctx.stroke()
                    var innerGrad =
                        ctx.createLinearGradient(0, 0, 0, h)
                    innerGrad.addColorStop(0,
                        "rgba(255,255,255," + (specA * 0.35) + ")")
                    innerGrad.addColorStop(0.4,
                        "rgba(255,255,255,0)")
                    innerGrad.addColorStop(1,
                        "rgba(0,0,0," + (shadeA * 0.45) + ")")
                    ctx.strokeStyle = innerGrad
                    rimPath(1.5); ctx.stroke()
                }
            }
        }
    }
}
