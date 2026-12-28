// NO pragma ComponentBehavior: Bound here (hover segfault class,
// GlassSegmented Dec 20; Search click crashed whole shell in VMware).
import QtQuick
import QtQml
import QtQuick.Window
import GlassShell
import GlassUI as GlassUI
// Notification Centre: grouped by app, Focus (quiet) toggle, dismiss /
// snooze / clear per group or item. Opened from the menu-bar clock.
// Translucent glass + hairline; blue ON for Focus. If the D-Bus service
// could not register (another daemon owns it / no session bus) that is
// stated plainly instead of pretending app notifications will arrive.
Window {
    id: win
    objectName: "notifications"; property bool open: ShellState.notificationsOpen
    // Persistent surface (Dec 23 panel fix): configured by
    // main.cpp at startup like Dock/MenuBar, maps on open.
    // Loader-created panel windows never presented in VM
    // (gen648/659: state toggled, highlight persisted,
    // no surface) -- no Loader, no entered gate.
    // Gen745 paint-arch: Main.qml incubates panels after
    // the first core frame and flips surfaceReady only
    // after SurfaceHost.configure() -- visible:open must
    // never map an unconfigured layer surface.
    property bool surfaceReady: false
    visible: open && surfaceReady
    color: "transparent"; flags: Qt.FramelessWindowHint
    width: Math.min(372, Math.max(260, Screen.width - 24)) // batch867 F6 narrow
    // Cap by screen (Accessibility/Search grammar): fixed
    // 760 overflowed short displays (800p VM) past the Dock.
    height: Math.min(760, Math.max(240, Screen.height - 48))
    property var groups: []
    // Merged widgets (mac NC grammar): real Clock/Calendar
    // mini-cards live in this column, plus Weather only when
    // a real forecast exists (no "— / Weather" placeholder
    // card, no fake Mail/Calendar/Battery widgets — batch2/4
    // NC finding); Edit Widgets opens the full editor surface.
    // Weather reads the same System.weatherWidget() snapshot
    // WidgetsPanel uses.
    property var weather: ({})
    function refreshWeather() { win.weather = System.weatherWidget() }
    function weatherTemp(c) {
        if (c === undefined || c === null || !isFinite(c))
            return "\u2014"
        return Math.round(win.weather.fahrenheit
                          ? c * 9 / 5 + 32 : c) + "\u00b0" }
    // Card stagger plays on open only; a dismiss/arrival while open
    // rebuilds the list and must not replay it for every card.
    property bool primed: true
    // Floating ink: the panel plate is transparent (Clear),
    // so header/group/empty/footer text sits directly on
    // the wallpaper -- Dark white date + muted empty state
    // read white-on-pale over the study wallpaper's lavender
    // band (batch38 proof; batch37 fixed the footer pills,
    // this is the text layer). No scrim/slab, Clear untouched.
    // Batch41: muted (white 0.72) + Raised halo (black 0.45)
    // still left the small floating lines -- "2 snoozed" at
    // the footer, "Focus is on", group headers, empty state
    // -- near-invisible white-on-pale in Dark (batch40
    // re-test, same study wallpaper; Light was clean). Dark
    // floating text now takes the menu bar's white-over-pale
    // recipe in full: stronger muted ink (white 0.88, still
    // under the date's full white) + Text.Outline; the bar's
    // 0.6 halo weight still left the 11px snoozed line weak
    // at 1x in proof, so Dark halo is black 0.8 and the
    // small floating lines take DemiBold in Dark only (the
    // floating-pill label weight). Light keeps dark muted
    // ink + Raised white halo + regular weight unchanged.
    readonly property int floatTextStyle: Theme.light
        ? Text.Raised : Text.Outline
    readonly property color floatHalo: Theme.light
        ? Theme.menuTextHalo : Qt.rgba(0, 0, 0, 0.8)
    readonly property color floatMuted: Theme.increaseContrast
        || Theme.light ? Theme.muted : Qt.rgba(1, 1, 1, 0.88)
    readonly property int floatWeight: Theme.light
        ? Font.Normal : Font.DemiBold
    Timer { id: primeTimer; interval: 450
            onTriggered: win.primed = true }
    // Batch672 F7: rebuild recreates every delegate, so Tab
    // focus vanished on any arrival/dismissal. Track the
    // focused notification id / group key; after a rebuild
    // while open, restore to the same card, else its
    // surviving neighbour, else the group Clear pill.
    property int focusRestoreId: -1
    property string focusRestoreGroup: ""
    property bool focusRestorePending: false
    function rebuild() {
        var byApp = {}, order = []
        var list = Notifications.items
        if (win.focusRestorePending && win.focusRestoreId >= 0) {
            var alive = {}
            for (var a = 0; a < list.length; ++a)
                alive[list[a].id] = true
            if (!alive[win.focusRestoreId]) {
                var oldFlat = []
                for (var g = 0; g < win.groups.length; ++g)
                    for (var k = 0;
                         k < win.groups[g].items.length; ++k)
                        oldFlat.push(win.groups[g].items[k].id)
                var at = oldFlat.indexOf(win.focusRestoreId)
                var pick = -1
                for (var n = at + 1; n < oldFlat.length; ++n)
                    if (alive[oldFlat[n]]) { pick = oldFlat[n]; break }
                if (pick < 0)
                    for (var m = at - 1; m >= 0; --m)
                        if (alive[oldFlat[m]]) { pick = oldFlat[m]; break }
                win.focusRestoreId = pick
            }
        }
        for (var i = 0; i < list.length; ++i) {
            // Per-app grouping (Settings > Notifications > app):
            // "Off" lists each notification under its own header;
            // Automatic / By app group by app+desktopEntry
            // (batch672 F1: same display name, different app
            // must not merge or clear together).
            var app = list[i].grouping === "Off"
                ? list[i].app + "\u0001" + list[i].id
                : list[i].app + "\u0001"
                  + (list[i].desktopEntry || "")
            if (!byApp[app]) { byApp[app] = []; order.push(app) }
            byApp[app].push(list[i])
        }
        var out = []
        for (var j = 0; j < order.length; ++j)
            out.push({ app: order[j], items: byApp[order[j]] })
        win.groups = out
        win.clampScroll()
    }
    // Batch672 F6: contentY was only bounded in scrollBy, so
    // clearing while scrolled deep left blank glass.
    function clampScroll() {
        if (typeof flick === "undefined" || !flick) return
        var maxY = Math.max(0, flick.contentHeight - flick.height)
        if (flick.contentY > maxY) flick.contentY = maxY
        if (flick.contentY < 0) flick.contentY = 0
    }
    // Rebuilding groups (and restarting the rect timer) on
    // every arrival while the centre is closed is invisible
    // work; mark dirty and rebuild once on open instead.
    property bool groupsDirty: false
    // Coalesce rebuilds: dismissGroup/clearAll emit
    // itemsChanged per removed item, and each rebuild hands
    // the Repeaters a fresh array (every card delegate
    // recreated) -- clearing N items was N full rebuilds.
    // One callLater collapse per event-loop turn; the open
    // path below still rebuilds synchronously when dirty.
    property bool rebuildQueued: false
    function queueRebuild() {
        win.focusRestorePending = win.open
            && (win.focusRestoreId >= 0
                || win.focusRestoreGroup !== "")
        if (win.rebuildQueued) return
        win.rebuildQueued = true
        Qt.callLater(function() {
            win.rebuildQueued = false
            if (win.open) { win.rebuild();  }
            else win.groupsDirty = true
        })
    }
    Connections { target: Notifications
                  function onItemsChanged() {
                      if (win.open) win.queueRebuild()
                      else win.groupsDirty = true } }

    // First-frame-first (gen745): group rebuild recreates
    // every card delegate; defer past the plate's first
    // frame instead of blocking it synchronously on open.
    Timer { id: openDataTimer; interval: 34
            onTriggered: if (win.open) {
                if (win.groupsDirty) {
                    win.groupsDirty = false; win.rebuild() }
                win.refreshCards(); win.refreshWeather() } }
    onOpenChanged: if (win.open) openDataTimer.restart()
    Component.onCompleted: win.rebuild()
    // Shared mini widget card (WidgetsPanel card grammar at
    // NC scale): the four merged cards below were four inline
    // copies of the same plate/value/label stack, already
    // drifting (two heights, GlassEdge missing, Clock with no
    // Accessible name). One component; callers supply value,
    // label and, for the tappable cards, the action.
    component NcWidgetCard: Rectangle {
        id: card
        // batch867 (Testing batch864 F1-F10): focusable/AT/
        // hover/press, all-button+wheel consume, single-fire,
        // elide/empty/RTL, RT+IC solid gate, one veil, dead
        // dead-prop/piece-shadow removed (shadow removal is
        // Pratik Dec 24 direction; do not restore). Clear
        // truly clear + blur/refraction: backdrop+card only.
        property string valueText: ""
        property string labelText: ""
        property int valueSize: 20
        property bool interactive: false
        property string accessibleName: ""
        property bool _fired: false
        readonly property bool _solid:
            Theme.reduceTransparency || Theme.increaseContrast
        readonly property bool _empty: card.valueText === ""
            && card.labelText === "" && card.accessibleName === ""
        signal activated()
        signal wheelScrolled(real dy)
        function fire() {
            if (!card.interactive || card._fired) return
            card._fired = true; fireReset.restart()
            card.activated()
        }
        onInteractiveChanged: { card._fired = false; fireReset.stop() }
        Timer { id: fireReset; interval: 800
                onTriggered: card._fired = false }
        radius: 20; clip: true
        // Batch672 F4 + batch867: hover/pressed lift, focus ring.
        color: card.interactive && cardArea.pressed
                   && cardArea.containsMouse ? Theme.cardHover
               : card.interactive && cardArea.containsMouse
                   ? Theme.cardHover : Theme.card
        border.color: card.activeFocus ? Theme.focusRing
                                       : Theme.hairline
        border.width: card.activeFocus ? 2 : 1
        activeFocusOnTab: card.interactive && Theme.keyboardNavigation
        Keys.onSpacePressed: event => {
            if (card.activeFocus && !event.isAutoRepeat) {
                card.fire(); event.accepted = true } }
        Keys.onReturnPressed: event => {
            if (card.activeFocus && !event.isAutoRepeat) {
                card.fire(); event.accepted = true } }
        Keys.onEnterPressed: event => {
            if (card.activeFocus && !event.isAutoRepeat) {
                card.fire(); event.accepted = true } }
        Keys.onUpPressed: event => { event.accepted = true }
        Keys.onDownPressed: event => { event.accepted = true }
        Loader { anchors.fill: parent
            active: !card._solid
            sourceComponent: GlassBackdrop {
                anchors.fill: parent
                surface: "notifications"
                anchorKind: "top-right"; radius: 20 } }
        GlassEdge { anchors.fill: parent; radius: 20
                    visible: !card._solid }
        Accessible.role: card.interactive
            ? Accessible.Button : Accessible.Pane
        Accessible.focusable: card.interactive
        Accessible.ignored: card._empty
        Accessible.name: card.accessibleName !== ""
            ? card.accessibleName
            : card.labelText !== "" && card.valueText !== ""
              ? card.labelText + ", " + card.valueText
              : card.labelText + card.valueText
        Accessible.onPressAction: card.fire()
        Column { anchors.fill: parent; anchors.margins: 12
                 spacing: 2
            LayoutMirroring.enabled:
                Qt.application.layoutDirection === Qt.RightToLeft
            LayoutMirroring.childrenInherit: true
            Text { text: card.valueText; color: Theme.text
                   textFormat: Text.PlainText
                   Accessible.ignored: true
                   style: win.floatTextStyle
                   styleColor: win.floatHalo
                   font.family: Theme.font
                   font.pixelSize: card.valueSize
                   font.weight: Font.Medium
                   elide: Text.ElideRight; width: parent.width
                   horizontalAlignment: LayoutMirroring.enabled
                       ? Text.AlignRight : Text.AlignLeft }
            Text { text: card.labelText; color: win.floatMuted
                   textFormat: Text.PlainText
                   Accessible.ignored: true
                   style: win.floatTextStyle
                   styleColor: win.floatHalo
                   font.family: Theme.font
                   font.weight: win.floatWeight
                   font.pixelSize: Theme.callout
                   elide: Text.ElideRight
                   width: parent.width
                   horizontalAlignment: LayoutMirroring.enabled
                       ? Text.AlignRight : Text.AlignLeft } }
        MouseArea { id: cardArea; anchors.fill: parent
                    hoverEnabled: card.interactive
                    cursorShape: card.interactive
                        ? Qt.PointingHandCursor : Qt.ArrowCursor
                    acceptedButtons: Qt.AllButtons
                    onClicked: mouse => {
                        // Batch672 F10: right-click offers the
                        // existing Edit Widgets action, no
                        // invented menu options.
                        if (mouse.button === Qt.RightButton
                                && card.interactive) {
                            ShellState.closePanel("notifications")
                            ShellState.showPanel("widgets")
                        } else if (mouse.button === Qt.LeftButton)
                            card.fire() }
                    onWheel: wheel => {
                        card.wheelScrolled(wheel.angleDelta.y)
                        wheel.accepted = true } }
    }

    // Click-away (mac grammar): a click on the panel surface
    // outside its content closes it. Without this a mapped but
    // invisible/stuck panel had no pointer recovery at all --
    // its transparent surface swallowed icon clicks and only
    // Escape (if the surface held keys) could dismiss it
    // (Pratik Dec 20 2026). Content controls sit above (z)
    // and consume their own clicks first.
    MouseArea { anchors.fill: parent; z: -1
                onClicked: ShellState.closePanel("notifications") }
    // Real clear plate (was material:false transparent
    // container, no plate at all): GlassPanel material +
    // self-resolving backdrop like Launcher/Accessibility,
    // so NC paints a plate even where per-card canvases
    // stand down (VM veil-only Clear).
    GlassPanel { id: panel; radius: Theme.radiusControlCard
        backdropSurface: "notifications"
        backdropAnchor: "top-right"; shadow: false
        swipePages: win.open
        // VM: paint opacity 1 the frame the surface maps;
        // no opacity Behavior, no scale/translate entrance
        // (software backend). Hardware keeps the fade+spring.
        opacity: Theme.softwareGlass ? 1 : (win.open ? 1 : 0)
        scale: Theme.softwareGlass || win.open ? 1 : 0.96
        transformOrigin: Item.TopRight
        transform: Translate { y: Theme.softwareGlass || win.open ? 0 : -14
            Behavior on y { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springPanel
                damping: Theme.springDamping; epsilon: 0.1 } } }
        Behavior on opacity { enabled: !Theme.softwareGlass
            NumberAnimation {
            duration: win.open ? Theme.panelInMs : Theme.panelOutMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.002 } } anchors.fill: parent; anchors.margins: 12
        anchors.topMargin: 40 // clear the 28px menu bar
        // Batch672 F2: inert areas inside the plate (Clock
        // card, date, gaps, empty state) fell through to the
        // click-away area and closed the centre; macOS only
        // closes on a click outside. Swallow plate clicks.
        MouseArea { id: plateSwallow; anchors.fill: parent; z: -1
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: {} }
        // Batch672 F10: wheel over header/widgets/footer did
        // nothing; forward vertical wheel to the list. The
        // Flickable accepts its own wheel first, so this
        // only sees non-list areas (no double scroll).
        WheelHandler { onWheel: event => {
            var dy = event.pixelDelta.y !== 0
                ? -event.pixelDelta.y
                : -event.angleDelta.y / 120 * 56
            if (dy !== 0) { win.scrollBy(dy); event.accepted = true }
        } }
        Column { anchors.fill: parent; anchors.margins: 16; spacing: 10
            Row { id: headerRow; width: parent.width
                  height: headerCol.implicitHeight
                Column { id: headerCol; width: parent.width
                                 - focusPill.width - 8; spacing: 1
                    Text { id: dateLine; color: Theme.text
                           width: parent.width
                           elide: Text.ElideRight
                           style: win.floatTextStyle
                           styleColor: win.floatHalo
                           Accessible.role: Accessible.StaticText
                           Accessible.name: text
                           font.family: Theme.font; font.pixelSize: Theme.title2
                           font.bold: true
                           function tick() { text = Qt.formatDateTime(
                               new Date(), "dddd d MMMM") }
                           Component.onCompleted: tick() }
                    Text { Accessible.role: Accessible.StaticText
                           Accessible.name: text
                           visible: text !== ""
                           text: !Notifications.serviceRegistered
                               ? "Another app is handling notifications"
                               : Notifications.focusMode
                               ? (Notifications.focusModeName !== ""
                                  ? Notifications.focusModeName
                                  : "Focus") + " is on" : ""
                           color: win.floatMuted; font.family: Theme.font
                           style: win.floatTextStyle
                           styleColor: win.floatHalo
                           font.weight: win.floatWeight
                           font.pixelSize: Theme.callout } }
                // Batch672 F3: pill was visible only when
                // Focus was already on (could never enable it
                // here) and never named the active mode.
                PillButton { id: focusPill
                    label: Notifications.focusMode
                        ? (Notifications.focusModeName !== ""
                           ? Notifications.focusModeName : "Focus")
                          + " On"
                        : "Focus"
                    accessibleName: Notifications.focusMode
                        ? (Notifications.focusModeName !== ""
                           ? Notifications.focusModeName : "Focus")
                          + " on"
                        : "Focus off"
                    checkable: true
                    checked: Notifications.focusMode
                    accessibleDescription: Notifications.focusMode
                        ? "Banners are held. Press to turn Focus off."
                        : "Press to hold banners with Focus."
                    primary: Notifications.focusMode
                    onWallpaper: true
                    onClicked: Notifications.setFocusMode(
                                   !Notifications.focusMode) } }
            // Merge direction (mac NC): date, widgets, then
            // notifications in ONE column. Compact widget cards
            // live here; Edit Widgets opens the full editor.
            Row { id: widgetRow; width: parent.width; spacing: 8
                LayoutMirroring.enabled:
                    Qt.application.layoutDirection === Qt.RightToLeft
                LayoutMirroring.childrenInherit: true
                NcWidgetCard { id: ncClockCard
                    width: (parent.width - 8) / 2; height: 76
                    valueSize: 24
                    valueText: Qt.formatDateTime(new Date(),
                                                 "h:mm AP")
                    labelText: qsTr("Clock")
                    accessibleName: qsTr("Clock, %1")
                        .arg(ncClockCard.valueText)
                    onWheelScrolled: dy => win.scrollBy(-dy * 0.5) }
                NcWidgetCard { id: ncCalCard
                    width: (parent.width - 8) / 2; height: 76
                    valueSize: 24; interactive: true
                    valueText: Qt.formatDateTime(new Date(), "d")
                    labelText: Qt.formatDateTime(
                        new Date(), "dddd \u00b7 MMMM")
                    accessibleName: qsTr(
                        "Calendar, %1 %2. Press to edit widgets.")
                        .arg(ncCalCard.labelText)
                        .arg(ncCalCard.valueText)
                    onWheelScrolled: dy => win.scrollBy(-dy * 0.5)
                    onActivated: {
                        ShellState.closePanel("notifications")
                        ShellState.showPanel("widgets") } }
            }
            Row { id: ncWeatherRow
                width: parent.width; spacing: 8
                visible: !!win.weather.available
                height: visible ? 64 : 0
                NcWidgetCard { id: ncWeatherCard
                    width: parent.width
                    height: 64; interactive: true
                    valueText: win.weatherTemp(win.weather.temp)
                    labelText: win.weather.name || qsTr("Weather")
                    accessibleName:
                        "Weather"
                        + (win.weather.name
                           ? ", " + win.weather.name : "")
                        + ", " + win.weatherTemp(win.weather.temp)
                        + (isFinite(win.weather.temp)
                           ? (win.weather.fahrenheit
                              ? " Fahrenheit" : " Celsius") : "")
                        + ". Open Weather"
                    // Batch672 F5: close before launch like
                    // Calendar/Edit Widgets, else the panel
                    // kept focus above the launched app.
                    onWheelScrolled: dy => win.scrollBy(-dy * 0.5)
                    onActivated: {
                        ShellState.closePanel("notifications")
                        Apps.launchExec("glass-weather") } }
            }
            Item { id: listItem; width: parent.width
                // Batch672 F8: fixed 262 arithmetic ignored
                // the optional subtitle row and went negative
                // at the 240px minimum height. Derive from
                // actual header/widget/weather/footer heights.
                height: Math.max(0, parent.height
                        - headerRow.height - widgetRow.height
                        - ncWeatherRow.height - footerItem.height
                        - 40) // 4 Column gaps of 10
                Flickable { id: flick; anchors.fill: parent; clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    contentHeight: groupCol.implicitHeight
                    onContentHeightChanged: win.clampScroll()
                    onHeightChanged: win.clampScroll()
                    Column { id: groupCol; width: flick.width; spacing: 14
                        Repeater { model: win.groups
                            Column { id: group; required property var modelData
                                readonly property string appName:
                                    group.modelData.items[0].app
                                readonly property int itemCount:
                                    group.modelData.items.length
                                width: groupCol.width; spacing: 6
                                Row { width: parent.width
                                    Text { Accessible.role:
                                               Accessible.StaticText
                                           Accessible.name:
                                               group.appName + ", "
                                               + group.itemCount
                                               + (group.itemCount === 1
                                                  ? " notification"
                                                  : " notifications")
                                           textFormat: Text.PlainText
                                           text: group.appName
                                                 + "  ·  " + group.itemCount
                                           color: win.floatMuted; elide: Text.ElideRight
                                           style: win.floatTextStyle
                                           styleColor: win.floatHalo
                                           width: parent.width - clearPill.width
                                           font.family: Theme.font; font.pixelSize: Theme.callout
                                           font.bold: true }
                                    PillButton { id: clearPill; label: qsTr("Clear")
                                        onActiveFocusChanged:
                                            if (clearPill.activeFocus) {
                                                win.focusRestoreGroup =
                                                    group.modelData.app
                                                win.focusRestoreId = -1 }
                                        Component.onCompleted:
                                            if (win.open
                                                && win.focusRestorePending
                                                && win.focusRestoreId < 0
                                                && win.focusRestoreGroup
                                                   === group.modelData.app)
                                                Qt.callLater(function() {
                                                    clearPill.forceActiveFocus()
                                                    win.focusRestorePending = false })
                                        floating: true; compact: true
                                        backdropSurface: "notifications"
                                        accessibleName: "Clear "
                                            + group.appName
                                            + " notifications"
                                        onClicked: group.modelData.items[0].grouping === "Off"
                                            ? Notifications.dismiss(
                                                  group.modelData.items[0].id)
                                            : Notifications.dismissGroup(
                                                  group.appName,
                                                  group.modelData.items[0].desktopEntry || "") } }
                                Repeater { model: group.modelData.items
                                    NotificationCard { id: notifCard
                                        property bool glassPill: true
                                        required property var modelData
                                        onActiveFocusChanged:
                                            if (notifCard.activeFocus) {
                                                win.focusRestoreId =
                                                    notifCard.modelData.id
                                                win.focusRestoreGroup = "" }
                                        Component.onCompleted:
                                            if (win.open
                                                && win.focusRestorePending
                                                && win.focusRestoreId
                                                   === notifCard.modelData.id)
                                                Qt.callLater(function() {
                                                    notifCard.forceActiveFocus()
                                                    win.focusRestorePending = false })
                                        required property int index
                                        staggerIndex: win.primed ? -1 : index
                                        width: group.width; item: modelData
                                        onCardClicked: {
                                            // Default action opens the app;
                                            // no default = stay in centre.
                                            if (Notifications.invokeDefaultAction(modelData.id))
                                                ShellState.closePanel("notifications")
                                        }
                                        onActionClicked: key =>
                                            Notifications.invokeAction(modelData.id, key)
                                        onDismissClicked: Notifications.dismiss(modelData.id)
                                        onSnoozeClicked: Notifications.snooze(modelData.id, 15) } }
                            } }
                    }
                }
                GlassScrollBar { target: flick
                    surfaceName: qsTr("Notifications scroll bar")
                    anchors.right: Qt.application.layoutDirection === Qt.RightToLeft ? undefined : parent.right
                    anchors.left: Qt.application.layoutDirection === Qt.RightToLeft ? parent.left : undefined
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom }
                Column { anchors.centerIn: parent
                         spacing: 10
                         visible: Notifications.count === 0
                    GlassUI.GlassIcon { name: "bell"; width: 34; height: 34
                        color: win.floatMuted; haloColor: win.floatHalo
                        anchors.horizontalCenter: parent.horizontalCenter }
                    Text { text: !Notifications.serviceRegistered
                               ? "Notifications unavailable"
                               : Notifications.snoozedCount > 0
                               ? "No new notifications"
                               : "No notifications"
                           color: win.floatMuted
                           style: win.floatTextStyle
                           styleColor: win.floatHalo
                           Accessible.role: Accessible.StaticText
                           Accessible.name: text
                           font.family: Theme.font; font.pixelSize: Theme.fontSize
                           font.weight: win.floatWeight
                           anchors.horizontalCenter: parent.horizontalCenter } }
            }
            Item { id: footerItem; width: parent.width; height: 32
                PillButton { label: qsTr("Edit Widgets")
                             floating: true
                             backdropSurface: "notifications"
                             anchors.horizontalCenter: parent.horizontalCenter
                             accessibleName: "Edit Widgets"
                             onClicked: {
                                 ShellState.closePanel("notifications")
                                 ShellState.showPanel("widgets") } }
                Text { Accessible.role: Accessible.StaticText
                       Accessible.name: Notifications.snoozedCount > 0
                           ? Notifications.snoozedCount
                             + " snoozed notifications" : ""
                       Accessible.ignored:
                           Notifications.snoozedCount === 0
                       text: Notifications.snoozedCount > 0
                             ? Notifications.snoozedCount + " snoozed" : ""
                       color: win.floatMuted; font.family: Theme.font; font.pixelSize: Theme.subhead
                       style: win.floatTextStyle
                       styleColor: win.floatHalo
                       font.weight: win.floatWeight
                       anchors.left: parent.left
                       anchors.verticalCenter: parent.verticalCenter }
                PillButton { id: clearAllPill; label: qsTr("Clear all")
                             floating: true
                             backdropSurface: "notifications"
                             anchors.right: parent.right
                             visible: Notifications.count > 0
                             accessibleName: "Clear all notifications"
                             onClicked: Notifications.clearAll() } }
        }
    }
    // Keyboard scrolling: the panel takes keyboard focus on
    // open (surfaces.h OnDemand) but only Escape did anything,
    // so a long notification list was mouse-only.
    function scrollBy(dy) {
        var maxY = Math.max(0, flick.contentHeight - flick.height)
        flick.contentY = Math.max(0, Math.min(maxY,
                                              flick.contentY + dy))
    }
    Shortcut { sequence: "Escape"; enabled: win.open
               onActivated: ShellState.closeTopmost() }
    Shortcut { sequence: "Down"
               enabled: win.open && !ncCalCard.activeFocus
                        && !ncWeatherCard.activeFocus
               onActivated: win.scrollBy(56) }
    Shortcut { sequence: "Up"
               enabled: win.open && !ncCalCard.activeFocus
                        && !ncWeatherCard.activeFocus
               onActivated: win.scrollBy(-56) }
    Shortcut { sequence: "PgDown"; enabled: win.open
               onActivated: win.scrollBy(flick.height * 0.9) }
    Shortcut { sequence: "PgUp"; enabled: win.open
               onActivated: win.scrollBy(-flick.height * 0.9) }
    Shortcut { sequence: "Home"; enabled: win.open
               onActivated: flick.contentY = 0 }
    Shortcut { sequence: "End"; enabled: win.open
               onActivated: win.scrollBy(flick.contentHeight) }
    // The date line ticked only on open; left open across
    // midnight it showed yesterday. Refresh while open,
    // minute-aligned instead of polling every 20 s.
    Timer { repeat: true; running: win.open
            onTriggered: { dateLine.tick(); win.refreshCards()
                           win.refreshWeather()
                           var now = new Date()
                           interval = 60000
                               - (now.getSeconds() * 1000
                                  + now.getMilliseconds()) + 50 } }
    // Clock/calendar cards tick on the minute timer while
    // open; reopening after it stopped showed the stale time
    // until the next boundary, so refresh on show too.
    function refreshCards() {
        var now = new Date()
        ncClockCard.valueText = Qt.formatDateTime(now, "h:mm AP")
        ncCalCard.valueText = Qt.formatDateTime(now, "d")
        ncCalCard.labelText = Qt.formatDateTime(
            now, "dddd \u00b7 MMMM")
    }
    onVisibleChanged: if (visible) {
        // Take keyboard focus on open: layer-shell OnDemand
        // alone grants focus only on interaction WITH this
        // surface, and the opening click landed on the menu
        // bar -- without this, typing/Escape went to the app
        // behind until the panel itself was clicked.
        win.requestActivate()
        flick.contentY = 0
        win.focusRestoreId = -1; win.focusRestoreGroup = ""
        win.focusRestorePending = false
        win.primed = false; primeTimer.restart()
        openDataTimer.restart()
        // onOpenChanged already rebuilt if items changed while
        // closed; rebuilding again here recreated every card.
        dateLine.tick()
    }
}
