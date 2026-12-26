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
    // Batch652 F2/F4: painted-hidden pills (banner rest
    // batch862: disabled pill (e.g. Speak with empty text) --
    // faded, inert to click/keys/dwell/AT, no Tab stop.
    property bool enabled: true
    opacity: root.enabled ? 1.0 : 0.45
    // state) stay in the AT tree; inputEnabled gates only
    // pointer/keyboard so AT press still reaches them.
    property bool inputEnabled: true
    property int maxWidth: 0 // 0 = unbounded (F3 elide cap)
    property bool primary: false
    // batch747 F6: toggle-state pills expose state to AT.
    property bool checkable: false
    property bool checked: false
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
    // opaque accent fill (batch747 F7: primary suppresses
    // backdrop/glassPill -- refraction under opaque accent
    // is invisible; no piece shadow, Dec 24). In-card
    // primary pills (CC Done, Accessibility) stay flush.
    property bool onWallpaper: false
    property string backdropSurface: ""
    property bool glassPill: (root.floating || root.onWallpaper) && !root.primary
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
    // batch747 F5: pressed visual only while pointer inside.
    readonly property bool pressedVisual:
        root.enabled && area.pressed && area.containsMouse
    readonly property bool hoverVisual:
        root.enabled && (area.containsMouse || root.qaHover)
    width: root.maxWidth > 0
           ? Math.min(root.maxWidth, labelText.implicitWidth
                      + (root.floating && !root.compact ? 36
                         : root.compact && !root.floating ? 16 : 20))
           : labelText.implicitWidth
             + (root.floating && !root.compact ? 36
                : root.compact && !root.floating ? 16 : 20)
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
           ? (root.hoverVisual
                  ? Qt.lighter(Theme.accent, 1.12)
                  : Theme.accent)
         : root.floating
           ? (root.hoverVisual
                  ? Theme.ccGlassHover : Theme.ccGlass)
           : root.hoverVisual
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
    border.width: 1
    // Jelly press: squash Y, stretch X (volume-preserving).
    transform: Scale { origin.x: root.width / 2; origin.y: root.height / 2
        xScale: root.pressedVisual && !Theme.reduceMotion ? 1.0 + Theme.jellySquash : 1.0
        yScale: root.pressedVisual && !Theme.reduceMotion ? 1.0 - Theme.jellySquash : 1.0
        Behavior on xScale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springJelly
            damping: Theme.jellyDamping; epsilon: 0.002 } }
        Behavior on yScale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springJelly
            damping: Theme.jellyDamping; epsilon: 0.002 } } }
    Behavior on color { ColorAnimation { duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
    // No piece shadow (Pratik Dec 24): floating glass
    // sits shadowless on wallpaper (f-0053/f-0057).
    Accessible.role: Accessible.Button
    Accessible.name: root.accessibleName !== ""
                     ? root.accessibleName : root.label
    Accessible.description: root.accessibleDescription
    Accessible.focusable: root.enabled
    Accessible.checkable: root.checkable
    Accessible.checked: root.checked
    Accessible.onPressAction: { if (root.enabled) root.clicked() }
    // Full Keyboard Access / Keyboard navigation (Theme, live).
    activeFocusOnTab: Theme.keyboardNavigation && root.enabled
                      && root.inputEnabled
    // batch747 F4: Space arms on press, fires on release
    // (Esc cancels, mac grammar); Return/Enter fire on press.
    // Auto-repeat and Ctrl/Cmd/Alt modifiers never activate.
    property bool spaceArmed: false
    function keyGuard(event) {
        return root.enabled && root.inputEnabled && !event.isAutoRepeat
            && !(event.modifiers & (Qt.ControlModifier
                 | Qt.MetaModifier | Qt.AltModifier)) }
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Space && root.keyGuard(event)) {
            root.spaceArmed = true; root.dwellCancel()
            event.accepted = true } }
    Keys.onReleased: event => {
        if (event.key === Qt.Key_Space && root.spaceArmed) {
            root.spaceArmed = false
            if (root.enabled) root.clicked()
            event.accepted = true } }
    Keys.onEscapePressed: event => {
        if (root.spaceArmed) { root.spaceArmed = false
            event.accepted = true } }
    Keys.onReturnPressed: event => {
        if (root.keyGuard(event)) { root.dwellCancel(); root.clicked() } }
    Keys.onEnterPressed: event => { // keypad Enter
        if (root.keyGuard(event)) { root.dwellCancel(); root.clicked() } }
    onActiveFocusChanged: if (!activeFocus) root.spaceArmed = false
    onEnabledChanged: if (!enabled) { root.spaceArmed = false
                                      root.dwellCancel() }
    // Dwell control (Theme, live): resting the pointer here clicks
    // after a pause; moving restarts it, leaving cancels, once per
    // entry. Same pattern as ToggleTile/Dock.
    property real dwellProgress: 0
    property bool dwellDone: false
    property bool dwellSuppressClick: false
    property real dwellX: 0
    property real dwellY: 0
    property real dwellGX: 0
    property real dwellGY: 0
    NumberAnimation { id: dwellAnim; target: root
        property: "dwellProgress"; from: 0; to: 1; duration: Theme.dwellMs
        onFinished: { root.dwellDone = true
            if (Theme.dwellControl && root.enabled) {
                // batch747 F3: release after dwell must not re-fire.
                if (area.pressed) root.dwellSuppressClick = true
                root.clicked() } } }
    function dwellStart(x, y) {
        root.dwellX = x; root.dwellY = y
        var g = root.mapToItem(null, x, y)
        root.dwellGX = g.x; root.dwellGY = g.y
        if (Theme.dwellControl && root.enabled && !root.dwellDone)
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
    // batch747 F7/F8: primary (opaque accent) and compact
    // pills carry no backdrop canvas -- veil+edge only
    // (root colour is the veil; many compact pills shared
    // one panel surface at per-pill blur cost).
    Loader { anchors.fill: parent
        active: root.visible && root.floating && !root.primary
                && !root.compact
                && root.backdropSurface !== ""
                && !Theme.reduceTransparency
        sourceComponent: GlassBackdrop { anchors.fill: parent
            surface: root.backdropSurface
            anchorKind: LayoutMirroring.enabled ? "top-left" : "top-right"
            radius: root.radius
            blurSigma: Theme.ccBlurSigma; bezel: Theme.ccBezel
            rimShift: Theme.ccRimShift
            rimExponent: Theme.ccRimCurve
            rimSharp: Theme.ccRimSharp; smoothBlur: true
            saturation: Theme.ccSaturation } }
    Rectangle { anchors.fill: parent; radius: root.radius
        visible: root.visible && root.floating && !root.primary
                 && !root.compact
                 && root.backdropSurface !== ""
                 && !Theme.reduceTransparency
        color: root.color }
    GlassEdge { anchors.fill: parent; radius: root.radius }
    // Pressed shade: colour feedback, not scale alone.
    // Loader-built: every pill carried the invisible rect.
    Loader { anchors.fill: parent; active: root.pressedVisual
        sourceComponent: Rectangle {
            radius: root.radius; color: Theme.pressedShade } }
    Text { id: labelText; anchors.centerIn: parent
           textFormat: Text.PlainText; text: root.label
           width: Math.min(implicitWidth, root.width - 16)
           elide: Text.ElideRight; horizontalAlignment: Text.AlignHCenter
           Accessible.ignored: true // name lives on the pill
           // Batch65: floating pill sits on wallpaper under a
           // translucent ccGlass veil -- its white label washed
           // pale Dark over lavender (CC detail Settings pill,
           // same-wallpaper harness) while the haloed Edit
           // Controls label beside it stayed crisp. Batch43
           // recipe, floating only: Dark Outline black 0.65,
           // Light Raised white halo. Primary (accent fill) and
           // in-card pills carry their own contrast: no halo.
           opacity: root.enabled ? 1 : Theme.menuDisabledOpacity
           Behavior on color { ColorAnimation {
               duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
           style: (root.floating && !root.primary) || root.onWallpaper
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
            x: LayoutMirroring.enabled ? parent.width - 10 - width : 10
            y: parent.height - 4
            width: (parent.width - 20) * root.dwellProgress } } }
    // batch747 F1: focus ring topmost, above backdrop/veil/
    // edge (root border was buried under them on floating).
    Rectangle { id: focusRingRect; anchors.fill: parent
        radius: root.radius; color: "transparent"
        visible: root.enabled && (root.activeFocus || root.qaFocus || root.spaceArmed)
        border.width: 2; border.color: Theme.focusRing }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
                enabled: root.inputEnabled && root.enabled
                onEntered: root.dwellStart(mouseX, mouseY)
                onExited: root.dwellCancel()
                onPressed: { root.dwellCancel()
                    if (Theme.keyboardNavigation)
                        root.forceActiveFocus() }
                onWheel: wheel => { root.dwellCancel()
                    wheel.accepted = false }
                onPositionChanged: mouse => {
                    // batch747 F3: panel scroll moves pill under
                    // stationary pointer (global pos unchanged,
                    // local changed) -- cancel, never restart.
                    var g = root.mapToItem(null, mouse.x, mouse.y)
                    if (Math.abs(g.x - root.dwellGX) <= 1
                            && Math.abs(g.y - root.dwellGY) <= 1
                            && (Math.abs(mouse.x - root.dwellX) > 8
                                || Math.abs(mouse.y - root.dwellY) > 8))
                        root.dwellCancel()
                    else if (Math.abs(mouse.x - root.dwellX) > 8
                            || Math.abs(mouse.y - root.dwellY) > 8)
                        root.dwellStart(mouse.x, mouse.y) }
                onClicked: {
                    if (root.dwellSuppressClick) {
                        root.dwellSuppressClick = false; return }
                    if (root.enabled) root.clicked() } }
}
