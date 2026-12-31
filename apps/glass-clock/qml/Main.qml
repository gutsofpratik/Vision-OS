import QtQuick
import QtQuick.Window
import QtQuick.Layouts
import GlassUI
import GlassClock

// Clock: World Clock / Alarms / Stopwatch / Timers, macOS grammar:
// map + city rows; Sleep Schedule + Other alarms; big digits +
// Lap/Reset/Start-Stop; duration + Cancel/Start-Pause. Nothing else.
// Real QTimeZone data + JSON persistence via the Clock backend.
// Alarms and the countdown timer ring in the background via
// glass-alarmd when it is running (real status shown in the
// Alarms pane; the in-app timer ring stays silent then, so it
// never rings twice). Without the daemon the timer rings only
// while this app is open and is reported on relaunch -- stated
// in the UI, not faked.
GlassWindow {
    id: win
    // batch922 F7: mirror chrome/rows for RTL locales (applied
    // per Item surface below; Window itself cannot mirror).
    readonly property bool rtl:
        Qt.application.layoutDirection === Qt.RightToLeft
    // True when no control holds keyboard focus (root item / no
    // Accessible role), so bare-key shortcuts may fire; a focused
    // button/field/segmented owns Space/Return/arrows instead
    // (Shortcut otherwise wins over the focused item's Keys).
    function focusIsBare() { return win.roleOf(win.activeFocusItem)
                                    === Accessible.NoRole }
    // batch922 (Testing batch918): popover focus/modal helpers.
    property var returnFocus: null
    property bool confirmNewTimer: false
    property bool timerZeroHint: false
    property int suggHighlight: -1
    function setMode(v) {
        if (win.editorOpen) win.closeEditor()
        win.addCityOpen = false; win.confirmNewTimer = false
        win.mode = v
    }
    function closeEditor() {
        win.editorOpen = false
        if (win.returnFocus && win.returnFocus.visible)
            win.returnFocus.forceActiveFocus()
        win.returnFocus = null
    }
    function closeAddCity() {
        win.addCityOpen = false; win.suggHighlight = -1
        if (win.returnFocus && win.returnFocus.visible)
            win.returnFocus.forceActiveFocus()
        win.returnFocus = null
    }
    function dismissBanner() {
        // F4: stop only the banner's own sound.
        win.bannerIsAlarm ? Clock.stopAlarmSound() : Clock.stopTimerSound()
        win.banner = ""
    }
    function collectFocusable(item, out) {
        for (var i = 0; i < item.children.length; ++i) {
            var c = item.children[i]
            if (c.visible && c.enabled && c.activeFocusOnTab) out.push(c)
            else win.collectFocusable(c, out)
        }
        return out
    }
    function trapTab(back) {
        var rootItem = win.editorOpen ? alarmEditor : addCityPanel
        var list = win.collectFocusable(rootItem, [])
        if (list.length === 0) return
        var cur = -1
        for (var n = win.activeFocusItem; n && cur < 0; n = n.parent)
            cur = list.indexOf(n)
        var next = cur < 0 ? 0
            : (cur + (back ? -1 : 1) + list.length) % list.length
        list[next].forceActiveFocus()
    }
    // F7: one locale time-format source for displayed clock times
    // (editor/sleep fields stay HH:mm input grammar).
    function fmtClock(hhmm) {
        var parts = String(hhmm).split(":")
        if (parts.length < 2) return hhmm
        var d = new Date(); d.setHours(parseInt(parts[0]), parseInt(parts[1]), 0, 0)
        return Qt.formatTime(d, Qt.locale().timeFormat(Locale.ShortFormat))
    }
    // F7: chip order from locale first day (1=Mon..7=Sun); values
    // stay 0=Mon..6=Sun so stored day CSVs are unchanged.
    function dayOrder() {
        var start = Qt.locale().firstDayOfWeek - 1, out = []
        for (var i = 0; i < 7; ++i) out.push((start + i) % 7)
        return out
    }
    function newTimer() {
        win.confirmNewTimer = false
        win.timerRunning = false; win.timerFinished = false
        Clock.stopTimerSound()
        win.timerTotal = 900; win.timerRemainingMs = 900000
        win.timerLabel = ""; win.timerZeroHint = false
        win.saveTimer()
    }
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
            win.swMonoStart = Clock.monotonicMs() - win.swElapsed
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
            win.timerFinished = tm.finished === true
            if (tm.running) {
                win.timerEndAt = tm.endAtMs
                win.timerMonoEnd = Clock.monotonicMs() + tm.remainingMs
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
        else if (st === "timer-sound") win.mode = "timer"
        else if (st === "sleep") win.mode = "alarms"
        else if (st === "world" || st === "alarms"
                 || st === "stopwatch" || st === "timer")
            win.mode = st
        // Screenshot QA hook (inert in normal use): running timer ring.
        if (Qt.application.arguments.indexOf("--timer-ring") >= 0) {
            win.mode = "timer"; win.timerTotal = 900
            win.timerRemainingMs = 754000
            win.timerEndAt = Date.now() + win.timerRemainingMs
            win.timerMonoEnd = Clock.monotonicMs() + win.timerRemainingMs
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
    onBannerChanged: if (win.banner.length > 0 && !win.editorOpen
                            && !win.addCityOpen)
                         dismissBtn.forceActiveFocus()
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

    // Stopwatch state, persisted via the backend on every change:
    // a running stopwatch keeps counting while Clock is closed
    // (wall-clock anchor), laps survive relaunch, Reset clears it.
    property real swElapsed: 0
    property bool swRunning: false
    property real swStart: 0       // wall anchor (persisted)
    property real swMonoStart: 0   // monotonic anchor (in-session)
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
            win.swElapsed = Clock.monotonicMs() - win.swMonoStart
            win.swRunning = false
        } else {
            win.swStart = Date.now() - win.swElapsed
            win.swMonoStart = Clock.monotonicMs() - win.swElapsed
            win.swRunning = true
        }
        win.saveStopwatch()
    }
    function lapOrResetStopwatch() {
        if (win.swRunning) {
            win.swElapsed = Clock.monotonicMs() - win.swMonoStart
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
    property real timerEndAt: 0      // wall end (persisted/display)
    property real timerMonoEnd: 0    // monotonic end (countdown)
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
    function normalizeTimerFields(secs) {
        // F3: overflow carries (90 min -> 1:30) instead of the
        // validator silently rejecting the typed value.
        timerH.text = win.pad2(Math.floor(secs / 3600))
        timerM.text = win.pad2(Math.floor(secs / 60) % 60)
        timerS.text = win.pad2(secs % 60)
    }
    function applyTimerFields() {
        if (win.timerRunning) return true
        var h = parseInt(timerH.text) || 0
        var m = parseInt(timerM.text) || 0
        var sec = parseInt(timerS.text) || 0
        var secs = h * 3600 + m * 60 + sec
        if (secs <= 0) { win.timerZeroHint = true; return false }
        win.timerZeroHint = false
        if (m > 59 || sec > 59) win.normalizeTimerFields(secs)
        if (secs !== Math.ceil(win.timerRemainingMs / 1000)
                || win.timerFinished) {
            win.timerTotal = secs
            win.timerRemainingMs = secs * 1000
            win.timerFinished = false
            win.saveTimer()
        }
        return true
    }

    // One start/pause path for the button and Space, so a
    // started timer is always recorded the same way.
    function startOrPauseTimer() {
        if (win.timerRunning) {
            win.timerRemainingMs = Math.max(0, win.timerMonoEnd
                                                - Clock.monotonicMs())
            win.timerRunning = false
            win.timerFinished = win.timerRemainingMs <= 0
            win.saveTimer()
            return
        }
        // Setup fields only govern a fresh timer; applying them
        // to a paused timer reset Resume to the full duration.
        if (!win.timerActive && !win.applyTimerFields()) return
        if (win.timerRemainingMs <= 0)
            win.timerRemainingMs = win.timerTotal * 1000
        win.timerFinished = false
        win.timerEndAt = Date.now() + win.timerRemainingMs
        win.timerMonoEnd = Clock.monotonicMs() + win.timerRemainingMs
        win.timerRunning = true
        win.saveTimer()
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
        id: face
        property string timeText: "00:00" // HH:mm
        property string cityName: ""
        // Seconds are zone-independent (offsets are whole
        // minutes), so one live second hand serves every row.
        // It steps once a second -- never sweeps -- which is
        // also the Reduce Motion behaviour.
        property int seconds: win.secTick % 60
        width: 46; height: 46
        // Disabled rows fade the face like the rest of the row.
        opacity: enabled ? 1 : 0.45
        // Strict shape + range: malformed zone data must draw
        // the placeholder face, never NaN or wrapped hands.
        readonly property var _parts:
            /^\s*(\d{1,2}):(\d{1,2})(?::(\d{1,2}))?\s*$/.exec(timeText)
        readonly property bool valid: _parts !== null
            && parseInt(_parts[1]) <= 23 && parseInt(_parts[2]) <= 59
            && (_parts[3] === undefined || parseInt(_parts[3]) <= 59)
        readonly property int _hh: valid ? parseInt(_parts[1]) : 0
        readonly property int _mm: valid ? parseInt(_parts[2]) : 0
        readonly property int _ss: valid && _parts[3] !== undefined
            ? parseInt(_parts[3])
            : Math.max(0, Math.min(59, seconds))
        // Live gate for the swallow area + AT: an invisible
        // (hidden / opacity-0) face must not eat row clicks.
        readonly property bool _live: {
            if (!face.visible) return false
            for (var p = face; p; p = p.parent)
                if (p.opacity <= 0) return false
            return true
        }
        Accessible.role: Accessible.StaticText
        Accessible.ignored: !_live
        Accessible.name: !valid
            ? (cityName ? qsTr("%1, time unavailable").arg(cityName)
                        : qsTr("Time unavailable"))
            : (cityName ? qsTr("%1, %2").arg(cityName).arg(timeText.trim())
                        : timeText.trim())
        onTimeTextChanged: requestPaint()
        onSecondsChanged: requestPaint()
        onEnabledChanged: requestPaint()
        // Appearance flips repaint now, not at the next minute.
        Connections {
            target: Theme
            function onDarkChanged() { face.requestPaint() }
            function onIncreaseContrastChanged() { face.requestPaint() }
            function onReduceTransparencyChanged() { face.requestPaint() }
            function onGlassAlphaChanged() { face.requestPaint() }
        }
        // Swallow clicks on the face (they used to fall through
        // to the row hover/remove zone); wheel is left alone so
        // the city Flickable still scrolls.
        MouseArea {
            anchors.fill: parent
            enabled: face._live
            acceptedButtons: Qt.LeftButton | Qt.RightButton
                             | Qt.MiddleButton
            onClicked: function(mouse) { mouse.accepted = true }
        }
        onPaint: {
            var ctx = getContext("2d"); ctx.reset()
            var cx = width / 2, cy = height / 2
            var r = Math.max(0, Math.min(width, height) / 2 - 1)
            if (r <= 0) return
            var k = r / 22 // 46px row face is the design size
            var ic = Theme.increaseContrast
            ctx.fillStyle = Theme.solidGlass || !Theme.dark
                ? "#ffffff" : "#f2f2f5"
            ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2); ctx.fill()
            ctx.strokeStyle = ic ? "rgba(0,0,0,0.65)"
                : Theme.dark ? "rgba(0,0,0,0.25)" : "rgba(0,0,0,0.18)"
            ctx.lineWidth = ic ? Math.max(1, 1.5 * k) : 1; ctx.stroke()
            var ink = ic ? "#000000" : "#1c1c20"
            // Numerals scale with the face and drop out at mini
            // sizes instead of collapsing into a centre blob.
            if (Math.min(width, height) >= 28) {
                var fs = Math.max(5, 7 * k)
                ctx.fillStyle = ink
                ctx.font = "600 " + fs + "px Inter"
                ctx.textAlign = "center"; ctx.textBaseline = "middle"
                for (var n = 1; n <= 12; ++n) {
                    var a = n * Math.PI / 6 - Math.PI / 2
                    ctx.fillText(String(n),
                                 cx + Math.cos(a) * (r - fs),
                                 cy + Math.sin(a) * (r - fs)) }
            }
            if (!valid) {
                // Placeholder: blank face, neutral pin, no hands.
                ctx.fillStyle = "rgba(0,0,0,0.35)"
                ctx.beginPath()
                ctx.arc(cx, cy, Math.max(1, 2 * k), 0, Math.PI * 2)
                ctx.fill()
                return
            }
            function hand(angle, len, w, col, tail) {
                ctx.strokeStyle = col; ctx.lineWidth = w
                ctx.lineCap = "round"; ctx.beginPath()
                ctx.moveTo(cx - Math.cos(angle) * (tail || 0),
                           cy - Math.sin(angle) * (tail || 0))
                ctx.lineTo(cx + Math.cos(angle) * len,
                           cy + Math.sin(angle) * len); ctx.stroke() }
            hand((_hh % 12 + _mm / 60) * Math.PI / 6 - Math.PI / 2,
                 Math.max(2, r - 14 * k), Math.max(1, 2.4 * k), ink)
            hand((_mm + _ss / 60) * Math.PI / 30 - Math.PI / 2,
                 Math.max(2, r - 9 * k), Math.max(0.8, 1.6 * k), ink)
            // Red second hand for the red centre pin (macOS).
            hand(_ss * Math.PI / 30 - Math.PI / 2,
                 Math.max(2, r - 5 * k), Math.max(0.8, 1 * k),
                 "#e5484d", 4 * k)
            ctx.fillStyle = "#e5484d"
            ctx.beginPath()
            ctx.arc(cx, cy, Math.max(1, 2 * k), 0, Math.PI * 2)
            ctx.fill()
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
    function openEditor(alarm, invoker) {
        win.returnFocus = invoker || win.activeFocusItem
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
        if (!Clock.error) win.closeEditor()
    }
    // Alarm check runs every second regardless of visibility or
    // focus: an alarm due while Clock is minimised/inactive still
    // rings (backend plays the tone) and banners. With the daemon
    // running dueAlarm() stays silent -- it owns firing then.
    Timer { interval: 1000; repeat: true; running: true
        onTriggered: {
            win.tick++
            var due = Clock.dueAlarm()
            if (due.length > 0) {
                win.banner = due
                win.bannerIsAlarm = true
            }
        } }
    // Display tick: 33 ms where centiseconds show (100 ms made
    // them jump by 10), 100 ms for the timer ring; elapsed itself
    // is monotonic-anchored, so tick jitter never skews it.
    Timer { interval: win.mode === "stopwatch" ? 33 : 100
        repeat: true
        running: win.visible && win.visibility !== Window.Minimized
                 && ((win.swRunning && win.mode === "stopwatch")
                     || (win.timerRunning && win.mode === "timer"))
        onTriggered: {
            if (win.swRunning)
                win.swElapsed = Clock.monotonicMs() - win.swMonoStart
            if (win.timerRunning) {
                win.timerRemainingMs = Math.max(0, win.timerMonoEnd
                                                    - Clock.monotonicMs())
                if (win.timerRemainingMs <= 0) {
                    win.timerRunning = false
                    win.timerFinished = true
                    win.saveTimer()
                    win.banner = win.timerLabel.length > 0
                        ? qsTr("Timer finished · %1").arg(win.timerLabel)
                        : qsTr("Timer finished")
                    win.bannerIsAlarm = false
                    if (!Clock.daemonRunning) Clock.playTimerSound()
                }
            }
        } }
    // Timer finish while another tab / minimised: the 1 s tick
    // above still has to land it, or it would finish silently.
    Connections { target: win; function onTickChanged() {
        if (win.timerRunning && win.timerMonoEnd > 0
                && Clock.monotonicMs() >= win.timerMonoEnd
                && !(win.visible
                     && win.visibility !== Window.Minimized
                     && win.mode === "timer")) {
            win.timerRemainingMs = 0
            win.timerRunning = false
            win.timerFinished = true
            win.saveTimer()
            win.banner = win.timerLabel.length > 0
                ? qsTr("Timer finished · %1").arg(win.timerLabel)
                : qsTr("Timer finished")
            win.bannerIsAlarm = false
            if (!Clock.daemonRunning) Clock.playTimerSound()
        } } }

    Timer { interval: 5000; repeat: true; running: true
            onTriggered: Clock.refreshDaemonStatus() }
    Shortcut { sequence: "Ctrl+1"; onActivated: win.setMode("world") }
    Shortcut { sequence: "Ctrl+2"; onActivated: win.setMode("alarms") }
    Shortcut { sequence: "Ctrl+3"; onActivated: win.setMode("stopwatch") }
    Shortcut { sequence: "Ctrl+4"; onActivated: win.setMode("timer") }

    // Pure content ground (white light / near-black dark); glass is
    // chrome only — floating sidebar + toolbar capsules float over it.
    Rectangle { anchors.fill: parent; color: Theme.content; z: -2
                radius: win.chromeActive ? Theme.windowRadius : 0 }

    // ---- Unified toolbar (ref): traffic lights, centred segmented,
    // + at the right (World/Alarms/Timers; none on Stopwatch).
    GlassToolbar {
        LayoutMirroring.enabled: win.rtl
        LayoutMirroring.childrenInherit: true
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
            onChanged: function(v) { win.setMode(v) } }
        // Bare + at rest (reference), no capsule group.
        Item { anchors.right: parent.right; anchors.rightMargin: 54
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
                    if (win.mode === "alarms") win.openEditor(null, plusBtn)
                    else if (win.mode === "world") {
                        if (win.addCityOpen) win.closeAddCity()
                        else { win.returnFocus = plusBtn
                               win.addCityOpen = true
                               zoneSearch.forceActiveFocus() } }
                    // F3: never destroy an active timer on one click.
                    else if (win.timerActive) win.confirmNewTimer = true
                    else win.newTimer() } } }
    }

    // F3 confirm: replacing an active timer is explicit.
    GlassPanel { z: 71; visible: win.confirmNewTimer
        LayoutMirroring.enabled: win.rtl
        LayoutMirroring.childrenInherit: true
        anchors.top: parent.top; anchors.topMargin: Theme.toolbarHeight + 12
        anchors.horizontalCenter: parent.horizontalCenter
        width: confirmRow.implicitWidth + 28; height: 44; radius: height / 2
        color: Theme.menuGlass; border.width: Theme.hairlineWidth; border.color: Theme.panelHairline
        Row { id: confirmRow; anchors.centerIn: parent; spacing: 12
            Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                   text: qsTr("Replace the current timer?")
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.title3; font.weight: Font.DemiBold }
            GlassButton { label: qsTr("Cancel")
                          anchors.verticalCenter: parent.verticalCenter
                          onClicked: win.confirmNewTimer = false }
            GlassButton { label: qsTr("New Timer"); primary: true
                          anchors.verticalCenter: parent.verticalCenter
                          onClicked: win.newTimer() } } }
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
        LayoutMirroring.enabled: win.rtl
        LayoutMirroring.childrenInherit: true
        anchors.top: parent.top; anchors.topMargin: Theme.toolbarHeight + 12
        anchors.horizontalCenter: parent.horizontalCenter
        visible: win.banner.length > 0
        width: Math.min(bannerRow.implicitWidth + 28, parent.width - 32)
        height: 44; radius: height / 2
        color: Theme.menuGlass
        Accessible.role: Accessible.AlertMessage
        Accessible.name: win.banner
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
            Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                   width: Math.min(implicitWidth, win.width - 340)
                   elide: Text.ElideRight
                   text: win.banner; color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.title3; font.weight: Font.DemiBold }
            GlassButton { visible: win.bannerIsAlarm; label: qsTr("Snooze 9 min")
                          anchors.verticalCenter: parent.verticalCenter
                          onClicked: { Clock.stopAlarmSound()
                                       Clock.snoozeLastAlarm(); win.banner = "" } }
            GlassButton { id: dismissBtn; label: qsTr("Dismiss"); primary: true
                          anchors.verticalCenter: parent.verticalCenter
                          onClicked: win.dismissBanner() } }
    }

    Item {
        LayoutMirroring.enabled: win.rtl
        LayoutMirroring.childrenInherit: true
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
                property real ga: Theme.glassAlpha
                onGaChanged: requestPaint()
                onDarkNowChanged: requestPaint()
                onTChanged: requestPaint()
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onPaint: {
                    var ctx = getContext("2d")
                    ctx.reset()
                    ctx.fillStyle = Theme.dark
                        ? "rgba(0,0,0," + (0.45 + Theme.glassAlpha * 0.5) + ")"
                        : "rgba(238,243,248," + (0.45 + Theme.glassAlpha * 0.5) + ")"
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
                    var placedLabels = []
                    for (var c = 0; c < cities.length; ++c) {
                        var co = coords[cities[c].city]
                        if (!co) continue
                        var dx = X(co[0]), dy = Y(co[1])
                        ctx.fillStyle = "#ff9f0a"
                        ctx.beginPath(); ctx.arc(dx, dy, 3, 0, Math.PI * 2)
                        ctx.fill()
                        // F9: flip/clamp at edges, skip crowded labels
                        // (dot stays; row below carries the time).
                        var labelW = Math.max(
                            ctx.measureText(cities[c].city).width,
                            ctx.measureText(cities[c].time).width)
                        var lx = dx + 6
                        if (lx + labelW > width - 4) lx = dx - 6 - labelW
                        lx = Math.max(2, lx)
                        var crowded = false
                        for (var q = 0; q < placedLabels.length; ++q)
                            if (Math.abs(placedLabels[q][0] - lx) < 76
                                    && Math.abs(placedLabels[q][1] - dy) < 20)
                                crowded = true
                        if (crowded) continue
                        placedLabels.push([lx, dy])
                        ctx.fillStyle = Theme.dark ? "rgba(255,255,255,0.92)"
                                                   : "rgba(20,30,40,0.92)"
                        ctx.fillText(cities[c].city, lx, dy - 2)
                        ctx.fillStyle = Theme.dark ? "rgba(255,255,255,0.65)"
                                                   : "rgba(20,30,40,0.65)"
                        ctx.fillText(cities[c].time, lx, dy + 10) }
                } }
            Flickable { id: cityFlick; width: parent.width
                        height: parent.height - worldMap.height
                        clip: true
                        contentHeight: cityCol.implicitHeight + 16
                Column { id: cityCol; width: parent.width
                    Item { width: parent.width
                           visible: Clock.zones.length === 0
                           height: visible ? 96 : 0
                        EmptyState { anchors.centerIn: parent; icon: "globe"
                                     title: qsTr("No World Clocks")
                                     detail: qsTr("Click + to add a city.") } }
                    // Local city first, like macOS World Clock;
                    // hidden until a city is saved (reference:
                    // blank below the map when empty).
                    Item { width: parent.width
                           visible: Clock.zones.length > 0
                           height: visible ? 62 : 0
                        AnalogFace { anchors.left: parent.left
                                     anchors.leftMargin: 20
                                     anchors.verticalCenter: parent.verticalCenter
                                     cityName: Clock.localZoneName().split("/").pop().replace(/_/g, " ")
                                     timeText: { win.minTick
                                                 return Clock.localTime().substring(0, 5) } }
                        Column { anchors.left: parent.left; anchors.leftMargin: 78
                                 anchors.verticalCenter: parent.verticalCenter
                                 spacing: 2; width: parent.width - 278
                            Text { textFormat: Text.PlainText; text: Clock.localZoneName().split("/").pop().replace(/_/g, " ")
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: 16; font.weight: Font.DemiBold
                                   elide: Text.ElideRight; width: parent.width }
                            Text { textFormat: Text.PlainText; text: { win.minTick
                                           return qsTr("Today · %1").arg(Clock.localDate()) }
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: 11; elide: Text.ElideRight
                                   width: parent.width } }
                        Text { textFormat: Text.PlainText; anchors.right: parent.right
                               anchors.rightMargin: 54
                               anchors.verticalCenter: parent.verticalCenter
                               text: { win.minTick; return win.fmtClock(Clock.localTime().substring(0, 5)) }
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
                            Accessible.role: Accessible.StaticText
                            Accessible.name: cityRow.modelData.city + ", "
                                + win.fmtClock(cityRow.modelData.time)
                            AnalogFace { anchors.left: parent.left
                                         anchors.leftMargin: 20
                                         anchors.verticalCenter: parent.verticalCenter
                                         cityName: cityRow.modelData.city
                                         timeText: cityRow.modelData.time }
                            Column { anchors.left: parent.left; anchors.leftMargin: 78
                                     anchors.verticalCenter: parent.verticalCenter
                                     spacing: 2; width: parent.width - 298
                                Text { textFormat: Text.PlainText; text: cityRow.modelData.city
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: 16; font.weight: Font.DemiBold
                                       elide: Text.ElideRight; width: parent.width }
                                Text { textFormat: Text.PlainText; text: cityRow.modelData.day + " · "
                                           + cityRow.modelData.diff
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: 11; elide: Text.ElideRight
                                       width: parent.width } }
                            Text { textFormat: Text.PlainText; anchors.right: parent.right
                                   anchors.rightMargin: 54
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: win.fmtClock(cityRow.modelData.time)
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: 30; font.weight: Font.Light }
                            MouseArea { id: cityHover; anchors.fill: parent
                                        hoverEnabled: true
                                        acceptedButtons: Qt.NoButton }
                            GlassIconButton { id: removeBtn
                                opacity: cityHover.containsMouse
                                         || removeBtn.activeFocus ? 1 : 0
                                Behavior on opacity { NumberAnimation {
                                    duration: Theme.fadeMs } }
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
                }
            }
        }
        // Add-city search popover (toolbar +)
        MouseArea { anchors.fill: parent; z: 65; visible: win.addCityOpen
                    onClicked: win.closeAddCity() }
        // F2: editor gets the same modal scrim Add City always had.
        MouseArea { id: editorScrim; parent: win.contentItem
                    anchors.fill: parent; z: 65; visible: win.editorOpen
                    onClicked: win.closeEditor() }
        Shortcut { sequence: "Escape"
                   enabled: win.addCityOpen || win.editorOpen
                            || win.confirmNewTimer
                   onActivated: { if (win.confirmNewTimer)
                                      win.confirmNewTimer = false
                                  else if (win.editorOpen) win.closeEditor()
                                  else win.closeAddCity() } }
        Shortcut { sequence: "Escape"
                   enabled: win.banner.length > 0 && !win.editorOpen
                            && !win.addCityOpen && !win.confirmNewTimer
                   onActivated: win.dismissBanner() }
        Shortcut { sequence: "Tab"
                   enabled: win.editorOpen || win.addCityOpen
                   onActivated: win.trapTab(false) }
        Shortcut { sequence: "Shift+Tab"
                   enabled: win.editorOpen || win.addCityOpen
                   onActivated: win.trapTab(true) }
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
            width: 380; radius: Theme.radiusPopover; color: Theme.menuGlass
            border.width: Theme.hairlineWidth; border.color: Theme.panelHairline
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
                    Text { textFormat: Text.PlainText; width: parent.width - 36; text: qsTr("Add City")
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.title3; font.weight: Font.DemiBold
                           anchors.verticalCenter: parent.verticalCenter }
                    GlassIconButton { icon: "x"; label: qsTr("Close")
                        implicitWidth: 28; implicitHeight: 24
                        onClicked: win.closeAddCity() } }
                GlassTextField { id: zoneSearch; width: parent.width
                    placeholder: qsTr("Search for a city")
                    onTextChanged: win.suggHighlight = -1
                    Keys.onDownPressed: {
                        var n = suggRepeater.count
                        if (n > 0) win.suggHighlight =
                            Math.min(n - 1, win.suggHighlight + 1) }
                    Keys.onUpPressed: {
                        if (win.suggHighlight > 0) win.suggHighlight-- }
                    onAccepted: {
                        var hits = Clock.searchZones(text)
                        var order = []
                        if (win.suggHighlight >= 0
                                && win.suggHighlight < hits.length)
                            order.push(win.suggHighlight)
                        for (var j = 0; j < hits.length; ++j) order.push(j)
                        for (var k = 0; k < order.length; ++k) {
                            var hit = hits[order[k]]
                            if (!hit.added
                                    && hit.id !== Clock.localZoneName()) {
                                Clock.addZone(hit.id); text = ""
                                win.closeAddCity(); return } } } }
                Text { textFormat: Text.PlainText
                       visible: zoneSearch.text.trim().length < 2
                       text: qsTr("Type at least 2 characters")
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.fontSize; leftPadding: 10 }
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
                                    win.closeAddCity() }
                    Text { textFormat: Text.PlainText; visible: zoneSearch.text.trim().length >= 2
                                   && suggRepeater.count === 0
                           text: qsTr("No matching city")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.fontSize; leftPadding: 10 }
                    Repeater { id: suggRepeater
                        model: Clock.searchZones(zoneSearch.text)
                        Rectangle { id: suggRow
                            required property var modelData
                            required property int index
                            readonly property bool isLocal:
                                modelData.id === Clock.localZoneName()
                            readonly property bool unavailable:
                                modelData.added || isLocal
                            width: addCityCol.width; height: 36
                            radius: Theme.radiusRow
                            activeFocusOnTab: !unavailable
                            Keys.onSpacePressed: if (!suggRow.unavailable) suggArea.clicked(null)
                            Keys.onReturnPressed: if (!suggRow.unavailable) suggArea.clicked(null)
                            Keys.onEnterPressed: if (!suggRow.unavailable) suggArea.clicked(null)
                            border.color: suggRow.activeFocus
                                          ? Theme.focusRing : "transparent"
                            border.width: suggRow.activeFocus ? 2 : 0
                            color: suggArea.pressed && !unavailable
                                   ? Theme.selection
                                   : suggRow.index === win.suggHighlight
                                     && !unavailable ? Theme.selection
                                   : suggArea.containsMouse
                                   && !unavailable ? Theme.hover
                                                       : "transparent"
                            Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 10
                                   anchors.right: parent.right
                                   anchors.rightMargin: 76
                                   elide: Text.ElideRight
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: parent.modelData.city
                                       + (parent.modelData.region
                                          ? "  ·  " + parent.modelData.region : "")
                                   color: parent.unavailable
                                          ? Theme.disabledText : Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            Text { textFormat: Text.PlainText; anchors.right: parent.right; anchors.rightMargin: 10
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: parent.modelData.added ? qsTr("Added")
                                       : parent.isLocal ? qsTr("Local")
                                                                : parent.modelData.time
                                   color: parent.unavailable
                                          ? Theme.disabledText : Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            MouseArea { id: suggArea; anchors.fill: parent
                                        hoverEnabled: true
                                        enabled: !parent.unavailable
                                        onClicked: {
                                            Clock.addZone(parent.modelData.id)
                                            parent.parent.cityPicked() } }
                            Accessible.role: suggRow.unavailable
                                ? Accessible.StaticText : Accessible.Button
                            Accessible.name: suggRow.modelData.city
                                + (suggRow.modelData.added
                                   ? qsTr(", already added")
                                   : suggRow.isLocal
                                   ? qsTr(", your local city") : "")
                            Accessible.onPressAction:
                                if (!suggRow.unavailable)
                                    suggArea.clicked(null) } } } } } }

        // ================= Alarms =================
        Column { visible: win.mode === "alarms"
            opacity: visible ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
            anchors.fill: parent; anchors.margins: 20; anchors.topMargin: 14
            spacing: 12
            // Sleep Schedule: bedtime + Wake Up alarm + wake days.
            // The wake side is a managed alarm row below (daemon
            // rings it in the background); this card edits it.
            GlassPanel {
                id: sleepCard
                width: parent.width; radius: Theme.radiusCard
                color: Theme.grouped
                border.width: Theme.hairlineWidth; border.color: Theme.panelHairline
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
                            Text { textFormat: Text.PlainText; text: qsTr("Sleep Schedule")
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.title3
                                   font.weight: Font.DemiBold }
                            Text { textFormat: Text.PlainText; width: parent.width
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
                        Text { textFormat: Text.PlainText; text: qsTr("Bedtime"); color: Theme.muted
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
                        Text { textFormat: Text.PlainText; text: qsTr("Wake Up"); color: Theme.muted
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
                        Repeater { model: win.dayOrder()
                            Rectangle { id: sleepDayChip
                                required property int modelData
                                required property int index
                                width: 32; height: 28; radius: 14
                                activeFocusOnTab: true
                                Keys.onSpacePressed: win.toggleSleepDay(modelData)
                                Keys.onReturnPressed: win.toggleSleepDay(modelData)
                                Keys.onEnterPressed: win.toggleSleepDay(modelData)
                                anchors.verticalCenter: parent.verticalCenter
                                color: sleepDayArea.pressed
                                       ? Qt.darker(Theme.accent, 1.15)
                                     : win.sleepDayOn(modelData) ? Theme.accent
                                     : sleepDayArea.containsMouse
                                       ? Theme.selection : Theme.off
                                Behavior on color { ColorAnimation {
                                    duration: Theme.fadeMs } }
                                // Theme.text, not accent: a selected
                                // chip's fill IS accent, so an accent
                                // focus ring was invisible on it.
                                border.color: sleepDayChip.activeFocus
                                              ? Theme.text : Theme.hairline
                                border.width: sleepDayChip.activeFocus ? 2 : 1
                                Text { textFormat: Text.PlainText; anchors.centerIn: parent
                                       text: win.dayShort[parent.modelData]
                                       color: win.sleepDayOn(parent.modelData)
                                           ? Theme.accentInk : Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       font.bold: win.sleepDayOn(parent.modelData) }
                                MouseArea { id: sleepDayArea
                                    anchors.fill: parent; hoverEnabled: true
                                    onClicked: win.toggleSleepDay(parent.modelData) }
                                Accessible.role: Accessible.CheckBox
                                Accessible.checkable: true
                                Accessible.name: qsTr("Wake up on %1")
                                    .arg(win.dayNames[modelData])
                                Accessible.checked: win.sleepDayOn(modelData)
                                Accessible.onToggleAction:
                                    win.toggleSleepDay(modelData)
                            } } }
                }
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
        LayoutMirroring.enabled: win.rtl
        LayoutMirroring.childrenInherit: true
                visible: win.editorOpen
                anchors.top: parent.top
                anchors.topMargin: Theme.toolbarHeight + 10
                anchors.horizontalCenter: parent.horizontalCenter
                width: Math.min(560, parent.width - 40)
                radius: Theme.radiusPopover
                color: Theme.menuGlass
                border.width: Theme.hairlineWidth; border.color: Theme.panelHairline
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
                    Text { textFormat: Text.PlainText; text: win.editingId.length > 0
                               ? qsTr("Edit Alarm") : qsTr("New Alarm")
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.title3; font.weight: Font.DemiBold }
                    Row { spacing: 10
                        GlassTextField { id: alarmTimeField; width: 110
                                         placeholder: qsTr("07:30")
                                         onAccepted: win.saveEditor() }
                        GlassTextField { id: alarmLabelField; width: 260
                                         placeholder: qsTr("Label (optional)")
                                         onAccepted: win.saveEditor() } }
                    Row { spacing: 6
                        Text { textFormat: Text.PlainText; text: qsTr("Repeat"); color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               anchors.verticalCenter: parent.verticalCenter }
                        Repeater { model: win.dayOrder()
                            Rectangle { id: editDayChip
                                required property int modelData
                                required property int index
                                width: 34; height: 28; radius: 14
                                function toggle() {
                                    var d = win.editDays.slice()
                                    d[modelData] = !d[modelData]
                                    win.editDays = d }
                                activeFocusOnTab: true
                                Keys.onSpacePressed: toggle()
                                Keys.onReturnPressed: toggle()
                                Keys.onEnterPressed: toggle()
                                color: dayArea.pressed
                                     ? Qt.darker(Theme.accent, 1.15)
                                     : win.editDays[modelData] ? Theme.accent
                                     : dayArea.containsMouse ? Theme.selection
                                                             : Theme.off
                                Behavior on color { ColorAnimation {
                                    duration: Theme.fadeMs } }
                                border.color: editDayChip.activeFocus
                                              ? Theme.text : Theme.hairline
                                border.width: editDayChip.activeFocus ? 2 : 1
                                Text { textFormat: Text.PlainText; anchors.centerIn: parent
                                       text: win.dayShort[parent.modelData]
                                       color: win.editDays[parent.modelData]
                                           ? Theme.accentInk : Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       font.bold: win.editDays[parent.modelData] }
                                MouseArea { id: dayArea; anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: editDayChip.toggle() }
                                Accessible.role: Accessible.CheckBox
                                Accessible.checkable: true
                                Accessible.name: win.dayNames[modelData]
                                Accessible.checked: win.editDays[modelData]
                                Accessible.onToggleAction: editDayChip.toggle()
                            } }
                    }
                Row { spacing: 10
                    Text { textFormat: Text.PlainText; text: qsTr("Sound"); color: Theme.muted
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
                        border.width: alarmSoundBtn.activeFocus ? 2 : 1
                        color: alarmSoundArea.pressed ? Theme.selection
                             : alarmSoundArea.containsMouse
                               ? Theme.capsuleHover : Theme.capsule
                        anchors.verticalCenter: parent.verticalCenter
                        Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 12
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
                                  onClicked: Clock.previewAlarmSound() } }
                    Row { width: parent.width; spacing: 8
                        GlassButton { id: editorCancel
                                      label: qsTr("Cancel")
                                      onClicked: win.closeEditor() }
                        GlassButton { id: editorDelete
                                      visible: win.editingId.length > 0
                                      label: qsTr("Delete Alarm"); danger: true
                                      onClicked: {
                                          Clock.removeAlarm(win.editingId)
                                          win.closeEditor()
                                      } }
                        Item { width: Math.max(0, parent.width - editorCancel.width
                                   - (editorDelete.visible ? editorDelete.width + 8 : 0)
                                   - editorSave.width - 24); height: 1 }
                        GlassButton { id: editorSave
                                      label: win.editingId.length > 0
                                          ? qsTr("Save") : qsTr("Add Alarm")
                                      primary: true
                                      onClicked: win.saveEditor() } } }
            }

            Text { textFormat: Text.PlainText; text: qsTr("Other"); color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.title3
                   font.weight: Font.DemiBold }
            Item { visible: Clock.alarms.length === 0
                   width: parent.width
                   height: Math.max(96, parent.height - alarmFooter.height
                             - sleepCard.height - 120)
                EmptyState { anchors.centerIn: parent; icon: "alarm"
                             title: qsTr("No Alarms")
                             detail: qsTr("Click + to add an alarm.") } }
            GlassPanel {
                visible: Clock.alarms.length > 0
                width: parent.width; radius: Theme.radiusCard
                color: Theme.grouped
                border.width: Theme.hairlineWidth; border.color: Theme.panelHairline
                height: Math.max(96, parent.height - alarmFooter.height
                             - sleepCard.height - 120)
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
                                activeFocusOnTab: true
                                Keys.onSpacePressed: win.openEditor(alarmRow.modelData, alarmRow)
                                Keys.onReturnPressed: win.openEditor(alarmRow.modelData, alarmRow)
                                Keys.onEnterPressed: win.openEditor(alarmRow.modelData, alarmRow)
                                Accessible.role: Accessible.Button
                                Accessible.name: qsTr("Edit alarm %1 %2")
                                    .arg(win.fmtClock(alarmRow.modelData.time))
                                    .arg(alarmRow.modelData.label || "")
                                Accessible.onPressAction: win.openEditor(alarmRow.modelData, alarmRow)
                                Rectangle { anchors.fill: parent
                                    anchors.leftMargin: 6; anchors.rightMargin: 6
                                    anchors.topMargin: 4; anchors.bottomMargin: 4
                                    radius: Theme.radiusRow
                                    border.color: alarmRow.activeFocus
                                        ? Theme.focusRing : "transparent"
                                    border.width: alarmRow.activeFocus ? 2 : 0
                                    color: alarmArea.containsMouse ? Theme.hover
                                                                   : "transparent"
                                    Behavior on color { ColorAnimation { duration: Theme.fadeMs } } }
                                MouseArea { id: alarmArea; anchors.fill: parent
                                    z: -1; hoverEnabled: true
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    onClicked: win.openEditor(alarmRow.modelData, alarmRow) }
                                Text { textFormat: Text.PlainText; anchors.left: parent.left
                                       anchors.leftMargin: 18
                                       anchors.verticalCenter: parent.verticalCenter
                                       width: 118
                                       text: win.fmtClock(parent.modelData.time)
                                       elide: Text.ElideRight
                                       color: alarmRow.modelData.enabled
                                              ? Theme.text : Theme.muted
                                       font.family: Theme.font; font.pixelSize: 32
                                       font.weight: Font.Light }
                                Column { anchors.left: parent.left
                                         anchors.leftMargin: 148
                                         anchors.verticalCenter: parent.verticalCenter
                                         spacing: 2; width: parent.width - 420
                                    Text { textFormat: Text.PlainText; text: alarmRow.modelData.label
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
                                    Text { textFormat: Text.PlainText; text: alarmRow.modelData.id.indexOf("sleep-wake") === 0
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
                    Text { textFormat: Text.PlainText; width: parent.width - 90; wrapMode: Text.Wrap
                           color: Theme.dangerText; font.family: Theme.font
                           font.pixelSize: 11
                           text: { var parts = []
                               for (var i = 0; i < Clock.missedAlarms.length; ++i) {
                                   var m = Clock.missedAlarms[i]
                                   parts.push((m.label ? m.label + " · " : "") + m.at) }
                               return qsTr("Missed alarm: ") + parts.join(", ") } }
                    GlassButton { label: qsTr("Clear")
                                  onClicked: Clock.clearMissedAlarms() } }
            }
        }

        // ================= Stopwatch =================
        // Huge thin digits, laps, Lap/Reset + Start/Stop. Nothing else.
        Column {
            anchors.fill: parent; spacing: 10
            visible: win.mode === "stopwatch"
            opacity: visible ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
            Item { width: parent.width; height: 190
                Text { textFormat: Text.PlainText; anchors.centerIn: parent
                       Accessible.role: Accessible.StaticText
                       Accessible.name: qsTr("Elapsed %1")
                           .arg(win.fmtSw(Math.floor(win.swElapsed / 1000) * 1000))
                       text: win.fmtSw(win.swElapsed); color: Theme.text
                       font.family: Theme.font; font.pixelSize: 72
                       font.weight: Font.Light } }
            Flickable { width: parent.width
                        height: parent.height - 190 - 76
                        clip: true; contentHeight: lapCol.implicitHeight
                Column { id: lapCol
                         anchors.horizontalCenter: parent.horizontalCenter
                         width: Math.min(620, parent.width - 80)
                    Repeater { model: win.laps
                        Item { required property var modelData
                               required property int index
                            width: lapCol.width; height: 38
                            Accessible.role: Accessible.ListItem
                            Accessible.name: qsTr("Lap %1, split %2, total %3")
                                .arg(modelData.n)
                                .arg(win.fmtSw(modelData.lap))
                                .arg(win.fmtSw(modelData.total))
                            Text { textFormat: Text.PlainText; anchors.left: parent.left
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: qsTr("Lap %1").arg(parent.modelData.n)
                                   color: Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            Text { textFormat: Text.PlainText; anchors.centerIn: parent
                                   text: win.fmtSw(parent.modelData.lap)
                                   color: Theme.text
                                   font.family: Theme.monoFont
                                   font.pixelSize: Theme.fontSize }
                            Text { textFormat: Text.PlainText; anchors.right: parent.right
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
                            border.width: lapBtn.activeFocus ? 2 : 1
                            Behavior on color { ColorAnimation {
                                duration: Theme.fadeMs } }
                    Text { textFormat: Text.PlainText; anchors.centerIn: parent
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
                            border.width: swBtn.activeFocus ? 2 : 0
                            readonly property color base:
                                win.swRunning ? "#c62f35" : win.startGreen
                            color: swArea.pressed ? Qt.darker(base, 1.25)
                                 : swArea.containsMouse
                                   ? Qt.darker(base, 1.1) : base
                            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                    Text { textFormat: Text.PlainText; anchors.centerIn: parent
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
        // hr/min/sec duration, Cancel + Start/Pause; ring while running.
        Column {
            anchors.fill: parent; spacing: 12
            visible: win.mode === "timer"
            opacity: visible ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
            Item { width: parent.width
                   // Spacer so Cancel/Start sit at the bottom
                   // row clips off the bottom at minimum height.
                   height: Math.max(8, parent.height - 380) }
            Row { anchors.horizontalCenter: parent.horizontalCenter; spacing: 0
                  visible: !win.timerActive
                Text { textFormat: Text.PlainText; width: 100; horizontalAlignment: Text.AlignHCenter
                       text: qsTr("hr"); color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.subhead }
                Item { width: 36; height: 1 }
                Text { textFormat: Text.PlainText; width: 100; horizontalAlignment: Text.AlignHCenter
                       text: qsTr("min"); color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.subhead }
                Item { width: 36; height: 1 }
                Text { textFormat: Text.PlainText; width: 100; horizontalAlignment: Text.AlignHCenter
                       text: qsTr("sec"); color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.subhead } }
            Row { anchors.horizontalCenter: parent.horizontalCenter; spacing: 0
                  visible: !win.timerActive
                TextInput { id: timerH; width: 100; height: 84
                    Accessible.role: Accessible.EditableText
                    Accessible.name: qsTr("Hours")
                    inputMethodHints: Qt.ImhDigitsOnly
                    validator: IntValidator { bottom: 0; top: 999 }
                    horizontalAlignment: TextInput.AlignRight
                    verticalAlignment: TextInput.AlignVCenter
                    color: activeFocus ? win.clockOrange : Theme.text
                    selectionColor: Theme.selection
                    selectedTextColor: Theme.text
                    font.family: Theme.font
                    font.pixelSize: 64; font.weight: Font.Light; clip: true
                    text: win.pad2(Math.floor(Math.ceil(win.timerRemainingMs / 1000) / 3600))
                    enabled: !win.timerRunning
                    onTextChanged: win.timerZeroHint = false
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
                Text { textFormat: Text.PlainText; width: 36; height: 84; text: ":"
                       horizontalAlignment: TextInput.AlignHCenter
                       verticalAlignment: TextInput.AlignVCenter
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: 64; font.weight: Font.Light }
                TextInput { id: timerM; width: 100; height: 84
                    Accessible.role: Accessible.EditableText
                    Accessible.name: qsTr("Minutes")
                    inputMethodHints: Qt.ImhDigitsOnly
                    validator: IntValidator { bottom: 0; top: 999 }
                    horizontalAlignment: TextInput.AlignHCenter
                    verticalAlignment: TextInput.AlignVCenter
                    color: activeFocus ? win.clockOrange : Theme.text
                    selectionColor: Theme.selection
                    selectedTextColor: Theme.text
                    font.family: Theme.font
                    font.pixelSize: 64; font.weight: Font.Light; clip: true
                    text: win.pad2(Math.floor(Math.ceil(win.timerRemainingMs / 1000) / 60) % 60)
                    enabled: !win.timerRunning
                    onTextChanged: win.timerZeroHint = false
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
                Text { textFormat: Text.PlainText; width: 36; height: 84; text: ":"
                       horizontalAlignment: TextInput.AlignHCenter
                       verticalAlignment: TextInput.AlignVCenter
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: 64; font.weight: Font.Light }
                TextInput { id: timerS; width: 100; height: 84
                    Accessible.role: Accessible.EditableText
                    Accessible.name: qsTr("Seconds")
                    inputMethodHints: Qt.ImhDigitsOnly
                    validator: IntValidator { bottom: 0; top: 999 }
                    horizontalAlignment: TextInput.AlignLeft
                    verticalAlignment: TextInput.AlignVCenter
                    color: activeFocus ? win.clockOrange : Theme.text
                    selectionColor: Theme.selection
                    selectedTextColor: Theme.text
                    font.family: Theme.font
                    font.pixelSize: 64; font.weight: Font.Light; clip: true
                    text: win.pad2(Math.ceil(win.timerRemainingMs / 1000) % 60)
                    enabled: !win.timerRunning
                    onTextChanged: win.timerZeroHint = false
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
            Text { textFormat: Text.PlainText
                   visible: win.timerZeroHint && !win.timerActive
                   anchors.horizontalCenter: parent.horizontalCenter
                   text: qsTr("Enter a duration above 00:00:00")
                   color: Theme.dangerText; font.family: Theme.font
                   font.pixelSize: Theme.fontSize
                   Accessible.role: Accessible.AlertMessage
                   Accessible.name: text }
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
                    Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter
                           Accessible.role: Accessible.StaticText
                           Accessible.name: qsTr("Remaining %1")
                               .arg(win.fmtTimer(win.timerRemainingMs))
                           text: win.fmtTimer(win.timerRemainingMs)
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: 52; font.weight: Font.Light }
                    Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter
                           text: win.timerFinished ? qsTr("Finished")
                               : qsTr("Ends %1").arg(Qt.formatTime(
                                     new Date(win.timerRunning
                                              ? win.timerEndAt
                                              : Date.now()
                                                + win.timerRemainingMs),
                                     Qt.locale().timeFormat(Locale.ShortFormat)))
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout } } }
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
                            border.width: cancelBtn.activeFocus ? 2 : 1
                            Behavior on color { ColorAnimation {
                                duration: Theme.fadeMs } }
                    Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: qsTr("Cancel")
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
                            border.width: timerBtn.activeFocus ? 2 : 0
                            readonly property color base:
                                win.timerRunning ? "#ff9f0a" : win.startGreen
                            color: timerArea.pressed ? Qt.darker(base, 1.25)
                                 : timerArea.containsMouse
                                   ? Qt.darker(base, 1.1) : base
                            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                    Text { textFormat: Text.PlainText; anchors.centerIn: parent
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
                    Accessible.name: win.timerRunning ? qsTr("Pause")
                        : win.timerRemainingMs < win.timerTotal * 1000
                          && win.timerRemainingMs > 0 ? qsTr("Resume")
                                                      : qsTr("Start") } }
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
                    border.width: alarmSndOpt.activeFocus ? 2 : 0
                    color: alarmSndArea.pressed ? Theme.selection
                         : alarmSndArea.containsMouse ? Theme.hover
                                                      : "transparent"
                    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                    Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 12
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
           radius: Theme.radiusMedia; color: Theme.menuGlass
           border.color: Theme.hairline; border.width: 1
        Row { id: errorRow; anchors.centerIn: parent; spacing: 8
            GlassIcon { name: "warning"; width: 15; height: 15
                        color: Theme.dangerText
                        anchors.verticalCenter: parent.verticalCenter }
            Text { textFormat: Text.PlainText; width: Math.min(implicitWidth, win.width - 120, 520)
               wrapMode: Text.Wrap
               text: Clock.error; color: Theme.dangerText
               font.family: Theme.font; font.pixelSize: 12
               Accessible.role: Accessible.AlertMessage
               Accessible.name: Clock.error } } }
}
