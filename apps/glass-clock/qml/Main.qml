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
