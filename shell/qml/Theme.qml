pragma Singleton
import QtQuick
// Vision design tokens, matched to the prototype desktop: translucent
// Liquid Glass chrome over wallpaper art, 13px density, hairline borders,
// blue ON. Panels are CLEAR glass (wallpaper shows through); cards inside
// are a lighter glass step, never opaque grey slabs. Dark is default;
// Control Centre flips `light` (persisted) and every surface re-tints.
QtObject {
    property bool light: false
    // Mirrored from GlassUI Theme (POLISH8): shell must honour the same
    // Reduce-Motion + motion/grid tokens until it imports GlassUI.
    property bool reduceMotion: false
    property bool reduceTransparency: false
    // Settings ▸ Appearance glass strength (shared appearance/glassAlpha,
    // applied in Main.qml). 0.55 reproduces the original alphas below.
    property real glassAlpha: 0.55
    readonly property color glass: light ? Qt.rgba(1, 1, 1, glassAlpha * 0.8)
                                         : Qt.rgba(0.10, 0.10, 0.13, glassAlpha * 0.8)
    readonly property color glassStrong: light
        ? Qt.rgba(1, 1, 1, Math.min(0.88, glassAlpha + 0.13))
        : Qt.rgba(0.10, 0.10, 0.13, Math.min(0.88, glassAlpha + 0.11))
    readonly property color chrome: light ? Qt.rgba(1, 1, 1, glassAlpha * 0.76)
                                          : Qt.rgba(0.08, 0.08, 0.11, glassAlpha * 0.76)
    readonly property color card: light ? Qt.rgba(1, 1, 1, 0.45)
                                        : Qt.rgba(1, 1, 1, 0.09)
    readonly property color cardHover: light ? Qt.rgba(1, 1, 1, 0.72)
                                             : Qt.rgba(1, 1, 1, 0.14)
    readonly property color hairline: light ? Qt.rgba(0, 0, 0, 0.10)
                                            : Qt.rgba(1, 1, 1, 0.20)
    readonly property color highlight: light ? Qt.rgba(1, 1, 1, 0.85)
                                             : Qt.rgba(1, 1, 1, 0.28)
    readonly property color shadow: light ? Qt.rgba(0.10, 0.10, 0.18, 0.22)
                                          : Qt.rgba(0, 0, 0, 0.45)
    readonly property color text: light ? "#1d1d1f" : "white"
    readonly property color muted: light ? Qt.rgba(0, 0, 0, 0.56)
                                         : Qt.rgba(1, 1, 1, 0.64)
    // Writable: Settings ▸ Appearance accent (shared appearance/accent,
    // applied in Main.qml). Blue ON default, per Pratik Dec 16.
    property color accent: "#0a84ff"
    readonly property color off: light ? Qt.rgba(0, 0, 0, 0.10)
                                       : Qt.rgba(1, 1, 1, 0.20)
    readonly property string font: "Inter"
    readonly property int radius: 24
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
    readonly property int windowRadius: 20
    readonly property color separator: light ? Qt.rgba(0,0,0,0.10)
                                              : Qt.rgba(1,1,1,0.14)
    readonly property color danger: "#e5484d"
    // Motion: critically damped, no bounce; exit = 0.65 x enter.
    readonly property real responseMicro: 0.12
    readonly property real responseSnap: 0.18
    readonly property real responseControl: 0.24
    readonly property real responseWindow: 0.32
    readonly property real responsePage: 0.42
    readonly property real dampingChrome: 1.0
    readonly property real exitFactor: 0.65
    readonly property int hoverMs: 80
    readonly property int pressMs: 80
    readonly property real pressScale: 0.98
    readonly property int reduceMotionFadeMs: 100
    readonly property int dialogInMs: 320
    readonly property int dialogOutMs: 210
    readonly property int popoverInMs: 180
    readonly property int popoverOutMs: 120
    readonly property int menuInMs: 140
    readonly property int menuOutMs: 90
    readonly property int springMs: reduceMotion ? 0 : 320
    readonly property int panelInMs: reduceMotion ? 0 : 320
    readonly property int panelOutMs: reduceMotion ? 0 : 210
    readonly property int popInMs: reduceMotion ? 0 : 180
    readonly property int popOutMs: reduceMotion ? 0 : 120
    readonly property int fadeMs: reduceMotion ? 100 : 140
    // Qt SpringAnimation constants (Team1 measured on this Qt build,
    // step 0->100): damping >= 0.5 peaks at exactly 100.00 = zero
    // overshoot/bounce; 0.32 overshot 1.5%. Spatial Behaviors use
    // these so retargeting mid-flight keeps velocity (interruptible).
    readonly property real springPanel: 4.2
    readonly property real springSnap: 5.0
    readonly property real springGentle: 3.0
    readonly property real springDamping: 0.55
    readonly property int cascadeMs: reduceMotion ? 0 : 460
    // Menu tracking: submenu hover-intent (diagonal travel to a
    // submenu must not close it crossing the row below).
    readonly property int submenuOpenMs: reduceMotion ? 0 : 140
    readonly property int submenuCloseMs: reduceMotion ? 0 : 320
    // Dock magnification follows the pointer tighter than panels.
    readonly property real springDock: 6.5
    readonly property int gutter: 10
    readonly property int panelMargin: 14
}
