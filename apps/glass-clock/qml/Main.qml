import QtQuick
import QtQuick.Window
import GlassUI
import GlassClock

// Clock: World Clock / Alarms / Stopwatch / Timer, macOS-first.
// Real QTimeZone data + JSON persistence via the Clock backend.
// Alarms and the countdown timer ring in the background via
// glass-alarmd when it is running (real status shown in the
// Alarms pane; the in-app timer ring stays silent then, so it
// never rings twice). Without the daemon the timer rings only
// while this app is open and is reported on relaunch -- stated
// in the UI, not faked.
GlassWindow {
    id: win
    // True when no control holds keyboard focus (root item / no
    // Accessible role), so bare-key shortcuts may fire; a focused
    // button/field/segmented owns Space/Return/arrows instead
    // (Shortcut otherwise wins over the focused item's Keys).
    function focusIsBare() { return win.roleOf(win.activeFocusItem)
                                    === Accessible.NoRole }
    // Tabbing a list used to walk focus below its Flickable fold
    // (remove/edit/toggle buttons clipped); reveal the control.
    function revealIn(flick, col) {
        var item = win.activeFocusItem
        if (!item) return
        for (var n = item; n; n = n.parent)
            if (n === col) {
                var y = item.mapToItem(col, 0, 0).y
                if (y < flick.contentY)
                    flick.contentY = Math.max(0, y - 8)
                else if (y + item.height
                         > flick.contentY + flick.height)
                    flick.contentY = y + item.height
                                     - flick.height + 8
                return
            }
    }
    onActiveFocusItemChanged: {
        win.revealIn(cityFlick, cityCol)
        win.revealIn(alarmFlick, alarmCol)
        win.revealIn(suggFlick, suggCol)
    }
    function roleOf(item: Item): int {
        // qmllint disable plugin
        return item ? item.Accessible.role : Accessible.NoRole
        // qmllint enable plugin
    }
    width: 860; height: 620; minimumWidth: 760; minimumHeight: 540
    visible: true; title: qsTr("Clock")
    color: "transparent" // Liquid Glass body from GlassWindow
    Component.onCompleted: {
        // Follows system appearance like every other app (light
        // face/map palette below); dark video frame is the
        // dark-mode face, not a pin.
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        if (Clock.timerSound) win.timerSound = Clock.timerSound
        var sw = Clock.stopwatch
        if (sw && (sw.running || sw.elapsedMs > 0)) {
            win.swElapsed = sw.elapsedMs
            win.swLapStart = sw.lapStartMs
            win.laps = sw.laps || []
            win.swRunning = sw.running
            win.swStart = sw.anchorMs > 0 ? sw.anchorMs
                                          : Date.now() - sw.elapsedMs
        }
        var tm = Clock.timer
        if (tm && tm.totalSeconds > 0) {
            // A running timer kept counting while Clock was
            // closed; one that expired meanwhile comes back
            // finished -- reported here, rung only if it ended
            // within the last minute (never hours late).
            win.timerTotal = tm.totalSeconds
            win.timerRemainingMs = tm.remainingMs
            win.timerLabel = tm.label || ""
            timerLabelField.text = win.timerLabel
            win.timerFinished = tm.finished === true
            if (tm.running) {
                win.timerEndAt = tm.endAtMs
                win.timerRunning = true
            } else if (win.timerFinished) {
                win.banner = win.timerLabel.length > 0
                    ? qsTr("Timer finished · %1").arg(win.timerLabel)
                    : qsTr("Timer finished")
                win.bannerIsAlarm = false
                if (Date.now() - tm.endAtMs < 60000
                        && !Clock.daemonRunning)
                    Clock.playTimerSound()
            }
        } else if (Clock.lastTimerSeconds > 0) {
            win.timerTotal = Clock.lastTimerSeconds
            win.timerRemainingMs = Clock.lastTimerSeconds * 1000
        }
        var st = Clock.initialState()
        if (st === "alarm-new") { win.mode = "alarms"; win.openEditor(null) }
        else if (st === "addcity") { win.mode = "world"; win.addCityOpen = true }
        else if (st === "timer-sound") { win.mode = "timer"
            soundPop.openAt(soundBtn) }
        else if (st === "sleep") win.mode = "alarms"
        else if (st === "world" || st === "alarms"
                 || st === "stopwatch" || st === "timer")
            win.mode = st
        // Screenshot QA hook (inert in normal use): running timer ring.
        if (Qt.application.arguments.indexOf("--timer-ring") >= 0) {
            win.mode = "timer"; win.timerTotal = 900
            win.timerRemainingMs = 754000
            win.timerEndAt = Date.now() + win.timerRemainingMs
            win.timerRunning = true; win.timerFinished = false
        }
    }

    property string mode: "world"
    property int tick: 0
    // Wall-clock values, tick is only the re-evaluation trigger:
    // the timer below slows/stops when hidden or inactive, and a
    // tick-count-derived minute would go stale across that gap.
    readonly property int secTick: (win.tick, Math.floor(Date.now() / 1000))
    // World-clock rows/map only change per minute: rebuilding the
    // delegate model every second flickers hover state for nothing.
    readonly property int minTick: (win.tick, Math.floor(Date.now() / 60000))
    // 100ms only where centiseconds / the timer ring are on screen.
    readonly property bool tickFast: (win.swRunning && win.mode === "stopwatch")
                                  || (win.timerRunning && win.mode === "timer")
    onActiveChanged: if (win.active) win.tick++
    onVisibilityChanged: if (win.visibility !== Window.Minimized) win.tick++
    property string banner: ""
    property bool bannerIsAlarm: false
    property int pendingAlarmVolume: 80
    function alarmSoundLabel(name) {
        return name === "glass-chime" ? qsTr("Glass Chime")
             : name === "glass-pulse" ? qsTr("Glass Pulse")
             : name === "none" ? qsTr("None")
             : qsTr("Glass Dawn (Default)")
    }

    // Sleep Schedule helpers. Days are wake-up days; "" = every day.
    function sleepDayOn(index) { // 0=Mon .. 6=Sun
        if (!Clock.sleepDays || Clock.sleepDays.length === 0) return true
        return Clock.sleepDays.split(",").indexOf(String(index + 1)) >= 0
    }
    function saveSleep(enabled) {
        Clock.saveSleepSchedule(enabled, bedtimeField.text,
                                wakeField.text, Clock.sleepDays)
        if (Clock.error) { // rejected: show the stored values again
            bedtimeField.text = Clock.bedtime
            wakeField.text = Clock.wakeTime
        }
    }
    // Live commit once both fields hold a complete HH:mm (GlassTextField
    // has no editing-finished signal, and its root never holds focus --
    // the inner input does). No reset on rejection here: the error line
    // explains, and the next keystroke can still fix the pair.
    function saveSleepLive() {
        var hhmm = /^([01][0-9]|2[0-3]):[0-5][0-9]$/
        if (hhmm.test(bedtimeField.text) && hhmm.test(wakeField.text))
            Clock.saveSleepSchedule(Clock.sleepEnabled, bedtimeField.text,
                                    wakeField.text, Clock.sleepDays)
    }
    function toggleSleepDay(index) {
        var days = ""
        for (var i = 0; i < 7; ++i)
            if (win.sleepDayOn(i) !== (i === index))
                days += (days.length > 0 ? "," : "") + (i + 1)
        Clock.saveSleepSchedule(Clock.sleepEnabled, bedtimeField.text,
                                wakeField.text, days)
        if (Clock.error) {
            bedtimeField.text = Clock.bedtime
            wakeField.text = Clock.wakeTime
        }
    }

    // Per-day sleep overrides: select a day to give it its own
    // bedtime/wake pair, switch it off, or return it to the base
    // schedule above. 0 = no day selected (editor collapsed).
    property int sleepEditDay: 0   // 1=Mon .. 7=Sun
    function sleepDayEntry(day) {
        var list = Clock.sleepPerDay
        for (var i = 0; i < list.length; ++i)
            if (list[i].day === day) return list[i]
        return null
    }
    function sleepDayMode(day) {
        var e = win.sleepDayEntry(day)
        return e ? e.mode : "default"
    }
    function selectSleepDay(day) {
        win.sleepEditDay = win.sleepEditDay === day ? 0 : day
        if (win.sleepEditDay > 0) {
            var e = win.sleepDayEntry(day)
            if (e) {
                sleepDayBedField.text = e.bedtime
                sleepDayWakeField.text = e.wakeTime
            }
        }
    }
    function saveSleepDayMode(mode) {
        if (win.sleepEditDay < 1) return
        Clock.saveSleepDay(win.sleepEditDay, mode,
                           sleepDayBedField.text,
                           sleepDayWakeField.text)
    }
    // Live commit like the base fields: once both hold a complete
    // HH:mm and the day is custom, the pair saves as typed.
    function saveSleepDayLive() {
        if (win.sleepEditDay < 1
                || win.sleepDayMode(win.sleepEditDay) !== "custom")
            return
        var hhmm = /^([01][0-9]|2[0-3]):[0-5][0-9]$/
        if (hhmm.test(sleepDayBedField.text)
                && hhmm.test(sleepDayWakeField.text))
            Clock.saveSleepDay(win.sleepEditDay, "custom",
                               sleepDayBedField.text,
                               sleepDayWakeField.text)
    }

    // Meeting-time converter (World Clock pane): one typed wall
    // time in the local or a saved city, stated in every saved
    // city. The backend owns the conversion (DST gap refused,
    // fall-back overlap noted); QML only holds the inputs.
    property string meetingSource: "" // "" = local zone
    property var meetingResult: null
    function meetingSourceId() {
        return win.meetingSource.length > 0 ? win.meetingSource
                                            : Clock.localZoneName() }
    function refreshMeeting() {
        if (!meetingDateField || !meetingTimeField) return
        // Only convert complete shapes; a half-typed date is not
        // an error yet. Real-but-impossible dates (30 Feb) and
        // DST-gap times come back as the backend's refusal.
        if (!/^\d{4}-\d{2}-\d{2}$/.test(meetingDateField.text)
                || !/^([01][0-9]|2[0-3]):[0-5][0-9]$/
                       .test(meetingTimeField.text)) {
            win.meetingResult = null
            return
        }
        win.meetingResult = Clock.meetingTimes(
            meetingDateField.text, meetingTimeField.text,
            win.meetingSourceId())
    }
    Connections { target: Clock
        function onChanged() {
            // A removed source city falls back to local; a zone
            // add/remove re-states the same meeting time.
            if (win.meetingSource.length > 0
                    && Clock.zones.indexOf(win.meetingSource) < 0)
                win.meetingSource = ""
            win.refreshMeeting() } }

    // Stopwatch state, persisted via the backend on every change:
    // a running stopwatch keeps counting while Clock is closed
    // (wall-clock anchor), laps survive relaunch, Reset clears it.
    property real swElapsed: 0
    property bool swRunning: false
    property real swStart: 0
    property real swLapStart: 0
    property var laps: []            // [{n, lap, total}] newest first
    function saveStopwatch() {
        Clock.saveStopwatch(win.swRunning, win.swElapsed,
                            win.swRunning ? win.swStart : 0,
                            win.swLapStart, win.laps)
    }
    // One start/pause path for the button and Space.
    function toggleStopwatch() {
        if (win.swRunning) {
            win.swElapsed = Date.now() - win.swStart
            win.swRunning = false
        } else {
            win.swStart = Date.now() - win.swElapsed
            win.swRunning = true
        }
        win.saveStopwatch()
    }
    function lapOrResetStopwatch() {
        if (win.swRunning) {
            win.swElapsed = Date.now() - win.swStart
            var lap = win.swElapsed - win.swLapStart
            win.swLapStart = win.swElapsed
            win.laps = [{ n: win.laps.length + 1, lap: lap,
                          total: win.swElapsed }].concat(win.laps)
        } else {
            win.swElapsed = 0; win.swLapStart = 0; win.laps = []
        }
        win.saveStopwatch()
    }

    // Timer state (end-timestamp based, so pauses/drift stay honest).
    property int timerTotal: 300     // seconds
    property real timerRemainingMs: 300000
    property bool timerRunning: false
    // Running / paused-mid / finished timers show the orange ring
    // (video 16:48) instead of the setup fields.
    readonly property bool timerActive: win.timerRunning
        || win.timerFinished
        || (win.timerRemainingMs > 0
            && win.timerRemainingMs < win.timerTotal * 1000)
    property bool timerFinished: false
    property real timerEndAt: 0
    property string timerLabel: ""
    property string timerSound: "glass-dawn"
    property bool addCityOpen: false
    function pad2(n) { return (n < 10 ? "0" : "") + n }
    // One save path for every timer transition (start, pause,
    // cancel, finish, preset, field edit, new timer), so the
    // persisted state can never drift from what is on screen.
    function saveTimer() {
        Clock.saveTimer(win.timerRunning, win.timerFinished,
                        win.timerTotal, win.timerRemainingMs,
                        win.timerRunning || win.timerFinished
                            ? win.timerEndAt : 0,
                        win.timerLabel)
    }
    function applyTimerFields() {
        if (win.timerRunning) return
        var secs = (parseInt(timerH.text) || 0) * 3600
                 + (parseInt(timerM.text) || 0) * 60
                 + (parseInt(timerS.text) || 0)
        if (secs > 0 && secs !== Math.ceil(win.timerRemainingMs / 1000)) {
            win.timerTotal = secs
            win.timerRemainingMs = secs * 1000
            win.timerFinished = false
            win.saveTimer()
        }
    }

    // One start/pause path for the button, Space and Recents, so a
    // started timer is always recorded the same way.
    function startOrPauseTimer() {
        if (win.timerRunning) {
            win.timerRemainingMs = Math.max(0, win.timerEndAt - Date.now())
            win.timerRunning = false
            win.timerFinished = win.timerRemainingMs <= 0
            win.saveTimer()
            return
        }
        win.applyTimerFields()
        if (win.timerRemainingMs <= 0)
            win.timerRemainingMs = win.timerTotal * 1000
        win.timerFinished = false
        win.timerEndAt = Date.now() + win.timerRemainingMs
        win.timerRunning = true
        Clock.recordTimerUse(win.timerTotal, win.timerLabel)
        win.saveTimer()
    }
    function startRecentTimer(recent) {
        if (win.timerRunning) return
        win.timerTotal = recent.seconds
        win.timerRemainingMs = recent.seconds * 1000
        win.timerLabel = recent.label || ""
        timerLabelField.text = win.timerLabel
        win.startOrPauseTimer()
    }

    // Alarm editor state.
    property bool editorOpen: false
    property string editingId: ""    // "" = new alarm
    property var editDays: [true, true, true, true, true, true, true]

    readonly property color success: Theme.dark ? "#30d158" : "#1a7f37"
    // Clock is orange end-to-end; Start is the bright system
    // green with dark ink (white on bright green fails contrast).
    readonly property color clockOrange: Theme.dark ? "#ff9f0a" : "#b25e00"
    readonly property color startGreen: "#1da851"
    readonly property var dayNames: ["Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun"]
    // Two-letter chip labels: single letters made Tue/Thu and
    // Sat/Sun indistinguishable at a glance.
    readonly property var dayShort: ["Mo", "Tu", "We", "Th", "Fr", "Sa", "Su"]
    component AnalogFace: Canvas {
        property string timeText: "00:00" // HH:mm
        property int tick: win.minTick
        width: 46; height: 46
        onTimeTextChanged: requestPaint()
        onTickChanged: requestPaint()
        onPaint: {
            var ctx = getContext("2d"); ctx.reset()
            var cx = width / 2, cy = height / 2, r = width / 2 - 1
            ctx.fillStyle = Theme.dark ? "#f2f2f5" : "#ffffff"
            ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2); ctx.fill()
            ctx.strokeStyle = Theme.dark ? "rgba(0,0,0,0.25)" : "rgba(0,0,0,0.18)"
            ctx.lineWidth = 1; ctx.stroke()
            ctx.fillStyle = "#1c1c20"; ctx.font = "600 7px Inter"
            ctx.textAlign = "center"; ctx.textBaseline = "middle"
            for (var n = 1; n <= 12; ++n) {
                var a = n * Math.PI / 6 - Math.PI / 2
                ctx.fillText(String(n), cx + Math.cos(a) * (r - 7),
                             cy + Math.sin(a) * (r - 7)) }
            var parts = timeText.split(":")
            var hh = parseInt(parts[0]) % 12, mm = parseInt(parts[1])
            function hand(angle, len, w, col) {
                ctx.strokeStyle = col; ctx.lineWidth = w
                ctx.lineCap = "round"; ctx.beginPath()
                ctx.moveTo(cx, cy)
                ctx.lineTo(cx + Math.cos(angle) * len,
                           cy + Math.sin(angle) * len); ctx.stroke() }
            hand((hh + mm / 60) * Math.PI / 6 - Math.PI / 2, r - 14, 2.4, "#1c1c20")
            hand(mm * Math.PI / 30 - Math.PI / 2, r - 9, 1.6, "#1c1c20")
            ctx.fillStyle = "#e5484d"
            ctx.beginPath(); ctx.arc(cx, cy, 2, 0, Math.PI * 2); ctx.fill()
        } }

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
        alarmTimeField.forceActiveFocus()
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

    // Gated on visibility/activity: a hidden/minimised/inactive
    // Clock must not wake 10x/s forever. A running stopwatch/timer
    // keeps it alive while inactive (finish banner + ring); alarms
    // ring via glass-alarmd in the background, the banner lands on
    // return via the tick bump in onActiveChanged above.
    Timer { interval: win.tickFast ? 100 : 1000; repeat: true
        running: win.visible && win.visibility !== Window.Minimized
                 && (win.active || win.swRunning || win.timerRunning)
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
                    win.timerFinished = true
                    win.saveTimer()
                    win.banner = win.timerLabel.length > 0
                        ? qsTr("Timer finished · %1").arg(win.timerLabel)
                        : qsTr("Timer finished")
                    win.bannerIsAlarm = false
                    // Daemon rings + notifies; no double ring.
                    if (!Clock.daemonRunning) Clock.playTimerSound()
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
    Rectangle { anchors.fill: parent; color: Theme.content; z: -2
                radius: win.chromeActive ? Theme.windowRadius : 0 }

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
            label: qsTr("Clock mode")
            anchors.centerIn: parent
            options: [
                { label: qsTr("World Clock"), value: "world" },
                { label: qsTr("Alarms"), value: "alarms" },
                { label: qsTr("Stopwatch"), value: "stopwatch" },
                { label: qsTr("Timers"), value: "timer" } ]
            value: win.mode
            onChanged: function(v) { win.mode = v; win.addCityOpen = false } }
        // Bare + at rest (reference), no capsule group.
        Item { anchors.right: parent.right; anchors.rightMargin: 16
                     anchors.verticalCenter: parent.verticalCenter
                     width: plusBtn.implicitWidth
                     height: plusBtn.implicitHeight
                     visible: win.mode !== "stopwatch"
                     opacity: visible ? 1 : 0
            GlassIconButton { id: plusBtn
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
                           win.timerFinished = false
                           Clock.stopTimerSound()
                           win.timerTotal = 900
                           win.timerRemainingMs = 900000
                           win.timerLabel = ""
                           timerLabelField.text = ""
                           win.saveTimer() } } } }
    }

    // ---- Fired alarm / timer banner --------------------------------------
    Rectangle { z: 4; visible: win.banner.length > 0
        anchors.top: parent.top; anchors.topMargin: Theme.toolbarHeight + 22
        anchors.horizontalCenter: parent.horizontalCenter
        width: bannerPanel.width - 24; height: bannerPanel.height - 8
        radius: bannerPanel.radius; color: Theme.shadowSoft
        opacity: bannerPanel.opacity; scale: bannerPanel.scale
        transformOrigin: Item.Top }
    GlassPanel { id: bannerPanel
        z: 5
        anchors.top: parent.top; anchors.topMargin: Theme.toolbarHeight + 12
        anchors.horizontalCenter: parent.horizontalCenter
        visible: win.banner.length > 0
        width: Math.min(bannerRow.implicitWidth + 28, parent.width - 32)
        height: 44; radius: height / 2
        color: Theme.panelColor
        opacity: visible ? 1 : 0
        scale: visible || Theme.reduceMotion ? 1 : Theme.popoverScaleFrom
        transformOrigin: Item.Top
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs
                                         : Theme.popoverInMs
                                                easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation { duration: Theme.reduceMotion ? 0
                                              : Theme.popoverInMs
                                              easing.type: Easing.OutCubic } }
        Row { id: bannerRow; anchors.centerIn: parent; spacing: 12
            GlassIcon { name: "bell"; width: 18; height: 18
                        color: win.clockOrange
                        anchors.verticalCenter: parent.verticalCenter }
            Text { anchors.verticalCenter: parent.verticalCenter
                   width: Math.min(implicitWidth, win.width - 340)
                   elide: Text.ElideRight
                   text: win.banner; color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.title3; font.weight: Font.DemiBold }
            GlassButton { visible: win.bannerIsAlarm; label: qsTr("Snooze 9 min")
                          anchors.verticalCenter: parent.verticalCenter
                          onClicked: { Clock.snoozeLastAlarm(); win.banner = "" } }
            GlassButton { label: qsTr("Dismiss"); primary: true
                          anchors.verticalCenter: parent.verticalCenter
                          onClicked: { if (!win.bannerIsAlarm)
                                           Clock.stopTimerSound()
                                       win.banner = "" } } }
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
                     height: Math.round(parent.height * 0.62)
                     Accessible.role: Accessible.StaticText // Accessible.Image is Qt 6.5+; undefined on 6.4
                     Accessible.name: qsTr("World map with day and night terminator")
                     Accessible.description: qsTr("City times are listed below the map.")
                property int t: win.minTick
                property bool darkNow: Theme.dark
                onDarkNowChanged: requestPaint()
                onTChanged: requestPaint()
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onPaint: {
                    var ctx = getContext("2d")
                    ctx.reset()
                    ctx.fillStyle = Theme.dark ? "#000000" : "#eef3f8"
                    ctx.fillRect(0, 0, width, height)
                    function X(lon) { return (lon + 180) / 360 * width }
                    function Y(lat) { return (82 - lat) / 152 * height }
                    // longitude graticule
                    ctx.strokeStyle = Theme.dark ? "rgba(255,255,255,0.05)"
                                                 : "rgba(0,0,0,0.07)"
                    ctx.lineWidth = 1
                    for (var lon = -150; lon <= 180; lon += 30) {
                        ctx.beginPath(); ctx.moveTo(X(lon), 0)
                        ctx.lineTo(X(lon), height); ctx.stroke() }
                    // Original coarse continent outlines (simplified
                    // polygons, drawn -- no map asset copied).
                    var land = [
                      [[-168,66],[-161,70],[-152,71],[-141,70],[-133,69],[-125,70],[-117,69],[-110,68],[-102,69],[-95,69],[-92,66],[-94,63],[-92,58],[-85,66],[-82,66],[-78,62],[-77,58],[-80,55],[-79,51],[-76,49],[-70,46],[-66,45],[-60,46],[-65,44],[-70,42],[-74,40],[-76,37],[-76,35],[-79,33],[-81,31],[-81,26],[-82,28],[-84,30],[-87,30],[-89,30],[-92,30],[-94,30],[-97,28],[-97,26],[-97,22],[-96,19],[-94,18],[-91,19],[-90,21],[-87,21],[-88,16],[-86,13],[-83,9],[-79,9],[-78,7],[-83,9],[-86,13],[-90,14],[-92,15],[-95,16],[-97,16],[-102,18],[-105,20],[-108,23],[-110,24],[-112,29],[-114,31],[-117,33],[-120,35],[-122,37],[-124,40],[-124,46],[-127,50],[-131,55],[-136,58],[-145,60],[-152,60],[-158,58],[-162,61],[-165,60],[-168,66]],
                      [[-79,9],[-75,11],[-72,12],[-68,11],[-64,10],[-60,8],[-55,6],[-52,5],[-50,0],[-44,-3],[-38,-5],[-35,-8],[-37,-12],[-39,-15],[-40,-20],[-42,-23],[-48,-26],[-52,-33],[-54,-35],[-58,-39],[-62,-39],[-65,-41],[-65,-45],[-67,-49],[-69,-52],[-71,-54],[-74,-52],[-74,-48],[-73,-44],[-73,-37],[-72,-33],[-71,-30],[-70,-24],[-70,-19],[-75,-15],[-77,-12],[-79,-8],[-80,-5],[-81,-1],[-80,4],[-77,7],[-79,9]],
                      [[-6,35],[-2,35],[3,37],[10,37],[11,34],[15,32],[20,32],[25,32],[30,31],[32,31],[34,28],[35,24],[37,22],[39,20],[41,16],[43,12],[45,11],[48,11],[51,12],[51,10],[48,5],[46,0],[42,-2],[40,-6],[40,-10],[39,-15],[37,-20],[35,-24],[35,-26],[32,-29],[28,-33],[26,-34],[20,-35],[18,-33],[16,-29],[15,-27],[14,-22],[12,-18],[13,-13],[13,-9],[9,-1],[9,4],[6,4],[2,6],[-3,5],[-8,5],[-13,8],[-17,15],[-17,20],[-16,24],[-14,28],[-10,31],[-6,35]],
                      [[-9,37],[-9,43],[-4,44],[-2,44],[0,46],[-2,49],[1,51],[5,53],[8,54],[8,57],[10,57],[13,55],[18,56],[21,59],[24,59],[28,59],[30,60],[28,64],[25,66],[28,66],[32,70],[40,68],[50,69],[60,69],[70,72],[80,73],[90,75],[100,77],[110,74],[120,73],[130,72],[140,72],[150,70],[160,70],[170,67],[178,65],[178,62],[170,60],[162,58],[158,52],[156,51],[150,45],[142,50],[141,45],[140,40],[138,38],[135,35],[132,33],[129,33],[126,34],[122,31],[121,28],[120,25],[114,22],[110,20],[108,15],[107,9],[104,8],[103,6],[100,6],[98,10],[97,15],[94,17],[92,21],[89,22],[86,20],[80,13],[77,8],[75,12],[72,20],[70,22],[66,25],[61,25],[57,27],[52,28],[50,29],[48,30],[50,26],[54,24],[56,24],[59,22],[58,20],[55,17],[52,15],[48,14],[45,12],[43,12],[42,15],[39,20],[36,24],[35,28],[34,29],[36,36],[33,36],[30,36],[27,37],[23,36],[22,37],[19,40],[18,40],[16,38],[15,40],[12,44],[10,44],[7,44],[3,43],[3,42],[0,39],[-2,37],[-6,36],[-9,37]],
                      [[113,-22],[114,-26],[115,-32],[115,-34],[118,-35],[122,-34],[126,-32],[130,-32],[133,-32],[136,-35],[138,-36],[140,-38],[144,-38],[147,-38],[150,-37],[153,-32],[153,-27],[152,-24],[150,-22],[149,-20],[146,-19],[143,-15],[142,-11],[141,-13],[142,-16],[140,-18],[136,-15],[136,-12],[135,-12],[132,-11],[130,-13],[126,-14],[122,-17],[118,-20],[114,-22],[113,-22]],
                      [[-52,60],[-46,60],[-42,62],[-40,65],[-33,68],[-25,70],[-22,70],[-20,74],[-22,78],[-28,80],[-38,81],[-50,80],[-58,77],[-56,72],[-54,66],[-53,63],[-52,60]],
                      [[130,31],[132,33],[135,34],[137,35],[139,35],[140,36],[141,39],[141,42],[142,44],[143,43],[141,40],[140,37],[138,35],[135,34],[132,33],[130,32],[130,31]],
                      [[-5,50],[-3,53],[-5,55],[-4,58],[-2,58],[0,54],[1,51],[-1,51],[-5,50]],
                      [[-10,52],[-6,52],[-6,54],[-8,55],[-10,54],[-10,52]],
                      [[95,5],[99,2],[103,-2],[106,-6],[110,-7],[114,-8],[118,-9],[122,-10],[126,-8],[131,-4],[136,-2],[141,-3],[146,-6],[150,-9],[147,-9],[142,-8],[136,-4],[131,-1],[125,1],[119,0],[113,1],[108,0],[103,1],[99,3],[96,5],[95,5]],
                      [[167,-45],[170,-43],[173,-41],[174,-39],[176,-38],[178,-37],[176,-40],[174,-41],[172,-43],[169,-46],[167,-46],[167,-45]],
                      [[-180,-63],[-140,-66],[-100,-68],[-60,-64],[-20,-70],[20,-69],[60,-67],[100,-66],[140,-66],[180,-63],[180,-78],[-180,-78]]]
                    ctx.fillStyle = Theme.dark ? "rgba(255,255,255,0.17)"
                                               : "rgba(30,50,70,0.20)"
                    ctx.strokeStyle = Theme.dark ? "rgba(255,255,255,0.10)"
                                                 : "rgba(30,50,70,0.16)"
                    ctx.lineWidth = 0.7
                    for (var i = 0; i < land.length; ++i) {
                        ctx.beginPath()
                        for (var j = 0; j < land[i].length; ++j) {
                            var px = X(land[i][j][0]), py = Y(land[i][j][1])
                            if (j === 0) ctx.moveTo(px, py); else ctx.lineTo(px, py) }
                        ctx.closePath(); ctx.fill(); ctx.stroke() }
                    // Day/night terminator from UTC (subsolar longitude
                    // approximation; curve only, no fake precision).
                    var now = new Date()
                    var utcH = now.getUTCHours() + now.getUTCMinutes() / 60
                    var subLon = 180 - utcH * 15
                    ctx.strokeStyle = Theme.dark ? "rgba(255,255,255,0.55)"
                                                 : "rgba(0,0,0,0.55)"
                    ctx.lineWidth = 1
                    ctx.beginPath()
                    for (var x = 0; x <= width; x += 6) {
                        var lon2 = x / width * 360 - 180
                        var lat2 = 62 * Math.cos((lon2 - subLon) * Math.PI / 180)
                        var yy = Y(lat2)
                        if (x === 0) ctx.moveTo(x, yy); else ctx.lineTo(x, yy) }
                    ctx.stroke()
                    // Saved-city dots + labels (video f-0980 Abu Dhabi)
                    var coords = { "Abu Dhabi": [54.4, 24.4], "Dubai": [55.3, 25.2],
                        "Mumbai": [72.9, 19.1], "Delhi": [77.2, 28.6],
                        "Kolkata": [88.4, 22.6], "Chennai": [80.3, 13.1],
                        "Bengaluru": [77.6, 13.0], "London": [-0.1, 51.5],
                        "Paris": [2.4, 48.9], "Berlin": [13.4, 52.5],
                        "New York": [-74.0, 40.7], "Chicago": [-87.6, 41.9],
                        "Los Angeles": [-118.2, 34.1], "San Francisco": [-122.4, 37.8],
                        "Toronto": [-79.4, 43.7], "Tokyo": [139.7, 35.7],
                        "Singapore": [103.8, 1.35], "Sydney": [151.2, -33.9],
                        "Perth": [115.9, -31.9], "Auckland": [174.8, -36.8],
                        "Moscow": [37.6, 55.8], "Cairo": [31.2, 30.0],
                        "Nairobi": [36.8, -1.3], "Sao Paulo": [-46.6, -23.5],
                        "Mexico City": [-99.1, 19.4], "Seoul": [127.0, 37.6],
                        "Beijing": [116.4, 39.9], "Shanghai": [121.5, 31.2],
                        "Karachi": [67.0, 24.9], "Dhaka": [90.4, 23.8],
                        "Bangkok": [100.5, 13.8], "Jakarta": [106.8, -6.2],
                        "Johannesburg": [28.0, -26.2], "Madrid": [-3.7, 40.4],
                        "Rome": [12.5, 41.9], "Istanbul": [29.0, 41.0],
                        "Riyadh": [46.7, 24.6], "Doha": [51.5, 25.3] }
                    var cities = Clock.zoneDetails()
                    ctx.font = "600 10px Inter"; ctx.textAlign = "left"
                    for (var c = 0; c < cities.length; ++c) {
                        var co = coords[cities[c].city]
                        if (!co) continue
                        var dx = X(co[0]), dy = Y(co[1])
                        ctx.fillStyle = "#ff9f0a"
                        ctx.beginPath(); ctx.arc(dx, dy, 3, 0, Math.PI * 2)
                        ctx.fill()
                        ctx.fillStyle = Theme.dark ? "rgba(255,255,255,0.92)"
                                                   : "rgba(20,30,40,0.92)"
                        ctx.fillText(cities[c].city, dx + 6, dy - 2)
                        ctx.fillStyle = Theme.dark ? "rgba(255,255,255,0.65)"
                                                   : "rgba(20,30,40,0.65)"
                        ctx.fillText(cities[c].time, dx + 6, dy + 10) }
                } }
            Flickable { id: cityFlick; width: parent.width
                        height: parent.height - worldMap.height
                        clip: true
                        contentHeight: cityCol.implicitHeight + 16
                Column { id: cityCol; width: parent.width
                    // Local city first, like macOS World Clock;
                    // hidden until a city is saved (reference:
                    // blank below the map when empty).
                    Item { width: parent.width
                           visible: Clock.zones.length > 0
                           height: visible ? 62 : 0
                        AnalogFace { anchors.left: parent.left
                                     anchors.leftMargin: 20
                                     anchors.verticalCenter: parent.verticalCenter
                                     timeText: { win.minTick
                                                 return Clock.localTime().substring(0, 5) } }
                        Column { anchors.left: parent.left; anchors.leftMargin: 78
                                 anchors.verticalCenter: parent.verticalCenter
                                 spacing: 2; width: parent.width - 278
                            Text { text: Clock.localZoneName().split("/").pop().replace(/_/g, " ")
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: 16; font.weight: Font.DemiBold
                                   elide: Text.ElideRight; width: parent.width }
                            Text { text: { win.minTick
                                           var d = Clock.localZoneDetails()
                                           return qsTr("Today · %1").arg(Clock.localDate())
                                               + (d.abbrev ? " · " + d.abbrev : "")
                                               + (d.nextChange ? "\n" + d.nextChange : "") }
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: 11; elide: Text.ElideRight
                                   width: parent.width } }
                        Text { anchors.right: parent.right
                               anchors.rightMargin: 54
                               anchors.verticalCenter: parent.verticalCenter
                               text: { win.minTick; return Clock.localTime().substring(0, 5) }
                               color: Theme.text; font.family: Theme.font
                               // No font.features tnum: Qt 6.7+ only,
                               // and on Qt 6.4 it fails the whole
                               // component load (Clock never opens).
                               font.pixelSize: 30; font.weight: Font.Light }
                        Rectangle { anchors.bottom: parent.bottom
                                    anchors.left: parent.left; anchors.leftMargin: 20
                                    anchors.right: parent.right
                                    anchors.rightMargin: 20
                                    height: 1; color: Theme.separator } }
                    Repeater {
                        model: { win.minTick; return Clock.zoneDetails() }
                        Item { id: cityRow
                            required property var modelData
                            required property int index
                            width: cityCol.width; height: 62
                            AnalogFace { anchors.left: parent.left
                                         anchors.leftMargin: 20
                                         anchors.verticalCenter: parent.verticalCenter
                                         timeText: cityRow.modelData.time }
                            Column { anchors.left: parent.left; anchors.leftMargin: 78
                                     anchors.verticalCenter: parent.verticalCenter
                                     spacing: 2; width: parent.width - 298
                                Text { text: cityRow.modelData.city
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: 16; font.weight: Font.DemiBold
                                       elide: Text.ElideRight; width: parent.width }
                                Text { text: cityRow.modelData.day + " · "
                                           + cityRow.modelData.diff + " · GMT "
                                           + cityRow.modelData.offset
                                           + (cityRow.modelData.abbrev
                                              ? " · " + cityRow.modelData.abbrev : "")
                                           + (cityRow.modelData.nextChange
                                              ? "\n" + cityRow.modelData.nextChange : "")
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: 11; elide: Text.ElideRight
                                       width: parent.width } }
                            Text { anchors.right: parent.right
                                   anchors.rightMargin: 54
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: cityRow.modelData.time
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: 30; font.weight: Font.Light }
                            GlassIconButton { id: removeBtn
                                toolTipAbove: cityRow.index
                                    === Clock.zones.length - 1
                                anchors.right: parent.right; anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                implicitWidth: 30; implicitHeight: 30
                                icon: "x"
                                label: qsTr("Remove %1").arg(cityRow.modelData.city)
                                onClicked: Clock.removeZone(cityRow.modelData.id) }
                            Rectangle { anchors.bottom: parent.bottom
                                        anchors.left: parent.left; anchors.leftMargin: 20
                                        anchors.right: parent.right
                                        anchors.rightMargin: 20
                                        height: 1; color: Theme.separator } } }
                    // Meeting time: convert one wall time across
                    // the local + saved cities (backend rules:
                    // spring-forward gap refused, fall-back
                    // overlap converts the first occurrence and
                    // says so). Nothing seeded -- defaults are
                    // today and the current local time.
                    Item { width: parent.width
                           visible: Clock.zones.length > 0
                           height: visible ? meetingCard.height + 24 : 0
                        GlassPanel { id: meetingCard
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: 20
                            anchors.rightMargin: 20
                            anchors.top: parent.top
                            anchors.topMargin: 16
                            radius: Theme.radiusCard
                            color: Theme.grouped
                            border.color: Theme.hairline
                            border.width: 1
                            height: meetingCol.implicitHeight + 24
                            Column { id: meetingCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.margins: 12
                                spacing: 8
                                Text { text: qsTr("Meeting Time")
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.title3
                                       font.weight: Font.DemiBold }
                                Text { visible: Clock.zones.length === 0
                                       width: parent.width
                                       wrapMode: Text.Wrap
                                       text: qsTr("Add a city above, then state one meeting time in every saved city at once.")
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: 11 }
                                Row { visible: Clock.zones.length > 0
                                      spacing: 8
                                    GlassTextField { id: meetingDateField
                                        width: 112
                                        placeholder: qsTr("YYYY-MM-DD")
                                        Component.onCompleted: {
                                            const d = new Date()
                                            function pad(n) {
                                                return (n < 10 ? "0" : "")
                                                       + n }
                                            text = d.getFullYear() + "-"
                                                + pad(d.getMonth() + 1)
                                                + "-" + pad(d.getDate())
                                            win.refreshMeeting() }
                                        onTextChanged: win.refreshMeeting() }
                                    GlassTextField { id: meetingTimeField
                                        width: 76
                                        placeholder: qsTr("HH:mm")
                                        Component.onCompleted: {
                                            text = Clock.localTime()
                                                       .substring(0, 5)
                                            win.refreshMeeting() }
                                        onTextChanged: win.refreshMeeting() }
                                    Text { text: qsTr("in")
                                           color: Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: Theme.fontSize
                                           anchors.verticalCenter:
                                               parent.verticalCenter } }
                                Flow { visible: Clock.zones.length > 0
                                       width: parent.width; spacing: 6
                                    Repeater {
                                        model: {
                                            win.minTick
                                            const list = [{
                                                id: Clock.localZoneName(),
                                                city: Clock.localZoneName()
                                                    .split("/").pop()
                                                    .replace(/_/g, " ")
                                                    + qsTr(" (you)") }]
                                            const zones = Clock.zoneDetails()
                                            for (let i = 0; i < zones.length; i++)
                                                if (zones[i].id
                                                        !== Clock.localZoneName())
                                                    list.push(zones[i])
                                            return list }
                                        Rectangle { id: meetingChip
                                            required property var modelData
                                            readonly property bool picked:
                                                win.meetingSourceId()
                                                === meetingChip.modelData.id
                                            width: meetingChipText.implicitWidth + 20
                                            height: 28; radius: 14
                                            activeFocusOnTab: true
                                            Keys.onSpacePressed: {
                                                win.meetingSource =
                                                    meetingChip.modelData.id
                                                win.refreshMeeting() }
                                            Keys.onReturnPressed: {
                                                win.meetingSource =
                                                    meetingChip.modelData.id
                                                win.refreshMeeting() }
                                            color: meetingChipArea.pressed
                                                   ? Qt.darker(Theme.accent, 1.15)
                                                 : meetingChip.picked
                                                   ? Theme.accent
                                                 : meetingChipArea.containsMouse
                                                   ? Theme.selection
                                                   : Theme.off
                                            Behavior on color {
                                                ColorAnimation {
                                                    duration: Theme.fadeMs } }
                                            border.color:
                                                meetingChip.activeFocus
                                                ? Theme.text : Theme.hairline
                                            border.width:
                                                meetingChip.activeFocus
                                                ? 1 : 1
                                            Text { id: meetingChipText
                                                anchors.centerIn: parent
                                                text: meetingChip.modelData.city
                                                color: meetingChip.picked
                                                       ? Theme.accentInk
                                                       : Theme.muted
                                                font.family: Theme.font
                                                font.pixelSize: Theme.fontSize
                                                font.bold: meetingChip.picked }
                                            MouseArea { id: meetingChipArea
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                onClicked: {
                                                    win.meetingSource =
                                                        meetingChip.modelData.id
                                                    win.refreshMeeting() } }
                                            Accessible.role: Accessible.RadioButton
                                            Accessible.name: qsTr("Meeting time in %1")
                                                .arg(meetingChip.modelData.city)
                                            Accessible.checked: meetingChip.picked
                                            Accessible.onToggleAction: {
                                                win.meetingSource =
                                                    meetingChip.modelData.id
                                                win.refreshMeeting() }
                                        } } }
                                Text { width: parent.width
                                       wrapMode: Text.Wrap
                                       visible: Clock.zones.length > 0
                                           && win.meetingResult !== null
                                           && !win.meetingResult.ok
                                       text: win.meetingResult
                                             ? win.meetingResult.error : ""
                                       color: Theme.dangerText
                                       font.family: Theme.font
                                       font.pixelSize: Theme.callout }
                                Text { width: parent.width
                                       wrapMode: Text.Wrap
                                       visible: Clock.zones.length > 0
                                           && win.meetingResult !== null
                                           && win.meetingResult.ok
                                           && win.meetingResult.note.length > 0
                                       text: win.meetingResult
                                             ? win.meetingResult.note : ""
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: 11 }
                                Repeater {
                                    model: Clock.zones.length > 0
                                           && win.meetingResult !== null
                                           && win.meetingResult.ok
                                           ? win.meetingResult.rows : []
                                    Item { id: meetingRow
                                        required property var modelData
                                        width: meetingCol.width; height: 40
                                        Column { anchors.left: parent.left
                                                 anchors.verticalCenter:
                                                     parent.verticalCenter
                                                 spacing: 1
                                                 width: parent.width - 110
                                            Text { width: parent.width
                                                   elide: Text.ElideRight
                                                   text: meetingRow.modelData.city
                                                       + (meetingRow.modelData.source
                                                          ? qsTr(" · source")
                                                          : "")
                                                   color: Theme.text
                                                   font.family: Theme.font
                                                   font.pixelSize: Theme.fontSize
                                                   font.weight:
                                                       meetingRow.modelData.source
                                                       ? Font.DemiBold
                                                       : Font.Normal }
                                            Text { width: parent.width
                                                   elide: Text.ElideRight
                                                   text: meetingRow.modelData.date
                                                       + " · "
                                                       + meetingRow.modelData.dayLabel
                                                       + (meetingRow.modelData.abbrev
                                                          ? " · " + meetingRow.modelData.abbrev
                                                          : "")
                                                       + " · GMT "
                                                       + meetingRow.modelData.offset
                                                   color: Theme.muted
                                                   font.family: Theme.font
                                                   font.pixelSize: 11 } }
                                        Text { anchors.right: parent.right
                                               anchors.verticalCenter:
                                                   parent.verticalCenter
                                               text: meetingRow.modelData.time
                                               color: Theme.text
                                               font.family: Theme.font
                                               font.pixelSize: 20
                                               font.weight: Font.Light }
                                        Accessible.role: Accessible.ListItem
                                        Accessible.name: qsTr("%1, %2, %3, %4")
                                            .arg(meetingRow.modelData.city)
                                            .arg(meetingRow.modelData.time)
                                            .arg(meetingRow.modelData.date)
                                            .arg(meetingRow.modelData.dayLabel) } }
                            } } }
 } }
        }
        // Add-city search popover (toolbar +)
        MouseArea { anchors.fill: parent; z: 65; visible: win.addCityOpen
                    onClicked: win.addCityOpen = false }
        Shortcut { sequence: "Escape"
                   enabled: win.addCityOpen || win.editorOpen
                   onActivated: { win.addCityOpen = false
                                  win.editorOpen = false } }
        Rectangle { visible: win.addCityOpen; z: 69
            anchors.top: parent.top; anchors.topMargin: 22
            anchors.right: parent.right; anchors.rightMargin: 28
            width: addCityPanel.width - 24; height: addCityPanel.height - 8
            radius: Theme.radiusPopover; color: Theme.shadowSoft
            opacity: addCityPanel.opacity; scale: addCityPanel.scale
            transformOrigin: Item.TopRight }
        GlassPanel { id: addCityPanel; visible: win.addCityOpen; z: 70
            anchors.top: parent.top; anchors.topMargin: 10
            anchors.right: parent.right; anchors.rightMargin: 16
            width: 380; radius: Theme.radiusPopover; color: Theme.panelColor
            border.color: Theme.hairline; border.width: 1
            height: addCityCol.implicitHeight + 24
            opacity: win.addCityOpen ? 1 : 0
            scale: win.addCityOpen || Theme.reduceMotion ? 1
                                                         : Theme.popoverScaleFrom
            transformOrigin: Item.TopRight
            Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs
                                         : Theme.popoverInMs
                                                    easing.type: Easing.OutCubic } }
            Behavior on scale { NumberAnimation { duration: Theme.reduceMotion ? 0
                                                  : Theme.popoverInMs
                                                  easing.type: Easing.OutCubic } }
            Column { id: addCityCol; anchors.fill: parent; anchors.margins: 12
                     spacing: 10
                Row { width: parent.width
                    Text { width: parent.width - 36; text: qsTr("Add City")
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.title3; font.weight: Font.DemiBold
                           anchors.verticalCenter: parent.verticalCenter }
                    GlassIconButton { icon: "x"; label: qsTr("Close")
                        implicitWidth: 28; implicitHeight: 24
                        onClicked: win.addCityOpen = false } }
                GlassTextField { id: zoneSearch; width: parent.width
                    placeholder: qsTr("Search for a city")
                    onAccepted: {
                        var hits = Clock.searchZones(text)
                        for (var i = 0; i < hits.length; ++i)
                            if (!hits[i].added) {
                                Clock.addZone(hits[i].id); text = ""
                                win.addCityOpen = false; return } } }
                // Backend returns up to 24 hits: cap the list at
                // eight rows and scroll, or the popover ran past
                // the window bottom at minimum height with the
                // lower cities unreachable.
                Flickable { id: suggFlick; width: parent.width
                            height: Math.min(suggCol.implicitHeight, 304)
                            clip: true
                            contentHeight: suggCol.implicitHeight
                            boundsBehavior: Flickable.StopAtBounds
                Column { id: suggCol; width: parent.width; spacing: 2
                    signal cityPicked()
                    onCityPicked: { zoneSearch.text = ""
                                    win.addCityOpen = false }
                    Text { visible: zoneSearch.text.trim().length >= 2
                                   && suggRepeater.count === 0
                           text: qsTr("No matching city")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.fontSize; leftPadding: 10 }
                    Repeater { id: suggRepeater
                        model: Clock.searchZones(zoneSearch.text)
                        Rectangle { id: suggRow
                            required property var modelData
                            width: addCityCol.width; height: 36
                            radius: Theme.radiusRow
                            activeFocusOnTab: !modelData.added
                            Keys.onSpacePressed: if (!suggRow.modelData.added) suggArea.clicked(null)
                            Keys.onReturnPressed: if (!suggRow.modelData.added) suggArea.clicked(null)
                            Keys.onEnterPressed: if (!suggRow.modelData.added) suggArea.clicked(null)
                            border.color: suggRow.activeFocus
                                          ? Theme.focusRing : "transparent"
                            border.width: suggRow.activeFocus ? 1 : 0
                            color: suggArea.pressed && !modelData.added
                                   ? Theme.selection
                                   : suggArea.containsMouse
                                   && !modelData.added ? Theme.hover
                                                       : "transparent"
                            Text { anchors.left: parent.left; anchors.leftMargin: 10
                                   anchors.right: parent.right
                                   anchors.rightMargin: 76
                                   elide: Text.ElideRight
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: parent.modelData.city
                                       + (parent.modelData.region
                                          ? "  ·  " + parent.modelData.region : "")
                                   color: parent.modelData.added
                                          ? Theme.disabledText : Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            Text { anchors.right: parent.right; anchors.rightMargin: 10
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: parent.modelData.added ? qsTr("Added")
                                                                : parent.modelData.time
                                   color: parent.modelData.added
                                          ? Theme.disabledText : Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            MouseArea { id: suggArea; anchors.fill: parent
                                        hoverEnabled: true
                                        enabled: !parent.modelData.added
                                        onClicked: {
                                            Clock.addZone(parent.modelData.id)
                                            parent.parent.cityPicked() } }
                            Accessible.role: Accessible.Button
                            Accessible.name: suggRow.modelData.city
                                + (suggRow.modelData.added
                                   ? qsTr(", already added") : "")
                            Accessible.onPressAction:
                                if (!suggRow.modelData.added)
                                    suggArea.clicked(null) } } } } } }

        // ================= Alarms =================
        Column { visible: win.mode === "alarms"
            opacity: visible ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
            anchors.fill: parent; anchors.margins: 20; anchors.topMargin: 14
            spacing: 12
            Text { visible: Clock.alarms.length > 0
                   text: { win.minTick; Clock.alarms.length;
                       return Clock.nextAlarm().length > 0
                           ? qsTr("Next alarm %1").arg(Clock.nextAlarm())
                           : Clock.alarms.length === 1 ? qsTr("1 alarm")
                           : qsTr("%1 alarms").arg(Clock.alarms.length) }
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout }

            // Sleep Schedule: bedtime + Wake Up alarm + wake days.
            // The wake side is a managed alarm row below (daemon
            // rings it in the background); this card edits it.
            GlassPanel {
                id: sleepCard
                width: parent.width; radius: Theme.radiusCard
                color: Theme.grouped
                border.color: Theme.hairline; border.width: 1
                height: sleepCol.implicitHeight + 24
                Column { id: sleepCol
                    anchors.left: parent.left; anchors.right: parent.right
                    anchors.top: parent.top; anchors.margins: 12
                    spacing: 8
                    Item { width: parent.width
                           height: Math.max(sleepTitleCol.implicitHeight, 26)
                        Column { id: sleepTitleCol; spacing: 1
                            anchors.left: parent.left
                            anchors.right: sleepToggle.left
                            anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            Text { text: qsTr("Sleep Schedule")
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.title3
                                   font.weight: Font.DemiBold }
                            Text { width: parent.width
                                   elide: Text.ElideRight
                                   text: { win.minTick
                                           return Clock.sleepSummary }
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: 11 } }
                        GlassToggle { id: sleepToggle; on: Clock.sleepEnabled
                            label: qsTr("Sleep Schedule")
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            onToggled: function(v) { win.saveSleep(v) } } }
                    Row { spacing: 8
                        Text { text: qsTr("Bedtime"); color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               anchors.verticalCenter: parent.verticalCenter }
                        GlassTextField { id: bedtimeField; width: 76
                            placeholder: qsTr("23:00")
                            Component.onCompleted: text = Clock.bedtime
                            property string stored: Clock.bedtime
                            onStoredChanged: if (!activeFocus) text = stored
                            onAccepted: win.saveSleep(Clock.sleepEnabled)
                            onTextChanged: win.saveSleepLive() }
                        Text { text: qsTr("Wake Up"); color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               anchors.verticalCenter: parent.verticalCenter }
                        GlassTextField { id: wakeField; width: 76
                            placeholder: qsTr("07:00")
                            Component.onCompleted: text = Clock.wakeTime
                            property string stored: Clock.wakeTime
                            onStoredChanged: if (!activeFocus) text = stored
                            onAccepted: win.saveSleep(Clock.sleepEnabled)
                            onTextChanged: win.saveSleepLive() }
                        Item { width: 8; height: 1 }
                        Repeater { model: 7
                            Rectangle { id: sleepDayChip
                                required property int index
                                width: 32; height: 28; radius: 14
                                activeFocusOnTab: true
                                Keys.onSpacePressed: win.toggleSleepDay(index)
                                Keys.onReturnPressed: win.toggleSleepDay(index)
                                Keys.onEnterPressed: win.toggleSleepDay(index)
                                anchors.verticalCenter: parent.verticalCenter
                                color: sleepDayArea.pressed
                                       ? Qt.darker(Theme.accent, 1.15)
                                     : win.sleepDayOn(index) ? Theme.accent
                                     : sleepDayArea.containsMouse
                                       ? Theme.selection : Theme.off
                                Behavior on color { ColorAnimation {
                                    duration: Theme.fadeMs } }
                                // Theme.text, not accent: a selected
                                // chip's fill IS accent, so an accent
                                // focus ring was invisible on it.
                                border.color: sleepDayChip.activeFocus
                                              ? Theme.text : Theme.hairline
                                border.width: sleepDayChip.activeFocus ? 1 : 1
                                Text { anchors.centerIn: parent
                                       text: win.dayShort[parent.index]
                                       color: win.sleepDayOn(parent.index)
                                           ? Theme.accentInk : Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       font.bold: win.sleepDayOn(parent.index) }
                                Rectangle { width: 4; height: 4; radius: 2
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 2
                                    visible: win.sleepDayMode(parent.index + 1)
                                                 !== "default"
                                    color: win.sleepDayOn(parent.index)
                                               ? Theme.accentInk : win.clockOrange }
                                MouseArea { id: sleepDayArea
                                    anchors.fill: parent; hoverEnabled: true
                                    onClicked: win.toggleSleepDay(parent.index) }
                                Accessible.role: Accessible.CheckBox
                                Accessible.checkable: true
                                Accessible.name: qsTr("Wake up on %1%2")
                                    .arg(win.dayNames[index])
                                    .arg(win.sleepDayMode(index + 1) === "custom"
                                             ? qsTr(", custom times")
                                             : win.sleepDayMode(index + 1) === "off"
                                                   ? qsTr(", off per-day")
                                                   : "")
                                Accessible.checked: win.sleepDayOn(index)
                                Accessible.onToggleAction:
                                    win.toggleSleepDay(index)
                            } } }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           text: qsTr("Days are wake-up days — a 23:00 bedtime for Monday starts Sunday night. Wake Up rings like an alarm, in the background when the daemon is running.")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: 11 }
                    Row { spacing: 8
                        Text { text: qsTr("Per-day times")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               anchors.verticalCenter: parent.verticalCenter }
                        Repeater { model: 7
                            Rectangle { id: sleepEditChip
                                required property int index
                                readonly property int day: index + 1
                                activeFocusOnTab: true
                                Keys.onSpacePressed: win.selectSleepDay(day)
                                Keys.onReturnPressed: win.selectSleepDay(day)
                                Keys.onEnterPressed: win.selectSleepDay(day)
                                readonly property string dayMode:
                                    win.sleepDayMode(day)
                                width: 44; height: 28; radius: 14
                                anchors.verticalCenter: parent.verticalCenter
                                color: sleepEditArea.pressed
                                           ? Qt.darker(Theme.accent, 1.15)
                                           : win.sleepEditDay === day
                                           ? Theme.accent
                                           : sleepEditArea.containsMouse
                                                 ? Theme.selection
                                                 : Theme.off
                                Behavior on color { ColorAnimation {
                                    duration: Theme.fadeMs } }
                                border.color: sleepEditChip.activeFocus
                                              ? Theme.text : Theme.hairline
                                border.width: sleepEditChip.activeFocus ? 1 : 1
                                Text { anchors.centerIn: parent
                                       text: win.dayNames[parent.index]
                                       color: win.sleepEditDay === parent.day
                                                  ? Theme.accentInk
                                                  : parent.dayMode === "off"
                                                        ? Theme.muted
                                                        : Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize }
                                // Drawn badges, not unicode suffixes:
                                // dot = custom times, x = off.
                                Rectangle { visible: parent.dayMode === "custom"
                                       width: 6; height: 6; radius: 3
                                       anchors.right: parent.right
                                       anchors.rightMargin: 6
                                       anchors.top: parent.top
                                       anchors.topMargin: 5
                                       color: win.sleepEditDay === parent.day
                                                  ? Theme.accentInk : win.clockOrange }
                                GlassIcon { visible: parent.dayMode === "off"
                                       name: "x"; width: 9; height: 9
                                       anchors.right: parent.right
                                       anchors.rightMargin: 5
                                       anchors.top: parent.top
                                       anchors.topMargin: 4
                                       color: win.sleepEditDay === parent.day
                                                  ? Theme.accentInk : Theme.muted }
                                MouseArea { id: sleepEditArea
                                    anchors.fill: parent; hoverEnabled: true
                                    onClicked: win.selectSleepDay(parent.day) }
                                Accessible.role: Accessible.Button
                                Accessible.checkable: true
                                Accessible.checked: win.sleepEditDay === day
                                Accessible.onPressAction: win.selectSleepDay(day)
                                Accessible.name: qsTr("Edit %1 sleep times, %2")
                                    .arg(win.dayNames[index])
                                    .arg(dayMode === "custom"
                                             ? qsTr("custom")
                                             : dayMode === "off"
                                                   ? qsTr("off")
                                                   : qsTr("same as schedule"))
                            } } }
                    Item { width: parent.width; height: 34
                           visible: win.sleepEditDay > 0
                        Row { spacing: 8
                              anchors.verticalCenter: parent.verticalCenter
                            Text { text: win.sleepEditDay > 0
                                             ? win.dayNames[win.sleepEditDay - 1]
                                             : ""
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize
                                   font.weight: Font.DemiBold
                                   anchors.verticalCenter: parent.verticalCenter }
                            GlassSegmented { equalWidths: false
                                label: qsTr("Per-day sleep times")
                                anchors.verticalCenter: parent.verticalCenter
                                options: [
                                    { label: qsTr("Schedule"), value: "default" },
                                    { label: qsTr("Custom"), value: "custom" },
                                    { label: qsTr("Off"), value: "off" } ]
                                value: win.sleepEditDay > 0
                                           ? win.sleepDayMode(win.sleepEditDay)
                                           : "default"
                                onChanged: v => win.saveSleepDayMode(v) }
                            Text { text: qsTr("Bedtime"); color: Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize
                                   anchors.verticalCenter: parent.verticalCenter
                                   visible: win.sleepEditDay > 0
                                       && win.sleepDayMode(win.sleepEditDay)
                                              === "custom" }
                            GlassTextField { id: sleepDayBedField; width: 76
                                placeholder: qsTr("23:00")
                                anchors.verticalCenter: parent.verticalCenter
                                visible: win.sleepEditDay > 0
                                    && win.sleepDayMode(win.sleepEditDay)
                                           === "custom"
                                onAccepted: win.saveSleepDayMode("custom")
                                onTextChanged: win.saveSleepDayLive() }
                            Text { text: qsTr("Wake Up"); color: Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize
                                   anchors.verticalCenter: parent.verticalCenter
                                   visible: win.sleepEditDay > 0
                                       && win.sleepDayMode(win.sleepEditDay)
                                              === "custom" }
                            GlassTextField { id: sleepDayWakeField; width: 76
                                placeholder: qsTr("07:00")
                                anchors.verticalCenter: parent.verticalCenter
                                visible: win.sleepEditDay > 0
                                    && win.sleepDayMode(win.sleepEditDay)
                                           === "custom"
                                onAccepted: win.saveSleepDayMode("custom")
                                onTextChanged: win.saveSleepDayLive() }
                            Text { color: Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: 11
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: win.sleepEditDay < 1 ? ""
                                       : win.sleepDayMode(win.sleepEditDay)
                                                 === "off"
                                             ? qsTr("No wake-up this day.")
                                             : win.sleepDayMode(win.sleepEditDay)
                                                       === "custom"
                                                   ? qsTr("This day only.")
                                                   : qsTr("Uses the schedule above.") }
                        } }
                    Item { width: parent.width; height: 26
                        Text { text: qsTr("Bedtime reminder")
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               anchors.left: parent.left
                               anchors.verticalCenter: parent.verticalCenter }
                        Text { text: qsTr("30 min before")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 11
                               anchors.right: reminderToggle.left
                               anchors.rightMargin: 10
                               anchors.verticalCenter: parent.verticalCenter }
                        GlassToggle { id: reminderToggle
                            on: Clock.sleepReminder
                            label: qsTr("Bedtime reminder")
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            onToggled: function(v) {
                                Clock.saveSleepReminder(v) } } }
                    Item { width: parent.width; height: 26
                        Row { spacing: 6
                               anchors.left: parent.left
                               anchors.verticalCenter: parent.verticalCenter
                            GlassIcon { name: "focus"; width: 15; height: 15
                                        color: Theme.muted
                                        anchors.verticalCenter: parent.verticalCenter }
                            Text { text: qsTr("Sleep Focus")
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize
                                   anchors.verticalCenter: parent.verticalCenter } }
                        Text { text: Clock.daemonRunning
                                         ? qsTr("On at bedtime, off at Wake Up")
                                         : qsTr("Needs the background daemon")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: 11
                               anchors.right: sleepFocusToggle.left
                               anchors.rightMargin: 10
                               anchors.verticalCenter: parent.verticalCenter }
                        GlassToggle { id: sleepFocusToggle
                            on: Clock.sleepFocus
                            label: qsTr("Sleep Focus")
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            onToggled: function(v) {
                                Clock.saveSleepFocus(v) } } } }
            }

            Rectangle { parent: win.contentItem; z: 69
                visible: win.editorOpen
                anchors.top: parent.top
                anchors.topMargin: Theme.toolbarHeight + 22
                anchors.horizontalCenter: parent.horizontalCenter
                width: alarmEditor.width - 24; height: alarmEditor.height - 8
                radius: Theme.radiusPopover; color: Theme.shadowSoft
                opacity: alarmEditor.opacity; scale: alarmEditor.scale
                transformOrigin: Item.Top }
            GlassPanel {
                id: alarmEditor
                parent: win.contentItem; z: 70
                visible: win.editorOpen
                anchors.top: parent.top
                anchors.topMargin: Theme.toolbarHeight + 10
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(780, parent.width - 40)
                radius: Theme.radiusPopover
                color: Theme.panelColor
                border.color: Theme.hairline; border.width: 1
                opacity: win.editorOpen ? 1 : 0
                scale: win.editorOpen || Theme.reduceMotion ? 1
                                                            : Theme.popoverScaleFrom
                transformOrigin: Item.Top
                Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs
                                         : Theme.popoverInMs
                                                        easing.type: Easing.OutCubic } }
                Behavior on scale { NumberAnimation { duration: Theme.reduceMotion ? 0
                                                      : Theme.popoverInMs
                                                      easing.type: Easing.OutCubic } }
                height: editorCol.implicitHeight + 28
                Column { id: editorCol
                         anchors.left: parent.left; anchors.right: parent.right
                         anchors.top: parent.top; anchors.margins: 14; spacing: 12
                    Text { text: win.editingId.length > 0
                               ? qsTr("Edit Alarm") : qsTr("New Alarm")
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.title3; font.weight: Font.DemiBold }
                    Row { spacing: 10
                        GlassTextField { id: alarmTimeField; width: 110
                                         placeholder: qsTr("07:30")
                                         onAccepted: win.saveEditor() }
                        GlassTextField { id: alarmLabelField; width: 300
                                         placeholder: qsTr("Label (optional)")
                                         onAccepted: win.saveEditor() } }
                    Row { spacing: 6
                        Text { text: qsTr("Repeat"); color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               anchors.verticalCenter: parent.verticalCenter }
                        Repeater { model: 7
                            Rectangle { id: editDayChip
                                required property int index
                                width: 34; height: 28; radius: 14
                                function toggle() {
                                    var d = win.editDays.slice()
                                    d[index] = !d[index]
                                    win.editDays = d }
                                activeFocusOnTab: true
                                Keys.onSpacePressed: toggle()
                                Keys.onReturnPressed: toggle()
                                Keys.onEnterPressed: toggle()
                                color: dayArea.pressed
                                     ? Qt.darker(Theme.accent, 1.15)
                                     : win.editDays[index] ? Theme.accent
                                     : dayArea.containsMouse ? Theme.selection
                                                             : Theme.off
                                Behavior on color { ColorAnimation {
                                    duration: Theme.fadeMs } }
                                border.color: editDayChip.activeFocus
                                              ? Theme.text : Theme.hairline
                                border.width: editDayChip.activeFocus ? 1 : 1
                                Text { anchors.centerIn: parent
                                       text: win.dayShort[parent.index]
                                       color: win.editDays[parent.index]
                                           ? Theme.accentInk : Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       font.bold: win.editDays[parent.index] }
                                MouseArea { id: dayArea; anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: editDayChip.toggle() }
                                Accessible.role: Accessible.CheckBox
                                Accessible.checkable: true
                                Accessible.name: win.dayNames[index]
                                Accessible.checked: win.editDays[index]
                                Accessible.onToggleAction: editDayChip.toggle()
                            } }
                        GlassSegmented { id: repeatSeg
                            label: qsTr("Repeat")
                            options: [
                                { label: qsTr("Never"), value: "never" },
                                { label: qsTr("Every day"), value: "all" },
                                { label: qsTr("Weekdays"), value: "weekdays" },
                                { label: qsTr("Weekends"), value: "weekends" } ]
                            value: win.daysCsv() === "never" ? "never"
                                 : win.daysCsv() === "" ? "all"
                                 : win.daysCsv() === "1,2,3,4,5" ? "weekdays"
                                 : win.daysCsv() === "6,7" ? "weekends" : ""
                            onChanged: function(v) {
                                win.editDays = v === "never"
                                    ? [false,false,false,false,false,false,false]
                                    : v === "all"
                                      ? [true,true,true,true,true,true,true]
                                      : v === "weekdays"
                                        ? [true,true,true,true,true,false,false]
                                        : [false,false,false,false,false,true,true]
                            } } }
                    Row { width: parent.width; spacing: 8
                        GlassButton { id: editorCancel
                                      label: qsTr("Cancel")
                                      onClicked: win.editorOpen = false }
                        GlassButton { id: editorDelete
                                      visible: win.editingId.length > 0
                                      label: qsTr("Delete Alarm"); danger: true
                                      onClicked: {
                                          Clock.removeAlarm(win.editingId)
                                          win.editorOpen = false
                                      } }
                        Text { anchors.verticalCenter: parent.verticalCenter
                               width: Math.max(0, parent.width
                                   - editorCancel.width
                                   - (editorDelete.visible
                                      ? editorDelete.width + 8 : 0)
                                   - editorSave.width - 24)
                               elide: Text.ElideRight
                               text: qsTr("Repeat: Never rings once, then turns off.")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead }
                        GlassButton { id: editorSave
                                      label: win.editingId.length > 0
                                          ? qsTr("Save") : qsTr("Add Alarm")
                                      primary: true
                                      onClicked: win.saveEditor() } } }
            }

            Item { visible: Clock.alarms.length === 0
                   width: parent.width
                   height: Math.max(96, parent.height - alarmFooter.height
                             - sleepCard.height - 84)
                EmptyState { anchors.centerIn: parent; icon: "alarm"
                             title: qsTr("No Alarms")
                             detail: qsTr("Click + to add an alarm.") } }
            GlassPanel {
                visible: Clock.alarms.length > 0
                width: parent.width; radius: Theme.radiusCard
                color: Theme.grouped
                border.color: Theme.hairline; border.width: 1
                height: Math.max(96, parent.height - alarmFooter.height
                             - sleepCard.height - 84)
                Flickable { id: alarmFlick; anchors.fill: parent; clip: true
                            visible: Clock.alarms.length > 0
                            contentHeight: alarmCol.implicitHeight
                    Column { id: alarmCol; width: parent.width
                        Repeater { model: Clock.alarms
                            Item {
                                id: alarmRow
                                required property var modelData
                                required property int index
                                width: alarmCol.width; height: 68
                                Rectangle { anchors.fill: parent
                                    anchors.leftMargin: 6; anchors.rightMargin: 6
                                    anchors.topMargin: 4; anchors.bottomMargin: 4
                                    radius: Theme.radiusRow
                                    color: alarmArea.containsMouse ? Theme.hover
                                                                   : "transparent"
                                    Behavior on color { ColorAnimation { duration: Theme.fadeMs } } }
                                MouseArea { id: alarmArea; anchors.fill: parent
                                    z: -1; hoverEnabled: true
                                    onClicked: win.openEditor(alarmRow.modelData) }
                                Text { anchors.left: parent.left
                                       anchors.leftMargin: 18
                                       anchors.verticalCenter: parent.verticalCenter
                                       width: 118
                                       text: parent.modelData.time
                                       color: alarmRow.modelData.enabled
                                              ? Theme.text : Theme.muted
                                       font.family: Theme.font; font.pixelSize: 32
                                       font.weight: Font.Light }
                                Column { anchors.left: parent.left
                                         anchors.leftMargin: 148
                                         anchors.verticalCenter: parent.verticalCenter
                                         spacing: 2; width: parent.width - 420
                                    Text { text: alarmRow.modelData.label
                                               && alarmRow.modelData.label.length > 0
                                               ? alarmRow.modelData.label
                                               : qsTr("Alarm")
                                           color: alarmRow.modelData.enabled
                                                  ? Theme.text
                                                  : Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: Theme.title3
                                           font.weight: Font.DemiBold
                                           width: parent.width
                                           elide: Text.ElideRight }
                                    Text { text: alarmRow.modelData.id.indexOf("sleep-wake") === 0
                                               ? qsTr("Sleep Schedule · %1")
                                                     .arg(win.repeatLabel(alarmRow.modelData.days))
                                               : win.repeatLabel(alarmRow.modelData.days)
                                           color: Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: 11 } }
                                Row { anchors.right: parent.right
                                      anchors.rightMargin: 14
                                      anchors.verticalCenter: parent.verticalCenter
                                      spacing: 10
                                    GlassGroup {
                                        anchors.verticalCenter: parent.verticalCenter
                                        GlassIconButton { icon: "edit"
                                            toolTipAbove:
                                                alarmRow.index
                                                === Clock.alarms.length - 1
                                            label: qsTr("Edit alarm %1")
                                                .arg(alarmRow.modelData.time)
                                            implicitWidth: 30; implicitHeight: 26
                                            onClicked: win.openEditor(alarmRow.modelData) } }
                                    GlassToggle { on: alarmRow.modelData.enabled
                                        label: qsTr("Enable alarm %1")
                                                   .arg(alarmRow.modelData.time)
                                        anchors.verticalCenter: parent.verticalCenter
                                        onToggled: Clock.toggleAlarm(alarmRow.modelData.id) } }
                                Rectangle { visible: parent.index < Clock.alarms.length - 1
                                            anchors.bottom: parent.bottom
                                            anchors.left: parent.left
                                            anchors.leftMargin: 18
                                            anchors.right: parent.right
                                            anchors.rightMargin: 18
                                            height: 1; color: Theme.separator }
                            } }
                    }
                }
            }
            Column { id: alarmFooter; width: parent.width; spacing: 8
                // Missed alarms recorded by the daemon, until cleared.
                Row { width: parent.width; spacing: 8
                      visible: Clock.missedAlarms.length > 0
                    Text { width: parent.width - 90; wrapMode: Text.Wrap
                           color: Theme.dangerText; font.family: Theme.font
                           font.pixelSize: 11
                           text: { var parts = []
                               for (var i = 0; i < Clock.missedAlarms.length; ++i) {
                                   var m = Clock.missedAlarms[i]
                                   parts.push((m.label ? m.label + " · " : "") + m.at) }
                               return qsTr("Missed alarm: ") + parts.join(", ") } }
                    GlassButton { label: qsTr("Clear")
                                  onClicked: Clock.clearMissedAlarms() } }
                Row { width: parent.width; spacing: 10
                    Text { text: qsTr("Sound"); color: Theme.muted
                           font.family: Theme.font; font.pixelSize: Theme.fontSize
                           anchors.verticalCenter: parent.verticalCenter }
                    Rectangle { id: alarmSoundBtn; width: 170; height: 28
                        radius: 14
                        activeFocusOnTab: true
                        Keys.onSpacePressed: alarmSoundPop.openAt(alarmSoundBtn)
                        Keys.onReturnPressed: alarmSoundPop.openAt(alarmSoundBtn)
                        Keys.onEnterPressed: alarmSoundPop.openAt(alarmSoundBtn)
                        border.color: alarmSoundBtn.activeFocus
                                      ? Theme.focusRing : Theme.hairline
                        border.width: alarmSoundBtn.activeFocus ? 1 : 1
                        color: alarmSoundArea.pressed ? Theme.selection
                             : alarmSoundArea.containsMouse
                               ? Theme.capsuleHover : Theme.capsule
                        anchors.verticalCenter: parent.verticalCenter
                        Text { anchors.left: parent.left; anchors.leftMargin: 12
                               anchors.right: parent.right
                               anchors.rightMargin: 28
                               elide: Text.ElideRight
                               anchors.verticalCenter: parent.verticalCenter
                               text: win.alarmSoundLabel(Clock.alarmSound)
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.fontSize }
                        GlassIcon { name: "chevron-down"
                                    width: 11; height: 11
                                    color: Theme.muted
                                    anchors.right: parent.right
                                    anchors.rightMargin: 10
                                    anchors.verticalCenter: parent.verticalCenter }
                        MouseArea { id: alarmSoundArea; anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: alarmSoundPop.openAt(alarmSoundBtn) }
                        Accessible.role: Accessible.Button
                        Accessible.onPressAction:
                            alarmSoundPop.openAt(alarmSoundBtn)
                        Accessible.name: qsTr("Alarm sound, %1")
                            .arg(win.alarmSoundLabel(Clock.alarmSound)) }
                    GlassButton { label: qsTr("Preview")
                                  anchors.verticalCenter: parent.verticalCenter
                                  onClicked: Clock.previewAlarmSound() }
                    Text { text: qsTr("Volume"); color: Theme.muted
                           font.family: Theme.font; font.pixelSize: Theme.fontSize
                           anchors.verticalCenter: parent.verticalCenter }
                    GlassSlider { id: alarmVol; width: 170
                                  anchors.verticalCenter: parent.verticalCenter
                                  from: 0; to: 1; value: Clock.alarmVolume / 100
                                  label: qsTr("Alarm volume")
                                  onMoved: function(v) {
                                      win.pendingAlarmVolume = Math.round(v * 100)
                                      volSave.restart() } }
                    Item { width: 12; height: 1 }
                    Text { text: qsTr("Wake from suspend"); color: Theme.muted
                           font.family: Theme.font; font.pixelSize: Theme.fontSize
                           anchors.verticalCenter: parent.verticalCenter }
                    GlassToggle { on: Clock.wakeFromSuspend
                        label: qsTr("Wake from suspend")
                                  anchors.verticalCenter: parent.verticalCenter
                                  onToggled: function(v) { Clock.saveWakeFromSuspend(v) } } }
                Timer { id: volSave; interval: 400
                        onTriggered: Clock.saveAlarmVolume(win.pendingAlarmVolume) }
                Row { width: parent.width; spacing: 6
                    Rectangle { width: 7; height: 7; radius: 3.5
                                anchors.verticalCenter: parent.verticalCenter
                                color: Clock.daemonRunning ? win.success
                                       : (Theme.dark ? "#ff9f0a" : "#b25e00") }
                    Text { width: parent.width - 13; wrapMode: Text.Wrap
                           color: Theme.muted; font.family: Theme.font; font.pixelSize: 11
                           text: (Clock.daemonRunning
                               ? qsTr("Alarm daemon running — alarms ring in the background, even if Clock is closed.")
                               : qsTr("Alarm daemon not running — alarms ring only while Clock is open."))
                               + (Clock.wakeStatus.length > 0 ? " " + Clock.wakeStatus : "") } }
            }
        }

        // ================= Stopwatch =================
        // Ref: huge thin 00:00.00, Lap No / Split / Total header,
        // Lap + solid-green Start pills pinned at the bottom.
        Column {
            anchors.fill: parent; spacing: 10
            visible: win.mode === "stopwatch"
            opacity: visible ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
            Item { width: parent.width; height: 190
                Text { anchors.centerIn: parent
                       text: win.fmtSw(win.swElapsed); color: Theme.text
                       font.family: Theme.font; font.pixelSize: 72
                       font.weight: Font.Light } }
            Item { width: parent.width; height: 26
                Row { anchors.horizontalCenter: parent.horizontalCenter
                      width: Math.min(620, parent.width - 80)
                    Text { width: parent.width / 3; text: qsTr("Lap No.")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: 11 }
                    Text { width: parent.width / 3; text: qsTr("Split")
                           horizontalAlignment: Text.AlignHCenter
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: 11 }
                    Text { width: parent.width / 3; text: qsTr("Total")
                           horizontalAlignment: Text.AlignRight
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: 11 } }
                Rectangle { anchors.bottom: parent.bottom
                            anchors.horizontalCenter: parent.horizontalCenter
                            width: Math.min(620, parent.width - 80); height: 1
                            color: Theme.separator } }
            Flickable { width: parent.width
                        height: parent.height - 190 - 26 - 76
                        clip: true; contentHeight: lapCol.implicitHeight
                Column { id: lapCol
                         anchors.horizontalCenter: parent.horizontalCenter
                         width: Math.min(620, parent.width - 80)
                    Text { visible: win.laps.length === 0
                           width: parent.width; topPadding: 28
                           horizontalAlignment: Text.AlignHCenter
                           text: qsTr("No laps yet — press Lap while the stopwatch runs.")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.fontSize }
                    Repeater { model: win.laps
                        Item { required property var modelData
                               required property int index
                            width: lapCol.width; height: 38
                            Accessible.role: Accessible.ListItem
                            Accessible.name: qsTr("Lap %1, split %2, total %3%4")
                                .arg(modelData.n)
                                .arg(win.fmtSw(modelData.lap))
                                .arg(win.fmtSw(modelData.total))
                                .arg(modelData.n === win.lapExtreme("fast")
                                     ? qsTr(", fastest")
                                     : modelData.n === win.lapExtreme("slow")
                                       ? qsTr(", slowest") : "")
                            Text { anchors.left: parent.left
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: qsTr("Lap %1").arg(parent.modelData.n)
                                       + (parent.modelData.n === win.lapExtreme("fast")
                                          ? qsTr(" · Fastest")
                                          : parent.modelData.n === win.lapExtreme("slow")
                                            ? qsTr(" · Slowest") : "")
                                   color: parent.modelData.n === win.lapExtreme("fast")
                                       ? win.success
                                       : parent.modelData.n === win.lapExtreme("slow")
                                         ? Theme.dangerText : Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            Text { anchors.centerIn: parent
                                   text: win.fmtSw(parent.modelData.lap)
                                   color: parent.modelData.n === win.lapExtreme("fast")
                                       ? win.success
                                       : parent.modelData.n === win.lapExtreme("slow")
                                         ? Theme.dangerText : Theme.text
                                   font.family: Theme.monoFont
                                   font.pixelSize: Theme.fontSize }
                            Text { anchors.right: parent.right
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: win.fmtSw(parent.modelData.total)
                                   color: Theme.muted; font.family: Theme.monoFont
                                   font.pixelSize: Theme.fontSize }
                            Rectangle { visible: parent.index < win.laps.length - 1
                                        anchors.bottom: parent.bottom
                                        width: parent.width; height: 1
                                        color: Theme.separator } } } } }
            Row { anchors.horizontalCenter: parent.horizontalCenter; spacing: 18
                  height: 56; bottomPadding: 8
                Rectangle { id: lapBtn; width: 150; height: 32; radius: 16
                            anchors.verticalCenter: parent.verticalCenter
                            activeFocusOnTab: win.swRunning || win.swElapsed > 0
                            Keys.onSpacePressed: if (win.swRunning || win.swElapsed > 0) win.lapOrResetStopwatch()
                            Keys.onReturnPressed: if (win.swRunning || win.swElapsed > 0) win.lapOrResetStopwatch()
                            Keys.onEnterPressed: if (win.swRunning || win.swElapsed > 0) win.lapOrResetStopwatch()
                            color: !(win.swRunning || win.swElapsed > 0)
                                   ? Theme.disabledCapsule
                                   : lapArea.pressed ? Theme.selection
                                   : lapArea.containsMouse
                                   ? Theme.capsuleHover : Theme.capsule
                            border.color: lapBtn.activeFocus
                                          ? Theme.focusRing : Theme.hairline
                            border.width: lapBtn.activeFocus ? 1 : 1
                            Behavior on color { ColorAnimation {
                                duration: Theme.fadeMs } }
                    Text { anchors.centerIn: parent
                           text: win.swRunning || win.swElapsed === 0 ? qsTr("Lap") : qsTr("Reset")
                           color: (win.swRunning || win.swElapsed > 0)
                                  ? Theme.text : Theme.disabledText
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize }
                    MouseArea { id: lapArea; anchors.fill: parent
                        hoverEnabled: true
                        enabled: win.swRunning || win.swElapsed > 0
                        onClicked: win.lapOrResetStopwatch() }
                    Accessible.role: Accessible.Button
                    Accessible.onPressAction:
                        if (win.swRunning || win.swElapsed > 0)
                            win.lapOrResetStopwatch()
                    Accessible.name: win.swRunning || win.swElapsed === 0 ? qsTr("Lap") : qsTr("Reset") }
                Rectangle { id: swBtn; width: 150; height: 32; radius: 16
                            anchors.verticalCenter: parent.verticalCenter
                            activeFocusOnTab: true
                            Keys.onSpacePressed: win.toggleStopwatch()
                            Keys.onReturnPressed: win.toggleStopwatch()
                            Keys.onEnterPressed: win.toggleStopwatch()
                            border.color: "white"
                            border.width: swBtn.activeFocus ? 1 : 0
                            readonly property color base:
                                win.swRunning ? "#c62f35" : win.startGreen
                            color: swArea.pressed ? Qt.darker(base, 1.25)
                                 : swArea.containsMouse
                                   ? Qt.darker(base, 1.1) : base
                            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                    Text { anchors.centerIn: parent
                           text: win.swRunning ? qsTr("Stop") : qsTr("Start")
                           color: win.swRunning ? "white" : "#063d16"
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize
                           font.weight: Font.DemiBold }
                    MouseArea { id: swArea; anchors.fill: parent
                        hoverEnabled: true
                        onClicked: win.toggleStopwatch() }
                    Accessible.role: Accessible.Button
                    Accessible.onPressAction: win.toggleStopwatch()
                    Accessible.name: win.swRunning ? qsTr("Stop") : qsTr("Start") } }
        }

        // ================= Timer =================
        // Ref: hr/min/sec labels over huge thin 00:15:00, Timer label +
        // sound popup, Cancel + solid-green Start at the bottom.
        Column {
            anchors.fill: parent; spacing: 12
            visible: win.mode === "timer"
            opacity: visible ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
            Item { width: parent.width
                   // Recents add ~62px; without this the Cancel/Start
                   // row clips off the bottom at minimum height.
                   height: Math.max(8, parent.height - (win.timerActive ? 470 : 470)
                       - (timerRecentsCol.visible ? 62 : 0)) }
            Row { anchors.horizontalCenter: parent.horizontalCenter; spacing: 0
                  visible: !win.timerActive
                Text { width: 100; horizontalAlignment: Text.AlignHCenter
                       text: qsTr("hr"); color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.subhead }
                Item { width: 36; height: 1 }
                Text { width: 100; horizontalAlignment: Text.AlignHCenter
                       text: qsTr("min"); color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.subhead }
                Item { width: 36; height: 1 }
                Text { width: 100; horizontalAlignment: Text.AlignHCenter
                       text: qsTr("sec"); color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.subhead } }
            Row { anchors.horizontalCenter: parent.horizontalCenter; spacing: 0
                  visible: !win.timerActive
                TextInput { id: timerH; width: 100; height: 84
                    Accessible.role: Accessible.EditableText
                    Accessible.name: qsTr("Hours")
                    inputMethodHints: Qt.ImhDigitsOnly
                    validator: IntValidator { bottom: 0; top: 99 }
                    horizontalAlignment: TextInput.AlignRight
                    verticalAlignment: TextInput.AlignVCenter
                    color: activeFocus ? win.clockOrange : Theme.text
                    selectionColor: Theme.selection
                    selectedTextColor: Theme.text
                    font.family: Theme.font
                    font.pixelSize: 64; font.weight: Font.Light; clip: true
                    text: win.pad2(Math.floor(Math.ceil(win.timerRemainingMs / 1000) / 3600))
                    enabled: !win.timerRunning
                    onEditingFinished: win.applyTimerFields()
                    Rectangle { anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 12
                        height: parent.activeFocus ? 2 : 1
                        radius: height / 2
                        color: parent.activeFocus ? win.clockOrange
                             : win.timerRunning ? "transparent"
                                                : Theme.separator } }
                Text { width: 36; height: 84; text: ":"
                       horizontalAlignment: TextInput.AlignHCenter
                       verticalAlignment: TextInput.AlignVCenter
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: 64; font.weight: Font.Light }
                TextInput { id: timerM; width: 100; height: 84
                    Accessible.role: Accessible.EditableText
                    Accessible.name: qsTr("Minutes")
                    inputMethodHints: Qt.ImhDigitsOnly
                    validator: IntValidator { bottom: 0; top: 59 }
                    horizontalAlignment: TextInput.AlignHCenter
                    verticalAlignment: TextInput.AlignVCenter
                    color: activeFocus ? win.clockOrange : Theme.text
                    selectionColor: Theme.selection
                    selectedTextColor: Theme.text
                    font.family: Theme.font
                    font.pixelSize: 64; font.weight: Font.Light; clip: true
                    text: win.pad2(Math.floor(Math.ceil(win.timerRemainingMs / 1000) / 60) % 60)
                    enabled: !win.timerRunning
                    onEditingFinished: win.applyTimerFields()
                    Rectangle { anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 12
                        height: parent.activeFocus ? 2 : 1
                        radius: height / 2
                        color: parent.activeFocus ? win.clockOrange
                             : win.timerRunning ? "transparent"
                                                : Theme.separator } }
                Text { width: 36; height: 84; text: ":"
                       horizontalAlignment: TextInput.AlignHCenter
                       verticalAlignment: TextInput.AlignVCenter
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: 64; font.weight: Font.Light }
                TextInput { id: timerS; width: 100; height: 84
                    Accessible.role: Accessible.EditableText
                    Accessible.name: qsTr("Seconds")
                    inputMethodHints: Qt.ImhDigitsOnly
                    validator: IntValidator { bottom: 0; top: 59 }
                    horizontalAlignment: TextInput.AlignLeft
                    verticalAlignment: TextInput.AlignVCenter
                    color: activeFocus ? win.clockOrange : Theme.text
                    selectionColor: Theme.selection
                    selectedTextColor: Theme.text
                    font.family: Theme.font
                    font.pixelSize: 64; font.weight: Font.Light; clip: true
                    text: win.pad2(Math.ceil(win.timerRemainingMs / 1000) % 60)
                    enabled: !win.timerRunning
                    onEditingFinished: win.applyTimerFields()
                    Rectangle { anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 12
                        height: parent.activeFocus ? 2 : 1
                        radius: height / 2
                        color: parent.activeFocus ? win.clockOrange
                             : win.timerRunning ? "transparent"
                                                : Theme.separator } } }
            Item { visible: win.timerActive
                   width: 272; height: 272
                   anchors.horizontalCenter: parent.horizontalCenter
                Canvas { id: timerRing; anchors.fill: parent
                    property real frac: win.timerTotal > 0
                        ? Math.max(0, Math.min(1, win.timerRemainingMs
                                               / (win.timerTotal * 1000)))
                        : 0
                    onFracChanged: requestPaint()
                    // Track colour is appearance-dependent; repaint
                    // on a live light/dark flip like worldMap does.
                    property bool darkNow: Theme.dark
                    onDarkNowChanged: requestPaint()
                    Component.onCompleted: requestPaint()
                    onPaint: {
                        var ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        var cx = width / 2, cy = height / 2
                        var r = Math.min(width, height) / 2 - 8
                        ctx.lineWidth = 9; ctx.lineCap = "round"
                        // White track vanished on the light body.
                        ctx.strokeStyle = Theme.dark
                            ? "rgba(255,255,255,0.16)"
                            : "rgba(0,0,0,0.14)"
                        ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2)
                        ctx.stroke()
                        if (timerRing.frac > 0) {
                            ctx.strokeStyle = "#ff9f0a"
                            ctx.beginPath()
                            ctx.arc(cx, cy, r, -Math.PI / 2,
                                    -Math.PI / 2
                                    + Math.PI * 2 * timerRing.frac)
                            ctx.stroke()
                        }
                    } }
                Column { anchors.centerIn: parent; spacing: 4
                    GlassIcon { name: "bell"; width: 18; height: 18
                                color: "#ff9f0a"
                                anchors.horizontalCenter: parent.horizontalCenter }
                    Text { anchors.horizontalCenter: parent.horizontalCenter
                           text: win.fmtTimer(win.timerRemainingMs)
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: 52; font.weight: Font.Light }
                    Text { anchors.horizontalCenter: parent.horizontalCenter
                           text: win.timerFinished ? qsTr("Finished")
                               : qsTr("Ends %1").arg(Qt.formatTime(
                                     new Date(win.timerRunning
                                              ? win.timerEndAt
                                              : Date.now()
                                                + win.timerRemainingMs),
                                     "h:mm AP"))
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout } } }
            Column { anchors.horizontalCenter: parent.horizontalCenter; spacing: 6
                Text { anchors.horizontalCenter: parent.horizontalCenter
                       width: Math.min(implicitWidth, 420)
                       elide: Text.ElideRight
                       horizontalAlignment: Text.AlignHCenter
                       text: win.timerLabel.length > 0 ? win.timerLabel
                             : qsTr("Timer")
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: 11 }
                Rectangle { id: soundBtn; width: 190; height: 28; radius: 14
                            anchors.horizontalCenter: parent.horizontalCenter
                            activeFocusOnTab: true
                            Keys.onSpacePressed: soundPop.openAt(soundBtn)
                            Keys.onReturnPressed: soundPop.openAt(soundBtn)
                            Keys.onEnterPressed: soundPop.openAt(soundBtn)
                            border.color: soundBtn.activeFocus
                                          ? Theme.focusRing : Theme.hairline
                            border.width: soundBtn.activeFocus ? 1 : 1
                            color: soundArea.pressed ? Theme.selection
                                 : soundArea.containsMouse
                                   ? Theme.capsuleHover : Theme.capsule
                            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                    Row { anchors.centerIn: parent; spacing: 6
                        Text { text: win.alarmSoundLabel(win.timerSound); color: Theme.text
                               font.family: Theme.font; font.pixelSize: 12
                               anchors.verticalCenter: parent.verticalCenter }
                        GlassIcon { name: "chevron-down"; width: 11; height: 11
                                    color: Theme.muted
                                    anchors.verticalCenter: parent.verticalCenter } }
                    MouseArea { id: soundArea; anchors.fill: parent
                        hoverEnabled: true
                        onClicked: soundPop.openAt(soundBtn) }
                    Accessible.role: Accessible.Button
                    Accessible.onPressAction: soundPop.openAt(soundBtn)
                    Accessible.name: qsTr("Timer sound, %1")
                        .arg(win.alarmSoundLabel(win.timerSound)) }
                GlassTextField { id: timerLabelField; width: 190
                    visible: !win.timerActive
                    anchors.horizontalCenter: parent.horizontalCenter
                    placeholder: qsTr("Label (optional)")
                    onTextChanged: win.timerLabel = text.trim()
                    onAccepted: win.saveTimer() }
                Text { anchors.horizontalCenter: parent.horizontalCenter
                       visible: !win.timerActive
                       text: Clock.daemonRunning
                              ? qsTr("Rings with this tone when the timer ends — in the background too, even if Clock is closed.")
                              : qsTr("Rings with this tone while Clock is open. The alarm daemon isn't running, so a timer ending while Clock is closed is reported on relaunch instead of ringing.")
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.caption
                       width: Math.min(implicitWidth, 420)
                       wrapMode: Text.Wrap
                       horizontalAlignment: Text.AlignHCenter } }
            Row { anchors.horizontalCenter: parent.horizontalCenter; spacing: 8
                  visible: !win.timerActive
                Repeater { model: [1, 5, 10, 15, 30, 60]
                    Rectangle { id: presetChip; required property int modelData
                        width: 64; height: 28; radius: 14
                        activeFocusOnTab: !win.timerRunning
                        Keys.onSpacePressed: if (!win.timerRunning) presetArea.clicked(null)
                        Keys.onReturnPressed: if (!win.timerRunning) presetArea.clicked(null)
                        Keys.onEnterPressed: if (!win.timerRunning) presetArea.clicked(null)
                        color: win.timerRunning ? Theme.disabledCapsule
                               : presetArea.pressed ? Theme.selection
                               : win.timerTotal === presetChip.modelData * 60
                               ? Theme.selection
                               : presetArea.containsMouse ? Theme.capsuleHover
                                                          : Theme.capsule
                        border.color: presetChip.activeFocus
                                      || win.timerTotal
                                         === presetChip.modelData * 60
                                      ? win.clockOrange : Theme.hairline
                        border.width: presetChip.activeFocus ? 1 : 1
                        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                        Text { anchors.centerIn: parent
                               text: presetChip.modelData < 60 ? qsTr("%1 min").arg(presetChip.modelData)
                                                    : qsTr("1 hr")
                               color: win.timerRunning
                                      ? Theme.disabledText : Theme.text
                               font.family: Theme.font
                               font.pixelSize: Theme.callout
                               font.weight: win.timerTotal
                                            === presetChip.modelData * 60
                                            ? Font.DemiBold : Font.Normal }
                        MouseArea { id: presetArea; anchors.fill: parent
                            hoverEnabled: true
                            enabled: !win.timerRunning
                            onClicked: {
                                win.timerTotal = presetChip.modelData * 60
                                win.timerRemainingMs = win.timerTotal * 1000
                                win.timerFinished = false
                                win.saveTimer() } }
                        Accessible.role: Accessible.Button
                        Accessible.name: presetChip.modelData < 60
                            ? qsTr("%1 minute timer").arg(presetChip.modelData)
                            : qsTr("1 hour timer")
                        Accessible.checkable: true
                        Accessible.checked:
                            win.timerTotal === presetChip.modelData * 60
                        Accessible.onPressAction:
                            if (!win.timerRunning) presetArea.clicked(null)
                        } } }
            // Recents: timers actually started before, newest first.
            // Tap restarts that exact duration + label; the x removes
            // one, Clear removes all. Nothing is seeded — a fresh
            // install shows no row at all.
            Column { id: timerRecentsCol
                     anchors.horizontalCenter: parent.horizontalCenter
                     spacing: 6
                     visible: Clock.timerRecents.length > 0 && !win.timerActive
                Row { anchors.horizontalCenter: parent.horizontalCenter
                      spacing: 8
                    Text { text: qsTr("Recents"); color: Theme.muted
                           font.family: Theme.font; font.pixelSize: 11
                           font.weight: Font.DemiBold
                           anchors.verticalCenter: parent.verticalCenter }
                    Text { id: clearRecents; text: qsTr("Clear")
                           color: win.timerRunning ? Theme.disabledText
                                                   : win.clockOrange
                           activeFocusOnTab: !win.timerRunning
                           Keys.onSpacePressed: if (!win.timerRunning) Clock.clearTimerRecents()
                           Keys.onReturnPressed: if (!win.timerRunning) Clock.clearTimerRecents()
                           Keys.onEnterPressed: if (!win.timerRunning) Clock.clearTimerRecents()
                           font.family: Theme.font; font.pixelSize: 11
                           font.underline: clearRecents.activeFocus
                           anchors.verticalCenter: parent.verticalCenter
                           MouseArea { anchors.fill: parent
                                       anchors.margins: -4
                                       enabled: !win.timerRunning
                                       cursorShape: Qt.PointingHandCursor
                                       onClicked: Clock.clearTimerRecents() }
                           Accessible.role: Accessible.Button
                           Accessible.onPressAction:
                               if (!win.timerRunning)
                                   Clock.clearTimerRecents()
                           Accessible.name: qsTr("Clear recent timers") } }
                Flow { anchors.horizontalCenter: parent.horizontalCenter
                       width: Math.min(parent.parent.width - 80, 760)
                       spacing: 8
                    Repeater { model: Clock.timerRecents
                        Rectangle { id: recentChip
                            required property var modelData
                            objectName: "localFocus"
                            activeFocusOnTab: !win.timerRunning
                            Keys.onSpacePressed: if (!win.timerRunning) win.startRecentTimer(recentChip.modelData)
                            Keys.onReturnPressed: if (!win.timerRunning) win.startRecentTimer(recentChip.modelData)
                            Keys.onEnterPressed: if (!win.timerRunning) win.startRecentTimer(recentChip.modelData)
                            Keys.onDeletePressed: if (!win.timerRunning)
                                Clock.removeTimerRecent(
                                recentChip.modelData.seconds,
                                recentChip.modelData.label)
                            width: Math.min(recentText.implicitWidth, 220) + 44
                            height: 30; radius: 15
                            color: win.timerRunning
                                   ? Theme.disabledCapsule
                                   : recentArea.containsMouse
                                   ? Theme.capsuleHover : Theme.capsule
                            border.color: recentChip.activeFocus
                                          ? Theme.focusRing : Theme.hairline
                            border.width: recentChip.activeFocus ? 1 : 1
                            Behavior on color { ColorAnimation {
                                duration: Theme.fadeMs } }
                            Text { id: recentText
                                   anchors.left: parent.left
                                   anchors.leftMargin: 14
                                   anchors.verticalCenter: parent.verticalCenter
                                   width: Math.min(implicitWidth, 220)
                                   elide: Text.ElideRight
                                   text: win.fmtTimer(recentChip.modelData.seconds * 1000)
                                         + (recentChip.modelData.label
                                            ? "  ·  " + recentChip.modelData.label : "")
                                   color: win.timerRunning
                                          ? Theme.disabledText : Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.callout }
                            GlassIcon { anchors.right: parent.right
                                   anchors.rightMargin: 10
                                   anchors.verticalCenter: parent.verticalCenter
                                   name: "x"; width: 11; height: 11
                                   color: win.timerRunning
                                          ? Theme.disabledText : Theme.muted
                                   MouseArea { anchors.fill: parent
                                               anchors.margins: -6
                                               enabled: !win.timerRunning
                                               cursorShape: Qt.PointingHandCursor
                                               onClicked: Clock.removeTimerRecent(
                                                   recentChip.modelData.seconds,
                                                   recentChip.modelData.label) }
                                   Accessible.role: Accessible.Button
                                   Accessible.onPressAction:
                                       if (!win.timerRunning)
                                           Clock.removeTimerRecent(
                                               recentChip.modelData.seconds,
                                               recentChip.modelData.label)
                                   Accessible.name: qsTr("Remove recent timer") }
                            MouseArea { id: recentArea; anchors.fill: parent
                                        anchors.rightMargin: 28
                                        hoverEnabled: true
                                        enabled: !win.timerRunning
                                        cursorShape: Qt.PointingHandCursor
                                        onClicked: win.startRecentTimer(
                                                       recentChip.modelData) }
                            Accessible.role: Accessible.Button
                            Accessible.onPressAction:
                                if (!win.timerRunning)
                                    win.startRecentTimer(recentChip.modelData)
                            Accessible.description: qsTr("Delete removes this recent timer.")
                            Accessible.name: qsTr("Start %1 timer%2")
                                .arg(win.fmtTimer(recentChip.modelData.seconds * 1000))
                                .arg(recentChip.modelData.label
                                     ? " " + recentChip.modelData.label : "") } } } }
            Item { width: parent.width; height: 24 }
            Row { anchors.horizontalCenter: parent.horizontalCenter; spacing: 18
                  height: 56; bottomPadding: 8
                Rectangle { id: cancelBtn; width: 150; height: 32; radius: 16
                            anchors.verticalCenter: parent.verticalCenter
                            activeFocusOnTab: win.timerRemainingMs
                                              < win.timerTotal * 1000
                                              || win.timerRunning
                            Keys.onSpacePressed: if (cancelArea.enabled) cancelArea.clicked(null)
                            Keys.onReturnPressed: if (cancelArea.enabled) cancelArea.clicked(null)
                            Keys.onEnterPressed: if (cancelArea.enabled) cancelArea.clicked(null)
                            color: !(win.timerRemainingMs
                                     < win.timerTotal * 1000
                                     || win.timerRunning)
                                   ? Theme.disabledCapsule
                                   : cancelArea.pressed ? Theme.selection
                                   : cancelArea.containsMouse
                                   ? Theme.capsuleHover : Theme.capsule
                            border.color: cancelBtn.activeFocus
                                          ? Theme.focusRing : Theme.hairline
                            border.width: cancelBtn.activeFocus ? 1 : 1
                            Behavior on color { ColorAnimation {
                                duration: Theme.fadeMs } }
                    Text { anchors.centerIn: parent; text: qsTr("Cancel")
                           color: win.timerRemainingMs < win.timerTotal * 1000
                                  || win.timerRunning
                                  ? Theme.text : Theme.disabledText
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize }
                    MouseArea { id: cancelArea; anchors.fill: parent
                        hoverEnabled: true
                        enabled: win.timerRemainingMs < win.timerTotal * 1000
                                 || win.timerRunning
                        onClicked: { win.timerRunning = false
                                     win.timerFinished = false
                                     Clock.stopTimerSound()
                                     win.timerRemainingMs = win.timerTotal * 1000
                                     win.saveTimer() } }
                    Accessible.role: Accessible.Button
                    Accessible.onPressAction:
                        if (cancelArea.enabled) cancelArea.clicked(null)
                    Accessible.name: qsTr("Cancel") }
                Rectangle { id: timerBtn; width: 150; height: 32; radius: 16
                            anchors.verticalCenter: parent.verticalCenter
                            activeFocusOnTab: true
                            Keys.onSpacePressed: win.startOrPauseTimer()
                            Keys.onReturnPressed: win.startOrPauseTimer()
                            Keys.onEnterPressed: win.startOrPauseTimer()
                            border.color: win.timerRunning
                                          ? "#1c1c20" : "white"
                            border.width: timerBtn.activeFocus ? 1 : 0
                            readonly property color base:
                                win.timerRunning ? "#ff9f0a" : win.startGreen
                            color: timerArea.pressed ? Qt.darker(base, 1.25)
                                 : timerArea.containsMouse
                                   ? Qt.darker(base, 1.1) : base
                            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                    Text { anchors.centerIn: parent
                           text: win.timerRunning ? qsTr("Pause")
                               : win.timerRemainingMs < win.timerTotal * 1000
                                 && win.timerRemainingMs > 0 ? qsTr("Resume")
                                 : qsTr("Start")
                           color: win.timerRunning ? "#1c1c20" : "#063d16"
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize
                           font.weight: Font.DemiBold }
                    MouseArea { id: timerArea; anchors.fill: parent
                        hoverEnabled: true
                        onClicked: win.startOrPauseTimer() }
                    Accessible.role: Accessible.Button
                    Accessible.onPressAction: win.startOrPauseTimer()
                    Accessible.name: win.timerRunning ? qsTr("Pause") : qsTr("Start") } }
        }
    }

    GlassPopover { id: alarmSoundPop; panelWidth: 250; panelHeight: 152
        Column { anchors.fill: parent; spacing: 2
            Repeater { model: ["glass-dawn", "glass-chime", "glass-pulse", "none"]
                Rectangle { id: alarmSndOpt; required property string modelData
                    width: parent.width; height: 30; radius: Theme.radiusRow
                    activeFocusOnTab: true
                    Keys.onSpacePressed: alarmSndArea.clicked(null)
                    Keys.onReturnPressed: alarmSndArea.clicked(null)
                    Keys.onEnterPressed: alarmSndArea.clicked(null)
                    border.color: alarmSndOpt.activeFocus
                                  ? Theme.focusRing : "transparent"
                    border.width: alarmSndOpt.activeFocus ? 1 : 0
                    color: alarmSndArea.pressed ? Theme.selection
                         : alarmSndArea.containsMouse ? Theme.hover
                                                      : "transparent"
                    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                    Text { anchors.left: parent.left; anchors.leftMargin: 12
                           anchors.verticalCenter: parent.verticalCenter
                           text: win.alarmSoundLabel(alarmSndOpt.modelData)
                           color: Theme.text
                           font.family: Theme.font; font.pixelSize: Theme.fontSize }
                    GlassIcon { visible: Clock.alarmSound === alarmSndOpt.modelData
                        name: "check"; width: 13; height: 13; color: win.clockOrange
                        anchors.right: parent.right; anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter }
                    MouseArea { id: alarmSndArea; anchors.fill: parent
                        hoverEnabled: true
                        onClicked: {
                            Clock.saveAlarmSound(alarmSndOpt.modelData)
                            alarmSoundPop.close()
                            if (alarmSndOpt.modelData !== "none")
                                Clock.previewAlarmSound() } }
                    Accessible.role: Accessible.RadioButton
                    Accessible.checkable: true
                    Accessible.name: win.alarmSoundLabel(alarmSndOpt.modelData)
                    Accessible.checked:
                        Clock.alarmSound === alarmSndOpt.modelData
                    Accessible.onPressAction: alarmSndArea.clicked(null)
                    } } } }
    GlassPopover { id: soundPop; panelWidth: 230; panelHeight: 152
        Column { anchors.fill: parent; spacing: 2
            Repeater { model: ["glass-dawn", "glass-chime", "glass-pulse", "none"]
                Rectangle { id: sndOpt; required property string modelData
                    width: parent.width; height: 30; radius: Theme.radiusRow
                    activeFocusOnTab: true
                    Keys.onSpacePressed: sndArea.clicked(null)
                    Keys.onReturnPressed: sndArea.clicked(null)
                    Keys.onEnterPressed: sndArea.clicked(null)
                    border.color: sndOpt.activeFocus
                                  ? Theme.focusRing : "transparent"
                    border.width: sndOpt.activeFocus ? 1 : 0
                    color: sndArea.pressed ? Theme.selection
                         : sndArea.containsMouse ? Theme.hover
                                                 : "transparent"
                    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                    Text { anchors.left: parent.left; anchors.leftMargin: 12
                           anchors.verticalCenter: parent.verticalCenter
                           text: win.alarmSoundLabel(sndOpt.modelData)
                           color: Theme.text
                           font.family: Theme.font; font.pixelSize: Theme.fontSize }
                    GlassIcon { visible: win.timerSound === sndOpt.modelData
                        name: "check"; width: 13; height: 13; color: win.clockOrange
                        anchors.right: parent.right; anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter }
                    MouseArea { id: sndArea; anchors.fill: parent
                        hoverEnabled: true
                        onClicked: {
                            win.timerSound = sndOpt.modelData
                            Clock.saveTimerSound(win.timerSound)
                            soundPop.close()
                            if (sndOpt.modelData !== "none")
                                Clock.previewTimerSound() } }
                    Accessible.role: Accessible.RadioButton
                    Accessible.checkable: true
                    Accessible.name: win.alarmSoundLabel(sndOpt.modelData)
                    Accessible.checked: win.timerSound === sndOpt.modelData
                    Accessible.onPressAction: sndArea.clicked(null)
                    } } } }
    // Space starts/stops the stopwatch and timer (macOS grammar).
    Shortcut { sequence: "Space"
               enabled: win.mode === "stopwatch" && !win.addCityOpen
                        && !win.editorOpen && win.focusIsBare()
               onActivated: win.toggleStopwatch() }
    Shortcut { sequence: "Space"
               enabled: win.mode === "timer" && !win.addCityOpen
                        && !win.editorOpen && win.focusIsBare()
               onActivated: win.startOrPauseTimer() }
    // Error pill with its own ground: bare red text over the
    // timer/alarm controls was unreadable where it overlapped.
    Rectangle { anchors.bottom: parent.bottom; anchors.bottomMargin: 8
           anchors.left: parent.left; anchors.leftMargin: 20
           visible: Clock.error.length > 0; z: 80
           width: errorRow.implicitWidth + 24
           height: errorRow.implicitHeight + 16
           radius: Theme.radiusMedia; color: Theme.panelColor
           border.color: Theme.hairline; border.width: 1
        Row { id: errorRow; anchors.centerIn: parent; spacing: 8
            GlassIcon { name: "warning"; width: 15; height: 15
                        color: Theme.dangerText
                        anchors.verticalCenter: parent.verticalCenter }
            Text { width: Math.min(implicitWidth, win.width - 120, 520)
               wrapMode: Text.Wrap
               text: Clock.error; color: Theme.dangerText
               font.family: Theme.font; font.pixelSize: 12
               Accessible.role: Accessible.AlertMessage
               Accessible.name: Clock.error } } }
}
