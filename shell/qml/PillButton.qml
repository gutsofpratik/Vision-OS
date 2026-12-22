import QtQuick
import GlassShell
// Small glass pill action (notification/widget cards). Blue = primary.
Rectangle {
    id: root
    property string label: ""
    // Contextual Accessible name when the visible label repeats
    // (Clear / Remove / Dismiss per row): a screen-reader user
    // tabbing pills must hear which row the pill acts on.
    // Empty keeps the label as the name.
    property string accessibleName: ""
    property string accessibleDescription: ""
    property bool primary: false
    // Floating pill (Edit Widgets / Clear all footer): sits
    // directly on the wallpaper, no plate under it, so the
    // in-card Theme.off one-step wash + muted-size label read
    // white-on-pale in Dark over a light wallpaper band
    // (batch37 same-wallpaper proof: Edit Widgets near-
    // invisible). Floating takes the CC Edit Controls recipe
    // instead: ccGlass veil over its own blurred backdrop,
    // ccInk DemiBold label, 30h pill, glassPill so the KWin
    // refraction rect walk includes it. backdropSurface is
    // the glass-rects stem of the owning panel.
    property bool floating: false
    // Compact floating (NC group Clear): same floating
    // material at the in-list 24h size -- the 30h footer
    // pill would swell every group header row and outshout
    // the group label it sits beside (mac Clear is small).
    property bool compact: false
    // On-wallpaper header pill (NC Focus On, batch90): sits
    // directly on the wallpaper over the transparent NC
    // panel like a floating pill, but it is primary accent
    // at the compact 24h header size -- floating would
    // swell it to 30h and add a ccGlass backdrop under an
    // opaque accent fill. It still casts the floating
    // piece shadow (below); in-card primary pills (CC Done,
    // Accessibility) leave this off and stay flush.
    property bool onWallpaper: false
    property string backdropSurface: ""
    property bool glassPill: root.floating
    // QA only (batch70): qa/pill-state=hover|focus renders
    // that state so the proof harness can judge the in-card
    // hover wash / focus ring over a pale band
    // (GLASS_QA_PILL_STATE, runner stub); the pref is never
    // set live, inert like qa/banner-hover.
    readonly property string qaPillState:
        ShellPrefs.getString("qa/pill-state", "")
    readonly property bool qaHover: root.qaPillState === "hover"
    readonly property bool qaFocus: root.qaPillState === "focus"
    signal clicked()
    width: labelText.implicitWidth
           + (root.floating && !root.compact ? 36 : 20)
    height: root.floating && !root.compact ? 30 : 24
    radius: height / 2
    // Batch71: primary was the one pill with no hover
    // feedback at all -- accent fill identical rest/hover
    // (CC Add Done crops byte-identical dark+light,
    // same-wallpaper harness) while in-card/floating pills
    // lift and pressed shades. Hover lightens the accent
    // (installer primary-pill recipe, Qt.lighter 1.12);
    // pressed shade overlay + white label untouched.
    color: root.primary
           ? (area.containsMouse || root.qaHover
                  ? Qt.lighter(Theme.accent, 1.12)
                  : Theme.accent)
         : root.floating
           ? (area.containsMouse || root.qaHover
                  ? Theme.ccGlassHover : Theme.ccGlass)
           : area.containsMouse || root.qaHover
                 // Batch70: in-card resting fill is Theme.off
                 // (Dark white 0.20), but Theme.cardHover is
                 // the card step (Dark white 0.13) -- hovering
                 // an in-card pill DIMMED it in Dark (Reply
                 // pill mean 112 -> 104 same-wallpaper
                 // harness) while Light lifted. Dark hover
                 // steps up from off instead (+0.06, the
                 // card->cardHover step); Light keeps
                 // cardHover, floating/primary untouched.
                 ? (Theme.light ? Theme.cardHover
                                : Qt.rgba(1, 1, 1, 0.26))
                 : Theme.off
    border.color: root.activeFocus || root.qaFocus
                  ? Theme.focusRing : Theme.hairline
    border.width: root.activeFocus || root.qaFocus ? 1 : 1
    // Jelly press: squash Y, stretch X (volume-preserving).
    transform: Scale { origin.x: root.width / 2; origin.y: root.height / 2
        xScale: area.pressed && !Theme.reduceMotion ? 1.0 + Theme.jellySquash : 1.0
        yScale: area.pressed && !Theme.reduceMotion ? 1.0 - Theme.jellySquash : 1.0
        Behavior on xScale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springJelly
            damping: Theme.jellyDamping; epsilon: 0.002 } }
        Behavior on yScale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springJelly
            damping: Theme.jellyDamping; epsilon: 0.002 } } }
    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
    // Batch88: a floating pill sits directly on the wallpaper
    // (NC Clear / Edit Widgets / Clear all, widgets Edit/Add)
    // but cast no shadow -- hairline only, flat pasted-on in
    // both modes, while the video's floating Edit Controls
    // pill (f-0090) casts a soft underside shadow like every
    // other floating piece. Theme.pieceShadow is the token
    // for exactly this (banners/NC/widget cards/CC pieces
    // wired theirs in batches85-87; the shared floating pill
    // was the deferred remainder). Three layers clipped to
    // the strip below the pill edge (batch85 recipe), so the
    // translucent ccGlass interior is never greyed by its
    // own shadow. Floating only, Loader-built: in-card pills
    // (notification actions, Accessibility) stay flush on
    // their card and carry no shadow items at all.
    // Batch90: the NC Focus On pill floated hairline-only
    // on the wallpaper, flat pasted-on in both modes, while
    // the video's floating pieces (f-0090 Edit Controls)
    // and the NC cards below it cast a soft underside
    // shadow. Theme.pieceShadow is the token for exactly
    // this. Three layers clipped to the strip below the
    // pill edge (batch85-89 recipe, compact insets for the
    // 24h header pill), so the accent interior is never
    // greyed by its own shadow. onWallpaper only,
    // Loader-built: floating pills get theirs from the
    // floating recipe and in-card pills carry no shadow
    // items at all.
    Loader { z: -1; active: root.floating || root.onWallpaper
        anchors.left: parent.left; anchors.right: parent.right
        anchors.top: parent.bottom
        height: Theme.pieceShadowOffsetY + 4
        sourceComponent: Item { anchors.fill: parent; clip: true
            Repeater { model: Theme.pieceShadowOpacities
                Rectangle { required property var modelData
                            required property int index
                    readonly property int _inset: (root.onWallpaper
                        ? [8, 5, 2] : [10, 6, 2])[index]
                    x: _inset; width: parent.width - _inset * 2
                    height: root.height
                    y: -root.height + [6, 4, 2][index]
                    radius: Math.max(0, root.radius - _inset)
                    color: Theme.pieceShadow; opacity: modelData } } } }
    Accessible.role: Accessible.Button
    Accessible.name: root.accessibleName !== ""
                     ? root.accessibleName : root.label
    Accessible.description: root.accessibleDescription
    Accessible.onPressAction: root.clicked()
    // Full Keyboard Access / Keyboard navigation (Theme, live).
    activeFocusOnTab: Theme.keyboardNavigation
    Keys.onSpacePressed: root.clicked()
    Keys.onReturnPressed: root.clicked()
    Keys.onEnterPressed: root.clicked() // keypad Enter
    // Dwell control (Theme, live): resting the pointer here clicks
    // after a pause; moving restarts it, leaving cancels, once per
    // entry. Same pattern as ToggleTile/Dock.
    property real dwellProgress: 0
    property bool dwellDone: false
    property real dwellX: 0
    property real dwellY: 0
    NumberAnimation { id: dwellAnim; target: root
        property: "dwellProgress"; from: 0; to: 1; duration: Theme.dwellMs
        onFinished: { root.dwellDone = true
            if (Theme.dwellControl) root.clicked() } }
    function dwellStart(x, y) {
        root.dwellX = x; root.dwellY = y
        if (Theme.dwellControl && !root.dwellDone)
            dwellAnim.restart()
    }
    function dwellCancel() {
        dwellAnim.stop(); root.dwellProgress = 0
        root.dwellDone = false
    }
    // Floating backdrop + veil counted once over it (the
    // pill's own colour sits under the opaque backdrop
    // canvas, CcGlass recipe): blurred wallpaper inside the
    // pill, ccGlass wash over it, never a flat slab.
    // Loader-built: in-card pills carry no backdrop, and a
    // hidden floating pill (Clear all at count 0) must not
    // paint one either (drawImage index error, batch37).
    Loader { anchors.fill: parent
        active: root.visible && root.floating
                && root.backdropSurface !== ""
                && !Theme.softwareGlass
                && !Theme.reduceTransparency
        sourceComponent: GlassBackdrop { anchors.fill: parent
            surface: root.backdropSurface
            anchorKind: "top-right"
            radius: root.radius
            blurSigma: Theme.ccBlurSigma; bezel: Theme.ccBezel
            rimShift: Theme.ccRimShift
            rimExponent: Theme.ccRimCurve
            rimSharp: Theme.ccRimSharp; smoothBlur: true
            saturation: Theme.ccSaturation } }
    Rectangle { anchors.fill: parent; radius: root.radius
        visible: root.visible && root.floating
                 && root.backdropSurface !== ""
                 && !Theme.reduceTransparency
        color: root.color }
    GlassEdge { anchors.fill: parent; radius: root.radius }
    // Pressed shade: colour feedback, not scale alone.
    // Loader-built: every pill carried the invisible rect.
    Loader { anchors.fill: parent; active: area.pressed
        sourceComponent: Rectangle {
            radius: root.radius; color: Theme.pressedShade } }
    Text { id: labelText; anchors.centerIn: parent; text: root.label
           Accessible.ignored: true // name lives on the pill
           // Batch65: floating pill sits on wallpaper under a
           // translucent ccGlass veil -- its white label washed
           // pale Dark over lavender (CC detail Settings pill,
           // same-wallpaper harness) while the haloed Edit
           // Controls label beside it stayed crisp. Batch43
           // recipe, floating only: Dark Outline black 0.65,
           // Light Raised white halo. Primary (accent fill) and
           // in-card pills carry their own contrast: no halo.
           style: root.floating && !root.primary
                  ? (Theme.light ? Text.Raised : Text.Outline)
                  : Text.Normal
           styleColor: Theme.light ? Theme.menuTextHalo
                                   : Qt.rgba(0, 0, 0, 0.65)
           color: root.primary ? "white"
                  : root.floating ? Theme.ccInk : Theme.text
           font.family: Theme.font
           font.pixelSize: root.floating && !root.compact
                            ? 13 : Theme.subhead
           font.weight: root.primary ? Font.Bold
                        : root.floating ? Font.DemiBold
                                        : Font.Normal }
    // Dwell bar Loader-built on the resting pill only: its
    // width binding re-evaluated on every pill resize.
    Loader { anchors.fill: parent
        active: root.dwellProgress > 0 && !root.dwellDone
        sourceComponent: Item { Rectangle { height: 2; radius: 1
            color: root.primary ? "white" : Theme.accent
            x: 10; y: parent.height - 4
            width: (parent.width - 20) * root.dwellProgress } } }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
                onEntered: root.dwellStart(mouseX, mouseY)
                onExited: root.dwellCancel()
                onPositionChanged: mouse => {
                    if (Math.abs(mouse.x - root.dwellX) > 8
                            || Math.abs(mouse.y - root.dwellY) > 8)
                        root.dwellStart(mouse.x, mouse.y) }
                onClicked: root.clicked() }
}
