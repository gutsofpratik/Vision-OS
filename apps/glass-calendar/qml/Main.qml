pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassCalendar

// Calendar — macOS-first: unified glass toolbar (traffic lights,
// segmented Day/Week/Month, search), sidebar with mini-month +
// colour calendars + upcoming, hairline month/week/day grids, agenda
// inspector, attached editor sheet. Local JSON events only; CalDAV
// sync is not built yet and is labelled as such. Original design.
GlassWindow {
    id: win
    width: 1120; height: 740
    minimumWidth: 1040; minimumHeight: 620
    visible: true; title: qsTr("Calendar")
    color: "transparent" // Liquid Glass body from GlassWindow
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
        var st = Calendar.initialState()
        if (st === "calendars" || st === "invitations") win.sidebarMode = st
        else if (st === "year" || st === "week") win.viewMode = st
        else if (st === "day" || st === "context" || st === "event" || st === "reminder") {
            win.viewMode = "day"
            if (st === "context") {
                win.ctxDate = win.selected; win.ctxTime = "13:00"
                win.ctxX = 420; win.ctxY = 300; win.ctxOpen = true
            } else if (st !== "day") {
                win.editorType = st
                win.openNew(win.selected, "12:30")
            }
        }
        // Segmented pill does not track a value set before it laid out.
        segSync.restart()
    }

    // ---- state -------------------------------------------------------
    Timer { id: segSync; interval: 0
            onTriggered: { viewSeg._syncCells(); viewSeg._retargetPill(true) } }
    property string viewMode: "month"          // day | week | month | year
    property string sidebarMode: "hidden"      // hidden | calendars | invitations
    property string inviteTab: "new"
    property string editorType: "event"        // event | reminder
    property bool inspectorOpen: false
    property bool searchOpen: false
    property string ctxDate: ""; property string ctxTime: ""
    property real ctxX: 0; property real ctxY: 0; property bool ctxOpen: false
    property bool remDateOn: true; property bool remTimeOn: true
    property bool remLocationOn: false
    property string remRepeat: "Never"; property string remPriority: "None"
    // Exact sidebar switch states (Pratik refs Dec 18): Calendar +
    // Scheduled Reminders filter real local data; Birthdays / Siri
    // Suggestions have no account source yet (labelled in the sidebar).
    property bool showCalendar: true
    property bool showReminders: true
    property bool showBirthdays: true
    property bool showSuggestions: true
    property bool onMyMacOpen: true
    property string alertChoice: "None"
    property string repeatChoice: "Never"
    property string travelChoice: "None"
    property bool dateFieldsOpen: false
    property int ctxHighlight: 0
    readonly property color calRed: "#ff3b30"
    property string selected: Calendar.today
    property int year: parseInt(Calendar.today.substring(0, 4))
    property int month: parseInt(Calendar.today.substring(5, 7))
    property var rev: Calendar.events          // binding dependency token
    property var hiddenColors: ({})
    property string query: ""
    property string editingId: ""
    property string editorColor: "blue"
    property bool editorAllDay: false
    property string pendingDeleteId: ""
    property int nowTick: 0
    Timer { interval: 60000; running: true; repeat: true
            onTriggered: win.nowTick++ }

    readonly property var calendars: [
        { key: "blue",   name: qsTr("Calendar"), hex: "#0a84ff" },
        { key: "violet", name: qsTr("Work"),     hex: "#bf5af2" },
        { key: "green",  name: qsTr("Family"),   hex: "#30d158" },
        { key: "orange", name: qsTr("Travel"),   hex: "#ff9f0a" },
        { key: "red",    name: qsTr("Health"),   hex: "#ff453a" },
        { key: "teal",   name: qsTr("Projects"), hex: "#64d2ff" }
    ]
    function colorFor(key) {
        for (var i = 0; i < win.calendars.length; i++)
            if (win.calendars[i].key === key) return win.calendars[i].hex
        return "#0a84ff"
    }
    function minutes(t) {
        if (!t || t.length < 5) return -1
        return parseInt(t.substring(0, 2)) * 60 + parseInt(t.substring(3, 5))
    }
    function compactTime(t) {
        if (!t) return ""
        return t.substring(3, 5) === "00" ? t.substring(0, 2) : t
    }
    function timeRange(ev) {
        if (!ev.time) return qsTr("All day")
        return ev.endTime ? ev.time + " – " + ev.endTime : ev.time
    }
    function isReminderEv(ev) {
        return ev.notes && ev.notes.indexOf("[Reminder]") === 0
    }
    function visibleEvents(list) {
        var out = []
        for (var i = 0; i < list.length; i++) {
            if (win.hiddenColors[list[i].color]) continue
            if (win.isReminderEv(list[i]) ? !win.showReminders
                                          : !win.showCalendar) continue
            out.push(list[i])
        }
        return out
    }
    function fmt12(t) { // "12:30" -> "12:30PM", "13:00" -> "1:00PM"
        if (!t || t.length < 5) return t || ""
        var h = parseInt(t.substring(0, 2)), m = t.substring(3, 5)
        var ap = h >= 12 ? "PM" : "AM"
        var h12 = h % 12; if (h12 === 0) h12 = 12
        return h12 + ":" + m + ap
    }
    function hourLabel(h) { // timeline gutter: "1 PM" / "12 AM"
        var ap = h >= 12 ? "PM" : "AM"
        var h12 = h % 12; if (h12 === 0) h12 = 12
        return h12 + " " + ap
    }
    function dayEvents(date, token) {
        return win.visibleEvents(Calendar.eventsOn(date))
    }
    function selectDate(ds) {
        win.selected = ds
        win.year = parseInt(ds.substring(0, 4))
        win.month = parseInt(ds.substring(5, 7))
    }
    function goToday() { win.selectDate(Calendar.today) }
    function shiftMonth(dir) {
        var m = win.month + dir, y = win.year
        while (m < 1) { m += 12; y-- }
        while (m > 12) { m -= 12; y++ }
        win.month = m; win.year = y
    }
    function shiftPeriod(dir) {
        if (win.viewMode === "year") { win.year += dir }
        else if (win.viewMode === "month") {
            var m = win.month + dir, y = win.year
            while (m < 1) { m += 12; y-- }
            while (m > 12) { m -= 12; y++ }
            win.month = m; win.year = y
            win.selected = Calendar.addDays(win.selected, dir * 28)
            // keep the same day-of-month where possible
            var day = Math.min(parseInt(win.selected.substring(8, 10)),
                               Calendar.daysInMonth(y, m))
            win.selected = y + "-" + (m < 10 ? "0" : "") + m + "-"
                         + (day < 10 ? "0" : "") + day
        } else {
            win.selectDate(Calendar.addDays(win.selected,
                                            dir * (win.viewMode === "week" ? 7 : 1)))
        }
    }
    function headerTitle() {
        if (win.viewMode === "month")
            return Calendar.monthLabel(win.year, win.month)
        if (win.viewMode === "day")
            return Calendar.dateLabel(win.selected, "dddd, d MMMM yyyy")
        var days = Calendar.weekDates(win.selected)
        var a = days[0].date, b = days[6].date
