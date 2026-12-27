import QtQuick
import QtQuick.Window
import GlassUI
import GlassCalendar

// Calendar — macOS-first: unified glass toolbar (traffic lights,
// segmented Day/Week/Month, search), sidebar with mini-month +
// colour calendars + upcoming, hairline month/week/day grids, agenda
// inspector, attached editor sheet. Local JSON events plus optional
// CalDAV sync (discovery, ETag-guarded push/pull, invitations with
// RSVP) wired to the backend; offline states are labelled honestly.
// Original design.
GlassWindow {
    id: win
    sidebarPaneWidth: sidebar.width
    width: 1120; height: 740
    minimumWidth: 880; minimumHeight: 560
    visible: true; title: qsTr("Calendar")
    color: "transparent" // Liquid Glass body from GlassWindow
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    Component.onCompleted: {
        win.alertDaemonOn = Calendar.alertDaemonRunning()
        Theme.dark = Prefs.dark // system Tinted accent kept (batch947 F8)
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        var st = Calendar.initialState()
        if (st === "calendars" || st === "invitations") win.sidebarMode = st
        else if (st === "account") win.openAccount()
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
    }

    // ---- state -------------------------------------------------------
    property string viewMode: "day"          // day | week | month | year
    property string sidebarMode: "calendars"      // hidden | calendars | invitations
    property string inviteTab: "new"
    readonly property int newInviteCount: Calendar.invitations.filter(
        function(inv) { return !inv.selfPartstat
                             || inv.selfPartstat === "NEEDS-ACTION" }).length
    function openAccount() {
        acctServer.text = Calendar.accountServer
        acctUser.text = Calendar.accountUser
        acctEmail.text = Calendar.accountEmail
        acctPassword.text = ""
        accountSheet.open()
    }
    function inviteWhen(inv) {
        var span = inv.endDate && inv.endDate > inv.date
                 ? " – " + Calendar.dateLabel(inv.endDate, "ddd d MMM") : ""
        return Calendar.dateLabel(inv.date, "ddd d MMM") + span
             + (inv.time ? " · " + win.fmt12(inv.time)
                           + (inv.endTime ? "–" + win.fmt12(inv.endTime) : "")
                         : " · " + qsTr("All day"))
    }
    function partstatLabel(inv) {
        if (inv.selfPartstat === "ACCEPTED") return qsTr("Accepted")
        if (inv.selfPartstat === "DECLINED") return qsTr("Declined")
        if (inv.selfPartstat === "TENTATIVE") return qsTr("Maybe")
        return qsTr("Needs reply")
    }
    property string editorType: "event"        // event | reminder
    property string icsStatus: ""
    property bool icsFailed: false
    function exportIcs() {
        var r = Calendar.exportIcs(icsPath.text)
        win.icsFailed = !r["ok"]
        win.icsStatus = r["ok"]
            ? qsTr("Exported %1 event(s) to %2").arg(r["count"]).arg(r["path"])
            : r["error"]
    }
    function importIcs() {
        var r = Calendar.importIcs(icsPath.text)
        win.icsFailed = !r["ok"]
        win.icsStatus = r["ok"]
            ? qsTr("Imported %1 event(s) · %2 duplicate(s) skipped · %3 unreadable skipped")
                  .arg(r["added"]).arg(r["duplicates"]).arg(r["skipped"])
            : r["error"]
    }
    property bool inspectorOpen: false
    property bool searchOpen: false
    property string ctxDate: ""; property string ctxTime: ""
    property real ctxX: 0; property real ctxY: 0; property bool ctxOpen: false
    property bool remDateOn: true; property bool remTimeOn: true
    property bool remLocationOn: false
    property string remRepeat: "Never"; property string remPriority: "None"
    // Sidebar switches filter real local data only. No rows for
    // sources no account provides: a toggle would be invented.
    property bool showCalendar: true
    property bool showReminders: true
    property bool onMyMacOpen: true
    property string alertChoice: "None"
    // Real alerts (alertMinutes in the backend, fired by the
    // glass-calendard daemon as notifications). The picker labels
    // match Calendar.alertLabel(); imported offsets outside this
    // list (e.g. "2 hours before") still parse back on save.
    readonly property var alertOptions: ["None", "At time of event",
        "5 minutes before", "15 minutes before", "30 minutes before",
        "1 hour before", "1 day before"]
    property bool alertDaemonOn: false
    function alertMinutesFor(choice) {
        var fixed = { "None": -1, "At time of event": 0,
                      "5 minutes before": 5, "15 minutes before": 15,
                      "30 minutes before": 30, "1 hour before": 60,
                      "1 day before": 1440 }
        if (fixed[choice] !== undefined) return fixed[choice]
        var m = /^(\d+) (minute|hour|day)s? before$/.exec(choice)
        if (!m) return -1
        var n = parseInt(m[1])
        return m[2] === "day" ? n * 1440 : m[2] === "hour" ? n * 60 : n
    }
    function alertStatusText() {
        return win.alertDaemonOn
            ? qsTr("Alerts arrive as notifications, even when Calendar is closed. All-day alerts anchor at 9:00 AM.")
            : qsTr("The alert service (glass-calendard) isn't running, so alerts won't fire until it starts. All-day alerts anchor at 9:00 AM.")
    }
    // Pre-alert builds saved "Alert: …" as a notes line. Opening
    // such an event preselects that alert and drops the note line,
    // so saving converts it to a real alert instead of guessing
    // silently at load time.
    function stripLegacyAlert(notes) {
        var nl = notes.indexOf("\n")
        var first = nl >= 0 ? notes.substring(0, nl) : notes
        var rest = nl >= 0 ? notes.substring(nl + 1) : ""
        var parts = first.split(" · ")
        for (var i = 0; i < parts.length; i++) {
            if (parts[i].indexOf("Alert: ") === 0) {
                var label = parts[i].substring(7)
                if (win.alertOptions.indexOf(label) > 0) {
                    parts.splice(i, 1)
                    var head = parts.join(" · ")
                    return { choice: label,
                             notes: head.length > 0
                                 ? head + (rest.length > 0 ? "\n" + rest : "")
                                 : rest }
                }
            }
        }
        return { choice: "", notes: notes }
    }
    property string repeatChoice: "Never"
    // Recurrence detail (real RRULE in the backend, not a note):
    property int repeatInterval: 1
    property string repeatEnd: "Never"   // Never | On date | After
    property string repeatUntil: ""      // YYYY-MM-DD when On date
    property int repeatCount: 10         // when After
    property var repeatByDay: []         // weekly: ["MO","WE",...]
    property string monthlyMode: "date"  // date | weekday (nth weekday)
    property var editorExdates: []       // skipped occurrence dates
    property string editingOccurrenceDate: "" // "" = series/plain edit
    property string editingSeriesDate: ""
    property int editingSpanDays: 0 // extra days beyond the start date
    property string editScope: "series"  // series | occurrence | following
    property string pendingDeleteScope: "series"
    property string pendingDeleteOccurrence: ""
    property string travelChoice: "None"
    property bool dateFieldsOpen: false
    property int ctxHighlight: 0
    // White labels sit on every calRed fill (today disc, New pill,
    // Event/Reminder seg, weekday chips, menu highlight, now-time
    // capsule): #ff3b30 gave them ~3.5:1. dangerFill clears 4.8:1.
    readonly property color calRed: Theme.dangerFill
    // Red as text uses the shared dangerText step.
    readonly property color calRedText: Theme.dangerText
    property string selected: Calendar.today
    property int year: parseInt(Calendar.today.substring(0, 4))
    property int month: parseInt(Calendar.today.substring(5, 7))
    property var rev: Calendar.events          // binding dependency token
    property var hiddenColors: ({})
    property string query: ""
    // batch947: selection / dirty / search / menu state
    property string selectedEventKey: ""
    property var selectedEvent: null
    property string editorSnapshot: ""
    property var pendingAction: null
    property bool bypassDirty: false
    readonly property bool modalOpen: editor.visible || accountSheet.visible
        || deleteDialog.visible || discardDialog.visible
    readonly property var searchResults: win.query.trim().length > 0
        ? Calendar.search(win.query) : []
    property var eventMenuEv: null
    property real eventMenuX: 0; property real eventMenuY: 0
    property bool eventMenuOpen: false
    function eventKey(ev) { return (ev.seriesId || ev.id || "") + "|" + (ev.occurrenceDate || ev.date || "") + "|" + (ev.title || "") }
    function selectEvent(ev, date) { win.selectedEvent = ev; win.selectedEventKey = win.eventKey(ev); if (date) win.selectDate(date) }
    function openEventMenu(ev, item, x, y) {
        win.selectEvent(ev, ev.date); win.eventMenuEv = ev
        var pt = item.mapToItem(win.contentItem, x, y)
        win.eventMenuX = pt.x; win.eventMenuY = pt.y; win.eventMenuOpen = true }
    function calendarName(key) {
        for (var i = 0; i < win.calendars.length; i++)
            if (win.calendars[i].key === key) return win.calendars[i].name
        return qsTr("Calendar") }
    function eventDescription(ev, date) {
        var bits = [Calendar.dateLabel(date || ev.date, "dddd d MMMM"), win.timeRange(ev),
                    win.calendarName(ev.color)]
        if (ev.location) bits.push(ev.location)
        if (ev.rrule) bits.push(Calendar.describeRecurrence(ev.rrule, ev.seriesDate || ev.date))
        if (ev.alertMinutes !== undefined && ev.alertMinutes >= 0)
            bits.push(Calendar.alertLabel(ev.alertMinutes))
        if (win.isReminderEv(ev)) bits.push(qsTr("Reminder"))
        return bits.join(", ") }
    function pillTextColor(key) {
        // Dark ink on light calendar fills, white on dark (F8)
        return (key === "green" || key === "orange" || key === "teal")
            ? "#1d1d1f" : "white" }
    function editorState() {
        return [insTitle.text, insLocation.text, insNotes.text, insEvNotes.text,
                insInvitees.text, evTitle.text, evDate.text, evEndDate.text,
                evStart.text, evEnd.text, evLocation.text, evNotes.text,
                win.editorColor, win.editorAllDay, win.alertChoice,
                win.travelChoice, win.remPriority, win.repeatChoice,
                win.editingTzid].join("\u0001") }
    function editorDirty() {
        return (win.inspectorOpen || editor.visible)
            && win.editorSnapshot.length > 0
            && win.editorState() !== win.editorSnapshot }
    function snapshotEditor() { win.editorSnapshot = win.editorState() }
    function guardDirty(action) {
        if (win.bypassDirty || !win.editorDirty()) return false
        win.pendingAction = action; discardDialog.open(); return true }
    function runPending() {
        var a = win.pendingAction; win.pendingAction = null
        win.bypassDirty = true; if (a) a(); win.bypassDirty = false }
    function requestCloseEditor() {
        if (win.guardDirty(function() {
                win.inspectorOpen = false; editor.close(); win.snapshotEditor() })) return
        win.inspectorOpen = false; editor.close() }
    function focusSearchHit(dir) {
        var kids = searchCol.children, hits = []
        for (var i = 0; i < kids.length; i++)
            if (kids[i].objectName === "searchHit") hits.push(kids[i])
        if (!hits.length) return
        var at = -1
        for (var j = 0; j < hits.length; j++) if (hits[j].activeFocus) at = j
        var n = dir === 0 ? 0 : Math.max(0, Math.min(hits.length - 1, at + dir))
        hits[n].forceActiveFocus() }
    property string editingId: ""
    // Zone the edited event is in ("" = local, the default for new
    // events). The date/time fields are wall time IN this zone;
    // the backend stores the same instant in local time and the
    // zone round-trips on save/sync/export.
    property string editingTzid: ""
    property string editingLocalTime: "" // stored local start, for scope switches
    property string tzQuery: ""
    function tzOptions() {
        var out = [{ id: "", label: Calendar.timeZoneLabel("") }]
        var zones = Calendar.timeZones()
        var currentKnown = win.editingTzid.length === 0
        for (var i = 0; i < zones.length; i++) {
            if (zones[i].id === win.editingTzid) currentKnown = true
            out.push(zones[i])
        }
        // An imported Windows/unknown zone name stays selectable
        // verbatim instead of being silently replaced.
        if (!currentKnown)
            out.splice(1, 0, { id: win.editingTzid,
                               label: Calendar.timeZoneLabel(win.editingTzid) })
        return out
    }
    function tzFiltered() {
        var q = win.tzQuery.trim().toLowerCase()
        var all = win.tzOptions()
        if (q.length === 0) return all
        return all.filter(function(z) {
            return z.label.toLowerCase().indexOf(q) >= 0
                || z.id.toLowerCase().indexOf(q) >= 0 })
    }
    function openTzPicker(anchor) {
        win.tzAnchor = anchor
        win.tzQuery = ""; tzSearch.text = ""
        tzPop.openAt(anchor)
        Qt.callLater(function() { tzSearch.forceFocus() })
    }
    // Picking a zone for an EXISTING event keeps the same moment:
    // the fields convert to the new zone's wall time. For a new
    // event the fields stay as typed -- they are wall time in the
    // picked zone. An unconvertible old zone (unknown name, or a
    // typed gap time) keeps the fields; the note/save names it.
    function setEditingZone(newTzid) {
        if (newTzid === win.editingTzid) return
        if (win.editingId.length > 0 && !win.editorAllDay) {
            var start = Calendar.convertWallTime(
                evDate.text, evStart.text, win.editingTzid, newTzid)
            var end = Calendar.convertWallTime(
                evEndDate.text, evEnd.text, win.editingTzid, newTzid)
            if (start.ok && end.ok) {
                evDate.text = start.date; evStart.text = start.time
                evEndDate.text = end.date; evEnd.text = end.time
                win.editingSpanDays = Calendar.daysBetween(
                    evDate.text, evEndDate.text)
            }
        }
        win.editingTzid = newTzid
    }
    // Honest label under the picker: DST gap/repeat, the local
    // equivalent of a foreign-zone time, repeat drift limit.
    function tzNote() {
        if (win.editorAllDay)
            return qsTr("All-day events have no time zone.")
        var issue = Calendar.wallTimeIssue(evDate.text, evStart.text,
                                           win.editingTzid)
        if (issue.length > 0) return issue
        if (win.editingTzid.length === 0) return ""
        var local = Calendar.convertWallTime(evDate.text, evStart.text,
                                             win.editingTzid, "")
        if (!local.ok) return local.error
        var note = qsTr("%1 in %2 is %3 local (%4).")
            .arg(evStart.text).arg(win.editingTzid).arg(local.time)
            .arg(Calendar.dateLabel(local.date, "d MMM"))
        if (win.repeatChoice !== "Never")
            note += " " + qsTr("Repeats step in local time, so after "
                + "a clock change in that zone the local time can "
                + "drift an hour; the exported series keeps the zone.")
        return note
    }
    // Scope switch: the anchor dates are stored local occurrence
    // dates; the date field shows them in the event's zone.
    function applyScopeDate(scope) {
        var anchor = scope === "series" ? win.editingSeriesDate
                                        : win.editingOccurrenceDate
        var shown = anchor
        if (!win.editorAllDay && win.editingLocalTime.length > 0) {
            var conv = Calendar.convertWallTime(
                anchor, win.editingLocalTime, "", win.editingTzid)
            if (conv.ok) shown = conv.date
        }
        evDate.text = shown
        evEndDate.text = Calendar.addDays(evDate.text,
                                          win.editingSpanDays)
    }
    property string editorColor: "blue"
    property bool editorAllDay: false
    property string pendingDeleteId: ""
    property int nowTick: 0
    Timer { interval: 60000; running: true; repeat: true
            onTriggered: { win.nowTick++
                           win.alertDaemonOn = Calendar.alertDaemonRunning() } }

    // Weekday initials (Mon-first), translatable with context:
    // bare "M"/"T" strings were hardcoded English in three grids.
    readonly property var weekdayInitials: [
        qsTr("M", "Monday"), qsTr("T", "Tuesday"),
        qsTr("W", "Wednesday"), qsTr("T", "Thursday"),
        qsTr("F", "Friday"), qsTr("S", "Saturday"),
        qsTr("S", "Sunday") ]
    readonly property int firstDayOfWeek: Qt.locale().firstDayOfWeek
    readonly property var rotatedWeekdayInitials: {
        var out = []
        for (var i = 0; i < 7; i++)
            out.push(win.weekdayInitials[(win.firstDayOfWeek - 1 + i) % 7])
        return out }
    readonly property var rotatedWeekdayNames: {
        var names = [qsTr("Mon"), qsTr("Tue"), qsTr("Wed"), qsTr("Thu"),
                     qsTr("Fri"), qsTr("Sat"), qsTr("Sun")], out = []
        for (var i = 0; i < 7; i++)
            out.push(names[(win.firstDayOfWeek - 1 + i) % 7])
        return out }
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
    function compactTime(t) { return win.fmt12(t) } // locale, AM/PM kept
    function timeRange(ev) {
        var base = !ev.time ? qsTr("All day")
                 : ev.endTime ? ev.time + " – " + ev.endTime : ev.time
        if (!ev.isMultiDay) return base
        // Multi-day: name the covered range, plus which day of the
        // span this view is showing when the backend annotated it.
        var range = Calendar.dateLabel(ev.date, "d MMM") + " – "
                  + Calendar.dateLabel(ev.endDate, "d MMM")
        if (ev.spanIndex !== undefined)
            range += " · " + qsTr("day %1 of %2")
                         .arg(ev.spanIndex + 1).arg(ev.spanDays)
        return base + " · " + range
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
    function fmt12(t) { // locale short time (12h AM/PM or 24h)
        if (!t || t.length < 5) return t || ""
        return Qt.formatTime(new Date(2000, 0, 1,
            parseInt(t.substring(0, 2)), parseInt(t.substring(3, 5))),
            Qt.locale().timeFormat(Locale.ShortFormat))
    }
    function hourLabel(h) {
        return Qt.formatTime(new Date(2000, 0, 1, h, 0),
            Qt.locale().timeFormat(Locale.ShortFormat)) }
    function dayEvents(date, token) {
        return win.visibleEvents(Calendar.eventsOn(date))
    }
    function selectDate(ds) {
        win.selected = ds
        win.year = parseInt(ds.substring(0, 4))
        win.month = parseInt(ds.substring(5, 7))
    }
    function goToday() { win.selectDate(Calendar.today) }
    // Roving focus for event surfaces (month pills, all-day pills,
    // timed blocks): only the selected day's events are Tab stops
    // (42 cells x pills would bury Tab order, as in MiniMonth);
    // Up/Down walk the sibling event surfaces in the same parent.
    function focusEventSibling(item, dir) {
        if (!item || !item.parent) return
        var kids = item.parent.children, at = -1
        for (var i = 0; i < kids.length; ++i)
            if (kids[i] === item) at = i
        if (at < 0) return
        for (var j = at + dir; j >= 0 && j < kids.length; j += dir)
            if (kids[j].objectName === "eventFocus" && kids[j].visible) {
                kids[j].forceActiveFocus(); return }
    }
    function moveSelectedToMonth(y, m) {
        // Anchor day clamped to target month (31 Mar -> 28 Feb)
        var day = Math.min(parseInt(win.selected.substring(8, 10)),
                           Calendar.daysInMonth(y, m))
        win.year = y; win.month = m
        win.selected = y + "-" + (m < 10 ? "0" : "") + m + "-"
                     + (day < 10 ? "0" : "") + day }
    function shiftMonth(dir) {
        var m = win.month + dir, y = win.year
        while (m < 1) { m += 12; y-- }
        while (m > 12) { m -= 12; y++ }
        win.moveSelectedToMonth(y, m)
    }
    function shiftPeriod(dir) {
        if (win.viewMode === "year") {
            win.moveSelectedToMonth(win.year + dir, win.month) }
        else if (win.viewMode === "month") {
            var m = win.month + dir, y = win.year
            while (m < 1) { m += 12; y-- }
            while (m > 12) { m -= 12; y++ }
            win.moveSelectedToMonth(y, m)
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
        var days = Calendar.weekDates(win.selected, win.firstDayOfWeek)
        var a = days[0].date, b = days[6].date
        return Calendar.dateLabel(a, "d MMM") + " – "
             + Calendar.dateLabel(b, "d MMM yyyy")
    }
    function titleBold() {
        if (win.viewMode === "month") return Calendar.monthLabel(win.year, win.month)
        if (win.viewMode === "year") return "" + win.year
        if (win.viewMode === "day") return Calendar.dateLabel(win.selected, "d MMMM")
        return win.headerTitle()
    }
    function titleLight() {
        return win.viewMode === "day" ? "" + win.year : ""
    }
    // Timed blocks for week/day timelines with simple overlap lanes.
    function timedBlocks(dates, token) {
        var out = []
        for (var c = 0; c < dates.length; c++) {
            var evs = win.dayEvents(dates[c], token), timed = []
            for (var i = 0; i < evs.length; i++)
                if (evs[i].time && !evs[i].isMultiDay) timed.push(evs[i])
            timed.sort(function(a, b) { return win.minutes(a.time) - win.minutes(b.time) })
            var laneEnds = [], placed = []
            for (var j = 0; j < timed.length; j++) {
                var st = win.minutes(timed[j].time)
                var en = Math.max(st + 30, win.minutes(timed[j].endTime))
                var lane = -1
                for (var l = 0; l < laneEnds.length; l++)
                    if (laneEnds[l] <= st) { lane = l; break }
                if (lane < 0) { lane = laneEnds.length; laneEnds.push(en) }
                else laneEnds[lane] = en
                placed.push({ ev: timed[j], col: c, start: st, end: en, lane: lane })
            }
            // lanes = maxConcurrent in each overlap cluster, uncapped
            for (var q = 0; q < placed.length; q++) {
                var maxConcurrent = 1
                for (var r = 0; r < placed.length; r++) {
                    var n = 0
                    for (var k = 0; k < placed.length; k++)
                        if (placed[k].start <= placed[r].start
                                && placed[r].start < placed[k].end) n++
                    if (placed[r].start < placed[q].end
                            && placed[q].start < placed[r].end)
                        maxConcurrent = Math.max(maxConcurrent, n)
                }
                placed[q].lanes = maxConcurrent; out.push(placed[q])
            }
        }
        return out
    }
    // Month cell: pills that fit above the "+n more" line. At the
    // minimum window height a cell fits 2 pills OR 1 pill + the
    // overflow line; showing 2 + a clipped "+n more" hid the count.
    function monthPillsShown(total, cellH) {
        var maxPills = cellH > 108 ? 3 : 2
        return total > maxPills ? maxPills - 1 : total
    }
    function timelineDates() {
        if (win.viewMode !== "week") return [win.selected]
        var days = Calendar.weekDates(win.selected, win.firstDayOfWeek), out = []
        for (var i = 0; i < days.length; i++) out.push(days[i].date)
        return out
    }
    function timelineHeaders() {
        var days = Calendar.weekDates(win.selected, win.firstDayOfWeek)
        if (win.viewMode === "week") return days
        for (var i = 0; i < days.length; i++)
            if (days[i].date === win.selected) return [days[i]]
        return days
    }
    readonly property var weekdayCodes: ["MO","TU","WE","TH","FR","SA","SU"]
    function resetRepeat() {
        win.repeatChoice = "Never"; win.remRepeat = "Never"
        win.repeatInterval = 1; win.repeatEnd = "Never"
        win.repeatUntil = ""; win.repeatCount = 10
        win.repeatByDay = []; win.monthlyMode = "date"
        win.editorExdates = []
        win.editingOccurrenceDate = ""; win.editingSeriesDate = ""
        win.editScope = "series"
    }
    // Build the canonical RRULE from the inspector state. The date
    // field supplies DTSTART (weekday / day-of-month / nth-weekday).
    function buildRRule() {
        var freq = win.editorType === "reminder" ? win.remRepeat
                                                 : win.repeatChoice
        if (freq === "Never") return ""
        var parts = ["FREQ=" + freq.toUpperCase()]
        if (win.repeatInterval > 1) parts.push("INTERVAL=" + win.repeatInterval)
        if (freq === "Weekly" && win.repeatByDay.length > 0)
            parts.push("BYDAY=" + win.repeatByDay.join(","))
        if (freq === "Monthly" && win.monthlyMode === "weekday") {
            var day = parseInt(evDate.text.substring(8, 10))
            var nth = Math.ceil(day / 7)
            // Last such weekday of the month reads as -1 when the
            // date is in the final week and a 5th would not exist
            // every month; keep the explicit nth otherwise.
            var code = win.weekdayCodeFor(evDate.text)
            parts.push("BYDAY=" + nth + code)
        }
        if (win.repeatEnd === "After")
            parts.push("COUNT=" + Math.max(1, win.repeatCount))
        else if (win.repeatEnd === "On date" && win.repeatUntil.length === 10)
            parts.push("UNTIL=" + win.repeatUntil.replace(/-/g, ""))
        return parts.join(";")
    }
    function weekdayCodeFor(dateStr) {
        // Backend is the calendar-maths owner: dateLabel "ddd" gives
        // Mon..Sun; map to RRULE codes.
        var names = { "Mon": "MO", "Tue": "TU", "Wed": "WE", "Thu": "TH",
                      "Fri": "FR", "Sat": "SA", "Sun": "SU" }
        return names[Calendar.dateLabel(dateStr, "ddd")] || "MO"
    }
    // Load an event's stored RRULE into the inspector state.
    function applyRRule(ev) {
        win.resetRepeat()
        win.editorExdates = ev.exdates ? ev.exdates.slice() : []
        var rule = ev.rrule || ""
        if (!rule) { win.syncRepeatFields(); return }
        var kv = {}
        rule.split(";").forEach(function(part) {
            var i = part.indexOf("=")
            if (i > 0) kv[part.substring(0, i)] = part.substring(i + 1)
        })
        var freq = { "DAILY": "Daily", "WEEKLY": "Weekly",
                     "MONTHLY": "Monthly", "YEARLY": "Yearly" }[kv.FREQ]
        if (!freq) return
        win.repeatChoice = freq; win.remRepeat = freq
        win.repeatInterval = parseInt(kv.INTERVAL || "1") || 1
        if (kv.COUNT) {
            win.repeatEnd = "After"
            win.repeatCount = parseInt(kv.COUNT) || 10
        } else if (kv.UNTIL) {
            win.repeatEnd = "On date"
            var u = kv.UNTIL
            win.repeatUntil = u.substring(0, 4) + "-" + u.substring(4, 6)
                            + "-" + u.substring(6, 8)
        }
        if (kv.BYDAY) {
            var tokens = kv.BYDAY.split(",")
            if (freq === "Weekly") win.repeatByDay = tokens
            else if (freq === "Monthly") win.monthlyMode = "weekday"
        }
        win.syncRepeatFields()
    }
    // Text fields lose their binding once typed in; push the
    // loaded rule values in explicitly on open.
    function syncRepeatFields() {
        insRepeatUntil.text = win.repeatUntil
        insRepeatCount.text = "" + win.repeatCount
        evRepeatUntil.text = win.repeatUntil
        evRepeatCount.text = "" + win.repeatCount
        evRepeatInterval.text = "" + win.repeatInterval
    }
    function openNew(date, time) {
        if (win.guardDirty(function() { win.openNew(date, time) })) return
        win.alertChoice = "None"
        win.travelChoice = "None"; win.dateFieldsOpen = false
        win.remPriority = "None"
        win.resetRepeat()
        win.syncRepeatFields()
        win.editingId = ""
        win.editingTzid = ""
        win.editingLocalTime = ""
        win.editorColor = "blue"
        win.editorAllDay = !time
        win.editingSpanDays = 0
        evTitle.text = ""; evDate.text = date || win.selected
        evEndDate.text = evDate.text
        evStart.text = time || "09:00"
        evEnd.text = time ? win.plusHour(time) : "10:00"
        evLocation.text = ""; evNotes.text = ""
        insNotes.text = ""; insEvNotes.text = ""; insInvitees.text = ""
        win.remDateOn = true; win.remTimeOn = !!time
        if (win.viewMode === "day") { win.inspectorOpen = true; insTitle.forceActiveFocus() }
        else { editor.open(); evTitle.forceFocus() }
        win.snapshotEditor()
    }
    function plusHour(t) {
        var m = Math.min(win.minutes(t) + 60, 23 * 60 + 59)
        var h = Math.floor(m / 60), mm = m % 60
        return (h < 10 ? "0" : "") + h + ":" + (mm < 10 ? "0" : "") + mm
    }
    function openEdit(ev) {
        if (win.guardDirty(function() { win.openEdit(ev) })) return
        win.selectEvent(ev, ev.date)
        // Occurrence maps carry seriesId/occurrenceDate; overrides
        // edit themselves. A later occurrence defaults to editing
        // only that occurrence (scope picker can widen it).
        win.editingId = ev.isOverride ? ev.id : (ev.seriesId || ev.id)
        win.editingTzid = ev.tzid || ""
        win.editorColor = ev.color || "blue"
        win.editorAllDay = !ev.time
        win.applyRRule(ev)
        win.editingSeriesDate = ev.seriesDate || ev.date
        if (ev.isRecurring && ev.occurrenceDate
                && ev.occurrenceDate !== win.editingSeriesDate) {
            win.editingOccurrenceDate = ev.occurrenceDate
            win.editScope = "occurrence"
        }
        if (win.isReminderEv(ev)) win.editorType = "reminder"
        evTitle.text = ev.title; evDate.text = ev.date
        evEndDate.text = ev.endDate && ev.endDate > ev.date
                       ? ev.endDate : ev.date
        evStart.text = ev.time || "09:00"
        evEnd.text = ev.endTime || "10:00"
        win.editingLocalTime = ev.time || ""
        // Fields are wall time in the event's zone (stored values
        // are local). An unknown zone name keeps its wall time
        // as-is, exactly as import stored it.
        if (ev.time && win.editingTzid.length > 0) {
            var start = Calendar.convertWallTime(
                ev.date, ev.time, "", win.editingTzid)
            var end = Calendar.convertWallTime(
                evEndDate.text, evEnd.text, "", win.editingTzid)
            if (start.ok && end.ok) {
                evDate.text = start.date; evStart.text = start.time
                evEndDate.text = end.date; evEnd.text = end.time
            }
        }
        win.editingSpanDays = Calendar.daysBetween(evDate.text,
                                                   evEndDate.text)
        win.alertDaemonOn = Calendar.alertDaemonRunning()
        win.alertChoice = Calendar.alertLabel(
            ev.alertMinutes === undefined ? -1 : ev.alertMinutes) || "None"
        var notes = ev.notes || ""
        if (win.alertChoice === "None") {
            var legacy = win.stripLegacyAlert(notes)
            if (legacy.choice.length > 0) {
                win.alertChoice = legacy.choice; notes = legacy.notes
            }
        }
        evLocation.text = ev.location || ""; evNotes.text = notes
        insNotes.text = notes; insEvNotes.text = notes
        insInvitees.text = ""
        win.remDateOn = true; win.remTimeOn = !!ev.time
        if (win.viewMode === "day") { win.inspectorOpen = true; insTitle.forceActiveFocus() }
        else { editor.open(); evTitle.forceFocus() }
        win.snapshotEditor()
    }
    property int fieldEditCount: 0
    property var _editField: null
    // Right-click Edit menu for Field (batch812 F3): existing
    // edit actions only; inapplicable rows are removed, never
    // faded (no Cut/Copy without a selection or from a password
    // field, no Cut/Paste read-only).
    function openFieldEditMenu(field, x, y) {
        var rows = []
        if (field.hasSelection && !field.readOnly
                && field.echoMode !== TextInput.Password)
            rows.push({ label: qsTr("Cut"), id: "cut", shortcut: "Ctrl+X" })
        if (field.hasSelection
                && field.echoMode !== TextInput.Password)
            rows.push({ label: qsTr("Copy"), id: "copy", shortcut: "Ctrl+C" })
        if (!field.readOnly)
            rows.push({ label: qsTr("Paste"), id: "paste", shortcut: "Ctrl+V" })
        rows.push({ label: qsTr("Select All"), id: "selectAll",
                    shortcut: "Ctrl+A" })
        win._editField = field
        fieldEditMenu.model = rows
        fieldEditMenu.openAt(x, y)
    }
    // Field-level save validation (batch812 F2): mark every bad
    // field, focus the first (inspector twin when the editor
    // sheet is closed), instead of only a generic sheet error.
    function validateEventFields() {
        evRepeatInterval.commit(); evRepeatCount.commit()
        insRepeatCount.commit()
        var checks = [
            [evTitle, null, evTitle.text.trim().length > 0],
            [evDate, insDate, evDate.validDate(evDate.text)],
            [evEndDate, insEndDate, evEndDate.validDate(evEndDate.text)],
            [evStart, insStart, win.editorAllDay
                                || evStart.validTime(evStart.text)],
            [evEnd, insEnd, win.editorAllDay
                            || evEnd.validTime(evEnd.text)],
            [evRepeatUntil, insRepeatUntil,
             win.repeatChoice === "Never" || win.repeatEnd !== "On date"
             || evRepeatUntil.validDate(evRepeatUntil.text)]]
        var first = null
        for (var i = 0; i < checks.length; i++) {
            var bad = !checks[i][2]
            checks[i][0].invalid = bad
            if (checks[i][1]) checks[i][1].invalid = bad
            if (bad && !first)
                first = editor.visible || !checks[i][1]
                        ? checks[i][0] : checks[i][1]
        }
        if (first) { first.forceFocus(); return false }
        return true
    }
    function connectAccount() {
        if (Calendar.syncing) return
        acctServer.invalid = acctServer.text.trim().length === 0
        acctUser.invalid = acctUser.text.trim().length === 0
        if (acctServer.invalid) { acctServer.forceFocus(); return }
        if (acctUser.invalid) { acctUser.forceFocus(); return }
        if (Calendar.connectAccount(acctServer.text, acctUser.text,
                                    acctEmail.text, acctPassword.text))
            acctPassword.text = ""
    }
    function saveEvent() {
        if (!win.validateEventFields()) return
        var ok
        var rrule = win.buildRRule()
        if (win.editingId.length > 0)
            ok = Calendar.updateEventEx(win.editingId, evTitle.text, evDate.text,
                win.editorAllDay ? "" : evStart.text,
                win.editorAllDay ? "" : evEnd.text,
                evLocation.text, evNotes.text, win.editorColor,
                rrule, win.editorExdates, win.editScope,
                win.editingOccurrenceDate, evEndDate.text,
                win.alertMinutesFor(win.alertChoice), win.editingTzid)
        else
            ok = Calendar.addEventEx(evTitle.text, evDate.text,
                win.editorAllDay ? "" : evStart.text,
                win.editorAllDay ? "" : evEnd.text,
                evLocation.text, evNotes.text, win.editorColor,
                rrule, win.editorExdates, evEndDate.text,
                win.alertMinutesFor(win.alertChoice),
                win.editingTzid).length > 0
        if (ok) {
            // evDate is zone wall time; land on its local day.
            var local = win.editorAllDay ? null
                : Calendar.convertWallTime(evDate.text, evStart.text,
                                           win.editingTzid, "")
            win.selectDate(local && local.ok ? local.date : evDate.text)
            editor.close(); win.inspectorOpen = false; win.snapshotEditor() }
    }
    function askDelete() {
        win.pendingDeleteId = win.editingId
        win.pendingDeleteScope = win.editScope
        win.pendingDeleteOccurrence = win.editingOccurrenceDate
        win.inspectorOpen = false
        editor.close()
        deleteDialog.open()
    }

    function inspectorNotes() {
        var meta = ""
        if (win.editorType === "reminder")
            meta = "[Reminder] Priority: " + win.remPriority + "
"
            + insNotes.text
        else {
            var bits = ""
            if (win.travelChoice !== "None") bits += "Travel: " + win.travelChoice + " · "
            if (insInvitees.text.trim().length > 0)
                bits += "Invitees: " + insInvitees.text.trim() + " · "
            if (bits.length > 0) meta = bits.substring(0, bits.length - 3) + "
"
            meta += insEvNotes.text
        }
        return meta }
    function duplicateInspector() {
        // Exactly what Save would write; occurrence duplicates alone
        var occurrence = win.editScope === "occurrence"
        var id = Calendar.addEventEx(
            insTitle.text, evDate.text,
            win.editorAllDay ? "" : evStart.text,
            win.editorAllDay ? "" : evEnd.text,
            insLocation.text, win.inspectorNotes(),
            win.editorColor, occurrence ? "" : win.buildRRule(),
            occurrence ? [] : win.editorExdates,
            evEndDate.text, win.alertMinutesFor(win.alertChoice),
            win.editingTzid)
        if (id.length > 0) { win.inspectorOpen = false; win.snapshotEditor() } }
    function saveInspector() {
        evTitle.text = insTitle.text; evLocation.text = insLocation.text
        evNotes.text = win.inspectorNotes()
        win.saveEvent()
    }
    Shortcut { sequence: "Ctrl+N"; enabled: !win.modalOpen; onActivated: win.openNew(win.selected, "") }
    Shortcut { sequence: "Ctrl+Shift+N"; enabled: !win.modalOpen
               onActivated: { win.editorType = "reminder"
                              if (win.viewMode !== "day") win.viewMode = "day"
                              win.openNew(win.selected, "09:00") } }
    Shortcut { sequence: "Ctrl+F"; enabled: !win.modalOpen; onActivated: { win.searchOpen = true; searchField.forceFocus() } }
    Shortcut { sequence: "Ctrl+,"; enabled: !win.modalOpen; onActivated: win.openAccount() }
    Shortcut { sequence: "Ctrl+T"; enabled: !win.modalOpen; onActivated: win.goToday() }
    Shortcut { sequence: "Ctrl+1"; enabled: !win.modalOpen; onActivated: win.viewMode = "day" }
    Shortcut { sequence: "Ctrl+2"; enabled: !win.modalOpen; onActivated: win.viewMode = "week" }
    Shortcut { sequence: "Ctrl+3"; enabled: !win.modalOpen; onActivated: win.viewMode = "month" }
    Shortcut { sequence: "Ctrl+4"; enabled: !win.modalOpen; onActivated: win.viewMode = "year" }
    Shortcut { sequence: "Ctrl+Left"; enabled: !win.modalOpen
               onActivated: win.shiftPeriod(-1) }
    Shortcut { sequence: "Ctrl+Right"; enabled: !win.modalOpen
               onActivated: win.shiftPeriod(1) }
    Shortcut { sequence: "Escape"; enabled: win.ctxOpen
               onActivated: win.ctxOpen = false }
    Shortcut { sequence: "Down"; enabled: win.ctxOpen
               onActivated: win.ctxHighlight = Math.min(1, win.ctxHighlight + 1) }
    Shortcut { sequence: "Up"; enabled: win.ctxOpen
               onActivated: win.ctxHighlight = Math.max(0, win.ctxHighlight - 1) }
    Shortcut { sequence: "Return"; enabled: win.ctxOpen
               onActivated: win.activateCtxRow() }
    // Keypad Enter is a distinct key from Return; the menu was
    // keyboard-dead on it (arrows + Return only).
    Shortcut { sequence: "Enter"; enabled: win.ctxOpen
               onActivated: win.activateCtxRow() }
    function activateCtxRow() {
        win.ctxOpen = false
        win.editorType = win.ctxHighlight === 1 ? "reminder" : "event"
        if (win.viewMode !== "day") win.viewMode = "day"
        win.selectDate(win.ctxDate)
        win.openNew(win.ctxDate, win.ctxTime) }
    onCtxOpenChanged: if (win.ctxOpen) win.ctxHighlight = 0
    Shortcut { sequence: "Escape"
               enabled: win.inspectorOpen && !win.ctxOpen && !editor.visible
                        && win.fieldEditCount === 0
               onActivated: { win.requestCloseEditor()
                              if (!win.inspectorOpen)
                                  viewSeg.forceActiveFocus() } }
    Shortcut { sequence: "Escape"
               enabled: (win.query.length > 0 || win.searchOpen)
                        && !win.inspectorOpen && !win.ctxOpen
                        && !editor.visible && win.fieldEditCount === 0
               onActivated: { if (win.query.length > 0) {
                                  win.query = ""; searchField.text = ""
                                  searchField.forceFocus() }
                              else { win.searchOpen = false
                                     searchBtn.forceActiveFocus() } } }

    // ---- small components --------------------------------------------
    // Calendar text field (batch812, Testing batch809 F1-F8):
    // GlassTextField grammar in the local component -- soft-rect
    // form (capsule only for search), 2px accent ring + glow,
    // hover step, whole-field I-beam, padding press forwards
    // focus/cursor, right-click Edit menu (existing actions
    // only, inapplicable rows removed), clear button, disabled
    // tokens. kind date/time/number adds segment Up/Down,
    // validator/hints/length defaults and commit-on-blur
    // normalisation: typing never rewrites itself (F1), empty
    // numeric reverts on commit, invalid date/time marks the
    // field instead of only failing at Save (F2). Esc reverts
    // to the edit-start text and blurs; a second Esc reaches
    // the sheet/inspector (F4). Return commits, then accepted
    // (call sites wire the sheet default action).
    component Field: Rectangle {
        id: field
        property alias text: input.text
        property alias echoMode: input.echoMode
        property alias readOnly: input.readOnly
        property alias inputMethodHints: input.inputMethodHints
        property alias maximumLength: input.maximumLength
        property alias validator: input.validator
        property string placeholder: ""
        property string label: ""
        property string description: ""
        property string kind: "" // "" | date | time | number
        property bool search: false
        property bool clearButton: false
        property bool invalid: false
        property int minValue: 1
        property int maxValue: 999999
        property bool focused: input.activeFocus
        readonly property bool hasSelection: input.selectedText.length > 0
        readonly property string errorText: kind === "date"
            ? qsTr("Enter a real date as YYYY-MM-DD")
            : kind === "time" ? qsTr("Enter a time as HH:MM")
            : qsTr("Check this field")
        readonly property string _formatHint: kind === "date"
            ? qsTr("Date, format YYYY-MM-DD. Up and Down step the selected part")
            : kind === "time"
            ? qsTr("Time, 24-hour HH:MM. Up and Down step the selected part")
            : kind === "number" ? qsTr("Number. Up and Down step by one") : ""
        property string _editStart: ""
        signal accepted()
        signal committed()
        function forceFocus() { if (field.enabled) input.forceActiveFocus() }
        function cut() { input.cut() }
        function copy() { input.copy() }
        function paste() { input.paste() }
        function selectAll() { input.selectAll() }
        function pad2(n) { return (n < 10 ? "0" : "") + n }
        function validDate(t) {
            var m = /^(\d{4})-(\d{2})-(\d{2})$/.exec(t)
            if (!m) return false
            var y = +m[1], mo = +m[2], d = +m[3]
            if (mo < 1 || mo > 12 || d < 1) return false
            var dim = [31, (y % 4 === 0 && (y % 100 !== 0 || y % 400 === 0)) ? 29 : 28,
                       31, 30, 31, 30, 31, 31, 30, 31, 30, 31][mo - 1]
            return d <= dim
        }
        function validTime(t) {
            var m = /^(\d{1,2}):(\d{2})$/.exec(t)
            return !!m && +m[1] < 24 && +m[2] < 60
        }
        // Commit on Return/focus-loss only; never while typing.
        function commit() {
            if (kind === "number") {
                var n = parseInt(input.text, 10)
                if (isNaN(n)) input.text = _editStart.length > 0
                    ? _editStart : "" + minValue
                else input.text = "" + Math.max(minValue,
                                                Math.min(maxValue, n))
                invalid = false
            } else if (kind === "date") {
                invalid = input.text.length > 0 && !validDate(input.text)
            } else if (kind === "time") {
                var m = /^(\d{1,2}):(\d{2})$/.exec(input.text)
                if (m && validTime(input.text))
                    input.text = pad2(+m[1]) + ":" + m[2]
                invalid = input.text.length > 0 && !validTime(input.text)
            }
            committed()
        }
        function stepSegment(delta) {
            if (kind === "number") {
                var n = parseInt(input.text, 10)
                if (isNaN(n)) n = minValue
                input.text = "" + Math.max(minValue,
                                           Math.min(maxValue, n + delta))
                input.selectAll()
                return
            }
            if (kind === "time") {
                if (!validTime(input.text)) return
                var tp = input.text.split(":")
                var segT = input.cursorPosition <= 2 ? 0 : 1
                if (segT === 0) tp[0] = pad2((+tp[0] + delta + 24) % 24)
                else tp[1] = pad2((+tp[1] + delta + 60) % 60)
                input.text = tp[0] + ":" + tp[1]
                input.select(segT === 0 ? 0 : 3, segT === 0 ? 2 : 5)
                return
            }
            if (kind === "date") {
                if (!validDate(input.text)) return
                var dp = input.text.split("-")
                var y = +dp[0], mo = +dp[1], d = +dp[2]
                var segD = input.cursorPosition <= 4 ? 0
                         : input.cursorPosition <= 7 ? 1 : 2
                if (segD === 0) y += delta
                else if (segD === 1) {
                    mo += delta
                    if (mo > 12) { mo = 1; y++ }
                    if (mo < 1) { mo = 12; y-- }
                } else {
                    var dt = new Date(y, mo - 1, d + delta)
                    y = dt.getFullYear(); mo = dt.getMonth() + 1
                    d = dt.getDate()
                }
                if (segD !== 2) {
                    var dim = [31, (y % 4 === 0 && (y % 100 !== 0
                                    || y % 400 === 0)) ? 29 : 28,
                               31, 30, 31, 30, 31, 31, 30, 31, 30, 31][mo - 1]
                    d = Math.min(d, dim)
                }
                input.text = y + "-" + pad2(mo) + "-" + pad2(d)
                input.select(segD === 0 ? 0 : segD === 1 ? 5 : 8,
                             segD === 0 ? 4 : segD === 1 ? 7 : 10)
            }
        }
        readonly property bool _reserveClear: clearButton && enabled
            && !readOnly && input.text.length > 0
        readonly property bool _showClear: _reserveClear
            && (input.activeFocus || hoverArea.containsMouse)
        implicitHeight: Theme.fieldH
        radius: search ? height / 2 : Theme.radiusField
        color: !enabled ? Theme.disabledCapsule
             : input.activeFocus ? Theme.content
             : hoverArea.containsMouse ? Theme.capsuleHover : Theme.capsule
        border.color: invalid ? Theme.dangerText
             : input.activeFocus && enabled ? Theme.appAccent
             : hoverArea.containsMouse && enabled ? Theme.separator
             : Theme.hairline
        border.width: input.activeFocus || invalid ? 2 : 1
        Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
        Behavior on border.color { ColorAnimation { duration: Theme.hoverMs } }
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
            && kind === ""
        LayoutMirroring.childrenInherit: true
        activeFocusOnTab: field.enabled
        onActiveFocusChanged: if (activeFocus && enabled)
                                  input.forceActiveFocus()
        Component.onCompleted: {
            if (kind === "date") {
                if (input.maximumLength <= 0) input.maximumLength = 10
                if (!input.validator) input.validator = dateValidator
                if (input.inputMethodHints === 0)
                    input.inputMethodHints = Qt.ImhDate
            } else if (kind === "time") {
                if (input.maximumLength <= 0) input.maximumLength = 5
                if (!input.validator) input.validator = timeValidator
                if (input.inputMethodHints === 0)
                    input.inputMethodHints = Qt.ImhTime
            } else if (kind === "number") {
                if (input.maximumLength <= 0) input.maximumLength = 6
                if (!input.validator) input.validator = numberValidator
                if (input.inputMethodHints === 0)
                    input.inputMethodHints = Qt.ImhDigitsOnly
            }
        }
        RegularExpressionValidator { id: dateValidator
            regularExpression: /[0-9-]{0,10}/ }
        RegularExpressionValidator { id: timeValidator
            regularExpression: /[0-9:]{0,5}/ }
        RegularExpressionValidator { id: numberValidator
            regularExpression: /[0-9]{0,6}/ }
        Rectangle { // focus glow, as GlassTextField
            anchors.fill: parent; anchors.margins: -3
            radius: field.radius + 3; color: "transparent"
            border.width: 3
            border.color: Qt.rgba(Theme.appAccent.r, Theme.appAccent.g,
                                  Theme.appAccent.b, 0.28)
            visible: input.activeFocus && field.enabled && !field.invalid
            z: -1
        }
        // Padding press (below the input): the 10px strips focus
        // and place the caret instead of silently keeping focus
        // in the previously edited field.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: Qt.LeftButton
            enabled: field.enabled
            onPressed: mouse => {
                input.forceActiveFocus()
                input.cursorPosition = input.positionAt(
                    mouse.x - input.x, input.height / 2)
            }
        }
        TextInput { id: input; anchors.fill: parent
                    anchors.leftMargin: Theme.space10
                    anchors.rightMargin: field._reserveClear ? 28
                                                               : Theme.space10
                    verticalAlignment: TextInput.AlignVCenter; clip: true
                    enabled: field.enabled
                    selectionColor: Theme.selection
                    selectedTextColor: Theme.text
                    color: field.enabled ? Theme.text : Theme.disabledText
                    font.family: Theme.font
                    font.pixelSize: Theme.fontSize
                    objectName: "calendarFieldInput"
                    LayoutMirroring.enabled: false
                    Accessible.role: Accessible.EditableText
                    Accessible.name: field.label.length > 0
                        ? field.label : field.placeholder
                    Accessible.description: field.invalid ? field.errorText
                        : field.description.length > 0 ? field.description
                        : field._formatHint
                    onTextChanged: if (field.invalid) field.invalid = false
                    onActiveFocusChanged: {
                        if (activeFocus) {
                            field._editStart = text
                            win.fieldEditCount++
                        } else {
                            field.commit()
                            win.fieldEditCount =
                                Math.max(0, win.fieldEditCount - 1)
                        }
                    }
                    onAccepted: { field.commit(); field.accepted() }
                    Keys.onEscapePressed: event => {
                        input.text = field._editStart
                        field.invalid = false
                        input.focus = false
                        event.accepted = true
                    }
                    Keys.onUpPressed: event => {
                        if (field.kind !== "") {
                            field.stepSegment(1); event.accepted = true
                        }
                    }
                    Keys.onDownPressed: event => {
                        if (field.kind !== "") {
                            field.stepSegment(-1); event.accepted = true
                        }
                    } }
        Text { visible: input.text.length === 0
               textFormat: Text.PlainText
               anchors.left: parent.left; anchors.right: parent.right
               anchors.leftMargin: Theme.space10
               anchors.rightMargin: Theme.space10
               anchors.verticalCenter: parent.verticalCenter
               elide: Text.ElideRight
               text: field.placeholder
               color: field.enabled ? Theme.muted : Theme.disabledText
               font.family: Theme.font; font.pixelSize: Theme.fontSize }
        GlassIcon {
            visible: field._showClear
            anchors.right: parent.right; anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            name: field._showClear ? "x" : ""
            width: 12; height: 12; color: Theme.muted
            MouseArea {
                anchors.fill: parent; anchors.margins: -6
                cursorShape: Qt.ArrowCursor
                onClicked: { input.text = ""; input.forceActiveFocus() }
            }
        }
        // Hover + I-beam over the whole field; right-click opens
        // the Edit menu. Left presses pass through to the input
        // (drag-select/double-click stay stock TextInput).
        MouseArea {
            id: hoverArea
            anchors.fill: parent
            hoverEnabled: true
            acceptedButtons: Qt.RightButton
            cursorShape: field.enabled ? Qt.IBeamCursor : Qt.ArrowCursor
            onClicked: mouse => {
                if (!field.enabled) return
                var pos = input.positionAt(mouse.x - input.x,
                                           input.height / 2)
                input.forceActiveFocus()
                if (pos < input.selectionStart || pos > input.selectionEnd)
                    input.cursorPosition = pos
                var pt = field.mapToItem(win.contentItem, mouse.x, mouse.y)
                win.openFieldEditMenu(field, pt.x, pt.y)
            }
        }
    }
    component SectionLabel: GlassSectionLabel { }
    component SearchPill: Rectangle {
        id: searchPill
        property alias text: pillInput.text
        signal accepted()
        signal downPressed()
        function forceFocus() { pillInput.forceActiveFocus() }
        implicitWidth: 180; implicitHeight: Theme.fieldH; radius: Theme.radiusCapsule
        color: Theme.capsule
        border.color: pillInput.activeFocus ? Theme.focusRing : Theme.hairline
        border.width: pillInput.activeFocus ? 1 : 1
        activeFocusOnTab: true
        onActiveFocusChanged: if (activeFocus) pillInput.forceActiveFocus()
        GlassIcon { anchors.left: parent.left; anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            name: "search"; width: 14; height: 14; color: Theme.muted }
        TextInput { id: pillInput; anchors.fill: parent
            anchors.leftMargin: 30; anchors.rightMargin: 12
            verticalAlignment: TextInput.AlignVCenter; clip: true
            selectionColor: Theme.selection
            selectedTextColor: Theme.text
            color: Theme.text; font.family: Theme.font
            font.pixelSize: Theme.fontSize
            Accessible.role: Accessible.EditableText
            Accessible.name: qsTr("Search events")
            onAccepted: searchPill.accepted()
            Keys.onDownPressed: searchPill.downPressed()
            }
        Text { visible: pillInput.text.length === 0
            anchors.left: parent.left; anchors.leftMargin: 30
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Search"); color: Theme.muted
            font.family: Theme.font; font.pixelSize: Theme.fontSize }
    }

    // ---- integrated sidebar (flush full height, lights inside) ----
    // Full height (Dec 23 Disks photo: a sidebar stopping below
    // the toolbar leaves the body cut-out clear above it).
    // Width animates mac-smooth so switch states slide.
    GlassSidebar { id: sidebar
        anchors.top: parent.top; anchors.bottom: parent.bottom
        anchors.left: parent.left; z: 5; clip: true; scrollEdge: true
        width: win.sidebarMode === "hidden" ? 0 : Theme.sidebarWidth
        opacity: win.sidebarMode === "hidden" ? 0 : 1
        Behavior on width { NumberAnimation { duration: Theme.sidebarAnimMs
                                              easing.type: Easing.OutCubic } }
        Behavior on opacity { NumberAnimation { duration: Theme.sidebarAnimMs } } }
    // ---- toolbar: icon capsules + segmented, no slab -------------------
    GlassToolbar {
        id: toolbar
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right
        height: Theme.toolbarHeight; z: 60
        Row { anchors.left: parent.left; anchors.leftMargin: 16
              anchors.verticalCenter: parent.verticalCenter; spacing: 12
            TrafficLights { anchors.verticalCenter: parent.verticalCenter
                    onCloseClicked: win.close()
                    onMinimiseClicked: win.showMinimized()
                    onZoomClicked: win.toggleMaximised() }
            GlassGroup {
                // "Hide Sidebar" hides from calendars AND
                // invitations; only hidden shows calendars
                // (batch357 F1 - the named action happens).
                GlassSidebarToggle {
                    sidebarOpen: win.sidebarMode !== "hidden"
                    toolTip: win.sidebarMode === "hidden"
                             ? qsTr("Show Calendars Sidebar")
                             : qsTr("Hide Sidebar")
                    onToggled: win.sidebarMode =
                        win.sidebarMode === "hidden" ? "calendars" : "hidden" }
                Rectangle { id: swBtn_invitations
                    visible: win.newInviteCount > 0
                    width: Theme.iconButtonW
                    height: Theme.iconButtonH; radius: Theme.radiusCard
                    color: win.sidebarMode === "invitations" ? Theme.sidebarSelection
                        : (swArea_invitations.containsMouse ? Theme.hover : "transparent")
                    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                    border.color: swBtn_invitations.activeFocus ? Theme.focusRing
                                                            : "transparent"
                    border.width: swBtn_invitations.activeFocus ? 1 : 0
                    objectName: "localFocus"; activeFocusOnTab: true
                    scale: swArea_invitations.pressed && !Theme.reduceMotion
                           ? Theme.pressScaleIcon : 1
                    Behavior on scale { NumberAnimation {
                        duration: Theme.reduceMotion ? 0 : Theme.pressMs
                        easing.type: Easing.OutCubic } }
                    Keys.onSpacePressed: win.sidebarMode =
                        win.sidebarMode === "invitations" ? "hidden" : "invitations"
                    Keys.onReturnPressed: win.sidebarMode =
                        win.sidebarMode === "invitations" ? "hidden" : "invitations"
                    Keys.onEnterPressed: win.sidebarMode =
                        win.sidebarMode === "invitations" ? "hidden" : "invitations"
                    GlassIcon { anchors.centerIn: parent; name: "invitations"
                                width: Theme.iconGlyph; height: Theme.iconGlyph
                                color: Theme.text }
                    Rectangle { visible: win.newInviteCount > 0
                        anchors.top: parent.top; anchors.right: parent.right
                        anchors.topMargin: -4; anchors.rightMargin: -4
                        width: Math.max(16, badgeText.implicitWidth + 8)
                        height: 16; radius: 8; color: "#d70015"; z: 2
                        Text { id: badgeText; anchors.centerIn: parent
                               text: win.newInviteCount; color: "white"
                               font.family: Theme.font; font.pixelSize: Theme.caption
                               font.weight: Font.Bold } }
                    MouseArea { id: swArea_invitations; anchors.fill: parent; hoverEnabled: true
                        onClicked: { swBtn_invitations.forceActiveFocus()
                            win.sidebarMode = win.sidebarMode === "invitations" ? "hidden" : "invitations" } }
                    GlassTooltip { text: qsTr("Invitations")
                                   shown: swArea_invitations.containsMouse
                                   above: false }
                    Accessible.role: Accessible.CheckBox; Accessible.name: qsTr("Invitations, %1 new").arg(win.newInviteCount)
                    Accessible.checked: win.sidebarMode === "invitations"
                    Accessible.onToggleAction: win.sidebarMode =
                        win.sidebarMode === "invitations" ? "hidden" : "invitations"
                    Accessible.onPressAction: win.sidebarMode =
                        win.sidebarMode === "invitations" ? "hidden" : "invitations" } }
            GlassGroup {
                GlassIconButton { icon: "plus"; label: qsTr("New Event")
                    onClicked: { win.editorType = "event"; win.openNew(win.selected, "") } } } }
        GlassSegmented { id: viewSeg
            label: qsTr("View")
            // Search open at narrow width: the centred segment
            // slid under the search pill (Dec 26 audit).
            visible: !win.searchOpen || toolbar.width >= 760
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            options: [{ label: qsTr("Day"), value: "day" },
                      { label: qsTr("Week"), value: "week" },
                      { label: qsTr("Month"), value: "month" },
                      { label: qsTr("Year"), value: "year" }]
            value: win.viewMode
            onChanged: v => win.viewMode = v }
        Row { anchors.right: parent.right; anchors.rightMargin: 54
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            SearchPill { id: searchField
                width: win.searchOpen
                       ? Math.max(120, Math.min(190,
                             toolbar.width - 300)) : 0
                visible: width > 4; clip: true
                Behavior on width { NumberAnimation { duration: Theme.springMs
                                                      easing.type: Easing.OutCubic } }
                onTextChanged: win.query = text
                onAccepted: win.focusSearchHit(0)
                onDownPressed: win.focusSearchHit(0) }
            GlassGroup { visible: !win.searchOpen
                GlassIconButton { id: searchBtn; icon: "search"; label: qsTr("Search")
                    onClicked: { win.searchOpen = true; searchField.forceFocus() } } }
            }
    }

    // Search results popover
    Rectangle { visible: searchPop.visible
        opacity: searchPop.opacity
        anchors.top: parent.top
        anchors.topMargin: Theme.toolbarHeight + 14
        anchors.right: parent.right; anchors.rightMargin: 14
        width: searchPop.width; height: searchPop.height
        radius: Theme.radiusPopover; color: Theme.shadowSoft; z: 69 }
    GlassPanel {
        id: searchPop
        visible: win.query.trim().length > 0
        anchors.top: parent.top; anchors.topMargin: Theme.toolbarHeight + 8
        anchors.right: parent.right; anchors.rightMargin: 14
        width: 380; radius: Theme.radiusPopover; z: 70
        height: Math.min(searchCol.implicitHeight + 20, 420)
        color: Theme.panelColor
        opacity: visible ? 1 : 0
        scale: visible || Theme.reduceMotion ? 1 : Theme.popoverScaleFrom
        transformOrigin: Item.TopRight
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs
                                         : Theme.popoverInMs
            easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation { duration: Theme.reduceMotion ? 0
                                              : Theme.popoverInMs
                                              easing.type: Easing.OutCubic } }
        Flickable { anchors.fill: parent; anchors.margins: 10; clip: true
                    boundsBehavior: Flickable.DragAndOvershootBounds
                    flickDeceleration: 2200; maximumFlickVelocity: 4200
                    contentHeight: searchCol.implicitHeight
            Column { id: searchCol; width: parent.width; spacing: 2
                SectionLabel { live: true; text: qsTr("Search results (%1)").arg(win.searchResults.length) }
                Text { visible: win.searchResults.length === 0
                       text: qsTr("No events match “%1”.").arg(win.query)
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.fontSize; wrapMode: Text.Wrap
                       width: parent.width }
                Repeater { model: win.searchResults.slice(0, 200)
                    Rectangle { id: hit; required property var modelData
                        width: searchCol.width; height: Theme.rowHeight; radius: Theme.radiusRow
                        color: hitArea.containsMouse ? Theme.hover : "transparent"
                        border.color: hit.activeFocus ? Theme.focusRing
                                                      : "transparent"
                        border.width: hit.activeFocus ? 1 : 0
                        objectName: "searchHit"; activeFocusOnTab: false
                        function activate() {
                            win.selectDate(hit.modelData.date)
                            win.query = ""; searchField.text = ""
                            win.searchOpen = false
                            win.openEdit(hit.modelData) }
                        Keys.onSpacePressed: hit.activate()
                        Keys.onReturnPressed: hit.activate()
                        Keys.onEnterPressed: hit.activate()
                        Keys.onDownPressed: win.focusSearchHit(1)
                        Keys.onUpPressed: win.focusSearchHit(-1)
                        // No Keys.onHome/End/PageUp/PageDownPressed in
                        // QtQuick: any one fails the whole component
                        // load. Generic dispatch (shell-degraded fix).
                        Keys.onPressed: event => {
                            if (event.key === Qt.Key_Home) { win.focusSearchHit(0); event.accepted = true }
                        }
                        Accessible.role: Accessible.Button
                        Accessible.name: hit.modelData.title
                        Accessible.description: win.eventDescription(hit.modelData, hit.modelData.date)
                        Accessible.onPressAction: hit.activate()
                        Rectangle { width: 4; height: 28; radius: 2
                                    anchors.left: parent.left; anchors.leftMargin: 8
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: win.colorFor(hit.modelData.color) }
                        Column { anchors.left: parent.left; anchors.leftMargin: 22
                                 anchors.verticalCenter: parent.verticalCenter
                                 width: parent.width - 32; spacing: 1
                            Text { text: hit.modelData.title; color: Theme.text
                                   textFormat: Text.PlainText
                                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                                   font.weight: Font.DemiBold; elide: Text.ElideRight
                                   width: parent.width }
                            Text { textFormat: Text.PlainText
                                   text: Calendar.dateLabel(hit.modelData.date, "ddd d MMM yyyy")
                                       + "  ·  " + win.timeRange(hit.modelData)
                                       + (hit.modelData.rrule
                                          ? "  ·  " + Calendar.describeRecurrence(
                                                hit.modelData.rrule,
                                                hit.modelData.seriesDate
                                                || hit.modelData.date) : "")
                                       + (hit.modelData.location
                                          ? "  ·  " + hit.modelData.location : "")
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.subhead; elide: Text.ElideRight
                                   width: parent.width } }
                        GlassTooltip { text: hit.modelData.title; shown: hitArea.containsMouse; above: false }
                        MouseArea { id: hitArea; anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: hit.activate() } } }
            } }
    }

    // ---- body ---------------------------------------------------------
    // Sidebar content (inside the floating GlassSidebar): exact switch
    // states from Pratik's refs -- Calendars: On My Vision > Calendar,
    // Other > Scheduled Reminders, with
    // the mini-month pinned at the bottom; Invitations: New/Replied
    // segmented over an empty list, same mini-month at the bottom.
    component CheckRow: Rectangle {
        id: crow
        property string label: ""
        property color checkColor: "#0a84ff"
        property color labelColor: Theme.text
        property bool checked: true
        property bool selected: false
        signal toggled()
        width: parent ? parent.width : 196; height: Theme.sidebarRow; radius: Theme.sidebarRowRadius
        objectName: "localFocus"
        activeFocusOnTab: true
        Keys.onSpacePressed: crow.toggled()
        Keys.onReturnPressed: crow.toggled()
        Keys.onEnterPressed: crow.toggled()
        border.width: crow.activeFocus ? 1 : 0
        border.color: Theme.focusRing
        color: crow.selected ? Theme.sidebarSelection
             : (crowArea.containsMouse ? Theme.hover : "transparent")
        Behavior on color { ColorAnimation { duration: Theme.sidebarFadeMs } }
        Rectangle { width: 16; height: 16; radius: 5
            anchors.left: parent.left; anchors.leftMargin: Theme.sidebarPad
            anchors.verticalCenter: parent.verticalCenter
            color: crow.checked ? crow.checkColor : "transparent"
            border.color: crow.checkColor; border.width: 1
            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
            GlassIcon { anchors.centerIn: parent; name: "check"
                visible: crow.checked; width: 10; height: 10
                color: (0.299 * crow.checkColor.r + 0.587 * crow.checkColor.g
                        + 0.114 * crow.checkColor.b) > 0.62 ? "#1c1c20" : "white" } }
        Text { anchors.left: parent.left; anchors.leftMargin: 34
               textFormat: Text.PlainText
               anchors.verticalCenter: parent.verticalCenter
               text: crow.label
               color: crow.checked ? crow.labelColor : Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.fontSize
               font.weight: Font.Medium
               elide: Text.ElideRight; width: parent.width - 42 }
        MouseArea { id: crowArea; anchors.fill: parent; hoverEnabled: true
                    onClicked: { crow.forceActiveFocus(); crow.toggled() } }
        Accessible.role: Accessible.CheckBox; Accessible.name: crow.label
        Accessible.checked: crow.checked
        Accessible.onPressAction: crow.toggled()
    }
    component MiniMonth: Column {
        id: mini
        width: parent ? Math.min(196, parent.width) : 196; spacing: 6
        // One Tab stop for the whole month (42 day cells would bury
        // Tab order); arrows move the selected day, Return opens it.
        objectName: "localFocus"
        activeFocusOnTab: true
        Accessible.role: Accessible.Grouping
        Accessible.name: qsTr("Mini month")
        Accessible.description: qsTr("Arrow keys move the selected day. Return opens it.")
        Keys.onLeftPressed: win.selectDate(Calendar.addDays(win.selected, -1))
        Keys.onRightPressed: win.selectDate(Calendar.addDays(win.selected, 1))
        Keys.onUpPressed: win.selectDate(Calendar.addDays(win.selected, -7))
        Keys.onDownPressed: win.selectDate(Calendar.addDays(win.selected, 7))
        Keys.onReturnPressed: win.viewMode = "day"
        Keys.onEnterPressed: win.viewMode = "day"
        // Focus was invisible: one Tab stop, no ring anywhere.
        Rectangle { anchors.fill: parent; anchors.margins: -4
                    radius: Theme.radiusRow; color: "transparent"
                    border.width: 1; border.color: Theme.focusRing
                    visible: mini.activeFocus; z: 2 }
        Row { width: parent.width
            GlassIconButton { icon: "chevron-left"; label: qsTr("Previous month")
                implicitWidth: 24; implicitHeight: 22
                glyphSize: 13
                anchors.verticalCenter: parent.verticalCenter
                onClicked: win.shiftMonth(-1) }
            Text { width: parent.width - 48; height: 22; elide: Text.ElideRight
                   horizontalAlignment: Text.AlignHCenter
                   verticalAlignment: Text.AlignVCenter
                   text: Calendar.monthLabel(win.year, win.month)
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout; font.weight: Font.DemiBold }
            GlassIconButton { icon: "chevron-right"; label: qsTr("Next month")
                implicitWidth: 24; implicitHeight: 22
                glyphSize: 13
                anchors.verticalCenter: parent.verticalCenter
                onClicked: win.shiftMonth(1) } }
        Grid { columns: 7; spacing: 0; width: parent.width
            Repeater { model: win.rotatedWeekdayInitials
                Text { required property string modelData
                       text: modelData; width: mini.width / 7; height: 16
                       horizontalAlignment: Text.AlignHCenter
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.caption } }
            Repeater { model: Calendar.monthGrid(win.year, win.month, win.firstDayOfWeek)
                Item { id: md; required property var modelData
                    width: mini.width / 7; height: 22
                    Rectangle { anchors.centerIn: parent
                        width: 20; height: 20; radius: 10
                        border.width: win.selected === md.modelData.date
                                      ? 2 : 0
                        border.color: win.calRed
                        color: md.modelData.isToday ? win.calRed
                             : (win.selected === md.modelData.date
                                ? Theme.selection
                                : mdArea.containsMouse ? Theme.hover
                                                       : "transparent")
                        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                        Text { anchors.centerIn: parent; text: md.modelData.day
                               color: md.modelData.isToday ? "white"
                                    : md.modelData.inMonth ? Theme.text
                                    : Theme.muted
                               font.family: Theme.font; font.pixelSize: Theme.subhead
                               font.weight: md.modelData.isToday
                                            ? Font.DemiBold : Font.Normal } }
                    Rectangle { width: 4; height: 4; radius: 2
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom; anchors.bottomMargin: 0
                        color: Theme.muted
                        visible: win.dayEvents(md.modelData.date, win.rev).length > 0
                                 && !md.modelData.isToday }
                    MouseArea { id: mdArea; anchors.fill: parent
                        hoverEnabled: true
                        onClicked: win.selectDate(md.modelData.date)
                        onDoubleClicked: { win.selectDate(md.modelData.date)
                                           win.viewMode = "day" } } } } }
    }
    Item {
        anchors.fill: sidebar; anchors.topMargin: Theme.toolbarHeight
        z: 5; clip: true
        enabled: win.sidebarMode !== "hidden"
        opacity: win.sidebarMode === "hidden" ? 0 : 1
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        // --- Invitations switch state ---
        Flickable { visible: win.sidebarMode === "invitations"
            anchors.top: parent.top; anchors.left: parent.left
            anchors.right: parent.right; anchors.margins: 12
            anchors.bottom: sidebarMini.top; anchors.bottomMargin: 10
            clip: true; contentHeight: invCol.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
        Column { id: invCol; width: parent.width; spacing: 12
            Rectangle { width: parent.width; height: Theme.segmentedH
                radius: Theme.radiusCapsule
                color: Theme.capsule; border.color: Theme.hairline; border.width: 1
                Row { anchors.fill: parent; anchors.margins: 4; spacing: 2
                    Repeater { model: [{label: qsTr("New"), value: "new"},
                                       {label: qsTr("Replied"), value: "replied"}]
                        Rectangle { id: invSeg; required property var modelData
                            width: (parent.width - 2) / 2; height: parent.height; radius: 12
                            border.color: invSeg.activeFocus ? Theme.focusRing
                                                             : "transparent"
                            border.width: invSeg.activeFocus ? 1 : 0
                            objectName: "localFocus"; activeFocusOnTab: true
                            scale: invSegArea.pressed && !Theme.reduceMotion
                                   ? Theme.pressScale : 1
                            Behavior on scale { NumberAnimation {
                                duration: Theme.reduceMotion ? 0 : Theme.pressMs
                                easing.type: Easing.OutCubic } }
                            Keys.onSpacePressed:
                                win.inviteTab = invSeg.modelData.value
                            Keys.onReturnPressed:
                                win.inviteTab = invSeg.modelData.value
                            Keys.onEnterPressed:
                                win.inviteTab = invSeg.modelData.value
                            Accessible.role: Accessible.RadioButton
                            Accessible.name: invSeg.modelData.label
                            Accessible.checked:
                                win.inviteTab === invSeg.modelData.value
                            Accessible.onPressAction:
                                win.inviteTab = invSeg.modelData.value
                            color: win.inviteTab === invSeg.modelData.value
                                   ? (invSeg.modelData.value === "new" ? win.calRed
                                      : (Theme.dark ? Qt.rgba(1,1,1,0.22) : "white"))
                                   : invSegArea.containsMouse ? Theme.hover
                                                              : "transparent"
                            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                            Text { anchors.centerIn: parent; text: invSeg.modelData.label
                                color: win.inviteTab === invSeg.modelData.value
                                       && invSeg.modelData.value === "new" ? "white" : Theme.text
                                font.family: Theme.font; font.pixelSize: Theme.callout
                                font.weight: Font.DemiBold }
                            MouseArea { id: invSegArea; anchors.fill: parent
                                hoverEnabled: true
                                onClicked: { invSeg.forceActiveFocus()
                                    win.inviteTab = invSeg.modelData.value } } } } } }
            // Real invitations: ORGANIZER is someone else and the
            // account identity is an ATTENDEE. RSVP writes PARTSTAT
            // and pushes; offline it stays queued and labelled.
            Flickable { width: parent.width
                        height: Math.max(150, Math.min(360, win.height - 560))
                        clip: true; contentHeight: inviteCol.implicitHeight
                        boundsBehavior: Flickable.DragAndOvershootBounds
                        flickDeceleration: 2200
                        maximumFlickVelocity: 4200
                Column { id: inviteCol; width: parent.width; spacing: 8
                    Repeater { model: Calendar.invitations.filter(function(inv) {
                                   var isNew = !inv.selfPartstat
                                       || inv.selfPartstat === "NEEDS-ACTION"
                                   return win.inviteTab === "new" ? isNew : !isNew })
                        Rectangle { id: invCard; required property var modelData
                            width: inviteCol.width; radius: Theme.radiusMedia
                            height: invCardCol.implicitHeight + 16
                            color: Theme.capsule
                            border.color: Theme.hairline; border.width: 1
                            Column { id: invCardCol; spacing: 3
                                anchors.left: parent.left; anchors.right: parent.right
                                anchors.top: parent.top; anchors.margins: 8
                                Text { width: parent.width; wrapMode: Text.Wrap
                                       textFormat: Text.PlainText
                                       maximumLineCount: 2
                                       elide: Text.ElideRight
                                       lineHeight: Theme.lineHeightBody
                                       text: invCard.modelData.title
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       font.weight: Font.DemiBold }
                                Text { width: parent.width; wrapMode: Text.Wrap
                                       text: win.inviteWhen(invCard.modelData)
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.caption }
                                Text { width: parent.width; wrapMode: Text.Wrap
                                       textFormat: Text.PlainText
                                       maximumLineCount: 2
                                       elide: Text.ElideRight
                                       visible: text.length > 0
                                       text: (invCard.modelData.organizerName
                                              || invCard.modelData.organizer || "")
                                             + (invCard.modelData.location
                                                ? " · " + invCard.modelData.location : "")
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.caption }
                                Text { width: parent.width
                                       elide: Text.ElideRight
                                       text: win.partstatLabel(invCard.modelData)
                                             + (invCard.modelData.dirty
                                                ? qsTr(" · reply not sent yet") : "")
                                             + (invCard.modelData.conflict
                                                ? qsTr(" · conflict") : "")
                                       color: invCard.modelData.selfPartstat === "ACCEPTED"
                                              ? (Theme.dark ? "#30d158" : "#1a7f37") : Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.caption
                                       font.weight: Font.DemiBold }
                                Row { width: parent.width; spacing: 6; topPadding: 4
                                    Repeater { model: [
                                            { label: qsTr("Accept"), value: "accepted" },
                                            { label: qsTr("Maybe"), value: "tentative" },
                                            { label: qsTr("Decline"), value: "declined" } ]
                                        Rectangle { id: rsvpBtn; required property var modelData
                                            width: (invCardCol.width - 12) / 3
                                            height: 28; radius: 14
                                            readonly property bool chosen:
                                                (rsvpBtn.modelData.value === "accepted"
                                                 && invCard.modelData.selfPartstat === "ACCEPTED")
                                                || (rsvpBtn.modelData.value === "tentative"
                                                    && invCard.modelData.selfPartstat === "TENTATIVE")
                                                || (rsvpBtn.modelData.value === "declined"
                                                    && invCard.modelData.selfPartstat === "DECLINED")
                                            color: Calendar.syncing
                                                 ? (rsvpBtn.chosen ? Theme.disabledFill
                                                                   : Theme.disabledCapsule)
                                                 : rsvpBtn.chosen ? Theme.accent
                                                 : (rsvpArea.containsMouse ? Theme.capsuleHover
                                                                           : Theme.capsule)
                                            border.color: rsvpBtn.activeFocus
                                                          ? (rsvpBtn.chosen
                                                             ? Theme.accentInk
                                                             : win.calRedText)
                                                          : Theme.hairline
                                            border.width: rsvpBtn.activeFocus
                                                          ? 1 : 1
                                            objectName: "localFocus"
                                            activeFocusOnTab: !Calendar.syncing
                                            scale: rsvpArea.pressed
                                                   && !Theme.reduceMotion
                                                   ? Theme.pressScale : 1
                                            Behavior on scale { NumberAnimation {
                                                duration: Theme.reduceMotion
                                                          ? 0 : Theme.pressMs
                                                easing.type: Easing.OutCubic } }
                                            Keys.onSpacePressed:
                                                if (!Calendar.syncing)
                                                    Calendar.respondToInvitation(
                                                        invCard.modelData.id,
                                                        rsvpBtn.modelData.value)
                                            Keys.onReturnPressed:
                                                if (!Calendar.syncing)
                                                    Calendar.respondToInvitation(
                                                        invCard.modelData.id,
                                                        rsvpBtn.modelData.value)
                                            Keys.onEnterPressed:
                                                if (!Calendar.syncing)
                                                    Calendar.respondToInvitation(
                                                        invCard.modelData.id,
                                                        rsvpBtn.modelData.value)
                                            Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                                            Text { anchors.centerIn: parent
                                                   width: parent.width - 12
                                                   horizontalAlignment: Text.AlignHCenter
                                                   elide: Text.ElideRight
                                                   text: rsvpBtn.modelData.label
                                                   color: Calendar.syncing
                                                       ? Theme.disabledText
                                                       : rsvpBtn.chosen ? Theme.accentInk : Theme.text
                                                   font.family: Theme.font
                                                   font.pixelSize: Theme.subhead
                                                   font.weight: Font.DemiBold }
                                            MouseArea { id: rsvpArea; anchors.fill: parent
                                                hoverEnabled: true
                                                enabled: !Calendar.syncing
                                                onClicked: {
                                                    rsvpBtn.forceActiveFocus()
                                                    Calendar.respondToInvitation(
                                                        invCard.modelData.id,
                                                        rsvpBtn.modelData.value) } }
                                            Accessible.role: Accessible.RadioButton
                                            Accessible.name: qsTr("%1: %2")
                                                .arg(rsvpBtn.modelData.label)
                                                .arg(invCard.modelData.title)
                                            Accessible.checked: rsvpBtn.chosen
                                            Accessible.onPressAction:
                                                if (!Calendar.syncing)
                                                    Calendar.respondToInvitation(
                                                        invCard.modelData.id,
                                                        rsvpBtn.modelData.value) } } } } } }
                    Item { width: parent.width; height: 150
                        visible: Calendar.invitations.filter(function(inv) {
                            var isNew = !inv.selfPartstat
                                || inv.selfPartstat === "NEEDS-ACTION"
                            return win.inviteTab === "new" ? isNew : !isNew
                        }).length === 0
                        Text { anchors.centerIn: parent
                               text: win.inviteTab === "new"
                                     ? qsTr("No new invitations")
                                     : qsTr("Nothing replied to")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.fontSize }
                        Text { anchors.horizontalCenter: parent.horizontalCenter
                               anchors.top: parent.verticalCenter; anchors.topMargin: 14
                               width: parent.width - 16; wrapMode: Text.Wrap
                               horizontalAlignment: Text.AlignHCenter
                               text: Calendar.accountConfigured
                                     ? qsTr("Invitations from your account appear here after a sync.")
                                     : qsTr("Connect a calendar account to receive invitations.")
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead } } } }
            Text { width: parent.width; wrapMode: Text.Wrap
                   textFormat: Text.PlainText
                   visible: Calendar.syncError.length > 0
                   text: Calendar.syncError; color: win.calRedText
                   font.family: Theme.font; font.pixelSize: Theme.caption }
            Text { width: parent.width; wrapMode: Text.Wrap
                   textFormat: Text.PlainText
                   visible: Calendar.accountConfigured
                   text: Calendar.syncStatus; Accessible.role: Accessible.AlertMessage; Accessible.name: text; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.caption }
            Row { width: parent.width; spacing: 8
                GlassButton { label: Calendar.syncing ? qsTr("Syncing…")
                                                      : qsTr("Sync Now")
                              enabled: Calendar.accountConfigured && !Calendar.syncing
                              onClicked: Calendar.syncNow() }
                GlassButton { label: qsTr("Accounts…")
                              onClicked: win.openAccount() } }
        } }
        // --- Calendars switch state ---
        Flickable { visible: win.sidebarMode === "calendars"
            anchors.top: parent.top; anchors.left: parent.left
            anchors.right: parent.right; anchors.margins: 12
            anchors.bottom: sidebarMini.top; anchors.bottomMargin: 10
            clip: true; contentHeight: calCol.implicitHeight
            boundsBehavior: Flickable.StopAtBounds
        Column { id: calCol; width: parent.width; spacing: 10
            Item { id: onMyVisionHead; width: parent.width; height: 24
                objectName: "localFocus"; activeFocusOnTab: true
                Keys.onSpacePressed: win.onMyMacOpen = !win.onMyMacOpen
                Keys.onReturnPressed: win.onMyMacOpen = !win.onMyMacOpen
                Keys.onEnterPressed: win.onMyMacOpen = !win.onMyMacOpen
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("On My Vision")
                Accessible.description: win.onMyMacOpen
                    ? qsTr("Expanded") : qsTr("Collapsed")
                Accessible.onPressAction: win.onMyMacOpen = !win.onMyMacOpen
                Rectangle { anchors.fill: parent; radius: Theme.radiusRow
                            color: onMyVisionArea.containsMouse
                                   ? Theme.hover : "transparent"
                            border.color: onMyVisionHead.activeFocus
                                          ? Theme.focusRing : "transparent"
                            border.width: onMyVisionHead.activeFocus ? 1 : 0
                            Behavior on color { ColorAnimation {
                                duration: Theme.hoverMs } } }
                SectionLabel { text: qsTr("On My Vision"); heading: false
                       leftPadding: 8; bottomPadding: 0; y: 4
                       width: parent.width - 30
                       Accessible.ignored: true }
                GlassIcon { name: "chevron-down"; width: 12; height: 12
                    anchors.right: parent.right; anchors.rightMargin: 8
                    color: Theme.muted; y: 6
                    rotation: win.onMyMacOpen ? 0 : -90
                    Behavior on rotation { NumberAnimation {
                        duration: Theme.sidebarAnimMs; easing.type: Easing.OutCubic } } }
                MouseArea { id: onMyVisionArea; anchors.fill: parent
                    hoverEnabled: true
                    onClicked: { onMyVisionHead.forceActiveFocus()
                                 win.onMyMacOpen = !win.onMyMacOpen } } }
            Column { width: parent.width; spacing: 2; clip: true
                     height: win.onMyMacOpen ? implicitHeight : 0
                     opacity: win.onMyMacOpen ? 1 : 0
                     Behavior on height { NumberAnimation {
                         duration: Theme.sidebarAnimMs
                         easing.type: Easing.OutCubic } }
                     Behavior on opacity { NumberAnimation {
                         duration: Theme.sidebarFadeMs } }
                CheckRow { label: qsTr("Calendar"); checkColor: "#0a84ff"
                           labelColor: win.calRedText; selected: true
                           checked: win.showCalendar
                           onToggled: win.showCalendar = !win.showCalendar }
            }
            Column { width: parent.width; spacing: 2
                SectionLabel { text: qsTr("Other"); leftPadding: 8
                               bottomPadding: 4 }
                CheckRow { label: qsTr("Scheduled Reminders")
                           checkColor: "#0a84ff"; checked: win.showReminders
                           onToggled: win.showReminders = !win.showReminders }
            }
            // CalDAV account: only once configured (no invented
            // Account/Add Account block; setup via Ctrl+,).
            Column { width: parent.width; spacing: 2
                     visible: Calendar.accountConfigured
                SectionLabel { text: Calendar.accountConfigured
                                     ? qsTr("CalDAV Account")
                                     : qsTr("Account")
                               leftPadding: 8; bottomPadding: 4 }
                Repeater { model: Calendar.remoteCalendars
                    Rectangle { id: remoteCal; required property var modelData
                        width: parent.width; height: 28; radius: Theme.radiusRow
                        color: remoteCalArea.containsMouse ? Theme.hover
                                                           : "transparent"
                        border.color: remoteCal.activeFocus ? Theme.focusRing
                                                            : "transparent"
                        border.width: remoteCal.activeFocus ? 1 : 0
                        objectName: "localFocus"; activeFocusOnTab: true
                        Keys.onSpacePressed: Calendar.setDefaultCalendar(
                                                 remoteCal.modelData.href)
                        Keys.onReturnPressed: Calendar.setDefaultCalendar(
                                                  remoteCal.modelData.href)
                        Keys.onEnterPressed: Calendar.setDefaultCalendar(
                                                  remoteCal.modelData.href)
                        Rectangle { width: 12; height: 12; radius: 6
                            anchors.left: parent.left; anchors.leftMargin: 10
                            anchors.verticalCenter: parent.verticalCenter
                            color: remoteCal.modelData.color
                                   ? remoteCal.modelData.color : "#0a84ff"
                            border.color: Theme.hairline; border.width: 1 }
                        Text { anchors.left: parent.left; anchors.leftMargin: 30
                               textFormat: Text.PlainText
                               anchors.right: parent.right; anchors.rightMargin: 24
                               anchors.verticalCenter: parent.verticalCenter
                               text: remoteCal.modelData.name
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               elide: Text.ElideRight }
                        GlassIcon { name: "check"; width: 12; height: 12
                            anchors.right: parent.right; anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            color: win.calRedText
                            visible: Calendar.defaultCalendarHref
                                     === remoteCal.modelData.href }
                        MouseArea { id: remoteCalArea; anchors.fill: parent
                            hoverEnabled: true
                            onClicked: { remoteCal.forceActiveFocus()
                                Calendar.setDefaultCalendar(
                                    remoteCal.modelData.href) } }
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: remoteCal.modelData.name
                        Accessible.description: qsTr("Make default calendar")
                        Accessible.checked: Calendar.defaultCalendarHref
                                             === remoteCal.modelData.href
                        Accessible.onPressAction:
                            Calendar.setDefaultCalendar(
                                remoteCal.modelData.href) } }
                Text { width: parent.width - 16; x: 8; topPadding: 4
                       textFormat: Text.PlainText
                       wrapMode: Text.Wrap
                       visible: Calendar.accountConfigured
                       text: Calendar.syncStatus
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.caption }
                Text { width: parent.width - 16; x: 8; topPadding: 2
                       textFormat: Text.PlainText
                       wrapMode: Text.Wrap
                       visible: Calendar.syncError.length > 0
                       text: Calendar.syncError; color: win.calRedText
                       font.family: Theme.font; font.pixelSize: Theme.caption }
                Row { leftPadding: 8; topPadding: 6; spacing: 8
                    GlassButton { visible: Calendar.accountConfigured
                                  label: Calendar.syncing ? qsTr("Syncing…")
                                                          : qsTr("Sync Now")
                                  enabled: !Calendar.syncing
                                  onClicked: Calendar.syncNow() }
                    GlassButton { label: Calendar.accountConfigured
                                         ? qsTr("Accounts…")
                                         : qsTr("Add Account…")
                                  onClicked: win.openAccount() } } }
        } }
        // Mini-month pinned to the sidebar bottom in both switch states.
        Column { id: sidebarMini; visible: win.sidebarMode !== "hidden"
            anchors.bottom: parent.bottom; anchors.left: parent.left
            anchors.right: parent.right; anchors.margins: 12; spacing: 10
            Rectangle { width: parent.width; height: 1; color: Theme.separator }
            MiniMonth { anchors.horizontalCenter: parent.horizontalCenter } }
    }

        // Main view
        Item {
            id: mainPane
            anchors.top: toolbar.bottom; anchors.bottom: parent.bottom
            anchors.bottomMargin: 8
            anchors.left: sidebar.right
            anchors.leftMargin: win.sidebarMode === "hidden" ? 0 : 8
            Behavior on anchors.leftMargin { NumberAnimation {
                duration: Theme.springMs; easing.type: Easing.OutCubic } }
            anchors.right: agenda.left
            anchors.rightMargin: agenda.width > 4 ? 8 : 4
            Column { anchors.fill: parent; anchors.leftMargin: 12
                     anchors.rightMargin: 4; anchors.topMargin: 8; spacing: 12
                Row { width: parent.width; spacing: 12
                    Row { id: titleRow; spacing: 7
                        width: Math.max(120, parent.width - navRow.width - 36)
                        Text { text: win.titleBold(); color: Theme.text
                               width: Math.min(implicitWidth,
                                               titleRow.width * 0.62)
                               elide: Text.ElideRight
                               font.family: Theme.font
                               font.pixelSize: Theme.largeTitle
                               font.weight: Font.Bold }
                        Text { visible: win.titleLight().length > 0
                               text: win.titleLight(); color: Theme.muted
                               width: Math.min(implicitWidth,
                                               titleRow.width * 0.36)
                               elide: Text.ElideRight
                               font.family: Theme.font
                               font.pixelSize: Theme.largeTitle
                               font.weight: Font.Light } }
                    Item { width: Math.max(10, parent.width - titleRow.width
                                           - navRow.width - 24); height: 1 }
                    // One capsule: < Today > (macOS grammar),
                    // not three separate glass groups.
                    GlassGroup { id: navRow
                            GlassIconButton { icon: "chevron-left"; label: qsTr("Previous")
                                onClicked: win.shiftPeriod(-1) }
                            Rectangle { id: todayBtn
                                width: todayText.implicitWidth + 22
                                height: Theme.iconButtonH; radius: Theme.radiusCard
                                color: todayArea.containsMouse ? Theme.hover : "transparent"
                                border.color: todayBtn.activeFocus
                                              ? Theme.focusRing : "transparent"
                                border.width: todayBtn.activeFocus ? 1 : 0
                                objectName: "localFocus"; activeFocusOnTab: true
                                scale: todayArea.pressed && !Theme.reduceMotion
                                       ? Theme.pressScale : 1
                                Behavior on scale { NumberAnimation {
                                    duration: Theme.reduceMotion
                                              ? 0 : Theme.pressMs
                                    easing.type: Easing.OutCubic } }
                                Keys.onSpacePressed: win.goToday()
                                Keys.onReturnPressed: win.goToday()
                                Keys.onEnterPressed: win.goToday()
                                Text { id: todayText; anchors.centerIn: parent
                                    text: qsTr("Today"); color: Theme.text
                                    font.family: Theme.font; font.pixelSize: Theme.callout
                                    font.weight: Font.DemiBold }
                                MouseArea { id: todayArea; anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: { todayBtn.forceActiveFocus()
                                                 win.goToday() } }
                                Accessible.role: Accessible.Button
                                Accessible.name: qsTr("Today")
                                Accessible.onPressAction: win.goToday() }
                            GlassIconButton { icon: "chevron-right"; label: qsTr("Next")
                                onClicked: win.shiftPeriod(1) } } }
                Text { visible: win.viewMode === "day"; width: parent.width
                       elide: Text.ElideRight
                       text: Calendar.dateLabel(win.selected, "dddd")
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: Theme.title3 }
                Grid { visible: win.viewMode === "year"; columns: 4
                       opacity: visible ? 1 : 0
                       Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
                       width: parent.width; height: parent.height - 90
                       columnSpacing: 18; rowSpacing: 14
                    Repeater { model: 12
                        Column { id: ym; required property int index
                            width: (parent.width - 54) / 4; spacing: 4
                            Text { text: Calendar.monthLabel(win.year, ym.index + 1).split(" ")[0]
                                   color: win.calRedText; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize; font.weight: Font.DemiBold }
                            Grid { columns: 7; spacing: 0
                                Repeater { model: Calendar.monthGrid(win.year, ym.index + 1, win.firstDayOfWeek)
                                    Item { id: yd; required property var modelData
                                        width: ym.width / 7; height: 17
                                        // Was mouse-only. One Tab stop
                                        // (the selected day, MiniMonth
                                        // grammar); arrows move the
                                        // selection, Space/Return/
                                        // keypad-Enter opens its month.
                                        activeFocusOnTab:
                                            win.selected === yd.modelData.date
                                        Keys.onLeftPressed: win.selectDate(
                                            Calendar.addDays(win.selected, -1))
                                        Keys.onRightPressed: win.selectDate(
                                            Calendar.addDays(win.selected, 1))
                                        Keys.onUpPressed: win.selectDate(
                                            Calendar.addDays(win.selected, -7))
                                        Keys.onDownPressed: win.selectDate(
                                            Calendar.addDays(win.selected, 7))
                                        Keys.onSpacePressed: yd.openMonth()
                                        Keys.onReturnPressed: yd.openMonth()
                                        Keys.onEnterPressed: yd.openMonth()
                                        function openMonth() {
                                            win.selectDate(yd.modelData.date)
                                            win.viewMode = "month" }
                                        Accessible.role: Accessible.Button
                                        Accessible.name: Calendar.dateLabel(
                                            yd.modelData.date, "dddd d MMMM yyyy")
                                        Accessible.description: qsTr(
                                            "Arrow keys move the selected day. Press to open its month.")
                                        Accessible.focusable: yd.activeFocusOnTab
                                        Accessible.onPressAction: yd.openMonth()
                                        Rectangle { anchors.centerIn: parent
                                            width: 16; height: 16; radius: 8
                                            color: "transparent"; z: 2
                                            border.width: 1
                                            border.color: Theme.focusRing
                                            visible: yd.activeFocus }
                                        Rectangle { anchors.centerIn: parent; width: 16; height: 16; radius: 8
                                            visible: yd.modelData.isToday
                                                     || ydArea.containsMouse
                                            color: yd.modelData.isToday ? win.calRed
                                                   : Theme.hover }
                                        Text { anchors.centerIn: parent; text: yd.modelData.day
                                               color: yd.modelData.isToday ? "white"
                                                    : yd.modelData.inMonth ? Theme.text : Theme.muted
                                               font.family: Theme.font; font.pixelSize: Theme.caption }
                                        MouseArea { id: ydArea; anchors.fill: parent
                                            hoverEnabled: true
                                            onClicked: yd.openMonth() } } } } } } }
                // ---- Month ----
                Column { visible: win.viewMode === "month"
                         opacity: visible ? 1 : 0
                         Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
                         width: parent.width
                         height: parent.height - 48; spacing: 0
                    Row { width: parent.width; height: 24
                        Repeater { model: win.rotatedWeekdayNames
                            Text { required property string modelData
                                   text: modelData
                                   width: (mainPane.width - 16) / 7
                                   horizontalAlignment: Text.AlignRight; rightPadding: 9
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.subhead
                                   font.weight: Font.DemiBold } } }
                    Grid { id: monthGrid; columns: 7; spacing: 0
                           width: parent.width; height: parent.height - 24
                        property real cellW: width / 7
                        property real cellH: height / 6
                        Repeater { model: Calendar.monthGrid(win.year, win.month, win.firstDayOfWeek)
                            Rectangle { id: cell; required property var modelData
                                required property int index
                                width: monthGrid.cellW; height: monthGrid.cellH
                                color: cellArea.containsMouse ? Theme.hover
                                                              : "transparent"
                                Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                                Rectangle { anchors.top: parent.top; width: parent.width
                                            height: 1; color: Theme.separator }
                                Rectangle { anchors.left: parent.left; width: 1
                                            height: parent.height; color: Theme.separator }
                                // Outer edges: every cell drew its
                                // top+left line, so the grid had no
                                // right or bottom border.
                                Rectangle { anchors.right: parent.right; width: 1
                                            height: parent.height; color: Theme.separator
                                            visible: cell.index % 7 === 6 }
                                Rectangle { anchors.bottom: parent.bottom
                                            width: parent.width; height: 1
                                            color: Theme.separator
                                            visible: cell.index >= 35 }
                                Rectangle { anchors.right: parent.right; anchors.rightMargin: 3
                                    anchors.top: parent.top; anchors.topMargin: 4
                                    width: Math.max(24, dateNum.implicitWidth + 12)
                                    height: 24; radius: 12
                                    visible: cell.modelData.isToday
                                    color: win.calRed }
                                Rectangle { anchors.right: parent.right; anchors.rightMargin: 3
                                    anchors.top: parent.top; anchors.topMargin: 4
                                    width: Math.max(24, dateNum.implicitWidth + 12)
                                    height: 24; radius: 12; color: "transparent"
                                    visible: win.selected === cell.modelData.date
                                             && !cell.modelData.isToday
                                    border.color: Theme.hairline; border.width: 1 }
                                Text { id: dateNum
                                    anchors.top: parent.top; anchors.right: parent.right
                                    anchors.topMargin: 7; anchors.rightMargin: 9
                                    text: cell.modelData.day === 1
                                          ? "1 " + Calendar.dateLabel(
                                                cell.modelData.date, "MMM")
                                          : cell.modelData.day
                                    color: cell.modelData.isToday ? "white"
                                         : !cell.modelData.inMonth
                                           || cell.modelData.weekday >= 6
                                           ? Theme.muted : Theme.text
                                    font.family: Theme.font; font.pixelSize: Theme.fontSize
                                    font.weight: cell.modelData.isToday
                                                 || win.selected === cell.modelData.date
                                                 ? Font.DemiBold : Font.Normal }
                                Column { anchors.top: parent.top; anchors.topMargin: 34
                                         anchors.left: parent.left; anchors.leftMargin: 5
                                         anchors.right: parent.right; anchors.rightMargin: 5
                                         spacing: 3; clip: true
                                         height: parent.height - 38
                                    Repeater { model: win.dayEvents(cell.modelData.date, win.rev).slice(0, win.monthPillsShown(win.dayEvents(cell.modelData.date, win.rev).length, monthGrid.cellH))
                                        Rectangle { id: pill; required property var modelData
                                            width: parent.width; height: 19; radius: Theme.radiusChip
                                            objectName: "eventFocus"
                                            activeFocusOnTab:
                                                win.selected === cell.modelData.date
                                            border.width: pill.activeFocus ? 1 : 1
                                            border.color: pill.activeFocus
                                                ? Theme.focusRing
                                                : pillArea.containsMouse
                                                  ? Theme.hairline : "transparent"
                                            Keys.onSpacePressed: pill.activate()
                                            Keys.onReturnPressed: pill.activate()
                                            Keys.onEnterPressed: pill.activate()
                                            Keys.onDeletePressed: { win.openEdit(pill.modelData); win.askDelete() }
                                            Keys.onUpPressed:
                                                win.focusEventSibling(pill, -1)
                                            Keys.onDownPressed:
                                                win.focusEventSibling(pill, 1)
                                            function activate() {
                                                win.selectDate(cell.modelData.date)
                                                win.openEdit(pill.modelData) }
                                            Accessible.role: Accessible.Button
                                            Accessible.name: pill.modelData.title
                                            Accessible.selected: win.selectedEventKey === win.eventKey(pill.modelData)
                                            Accessible.description: win.eventDescription(pill.modelData, cell.modelData.date)
                                            Accessible.focusable:
                                                pill.activeFocusOnTab
                                            Accessible.onPressAction:
                                                pill.activate()
                                            color: Qt.rgba(
                                                Qt.color(win.colorFor(pill.modelData.color)).r,
                                                Qt.color(win.colorFor(pill.modelData.color)).g,
                                                Qt.color(win.colorFor(pill.modelData.color)).b,
                                                Theme.dark ? 0.82 : 0.88)
                                            Rectangle { width: 3; height: parent.height - 6
                                                radius: 1.5; x: 3
                                                anchors.verticalCenter: parent.verticalCenter
                                                color: win.colorFor(pill.modelData.color) }
                                            GlassIcon { visible: !!pill.modelData.rrule
                                                   name: "repeat"
                                                   width: 10; height: 10
                                                   anchors.left: parent.left
                                                   anchors.leftMargin: 8
                                                   anchors.verticalCenter: parent.verticalCenter
                                                   color: win.pillTextColor(pill.modelData.color) }
                                            Text { anchors.left: parent.left
                                                   textFormat: Text.PlainText
                                                   anchors.leftMargin: pill.modelData.rrule ? 21 : 9
                                                   anchors.right: parent.right
                                                   anchors.rightMargin: 4
                                                   anchors.verticalCenter: parent.verticalCenter
                                                   text: (pill.modelData.isMultiDay
                                                            && !pill.modelData.isSpanStart
                                                          ? "… "
                                                          : pill.modelData.time
                                                          ? win.compactTime(pill.modelData.time) + " " : "")
                                                         + pill.modelData.title
                                                   color: win.pillTextColor(pill.modelData.color); font.family: Theme.font
                                                   font.weight: Font.DemiBold
                                                   font.pixelSize: Theme.subhead
                                                   elide: Text.ElideRight }
                                            GlassTooltip { text: pill.modelData.title; shown: pillArea.containsMouse; above: false }
                                            MouseArea { id: pillArea; anchors.fill: parent
                                                hoverEnabled: true
                                                acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                                                onClicked: mouse => {
                                                    pill.forceActiveFocus()
                                                    if (mouse.button === Qt.RightButton)
                                                        win.openEventMenu(pill.modelData, pill, mouse.x, mouse.y)
                                                    else if (mouse.button === Qt.MiddleButton) pill.activate()
                                                    else win.selectEvent(pill.modelData, cell.modelData.date) }
                                                onDoubleClicked: pill.activate() } } }
                                    Text { id: moreText
                                           visible: win.dayEvents(cell.modelData.date, win.rev).length
                                                    > win.monthPillsShown(win.dayEvents(cell.modelData.date, win.rev).length, monthGrid.cellH)
                                           text: qsTr("+%1 more").arg(
                                               win.dayEvents(cell.modelData.date, win.rev).length
                                               - win.monthPillsShown(win.dayEvents(cell.modelData.date, win.rev).length, monthGrid.cellH))
                                           // Overflow was inert text:
                                           // hidden events had no route
                                           // from the cell. Same Tab
                                           // grammar as the pills (only
                                           // the selected day's cell);
                                           // activating opens Day, whose
                                           // agenda lists every event.
                                           objectName: "eventFocus"
                                           activeFocusOnTab: moreText.visible
                                               && win.selected
                                                  === cell.modelData.date
                                           font.underline: moreText.activeFocus
                                               || moreArea.containsMouse
                                           color: moreText.activeFocus
                                               ? win.calRedText : Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: Theme.subhead
                                           Keys.onSpacePressed: moreText.openDay()
                                           Keys.onReturnPressed: moreText.openDay()
                                           Keys.onEnterPressed: moreText.openDay()
                                           Keys.onUpPressed:
                                               win.focusEventSibling(moreText, -1)
                                           function openDay() {
                                               win.selectDate(cell.modelData.date)
                                               win.viewMode = "day" }
                                           Accessible.role: Accessible.Button
                                           Accessible.name: qsTr(
                                               "%1 more events on %2")
                                               .arg(win.dayEvents(cell.modelData.date, win.rev).length
                                                    - win.monthPillsShown(win.dayEvents(cell.modelData.date, win.rev).length, monthGrid.cellH))
                                               .arg(Calendar.dateLabel(
                                                   cell.modelData.date,
                                                   "dddd d MMMM"))
                                           Accessible.description: qsTr(
                                               "Press to open this day and see every event.")
                                           Accessible.focusable:
                                               moreText.activeFocusOnTab
                                           Accessible.onPressAction:
                                               moreText.openDay()
                                           MouseArea { id: moreArea
                                               anchors.fill: parent
                                               anchors.margins: -3
                                               hoverEnabled: true
                                               onClicked: moreText.openDay() } } }
                                MouseArea { id: cellArea; anchors.fill: parent; z: -1
                                    hoverEnabled: true
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    onClicked: mouse => {
                                        if (mouse.button === Qt.RightButton) {
                                            win.ctxDate = cell.modelData.date; win.ctxTime = ""
                                            var pt2 = cell.mapToItem(win.contentItem, mouse.x, mouse.y)
                                            win.ctxX = pt2.x; win.ctxY = pt2.y; win.ctxOpen = true
                                        } else win.selectDate(cell.modelData.date) }
                                    onDoubleClicked: win.openNew(cell.modelData.date, "") } } }
                    }
                }

                // ---- Week / Day timelines ----
                Column { id: timeline; visible: win.viewMode === "week" || win.viewMode === "day"
                         opacity: visible ? 1 : 0
                         Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
                         width: parent.width; height: parent.height - 48
                         spacing: 0
                    property var dates: win.timelineDates()
                    property real gutter: 52
                    property real colW: (width - gutter) / dates.length
                    property real hourH: 46
                    // day headers
                    Row { width: parent.width; height: win.viewMode === "day" ? 0 : 44; visible: win.viewMode !== "day"
                        Item { width: timeline.gutter; height: parent.height }
                        Repeater { model: win.timelineHeaders()
                            Item { id: dh; required property var modelData
                                width: timeline.colW; height: 44
                                // Double-click-to-day was mouse-only.
                                // Selected day is the one Tab stop;
                                // Left/Right move within the week,
                                // Space/Return/keypad-Enter opens
                                // the day (the double-click action).
                                activeFocusOnTab:
                                    win.selected === dh.modelData.date
                                Keys.onLeftPressed: win.selectDate(
                                    Calendar.addDays(win.selected, -1))
                                Keys.onRightPressed: win.selectDate(
                                    Calendar.addDays(win.selected, 1))
                                Keys.onSpacePressed: dh.openDay()
                                Keys.onReturnPressed: dh.openDay()
                                Keys.onEnterPressed: dh.openDay()
                                function openDay() {
                                    win.selectDate(dh.modelData.date)
                                    win.viewMode = "day" }
                                Accessible.role: Accessible.Button
                                Accessible.name: Calendar.dateLabel(
                                    dh.modelData.date, "dddd d MMMM")
                                Accessible.description: qsTr(
                                    "Press to open this day.")
                                Accessible.focusable: dh.activeFocusOnTab
                                Accessible.onPressAction: dh.openDay()
                                Rectangle { anchors.fill: parent
                                    anchors.margins: 2; radius: Theme.radiusRow
                                    color: "transparent"; z: 2
                                    border.width: 1
                                    border.color: Theme.focusRing
                                    visible: dh.activeFocus }
                                Column { anchors.centerIn: parent; spacing: 1
                                    Text { anchors.horizontalCenter: parent.horizontalCenter
                                           width: Math.min(implicitWidth,
                                                           timeline.colW - 4)
                                           elide: Text.ElideRight
                                           horizontalAlignment: Text.AlignHCenter
                                           text: dh.modelData.weekdayName
                                           color: Theme.muted; font.family: Theme.font
                                           font.pixelSize: Theme.subhead
                                           font.weight: Font.DemiBold }
                                    Rectangle { anchors.horizontalCenter: parent.horizontalCenter
                                        width: 28; height: 28; radius: 14
                                        color: dh.modelData.isToday ? win.calRed
                                             : (win.selected === dh.modelData.date
                                                ? Theme.selection
                                                : dhArea.containsMouse ? Theme.hover
                                                                       : "transparent")
                                        Text { anchors.centerIn: parent
                                               text: dh.modelData.day
                                               color: dh.modelData.isToday ? "white" : Theme.text
                                               font.family: Theme.font
                                               font.pixelSize: Theme.title3
                                               font.weight: dh.modelData.isToday
                                                            ? Font.DemiBold : Font.Normal } } }
                                MouseArea { id: dhArea; anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: win.selectDate(dh.modelData.date)
                                    onDoubleClicked: dh.openDay() } } } }
                    // all-day strip (grows to 3 rows, then clips)
                    Row { id: allDayRow; width: parent.width
                        height: Math.max(30, Math.min(3, Math.max.apply(null,
                            timeline.dates.map(function(d) {
                                return win.dayEvents(d, win.rev).filter(
                                    function(e) { return !e.time
                                                       || e.isMultiDay }).length
                            }).concat([1]))) * 22 + 8)
                        Behavior on height { NumberAnimation {
                            duration: Theme.springMs; easing.type: Easing.OutCubic } }
                        Text { width: timeline.gutter; height: parent.height
                               text: qsTr("all-day"); color: Theme.muted
                               font.family: Theme.font; font.pixelSize: Theme.caption
                               horizontalAlignment: Text.AlignRight
                               verticalAlignment: Text.AlignVCenter
                               rightPadding: 8 }
                        Repeater { model: timeline.dates
                            Item { id: ad; required property string modelData
                                width: timeline.colW; height: allDayRow.height; clip: true
                                Column { anchors.fill: parent; anchors.margins: 2; spacing: 2
                                    Repeater { model: win.dayEvents(ad.modelData, win.rev)
                                                       .filter(function(e) { return !e.time
                                                                                 || e.isMultiDay })
                                        Rectangle { id: adPill; required property var modelData
                                            required property int index
                                            width: parent.width - 4; height: 20; radius: 5
                                            objectName: "eventFocus"
                                            // Rows past the third are
                                            // clipped by the strip; they
                                            // must not be invisible Tab
                                            // stops (the +n chip is
                                            // their route, via Day).
                                            activeFocusOnTab:
                                                win.selected === ad.modelData
                                                && adPill.index < 3
                                            border.width: adPill.activeFocus ? 1 : 1
                                            border.color: adPill.activeFocus
                                                ? Theme.focusRing
                                                : adArea.containsMouse
                                                  ? Theme.hairline : "transparent"
                                            Keys.onSpacePressed:
                                                win.openEdit(adPill.modelData)
                                            Keys.onReturnPressed:
                                                win.openEdit(adPill.modelData)
                                            Keys.onEnterPressed:
                                                win.openEdit(adPill.modelData)
                                            Keys.onUpPressed:
                                                win.focusEventSibling(adPill, -1)
                                            Keys.onDownPressed:
                                                win.focusEventSibling(adPill, 1)
                                            Accessible.role: Accessible.Button
                                            Accessible.name: adPill.modelData.title
                                            Accessible.selected: win.selectedEventKey === win.eventKey(adPill.modelData)
                                            Accessible.description: win.eventDescription(adPill.modelData, ad.modelData)
                                            Accessible.focusable:
                                                adPill.activeFocusOnTab
                                            Accessible.onPressAction:
                                                win.openEdit(adPill.modelData)
                                            color: Qt.rgba(
                                                Qt.color(win.colorFor(adPill.modelData.color)).r,
                                                Qt.color(win.colorFor(adPill.modelData.color)).g,
                                                Qt.color(win.colorFor(adPill.modelData.color)).b,
                                                Theme.dark ? 0.38 : 0.16)
                                            Text { anchors.fill: parent; anchors.leftMargin: 7
                                                   textFormat: Text.PlainText
                                                   verticalAlignment: Text.AlignVCenter
                                                   text: (adPill.modelData.isMultiDay
                                                          && !adPill.modelData.isSpanStart
                                                        ? "… " : "")
                                                         + (adPill.modelData.time
                                                            && adPill.modelData.isSpanStart
                                                          ? win.compactTime(adPill.modelData.time) + " " : "")
                                                         + adPill.modelData.title
                                                         + (adPill.modelData.isMultiDay
                                                            && adPill.modelData.isSpanEnd
                                                            && adPill.modelData.endTime
                                                          ? " –" + win.compactTime(adPill.modelData.endTime) : "")
                                                   color: Theme.text; font.family: Theme.font
                                                   font.pixelSize: Theme.subhead; elide: Text.ElideRight }
                                            GlassTooltip { text: adPill.modelData.title; shown: adArea.containsMouse; above: false }
                                            Keys.onDeletePressed: { win.openEdit(adPill.modelData); win.askDelete() }
                                            MouseArea { id: adArea; anchors.fill: parent
                                                hoverEnabled: true
                                                acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                                                onClicked: mouse => {
                                                    adPill.forceActiveFocus()
                                                    if (mouse.button === Qt.RightButton)
                                                        win.openEventMenu(adPill.modelData, adPill, mouse.x, mouse.y)
                                                    else if (mouse.button === Qt.MiddleButton) win.openEdit(adPill.modelData)
                                                    else win.selectEvent(adPill.modelData, ad.modelData) }
                                                onDoubleClicked: win.openEdit(adPill.modelData) } } } }
                                Rectangle { anchors.left: parent.left; width: 1
                                            height: parent.height; color: Theme.hairline }
                                // Overflow count on its own capsule:
                                // bare text collided with the last pill.
                                Rectangle { id: adMoreChip
                                       anchors.right: parent.right
                                       anchors.rightMargin: 4
                                       anchors.bottom: parent.bottom
                                       anchors.bottomMargin: 2
                                       width: adMore.implicitWidth + 10
                                       height: 15; radius: 7.5
                                       color: Theme.capsule
                                       // Clipped all-day events had
                                       // no route out of the strip:
                                       // the count is now a control
                                       // (selected day's Tab stop,
                                       // pill grammar) opening Day,
                                       // whose agenda lists them all.
                                       objectName: "eventFocus"
                                       activeFocusOnTab: adMoreChip.visible
                                           && win.selected === ad.modelData
                                       border.color: adMoreChip.activeFocus
                                           ? Theme.focusRing : Theme.hairline
                                       border.width: adMoreChip.activeFocus
                                           ? 1 : 1
                                       Keys.onSpacePressed: adMoreChip.openDay()
                                       Keys.onReturnPressed: adMoreChip.openDay()
                                       Keys.onEnterPressed: adMoreChip.openDay()
                                       function openDay() {
                                           win.selectDate(ad.modelData)
                                           win.viewMode = "day" }
                                       Accessible.role: Accessible.Button
                                       Accessible.name: qsTr(
                                           "%1 more all-day events on %2")
                                           .arg(win.dayEvents(ad.modelData, win.rev)
                                               .filter(function(e) { return !e.time
                                                   || e.isMultiDay }).length - 3)
                                           .arg(Calendar.dateLabel(
                                               ad.modelData, "dddd d MMMM"))
                                       Accessible.description: qsTr(
                                           "Press to open this day and see every event.")
                                       Accessible.focusable:
                                           adMoreChip.activeFocusOnTab
                                       Accessible.onPressAction:
                                           adMoreChip.openDay()
                                       MouseArea { anchors.fill: parent
                                           anchors.margins: -3
                                           hoverEnabled: true
                                           onClicked: adMoreChip.openDay() }
                                       visible: win.dayEvents(ad.modelData, win.rev)
                                           .filter(function(e) { return !e.time
                                               || e.isMultiDay }).length > 3
                                    Text { id: adMore; anchors.centerIn: parent
                                       text: qsTr("+%1").arg(
                                           win.dayEvents(ad.modelData, win.rev)
                                           .filter(function(e) { return !e.time
                                               || e.isMultiDay }).length - 3)
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.caption
                                       font.weight: Font.DemiBold } } } } }
                    Rectangle { width: parent.width; height: 1; color: Theme.separator }
                    Flickable { id: tlScroll; width: parent.width
                                height: parent.height
                                        - (win.viewMode === "day" ? 0 : 44)
                                        - allDayRow.height - 1; clip: true
                                contentHeight: 24 * timeline.hourH
                                boundsBehavior: Flickable.StopAtBounds
                                flickDeceleration: 2200
                                maximumFlickVelocity: 4200
                                Component.onCompleted: contentY = Math.max(0,
                                    (win.minutes(Calendar.nowTime()) - 120)
                                    / 60 * timeline.hourH)
                        Item { width: tlScroll.width; height: 24 * timeline.hourH
                            Repeater { model: 24
                                Item { id: hourRow; required property int index
                                    y: hourRow.index * timeline.hourH
                                    width: parent.width; height: timeline.hourH
                                    Text { width: timeline.gutter - 8
                                           anchors.top: parent.top; anchors.topMargin: -7
                                           horizontalAlignment: Text.AlignRight
                                           text: win.hourLabel(hourRow.index)
                                           color: Theme.muted; font.family: Theme.font
                                           font.pixelSize: Theme.caption }
                                    Rectangle { x: timeline.gutter
                                                width: parent.width - timeline.gutter
                                                height: 1; color: Theme.hairline
                                                opacity: 0.55 } } }
                            Repeater { model: timeline.dates
                                Item { id: col; required property string modelData
                                       required property int index
                                    x: timeline.gutter + index * timeline.colW
                                    width: timeline.colW; height: parent.height
                                    Rectangle { width: 1; height: parent.height
                                                color: Theme.hairline; opacity: 0.7 }
                                    Rectangle { anchors.fill: parent
                                        visible: col.modelData === Calendar.today
                                        color: Theme.dark ? Qt.rgba(1,1,1,0.03)
                                                          : Qt.rgba(0,0,0,0.03) }
                                    MouseArea { anchors.fill: parent
                                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                                        onClicked: mouse => {
                                            if (mouse.button === Qt.RightButton) {
                                                var h2 = Math.floor(mouse.y / timeline.hourH)
                                                win.ctxDate = col.modelData
                                                win.ctxTime = (h2 < 10 ? "0" : "") + h2 + ":00"
                                                var pt = col.mapToItem(win.contentItem, mouse.x, mouse.y)
                                                win.ctxX = pt.x; win.ctxY = pt.y
                                                win.ctxOpen = true
                                            } else win.selectDate(col.modelData) }
                                        onDoubleClicked: mouse => {
                                            var h = Math.floor(mouse.y / timeline.hourH)
                                            win.openNew(col.modelData,
                                                (h < 10 ? "0" : "") + h + ":00") } } } }
                            Repeater { model: win.timedBlocks(timeline.dates, win.rev)
                                Rectangle { id: blk; required property var modelData
                                    x: timeline.gutter + blk.modelData.col * timeline.colW
                                       + 3 + blk.modelData.lane
                                             * (timeline.colW - 6) / blk.modelData.lanes
                                    width: (timeline.colW - 6) / blk.modelData.lanes - 2
                                    y: blk.modelData.start / 60 * timeline.hourH + 1
                                    height: Math.max(22, (blk.modelData.end
                                             - blk.modelData.start) / 60 * timeline.hourH - 2)
                                    radius: 7
                                    readonly property bool isReminder: blk.modelData.ev.notes.indexOf("[Reminder]") === 0
                                    // Mac event grammar: pale tint
                                    // fill + solid colour bar, ink
                                    // text (was 0.86-alpha neon slab
                                    // with white text).
                                    color: blk.isReminder ? Qt.rgba(0.55,0.55,0.58,0.35) : Qt.rgba(
                                        Qt.color(win.colorFor(blk.modelData.ev.color)).r,
                                        Qt.color(win.colorFor(blk.modelData.ev.color)).g,
                                        Qt.color(win.colorFor(blk.modelData.ev.color)).b,
                                        Theme.dark ? 0.38 : 0.16)
                                    objectName: "eventFocus"
                                    activeFocusOnTab: win.selected
                                        === timeline.dates[blk.modelData.col]
                                    // Arrow-roving across the week moves
                                    // the selected day with the focus, so
                                    // the Tab stop follows the block.
                                    onActiveFocusChanged:
                                        if (activeFocus)
                                            win.selectDate(timeline.dates[
                                                blk.modelData.col])
                                    Keys.onSpacePressed:
                                        win.openEdit(blk.modelData.ev)
                                    Keys.onReturnPressed:
                                        win.openEdit(blk.modelData.ev)
                                    Keys.onEnterPressed:
                                        win.openEdit(blk.modelData.ev)
                                    Keys.onUpPressed:
                                        win.focusEventSibling(blk, -1)
                                    Keys.onDownPressed:
                                        win.focusEventSibling(blk, 1)
                                    Accessible.role: Accessible.Button
                                    Accessible.name: blk.modelData.ev.title
                                    Accessible.selected: win.selectedEventKey === win.eventKey(blk.modelData.ev)
                                    Accessible.description: win.eventDescription(blk.modelData.ev, timeline.dates[blk.modelData.col])
                                    Accessible.focusable: blk.activeFocusOnTab
                                    Accessible.onPressAction:
                                        win.openEdit(blk.modelData.ev)
                                    border.color: blk.activeFocus || win.selectedEventKey === win.eventKey(blk.modelData.ev)
                                        ? Theme.focusRing : "transparent"
                                    border.width: blk.activeFocus ? 2 : 0
                                    Rectangle { visible: !blk.isReminder
                                        width: 3; radius: 1.5
                                        anchors.left: parent.left
                                        anchors.leftMargin: 3
                                        anchors.top: parent.top
                                        anchors.bottom: parent.bottom
                                        anchors.topMargin: 4
                                        anchors.bottomMargin: 4
                                        color: win.colorFor(blk.modelData.ev.color) }
                                    Rectangle { visible: blk.isReminder; width: 13; height: 13; radius: 6.5
                                        x: 7; y: 7; color: "transparent"
                                        border.color: Theme.muted; border.width: 1.5 }
                                    Column { anchors.fill: parent; anchors.margins: 6
                                             anchors.leftMargin: blk.isReminder ? 26 : 12
                                             anchors.topMargin: blk.height < 36 ? 0 : 6
                                             spacing: 1; clip: true
                                        Text { text: blk.modelData.ev.title
                                               textFormat: Text.PlainText
                                               color: Theme.text; font.family: Theme.font
                                               font.pixelSize: Theme.callout
                                               font.weight: Font.DemiBold
                                               elide: Text.ElideRight; width: parent.width }
                                        Text { visible: blk.height >= 36
                                               text: win.timeRange(blk.modelData.ev)
                                               color: Theme.muted; font.family: Theme.font
                                               font.pixelSize: Theme.subhead; elide: Text.ElideRight
                                               width: parent.width }
                                        Text { textFormat: Text.PlainText
                                               visible: blk.height >= 52
                                                        && blk.modelData.ev.location.length > 0
                                               text: blk.modelData.ev.location
                                               color: Theme.muted; font.family: Theme.font
                                               font.pixelSize: Theme.subhead; elide: Text.ElideRight
                                               width: parent.width } }
                                    GlassTooltip { text: blk.modelData.ev.title; shown: blkArea.containsMouse; above: false }
                                    Keys.onDeletePressed: { win.openEdit(blk.modelData.ev); win.askDelete() }
                                    MouseArea { id: blkArea; anchors.fill: parent
                                        hoverEnabled: true
                                        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                                        onClicked: mouse => {
                                            blk.forceActiveFocus()
                                            if (mouse.button === Qt.RightButton)
                                                win.openEventMenu(blk.modelData.ev, blk, mouse.x, mouse.y)
                                            else if (mouse.button === Qt.MiddleButton) win.openEdit(blk.modelData.ev)
                                            else win.selectEvent(blk.modelData.ev, timeline.dates[blk.modelData.col]) }
                                        onDoubleClicked: win.openEdit(blk.modelData.ev) } } }
                            // now line
                            Item { visible: timeline.dates.indexOf(Calendar.today) >= 0
                                   property int tick: win.nowTick
                                   x: timeline.gutter
                                      + timeline.dates.indexOf(Calendar.today) * timeline.colW
                                   width: timeline.colW
                                   y: win.minutes(Calendar.nowTime()) / 60 * timeline.hourH
                                   Rectangle { width: parent.width; height: 2
                                               y: -1; color: win.calRed }
                                   Rectangle { x: -48; y: -9; width: 44; height: 17; radius: 8
                                               color: win.calRed
                                       Text { anchors.centerIn: parent
                                              text: win.fmt12(Calendar.nowTime())
                                              color: "white"; font.family: Theme.font
                                              font.pixelSize: Theme.caption
                                              font.weight: Font.DemiBold } } }
                        } }
                }
            }
        }

        // Agenda inspector: floating grouped panel, 8px inset
        GlassPanel {
            id: agenda
            anchors.top: parent.top; anchors.bottom: parent.bottom
            anchors.right: parent.right
            width: (win.viewMode === "day" || win.inspectorOpen) ? 320 : 0
            visible: width > 4; clip: true; radius: 0
            color: Theme.grouped; border.width: 0 // right inspector is content, only LEFT sidebar transparent
            Behavior on width { NumberAnimation { duration: Theme.springMs
                                                  easing.type: Easing.OutCubic } }
            // Day, nothing selected (video grammar): mini-month +
            // "No Event Selected". No duplicate Today list — the
            // timeline beside it already shows the day's events.
            Column { anchors.fill: parent; anchors.margins: 16; spacing: 12; visible: !win.inspectorOpen
                MiniMonth { anchors.horizontalCenter: parent.horizontalCenter }
                Rectangle { width: parent.width; height: 1; color: Theme.separator }
                Text { width: parent.width
                       horizontalAlignment: Text.AlignHCenter
                       topPadding: 48
                       text: qsTr("No Event Selected")
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.fontSize } }
        }

        // ---- Day inspector: Event/Reminder grouped cards (refs) ----
        Flickable { parent: agenda; anchors.fill: parent; anchors.margins: 14
            visible: win.inspectorOpen; clip: true
            contentHeight: insCol.implicitHeight + 8
            boundsBehavior: Flickable.DragAndOvershootBounds
            flickDeceleration: 2200; maximumFlickVelocity: 4200
            Column { id: insCol; width: parent.width; spacing: 12
                // No mini-month/Today header here: the main
                // header capsule and sidebar mini-month
                // already carry it (duplicate removed).
                // Event / Reminder segmented, selected red
                Rectangle { width: parent.width; height: Theme.segmentedH
                    radius: Theme.radiusCapsule
                    color: Theme.capsule; border.color: Theme.hairline; border.width: 1
                    Row { anchors.fill: parent; anchors.margins: 4; spacing: 2
                        Repeater { model: [{label: qsTr("Event"), value: "event"},
                                           {label: qsTr("Reminder"), value: "reminder"}]
                            Rectangle { id: typeSeg; required property var modelData
                                width: (parent.width - 2) / 2; height: parent.height; radius: 12
                                border.color: typeSeg.activeFocus
                                              ? (win.editorType
                                                 === typeSeg.modelData.value
                                                 ? "white" : win.calRedText)
                                              : "transparent"
                                border.width: typeSeg.activeFocus ? 1 : 0
                                objectName: "localFocus"; activeFocusOnTab: true
                                scale: typeSegArea.pressed
                                       && !Theme.reduceMotion
                                       ? Theme.pressScale : 1
                                Behavior on scale { NumberAnimation {
                                    duration: Theme.reduceMotion
                                              ? 0 : Theme.pressMs
                                    easing.type: Easing.OutCubic } }
                                Keys.onSpacePressed:
                                    win.editorType = typeSeg.modelData.value
                                Keys.onReturnPressed:
                                    win.editorType = typeSeg.modelData.value
                                Keys.onEnterPressed:
                                    win.editorType = typeSeg.modelData.value
                                Accessible.role: Accessible.RadioButton
                                Accessible.name: typeSeg.modelData.label
                                Accessible.checked:
                                    win.editorType === typeSeg.modelData.value
                                Accessible.onPressAction:
                                    win.editorType = typeSeg.modelData.value
                                color: win.editorType === typeSeg.modelData.value ? win.calRed
                                     : typeSegArea.containsMouse ? Theme.hover
                                                                 : "transparent"
                            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                                Text { anchors.centerIn: parent; text: typeSeg.modelData.label
                                    color: win.editorType === typeSeg.modelData.value ? "white" : Theme.text
                                    font.family: Theme.font; font.pixelSize: Theme.fontSize
                                    font.weight: Font.DemiBold }
                                MouseArea { id: typeSegArea; anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: { typeSeg.forceActiveFocus()
                                        win.editorType = typeSeg.modelData.value } } } } } }
                // Title / calendar picker / location card
                GlassPanel { width: parent.width; radius: Theme.radiusCard; color: Theme.capsule; border.width: 0
                    height: titleCol.implicitHeight + 24
                    Column { id: titleCol; anchors.fill: parent; anchors.margins: 12; spacing: 8
                        Row { width: parent.width; spacing: 8
                            Item { width: parent.width - 118; height: 26
                                TextInput { id: insTitle; anchors.fill: parent
                                    Accessible.role: Accessible.EditableText
                                    Accessible.name: qsTr("Title")
                                    text: evTitle.text; clip: true
                                    color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.title3
                                    font.weight: Font.DemiBold
                                    verticalAlignment: TextInput.AlignVCenter
                                    onTextChanged: evTitle.text = text }
                                Rectangle { anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    height: 2; radius: 1
                                    color: win.calRedText
                                    visible: insTitle.activeFocus }
                                Text { visible: insTitle.text.length === 0
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: win.editorType === "reminder" ? qsTr("Title") : qsTr("New Event")
                                    color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.title3
                                    font.weight: Font.DemiBold } }
                            Rectangle { id: calPick; width: 110; height: 26; radius: Theme.radiusRow
                                color: calPickArea.containsMouse ? Theme.selection : Theme.capsule
                                border.color: calPick.activeFocus ? Theme.focusRing : "transparent"
                                border.width: calPick.activeFocus ? 1 : 0
                                objectName: "localFocus"
                                activeFocusOnTab: win.editorType === "event"
                                function open() {
                                    if (win.editorType !== "event") return
                                    win.openPicker(calPick, "editorColor",
                                        win.calendars.map(function(c) {
                                            return { label: c.name, value: c.key,
                                                     hex: c.hex } })) }
                                Keys.onSpacePressed: calPick.open()
                                Keys.onReturnPressed: calPick.open()
                                Keys.onEnterPressed: calPick.open()
                                Accessible.role: Accessible.Button
                                Accessible.name: win.editorType === "reminder"
                                    ? qsTr("Reminders")
                                    : qsTr("Calendar: %1").arg(
                                          win.calendars.filter(
                                              function(c) {
                                                  return c.key
                                                      === win.editorColor
                                              })[0].name)
                                Accessible.onPressAction: calPick.open()
                                Row { anchors.centerIn: parent; spacing: 5
                                    Rectangle { width: 9; height: 9; radius: 4.5
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: win.editorType === "reminder" ? Theme.accent
                                             : win.colorFor(win.editorColor) }
                                    Text { textFormat: Text.PlainText
                                           text: win.editorType === "reminder" ? qsTr("Reminders")
                                               : win.calendars.filter(function(c){return c.key===win.editorColor})[0].name
                                        color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.callout }
                                    GlassIcon { name: "chevron-down"; width: 11; height: 11
                                        visible: win.editorType === "event"
                                        anchors.verticalCenter: parent.verticalCenter; color: Theme.muted } }
                                MouseArea { id: calPickArea; anchors.fill: parent
                                    hoverEnabled: true
                                    enabled: win.editorType === "event"
                                    onClicked: { calPick.forceActiveFocus()
                                                 calPick.open() } } } }
                        Rectangle { width: parent.width; height: 1; color: Theme.separator }
                        Item { width: parent.width; height: 24
                            visible: win.editorType === "event"
                            TextInput { id: insLocation; anchors.fill: parent
                                Accessible.role: Accessible.EditableText
                                Accessible.name: qsTr("Location")
                                text: evLocation.text; clip: true
                                color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fontSize
                                verticalAlignment: TextInput.AlignVCenter
                                onTextChanged: evLocation.text = text }
                                Rectangle { anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    height: 2; radius: 1
                                    color: win.calRedText
                                    visible: insLocation.activeFocus }
                            Text { visible: insLocation.text.length === 0
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("Add Location or Video Call"); color: Theme.muted
                                font.family: Theme.font; font.pixelSize: Theme.fontSize } }
                        Item { width: parent.width; height: 24
                            visible: win.editorType === "reminder"
                            TextInput { id: insNotes; anchors.fill: parent
                                Accessible.role: Accessible.EditableText
                                Accessible.name: qsTr("Notes")
                                clip: true; color: Theme.text; font.family: Theme.font
                                font.pixelSize: Theme.fontSize
                                verticalAlignment: TextInput.AlignVCenter }
                            Text { visible: insNotes.text.length === 0
                                anchors.verticalCenter: parent.verticalCenter
                                text: qsTr("Notes"); color: Theme.muted
                                font.family: Theme.font; font.pixelSize: Theme.fontSize } } } }
                // Event date/time card
                GlassPanel { visible: win.editorType === "event"
                    width: parent.width; radius: 14; color: Theme.capsule; border.width: 0
                    height: evCol.implicitHeight + 24
                    Column { id: evCol; anchors.fill: parent; anchors.margins: 12; spacing: 8
                        Item { id: dateHead; width: parent.width; height: 24
                            objectName: "localFocus"; activeFocusOnTab: true
                            Keys.onSpacePressed:
                                win.dateFieldsOpen = !win.dateFieldsOpen
                            Keys.onReturnPressed:
                                win.dateFieldsOpen = !win.dateFieldsOpen
                            Keys.onEnterPressed:
                                win.dateFieldsOpen = !win.dateFieldsOpen
                            Rectangle { anchors.fill: parent
                                anchors.margins: -3; radius: Theme.radiusRow
                                color: "transparent"
                                border.color: Theme.focusRing; border.width: 1
                                visible: dateHead.activeFocus }
                            Row { width: parent.width
                                Text { width: parent.width - 150
                                    elide: Text.ElideRight
                                    text: Calendar.dateLabel(evDate.text, "dddd, d MMMM yyyy")
                                          + (evEndDate.text > evDate.text
                                             ? " – " + Calendar.dateLabel(
                                                   evEndDate.text, "d MMMM yyyy")
                                             : "")
                                    color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fontSize }
                                Text { width: 150; horizontalAlignment: Text.AlignRight
                                    text: win.editorAllDay ? qsTr("All day")
                                          : win.fmt12(evStart.text) + " – " + win.fmt12(evEnd.text)
                                    color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.callout } }
                            MouseArea { anchors.fill: parent
                                onClicked: { dateHead.forceActiveFocus()
                                    win.dateFieldsOpen
                                        = !win.dateFieldsOpen } }
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("Edit date and time")
                            Accessible.description: win.dateFieldsOpen
                                ? qsTr("Expanded") : qsTr("Collapsed")
                            Accessible.onPressAction:
                                win.dateFieldsOpen = !win.dateFieldsOpen }
                        Item { width: parent.width; clip: true
                            height: win.dateFieldsOpen ? 70 : 0
                            Behavior on height { NumberAnimation {
                                duration: Theme.springMs
                                easing.type: Easing.OutCubic } }
                        Column { width: parent.width; spacing: 6
                        Row { width: parent.width; spacing: 6
                            Field { id: insDate; width: 104; text: evDate.text
                                kind: "date"; label: qsTr("Start date")
                                placeholder: "YYYY-MM-DD"
                                onTextChanged: evDate.text = text
                                onAccepted: win.saveInspector() }
                            Field { id: insStart; width: 70; text: evStart.text
                                kind: "time"; placeholder: "09:00"
                                label: qsTr("Start time")
                                visible: !win.editorAllDay
                                onTextChanged: evStart.text = text
                                onAccepted: win.saveInspector() }
                            Field { id: insEnd; width: 70; text: evEnd.text
                                kind: "time"; placeholder: "10:00"
                                label: qsTr("End time")
                                visible: !win.editorAllDay
                                onTextChanged: evEnd.text = text
                                onAccepted: win.saveInspector() } }
                        Row { width: parent.width; spacing: 6
                            Text { width: 44; height: 32
                                verticalAlignment: Text.AlignVCenter
                                text: qsTr("Ends"); color: Theme.muted
                                font.family: Theme.font
                                font.pixelSize: Theme.fontSize }
                            Field { id: insEndDate; width: 104; label: qsTr("End date")
                                kind: "date"; text: evEndDate.text
                                placeholder: "YYYY-MM-DD"
                                onTextChanged: evEndDate.text = text
                                onAccepted: win.saveInspector() }
                            Text { height: 32
                                verticalAlignment: Text.AlignVCenter
                                text: evEndDate.text > evDate.text
                                      ? qsTr("%1 days").arg(
                                            Calendar.daysBetween(
                                                evDate.text, evEndDate.text) + 1)
                                      : qsTr("Same day")
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.callout } } } }
                        Row { width: parent.width
                            Text { width: parent.width - 54; height: 26
                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideRight
                                text: qsTr("All day"); color: Theme.text
                                font.family: Theme.font; font.pixelSize: Theme.fontSize }
                            GlassToggle { on: win.editorAllDay
                                onToggled: value => win.editorAllDay = value } }
                        Row { width: parent.width
                            Text { width: parent.width - 150; height: 26
                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideRight
                                text: qsTr("Time Zone"); color: Theme.text
                                font.family: Theme.font; font.pixelSize: Theme.fontSize }
                            Rectangle { id: insTz; width: 150; height: 26; radius: Theme.radiusRow
                                color: insTzArea.containsMouse ? Theme.selection : Theme.capsule
                                border.color: insTz.activeFocus ? Theme.focusRing : "transparent"
                                border.width: insTz.activeFocus ? 1 : 0
                                objectName: "localFocus"; activeFocusOnTab: true
                                Keys.onSpacePressed: win.openTzPicker(insTz)
                                Keys.onReturnPressed: win.openTzPicker(insTz)
                                Keys.onEnterPressed: win.openTzPicker(insTz)
                                Text { anchors.centerIn: parent
                                    text: Calendar.timeZoneLabel(win.editingTzid)
                                    color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.callout
                                    elide: Text.ElideRight; width: parent.width - 36
                                    horizontalAlignment: Text.AlignHCenter }
                                // Pop-up affordance: trigger read as a static
                                // capsule with no hint it opens a picker.
                                GlassIcon { name: "chevron-down"; width: 11; height: 11
                                    anchors.right: parent.right; anchors.rightMargin: 5
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: Theme.muted }
                                MouseArea { id: insTzArea; anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: { insTz.forceActiveFocus()
                                                 win.openTzPicker(insTz) } }
                                Accessible.role: Accessible.Button
                                Accessible.name: qsTr("Time Zone: %1")
                                    .arg(Calendar.timeZoneLabel(
                                             win.editingTzid))
                                Accessible.onPressAction:
                                    win.openTzPicker(insTz) } }
                        Text { width: parent.width; wrapMode: Text.Wrap
                            visible: win.tzNote().length > 0
                            text: win.tzNote()
                            color: Theme.muted; font.family: Theme.font
                            font.pixelSize: Theme.caption }
                        Repeater { model: [
                                { label: qsTr("Alert"), prop: "alertChoice",
                                  opts: win.alertOptions },
                                { label: qsTr("Repeat"), prop: "repeatChoice",
                                  opts: ["Never","Daily","Weekly","Monthly","Yearly"] },
                                { label: qsTr("Travel Time"), prop: "travelChoice",
                                  opts: ["None","15 minutes","30 minutes","1 hour"] } ]
                            Row { id: pickRow; required property var modelData
                                width: evCol.width
                                Text { width: parent.width - 150; height: 26
                                    verticalAlignment: Text.AlignVCenter
                                    elide: Text.ElideRight
                                    text: pickRow.modelData.label; color: Theme.text
                                    font.family: Theme.font; font.pixelSize: Theme.fontSize }
                                Rectangle { id: pickTrigger; width: 150; height: 26; radius: Theme.radiusRow
                                    color: pickArea.containsMouse ? Theme.selection : Theme.capsule
                                    border.color: pickTrigger.activeFocus ? Theme.focusRing : "transparent"
                                    border.width: pickTrigger.activeFocus ? 1 : 0
                                    objectName: "localFocus"; activeFocusOnTab: true
                                    function open() {
                                        win.openPicker(pickTrigger,
                                            pickRow.modelData.prop,
                                            win.pickerOpts(
                                                pickRow.modelData.opts)) }
                                    Keys.onSpacePressed: pickTrigger.open()
                                    Keys.onReturnPressed: pickTrigger.open()
                                    Keys.onEnterPressed: pickTrigger.open()
                                    Accessible.role: Accessible.Button
                                    Accessible.name: qsTr("%1: %2")
                                        .arg(pickRow.modelData.label)
                                        .arg(win[pickRow.modelData.prop])
                                    Accessible.onPressAction:
                                        pickTrigger.open()
                                    Text { anchors.centerIn: parent
                                        text: win[pickRow.modelData.prop]
                                        color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.callout
                                        elide: Text.ElideRight; width: parent.width - 36
                                        horizontalAlignment: Text.AlignHCenter }
                                    // Pop-up affordance: trigger read as a static
                                    // capsule with no hint it opens a picker.
                                    GlassIcon { name: "chevron-down"; width: 11; height: 11
                                        anchors.right: parent.right; anchors.rightMargin: 5
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: Theme.muted }
                                    MouseArea { id: pickArea; anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: {
                                            pickTrigger.forceActiveFocus()
                                            pickTrigger.open() } } } } }
                        // Repeat detail: interval, weekly days,
                        // monthly mode, end condition, summary,
                        // skipped occurrences, edit scope.
                        Column { width: parent.width; spacing: 8
                                 visible: win.repeatChoice !== "Never"
                            Row { width: parent.width
                                Text { width: parent.width - 150; height: 26
                                    verticalAlignment: Text.AlignVCenter
                                    elide: Text.ElideRight
                                    text: qsTr("Every"); color: Theme.text
                                    font.family: Theme.font; font.pixelSize: Theme.fontSize }
                                Rectangle { id: intervalTrigger; width: 150; height: 26; radius: Theme.radiusRow
                                    color: intervalArea.containsMouse ? Theme.selection : Theme.capsule
                                    border.color: intervalTrigger.activeFocus ? Theme.focusRing : "transparent"
                                    border.width: intervalTrigger.activeFocus ? 1 : 0
                                    objectName: "localFocus"; activeFocusOnTab: true
                                    function open() {
                                        win.openPicker(intervalTrigger,
                                            "repeatInterval",
                                            [1,2,3,4,6,8,12].map(
                                                function(n) {
                                                    return { label: "" + n,
                                                             value: n } })) }
                                    Keys.onSpacePressed: intervalTrigger.open()
                                    Keys.onReturnPressed: intervalTrigger.open()
                                    Keys.onEnterPressed: intervalTrigger.open()
                                    Accessible.role: Accessible.Button
                                    Accessible.name: qsTr("Repeat every: %1")
                                        .arg(win.repeatInterval)
                                    Accessible.onPressAction:
                                        intervalTrigger.open()
                                    Text { anchors.centerIn: parent
                                        text: win.repeatInterval + " "
                                            + (win.repeatChoice === "Daily" ? qsTr("day(s)")
                                               : win.repeatChoice === "Weekly" ? qsTr("week(s)")
                                               : win.repeatChoice === "Monthly" ? qsTr("month(s)")
                                               : qsTr("year(s)"))
                                        color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.callout }
                                    // Pop-up affordance: trigger read as a static
                                    // capsule with no hint it opens a picker.
                                    GlassIcon { name: "chevron-down"; width: 11; height: 11
                                        anchors.right: parent.right; anchors.rightMargin: 5
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: Theme.muted }
                                    MouseArea { id: intervalArea; anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: {
                                            intervalTrigger
                                                .forceActiveFocus()
                                            intervalTrigger.open() } } } }
                            Row { width: parent.width; spacing: 4
                                  visible: win.repeatChoice === "Weekly"
                                Repeater { model: win.weekdayCodes
                                    Rectangle { id: dayChip
                                        required property string modelData
                                        required property int index
                                        width: (parent.width - 24) / 7; height: 26
                                        radius: 13
                                        readonly property bool on:
                                            win.repeatByDay.indexOf(dayChip.modelData) >= 0
                                        color: dayChip.on ? win.calRed
                                       : dayChipArea.containsMouse ? Theme.selection
                                                                   : Theme.hover
                                        border.color: dayChip.activeFocus
                                                      ? (dayChip.on ? "white"
                                                         : Theme.focusRing)
                                                      : "transparent"
                                        border.width: dayChip.activeFocus
                                                      ? 1 : 0
                                        objectName: "localFocus"
                                        activeFocusOnTab: true
                                        function toggle() {
                                            var days = win.repeatByDay.slice()
                                            var i = days.indexOf(
                                                dayChip.modelData)
                                            if (i >= 0) days.splice(i, 1)
                                            else days.push(dayChip.modelData)
                                            // Keep Mon..Sun order for a
                                            // stable rule.
                                            win.repeatByDay
                                                = win.weekdayCodes.filter(
                                                    function(c) {
                                                        return days.indexOf(c)
                                                               >= 0 }) }
                                        Keys.onSpacePressed: dayChip.toggle()
                                        Keys.onReturnPressed: dayChip.toggle()
                                        Keys.onEnterPressed: dayChip.toggle()
                                        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                                        Text { anchors.centerIn: parent
                                            text: win.weekdayInitials[dayChip.index]
                                            color: dayChip.on ? "white" : Theme.text
                                            font.family: Theme.font; font.pixelSize: Theme.callout
                                            font.weight: Font.DemiBold }
                                        MouseArea { id: dayChipArea
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            onClicked: {
                                                dayChip.forceActiveFocus()
                                                dayChip.toggle() } }
                                        Accessible.role: Accessible.CheckBox
                                        Accessible.name: dayChip.modelData
                                        Accessible.checked: dayChip.on
                                        Accessible.onPressAction:
                                            dayChip.toggle() } } }
                            Row { width: parent.width
                                  visible: win.repeatChoice === "Monthly"
                                Text { width: parent.width - 150; height: 26
                                    verticalAlignment: Text.AlignVCenter
                                    elide: Text.ElideRight
                                    text: qsTr("Monthly on"); color: Theme.text
                                    font.family: Theme.font; font.pixelSize: Theme.fontSize }
                                Rectangle { id: monthlyTrigger; width: 150; height: 26; radius: Theme.radiusRow
                                    color: monthlyArea.containsMouse ? Theme.selection : Theme.capsule
                                    border.color: monthlyTrigger.activeFocus ? Theme.focusRing : "transparent"
                                    border.width: monthlyTrigger.activeFocus ? 1 : 0
                                    objectName: "localFocus"; activeFocusOnTab: true
                                    function open() {
                                        win.openPicker(monthlyTrigger,
                                            "monthlyMode",
                                            [{ label: qsTr("Same date"),
                                               value: "date" },
                                             { label: qsTr("Nth weekday"),
                                               value: "weekday" }]) }
                                    Keys.onSpacePressed: monthlyTrigger.open()
                                    Keys.onReturnPressed: monthlyTrigger.open()
                                    Keys.onEnterPressed: monthlyTrigger.open()
                                    Accessible.role: Accessible.Button
                                    Accessible.name: qsTr("Monthly on")
                                    Accessible.onPressAction:
                                        monthlyTrigger.open()
                                    Text { anchors.centerIn: parent
                                        text: win.monthlyMode === "weekday"
                                              ? qsTr("Nth weekday") : qsTr("Same date")
                                        color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.callout }
                                    // Pop-up affordance: trigger read as a static
                                    // capsule with no hint it opens a picker.
                                    GlassIcon { name: "chevron-down"; width: 11; height: 11
                                        anchors.right: parent.right; anchors.rightMargin: 5
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: Theme.muted }
                                    MouseArea { id: monthlyArea; anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: {
                                            monthlyTrigger
                                                .forceActiveFocus()
                                            monthlyTrigger.open() } } } }
                            Row { width: parent.width
                                Text { width: parent.width - 150; height: 26
                                    verticalAlignment: Text.AlignVCenter
                                    elide: Text.ElideRight
                                    text: qsTr("Ends"); color: Theme.text
                                    font.family: Theme.font; font.pixelSize: Theme.fontSize }
                                Rectangle { id: endsTrigger; width: 150; height: 26; radius: Theme.radiusRow
                                    color: endsArea.containsMouse ? Theme.selection : Theme.capsule
                                    border.color: endsTrigger.activeFocus ? Theme.focusRing : "transparent"
                                    border.width: endsTrigger.activeFocus ? 1 : 0
                                    objectName: "localFocus"; activeFocusOnTab: true
                                    function open() {
                                        win.openPicker(endsTrigger,
                                            "repeatEnd",
                                            win.pickerOpts(
                                                ["Never", "On date",
                                                 "After"])) }
                                    Keys.onSpacePressed: endsTrigger.open()
                                    Keys.onReturnPressed: endsTrigger.open()
                                    Keys.onEnterPressed: endsTrigger.open()
                                    Accessible.role: Accessible.Button
                                    Accessible.name: qsTr("Repeat ends: %1")
                                        .arg(win.repeatEnd)
                                    Accessible.onPressAction:
                                        endsTrigger.open()
                                    Text { anchors.centerIn: parent; text: win.repeatEnd
                                        color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.callout }
                                    // Pop-up affordance: trigger read as a static
                                    // capsule with no hint it opens a picker.
                                    GlassIcon { name: "chevron-down"; width: 11; height: 11
                                        anchors.right: parent.right; anchors.rightMargin: 5
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: Theme.muted }
                                    MouseArea { id: endsArea; anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: {
                                            endsTrigger.forceActiveFocus()
                                            endsTrigger.open() } } } }
                            Row { width: parent.width; spacing: 6
                                  visible: win.repeatEnd !== "Never"
                                Field { id: insRepeatUntil; width: 130
                                    kind: "date"; label: qsTr("Repeat until")
                                    visible: win.repeatEnd === "On date"
                                    placeholder: "YYYY-MM-DD"
                                    text: win.repeatUntil
                                    onTextChanged: win.repeatUntil = text
                                    onAccepted: win.saveInspector() }
                                Field { id: insRepeatCount; width: 70
                                    kind: "number"; label: qsTr("Repeat count")
                                    visible: win.repeatEnd === "After"
                                    placeholder: "10"
                                    text: "" + win.repeatCount
                                    onCommitted: win.repeatCount =
                                        parseInt(text, 10)
                                    onAccepted: win.saveInspector() }
                                Text { anchors.verticalCenter: parent.verticalCenter
                                    text: win.repeatEnd === "After"
                                          ? qsTr("occurrences") : qsTr("last day")
                                    color: Theme.muted; font.family: Theme.font
                                    font.pixelSize: Theme.callout } }
                            Row { spacing: 6; width: parent.width
                                GlassIcon { name: "repeat"; width: 13; height: 13
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: Theme.muted }
                                Text { width: parent.width - 19; wrapMode: Text.Wrap
                                    text: Calendar.describeRecurrence(
                                              win.buildRRule(), evDate.text)
                                    color: Theme.muted; font.family: Theme.font
                                    font.pixelSize: Theme.caption } }
                            Column { width: parent.width; spacing: 4
                                     visible: win.editorExdates.length > 0
                                     && win.editScope === "series"
                                Text { text: qsTr("Skipped occurrences")
                                    color: Theme.muted; font.family: Theme.font
                                    font.pixelSize: Theme.caption
                                    font.weight: Font.DemiBold }
                                Repeater { model: win.editorExdates
                                    Row { id: exRow
                                        required property string modelData
                                        width: parent.width; spacing: 8
                                        Text { width: parent.width - 76
                                            text: Calendar.dateLabel(
                                                exRow.modelData, "ddd d MMM yyyy")
                                            color: Theme.text; font.family: Theme.font
                                            font.pixelSize: Theme.callout }
                                        GlassButton { label: qsTr("Restore")
                                            onClicked: win.editorExdates =
                                                win.editorExdates.filter(
                                                    function(d) {
                                                        return d !== exRow.modelData }) } } } } }
                        // Edit scope for a recurring occurrence.
                        Column { width: parent.width; spacing: 6
                                 visible: win.editingOccurrenceDate.length > 0
                            Text { text: qsTr("Apply changes to")
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.caption
                                font.weight: Font.DemiBold }
                            GlassSegmented {
                                label: qsTr("Edit scope")
width: parent.width
                                options: [{ label: qsTr("This event"), value: "occurrence" },
                                          { label: qsTr("Following"), value: "following" },
                                          { label: qsTr("All events"), value: "series" }]
                                value: win.editScope
                                onChanged: value => {
                                    win.editScope = value
                                    // Series edits start from the series
                                    // date; occurrence edits from the
                                    // occurrence date (shown in-zone).
                                    win.applyScopeDate(value) } }
                            Text { width: parent.width; wrapMode: Text.Wrap
                                visible: win.editScope === "occurrence"
                                text: qsTr("Only this occurrence changes; the rest of the series keeps its repeat rule.")
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.caption } }
                        Text { width: parent.width; wrapMode: Text.Wrap
                            text: win.alertStatusText()
                            color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.caption } } }
                GlassPanel { visible: win.editorType === "event"
                    width: parent.width; radius: 14; color: Theme.capsule; border.width: 0; height: 48
                    Item { anchors.fill: parent; anchors.leftMargin: 12; anchors.rightMargin: 12
                        TextInput { id: insInvitees; anchors.fill: parent; clip: true
                            Accessible.role: Accessible.EditableText
                            Accessible.name: qsTr("Invitees")
                            color: Theme.text; font.family: Theme.font
                            font.pixelSize: Theme.fontSize
                            verticalAlignment: TextInput.AlignVCenter }
                        Text { visible: insInvitees.text.length === 0
                            anchors.verticalCenter: parent.verticalCenter
                            text: qsTr("Add Invitees"); color: Theme.muted
                            font.family: Theme.font; font.pixelSize: Theme.fontSize } } }
                GlassPanel { visible: win.editorType === "event"
                    width: parent.width; radius: 14; color: Theme.capsule; border.width: 0
                    height: 64
                    TextInput { id: insEvNotes; anchors.fill: parent; anchors.margins: 12
                        Accessible.role: Accessible.EditableText
                        Accessible.name: qsTr("Notes")
                        clip: true; color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        onTextChanged: insNotes.text = text }
                    Text { visible: insEvNotes.text.length === 0
                        anchors.left: parent.left; anchors.leftMargin: 12; anchors.top: parent.top
                        anchors.topMargin: 12
                        text: qsTr("Add Notes, URL, or Attachments"); color: Theme.muted
                        font.family: Theme.font; font.pixelSize: Theme.fontSize } }
                // Reminder Date & Time / Organization
                Column { visible: win.editorType === "reminder"; width: parent.width; spacing: 8
                    SectionLabel { text: qsTr("Date & Time") }
                    GlassPanel { width: parent.width; radius: Theme.radiusCard; color: Theme.capsule; border.width: 0
                        height: remCol.implicitHeight + 24
                        Column { id: remCol; anchors.fill: parent; anchors.margins: 12; spacing: 10
                            Row { width: parent.width
                                Column { width: parent.width - 54; spacing: 1
                                    Text { text: qsTr("Date"); color: Theme.text
                                        font.family: Theme.font; font.pixelSize: Theme.fontSize }
                                    Text { text: evDate.text === Calendar.today
                                               ? qsTr("Today")
                                               : Calendar.dateLabel(evDate.text, "d MMM yyyy")
                                        // #ff6482 is ~2.6:1 as 12px text on
                                        // light capsule; deeper pink there.
                                        color: Theme.dark ? "#ff6482" : "#c2183f"
                                        font.family: Theme.font; font.pixelSize: Theme.callout } }
                                GlassToggle { on: win.remDateOn
                                    onToggled: value => win.remDateOn = value } }
                            Rectangle { width: parent.width; height: 1; color: Theme.separator }
                            Row { width: parent.width
                                Column { width: parent.width - 54; spacing: 1
                                    Text { text: qsTr("Time"); color: Theme.text
                                        font.family: Theme.font; font.pixelSize: Theme.fontSize }
                                    Text { text: win.fmt12(evStart.text); color: win.calRedText
                                        font.family: Theme.font; font.pixelSize: Theme.callout } }
                                GlassToggle { on: win.remTimeOn
                                    onToggled: value => { win.remTimeOn = value; win.editorAllDay = !value } } }
                            Rectangle { width: parent.width; height: 1; color: Theme.separator }
                            Row { width: parent.width
                                Text { width: parent.width - 150; height: 26
                                    verticalAlignment: Text.AlignVCenter
                                    elide: Text.ElideRight
                                    text: qsTr("Time Zone"); color: Theme.text
                                    font.family: Theme.font; font.pixelSize: Theme.fontSize }
                                Rectangle { id: remTz; width: 150; height: 26; radius: Theme.radiusRow
                                    color: remTzArea.containsMouse ? Theme.selection : Theme.capsule
                                    border.color: remTz.activeFocus ? Theme.focusRing : "transparent"
                                    border.width: remTz.activeFocus ? 1 : 0
                                    objectName: "localFocus"; activeFocusOnTab: true
                                    Keys.onSpacePressed: win.openTzPicker(remTz)
                                    Keys.onReturnPressed: win.openTzPicker(remTz)
                                    Keys.onEnterPressed: win.openTzPicker(remTz)
                                    Text { anchors.centerIn: parent
                                        text: Calendar.timeZoneLabel(win.editingTzid)
                                        color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.callout
                                        elide: Text.ElideRight; width: parent.width - 36
                                        horizontalAlignment: Text.AlignHCenter }
                                    // Pop-up affordance: trigger read as a static
                                    // capsule with no hint it opens a picker.
                                    GlassIcon { name: "chevron-down"; width: 11; height: 11
                                        anchors.right: parent.right; anchors.rightMargin: 5
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: Theme.muted }
                                    MouseArea { id: remTzArea; anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: { remTz.forceActiveFocus()
                                                     win.openTzPicker(remTz) } }
                                    Accessible.role: Accessible.Button
                                    Accessible.name: qsTr("Time Zone: %1")
                                        .arg(Calendar.timeZoneLabel(
                                                 win.editingTzid))
                                    Accessible.onPressAction:
                                        win.openTzPicker(remTz) } }
                            Text { width: parent.width; wrapMode: Text.Wrap
                                visible: win.tzNote().length > 0
                                text: win.tzNote()
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.caption }
                            Rectangle { width: parent.width; height: 1; color: Theme.separator }
                            Row { width: parent.width
                                Text { width: parent.width - 110; height: 26
                                    verticalAlignment: Text.AlignVCenter
                                    elide: Text.ElideRight
                                    text: qsTr("Repeat"); color: Theme.text
                                    font.family: Theme.font; font.pixelSize: Theme.fontSize }
                                Rectangle { id: remRepeatTrigger; width: 110; height: 26; radius: Theme.radiusRow
                                    color: remRepeatArea.containsMouse ? Theme.selection : Theme.capsule
                                    border.color: remRepeatTrigger.activeFocus ? Theme.focusRing : "transparent"
                                    border.width: remRepeatTrigger.activeFocus ? 1 : 0
                                    objectName: "localFocus"; activeFocusOnTab: true
                                    function open() {
                                        win.openPicker(remRepeatTrigger,
                                            "remRepeat",
                                            win.pickerOpts(
                                                ["Never","Daily","Weekly",
                                                 "Monthly","Yearly"])) }
                                    Keys.onSpacePressed:
                                        remRepeatTrigger.open()
                                    Keys.onReturnPressed:
                                        remRepeatTrigger.open()
                                    Keys.onEnterPressed:
                                        remRepeatTrigger.open()
                                    Accessible.role: Accessible.Button
                                    Accessible.name: qsTr("Repeat: %1")
                                        .arg(win.remRepeat)
                                    Accessible.onPressAction:
                                        remRepeatTrigger.open()
                                    Text { anchors.centerIn: parent; text: win.remRepeat
                                        color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.callout }
                                    // Pop-up affordance: trigger read as a static
                                    // capsule with no hint it opens a picker.
                                    GlassIcon { name: "chevron-down"; width: 11; height: 11
                                        anchors.right: parent.right; anchors.rightMargin: 5
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: Theme.muted }
                                    MouseArea { id: remRepeatArea; anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: {
                                            remRepeatTrigger
                                                .forceActiveFocus()
                                            remRepeatTrigger.open() } } } }
                            Row { spacing: 6; width: parent.width
                                  visible: win.remRepeat !== "Never"
                                GlassIcon { name: "repeat"; width: 13; height: 13
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: Theme.muted }
                                Text { width: parent.width - 19; wrapMode: Text.Wrap
                                    text: Calendar.describeRecurrence(
                                              win.buildRRule(), evDate.text)
                                    color: Theme.muted; font.family: Theme.font
                                    font.pixelSize: Theme.caption } } } }
                    SectionLabel { text: qsTr("Organization") }
                    GlassPanel { width: parent.width; radius: Theme.radiusCard; color: Theme.capsule; border.width: 0
                        height: orgCol.implicitHeight + 24
                        Column { id: orgCol; anchors.fill: parent; anchors.margins: 12; spacing: 10
                            Row { width: parent.width
                                Text { width: parent.width - 130; height: 26
                                    verticalAlignment: Text.AlignVCenter
                                    elide: Text.ElideRight
                                    text: qsTr("List"); color: Theme.text
                                    font.family: Theme.font; font.pixelSize: Theme.fontSize }
                                Row { spacing: 5
                                    Rectangle { width: 9; height: 9; radius: 4.5
                                        anchors.verticalCenter: parent.verticalCenter; color: Theme.accent }
                                    Text { text: qsTr("Reminders"); color: Theme.text
                                        font.family: Theme.font; font.pixelSize: Theme.callout }
                                    GlassIcon { name: "chevron-down"; width: 11; height: 11
                                        anchors.verticalCenter: parent.verticalCenter; color: Theme.muted } } }
                            Rectangle { width: parent.width; height: 1; color: Theme.separator }
                            Row { width: parent.width
                                Text { width: parent.width - 110; height: 26
                                    verticalAlignment: Text.AlignVCenter
                                    elide: Text.ElideRight
                                    text: qsTr("Priority"); color: Theme.text
                                    font.family: Theme.font; font.pixelSize: Theme.fontSize }
                                Rectangle { id: remPrioTrigger; width: 110; height: 26; radius: Theme.radiusRow
                                    color: remPrioArea.containsMouse ? Theme.selection : Theme.capsule
                                    border.color: remPrioTrigger.activeFocus ? Theme.focusRing : "transparent"
                                    border.width: remPrioTrigger.activeFocus ? 1 : 0
                                    objectName: "localFocus"; activeFocusOnTab: true
                                    function open() {
                                        win.openPicker(remPrioTrigger,
                                            "remPriority",
                                            win.pickerOpts(
                                                ["None","Low","Medium",
                                                 "High"])) }
                                    Keys.onSpacePressed:
                                        remPrioTrigger.open()
                                    Keys.onReturnPressed:
                                        remPrioTrigger.open()
                                    Keys.onEnterPressed:
                                        remPrioTrigger.open()
                                    Accessible.role: Accessible.Button
                                    Accessible.name: qsTr("Priority: %1")
                                        .arg(win.remPriority)
                                    Accessible.onPressAction:
                                        remPrioTrigger.open()
                                    Text { anchors.centerIn: parent; text: win.remPriority
                                        color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.callout }
                                    // Pop-up affordance: trigger read as a static
                                    // capsule with no hint it opens a picker.
                                    GlassIcon { name: "chevron-down"; width: 11; height: 11
                                        anchors.right: parent.right; anchors.rightMargin: 5
                                        anchors.verticalCenter: parent.verticalCenter
                                        color: Theme.muted }
                                    MouseArea { id: remPrioArea; anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: {
                                            remPrioTrigger
                                                .forceActiveFocus()
                                            remPrioTrigger.open() } } } }
                            Rectangle { width: parent.width; height: 1; color: Theme.separator }
                            Row { width: parent.width
                                Text { width: parent.width - 54; height: 26
                                    verticalAlignment: Text.AlignVCenter
                                    elide: Text.ElideRight
                                    text: qsTr("Location"); color: Theme.text
                                    font.family: Theme.font; font.pixelSize: Theme.fontSize }
                                GlassToggle { on: win.remLocationOn
                                    onToggled: value => win.remLocationOn = value } } } } }
                Row { width: parent.width; spacing: 8
                    visible: win.editingId.length > 0
                    GlassButton { label: qsTr("Delete"); danger: true
                        onClicked: win.askDelete() }
                    GlassButton { label: qsTr("Duplicate")
                        onClicked: win.duplicateInspector() } }
                Row { width: parent.width; spacing: 8
                    GlassButton { id: insCancelBtn; label: qsTr("Cancel")
                        onClicked: win.requestCloseEditor() }
                    Item { width: Math.max(8, parent.width
                               - insCancelBtn.width - insSaveBtn.width - 16)
                           height: 1 }
                    GlassButton { id: insSaveBtn
                        label: win.editorType === "reminder" ? qsTr("Add Reminder")
                                      : (win.editingId.length > 0 ? qsTr("Save") : qsTr("Add Event"))
                        primary: true; onClicked: win.saveInspector() } }
                Text { visible: Calendar.error.length > 0; text: Calendar.error
                    Accessible.role: Accessible.AlertMessage; Accessible.name: text
                    textFormat: Text.PlainText
                    color: win.calRedText; font.family: Theme.font; font.pixelSize: Theme.callout
                    width: parent.width; wrapMode: Text.Wrap }
            } }


    // ---- picker popover (macOS grammar for Alert/Repeat/etc.) --------
    property string pickerProp: ""
    property var pickerOptions: []
    property var pickerAnchor: null
    property var tzAnchor: null
    function focusPickerSibling(item, dir) {
        var kids = item.parent.children, at = -1, opts = []
        for (var i = 0; i < kids.length; i++)
            if (kids[i].objectName === "localFocus") opts.push(kids[i])
        for (var j = 0; j < opts.length; j++) if (opts[j] === item) at = j
        var n = dir === 0 ? 0 : dir === 99 ? opts.length - 1
              : Math.max(0, Math.min(opts.length - 1, at + dir))
        if (opts[n]) opts[n].forceActiveFocus() }
    function pickerOpts(list) {
        var out = []
        for (var i = 0; i < list.length; i++)
            out.push({ label: list[i], value: list[i] })
        return out
    }
    function openPicker(anchor, prop, options) {
        win.pickerProp = prop; win.pickerOptions = options
        win.pickerAnchor = anchor
        pickerPop.panelHeight = options.length * 32 + 24
        pickerPop.openAt(anchor)
        Qt.callLater(function() {
            var col = pickerPop.contentItem ? pickerPop.contentItem.children[0] : null
            if (!col) return
            for (var i = 0; i < col.children.length; i++)
                if (col.children[i].current) { col.children[i].forceActiveFocus(); return }
            if (col.children.length) col.children[0].forceActiveFocus() })
    }
    GlassPopover { id: pickerPop; panelWidth: 230
        Column { anchors.fill: parent; spacing: 2
            Repeater { model: win.pickerOptions
                Rectangle { id: pickOpt; required property var modelData
                    width: parent.width; height: 30; radius: Theme.radiusRow
                    border.color: pickOpt.activeFocus ? Theme.focusRing
                                                      : "transparent"
                    border.width: pickOpt.activeFocus ? 1 : 0
                    objectName: "localFocus"; activeFocusOnTab: false
                    function activate() {
                        win[win.pickerProp] = pickOpt.modelData.value
                        pickerPop.close()
                        if (win.pickerAnchor) win.pickerAnchor.forceActiveFocus() }
                    Keys.onSpacePressed: pickOpt.activate()
                    Keys.onReturnPressed: pickOpt.activate()
                    Keys.onEnterPressed: pickOpt.activate()
                    Keys.onDownPressed: win.focusPickerSibling(pickOpt, 1)
                    Keys.onUpPressed: win.focusPickerSibling(pickOpt, -1)
                    // No Keys.onHome/End/PageUp/PageDownPressed in
                    // QtQuick: any one fails the whole component
                    // load. Generic dispatch (shell-degraded fix).
                    Keys.onPressed: event => {
                        if (event.key === Qt.Key_Home) { win.focusPickerSibling(pickOpt, 0); event.accepted = true }
                        else if (event.key === Qt.Key_End) { win.focusPickerSibling(pickOpt, 99); event.accepted = true }
                    }
                    Keys.onEscapePressed: { pickerPop.close()
                        if (win.pickerAnchor) win.pickerAnchor.forceActiveFocus() }
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: pickOpt.modelData.label
                    Accessible.checked: pickOpt.current
                    Accessible.onPressAction: pickOpt.activate()
                    readonly property bool current:
                        win.pickerProp === "editorColor"
                            ? win.editorColor === pickOpt.modelData.value
                            : win[win.pickerProp] === pickOpt.modelData.value
                    color: pickOptArea.containsMouse ? Theme.hover : "transparent"
                    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                    Rectangle { visible: pickOpt.modelData.hex !== undefined
                        width: 10; height: 10; radius: 5
                        anchors.left: parent.left; anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        color: pickOpt.modelData.hex || "transparent" }
                    Text { anchors.left: parent.left
                           anchors.leftMargin: pickOpt.modelData.hex !== undefined ? 28 : 12
                           anchors.right: parent.right; anchors.rightMargin: 30
                           anchors.verticalCenter: parent.verticalCenter
                           elide: Text.ElideRight
                           text: pickOpt.modelData.label; color: Theme.text
                           font.family: Theme.font; font.pixelSize: Theme.fontSize }
                    GlassIcon { visible: pickOpt.current; name: "check"
                        width: 13; height: 13; color: win.calRedText
                        anchors.right: parent.right; anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter }
                    GlassTooltip { text: pickOpt.modelData.label; shown: pickOptArea.containsMouse; above: false }
                    MouseArea { id: pickOptArea; anchors.fill: parent
                        hoverEnabled: true
                        onClicked: pickOpt.activate() } } } } }

    // ---- time-zone picker popover (searchable IANA list) --------------
    GlassPopover { id: tzPop; panelWidth: 320; panelHeight: 430
        Column { anchors.fill: parent; spacing: 8
            Field { id: tzSearch; width: parent.width
                search: true; clearButton: true; maximumLength: 100
                label: qsTr("Search city or time zone")
                placeholder: qsTr("Search city or time zone")
                onTextChanged: win.tzQuery = text
                onAccepted: {
                    var hits = win.tzFiltered()
                    if (hits.length > 0) {
                        win.setEditingZone(hits[0].id); tzPop.close() } } }
            Text { visible: win.tzFiltered().length === 0
                text: qsTr("No matching time zone")
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.fontSize; leftPadding: 10 }
            ListView { id: tzList; width: parent.width
                height: parent.height - 48; clip: true
                model: win.tzFiltered()
                delegate: Rectangle { id: tzOpt
                    required property var modelData
                    required property int index
                    width: tzList.width; height: 30; radius: Theme.radiusRow
                    border.color: tzOpt.activeFocus ? Theme.focusRing
                                                    : "transparent"
                    border.width: tzOpt.activeFocus ? 1 : 0
                    objectName: "localFocus"; activeFocusOnTab: false
                    function activate() {
                        win.setEditingZone(tzOpt.modelData.id)
                        tzPop.close()
                        if (win.tzAnchor) win.tzAnchor.forceActiveFocus() }
                    Keys.onSpacePressed: tzOpt.activate()
                    Keys.onReturnPressed: tzOpt.activate()
                    Keys.onEnterPressed: tzOpt.activate()
                    Keys.onDownPressed: tzList.currentIndex = Math.min(tzList.count - 1, tzOpt.index + 1)
                    Keys.onUpPressed: tzList.currentIndex = Math.max(0, tzOpt.index - 1)
                    // No Keys.onHome/End/PageUp/PageDownPressed in
                    // QtQuick: any one fails the whole component
                    // load. Generic dispatch (shell-degraded fix).
                    Keys.onPressed: event => {
                        if (event.key === Qt.Key_Home) { tzList.currentIndex = 0; event.accepted = true }
                        else if (event.key === Qt.Key_End) { tzList.currentIndex = tzList.count - 1; event.accepted = true }
                    }
                    Keys.onEscapePressed: { tzPop.close()
                        if (win.tzAnchor) win.tzAnchor.forceActiveFocus() }
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: tzOpt.modelData.label
                    Accessible.checked: tzOpt.current
                    Accessible.onPressAction: tzOpt.activate()
                    readonly property bool current:
                        win.editingTzid === tzOpt.modelData.id
                    color: tzOptArea.containsMouse ? Theme.hover
                                                   : "transparent"
                    Behavior on color { ColorAnimation {
                        duration: Theme.fadeMs } }
                    Text { anchors.left: parent.left
                           anchors.leftMargin: 12
                           anchors.right: parent.right
                           anchors.rightMargin: 30
                           anchors.verticalCenter: parent.verticalCenter
                           elide: Text.ElideRight
                           text: tzOpt.modelData.label
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.fontSize }
                    GlassIcon { visible: tzOpt.current; name: "check"
                        width: 13; height: 13; color: win.calRedText
                        anchors.right: parent.right
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter }
                    GlassTooltip { text: tzOpt.modelData.label; shown: tzOptArea.containsMouse; above: false }
                    MouseArea { id: tzOptArea; anchors.fill: parent
                        hoverEnabled: true
                        onClicked: tzOpt.activate() } } } } }

    // ---- right-click context menu (FIRST; inspector only after click) ----
    MouseArea { anchors.fill: parent; z: 190; visible: win.ctxOpen
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: win.ctxOpen = false }
    Rectangle { visible: win.ctxOpen; z: 199
        opacity: ctxPanel.opacity
        x: Math.max(6, Math.min(win.ctxX, win.width - 196))
        y: Math.max(6, Math.min(win.ctxY, win.height - 118)) + 6
        width: 188; height: 86; radius: Theme.radiusMenu
        color: Theme.shadowSoft }
    GlassPanel { id: ctxPanel; visible: win.ctxOpen; z: 200
        opacity: win.ctxOpen ? 1 : 0
        scale: win.ctxOpen || Theme.reduceMotion ? 1 : Theme.popoverScaleFrom
        transformOrigin: Item.TopLeft
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs
                    : win.ctxOpen ? Theme.menuInMs : Theme.menuOutMs } }
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0
                    : win.ctxOpen ? Theme.menuInMs : Theme.menuOutMs
            easing.type: Easing.OutCubic } }
        x: Math.max(6, Math.min(win.ctxX, win.width - 196))
        y: Math.max(6, Math.min(win.ctxY, win.height - 118))
        width: 188; height: 86; radius: Theme.radiusMenu; color: Theme.panelColor
        border.color: Theme.hairline; border.width: 1
        Column { anchors.fill: parent; anchors.margins: 6; spacing: 2
            Repeater { model: [
                    { label: qsTr("New Event"), id: "event", icon: "calendar", enabled: true },
                    { label: qsTr("New Reminder"), id: "reminder", icon: "list", enabled: true } ]
                Rectangle { id: ctxRow; required property var modelData
                    required property int index
                    width: parent.width; height: 32; radius: Theme.radiusRow
                    readonly property bool hot: ctxRow.modelData.enabled
                        && win.ctxHighlight === ctxRow.index
                    opacity: ctxRow.modelData.enabled ? 1
                             : Theme.menuDisabledOpacity
                    color: ctxRow.hot ? win.calRed : "transparent"
                    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                    Accessible.role: Accessible.Button
                    Accessible.name: ctxRow.modelData.label
                    Accessible.description: ctxRow.modelData.enabled
                        ? "" : qsTr("Not available")
                    Accessible.onPressAction: if (ctxRow.modelData.enabled) {
                        win.ctxOpen = false
                        win.editorType = ctxRow.modelData.id
                        if (win.viewMode !== "day") win.viewMode = "day"
                        win.selectDate(win.ctxDate)
                        win.openNew(win.ctxDate, win.ctxTime) }
                    GlassIcon { name: ctxRow.modelData.icon; width: 15; height: 15
                        anchors.left: parent.left; anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        color: ctxRow.hot ? "white" : Theme.text }
                    Text { anchors.left: parent.left; anchors.leftMargin: 32
                        anchors.right: parent.right; anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: ctxRow.modelData.label
                        color: ctxRow.hot ? "white" : Theme.text
                        font.family: Theme.font; font.pixelSize: Theme.fontSize }
                    MouseArea { id: ctxArea; anchors.fill: parent; hoverEnabled: true
                        enabled: ctxRow.modelData.enabled
                        onEntered: win.ctxHighlight = ctxRow.index
                        onClicked: {
                            win.ctxOpen = false
                            win.editorType = ctxRow.modelData.id
                            if (win.viewMode !== "day") win.viewMode = "day"
                            win.selectDate(win.ctxDate)
                            win.openNew(win.ctxDate, win.ctxTime) } } } } } }

    // ---- editor sheet -------------------------------------------------
    GlassSheet {
        id: editor
        title: win.editingId.length > 0 ? qsTr("Edit event") : qsTr("New event")
        sheetWidth: 500; sheetHeight: 720
        Flickable { width: parent.width; height: parent.height
                    clip: true; contentHeight: editorCol.implicitHeight
                    boundsBehavior: Flickable.DragAndOvershootBounds
                    flickDeceleration: 2200; maximumFlickVelocity: 4200
        Column { id: editorCol; width: parent.width; spacing: 12
            Field { id: evTitle; width: parent.width
                    label: qsTr("Event title"); clearButton: true
                    maximumLength: 200
                    placeholder: qsTr("Event title")
                    onAccepted: win.saveEvent() }
            Row { width: parent.width; spacing: 10
                Column { width: 140; spacing: 4
                    SectionLabel { text: qsTr("Date"); heading: false; focusTarget: evDate; description: qsTr("Event start date") }
                    Field { id: evDate; width: parent.width; label: qsTr("Start date")
                            kind: "date"; placeholder: "YYYY-MM-DD"
                            onAccepted: win.saveEvent() } }
                Column { width: 140; spacing: 4
                    SectionLabel { text: qsTr("Ends"); heading: false; focusTarget: evEndDate; description: qsTr("Event end date") }
                    Field { id: evEndDate; width: parent.width; label: qsTr("End date")
                            kind: "date"; placeholder: "YYYY-MM-DD"
                            onAccepted: win.saveEvent() } }
                Column { width: parent.width - 300; spacing: 4
                    SectionLabel { text: qsTr("Day"); heading: false; description: qsTr("Day of the event") }
                    Text { height: 30; verticalAlignment: Text.AlignVCenter
                           width: parent.width; elide: Text.ElideRight
                           text: Calendar.dateLabel(evDate.text, "dddd, d MMMM yyyy")
                                 + (evEndDate.text > evDate.text
                                    ? " – " + Calendar.dateLabel(
                                          evEndDate.text, "d MMMM yyyy")
                                      + " · " + qsTr("%1 days").arg(
                                          Calendar.daysBetween(
                                              evDate.text, evEndDate.text) + 1)
                                    : "")
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.fontSize } } }
            Row { width: parent.width; spacing: 10
                Text { width: parent.width - 54; height: 26
                       verticalAlignment: Text.AlignVCenter
                       elide: Text.ElideRight
                       text: qsTr("All day"); color: Theme.text
                       font.family: Theme.font; font.pixelSize: Theme.fontSize }
                GlassToggle { on: win.editorAllDay
                              onToggled: value => win.editorAllDay = value } }
            Row { width: parent.width; spacing: 10
                visible: !win.editorAllDay
                Column { width: (parent.width - 10) / 2; spacing: 4
                    SectionLabel { text: qsTr("Starts"); heading: false; focusTarget: evStart; description: qsTr("Event start time") }
                    Field { id: evStart; width: parent.width; placeholder: "09:00"
                            kind: "time"; label: qsTr("Start time")
                            onAccepted: win.saveEvent() } }
                Column { width: (parent.width - 10) / 2; spacing: 4
                    SectionLabel { text: qsTr("Ends"); heading: false; focusTarget: evEnd; description: qsTr("Event end time") }
                    Field { id: evEnd; width: parent.width; placeholder: "10:00"
                            kind: "time"; label: qsTr("End time")
                            onAccepted: win.saveEvent() } } }
            Column { width: parent.width; spacing: 4
                SectionLabel { text: qsTr("Location"); heading: false; focusTarget: evLocation }
                Field { id: evLocation; width: parent.width
                        label: qsTr("Location"); maximumLength: 200
                        placeholder: qsTr("Add location (optional)")
                        onAccepted: win.saveEvent() } }
            Column { width: parent.width; spacing: 6
                SectionLabel { text: qsTr("Calendar") }
                Row { spacing: 8
                    Repeater { model: win.calendars
                        Rectangle { id: sw; required property var modelData
                            width: 30; height: 30; radius: 15
                            color: sw.modelData.hex
                            border.color: sw.activeFocus ? Theme.text
                                          : win.editorColor === sw.modelData.key
                                          ? Theme.text
                                          : swArea.containsMouse
                                          ? Theme.focusRing : Theme.hairline
                            border.width: sw.activeFocus
                                          || win.editorColor === sw.modelData.key
                                          || swArea.containsMouse ? 2 : 1
                            objectName: "localFocus"; activeFocusOnTab: true
                            Keys.onSpacePressed:
                                win.editorColor = sw.modelData.key
                            Keys.onReturnPressed:
                                win.editorColor = sw.modelData.key
                            Keys.onEnterPressed:
                                win.editorColor = sw.modelData.key
                            GlassIcon { anchors.centerIn: parent; name: "check"
                                   visible: win.editorColor === sw.modelData.key
                                   width: 14; height: 14
                                   color: (0.299 * sw.color.r + 0.587 * sw.color.g
                                           + 0.114 * sw.color.b) > 0.62
                                          ? "#1c1c20" : "white" }
                            MouseArea { id: swArea; anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: { sw.forceActiveFocus()
                                            win.editorColor
                                                = sw.modelData.key } }
                            Accessible.role: Accessible.RadioButton
                            Accessible.name: sw.modelData.name
                            Accessible.checked:
                                win.editorColor === sw.modelData.key
                            Accessible.onPressAction:
                                win.editorColor = sw.modelData.key } }
                    Text { anchors.verticalCenter: parent.verticalCenter
                           textFormat: Text.PlainText
                           text: win.calendars.filter(function(c) {
                               return c.key === win.editorColor })[0].name
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.fontSize } } }
            Column { width: parent.width; spacing: 6
                SectionLabel { text: qsTr("Repeat") }
                GlassSegmented {
                    label: qsTr("Repeat")
width: parent.width
                    options: [{ label: qsTr("Never"), value: "Never" },
                              { label: qsTr("Daily"), value: "Daily" },
                              { label: qsTr("Weekly"), value: "Weekly" },
                              { label: qsTr("Monthly"), value: "Monthly" },
                              { label: qsTr("Yearly"), value: "Yearly" }]
                    value: win.repeatChoice
                    onChanged: value => { win.repeatChoice = value
                                          win.remRepeat = value } }
                Row { width: parent.width; spacing: 8
                      visible: win.repeatChoice !== "Never"
                    Text { anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Every"); color: Theme.text
                        font.family: Theme.font; font.pixelSize: Theme.fontSize }
                    Field { id: evRepeatInterval; width: 56; placeholder: "1"
                        kind: "number"; maxValue: 366
                        label: qsTr("Repeat interval")
                        text: "" + win.repeatInterval
                        onCommitted: win.repeatInterval = parseInt(text, 10)
                        onAccepted: win.saveEvent() }
                    GlassSegmented { label: qsTr("Repeat ends")
                        equalWidths: false
                        options: [{ label: qsTr("Ends never"), value: "Never" },
                                  { label: qsTr("On date"), value: "On date" },
                                  { label: qsTr("After"), value: "After" }]
                        value: win.repeatEnd
                        onChanged: value => win.repeatEnd = value }
                    Field { id: evRepeatUntil; width: 110; placeholder: "YYYY-MM-DD"
                        kind: "date"; label: qsTr("Repeat until")
                        visible: win.repeatEnd === "On date"
                        text: win.repeatUntil
                        onTextChanged: win.repeatUntil = text
                        onAccepted: win.saveEvent() }
                    Field { id: evRepeatCount; width: 56; placeholder: "10"
                        kind: "number"; label: qsTr("Repeat count")
                        visible: win.repeatEnd === "After"
                        text: "" + win.repeatCount
                        onCommitted: win.repeatCount = parseInt(text, 10)
                        onAccepted: win.saveEvent() } }
                Row { spacing: 6; width: parent.width
                      visible: win.repeatChoice !== "Never"
                    GlassIcon { name: "repeat"; width: 13; height: 13
                        anchors.verticalCenter: parent.verticalCenter
                        color: Theme.muted }
                    Text { width: parent.width - 19; wrapMode: Text.Wrap
                        text: Calendar.describeRecurrence(
                                  win.buildRRule(), evDate.text)
                              + (win.repeatChoice === "Weekly"
                                 ? qsTr(" — pick weekdays in the Day inspector.")
                                 : win.repeatChoice === "Monthly"
                                 ? qsTr(" — nth-weekday mode is in the Day inspector.")
                                 : "")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.caption } }
                Column { width: parent.width; spacing: 6
                         visible: win.editingOccurrenceDate.length > 0
                    SectionLabel { text: qsTr("Apply changes to") }
                    GlassSegmented {
                        label: qsTr("Edit scope")
width: parent.width
                        options: [{ label: qsTr("This event"), value: "occurrence" },
                                  { label: qsTr("Following"), value: "following" },
                                  { label: qsTr("All events"), value: "series" }]
                        value: win.editScope
                        onChanged: value => {
                            win.editScope = value
                            win.applyScopeDate(value) } } } }
            Column { width: parent.width; spacing: 4
                Row { width: parent.width; spacing: 10
                    Text { width: 74; height: 26
                        verticalAlignment: Text.AlignVCenter
                        text: qsTr("Time Zone"); color: Theme.text
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    Rectangle { id: sheetTz; width: 230; height: 26; radius: Theme.radiusRow
                        color: sheetTzArea.containsMouse
                               ? Theme.selection : Theme.capsule
                        border.color: sheetTz.activeFocus ? Theme.focusRing
                                                          : "transparent"
                        border.width: sheetTz.activeFocus ? 1 : 0
                        objectName: "localFocus"; activeFocusOnTab: true
                        Keys.onSpacePressed: win.openTzPicker(sheetTz)
                        Keys.onReturnPressed: win.openTzPicker(sheetTz)
                        Keys.onEnterPressed: win.openTzPicker(sheetTz)
                        Text { anchors.centerIn: parent
                            text: Calendar.timeZoneLabel(win.editingTzid)
                            color: Theme.text; font.family: Theme.font
                            font.pixelSize: Theme.callout; elide: Text.ElideRight
                            width: parent.width - 36
                            horizontalAlignment: Text.AlignHCenter }
                        // Pop-up affordance: trigger read as a static
                        // capsule with no hint it opens a picker.
                        GlassIcon { name: "chevron-down"; width: 11; height: 11
                            anchors.right: parent.right; anchors.rightMargin: 5
                            anchors.verticalCenter: parent.verticalCenter
                            color: Theme.muted }
                        MouseArea { id: sheetTzArea; anchors.fill: parent
                            hoverEnabled: true
                            onClicked: { sheetTz.forceActiveFocus()
                                         win.openTzPicker(sheetTz) } }
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Time Zone: %1")
                            .arg(Calendar.timeZoneLabel(win.editingTzid))
                        Accessible.onPressAction:
                            win.openTzPicker(sheetTz) } }
                Text { width: parent.width; wrapMode: Text.Wrap
                    visible: win.tzNote().length > 0
                    text: win.tzNote()
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: Theme.caption } }
            Column { width: parent.width; spacing: 6
                Row { width: parent.width; spacing: 10
                    Text { width: 44; height: 26
                        verticalAlignment: Text.AlignVCenter
                        text: qsTr("Alert"); color: Theme.text
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    Rectangle { id: sheetAlert; width: 180; height: 26; radius: Theme.radiusRow
                        color: sheetAlertArea.containsMouse
                               ? Theme.selection : Theme.capsule
                        border.color: sheetAlert.activeFocus ? Theme.focusRing
                                                             : "transparent"
                        border.width: sheetAlert.activeFocus ? 1 : 0
                        objectName: "localFocus"; activeFocusOnTab: true
                        function open() {
                            win.openPicker(sheetAlert, "alertChoice",
                                win.pickerOpts(win.alertOptions)) }
                        Keys.onSpacePressed: sheetAlert.open()
                        Keys.onReturnPressed: sheetAlert.open()
                        Keys.onEnterPressed: sheetAlert.open()
                        Text { anchors.centerIn: parent
                            text: win.alertChoice
                            color: Theme.text; font.family: Theme.font
                            font.pixelSize: Theme.callout; elide: Text.ElideRight
                            width: parent.width - 36
                            horizontalAlignment: Text.AlignHCenter }
                        // Pop-up affordance: trigger read as a static
                        // capsule with no hint it opens a picker.
                        GlassIcon { name: "chevron-down"; width: 11; height: 11
                            anchors.right: parent.right; anchors.rightMargin: 5
                            anchors.verticalCenter: parent.verticalCenter
                            color: Theme.muted }
                        MouseArea { id: sheetAlertArea; anchors.fill: parent
                            hoverEnabled: true
                            onClicked: { sheetAlert.forceActiveFocus()
                                         sheetAlert.open() } }
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Alert: %1")
                            .arg(win.alertChoice)
                        Accessible.onPressAction: sheetAlert.open() }
                    Text { width: parent.width - 254
                        anchors.verticalCenter: parent.verticalCenter
                        wrapMode: Text.Wrap
                        text: win.alertDaemonOn
                              ? qsTr("Fires as a notification, even when Calendar is closed.")
                              : qsTr("Alert service isn't running — alerts won't fire.")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.caption } } }
            Column { width: parent.width; spacing: 6
                SectionLabel { text: qsTr("Notes") }
                Rectangle { width: parent.width; height: 60
                            radius: Theme.radiusCard; color: Theme.capsule
                            border.color: evNotes.activeFocus
                                          ? Theme.focusRing : Theme.hairline
                            border.width: 1
                    TextEdit { id: evNotes; anchors.fill: parent
                               Accessible.role: Accessible.EditableText
                               Accessible.name: qsTr("Notes")
                               anchors.margins: 10; clip: true
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               wrapMode: TextEdit.Wrap }
                    Text { visible: evNotes.text.length === 0
                           anchors.top: parent.top; anchors.left: parent.left
                           anchors.margins: 10; text: qsTr("Add notes (optional)")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.fontSize } } }
            Text { visible: Calendar.error.length > 0
                   textFormat: Text.PlainText
                   text: Calendar.error; color: win.calRedText
                   font.family: Theme.font; font.pixelSize: Theme.callout
                   width: parent.width; wrapMode: Text.Wrap }
            Row { width: parent.width; spacing: 8
                GlassButton { label: qsTr("Delete"); danger: true
                              visible: win.editingId.length > 0
                              onClicked: win.askDelete() }
                Item { width: parent.width - (win.editingId.length > 0 ? 320 : 220)
                       height: 1 }
                GlassButton { label: qsTr("Cancel"); onClicked: win.requestCloseEditor() }
                GlassButton { label: win.editingId.length > 0
                                     ? qsTr("Save") : qsTr("Add event")
                              primary: true; onClicked: win.saveEvent() } }
        } }
    }

    // ---- calendar account sheet (mac sheet grammar) -------------------
    GlassSheet {
        id: accountSheet
        title: qsTr("Calendar Accounts")
        sheetWidth: 500; sheetHeight: 660
        Flickable { width: parent.width; height: parent.height
                    clip: true; contentHeight: acctCol.implicitHeight
                    boundsBehavior: Flickable.DragAndOvershootBounds
                    flickDeceleration: 2200; maximumFlickVelocity: 4200
            Column { id: acctCol; width: parent.width; spacing: 12
                Text { width: parent.width; wrapMode: Text.Wrap
                       text: qsTr("Connect a CalDAV account (Nextcloud, iCloud, Fastmail, Radicale…). Calendars, invitations and replies sync both ways; local calendars stay on this device.")
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.fontSize }
                Column { width: parent.width; spacing: 4
                    SectionLabel { text: qsTr("Server"); heading: false; focusTarget: acctServer; enabled: !Calendar.syncing }
                    Field { id: acctServer; width: parent.width; label: qsTr("Server")
                            maximumLength: 500; enabled: !Calendar.syncing
                            inputMethodHints: Qt.ImhUrlCharactersOnly
                                              | Qt.ImhNoAutoUppercase
                            placeholder: "https://caldav.example.com"
                            onAccepted: win.connectAccount() } }
                Text { width: parent.width; wrapMode: Text.Wrap
                       visible: acctServer.text.indexOf("http://") === 0
                       text: qsTr("This address uses plain http — the password and your events would travel unencrypted, so Connect will refuse it unless the server is on this device. Use the https address.")
                       color: win.calRedText; font.family: Theme.font
                       font.pixelSize: Theme.caption }
                Row { width: parent.width; spacing: 10
                    Column { width: (parent.width - 10) / 2; spacing: 4
                        SectionLabel { text: qsTr("Username"); heading: false; focusTarget: acctUser; enabled: !Calendar.syncing }
                        Field { id: acctUser; width: parent.width; label: qsTr("Username")
                                maximumLength: 200; enabled: !Calendar.syncing
                                inputMethodHints: Qt.ImhNoAutoUppercase
                                                  | Qt.ImhNoPredictiveText
                                placeholder: qsTr("username")
                                onAccepted: win.connectAccount() } }
                    Column { width: (parent.width - 10) / 2; spacing: 4
                        SectionLabel { text: qsTr("Email (for invitations)"); heading: false; focusTarget: acctEmail; enabled: !Calendar.syncing }
                        Field { id: acctEmail; width: parent.width; label: qsTr("Email")
                                maximumLength: 254; enabled: !Calendar.syncing
                                inputMethodHints: Qt.ImhEmailCharactersOnly
                                                  | Qt.ImhNoAutoUppercase
                                placeholder: "you@example.com"
                                onAccepted: win.connectAccount() } } }
                Column { width: parent.width; spacing: 4
                    SectionLabel { text: qsTr("Password"); heading: false; focusTarget: acctPassword; enabled: !Calendar.syncing }
                    Field { id: acctPassword; width: parent.width; label: qsTr("Password")
                            echoMode: TextInput.Password
                            maximumLength: 256; enabled: !Calendar.syncing
                            inputMethodHints: Qt.ImhHiddenText
                                              | Qt.ImhSensitiveData
                                              | Qt.ImhNoPredictiveText
                            description: Calendar.accountConfigured
                                ? qsTr("Protected password field. Leave blank to keep the current password")
                                : qsTr("Protected password field")
                            placeholder: Calendar.accountConfigured
                                         ? qsTr("Leave blank to keep the current password")
                                         : qsTr("Password or app password")
                            onAccepted: win.connectAccount() }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           text: qsTr("Password storage: %1.").arg(Calendar.passwordSource)
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.caption } }
                Text { width: parent.width; wrapMode: Text.Wrap
                       textFormat: Text.PlainText
                       visible: Calendar.syncError.length > 0
                       text: Calendar.syncError; color: win.calRedText
                       font.family: Theme.font; font.pixelSize: Theme.callout }
                Text { width: parent.width; wrapMode: Text.Wrap
                       textFormat: Text.PlainText
                       visible: Calendar.accountConfigured
                       text: Calendar.syncStatus; color: Theme.muted
                       font.family: Theme.font; font.pixelSize: Theme.callout }
                Column { width: parent.width; spacing: 6
                         visible: Calendar.remoteCalendars.length > 0
                    SectionLabel { text: qsTr("Calendars — new events go to the ticked one") }
                    Repeater { model: Calendar.remoteCalendars
                        Rectangle { id: acctCal; required property var modelData
                            width: parent.width; height: 34; radius: Theme.radiusRow
                            color: acctCalArea.containsMouse ? Theme.hover
                                                             : Theme.capsule
                            border.color: acctCal.activeFocus
                                          ? Theme.focusRing : Theme.hairline
                            border.width: acctCal.activeFocus ? 1 : 1
                            objectName: "localFocus"; activeFocusOnTab: true
                            Keys.onSpacePressed:
                                Calendar.setDefaultCalendar(
                                    acctCal.modelData.href)
                            Keys.onReturnPressed:
                                Calendar.setDefaultCalendar(
                                    acctCal.modelData.href)
                            Keys.onEnterPressed:
                                Calendar.setDefaultCalendar(
                                    acctCal.modelData.href)
                            Accessible.role: Accessible.RadioButton
                            Accessible.name: acctCal.modelData.name
                            Accessible.description:
                                qsTr("Make default calendar")
                            Accessible.checked:
                                Calendar.defaultCalendarHref
                                === acctCal.modelData.href
                            Accessible.onPressAction:
                                Calendar.setDefaultCalendar(
                                    acctCal.modelData.href)
                            Rectangle { width: 12; height: 12; radius: 6
                                anchors.left: parent.left; anchors.leftMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                color: acctCal.modelData.color
                                       ? acctCal.modelData.color : "#0a84ff"
                                border.color: Theme.hairline; border.width: 1 }
                            Text { anchors.left: parent.left; anchors.leftMargin: 34
                                   textFormat: Text.PlainText
                                   anchors.right: parent.right
                                   anchors.rightMargin: 34
                                   anchors.verticalCenter: parent.verticalCenter
                                   elide: Text.ElideRight
                                   text: acctCal.modelData.name
                                         + (acctCal.modelData.components
                                            && acctCal.modelData.components.length > 0
                                            ? "  ·  " + acctCal.modelData.components.join(", ")
                                            : "")
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            GlassIcon { name: "check"; width: 14; height: 14
                                anchors.right: parent.right; anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                color: win.calRedText
                                visible: Calendar.defaultCalendarHref
                                         === acctCal.modelData.href }
                            MouseArea { id: acctCalArea; anchors.fill: parent
                                hoverEnabled: true
                                onClicked: { acctCal.forceActiveFocus()
                                    Calendar.setDefaultCalendar(
                                        acctCal.modelData.href) } } } } }
                Column { width: parent.width; spacing: 6
                         visible: Calendar.conflicts.length > 0
                    SectionLabel { text: qsTr("Sync conflicts — changed here and on the server") }
                    Repeater { model: Calendar.conflicts
                        Rectangle { id: conflictCard; required property var modelData
                            width: parent.width; radius: Theme.radiusMedia
                            height: conflictCol.implicitHeight + 16
                            color: Theme.capsule
                            border.color: win.calRedText; border.width: 1
                            Column { id: conflictCol; spacing: 4
                                anchors.left: parent.left; anchors.right: parent.right
                                anchors.top: parent.top; anchors.margins: 8
                                Text { width: parent.width; wrapMode: Text.Wrap
                                       textFormat: Text.PlainText
                                       text: conflictCard.modelData.title
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       font.weight: Font.DemiBold }
                                Text { width: parent.width; wrapMode: Text.Wrap
                                       text: conflictCard.modelData.conflictKind === "deleted"
                                             ? qsTr("Deleted on the server, edited here.")
                                             : qsTr("Edited here and on the server since the last sync.")
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.caption }
                                Row { spacing: 8; topPadding: 4
                                    GlassButton { label: qsTr("Keep Mine")
                                        onClicked: Calendar.resolveConflict(
                                            conflictCard.modelData.id, true) }
                                    GlassButton { label: qsTr("Keep Server")
                                        onClicked: Calendar.resolveConflict(
                                            conflictCard.modelData.id, false) } } } } } }
                Column { width: parent.width; spacing: 6
                    SectionLabel { text: qsTr("iCalendar file (.ics)") }
                    Field { id: icsPath; width: parent.width; label: qsTr("iCalendar file path")
                            maximumLength: 1024
                            inputMethodHints: Qt.ImhNoAutoUppercase
                                              | Qt.ImhNoPredictiveText
                            text: "~/Documents/Vision-Calendar.ics"
                            placeholder: "~/Documents/Vision-Calendar.ics" }
                    Row { spacing: 8
                        GlassButton { label: qsTr("Export…")
                                      onClicked: win.exportIcs() }
                        GlassButton { label: qsTr("Import…")
                                      onClicked: win.importIcs() } }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           text: win.icsStatus.length > 0 ? win.icsStatus
                               : qsTr("Export writes every event (recurrence included) to the file above and never overwrites — a taken name takes the next number. Import adds the file's events as local copies; duplicates are skipped.")
                           color: win.icsFailed ? win.calRedText : Theme.muted
                           font.family: Theme.font
                           font.pixelSize: Theme.caption; lineHeight: 1.3 } }
                Row { width: parent.width; spacing: 8
                    GlassButton { label: qsTr("Remove Account"); danger: true
                                  visible: Calendar.accountConfigured
                                  onClicked: { Calendar.removeAccount()
                                               accountSheet.close() } }
                    Item { width: Math.max(1, parent.width
                        - (Calendar.accountConfigured ? 430 : 280)); height: 1 }
                    GlassButton { label: qsTr("Cancel")
                                  onClicked: accountSheet.close() }
                    GlassButton { label: Calendar.syncing ? qsTr("Syncing…")
                                                          : qsTr("Connect & Sync")
                                  primary: true; enabled: !Calendar.syncing
                                  onClicked: win.connectAccount() } }
            } }
    }
    GlassContextMenu { id: fieldEditMenu
        onTriggered: (index, id) => {
            var f = win._editField
            if (!f) return
            f.forceFocus()
            if (id === "cut") f.cut()
            else if (id === "copy") f.copy()
            else if (id === "paste") f.paste()
            else if (id === "selectAll") f.selectAll()
        } }
    GlassDialog {
        id: discardDialog
        title: qsTr("Discard unsaved changes?")
        message: qsTr("This event has unsaved changes.")
        confirmLabel: qsTr("Discard"); cancelLabel: qsTr("Keep Editing")
        onConfirmed: win.runPending() }
    // Event menu: existing Edit/Duplicate/Delete only (F5)
    MouseArea { anchors.fill: parent; z: 210; visible: win.eventMenuOpen
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: win.eventMenuOpen = false }
    GlassPanel { visible: win.eventMenuOpen; z: 211
        x: Math.max(6, Math.min(win.eventMenuX, win.width - 196))
        y: Math.max(6, Math.min(win.eventMenuY, win.height - 130))
        width: 188; height: 118; radius: Theme.radiusMenu
        color: Theme.panelColor
        Column { anchors.fill: parent; anchors.margins: 6; spacing: 2
            GlassButton { width: parent.width; label: qsTr("Edit")
                onClicked: { win.eventMenuOpen = false; win.openEdit(win.eventMenuEv) } }
            GlassButton { width: parent.width; label: qsTr("Duplicate")
                onClicked: { win.eventMenuOpen = false
                    win.openEdit(win.eventMenuEv); win.duplicateInspector() } }
            GlassButton { width: parent.width; label: qsTr("Delete"); danger: true
                onClicked: { win.eventMenuOpen = false
                    win.openEdit(win.eventMenuEv); win.askDelete() } } } }
    GlassDialog {
        id: deleteDialog
        destructive: true
        title: win.pendingDeleteScope === "occurrence"
               ? qsTr("Delete this occurrence?")
               : win.pendingDeleteScope === "following"
               ? qsTr("Delete this and following events?")
               : qsTr("Delete this event?")
        message: win.pendingDeleteScope === "occurrence"
               ? qsTr("Only this occurrence is removed; the rest of the series stays. This cannot be undone.")
               : win.pendingDeleteScope === "following"
               ? qsTr("This occurrence and every later one are removed; earlier occurrences stay. This cannot be undone.")
               : qsTr("The event is removed from this device. This cannot be undone.")
        confirmLabel: qsTr("Delete"); cancelLabel: qsTr("Cancel")
        onConfirmed: Calendar.removeEventEx(win.pendingDeleteId,
                                            win.pendingDeleteScope,
                                            win.pendingDeleteOccurrence)
    }
}
