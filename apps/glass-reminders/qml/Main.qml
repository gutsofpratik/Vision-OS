pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassReminders

// Reminders — Tahoe grammar: transparent unified toolbar with grouped
// icon capsules, floating glass sidebar (smart-list cards + My Lists),
// coloured title1 list title, grouped inset rows with selection pill,
// inspector as grouped cards with segmented priority/due controls.
// Persisted locally as JSON via the Reminders backend; due state
// shows in-app. Original design.
GlassWindow {
    id: win
    width: 1040; height: 680; minimumWidth: 960; minimumHeight: 580
    visible: true; title: qsTr("Reminders")
    color: "transparent" // Liquid Glass body from GlassWindow
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
        var st = Reminders.initialState()
        if (st === "new") win.openInspector(null)
        else if (st === "inspector") {
            var rows = Reminders.filtered("all", "", "")
            if (rows.length > 0) win.openInspector(rows[0])
            else win.openInspector(null) }
        else if (st === "today" || st === "scheduled" || st === "all"
                 || st === "flagged" || st === "completed")
            win.mode = st
        else if (st === "list" && Reminders.lists.length > 0) {
            win.mode = "list"; win.selectedListId = Reminders.lists[0].id }
    }

    property string mode: "today"      // today|scheduled|all|flagged|completed|list
    property string selectedListId: ""
    property string searchQuery: ""
    property string selectedId: ""

    // Reminder inspector state (editingId "" + creating = new reminder).
    property bool inspectorOpen: false
    property bool creating: false
    property string editingId: ""
    property int editPriority: 0
    property bool editFlagged: false
    property string editListId: ""
    property bool editDateOn: false
    property bool editTimeOn: false
    property string editRepeat: "Never"
    property string editEarly: "None"
    property string sortMode: "due"   // due | title | priority
    property string ctxId: ""
    property real ctxX: 0; property real ctxY: 0; property bool ctxOpen: false
    property bool clearConfirmOpen: false
    property string pendingDeleteId: ""
    property string pendingDeleteTitle: ""
    function askDelete(id, title) {
        win.pendingDeleteId = id; win.pendingDeleteTitle = title || ""
        deleteDialog.open()
    }

    // List editor state (in the sidebar).
    property bool listEditorOpen: false
    property string editingListId: ""  // "" = new list
    property string editListColor: "#0a84ff"
    readonly property var palette: ["#0a84ff", "#ff453a", "#ff9f0a", "#ffd60a",
                                    "#30d158", "#64d2ff", "#bf5af2", "#ff375f",
                                    "#98989f"]
    readonly property var smartLists: [
        { id: "today", label: qsTr("Today"), icon: "calendar", color: "#0a84ff" },
        { id: "scheduled", label: qsTr("Scheduled"), icon: "clock", color: "#ff453a" },
        { id: "all", label: qsTr("All"), icon: "list", color: "#636366" },
        { id: "flagged", label: qsTr("Flagged"), icon: "star", color: "#ff9f0a" }
    ]

    function countFor(id) {
        return id === "today" ? Reminders.todayCount
             : id === "scheduled" ? Reminders.scheduledCount
             : id === "flagged" ? Reminders.flaggedCount
             : id === "completed" ? Reminders.completedCount
             : Reminders.allCount
    }
    function currentTitle() {
        if (win.mode === "list") {
            for (var i = 0; i < Reminders.lists.length; ++i)
                if (Reminders.lists[i].id === win.selectedListId)
                    return Reminders.lists[i].name
            return qsTr("Reminders")
        }
        for (var j = 0; j < win.smartLists.length; ++j)
            if (win.smartLists[j].id === win.mode) return win.smartLists[j].label
        return qsTr("Completed")
    }
    function currentColor() {
        if (win.mode === "list") {
            for (var i = 0; i < Reminders.lists.length; ++i)
                if (Reminders.lists[i].id === win.selectedListId)
                    return Reminders.lists[i].color
            return Theme.accent
        }
        for (var j = 0; j < win.smartLists.length; ++j)
            if (win.smartLists[j].id === win.mode) return win.smartLists[j].color
        return "#98989f"
    }
    function firstListId() {
        return Reminders.lists.length > 0 ? Reminders.lists[0].id : ""
    }
    function defaultListId() {
        return win.mode === "list" && win.selectedListId.length > 0
            ? win.selectedListId : win.firstListId()
    }
    function quickAdd() {
        var title = quickField.text.trim()
        if (title.length === 0) return
        var due = win.mode === "today" ? Reminders.dueToday()
                : win.mode === "scheduled" ? Reminders.dueTomorrow() : ""
        Reminders.addItem(title, due, 0, win.defaultListId(),
                          win.mode === "flagged", "")
        if (!Reminders.error) quickField.text = ""
    }
    function openInspector(item) {
        win.creating = !item
        win.editingId = item ? item.id : ""
        win.selectedId = item ? item.id : ""
        titleField.text = item ? item.title : ""
        notesField.text = item ? (item.notes || "") : ""
        dueField.text = item ? (item.due || "")
            : win.mode === "today" ? Reminders.dueToday()
            : win.mode === "scheduled" ? Reminders.dueTomorrow() : ""
        win.editPriority = item ? item.priority : 0
        win.editFlagged = item ? item.flagged : win.mode === "flagged"
        win.editListId = item ? item.listId : win.defaultListId()
        win.editDateOn = dueField.text.length >= 10
        win.editTimeOn = dueField.text.length > 10
        win.editRepeat = item && item.repeat ? item.repeat : "Never"
        win.editEarly = item && item.early ? item.early : "None"
        locationField.text = item ? (item.location || "") : ""
        tagsField.text = item ? (item.tags || "") : ""
        urlField.text = item ? (item.url || "") : ""
        win.inspectorOpen = true
        titleField.forceActiveFocus()
    }
    function composedDue() {
        if (!win.editDateOn) return ""
        var d = dueField.text.substring(0, 10)
        if (d.length < 10) return dueField.text
        return win.editTimeOn && dueField.text.length > 10
            ? dueField.text : d
    }
    function saveInspector() {
        var id = win.editingId
        if (win.creating)
            id = Reminders.addItem(titleField.text, win.composedDue(),
                              win.editPriority, win.editListId,
                              win.editFlagged, notesField.text)
        else
            Reminders.updateItem(win.editingId, titleField.text,
                                 win.composedDue(), win.editPriority,
                                 win.editListId, win.editFlagged,
                                 notesField.text)
        if (!Reminders.error && id.length > 0)
            Reminders.setItemExtras(id, win.editRepeat, win.editEarly,
                                    locationField.text, tagsField.text,
                                    urlField.text)
        if (!Reminders.error) win.inspectorOpen = false
    }
