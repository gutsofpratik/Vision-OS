pragma ComponentBehavior: Bound
import QtQuick
import QtQml
import QtQuick.Window
import GlassShell
// Widgets panel: clock, calendar, weather, battery. Edit mode hides /
// removes, reorders and resizes widgets; layout persists via QSettings
// (ShellPrefs). Honest data only: weather has no provider configured yet
// and says so (no invented temperature); battery appears only when the
// machine actually has one, otherwise the card says that too.
Window {
    id: win
    objectName: "widgets"
    // Settings ▸ Desktop & Dock ▸ Show widgets on Desktop (shared
    // customize/*): off means the panel does not open. Widget layout
    // itself (hide/reorder/resize) persists below via ShellPrefs.
    property bool enabledPref: true
    property bool open: ShellState.widgetsOpen && win.enabledPref
    function refreshPrefs() {
        var v = ShellPrefs.sharedGet(
            "customize/desktop-dock-show-widgets-on-desktop", "")
        win.enabledPref = v === "" || v === undefined || v === null
            ? true : (v === true || v === "true" || v === 1 || v === "1")
        if (!win.enabledPref) ShellState.widgetsOpen = false
    }
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() { win.refreshPrefs() } }
    visible: open || panel.opacity > 0.01
    color: "transparent"; flags: Qt.FramelessWindowHint
    width: 372; height: 720
    property bool editing: false
    property var layout: []
    property string clockText: ""
    property string dateText: ""
    property var calendarCells: []
    property var cellBuffer: []
    property string monthText: ""

    function defaults() {
        return [{ id: "clock", title: "Clock", visible: true, large: false },
                { id: "calendar", title: "Calendar", visible: true, large: false },
                { id: "weather", title: "Weather", visible: true, large: false },
                { id: "battery", title: "Battery", visible: true, large: false }]
    }
    function loadLayout() {
        var known = win.defaults(), byId = {}, i
        for (i = 0; i < known.length; ++i) byId[known[i].id] = known[i]
        var out = []
        try {
            var saved = JSON.parse(ShellPrefs.getString("widgets/layout", "[]"))
            for (i = 0; i < saved.length; ++i) {
                var base = byId[saved[i].id]
                if (!base) continue
                out.push({ id: base.id, title: base.title,
                           visible: saved[i].visible !== false,
                           large: saved[i].large === true })
                delete byId[base.id]
            }
        } catch (e) { out = [] }
        for (i = 0; i < known.length; ++i)
            if (byId[known[i].id]) out.push(known[i])
        win.layout = out
    }
    function saveLayout() {
        ShellPrefs.setString("widgets/layout", JSON.stringify(win.layout))
        win.layout = win.layout.slice() // re-trigger bindings after mutation
    }
    function shown() { return win.layout.filter(function(w) { return w.visible }) }
    function hidden() { return win.layout.filter(function(w) { return !w.visible }) }
    function mutate(id, fn) {
        for (var i = 0; i < win.layout.length; ++i)
            if (win.layout[i].id === id) { fn(win.layout[i], i); break }
        win.saveLayout()
    }
    function move(id, dir) {
        for (var i = 0; i < win.layout.length; ++i) {
            if (win.layout[i].id !== id) continue
            var j = i + dir
            if (j < 0 || j >= win.layout.length) return
            var tmp = win.layout[i]; win.layout[i] = win.layout[j]; win.layout[j] = tmp
            win.saveLayout(); return
        }
    }
    function cardHeight(w) {
        if (w.id === "calendar") return w.large ? 280 : 224
        if (w.id === "weather") return w.large ? 120 : 88
        if (w.id === "clock") return w.large ? 156 : 118
        return w.large ? 140 : 98
    }
    function refreshClock() {
        var now = new Date()
        win.clockText = Qt.formatDateTime(now, "h:mm AP")
        win.dateText = Qt.formatDateTime(now, "dddd, d MMMM yyyy")
        win.monthText = Qt.formatDateTime(now, "MMMM yyyy")
        var first = new Date(now.getFullYear(), now.getMonth(), 1)
        var days = new Date(now.getFullYear(), now.getMonth() + 1, 0).getDate()
        // Build into a var property: local [] of objects makes qmllint
        // infer void* (push warning) and index-assignment segfaults
        // qmlcachegen on Qt 6.4. Property var pushes cleanly.
        win.cellBuffer = []
        var i
        for (i = 0; i < first.getDay(); ++i) win.cellBuffer.push({ day: 0, today: false })
        for (i = 1; i <= days; ++i)
            win.cellBuffer.push({ day: i, today: i === now.getDate() })
        win.calendarCells = win.cellBuffer
    }
    Component.onCompleted: { win.refreshPrefs(); win.loadLayout(); win.refreshClock() }
    Timer { interval: 10000; running: true; repeat: true
            onTriggered: win.refreshClock() }

    GlassPanel { id: panel
        opacity: win.open ? 1 : 0
        scale: win.open ? 1 : 0.96
        transformOrigin: Item.TopRight
        transform: Translate { y: win.open ? 0 : -14
            Behavior on y { SpringAnimation { spring: Theme.springPanel
                damping: Theme.springDamping; epsilon: 0.1 } } }
        Behavior on opacity { NumberAnimation {
            duration: win.open ? Theme.panelInMs : Theme.panelOutMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.002 } } anchors.fill: parent; anchors.margins: 12
        anchors.topMargin: 40 // clear the 28px menu bar
        Column { anchors.fill: parent; anchors.margins: 16; spacing: 10
            Row { width: parent.width
                Text { text: "Widgets"; color: Theme.text
                       width: parent.width - editPill.width
                       font.family: Theme.font; font.pixelSize: 16; font.bold: true }
                PillButton { id: editPill; label: win.editing ? "Done" : "Edit"
                             primary: win.editing
                             onClicked: win.editing = !win.editing } }
            Item { width: parent.width; height: parent.height - 44
                Flickable { id: flick; anchors.fill: parent; clip: true
                    contentHeight: widgetCol.implicitHeight
                    Column { id: widgetCol; width: flick.width; spacing: 10
                        Repeater { model: win.shown()
                            Rectangle { id: card; required property var modelData
                                required property int index
                                width: widgetCol.width
                                property real entered: 0
                                opacity: entered
                                transform: Translate {
                                    y: (1 - card.entered) * 12 }
                                SequentialAnimation {
                                    PauseAnimation {
                                        duration: Math.min(card.index, 6) * 45 }
                                    NumberAnimation { target: card
                                        property: "entered"; from: 0; to: 1
                                        duration: 400
                                        easing.type: Easing.OutQuint }
                                    running: true }
                                height: win.cardHeight(card.modelData)
                                     + (win.editing ? 34 : 0)
                                Behavior on height { SpringAnimation {
                                    spring: Theme.springPanel
                                    damping: Theme.springDamping
                                    epsilon: 0.1 } }
                                radius: 22; color: Theme.card
                                border.color: Theme.hairline; border.width: 1
                                Column { anchors.fill: parent; anchors.margins: 14
                                         spacing: 4
                                    Text { text: card.modelData.title; color: Theme.muted
                                           font.family: Theme.font; font.pixelSize: 11
                                           font.bold: true }
                                    // Clock
                                    Text { visible: card.modelData.id === "clock"
                                           text: win.clockText; color: Theme.text
                                           font.family: Theme.font; font.weight: Font.Medium
                                           font.pixelSize: card.modelData.large ? 52 : 38 }
                                    Text { visible: card.modelData.id === "clock"
                                           text: win.dateText; color: Theme.muted
                                           font.family: Theme.font; font.pixelSize: 13 }
                                    // Calendar
                                    Text { visible: card.modelData.id === "calendar"
                                           text: win.monthText; color: Theme.text
                                           font.family: Theme.font; font.pixelSize: 14
                                           font.bold: true }
                                    Grid { visible: card.modelData.id === "calendar"
                                           columns: 7; spacing: 2
                                           Repeater { model: ["S","M","T","W","T","F","S"]
                                               Text { required property string modelData
                                                   width: 40; horizontalAlignment: Text.AlignHCenter
                                                   text: modelData; color: Theme.muted
                                                   font.family: Theme.font; font.pixelSize: 11 } }
                                           Repeater { model: win.calendarCells
                                               Rectangle { id: cell
                                                   required property var modelData
                                                   width: 40; height: 26; radius: 13
                                                   color: cell.modelData.today ? Theme.accent
                                                                          : "transparent"
                                                   Text { anchors.centerIn: parent
                                                       text: cell.modelData.day > 0
                                                             ? cell.modelData.day : ""
                                                       color: cell.modelData.today ? "white" : Theme.text
                                                       font.family: Theme.font; font.pixelSize: 12
                                                       font.bold: cell.modelData.today } } } }
                                    // Weather: honest placeholder, no fake data.
                                    Text { visible: card.modelData.id === "weather"
                                           width: parent.width; wrapMode: Text.Wrap
                                           text: "Open Weather to add a place."
                                           color: Theme.muted; font.family: Theme.font
                                           font.pixelSize: 12 }
                                    // Battery: only real readings.
                                    Text { visible: card.modelData.id === "battery"
                                           text: System.battery >= 0
                                                 ? System.battery + "%" : "Mains power"
                                           color: Theme.text; font.family: Theme.font
                                           font.bold: true
                                           font.pixelSize: card.modelData.large ? 40 : 30 }
                                    Rectangle { visible: card.modelData.id === "battery"
                                                           && System.battery >= 0
                                                width: parent.width; height: 8; radius: 4
                                                color: Theme.off
                                        Rectangle { height: parent.height; radius: 4
                                                    color: Theme.accent
                                                    width: parent.width
                                                           * Math.max(0, System.battery) / 100
                                                    Behavior on width {
                                                        SpringAnimation {
                                                            spring: Theme.springPanel
                                                            damping: Theme.springDamping
                                                            epsilon: 0.1 } } } }
                                    Text { visible: card.modelData.id === "battery"
                                                   && System.battery < 0
                                           width: parent.width; wrapMode: Text.Wrap
                                           text: "Plugged in."
                                           color: Theme.muted; font.family: Theme.font
                                           font.pixelSize: 12 }
                                    // Edit controls
                                    Row { visible: win.editing; spacing: 6; topPadding: 4
                                        PillButton { label: "Hide"
                                            onClicked: win.mutate(card.modelData.id,
                                                function(w) { w.visible = false }) }
                                        PillButton { label: card.modelData.large
                                                            ? "Small" : "Large"
                                            onClicked: win.mutate(card.modelData.id,
                                                function(w) { w.large = !w.large }) }
                                        PillButton { label: "Up"
                                            onClicked: win.move(card.modelData.id, -1) }
                                        PillButton { label: "Down"
                                            onClicked: win.move(card.modelData.id, 1) } }
                                }
                            } }
                        Text { visible: win.editing && win.hidden().length > 0
                               text: "Hidden widgets"; color: Theme.muted
                               font.family: Theme.font; font.pixelSize: 12
                               font.bold: true }
                        Repeater { model: win.editing ? win.hidden() : []
                            Row { id: hiddenRow; required property var modelData
                                width: widgetCol.width; spacing: 8
                                Text { text: hiddenRow.modelData.title; color: Theme.text
                                       width: parent.width - 70
                                       font.family: Theme.font; font.pixelSize: 13 }
                                PillButton { label: "Add"
                                    onClicked: win.mutate(hiddenRow.modelData.id,
                                        function(w) { w.visible = true }) } } }
                        Text { visible: win.shown().length === 0 && !win.editing
                               text: "All widgets are hidden."
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 12; wrapMode: Text.Wrap
                               width: widgetCol.width }
                    }
                }
            }
        }
    }
    Shortcut { sequence: "Escape"; enabled: win.open
               onActivated: ShellState.widgetsOpen = false }
    onVisibleChanged: {
        if (visible) { win.refreshClock(); System.refresh() }
        else win.editing = false
    }
}
