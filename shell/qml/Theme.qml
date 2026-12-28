pragma Singleton
import QtQuick
// Vision design tokens, matched to the prototype desktop: translucent
// Liquid Glass chrome over wallpaper art, 13px density, hairline borders,
// blue ON. Panels are CLEAR glass (wallpaper shows through); cards inside
// are a lighter glass step, never opaque grey slabs. Dark is default;
// Control Centre flips `light` (persisted) and every surface re-tints.
QtObject {
    id: themeRoot
    property bool light: false
    // Mirrored from GlassUI Theme (POLISH8): shell must honour the same
    // Reduce-Motion + motion/grid tokens until it imports GlassUI.
    property bool reduceMotion: false
    // Accessibility Reduce Motion ONLY (Main.applyShared):
    // reduceMotion above also flips on software/VM graphics,
    // which killed every Spotlight animation on VMware
    // (Pratik Dec 23 "there is no animation"). Surfaces whose
    // motion is transform/opacity-only (Search) gate on this
    // instead, so VM keeps mac-grammar animation while a
    // user who asked for reduced motion still gets none.
    property bool reduceMotionUser: false
    // Software/VM graphics (ShellPrefs.softwareGlass, set in
    // Main.applyShared): panels paint opacity 1 instantly
    // there -- a 0-duration opacity Behavior on the software
    // backend can leave a mapped panel at opacity 0 (gen663
    // class: state toggled, highlight persisted, no surface
    // content). Entrance is transform-only on hardware,
    // none on VM.
    property bool softwareGlass: false
    property bool reduceTransparency: false
    // Settings > Accessibility > Display (shared a11y/*, applied in
    // Main.qml): increaseContrast strengthens text/hairlines/glass,
    // differentiateWithoutColour adds shape/text cues where colour
    // alone carried meaning, reduceFlashing stops flashing/clock
    // blink and banner slide-ins.
    property bool increaseContrast: false
    // Shared solid gate: RT||IC was re-evaluated inside a dozen
    // tokens on every appearance/a11y flip.
    readonly property bool _solid:
        reduceTransparency || increaseContrast
    // glassAlpha products shared by the veil tokens: the
    // Clear<->Tinted slider drag re-multiplied the same factors
    // in every token per tick. Clamped once, mirroring glass-ui
    // Theme._ga: a corrupt/hand-edited shared glassAlpha (NaN,
    // >1) poisoned every veil alpha here while app windows
    // stayed sane -- shell and apps disagreed on the material.
    readonly property real _ga: isFinite(glassAlpha)
        ? Math.max(0, Math.min(1, glassAlpha)) : 0.2
    // Milky rule (Pratik Dec 19: "safed milky sirf white mode
    // me tinted mode me hoga"): milky WHITE exists ONLY in
    // light mode with the Tinted setting on. Clear (default,
    // glassAlpha 0.2) is truly clear in BOTH modes -- light
    // clear = low white whisper, dark clear = DARK translucent
    // (never a white/pale veil, never an opaque slab); the
    // wallpaper carries the colour. Dark + Tinted firms to a
    // DARK tint, not white. tintT is the Clear(0.2)->Tinted
    // (0.78) interpolation every veil token below shares, so
    // the slider moves Clear->Tinted continuously and the
    // milky endpoint is reachable only via light + Tinted.
    // Reduce Transparency / Increase Contrast (_solid) stay
    // solid in both modes, untouched by this rule.
    readonly property real tintT: Math.max(0, Math.min(1,
        (_ga - 0.2) / 0.58))
    readonly property bool tintedGlass: _ga >= 0.5
    property bool differentiateWithoutColour: false
    property bool reduceFlashing: false
    // Settings > Appearance (shared customize/*): icon/widget
    // style for Dock + Widgets plates, and tinting shell glass
    // with the wallpaper's average colour (tintColour set by
    // Main.qml from ShellPrefs; transparent = no tint).
    // Settings > Appearance (customize/appearance-*): sidebar icon
    // size scales menu-bar status icons; scroll-bar mode/click
    // drive GlassScrollBar on shell lists. Settings > Keyboard >
    // Keyboard navigation gates Tab-through-results + focus ring;
    // Accessibility > Auto-play animated images gates AnimatedImage
    // playback on wallpaper/lock. All applied in Main.qml, live.
    property int sidebarIconSize: 16
    property string scrollBars: "Automatic"
    property string scrollBarClick: "Jump to the next page"
    property bool keyboardNavigation: false
    property bool autoPlayAnimated: true
    // Settings > Accessibility > Dwell control (shared a11y/*,
    // applied in Main.qml): resting the pointer on a Dock icon or
    // shell control clicks it after a pause (Dock/ToggleTile/
    // PillButton read this live).
    property bool dwellControl: false
    // Settings > Accessibility > Display > Filter type / Filter
    // intensity + Pointer colour, Captions > Caption style, and
    // Mouse > Swipe between pages (shared a11y/* + customize/*,
    // applied in Main.qml, live). The colour filter transforms
    // the shell's own accent/alert colours (accent, danger, glass
    // tint) while KWin Colour filters is on -- Main.qml gates the
    // intensity on System.colourFiltersEnabled(), so intensity 0
    // here means the feature is off, never a hidden default.
    // Pointer colour recolours the shell focus ring + dwell
    // pointer bar (the system cursor needs a cursor theme, and
    // the Settings row says so). Caption style restyles the
    // notification banners that caption spoken announcements.
    // Swipe between pages lets horizontal scrolling switch shell
    // panels (ShellState.noteHorizontalScroll, WheelHandlers in panels).
    property string colourFilterType: "Greyscale"
    property real colourFilterIntensity: 0
    property string pointerColour: "Accent"
    property string captionStyle: "Default"
    property bool mouseSwipePages: true
    // No blue outline (Pratik Dec 19): default focus edge is a
    // subtle neutral 1px; only an explicit White/Black pointer
    // colour choice recolours it.
    readonly property color focusRing:
        pointerColour === "White" ? "#ffffff"
        : pointerColour === "Black" ? "#000000"
        : increaseContrast
          ? (light ? Qt.rgba(0, 0, 0, 0.65) : Qt.rgba(1, 1, 1, 0.75))
          : light ? Qt.rgba(0, 0, 0, 0.30) : Qt.rgba(1, 1, 1, 0.38)
    // Colour-blindness simulation matrices (protan/deutan/tritan
    // approximations), blended by intensity so the slider is a
    // real 0..1 mix, not an on/off in disguise.
    function filtered(c) {
        var i = colourFilterIntensity
        // NaN intensity: i <= 0 is false and Math.min(1, NaN)
        // is NaN, so every filtered colour came out NaN.
        if (!isFinite(i) || i <= 0) return c
        i = Math.min(1, i)
        var m
        if (colourFilterType === "Red/Green")
            m = [0.625, 0.375, 0, 0.7, 0.3, 0, 0, 0.3, 0.7]
        else if (colourFilterType === "Green/Red")
            m = [0.567, 0.433, 0, 0.558, 0.442, 0, 0, 0.242, 0.758]
        else if (colourFilterType === "Blue/Yellow")
            m = [0.95, 0.05, 0, 0, 0.433, 0.567, 0, 0.475, 0.525]
        else { var l = 0.299 * c.r + 0.587 * c.g + 0.114 * c.b
               return Qt.rgba(c.r + (l - c.r) * i,
                              c.g + (l - c.g) * i,
                              c.b + (l - c.b) * i, c.a) }
        var r = m[0] * c.r + m[1] * c.g + m[2] * c.b
        var g = m[3] * c.r + m[4] * c.g + m[5] * c.b
        var b = m[6] * c.r + m[7] * c.g + m[8] * c.b
        return Qt.rgba(c.r + (r - c.r) * i, c.g + (g - c.g) * i,
                       c.b + (b - c.b) * i, c.a)
    }
    property string iconWidgetStyle: "Default"
    property bool tintWithWallpaper: false
    property color tintColour: "transparent"
    readonly property color stylePlate:
        _solid
          ? (light ? Qt.rgba(1, 1, 1, 0.97) : Qt.rgba(0.09, 0.09, 0.09, 0.97))
        : iconWidgetStyle === "Dark" ? Qt.rgba(0.09, 0.09, 0.09, 0.92)
        : iconWidgetStyle === "Clear"
          // Clear = chrome token below (milky rule): light
          // clear is a white whisper, dark clear is dark
          // translucent; milky white only light + Tinted.
          ? chrome
        : iconWidgetStyle === "Tinted"
          ? Qt.tint(chrome, Qt.rgba(accent.r, accent.g, accent.b, 0.35))
          : chrome
    // Settings ▸ Appearance glass strength (shared appearance/glassAlpha,
    // applied in Main.qml). Default 0.2 = Clear preset; Tinted is 0.78.
    property real glassAlpha: 0.2
    // Reduce Transparency (Accessibility): every glass surface goes
    // near-opaque so wallpaper contrast can never wash out text --
    // previously only LockScreen honoured the flag and the Dock /
    // MenuBar / panels stayed translucent. Cards flip to a tint step
    // (a white card on opaque white glass would vanish).
    // CLEAR material + milky rule (Pratik Dec 19): the veil
    // is counted ONCE, at the per-class TOTAL, in QML -- the
    // compositor tint is ~0.02-0.03 and the sheen is
    // quartered, so nothing stacks into milk. Clear is a
    // THICK FROST (heavy interior blur in the effect), not a
    // thin film, but the VEIL itself is low at Clear in both
    // modes so wallpaper colour/detail carries the surface:
    //   light Clear: white whisper (Dock 0.12, plate 0.34,
    //     menu/search 0.46, CC 0.30) -- light clear, NOT
    //     milky (the old 0.70 plate / 0.85 menu white WAS
    //     the milky slab Pratik rejected).
    //   dark Clear: Dock is the same neutral white whisper
    //     (0.04, video f-0010 same-wallpaper measured --
    //     Pratik Dec 20 rejected the dark slab); text plates
    //     stay DARK translucent for legibility (plate 0.36,
    //     menu/search 0.48, CC 0.36).
    //   light + Tinted (tintT -> 1): milky white firms up
    //     (Dock 0.78, plate 0.78, menu/search 0.88, CC
    //     0.82) -- the ONLY milky-white state.
    //   dark + Tinted: the same totals in DARK tint.
    // glassAlpha slider interpolates Clear -> Tinted via
    // tintT; _solid (RT/IC) stays solid either way.
    readonly property color glassBase:
        _solid
        ? (light ? Qt.rgba(1, 1, 1, 0.97) : Qt.rgba(0.11, 0.11, 0.11, 0.97))
        : light ? Qt.rgba(1, 1, 1, 0.14 + 0.64 * tintT)
                : Qt.rgba(0.10, 0.11, 0.12, 0.16 + 0.60 * tintT)
    // Wallpaper-average tint capped at 0.06 (was 0.15): video
    // colour is LOCAL (gradient across the plate), never a
    // uniform average wash -- 0.15 turned Clear into
    // Tinted-with-hue (report 08-C22).
    readonly property color glass: tintWithWallpaper
        ? Qt.tint(glassBase, Qt.rgba(tintColour.r, tintColour.g,
                                     tintColour.b, 0.06))
        : glassBase
    readonly property color glassStrong:
        _solid
        ? (light ? Qt.rgba(1, 1, 1, 0.99) : Qt.rgba(0.11, 0.11, 0.11, 0.99))
        : light ? Qt.rgba(0.97, 0.97, 0.98, 0.24 + 0.64 * tintT)
                : Qt.rgba(0.11, 0.12, 0.13, 0.26 + 0.58 * tintT)
    readonly property color chromeBase:
        _solid
        ? (light ? Qt.rgba(1, 1, 1, 0.97) : Qt.rgba(0.09, 0.09, 0.09, 0.97))
        // Dock chrome, video spec (f-0010 / round2 f-0200:
        // wallpaper stripes run straight through the Dock,
        // only light frost + edge highlight -- Pratik Dec 20
        // "dock ko clear kyu nhi rakh raha, itna dark???").
        // Clear is a NEUTRAL WHITE WHISPER in BOTH modes
        // (0.04 measured against Pratik's video Dock on the
        // SAME wallpaper Dec 20 -- 0.10/0.12 still read as a
        // grey frosted plate; video plate is near-invisible,
        // stripes continue through, only blur + thin edge).
        // Milky white firms up ONLY light + Tinted (0.78);
        // charcoal arrives ONLY dark + Tinted (rgb lerps
        // white -> charcoal, alpha 0.04 -> 0.72).
        : light ? Qt.rgba(1, 1, 1, 0.04 + 0.74 * tintT)
                : Qt.rgba(1 - 0.93 * tintT, 1 - 0.92 * tintT,
                          1 - 0.90 * tintT, 0.04 + 0.68 * tintT)
    readonly property color chrome: tintWithWallpaper
        ? Qt.tint(chromeBase, Qt.rgba(tintColour.r, tintColour.g,
                                      tintColour.b, 0.06))
        : chromeBase
    // Cards are ONE small step over their plate, not a second
    // full veil: light card white 0.12 over the 0.34 Clear
    // plate lands ~0.42 effective (the old 0.30 card stacked
    // to ~0.79 -- milky even at Clear); at Tinted the plate
    // is already milky so the step can firm. Dark white lift
    // 0.07 over the dark plate, same one-step grammar.
    // Increase Contrast flattens cards like Reduce Transparency:
    // glass goes solid under it, so a translucent white card would
    // vanish on the solid light panel (was RT-only).
    readonly property color card: light
        ? (_solid ? Qt.rgba(0, 0, 0, 0.05)
                  : Qt.rgba(1, 1, 1, 0.12 + 0.15 * tintT))
        : Qt.rgba(1, 1, 1, _solid ? 0.10 : 0.07 + 0.03 * tintT)
    readonly property color cardHover: light
        ? (_solid ? Qt.rgba(0, 0, 0, 0.09)
                  : Qt.rgba(1, 1, 1, 0.22 + 0.18 * tintT))
        : Qt.rgba(1, 1, 1, _solid ? 0.16 : 0.13 + 0.05 * tintT)
    // ---- Per-class material totals (single-count veil) ----
    // Consumers adopt these names; glass/glassStrong/chrome
    // above already carry the same totals for legacy callers.
    readonly property color plateGlass: glass
    // Dock plate: chromeBase DIRECT, never the wallpaper-
    // average tint wash (chrome) and never stylePlate -- the
    // Dark icon-widget style painted a 0.92 near-black slab
    // and the average-colour wash greyed the Clear whisper,
    // so the VM Dock read dark in both modes (Pratik Dec 20
    // 18:33 "Dock abhi bhi dark hai"). Video f-0010: stripes
    // run straight through, white whisper 0.04 at Clear in
    // BOTH modes; milky/charcoal only via Tinted (tintT).
    readonly property color dockGlass: chromeBase
    readonly property color menuGlass: glassStrong
    readonly property color bannerGlass: glassStrong
    readonly property color tooltipGlass: glassStrong
    readonly property color menuInk: text
    // Search/Launcher/sheets/popovers follow the milky rule
    // via glassStrong/glass: dark translucent at Clear, dark
    // tint at Tinted; milky white only light + Tinted.
    readonly property color searchGlass: glassStrong
    readonly property color launcherGlass: glass
    // Ink on the Clear chrome plate (Dock): plate is now
    // wallpaper-carried clear glass, so ink follows mode like
    // mac (white running dot/separator in Dark, dark in
    // Light); Dark icon style / solid a11y plate stay white.
    readonly property color chromeInk:
        iconWidgetStyle === "Dark" || !light
        ? "white" : "#1d1d1f"
    readonly property color chromeHairline:
        iconWidgetStyle === "Dark" || !light
        ? Qt.rgba(1, 1, 1, 0.35) : Qt.rgba(0, 0, 0, 0.30)
    // Control Centre follows appearance + the milky rule
    // (Pratik Dec 19), like mac: light Clear = light clear
    // veil + dark ink, light Tinted = milky white + dark
    // ink, dark Clear = dark translucent + white ink, dark
    // Tinted = dark tint + white ink. Clear veil lowered
    // batch12 (light 0.22->0.18, dark 0.28->0.22, tintT
    // slope raised so Tinted endpoints unchanged): veil +
    // sigma 3.8 erased hatch stripes inside every pill
    // (inside/outside stripe std 1.05/17.5) while video
    // f-0057 shows stripe ghosts across Display/Sound.
    // Root cause was GlassBackdrop plate position (stale
    // mapToItem binding sampling the wallpaper corner);
    // veil/sigma lowered only modestly once sampling was
    // fixed, calibrated so ghosts stay soft, not sharp.
    // Batch15 retest: ghosts then read stronger/darker
    // than f-0057's faint frost (Display interior std
    // 12.82 dark / 13.38 light vs 17.74 outside), so the
    // Clear veil rises a touch (light 0.18->0.22, dark
    // 0.22->0.26, tintT slope lowered so Tinted endpoints
    // unchanged) with ccBlurSigma 3.4->4.2 below. Dark
    // veil stays a dark translucent, never white/milky;
    // Clear stays truly clear, just fainter ghosts.
    // Batch17 retest: still sharper/darker than f-0057
    // faint frost (Display std ~27 vs ~17 outside), so
    // one more small step same direction: Clear veil
    // light 0.22->0.26, dark 0.26->0.30 (slopes lowered,
    // Tinted endpoints unchanged: light+Tinted milky,
    // dark+Tinted charcoal, dark Clear never white).
    // Batch29 retest: smoothBlur sigma 6 killed the blocky
    // ghosts, so the dark Clear veil raised in batch15/17
    // to damp sharp stripes now just makes dark pills an
    // opaque saturated slab (Wi-Fi mean 125,145,189 vs
    // f-0057 faint pale ~154,151,207). Dark Clear veil
    // 0.30->0.15 / hover 0.32->0.19, slopes raised so
    // dark+Tinted charcoal endpoints unchanged; light
    // veil untouched (closer to frame, do not regress).
    // (Was a dark veil +
    // white ink in BOTH modes -- iOS grammar, and the light
    // desktop read as dark slabs on light wallpaper.)
    // On-state disc inverts with mode (white disc/dark glyph
    // in Dark, dark disc/white glyph in Light); blue stays
    // connectivity only (consumer grammar). Off discs are
    // one step over the CC veil, never solid grey. _solid
    // (RT/IC) keeps the solid plate per mode.
    // Pratik Dec 23 photo: CC glass read grey/opaque, not
    // refracting wallpaper. Clear veil halved (light
    // 0.16->0.08, dark 0.15->0.07; slopes raised so Tinted
    // endpoints -- milky light / charcoal dark -- are
    // unchanged): truly clear, wallpaper carries colour,
    // blur/refraction does the frost like f-0057.
    readonly property color ccGlass: _solid
        ? (light ? Qt.rgba(0.96, 0.96, 0.97, 0.97)
                 : Qt.rgba(0.16, 0.16, 0.17, 0.97))
        : light ? Qt.rgba(1, 1, 1, 0.08 + 0.74 * tintT)
                : Qt.rgba(0.08, 0.09, 0.11, 0.07 + 0.71 * tintT)
    readonly property color ccGlassHover: _solid
        ? (light ? Qt.rgba(0.92, 0.92, 0.93, 0.97)
                 : Qt.rgba(0.20, 0.20, 0.21, 0.97))
        : light ? Qt.rgba(1, 1, 1, 0.18 + 0.70 * tintT)
                : Qt.rgba(0.08, 0.09, 0.11, 0.12 + 0.72 * tintT)
    readonly property color ccInk: light ? "#1d1d1f" : "white"
    readonly property color ccMuted: light
        ? Qt.rgba(0, 0, 0, 0.62) : Qt.rgba(1, 1, 1, 0.72)
    // Off icon circle = grey (Pratik Dec 23: blue on, grey
    // off, tile itself never greyed). Neutral grey step
    // over the clear veil in both modes.
    readonly property color ccOffDisc: _solid
        ? (light ? Qt.rgba(0.78, 0.79, 0.81, 0.97)
                 : Qt.rgba(0.36, 0.37, 0.39, 0.97))
        : light ? Qt.rgba(0.52, 0.54, 0.57, 0.38 + 0.20 * tintT)
                : Qt.rgba(0.52, 0.54, 0.57, 0.42 + 0.10 * tintT)
    readonly property color ccOnDisc: light
        ? Qt.rgba(0.11, 0.11, 0.13, 0.88) : Qt.rgba(1, 1, 1, 0.92)
    readonly property color ccOnInk: light ? "white" : "#1c1c20"
    readonly property color ccSliderFill: light
        ? Qt.rgba(0.11, 0.11, 0.13, 0.88) : Qt.rgba(1, 1, 1, 0.92)
    readonly property color ccSliderTrack: light
        ? Qt.rgba(0, 0, 0, 0.18) : Qt.rgba(1, 1, 1, 0.28)
    readonly property color hairline: increaseContrast
        ? (light ? Qt.rgba(0, 0, 0, 0.45) : Qt.rgba(1, 1, 1, 0.55))
        // Dec 26: neutral definition hairline only (0.18
        // both modes) -- painted specular rim removed, so
        // the hairline steps back up from Dec 24's 0.12/0.14
        // or clear plates lose their edge on bright art.
        : light ? Qt.rgba(0, 0, 0, 0.18) : Qt.rgba(1, 1, 1, 0.18)
    readonly property color highlight: light ? Qt.rgba(1, 1, 1, 0.55)
                                             : Qt.rgba(1, 1, 1, 0.30)
    // Liquid Glass material edges (shared by every shell surface via
    // GlassPanel; MenuBar/NotificationCard read the same tokens).
    // Light enters at the top rim, the bottom rim carries a faint
    // refracted shade, and the inner glow is a 1px inset ring -- all
    // neutral white/black, never a coloured curve. Reduce
    // Transparency flattens every edge to nothing (opaque panel,
    // firmer hairline); Increase Contrast strengthens the rims.
    readonly property color specular: "transparent" // Dec 26 (Pratik photo: painted white corner rim + blue
    // sweep = "fake forced refraction border... remove this
    // and try to make it real"): NO painted edge light.
    // The edge cue is real backdrop displacement (rim strips
    // / KWin SDF lens) + the neutral hairline only. Tokens
    // stay as transparent no-ops so callers keep compiling.
    readonly property color rimTop: "transparent" // Dec 26: no painted rim (above)
    readonly property color rimCorner: "transparent" // Dec 26: no painted rim (above)
    readonly property color rimSide: "transparent" // Dec 26: no painted rim (above)
    readonly property color rimBottom: "transparent" // Dec 26: no painted rim (above)
    readonly property color innerGlow: "transparent" // Dec 26: no painted rim (above)
    readonly property color innerGlowTop: "transparent" // Dec 26: no painted rim (above)
    readonly property color innerGlowSide: "transparent" // Dec 26: no painted rim (above)
    readonly property color glassSheenTop: reduceTransparency
        ? "transparent"
        // Sheen quartered (0.22 -> 0.055): it was a second
        // veil stacked on the plate top (08-C2).
        : light ? Qt.rgba(1, 1, 1, 0.055) : Qt.rgba(1, 1, 1, 0.02)
    readonly property color glassShadeBottom: reduceTransparency
        ? "transparent"
        : light ? Qt.rgba(0, 0, 0, 0.04) : Qt.rgba(0, 0, 0, 0.12)
    // Pratik Dec 23: unnecessary/heavy shadows removed --
    // mac pieces sit almost shadowless on wallpaper
    // (f-0053/f-0057/f-0208: no visible drop shadow under
    // Spotlight/CC/Launcher, edge light does the lift).
    // Dec 24: one more step down (light 0.14->0.10, dark
    // 0.32->0.22) with the layer stacks below.
    readonly property color shadow: "transparent" // Dec 24: no glass drop shadow (lane D)
    readonly property color text: light ? "#1d1d1f" : "white"
    // Muted carries real text (subtitles, details) over glass on
    // arbitrary wallpaper: 0.56/0.64 fell under 4.5:1 on bright art.
    readonly property color muted: increaseContrast
        ? (light ? Qt.rgba(0, 0, 0, 0.88) : Qt.rgba(1, 1, 1, 0.95))
        : light ? Qt.rgba(0, 0, 0, 0.62) : Qt.rgba(1, 1, 1, 0.72)
    // Disabled MENU rows fade to this opacity of primary ink
    // (mac grammar; Pratik Dec 22: unusable top-bar options
    // must visibly fade). NOT menuMuted: that token is
    // legibility-boosted (dark white 0.88 + halo) for
    // shortcut/detail text, so disabled rows read enabled.
    // Increase Contrast lifts the fade, never removes it.
    readonly property real menuDisabledOpacity:
        increaseContrast ? 0.5 : 0.38
    // Writable base: Settings ▸ Appearance accent (shared
    // appearance/accent, applied in Main.qml). Blue ON default,
    // per Pratik Dec 16. `accent` is the base passed through the
    // Accessibility colour filter above, so every shell surface
    // reading Theme.accent follows Filter type/intensity live.
    property color accentBase: "#0a84ff"
    readonly property color accent: filtered(accentBase)
    // Text selection wash, same recipe as glass-ui Theme.
    readonly property color selection:
        Qt.rgba(accent.r, accent.g, accent.b, 0.28)
    readonly property color off: light ? Qt.rgba(0, 0, 0, 0.10)
                                       : Qt.rgba(1, 1, 1, 0.20)
    readonly property string font: "Inter"
    readonly property int radius: 28
    readonly property int cardRadius: 18
    // Type ramp (mirror GlassUI; literals in shell are bugs).
    readonly property int largeTitle: 26
    readonly property int title1: 22
    readonly property int title2: 17
    readonly property int title3: 15
    readonly property int fontSize: 13
    readonly property int callout: 12
    readonly property int subhead: 11
    readonly property int caption: 10
    // Grid (mirror GlassUI canonical set).
    readonly property int margin: 20
    readonly property int sidebarWidth: 232
    readonly property int sidebarInset: 8
    readonly property int sidebarRow: 30
    readonly property int sidebarRowRadius: 9
    readonly property int toolbarHeight: 52
    readonly property int rowHeight: 44
    readonly property int rowInset: 14
    readonly property int hairlineWidth: 1
    readonly property int radiusChip: 6
    readonly property int radiusRow: 9
    readonly property int radiusMedia: 12
    readonly property int radiusCard: 14
    readonly property int radiusButton: 15
    readonly property int radiusCapsule: 16
    readonly property int radiusPanel: 18
    readonly property int windowRadius: 24
    readonly property color separator: increaseContrast
        ? (light ? Qt.rgba(0,0,0,0.40) : Qt.rgba(1,1,1,0.45))
        : light ? Qt.rgba(0,0,0,0.10) : Qt.rgba(1,1,1,0.14)
    readonly property color danger: filtered("#e5484d")
    // Motion: critically damped, no bounce; exit = 0.65 x enter.
    readonly property real responseMicro: 0.12
    readonly property real responseSnap: 0.18
    readonly property real responseControl: 0.24
    readonly property real responseWindow: 0.32
    readonly property real responsePage: 0.42
    readonly property real dampingChrome: 1.0
    readonly property real exitFactor: 0.65
    readonly property int hoverMs: 0
    readonly property int pressMs: 40
    // Gel press (research spec): one depth for controls, a
    // slightly deeper one for tiny round icon buttons so the
    // press still reads at 24-42px. Was 0.90-0.98 scattered.
    readonly property real pressScale: 0.97
    readonly property real pressScaleIcon: 0.92
    readonly property int reduceMotionFadeMs: 100
    // Gen740 gate: panel/dialog/menu entrances fade from
    // opacity 0; on software rendering a frame can take
    // seconds under load, so a 110 ms fade is minutes of
    // invisible-but-open panel (CC attempt 1 never
    // painted, Esc frame identical). Entrance/exit
    // durations snap to 0 on softwareGlass -- first
    // frame is the settled panel. Dock magnification
    // (spring transform, Pratik Dec 23) and hover fades
    // are untouched; real GPUs keep full motion.
    readonly property int dialogInMs: reduceMotion || softwareGlass ? 0 : 110
    readonly property int dialogOutMs: reduceMotion || softwareGlass ? 0 : 70
    readonly property int popoverInMs: reduceMotion || softwareGlass ? 0 : 90
    readonly property int popoverOutMs: reduceMotion || softwareGlass ? 0 : 60
    readonly property int menuInMs: reduceMotion || softwareGlass ? 0 : 70
    readonly property int menuOutMs: reduceMotion || softwareGlass ? 0 : 50
    readonly property int springMs: reduceMotion ? 0 : 190
    readonly property int panelInMs: reduceMotion || softwareGlass ? 0 : 110
    readonly property int panelOutMs: reduceMotion || softwareGlass ? 0 : 70
    readonly property int popInMs: reduceMotion || softwareGlass ? 0 : 90
    readonly property int popOutMs: reduceMotion || softwareGlass ? 0 : 60
    readonly property int fadeMs: reduceMotion ? 100 : 70
    // Qt SpringAnimation constants (Team1 measured on this Qt build,
    // step 0->100): damping >= 0.5 peaks at exactly 100.00 = zero
    // overshoot/bounce; 0.32 overshot 1.5%. Spatial Behaviors use
    // these so retargeting mid-flight keeps velocity (interruptible).
    readonly property real springPanel: 4.2
    readonly property real springSnap: 5.0
    readonly property real springGentle: 3.0
    readonly property real springDamping: 0.55
    // Press-only jelly (sdegenaar/liquid_glass_widgets concept, MIT):
    // slight overshoot on press squash/stretch; panels keep zero
    // overshoot above so surfaces never bounce like macOS never does.
    readonly property real springJelly: 5.6
    readonly property real jellyDamping: 0.38
    readonly property real jellySquash: 0.035
    readonly property int cascadeMs: reduceMotion || softwareGlass ? 0 : 90
    // Row/cell entry cascade (Search f-0055, Launcher, Widgets):
    // step x index pause + row settle; last Search row done ~204ms
    // (was 8x14+200=312). Zero input delay: rows clickable frame 1.
    readonly property int cascadeStepMs: reduceMotion ? 0 : 8
    readonly property int cascadeRowMs: reduceMotion ? 0 : 140
    // Dock label + slider apply + autohide grace (delay lane Dec 20):
    // hover is 0 everywhere (Pratik); CC brightness/volume apply
    // throttled while dragging, never debounced past the drag.
    readonly property int dockTipMs: 0
    readonly property int sliderApplyMs: 50
    readonly property int autoHideGraceMs: 450
    readonly property int backdropDebounceMs: 160
    // Backdrop first-paint stagger (Dec 20 23:20 lane A;
    // Lane F Dec 22: always, not just the first 15 s): every
    // surface's first Canvas blur paint firing in the same
    // frame blocks the GUI thread (heartbeat frozen) on
    // llvmpipe -- a CC open after the startup window painted
    // ~15 backdrops at once and the panel never appeared
    // before the watchdog kill. First paints take a 50 ms
    // slot each (cap 1 s); the panel surface itself shows
    // instantly on its veil, blur lands staggered. The slot
    // counter resets after 2 s without a first paint, so a
    // later panel open staggers from 0 again.
    // Paint-delivery root (gen734 VM gate FAIL, Dec 27):
    // Canvas renderStrategy is Immediate and the shell runs
    // the software backend on VM drivers, so every backdrop
    // composite executes synchronously on the ONE GUI thread
    // that also commits frames for wallpaper/menubar/Dock/
    // panels and answers KWin frame callbacks. Measured
    // headless (software backend, this repo's rim recipe):
    // one 339x120 pill composite = 169 drawImage, ~270 ms;
    // a CC open firing ~15 backdrops back-to-back blocks
    // the GUI thread 4-6 s before ANY surface can commit a
    // frame -- black menu/context/app-open, ageMs 7-44 s,
    // KWin "main thread hanging", typed Spotlight text lost
    // behind queued input. The old 50 ms stagger only
    // spread FIRST paints; settle/plate repaints had no
    // global bound at all and their debounce timers expire
    // in the same event-loop turn.
    // Fix: one global queue, ONE composite per scheduler
    // tick, visible surfaces first. Between composites the
    // event loop commits frames and drains input, so frame
    // delivery is never behind more than one pill paint.
    // Hidden pre-warm paints additionally wait for the
    // first core frame (shellPresented, set by Main.qml on
    // wallpaper/menubar/Dock frameSwapped): pre-warm must
    // never compete with the desktop's first paint.
    property bool shellPresented: false
    property var _backdropQueue: []
    function enqueueBackdropPaint(item, urgent) {
        for (var i = 0; i < _backdropQueue.length; ++i)
            if (_backdropQueue[i].item === item) {
                if (urgent) _backdropQueue[i].urgent = true
                return
            }
        _backdropQueue.push({ item: item, urgent: !!urgent })
        _backdropPaintTimer.restart()
    }
    function _drainBackdropPaint() {
        // Visible/urgent first; hidden pre-warm only after
        // the desktop has presented once.
        var pick = -1
        for (var i = 0; i < _backdropQueue.length; ++i) {
            var e = _backdropQueue[i]
            if (e.urgent || e.item.winVisible) { pick = i; break }
            if (pick < 0 && shellPresented) pick = i
        }
        if (pick < 0) return
        var entry = _backdropQueue.splice(pick, 1)[0]
        entry.item.paintNow()
        if (_backdropQueue.length > 0)
            _backdropPaintTimer.restart()
    }
    property Timer _backdropPaintTimer: Timer {
        // Gen736: one composite per 16 ms tick only bounds
        // input starvation if a composite is <<16 ms. On
        // VM/software rendering one pill composite is
        // 100 ms-class on the host and seconds under
        // TCG/VMware software GL, so a 16 ms re-arm kept
        // the GUI thread ~permanently inside Canvas
        // composites while the queue drained: input and
        // KWin frame callbacks got slivers, ageMs reached
        // hundreds of seconds, cursor froze. VM tick is
        // 120 ms: composites still land staggered, but
        // between them the event loop gets a real window
        // to commit frames and drain pointer/key input.
        interval: themeRoot.softwareGlass ? 120 : 16
        onTriggered: themeRoot._drainBackdropPaint()
    }
    // Menu tracking: submenu hover-intent (diagonal travel to a
    // submenu must not close it crossing the row below).
    readonly property int submenuOpenMs: 0
    readonly property int submenuCloseMs: reduceMotion ? 0 : 220
    // Dock magnification follows the pointer tighter than panels.
    readonly property real springDock: 6.5
    // Polishing tokens: every surface tunes through these, never
    // literals. Control edges are weaker than panel rims (small
    // controls must not sparkle louder than the panel holding them).
    readonly property int radiusDock: 18 // at the 720p reference (Dock scales it), ~1/3 plate, not capsule
    readonly property int radiusMenu: 14
    // Menu hover pill, concentric inside radiusMenu at the
    // 6px inset; mirrors glass-ui Theme (Dec 23 premium menu).
    readonly property int radiusMenuItem: 7
    readonly property int radiusTooltip: 12
    readonly property int radiusSmall: 8
    // Control Centre large cards (Display/Sound/detail share one corner).
    readonly property int radiusControlCard: 26
    // Dwell-to-click rest time, one grammar everywhere.
    readonly property int dwellMs: 1200
    // Menu-bar glass (research Dec 19): the bar is a clear strip,
    // not a dark slab -- fill alpha <= 0.18 dark so wallpaper reads
    // through, bottom hairline only. Light keeps a slightly firmer
    // white so dark text holds over bright art. Reduce
    // Transparency / Increase Contrast go near-opaque like every
    // other glass surface; wallpaper tint still applies.
    // Menu bar (Pratik screenshot Dec 19): FULLY transparent --
    // no fill, no strip, no hairline; white text/icons sit
    // directly on wallpaper. Only Reduce Transparency /
    // Increase Contrast restore a solid bar for legibility.
    readonly property color menuBarGlassBase:
        _solid
        ? (light ? Qt.rgba(1, 1, 1, 0.97)
                 : Qt.rgba(0.09, 0.09, 0.09, 0.97))
        : "transparent"
    // Wallpaper tint must never resurrect a strip over the
    // transparent bar; it only applies to the solid a11y bar.
    readonly property color menuBarGlass:
        tintWithWallpaper && _solid
        ? Qt.tint(menuBarGlassBase, Qt.rgba(tintColour.r, tintColour.g,
                                            tintColour.b, 0.06))
        : menuBarGlassBase
    // Menu legibility on transparent bar: soft dark halo under
    // white text/icons (screenshot: no fill, text still reads).
    readonly property color menuTextHalo: light
        ? Qt.rgba(1, 1, 1, 0.55) : Qt.rgba(0, 0, 0, 0.45)
    readonly property color controlSpecular: "transparent" // Dec 26: no painted rim (above)
    readonly property color controlShade: reduceTransparency
        ? "transparent"
        : light ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(0, 0, 0, 0.20)
    readonly property color cardSheen: reduceTransparency
        ? "transparent"
        // Card sheen quartered with the plate sheen.
        : light ? Qt.rgba(1, 1, 1, 0.075) : Qt.rgba(1, 1, 1, 0.02)
    readonly property color pressedShade:
        light ? Qt.rgba(0, 0, 0, 0.08) : Qt.rgba(0, 0, 0, 0.22)
    readonly property color knobShadow:
        light ? Qt.rgba(0, 0, 0, 0.26) : Qt.rgba(0, 0, 0, 0.50)
    // Warning amber (caps-lock / caution): light mode needs the
    // darker step to stay readable on bright glass.
    readonly property color warning: filtered("#ffb340")
    readonly property color warningOnLight: filtered("#9a5a00")
    // Dock launch bounce + Widgets edit jiggle timings.
    readonly property int dockBounceUpMs: 320
    readonly property int dockBounceDownMs: 380
    readonly property int jiggleMs: 130
    // App-tile corner (Search/Launcher tiles, lock submit).
    readonly property int radiusTile: 10
    // Dock initial-letter fallback size (icon-plate scale,
    // not the text ramp).
    readonly property int dockLetterSize: 18
    // Text/glyphs sitting ON accent or classic-caption fills stay
    // white in both modes (was "#ffffff" literals in MenuBar /
    // NotificationCard).
    readonly property color accentInk: "#ffffff"
    // GlassPanel soft-shadow stack: four layers, faintest
    // widest, down-offset by the panel. Effective alpha was
    // ~0.008-0.028 (shadow colour x layer) -- nearly nothing
    // (08-C7); raised ~3x so plates read as lifted, darkest
    // directly under the plate, no shadow above the top rim.
    readonly property var shadowOpacities: []
    // Per-piece shadow for panel-less glass (CC pills/circles,
    // banners, widget cards): each piece casts its own small
    // soft shadow (video CC 01:30), tighter than a plate's.
    readonly property color pieceShadow: shadow
    readonly property var pieceShadowOpacities: []
    readonly property int pieceShadowOffsetY: 2
    readonly property int pieceShadowSpread: 6
    // Secondary-ink opacities: ghost/completion text and the
    // scroll thumb share one step; the Dock running indicator
    // sits slightly firmer so it reads over bright wallpaper.
    readonly property real ghostOpacity: 0.75
    readonly property real dockIndicatorOpacity: 0.85
    readonly property real knobShadowOpacity: 0.12
    // Keyboard focus ring weight (CC transport / Widgets grip).
    readonly property int focusBorderWidth: 1
    // Launcher fallback icon plate corner (72px plate).
    readonly property int radiusLauncherPlate: 17
    // Per-rect refraction tracking: panels spring scale/translate
    // for ~320ms (CC cascade 460ms) while their published pill
    // rects were captured once at open + once at 350ms, so the
    // bend/mask sat offset from the QML pills for the whole
    // entrance and vanished at close while the exit fade was
    // still visible. Surfaces re-publish every rectTrackMs for
    // rectTrackTicks (write-on-change in ShellPrefs keeps the
    // file quiet once settled); Reduce Motion has no spring to
    // track, two ticks cover the fade geometry.
    readonly property int rectTrackMs: 33
    readonly property int rectTrackTicks: reduceMotion ? 2 : 16
    // Dock glass blur + refraction, measured on Pratik's video
    // f-0010 over the same wallpaper (Dec 20: "blur or
    // refraction alag hai... hamare isme sirf clear nhi hai"):
    // stripe edge 10-90% width ~6px outside the plate ->
    // ~8-9px inside the rim (added blur sigma ~2-3px, NOT a
    // heavy frost -- stripes stay readable through the Dock),
    // bottom-rim stripe boundary displaced ~+9px (rim sample
    // shift across the bezel, OverShifted profile; bezel/shift
    // raised 12 -> 16 Dec 20 batch10, then bezel 22 /
    // rimShift 20 batch13: at 16/16 the retest diff was
    // mean 0.071/max 22 and the kink still read faint at
    // 1x -- the visible rim strip above/below the icons
    // is only ~11px, so the bend gradient across THAT
    // strip was too weak; 22/20 steepens it (diff mean
    // 0.195/max 69, kink reads at 1x like f-0010).
    // c288e8b sampling fix re-proofed first: Dock was
    // pixel-identical (explicit plateX/Y, not mapToItem),
    // so this raise is on the real read),
    // interior colours washed/desaturated vs raw wallpaper.
    // One recipe, two renderers: GlassBackdrop (in-scene
    // Canvas, software-backend safe) and the KWin effect's
    // Dock preset (glassparams.h) carry the same numbers;
    // the effect heartbeat disables the Canvas layer so the
    // blur never doubles.
    // Dec 24 mac recalibration (f-0010/f-0232): stripes run
    // through the Dock near-sharp and SATURATED (sampled
    // green band HSV s=0.65 inside vs 0.71 outside -- only
    // the veil's slight wash, no grey frost). Sigma
    // 2.6->2.2 (centre nearer sharp; rimSharp strips carry
    // the edge), saturation 0.96->1.18: <1 desaturated the
    // backdrop BEFORE the veil washed it again -- mac
    // enriches (KWin frag already clamps saturation >=1;
    // Canvas saturate() takes >1). 1.18 pre-compensates
    // veil+blur so the landed colour matches the frame.
    // Bezel 22 / rimShift 20 / exponent 1.4 / rimSharp
    // 0.85 are the Dec 20 measured kink -- kept.
    readonly property real dockBlurSigma: 2.2
    readonly property real dockBezel: 22
    readonly property real dockRimShift: 20
    readonly property real dockSaturation: 1.18
    // Rim profile exponent: 2.6 (panel default) concentrates
    // the bend in the outer few px; the Dock rim in f-0010
    // bends across the whole bezel. Batch11 retest: at 1.5
    // the kink was only faintly visible at 1x vs the video
    // bend, so the Dock takes the landed CC recipe
    // (e693d7d): exponent 1.4 + unblurred rimSharp strips
    // below. Clear alpha 0.04 untouched, no milky tint.
    readonly property real dockRimExponent: 1.4
    // Rim strips also sample the UNblurred backdrop at this
    // alpha (0.6 -> 0.85 batch13, firmer than ccRimSharp
    // 0.7 -- the Dock rim in f-0010 is the clearest lens
    // on screen): sigma 3.2 frost alone
    // softens the displaced band boundary until the kink
    // nearly vanishes; the video rim shows a clearer
    // displaced image at the edge, frost inside.
    readonly property real dockRimSharp: 0.85
    // Panel/CC/Search/Launcher/NC glass (video f-0050/f-0057/
    // f-0080, same wallpaper): hatch stripes are SOFTENED to
    // ghosts inside pills/panels (heavier than the Dock's
    // readable stripes), band edges bend at the rim, colours
    // washed. In-scene sigma ~5px (stripes ~14px pitch in the
    // study wallpaper nearly erase at 6+; 5 keeps a ghost so
    // the glass still reads clear, not frosted slab). CC pills
    // a touch lighter (f-0057 stripes still traceable), big
    // plates heavier (f-0050 panel stripes gone). Same recipe
    // family as the KWin presets (blurPx 24 plate/CC class);
    // heartbeat stands the Canvas layer down when the effect
    // paints, so blur never doubles.
    // Dec 24 mac recalibration (f-0053 Spotlight, f-0208
    // Launcher): centre is near-sharp pastel, wallpaper
    // bands/gradient still traceable across the plate,
    // colour saturated through the glass -- NOT the heavy
    // frost sigma 5.6 + saturation 0.82 produced (hatch
    // erased, colour greyed twice: desaturate, then veil).
    // Sigma 5.6->3.6 (bands ghost, text still legible over
    // the unchanged veil), saturation 0.82->1.24 (enrich
    // like mac / the KWin presets' 1.24; veil wash lands
    // it pastel like the frames). Rim-only lensing must
    // READ: bezel 14->18, rimShift 10->16 (Dock/CC class;
    // 10 under sigma 5.6 was invisible), exponent 2.6
    // (old GlassPanel literal, bend died in outer 2-4px)
    // -> panelRimExponent 1.6, panelRimSharp 0.65 unblurred
    // rim strips (Dock 0.85 / CC 0.8 class, gentler for
    // big plates). Veil unchanged: Clear already truly
    // clear, Tinted endpoints + a11y solid untouched.
    readonly property real panelBlurSigma: 3.6
    readonly property real panelBezel: 18
    readonly property real panelRimShift: 16
    readonly property real panelSaturation: 1.24
    readonly property real panelRimExponent: 1.6
    readonly property real panelRimSharp: 0.65
    // CC rim bend (batch10 retest P1: "rim refraction bend
    // not visible" -- band boundaries crossed pills dead
    // straight). Old recipe could not show: rimShift 8 x
    // OverShifted profile peaks ~6px at the very edge and
    // sigma 4.6 blurred the displaced ghost away. Video
    // pills bend stripes/bands hard at the rim with frost
    // inside, so: rimShift 16 (profile peak ~13px at the
    // edge, the Dock's measured +9-12px class), bezel 12
    // (bend concentrated in the outer band, centre neutral),
    // sigma 3.8 (interior still frosted, band edges stay
    // traceable enough to see them bend). Batch12 retest:
    // band boundary kinked at the rim but hatch stripes
    // fully erased inside pills (nothing left to bend) vs
    // f-0057 ghosts bending at the rim. Root cause:
    // GlassBackdrop effPlate was a mapToItem() binding
    // (never re-evaluated, sampled wallpaper corner).
    // With sampling fixed: sigma 3.8->3.4, ccGlass veil
    // lowered (above), ccRimSharp 0.6->0.7, saturation
    // 0.88->0.94 -- stripe ghosts survive to the rim,
    // soft like f-0057. Clear rule intact: clearer at
    // Clear, milky only light+Tinted, charcoal only
    // dark+Tinted. KWin CC preset mirrors blur 18->16.
    // Batch15: ghosts stronger/darker than f-0057 faint
    // frost, so sigma 3.4->4.2 + veil up a touch (above);
    // ccRimSharp stays 0.7 so the unblurred rim strips
    // keep the bend reading at the edge. KWin blur 16->18.
    // Batch17: one more small frost step, sigma 4.2->5.0
    // + veil up a touch (above); ccRimSharp kept 0.7 so
    // ghosts still bend at the rim. KWin blur 18->20.
    // Batch20: ghosts still stronger + blocky tap stepping
    // vs f-0057 faint smooth frost. Veil/rim untouched
    // (top pills already flat grey in dark); sigma
    // 5.0->6.0 and GlassBackdrop smoothBlur separable
    // kernel kills the tap lattice. KWin blur 20->24.
    // Dec 24 (f-0057): CC pills are saturated lavender,
    // wallpaper circle edge + band ghosts traceable, bright
    // top rim -- sigma 4.6 still frosted the centre grey.
    // 4.6->3.2, bezel 12->14 (rim band wider, centre
    // neutral), rimShift 16 / curve 1.4 kept (measured
    // bend), rimSharp 0.7->0.8, saturation 0.96->1.22.
    readonly property real ccBlurSigma: 3.2
    readonly property real ccBezel: 14
    readonly property real ccRimShift: 16
    // Gentler OverShifted exponent than the shared 2.6:
    // at 2.6 the bend lives in the outer 2-4px and the
    // frost blur erases it (batch10 crop measured 1-2px
    // boundary offset); 1.4 spreads the bend across the
    // whole 12px bezel like the video pill rims, centre
    // still neutral. CC + Dock (dockRimExponent); Search 2.6.
    readonly property real ccRimCurve: 1.4
    // Rim strips also sample the UNblurred backdrop at
    // this alpha: frost (sigma 3.8) alone erases the bend
    // on soft wallpaper bands (measured ~0px boundary
    // offset, batch10 follow-up) -- the video rim shows a
    // clearer displaced image at the edge with frost
    // inside, so the rim reads sharper than the centre.
    readonly property real ccRimSharp: 0.8
    readonly property real ccSaturation: 1.22 // Dec 24: enrich, mac-style (was 0.96 desaturating)
    readonly property int gutter: 10
    readonly property int panelMargin: 14
    // Per-pill refraction rects under `root`: every glassPill
    // item's transform-true geometry (opposite corners carry
    // the entrance scale/translate; unscaled width put the
    // mask offset for the whole spring). One iterative walk
    // shared by CC/NC/Widgets/Banners -- each surface carried
    // its own recursive closure, re-created per 33 ms tracking
    // tick, re-reading item.children (a fresh list) per node,
    // and descending into invisible subtrees whose pills it
    // then published anyway. Invisible subtrees cannot show,
    // so prune them; cap at the effect's 24 rects.
    function glassRects(rootItem, radiusFallback) {
        var out = []
        var stack = [rootItem]
        while (stack.length > 0) {
            var item = stack.pop()
            var kids = item.children
            for (var i = kids.length - 1; i >= 0; --i) {
                var c = kids[i]
                if (!c.visible) continue
                var isPill = c.glassPill && c.width > 4
                if (isPill) {
                    var p = c.mapToItem(null, 0, 0)
                    var q = c.mapToItem(null, c.width, c.height)
                    out.push([p.x, p.y, q.x - p.x, q.y - p.y,
                              (c.radius !== undefined
                                   ? c.radius : radiusFallback)
                              * (q.x - p.x) / c.width])
                    if (out.length >= 24) return out
                }
                // Don't descend into a pill's subtree (a card's
                // ~30 objects) unless it is marked a container:
                // only CC's Sound card nests a pill (the mirror
                // button) inside another pill.
                if (!isPill || c.glassPillContainer) stack.push(c)
            }
        }
        return out
    }
}
