pragma Singleton
import QtQuick
// Self-import for the C++ Prefs singleton (GlassWindow
// precedent): Theme mirrors it live below.
import GlassUI
// Glass design tokens — single source for shell + apps (shell/qml/Theme.qml
// is the pre-glass-ui copy; migrate shell to `import GlassUI` once this
// compiles on Arch, then delete the duplicate). 13px density, hairline
// borders, translucent glass chrome, blue ON. Original tokens, no Apple
// or Microsoft assets. Writable props are set from GlassPreferences at
// app startup (see each app's main.cpp); defaults match the prototype.
QtObject {
    id: theme
    property bool dark: true
    property color accent: "#0a84ff" // blue ON, per Pratik Dec 16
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
    // Shared luminance: accentText defined its own lum() closure
    // inside the binding, re-created on every accent/appearance flip.
    function _lum(c) {
        return 0.2126 * _lin(c.r) + 0.7152 * _lin(c.g)
             + 0.0722 * _lin(c.b)
    }
    // Accent luminance once per accent change: accentText's walk
    // and accentInk each linearised the same three channels.
    // Direct Theme writes bypass Prefs normalisation: a
    // transparent/translucent accent washed every fill and
    // selection. Opaque-ify here (alpha 0 = unset -> blue ON);
    // accentText/selection/luminance all read this, not raw.
    readonly property color _accent: accent.a <= 0 ? "#0a84ff"
        : Qt.rgba(accent.r, accent.g, accent.b, 1)
    // Public fill form: button/toggle/slider/menu/disc fills
    // read raw `accent` and washed out on a translucent direct
    // write even after _accent opaque-ified text/selection.
    readonly property color accentFill: _accent
    readonly property real _accentLum: _lum(_accent)
    readonly property color accentText: {
        // Nominal solid body, NOT windowBody: windowBody alpha
        // follows glassAlpha, so a Clear/Tinted slider drag
        // re-ran this whole WCAG walk (<=60 iterations, pow per
        // channel) on every tick for an unchanged result. Its
        // luminance is a constant per appearance (#1d1d1d /
        // #f4f4f7): no colour parse + three pows per accent flip.
        var bg = dark ? 0.012286488356915872 : 0.9064986415748142
        var target = increaseContrast ? 7.0 : 4.6
        var h = _accent.hslHue
        if (h < 0) h = 0 // achromatic: hue undefined, saturation is 0
        var s = _accent.hslSaturation
        var l = _accent.hslLightness
        var step = dark ? 0.02 : -0.02
        var c = Qt.hsla(h, s, l, 1)
        for (var i = 0; i < 60; ++i) {
            // First pass is the accent itself: _accentLum already
            // linearised it (three pows saved per accent flip).
            var y = i === 0 ? _accentLum : _lum(c)
            var ratio = (Math.max(y, bg) + 0.05)
                      / (Math.min(y, bg) + 0.05)
            if (ratio >= target) break
            l = Math.max(0, Math.min(1, l + step))
            c = Qt.hsla(h, s, l, 1)
            if (l === 0 || l === 1) break
        }
        return c
    }
    // Foreground ON an accent fill (primary-button label, check on a
    // selected row): dark ink once the accent's relative luminance
    // is high enough that white washes out (yellow/orange/green/
    // cyan); saturated mid accents (blue/purple/pink/red) keep
    // white, matching the existing on-accent convention.
    readonly property color accentInk:
        _accentLum > 0.30 ? "#1c1c20" : "white"
    property real glassAlpha: 0.2    // Clear default; Tinted preset is 0.78
    property bool reduceTransparency: false
    // Settings > Accessibility > Increase contrast (shared store,
    // via Prefs): solid glass + stronger rims/hairline/muted,
    // mirroring shell Theme. Clear material otherwise.
    property bool increaseContrast: false
    property bool reduceMotion: false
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
    // Clamped once: Prefs already bounds glassAlpha, but a direct
    // Theme write (NaN / >1 from caller math) poisoned every token
    // alpha below -- NaN alphas vanish surfaces, >1 washes them.
    readonly property real _ga: isFinite(glassAlpha)
        ? Math.max(0, Math.min(1, glassAlpha)) : 0.2
    readonly property real _ga10: _ga * 0.10
    readonly property real _ga18: _ga * 0.18
    readonly property real _ga20: _ga * 0.20
    readonly property real _ga40: _ga * 0.40
    readonly property real _ga22: _ga * 0.22
    readonly property real _ga26: _ga * 0.26
    readonly property real _ga28: _ga * 0.28
    readonly property real _ga30: _ga * 0.30
    readonly property real _ga60: _ga * 0.60
    // Shared solid fills: glass/glassStrong and capsule/grouped
    // each recomputed the identical solid colour per flip.
    readonly property color _solidPanel: dark ? "#232323" : "#f2f2f5"
    readonly property color _solidCard: dark ? Qt.rgba(0.16,0.16,0.16,1)
                                             : Qt.rgba(0.94,0.94,0.95,1)
    // CLEAR material mirror of shell Theme: neutral white low
    // alpha, colour comes from wallpaper behind, not own tint.
    readonly property color glass: solidGlass ? _solidPanel
        : Qt.rgba(1, 1, 1, dark ? 0.06 + _ga20
                                 : 0.16 + _ga22)
    readonly property color glassStrong: solidGlass ? _solidPanel
        : Qt.rgba(1, 1, 1, dark ? 0.10 + _ga26
                                 : 0.26 + _ga30)
    readonly property color hairline: increaseContrast
        ? (dark ? Qt.rgba(1, 1, 1, 0.55) : Qt.rgba(0, 0, 0, 0.45))
        : dark ? Qt.rgba(1, 1, 1, 0.38) : Qt.rgba(0, 0, 0, 0.16) // shell mirror
    readonly property color text: dark ? "white" : "#1c1c20"
    readonly property color muted: increaseContrast
        ? (dark ? Qt.rgba(1, 1, 1, 0.95) : Qt.rgba(0, 0, 0, 0.88))
        : dark ? Qt.rgba(1, 1, 1, 0.72) : Qt.rgba(0, 0, 0, 0.62) // shell mirror: 0.55/0.65 under 4.5:1 on bright art
    readonly property color off: increaseContrast
        ? (dark ? Qt.rgba(1, 1, 1, 0.38) : Qt.rgba(0, 0, 0, 0.26))
        : dark ? Qt.rgba(1, 1, 1, 0.20) : Qt.rgba(0, 0, 0, 0.10) // shell mirror
    // Liquid Glass material (Dec 18 overhaul): translucent body, clearer
    // chrome, white-glass capsules, one specular hairline.
    // V2 mac grammar: CONTENT is near-opaque (glass is chrome only);
    // Clear/Tinted slider moves chrome, not the whole window slab.
    readonly property real bodyAlpha: solidGlass ? 1
        : Math.max(0.88, Math.min(0.97, 0.82 + _ga18))
    // Body greys: each token repeated the dark ternary 3x.
    readonly property real _bodyGrey: dark ? 0.13 : 1.0
    readonly property real _bodyTopGrey: dark ? 0.17 : 1.0
    readonly property real _contentGrey: dark ? 0.11 : 0.98
    readonly property color windowBody: solidGlass
        ? (dark ? "#1d1d1d" : "#f4f4f7")
        : Qt.rgba(_bodyGrey, _bodyGrey, _bodyGrey, bodyAlpha)
    readonly property color windowBodyTop: solidGlass ? windowBody
        : Qt.rgba(_bodyTopGrey, _bodyTopGrey, _bodyTopGrey,
                  Math.max(0.4, bodyAlpha - 0.14))
    readonly property color toolbarGlass: "transparent"
    readonly property color sidebarGlass: solidGlass ? windowBody
        : Qt.rgba(1, 1, 1, dark ? 0.10 + _ga22 : 0.24 + _ga28)
    readonly property color contentGlass: solidGlass ? windowBody
        : Qt.rgba(_contentGrey, _contentGrey, _contentGrey,
                  Math.min(0.92, bodyAlpha + 0.10))
    // Capsules are the app-side card step: same slider coherence as
    // shell Theme.card. At Clear (0.2) dark 0.16 / light 0.42,
    // unchanged; Reduce Transparency / Increase Contrast go solid.
    readonly property color capsule: solidGlass ? _solidCard
        : Qt.rgba(1,1,1, dark ? 0.12 + _ga20
                              : 0.34 + _ga40)
    readonly property color capsuleHover: solidGlass
        ? (dark ? Qt.rgba(0.22,0.22,0.22,1) : Qt.rgba(0.90,0.90,0.91,1))
        : Qt.rgba(1,1,1, dark ? 0.18 + _ga40
                              : 0.46 + _ga60)
    // Liquid Glass edges, mirroring shell Theme tokens: top rim
    // catches light, bottom rim shades, 1px inner glow ring.
    // Reduce Transparency flattens all of them (opaque panel).
    readonly property color specular: !edgesOn
        ? "transparent"
        : dark ? Qt.rgba(1,1,1,increaseContrast ? 0.55 : 0.38)
               : Qt.rgba(1,1,1,increaseContrast ? 0.95 : 0.85)
    readonly property color rimTop: !edgesOn
        ? "transparent"
        : dark ? Qt.rgba(1,1,1,increaseContrast ? 0.42 : 0.30)
               : Qt.rgba(1,1,1,increaseContrast ? 0.75 : 0.55)
    readonly property color rimBottom: !edgesOn
        ? "transparent"
        : dark ? Qt.rgba(0,0,0,0.32) : Qt.rgba(0,0,0,0.10)
    readonly property color innerGlow: !edgesOn
        ? "transparent"
        : dark ? Qt.rgba(1,1,1,0.10) : Qt.rgba(1,1,1,0.35)
    readonly property color glassSheenTop: !edgesOn
        ? "transparent"
        : dark ? Qt.rgba(1,1,1,0.08) : Qt.rgba(1,1,1,0.22)
    readonly property color glassShadeBottom: !edgesOn
        ? "transparent"
        : dark ? Qt.rgba(0,0,0,0.12) : Qt.rgba(0,0,0,0.04)
    readonly property color separator: increaseContrast
        ? (dark ? Qt.rgba(1,1,1,0.45) : Qt.rgba(0,0,0,0.40))
        : dark ? Qt.rgba(1,1,1,0.14) : Qt.rgba(0,0,0,0.10) // shell mirror
    // Light grouped was 0.66 white at Clear -- a Tinted slab on a
    // Clear window. 0.46 at Clear, firmer only as the slider moves.
    readonly property color grouped: solidGlass ? _solidCard
        : Qt.rgba(1,1,1, dark ? 0.04 + _ga10
                              : 0.38 + _ga40)
    readonly property color content: dark ? "#1e1e1e" : "#ffffff"
    readonly property color sidebarSelection: increaseContrast
        ? (dark ? Qt.rgba(1,1,1,0.24) : Qt.rgba(0,0,0,0.16))
        : dark ? Qt.rgba(1,1,1,0.14) : Qt.rgba(0,0,0,0.08)
    readonly property color sidebarSelectionHover: increaseContrast
        ? (dark ? Qt.rgba(1,1,1,0.32) : Qt.rgba(0,0,0,0.22))
        : dark ? Qt.rgba(1,1,1,0.19) : Qt.rgba(0,0,0,0.12)
    // Disabled controls (mac grammar): desaturate to grey, do NOT fade
    // the whole control with opacity — blanket 0.45 put a disabled
    // primary label at ~2.3:1 (dark) / ~1.8:1 (light) over the body.
    // These tokens keep the label >= 5.6:1 against its own fill in
    // both appearances (WCAG AA for normal text is 4.5:1; disabled
    // controls are exempt, but the label must stay legible).
    readonly property color disabledText: increaseContrast
        ? (dark ? Qt.rgba(1,1,1,0.88) : Qt.rgba(0,0,0,0.78))
        : dark ? Qt.rgba(1,1,1,0.72) : Qt.rgba(0,0,0,0.62)
    // Grey fill replacing accent/danger on a disabled prominent button.
    readonly property color disabledFill: dark ? Qt.rgba(1,1,1,0.16) : Qt.rgba(0,0,0,0.08)
    // Weaker capsule for a disabled secondary button / segmented track.
    readonly property color disabledCapsule: dark ? Qt.rgba(1,1,1,0.05) : Qt.rgba(1,1,1,0.35)
    readonly property color hover: increaseContrast
        ? (dark ? Qt.rgba(1,1,1,0.14) : Qt.rgba(0,0,0,0.10))
        : dark ? Qt.rgba(1,1,1,0.06) : Qt.rgba(0,0,0,0.045)
    readonly property color selection: Qt.rgba(_accent.r, _accent.g, _accent.b, 0.28)
    readonly property color danger: "#e5484d"
    // Danger AS TEXT on panelColor: the fill red is ~3.7-4.0:1
    // there. Appearance-stepped like mac systemRed (dark lighter,
    // light deeper) clears 5:1 on both panels. Danger FILL with a
    // white label needs the deeper red in both appearances
    // (white on #e5484d is 3.9:1; on dangerFill 4.8:1).
    readonly property color dangerText: dark ? "#ff6961" : "#d70015"
    readonly property color dangerFill: "#d92d20"
    // Sub-dialog panel: near-opaque glassStrong (content must not ghost
    // through dialog/menu text). One token, was recomputed identically
    // in Dialog/Sheet/Popover/ContextMenu.
    // Dialogs stay near-opaque neutral grey/white (not Clear fill):
    // modal text must never ghost over window content.
    readonly property color panelColor: dark ? Qt.rgba(0.14, 0.14, 0.14, 0.97)
                                             : Qt.rgba(0.97, 0.97, 0.97, 0.97)
    readonly property color backdrop: Qt.rgba(0, 0, 0,
        increaseContrast ? 0.52 : 0.34)
    readonly property color segmentedPill: solidGlass
        ? (dark ? Qt.rgba(0.30,0.30,0.30,1) : "white")
        : dark ? Qt.rgba(1,1,1,0.16 + _ga30) : "white"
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
    readonly property int caption: 10
    readonly property int margin: 20
    readonly property int sidebarRow: 30
    readonly property int radius: 18
    readonly property int radiusSmall: 10
    readonly property int sidebarWidth: 232
    readonly property int toolbarHeight: 52
    // Window chrome (GlassWindow): corner radius in normal state (0 when
    // maximised/fullscreen), soft shadow colour for menus/dialogs/sheets
    // and the window inner-edge shade. Dark/light both covered.
    readonly property int windowRadius: 20
    readonly property color shadowSoft: dark ? Qt.rgba(0, 0, 0, 0.38)
                                              : Qt.rgba(0, 0, 0, 0.20)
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
    readonly property int sidebarInset: 8         // floating sidebar inset
    readonly property int sidebarPad: 8           // rows inset in sidebar
    readonly property int sidebarRowRadius: 9
    readonly property int sidebarChip: 22
    readonly property int sidebarChipRadius: 6
    readonly property int sidebarGlyph: 16
    readonly property int sidebarLabelX: 38       // 8 pad + 22 chip + 8 gap
    readonly property int groupHeaderLeft: 10
    readonly property int searchHeight: 32
    readonly property int rowHeight: 44           // grouped-list row
    readonly property int rowHeightDetail: 48     // label + detail (Devanagari-safe)
    readonly property int rowInset: 14            // label & control columns
    readonly property int chevronSize: 13
    readonly property int hairlineWidth: 1
    readonly property int specularInset: 14
    // Radius set (only these on chrome): chip/row/media/card/button/
    // capsule/panel/window. Anything else is artwork or a bug.
    readonly property int radiusChip: 6
    readonly property int radiusRow: 9
    readonly property int radiusMedia: 12
    readonly property int radiusCard: 14
    readonly property int radiusButton: 15
    readonly property int radiusCapsule: 16
    readonly property int radiusPanel: 18
    // Control geometry.
    readonly property int toggleW: 44
    readonly property int toggleH: 26
    readonly property int toggleKnob: 20
    readonly property int sliderH: 28
    readonly property int sliderTrack: 6
    readonly property int sliderThumb: 20
    readonly property int segmentedH: 32
    readonly property int segmentedPillH: 24
    readonly property int buttonH: 30
    readonly property int iconButtonW: 34
    readonly property int iconButtonH: 28
    readonly property int iconGlyph: 17
    readonly property int groupH: 36
    readonly property int fieldH: 32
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
    readonly property int paneMs: 200
    readonly property int paneTravel: 12
    readonly property int subpageTravel: 28
    readonly property int hoverMs: 80
    readonly property int pressMs: 80
    readonly property real pressScale: 0.97
    readonly property real pressScaleIcon: 0.92
    // Reduce Motion: spatial travel -> 0, 100 ms opacity fade in final
    // geometry (RM1); controls commit instantly (RM0, 80 ms colour).
    readonly property int reduceMotionFadeMs: 100
    readonly property int reduceMotionColorMs: 80
    // Sub-dialog family (dialog/sheet/popover/menu): enter/exit pairs,
    // exit = 0.65 x enter; scale/rise are spatial (0 under RM).
    readonly property int dialogInMs: 320
    readonly property int dialogOutMs: 210
    readonly property real dialogScaleFrom: 0.96
    readonly property int sheetInMs: 320
    readonly property int sheetOutMs: 210
    readonly property int popoverInMs: 180
    readonly property int popoverOutMs: 120
    readonly property real popoverScaleFrom: 0.96
    readonly property int menuInMs: 140
    readonly property int menuOutMs: 90
    readonly property int backdropMs: 180
    readonly property int radiusDialog: 18
    readonly property int radiusSheet: 14
    readonly property int radiusPopover: 14
    readonly property int radiusMenu: 14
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
            onTriggered: if (spring) spring.step(frameTime)
        }
    }
    readonly property int springMs: reduceMotion ? 0 : 320
    readonly property int fadeMs: reduceMotion ? reduceMotionFadeMs : 140
    // Live Prefs mirror: apps used to copy Prefs into Theme
    // once at startup, so a Settings accent/dark/glass change
    // never reached a running app. Prefs now also reloads
    // external writes (watcher in glasspreferences.cpp), and
    // these handlers repaint every app live. The per-app
    // startup copies become harmless no-ops.
    function _syncFromPrefs() {
        theme.dark = Prefs.dark
        theme.accent = Prefs.accent
        theme.glassAlpha = Prefs.glassAlpha
        theme.reduceTransparency = Prefs.reduceTransparency
        theme.increaseContrast = Prefs.increaseContrast
        theme.reduceMotion = Prefs.reduceMotion
    }
    Component.onCompleted: {
        theme._syncFromPrefs()
        // QtObject has no default property, so Connections
        // cannot be a direct child; build it from a Component
        // (springClock precedent) parented to the singleton.
        theme._prefsConnections.createObject(theme)
    }
    readonly property Component _prefsConnections: Component {
        Connections {
            target: Prefs
            function onDarkChanged() { theme.dark = Prefs.dark }
            function onAccentChanged() { theme.accent = Prefs.accent }
            function onGlassAlphaChanged() {
                theme.glassAlpha = Prefs.glassAlpha }
            function onReduceTransparencyChanged() {
                theme.reduceTransparency = Prefs.reduceTransparency }
            function onIncreaseContrastChanged() {
                theme.increaseContrast = Prefs.increaseContrast }
            function onReduceMotionChanged() {
                theme.reduceMotion = Prefs.reduceMotion }
        }
    }
}
