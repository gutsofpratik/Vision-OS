pragma ComponentBehavior: Bound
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
    visible: open || panel.opacity > 0.01
    color: "transparent"; flags: Qt.FramelessWindowHint
    width: 372; height: 760 // one right column
    property var groups: []
    // Merged widgets (mac NC grammar): real Clock/Calendar/
    // Weather/Battery mini-cards live in this column; Edit
    // Widgets opens the full editor surface. Weather reads the
    // same System.weatherWidget() snapshot WidgetsPanel uses.
    property var weather: ({})
    function refreshWeather() { win.weather = System.weatherWidget() }
    function weatherTemp(c) {
        if (c === undefined || c === null) return "\u2014"
        return Math.round(win.weather.fahrenheit
                          ? c * 9 / 5 + 32 : c) + "\u00b0" }
    // Card stagger plays on open only; a dismiss/arrival while open
    // rebuilds the list and must not replay it for every card.
    property bool primed: true
    Timer { id: primeTimer; interval: 750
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

    GlassPanel { id: panel; color: "transparent"; borderColor: "transparent"; shadow: false; material: false
        // Settings > Mouse > Swipe between pages: horizontal
        // scrolling pages to the neighbouring shell panel
        // (ShellState.noteHorizontalScroll); vertical wheel is
        // left unaccepted so lists keep scrolling.
        WheelHandler { enabled: win.open && Theme.mouseSwipePages
            onWheel: event => {
                var horizontal = Math.abs(event.angleDelta.x)
                    > Math.abs(event.angleDelta.y)
                event.accepted = horizontal
                if (horizontal)
                    ShellState.noteHorizontalScroll(
                        event.angleDelta.x) } }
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
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout } }
                PillButton { id: focusPill
                    visible: Notifications.focusMode
                    label: "Focus On"
                    accessibleDescription: Notifications.focusMode
                        ? "Banners are held. Press to turn Focus off."
                        : "Press to hold banners with Focus."
                    primary: Notifications.focusMode
                    onClicked: Notifications.setFocusMode(
                                   !Notifications.focusMode) } }
            // Merge direction (mac NC): date, widgets, then
            // notifications in ONE column. Compact widget cards
            // live here; Edit Widgets opens the full editor.
            Row { width: parent.width; spacing: 8
                Rectangle { width: (parent.width - 8) / 2; height: 76
                    property bool glassPill: true
                    radius: 20; color: Theme.card
                    border.color: Theme.hairline; border.width: 1
                    Column { anchors.fill: parent; anchors.margins: 12
                             spacing: 2
                        Text { id: ncClock; color: Theme.text
                               font.family: Theme.font
                               font.pixelSize: 24
                               font.weight: Font.Medium
                               function tick() { text =
                                   Qt.formatDateTime(new Date(),
                                                     "h:mm AP") }
                               Component.onCompleted: tick() }
                        Text { text: "Clock"
                               color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.callout } } }
                Rectangle { width: (parent.width - 8) / 2; height: 76
                    property bool glassPill: true
                    radius: 20; color: Theme.card
                    border.color: Theme.hairline; border.width: 1
                    Accessible.role: Accessible.Button
                    Accessible.name: "Calendar. Press to edit widgets."
                    Accessible.onPressAction: {
                        ShellState.notificationsOpen = false
                        ShellState.widgetsOpen = true }
                    Column { anchors.fill: parent; anchors.margins: 12
                             spacing: 2
                        Text { id: ncCalDay; color: Theme.text
                               font.family: Theme.font
                               font.pixelSize: 24
                               font.weight: Font.Medium
                               function tick() { text = Qt.formatDateTime(
                                   new Date(), "d") }
                               Component.onCompleted: tick() }
                        Text { id: ncCalSub
                               text: Qt.formatDateTime(
                                   new Date(), "dddd · MMMM")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.callout
                               elide: Text.ElideRight
                               width: parent.width } }
                    MouseArea { anchors.fill: parent
                        onClicked: {
                            ShellState.notificationsOpen = false
                            ShellState.widgetsOpen = true } } }
            }
            Row { width: parent.width; spacing: 8
                Rectangle { width: (parent.width - 8) / 2; height: 64
                    property bool glassPill: true
                    radius: 20; color: Theme.card
                    border.color: Theme.hairline; border.width: 1
                    Accessible.role: Accessible.Button
                    Accessible.name: win.weather.available
                        ? "Weather, " + win.weather.name + ", "
                          + win.weatherTemp(win.weather.temp)
                          + ". Open Weather"
                        : "Weather. Open Weather to add a place"
                    Accessible.onPressAction: Apps.launchExec("glass-weather")
                    Column { anchors.fill: parent; anchors.margins: 12
                             spacing: 2
                        Text { text: win.weather.available
                                     ? win.weatherTemp(win.weather.temp)
                                     : "\u2014"
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: 20
                               font.weight: Font.Medium }
                        Text { text: win.weather.available
                                     ? win.weather.name : "Weather"
                               color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.callout
                               elide: Text.ElideRight
                               width: parent.width } }
                    MouseArea { anchors.fill: parent
                        onClicked: Apps.launchExec("glass-weather") } }
                Rectangle { width: (parent.width - 8) / 2; height: 64
                    property bool glassPill: true
                    radius: 20; color: Theme.card
                    border.color: Theme.hairline; border.width: 1
                    Accessible.role: Accessible.Button
                    Accessible.name: System.battery >= 0
                        ? "Battery " + System.battery
                          + " percent. Press to edit widgets."
                        : "Mains power. Press to edit widgets."
                    Accessible.onPressAction: {
                        ShellState.notificationsOpen = false
                        ShellState.widgetsOpen = true }
                    Column { anchors.fill: parent; anchors.margins: 12
                             spacing: 2
                        Text { text: System.battery >= 0
                                     ? System.battery + "%" : "Mains"
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: 20
                               font.weight: Font.Medium }
                        Text { text: "Battery"
                               color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.callout } }
                    MouseArea { anchors.fill: parent
                        onClicked: {
                            ShellState.notificationsOpen = false
                            ShellState.widgetsOpen = true } } } }
            Item { width: parent.width; height: parent.height - 262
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
                                           color: Theme.muted; elide: Text.ElideRight
                                           width: parent.width - clearPill.width
                                           font.family: Theme.font; font.pixelSize: Theme.callout
                                           font.bold: true }
                                    PillButton { id: clearPill; label: "Clear"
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
                        color: Theme.muted
                        anchors.horizontalCenter: parent.horizontalCenter }
                    Text { text: "No notifications"; color: Theme.muted
                           Accessible.role: Accessible.StaticText
                           Accessible.name: text
                           font.family: Theme.font; font.pixelSize: Theme.fontSize
                           anchors.horizontalCenter: parent.horizontalCenter } }
            }
            Item { width: parent.width; height: 32
                PillButton { label: "Edit Widgets"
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
                       color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.subhead
                       anchors.left: parent.left
                       anchors.verticalCenter: parent.verticalCenter }
                PillButton { label: "Clear all"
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
            onTriggered: { dateLine.tick(); ncClock.tick()
                           ncCalDay.tick(); win.refreshWeather()
                           var now = new Date()
                           interval = 60000
                               - (now.getSeconds() * 1000
                                  + now.getMilliseconds()) + 50 } }
    onVisibleChanged: if (visible) {
        win.primed = false; primeTimer.restart()
        win.refreshWeather()
        // onOpenChanged already rebuilt if items changed while
        // closed; rebuilding again here recreated every card.
        dateLine.tick()
    }
}
