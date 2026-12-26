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
    sidebarPaneWidth: sidebarItem.width
    // True when no control holds keyboard focus (root item / no
    // Accessible role), so bare-key shortcuts may fire; a focused
    // button/field/segmented owns Space/Return/arrows instead
    // (Shortcut otherwise wins over the focused item's Keys).
    function focusIsBare() { return win.roleOf(win.activeFocusItem)
                                    === Accessible.NoRole }
    // batch937 (Testing batch933): dialog gate, row-focus test,
    // roving row focus, menu keyboard, AT row summary.
    function anyDialogShown() {
        return deleteDialog.shown || clearDialog.shown
            || discardDialog.shown || deleteListDialog.shown
            || deleteSmartDialog.shown || deleteSubDialog.shown
            || clearSubDialog.shown }
    function focusInSelectedRow() {
        var it = win.activeFocusItem
        while (it) {
            if (it.isRemRow === true)
                return it.reminderId === win.selectedId
            it = it.parent }
        return false }
    function focusRowAt(i) {
        if (i < 0 || i >= rowsRepeater.count) return
        var row = rowsRepeater.itemAt(i)
        if (row) row.forceActiveFocus() }
    function focusMenuItem(rep, i) {
        if (!rep || rep.count === 0) return
        var idx = ((i % rep.count) + rep.count) % rep.count
        for (var k = 0; k < rep.count; ++k) {
            var it = rep.itemAt((idx + k) % rep.count)
            if (it && it.rowEnabled !== false) {
                it.forceActiveFocus(); return } } }
    function menuKey(event, rep, idx) {
        if (event.key === Qt.Key_Down) {
            win.focusMenuItem(rep, idx + 1); event.accepted = true }
        else if (event.key === Qt.Key_Up) {
            win.focusMenuItem(rep, idx - 1); event.accepted = true }
        else if (event.key === Qt.Key_Home) {
            win.focusMenuItem(rep, 0); event.accepted = true }
        else if (event.key === Qt.Key_End) {
            win.focusMenuItem(rep, rep.count - 1); event.accepted = true }
        else if (event.text.length === 1
                 && event.text.toLowerCase() >= "a"
                 && event.text.toLowerCase() <= "z") {
            for (var k = 1; k <= rep.count; ++k) {
                var it = rep.itemAt((idx + k) % rep.count)
                if (it && it.Accessible.name
                        && it.Accessible.name.toLowerCase()
                               .indexOf(event.text.toLowerCase()) === 0) {
                    win.focusMenuItem(rep, (idx + k) % rep.count)
                    event.accepted = true; return } } } }
    function rowSummary(m) {
        var parts = []
        if (m.done) parts.push(qsTr("completed"))
        if (m.priority > 0)
            parts.push(qsTr("priority %1").arg(
                ["", "!", "!!", "!!!"][m.priority]))
        if (m.flagged) parts.push(qsTr("flagged"))
        if (m.listName) parts.push(m.listName)
        if (m.dueLabel) parts.push(m.dueLabel)
        if (m.subtaskTotal > 0)
            parts.push(qsTr("%1 of %2 subtasks completed")
                           .arg(m.subtaskDone).arg(m.subtaskTotal))
        if (m.subtaskOverdue > 0)
            parts.push(qsTr("%1 subtasks overdue").arg(m.subtaskOverdue))
        if (m.notes) parts.push(m.notes)
        return parts.join(", ") }
    function repeatLabel(v) {
        return ({ "Never": qsTr("Never"), "Daily": qsTr("Daily"),
                  "Weekly": qsTr("Weekly"), "Monthly": qsTr("Monthly"),
                  "Yearly": qsTr("Yearly") })[v] || v }
    function earlyLabel(v) {
        return ({ "None": qsTr("None"),
                  "5 minutes before": qsTr("5 minutes before"),
                  "15 minutes before": qsTr("15 minutes before"),
                  "1 hour before": qsTr("1 hour before"),
                  "1 day before": qsTr("1 day before") })[v] || v }
    property string inspectorSnapshot: ""
    property string listSnapshot: ""
    property string smartSnapshot: ""
    property string pendingDiscardKind: ""
    property var pendingDiscardAction: null
    property var ctxInvoker: null
    property string quickFeedback: ""
    property string pendingSubId: ""
    property string pendingSubTitle: ""
    function inspectorState() {
        return JSON.stringify([titleField.text, notesField.text,
            dueField.text, win.editPriority, win.editFlagged,
            win.editListId, win.editDateOn, win.editTimeOn,
            win.editRepeat, win.editEarly, locationField.text,
            tagsField.text, urlField.text]) }
    function inspectorDirty() {
        return win.inspectorOpen && win.inspectorSnapshot.length > 0
            && win.inspectorState() !== win.inspectorSnapshot }
    function askDiscard(kind, action) {
        win.pendingDiscardKind = kind
        win.pendingDiscardAction = action
        discardDialog.open() }
    function requestCloseInspector() {
        if (win.inspectorDirty())
            win.askDiscard("inspector", function() {
                win.inspectorSnapshot = ""; win.inspectorOpen = false })
        else { win.inspectorSnapshot = ""; win.inspectorOpen = false } }
    function listState() {
        return JSON.stringify([listNameField.text, win.editListColor]) }
    function requestCloseListEditor() {
        if (win.listEditorOpen && win.listSnapshot.length > 0
                && win.listState() !== win.listSnapshot)
            win.askDiscard("list", function() {
                win.listSnapshot = ""; win.listEditorOpen = false })
        else { win.listSnapshot = ""; win.listEditorOpen = false } }
    function smartState() {
        return JSON.stringify([smartNameField.text, smartTagField.text,
            win.smartColor, win.smartFlagged, win.smartCompleted,
            win.smartPriority, win.smartDueMode, win.smartListId]) }
    function requestCloseSmartEditor() {
        if (win.smartEditorOpen && win.smartSnapshot.length > 0
                && win.smartState() !== win.smartSnapshot)
            win.askDiscard("smart", function() {
                win.smartSnapshot = ""; win.smartEditorOpen = false })
        else { win.smartSnapshot = ""; win.smartEditorOpen = false } }
    function closeCtx() {
        win.ctxOpen = false
        if (win.ctxInvoker) win.ctxInvoker.forceActiveFocus() }
    function roleOf(item: Item): int {
        // qmllint disable plugin
        return item ? item.Accessible.role : Accessible.NoRole
        // qmllint enable plugin
    }
    width: 1040; height: 680; minimumWidth: 860; minimumHeight: 540
    visible: true; title: qsTr("Reminders")
    color: "transparent" // Liquid Glass body from GlassWindow
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        win.sidebarOpen = Reminders.setting("sidebar", "1") === "1"
        // Blocking D-Bus ListNames after first paint (perf Dec 23)
        Qt.callLater(function() {
            win.notifyDaemonOn = Reminders.notificationDaemonRunning() })
        var st = Reminders.initialState()
        if (st === "new") win.openInspector(null)
        else if (st === "inspector" || st === "subtasks"
                 || st === "subdrag") {
            var rows = Reminders.filtered("all", "", "")
            var pick = null
            if (st !== "inspector")
                for (var i = 0; i < rows.length; ++i)
                    if (rows[i].subtaskTotal
                            >= (st === "subdrag" ? 2 : 1)) {
                        pick = rows[i]; break }
            if (!pick && rows.length > 0) pick = rows[0]
            if (pick) win.openInspector(pick)
            else win.openInspector(null)
            if (st === "subdrag" && pick) { // QA: drag in flight
                var subs = win.inspectorSubtasks()
                if (subs.length >= 2) {
                    win.subDragId = subs[0].id
                    win.subDragSrcIndex = 0
                    win.subDropBoundary = subs.length
                    win.subDragging = true } } }
        else if (st === "today" || st === "scheduled" || st === "all"
                 || st === "flagged" || st === "completed")
            win.mode = st
        else if (st === "list" && Reminders.lists.length > 0) {
            win.mode = "list"; win.selectedListId = Reminders.lists[0].id }
        else if (st === "smart" && Reminders.smartLists.length > 0) {
            win.mode = "smart"
            win.selectedSmartId = Reminders.smartLists[0].id }
        else if (st === "smart-edit")
            win.openSmartEditor(Reminders.smartLists.length > 0
                                ? Reminders.smartLists[0] : null)
        else if (st === "quick") // QA: NL quick-add preview state
            quickField.text = "Buy milk tomorrow 9am flagged #groceries"
        else if (st === "reorder") { // QA: manual order + drag handle
            win.mode = "all"
            var allRows = win.visibleRows()
            if (allRows.length > 0) win.selectedId = allRows[0].id
        }
    }

    // Sidebar visibility (toolbar toggle + Ctrl+Alt+S), persisted
    // across launches; default shown, mac Reminders grammar.
    property bool sidebarOpen: true
    function toggleSidebar() {
        win.sidebarOpen = !win.sidebarOpen
        Reminders.setSetting("sidebar", win.sidebarOpen ? "1" : "0") }
    property string mode: "today"      // today|scheduled|all|flagged|completed|list|smart
    property string selectedListId: ""
    property string selectedSmartId: ""
    property string searchQuery: ""
    property string selectedId: ""

    // Reminder inspector state (editingId "" + creating = new reminder).
    property bool inspectorOpen: false
    // Small-text steps: Theme.danger (3.6:1 light) and raw orange
    // #ff9f0a (1.9:1 light) both miss 4.5:1 as text; fills/icons
    // on coloured discs keep the raw hues.
    // Shared danger-as-text step (was a local #ff7076/#c62f35 copy).
    readonly property color dangerText: Theme.dangerText
    readonly property color warningText: Theme.dark ? "#ff9f0a"
                                                    : "#a85b00"
    property bool creating: false
    property string editingId: ""
    property int editPriority: 0
    property bool editFlagged: false
    property string editListId: ""
    property bool editDateOn: false
    property bool editTimeOn: false
    property string editRepeat: "Never"
    property string editEarly: "None"
    // True only when glass-remindd actually owns its D-Bus name
    // (checked via ListNames, never activating it); the inspector
    // caption labels honestly whether notifications will fire.
    property bool notifyDaemonOn: false
    // Manual is the default ordering (macOS grammar): drag the
    // grip handle or Ctrl+Up/Down to reorder, persisted as
    // sortOrder. Due/Title/Priority are view sorts -- manual order
    // is kept underneath but cannot be edited while one is active
    // (handles hide, the subtitle says so; never a fake drag).
    property string sortMode: "manual" // manual | due | title | priority
    // Drag-reorder state (main list, manual sort, no search).
    property string dragId: ""
    property int dragSrcIndex: -1
    property int dropBoundary: -1  // insertion point 0..rowCount
    property real dropIndicatorY: 0
    property bool dragging: false
    property real dragStartY: 0   // rowsCol coords at press
    property real dragPointerY: 0 // rowsCol coords, latest move
    property real dragViewportY: 0 // Flickable coords, for autoscroll
    property string editingSubtaskId: ""  // inline rename in inspector
    property bool focusSubtaskOnOpen: false
    // Subtask drag-reorder state (inspector checklist; the hover
    // chevrons stay as the keyboard/accessibility twin).
    property string subDragId: ""
    property int subDragSrcIndex: -1
    property int subDropBoundary: -1  // insertion point 0..count
    property bool subDragging: false
    property real subDragStartY: 0    // subCol coords at press
    property string ctxId: ""
    property bool ctxFlagged: false; property bool ctxDone: false
    property real ctxX: 0; property real ctxY: 0; property bool ctxOpen: false
    property bool clearConfirmOpen: false
    property string pendingDeleteId: ""
    property string pendingDeleteTitle: ""
    property int pendingDeleteSubtasks: 0
    // Tab focus below the fold (sidebar, reminder rows,
    // inspector) must scroll the focused control into view.
    function revealFocus(item) {
        var p = item.parent
        while (p && p.contentY === undefined) p = p.parent
        if (!p) return
        var y = item.mapToItem(p.contentItem, 0, 0).y
        if (y < p.contentY) p.contentY = Math.max(0, y - 8)
        else if (y + item.height > p.contentY + p.height)
            p.contentY = Math.min(
                Math.max(0, p.contentHeight - p.height),
                y + item.height - p.height + 8) }
    function askDelete(id, title) {
        win.pendingDeleteId = id; win.pendingDeleteTitle = title || ""
        win.pendingDeleteSubtasks = Reminders.subtasks(id).length
        deleteDialog.open()
    }

    // Smart-list editor state (in the sidebar, below My Lists).
    property bool smartEditorOpen: false
    property string editingSmartId: ""  // "" = new smart list
    property string smartColor: "#bf5af2"
    property bool smartFlagged: false
    property bool smartCompleted: false
    property int smartPriority: 0
    property string smartDueMode: "any"
    property string smartListId: ""     // "" = any list
    property string smartError: ""
    // List editor state (in the sidebar).
    property bool listEditorOpen: false
    property string editingListId: ""  // "" = new list
    property string editListColor: "#0a84ff"
    readonly property var palette: ["#0a84ff", "#ff453a", "#ff9f0a", "#ffd60a",
                                    "#30d158", "#64d2ff", "#bf5af2", "#ff375f",
                                    "#98989f"]
    function colourName(hex) {
        return ({ "#0a84ff": qsTr("Blue"), "#ff453a": qsTr("Red"),
                  "#ff9f0a": qsTr("Orange"), "#ffd60a": qsTr("Yellow"),
                  "#30d158": qsTr("Green"), "#64d2ff": qsTr("Teal"),
                  "#bf5af2": qsTr("Purple"), "#ff375f": qsTr("Pink"),
                  "#98989f": qsTr("Grey") })[hex] || hex }
    readonly property var smartLists: [
        { id: "today", label: qsTr("Today"), icon: "calendar", color: "#3d8fd1" },
        { id: "scheduled", label: qsTr("Scheduled"), icon: "recents", color: "#d94f63" },
        { id: "all", label: qsTr("All"), icon: "list", color: "#48484a" },
        { id: "flagged", label: qsTr("Flagged"), icon: "flag", color: "#ff9f0a" },
        { id: "completed", label: qsTr("Completed"), icon: "check", color: "#636366" }
    ]

    function countFor(id) {
        return id === "today" ? Reminders.todayCount
             : id === "scheduled" ? Reminders.scheduledCount
             : id === "flagged" ? Reminders.flaggedCount
             : id === "completed" ? Reminders.completedCount
             : Reminders.allCount
    }
    function currentSmart() {
        for (var i = 0; i < Reminders.smartLists.length; ++i)
            if (Reminders.smartLists[i].id === win.selectedSmartId)
                return Reminders.smartLists[i]
        return null
    }
    function currentTitle() {
        if (win.mode === "smart") {
            var sl = win.currentSmart()
            return sl ? sl.name : qsTr("Smart List")
        }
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
        if (win.mode === "smart") {
            var sl = win.currentSmart()
            return sl ? sl.color : Theme.accent
        }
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
    // List colour as a large title: pale colours (yellow/teal) need
    // much more darkening on white than saturated ones to stay
    // legible; a flat factor left yellow at ~3:1.
    function titleColor() {
        var c = Qt.color(win.currentColor())
        var lum = 0.2126 * c.r + 0.7152 * c.g + 0.0722 * c.b
        if (Theme.dark) // mirror of light path: lift dark greys (All
            // #48484a / Completed #636366) over dark + Tinted charcoal
            return Qt.lighter(c, lum < 0.18 ? 2.4
                                 : lum < 0.35 ? 1.9 : 1.35)
        // Clear glass over a bright wallpaper: darken a step more.
        var clearStep = (!Theme.solidGlass && Theme.glassAlpha < 0.4)
                        ? 1.18 : 1
        return Qt.darker(c, (lum > 0.55 ? 2.3 : lum > 0.35 ? 1.8 : 1.45)
                            * clearStep)
    }
    function firstListId() {
        return Reminders.lists.length > 0 ? Reminders.lists[0].id : ""
    }
    function defaultListId() {
        if (win.mode === "list" && win.selectedListId.length > 0)
            return win.selectedListId
        // Composing from a smart list that pins a list lands there.
        if (win.mode === "smart") {
            var sl = win.currentSmart()
            if (sl && sl.listId) return sl.listId
        }
        return win.firstListId()
    }
    function openSmartEditor(sl) {
        win.editingSmartId = sl ? sl.id : ""
        smartNameField.text = sl ? sl.name : ""
        smartTagField.text = sl && sl.tag ? "#" + sl.tag : ""
        win.smartColor = sl ? sl.color
            : win.palette[(Reminders.lists.length
                           + Reminders.smartLists.length)
                          % win.palette.length]
        win.smartFlagged = sl ? sl.flaggedOnly === true : false
        win.smartCompleted = sl ? sl.includeCompleted === true : false
        win.smartPriority = sl ? (sl.priorityMin || 0) : 0
        win.smartDueMode = sl ? (sl.dueMode || "any") : "any"
        win.smartListId = sl ? (sl.listId || "") : ""
        win.smartError = ""
        win.smartEditorOpen = true
        win.smartSnapshot = win.smartState()
        smartNameField.forceActiveFocus()
    }
    function saveSmart() {
        var criteria = { flaggedOnly: win.smartFlagged,
                         priorityMin: win.smartPriority,
                         tag: smartTagField.text,
                         dueMode: win.smartDueMode,
                         listId: win.smartListId,
                         includeCompleted: win.smartCompleted }
        var r = win.editingSmartId.length > 0
            ? Reminders.updateSmartList(win.editingSmartId,
                                        smartNameField.text,
                                        win.smartColor, criteria)
            : Reminders.createSmartList(smartNameField.text,
                                        win.smartColor, criteria)
        if (!r.ok) { win.smartError = r.error; return }
        win.smartSnapshot = ""
        win.smartEditorOpen = false
        win.mode = "smart"
        win.selectedSmartId = win.editingSmartId.length > 0
            ? win.editingSmartId : r.id
        win.selectedId = ""
    }
    function quickAdd() {
        var title = quickField.text.trim()
        if (title.length === 0) return
        // Natural language wins where spoken ("Buy milk tomorrow
        // 9am flagged #food"); the smart list's default due/flag
        // apply only where the text said nothing.
        var due = win.mode === "today" ? Reminders.dueToday()
                : win.mode === "scheduled" ? Reminders.dueTomorrow() : ""
        var newId = Reminders.addQuickItem(title, due,
                               win.defaultListId(),
                               win.mode === "flagged")
        if (!Reminders.error) {
            quickField.text = ""
            // Item landing outside the current view must not vanish
            // silently (non-matching smart list / search filter).
            var rows = win.visibleRows(), seen = false
            for (var i = 0; i < rows.length; ++i)
                if (rows[i].id === newId) seen = true
            if (!seen && newId.length > 0) {
                var lname = ""
                for (var j = 0; j < Reminders.lists.length; ++j)
                    if (Reminders.lists[j].id === win.defaultListId())
                        lname = Reminders.lists[j].name
                win.quickFeedback = qsTr("Added to %1").arg(lname)
            } else win.quickFeedback = ""
        }
    }
    function openInspector(item) {
        if (win.inspectorDirty()
                && (!item || item.id !== win.editingId)) {
            win.askDiscard("inspector", function() {
                win.inspectorSnapshot = ""; win.openInspector(item) })
            return }
        win.notifyDaemonOn = Reminders.notificationDaemonRunning()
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
        win.editingSubtaskId = ""
        subtaskField.text = ""
        win.inspectorOpen = true
        win.inspectorSnapshot = win.inspectorState()
        if (win.focusSubtaskOnOpen && item) {
            win.focusSubtaskOnOpen = false
            subtaskField.forceActiveFocus()
        } else {
            win.focusSubtaskOnOpen = false
            titleField.forceActiveFocus()
        }
    }
    // Live subtasks of the reminder in the inspector; callers bind
    // through Reminders.items so any backend change re-reads them.
    function inspectorSubtasks() {
        return win.editingId.length > 0
            ? Reminders.subtasks(win.editingId) : []
    }
    // Subtask drag geometry, same rule as the main list: the
    // boundary is the count of rows whose midpoint is above the
    // pointer (rows are variable-height: meta line or not).
    function updateSubDrop(pointerY) {
        var boundary = 0
        for (var i = 0; i < subRepeater.count; ++i) {
            var row = subRepeater.itemAt(i)
            if (row && pointerY >= row.y + row.height / 2) ++boundary
        }
        win.subDropBoundary = boundary
    }
    function finishSubDrag() {
        var rows = win.inspectorSubtasks()
        var b = win.subDropBoundary, src = win.subDragSrcIndex
        if (win.subDragging && b >= 0 && src >= 0 && b !== src
                && b !== src + 1 && rows.length > 0) {
            if (b < src)
                Reminders.reorderSubtask(win.editingId, win.subDragId,
                                         rows[b].id, false)
            else
                Reminders.reorderSubtask(win.editingId, win.subDragId,
                                         rows[b - 1].id, true)
        }
        win.cancelSubDrag()
    }
    function cancelSubDrag() {
        win.subDragging = false
        win.subDragId = ""
        win.subDragSrcIndex = -1
        win.subDropBoundary = -1
    }
    function addSubtaskFromField() {
        if (win.editingId.length === 0) return
        var title = subtaskField.text.trim()
        if (title.length === 0) return
        Reminders.addSubtask(win.editingId, title)
        if (!Reminders.error) subtaskField.text = ""
        subtaskField.forceActiveFocus()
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
        if (!Reminders.error) {
            win.inspectorSnapshot = ""; win.inspectorOpen = false }
    }
    function sortedRows(rows) {
        var arr = JSON.parse(JSON.stringify(rows))
        if (win.sortMode === "manual")
            arr.sort(function(a, b) { return a.sortOrder - b.sortOrder })
        else if (win.sortMode === "title")
            arr.sort(function(a, b) {
                var c = a.title.localeCompare(b.title)
                return c !== 0 ? c : a.sortOrder - b.sortOrder })
        else if (win.sortMode === "priority")
            arr.sort(function(a, b) {
                return b.priority !== a.priority
                    ? b.priority - a.priority
                    : a.sortOrder - b.sortOrder })
        else // due: open first, dated before undated, then priority
            arr.sort(function(a, b) {
                if (a.done !== b.done) return a.done ? 1 : -1
                if (!a.due !== !b.due) return a.due ? -1 : 1
                if (a.due !== b.due) return a.due < b.due ? -1 : 1
                if (a.priority !== b.priority)
                    return b.priority - a.priority
                return a.sortOrder - b.sortOrder })
        return arr
    }
    function visibleRows() {
        return win.sortedRows(Reminders.filtered(
            win.mode,
            win.mode === "smart" ? win.selectedSmartId
                                 : win.selectedListId,
            win.searchQuery))
    }
    // Reordering edits the manual order, so it is only offered
    // where that order is what is on screen: Manual sort and no
    // search filter (a search subset has no honest drop slot).
    function reorderable() {
        return win.sortMode === "manual"
            && win.searchQuery.length === 0
    }
    // Keyboard / context-menu move: swap with the visible
    // neighbour in the given direction (-1 up, +1 down).
    function moveById(id, delta) {
        if (!win.reorderable() || id.length === 0) return
        var rows = win.visibleRows()
        for (var i = 0; i < rows.length; ++i) {
            if (rows[i].id !== id) continue
            var j = i + delta
            if (j < 0 || j >= rows.length) return
            Reminders.reorderItem(id, rows[j].id, delta > 0)
            return
        }
    }
    // Drag geometry: the Column lays delegates out in model order
    // with no overlap, so the drop boundary is the count of rows
    // whose midpoint is above the pointer, and the indicator sits
    // at the bottom edge of the last such row (top edge if none).
    function updateDrop(pointerY) {
        var boundary = 0, topY = 0, bottomY = 0, seen = false
        for (var i = 0; i < rowsCol.children.length; ++i) {
            var row = rowsCol.children[i]
            if (!seen || row.y < topY) topY = row.y
            seen = true
            if (pointerY >= row.y + row.height / 2) {
                ++boundary
                if (row.y + row.height > bottomY)
                    bottomY = row.y + row.height
            }
        }
        win.dropBoundary = boundary
        win.dropIndicatorY = boundary === 0 ? topY : bottomY
    }
    function finishDrag() {
        var rows = win.visibleRows()
        var b = win.dropBoundary, src = win.dragSrcIndex
        if (win.dragging && b >= 0 && src >= 0 && b !== src
                && b !== src + 1 && rows.length > 0) {
            if (b < src)
                Reminders.reorderItem(win.dragId, rows[b].id, false)
            else
                Reminders.reorderItem(win.dragId, rows[b - 1].id, true)
        }
        win.cancelDrag()
    }
    function cancelDrag() {
        win.dragging = false
        win.dragId = ""
        win.dragSrcIndex = -1
        win.dropBoundary = -1
    }
    function openListEditor(list) {
        win.editingListId = list ? list.id : ""
        listNameField.text = list ? list.name : ""
        win.editListColor = list ? list.color
            : win.palette[Reminders.lists.length % win.palette.length]
        win.listEditorOpen = true
        win.listSnapshot = win.listState()
    }
    function saveList() {
        if (win.editingListId.length > 0)
            Reminders.editList(win.editingListId, listNameField.text,
                               win.editListColor)
        else
            Reminders.addList(listNameField.text, win.editListColor)
        if (!Reminders.error) {
            win.listSnapshot = ""; win.listEditorOpen = false }
    }
    function emptyTitle() {
        return win.searchQuery.length > 0 ? qsTr("No matches")
             : win.mode === "today" ? qsTr("Nothing due today")
             : win.mode === "scheduled" ? qsTr("Nothing scheduled")
             : win.mode === "flagged" ? qsTr("No flagged reminders")
             : win.mode === "completed" ? qsTr("Nothing completed yet")
             : win.mode === "smart" ? qsTr("Nothing matches yet")
             : qsTr("No reminders")
    }
    function emptyDetail() {
        return win.searchQuery.length > 0
            ? qsTr("Nothing in this view matches “%1”.").arg(win.searchQuery)
             : win.mode === "today"
               ? qsTr("Reminders due today — and anything overdue — land here.")
             : win.mode === "scheduled"
               ? qsTr("Give a reminder a due date and it will show up here.")
             : win.mode === "flagged"
               ? qsTr("Flag a reminder to keep it in this list.")
             : win.mode === "completed"
               ? qsTr("Tick a reminder's circle and it moves here.")
             : win.mode === "smart"
               ? qsTr("Reminders matching every rule (%1) land here automatically.")
                     .arg(Reminders.describeSmartList(win.selectedSmartId))
             : qsTr("Add your first reminder above.")
    }
    function duePreset() {
        return dueField.text === Reminders.dueToday() ? "today"
             : dueField.text === Reminders.dueTomorrow() ? "tomorrow"
             : dueField.text === Reminders.dueNextWeek() ? "week"
             : dueField.text.length === 0 ? "none" : ""
    }


    property string pickerProp: ""
    property var pickerOptions: []
    // Per-subtask due picker state (inspector subtask rows).
    property string subDueId: ""
    property string subDueCurrent: ""
    function openSubDue(anchor, sub) {
        win.subDueId = sub.id
        win.subDueCurrent = sub.due || ""
        subDuePop.openAt(anchor)
        Qt.callLater(function() {
            win.focusMenuItem(subDueRepeater, 0) })
    }
    function pickerOpts(list) {
        var out = []
        for (var i = 0; i < list.length; i++)
            out.push({ label: list[i], value: list[i] })
        return out
    }
    function openPicker(anchor, prop, options) {
        win.pickerProp = prop; win.pickerOptions = options
        pickerPop.panelHeight = options.length * 32 + 24
        pickerPop.openAt(anchor)
        Qt.callLater(function() {
            var at = 0
            for (var i = 0; i < options.length; ++i)
                if (win[prop] === options[i].value) at = i
            win.focusMenuItem(pickRepeater, at) })
    }
    GlassPopover { id: pickerPop; panelWidth: 230
        Column { anchors.fill: parent; spacing: 2
            Repeater { id: pickRepeater; model: win.pickerOptions
                Rectangle { id: pickOpt; required property var modelData
                    required property int index
                    Keys.onPressed: (e) => win.menuKey(e, pickRepeater,
                                                       pickOpt.index)
                    width: parent.width; height: Theme.sidebarRow; radius: Theme.radiusRow
                    color: pickOptArea.pressed ? Theme.selection
                         : pickOptArea.containsMouse ? Theme.hover
                                                     : "transparent"
                    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                    border.width: pickOpt.activeFocus ? 1 : 0
                    border.color: Theme.focusRing
                    activeFocusOnTab: true
                    Keys.onSpacePressed: pickOpt.pick()
                    Keys.onReturnPressed: pickOpt.pick()
                    Keys.onEnterPressed: pickOpt.pick()
                    function pick() {
                        win[win.pickerProp] = pickOpt.modelData.value
                        pickerPop.close() }
                    Accessible.role: Accessible.RadioButton
                    Accessible.focusable: true
                    Accessible.name: pickOpt.modelData.label
                    Accessible.checked:
                        win[win.pickerProp] === pickOpt.modelData.value
                    Accessible.onPressAction: pickOpt.pick()
                    Text { anchors.left: parent.left; anchors.leftMargin: 12
                           anchors.right: parent.right
                           anchors.rightMargin: 32
                           elide: Text.ElideRight
                           anchors.verticalCenter: parent.verticalCenter
                           text: pickOpt.modelData.label; color: Theme.text
                           font.family: Theme.font; font.pixelSize: Theme.fontSize }
                    GlassIcon { visible: win[win.pickerProp] === pickOpt.modelData.value
                        name: "check"; width: 13; height: 13; color: Theme.accentText
                        anchors.right: parent.right; anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter }
                    MouseArea { id: pickOptArea; anchors.fill: parent
                        hoverEnabled: true
                        onClicked: pickOpt.pick() } } } } }
    GlassPopover { id: subDuePop; panelWidth: 220; panelHeight: 152
        Column { anchors.fill: parent; spacing: 2
            Repeater { id: subDueRepeater; model: [
                    { label: qsTr("Today"), value: Reminders.dueToday() },
                    { label: qsTr("Tomorrow"), value: Reminders.dueTomorrow() },
                    { label: qsTr("Next Week"), value: Reminders.dueNextWeek() },
                    { label: qsTr("No Date"), value: "" } ]
                Rectangle { id: subDueOpt; required property var modelData
                    required property int index
                    Keys.onPressed: (e) => win.menuKey(e, subDueRepeater,
                                                       subDueOpt.index)
                    width: parent.width; height: Theme.sidebarRow; radius: Theme.radiusRow
                    color: subDueArea.pressed ? Theme.selection
                         : subDueArea.containsMouse ? Theme.hover
                                                    : "transparent"
                    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                    border.width: subDueOpt.activeFocus ? 1 : 0
                    border.color: Theme.focusRing
                    activeFocusOnTab: true
                    Keys.onSpacePressed: subDueOpt.pick()
                    Keys.onReturnPressed: subDueOpt.pick()
                    Keys.onEnterPressed: subDueOpt.pick()
                    function pick() {
                        Reminders.setSubtaskDue(win.editingId,
                            win.subDueId, subDueOpt.modelData.value)
                        subDuePop.close() }
                    Accessible.role: Accessible.RadioButton
                    Accessible.focusable: true
                    Accessible.name: subDueOpt.modelData.label
                    Accessible.checked:
                        subDueOpt.modelData.value.length === 0
                        ? win.subDueCurrent.length === 0
                        : win.subDueCurrent.substring(0, 10)
                          === subDueOpt.modelData.value.substring(0, 10)
                    Accessible.onPressAction: subDueOpt.pick()
                    Text { anchors.left: parent.left; anchors.leftMargin: 12
                           anchors.right: parent.right
                           anchors.rightMargin: 32
                           elide: Text.ElideRight
                           anchors.verticalCenter: parent.verticalCenter
                           text: subDueOpt.modelData.label; color: Theme.text
                           font.family: Theme.font; font.pixelSize: Theme.fontSize }
                    GlassIcon { name: "check"; width: 13; height: 13
                        color: Theme.accentText
                        visible: subDueOpt.modelData.value.length === 0
                            ? win.subDueCurrent.length === 0
                            : win.subDueCurrent.substring(0, 10)
                              === subDueOpt.modelData.value.substring(0, 10)
                        anchors.right: parent.right; anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter }
                    MouseArea { id: subDueArea; anchors.fill: parent
                        hoverEnabled: true
                        onClicked: subDueOpt.pick() } } } } }
    Shortcut { sequence: "Ctrl+N"; enabled: !win.anyDialogShown()
               onActivated: win.openInspector(null) }
    Shortcut { sequence: "Ctrl+Alt+S"; onActivated: win.toggleSidebar() }
    Shortcut { sequence: "Ctrl+F"; enabled: !win.anyDialogShown()
               onActivated: { searchField.forceActiveFocus()
                              Qt.callLater(function() {
                                  searchField.selectAll() }) } }
    Shortcut { sequence: "Delete"
               enabled: win.selectedId.length > 0 && !win.inspectorOpen
                        && !win.listEditorOpen
                        && !win.anyDialogShown()
                        && (win.focusIsBare() || win.focusInSelectedRow())
               onActivated: win.askDelete(win.selectedId, "") }
    Shortcut { sequence: "Escape"
               enabled: (win.ctxOpen || win.inspectorOpen
                         || win.listEditorOpen || win.smartEditorOpen
                         || win.dragging || win.searchQuery.length > 0)
                        && win.editingSubtaskId.length === 0
                        && !win.anyDialogShown()
               onActivated: {
                   if (win.dragging || win.subDragging) {
                       win.cancelDrag(); win.cancelSubDrag() }
                   else if (win.ctxOpen) win.closeCtx()
                   else if (win.inspectorOpen) win.requestCloseInspector()
                   else if (win.listEditorOpen)
                       win.requestCloseListEditor()
                   else if (win.smartEditorOpen)
                       win.requestCloseSmartEditor()
                   else if (win.searchQuery.length > 0) {
                       searchField.text = ""; win.searchQuery = "" }
               } }
    // Keyboard reorder (accessibility twin of the drag handle):
    // move the selected reminder past its visible neighbour.
    // Manual sort only -- in a view sort this would silently do
    // nothing visible, so it stays disabled there.
    Shortcut { sequence: "Ctrl+Up"
               enabled: win.reorderable()
                        && win.selectedId.length > 0
                        && !win.inspectorOpen && !win.anyDialogShown()
                        && (win.focusIsBare() || win.focusInSelectedRow())
               onActivated: win.moveById(win.selectedId, -1) }
    Shortcut { sequence: "Ctrl+Down"
               enabled: win.reorderable()
                        && win.selectedId.length > 0
                        && !win.inspectorOpen && !win.anyDialogShown()
                        && (win.focusIsBare() || win.focusInSelectedRow())
               onActivated: win.moveById(win.selectedId, 1) }

    // Sidebar row: accent-tint selection pill, blue text when selected.
    component SideRow: Rectangle {
        id: sr
        property string label: ""; property string icon: ""
        property bool selected: false; property string badge: ""
        signal clicked()
        width: parent ? parent.width : 200; height: Theme.sidebarRow; radius: Theme.sidebarRowRadius
        objectName: "localFocus"
        activeFocusOnTab: true
        onActiveFocusChanged: if (activeFocus) win.revealFocus(sr)
        Keys.onSpacePressed: sr.clicked()
        Keys.onReturnPressed: sr.clicked()
        Keys.onEnterPressed: sr.clicked()
        border.width: sr.activeFocus ? 1 : 0
        border.color: Theme.focusRing
        color: srArea.pressed ? Theme.sidebarSelectionHover
             : sr.selected ? Theme.selection
             : (srArea.containsMouse ? Theme.hover : "transparent")
        Behavior on color { ColorAnimation { duration: Theme.sidebarFadeMs } }
        GlassIcon { visible: sr.icon.length > 0; name: sr.icon
            anchors.left: parent.left; anchors.leftMargin: Theme.sidebarPad
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.sidebarGlyph; height: Theme.sidebarGlyph; color: Theme.accentText }
        Text { anchors.left: parent.left
               anchors.leftMargin: sr.icon.length > 0 ? Theme.sidebarLabelX : Theme.sidebarPad
               anchors.right: parent.right
               anchors.rightMargin: sr.badge.length > 0
                                    ? badgeText.width + 18 : 10
               elide: Text.ElideRight
               anchors.verticalCenter: parent.verticalCenter
               text: sr.label
               color: sr.selected ? Theme.accentText : Theme.text
               font.family: Theme.font; font.pixelSize: Theme.fontSize
               font.weight: sr.selected ? Font.DemiBold : Font.Medium }
        Text { id: badgeText
               visible: sr.badge.length > 0; anchors.right: parent.right
               anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
               text: sr.badge; color: Theme.muted; font.family: Theme.font
               font.pixelSize: Theme.subhead }
        MouseArea { id: srArea; anchors.fill: parent; hoverEnabled: true
                    onClicked: sr.clicked() }
        Accessible.role: Accessible.ListItem; Accessible.name: sr.label
        Accessible.focusable: true
        Accessible.onPressAction: sr.clicked()
    }

    component SectionLabel: GlassSectionLabel { }

    // Single-choice capsule chip (smart-list rule pickers).
    component ChoiceChip: Rectangle {
        id: chip
        property string label: ""
        property bool chosen: false
        signal picked()
        height: 26; radius: 13
        width: Math.min(chipText.implicitWidth + 24, 220)
        activeFocusOnTab: true
        onActiveFocusChanged: if (activeFocus) win.revealFocus(chip)
        color: chipArea.pressed ? Theme.sidebarSelectionHover
             : chip.chosen ? Theme.selection
             : (chipArea.containsMouse ? Theme.hover : Theme.grouped)
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        border.width: chip.activeFocus ? 1 : 1
        border.color: chip.activeFocus ? Theme.focusRing
                      : chip.chosen ? Theme.focusRing : Theme.hairline
        Keys.onSpacePressed: chip.picked()
        Keys.onReturnPressed: chip.picked()
        Keys.onEnterPressed: chip.picked()
        Text { id: chipText; anchors.centerIn: parent
               width: Math.min(implicitWidth, 196)
               elide: Text.ElideRight
               text: chip.label
               color: chip.chosen ? Theme.accentText : Theme.text
               font.family: Theme.font; font.pixelSize: Theme.callout
               font.weight: chip.chosen ? Font.DemiBold : Font.Normal }
        MouseArea { id: chipArea; anchors.fill: parent
                    hoverEnabled: true; onClicked: chip.picked() }
        Accessible.role: Accessible.RadioButton
        Accessible.focusable: true
        Accessible.name: chip.label
        Accessible.checked: chip.chosen
        Accessible.onPressAction: chip.picked()
    }

    // Pure content ground is GlassWindow's surface, cut out
    // under the sidebar: only the sidebar is transparent
    // (Pratik Dec 20).

    // ---- unified toolbar -------------------------------------------------
    GlassToolbar {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.leftMargin: win.sidebarOpen ? Theme.sidebarWidth + 16 : 124
        Behavior on anchors.leftMargin { NumberAnimation {
            duration: Theme.sidebarAnimMs; easing.type: Easing.OutCubic } }
        anchors.right: parent.right; height: Theme.toolbarHeight; z: 2
        // Traffic lights live inside the sidebar while it is
        // shown; hidden sidebar needs its own cluster (x=16).
        TrafficLights { visible: !win.sidebarOpen
                        anchors.left: parent.left
                        anchors.leftMargin: -68
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        // No app-title header (mac grammar: the list title below
        // is the title); overdue count only, quiet, when nonzero.
        Row { anchors.right: parent.right; anchors.rightMargin: 16
              anchors.verticalCenter: parent.verticalCenter; spacing: 10
            GlassTextField { id: searchField
                             width: Math.max(110, Math.min(180,
                                 win.width - (win.sidebarOpen
                                     ? Theme.sidebarWidth : 124)
                                 - 180))
                             clearButton: true
                             placeholder: qsTr("Search")
                             onTextChanged: win.searchQuery = text }
            GlassGroup {
                GlassIconButton { icon: "plus"
                                  label: qsTr("New reminder")
                                  onClicked: win.openInspector(null) } } }
    }

    TrafficLights { visible: !win.sidebarOpen; z: 60
                    anchors.left: parent.left; anchors.leftMargin: 14
                    anchors.top: parent.top; anchors.topMargin: 14
                    onCloseClicked: win.close()
                    onMinimiseClicked: win.showMinimised()
                    onZoomClicked: win.toggleMaximised() }
    GlassGroup { x: Qt.application.layoutDirection === Qt.RightToLeft
                    ? parent.width - 78 - width : 78; y: 5; z: 60
        GlassSidebarToggle { sidebarOpen: win.sidebarOpen
            onToggled: win.toggleSidebar() } }
    Row {
        anchors.fill: parent
        LayoutMirroring.enabled:
            Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        // ================= Integrated sidebar =================
        Item { id: sidebarItem; visible: width > 1; clip: true
               enabled: win.sidebarOpen // hidden pane takes no Tab focus
            width: win.sidebarOpen ? Theme.sidebarWidth : 0
            Behavior on width { NumberAnimation {
                duration: Theme.sidebarAnimMs
                easing.type: Easing.OutCubic } }
            height: parent.height
            // Fixed inner width: content slides/clips instead of
            // squashing while the pane collapses.
            GlassSidebar { width: Theme.sidebarWidth; scrollEdge: true
                           height: parent.height; x: 0; y: 0
                Flickable { anchors.fill: parent; clip: true
                            contentHeight: sideCol.implicitHeight + 24
                    Column { id: sideCol
                             anchors.left: parent.left
                             anchors.right: parent.right
                             anchors.top: parent.top; anchors.topMargin: 12
                             anchors.leftMargin: 10; anchors.rightMargin: 10
                             spacing: Theme.space12
                        Item { width: parent.width; height: 28
                            TrafficLights { anchors.left: parent.left
                                            anchors.leftMargin: 2
                                            anchors.verticalCenter: parent.verticalCenter
                                            onCloseClicked: win.close()
                                            onMinimiseClicked: win.showMinimized()
                                            onZoomClicked: win.toggleMaximised() } }
                        Grid { columns: 2; spacing: 8; width: parent.width
                            Repeater { model: win.smartLists
                                Rectangle {
                                    id: smartCard
                                    required property var modelData
                                    width: (sideCol.width - 8) / 2; height: 54
                                    radius: Theme.radiusCard
                                    border.width: smartCard.activeFocus ? 1 : 0
                                    border.color: Theme.focusRing
                                    activeFocusOnTab: true
                                    onActiveFocusChanged: if (activeFocus)
                                        win.revealFocus(smartCard)
                                    Keys.onSpacePressed: smartCard.pick()
                                    Keys.onReturnPressed: smartCard.pick()
                                    Keys.onEnterPressed: smartCard.pick()
                                    function pick() {
                                        win.mode = smartCard.modelData.id
                                        win.selectedId = "" }
                                    // Mac smart-list card: pale
                                    // card, colour only in the icon
                                    // disc (was full colour slab).
                                    color: smartArea.pressed
                                        ? Theme.sidebarSelectionHover
                                        : win.mode === modelData.id
                                          ? Theme.sidebarSelection
                                          : Theme.capsule
                                    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                                    Rectangle { anchors.left: parent.left
                                               anchors.leftMargin: 10
                                               anchors.top: parent.top
                                               anchors.topMargin: 9
                                               width: 22; height: 22
                                               radius: 11
                                               color: smartCard.modelData.color
                                        GlassIcon { anchors.centerIn: parent
                                               name: smartCard.modelData.icon
                                               width: 13; height: 13
                                               color: "white" } }
                                    Text { anchors.right: parent.right
                                           anchors.rightMargin: 10
                                           anchors.top: parent.top
                                           anchors.topMargin: 8
                                           text: win.countFor(smartCard.modelData.id)
                                           color: Theme.text; font.family: Theme.font
                                           font.pixelSize: Theme.title3
                                           font.weight: Font.DemiBold }
                                    Text { anchors.left: parent.left
                                           anchors.leftMargin: 10
                                           anchors.right: parent.right
                                           anchors.rightMargin: 10
                                           elide: Text.ElideRight
                                           anchors.bottom: parent.bottom
                                           anchors.bottomMargin: 8
                                           text: smartCard.modelData.label
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.callout
                                           font.weight: Font.DemiBold }
                                    MouseArea { id: smartArea; anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: smartCard.pick() }
                                    Accessible.role: Accessible.RadioButton
                                    Accessible.focusable: true
                                    Accessible.name: qsTr("%1, %2 reminders")
                                        .arg(modelData.label)
                                        .arg(win.countFor(modelData.id))
                                    Accessible.checked:
                                        win.mode === smartCard.modelData.id
                                    Accessible.onPressAction: smartCard.pick()
                                } }
                        }
                        Item { width: parent.width; height: 26
                            GlassSidebarSection { text: qsTr("My Lists"); compact: true; inset: 8
                                           x: LayoutMirroring.enabled ? 36 : 0
                                           width: Math.max(0, parent.width - 36)
                                           anchors.verticalCenter: parent.verticalCenter }
                            GlassGroup { anchors.right: parent.right
                                         anchors.verticalCenter: parent.verticalCenter
                                GlassIconButton { icon: "plus"
                                    label: qsTr("New list")
                                    implicitWidth: 28; implicitHeight: 24
                                    onClicked: win.openListEditor(null) } } }

                        Column { width: parent.width; spacing: 2
                            Repeater { model: Reminders.lists
                                Rectangle {
                                    id: listRow
                                    required property var modelData
                                    width: sideCol.width
                                    height: Theme.sidebarRow; radius: Theme.sidebarRowRadius
                                    border.width: listRow.activeFocus ? 1 : 0
                                    border.color: Theme.focusRing
                                    activeFocusOnTab: true
                                    onActiveFocusChanged: if (activeFocus)
                                        win.revealFocus(listRow)
                                    Keys.onSpacePressed: listRow.pick()
                                    Keys.onReturnPressed: listRow.pick()
                                    Keys.onEnterPressed: listRow.pick()
                                    function pick() {
                                        win.mode = "list"
                                        win.selectedListId = listRow.modelData.id
                                        win.selectedId = "" }
                                    color: listArea.pressed
                                        ? Theme.sidebarSelectionHover
                                        : win.mode === "list"
                                           && win.selectedListId === modelData.id
                                        ? Theme.selection
                                        : listArea.containsMouse ? Theme.hover
                                                                 : "transparent"
                                    Behavior on color { ColorAnimation {
                                        duration: Theme.fadeMs } }
                                    Rectangle { anchors.left: parent.left
                                                anchors.leftMargin: 10
                                                anchors.verticalCenter: parent.verticalCenter
                                                width: 12; height: 12; radius: 6
                                                color: listRow.modelData.color }
                                    Text { anchors.left: parent.left
                                           anchors.leftMargin: 32
                                           anchors.right: listRowCount.left
                                           anchors.rightMargin: 6
                                           anchors.verticalCenter: parent.verticalCenter
                                           text: listRow.modelData.name
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.fontSize
                                           font.weight: win.mode === "list"
                                               && win.selectedListId === listRow.modelData.id
                                               ? Font.DemiBold : Font.Normal
                                           elide: Text.ElideRight }
                                    Text { id: listRowCount
                                           anchors.right: parent.right
                                           anchors.rightMargin: 34
                                           anchors.verticalCenter: parent.verticalCenter
                                           text: listRow.modelData.openCount
                                           color: Theme.muted; font.family: Theme.font
                                           font.pixelSize: Theme.subhead }
                                    GlassIconButton { id: listEditBtn
                                        anchors.right: parent.right
                                        anchors.rightMargin: 2
                                        anchors.verticalCenter: parent.verticalCenter
                                        implicitWidth: 28; implicitHeight: 24
                                        icon: "more"; label: qsTr("Edit list")
                                        visible: listArea.containsMouse
                                            || listRow.activeFocus
                                            || listEditBtn.activeFocus
                                            || (win.mode === "list"
                                                && win.selectedListId
                                                   === listRow.modelData.id)
                                        onClicked: win.openListEditor(listRow.modelData) }
                                    MouseArea { id: listArea; anchors.fill: parent
                                                hoverEnabled: true; z: -1
                                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                                onClicked: function(mouse) {
                                                    if (mouse
                                                            && mouse.button
                                                               === Qt.RightButton)
                                                        win.openListEditor(listRow.modelData)
                                                    else listRow.pick() } }
                                    GlassTooltip { text: listRow.modelData.name
                                        shown: listArea.containsMouse }
                                    Accessible.role: Accessible.ListItem
                                    Accessible.focusable: true
                                    Accessible.name: qsTr("%1, %2 reminders")
                                        .arg(modelData.name)
                                        .arg(modelData.openCount)
                                    Accessible.onPressAction: listRow.pick()
                                } }
                        }

                        Rectangle {
                            visible: height > 4; clip: true
                            width: parent.width; radius: Theme.radiusCard
                            color: Theme.grouped
                            opacity: win.listEditorOpen ? 1 : 0
                            height: win.listEditorOpen
                                    ? listEditorCol.implicitHeight + 24 : 0
                            Behavior on height { NumberAnimation {
                                duration: Theme.springMs
                                easing.type: Easing.OutCubic } }
                            Behavior on opacity { NumberAnimation {
                                duration: Theme.fadeMs } }
                            Column { id: listEditorCol
                                     anchors.left: parent.left
                                     anchors.right: parent.right
                                     anchors.top: parent.top; anchors.margins: 12
                                     spacing: 10
                                Text { text: win.editingListId.length > 0
                                           ? qsTr("Edit List") : qsTr("New List")
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: Theme.title3
                                       font.weight: Font.DemiBold }
                                GlassTextField { id: listNameField
                                                 width: parent.width
                                                 placeholder: qsTr("List name")
                                                 onAccepted: win.saveList() }
                                Flow { width: parent.width; spacing: 8
                                    Repeater { model: win.palette
                                        Rectangle { id: listSwatch
                                            required property string modelData
                                            width: 24; height: 24; radius: 12
                                            color: modelData
                                            scale: swatchArea.containsMouse
                                                   && !Theme.reduceMotion
                                                   ? 1.12 : 1
                                            Behavior on scale {
                                                NumberAnimation {
                                                    duration: Theme.reduceMotion
                                                              ? 0 : Theme.pressMs
                                                    easing.type: Easing.OutCubic } }
                                            border.color: listSwatch.activeFocus
                                                ? Theme.focusRing
                                                : win.editListColor === modelData
                                                ? Theme.text
                                                : swatchArea.containsMouse
                                                  ? Theme.focusRing : Theme.hairline
                                            border.width: listSwatch.activeFocus
                                                || win.editListColor === modelData
                                                || swatchArea.containsMouse ? 2 : 1
                                            activeFocusOnTab: true
                                            Keys.onSpacePressed:
                                                win.editListColor = listSwatch.modelData
                                            Keys.onReturnPressed:
                                                win.editListColor = listSwatch.modelData
                                            Keys.onEnterPressed:
                                                win.editListColor = listSwatch.modelData
                                            Accessible.role: Accessible.RadioButton
                                            Accessible.focusable: true
                                            Accessible.name: win.colourName(
                                                listSwatch.modelData)
                                            Accessible.checked:
                                                win.editListColor
                                                === listSwatch.modelData
                                            Accessible.onPressAction:
                                                win.editListColor
                                                = listSwatch.modelData
                                            GlassIcon { anchors.centerIn: parent
                                                   visible: win.editListColor
                                                            === parent.modelData
                                                   name: "check"
                                                   width: 13; height: 13
                                                   color: parent.modelData === "#ffd60a"
                                                       || parent.modelData === "#64d2ff"
                                                       || parent.modelData === "#ff9f0a"
                                                       || parent.modelData === "#30d158"
                                                       ? "#1c1c20" : "white" }
                                            MouseArea { id: swatchArea
                                                anchors.fill: parent
                                                anchors.margins: -4
                                                hoverEnabled: true
                                                onClicked: win.editListColor
                                                           = parent.modelData }
                                        } } }
                                Row { spacing: 8
                                    GlassButton { label: qsTr("Save"); primary: true
                                                  onClicked: win.saveList() }
                                    GlassButton { label: qsTr("Cancel")
                                        onClicked: win.requestCloseListEditor() } }
                                GlassButton {
                                    visible: win.editingListId.length > 0
                                             && Reminders.lists.length > 1
                                    label: qsTr("Delete List"); danger: true
                                    onClicked: deleteListDialog.open() }
                                Text { visible: win.editingListId.length > 0
                                       width: parent.width; wrapMode: Text.Wrap
                                       text: qsTr("Deleting a list moves its reminders to your first list.")
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.subhead }
                            }
                        }
                        Item { width: parent.width; height: 26
                            GlassSidebarSection { text: qsTr("Smart Lists"); compact: true; inset: 8
                                           x: LayoutMirroring.enabled ? 36 : 0
                                           width: Math.max(0, parent.width - 36)
                                           anchors.verticalCenter: parent.verticalCenter }
                            GlassGroup { anchors.right: parent.right
                                         anchors.verticalCenter: parent.verticalCenter
                                GlassIconButton { icon: "plus"
                                    label: qsTr("New smart list")
                                    implicitWidth: 28; implicitHeight: 24
                                    onClicked: win.openSmartEditor(null) } } }
                        Column { width: parent.width; spacing: 2
                            Repeater { model: Reminders.smartLists
                                Rectangle {
                                    id: smartRow
                                    required property var modelData
                                    width: sideCol.width
                                    height: Theme.sidebarRow; radius: Theme.sidebarRowRadius
                                    activeFocusOnTab: true
                                    onActiveFocusChanged: if (activeFocus)
                                        win.revealFocus(smartRow)
                                    border.width: activeFocus ? 1 : 0
                                    border.color: Theme.focusRing
                                    Keys.onSpacePressed: smartRowArea.clicked(null)
                                    Keys.onReturnPressed: smartRowArea.clicked(null)
                                    Keys.onEnterPressed: smartRowArea.clicked(null)
                                    Accessible.role: Accessible.ListItem
                                    Accessible.focusable: true
                                    Accessible.name: qsTr("%1, %2 reminders")
                                        .arg(modelData.name)
                                        .arg(modelData.count)
                                    Accessible.onPressAction:
                                        smartRowArea.clicked(null)
                                    color: smartRowArea.pressed
                                        ? Theme.sidebarSelectionHover
                                        : win.mode === "smart"
                                           && win.selectedSmartId === modelData.id
                                        ? Theme.selection
                                        : smartRowArea.containsMouse ? Theme.hover
                                                                     : "transparent"
                                    // Filter, not gear (gear reads
                                    // as Settings); colour stepped
                                    // for the light body like the
                                    // list title.
                                    GlassIcon { anchors.left: parent.left
                                                anchors.leftMargin: 8
                                                anchors.verticalCenter: parent.verticalCenter
                                                name: "filter"; width: 16; height: 16
                                                color: {
                                                    var c = Qt.color(smartRow.modelData.color)
                                                    if (Theme.dark) return c
                                                    var lum = 0.2126 * c.r
                                                        + 0.7152 * c.g
                                                        + 0.0722 * c.b
                                                    return Qt.darker(c,
                                                        lum > 0.55 ? 2.3
                                                        : lum > 0.35 ? 1.8
                                                        : 1.45) } }
                                    Text { anchors.left: parent.left
                                           anchors.leftMargin: 32
                                           anchors.right: smartRowCount.left
                                           anchors.rightMargin: 6
                                           anchors.verticalCenter: parent.verticalCenter
                                           text: smartRow.modelData.name
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.fontSize
                                           font.weight: win.mode === "smart"
                                               && win.selectedSmartId === smartRow.modelData.id
                                               ? Font.DemiBold : Font.Normal
                                           elide: Text.ElideRight }
                                    Text { id: smartRowCount
                                           anchors.right: parent.right
                                           anchors.rightMargin: 34
                                           anchors.verticalCenter: parent.verticalCenter
                                           text: smartRow.modelData.count
                                           color: Theme.muted; font.family: Theme.font
                                           font.pixelSize: Theme.subhead }
                                    GlassIconButton { id: smartEditBtn
                                        anchors.right: parent.right
                                        anchors.rightMargin: 2
                                        anchors.verticalCenter: parent.verticalCenter
                                        implicitWidth: 28; implicitHeight: 24
                                        icon: "more"; label: qsTr("Edit smart list")
                                        visible: smartRowArea.containsMouse
                                            || smartRow.activeFocus
                                            || smartEditBtn.activeFocus
                                            || (win.mode === "smart"
                                                && win.selectedSmartId
                                                   === smartRow.modelData.id)
                                        onClicked: win.openSmartEditor(smartRow.modelData) }
                                    MouseArea { id: smartRowArea; anchors.fill: parent
                                                hoverEnabled: true; z: -1
                                                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                                onClicked: function(mouse) {
                                                    if (mouse
                                                            && mouse.button
                                                               === Qt.RightButton) {
                                                        win.openSmartEditor(smartRow.modelData)
                                                        return }
                                                    win.mode = "smart"
                                                    win.selectedSmartId = smartRow.modelData.id
                                                    win.selectedId = ""
                                                } }
                                    GlassTooltip { text: smartRow.modelData.name
                                        shown: smartRowArea.containsMouse }
                                } }
                        }
                        Rectangle {
                            visible: height > 4; clip: true
                            width: parent.width; radius: Theme.radiusCard
                            color: Theme.grouped
                            opacity: win.smartEditorOpen ? 1 : 0
                            height: win.smartEditorOpen
                                    ? smartEditorCol.implicitHeight + 24 : 0
                            Behavior on height { NumberAnimation {
                                duration: Theme.springMs
                                easing.type: Easing.OutCubic } }
                            Behavior on opacity { NumberAnimation {
                                duration: Theme.fadeMs } }
                            Column { id: smartEditorCol
                                     anchors.left: parent.left
                                     anchors.right: parent.right
                                     anchors.top: parent.top; anchors.margins: 12
                                     spacing: 10
                                Text { text: win.editingSmartId.length > 0
                                           ? qsTr("Edit Smart List") : qsTr("New Smart List")
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: Theme.title3
                                       font.weight: Font.DemiBold }
                                GlassTextField { id: smartNameField
                                                 width: parent.width
                                                 placeholder: qsTr("Smart list name") }
                                Flow { width: parent.width; spacing: 8
                                    Repeater { model: win.palette
                                        Rectangle { id: smartSwatch
                                            required property string modelData
                                            width: 24; height: 24; radius: 12
                                            color: modelData
                                            scale: smartSwatchArea.containsMouse
                                                   && !Theme.reduceMotion
                                                   ? 1.12 : 1
                                            Behavior on scale {
                                                NumberAnimation {
                                                    duration: Theme.reduceMotion
                                                              ? 0 : Theme.pressMs
                                                    easing.type: Easing.OutCubic } }
                                            border.color: smartSwatch.activeFocus
                                                ? Theme.focusRing
                                                : win.smartColor === modelData
                                                ? Theme.text
                                                : smartSwatchArea.containsMouse
                                                  ? Theme.focusRing : Theme.hairline
                                            border.width: smartSwatch.activeFocus
                                                || win.smartColor === modelData
                                                || smartSwatchArea.containsMouse
                                                ? 2 : 1
                                            activeFocusOnTab: true
                                            Keys.onSpacePressed:
                                                win.smartColor = smartSwatch.modelData
                                            Keys.onReturnPressed:
                                                win.smartColor = smartSwatch.modelData
                                            Keys.onEnterPressed:
                                                win.smartColor = smartSwatch.modelData
                                            Accessible.role: Accessible.RadioButton
                                            Accessible.focusable: true
                                            Accessible.name: win.colourName(
                                                smartSwatch.modelData)
                                            Accessible.checked:
                                                win.smartColor
                                                === smartSwatch.modelData
                                            Accessible.onPressAction:
                                                win.smartColor
                                                = smartSwatch.modelData
                                            GlassIcon { anchors.centerIn: parent
                                                visible: win.smartColor
                                                         === smartSwatch.modelData
                                                name: "check"
                                                width: 13; height: 13
                                                color: ["#ffd60a", "#64d2ff",
                                                        "#ff9f0a", "#30d158"]
                                                    .indexOf(smartSwatch.modelData) >= 0
                                                    ? "#1c1c20" : "white" }
                                            MouseArea { id: smartSwatchArea
                                                anchors.fill: parent
                                                anchors.margins: -4
                                                hoverEnabled: true
                                                onClicked: win.smartColor
                                                           = parent.modelData }
                                        } } }
                                Row { width: parent.width
                                    Text { width: parent.width - 54; height: 26
                                           verticalAlignment: Text.AlignVCenter
                                           text: qsTr("Flagged only"); color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.fontSize }
                                    GlassToggle { on: win.smartFlagged
                                                  onToggled: (v) => win.smartFlagged = v } }
                                Column { width: parent.width; spacing: 6
                                    SectionLabel { text: qsTr("Priority") }
                                    Flow { width: parent.width; spacing: 6
                                        Repeater { model: [
                                                { label: qsTr("Any"), value: 0 },
                                                { label: qsTr("Low +"), value: 1 },
                                                { label: qsTr("Medium +"), value: 2 },
                                                { label: qsTr("High"), value: 3 } ]
                                            ChoiceChip { required property var modelData
                                                         label: modelData.label
                                                         chosen: win.smartPriority === modelData.value
                                                         onPicked: win.smartPriority = modelData.value } } } }
                                Column { width: parent.width; spacing: 6
                                    SectionLabel { text: qsTr("Due") }
                                    Flow { width: parent.width; spacing: 6
                                        Repeater { model: [
                                                { label: qsTr("Any time"), value: "any" },
                                                { label: qsTr("Overdue"), value: "overdue" },
                                                { label: qsTr("Today"), value: "today" },
                                                { label: qsTr("7 days"), value: "week" },
                                                { label: qsTr("30 days"), value: "month" },
                                                { label: qsTr("No date"), value: "none" } ]
                                            ChoiceChip { required property var modelData
                                                         label: modelData.label
                                                         chosen: win.smartDueMode === modelData.value
                                                         onPicked: win.smartDueMode = modelData.value } } } }
                                GlassTextField { id: smartTagField
                                                 width: parent.width
                                                 placeholder: qsTr("Tag, e.g. #work (optional)") }
                                Column { width: parent.width; spacing: 6
                                    SectionLabel { text: qsTr("List") }
                                    Flow { width: parent.width; spacing: 6
                                        ChoiceChip { label: qsTr("Every list")
                                                     chosen: win.smartListId.length === 0
                                                     onPicked: win.smartListId = "" }
                                        Repeater { model: Reminders.lists
                                            ChoiceChip { required property var modelData
                                                         label: modelData.name
                                                         chosen: win.smartListId === modelData.id
                                                         onPicked: win.smartListId = modelData.id } } } }
                                Row { width: parent.width
                                    Text { width: parent.width - 54; height: 26
                                           verticalAlignment: Text.AlignVCenter
                                           text: qsTr("Include completed"); color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.fontSize }
                                    GlassToggle { on: win.smartCompleted
                                                  onToggled: (v) => win.smartCompleted = v } }
                                Text { visible: win.smartError.length > 0
                                       width: parent.width; wrapMode: Text.Wrap
                                       text: win.smartError
                                       color: win.dangerText; font.family: Theme.font
                                       font.pixelSize: Theme.callout }
                                Row { spacing: 8
                                    GlassButton { label: qsTr("Save"); primary: true
                                                  onClicked: win.saveSmart() }
                                    GlassButton { label: qsTr("Cancel")
                                        onClicked: win.requestCloseSmartEditor() } }
                                GlassButton {
                                    visible: win.editingSmartId.length > 0
                                    label: qsTr("Delete Smart List"); danger: true
                                    onClicked: deleteSmartDialog.open() }
                                Text { width: parent.width; wrapMode: Text.Wrap
                                       text: qsTr("Reminders matching every rule appear here automatically. Deleting a smart list never deletes reminders.")
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.subhead }
                            }
                        }
                    } } }
        }

        // ================= Main list =================
        Column {
            width: parent.width - sidebarItem.width - 16
                   - (win.inspectorOpen ? 302 : 0)
            height: parent.height; spacing: 0; topPadding: Theme.toolbarHeight
            Behavior on width { NumberAnimation { duration: Theme.springMs
                                                  easing.type: Easing.OutCubic } }
            Item { width: parent.width; height: 72
                Column { anchors.left: parent.left
                         anchors.leftMargin: Theme.margin
                         anchors.right: parent.right
                         anchors.rightMargin: Theme.margin + 52
                         anchors.verticalCenter: parent.verticalCenter
                         spacing: 2
                    Text { text: win.currentTitle()
                           width: parent.width; elide: Text.ElideRight
                           color: win.titleColor()
                           font.family: Theme.font
                           font.pixelSize: Theme.title1
                           font.weight: Font.DemiBold }
                    Text { text: {
                               Reminders.items.length
                               var rows = win.visibleRows()
                               var n = rows.length
                               var doneN = 0, overdueN = 0
                               for (var ri = 0; ri < rows.length; ++ri) {
                                   if (rows[ri].done) ++doneN
                                   else if (rows[ri].overdue
                                            || rows[ri].subtaskOverdue > 0)
                                       ++overdueN }
                               // macOS Completed grammar: "0 Completed",
                               // never "0 reminders" in this list.
                               var openN = n - doneN
                               var base = win.mode === "completed"
                                   ? qsTr("%1 Completed").arg(n)
                                   : (openN === 1 ? qsTr("1 reminder")
                                                  : qsTr("%1 reminders").arg(openN))
                                     + (doneN > 0
                                        ? qsTr(" \u00b7 %1 completed").arg(doneN)
                                        : "")
                               if (win.searchQuery.length > 0)
                                   base += qsTr(" matching “%1”")
                                               .arg(win.searchQuery)
                               if (win.mode !== "completed" && overdueN > 0)
                                   base += qsTr(" · %1 overdue").arg(overdueN)
                               // Honest sort state: a view sort
                               // hides the drag handles, say why.
                               if (win.sortMode !== "manual")
                                   base += qsTr(" · sorted by %1 — Manual sort to reorder")
                                       .arg(win.sortMode === "due"
                                            ? qsTr("due date")
                                            : win.sortMode === "title"
                                              ? qsTr("title")
                                              : qsTr("priority"))
                               return base
                           }
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout
                           width: parent.width; elide: Text.ElideRight
                           Accessible.role: Accessible.StaticText
                           Accessible.name: text } }
                // macOS grammar: a "Clear" text button, shown only
                // when there is something to clear (0 Completed = none).
                GlassGroup { anchors.right: parent.right
                             anchors.rightMargin: Theme.margin
                             anchors.verticalCenter: parent.verticalCenter
                             visible: win.mode === "completed"
                                      && Reminders.completedCount > 0
                    Rectangle { id: clearBtn
                                width: clearText.implicitWidth + 24
                                height: Theme.iconButtonH
                                radius: height / 2
                                color: clearArea.containsMouse
                                       ? Theme.hover : "transparent"
                                border.width: clearBtn.activeFocus ? 1 : 0
                                border.color: Theme.focusRing
                                objectName: "localFocus"
                                activeFocusOnTab: true
                                scale: clearArea.pressed
                                       && !Theme.reduceMotion
                                       ? Theme.pressScale : 1
                                Behavior on scale { NumberAnimation {
                                    duration: Theme.reduceMotion
                                              ? 0 : Theme.pressMs
                                    easing.type: Easing.OutCubic } }
                                Keys.onSpacePressed:
                                    win.clearConfirmOpen = true
                                Keys.onReturnPressed:
                                    win.clearConfirmOpen = true
                                Keys.onEnterPressed:
                                    win.clearConfirmOpen = true
                                Accessible.role: Accessible.Button
                                Accessible.name: qsTr("Clear completed")
                                Accessible.onPressAction:
                                    win.clearConfirmOpen = true
                                Text { id: clearText
                                       anchors.centerIn: parent
                                       text: qsTr("Clear")
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.callout
                                       font.weight: Font.DemiBold }
                                MouseArea { id: clearArea
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            onClicked: {
                                                clearBtn.forceActiveFocus()
                                                win.clearConfirmOpen = true } } } } }

            Item { width: parent.width; height: 36
                GlassSegmented { id: sortSegmented
                    anchors.right: parent.right
                    anchors.rightMargin: Theme.margin
                    anchors.verticalCenter: parent.verticalCenter
                    width: 340
                    options: [
                        { label: qsTr("Manual"), value: "manual" },
                        { label: qsTr("Due"), value: "due" },
                        { label: qsTr("Title"), value: "title" },
                        { label: qsTr("Priority"), value: "priority" } ]
                    value: win.sortMode
                    onChanged: function(v) { win.sortMode = v } } }
            Row { visible: win.mode !== "completed"
                  x: Theme.margin; width: parent.width - Theme.margin * 2
                  height: 44; spacing: 10
                GlassIcon { name: "plus"; width: 16; height: 16
                            anchors.verticalCenter: parent.verticalCenter
                            color: Theme.muted }
                GlassTextField { id: quickField
                                 color: "transparent"; border.color: "transparent"
                                 width: parent.width - 32
                                 anchors.verticalCenter: parent.verticalCenter
                                 placeholder: qsTr("New Reminder")
                                 onAccepted: win.quickAdd() } }
            // Live natural-language preview: exactly what Enter will
            // create, so a stripped date phrase is never a surprise.
            Item { id: quickPreview
                   width: parent.width
                   property var parsed: Reminders.parseQuickAdd(quickField.text)
                   visible: win.mode !== "completed" && parsed.matched
                            && quickField.text.trim().length > 0
                   height: visible ? 20 : 0
                Accessible.role: Accessible.StaticText
                Accessible.name: quickPreview.parsed.summary
                Text { anchors.left: parent.left
                       anchors.leftMargin: Theme.margin + 32
                       anchors.right: parent.right
                       anchors.rightMargin: Theme.margin
                       anchors.verticalCenter: parent.verticalCenter
                       elide: Text.ElideRight
                       text: quickPreview.parsed.title.length === 0
                           ? qsTr("Add a title — %1 recognised")
                                 .arg(quickPreview.parsed.summary)
                           : "“" + quickPreview.parsed.title + "”"
                             + (quickPreview.parsed.summary.length > 0
                                ? " · " + quickPreview.parsed.summary : "")
                       color: quickPreview.parsed.title.length === 0
                           ? win.dangerText : Theme.accentText
                       font.family: Theme.font
                       font.pixelSize: Theme.callout } }
            Text { visible: win.quickFeedback.length > 0
                   anchors.left: parent.left
                   anchors.leftMargin: Theme.margin + 32
                   text: win.quickFeedback; color: Theme.accentText
                   font.family: Theme.font; font.pixelSize: Theme.callout
                   Accessible.role: Accessible.AlertMessage
                   Accessible.name: win.quickFeedback }
            Rectangle { anchors.left: parent.left
                        anchors.leftMargin: Theme.margin + 32
                        anchors.right: parent.right
                        anchors.rightMargin: Theme.margin
                        height: 1; color: Theme.separator }

            Item { width: parent.width
                   // Column topPadding (toolbar) + header 72 +
                   // quick-add 44 + separator 1 must all come off,
                   // or the list bottom and the error line sit
                   // 52px below the window and the empty state
                   // centres visibly low.
                   height: parent.height - Theme.toolbarHeight - 72 - 45 - 36
                           - quickPreview.height
                           - (errorText.visible
                              ? errorText.implicitHeight + 8 : 0)
                   EmptyState { visible: rowsRepeater.count === 0
                                anchors.centerIn: parent
                                icon: win.searchQuery.length > 0 ? "search"
                                    : win.mode === "flagged" ? "flag"
                                    : win.mode === "completed" ? "check"
                                    : win.mode === "scheduled" ? "recents"
                                    : win.mode === "smart" ? "filter"
                                    : win.mode === "all" ? "list"
                                    : "calendar"
                                title: win.emptyTitle()
                                detail: win.emptyDetail() }
                   Flickable { id: rowsFlick
                               anchors.fill: parent; clip: true
                               contentHeight: rowsCol.implicitHeight + 16
                               interactive: !win.dragging
                       Column { id: rowsCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.leftMargin: 12; anchors.rightMargin: 12
                                Repeater {
                                    id: rowsRepeater
                                    model: { Reminders.items
                                             return win.visibleRows() }
                                    Rectangle {
                                        id: remRow
                                        required property var modelData
                                        required property int index
                                        property bool isRemRow: true
                                        property string reminderId:
                                            remRow.modelData.id
                                        width: rowsCol.width
                                        height: rowCol.implicitHeight + 20
                                        radius: Theme.radiusMedia
                                        activeFocusOnTab: true
                                        onActiveFocusChanged:
                                            if (activeFocus) {
                                                win.selectedId
                                                    = remRow.modelData.id
                                                win.revealFocus(remRow) }
                                        Keys.onReturnPressed:
                                            win.openInspector(remRow.modelData)
                                        Keys.onEnterPressed:
                                            win.openInspector(remRow.modelData)
                                        Keys.onUpPressed:
                                            win.focusRowAt(remRow.index - 1)
                                        Keys.onDownPressed:
                                            win.focusRowAt(remRow.index + 1)
                                        // Home/End/Page keys: no Keys.on*Pressed handler
                                        // exists for them in QtQuick; dispatched in
                                        // Keys.onPressed below (shell-degraded fix).
                                        Keys.onSpacePressed:
                                            Reminders.toggleDone(remRow.modelData.id)
                                        Keys.onPressed: function(e) {
                                            if (e.key === Qt.Key_Home) { win.focusRowAt(0); e.accepted = true }
                                            else if (e.key === Qt.Key_End) { win.focusRowAt(rowsRepeater.count - 1); e.accepted = true }
                                            if (e.text.toLowerCase() === "f") {
                                                Reminders.toggleFlag(remRow.modelData.id)
                                                e.accepted = true }
                                            else if (e.key === Qt.Key_Menu
                                                     || (e.key === Qt.Key_F10
                                                         && (e.modifiers
                                                             & Qt.ShiftModifier))) {
                                                var pt = remRow.mapToItem(
                                                    win.contentItem, 24, 24)
                                                win.ctxId = remRow.modelData.id
                                                win.ctxFlagged = remRow.modelData.flagged
                                                win.ctxDone = remRow.modelData.done
                                                win.ctxInvoker = remRow
                                                win.ctxX = pt.x; win.ctxY = pt.y
                                                win.ctxOpen = true
                                                e.accepted = true } }
                                        border.width: remRow.activeFocus
                                                      ? 1 : 0
                                        border.color: Theme.focusRing
                                        Accessible.role: Accessible.ListItem
                                        Accessible.focusable: true
                                        Accessible.name: remRow.modelData.title
                                        Accessible.selected:
                                            win.selectedId
                                                === remRow.modelData.id
                                        Accessible.description:
                                            win.rowSummary(remRow.modelData)
                                        Accessible.onPressAction:
                                            win.selectedId
                                                = remRow.modelData.id
                                        opacity: win.dragging
                                            && win.dragId === modelData.id
                                            ? 0.45 : 1
                                        Behavior on opacity { NumberAnimation {
                                            duration: Theme.fadeMs } }
                                        color: win.selectedId === modelData.id
                                            ? Theme.selection
                                            : rowArea.containsMouse ? Theme.hover
                                                                    : "transparent"
                                        GlassTooltip { text: remRow.modelData.title
                                            shown: rowArea.containsMouse
                                                   && rowTitle.truncated }
                                        MouseArea { id: rowArea
                                                    anchors.fill: parent
                                                    hoverEnabled: true; z: -1
                                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                                    onClicked: function(mouse) {
                                                        win.selectedId = remRow.modelData.id
                                                        if (mouse.button === Qt.RightButton) {
                                                            var pt = remRow.mapToItem(win.contentItem, mouse.x, mouse.y)
                                                            win.ctxId = remRow.modelData.id
                                                            win.ctxFlagged = remRow.modelData.flagged
                                                            win.ctxDone = remRow.modelData.done
                                                            win.ctxInvoker = remRow
                                                            win.ctxX = pt.x; win.ctxY = pt.y
                                                            win.ctxOpen = true } }
                                                    onDoubleClicked:
                                                        win.openInspector(remRow.modelData) }
                                        Rectangle { id: doneBox
                                            anchors.left: parent.left
                                            anchors.leftMargin: 12
                                            anchors.top: parent.top
                                            anchors.topMargin: 12
                                            width: 22; height: 22; radius: 11
                                            color: remRow.modelData.done
                                                ? remRow.modelData.listColor
                                                : doneArea.containsMouse
                                                  ? Theme.hover : "transparent"
                                            Behavior on color {
                                                ColorAnimation {
                                                    duration: Theme.fadeMs } }
                                            border.color: doneBox.activeFocus
                                                ? Theme.focusRing
                                                : remRow.modelData.listColor
                                            border.width: doneBox.activeFocus
                                                          ? 1 : 2
                                            activeFocusOnTab: false
                                            onActiveFocusChanged: if (activeFocus)
                                                win.revealFocus(doneBox)
                                            Keys.onSpacePressed:
                                                Reminders.toggleDone(remRow.modelData.id)
                                            Keys.onReturnPressed:
                                                Reminders.toggleDone(remRow.modelData.id)
                                            Keys.onEnterPressed:
                                                Reminders.toggleDone(remRow.modelData.id)
                                            GlassIcon { anchors.centerIn: parent
                                                   visible: remRow.modelData.done
                                                   name: "check"
                                                   width: 13; height: 13
                                                   color: ["#ffd60a", "#64d2ff",
                                                           "#ff9f0a", "#30d158"]
                                                       .indexOf(remRow.modelData.listColor) >= 0
                                                       ? "#1c1c20" : "white" }
                                            MouseArea { id: doneArea
                                                anchors.fill: parent
                                                anchors.margins: -6
                                                hoverEnabled: true
                                                onClicked: Reminders.toggleDone(remRow.modelData.id) }
                                            Accessible.role: Accessible.CheckBox
                                            Accessible.focusable: true
                                            Accessible.name: remRow.modelData.title
                                            Accessible.checked: remRow.modelData.done
                                            Accessible.onPressAction:
                                                Reminders.toggleDone(remRow.modelData.id)
                                        }
                                        Column { id: rowCol
                                                 anchors.left: parent.left
                                                 anchors.leftMargin: 46
                                                 anchors.right: parent.right
                                                 anchors.rightMargin:
                                                     win.reorderable()
                                                     ? 108 : 86
                                                 anchors.top: parent.top
                                                 anchors.topMargin: 10
                                                 spacing: 2
                                            Row { spacing: 6; width: parent.width
                                                Text { visible: remRow.modelData.priority > 0
                                                       text: ["", "!", "!!", "!!!"][remRow.modelData.priority]
                                                       // Mac priority marks are orange.
                                                       color: Theme.dark ? "#ff9f0a" : "#d96c00"
                                                       font.family: Theme.font
                                                       font.pixelSize: Theme.subhead
                                                       font.weight: Font.DemiBold }
                                                Text { id: rowTitle
                                                       text: remRow.modelData.title
                                                       font.family: Theme.font
                                                       font.pixelSize: Theme.fontSize
                                                       font.strikeout: remRow.modelData.done
                                                       color: remRow.modelData.done
                                                              ? Theme.muted
                                                              : Theme.text
                                                       width: parent.width
                                                           - (remRow.modelData.priority > 0
                                                              ? 34 : 0)
                                                       elide: Text.ElideRight } }
                                            Text { visible: remRow.modelData.notes
                                                            && remRow.modelData.notes.length > 0
                                                   text: remRow.modelData.notes
                                                   color: Theme.muted
                                                   font.family: Theme.font
                                                   font.pixelSize: Theme.callout
                                                   width: parent.width
                                                   elide: Text.ElideRight }
                                            // Flow, not a clipped Row:
                                            // with the inspector open
                                            // the meta items wrap to a
                                            // second line instead of
                                            // silently disappearing.
                                            Flow { spacing: 8; width: parent.width
                                                Text { visible: remRow.modelData.dueLabel.length > 0
                                                       text: remRow.modelData.dueLabel
                                                       color: remRow.modelData.overdue
                                                           ? win.dangerText
                                                           : remRow.modelData.dueToday
                                                             ? Theme.accentText : Theme.muted
                                                       font.family: Theme.font
                                                       font.pixelSize: Theme.callout
                                                       font.weight: remRow.modelData.overdue
                                                           ? Font.DemiBold : Font.Normal }
                                                Text { visible: (remRow.modelData.tags || "").length > 0
                                                       text: remRow.modelData.tags.split(",").map(
                                                           function(t) { return "#" + t.trim() }).join(" ")
                                                       color: Theme.accentText
                                                       font.family: Theme.font
                                                       font.pixelSize: Theme.callout
                                                       width: Math.min(implicitWidth,
                                                           parent.width * 0.38)
                                                       elide: Text.ElideRight }
                                                Text { visible: (remRow.modelData.location || "").length > 0
                                                       text: remRow.modelData.location
                                                       color: Theme.muted
                                                       font.family: Theme.font
                                                       font.pixelSize: Theme.callout
                                                       width: Math.min(implicitWidth,
                                                           parent.width * 0.3)
                                                       elide: Text.ElideRight }
                                                Row { visible: remRow.modelData.repeat
                                                                && remRow.modelData.repeat !== "Never"
                                                      spacing: 3
                                                    GlassIcon { name: "repeat"
                                                        width: 12; height: 12
                                                        color: Theme.muted
                                                        anchors.verticalCenter:
                                                            parent.verticalCenter }
                                                    Text { text: remRow.modelData.repeat
                                                           color: Theme.muted
                                                           font.family: Theme.font
                                                           font.pixelSize: Theme.callout } }
                                                Text { visible: remRow.modelData.subtaskOverdue > 0
                                                           || remRow.modelData.subtaskFlagged > 0
                                                       text: remRow.modelData.subtaskOverdue > 0
                                                           ? (remRow.modelData.subtaskOverdue === 1
                                                              ? qsTr("1 overdue subtask")
                                                              : qsTr("%1 overdue subtasks")
                                                                    .arg(remRow.modelData.subtaskOverdue))
                                                           : (remRow.modelData.subtaskFlagged === 1
                                                              ? qsTr("1 flagged subtask")
                                                              : qsTr("%1 flagged subtasks")
                                                                    .arg(remRow.modelData.subtaskFlagged))
                                                       color: remRow.modelData.subtaskOverdue > 0
                                                           ? win.dangerText : win.warningText
                                                       font.family: Theme.font
                                                       font.pixelSize: Theme.callout
                                                       font.weight: remRow.modelData.subtaskOverdue > 0
                                                           ? Font.DemiBold : Font.Normal }
                                                Text { visible: remRow.modelData.subtaskTotal > 0
                                                       text: qsTr("%1/%2 subtasks")
                                                           .arg(remRow.modelData.subtaskDone)
                                                           .arg(remRow.modelData.subtaskTotal)
                                                       color: remRow.modelData.subtaskOpen === 0
                                                           ? Theme.accentText : Theme.muted
                                                       font.family: Theme.font
                                                       font.pixelSize: Theme.callout }
                                                Row { visible: win.mode !== "list"
                                                      spacing: 4
                                                    Rectangle { width: 8; height: 8
                                                                radius: 4
                                                                anchors.verticalCenter: parent.verticalCenter
                                                                color: remRow.modelData.listColor }
                                                    Text { text: remRow.modelData.listName
                                                           color: Theme.muted
                                                           font.family: Theme.font
                                                           font.pixelSize: Theme.callout
                                                           width: Math.min(implicitWidth, 110)
                                                           elide: Text.ElideRight } } }
                                            Item { visible: remRow.modelData.subtaskTotal > 0
                                                   width: Math.min(parent.width, 180)
                                                   height: 9
                                            Rectangle { anchors.bottom: parent.bottom
                                                        width: parent.width
                                                        height: 3; radius: 1.5
                                                        color: Theme.separator
                                                Rectangle { height: parent.height
                                                            radius: parent.radius
                                                            color: remRow.modelData.listColor
                                                            width: remRow.modelData.subtaskTotal > 0
                                                                ? parent.width
                                                                  * remRow.modelData.subtaskDone
                                                                  / remRow.modelData.subtaskTotal
                                                                : 0
                                                            Behavior on width { NumberAnimation {
                                                                duration: Theme.fadeMs
                                                                easing.type: Easing.OutCubic } } } } }
                                        }
                                        Row { anchors.right: parent.right
                                              anchors.rightMargin: 8
                                              anchors.top: parent.top
                                              anchors.topMargin: 8; spacing: 2
                                            Rectangle { id: flagBtn
                                                        width: 28; height: 28
                                                        radius: 14
                                                        color: flagArea.pressed
                                                            ? Theme.selection
                                                            : flagArea.containsMouse
                                                            ? Theme.hover : "transparent"
                                                        Behavior on color {
                                                            ColorAnimation {
                                                                duration: Theme.fadeMs } }
                                                        border.width: flagBtn.activeFocus ? 1 : 0
                                                        border.color: Theme.focusRing
                                                        activeFocusOnTab: false
                                            onActiveFocusChanged: if (activeFocus)
                                                win.revealFocus(flagBtn)
                                                        Keys.onSpacePressed:
                                                            Reminders.toggleFlag(remRow.modelData.id)
                                                        Keys.onReturnPressed:
                                                            Reminders.toggleFlag(remRow.modelData.id)
                                                        Keys.onEnterPressed:
                                                            Reminders.toggleFlag(remRow.modelData.id)
                                                GlassIcon { anchors.centerIn: parent
                                                       // Flag, not star:
                                                       // the action, the
                                                       // Flagged list and
                                                       // the inspector all
                                                       // use the flag glyph.
                                                       name: "flag"
                                                       weight: remRow.modelData.flagged
                                                               ? "fill" : "bold"
                                                       width: 16; height: 16
                                                       color: remRow.modelData.flagged
                                                           ? win.warningText
                                                           : Theme.muted
                                                       opacity: remRow.modelData.flagged
                                                           || rowArea.containsMouse
                                                           || flagBtn.activeFocus ? 1 : 0
                                                       Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } } }
                                                MouseArea { id: flagArea
                                                            anchors.fill: parent
                                                            hoverEnabled: true
                                                            onClicked: Reminders.toggleFlag(remRow.modelData.id) }
                                                Accessible.role: Accessible.CheckBox
                                                Accessible.focusable: true
                                                Accessible.name: remRow.modelData.flagged
                                                    ? qsTr("Unflag") : qsTr("Flag")
                                                Accessible.checked:
                                                    remRow.modelData.flagged
                                                Accessible.onPressAction:
                                                    Reminders.toggleFlag(remRow.modelData.id) }
                                            GlassIconButton { id: detailsBtn
                                                activeFocusOnTab: false
                                                icon: "info"
                                                label: qsTr("Details")
                                                implicitWidth: 28
                                                implicitHeight: 28
                                                opacity: rowArea.containsMouse
                                                    || detailsBtn.activeFocus
                                                    || win.selectedId === remRow.modelData.id
                                                    ? 1 : 0
                                                Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
                                                onClicked: win.openInspector(remRow.modelData) }
                                            // Drag handle (manual order
                                            // only): grip dots, quiet
                                            // until hover/selection.
                                            Item { id: dragHandle
                                                width: win.reorderable()
                                                       ? 20 : 0
                                                height: 28
                                                visible: win.reorderable()
                                                opacity: rowArea.containsMouse
                                                    || handleArea.containsMouse
                                                    || win.selectedId
                                                       === remRow.modelData.id
                                                    || (win.dragging
                                                        && win.dragId
                                                           === remRow.modelData.id)
                                                    ? 1 : 0
                                                Behavior on opacity {
                                                    NumberAnimation {
                                                        duration: Theme.fadeMs } }
                                                Column { anchors.centerIn: parent
                                                         spacing: Theme.space4
                                                    Repeater { model: 3
                                                        Row { spacing: Theme.space4
                                                            Rectangle {
                                                                width: 3; height: 3
                                                                radius: 1.5
                                                                color: Theme.muted }
                                                            Rectangle {
                                                                width: 3; height: 3
                                                                radius: 1.5
                                                                color: Theme.muted } } } }
                                                MouseArea { id: handleArea
                                                    anchors.fill: parent
                                                    anchors.margins: -3
                                                    hoverEnabled: true
                                                    preventStealing: true
                                                    cursorShape: win.dragging
                                                        ? Qt.ClosedHandCursor
                                                        : Qt.OpenHandCursor
                                                    onPressed: function(mouse) {
                                                        win.selectedId
                                                            = remRow.modelData.id
                                                        win.dragId
                                                            = remRow.modelData.id
                                                        win.dragSrcIndex
                                                            = remRow.index
                                                        win.dragging = false
                                                        var pt = handleArea.mapToItem(
                                                            rowsCol, mouse.x,
                                                            mouse.y)
                                                        win.dragStartY = pt.y
                                                        win.dragPointerY = pt.y
                                                        win.updateDrop(pt.y) }
                                                    onPositionChanged: function(mouse) {
                                                        if (!handleArea.pressed)
                                                            return
                                                        var pt = handleArea.mapToItem(
                                                            rowsCol, mouse.x,
                                                            mouse.y)
                                                        win.dragPointerY = pt.y
                                                        win.dragViewportY
                                                            = handleArea.mapToItem(
                                                                rowsFlick,
                                                                mouse.x,
                                                                mouse.y).y
                                                        if (!win.dragging
                                                                && Math.abs(pt.y
                                                                    - win.dragStartY)
                                                                    > 4)
                                                            win.dragging = true
                                                        if (win.dragging)
                                                            win.updateDrop(pt.y) }
                                                    onReleased: win.finishDrag()
                                                    onCanceled: win.cancelDrag() }
                                                Accessible.role: Accessible.Button
                                                Accessible.focusable: true
                                                Accessible.name: qsTr("Drag to reorder") } }
                                        Rectangle { anchors.bottom: parent.bottom
                                                    anchors.left: parent.left
                                                    anchors.leftMargin: 46
                                                    anchors.right: parent.right
                                                    anchors.rightMargin: 12
                                                    height: 1
                                                    color: Theme.separator }
                                    }
                                }
                       }
                       // Live insertion indicator while dragging:
                       // accent rule at the boundary the reminder
                       // will land on (hidden at its own slot).
                       Item { id: dropIndicator
                              x: 12; width: rowsCol.width
                              y: win.dropIndicatorY - 1
                              height: 2; z: 5
                              visible: win.dragging
                                  && win.dropBoundary >= 0
                                  && win.dropBoundary !== win.dragSrcIndex
                                  && win.dropBoundary !== win.dragSrcIndex + 1
                           Rectangle { anchors.fill: parent; radius: 1
                                       color: Theme.accent }
                           Rectangle { x: -3; y: -3; width: 8; height: 8
                                       radius: 4; color: Theme.accent } }
                       // Edge autoscroll while dragging past the
                       // visible rows.
                       Timer { interval: 16; repeat: true
                               running: win.dragging
                               onTriggered: {
                                   var maxY = Math.max(0,
                                       rowsFlick.contentHeight
                                       - rowsFlick.height)
                                   var dy = 0
                                   if (win.dragViewportY < 36)
                                       dy = -8
                                   else if (win.dragViewportY
                                            > rowsFlick.height - 36)
                                       dy = 8
                                   if (dy === 0) return
                                   var next = Math.max(0, Math.min(maxY,
                                       rowsFlick.contentY + dy))
                                   win.dragPointerY += next
                                       - rowsFlick.contentY
                                   rowsFlick.contentY = next
                                   win.updateDrop(win.dragPointerY)
                               } }
                   }
            }
            Text { id: errorText
                   visible: Reminders.error.length > 0
                   anchors.left: parent.left
                   anchors.leftMargin: Theme.margin
                   text: Reminders.error; color: win.dangerText
                   Accessible.role: Accessible.AlertMessage
                   Accessible.name: Reminders.error
                   font.family: Theme.font; font.pixelSize: Theme.callout
                   width: parent.width - 40; wrapMode: Text.Wrap }
        }

        // ================= Inspector =================
        Item {
            visible: width > 4; clip: true
            width: win.inspectorOpen ? 302 : 0; height: parent.height
            Behavior on width { NumberAnimation { duration: Theme.springMs
                                                  easing.type: Easing.OutCubic } }
            Rectangle { anchors.left: parent.left; width: 1
                        height: parent.height; color: Theme.separator }
            Flickable { anchors.fill: parent; clip: true
                        contentHeight: inspCol.implicitHeight + 36
                Column { id: inspCol
                         anchors.left: parent.left; anchors.right: parent.right
                         anchors.top: parent.top; anchors.margins: Theme.margin
                         anchors.topMargin: Theme.toolbarHeight + 14
                         spacing: Theme.space12
                    Item { width: parent.width; height: 30
                        Text { text: win.creating ? qsTr("New Reminder")
                                                  : qsTr("Reminder")
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.title3
                               font.weight: Font.DemiBold
                               anchors.verticalCenter: parent.verticalCenter }
                        GlassGroup { anchors.right: parent.right
                                     anchors.verticalCenter: parent.verticalCenter
                            GlassIconButton { icon: "x"; label: qsTr("Close")
                                implicitWidth: 28; implicitHeight: 24
                                onClicked: win.requestCloseInspector() } } }
                    GroupedSection { title: qsTr("Title")
                        Item { width: parent.width; height: 48
                            GlassTextField { id: titleField
                                anchors.left: parent.left
                                anchors.leftMargin: 10
                                anchors.right: parent.right
                                anchors.rightMargin: 10
                                anchors.verticalCenter: parent.verticalCenter
                                placeholder: qsTr("Reminder title")
                                onAccepted: win.saveInspector() } } }
                    GroupedSection { title: qsTr("Notes")
                        Item { width: parent.width; height: 76
                            Rectangle { anchors.fill: parent
                                        anchors.margins: 8
                                        radius: Theme.radiusRow
                                        color: Theme.grouped
                                        border.width: notesField.activeFocus ? 1 : 0
                                        border.color: Theme.focusRing
                                TextEdit { id: notesField
                                    anchors.fill: parent; anchors.margins: 8
                                    wrapMode: TextEdit.Wrap
                                    color: Theme.text
                                    font.family: Theme.font
                                    font.pixelSize: Theme.fontSize
                                    Accessible.role: Accessible.EditableText
                                    Accessible.name: qsTr("Notes") }
                                Text { visible: notesField.text.length === 0
                                       anchors.left: parent.left
                                       anchors.leftMargin: 8
                                       anchors.top: parent.top
                                       anchors.topMargin: 8
                                       text: qsTr("Add a note")
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize } } } }
                    GroupedSection { title: qsTr("Subtasks")
                        Column { id: subCol
                                 width: parent.width; spacing: 0
                                 topPadding: 6; bottomPadding: 10
                            Text { visible: win.creating
                                   anchors.left: parent.left
                                   anchors.leftMargin: 10
                                   width: parent.width - 20; wrapMode: Text.Wrap
                                   text: qsTr("Save the reminder first, then add subtasks here.")
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout }
                            Text { visible: !win.creating
                                              && subRepeater.count === 0
                                   anchors.left: parent.left
                                   anchors.leftMargin: 10
                                   width: parent.width - 20
                                   text: qsTr("No subtasks yet.")
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout }
                            Repeater { id: subRepeater
                                model: { Reminders.items
                                         return win.inspectorSubtasks() }
                                Item { id: subRow
                                    required property var modelData
                                    required property int index
                                    readonly property bool hasMeta:
                                        subRow.modelData.flagged
                                        || (subRow.modelData.dueLabel || "").length > 0
                                    // Hover/focus actions only:
                                    // reserving their 146px at
                                    // rest truncated every title
                                    // to ~80px in the inspector.
                                    readonly property bool actionsShown:
                                        subHover.containsMouse
                                        || subFlagBtn.activeFocus
                                        || subDueBtn.activeFocus
                                        || subUpBtn.activeFocus
                                        || subDownBtn.activeFocus
                                        || subDeleteBtn.activeFocus
                                    width: parent.width
                                    height: subRow.hasMeta ? 46 : 32
                                    opacity: win.subDragging
                                             && win.subDragId
                                                === subRow.modelData.id
                                             ? 0.45 : 1
                                    MouseArea { id: subHover
                                                anchors.fill: parent
                                                hoverEnabled: true; z: -1
                                                acceptedButtons: Qt.NoButton }
                                    // Insertion indicator: accent
                                    // rule at the boundary the
                                    // subtask will land on (hidden
                                    // at its own slot).
                                    Rectangle {
                                        anchors.left: parent.left
                                        anchors.leftMargin: 10
                                        anchors.right: parent.right
                                        anchors.rightMargin: 10
                                        anchors.top: parent.top
                                        height: 2; radius: 1; z: 5
                                        color: Theme.accent
                                        visible: win.subDragging
                                            && win.subDropBoundary
                                               === subRow.index
                                            && win.subDropBoundary
                                               !== win.subDragSrcIndex
                                            && win.subDropBoundary
                                               !== win.subDragSrcIndex + 1 }
                                    Rectangle {
                                        anchors.left: parent.left
                                        anchors.leftMargin: 10
                                        anchors.right: parent.right
                                        anchors.rightMargin: 10
                                        anchors.bottom: parent.bottom
                                        height: 2; radius: 1; z: 5
                                        color: Theme.accent
                                        visible: win.subDragging
                                            && subRow.index
                                               === subRepeater.count - 1
                                            && win.subDropBoundary
                                               === subRepeater.count
                                            && win.subDropBoundary
                                               !== win.subDragSrcIndex
                                            && win.subDropBoundary
                                               !== win.subDragSrcIndex + 1 }
                                    Rectangle { id: subDoneBox
                                        anchors.left: parent.left
                                        anchors.leftMargin: 10
                                        anchors.verticalCenter: parent.verticalCenter
                                        width: 18; height: 18; radius: 9
                                        color: subRow.modelData.done
                                            ? Theme.accent
                                            : subDoneArea.containsMouse
                                              ? Theme.hover : "transparent"
                                        Behavior on color { ColorAnimation {
                                            duration: Theme.fadeMs } }
                                        border.color: Theme.focusRing
                                        border.width: subDoneBox.activeFocus
                                                      ? 1 : 1.5
                                        activeFocusOnTab: true
                                        Keys.onSpacePressed:
                                            Reminders.toggleSubtask(
                                                win.editingId,
                                                subRow.modelData.id)
                                        Keys.onReturnPressed:
                                            Reminders.toggleSubtask(
                                                win.editingId,
                                                subRow.modelData.id)
                                        Keys.onEnterPressed:
                                            Reminders.toggleSubtask(
                                                win.editingId,
                                                subRow.modelData.id)
                                        GlassIcon { anchors.centerIn: parent
                                               visible: subRow.modelData.done
                                               name: "check"
                                               width: 11; height: 11
                                               color: "white" }
                                        MouseArea { id: subDoneArea
                                            anchors.fill: parent
                                            anchors.margins: -5
                                            hoverEnabled: true
                                            onClicked: Reminders.toggleSubtask(
                                                win.editingId,
                                                subRow.modelData.id) }
                                        Accessible.role: Accessible.CheckBox
                                        Accessible.focusable: true
                                        Accessible.name: subRow.modelData.title
                                        Accessible.checked: subRow.modelData.done
                                        Accessible.onPressAction:
                                            Reminders.toggleSubtask(
                                                win.editingId,
                                                subRow.modelData.id) }
                                    Text { visible: win.editingSubtaskId
                                                    !== subRow.modelData.id
                                           anchors.left: parent.left
                                           anchors.leftMargin: 36
                                           anchors.right: parent.right
                                           anchors.rightMargin:
                                               subRow.actionsShown ? 146 : 10
                                           anchors.top: parent.top
                                           anchors.topMargin: subRow.hasMeta ? 5 : 8
                                           text: subRow.modelData.title
                                           color: subRow.modelData.done
                                                  ? Theme.muted : Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.fontSize
                                           font.strikeout: subRow.modelData.done
                                           elide: Text.ElideRight
                                        MouseArea { anchors.fill: parent
                                            onDoubleClicked:
                                                win.editingSubtaskId
                                                    = subRow.modelData.id } }
                                    GlassTextField {
                                        visible: win.editingSubtaskId
                                                 === subRow.modelData.id
                                        anchors.left: parent.left
                                        anchors.leftMargin: 36
                                        anchors.right: parent.right
                                        anchors.rightMargin:
                                            subRow.actionsShown ? 146 : 10
                                        anchors.top: parent.top
                                        anchors.topMargin: subRow.hasMeta ? 2 : 4
                                        text: subRow.modelData.title
                                        onVisibleChanged: if (visible)
                                                              forceActiveFocus()
                                        onAccepted: {
                                            Reminders.renameSubtask(
                                                win.editingId,
                                                subRow.modelData.id, text)
                                            if (!Reminders.error)
                                                win.editingSubtaskId = "" }
                                        Keys.onEscapePressed:
                                            win.editingSubtaskId = "" }
                                    Text { visible: subRow.hasMeta
                                           anchors.left: parent.left
                                           anchors.leftMargin: 36
                                           anchors.right: parent.right
                                           anchors.rightMargin: 10
                                           anchors.top: parent.top
                                           anchors.topMargin: 25
                                           elide: Text.ElideRight
                                           text: (subRow.modelData.flagged
                                                  ? qsTr("Flagged")
                                                    + ((subRow.modelData.dueLabel || "").length > 0
                                                       ? " · " : "")
                                                  : "")
                                               + (subRow.modelData.dueLabel || "")
                                           color: subRow.modelData.overdue
                                               ? win.dangerText
                                               : subRow.modelData.dueToday
                                                 ? Theme.accentText : Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: Theme.callout
                                           font.weight: subRow.modelData.overdue
                                               ? Font.DemiBold : Font.Normal }
                                    // Drag handle: grip dots,
                                    // quiet until hover/drag (the
                                    // chevrons in the action row
                                    // stay as the keyboard twin).
                                    Item { id: subGrip
                                           anchors.right: parent.right
                                           anchors.rightMargin: 124
                                           anchors.top: parent.top
                                           anchors.topMargin: 4
                                           width: 18; height: 24
                                           visible: subRepeater.count > 1
                                           opacity: subHover.containsMouse
                                               || subGripArea.containsMouse
                                               || (win.subDragging
                                                   && win.subDragId
                                                      === subRow.modelData.id)
                                               ? 1 : 0
                                           Behavior on opacity {
                                               NumberAnimation {
                                                   duration: Theme.fadeMs } }
                                           Column { anchors.centerIn: parent
                                                    spacing: Theme.space4
                                               Repeater { model: 3
                                                   Row { spacing: Theme.space4
                                                       Rectangle {
                                                           width: 3; height: 3
                                                           radius: 1.5
                                                           color: Theme.muted }
                                                       Rectangle {
                                                           width: 3; height: 3
                                                           radius: 1.5
                                                           color: Theme.muted } } } }
                                           MouseArea { id: subGripArea
                                               anchors.fill: parent
                                               anchors.margins: -3
                                               hoverEnabled: true
                                               preventStealing: true
                                               cursorShape: win.subDragging
                                                   ? Qt.ClosedHandCursor
                                                   : Qt.OpenHandCursor
                                               onPressed: function(mouse) {
                                                   win.subDragId
                                                       = subRow.modelData.id
                                                   win.subDragSrcIndex
                                                       = subRow.index
                                                   win.subDragging = false
                                                   var pt = subGripArea.mapToItem(
                                                       subCol, mouse.x,
                                                       mouse.y)
                                                   win.subDragStartY = pt.y
                                                   win.updateSubDrop(pt.y) }
                                               onPositionChanged: function(mouse) {
                                                   if (!subGripArea.pressed)
                                                       return
                                                   var pt = subGripArea.mapToItem(
                                                       subCol, mouse.x,
                                                       mouse.y)
                                                   if (!win.subDragging
                                                           && Math.abs(pt.y
                                                               - win.subDragStartY)
                                                               > 4)
                                                       win.subDragging = true
                                                   if (win.subDragging)
                                                       win.updateSubDrop(pt.y) }
                                               onReleased: win.finishSubDrag()
                                               onCanceled: win.cancelSubDrag() }
                                           Accessible.role: Accessible.Button
                                           Accessible.focusable: true
                                           Accessible.name: qsTr("Drag to reorder subtask") }
                                    Row { anchors.right: parent.right
                                          anchors.rightMargin: 4
                                          anchors.top: parent.top
                                          anchors.topMargin: 4
                                          spacing: 0
                                          opacity: subRow.actionsShown ? 1 : 0
                                          Behavior on opacity { NumberAnimation {
                                              duration: Theme.fadeMs } }
                                        GlassIconButton { id: subFlagBtn
                                            icon: "flag"
                                            label: subRow.modelData.flagged
                                                ? qsTr("Unflag subtask")
                                                : qsTr("Flag subtask")
                                            implicitWidth: 24
                                            implicitHeight: 24
                                            onClicked: Reminders.toggleSubtaskFlag(
                                                win.editingId,
                                                subRow.modelData.id) }
                                        GlassIconButton { id: subDueBtn
                                            icon: "calendar"
                                            label: qsTr("Subtask due date")
                                            implicitWidth: 24
                                            implicitHeight: 24
                                            onClicked: win.openSubDue(this,
                                                subRow.modelData) }
                                        GlassIconButton { id: subUpBtn
                                            icon: "chevron-up"
                                            label: qsTr("Move up")
                                            implicitWidth: 24
                                            implicitHeight: 24
                                            enabled: subRow.index > 0
                                            onClicked: Reminders.moveSubtask(
                                                win.editingId,
                                                subRow.modelData.id, -1) }
                                        GlassIconButton { id: subDownBtn
                                            icon: "chevron-down"
                                            label: qsTr("Move down")
                                            implicitWidth: 24
                                            implicitHeight: 24
                                            enabled: subRow.index
                                                     < subRepeater.count - 1
                                            onClicked: Reminders.moveSubtask(
                                                win.editingId,
                                                subRow.modelData.id, 1) }
                                        GlassIconButton { id: subDeleteBtn
                                            icon: "x"
                                            label: qsTr("Delete subtask")
                                            implicitWidth: 24
                                            implicitHeight: 24
                                            onClicked: {
                                                win.pendingSubId = subRow.modelData.id
                                                win.pendingSubTitle = subRow.modelData.title
                                                deleteSubDialog.open() } } } } }
                            Item { visible: !win.creating
                                              && subRepeater.count > 0
                                   width: parent.width; height: 30
                                Text { anchors.left: parent.left
                                       anchors.leftMargin: 10
                                       anchors.verticalCenter: parent.verticalCenter
                                       text: { Reminders.items
                                               var s = win.inspectorSubtasks()
                                               var d = 0
                                               for (var i = 0; i < s.length; ++i)
                                                   if (s[i].done) ++d
                                               return qsTr("%1 of %2 completed")
                                                   .arg(d).arg(s.length) }
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.callout }
                                GlassButton { anchors.right: parent.right
                                              anchors.rightMargin: 10
                                              anchors.verticalCenter: parent.verticalCenter
                                              label: qsTr("Clear Completed")
                                              onClicked: clearSubDialog.open() } }
                            Row { visible: !win.creating
                                  anchors.left: parent.left
                                  anchors.leftMargin: 10
                                  width: parent.width - 20; spacing: 8
                                  topPadding: 4
                                GlassTextField { id: subtaskField
                                    width: parent.width - 40
                                    placeholder: qsTr("Add subtask")
                                    onAccepted: win.addSubtaskFromField() }
                                GlassGroup {
                                    GlassIconButton { icon: "plus"
                                        label: qsTr("Add subtask")
                                        onClicked: win.addSubtaskFromField() } } } } }
                    GroupedSection { title: qsTr("Date & Time")
                        Column { width: parent.width; spacing: 8
                                 topPadding: 10; bottomPadding: 10
                            Row { anchors.left: parent.left; anchors.leftMargin: 10
                                  width: parent.width - 20
                                Column { width: parent.width - 54; spacing: 1
                                    Text { text: qsTr("Date"); color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.fontSize }
                                    Text { text: dueField.text.length >= 10
                                               ? dueField.text.substring(0, 10)
                                               : qsTr("No date")
                                           color: Theme.dark ? "#ff6482" : "#c2255c"; font.family: Theme.font
                                           font.pixelSize: Theme.callout } }
                                GlassToggle { on: win.editDateOn
                                    onToggled: function(v) {
                                        win.editDateOn = v
                                        if (v && dueField.text.length < 10)
                                            dueField.text = Reminders.dueToday()
                                        if (!v) win.editTimeOn = false } } }
                            Row { anchors.left: parent.left; anchors.leftMargin: 10
                                  width: parent.width - 20
                                Column { width: parent.width - 54; spacing: 1
                                    Text { text: qsTr("Time"); color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.fontSize }
                                    Text { text: dueField.text.length > 10
                                               ? dueField.text.substring(11, 16)
                                               : qsTr("No time")
                                           color: win.dangerText; font.family: Theme.font
                                           font.pixelSize: Theme.callout } }
                                GlassToggle { on: win.editTimeOn
                                    onToggled: function(v) {
                                        if (v) {
                                            win.editDateOn = true
                                            if (dueField.text.length < 10)
                                                dueField.text = Reminders.dueToday()
                                            if (dueField.text.length === 10)
                                                dueField.text += " 09:00"
                                        } else if (dueField.text.length > 10)
                                            dueField.text = dueField.text.substring(0, 10)
                                        win.editTimeOn = v } } }
                            GlassTextField { id: dueField
                                anchors.left: parent.left
                                anchors.leftMargin: 10
                                width: parent.width - 20
                                visible: win.editDateOn || activeFocus
                                placeholder: qsTr("2026-12-20 09:30")
                                // Typing never hides the field:
                                // editDateOn is toggle/segmented only.
                                onTextChanged:
                                    win.editTimeOn = text.length > 10 }
                            Text { id: dueErrorText
                                anchors.left: parent.left
                                anchors.leftMargin: 10
                                width: parent.width - 20; wrapMode: Text.Wrap
                                visible: win.editDateOn
                                    && dueField.text.length > 0
                                    && !/^\d{4}-\d{2}-\d{2}( \d{2}:\d{2})?$/
                                           .test(dueField.text)
                                text: qsTr("Use YYYY-MM-DD or YYYY-MM-DD HH:MM.")
                                color: win.dangerText
                                font.family: Theme.font
                                font.pixelSize: Theme.callout
                                Accessible.role: Accessible.AlertMessage
                                Accessible.name: text }
                            GlassSegmented {
                                anchors.left: parent.left
                                anchors.leftMargin: 10
                                width: parent.width - 20
                                options: [
                                    { label: qsTr("Today"), value: "today" },
                                    { label: qsTr("Tomorrow"), value: "tomorrow" },
                                    { label: qsTr("Week"), value: "week" },
                                    { label: qsTr("None"), value: "none" } ]
                                value: win.duePreset()
                                onChanged: function(v) {
                                    win.editDateOn = v !== "none"
                                    if (v === "none") win.editTimeOn = false
                                    dueField.text = v === "today"
                                        ? Reminders.dueToday()
                                        : v === "tomorrow"
                                          ? Reminders.dueTomorrow()
                                          : v === "week"
                                            ? Reminders.dueNextWeek() : ""
                                } }
                            Row { anchors.left: parent.left; anchors.leftMargin: 10
                                  width: parent.width - 20
                                Text { width: parent.width - 130; height: 26
                                       verticalAlignment: Text.AlignVCenter
                                       text: qsTr("Repeat"); color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize }
                                Rectangle { id: editRepeatBtn
                                            width: 130; height: 26; radius: 13
                                            color: repeatArea.pressed
                                                ? Theme.selection
                                                : repeatArea.containsMouse
                                                ? Theme.capsuleHover
                                                : Theme.capsule
                                            Behavior on color {
                                                ColorAnimation {
                                                    duration: Theme.fadeMs } }
                                            border.width: editRepeatBtn.activeFocus ? 1 : 1
                                            border.color: editRepeatBtn.activeFocus
                                                ? Theme.focusRing : Theme.hairline
                                            activeFocusOnTab: true
                                            Keys.onSpacePressed: repeatArea.clicked(null)
                                            Keys.onReturnPressed: repeatArea.clicked(null)
                                            Keys.onEnterPressed: repeatArea.clicked(null)
                                            Accessible.role: Accessible.ComboBox
                                            Accessible.focusable: true
                                            Accessible.name: qsTr("Repeat: %1")
                                                .arg(win.repeatLabel(win.editRepeat))
                                            Accessible.onPressAction:
                                                repeatArea.clicked(null)
                                    Text { anchors.centerIn: parent
                                           text: win.repeatLabel(win.editRepeat)
                                           width: Math.min(implicitWidth, 106)
                                           elide: Text.ElideRight
                                           horizontalAlignment: Text.AlignHCenter
                                           color: Theme.text; font.family: Theme.font
                                           font.pixelSize: Theme.callout }
                                    MouseArea { id: repeatArea; anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: win.openPicker(repeatArea.parent,
                                            "editRepeat",
                                            [{ label: qsTr("Never"), value: "Never" },
                                             { label: qsTr("Daily"), value: "Daily" },
                                             { label: qsTr("Weekly"), value: "Weekly" },
                                             { label: qsTr("Monthly"), value: "Monthly" },
                                             { label: qsTr("Yearly"), value: "Yearly" }]) } } }
                            Row { anchors.left: parent.left; anchors.leftMargin: 10
                                  width: parent.width - 20
                                Text { width: parent.width - 130; height: 26
                                       verticalAlignment: Text.AlignVCenter
                                       text: qsTr("Early Reminder"); color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize }
                                Rectangle { id: editEarlyBtn
                                            width: 130; height: 26; radius: 13
                                            color: earlyArea.pressed
                                                ? Theme.selection
                                                : earlyArea.containsMouse
                                                ? Theme.capsuleHover
                                                : Theme.capsule
                                            Behavior on color {
                                                ColorAnimation {
                                                    duration: Theme.fadeMs } }
                                            border.width: editEarlyBtn.activeFocus ? 1 : 1
                                            border.color: editEarlyBtn.activeFocus
                                                ? Theme.focusRing : Theme.hairline
                                            activeFocusOnTab: true
                                            Keys.onSpacePressed: earlyArea.clicked(null)
                                            Keys.onReturnPressed: earlyArea.clicked(null)
                                            Keys.onEnterPressed: earlyArea.clicked(null)
                                            Accessible.role: Accessible.ComboBox
                                            Accessible.focusable: true
                                            Accessible.name: qsTr("Early Reminder: %1")
                                                .arg(win.earlyLabel(win.editEarly))
                                            Accessible.onPressAction:
                                                earlyArea.clicked(null)
                                    Text { anchors.centerIn: parent
                                           text: win.earlyLabel(win.editEarly)
                                           width: Math.min(implicitWidth, 106)
                                           elide: Text.ElideRight
                                           horizontalAlignment: Text.AlignHCenter
                                           color: Theme.text; font.family: Theme.font
                                           font.pixelSize: Theme.callout }
                                    MouseArea { id: earlyArea; anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: win.openPicker(earlyArea.parent,
                                            "editEarly",
                                            [{ label: qsTr("None"), value: "None" },
                                             { label: qsTr("5 minutes before"), value: "5 minutes before" },
                                             { label: qsTr("15 minutes before"), value: "15 minutes before" },
                                             { label: qsTr("1 hour before"), value: "1 hour before" },
                                             { label: qsTr("1 day before"), value: "1 day before" }]) } } }
                            Text { anchors.left: parent.left; anchors.leftMargin: 10
                                   width: parent.width - 20; wrapMode: Text.Wrap
                                   text: qsTr("Completing a repeating reminder schedules its next occurrence. ")
                                         + (win.notifyDaemonOn
                                            ? qsTr("Due and early reminders notify even when Reminders is closed.")
                                            : qsTr("Notification service isn't running — due reminders won't notify."))
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.caption } } }
                    GroupedSection { title: qsTr("Priority")
                        Item { width: parent.width; height: 48
                            GlassSegmented {
                                anchors.left: parent.left
                                anchors.leftMargin: 10
                                width: parent.width - 20
                                anchors.verticalCenter: parent.verticalCenter
                                options: [
                                    { label: qsTr("None"), value: "0" },
                                    { label: "!", value: "1" },
                                    { label: "!!", value: "2" },
                                    { label: "!!!", value: "3" } ]
                                value: String(win.editPriority)
                                onChanged: function(v) {
                                    win.editPriority = parseInt(v) } } } }
                    Rectangle { width: parent.width; height: 44; radius: Theme.radiusCard
                                color: Theme.grouped
                        Row { anchors.left: parent.left; anchors.leftMargin: 12
                              anchors.verticalCenter: parent.verticalCenter
                              spacing: 8
                            GlassIcon { name: "flag"; width: 16; height: 16
                                        color: win.warningText
                                        anchors.verticalCenter: parent.verticalCenter }
                            Text { text: qsTr("Flagged"); color: Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize
                                   anchors.verticalCenter: parent.verticalCenter } }
                        GlassToggle { anchors.right: parent.right
                                      anchors.rightMargin: 12
                                      anchors.verticalCenter: parent.verticalCenter
                                      on: win.editFlagged
                                      onToggled: (value) => win.editFlagged = value } }
                    GroupedSection { title: qsTr("Organization")
                        Column { width: parent.width; spacing: 8
                                 topPadding: 10; bottomPadding: 10
                            GlassTextField { id: locationField
                                anchors.left: parent.left; anchors.leftMargin: 10
                                width: parent.width - 20
                                placeholder: qsTr("Location") }
                            GlassTextField { id: tagsField
                                anchors.left: parent.left; anchors.leftMargin: 10
                                width: parent.width - 20
                                placeholder: qsTr("Tags (comma separated)") }
                            GlassTextField { id: urlField
                                anchors.left: parent.left; anchors.leftMargin: 10
                                width: parent.width - 20
                                placeholder: qsTr("URL") } } }
                    GroupedSection { title: qsTr("List")
                        Flow { width: parent.width; spacing: 6
                               topPadding: 10; bottomPadding: 10
                               leftPadding: 10; rightPadding: 10
                            Repeater { model: Reminders.lists
                                Rectangle {
                                    id: listChip
                                    required property var modelData
                                    height: 28; radius: 14
                                    width: Math.min(chipRow.implicitWidth + 24, 232)
                                    color: chipArea.pressed
                                        ? Theme.sidebarSelectionHover
                                        : win.editListId === modelData.id
                                        ? Theme.selection
                                        : chipArea.containsMouse ? Theme.capsuleHover
                                                                 : Theme.capsule
                                    Behavior on color { ColorAnimation {
                                        duration: Theme.fadeMs } }
                                    border.width: listChip.activeFocus ? 1 : 1
                                    border.color: listChip.activeFocus
                                        || win.editListId === modelData.id
                                        ? Theme.focusRing : "transparent"
                                    activeFocusOnTab: true
                                    Keys.onSpacePressed:
                                        win.editListId = listChip.modelData.id
                                    Keys.onReturnPressed:
                                        win.editListId = listChip.modelData.id
                                    Keys.onEnterPressed:
                                        win.editListId = listChip.modelData.id
                                    Accessible.role: Accessible.RadioButton
                                    Accessible.focusable: true
                                    Accessible.name: listChip.modelData.name
                                    Accessible.checked:
                                        win.editListId === listChip.modelData.id
                                    Accessible.onPressAction:
                                        win.editListId = listChip.modelData.id
                                    Row { id: chipRow; anchors.centerIn: parent
                                          spacing: 6
                                        Rectangle { width: 9; height: 9
                                                    radius: 4.5
                                                    anchors.verticalCenter: parent.verticalCenter
                                                    color: listChip.modelData.color }
                                        Text { text: listChip.modelData.name
                                               color: Theme.text
                                               font.family: Theme.font
                                               font.pixelSize: Theme.fontSize
                                               width: Math.min(implicitWidth, 187)
                                               elide: Text.ElideRight } }
                                    MouseArea { id: chipArea; anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: win.editListId
                                                   = listChip.modelData.id }
                                } } } }
                    Row { spacing: 8
                        GlassButton { label: win.creating ? qsTr("Add Reminder")
                                                          : qsTr("Save")
                                      primary: true
                                      onClicked: win.saveInspector() }
                        GlassButton { label: qsTr("Cancel")
                                      onClicked: win.requestCloseInspector() } }
                    GlassButton { visible: !win.creating
                                  label: qsTr("Delete Reminder"); danger: true
                                  onClicked: win.askDelete(win.editingId,
                                                           titleField.text) }
                }
            }
        }
    }

    // Right-click menu on a reminder row
    MouseArea { anchors.fill: parent; z: 190; visible: win.ctxOpen
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onClicked: win.closeCtx() }
    Rectangle { anchors.fill: ctxMenu; anchors.margins: -2
                anchors.topMargin: 4; anchors.bottomMargin: -6
                radius: Theme.radiusMenu + 2; color: Theme.shadowSoft
                z: 199; visible: win.ctxOpen
                opacity: ctxMenu.opacity
                         * (Theme.reduceTransparency ? 0 : 0.55) }
    GlassPanel { id: ctxMenu; visible: win.ctxOpen; z: 200
        x: Math.min(win.ctxX, win.width - 216)
        y: Math.min(win.ctxY, win.height - 272)
        width: 208; height: 252; radius: Theme.radiusMenu; color: Theme.panelColor
        border.color: Theme.hairline; border.width: 1
        opacity: win.ctxOpen ? 1 : 0
        scale: win.ctxOpen || Theme.reduceMotion ? 1 : 0.96
        transformOrigin: Qt.application.layoutDirection === Qt.RightToLeft
                         ? Item.TopRight : Item.TopLeft
        onVisibleChanged: if (visible) Qt.callLater(function() {
                              win.focusMenuItem(ctxRepeater, 0) })
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.menuInMs
            easing.type: Easing.OutCubic } }
        Column { anchors.fill: parent; anchors.margins: 6; spacing: 2
            Repeater { id: ctxRepeater; model: [
                    { label: qsTr("Open Details"), id: "open" },
                    { label: qsTr("Add Subtask…"), id: "subtask" },
                    { label: win.ctxFlagged ? qsTr("Unflag")
                                            : qsTr("Flag"), id: "flag" },
                    { label: win.ctxDone ? qsTr("Reopen")
                                         : qsTr("Complete"), id: "done" },
                    { label: qsTr("Move Up"), id: "up" },
                    { label: qsTr("Move Down"), id: "down" },
                    { label: qsTr("Delete Reminder"), id: "delete" } ]
                Rectangle { id: ctxRow; required property var modelData
                    required property int index
                    Keys.onPressed: (e) => win.menuKey(e, ctxRepeater,
                                                       ctxRow.index)
                    readonly property bool rowEnabled:
                        !((ctxRow.modelData.id === "up"
                           || ctxRow.modelData.id === "down")
                          && !win.reorderable())
                    width: parent.width; height: Theme.fieldH; radius: Theme.radiusRow
                    color: !ctxRow.rowEnabled ? "transparent"
                         : ctxArea.pressed ? Theme.selection
                         : ctxArea.containsMouse ? Theme.hover
                                                 : "transparent"
                    Behavior on color { ColorAnimation {
                        duration: Theme.fadeMs } }
                    border.width: ctxRow.activeFocus ? 1 : 0
                    border.color: Theme.focusRing
                    activeFocusOnTab: ctxRow.rowEnabled
                    Keys.onSpacePressed: if (ctxRow.rowEnabled)
                                             ctxArea.clicked(null)
                    Keys.onReturnPressed: if (ctxRow.rowEnabled)
                                              ctxArea.clicked(null)
                    Keys.onEnterPressed: if (ctxRow.rowEnabled)
                                             ctxArea.clicked(null)
                    Accessible.role: Accessible.Button
                    Accessible.focusable: true
                    Accessible.name: ctxRow.modelData.label
                    Accessible.onPressAction: if (ctxRow.rowEnabled)
                                                  ctxArea.clicked(null)
                    Text { anchors.left: parent.left; anchors.leftMargin: 12
                           anchors.right: parent.right
                           anchors.rightMargin: 12
                           elide: Text.ElideRight
                           anchors.verticalCenter: parent.verticalCenter
                           text: ctxRow.modelData.label
                           // Move entries edit manual order: greyed
                           // (and inert) under a view sort / search.
                           color: !ctxRow.rowEnabled
                                  ? Theme.disabledText
                                  : ctxRow.modelData.id === "delete"
                                  ? win.dangerText : Theme.text
                           font.family: Theme.font; font.pixelSize: Theme.fontSize }
                    MouseArea { id: ctxArea; anchors.fill: parent; hoverEnabled: true
                        enabled: ctxRow.rowEnabled
                        onClicked: {
                            win.ctxOpen = false
                            if (ctxRow.modelData.id === "up")
                                win.moveById(win.ctxId, -1)
                            else if (ctxRow.modelData.id === "down")
                                win.moveById(win.ctxId, 1)
                            else if (ctxRow.modelData.id === "flag")
                                Reminders.toggleFlag(win.ctxId)
                            else if (ctxRow.modelData.id === "done")
                                Reminders.toggleDone(win.ctxId)
                            else if (ctxRow.modelData.id === "delete") {
                                var rows2 = Reminders.filtered("all", "", "")
                                var t = ""
                                for (var q = 0; q < rows2.length; ++q)
                                    if (rows2[q].id === win.ctxId) t = rows2[q].title
                                win.askDelete(win.ctxId, t) }
                            else {
                                if (ctxRow.modelData.id === "subtask")
                                    win.focusSubtaskOnOpen = true
                                var rows = Reminders.filtered("all", "", "")
                                for (var i = 0; i < rows.length; ++i)
                                    if (rows[i].id === win.ctxId)
                                        win.openInspector(rows[i])
                                var done = Reminders.filtered("completed", "", "")
                                for (var j = 0; j < done.length; ++j)
                                    if (done[j].id === win.ctxId)
                                        win.openInspector(done[j]) } } } } } } }
    GlassDialog { id: deleteDialog; destructive: true
        title: win.pendingDeleteTitle.length > 0
               ? qsTr("Delete “%1”?").arg(win.pendingDeleteTitle)
               : qsTr("Delete this reminder?")
        message: win.pendingDeleteSubtasks > 0
            ? (win.pendingDeleteSubtasks === 1
               ? qsTr("Its 1 subtask is deleted too. This cannot be undone.")
               : qsTr("Its %1 subtasks are deleted too. This cannot be undone.")
                     .arg(win.pendingDeleteSubtasks))
            : qsTr("This cannot be undone.")
        confirmLabel: qsTr("Delete"); cancelLabel: qsTr("Cancel")
        onConfirmed: {
            Reminders.removeItem(win.pendingDeleteId)
            if (win.selectedId === win.pendingDeleteId) win.selectedId = ""
            if (win.editingId === win.pendingDeleteId)
                win.inspectorOpen = false } }
    GlassDialog { id: clearDialog; destructive: true
        title: qsTr("Clear completed reminders?")
        message: qsTr("Every completed reminder in all lists is deleted. This cannot be undone.")
        confirmLabel: qsTr("Clear"); cancelLabel: qsTr("Cancel")
        onConfirmed: Reminders.clearDone() }
    GlassDialog { id: discardDialog
        title: qsTr("Save changes?")
        message: qsTr("You have unsaved changes.")
        buttons: [{ label: qsTr("Save"), role: "primary", id: "save" },
                  { label: qsTr("Discard"), role: "destructive",
                    id: "discard" },
                  { label: qsTr("Cancel"), role: "secondary",
                    id: "cancel" }]
        onButtonClicked: function(id) {
            var action = win.pendingDiscardAction
            var kind = win.pendingDiscardKind
            win.pendingDiscardAction = null; win.pendingDiscardKind = ""
            if (id === "cancel" || !action) return
            if (id === "save") {
                if (kind === "inspector") win.saveInspector()
                else if (kind === "list") win.saveList()
                else if (kind === "smart") win.saveSmart()
                if (Reminders.error) return
                if (kind === "inspector" && win.inspectorOpen) return
                if (kind === "list" && win.listEditorOpen) return
                if (kind === "smart" && win.smartEditorOpen) return
            }
            action() } }
    GlassDialog { id: deleteListDialog; destructive: true
        title: qsTr("Delete this list?")
        message: qsTr("Deleting a list moves its reminders to your first list.")
        confirmLabel: qsTr("Delete List"); cancelLabel: qsTr("Cancel")
        onConfirmed: {
            var wasSelected = win.mode === "list"
                && win.selectedListId === win.editingListId
            Reminders.removeList(win.editingListId)
            win.listSnapshot = ""; win.listEditorOpen = false
            if (wasSelected) win.mode = "all" } }
    GlassDialog { id: deleteSmartDialog; destructive: true
        title: qsTr("Delete this smart list?")
        message: qsTr("Deleting a smart list never deletes reminders.")
        confirmLabel: qsTr("Delete Smart List")
        cancelLabel: qsTr("Cancel")
        onConfirmed: {
            var wasSelected = win.mode === "smart"
                && win.selectedSmartId === win.editingSmartId
            Reminders.deleteSmartList(win.editingSmartId)
            win.smartSnapshot = ""; win.smartEditorOpen = false
            if (wasSelected) win.mode = "all" } }
    GlassDialog { id: deleteSubDialog; destructive: true
        title: win.pendingSubTitle.length > 0
               ? qsTr("Delete \u201c%1\u201d?").arg(win.pendingSubTitle)
               : qsTr("Delete this subtask?")
        message: qsTr("This cannot be undone.")
        confirmLabel: qsTr("Delete"); cancelLabel: qsTr("Cancel")
        onConfirmed: Reminders.removeSubtask(win.editingId,
                                             win.pendingSubId) }
    GlassDialog { id: clearSubDialog; destructive: true
        title: qsTr("Clear completed subtasks?")
        message: qsTr("Every completed subtask is deleted. This cannot be undone.")
        confirmLabel: qsTr("Clear"); cancelLabel: qsTr("Cancel")
        onConfirmed: Reminders.clearCompletedSubtasks(win.editingId) }
    Connections { target: win
        function onClearConfirmOpenChanged() {
            if (win.clearConfirmOpen) { clearDialog.open()
                                        win.clearConfirmOpen = false } } }
}
