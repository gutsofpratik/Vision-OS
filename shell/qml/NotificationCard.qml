// NO pragma ComponentBehavior: Bound here (GlassWindow/GlassIcon
// trap, glass-ui bdc695f): on Qt 6.4 a Loader cannot instantiate
// ANY bound sourceComponent -- "Cannot instantiate bound
// component outside its creation context", item stays null.
// Under Bound the card material overlays (sheen/shade
// gradients, inner glow, specular/rim lines) silently
// never existed. Unbound, Loader captures of id.*
// work and delegates' required modelData/index still bind.
// Accesses stay id-qualified; the captures are what qmllint
// calls unqualified without Bound, so silence only that check.
// qmllint disable unqualified
import QtQuick
import GlassShell
import GlassUI as GlassUI
// One notification, shared by the centre list and banner toasts.
// Original glass card: translucent fill, hairline border, blue primary.
// Settings > Accessibility > Captions > Caption style (Theme,
// shared a11y/*, live) restyles these cards -- the banners are
// the shell's caption surface for spoken announcements:
// Large text enlarges summary/body, Classic is the solid black
// caption plate with white text, Transparent drops the backing.
Rectangle {
    id: root
    property var item: ({})
    // Apps.count dependency: resolveIconName has no notify;
    // without it a card created pre-scan froze iconPath="".
    readonly property string iconPath: {
        var scanTick = Apps.count
        return item && item.icon
            ? Apps.resolveIconName(item.icon) : "" }
    property bool bannerMode: false
    signal cardClicked()
    signal actionClicked(string key)
    signal dismissClicked()
    signal snoozeClicked()
    signal closeClicked()
    signal optionsClicked() // banner Options pill -> centre (F3)
    signal hoverHeldChanged(bool held) // F1 expiry hold
    // Batch652: hovered for BannerToasts hold wiring.
    readonly property bool hovered: cardHover.hovered
    readonly property bool rtl: Qt.application.layoutDirection
                                === Qt.RightToLeft
    LayoutMirroring.enabled: root.rtl
    LayoutMirroring.childrenInherit: true
    // F7: one activation per banner identity.
    property bool _activated: false
    property var _seenItemId: null
    onItemChanged: if (root.item && root.item.id !== root._seenItemId) {
                       root._seenItemId = root.item.id
                       root._activated = false }
    function activate() {
        if (root.bannerMode && root._activated) return
        root._activated = true
        root.cardClicked()
    }
    function fireAction(key) {
        if (root.bannerMode && root._activated) return
        root._activated = true
        root.actionClicked(key)
    }
    // F3/F4: banner shows at most 2 action pills + Options;
    // the row height is reserved so hover never shoves the
    // stack (pills fade in place, mac grammar).
    readonly property var bannerActions:
        (root.item.actions || []).filter(
            function(a) { return a.key !== "default" })
    readonly property var visibleActions: root.bannerMode
        ? root.bannerActions.slice(0, 2) : (root.item.actions || [])
    readonly property bool actionsShown: cardHover.hovered
        || root.activeFocus || root.qaBannerHover
        || root.contextActions || root.pillFocusCount > 0
    readonly property bool reserveActionRow: root.bannerMode
        && root.bannerActions.length > 0
    property real dragX: 0 // F6 swipe-to-dismiss offset
    property int staggerIndex: -1
    // Batch672 F10: right-click in the centre reveals the
    // existing Snooze/Dismiss/action pills (mac per-
    // notification options); no invented actions.
    property bool contextActions: false
    property real entered: staggerIndex >= 0 ? 0 : 1
    opacity: entered
    transform: [ Translate { x: root.dragX },
                 Translate { y: (1 - root.entered) * 10 },
                 Translate { y: cardHover.hovered && !root.bannerMode
                                ? -1 : 0
                     Behavior on y { enabled: !Theme.reduceMotion
                         SpringAnimation { spring: Theme.springSnap
                         damping: Theme.springDamping; epsilon: 0.05 } } } ]
    SequentialAnimation {
        PauseAnimation { duration: root.staggerIndex >= 0
                                   && !Theme.reduceMotion
                                   ? Math.min(root.staggerIndex, 8) * 20 : 0 }
        NumberAnimation { target: root; property: "entered"
            from: root.staggerIndex >= 0 ? 0 : 1; to: 1
            duration: Theme.reduceMotion ? 0 : 220
            easing.type: Easing.OutQuint }
        running: root.staggerIndex >= 0 }
    HoverHandler { id: cardHover
        onHoveredChanged: if (root.bannerMode)
                              root.hoverHeldChanged(hovered) }
    // QA only (batch68/69): qa/banner-hover renders the
    // hover state (banner close badge + action pills; NC
    // snooze/dismiss pills) so the proof harness can judge
    // it over a pale wallpaper band (GLASS_QA_BANNER_HOVER,
    // runner stub); the pref is never set live, inert like
    // qa/cc-view.
    readonly property bool qaBannerHover:
        ShellPrefs.getString("qa/banner-hover", "") === "1"
    // Batch917 (Testing913): input/AT/focus gated until the
    // stagger entry is actually visible; RTL remainder (652
    // carries LayoutMirroring base -- hand-merge, dedupe rtl).
    readonly property bool inputReady: root.entered > 0.9
    readonly property bool hasActionPills: !root.bannerMode
        || (root.item.actions || []).some(
            function(a) { return a.key !== "default" })
    property int pillFocusCount: 0
    readonly property bool centreOpen: ShellState.notificationsOpen
    onCentreOpenChanged: if (!root.bannerMode) root.dwellCancel()
    onVisibleChanged: if (root.bannerMode && !visible)
                          root.dwellCancel()
    readonly property bool captionClassic:
        Theme.captionStyle === "Classic"
    readonly property bool captionLarge:
        Theme.captionStyle === "Large text"
    readonly property color ink: root.captionClassic
        ? Theme.accentInk : Theme.text
    // Batch56: card sits on glassStrong (double veil with the
    // inner rect) floating in the transparent NC column /
    // banner stack over arbitrary wallpaper, but time/body
    // muted lines sat unhaloed at white 0.72 -- washed
    // grey-on-pale over the lavender band at the card's right
    // edge in Dark beside the haloed NC date/group lines and
    // mini-card labels (batch38/41/55, same study wallpaper;
    // Light clean; Dock-context header/disabled and View
    // Options panel scouted legible at their fixed positions,
    // not duplicated). Same float recipe: muted ink white
    // 0.88 (Increase Contrast / Light keep Theme.muted,
    // Classic caption plate keeps its 0.75) + Text.Outline
    // black 0.8 halo + DemiBold muted lines in Dark only;
    // summary halo only (ink/bold kept); Light dark ink +
    // Raised white halo + regular. No scrim/slab/invented
    // options, Clear/Tinted veil untouched.
    readonly property color inkMuted: root.captionClassic
        ? Qt.rgba(1, 1, 1, 0.75)
        : Theme.increaseContrast || Theme.light
          ? Theme.muted : Qt.rgba(1, 1, 1, 0.88)
    readonly property int inkTextStyle: Theme.light
        && !root.captionClassic ? Text.Raised : Text.Outline
    readonly property color inkHalo: Theme.light
        && !root.captionClassic ? Theme.menuTextHalo
                                : Qt.rgba(0, 0, 0, 0.8)
    readonly property int inkMutedWeight: Theme.light
        || root.captionClassic ? Font.Normal : Font.DemiBold
    // Batch68: the banner hover close badge is the card's
    // one unhaloed glyph -- 11px x on a single glassStrong
    // disc half outside the card over arbitrary wallpaper
    // (the bell is 20px on the off plate inside the double
    // veil, defined both modes, untouched). Same float
    // recipe as the text above, keyed to Theme.light only:
    // badge disc/ink follow Theme, not the Classic caption
    // plate, so inkHalo's Classic arm would put a black
    // halo under the dark Light x.
    readonly property color badgeHalo: Theme.light
        ? Theme.menuTextHalo : Qt.rgba(0, 0, 0, 0.8)
    radius: 18 // mac NC card corner, Clear glass (22 read stadium)
    // Banners float over arbitrary wallpaper: own glass backing
    // (Classic/Transparent caption styles override it above).
    color: root.captionClassic ? Qt.rgba(0, 0, 0, 0.92)
         : Theme.captionStyle === "Transparent background"
           ? "transparent" : Theme.glassStrong
    // Keyboard route to the card's own click (the default
    // action): Tab-focusable in the centre while Keyboard
    // navigation is on, Space/Return/keypad-Enter activates.
    // Banners never take Tab focus (their surface takes no
    // keyboard), but the Accessible press still works there.
    // The description only promises opening the app when a
    // default action really exists.
    readonly property bool hasDefaultAction:
        (root.item.actions || []).some(
            function(a) { return a.key === "default" })
    // Batch917 F2/F3: banner takes keyboard focus too (reveals
    // pills, Esc closes); NC card with no default action is
    // not a dead Button (banner click still opens centre).
    readonly property bool activatable: root.bannerMode
                                       || root.hasDefaultAction
    activeFocusOnTab: Theme.keyboardNavigation && root.inputReady
    Accessible.ignored: !root.inputReady
    Accessible.role: root.activatable ? Accessible.Button
                                      : Accessible.StaticText
    Accessible.name: (root.item.urgency >= 2
                          ? "Critical notification. " : "")
        + (root.item.app ? root.item.app + ": " : "")
        + (root.item.summary || "Notification")
    Accessible.description:
        ((root.item.time ? root.item.time + ". " : "")
         + (root.item.body || "")
         + (root.hasDefaultAction
                ? ((root.item.body ? ". " : "")
                   + "Opens the app.") : ""))
    Accessible.onPressAction: if (root.activatable && root.inputReady) root.activate()
    // Guard on activeFocus: the action pills inside handle
    // Space/Return without accepting the event, so it reaches
    // here too -- a focused pill must not also fire the card.
    Keys.onSpacePressed: event => {
        if (root.activeFocus && root.activatable) {
            root.activate(); event.accepted = true } }
    Keys.onReturnPressed: event => {
        if (root.activeFocus && root.activatable) {
            root.activate(); event.accepted = true } }
    Keys.onEnterPressed: event => { // keypad Enter
        if (root.activeFocus && root.activatable) {
            root.activate(); event.accepted = true } }
    border.color: root.activeFocus
        ? (root.captionClassic ? Theme.accentInk : Theme.focusRing)
        : Theme.hairline
    border.width: root.activeFocus ? 2 : 1
    Keys.onEscapePressed: event => {
        if (root.bannerMode && root.activeFocus) {
            root.closeClicked(); event.accepted = true } }
    // Batch85: banner/NC cards float over arbitrary wallpaper
    // in the transparent right column, but cast no shadow --
    // hairline-only, flat pasted-on in both modes (video
    // f-0551/f-0714 banners cast a soft underside shadow;
    // Theme.pieceShadow tokens exist for exactly these pieces
    // and were wired nowhere). Three pieceShadow layers
    // clipped to the strip below the card edge (batch82/83
    // recipe), so the translucent glassStrong interior is
    // never greyed by its own shadow. Transparent caption
    // style has no backing plate, so it casts nothing.
    Item { z: -1; clip: true
        anchors.left: parent.left; anchors.right: parent.right
        anchors.top: parent.bottom
        height: Theme.pieceShadowOffsetY + 4
        visible: Theme.captionStyle !== "Transparent background"
        Repeater { model: Theme.pieceShadowOpacities
            Rectangle { required property var modelData
                        required property int index
                readonly property int _inset: [10, 6, 2][index]
                x: _inset; width: parent.width - _inset * 2
                height: root.height
                y: -root.height + [6, 4, 2][index]
                radius: Math.max(0, root.radius - _inset)
                color: Theme.pieceShadow; opacity: modelData } } }
    property string backdropSurface: "notifications"
    // No per-card backdrop Canvas on VM (NC plate carries
    // the glass; banner cards keep veil+edge there).
    Loader { anchors.fill: parent
        active: !root.captionClassic
                && Theme.captionStyle !== "Transparent background"
                && !Theme.reduceTransparency
        sourceComponent: GlassBackdrop { anchors.fill: parent
            surface: root.backdropSurface
            anchorKind: "top-right"; radius: root.radius } }
    Rectangle { anchors.fill: parent; radius: root.radius
        visible: !root.captionClassic
                 && Theme.captionStyle !== "Transparent background"
                 && !Theme.reduceTransparency
        // Batch917 F8: single veil -- root glassStrong only;
        // stacking this second fill made Clear read milky.
        color: "transparent" }
    // Liquid Glass card material (same tokens as GlassPanel):
    // top light falloff, inner glow, fading specular/bottom rims.
    // Classic/Transparent caption styles and Reduce Transparency
    // stay flat by design.
    // Material overlays Loader-built: Classic/Transparent/
    // Reduce Transparency cards carried four invisible
    // gradient rects each, and the centre list builds many.
    Loader { anchors.fill: parent
        active: !root.captionClassic
                && Theme.captionStyle !== "Transparent background"
                && !Theme.reduceTransparency
        sourceComponent: Item {
            Rectangle { anchors.fill: parent; anchors.margins: 1
                radius: Math.max(0, root.radius - 1)
                gradient: Gradient {
                    GradientStop { position: 0.0
                        color: Theme.glassSheenTop }
                    GradientStop { position: 0.4; color: "transparent" }
                    GradientStop { position: 1.0
                        color: Theme.glassShadeBottom }
                } }
            Rectangle { anchors.fill: parent; anchors.margins: 1
                radius: Math.max(0, root.radius - 1)
                color: "transparent"
                border.width: 1; border.color: Theme.innerGlow }
            Rectangle { anchors.top: parent.top; anchors.topMargin: 1
                anchors.left: parent.left; anchors.leftMargin: root.radius
                anchors.right: parent.right; anchors.rightMargin: root.radius
                height: 1
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "transparent" }
                    GradientStop { position: 0.18; color: Theme.specular }
                    GradientStop { position: 0.82; color: Theme.specular }
                    GradientStop { position: 1.0; color: "transparent" }
                } }
            Rectangle { anchors.bottom: parent.bottom; anchors.bottomMargin: 1
                anchors.left: parent.left; anchors.leftMargin: root.radius
                anchors.right: parent.right; anchors.rightMargin: root.radius
                height: 1
                gradient: Gradient {
                    orientation: Gradient.Horizontal
                    GradientStop { position: 0.0; color: "transparent" }
                    GradientStop { position: 0.18; color: Theme.rimBottom }
                    GradientStop { position: 0.82; color: Theme.rimBottom }
                    GradientStop { position: 1.0; color: "transparent" }
                } }
        } }
    implicitHeight: content.implicitHeight + (root.bannerMode ? 20 : 24)
    // Dwell control (Theme, live): the pills dwell, the card body
    // did not. Resting 1.2 s runs the same cardClicked() as
    // click/Space/Accessible press (default action, or centre
    // for a banner without one). Moving >8px restarts, leaving
    // cancels, once per entry. Guards: never while locked, and
    // a centre card never fires after the centre closed (hiding
    // may not deliver onExited); an expired banner's delegate is
    // destroyed, which stops its animation with it.
    property real dwellProgress: 0
    property bool dwellDone: false
    property real dwellX: 0
    property real dwellY: 0
    NumberAnimation { id: cardDwellAnim; target: root
        property: "dwellProgress"; from: 0; to: 1; duration: Theme.dwellMs
        onFinished: { root.dwellDone = true
            if (Theme.dwellControl && root.activatable
                    && root.inputReady && !ShellState.locked
                    && (root.bannerMode
                        || ShellState.notificationsOpen))
                root.activate() } }
    function dwellStart(x, y) {
        root.dwellX = x; root.dwellY = y
        if (Theme.dwellControl && root.activatable
                && root.inputReady && !root.dwellDone)
            cardDwellAnim.restart()
    }
    function dwellCancel() {
        cardDwellAnim.stop(); root.dwellProgress = 0
        root.dwellDone = false
    }
    // Dwell pause filling along the card foot (white on the
    // Classic caption plate, like the focus ring).
    Rectangle { height: 2; radius: 1; z: 1
        color: root.captionClassic ? Theme.accentInk : Theme.accent
        anchors.bottom: parent.bottom; anchors.bottomMargin: 5
        width: (parent.width - 28) * root.dwellProgress
        x: root.rtl ? parent.width - 14 - width : 14
        visible: root.dwellProgress > 0 && !root.dwellDone }
    // F12 pressed shade on the card body (pills already had
    // it); RM keeps the shade, drops only motion elsewhere.
    Rectangle { anchors.fill: parent; radius: root.radius; z: 1
        color: Theme.pressedShade
        visible: cardArea.pressed && cardArea.pressedButtons
                 === Qt.LeftButton }
    MouseArea { id: cardArea; anchors.fill: parent; hoverEnabled: true
                enabled: root.inputReady
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                 | Qt.MiddleButton
                onEntered: root.dwellStart(mouseX, mouseY)
                onExited: root.dwellCancel()
                onPressed: mouse => {
                    if (root.bannerMode)
                        root.hoverHeldChanged(true) }
                onReleased: mouse => {
                    if (root.bannerMode && !cardHover.hovered)
                        root.hoverHeldChanged(false) }
                onPositionChanged: mouse => {
                    if (Math.abs(mouse.x - root.dwellX) > 8
                            || Math.abs(mouse.y - root.dwellY) > 8)
                        root.dwellStart(mouse.x, mouse.y) }
                onClicked: mouse => {
                    if (mouse.button === Qt.RightButton) {
                        if (!root.bannerMode)
                            root.contextActions = !root.contextActions
                        else {
                            var pt = root.mapToItem(null, mouse.x,
                                                    mouse.y)
                            bannerMenu.openAt(pt.x, pt.y)
                        }
                    } else if (mouse.button === Qt.MiddleButton) {
                        if (root.bannerMode) root.closeClicked()
                    } else if (Math.abs(root.dragX) < 4 && root.activatable) {
                        root.activate()
                    } } }
    // F6 swipe/drag to dismiss (toward the trailing edge;
    // mirrored in RTL), spring back under the threshold.
    DragHandler { id: dragDismiss; target: null
        enabled: root.bannerMode
        xAxis.enabled: true; yAxis.enabled: false
        onActiveChanged: {
            if (!active) {
                var away = root.rtl ? -root.dragX : root.dragX
                if (away > 72) root.closeClicked()
                root.dragX = 0
            } }
        onTranslationChanged: {
            var t = translation.x
            root.dragX = root.rtl ? Math.min(0, t)
                                  : Math.max(0, t) } }
    Behavior on dragX { enabled: !dragDismiss.active
                                   && !Theme.reduceMotion
        NumberAnimation { duration: Theme.popOutMs
                          easing.type: Easing.OutQuint } }
    // F6 horizontal wheel over the banner dismisses it;
    // vertical wheel is left alone (nothing to scroll).
    WheelHandler { enabled: root.bannerMode
        acceptedDevices: PointerDevice.Mouse
                         | PointerDevice.TouchPad
        onWheel: event => {
            if (Math.abs(event.angleDelta.x) >= 40)
                root.closeClicked()
            else
                event.accepted = false } }
    // F6 right-click Options (mac grammar: the banner's
    // actions, then Snooze / Close; nothing invented).
    GlassUI.GlassContextMenu { id: bannerMenu
        model: {
            var rows = []
            var acts = root.bannerActions
            for (var i = 0; i < acts.length; ++i)
                rows.push({ label: acts[i].label,
                            id: "action:" + acts[i].key })
            if (rows.length > 0) rows.push({ separator: true })
            rows.push({ label: "Snooze 15m", id: "snooze" })
            rows.push({ label: "Close", id: "close" })
            return rows }
        onTriggered: (index, id) => {
            if (id === "close") root.closeClicked()
            else if (id === "snooze") root.snoozeClicked()
            else if (id.indexOf("action:") === 0)
                root.fireAction(id.substring(7)) } }
    // Banner close: hover-only × badge overlapping the corner
    // (mac grammar), never a resting Close pill. Batch113: it
    // popped in/out in one frame on hover enter/leave while
    // every other badge/pill morphs; fade/scale it with the
    // shared pop tokens (scale Reduce-Motion-gated), settled
    // badge identical, click gated until mostly shown so a
    // fading-out badge cannot swallow a card click.
    Rectangle { id: badge; z: 3; width: 22; height: 22; radius: 11
        x: root.rtl ? root.width - 16 : -6; y: -6
        readonly property bool shown: root.bannerMode
            && (cardHover.hovered || root.qaBannerHover
                || badge.activeFocus || root.activeFocus)
        property real closeEnter: 0
        opacity: closeEnter
        scale: Theme.reduceMotion ? 1 : 0.6 + 0.4 * closeEnter
        visible: opacity > 0.01
        Behavior on closeEnter { NumberAnimation {
            duration: badge.shown ? Theme.popInMs : Theme.popOutMs
            easing.type: Easing.OutQuint } }
        Component.onCompleted: closeEnter = shown ? 1 : 0
        onShownChanged: closeEnter = shown ? 1 : 0
        color: Theme.glassStrong
        border.color: Theme.hairline; border.width: 1
        Accessible.role: Accessible.Button
        Accessible.ignored: !root.bannerMode || badge.opacity <= 0.5 || !root.inputReady // F2: AT reaches Close unhovered (banner)
        activeFocusOnTab: root.bannerMode
                          && Theme.keyboardNavigation && root.inputReady
        Keys.onSpacePressed: event => {
            if (badge.activeFocus) {
                root.closeClicked(); event.accepted = true } }
        Keys.onReturnPressed: event => {
            if (badge.activeFocus) {
                root.closeClicked(); event.accepted = true } }
        Accessible.name: "Close: " + (root.item.summary
                         || root.contextActions
                                       || "notification")
        Accessible.onPressAction: root.closeClicked()
        GlassUI.GlassIcon { anchors.centerIn: parent; name: "x"
            width: 11; height: 11; color: Theme.text
            haloColor: root.badgeHalo }
        MouseArea { anchors.fill: parent; anchors.margins: -10
            enabled: badge.opacity > 0.5 && root.inputReady
            onClicked: root.closeClicked() } }
    Row { id: content; anchors.left: parent.left; anchors.right: parent.right
          anchors.top: parent.top; anchors.margins: 12; spacing: 10
        Rectangle { width: 38; height: 38; radius: 9
            color: Theme.off
            clip: true
            // app_icon is a freedesktop NAME (or absolute path):
            // resolve through the one shell resolver, bell only
            // when truly unresolved.
            Image { id: iconImg; anchors.fill: parent
                    anchors.margins: 3
                    fillMode: Image.PreserveAspectCrop
                    source: Theme.fileUrl(root.iconPath)
                    sourceSize.width: 76; sourceSize.height: 76
                    asynchronous: true
                    visible: status === Image.Ready }
            GlassUI.GlassIcon { anchors.centerIn: parent; name: "bell"
                   weight: "bold"
                   width: 20; height: 20; color: root.ink
                   visible: root.iconPath === ""
                           || iconImg.status === Image.Error } }
        Column { width: content.width - 48; spacing: 2
            Row { width: parent.width; spacing: 6
                  visible: !root.bannerMode
                Text { text: root.item.app || ""; color: root.inkMuted; elide: Text.ElideRight
                       Accessible.ignored: true // card name carries it
                       width: Math.max(0, parent.width - timeText.width - 19)
                       font.family: Theme.font; font.pixelSize: Theme.subhead; font.bold: true }
                Rectangle { width: 7; height: 7; radius: 3.5
                            anchors.verticalCenter: parent.verticalCenter
                            visible: root.item.urgency !== 1
                            color: root.item.urgency >= 2 ? Theme.danger : Theme.muted }
                // Differentiate without colour: urgency is words,
                // not only a red/grey dot.
                Text { visible: Theme.differentiateWithoutColour
                                && root.item.urgency !== 1
                       anchors.verticalCenter: parent.verticalCenter
                       text: root.item.urgency >= 2 ? "Critical" : "Low"
                       color: root.ink; font.family: Theme.font
                       font.pixelSize: Theme.caption; font.bold: true }
                Text { id: timeText; text: root.item.time || ""; color: root.inkMuted
                       width: Math.min(timeText.implicitWidth, 80)
                       elide: Text.ElideRight
                       Accessible.ignored: true
                       style: root.inkTextStyle
                       styleColor: root.inkHalo
                       font.family: Theme.font; font.pixelSize: Theme.subhead
                       font.weight: root.inkMutedWeight } }
            // F5 slim banner header: app - now (+ Critical
            // word), mac banner grammar; centre keeps its row.
            Row { id: bannerHeader; width: parent.width; spacing: 6
                  visible: root.bannerMode
                Text { text: root.item.app || ""; color: root.inkMuted
                       elide: Text.ElideRight
                       Accessible.ignored: true
                       width: Math.min(implicitWidth,
                           parent.width - bannerWhen.implicitWidth
                           - bannerUrgency.implicitWidth - 12)
                       style: root.inkTextStyle
                   horizontalAlignment: Text.AlignLeading
                       styleColor: root.inkHalo
                       font.family: Theme.font
                       font.pixelSize: Theme.caption
                       font.weight: root.inkMutedWeight }
                Text { id: bannerUrgency
                       visible: root.item.urgency >= 2
                           || (Theme.differentiateWithoutColour
                               && root.item.urgency === 0)
                       text: root.item.urgency >= 2 ? "Critical" : "Low"
                       color: root.item.urgency >= 2
                              ? Theme.danger : root.inkMuted
                       Accessible.ignored: true
                       font.family: Theme.font
                       font.pixelSize: Theme.caption
                       font.bold: true }
                Text { id: bannerWhen; text: "now"
                       color: root.inkMuted
                       Accessible.ignored: true
                       style: root.inkTextStyle
                       styleColor: root.inkHalo
                       font.family: Theme.font
                       font.pixelSize: Theme.caption
                       font.weight: root.inkMutedWeight } }
            Text { textFormat: Text.PlainText
                   text: root.item.summary || ""; color: root.ink; width: parent.width
                   visible: text !== ""
                   horizontalAlignment: Text.AlignLeading
                   Accessible.ignored: true
                   style: root.inkTextStyle
                   styleColor: root.inkHalo
                   wrapMode: Text.Wrap; maximumLineCount: 2
                   elide: Text.ElideRight
                   font.family: Theme.font
                   font.pixelSize: root.captionLarge ? Theme.title3
                                     : Theme.fontSize
                   font.bold: true }
            Text { textFormat: Text.PlainText
                   text: root.item.body || ""; color: root.inkMuted; width: parent.width
                   horizontalAlignment: Text.AlignLeading
                   Accessible.ignored: true
                   style: root.inkTextStyle
                   styleColor: root.inkHalo
                   wrapMode: Text.Wrap; visible: text !== ""
                   maximumLineCount: root.bannerMode ? 2 : 6
                   elide: Text.ElideRight
                   font.family: Theme.font
                   font.weight: root.inkMutedWeight
                   font.pixelSize: root.captionLarge
                       ? Theme.fontSize : Theme.callout }
            // Batch917 F1: row height reserved always (652
            // reserves banner only -- hand-merge); hover/focus
            // fades pills in place, card never resizes. Disabled
            // while hidden so invisible pills cannot be clicked;
            // focusing the card first reveals them for Tab.
            Flow { width: parent.width; spacing: 6; topPadding: 4
                // F4: banner row height reserved (opacity
                // fade in place); centre keeps show-on-hover.
                // F2: pills stay AT-visible while faded.
                visible: root.reserveActionRow || root.actionsShown
                         || root.contextActions
                opacity: root.actionsShown ? 1 : 0
                enabled: root.inputReady
                Behavior on opacity { NumberAnimation {
                    duration: Theme.reduceMotion ? 0 : Theme.popInMs
                    easing.type: Easing.OutQuint } }
                Repeater { model: root.visibleActions
                    PillButton { id: actionPill
                        required property var modelData
                        label: actionPill.modelData.label
                        maxWidth: 150
                        inputEnabled: root.actionsShown
                        accessibleName: actionPill.modelData.label + ": "
                            + (root.item.summary || "notification")
                        visible: actionPill.modelData.key !== "default"
                        onActiveFocusChanged: root.pillFocusCount += activeFocus ? 1 : -1
                        onClicked: root.fireAction(
                            actionPill.modelData.key) } }
                PillButton { label: "Options"
                             maxWidth: 110
                             inputEnabled: root.actionsShown
                             visible: root.bannerMode
                                 && root.bannerActions.length > 2
                             accessibleName: "Options: "
                                 + (root.item.summary
                                    || "notification")
                             onClicked: root.optionsClicked() }
                PillButton { label: qsTr("Snooze 15m"); visible: !root.bannerMode
                             inputEnabled: root.actionsShown
                             accessibleName: "Snooze 15 minutes: "
                                 + (root.item.summary
                                    || "notification")
                             onActiveFocusChanged: root.pillFocusCount += activeFocus ? 1 : -1
                             onClicked: root.snoozeClicked() }
                PillButton { label: qsTr("Dismiss")
                             inputEnabled: root.actionsShown
                             visible: !root.bannerMode
                             accessibleName: "Dismiss: "
                                 + (root.item.summary
                                    || "notification")
                             onActiveFocusChanged: root.pillFocusCount += activeFocus ? 1 : -1
                             onClicked: root.dismissClicked() } }
        }
    }
}
