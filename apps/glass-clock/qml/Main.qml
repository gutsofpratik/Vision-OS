pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassClock

// Clock: World Clock / Alarms / Stopwatch / Timer, macOS-first.
// Real QTimeZone data + JSON persistence via the Clock backend.
// Alarms ring in the background via glass-alarmd when it is running
// (real status shown in the Alarms pane); the timer still rings only
// while this app is open -- stated in the UI, not faked.
GlassWindow {
    id: win
    width: 980; height: 680; minimumWidth: 900; minimumHeight: 600
    visible: true; title: qsTr("Clock")
    color: "transparent" // Liquid Glass body from GlassWindow
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
        if (Clock.timerSound) win.timerSound = Clock.timerSound
        if (Clock.lastTimerSeconds > 0) {
            win.timerTotal = Clock.lastTimerSeconds
            win.timerRemainingMs = Clock.lastTimerSeconds * 1000
        }
        var st = Clock.initialState()
        if (st === "alarm-new") { win.mode = "alarms"; win.openEditor(null) }
        else if (st === "addcity") { win.mode = "world"; win.addCityOpen = true }
        else if (st === "timer-sound") { win.mode = "timer"
            soundPop.openAt(soundBtn) }
        else if (st === "world" || st === "alarms"
                 || st === "stopwatch" || st === "timer")
            win.mode = st
        segSync.restart()
    }

    Timer { id: segSync; interval: 0
            onTriggered: { modeSeg._syncCells(); modeSeg._retargetPill(true) } }
    Timer { id: repeatSegSync; interval: 0
            onTriggered: { repeatSeg._syncCells(); repeatSeg._retargetPill(true) } }
    property string mode: "world"
    property int tick: 0
    readonly property int secTick: Math.floor(tick / 10)
    // World-clock rows/map only change per minute: rebuilding the
    // delegate model every second flickers hover state for nothing.
    readonly property int minTick: Math.floor(tick / 600)
    property string banner: ""
    property bool bannerIsAlarm: false

    // Stopwatch state (session only, like a real stopwatch).
    property real swElapsed: 0
    property bool swRunning: false
    property real swStart: 0
    property real swLapStart: 0
    property var laps: []            // [{n, lap, total}] newest first

    // Timer state (end-timestamp based, so pauses/drift stay honest).
    property int timerTotal: 300     // seconds
    property real timerRemainingMs: 300000
    property bool timerRunning: false
    property real timerEndAt: 0
    property string timerLabel: ""
    property string timerSound: "Radial (Default)"
    property bool addCityOpen: false
    function pad2(n) { return (n < 10 ? "0" : "") + n }
    function applyTimerFields() {
        if (win.timerRunning) return
        var secs = (parseInt(timerH.text) || 0) * 3600
                 + (parseInt(timerM.text) || 0) * 60
                 + (parseInt(timerS.text) || 0)
        if (secs > 0 && secs !== Math.ceil(win.timerRemainingMs / 1000)) {
            win.timerTotal = secs
            win.timerRemainingMs = secs * 1000
        }
    }

    // Alarm editor state.
    property bool editorOpen: false
    property string editingId: ""    // "" = new alarm
    property var editDays: [true, true, true, true, true, true, true]

    readonly property var dayNames: ["Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"]

    function fmtSw(ms) {
        var cs = Math.floor(ms / 10)
        var s = Math.floor(cs / 100)
        var h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60
        var out = (h > 0 ? h + ":" + (m < 10 ? "0" : "") : (m < 10 ? "0" : ""))
                + m + ":"
                + (s % 60 < 10 ? "0" : "") + (s % 60)
                + "." + (cs % 100 < 10 ? "0" : "") + (cs % 100)
        return out
    }
    function fmtTimer(ms) {
        var s = Math.ceil(ms / 1000)
        var h = Math.floor(s / 3600), m = Math.floor(s / 60) % 60
        return (h > 0 ? h + ":" + (m < 10 ? "0" : "") : "") + m + ":"
             + (s % 60 < 10 ? "0" : "") + (s % 60)
    }
    function repeatLabel(daysCsv) {
        if (daysCsv === "never") return qsTr("Never")
        if (!daysCsv || daysCsv.length === 0) return qsTr("Every day")
        if (daysCsv === "1,2,3,4,5") return qsTr("Weekdays")
        if (daysCsv === "6,7") return qsTr("Weekends")
        var parts = daysCsv.split(","), names = []
        for (var i = 0; i < parts.length; ++i)
            names.push(win.dayNames[parseInt(parts[i]) - 1])
        return names.join(" ")
    }
    function daysCsv() {
        var out = ""
        for (var i = 0; i < 7; ++i)
            if (win.editDays[i]) out += (out.length > 0 ? "," : "") + (i + 1)
        if (out.length === 0) return "never"
        return out === "1,2,3,4,5,6,7" ? "" : out
    }
    function openEditor(alarm) {
        win.editingId = alarm ? alarm.id : ""
        alarmTimeField.text = alarm ? alarm.time : "07:30"
        alarmLabelField.text = alarm ? (alarm.label || "") : ""
        var days = [false, false, false, false, false, false, false]
        if (!alarm)
            days = [false, false, false, false, false, false, false]
        else if (!alarm.days || alarm.days.length === 0)
            days = [true, true, true, true, true, true, true]
        else {
            var parts = alarm.days.split(",")
            for (var i = 0; i < parts.length; ++i)
                days[parseInt(parts[i]) - 1] = true
        }
        win.editDays = days
        win.editorOpen = true
        repeatSegSync.restart()
    }
    function saveEditor() {
        if (win.editingId.length > 0)
            Clock.editAlarm(win.editingId, alarmTimeField.text,
                            alarmLabelField.text, win.daysCsv())
        else
            Clock.addAlarm(alarmTimeField.text, alarmLabelField.text,
                           win.daysCsv())
        if (!Clock.error) win.editorOpen = false
    }
    function lapExtreme(which) { // "fast" | "slow" -> lap number or -1
        if (win.laps.length < 3) return -1
        var best = win.laps[0]
        for (var i = 1; i < win.laps.length; ++i) {
            if (which === "fast" && win.laps[i].lap < best.lap) best = win.laps[i]
            if (which === "slow" && win.laps[i].lap > best.lap) best = win.laps[i]
        }
        return best.n
    }

    Timer { interval: 100; repeat: true; running: true
        onTriggered: {
            win.tick++
            var due = Clock.dueAlarm()
            if (due.length > 0) {
                win.banner = due
                win.bannerIsAlarm = true
            }
            if (win.swRunning) win.swElapsed = Date.now() - win.swStart
            if (win.timerRunning) {
                win.timerRemainingMs = Math.max(0, win.timerEndAt - Date.now())
                if (win.timerRemainingMs <= 0) {
                    win.timerRunning = false
                    win.banner = win.timerLabel.length > 0
                        ? qsTr("Timer finished · %1").arg(win.timerLabel)
                        : qsTr("Timer finished")
                    win.bannerIsAlarm = false
                }
            }
        } }

    Timer { interval: 5000; repeat: true; running: true
            onTriggered: Clock.refreshDaemonStatus() }
    Shortcut { sequence: "Ctrl+1"; onActivated: win.mode = "world" }
    Shortcut { sequence: "Ctrl+2"; onActivated: win.mode = "alarms" }
    Shortcut { sequence: "Ctrl+3"; onActivated: win.mode = "stopwatch" }
    Shortcut { sequence: "Ctrl+4"; onActivated: win.mode = "timer" }

    // Pure content ground (white light / near-black dark); glass is
    // chrome only — floating sidebar + toolbar capsules float over it.
    Rectangle { anchors.fill: parent; radius: Theme.windowRadius
                color: Theme.content; z: -2 }

    // ---- Unified toolbar (ref): traffic lights, centred segmented,
    // + at the right (World/Alarms/Timers; none on Stopwatch).
    GlassToolbar {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; z: 2
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 16
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        GlassSegmented { id: modeSeg
            anchors.centerIn: parent
            options: [
                { label: qsTr("World Clock"), value: "world" },
                { label: qsTr("Alarms"), value: "alarms" },
                { label: qsTr("Stopwatch"), value: "stopwatch" },
                { label: qsTr("Timers"), value: "timer" } ]
            value: win.mode
            onChanged: function(v) { win.mode = v; win.addCityOpen = false } }
        GlassGroup { anchors.right: parent.right; anchors.rightMargin: 16
                     anchors.verticalCenter: parent.verticalCenter
                     visible: win.mode !== "stopwatch"
                     opacity: visible ? 1 : 0
            GlassIconButton {
                icon: "plus"
                label: win.mode === "world" ? qsTr("Add city")
                     : win.mode === "alarms" ? qsTr("Add alarm")
                     : qsTr("New timer")
                onClicked: {
                    if (win.mode === "alarms") win.openEditor(null)
                    else if (win.mode === "world") {
                        win.addCityOpen = !win.addCityOpen
                        if (win.addCityOpen) zoneSearch.forceActiveFocus() }
                    else { win.timerRunning = false
                           win.timerTotal = 900
                           win.timerRemainingMs = 900000
                           win.timerLabel = "" } } } }
    }

    // ---- Fired alarm / timer banner --------------------------------------
    GlassPanel {
        z: 5
        anchors.top: parent.top; anchors.topMargin: Theme.toolbarHeight + 12
        anchors.horizontalCenter: parent.horizontalCenter
        visible: win.banner.length > 0
        width: bannerRow.implicitWidth + 28; height: 44; radius: 22
        color: Qt.rgba(Theme.glassStrong.r, Theme.glassStrong.g, Theme.glassStrong.b, Math.max(0.96, Theme.glassStrong.a))
        opacity: visible ? 1 : 0
        scale: visible || Theme.reduceMotion ? 1 : Theme.popoverScaleFrom
        transformOrigin: Item.Top
        Behavior on opacity { NumberAnimation { duration: Theme.popoverInMs
                                                easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation { duration: Theme.reduceMotion ? 0
                                              : Theme.popoverInMs
                                              easing.type: Easing.OutCubic } }
        Row { id: bannerRow; anchors.centerIn: parent; spacing: 12
            GlassIcon { name: "bell"; width: 18; height: 18
                        color: Theme.accent
                        anchors.verticalCenter: parent.verticalCenter }
            Text { anchors.verticalCenter: parent.verticalCenter
                   text: win.banner; color: Theme.text
                   font.family: Theme.font; font.pixelSize: 14; font.weight: Font.DemiBold }
            GlassButton { visible: win.bannerIsAlarm; label: qsTr("Snooze 9 min")
                          anchors.verticalCenter: parent.verticalCenter
                          onClicked: { Clock.snoozeLastAlarm(); win.banner = "" } }
            GlassButton { label: qsTr("Dismiss"); primary: true
                          anchors.verticalCenter: parent.verticalCenter
                          onClicked: win.banner = "" } }
    }

    Item {
        anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
        anchors.bottomMargin: 8

        // ================= World Clock =================
        // Ref: full-width world map with day/night terminator on top,
        // city list below, + (toolbar) opens Add City search.
        Column {
            anchors.fill: parent; spacing: 0
            visible: win.mode === "world"
            opacity: visible ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
            Canvas { id: worldMap; width: parent.width
                     height: Math.round(parent.height * 0.54)
                property int t: win.minTick
                onTChanged: requestPaint()
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onPaint: {
                    var ctx = getContext("2d")
                    ctx.reset()
                    ctx.fillStyle = Theme.dark ? "#0a0a0c" : "#eef3f8"
                    ctx.fillRect(0, 0, width, height)
                    function X(lon) { return (lon + 180) / 360 * width }
                    function Y(lat) { return (78 - lat) / 140 * height }
                    // longitude graticule
                    ctx.strokeStyle = Theme.dark ? "rgba(255,255,255,0.07)"
                                                 : "rgba(0,0,0,0.07)"
                    ctx.lineWidth = 1
                    for (var lon = -150; lon <= 180; lon += 30) {
                        ctx.beginPath(); ctx.moveTo(X(lon), 0)
                        ctx.lineTo(X(lon), height); ctx.stroke() }
                    // Original coarse continent outlines (simplified
                    // polygons, drawn -- no map asset copied).
                    var land = [
                      [[-168,66],[-140,70],[-125,71],[-110,68],[-95,69],[-85,66],[-80,62],[-78,58],[-65,50],[-60,46],[-70,42],[-74,39],[-76,35],[-80,32],[-81,26],[-84,30],[-89,30],[-94,29],[-97,26],[-97,22],[-94,18],[-87,15],[-83,9],[-79,9],[-83,15],[-90,14],[-97,16],[-105,20],[-110,24],[-114,30],[-117,33],[-122,37],[-124,46],[-130,54],[-145,60],[-158,58],[-165,60]],
                      [[-79,9],[-72,12],[-64,10],[-52,5],[-44,-3],[-35,-8],[-39,-15],[-40,-22],[-48,-26],[-52,-33],[-58,-39],[-65,-41],[-65,-47],[-69,-52],[-71,-54],[-74,-50],[-73,-44],[-73,-37],[-71,-30],[-70,-20],[-75,-15],[-79,-8],[-80,-4],[-77,4]],
                      [[-6,35],[10,37],[20,32],[30,31],[34,28],[38,22],[43,12],[48,11],[51,12],[48,5],[42,-2],[40,-10],[38,-20],[35,-26],[31,-29],[26,-34],[19,-35],[16,-29],[14,-22],[12,-15],[13,-5],[9,0],[9,4],[-8,5],[-13,8],[-17,15],[-16,21],[-13,28],[-9,32]],
