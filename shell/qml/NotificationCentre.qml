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
    property bool surfaceConfigured: false

    // Focus retry + outside-click dismiss (bug hunt Dec 22:
    // dead Vision/CC/WiFi/clock clicks): requestActivate()
    // in onVisibleChanged can fire before the layer surface
    // is mapped/exposed and KWin drops it, leaving Escape/
    // typing with the app behind. Retry on Exposed and on
    // the first swapped frames of each open (bounded).
    // Losing activation while open = outside click (mac
    // grammar): dismiss after a short delay so the menu-bar
    // click that toggles this panel -- focus loss lands
    // before its click handler -- cannot close-then-reopen.
    property int _focusRetries: 0
    // Never-activated guard (Lane A Dec 22): layer-shell
    // OnDemand activation is not guaranteed (requestActivate
    // before map is dropped; KWin may activate+deactivate on
    // the opening menubar click release). Dismissing on ANY
    // focus loss closed panels 200ms after opening -- flash/
    // not viewable, dead CC/Search/clock. Only a panel that
    // WAS active, past a 600ms open grace, can outside-click
    // dismiss; a never-activated panel closes via menubar
    // toggle, Esc, or its in-surface click-away.
    property bool _wasActive: false
    property double _openedAtMs: 0
    function _retryFocus() {
        if (!win.open || win.active || win._focusRetries >= 10)
            return
        ++win._focusRetries
        win.requestActivate()
    }
    Timer { id: dismissTimer; interval: 200
            onTriggered: if (win.open && !win.active
                             && win._wasActive
                             && Date.now() - win._openedAtMs > 600)
                             ShellState.notificationsOpen = false }
    Connections { target: win
        function onOpenChanged() {
            if (win.open) { win._focusRetries = 0
                                win._wasActive = win.active
                                win._openedAtMs = Date.now() }
            else dismissTimer.stop() }
        function onVisibilityChanged() {
            if (win.visibility === Window.Exposed)
                win._retryFocus() }
        function onFrameSwapped() { win._retryFocus() }
        function onActiveChanged() {
            if (win.active) { win._wasActive = true
                              dismissTimer.stop() }
            else if (win.open && win._wasActive
                     && Date.now() - win._openedAtMs > 600)
                dismissTimer.restart() } }
    visible: surfaceConfigured && (open || panel.opacity > 0.01)
    color: "transparent"; flags: Qt.FramelessWindowHint
    width: 372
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
        if (c === undefined || c === null) return "\u2014"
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
    function rebuild() {
        var byApp = {}, order = []
        var list = Notifications.items
        for (var i = 0; i < list.length; ++i) {
            // Per-app grouping (Settings > Notifications > app):
            // "Off" lists each notification under its own header;
            // Automatic / By app group by app as before.
            var app = list[i].grouping === "Off"
                ? list[i].app + "\u0001" + list[i].id : list[i].app
            if (!byApp[app]) { byApp[app] = []; order.push(app) }
            byApp[app].push(list[i])
        }
        var out = []
        for (var j = 0; j < order.length; ++j)
            out.push({ app: order[j], items: byApp[order[j]] })
        win.groups = out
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
        if (win.rebuildQueued) return
        win.rebuildQueued = true
        Qt.callLater(function() {
            win.rebuildQueued = false
            if (win.open) { win.rebuild(); win.trackRects() }
            else win.groupsDirty = true
        })
    }
    Connections { target: Notifications
                  function onItemsChanged() {
                      if (win.open) win.queueRebuild()
                      else win.groupsDirty = true } }

    // Per-card refraction: publish floating card rects so the
    // effect bends at each card edge, not the window edge
    // (effect reads glass-rects-notifications.json, Clear study).
    function publishRects() {
        if (!win.open && !win.visible) return
        var out = Theme.glassRects(panel, 22)
        ShellPrefs.publishGlassRects("notifications", out, win.open)
    }
    property int rectTrackTicks: 0
    function trackRects() { win.rectTrackTicks = Theme.rectTrackTicks
                             rectTimer.restart() }
    // Bounded tracking through the entrance/exit springs (see
    // Theme.rectTrackMs): rects follow the panel geometry frame
    // by frame, then the final empty publish releases identity
    // once the exit fade is actually done -- closing used to
    // drop the backdrop instantly under a still-visible panel.
    Timer { id: rectTimer; interval: Theme.rectTrackMs; repeat: true
            onTriggered: { if (win.open || win.visible)
                               win.publishRects()
                           if (--win.rectTrackTicks <= 0) { stop()
                               if (!win.open)
                                   ShellPrefs.publishGlassRects(
                                       "notifications", []) } } }
    onOpenChanged: if (win.open) {
                       if (win.groupsDirty) {
                           win.groupsDirty = false; win.rebuild() }
                       win.publishRects(); win.trackRects() }
                   else { win.publishRects(); win.trackRects() }
    Component.onCompleted: win.rebuild()
    // Shared mini widget card (WidgetsPanel card grammar at
    // NC scale): the four merged cards below were four inline
    // copies of the same plate/value/label stack, already
    // drifting (two heights, GlassEdge missing, Clock with no
    // Accessible name). One component; callers supply value,
    // label and, for the tappable cards, the action.
    component NcWidgetCard: Rectangle {
        id: card
        property bool glassPill: true
        property string valueText: ""
        property string labelText: ""
        property int valueSize: 20
        property bool interactive: false
        property string accessibleName: ""
        signal activated()
        radius: 20; color: Theme.card
        border.color: Theme.hairline; border.width: 1
        // Batch86: mini-cards float in the transparent NC
        // column but cast no shadow -- hairline-only, flat
        // pasted-on in both modes (video f-0060/f-0090 CC
        // pieces cast a soft underside shadow; NC/widgets
        // never appear in the video, same floating-piece
        // grammar, and Theme.pieceShadow tokens exist for
        // exactly "widget cards"). Three pieceShadow layers
        // clipped to the strip below the card edge (batch85
        // recipe), so the translucent interior is never
        // greyed by its own shadow.
        Item { z: -1; clip: true
            anchors.left: parent.left; anchors.right: parent.right
            anchors.top: parent.bottom
            height: Theme.pieceShadowOffsetY + 4
            Repeater { model: Theme.pieceShadowOpacities
                Rectangle { required property var modelData
                            required property int index
                    readonly property int _inset: [10, 6, 2][index]
                    x: _inset; width: parent.width - _inset * 2
                    height: card.height
                    y: -card.height + [6, 4, 2][index]
                    radius: Math.max(0, card.radius - _inset)
                    color: Theme.pieceShadow; opacity: modelData } } }
        GlassBackdrop { anchors.fill: parent
            visible: !Theme.reduceTransparency
            surface: "notifications"; anchorKind: "top-right"
            radius: 20 }
        Rectangle { anchors.fill: parent; radius: 20
            visible: !Theme.reduceTransparency
            color: Theme.glass }
        GlassEdge { anchors.fill: parent; radius: 20 }
        Accessible.role: card.interactive
            ? Accessible.Button : Accessible.Pane
        Accessible.name: card.accessibleName !== ""
            ? card.accessibleName
            : card.labelText + ", " + card.valueText
        Accessible.onPressAction: if (card.interactive)
                                      card.activated()
        // Batch55: mini-card plate is Theme.card + one
        // Theme.glass veil (dark 0.30 Clear, the WidgetsPanel
        // card recipe batch51 fixed) floating in the
        // transparent NC column, but value/label sat unhaloed
        // -- muted label (white 0.72) washed grey-on-pale
        // over the lavender band in Dark vs the haloed
        // date/group lines beside it (same study wallpaper
        // proof). Same float recipe: label floatMuted +
        // halo + DemiBold in Dark, value halo only (ink and
        // Medium weight kept, batch51 numeral grammar).
        // Light keeps dark ink + Raised white halo. No
        // scrim/slab, Clear/Tinted veil untouched.
        Column { anchors.fill: parent; anchors.margins: 12
                 spacing: 2
            Text { text: card.valueText; color: Theme.text
                   Accessible.ignored: true
                   style: win.floatTextStyle
                   styleColor: win.floatHalo
                   font.family: Theme.font
                   font.pixelSize: card.valueSize
                   font.weight: Font.Medium }
            Text { text: card.labelText; color: win.floatMuted
                   Accessible.ignored: true
                   style: win.floatTextStyle
                   styleColor: win.floatHalo
                   font.family: Theme.font
                   font.weight: win.floatWeight
                   font.pixelSize: Theme.callout
                   elide: Text.ElideRight
                   width: parent.width } }
        MouseArea { anchors.fill: parent
                    enabled: card.interactive
                    onClicked: card.activated() }
    }

    // Click-away (mac grammar): a click on the panel surface
    // outside its content closes it. Without this a mapped but
    // invisible/stuck panel had no pointer recovery at all --
    // its transparent surface swallowed icon clicks and only
    // Escape (if the surface held keys) could dismiss it
    // (Pratik Dec 20 2026). Content controls sit above (z)
    // and consume their own clicks first.
    MouseArea { anchors.fill: parent; z: -1
                onClicked: ShellState.notificationsOpen = false }
    GlassPanel { id: panel; color: "transparent"; borderColor: "transparent"; shadow: false; material: false
        swipePages: win.open
        opacity: win.open ? 1 : 0
        scale: win.open ? 1 : 0.96
        transformOrigin: Item.TopRight
        transform: Translate { y: win.open ? 0 : -14
            Behavior on y { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springPanel
                damping: Theme.springDamping; epsilon: 0.1 } } }
        Behavior on opacity { NumberAnimation {
            duration: win.open ? Theme.panelInMs : Theme.panelOutMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.002 } } anchors.fill: parent; anchors.margins: 12
        anchors.topMargin: 40 // clear the 28px menu bar
        Column { anchors.fill: parent; anchors.margins: 16; spacing: 10
            Row { width: parent.width
                Column { width: parent.width
                                 - (focusPill.visible
                                    ? focusPill.width : 0); spacing: 1
                    Text { id: dateLine; color: Theme.text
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
                               ? "Focus is on" : ""
                           color: win.floatMuted; font.family: Theme.font
                           style: win.floatTextStyle
                           styleColor: win.floatHalo
                           font.weight: win.floatWeight
                           font.pixelSize: Theme.callout } }
                PillButton { id: focusPill
                    visible: Notifications.focusMode
                    label: "Focus On"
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
            Row { width: parent.width; spacing: 8
                NcWidgetCard { id: ncClockCard
                    width: (parent.width - 8) / 2; height: 76
                    valueSize: 24
                    valueText: Qt.formatDateTime(new Date(),
                                                 "h:mm AP")
                    labelText: "Clock" }
                NcWidgetCard { id: ncCalCard
                    width: (parent.width - 8) / 2; height: 76
                    valueSize: 24; interactive: true
                    valueText: Qt.formatDateTime(new Date(), "d")
                    labelText: Qt.formatDateTime(
                        new Date(), "dddd \u00b7 MMMM")
                    accessibleName:
                        "Calendar. Press to edit widgets."
                    onActivated: {
                        ShellState.notificationsOpen = false
                        ShellState.widgetsOpen = true } }
            }
            Row { id: ncWeatherRow
                width: parent.width; spacing: 8
                visible: !!win.weather.available
                height: visible ? 64 : 0
                NcWidgetCard { width: parent.width
                    height: 64; interactive: true
                    valueText: win.weatherTemp(win.weather.temp)
                    labelText: win.weather.name || ""
                    accessibleName:
                        "Weather, " + win.weather.name + ", "
                        + win.weatherTemp(win.weather.temp)
                        + ". Open Weather"
                    onActivated: Apps.launchExec("glass-weather") }
            }
            Item { width: parent.width
                // 262 = header + clock/calendar row + weather
                // row + footer + spacings; without a real
                // forecast the weather row collapses, so the
                // list reclaims its 64 + 8 spacing.
                height: parent.height - 262
                        + (ncWeatherRow.visible ? 0 : 72)
                Flickable { id: flick; anchors.fill: parent; clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    contentHeight: groupCol.implicitHeight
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
                                           text: group.appName
                                                 + "  ·  " + group.itemCount
                                           color: win.floatMuted; elide: Text.ElideRight
                                           style: win.floatTextStyle
                                           styleColor: win.floatHalo
                                           width: parent.width - clearPill.width
                                           font.family: Theme.font; font.pixelSize: Theme.callout
                                           font.bold: true }
                                    PillButton { id: clearPill; label: "Clear"
                                        floating: true; compact: true
                                        backdropSurface: "notifications"
                                        accessibleName: "Clear "
                                            + group.appName
                                            + " notifications"
                                        onClicked: group.modelData.items[0].grouping === "Off"
                                            ? Notifications.dismiss(
                                                  group.modelData.items[0].id)
                                            : Notifications.dismissGroup(
                                                  group.appName) } }
                                Repeater { model: group.modelData.items
                                    NotificationCard { property bool glassPill: true
                                        required property var modelData
                                        required property int index
                                        staggerIndex: win.primed ? -1 : index
                                        width: group.width; item: modelData
                                        onCardClicked: {
                                            // Default action opens the app;
                                            // no default = stay in centre.
                                            if (Notifications.invokeDefaultAction(modelData.id))
                                                ShellState.notificationsOpen = false
                                        }
                                        onActionClicked: key =>
                                            Notifications.invokeAction(modelData.id, key)
                                        onDismissClicked: Notifications.dismiss(modelData.id)
                                        onSnoozeClicked: Notifications.snooze(modelData.id, 15) } }
                            } }
                    }
                }
                GlassScrollBar { target: flick
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom }
                Column { anchors.horizontalCenter: parent.horizontalCenter
                         anchors.top: parent.top; anchors.topMargin: 36
                         spacing: 10
                         visible: Notifications.count === 0
                    GlassUI.GlassIcon { name: "bell"; width: 34; height: 34
                        color: win.floatMuted; haloColor: win.floatHalo
                        anchors.horizontalCenter: parent.horizontalCenter }
                    Text { text: "No notifications"; color: win.floatMuted
                           style: win.floatTextStyle
                           styleColor: win.floatHalo
                           Accessible.role: Accessible.StaticText
                           Accessible.name: text
                           font.family: Theme.font; font.pixelSize: Theme.fontSize
                           font.weight: win.floatWeight
                           anchors.horizontalCenter: parent.horizontalCenter } }
            }
            Item { width: parent.width; height: 32
                PillButton { label: "Edit Widgets"
                             floating: true
                             backdropSurface: "notifications"
                             anchors.horizontalCenter: parent.horizontalCenter
                             accessibleName: "Edit Widgets"
                             onClicked: {
                                 ShellState.notificationsOpen = false
                                 ShellState.widgetsOpen = true } }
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
                PillButton { label: "Clear all"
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
               onActivated: ShellState.notificationsOpen = false }
    Shortcut { sequence: "Down"; enabled: win.open
               onActivated: win.scrollBy(56) }
    Shortcut { sequence: "Up"; enabled: win.open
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
        win.primed = false; primeTimer.restart()
        win.refreshCards(); win.refreshWeather()
        // onOpenChanged already rebuilt if items changed while
        // closed; rebuilding again here recreated every card.
        dateLine.tick()
    }
}
