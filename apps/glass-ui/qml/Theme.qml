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
    // CLEAR material mirror of shell Theme (video study
    // 08/27/28 + cross-A R3): veil counted ONCE at the
    // per-class total -- text plates 0.70, menus 0.85 at
    // Clear; dark veils are neutral charcoal at the same
    // totals so white ink survives bright wallpaper. Hue
    // bleeds through the remaining alpha + effect blur.
    readonly property color glass: solidGlass ? _solidPanel
        : dark ? Qt.rgba(0.10, 0.10, 0.11, 0.64 + _ga30)
               : Qt.rgba(1, 1, 1, 0.62 + _ga40)
    readonly property color glassStrong: solidGlass ? _solidPanel
        : dark ? Qt.rgba(0.13, 0.13, 0.14,
                         Math.min(0.97, 0.79 + _ga30))
               : Qt.rgba(0.97, 0.97, 0.98,
                         Math.min(0.97, 0.79 + _ga30))
    // Shared menu material (shell menuGlass twin): app menus,
    // context menus, popovers and shell menus are ONE class.
    readonly property color menuGlass: glassStrong
    readonly property color plateGlass: glass
    readonly property color hairline: increaseContrast
        ? (dark ? Qt.rgba(1, 1, 1, 0.55) : Qt.rgba(0, 0, 0, 0.45))
        // Dark 0.16 kills the chalk outline; light 0.22 keeps
        // the panel edge over pale bands. Shell mirror.
        : dark ? Qt.rgba(1, 1, 1, 0.16) : Qt.rgba(0, 0, 0, 0.22)
    // Keyboard-focus indicator (Pratik Dec 19 VM verdict): NO
    // blue outline anywhere -- selection is the quiet fill,
    // focus is only this subtle neutral 1px edge where a
    // keyboard user genuinely needs to see where they are.
    // Increase Contrast strengthens it, never recolours it.
    readonly property color focusRing: increaseContrast
        ? (dark ? Qt.rgba(1, 1, 1, 0.75) : Qt.rgba(0, 0, 0, 0.65))
        : dark ? Qt.rgba(1, 1, 1, 0.38) : Qt.rgba(0, 0, 0, 0.30)
    // Focus-visible modality (mac grammar, video 24-C22/29): the
    // neutral ring shows only when focus is being driven by the
    // keyboard. A mouse click still moves activeFocus (Space /
    // arrows keep working after a click) but must not leave a
    // ring stuck on the clicked control -- macOS never paints
    // one there. Every glass control sets this true in its
    // Keys.onPressed (Tab reaches the previously focused item's
    // handler before focus moves, verified Qt 6.4) and false on
    // mouse press; dialog/sheet/popover/menu open() clears it
    // before focusing the default control, so a stale keyboard
    // modality never rings the default button. Text fields are
    // the one exception: the field border is the focus
    // affordance itself and shows on click too.
    property bool keyboardFocus: false
    readonly property int focusRingWidth: 1
    // Ring stands this far outside the control bounds (toggle /
    // segmented / slider / traffic discs); inset rows and
    // buttons paint it on their own edge instead.
    readonly property int focusRingOffset: 3
    readonly property color text: dark ? "white" : "#1c1c20"
    readonly property color muted: increaseContrast
        ? (dark ? Qt.rgba(1, 1, 1, 0.95) : Qt.rgba(0, 0, 0, 0.88))
        : dark ? Qt.rgba(1, 1, 1, 0.72) : Qt.rgba(0, 0, 0, 0.62) // shell mirror: 0.55/0.65 under 4.5:1 on bright art
    readonly property color off: increaseContrast
        ? (dark ? Qt.rgba(1, 1, 1, 0.38) : Qt.rgba(0, 0, 0, 0.26))
        : dark ? Qt.rgba(1, 1, 1, 0.20) : Qt.rgba(0, 0, 0, 0.10) // shell mirror
    // App-window opacity (08-C6, cross-A M5): CONTENT is
    // opaque (0.97-1.0, wallpaper bleed ~0-3% at the edge
    // only); the SIDEBAR is the only translucent part, a
    // faint wash. This was inverted (body 0.856 ghosted
    // wallpaper through content, sidebar rendered flat grey).
    // Clear/Tinted slider moves chrome/sidebar, not content.
    readonly property real bodyAlpha: solidGlass ? 1
        : Math.min(1, 0.97 + _ga * 0.03)
    // Body greys: each token repeated the dark ternary 3x.
    readonly property real _bodyGrey: dark ? 0.13 : 1.0
    readonly property real _bodyTopGrey: dark ? 0.17 : 1.0
    readonly property real _contentGrey: dark ? 0.12 : 1.0
    readonly property color windowBody: solidGlass
        ? (dark ? "#1d1d1d" : "#f4f4f7")
        : Qt.rgba(_bodyGrey, _bodyGrey, _bodyGrey, bodyAlpha)
    // No sheen cap: the alpha step + lighter grey painted a
    // horizontal band across every dark window (08-C13).
    readonly property color windowBodyTop: windowBody
    readonly property color toolbarGlass: "transparent"
    // Sidebar standalone veil: light white 0.82 at Clear
    // (faint colour wash at its edges over wallpaper, near-
    // white over the opaque body); dark charcoal DARKER than
    // content (video dark Settings sidebar <= content, 27-C4)
    // -- white-alpha here made dark sidebars lighter slabs.
    readonly property color sidebarGlass: solidGlass ? windowBody
        : dark ? Qt.rgba(0.07, 0.07, 0.08, 0.82 + _ga20)
               : Qt.rgba(1, 1, 1, 0.78 + _ga20)
    readonly property color contentGlass: solidGlass ? windowBody
        : Qt.rgba(_contentGrey, _contentGrey, _contentGrey, 0.99)
    // Capsules float over OPAQUE content: a grey step, not
    // white glass -- white 0.42 over white content was
    // white-on-white with invisible glyphs (08-C5, the most
    // broken light-mode read). Light black 0.06 / hover 0.10,
    // dark white 0.10 / 0.16, hairline + shadow define them.
    readonly property color capsule: solidGlass ? _solidCard
        : dark ? Qt.rgba(1,1,1,0.10) : Qt.rgba(0,0,0,0.06)
    readonly property color capsuleHover: solidGlass
        ? (dark ? Qt.rgba(0.22,0.22,0.22,1) : Qt.rgba(0.90,0.90,0.91,1))
        : dark ? Qt.rgba(1,1,1,0.16) : Qt.rgba(0,0,0,0.10)
    // Liquid Glass edges, mirroring shell Theme tokens: top rim
    // catches light, bottom rim shades, 1px inner glow ring.
    // Reduce Transparency flattens all of them (opaque panel).
    readonly property color specular: !edgesOn
        ? "transparent"
        // Top-arc specular wrapping corners (rimSide/rimCorner
        // falloff), never a uniform line: 0.85/0.38 -> 0.55/0.30.
        : dark ? Qt.rgba(1,1,1,increaseContrast ? 0.45 : 0.30)
               : Qt.rgba(1,1,1,increaseContrast ? 0.75 : 0.55)
    readonly property color rimTop: !edgesOn
        ? "transparent"
        : dark ? Qt.rgba(1,1,1,increaseContrast ? 0.32 : 0.22)
               : Qt.rgba(1,1,1,increaseContrast ? 0.60 : 0.42)
    readonly property color rimCorner: !edgesOn
        ? "transparent"
        : dark ? Qt.rgba(1,1,1,0.22) : Qt.rgba(1,1,1,0.40)
    readonly property color rimSide: !edgesOn
        ? "transparent"
        : dark ? Qt.rgba(1,1,1,0.14) : Qt.rgba(1,1,1,0.28)
    readonly property color rimBottom: !edgesOn
        ? "transparent"
        : dark ? Qt.rgba(0,0,0,0.32) : Qt.rgba(0,0,0,0.10)
    readonly property color innerGlow: !edgesOn
        ? "transparent"
        // Top/side falloff only; the closed ring was half the
        // dark chalk outline (08-C4).
        : dark ? Qt.rgba(1,1,1,0.05) : Qt.rgba(1,1,1,0.16)
    readonly property color innerGlowTop: !edgesOn
        ? "transparent"
        : dark ? Qt.rgba(1,1,1,0.08) : Qt.rgba(1,1,1,0.22)
    readonly property color innerGlowSide: !edgesOn
        ? "transparent"
        : dark ? Qt.rgba(1,1,1,0.03) : Qt.rgba(1,1,1,0.08)
    readonly property color glassSheenTop: !edgesOn
        ? "transparent"
        // Sheen quartered: it stacked as a second veil.
        : dark ? Qt.rgba(1,1,1,0.02) : Qt.rgba(1,1,1,0.055)
    readonly property color glassShadeBottom: !edgesOn
        ? "transparent"
        : dark ? Qt.rgba(0,0,0,0.12) : Qt.rgba(0,0,0,0.04)
    readonly property color separator: increaseContrast
        ? (dark ? Qt.rgba(1,1,1,0.45) : Qt.rgba(0,0,0,0.40))
        : dark ? Qt.rgba(1,1,1,0.14) : Qt.rgba(0,0,0,0.10) // shell mirror
    // Grouped rows: borderless fill step over opaque content
    // (video Appearance: flat white + hairline separators, no
    // outlined boxes, 08-C14). Light black 0.035, dark white
    // 0.05; separators carry the structure.
    readonly property color grouped: solidGlass ? _solidCard
        : dark ? Qt.rgba(1,1,1,0.05) : Qt.rgba(0,0,0,0.035)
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
    readonly property color disabledCapsule: dark ? Qt.rgba(1,1,1,0.05) : Qt.rgba(0,0,0,0.04)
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
        : dark ? Qt.rgba(1,1,1,0.20 + _ga20) : "white"
    readonly property color segmentedPillDisabled: dark ? Qt.rgba(1,1,1,0.10)
                                                         : Qt.rgba(1,1,1,0.55)
    readonly property color windowSheen: !edgesOn ? "transparent"
        // Window sheen quartered with the plate sheen.
        : Qt.rgba(1,1,1,dark ? 0.015 : 0.025)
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
    readonly property int windowRadius: 24
    readonly property color shadowSoft: dark ? Qt.rgba(0, 0, 0, 0.45)
                                              : Qt.rgba(0, 0, 0, 0.28)
    // Floating-surface shadow grammar (one recipe, was four
    // hand-rolled copies): a single offset copy of the panel
    // silhouette in shadowSoft, no blur (the compositor owns
    // real blur for windows; in-window surfaces fake depth with
    // offset + hairline). Anchored surfaces (menu/popover) sit
    // closer to their anchor than centred ones (dialog/sheet);
    // menus add a tighter contact shadow at reduced opacity.
    readonly property int shadowAnchoredY: 5   // menu, popover
    readonly property int shadowCentredY: 6    // dialog, sheet
    readonly property int shadowContactY: 2    // menu contact layer
    readonly property real shadowContactOpacity: 0.7
    // Layered soft shadow (shell mirror): plate stack +
    // per-piece stack for panel-less glass (CC/banner/widget
    // pieces, popovers). Effective alpha raised ~3x (08-C7).
    readonly property var shadowOpacities: [0.10, 0.16, 0.22, 0.30]
    readonly property color pieceShadow: shadowSoft
    readonly property var pieceShadowOpacities: [0.14, 0.22, 0.32]
    readonly property int pieceShadowOffsetY: 6
    readonly property int pieceShadowSpread: 10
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
    // Small button (sheet footers, video 24-C21: ~24-26px pill;
    // alert/dialog buttons stay regular 30).
    readonly property int buttonHSmall: 24
    readonly property int tooltipH: 24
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
