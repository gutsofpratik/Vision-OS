pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassNotes

// Notes — Tahoe grammar: transparent unified toolbar with grouped
// icon capsules, floating glass folders sidebar, quiet large folder
// title over the note list, centred rich-text editor with a capsule
// formatting bar. Pin/folders/search/Recently Deleted, debounced
// autosave, local JSON only. Original design.
GlassWindow {
    id: win
    width: 1120; height: 720
    minimumWidth: 960; minimumHeight: 580
    visible: true; title: qsTr("Notes")
    color: "transparent" // Liquid Glass body from GlassWindow
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
        var st = Notes.initialState()
        if (st === "all") win.folder = "All Notes"
        else if (st === "pinned") win.folder = "Pinned"
        else if (st === "deleted") win.folder = "Recently Deleted"
        else if (st === "gallery") win.viewMode = "gallery"
        else if (st === "style" || st === "table" || st === "note"
                 || st === "list" || st === "share") win.menuOpen = st
        var list = win.listFor(win.rev)
        if (list.length > 0) win.openNote(list[0])
    }

    property string folder: "Notes"
    property bool sidebarOpen: true
    property bool searchOpen: false
    property string menuOpen: ""      // list | style | share | note | attach | table
    property real menuRight: 60       // px from window right edge, set by anchor
    function toggleMenu(id, anchor) {
        if (win.menuOpen === id) { win.menuOpen = ""; return }
        if (anchor) {
            var pt = anchor.mapToItem(win.contentItem, anchor.width, 0)
            win.menuRight = Math.max(12, win.width - pt.x)
        }
        win.menuOpen = id
    }
    property string sortMode: "edited" // edited | title | created
    property string viewMode: "list"   // list | gallery
    readonly property color notesOrange: "#e8a13e"
    property string selectedId: ""
    property string query: ""
    property var rev: Notes.notes            // binding dependency token
    property bool loading: false
    property string saveStatus: ""
    property string renamingFolder: ""
    property string pendingFolderDelete: ""
    property bool pendingPurge: false

    function listFor(token) {
        var list = Notes.search(win.query, win.folder)
        var arr = JSON.parse(JSON.stringify(list))
        if (win.sortMode === "title")
            arr.sort(function(a, b) {
                return (a.title || "").localeCompare(b.title || "") })
        else if (win.sortMode === "created")
            arr.sort(function(a, b) {
                return (b.created || "").localeCompare(a.created || "") })
        list = arr
        return list
    }
    function folderTitle() {
        return win.query.trim().length > 0 ? qsTr("Search") : qsTr(win.folder)
    }
    function countLabel() {
        var n = win.listFor(win.rev).length
        return n === 0 ? qsTr("No notes")
             : n === 1 ? qsTr("1 note") : qsTr("%1 notes").arg(n)
    }
    function selectedNote(token) {
        return win.selectedId.length > 0 ? Notes.noteById(win.selectedId) : ({})
    }
    function toHtml(body) {
        if (!body) return ""
        if (body.indexOf("<") >= 0) return body
        return body.replace(/&/g, "&amp;").replace(/</g, "&lt;")
                   .replace(/\n/g, "<br>")
    }
    function openNote(n) {
        win.loading = true
        win.selectedId = n.id
        noteTitle.text = n.title || ""
        noteBody.text = win.toHtml(n.body || "")
        win.saveStatus = ""
        win.loading = false
    }
    function newNote() {
        var id = Notes.createNote(win.folder)
        win.openNote(Notes.noteById(id))
        noteTitle.forceActiveFocus()
    }
    function dateLabel(iso) {
        if (!iso) return ""
        var d = new Date(iso), now = new Date()
        var sameDay = d.toDateString() === now.toDateString()
        var yesterday = new Date(now.getFullYear(), now.getMonth(),
                                 now.getDate() - 1)
        var hh = d.getHours(), mm = d.getMinutes()
        var time = (hh < 10 ? "0" : "") + hh + ":" + (mm < 10 ? "0" : "") + mm
        if (sameDay) return time
        if (d.toDateString() === yesterday.toDateString())
            return qsTr("Yesterday")
        var months = ["Jan","Feb","Mar","Apr","May","Jun",
                      "Jul","Aug","Sep","Oct","Nov","Dec"]
        return d.getDate() + " " + months[d.getMonth()]
             + (d.getFullYear() === now.getFullYear()
                ? "" : " " + d.getFullYear())
    }
    function wordCount() {
        var plain = Notes.plainText(noteBody.text).trim()
        return plain.length === 0 ? 0 : plain.split(/\s+/).length
    }
    function queueSave() {
        if (win.loading || win.selectedId.length === 0) return
        win.saveStatus = qsTr("Editing…")
        saveTimer.restart()
    }
    Timer { id: saveTimer; interval: 500
        onTriggered: {
            if (win.selectedId.length === 0) return
            Notes.updateNote(win.selectedId, noteTitle.text, noteBody.text)
            var d = new Date()
            win.saveStatus = qsTr("Saved %1:%2")
                .arg(d.getHours() < 10 ? "0" + d.getHours() : d.getHours())
                .arg(d.getMinutes() < 10 ? "0" + d.getMinutes() : d.getMinutes())
        } }
    function selectAfterRemoval() {
        var list = win.listFor(win.rev)
        if (list.length > 0) win.openNote(list[0])
        else { win.loading = true; win.selectedId = ""
               noteTitle.text = ""; noteBody.text = ""; win.loading = false }
    }
    function format(kind) {
        if (win.selectedId.length === 0) return
        Notes.formatSelection(noteBody.textDocument,
                              noteBody.selectionStart,
                              noteBody.selectionEnd, kind)
        noteBody.forceActiveFocus()
        win.queueSave()
    }

    Shortcut { sequence: "Ctrl+N"; onActivated: win.newNote() }
    Shortcut { sequence: "Ctrl+F"; onActivated: searchField.forceFocus() }
    Shortcut { sequence: "Ctrl+Shift+P"
               enabled: win.selectedId.length > 0
               onActivated: Notes.togglePin(win.selectedId) }
    Shortcut { sequence: "Ctrl+D"; enabled: win.selectedId.length > 0
               onActivated: {
                   var id = Notes.duplicateNote(win.selectedId)
                   if (id.length > 0) win.openNote(Notes.noteById(id)) } }
    Shortcut { sequence: "Ctrl+B"; enabled: noteBody.activeFocus
               onActivated: win.format("bold") }
    Shortcut { sequence: "Ctrl+I"; enabled: noteBody.activeFocus
               onActivated: win.format("italic") }
    Shortcut { sequence: "Ctrl+U"; enabled: noteBody.activeFocus
               onActivated: win.format("underline") }
    Shortcut { sequence: "Escape"
               enabled: win.query.length > 0 || win.menuOpen.length > 0
               onActivated: { win.query = ""; searchField.text = ""
                              win.menuOpen = ""; win.searchOpen = false } }
    Shortcut { sequence: "Ctrl+Shift+F"
               onActivated: win.viewMode = win.viewMode === "gallery"
                            ? "list" : "gallery" }

    // Capsule search / folder field with a drawn leading icon.
