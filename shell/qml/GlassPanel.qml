import QtQuick
import GlassShell
// Liquid Glass panel: clear translucent fill (wallpaper reads
// through), light entering at the top rim, a faint refracted shade
// along the bottom rim, 1px inner glow ring, hairline border, soft
// layered drop shadow. No coloured curve. True SDF refraction is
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
    // Sits over the shadow, under the body veil/border, so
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
    property real backdropRimExponent: 2.6
    // >0: rim strips also sample the unblurred backdrop at
    // this alpha (GlassBackdrop.rimSharp; Dock passes
    // Theme.dockRimSharp, CC sets it on its own backdrop).
    // Default 0 = shared recipe, unchanged elsewhere.
    property real backdropRimSharp: 0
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
    // Soft shadow: four layered rounds offset downward + inset at
    // the sides, widest faintest, so the falloff reads below the
    // panel instead of as a hard dark band showing through the
    // translucent body. Layers start well below the top edge and
    // stay faint: the old stack covered most of the plate at a
    // combined ~27% black, so the Clear Dock plate rendered far
    // darker than the wallpaper behind it (Dec 19 desktop proof).
    // material:false = no fill, no shadow, no rims (panel-less
    // CC/NC ghost defence). Shadow stack Loader-built: shadow:false panels (CC/NC
    // layout containers) carried four invisible rects each.
    // Lane H: no 4-layer shadow stack on software/VM
    // graphics (full-panel software overdraw per frame).
    Loader { anchors.fill: parent
             active: root.shadow && root.material
                     && !ShellPrefs.softwareGlass()
        sourceComponent: Item {
            Rectangle { anchors.fill: parent
                anchors.topMargin: root.clearPlate
                    ? root.height - 2 : 30
                anchors.bottomMargin: -14
                anchors.leftMargin: 10; anchors.rightMargin: 10
                radius: Math.max(0, root.radius - 10); color: Theme.shadow; opacity: Theme.shadowOpacities[0]
                    * (root.clearPlate ? 0.35 : 1) }
            Rectangle { anchors.fill: parent
                anchors.topMargin: root.clearPlate
                    ? root.height - 4 : 22
                anchors.bottomMargin: -10
                anchors.leftMargin: 6; anchors.rightMargin: 6
                radius: Math.max(0, root.radius - 6); color: Theme.shadow; opacity: Theme.shadowOpacities[1]
                    * (root.clearPlate ? 0.35 : 1) }
            Rectangle { anchors.fill: parent
                anchors.topMargin: root.clearPlate
                    ? root.height - 6 : 15
                anchors.bottomMargin: -7
                anchors.leftMargin: 3; anchors.rightMargin: 3
                radius: Math.max(0, root.radius - 3); color: Theme.shadow; opacity: Theme.shadowOpacities[2]
                    * (root.clearPlate ? 0.35 : 1) }
            Rectangle { anchors.fill: parent
                anchors.topMargin: root.clearPlate
                    ? root.height - 8 : 9
                anchors.bottomMargin: -4
                anchors.leftMargin: 1; anchors.rightMargin: 1
                radius: Math.max(0, root.radius - 1); color: Theme.shadow; opacity: Theme.shadowOpacities[3]
                    * (root.clearPlate ? 0.35 : 1) }
        } }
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
        // Material overlays Loader-built: material:false /
        // Reduce Transparency panels carried five invisible
        // gradient rects (and their Gradient objects) each.
        Loader { anchors.fill: parent
            active: root.material && !Theme.reduceTransparency
            sourceComponent: Item {
                // Vertical light falloff: bright at the top edge where
                // light enters the glass, settling to a faint shade at
                // the bottom. Reduce Transparency = flat opaque panel
                // (mac grammar): no sheen, no rims, firmer border.
                Rectangle { anchors.fill: parent; anchors.margins: 1
                    visible: !root.clearPlate
                    radius: Math.max(0, root.radius - 1)
                    gradient: Gradient {
                        GradientStop { position: 0.0
                            color: Theme.glassSheenTop }
                        GradientStop { position: 0.38; color: "transparent" }
                        GradientStop { position: 1.0
                            color: root.clearPlate
                                ? "transparent"
                                : Theme.glassShadeBottom }
                    } }
                // Diagonal sheen: light entering from the top-left.
                Rectangle { anchors.fill: parent; anchors.margins: 1
                    visible: !root.clearPlate
                    radius: Math.max(0, root.radius - 1)
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0
                            color: Theme.light ? Qt.rgba(1,1,1,0.14)
                                               : Qt.rgba(1,1,1,0.05) }
                        GradientStop { position: 0.45; color: "transparent" }
                        GradientStop { position: 1.0
                            color: root.clearPlate ? "transparent"
                                : Theme.light ? Qt.rgba(0,0,0,0.02)
                                              : Qt.rgba(0,0,0,0.07) }
                    } }
                // Inner glow ring: the glass thickness catching light just
                // inside the hairline, all four edges.
                Rectangle { anchors.fill: parent; anchors.margins: 1
                    visible: !root.clearPlate
                    radius: Math.max(0, root.radius - 1)
                    color: "transparent"
                    border.width: 1; border.color: Theme.innerGlow }
                // Specular top rim, fading out before the corners so it
                // reads as light on a curved edge, not a ruled line.
                Rectangle { anchors.top: parent.top; anchors.topMargin: 1
                    anchors.left: parent.left
                    anchors.leftMargin: Math.max(8, root.radius)
                    anchors.right: parent.right
                    anchors.rightMargin: Math.max(8, root.radius)
                    height: 1
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: "transparent" }
                        GradientStop { position: 0.18
                            color: root.clearPlate
                                ? Qt.rgba(1, 1, 1, Theme.light
                                          ? 0.60 : 0.45)
                                : Theme.specular }
                        GradientStop { position: 0.82
                            color: root.clearPlate
                                ? Qt.rgba(1, 1, 1, Theme.light
                                          ? 0.60 : 0.45)
                                : Theme.specular }
                        GradientStop { position: 1.0; color: "transparent" }
                    } }

                // Corner reflection (Pratik Dec 23 photo: Dock
                // flat clear, no reflection around corners):
                // specular arcs wrapping each corner + side
                // rims, clear plate only. Top corners catch
                // the light, bottom corners whisper -- never a
                // uniform chalk ring, never milky fill.
                Canvas { anchors.fill: parent
                    visible: root.clearPlate
                        && !Theme.reduceTransparency
                    onPaint: {
                        var ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        var r = Math.max(0, root.radius - 1)
                        var topA = Theme.light ? 0.65 : 0.50
                        var botA = Theme.light ? 0.35 : 0.28
                        ctx.lineWidth = 1.6
                        function arc(cx, cy, a0, a1, alpha) {
                            ctx.beginPath()
                            ctx.strokeStyle =
                                "rgba(255,255,255," + alpha + ")"
                            ctx.arc(cx, cy, r, a0, a1)
                            ctx.stroke()
                        }
                        arc(r + 1, r + 1, Math.PI, Math.PI * 1.5, topA)
                        arc(width - r - 1, r + 1,
                            Math.PI * 1.5, Math.PI * 2, topA)
                        arc(r + 1, height - r - 1,
                            Math.PI * 0.5, Math.PI, botA)
                        arc(width - r - 1, height - r - 1,
                            0, Math.PI * 0.5, botA)
                        // Side rims fading from top light down.
                        var g = ctx.createLinearGradient(0, 0, 0, height)
                        g.addColorStop(0, "rgba(255,255,255,"
                            + topA * 0.8 + ")")
                        g.addColorStop(0.5, "rgba(255,255,255,"
                            + botA * 0.6 + ")")
                        g.addColorStop(1, "rgba(255,255,255,"
                            + botA + ")")
                        ctx.strokeStyle = g
                        ctx.beginPath()
                        ctx.moveTo(1, r + 1)
                        ctx.lineTo(1, height - r - 1)
                        ctx.moveTo(width - 1, r + 1)
                        ctx.lineTo(width - 1, height - r - 1)
                        ctx.stroke()
                    }
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()
                    Component.onCompleted: requestPaint()
                }
                // Bottom rim shade: refracted edge darkening, same fade.
                Rectangle { anchors.bottom: parent.bottom
                    anchors.bottomMargin: 1
                    anchors.left: parent.left
                    anchors.leftMargin: Math.max(8, root.radius)
                    anchors.right: parent.right
                    anchors.rightMargin: Math.max(8, root.radius)
                    height: 1
                    gradient: Gradient {
                        orientation: Gradient.Horizontal
                        GradientStop { position: 0.0; color: "transparent" }
                        GradientStop { position: 0.18
                            color: root.clearPlate
                                ? Qt.rgba(0,0,0,0.08)
                                : Theme.rimBottom }
                        GradientStop { position: 0.82
                            color: root.clearPlate
                                ? Qt.rgba(0,0,0,0.08)
                                : Theme.rimBottom }
                        GradientStop { position: 1.0; color: "transparent" }
                    } }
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
}
