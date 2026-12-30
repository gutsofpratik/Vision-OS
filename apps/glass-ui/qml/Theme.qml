pragma Singleton
import QtQuick
// Glass design tokens — single source for shell + apps (shell/qml/Theme.qml
// is the pre-glass-ui copy; migrate shell to `import GlassUI` once this
// compiles on Arch, then delete the duplicate). 13px density, hairline
// borders, translucent glass chrome, blue ON. Original tokens, no Apple
// or Microsoft assets. Writable props are set from GlassPreferences at
// app startup (see each app's main.cpp); defaults match the prototype.
QtObject {
    property bool dark: true
    property color accent: "#0a84ff" // blue ON, per Pratik Dec 16
    // Per-app accent (video grammar: Notes yellow, Calendar red,
    // Clock orange, Settings blue). Defaults to the system accent;
    // an app sets Theme.appAccent once at startup and primary
    // buttons, focus rings, menu hover and sheet pills follow it.
    // Selection/sidebar grammar stays context-based, not this.
    property color appAccent: accent
    // Focus-visible state: rings show for keyboard navigation,
    // never stuck on after a mouse click (video-study 29 P1 --
    // the click-stuck blue border was the most Linux-y state bug).
    // Mouse handlers call noteMouseFocus() before forceActiveFocus;
    // focusable components call noteFocusArrival() when focus lands
    // outside that click window (Tab / arrow arrival).
    property bool keyboardNavigation: true
    property double _mouseFocusStamp: 0
    function noteMouseFocus() {
        keyboardNavigation = false
        _mouseFocusStamp = Date.now()
    }
    function noteFocusArrival() {
        if (Date.now() - _mouseFocusStamp > 80)
            keyboardNavigation = true
    }
    function noteKeyboard() { keyboardNavigation = true }
    // Modal overlay stack (batch1057): sheets claim a z by OPEN
    // time, above popover (19000) / menu+dialog (20000) opened
    // before them, below tooltip (30000). Wraps before tooltip.
    property int _overlaySeq: 21000
    function claimOverlayZ() {
        _overlaySeq += 10
        if (_overlaySeq >= 29000) _overlaySeq = 21010
        return _overlaySeq
    }
    // Local path -> file:// URL with each segment percent-encoded.
    // Raw "file://" + path breaks on '#', '?', '%' and spaces in
    // real filenames (photo/wallpaper/icon paths): '#' starts a
    // fragment, so the Image silently loads the wrong file or
    // nothing. Already-formed file:// URLs pass through (builtin
    // wallpaper URLs arrive encoded from the backend).
    function fileUrl(path) {
        if (!path) return ""
        var p = String(path)
        if (p.indexOf("file://") === 0) return p
        return "file://" + p.split("/").map(encodeURIComponent).join("/")
    }
    // Accent AS TEXT (labels/links) on windowBody: the raw accent is
    // a fill colour -- pale yellow vanishes on the light body, navy
    // on the dark body. Keep hue+saturation, walk HSL lightness
    // toward white (dark) / black (light) until the WCAG contrast
    // against the nominal windowBody clears 4.6:1 (7:1 under
    // Increase Contrast). Lightness alone cannot be clamped by a
    // fixed range: saturated blue needs a far higher lightness than
    // yellow for the same luminance, so iterate on real contrast.
    // Already-readable accents pass through unchanged. Fills,
    // borders, selection and toggles keep the raw accent.
    // Shared sRGB linearisation (accentText/accentInk each defined
    // their own copy inside the binding, re-created per eval).
    function _lin(v) {
        return v <= 0.03928 ? v / 12.92
                            : Math.pow((v + 0.055) / 1.055, 2.4)
    }
    function _lum(c) {
        return 0.2126 * _lin(c.r) + 0.7152 * _lin(c.g)
             + 0.0722 * _lin(c.b)
    }
    // Shared contrast walk for accent/appAccent AS TEXT: keep
    // hue+saturation, walk HSL lightness until WCAG contrast
    // against the nominal solid body clears the target.
    function _readableText(src) {
        // Nominal solid body, NOT windowBody: windowBody alpha
        // follows glassAlpha, so a Clear/Tinted slider drag
        // re-ran this whole WCAG walk (<=60 iterations, pow per
        // channel) on every tick for an unchanged result.
        // Qt.color(): _lum reads .r/.g/.b, and a bare string has
        // none -- bg was NaN, the ratio never cleared the target,
        // and accent-as-text always walked to pure black (light)
        // or pure white (dark) instead of a readable accent.
        var bg = _lum(Qt.color(dark ? "#1d1d1d" : "#f4f4f7"))
        var target = increaseContrast ? 7.0 : 4.6
        var h = src.hslHue
        if (h < 0) h = 0 // achromatic: hue undefined, saturation is 0
        var s = src.hslSaturation
        var l = src.hslLightness
        var step = dark ? 0.02 : -0.02
        var c = Qt.hsla(h, s, l, 1)
        for (var i = 0; i < 60; ++i) {
            var y = _lum(c)
            var ratio = (Math.max(y, bg) + 0.05)
                      / (Math.min(y, bg) + 0.05)
            if (ratio >= target) break
            l = Math.max(0, Math.min(1, l + step))
            c = Qt.hsla(h, s, l, 1)
            if (l === 0 || l === 1) break
        }
        return c
    }
    readonly property color accentText: _readableText(accent)
    // Foreground ON an accent fill (primary-button label, check on a
    // selected row): dark ink once the accent's relative luminance
    // is high enough that white washes out (yellow/orange/green/
    // cyan); saturated mid accents (blue/purple/pink/red) keep
    // white, matching the existing on-accent convention.
    readonly property color accentInk: {
        var y = 0.2126 * _lin(accent.r) + 0.7152 * _lin(accent.g)
              + 0.0722 * _lin(accent.b)
        return y > 0.30 ? "#1c1c20" : "white"
    }
    // Ink ON an appAccent fill / appAccent AS text: same luminance
    // rules as accentInk/accentText, on the app colour.
    readonly property color appAccentInk: {
        var y = 0.2126 * _lin(appAccent.r) + 0.7152 * _lin(appAccent.g)
              + 0.0722 * _lin(appAccent.b)
        return y > 0.30 ? "#1c1c20" : "white"
    }
    // Opaque app-accent fill (translucent accent over glass read
    // washed; fills are solid, text walks for contrast).
    readonly property color appAccentFill: Qt.rgba(appAccent.r,
        appAccent.g, appAccent.b, 1)
    // Same WCAG walk as accentText, NOT a fixed lighter/darker
    // factor: Qt.darker(pale yellow/cyan, 1.35) stayed near-white
    // on the light body, so app-accent glyphs/labels (Share header,
    // selected sidebar rows) washed out in light mode.
    readonly property color appAccentText: appAccent === accent
        ? accentText
        : _readableText(appAccent)
    property real glassAlpha: 0.2    // Clear default; Tinted preset is 0.78
    // Tahoe glass presets (macos-tahoe-liquid-kde Water/Normal/
    // Frosting grammar): Water = clearest, most refraction;
    // Frosting = most blur/tint. Normal is the mac default.
    property string glassPreset: "normal"   // water | normal | frosted
    readonly property real glassBlurPx: glassPreset === "water" ? 7
        : glassPreset === "frosted" ? 32 : 17
    readonly property real glassTintMix: glassPreset === "water" ? 0.10
        : glassPreset === "frosted" ? 0.46 : 0.24
    readonly property real glassThickness: glassPreset === "water" ? 22
        : glassPreset === "frosted" ? 10 : 16
    property bool reduceTransparency: false
    // Settings > Accessibility > Increase contrast (shared store,
    // via Prefs): solid glass + stronger rims/hairline/muted,
    // mirroring shell Theme. Clear material otherwise.
    property bool increaseContrast: false
    property bool reduceMotion: false
    // Software/VM graphics (set by GlassWindow from its
    // GraphicsInfo gate, same truth as the corner clip /
    // GlassSlab): app entrance/exit/sidebar/spring durations
    // snap to 0 below, mirroring shell Theme gen740. On the
    // software backend every animation frame is a full-window
    // raster + KWin llvmpipe blend; under TCG load a frame
    // takes seconds, so a 110-240 ms transition is minutes
    // of invisible-but-open app window (gen746 screenshot
    // run: processes ran, Dock dots appeared, most app
    // windows never painted). First frame is the settled
    // window. Real GPUs keep full motion; nothing else in
    // this Theme changes on software.
    property bool softwareGlass: false
    // One shared solid-glass gate: a dozen tokens below used to
    // each re-evaluate `reduceTransparency || increaseContrast`
    // whenever dark/glassAlpha moved (slider drags repaint all).
    readonly property bool solidGlass: reduceTransparency || increaseContrast
    // Edge overlays (specular/rim/sheen strips) exist only with
    // transparency on: one gate instead of every token + component
    // re-checking reduceTransparency on each appearance flip.
    readonly property bool edgesOn: !reduceTransparency
    // accentText/accentInk above (parallel batch) own pale-accent legibility.
    // Shared glassAlpha products: a slider drag re-evaluates every
    // token below; the common factors compute once here.
    readonly property real _ga10: glassAlpha * 0.10
    readonly property real _ga20: glassAlpha * 0.20
    readonly property real _ga40: glassAlpha * 0.40
    // Shared solid fills: glass/glassStrong and capsule/grouped
    // each recomputed the identical solid colour per flip.
    readonly property color _solidPanel: dark ? "#232323" : "#f2f2f5"
    readonly property color _solidCard: dark ? Qt.rgba(0.16,0.16,0.16,1)
                                             : Qt.rgba(0.94,0.94,0.95,1)
    // Glass material (Pratik Dec 19 rule, batch1142 F2): Clear
    // truly clear both modes, safed milky ONLY light+Tinted,
    // Tinted dark = charcoal never white (video f-0386 dark
    // slate). The old white-alpha fill washed every dark
    // Tinted panel milky grey and milked light Clear panels.
    readonly property color glass: solidGlass ? _solidPanel
        : dark ? Qt.rgba(0.13, 0.13, 0.14, 0.10 + glassAlpha * 0.55)
               : Qt.rgba(1, 1, 1, 0.04 + glassAlpha * 0.50)
    readonly property color glassStrong: solidGlass ? _solidPanel
        : dark ? Qt.rgba(0.13, 0.13, 0.14, 0.16 + glassAlpha * 0.55)
               : Qt.rgba(1, 1, 1, 0.08 + glassAlpha * 0.55)
    // Floating-panel frost (batch1142 F1): no in-window
    // backdrop blur exists, so a clear fill ghosted sharp text
    // through menus/banners. Near-opaque frost, charcoal dark
    // / milky light, firmer Clear -> Tinted; text reads clean
    // like video 08:10 menus. In-flow cards keep grouped/
    // capsule steps on the pure content surface.
    readonly property color panelGlass: solidGlass ? _solidPanel
        : dark ? Qt.rgba(0.13, 0.13, 0.14, 0.72 + glassAlpha * 0.20)
               : Qt.rgba(1, 1, 1, 0.72 + glassAlpha * 0.20)
    // batch1102 TrafficLights: off/inactive disc needs a contrast
    // floor over Clear wallpaper detail (off alone ~1.25:1 light);
    // one inset token so clusters stop drifting app to app.
    readonly property color trafficOff: increaseContrast
        ? (dark ? Qt.rgba(1, 1, 1, 0.45) : Qt.rgba(0, 0, 0, 0.38))
        : (dark ? Qt.rgba(1, 1, 1, 0.32) : Qt.rgba(0, 0, 0, 0.22))
    readonly property int trafficLightInset: 14
    readonly property color hairline: increaseContrast
        ? (dark ? Qt.rgba(1, 1, 1, 0.55) : Qt.rgba(0, 0, 0, 0.45))
        : dark ? Qt.rgba(1, 1, 1, 0.20) : Qt.rgba(0, 0, 0, 0.15) // shell mirror
    // Panel border (batch1142 F4): Reduce Transparency firms
    // the hairline like the shell panel (0.30 dark / 0.22
    // light) so a solid RT fill never gets the weakest edge.
    readonly property color panelHairline: reduceTransparency
        ? (dark ? Qt.rgba(1, 1, 1, 0.30) : Qt.rgba(0, 0, 0, 0.22))
        : hairline
    readonly property color text: dark ? "white" : "#1c1c20"
    readonly property color muted: increaseContrast
        ? (dark ? Qt.rgba(1, 1, 1, 0.95) : Qt.rgba(0, 0, 0, 0.88))
        : dark ? Qt.rgba(1, 1, 1, 0.72) : Qt.rgba(0, 0, 0, 0.62) // shell mirror: 0.55/0.65 under 4.5:1 on bright art
    // Increase Contrast lifts the off track too (batch1092 F10:
    // IC used to move hairline/focusRing only, barely changing
    // the switch); shell mirror values otherwise.
    readonly property color off: increaseContrast
        ? (dark ? Qt.rgba(1, 1, 1, 0.38) : Qt.rgba(0, 0, 0, 0.28))
        : dark ? Qt.rgba(1, 1, 1, 0.20) : Qt.rgba(0, 0, 0, 0.10)
    // Switch hover step (batch1092 F10) + readable disabled
    // switch (F7): knob is a clear grey step off the disabled
    // track (was disabledCapsule ~1.1:1, position invisible),
    // disabled-on keeps a muted accent so state stays readable.
    readonly property color toggleOffHover: increaseContrast
        ? (dark ? Qt.rgba(1, 1, 1, 0.46) : Qt.rgba(0, 0, 0, 0.36))
        : dark ? Qt.rgba(1, 1, 1, 0.28) : Qt.rgba(0, 0, 0, 0.16)
    readonly property color toggleDisabledKnob: increaseContrast
        ? (dark ? Qt.rgba(1, 1, 1, 0.78) : Qt.rgba(0, 0, 0, 0.48))
        : dark ? Qt.rgba(1, 1, 1, 0.60) : Qt.rgba(0, 0, 0, 0.30)
    readonly property color toggleDisabledOn: Qt.rgba(appAccent.r,
        appAccent.g, appAccent.b, increaseContrast ? 0.62 : 0.45)
    // Disk usage bar + legend share ONE token per segment
    // (batch482, testing479 F2): the Free legend dot used to be
    // its own near-invisible grey while the free segment was
    // Theme.off alpha blended over content, so dot and segment
    // never matched. Free is now an explicit opaque step a
    // little stronger than that blend; Increase Contrast firms
    // all three. Bar segment and legend dot read the same token.
    readonly property color usageUsed: Qt.rgba(accent.r, accent.g, accent.b, 1)
    readonly property color usageOther: increaseContrast
        ? (dark ? "#8e8e98" : "#6e6e78")
        : (dark ? "#5a5a62" : "#a9a9b2")
    readonly property color usageFree: increaseContrast
        ? (dark ? "#8a8a92" : "#a8a8b2")
        : (dark ? "#5c5c64" : "#c9c9d1")
    // Material law (Pratik Dec 20, video Finder f-0232 light /
    // round2 f-0386 dark): ONLY the left sidebar is transparent.
    // The main content surface is PURE and OPAQUE -- white in
    // light, flat dark charcoal in dark (video content sampled
    // #252621 with wallpaper cast; neutral token #262626). No
    // washed/translucent content, no top gradient band, and the
    // Clear/Tinted slider never moves the content surface.
    readonly property color contentSurface: dark ? "#262626" : "#ffffff"
    readonly property real bodyAlpha: 1
    readonly property color windowBody: contentSurface
    readonly property color windowBodyTop: contentSurface
    // Scroll-edge frost (Pratik Dec 20): content scrolling under
    // the toolbar / bottom edge BLURS into the surface -- it is
    // never a black shadow gradient. GlassScrollEdge renders a
    // content-colour frost fade (sampled blur where the GPU
    // path paints, frost gradient under software RHI).
    readonly property int scrollEdgeHeight: 30
    // batch1167: alpha follows Clear/Tinted like the sidebar
    // glass -- Clear (0.2) 0.64, Tinted (0.78) 0.90, solid 1 --
    // so the edge is never an opaque milky/charcoal band over
    // coloured rows; contentSurface itself stays pure/opaque.
    readonly property color scrollEdgeFrost: solidGlass
        ? contentSurface
        : Qt.rgba(contentSurface.r, contentSurface.g,
                  contentSurface.b, 0.55 + glassAlpha * 0.45)
    // Toolbar capsules cast NO shadow (Pratik Dec 24 random-
    // shadows removal; supersedes Dec 20 buttons-cast):
    // rim + hairline on the content surface, like mac glass
    // pills. Transparent no-op token, root-kills hand-rolled
    // app toolbar shadows too. App-window shadow only
    // (KDecoration).
    readonly property color toolbarShadow: "transparent"
    readonly property color toolbarGlass: "transparent"
    // Knob underside shadow, shell Theme mirror (batch72/76):
    // the white slider/toggle knob carried only its hairline
    // border, so on the pale grouped card in Light its edge
    // washed out (card 243 vs knob 255, same study wallpaper).
    readonly property color knobShadow: dark
        ? Qt.rgba(0, 0, 0, 0.50) : Qt.rgba(0, 0, 0, 0.26)
    readonly property real knobShadowOpacity: 0.12 // knob whisper only, shell mirror
    // Sidebar sits DARKER than content in both appearances
    // (round2 7:41 dark Finder: sidebar ~#1e201f, content
    // ~#272924; round1 2:50 Settings: pale-grey sidebar, white
    // content). A white-alpha fill lightened the dark sidebar
    // above the content step -- wrong direction. Grey-tinted
    // Clear fill keeps wallpaper colour while stepping down.
    // Clear = truly clear sidebar both modes (wallpaper/body
    // carries it); milky white ONLY as glassAlpha -> Tinted in
    // light, charcoal tint in dark (Pratik Dec 19 rule). Old
    // 0.61 light / 0.76 dark at Clear read milky-lavender /
    // pure-black slab.
    // The sidebar is the ONE transparent pane in an app window
    // (Pratik Dec 20): wallpaper colour bleeds through it in
    // both modes (light f-0232 pink cast, dark f-0386 darker
    // than content), while content stays pure/opaque above.
    // Milky white only as glassAlpha -> Tinted in light,
    // charcoal tint in dark (Pratik Dec 19 rule).
    // HEAVILY FROSTED, not clear-through (Pratik Dec 20, video
    // f-0232 sampled: sidebar 245-255 near-white, faint tint
    // only; round2 f-0386 dark: near-black frost). Alpha 0.55
    // showed raw wallpaper stripes -- nothing like video.
    // Alpha calibrated on f-0232/f-0386 samples: light sidebar
    // #f5f5fd (top, over navy/pink) -> #faf5f2 (bottom, over
    // yellow) vs pure-white content; dark sidebar a step below
    // #262626 content. That is a heavily frosted veil (~0.90),
    // NOT opaque: hue must shift with the wallpaper behind it,
    // which only happens if the window body is cut out under
    // the sidebar (GlassWindow sidebarPaneWidth) -- at 0.96
    // over an opaque body it was a flat tinted slab.
    // Pratik photo Dec 23 (Disks, dark): 0.90 alpha of near-black
    // over a blue-sky wallpaper read as an opaque black slab --
    // no frost, no wallpaper hue. Lower alpha on a lighter base
    // keeps the heavily-frosted step below content while the
    // wallpaper hue still carries through (f-0232 light pink
    // cast / dark Finder slate cast). Clear (glassAlpha 0.2)
    // dark 0.84 / light 0.90; Tinted (0.78) dark 0.90 /
    // light 0.95 -- Tinted is firmer, never a slab.
    // Dec 26 (Pratik photos, dark Files over blue sky): the
    // 0.84-alpha near-black base read as an opaque black slab
    // with no wallpaper hue -- more transparent, mac-like
    // frost. Clear (glassAlpha 0.2): dark 0.73 over a slightly
    // lifted base (sky/hills carry through as slate), light
    // 0.88 (wallpaper tint visible, f-0232 pink->cream cast;
    // VM blur is off, so light alpha alone must hide stripe
    // edges -- lower read as raw wallpaper in the render).
    // Tinted (0.78): dark 0.82 / light 0.94, firmer but never
    // a slab. Content stays pure opaque above. (Calibrated
    // on the study wallpaper render: lower than this and the
    // unblurred stripes read through the frost.)
    // Set by GlassWindow from GlassBlur.available (Theme must
    // not import GlassUI: singleton cycle risk).
    property bool sidebarBlurAvailable: false
    // Dec 30: alpha follows ACTUAL blur. sidebarBlurAvailable is
    // false on VM/software renderers (gen736 mouse-freeze stand-
    // down: glass-session also disables KWin blur there), so the
    // low blur tint over sharp wallpaper read as a striped dark
    // strip, not mac frost. No-blur = flat mac frost step below
    // content (f-1491 dark charcoal / f-0529 light near-white),
    // wallpaper cast only faint. Real-GPU blur path unchanged.
    readonly property color sidebarGlass: solidGlass
        ? (dark ? "#1b1b1d" : "#f4f4f6")
        : dark ? (sidebarBlurAvailable
            ? Qt.rgba(0.13, 0.13, 0.14, 0.64 + glassAlpha * 0.24) // blur averages wallpaper; Clear 0.69 / Tinted 0.83
            : Qt.rgba(0.13, 0.13, 0.14, 0.92 + glassAlpha * 0.08)) // no blur (VM): Clear 0.94 / Tinted 0.98 flat frost
               : (sidebarBlurAvailable
            ? Qt.rgba(0.98, 0.98, 0.99, 0.86 + glassAlpha * 0.10)
            : Qt.rgba(0.98, 0.98, 0.99, 0.94 + glassAlpha * 0.06))
    readonly property color contentGlass: contentSurface
    // Capsules are the app-side card step: same slider coherence as
    // shell Theme.card. At Clear (0.2) dark 0.16 / light 0.42,
    // unchanged; Reduce Transparency / Increase Contrast go solid.
    // Light capsule/grouped are BLACK-alpha grey steps: content
    // surfaces are opaque white (material law), so the old
    // white-alpha fills were white-on-white -- cards, search
    // pill, pickers and secondary buttons had no visible fill
    // in light mode (video: grey step on white, f-1486).
    readonly property color capsule: solidGlass ? _solidCard
        : dark ? Qt.rgba(1,1,1, 0.12 + _ga20)
               : Qt.rgba(0,0,0, 0.055 + glassAlpha * 0.03)
    readonly property color capsuleHover: solidGlass
        ? (dark ? Qt.rgba(0.22,0.22,0.22,1) : Qt.rgba(0.90,0.90,0.91,1))
        : dark ? Qt.rgba(1,1,1, 0.18 + _ga40)
               : Qt.rgba(0,0,0, 0.09 + glassAlpha * 0.04)
    // Secondary BUTTON fill (batch1097 F10): firmer step than
    // capsule so the label stays legible over Clear wallpaper
    // detail -- still alpha glass, no milky fill added.
    readonly property color buttonCapsule: solidGlass ? _solidCard
        : dark ? Qt.rgba(1,1,1, 0.17 + _ga20)
               : Qt.rgba(0,0,0, 0.085 + glassAlpha * 0.03)
    readonly property color buttonCapsuleHover: solidGlass
        ? (dark ? Qt.rgba(0.24,0.24,0.24,1) : Qt.rgba(0.88,0.88,0.89,1))
        : dark ? Qt.rgba(1,1,1, 0.23 + _ga40)
               : Qt.rgba(0,0,0, 0.12 + glassAlpha * 0.04)
    // Liquid Glass edges, mirroring shell Theme tokens: top rim
    // catches light, bottom rim shades, 1px inner glow ring.
    // Reduce Transparency flattens all of them (opaque panel).
    readonly property color specular: "transparent" // Dec 26: no painted rim; real displacement + hairline only
    readonly property color rimTop: "transparent" // Dec 26: no painted rim; real displacement + hairline only
    readonly property color rimBottom: "transparent" // Dec 26: no painted rim; real displacement + hairline only
    readonly property color innerGlow: "transparent" // Dec 26: no painted rim; real displacement + hairline only
    readonly property color glassSheenTop: !edgesOn
        ? "transparent"
        : dark ? Qt.rgba(1,1,1,0.02) : Qt.rgba(1,1,1,0.055)
    // Dec 27: flat frost, mac sidebar has NO vertical shade
    // gradient (f-0529/f-1491 uniform material top to bottom);
    // the black 0.12 bottom shade was half the "black slab" read.
    readonly property color glassShadeBottom: "transparent"
    readonly property color separator: increaseContrast
        ? (dark ? Qt.rgba(1,1,1,0.45) : Qt.rgba(0,0,0,0.40))
        : dark ? Qt.rgba(1,1,1,0.14) : Qt.rgba(0,0,0,0.14)
    // Light grouped was 0.66 white at Clear -- a Tinted slab on a
    // Clear window. 0.46 at Clear, firmer only as the slider moves.
    readonly property color grouped: solidGlass ? _solidCard
        : dark ? Qt.rgba(1,1,1, 0.04 + _ga10)
               : Qt.rgba(0,0,0, 0.045 + glassAlpha * 0.02)
    readonly property color content: contentSurface
    // Light selection ladder (batch79, same study wallpaper):
    // hover 0.07 painted 229 on the frosted sidebar and selection
    // 0.08 painted 227 -- a hovered unselected row read as the
    // selected row (dark ladder 37/51/63 was already clear).
    // Light selection 0.11 / selection-hover 0.15 restore even
    // steps (hover 229 / selected ~219 / selected-hover ~209);
    // disabled capsule 0.04 stays flat, dark untouched.
    readonly property color sidebarSelection: increaseContrast
        ? (dark ? Qt.rgba(1,1,1,0.24) : Qt.rgba(0,0,0,0.16))
        : dark ? Qt.rgba(1,1,1,0.14) : Qt.rgba(0,0,0,0.11)
    readonly property color sidebarSelectionHover: dark ? Qt.rgba(1,1,1,0.19) : Qt.rgba(0,0,0,0.15)
    // Disabled controls (mac grammar): desaturate to grey, do NOT fade
    // the whole control with opacity — blanket 0.45 put a disabled
    // primary label at ~2.3:1 (dark) / ~1.8:1 (light) over the body.
    // These tokens keep the label >= 5.6:1 against its own fill in
    // both appearances (WCAG AA for normal text is 4.5:1; disabled
    // controls are exempt, but the label must stay legible).
    readonly property color disabledText: dark ? Qt.rgba(1,1,1,0.72) : Qt.rgba(0,0,0,0.62)
    // Disabled GLYPH ink (toolbar chevrons, sidebar toggle):
    // frames f-0232/f-1486 show pale grey, far lighter than
    // disabledText (which is for legible disabled labels).
    // Increase Contrast lifts it, never to full ink.
    readonly property color disabledGlyph: increaseContrast
        ? (dark ? Qt.rgba(1,1,1,0.62) : Qt.rgba(0,0,0,0.62)) // batch642 F8
        : (dark ? Qt.rgba(1,1,1,0.30) : Qt.rgba(0,0,0,0.28))
    // Disabled MENU rows (context/share/popup menus) fade to
    // this opacity of primary ink, mac grammar (Pratik
    // Dec 22). disabledText above stays for disabled
    // CONTROLS, whose labels must remain legible; menu
    // options that cannot be used must read faded.
    // Increase Contrast lifts the fade, never removes it.
    readonly property real menuDisabledOpacity:
        increaseContrast ? 0.5 : 0.38
    // Grey fill replacing accent/danger on a disabled prominent button.
    // IC-aware (batch1092 F10): Increase Contrast firms disabled
    // fills instead of leaving them at the washed default.
    readonly property color disabledFill: increaseContrast
        ? (dark ? Qt.rgba(1,1,1,0.30) : Qt.rgba(0,0,0,0.20))
        : dark ? Qt.rgba(1,1,1,0.16) : Qt.rgba(0,0,0,0.08)
    // Weaker capsule for a disabled secondary button / segmented track.
    readonly property color disabledCapsule: increaseContrast
        ? (dark ? Qt.rgba(1,1,1,0.12) : Qt.rgba(0,0,0,0.10))
        : dark ? Qt.rgba(1,1,1,0.05) : Qt.rgba(0,0,0,0.04)
    // Read-only ON fill (batch772): granted must still read
    // granted when editing is impossible -- desaturated but
    // clearly above disabledCapsule, IC lifts both steps.
    readonly property color disabledSelection: increaseContrast
        ? (dark ? Qt.rgba(1,1,1,0.30) : Qt.rgba(0,0,0,0.24))
        : dark ? Qt.rgba(1,1,1,0.16) : Qt.rgba(0,0,0,0.12)
    // Increase Contrast strengthens hover/selection alpha
    // (batch697 testing694 F10: alpha-fill was the only
    // selected distinction, with no IC branch at all).
    readonly property color hover: increaseContrast
        ? (dark ? Qt.rgba(1,1,1,0.16) : Qt.rgba(0,0,0,0.14))
        : (dark ? Qt.rgba(1,1,1,0.08) : Qt.rgba(0,0,0,0.07))
    readonly property color selection:
        Qt.rgba(accent.r, accent.g, accent.b,
                increaseContrast ? 0.45 : 0.28)
    // Pressed-on shade (batch772): pressing an already-on chip
    // must not be pixel-identical to rest.
    readonly property color selectionPressed: increaseContrast
        ? Qt.rgba(accent.r, accent.g, accent.b, 0.62)
        : Qt.rgba(accent.r, accent.g, accent.b, 0.44)
    readonly property color danger: "#e5484d"
    // Finder tag colour (batch712, Testing batch709 F5/F9): the
    // one colour table, shared by TagDots and the Get Info
    // presets -- it used to live on an invisible TagDots instance
    // inside GetInfo. Pale dots deepen in Light (they vanished
    // on the light sidebar); red/blue/purple deepen in Light too
    // now (fixed fills washed out on pure-white content and the
    // blue dot vanished on accent selection). Increase Contrast
    // / Reduce Transparency take one more step away from the
    // surface. Custom tags and grey/gray share the grey grammar.
    function tagColor(name) {
        var c
        switch (String(name).toLowerCase()) {
        case "red":    c = dark ? "#e5484d" : "#c62f35"; break
        case "orange": c = dark ? "#f08c2e" : "#c96a12"; break
        case "yellow": c = dark ? "#e8b93e" : "#b8860b"; break
        case "green":  c = dark ? "#46b96a" : "#2e8b4f"; break
        case "blue":   c = dark ? "#0a84ff" : "#0060df"; break
        case "purple": c = dark ? "#7d5cff" : "#5e3ae0"; break
        default:       c = dark ? "#8e8e93" : "#6e6e73"; break
        }
        if (increaseContrast || reduceTransparency)
            c = dark ? Qt.lighter(c, 1.25) : Qt.darker(c, 1.25)
        return c
    }
    // Round1 tokens (a8d49db4) consumer apps already read:
    // opaque accent fill, danger text/fill steps, neutral
    // focus ring (NO blue focus anywhere -- round1 21:30 auth
    // field aside, keyboard focus is a quiet neutral edge).
    readonly property color accentFill: Qt.rgba(accent.r, accent.g, accent.b, 1)
    readonly property color dangerText: dark ? "#ff6961" : "#d70015"
    readonly property color dangerFill: "#d92d20"
    readonly property color focusRing: increaseContrast
        ? (dark ? Qt.rgba(1, 1, 1, 0.75) : Qt.rgba(0, 0, 0, 0.65))
        // batch1092 F10: 0.38/0.30 read ~2.1:1 on the content
        // surface, under the 3:1 non-text floor; 0.60/0.50 clear it.
        : dark ? Qt.rgba(1, 1, 1, 0.60) : Qt.rgba(0, 0, 0, 0.50)
    readonly property int focusRingWidth: 1
    readonly property int focusRingOffset: 3
    // Pratik Dec 23 + Dec 24: glass shadows removed, mirror
    // shell Theme -- menus/popovers/dialogs/sheets/tooltips
    // cast none (hard offset rects read as grey slabs, mac
    // glass carries rim/hairline only). Empty models =
    // zero shadow rects instantiated. Geometry tokens stay
    // so slack/clamps don't shift.
    readonly property int shadowAnchoredY: 0   // menu, popover
    readonly property int shadowCentredY: 0    // dialog, sheet
    readonly property int shadowContactY: 0
    readonly property real shadowContactOpacity: 0
    readonly property var shadowOpacities: []
    readonly property var pieceShadowOpacities: []
    readonly property int pieceShadowOffsetY: 3
    readonly property int pieceShadowSpread: 6
    // Share/popover row hover is GREY, never accent (round1
    // 7:48 Share sheet rows; accent hover is menu grammar).
    readonly property color popoverRowHover: hover
    readonly property color plateGlass: glass
    readonly property color pieceShadow: shadowSoft
    readonly property color rimSide: rimTop
    readonly property color rimCorner: rimTop
    readonly property color innerGlowTop: innerGlow
    readonly property color innerGlowSide: innerGlow
    // Round1 modality name; keyboardNavigation is the live flag.
    readonly property bool keyboardFocus: keyboardNavigation
    // Sub-dialog panel: near-opaque glassStrong (content must not ghost
    // through dialog/menu text). One token, was recomputed identically
    // in Dialog/Sheet/Popover/ContextMenu.
    // Dialogs stay near-opaque neutral grey/white (not Clear fill):
    // modal text must never ghost over window content. Reduce
    // Transparency / Increase Contrast go fully solid (batch1127
    // F8): no 0.97 ghosting under RT/IC.
    readonly property color panelColor: solidGlass ? _solidPanel
        : dark ? Qt.rgba(0.14, 0.14, 0.14, 0.97)
               : Qt.rgba(0.97, 0.97, 0.97, 0.97)
    // Modal backdrop (video 07:34/08:03): light mode is a pale grey
    // desaturating wash that LIGHTENS the parent, never a black dim;
    // dark mode keeps a black dim (Clock sheet 16:27). One token:
    // dialog, sheet and hand-rolled surfaces all follow. No
    // in-window backdrop blur exists, so the wash itself carries
    // the desaturation: neutral grey, strong enough that sharp
    // text/stripes behind stop competing (batch1127 F8); RT/IC
    // flatten it further toward solid.
    readonly property color backdrop: solidGlass
        ? (dark ? Qt.rgba(0, 0, 0, 0.78)
                : Qt.rgba(0.92, 0.92, 0.94, 0.88))
        : dark ? Qt.rgba(0, 0, 0, 0.55)
               : Qt.rgba(0.92, 0.92, 0.94, 0.68)
    // Modal stack (batch1127 F3): GlassDialogs push on open, pop
    // on close; only the top dialog per window owns Esc/Return/
    // focus, so two stacked dialogs never make the window-scoped
    // shortcuts ambiguous. Entries {d: dialog, w: window}; the
    // array is reassigned so bindings re-evaluate.
    property var modalStack: []
    function modalPush(d, w) {
        var s = modalStack.filter(function(e) { return e.d !== d })
        s.push({ d: d, w: w })
        modalStack = s
    }
    function modalPop(d) {
        modalStack = modalStack.filter(function(e) {
            return e.d !== d })
    }
    // Sheet material (batch1057): near-opaque for text legibility
    // but follows Clear->Tinted (glassAlpha) instead of one slab
    // in every mode; solid under Reduce Transparency / Increase
    // Contrast. Backdrop likewise flattens to a near-solid wash
    // under solidGlass instead of staying translucent.
    readonly property color sheetPanel: solidGlass ? _solidPanel
        : dark ? Qt.rgba(0.14, 0.14, 0.14, 0.88 + glassAlpha * 0.10)
               : Qt.rgba(0.97, 0.97, 0.97, 0.90 + glassAlpha * 0.08)
    readonly property color sheetBackdrop: solidGlass
        ? (dark ? Qt.rgba(0, 0, 0, 0.72)
                : Qt.rgba(0.92, 0.92, 0.94, 0.88))
        : backdrop
    // Menu/popover/tooltip material: frosted near-opaque in BOTH
    // appearances (video menus 08:10 read clean over any wallpaper).
    // Clear glass is for chrome; text menus get this one shared
    // token so shell and app menus stop being two materials.
    // Alpha eased 0.86 -> 0.82/0.84 (Dec 23 premium menu):
    // the frost fill itself carries the material (no painted
    // rim/sheen since Dec 26, no in-window backdrop blur).
    readonly property color menuGlass: solidGlass ? _solidPanel
        : dark ? Qt.rgba(0.16, 0.16, 0.17, 0.82)
               : Qt.rgba(0.98, 0.98, 0.99, 0.84)
    // Help-tag material (batch1082 F6): a tooltip is a small
    // text surface floating over arbitrary wallpaper/content,
    // so it takes the frosted near-opaque step (0.97), not the
    // menu alpha that ghosted its 11px label; Clear truly clear
    // stays for chrome/sidebar. Shell Theme has the same name.
    readonly property color tooltipGlass: solidGlass ? _solidPanel
        : dark ? Qt.rgba(0.16, 0.16, 0.17, 0.97)
               : Qt.rgba(0.98, 0.98, 0.99, 0.97)
    // Slider value bubble (batch1087): frosted near-opaque so
    // the readout never ghosts on Clear glass over a bright
    // wallpaper patch; Clear stays truly clear on chrome.
    readonly property color sliderBubbleGlass: solidGlass ? _solidPanel
        : dark ? Qt.rgba(0.16, 0.16, 0.17, 0.94)
               : Qt.rgba(0.98, 0.98, 0.99, 0.94)
    // Segmented selection is NEVER blue/accent (video 13:23): a
    // grey track with a lighter pill. Light track/pill follow
    // glassAlpha like dark: Clear is translucent, Tinted milky
    // (batch1107 F8). Light track is a grey step
    // so the white pill reads on white content (white-on-white
    // before); dark pill is a lighter grey than its track.
    readonly property color segmentedTrack: solidGlass
        ? (dark ? Qt.rgba(1,1,1,0.10) : Qt.rgba(0,0,0,0.07))
        : dark ? Qt.rgba(1,1,1,0.08 + _ga10)
               : Qt.rgba(0,0,0,0.03 + glassAlpha * 0.05)
    readonly property color segmentedPill: solidGlass
        ? (dark ? Qt.rgba(0.34,0.34,0.34,1) : "white")
        : dark ? Qt.rgba(1,1,1,0.22 + glassAlpha * 0.20)
               : Qt.rgba(1,1,1,0.55 + glassAlpha * 0.45)
    readonly property color segmentedPillDisabled: dark ? Qt.rgba(1,1,1,0.10)
                                                         : Qt.rgba(1,1,1,0.55)
    readonly property color windowSheen: !edgesOn ? "transparent"
        : Qt.rgba(1,1,1,dark ? 0.05 : 0.10)
    readonly property string font: "Inter"
    readonly property string monoFont: "JetBrains Mono"
    readonly property int fontSize: 13
    // Inter type ramp (mac scale, original font): quiet hierarchy.
    readonly property int largeTitle: 26
    readonly property int title1: 22
    readonly property int title2: 17
    readonly property int title3: 15
    readonly property int callout: 12
    readonly property int subhead: 11
    readonly property int footnote: 11
    readonly property int caption: 10
    readonly property int margin: 20
    // Sidebar metrics (Pratik Dec 23 19:03: "sidebar is not
    // looking like Mac at all on all the apps"; Settings local
    // fix same day promoted to shared tokens): width 216
    // (f-0232 Finder ~175/1015 window at capture scale, f-1486
    // Settings wider; mac default band 200-224), row 30,
    // glyph 18, label 8 after glyph, pill radius 10.
    readonly property int sidebarRow: 30
    readonly property int radius: 18
    readonly property int radiusSmall: 10
    // Writable: GlassSidebar divider drag sets it per app
    // process (batch1052 F8), persisted via Prefs.
    property int sidebarWidth: 216
    readonly property int toolbarHeight: 42
    // Window chrome (GlassWindow): corner radius in normal state (0 when
    // maximised/fullscreen), soft shadow colour for menus/dialogs/sheets
    // and the window inner-edge shade. Dark/light both covered.
    readonly property int windowRadius: 22
    // Transparent no-op (Dec 24): was 0.24 dark / 0.12 light
    // at full opacity in ~27 hand-rolled app surfaces
    // (dialogs, popovers, toasts, capsules) -- the strongest
    // "random shadows". Root-killed here; do not re-raise.
    readonly property color shadowSoft: "transparent"
    readonly property color windowShade: dark ? Qt.rgba(0, 0, 0, 0.28)
                                               : Qt.rgba(0, 0, 0, 0.12)
    // ---- Canonical pixel grid (POLISH8_DESIGN.md; base unit 4) ----
    // Spacing scale: use these, not literals. Half-steps only as named.
    readonly property int space2: 2
    readonly property int space4: 4
    readonly property int space6: 6
    readonly property int space8: 8
    readonly property int space10: 10
    readonly property int space12: 12
    readonly property int space16: 16
    readonly property int space20: 20
    readonly property int space22: 22
    readonly property int space28: 28
    readonly property int pageMargin: 20          // app content
    readonly property int formMargin: 28          // settings-form panes
    readonly property int sectionGap: 22
    readonly property int sectionHeaderGap: 6     // header -> card
    readonly property int sidebarInset: 0         // flush, never floating (Dec 23)
    readonly property int sidebarPad: 10          // glyph/chip inset inside pill
    readonly property int sidebarRowRadius: 10
    readonly property int sidebarChip: 24         // f-1486 coloured icon chip
    readonly property int sidebarChipRadius: 7
    readonly property int sidebarGlyph: 18
    readonly property int sidebarLabelX: 36       // pad 10 + glyph 18 + gap 8
    readonly property int sidebarChipLabelX: 42   // pad 10 + chip 24 + gap 8
    readonly property int sidebarFontSize: 13
    readonly property int sidebarSectionSize: 11
    // Sidebar motion (Pratik Dec 23 19:19: mac-smooth sidebar
    // show/hide, selection, hover, section expand everywhere):
    // show/hide slide ~240ms critically-damped ease-out (mac
    // sidebar toggle), selection/hover colour fades short.
    // Reduce Motion collapses all of it to instant/opacity.
    readonly property int sidebarAnimMs: reduceMotion || softwareGlass ? 0 : 240
    readonly property int sidebarFadeMs: softwareGlass ? 0 : reduceMotion ? reduceMotionColorMs : 110
    readonly property int groupHeaderLeft: 6
    readonly property int searchHeight: 32
    readonly property int rowHeight: 40           // grouped-list row
    readonly property int rowHeightDetail: 46     // label + detail (Devanagari-safe)
    readonly property int rowInset: 14            // label & control columns
    readonly property int chevronSize: 13
    // Frame/hairline weight (batch852 F5): real so fractional
    // display scaling is not int-snapped per edge; Increase
    // Contrast thickens window outlines, not just darkens them.
    readonly property real hairlineWidth: increaseContrast ? 2 : 1
    // Inactive window frame (batch852 F9): separator (0.14 alpha)
    // vanished over bright wallpaper in Light+Clear, leaving the
    // corners defined only by content contrast. Stronger than
    // separator, still clearly quieter than the active hairline.
    readonly property color inactiveHairline: increaseContrast
        ? hairline
        : dark ? Qt.rgba(1, 1, 1, 0.32) : Qt.rgba(0, 0, 0, 0.28)
    // Layout margin only (toolbar capsule strip inset); the
    // painted specular rim it named is gone since Dec 26.
    readonly property int specularInset: 14
    // Radius set (only these on chrome): chip/row/media/card/button/
    // capsule/panel/window. Anything else is artwork or a bug.
    readonly property int radiusChip: 6
    readonly property int radiusRow: 9
    readonly property int radiusMedia: 12
    readonly property int radiusCard: 16
    readonly property int radiusButton: 8
    readonly property int radiusCapsule: 16
    readonly property int radiusPanel: 18
    // Control geometry.
    readonly property int toggleW: 40
    readonly property int toggleH: 24
    readonly property int toggleKnob: 18
    readonly property int sliderH: 28
    readonly property int sliderTrack: 6
    readonly property int sliderThumb: 20
    readonly property int segmentedH: 28
    readonly property int segmentedPillH: 22
    readonly property int buttonH: 26
    readonly property int buttonHSmall: 24 // round1 small pill (sheet footers)
    readonly property int tooltipH: 24
    readonly property int tooltipGap: 10 // anchor-to-pill gap
    readonly property int tooltipMaxW: 480 // label wrap cap
    readonly property int iconButtonW: 34
    readonly property int iconButtonH: 28
    readonly property int iconGlyph: 17
    readonly property int groupH: 32
    readonly property int fieldH: 28
    readonly property int radiusField: 8   // form fields: soft rect, not capsule (search stays capsule)
    readonly property int menuRow: 28      // one menu grammar, shell + app
    readonly property int alertButtonH: 34 // stacked alert pill
    readonly property int tooltipDelayMs: 0 // hover 0 (Pratik Dec 20)
    // Typography line-height factors (no negative tracking: matra safety).
    readonly property real lineHeightBody: 1.25
    readonly property real lineHeightTitle: 1.15

    // ---- Motion: critically damped springs, NO bounce on chrome ----
    // Response R (s): omega = 2*pi/R, ~99% settled at t = R. Retargeting
    // preserves value+velocity (interrupt jump 0 px by construction).
    readonly property real responseMicro: 0.12
    readonly property real responseSnap: 0.18
    readonly property real responseControl: 0.24
    readonly property real responseWindow: 0.32
    readonly property real responsePage: 0.42
    readonly property real dampingChrome: 1.0     // never < 1 on chrome
    readonly property real exitFactor: 0.65       // exits = 0.65 x enter
    readonly property int paneMs: softwareGlass ? 0 : 70
    readonly property int paneTravel: 12
    readonly property int subpageTravel: 28
    readonly property int hoverMs: 0 // instant hover (Pratik Dec 20)
    readonly property int pressMs: 40
    readonly property real pressScale: 0.99
    readonly property real pressScaleIcon: 0.97
    // Reduce Motion: spatial travel -> 0, 100 ms opacity fade in final
    // geometry (RM1); controls commit instantly (RM0, 80 ms colour).
    readonly property int reduceMotionFadeMs: 100
    readonly property int reduceMotionColorMs: 80
    // Sub-dialog family (dialog/sheet/popover/menu): enter/exit pairs,
    // exit = 0.65 x enter; scale/rise are spatial (0 under RM).
    readonly property int dialogInMs: softwareGlass ? 0 : 110
    readonly property int dialogOutMs: softwareGlass ? 0 : 70
    readonly property real dialogScaleFrom: 0.96
    readonly property int sheetInMs: softwareGlass ? 0 : 110
    readonly property int sheetOutMs: softwareGlass ? 0 : 70
    readonly property int popoverInMs: softwareGlass ? 0 : 90
    readonly property int popoverOutMs: softwareGlass ? 0 : 60
    readonly property real popoverScaleFrom: 0.96
    readonly property int menuInMs: softwareGlass ? 0 : 70
    readonly property int menuOutMs: softwareGlass ? 0 : 50
    readonly property int backdropMs: softwareGlass ? 0 : 60
    readonly property int radiusDialog: 20
    readonly property int radiusSheet: 18
    readonly property int radiusPopover: 14
    readonly property int radiusMenu: 14
    // Menu hover pill: concentric inside radiusMenu at the
    // 6px panel inset (14 - 6 - 1 hairline), one grammar
    // for app + desktop menus (Pratik Dec 23 premium menu).
    readonly property int radiusMenuItem: 7
    // Back-compat duration tokens, now canonical: spring = window
    // response (0 under RM: spatial consumers land in final geometry);
    // fade = 140 ms colour fade, 100 ms RM opacity-only path.
    // Shared FrameAnimation factory for GlassSpring: one Component
    // on the singleton instead of a Component object per spring
    // (toggle x2, slider x3, segmented x2, chevron -- list-heavy
    // surfaces carried dozens). Created per running spring only.
    readonly property Component springClock: Component {
        FrameAnimation {
            property var spring: null
            // Guard typeof: a spring destroyed while its clock
            // is mid-teardown leaves a dangling var whose
            // .step access threw TypeError at Theme.qml:527
            // in the gen648 guest (glass-settings journal).
            onTriggered: if (spring
                             && typeof spring.step === "function")
                             spring.step(frameTime)
        }
    }
    // One transient popover at a time (batch1072 F5): opening a
    // popover closes the previously shown one, whatever opened it.
    property var _currentPopover: null
    function registerPopover(pop) {
        if (_currentPopover && _currentPopover !== pop
                && typeof _currentPopover.close === "function")
            _currentPopover.close()
        _currentPopover = pop
    }
    function unregisterPopover(pop) {
        if (_currentPopover === pop) _currentPopover = null
    }
    readonly property int springMs: reduceMotion || softwareGlass ? 0 : 190
    readonly property int fadeMs: softwareGlass ? 0 : reduceMotion ? reduceMotionFadeMs : 70
}
