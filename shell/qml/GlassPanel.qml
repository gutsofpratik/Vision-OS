import QtQuick
import GlassShell
// Liquid Glass panel: clear translucent fill (wallpaper reads
// through), light entering at the top rim, a faint refracted shade
// along the bottom rim, 1px inner glow ring, hairline border.
// No drop shadow (Dec 24). No coloured curve. True SDF refraction is
// the KWin compositor effect, not faked here; this material is the
// honest QML layer that sits inside that rim. Every shell surface
// (Dock plate, menus, CC, Search, Launcher, Widgets, Notification
// Centre, Accessibility) shares this one material.
Item {
    id: root
    property color color: Theme.glass
    property int radius: Theme.radius
    property color borderColor: Theme.hairline
    property bool shadow: true
    // Clear plate (Dock, video f-0010): wallpaper colour must
    // run through the body, so the drop shadow falls BELOW
    // the plate instead of stacking black through its
    // translucent fill, and the dark shade overlays are
    // dropped. Frost + edge highlight only.
    property bool clearPlate: false
    // In-scene blurred+refracted wallpaper backdrop
    // (GlassBackdrop, Dock plate): source "" = veil only.
    // Sits under the body veil/border, so
    // the alpha-0.04 Clear fill washes the blurred stripes
    // exactly once. Disabled by the caller while the KWin
    // effect paints the same glass cross-window (no double
    // blur) and under Reduce Transparency (solid plate).
    property string backdropSource: ""
    property string backdropFill: "fill"
    property real backdropScreenW: 0
    property real backdropScreenH: 0
    property real backdropPlateX: 0
    property real backdropPlateY: 0
    // Self-resolving backdrop (CC/Search/Launcher/NC/menus):
    // set backdropSurface to the glass-rects stem and
    // backdropAnchor to the layer-shell placement; GlassBackdrop
    // resolves wallpaper/screen/plate position itself and
    // stands down while the KWin effect heartbeat for that
    // surface is fresh. Explicit backdropSource (Dock) wins.
    property string backdropSurface: ""
    property string backdropAnchor: ""
    property real backdropSigma: Theme.panelBlurSigma
    property real backdropBezel: Theme.panelBezel
    property real backdropRimShift: Theme.panelRimShift
    property real backdropSaturation: Theme.panelSaturation
    // Dec 24: panel exponent is a Theme token (1.6), not
    // the old 2.6 literal that buried the bend in the
    // outer 2-4px; Dock overrides with dockRimExponent.
    property real backdropRimExponent: Theme.panelRimExponent
    // >0: rim strips also sample the unblurred backdrop at
    // this alpha (GlassBackdrop.rimSharp; Dock passes
    // Theme.dockRimSharp, CC sets it on its own backdrop).
    // Default 0 = shared recipe, unchanged elsewhere.
    property real backdropRimSharp: Theme.panelRimSharp
    // Separable blur (GlassBackdrop.smoothBlur): half the taps,
    // smoother kernel. Dock plate opts out -- its rimSharp copy
    // is calibrated unsoftened (batch13), panels take smooth.
    property bool backdropSmooth: true
    // false = layout container only (CC pills float on wallpaper):
    // no fill sheen, glow ring or rims behind the content.
    property bool material: true
    // Settings > Mouse > Swipe between pages: panels opt in
    // with swipePages: win.open; horizontal scrolling then
    // pages to the neighbouring shell panel
    // (ShellState.noteHorizontalScroll) from this one handler
    // instead of a copy in every panel. Vertical wheel is
    // left unaccepted so lists keep scrolling.
    property bool swipePages: false
    WheelHandler { enabled: root.swipePages
                            && Theme.mouseSwipePages
        onWheel: event => {
            var horizontal = Math.abs(event.angleDelta.x)
                > Math.abs(event.angleDelta.y)
            event.accepted = horizontal
            if (horizontal)
                ShellState.noteHorizontalScroll(
                    event.angleDelta.x) } }
    property alias border: body.border
    // NO drop shadow (Pratik Dec 24): mac glass panels
    // (Launcher f-0208, menus, Dock context/stack) sit
    // shadowless -- refraction/rim/hairline only. The old
    // 4-layer hard-edged stack read as a grey band below
    // every panel. `shadow` stays as a no-op API prop so
    // callers passing shadow:false keep working.
    readonly property bool backdropPainted:
        backdropLoader.item ? backdropLoader.item.painted : false
    Loader { id: backdropLoader; anchors.fill: parent
        active: root.material
                && (root.backdropSource !== ""
                    || root.backdropSurface !== "")
                && !Theme.reduceTransparency
        sourceComponent: GlassBackdrop {
            source: root.backdropSource
            surface: root.backdropSurface
            anchorKind: root.backdropAnchor
            fill: root.backdropFill
            screenW: root.backdropScreenW
            screenH: root.backdropScreenH
            plateX: root.backdropPlateX
            plateY: root.backdropPlateY
            blurSigma: root.backdropSigma
            bezel: root.backdropBezel
            rimShift: root.backdropRimShift
            saturation: root.backdropSaturation
            rimExponent: root.backdropRimExponent
            rimSharp: root.backdropRimSharp
            smoothBlur: root.backdropSmooth
            radius: root.radius } }
    Rectangle { id: body; anchors.fill: parent; radius: root.radius
        color: root.material ? root.color : "transparent"
        border.width: root.material ? 1 : 0
        border.color: !root.material ? "transparent"
                      : Theme.reduceTransparency
                      ? (Theme.light ? Qt.rgba(0,0,0,0.22)
                                     : Qt.rgba(1,1,1,0.30))
                      : root.clearPlate
                      ? Qt.rgba(root.borderColor.r, root.borderColor.g,
                                root.borderColor.b,
                                root.borderColor.a * 0.85)
                      : root.borderColor
        // Dec 26: NO painted material overlays. The sheen
        // gradients, inner-glow ring, specular top/bottom
        // rims and two corner-arc Canvases that lived here
        // stacked into the fake white corner border in
        // Pratik's photo. Glass = backdrop displacement +
        // veil fill + neutral hairline, nothing painted.
    }
}
