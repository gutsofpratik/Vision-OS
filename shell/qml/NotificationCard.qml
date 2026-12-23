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
    property int staggerIndex: -1
    property real entered: staggerIndex >= 0 ? 0 : 1
    opacity: entered
    transform: [ Translate { y: (1 - root.entered) * 10 },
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
    HoverHandler { id: cardHover }
    // QA only (batch68/69): qa/banner-hover renders the
    // hover state (banner close badge + action pills; NC
    // snooze/dismiss pills) so the proof harness can judge
    // it over a pale wallpaper band (GLASS_QA_BANNER_HOVER,
    // runner stub); the pref is never set live, inert like
    // qa/cc-view.
    readonly property bool qaBannerHover:
        ShellPrefs.getString("qa/banner-hover", "") === "1"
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
    activeFocusOnTab: !root.bannerMode && Theme.keyboardNavigation
    Accessible.role: Accessible.Button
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
    Accessible.onPressAction: root.cardClicked()
    // Guard on activeFocus: the action pills inside handle
    // Space/Return without accepting the event, so it reaches
    // here too -- a focused pill must not also fire the card.
    Keys.onSpacePressed: event => {
        if (root.activeFocus) {
            root.cardClicked(); event.accepted = true } }
    Keys.onReturnPressed: event => {
        if (root.activeFocus) {
            root.cardClicked(); event.accepted = true } }
    Keys.onEnterPressed: event => { // keypad Enter
        if (root.activeFocus) {
            root.cardClicked(); event.accepted = true } }
    border.color: root.activeFocus
        ? (root.captionClassic ? Theme.accentInk : Theme.focusRing)
        : Theme.hairline
    border.width: root.activeFocus ? 1 : 1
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
        active: !Theme.softwareGlass && !root.captionClassic
                && Theme.captionStyle !== "Transparent background"
                && !Theme.reduceTransparency
        sourceComponent: GlassBackdrop { anchors.fill: parent
            surface: root.backdropSurface
            anchorKind: "top-right"; radius: root.radius } }
    Rectangle { anchors.fill: parent; radius: root.radius
        visible: !root.captionClassic
                 && Theme.captionStyle !== "Transparent background"
                 && !Theme.reduceTransparency
        color: Theme.glassStrong }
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
            if (Theme.dwellControl && !ShellState.locked
                    && (root.bannerMode
                        || ShellState.notificationsOpen))
                root.cardClicked() } }
    function dwellStart(x, y) {
        root.dwellX = x; root.dwellY = y
        if (Theme.dwellControl && !root.dwellDone)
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
        anchors.left: parent.left; anchors.leftMargin: 14
        anchors.bottom: parent.bottom; anchors.bottomMargin: 5
        width: (parent.width - 28) * root.dwellProgress
        visible: root.dwellProgress > 0 && !root.dwellDone }
    MouseArea { anchors.fill: parent; hoverEnabled: true
                onEntered: root.dwellStart(mouseX, mouseY)
                onExited: root.dwellCancel()
                onPositionChanged: mouse => {
                    if (Math.abs(mouse.x - root.dwellX) > 8
                            || Math.abs(mouse.y - root.dwellY) > 8)
                        root.dwellStart(mouse.x, mouse.y) }
                onClicked: root.cardClicked() }
    // Banner close: hover-only × badge overlapping the corner
    // (mac grammar), never a resting Close pill. Batch113: it
    // popped in/out in one frame on hover enter/leave while
    // every other badge/pill morphs; fade/scale it with the
    // shared pop tokens (scale Reduce-Motion-gated), settled
    // badge identical, click gated until mostly shown so a
    // fading-out badge cannot swallow a card click.
    Rectangle { id: badge; z: 3; width: 22; height: 22; radius: 11
        x: -6; y: -6
        readonly property bool shown: root.bannerMode
            && (cardHover.hovered || root.qaBannerHover)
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
        Accessible.ignored: badge.opacity <= 0.5
        Accessible.name: "Close: " + (root.item.summary
                                       || "notification")
        Accessible.onPressAction: root.closeClicked()
        GlassUI.GlassIcon { anchors.centerIn: parent; name: "x"
            width: 11; height: 11; color: Theme.text
            haloColor: root.badgeHalo }
        MouseArea { anchors.fill: parent; anchors.margins: -6
            enabled: badge.opacity > 0.5
            onClicked: root.closeClicked() } }
    Row { id: content; anchors.left: parent.left; anchors.right: parent.right
          anchors.top: parent.top; anchors.margins: 12; spacing: 10
        Rectangle { width: 38; height: 38; radius: 9
            color: root.iconPath !== "" ? "transparent" : Theme.off
            clip: true
            // app_icon is a freedesktop NAME (or absolute path):
            // resolve through the one shell resolver, bell only
            // when truly unresolved.
            Image { id: iconImg; anchors.fill: parent
                    source: root.iconPath !== "" ? "file://" + root.iconPath : ""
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
                Text { text: ""; color: root.inkMuted; elide: Text.ElideRight
                       Accessible.ignored: true // card name carries it
                       width: parent.width - timeText.implicitWidth - 19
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
                       Accessible.ignored: true
                       style: root.inkTextStyle
                       styleColor: root.inkHalo
                       font.family: Theme.font; font.pixelSize: Theme.subhead
                       font.weight: root.inkMutedWeight } }
            Text { text: root.item.summary || ""; color: root.ink; width: parent.width
                   Accessible.ignored: true
                   style: root.inkTextStyle
                   styleColor: root.inkHalo
                   wrapMode: Text.Wrap; maximumLineCount: 2
                   elide: Text.ElideRight
                   font.family: Theme.font
                   font.pixelSize: root.captionLarge ? Theme.title3
                                     : Theme.fontSize
                   font.bold: true }
            Text { text: root.item.body || ""; color: root.inkMuted; width: parent.width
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
            Flow { width: parent.width; spacing: 6; topPadding: 4
                visible: cardHover.hovered || root.activeFocus
                         || root.qaBannerHover
                Repeater { model: root.item.actions || []
                    PillButton { id: actionPill
                        required property var modelData
                        label: actionPill.modelData.label
                        accessibleName: actionPill.modelData.label + ": "
                            + (root.item.summary || "notification")
                        visible: actionPill.modelData.key !== "default"
                        onClicked: root.actionClicked(
                            actionPill.modelData.key) } }
                PillButton { label: "Snooze 15m"; visible: !root.bannerMode
                             accessibleName: "Snooze 15 minutes: "
                                 + (root.item.summary
                                    || "notification")
                             onClicked: root.snoozeClicked() }
                PillButton { label: "Dismiss"
                             visible: !root.bannerMode
                             accessibleName: "Dismiss: "
                                 + (root.item.summary
                                    || "notification")
                             onClicked: root.dismissClicked() } }
        }
    }
}
