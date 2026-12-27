import QtQuick
import QtQuick.Window
import QtQuick.Dialogs
import GlassUI
import GlassNotes

// Notes — Tahoe grammar: transparent unified toolbar with grouped
// icon capsules, floating glass folders sidebar, quiet large folder
// title over the note list, centred rich-text editor with a capsule
// formatting bar. Pin/folders/tags/smart folders/search/Recently
// Deleted, debounced autosave, local JSON, optional folder sync
// (user-chosen folder
// mirrored by an external service; conflict copies, never silent
// overwrite; locked notes sync as ciphertext only). Original design.
GlassWindow {
    id: win
    sidebarPaneWidth: sidebarItem.width
    width: 1120; height: 720
    minimumWidth: 880; minimumHeight: 540
    // Notes is yellow end-to-end (mac grammar), not system blue:
    // sidebar icon/label, chips, caret and selection all follow.
    readonly property color notesAccent: Theme.increaseContrast
        ? (Theme.dark ? "#ffe45e" : "#6b4500")
        : (Theme.dark ? "#ffd60a" : "#8a5a00") // batch942 F10: IC step, Clear/Tinted via Theme tokens below
    // Clear (low glassAlpha) over wallpaper needs a stronger
    // selection wash than Tinted/solid; derive, never hardcode.
    readonly property color notesSelection: Qt.rgba(1, 0.84, 0.04,
        Theme.solidGlass ? 0.45 : Theme.glassAlpha < 0.4 ? 0.55 : 0.38)
    visible: true; title: qsTr("Notes")
    color: "transparent" // Liquid Glass body from GlassWindow
    Component.onCompleted: {
        Theme.dark = Prefs.dark
        // Notes accent is yellow, not the system accent (video
        // 07:15-08:05: folder glyph/text, style popover, sheet pills,
        // focus rings, caret are all yellow/orange). Theme is a
        // per-process singleton, so setting it here recolours this
        // app only -- primary buttons, selection, segmented and
        // focus rings follow, with accentText/accentInk deriving a
        // readable dark-yellow text / dark ink on the yellow fill.
        Theme.accent = "#f5b301"
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        var st = Notes.initialState()
        if (st === "all") win.folder = "All Notes"
        else if (st === "pinned") win.folder = "Pinned"
        else if (st === "deleted") win.folder = "Recently Deleted"
        else if (st === "tags" && Notes.tags.length > 0)
            win.folder = "tag:" + Notes.tags[0].name
        else if (st === "tagcolors" && Notes.tags.length > 0) {
            win.folder = "tag:" + Notes.tags[0].name
            win.colorTag = Notes.tags[0].name }
        else if ((st === "smart" || st === "smart-edit")
                 && Notes.smartFolders.length > 0)
            win.folder = "smart:" + Notes.smartFolders[0].id
        else if (st === "gallery") win.viewMode = "gallery"
        else if (st === "style" || st === "table" || st === "note"
                 || st === "list" || st === "share") win.menuOpen = st
        // One sync at launch when a folder is configured, before the
        // first note opens so the editor never shows pre-sync text.
        if (Notes.syncConfigured) win.runSync(false)
        var list = win.listFor(win.rev)
        if (list.length > 0) win.openNote(list[0])
        if (st === "lock" && win.selectedId.length > 0)
            win.openPassword(win.selectedLocked() ? "unlock" : "set")
        if (win.menuOpen.length > 0)
            Qt.callLater(win.repositionMenu)
        if (st === "smart-edit")
            win.openSmartEditor(Notes.smartFolders.length > 0
                                ? Notes.smartFolders[0] : null, "")
    }

    property string folder: "Notes"
    property bool sidebarOpen: true
    property bool searchOpen: false
    property string menuOpen: ""      // list | style | share | note | attach | table
    property real menuRight: 60       // px from window right edge, set by anchor
    // MenuPop container grammar (batch797, testing794 F2/F3/F6):
    // remember the anchor so position can be recomputed/clamped on
    // resize/sidebar/search shifts and focus can return to it.
    property var menuAnchor: null
    property var _menuIds: ({})
    function menuWidth(id) {
        return (id === "style" || id === "share") ? 264 : 240 }
    function repositionMenu() {
        var a = win.menuAnchor
        if (!a && win.menuOpen.length > 0)
            a = win._menuAnchors[win.menuOpen]
        if (!a) return
        win.menuAnchor = a
        var pt = a.mapToItem(win.contentItem, a.width, 0)
        win.menuRight = Math.min(Math.max(12, win.width - pt.x),
            Math.max(12, win.width - win.menuWidth(win.menuOpen) - 12))
    }
    function toggleMenu(id, anchor) {
        if (win.menuOpen === id) { win.closeMenu(true); return }
        if (anchor) win.menuAnchor = anchor
        win.menuOpen = id
        win.repositionMenu()
    }
    function closeMenu(restore) {
        win.menuOpen = ""
        if (restore && win.menuAnchor
                && win.menuAnchor.forceActiveFocus)
            win.menuAnchor.forceActiveFocus()
    }
    // batch942 F5: Esc peels ONE layer: menu, colour palette,
    // rename, search query, then search field itself.
    function escapeLayer() {
        if (win.menuOpen.length > 0) { win.closeMenu(true); return }
        if (win.colorTag.length > 0) { win.colorTag = ""; return }
        if (win.renamingTag.length > 0) {
            win.renamingTag = ""; tagField.text = ""; return }
        if (win.renamingFolder.length > 0) {
            win.renamingFolder = ""; folderField.text = ""; return }
        if (win.query.length > 0) { win.clearSearch(); return }
        if (win.searchOpen) win.searchOpen = false
    }
    function menuStep(row, delta) {
        var p = row.parent; if (!p) return
        var sibs = []
        for (var i = 0; i < p.children.length; ++i)
            if (p.children[i].visible && p.children[i].activeFocusOnTab)
                sibs.push(p.children[i])
        var idx = sibs.indexOf(row)
        if (idx < 0 || sibs.length === 0) return
        sibs[(idx + delta + sibs.length) % sibs.length].forceActiveFocus() }
    function clearSearch() {
        win.query = ""; searchField.text = "" }
    onWidthChanged: if (win.menuOpen.length > 0) win.repositionMenu()
    onSidebarOpenChanged: menuReposTimer.restart()
    onSearchOpenChanged: menuReposTimer.restart()
    Timer { id: menuReposTimer; interval: Theme.springMs + 60
            onTriggered: if (win.menuOpen.length > 0)
                             win.repositionMenu() }
    property string sortMode: "edited" // edited | title | created
    property string viewMode: "list"   // list | gallery
    readonly property color notesOrange: "#e8a13e"
    // Danger as small text/glyph: Theme.dangerText (>=5:1 both
    // bodies; the old local copy duplicated it at weaker steps).
    property string selectedId: ""
    property bool listFocused: true // yellow sel; grey in editor (frames)
    property string query: ""
    property var rev: Notes.notes            // binding dependency token
    property bool loading: false
    property string saveStatus: ""
    property string renamingFolder: ""
    property string pendingFolderDelete: ""
    property string renamingTag: ""
    property string pendingTagDelete: ""
    property string colorTag: ""   // tag whose colour palette is open
    // Smart-folder editor state (sheet below).
    property string editingSmartId: ""
    property string pendingSmartDelete: ""
    property string pendingSmartDeleteName: ""
    property string sfFolder: ""        // "" = every folder
    property int sfDays: 0              // 0 = any time
    property bool sfPinned: false
    property bool sfAttachments: false
    property string sfTagColor: ""      // "" any | "any" | palette name
    property string sfError: ""
    property bool pendingPurge: false
    property string toast: ""
    property string pwMode: "set"   // set | unlock | remove | change
    property string pwError: ""
    property bool pwBusy: false
    property string exportFormat: "pdf"
    readonly property bool anyUnlocked: {
        var t = win.rev; return Notes.anySessionUnlocked() }
    function selectedLocked() {
        return win.selectedNote(win.rev).locked === true }
    function selectedShut() { // locked and not unlocked this session
        var n = win.selectedNote(win.rev)
        return n.locked === true && n.sessionUnlocked !== true }
    function showToast(msg) { win.toast = msg; toastTimer.restart() }
    // Tab focus below the fold (sidebar, note list, sheets)
    // must scroll the focused control into view: walk to the
    // enclosing Flickable and nudge contentY just enough.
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
    function flushSave() {
        if (saveTimer.running && win.selectedId.length > 0
                && !win.selectedShut()) {
            saveTimer.stop()
            Notes.updateNote(win.selectedId, noteTitle.text, noteBody.text) } }
    function cancelPendingSave() { saveTimer.stop() }
    function reportResult(r, okMsg) {
        if (r.ok) win.showToast(r.warning ? r.warning : okMsg)
        else win.showToast(r.error || qsTr("That did not work."))
        return r.ok }
    // Folder sync: flush pending edits first, then merge. The toast
    // reports exactly what happened; conflicts and problems are
    // never hidden behind a plain "Synced".
    function runSync(announce) {
        win.flushSave()
        var r = Notes.syncNow()
        // A folder renamed/deleted on another device must not
        // leave the list pointing at a folder that is gone.
        if (win.folder !== "All Notes" && win.folder !== "Pinned"
                && win.folder !== "Recently Deleted"
                && win.folder.indexOf("tag:") !== 0
                && win.folder.indexOf("smart:") !== 0
                && Notes.folders.indexOf(win.folder) < 0)
            win.folder = "All Notes"
        if (win.selectedId.length > 0) {
            var n = Notes.noteById(win.selectedId)
            if (n && n.id) {
                // Reload only if sync actually changed this note, so
                // the cursor does not jump on a no-op sync.
                if ((n.title || "") !== noteTitle.text
                        || win.toHtml(n.body || "") !== noteBody.text)
                    win.openNote(n) }
            else win.selectAfterRemoval() }
        if (r.conflicts > 0)
            win.showToast(qsTr("%1 conflict cop%2 made — nothing was overwritten")
                .arg(r.conflicts).arg(r.conflicts === 1 ? "y" : "ies"))
        else if (r.problems && r.problems.length > 0)
            win.showToast(r.problems[0])
        else if (announce)
            win.showToast(r.pushed + r.pulled + r.deleted === 0
                ? qsTr("Already up to date")
                : qsTr("Synced · %1 sent, %2 received")
                      .arg(r.pushed).arg(r.pulled))
        return r }
    function openPassword(mode) {
        win.pwMode = mode; win.pwError = ""; win.pwBusy = false
        pwField.text = ""; pwConfirmField.text = ""; pwCurrentField.text = ""
        pwField.revealed = false
        passwordSheet.open() }
    function relockSelected() {
        win.flushSave()
        var r = Notes.relockNote(win.selectedId)
        if (r.ok) { // body must not linger in the editor
            win.loading = true; noteBody.text = ""; win.loading = false
            win.menuOpen = ""
            win.showToast(qsTr("Note locked")) }
        else win.showToast(r.error) }
    function startExport(format) {
        win.flushSave()
        win.exportFormat = format
        exportDialog.nameFilters =
            format === "pdf" ? [qsTr("PDF (*.pdf)")]
            : format === "md" ? [qsTr("Markdown (*.md)")]
            : [qsTr("Text (*.txt)")]
        exportDialog.currentFile =
            Notes.suggestedExportUrl(win.selectedId, format)
        exportDialog.open() }

    property string _listCacheKey: ""
    property var _listCache: []
    function listFor(token) {
        // batch942 F7: cache per rev/query/folder/sort; bindings
        // re-called this per card (O(n^2) deep-copy+sort).
        var key = win.query + "\u0001" + win.folder + "\u0001"
                  + win.sortMode + "\u0001" + String(token)
        if (key === win._listCacheKey) return win._listCache
        var list = Notes.search(win.query, win.folder)
        var arr = JSON.parse(JSON.stringify(list))
        if (win.sortMode === "title")
            arr.sort(function(a, b) {
                return (a.title || "").localeCompare(b.title || "") })
        else if (win.sortMode === "created")
            arr.sort(function(a, b) {
                return (b.created || "").localeCompare(a.created || "") })
        list = arr
        win._listCacheKey = key; win._listCache = list
        return list
    }
    function cardSummary(n) { // batch942 F8
        var bits = [n.title && n.title.length > 0 ? n.title : qsTr("Untitled")]
        if (n.pinned) bits.push(qsTr("Pinned"))
        if (n.locked === true) bits.push(n.sessionUnlocked
            ? qsTr("Locked, unlocked") : qsTr("Locked"))
        if (n.folder) bits.push(n.folder)
        if (n.updated) bits.push(win.dateLabel(n.updated))
        if (n.tags && n.tags.length > 0)
            bits.push(n.tags.map(function(t) { return "#" + t }).join(" "))
        if (n.preview && n.locked !== true) bits.push(n.preview)
        return bits.join(", ") }
    function moveSelection(delta) { // batch942 F4
        var list = win.listFor(win.rev)
        if (list.length === 0) return
        var i = 0
        for (var k = 0; k < list.length; ++k)
            if (list[k].id === win.selectedId) { i = k; break }
        i = Math.max(0, Math.min(list.length - 1, i + delta))
        win.openNote(list[i]); win.listFocused = true }
    function deleteSelected() { // batch942 F4, existing actions only
        if (win.selectedId.length === 0) return
        win.cancelPendingSave()
        if (win.folder === "Recently Deleted") purgeDialog.open()
        else { Notes.removeNote(win.selectedId)
               win.selectAfterRemoval() } }
    // Tag views ride in `folder` as "tag:<name>" (backend grammar).
    function tagName() {
        return win.folder.indexOf("tag:") === 0 ? win.folder.slice(4) : ""
    }
    // Smart-folder views ride in `folder` as "smart:<id>".
    function smartId() {
        return win.folder.indexOf("smart:") === 0 ? win.folder.slice(6) : ""
    }
    function smartEntry(token) {
        var id = win.smartId()
        if (id.length === 0) return null
        var all = Notes.smartFolders
        for (var i = 0; i < all.length; ++i)
            if (all[i].id === id) return all[i]
        return null
    }
    function folderTitle() {
        if (win.query.trim().length > 0) return qsTr("Search")
        var t = win.tagName()
        if (t.length > 0) return "#" + t
        var sf = win.smartEntry(win.rev)
        if (sf) return sf.name
        if (win.smartId().length > 0) return qsTr("Smart Folder")
        if (win.folder === "All Notes" || win.folder === "Pinned"
                || win.folder === "Recently Deleted"
                || win.folder === "Notes") return qsTr(win.folder)
        return win.folder
    }
    // sf: an entry from Notes.smartFolders, or null for a new one
    // (prefillQuery seeds the rule from the current search text).
    function openSmartEditor(sf, prefillQuery) {
        win.editingSmartId = sf ? sf.id : ""
        win.sfFolder = sf ? (sf.folder || "") : ""
        win.sfDays = sf ? (sf.modifiedWithinDays || 0) : 0
        win.sfPinned = sf ? sf.pinnedOnly === true : false
        win.sfAttachments = sf ? sf.hasAttachments === true : false
        win.sfTagColor = sf ? (sf.tagColor || "") : ""
        win.sfError = ""
        sfNameField.text = sf ? sf.name : ""
        sfQueryField.text = sf ? (sf.query || "") : (prefillQuery || "")
        sfTagField.text = sf && sf.tag ? "#" + sf.tag : ""
        smartSheet.open()
        sfNameField.forceFocus()
    }
    function saveSmartEditor() {
        var criteria = {
            query: sfQueryField.text, tag: sfTagField.text,
            folder: win.sfFolder, pinnedOnly: win.sfPinned,
            hasAttachments: win.sfAttachments,
            tagColor: win.sfTagColor,
            modifiedWithinDays: win.sfDays }
        var r = win.editingSmartId.length > 0
            ? Notes.updateSmartFolder(win.editingSmartId,
                                      sfNameField.text, criteria)
            : Notes.createSmartFolder(sfNameField.text, criteria)
        if (!r.ok) { win.sfError = r.error; return }
        var id = win.editingSmartId.length > 0 ? win.editingSmartId : r.id
        smartSheet.close()
        win.folder = "smart:" + id
        win.query = ""; searchField.text = ""
        win.showToast(qsTr("Smart folder “%1” saved")
                      .arg(sfNameField.text.trim()))
    }
    function addTagFromField(raw) {
        if (win.selectedId.length === 0 || raw.trim().length === 0)
            return false
        var r = Notes.addTag(win.selectedId, raw)
        if (!r.ok) win.showToast(r.error)
        return r.ok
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
        if (win.selectedId.length > 0 && win.selectedId !== n.id)
            win.flushSave() // batch942 F1: never lose last 500ms edit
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
    // No note selected + bare typing = create one seeded with the
    // typed character, instead of keystrokes vanishing into the
    // empty state. Only when focus is NOT in a text field (search,
    // rename, password keep their keys: they accept printable
    // keys before this root handler ever sees them, and the role
    // check is the belt to that braces) and no menu is open.
    function typeToCreate(event) {
        if (win.selectedId.length > 0 || win.menuOpen.length > 0
                || (event.modifiers & (Qt.ControlModifier
                                       | Qt.MetaModifier | Qt.AltModifier))
                || !event.text || event.text.length !== 1
                || event.text <= " ")
            return
        var item = win.activeFocusItem
        var role = item ? item.Accessible.role : Accessible.NoRole
        if (role !== Accessible.NoRole && role !== Accessible.ListItem
                && role !== Accessible.Button
                && role !== Accessible.RadioButton)
            return
        win.newNote()
        noteTitle.text = event.text
        noteTitle.cursorPosition = 1
        event.accepted = true
    }
    // New Folder must DO something on the click itself (mac
    // grammar, clicktest batch3 P1): the old pill/+/icon only
    // focused the name field at the sidebar's foot -- often
    // below the fold -- and + with an empty name returned
    // silently, so every New Folder control read as dead.
    // Now the click creates the folder at once (typed name if
    // the field has one, else a unique "Untitled Folder"),
    // selects it, and drops into rename with the name selected
    // so typing replaces it and Return keeps it.
    function focusFolderField() {
        win.sidebarOpen = true
        win.revealFocus(folderField)
        folderField.forceFocus()
        folderField.selectAll() }
    function newFolder() {
        win.sidebarOpen = true
        var name = folderField.text.trim()
        if (win.renamingFolder.length > 0) {
            // Field is mid-rename (incl. just-created Untitled):
            // commit a changed name first, then make the next
            // folder -- never try to create the rename text as
            // a second folder (duplicate error on a plain click).
            if (name.length > 0 && name !== win.renamingFolder
                    && Notes.renameFolder(win.renamingFolder, name)
                    && win.folder === win.renamingFolder)
                win.folder = name
            win.renamingFolder = ""
            name = "" }
        if (name.length === 0) {
            name = qsTr("Untitled Folder")
            for (var i = 2; Notes.folders.some(
                     f => f.toLowerCase() === name.toLowerCase()); ++i)
                name = qsTr("Untitled Folder %1").arg(i) }
        if (!Notes.createFolder(name)) {
            // Duplicate/invalid typed name: error line shows in
            // the sidebar; keep the text, refocus for fixing.
            win.focusFolderField(); return }
        win.folder = name
        win.renamingFolder = name
        folderField.text = name
        win.focusFolderField() }
    function dateBucket(iso) {
        if (!iso) return ""
        var d = new Date(iso), now = new Date()
        var day = 86400000
        var start = new Date(now.getFullYear(), now.getMonth(), now.getDate())
        var diff = Math.floor((start - new Date(d.getFullYear(),
            d.getMonth(), d.getDate())) / day)
        if (diff <= 0) return qsTr("Today")
        if (diff === 1) return qsTr("Yesterday")
        if (diff < 7) return qsTr("Previous 7 Days")
        if (diff < 30) return qsTr("Previous 30 Days")
        return "" + d.getFullYear() }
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
        return d.toLocaleDateString(Qt.locale(),
            d.getFullYear() === now.getFullYear() ? "d MMM" : "d MMM yyyy")
    }
    function wordCount() {
        var plain = Notes.plainText(noteBody.text).trim()
        return plain.length === 0 ? 0 : plain.split(/\s+/).length
    }
    function queueSave() {
        if (win.loading || win.selectedId.length === 0
                || win.selectedShut()) return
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
        win.cancelPendingSave()
        var list = win.listFor(win.rev)
        if (list.length > 0) win.openNote(list[0])
        else { win.loading = true; win.selectedId = ""
               noteTitle.text = ""; noteBody.text = ""; win.loading = false }
    }
    function format(kind) {
        if (win.selectedId.length === 0 || win.selectedShut()) return
        Notes.formatSelection(noteBody.textDocument,
                              noteBody.selectionStart,
                              noteBody.selectionEnd, kind)
        noteBody.forceActiveFocus()
        win.queueSave()
    }

    Shortcut { sequence: "Ctrl+N"
               enabled: win.menuOpen.length === 0
               onActivated: win.newNote() }
    Shortcut { sequence: "Ctrl+F"
               enabled: win.menuOpen.length === 0
               onActivated: searchField.forceFocus() }
    Shortcut { sequence: "Ctrl+Shift+P"
               enabled: win.selectedId.length > 0
                        && win.menuOpen.length === 0
               onActivated: Notes.togglePin(win.selectedId) }
    Shortcut { sequence: "Ctrl+D"
               enabled: win.selectedId.length > 0
                        && win.menuOpen.length === 0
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
                        || win.searchOpen || win.colorTag.length > 0
                        || win.renamingFolder.length > 0
                        || win.renamingTag.length > 0
               onActivated: win.escapeLayer() }
    Shortcut { sequence: "Ctrl+Shift+F"
               enabled: win.menuOpen.length === 0
               onActivated: win.viewMode = win.viewMode === "gallery"
                            ? "list" : "gallery" }
    Shortcut { sequence: "Ctrl+Shift+L"
               enabled: win.selectedId.length > 0
                        && win.menuOpen.length === 0
               onActivated: {
                   if (!win.selectedLocked()) win.openPassword("set")
                   else if (win.selectedShut()) win.openPassword("unlock")
                   else win.relockSelected() } }

    // Capsule search / folder field with a drawn leading icon.
    component Field: Rectangle {
        id: field
        property alias text: input.text
        property string placeholder: ""
        property string icon: ""
        property bool secret: false
        property bool revealed: false
        signal accepted()
        function forceFocus() { input.forceActiveFocus() }
        function selectAll() { input.selectAll() }
        implicitHeight: Theme.fieldH; radius: implicitHeight / 2
        color: Theme.capsule
        border.color: input.activeFocus ? Theme.focusRing : Theme.hairline
        border.width: input.activeFocus ? 1 : 1
        Behavior on border.color { ColorAnimation { duration: Theme.fadeMs } }
        GlassIcon { visible: field.icon.length > 0; name: field.icon
                    anchors.left: parent.left; anchors.leftMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    width: 15; height: 15; color: Theme.muted }
        TextInput { id: input; anchors.fill: parent
                    anchors.leftMargin: field.icon.length > 0 ? 32 : 12
                    anchors.rightMargin: field.secret ? 36 : 12
                    verticalAlignment: TextInput.AlignVCenter; clip: true
                    echoMode: field.secret && !field.revealed
                              ? TextInput.Password : TextInput.Normal
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.fontSize
                    onActiveFocusChanged: if (activeFocus)
                        win.revealFocus(field)
                    Accessible.role: Accessible.EditableText
                    Accessible.name: field.placeholder
                    onAccepted: field.accepted() }
        Rectangle { id: eyeBtn; visible: field.secret
                    anchors.right: parent.right; anchors.rightMargin: 4
                    anchors.verticalCenter: parent.verticalCenter
                    width: 26; height: 26; radius: 13
                    color: eyeArea.pressed ? Theme.selection
                         : eyeArea.containsMouse ? Theme.hover
                                                 : "transparent"
                    border.width: eyeBtn.activeFocus ? 1 : 0
                    border.color: Theme.focusRing
                    Behavior on color { ColorAnimation {
                        duration: Theme.fadeMs } }
                    activeFocusOnTab: field.secret
                    Keys.onSpacePressed: field.revealed = !field.revealed
                    Keys.onReturnPressed: field.revealed = !field.revealed
                    Keys.onEnterPressed: field.revealed = !field.revealed
                    GlassIcon { anchors.centerIn: parent
                                name: field.revealed ? "eye-off" : "eye"
                                width: 16; height: 16
                                color: field.revealed ? Theme.accentText
                                                      : Theme.muted }
                    MouseArea { id: eyeArea; anchors.fill: parent
                                hoverEnabled: true
                                onClicked: field.revealed
                                           = !field.revealed }
                    Accessible.role: Accessible.Button
                    Accessible.focusable: true
                    Accessible.name: field.revealed
                        ? qsTr("Hide password") : qsTr("Show password")
                    Accessible.onPressAction:
                        field.revealed = !field.revealed }
        Text { textFormat: Text.PlainText; visible: input.text.length === 0
               anchors.left: parent.left
               anchors.leftMargin: field.icon.length > 0 ? 32 : 12
               anchors.verticalCenter: parent.verticalCenter
               text: field.placeholder; color: Theme.muted
               anchors.right: parent.right
               anchors.rightMargin: field.secret ? 36 : 12
               elide: Text.ElideRight
               font.family: Theme.font; font.pixelSize: Theme.fontSize }
    }
    // Formatting-bar button: drawn icon, or a typographic label (B/I/U…).
    component ToolBtn: Rectangle {
        id: tb
        property string label: ""
        property string icon: ""
        property string tip: ""
        property bool bold: false
        property bool italic: false
        property bool underline: false
        property bool strike: false
        property bool enabledBtn: true
        property string menuId: "" // set on menu anchors (batch797 F3)
        signal clicked()
        width: tb.icon.length > 0 ? 34
             : Math.max(32, tbText.implicitWidth + 16)
        height: Theme.iconButtonH; radius: height / 2
        objectName: "localFocus"
        activeFocusOnTab: tb.enabledBtn
        Keys.onSpacePressed: if (tb.enabledBtn) tb.clicked()
        Keys.onReturnPressed: if (tb.enabledBtn) tb.clicked()
        Keys.onEnterPressed: if (tb.enabledBtn) tb.clicked()
        border.width: tb.activeFocus && tb.enabledBtn ? 1 : 0
        border.color: Theme.focusRing
        scale: tbArea.pressed && tb.enabledBtn && !Theme.reduceMotion
               ? Theme.pressScaleIcon : 1
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.pressMs
            easing.type: Easing.OutCubic } }
        color: !tb.enabledBtn ? "transparent"
             : tbArea.pressed ? Theme.selection
             : tbArea.containsMouse ? Theme.hover : "transparent"
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        GlassIcon { visible: tb.icon.length > 0; name: tb.icon
                    anchors.centerIn: parent; width: 16; height: 16
                    color: tb.enabledBtn ? Theme.text : Theme.disabledText }
        Text { textFormat: Text.PlainText; id: tbText; anchors.centerIn: parent; text: tb.label
               visible: tb.icon.length === 0
               color: tb.enabledBtn ? Theme.text : Theme.disabledText
               font.family: Theme.font
               font.pixelSize: Theme.fontSize; font.bold: tb.bold
               font.italic: tb.italic; font.underline: tb.underline
               font.strikeout: tb.strike }
        MouseArea { id: tbArea; anchors.fill: parent; hoverEnabled: true
                    enabled: tb.enabledBtn
                    onClicked: tb.clicked() }
        // Tooltip: tip was AT-only, so icon buttons (Checklist/
        // Table/Attach) explained themselves to nobody on hover.
        // Same 450ms settle + pill as GlassIconButton; x clamped
        // to the window so the right-hand capsule stays on screen.
        readonly property bool _tipWanted: tb.enabledBtn
            && tb.tip.length > 0
            && (tbArea.containsMouse || tb.activeFocus)
        property bool _tipShown: false
        property real _tipX: 0
        on_TipWantedChanged: {
            if (tb._tipWanted) tbTipTimer.restart()
            else { tbTipTimer.stop(); tb._tipShown = false } }
        on_TipShownChanged: if (tb._tipShown) {
            var centred = (tb.width - tbTip.width) / 2
            var origin = tb.mapToItem(null, 0, 0)
            var lo = 4 - origin.x
            var hi = win.width - tbTip.width - 4 - origin.x
            tb._tipX = hi < lo ? lo
                                : Math.max(lo, Math.min(hi, centred)) }
        Timer { id: tbTipTimer; interval: 150
                onTriggered: if (tb._tipWanted) tb._tipShown = true }
        Rectangle { id: tbTip; z: 999; visible: opacity > 0.01
            opacity: tb._tipShown ? 1 : 0
            Behavior on opacity { NumberAnimation {
                duration: Theme.fadeMs } }
            width: Math.min(tbTipText.implicitWidth + 20, 280)
            height: 24; radius: 12
            x: tb._tipX; y: tb.height + 6
            color: Theme.panelColor
            border.width: Theme.hairlineWidth; border.color: Theme.panelHairline
            Text { textFormat: Text.PlainText; id: tbTipText; anchors.centerIn: parent
                   width: Math.min(implicitWidth, 260)
                   elide: Text.ElideRight
                   text: tbTip.opacity > 0.01 ? tb.tip : ""
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.callout } }
        Accessible.role: Accessible.Button
        Accessible.focusable: true
        Accessible.name: (tb.tip.length > 0 ? tb.tip : tb.label)
            + (tb.menuId.length > 0
               ? (win.menuOpen === tb.menuId
                  ? qsTr(", expanded") : qsTr(", collapsed")) : "")
        Accessible.onPressAction: if (tb.enabledBtn) tb.clicked()
    }

    // Sidebar row: quiet selection pill, yellow icon/label selected.
    component SideRow: Rectangle {
        id: sr
        property string label: ""; property string icon: ""
        property bool selected: false; property string badge: ""
        signal clicked()
        width: parent ? parent.width : 200; height: Theme.sidebarRow
        radius: Theme.sidebarRowRadius
        objectName: "localFocus"
        activeFocusOnTab: true
        onActiveFocusChanged: if (activeFocus) win.revealFocus(sr)
        Keys.onSpacePressed: sr.clicked()
        Keys.onReturnPressed: sr.clicked()
        Keys.onEnterPressed: sr.clicked()
        border.width: sr.activeFocus ? 1 : 0
        border.color: Theme.focusRing
        color: srArea.pressed ? Theme.sidebarSelectionHover
             : sr.selected ? Theme.sidebarSelection
             : (srArea.containsMouse ? Theme.hover : "transparent")
        Behavior on color { ColorAnimation { duration: Theme.sidebarFadeMs } }
        GlassIcon { visible: sr.icon.length > 0; name: sr.icon
            anchors.left: parent.left; anchors.leftMargin: Theme.sidebarPad
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.sidebarGlyph; height: Theme.sidebarGlyph; color: win.notesAccent }
        Text { textFormat: Text.PlainText; anchors.left: parent.left
               anchors.leftMargin: sr.icon.length > 0 ? Theme.sidebarLabelX : Theme.sidebarPad
               anchors.right: parent.right
               anchors.rightMargin: sr.badge.length > 0 ? badgeText.width + 18 : 10
               anchors.verticalCenter: parent.verticalCenter
               elide: Text.ElideRight
               text: sr.label
               color: sr.selected ? win.notesAccent : Theme.text
               font.family: Theme.font; font.pixelSize: Theme.fontSize
               font.weight: sr.selected ? Font.DemiBold : Font.Medium }
        Text { textFormat: Text.PlainText; id: badgeText
               visible: sr.badge.length > 0; anchors.right: parent.right
               anchors.rightMargin: 10; anchors.verticalCenter: parent.verticalCenter
               text: sr.badge; color: Theme.muted; font.family: Theme.font
               font.pixelSize: Theme.subhead }
        MouseArea { id: srArea; anchors.fill: parent; hoverEnabled: true
                    onClicked: sr.clicked() }
        Accessible.role: Accessible.ListItem
        Accessible.selected: sr.selected
        Accessible.name: sr.badge.length > 0 ? sr.label + ", " + sr.badge : sr.label
        Accessible.focusable: true
        Accessible.onPressAction: sr.clicked()
    }

    component SectionLabel: GlassSectionLabel { }

    // Single-choice capsule chip (smart-folder rule pickers).
    component ChoiceChip: Rectangle {
        id: chip
        property string label: ""
        property bool chosen: false
        signal picked()
        height: 26; radius: 13
        // Cap: a long folder name must not push the chip past the
        // sheet edge; the label elides inside instead.
        width: Math.min(chipText.implicitWidth + 24, 260)
        activeFocusOnTab: true
        onActiveFocusChanged: if (activeFocus) win.revealFocus(chip)
        color: chipArea.pressed ? Theme.selection
             : chip.chosen ? Theme.sidebarSelection
             : (chipArea.containsMouse ? Theme.capsuleHover : Theme.hover)
        border.width: chip.activeFocus ? 1 : 1
        border.color: chip.activeFocus || chip.chosen
                      ? Theme.focusRing : Theme.hairline
        Keys.onSpacePressed: chip.picked()
        Keys.onReturnPressed: chip.picked()
        Keys.onEnterPressed: chip.picked()
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        Text { textFormat: Text.PlainText; id: chipText; anchors.centerIn: parent
               width: Math.min(implicitWidth, 236)
               elide: Text.ElideRight
               text: chip.label
               color: chip.chosen ? win.notesAccent : Theme.text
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

    // Tag chips for the selected note + add field with suggestions
    // from tags already in use. Clicking a chip opens its tag view;
    // the × removes the tag from this note only. Tags are metadata,
    // so this also shows on a locked-and-shut note (like its title).
    component TagChips: Column {
        id: tagChips
        spacing: 6
        // Live-chip/suggestion registries for flow arrows,
        // type-ahead and focus hand-off after a removal destroys
        // the focused delegate (testing batch324 F1).
        property var _chips: []
        property var _suggs: []
        property int _pendingIndex: -1
        property string _typeBuf: ""
        property double _typeStamp: 0
        property double _lastMouseOpen: 0
        property string _lastMouseTag: ""
        property bool _suggLatch: false
        readonly property bool _inputLive: tagChips._chainLive(tagInput)
        // Counted, not bound to delegate activeFocus: a binding
        // there loops Flow.visible -> _live -> activeFocusOnTab.
        property int _suggFocusCount: 0
        on_InputLiveChanged: if (!tagChips._inputLive
                                 && tagInput.activeFocus)
                                 tagChips._focusFallback(tagInput)
        Timer { id: pendingTimer; interval: 50
                onTriggered: tagChips._applyPending() }
        // Deferred: releasing suggestion focus inside the
        // Flow.visible propagation loops that binding (it reads
        // focus state), so hand focus back a tick later.
        Timer { id: suggFocusTimer; interval: 1
                onTriggered: {
                    var ss = tagChips._suggs
                    for (var n = 0; n < ss.length; n++)
                        if (ss[n] && ss[n].activeFocus && !ss[n]._live) {
                            tagChips._focusInput(); return
                        }
                } }
        // Ancestor visible/enabled walk (F4): the editor instance
        // is visible:false and the locked column hides on unlock,
        // so own visible/enabled alone never gates anything.
        function _chainLive(item) {
            var it = item
            while (it) {
                if (!it.visible || !it.enabled) return false
                it = it.parent
            }
            return true
        }
        function _register(list, item) {
            var a = list.slice(); a.push(item); return a
        }
        function _unregister(list, item) {
            var a = list.slice(); var n = a.indexOf(item)
            if (n >= 0) a.splice(n, 1)
            return a
        }
        function _sorted(list) {
            var r = []
            for (var n = 0; n < list.length; n++)
                if (list[n] && list[n]._live) r.push(list[n])
            r.sort(function(a, b) {
                var pa = a.mapToItem(tagChips, 0, 0)
                var pb = b.mapToItem(tagChips, 0, 0)
                return Math.abs(pa.y - pb.y) > 4 ? pa.y - pb.y
                                                  : pa.x - pb.x })
            return r
        }
        function _liveChips() { return tagChips._sorted(tagChips._chips) }
        function _liveSuggs() { return tagChips._sorted(tagChips._suggs) }
        function _focusInput() {
            if (tagChips._chainLive(tagInput))
                tagInput.forceActiveFocus()
        }
        function _clearInput() { tagInput.text = "" }
        // Root-scope pick: adding the tag recomputes the
        // suggestion model and destroys the delegate mid-call,
        // so delegate-scope ids die before the clear (F3).
        function _pickSuggestion(name) {
            if (win.addTagFromField(name)) tagChips._clearInput()
            tagChips._focusInput()
        }
        function _focusFallback(exclude) {
            var cs = tagChips._liveChips()
            for (var n = 0; n < cs.length; n++)
                if (cs[n] !== exclude) {
                    cs[n].forceActiveFocus(); return
                }
            if (tagChips._chainLive(tagInput)) {
                tagInput.forceActiveFocus(); return
            }
            if (exclude) exclude.focus = false
        }
        function _applyPending() {
            if (tagChips._pendingIndex < 0) return
            var idx = tagChips._pendingIndex
            tagChips._pendingIndex = -1
            var cs = tagChips._liveChips()
            if (cs.length > 0)
                cs[Math.min(idx, cs.length - 1)].forceActiveFocus()
            else
                tagChips._focusInput()
        }
        function _open(tag, viaMouse) {
            if (!tag || tag.length === 0) return
            if (viaMouse) {
                var now = Date.now()
                // Double-click opens once (F2).
                if (tag === tagChips._lastMouseTag
                        && now - tagChips._lastMouseOpen < 400)
                    return
                tagChips._lastMouseTag = tag
                tagChips._lastMouseOpen = now
            }
            win.folder = "tag:" + tag
        }
        function _remove(chip, hadFocus) {
            var idx = tagChips._liveChips().indexOf(chip)
            var r = Notes.removeTag(win.selectedId, chip.modelData)
            if (!r.ok) { win.showToast(r.error); return }
            if (hadFocus && idx >= 0) {
                tagChips._pendingIndex = idx
                pendingTimer.restart()
            }
        }
        function _move(from, dir) {
            var cs = tagChips._liveChips()
            var n = cs.indexOf(from) + dir
            if (n >= cs.length) { tagChips._focusInput(); return }
            if (n >= 0) cs[n].forceActiveFocus()
        }
        function _moveVertical(from, dir) {
            var cs = tagChips._liveChips()
            var fp = from.mapToItem(tagChips, 0, 0)
            var best = null, bestScore = 1e9
            for (var n = 0; n < cs.length; n++) {
                if (cs[n] === from) continue
                var p = cs[n].mapToItem(tagChips, 0, 0)
                if (dir > 0 ? p.y <= fp.y + 4 : p.y >= fp.y - 4)
                    continue
                var score = Math.abs(p.y - fp.y) * 4
                            + Math.abs(p.x - fp.x)
                if (score < bestScore) { bestScore = score; best = cs[n] }
            }
            if (best) best.forceActiveFocus()
            else if (dir > 0) tagChips._focusInput()
        }
        function _typeAhead(ch, from) {
            var now = Date.now()
            if (now - tagChips._typeStamp > 800) tagChips._typeBuf = ""
            tagChips._typeStamp = now
            var cs = tagChips._liveChips()
            if (cs.length === 0) return
            var start = cs.indexOf(from)
            function find(prefix) {
                for (var n = 1; n <= cs.length; n++) {
                    var c = cs[(start + n) % cs.length]
                    if (c.modelData.toLowerCase().indexOf(prefix) === 0)
                        return c
                }
                return null
            }
            var buf = tagChips._typeBuf + ch.toLowerCase()
            var hit = find(buf)
            if (!hit && buf.length > 1) {
                buf = ch.toLowerCase(); hit = find(buf)
            }
            tagChips._typeBuf = buf
            if (hit) hit.forceActiveFocus()
        }
        function _chipKey(chip, event) {
            if (event.key === Qt.Key_Right) {
                tagChips._move(chip, 1); event.accepted = true
            } else if (event.key === Qt.Key_Left) {
                tagChips._move(chip, -1); event.accepted = true
            } else if (event.key === Qt.Key_Down) {
                tagChips._moveVertical(chip, 1); event.accepted = true
            } else if (event.key === Qt.Key_Up) {
                tagChips._moveVertical(chip, -1); event.accepted = true
            } else if (event.key === Qt.Key_Home) {
                var cs = tagChips._liveChips()
                if (cs.length > 0) cs[0].forceActiveFocus()
                event.accepted = true
            } else if (event.key === Qt.Key_End) {
                tagChips._focusInput(); event.accepted = true
            } else if (event.text && event.text.length === 1
                       && event.text.charCodeAt(0) > 32
                       && !(event.modifiers & (Qt.ControlModifier
                                               | Qt.AltModifier
                                               | Qt.MetaModifier))) {
                tagChips._typeAhead(event.text, chip)
                event.accepted = true
            }
        }
        Flow { width: parent.width; spacing: 6
            Repeater { model: win.selectedNote(win.rev).tags || []
                Rectangle { id: tChip; required property string modelData
                    readonly property string tagHex: {
                        var t = win.rev; return Notes.tagColor(tChip.modelData) }
                    readonly property bool _live:
                        tChip.modelData.length > 0
                        && tagChips._chainLive(tChip)
                    property bool _spaceArmed: false
                    property bool _returnArmed: false
                    // Empty stored tag: no phantom "#" chip (F4).
                    visible: tChip.modelData.length > 0
                    height: 26; radius: 13
                    width: Math.min(tChipText.implicitWidth
                                    + (tChip.tagHex.length > 0 ? 56 : 42),
                                    tagChips.width)
                    color: !tChip._live ? Theme.disabledFill
                         : (tChipArea.pressed && tChipArea.containsMouse)
                           || tChip._spaceArmed ? Theme.selection
                         : tChipArea.containsMouse
                           || tChipXArea.containsMouse ? Theme.capsuleHover
                                                   : Theme.hover
                    border.width: tChip.activeFocus
                                  && Theme.keyboardNavigation ? 2 : 0
                    border.color: Theme.focusRing
                    activeFocusOnTab: tChip._live || tChip.activeFocus
                    Component.onCompleted: {
                        tagChips._chips = tagChips._register(
                            tagChips._chips, tChip)
                        if (tagChips._pendingIndex >= 0)
                            pendingTimer.restart()
                    }
                    Component.onDestruction: {
                        if ((tChip.activeFocus || tChipX.activeFocus)
                                && tagChips._pendingIndex < 0) {
                            var idx = tagChips._liveChips().indexOf(tChip)
                            if (idx >= 0) {
                                tagChips._pendingIndex = idx
                                pendingTimer.restart()
                            }
                        }
                        tagChips._chips = tagChips._unregister(
                            tagChips._chips, tChip)
                    }
                    onActiveFocusChanged: {
                        if (tChip.activeFocus) Theme.noteFocusArrival()
                        else {
                            tChip._spaceArmed = false
                            tChip._returnArmed = false
                        }
                    }
                    on_LiveChanged: if (!tChip._live && tChip.activeFocus)
                                        tagChips._focusFallback(tChip)
                    Keys.onPressed: function(event) {
                        if (!tChip._live) { event.accepted = true; return }
                        if (event.key === Qt.Key_Space) {
                            if (!event.isAutoRepeat)
                                tChip._spaceArmed = true
                            event.accepted = true
                        } else if (event.key === Qt.Key_Return
                                   || event.key === Qt.Key_Enter) {
                            if (!event.isAutoRepeat
                                    && !tChip._returnArmed) {
                                tChip._returnArmed = true
                                tagChips._open(tChip.modelData, false)
                            }
                            event.accepted = true
                        } else if (event.key === Qt.Key_Escape) {
                            tChip.focus = false; event.accepted = true
                        } else {
                            tagChips._chipKey(tChip, event)
                        }
                    }
                    Keys.onReleased: function(event) {
                        if (event.key === Qt.Key_Return
                                || event.key === Qt.Key_Enter)
                            tChip._returnArmed = false
                        if (event.key === Qt.Key_Space) {
                            var armed = tChip._spaceArmed
                            tChip._spaceArmed = false
                            if (armed && tChip._live)
                                tagChips._open(tChip.modelData, false)
                            event.accepted = true
                        }
                    }
                    Behavior on color { ColorAnimation {
                        duration: Theme.fadeMs } }
                    Rectangle { visible: tChip.tagHex.length > 0
                        anchors.left: parent.left; anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        width: 9; height: 9; radius: 4.5
                        opacity: tChip._live ? 1 : 0.45
                        color: tChip.tagHex }
                    Text { textFormat: Text.PlainText; id: tChipText; anchors.left: parent.left
                           anchors.leftMargin: tChip.tagHex.length > 0
                                               ? 25 : 11
                           anchors.verticalCenter: parent.verticalCenter
                           text: "#" + tChip.modelData
                           // Tag colour lives on the dot: as text
                           // a yellow tag vanished on the light body.
                           color: tChip._live ? Theme.text
                                              : Theme.disabledText
                           font.family: Theme.font
                           font.pixelSize: Theme.callout
                           font.weight: Font.DemiBold
                           width: Math.min(implicitWidth,
                                           tagChips.width
                                           - (tChip.tagHex.length > 0
                                              ? 56 : 42))
                           elide: Text.ElideRight }
                    GlassTooltip { text: "#" + tChip.modelData
                        shown: tChip._live && tChipArea.containsMouse
                               && tChipText.truncated }
                    MouseArea { id: tChipArea; anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: tChip._live
                                     ? Qt.PointingHandCursor
                                     : Qt.ArrowCursor
                        onClicked: {
                            if (!tChip._live) return
                            Theme.noteMouseFocus()
                            tChip.forceActiveFocus()
                            tagChips._open(tChip.modelData, true)
                        } }
                    Item { id: tChipX
                           anchors.right: parent.right
                           anchors.rightMargin: 3
                           anchors.verticalCenter: parent.verticalCenter
                           width: 23; height: 23
                           readonly property bool _live: tChip._live
                           property bool _spaceArmed: false
                           property bool _returnArmed: false
                           activeFocusOnTab: tChipX._live || tChipX.activeFocus
                           onActiveFocusChanged: {
                               if (tChipX.activeFocus)
                                   Theme.noteFocusArrival()
                               else {
                                   tChipX._spaceArmed = false
                                   tChipX._returnArmed = false
                               }
                           }
                           on_LiveChanged:
                               if (!tChipX._live && tChipX.activeFocus)
                                   tagChips._focusFallback(tChip)
                           Keys.onPressed: function(event) {
                               if (!tChipX._live) {
                                   event.accepted = true; return
                               }
                               if (event.key === Qt.Key_Space) {
                                   if (!event.isAutoRepeat)
                                       tChipX._spaceArmed = true
                                   event.accepted = true
                               } else if (event.key === Qt.Key_Return
                                          || event.key === Qt.Key_Enter) {
                                   if (!event.isAutoRepeat
                                       && !tChipX._returnArmed) {
                                       tChipX._returnArmed = true
                                       tagChips._remove(tChip, true)
                                   }
                                   event.accepted = true
                               } else if (event.key === Qt.Key_Escape) {
                                   tChipX.focus = false
                                   event.accepted = true
                               } else {
                                   tagChips._chipKey(tChip, event)
                               }
                           }
                           Keys.onReleased: function(event) {
                               if (event.key === Qt.Key_Return
                                       || event.key === Qt.Key_Enter)
                                   tChip._returnArmed = false
                               if (event.key === Qt.Key_Space) {
                                   var armed = tChipX._spaceArmed
                                   tChipX._spaceArmed = false
                                   if (armed && tChipX._live)
                                       tagChips._remove(tChip, true)
                                   event.accepted = true
                               }
                           }
                           Rectangle { anchors.fill: parent; radius: 11.5
                               color: (tChipXArea.pressed
                                       && tChipXArea.containsMouse)
                                      || tChipX._spaceArmed
                                      ? Theme.selection
                                      : tChipXArea.containsMouse
                                        ? Theme.capsuleHover
                                        : "transparent"
                               border.width: tChipX.activeFocus
                                             && Theme.keyboardNavigation
                                             ? 2 : 0
                               border.color: Theme.focusRing
                               Behavior on color { ColorAnimation {
                                   duration: Theme.fadeMs } } }
                           GlassIcon {
                               anchors.centerIn: parent
                               name: "x"; width: 11; height: 11
                               color: !tChipX._live ? Theme.disabledText
                                    : tChipX.activeFocus
                                      ? Theme.accentText
                                      : tChipXArea.containsMouse
                                        ? Theme.text : Theme.muted }
                           MouseArea { id: tChipXArea
                                       anchors.fill: parent
                                       hoverEnabled: true
                               cursorShape: tChipX._live
                                            ? Qt.PointingHandCursor
                                            : Qt.ArrowCursor
                               onClicked: {
                                   if (!tChipX._live) return
                                   Theme.noteMouseFocus()
                                   tagChips._remove(
                                       tChip,
                                       tChipX.activeFocus
                                       || tChip.activeFocus)
                               } }
                           Accessible.role: Accessible.Button
                           Accessible.focusable: tChipX._live
                           Accessible.name: qsTr("Remove tag %1")
                               .arg(tChip.modelData)
                           Accessible.onPressAction:
                               if (tChipX._live)
                                   tagChips._remove(
                                       tChip, tChipX.activeFocus) }
                    Accessible.role: Accessible.Button
                    Accessible.focusable: tChip._live
                    Accessible.name: qsTr("Tag %1").arg(tChip.modelData)
                    Accessible.onPressAction:
                        if (tChip._live)
                            tagChips._open(tChip.modelData, false) } }
            Rectangle { width: 122; height: 26; radius: 13
                color: Theme.capsule
                border.width: 1
                border.color: tagInput.activeFocus ? Theme.focusRing
                                                   : Theme.hairline
                TextInput { id: tagInput; anchors.fill: parent
                    anchors.leftMargin: 11; anchors.rightMargin: 8
                    verticalAlignment: TextInput.AlignVCenter; clip: true
                    color: tagChips._inputLive ? Theme.text
                                               : Theme.disabledText
                    font.family: Theme.font
                    font.pixelSize: Theme.callout
                    activeFocusOnTab: tagChips._inputLive || tagInput.activeFocus
                    Accessible.role: Accessible.EditableText
                    Accessible.name: qsTr("Add tag")
                    Accessible.focusable: tagChips._inputLive
                    onActiveFocusChanged:
                        if (tagInput.activeFocus)
                            Theme.noteFocusArrival()
                    Keys.onPressed: function(event) {
                        if ((event.key === Qt.Key_Return
                                 || event.key === Qt.Key_Enter)
                                && event.isAutoRepeat) {
                            event.accepted = true
                        } else if (event.key === Qt.Key_Escape) {
                            if (tagInput.text.length > 0)
                                tagInput.text = ""
                            else
                                tagInput.focus = false
                            event.accepted = true
                        } else if (event.key === Qt.Key_Down) {
                            var ss = tagChips._liveSuggs()
                            if (ss.length > 0) {
                                ss[0].forceActiveFocus()
                                event.accepted = true
                            }
                        }
                    }
                    onAccepted: if (win.addTagFromField(text)) text = "" }
                Text { textFormat: Text.PlainText; visible: tagInput.text.length === 0
                       anchors.left: parent.left; anchors.leftMargin: 11
                       anchors.verticalCenter: parent.verticalCenter
                       text: qsTr("Add tag…")
                       color: tagChips._inputLive ? Theme.muted
                                                  : Theme.disabledText
                       font.family: Theme.font
                       font.pixelSize: Theme.callout } } }
        // Suggestions: existing tags matching what's typed, minus the
        // ones already on this note. Real tags only, never invented.
        // Visible while focus is anywhere inside TagChips (field or
        // a suggestion), so Tab can actually reach a suggestion.
        Flow { width: parent.width; spacing: 6
            visible: (tagInput.activeFocus || tagChips._suggFocusCount > 0
                      || tagChips._suggLatch)
                     && tagInput.text.trim().length > 0
            Repeater { model: {
                    var t = win.rev
                    var q = tagInput.text.trim().replace(/^#+/, "")
                                .toLowerCase()
                    var mine = (win.selectedNote(win.rev).tags || [])
                        .map(function(x) { return x.toLowerCase() })
                    return Notes.tags.filter(function(e) {
                        return e.name.toLowerCase().indexOf(q) >= 0
                            && mine.indexOf(e.name.toLowerCase()) < 0 })
                        .slice(0, 6) }
                Rectangle { id: sChip; required property var modelData
                    readonly property bool _live:
                        sChip.modelData.name.length > 0
                        && tagChips._chainLive(sChip)
                    property bool _spaceArmed: false
                    property bool _returnArmed: false
                    height: 24; radius: 12
                    color: !sChip._live ? Theme.disabledFill
                         : (sChipArea.pressed && sChipArea.containsMouse)
                           || sChip._spaceArmed ? Theme.selection
                         : sChipArea.containsMouse ? Theme.hover
                                                   : "transparent"
                    Behavior on color { ColorAnimation {
                        duration: Theme.fadeMs } }
                    border.width: sChip.activeFocus
                                  && Theme.keyboardNavigation ? 2 : 1
                    border.color: sChip.activeFocus
                                  && Theme.keyboardNavigation
                                  ? Theme.focusRing : Theme.hairline
                    activeFocusOnTab: sChip._live || sChip.activeFocus
                    Component.onCompleted:
                        tagChips._suggs = tagChips._register(
                            tagChips._suggs, sChip)
                    Component.onDestruction: {
                        if (sChip.activeFocus)
                            tagChips._suggFocusCount--
                        tagChips._suggs = tagChips._unregister(
                            tagChips._suggs, sChip)
                    }
                    onActiveFocusChanged: {
                        if (sChip.activeFocus) {
                            tagChips._suggFocusCount++
                            Theme.noteFocusArrival()
                        } else {
                            tagChips._suggFocusCount--
                            sChip._spaceArmed = false
                            sChip._returnArmed = false
                        }
                    }
                    on_LiveChanged: if (!sChip._live && sChip.activeFocus)
                                        suggFocusTimer.restart()
                    Keys.onPressed: function(event) {
                        if (!sChip._live) { event.accepted = true; return }
                        if (event.key === Qt.Key_Space) {
                            if (!event.isAutoRepeat)
                                sChip._spaceArmed = true
                            event.accepted = true
                        } else if (event.key === Qt.Key_Return
                                   || event.key === Qt.Key_Enter) {
                            if (!event.isAutoRepeat
                                    && !sChip._returnArmed) {
                                sChip._returnArmed = true
                                sChip.pick()
                            }
                            event.accepted = true
                        } else if (event.key === Qt.Key_Escape
                                   || event.key === Qt.Key_Up) {
                            tagChips._focusInput()
                            event.accepted = true
                        } else if (event.key === Qt.Key_Right
                                   || event.key === Qt.Key_Down) {
                            var ss = tagChips._liveSuggs()
                            var n = ss.indexOf(sChip) + 1
                            if (n < ss.length) ss[n].forceActiveFocus()
                            event.accepted = true
                        } else if (event.key === Qt.Key_Left) {
                            var ls = tagChips._liveSuggs()
                            var m = ls.indexOf(sChip) - 1
                            if (m >= 0) ls[m].forceActiveFocus()
                            else tagChips._focusInput()
                            event.accepted = true
                        }
                    }
                    Keys.onReleased: function(event) {
                        if (event.key === Qt.Key_Return
                                || event.key === Qt.Key_Enter)
                            tChip._returnArmed = false
                        if (event.key === Qt.Key_Space) {
                            var armed = sChip._spaceArmed
                            sChip._spaceArmed = false
                            if (armed && sChip._live) sChip.pick()
                            event.accepted = true
                        }
                    }
                    function pick() {
                        if (sChip._live)
                            tagChips._pickSuggestion(sChip.modelData.name)
                    }
                    width: Math.min(sChipText.implicitWidth
                                    + (sChip.modelData.color ? 40 : 22),
                                    tagChips.width)
                    Rectangle { visible: !!sChip.modelData.color
                        anchors.left: parent.left; anchors.leftMargin: 9
                        anchors.verticalCenter: parent.verticalCenter
                        width: 8; height: 8; radius: 4
                        opacity: sChip._live ? 1 : 0.45
                        color: sChip.modelData.color
                               ? sChip.modelData.color : "transparent" }
                    Text { id: sChipText
                           textFormat: Text.PlainText
                           anchors.left: parent.left
                           anchors.leftMargin: sChip.modelData.color
                                               ? 22 : 11
                           anchors.verticalCenter: parent.verticalCenter
                           text: "#" + sChip.modelData.name
                           // Colour on the dot, text stays readable
                           // (same rule as chips; yellow vanished
                           // on the light body as suggestion text).
                           color: sChip._live ? Theme.text
                                              : Theme.disabledText
                           font.family: Theme.font
                           font.pixelSize: Theme.callout
                           width: Math.min(implicitWidth,
                                           tagChips.width
                                           - (sChip.modelData.color
                                              ? 40 : 22))
                           elide: Text.ElideRight }
                    GlassTooltip { text: "#" + sChip.modelData.name
                        shown: sChip._live && sChipArea.containsMouse
                               && sChipText.truncated }
                    MouseArea { id: sChipArea; anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: sChip._live
                                     ? Qt.PointingHandCursor
                                     : Qt.ArrowCursor
                        onPressed: tagChips._suggLatch = true
                        onReleased: tagChips._suggLatch = false
                        onCanceled: tagChips._suggLatch = false
                        onClicked: {
                            Theme.noteMouseFocus()
                            sChip.pick()
                        } }
                    Accessible.role: Accessible.Button
                    Accessible.focusable: sChip._live
                    Accessible.name: qsTr("Add tag %1")
                        .arg(sChip.modelData.name)
                    Accessible.onPressAction: sChip.pick() } } }
    }

    // Pure content ground is GlassWindow's surface, cut out
    // under the sidebar: only the sidebar is transparent
    // (Pratik Dec 20). No app-level ground rect over it.

    // ---- unified toolbar (ref): folder title + count, … menu,
    // compose, Aa/checklist/table/attach capsule, share + … capsule,
    // expanding search. No slab; grouped glass capsules only.
    component MenuRow: Rectangle {
        id: mrow
        property string label: ""
        property string icon: ""
        property bool checked: false
        property bool checkable: false // sort/view/folder picks
        property bool enabledRow: true
        property bool danger: false
        signal picked()
        width: parent ? parent.width : 220; height: 30
        opacity: mrow.enabledRow ? 1 : Theme.menuDisabledOpacity
        radius: Theme.radiusRow
        objectName: "localFocus"
        activeFocusOnTab: mrow.enabledRow
        onActiveFocusChanged: if (activeFocus) win.revealFocus(mrow)
        Keys.onSpacePressed: if (mrow.enabledRow) mrow.picked()
        Keys.onReturnPressed: if (mrow.enabledRow) mrow.picked()
        Keys.onEnterPressed: if (mrow.enabledRow) mrow.picked()
        Keys.onDownPressed: win.menuStep(mrow, 1)
        Keys.onUpPressed: win.menuStep(mrow, -1)
        border.width: mrow.activeFocus ? 1 : 0
        border.color: Theme.focusRing
        color: !mrow.enabledRow ? "transparent"
             : mrowArea.pressed ? Theme.selection
             : mrowArea.containsMouse ? Theme.hover : "transparent"
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        GlassIcon { visible: mrow.checked; name: "check"; width: 13; height: 13
            anchors.left: parent.left; anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter; color: Theme.text }
        GlassIcon { visible: !mrow.checked && mrow.icon.length > 0
            name: mrow.icon; width: 15; height: 15
            anchors.left: parent.left; anchors.leftMargin: 9
            anchors.verticalCenter: parent.verticalCenter
            color: mrow.danger && mrow.enabledRow
                 ? Theme.dangerText
                 : mrow.enabledRow ? Theme.muted : Theme.text }
        Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 30
               anchors.right: parent.right; anchors.rightMargin: 10
               anchors.verticalCenter: parent.verticalCenter
               elide: Text.ElideRight
               text: mrow.label
               color: mrow.danger && mrow.enabledRow
                    ? Theme.dangerText : Theme.text
               font.family: Theme.font; font.pixelSize: Theme.fontSize }
        MouseArea { id: mrowArea; anchors.fill: parent; hoverEnabled: true
                    enabled: mrow.enabledRow
                    onClicked: mrow.picked() }
        GlassTooltip { text: mrow.label; shown: mrowArea.containsMouse }
        Accessible.role: mrow.checkable ? Accessible.RadioButton
                                        : Accessible.Button
        Accessible.focusable: true
        Accessible.name: mrow.label
        Accessible.checked: mrow.checked
        Accessible.onPressAction: if (mrow.enabledRow) mrow.picked()
    }
    // MenuPop (batch797, batch794 F1-F8): shown drives fade/
    // scale, visible outlives the exit (GlassPopover grammar);
    // menuGlass material (Clear/Tinted/RT/IC follow Theme, blur/
    // refraction untouched); no shadow (Pratik Dec 24).
    component MenuPop: GlassPanel {
        id: pop
        property string menuId: ""
        property string menuName: ""
        default property alias content: popCol.children
        readonly property bool _rtl:
            Qt.application.layoutDirection === Qt.RightToLeft
        readonly property bool shown: pop.menuId.length > 0
            && win.menuOpen === pop.menuId
        visible: pop.shown || pop.opacity > 0.01
        anchors.top: parent.top; anchors.topMargin: Theme.toolbarHeight + 6
        x: pop._rtl ? win.menuRight
                    : win.width - win.menuRight - pop.width
        width: 240; radius: Theme.radiusPopover; color: Theme.menuGlass; z: 90
        border.width: Theme.hairlineWidth; border.color: Theme.panelHairline
        height: Math.min(popCol.implicitHeight + 16, win.height - 76)
        opacity: pop.shown ? 1 : 0
        scale: pop.shown || Theme.reduceMotion ? 1 : Theme.popoverScaleFrom
        transformOrigin: pop._rtl ? Item.TopLeft : Item.TopRight
        LayoutMirroring.enabled: pop._rtl
        LayoutMirroring.childrenInherit: true
        Accessible.role: Accessible.PopupMenu
        Accessible.name: pop.menuName
        Accessible.description: pop.shown && !pop._anyEnabledRow()
            ? qsTr("No actions available") : ""
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs
                    : pop.shown ? Theme.popoverInMs : Theme.popoverOutMs
            easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0
                    : pop.shown ? Theme.popoverInMs : Theme.popoverOutMs
            easing.type: Easing.OutCubic } }
        function _rows(item, out) {
            if (!item.children) return out
            for (var i = 0; i < item.children.length; i++) {
                var c = item.children[i]
                if (c.activeFocusOnTab === true
                        && c.visible && c.enabledRow !== false
                        && c.enabledBtn !== false)
                    out.push(c)
                pop._rows(c, out)
            }
            return out
        }
        function _anyEnabledRow() {
            return pop._rows(popCol, []).length > 0 }
        function _focusFirstRow() {
            var rows = pop._rows(popCol, [])
            if (rows.length > 0) rows[0].forceActiveFocus()
        }
        function _restoreAnchorFocus() {
            // Only reclaim focus stranded inside the closing pop;
            // a pick that already focused the editor/field keeps it.
            var f = win.activeFocusItem, inside = false
            while (f) { if (f === pop) { inside = true; break }
                        f = f.parent }
            var a = win.menuAnchor
            if (inside && a && a.visible !== false)
                a.forceActiveFocus()
        }
        onShownChanged: {
            if (pop.shown) Qt.callLater(pop._focusFirstRow)
            else if (win.menuOpen.length === 0)
                pop._restoreAnchorFocus()
        }
        Component.onCompleted: {
            if (pop.menuId.length === 0)
                console.warn("MenuPop with empty menuId")
            else if (win._menuIds[pop.menuId])
                console.warn("duplicate MenuPop menuId", pop.menuId)
            else win._menuIds[pop.menuId] = true
        }
        // Swallow clicks/wheel on the padding so nothing behind
        // the pop scrolls or fires (F2).
        MouseArea { anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                     | Qt.MiddleButton
                    onWheel: wheel => { wheel.accepted = true } }
        Flickable { id: popFlick
                    anchors.fill: parent; anchors.margins: 8; clip: true
                    contentHeight: popCol.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
                    flickDeceleration: 2200; maximumFlickVelocity: 4200
            Column { id: popCol; width: parent.width; spacing: 2 } }
        // Scroll affordance for many-row menus (F5): automatic
        // bar + scroll-edge fades to the menu material.
        Rectangle { anchors.top: parent.top; anchors.topMargin: 8
                    anchors.left: parent.left; anchors.leftMargin: 8
                    anchors.right: parent.right; anchors.rightMargin: 8
                    height: 12; z: 2
                    visible: popFlick.contentY > 1
                    gradient: Gradient {
                        GradientStop { position: 0; color: Theme.menuGlass }
                        GradientStop { position: 1; color: Qt.rgba(Theme.menuGlass.r, Theme.menuGlass.g, Theme.menuGlass.b, 0) } } }
        Rectangle { anchors.bottom: parent.bottom; anchors.bottomMargin: 8
                    anchors.left: parent.left; anchors.leftMargin: 8
                    anchors.right: parent.right; anchors.rightMargin: 8
                    height: 12; z: 2
                    visible: popFlick.contentY
                        < popFlick.contentHeight - popFlick.height - 1
                    gradient: Gradient {
                        GradientStop { position: 0; color: Qt.rgba(Theme.menuGlass.r, Theme.menuGlass.g, Theme.menuGlass.b, 0) }
                        GradientStop { position: 1; color: Theme.menuGlass } } }
        GlassScrollBar { target: popFlick; mode: "automatic"; z: 3
                         anchors.right: parent.right
                         anchors.top: parent.top; anchors.topMargin: 8
                         anchors.bottom: parent.bottom
                         anchors.bottomMargin: 8 }
    }
    // Dismissal catcher (batch797 F2): any button press or wheel
    // outside dismisses and is consumed; the toolbar strip is
    // exempt so anchor clicks switch/toggle in one click and the
    // traffic lights keep working.
    MouseArea { anchors.fill: parent; z: 80
                anchors.topMargin: Theme.toolbarHeight
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                 | Qt.MiddleButton
                visible: win.menuOpen.length > 0
                onPressed: win.closeMenu()
                onWheel: wheel => { win.closeMenu()
                                    wheel.accepted = true } }
    // One fixed toggle both states (was two buttons swapping
    // across the window on toggle).
    GlassGroup { x: 78; y: 5; z: 70
        GlassSidebarToggle { sidebarOpen: win.sidebarOpen
            onToggled: win.sidebarOpen = !win.sidebarOpen } }
    GlassToolbar {
        id: notesToolbar
        anchors.top: parent.top; anchors.left: parent.left
        anchors.leftMargin: win.sidebarOpen ? Theme.sidebarWidth + 16 : 124
        Behavior on anchors.leftMargin { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.springMs; easing.type: Easing.OutCubic } }
        anchors.right: parent.right; height: Theme.toolbarHeight; z: 60
        Keys.onPressed: event => win.typeToCreate(event)
        TrafficLights { visible: !win.sidebarOpen
            anchors.left: parent.left; anchors.leftMargin: -110
            anchors.verticalCenter: parent.verticalCenter
            onCloseClicked: win.close()
            onMinimiseClicked: win.showMinimized()
            onZoomClicked: win.toggleMaximised() }
        Row { anchors.left: parent.left; anchors.leftMargin: Theme.margin
              anchors.verticalCenter: parent.verticalCenter; spacing: 10
            Column { anchors.verticalCenter: parent.verticalCenter; spacing: 0
                // Bound by the actions row: with search open at
                // minimum width a fixed 240 title slides under it.
                readonly property real titleW: Math.max(70, Math.min(240,
                    notesToolbar.width - toolbarActions.width - 56))
                Text { textFormat: Text.PlainText; text: win.folderTitle(); color: Theme.text
                       width: Math.min(implicitWidth, parent.titleW)
                       elide: Text.ElideRight
                       font.family: Theme.font; font.pixelSize: Theme.title3
                       font.weight: Font.DemiBold }
                Text { textFormat: Text.PlainText; text: win.countLabel(); color: Theme.muted
                       width: Math.min(implicitWidth, parent.titleW)
                       elide: Text.ElideRight
                       font.family: Theme.font; font.pixelSize: Theme.subhead } } }
        Row { id: toolbarActions
              anchors.right: parent.right; anchors.rightMargin: 54
              anchors.verticalCenter: parent.verticalCenter; spacing: 10
            GlassGroup { pad: 3
                GlassIconButton { id: listAnchor
                    icon: "more"; label: qsTr("List options")
                    implicitWidth: 30; implicitHeight: 28
                    selected: win.menuOpen === "list"
                    onClicked: win.toggleMenu("list", listAnchor) } }
            GlassGroup { pad: 3
                GlassIconButton { icon: "edit"; label: qsTr("Compose")
                    implicitWidth: 30; implicitHeight: 28
                    onClicked: win.newNote() } }
            GlassGroup { pad: 3
                ToolBtn { id: styleAnchor; menuId: "style"
                          label: "Aa"; tip: qsTr("Format")
                          enabledBtn: win.selectedId.length > 0
                                      && !win.selectedShut()
                          onClicked: win.toggleMenu("style", styleAnchor) }
                ToolBtn { icon: "list"; tip: qsTr("Checklist")
                          enabledBtn: win.selectedId.length > 0
                                      && !win.selectedShut()
                          onClicked: win.format("checklist") }
                ToolBtn { id: tableAnchor; menuId: "table"
                          icon: "grid"; tip: qsTr("Table")
                          enabledBtn: win.selectedId.length > 0
                                      && !win.selectedShut()
                          onClicked: win.toggleMenu("table", tableAnchor) }
                ToolBtn { id: attachAnchor; menuId: "attach"
                          icon: "plus"; tip: qsTr("Attach")
                          enabledBtn: win.selectedId.length > 0
                                      && !win.selectedShut()
                          onClicked: win.toggleMenu("attach", attachAnchor) } }
            GlassGroup { pad: 3
                GlassIconButton { icon: "lock"
                    visible: win.selectedLocked()
                    label: win.selectedShut() ? qsTr("Unlock note")
                                              : qsTr("Lock note now")
                    implicitWidth: 30; implicitHeight: 28
                    onClicked: win.selectedShut()
                        ? win.openPassword("unlock") : win.relockSelected() }
                GlassIconButton { id: shareAnchor
                    icon: "share"; label: qsTr("Share")
                    implicitWidth: 30; implicitHeight: 28
                    enabled: win.selectedId.length > 0
                    selected: win.menuOpen === "share"
                    onClicked: win.toggleMenu("share", shareAnchor) }
                GlassIconButton { id: noteAnchor
                    icon: "more"; label: qsTr("Note options")
                    implicitWidth: 30; implicitHeight: 28
                    enabled: win.selectedId.length > 0
                    selected: win.menuOpen === "note"
                    onClicked: win.toggleMenu("note", noteAnchor) } }
            Field { id: searchField; icon: "search"; placeholder: qsTr("Search")
                    width: win.searchOpen
                           ? Math.max(110, Math.min(170,
                                 notesToolbar.width - 470)) : 0
                    visible: width > 4; clip: true
                    Behavior on width { NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.springMs
                                                          easing.type: Easing.OutCubic } }
                    onTextChanged: win.query = text
                    GlassIconButton { visible: win.query.length > 0
                        icon: "x"; label: qsTr("Clear search")
                        implicitWidth: 22; implicitHeight: 22
                        anchors.right: parent.right; anchors.rightMargin: 3
                        anchors.verticalCenter: parent.verticalCenter
                        onClicked: win.clearSearch() } }
            GlassGroup { pad: 3; visible: !win.searchOpen
                GlassIconButton { icon: "search"; label: qsTr("Search")
                    implicitWidth: 30; implicitHeight: 28
                    onClicked: { win.searchOpen = true; searchField.forceFocus() } } } }
    }
    readonly property var _menuAnchors: ({
        "list": listAnchor, "style": styleAnchor,
        "table": tableAnchor, "attach": attachAnchor,
        "share": shareAnchor, "note": noteAnchor })
    // Toolbar menus (real actions; pending ones labelled, never faked)
    MenuPop { menuId: "list"; menuName: qsTr("List options")
        MenuRow { label: qsTr("Sort by Date Edited"); checkable: true; checked: win.sortMode === "edited"
                  onPicked: { win.sortMode = "edited"; win.menuOpen = "" } }
        MenuRow { label: qsTr("Sort by Date Created"); checkable: true; checked: win.sortMode === "created"
                  onPicked: { win.sortMode = "created"; win.menuOpen = "" } }
        MenuRow { label: qsTr("Sort by Title"); checkable: true; checked: win.sortMode === "title"
                  onPicked: { win.sortMode = "title"; win.menuOpen = "" } }
        Rectangle { width: parent.width; height: 1; color: Theme.separator }
        MenuRow { label: qsTr("View as List"); checkable: true; checked: win.viewMode === "list"
                  onPicked: { win.viewMode = "list"; win.menuOpen = "" } }
        MenuRow { label: qsTr("View as Gallery"); checkable: true; checked: win.viewMode === "gallery"
                  onPicked: { win.viewMode = "gallery"; win.menuOpen = "" } }
        Rectangle { width: parent.width; height: 1; color: Theme.separator }
        MenuRow { label: qsTr("New Smart Folder…"); icon: "filter"
                  onPicked: { win.menuOpen = ""
                              win.openSmartEditor(null, "") } }
        MenuRow { label: qsTr("Save Search as Smart Folder…"); icon: "search"
                  visible: win.query.trim().length > 0
                  onPicked: { win.menuOpen = ""
                              win.openSmartEditor(null, win.query) } }
        MenuRow { label: qsTr("Edit Smart Folder…"); icon: "edit"
                  visible: win.smartEntry(win.rev) !== null
                  onPicked: { win.menuOpen = ""
                              win.openSmartEditor(
                                  win.smartEntry(win.rev), "") } }
        Rectangle { width: parent.width; height: 1; color: Theme.separator }
        MenuRow { label: qsTr("Lock All Notes"); icon: "lock"
                  enabledRow: win.anyUnlocked
                  onPicked: { win.menuOpen = ""; win.flushSave()
                              if (Notes.lockAll().ok) {
                                  if (win.selectedLocked()) {
                                      win.loading = true
                                      noteBody.text = ""; win.loading = false }
                                  win.showToast(qsTr("All notes locked")) } } }
        Rectangle { width: parent.width; height: 1; color: Theme.separator }
        MenuRow { label: qsTr("New Folder")
                  onPicked: { win.menuOpen = ""; win.newFolder() } }
        MenuRow { label: qsTr("Recently Deleted")
                  onPicked: { win.folder = "Recently Deleted"; win.menuOpen = "" } } }
    MenuPop { menuId: "style"; menuName: qsTr("Format"); width: 264
        Repeater { model: [
                { label: qsTr("Title"), kind: "title", size: 20, bold: true, mono: false },
                { label: qsTr("Heading"), kind: "heading", size: 16, bold: true, mono: false },
                { label: qsTr("Subheading"), kind: "subheading", size: 14, bold: true, mono: false },
                { label: qsTr("Body"), kind: "body", size: 13, bold: false, mono: false },
                { label: qsTr("Monospaced"), kind: "monospaced", size: 12, bold: false, mono: true } ]
            Rectangle { id: styleRow; required property var modelData
                width: parent.width; height: 34; radius: Theme.radiusRow
                color: styleArea.pressed ? Theme.selection
                     : styleArea.containsMouse ? Theme.hover
                                               : "transparent"
                border.width: styleRow.activeFocus ? 1 : 0
                border.color: Theme.focusRing
                activeFocusOnTab: true
                Keys.onSpacePressed: styleRow.pick()
                Keys.onReturnPressed: styleRow.pick()
                Keys.onEnterPressed: styleRow.pick()
                function pick() { win.format(styleRow.modelData.kind)
                                  win.menuOpen = "" }
                Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 12
                       anchors.right: parent.right; anchors.rightMargin: 12
                       anchors.verticalCenter: parent.verticalCenter
                       elide: Text.ElideRight
                       text: styleRow.modelData.label; color: Theme.text
                       font.family: styleRow.modelData.mono ? Theme.monoFont
                                                            : Theme.font
                       font.pixelSize: styleRow.modelData.size
                       font.weight: styleRow.modelData.bold ? Font.Bold
                                                            : Font.Normal }
                MouseArea { id: styleArea; anchors.fill: parent; hoverEnabled: true
                    onClicked: styleRow.pick() }
                Accessible.role: Accessible.Button
                Accessible.focusable: true
                Accessible.name: styleRow.modelData.label
                Accessible.onPressAction: styleRow.pick() } }
        Rectangle { width: parent.width; height: 1; color: Theme.separator }
        Row { width: parent.width; spacing: 2
            Repeater { model: [
                    { label: "B", kind: "bold", tip: qsTr("Bold") },
                    { label: "I", kind: "italic", tip: qsTr("Italic") },
                    { label: "U", kind: "underline", tip: qsTr("Underline") },
                    { label: "S", kind: "strike", tip: qsTr("Strikethrough") } ]
                ToolBtn { required property var modelData
                          width: (parent.width - 6) / 4
                          label: modelData.label; tip: modelData.tip
                          bold: modelData.kind === "bold"
                          italic: modelData.kind === "italic"
                          underline: modelData.kind === "underline"
                          strike: modelData.kind === "strike"
                          onClicked: { win.format(modelData.kind)
                                       win.menuOpen = "" } } } }
        Row { width: parent.width; spacing: 2
            Repeater { model: [
                    { label: qsTr("Bulleted"), kind: "bullet" },
                    { label: qsTr("Numbered"), kind: "numbered" },
                    { label: qsTr("Checklist"), kind: "checklist" } ]
                ToolBtn { required property var modelData
                          width: (parent.width - 4) / 3
                          label: modelData.label; tip: modelData.label
                          onClicked: { win.format(modelData.kind)
                                       win.menuOpen = "" } } } }
        Row { width: parent.width; spacing: 2
            Repeater { model: [
                    { label: qsTr("Checked"), kind: "checkdone" },
                    { label: qsTr("Quote"), kind: "quote" },
                    { label: qsTr("Code"), kind: "code" } ]
                ToolBtn { required property var modelData
                          width: (parent.width - 4) / 3
                          label: modelData.label; tip: modelData.label
                          onClicked: { win.format(modelData.kind)
                                       win.menuOpen = "" } } } } }
    MenuPop { menuId: "table"; menuName: qsTr("Table")
        MenuRow { label: qsTr("Insert Table")
                  onPicked: { win.format("table"); win.menuOpen = "" } }
        Rectangle { width: parent.width; height: 1; color: Theme.separator }
        Repeater { model: [
                { label: qsTr("Add Row Below"), kind: "table-add-row" },
                { label: qsTr("Add Column Right"), kind: "table-add-col" },
                { label: qsTr("Delete Row"), kind: "table-del-row" },
                { label: qsTr("Delete Column"), kind: "table-del-col" } ]
            MenuRow { required property var modelData
                      label: modelData.label
                      onPicked: { win.format(modelData.kind)
                                  win.menuOpen = "" } } }
        Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap; leftPadding: 10
               topPadding: 6; bottomPadding: 6
               text: qsTr("Row and column actions apply to the table your cursor is in.")
               color: Theme.muted; font.family: Theme.font
               font.pixelSize: Theme.caption } }
    // Share sheet (mac grammar, honest routes): mail compose, mail with
    // PDF attached via xdg-email, copy, export. Sync is folder-based
    // (sidebar), not an account, so there is no "invite people" row.
    MenuPop { menuId: "share"; menuName: qsTr("Share"); width: 264
        Text { width: parent.width; wrapMode: Text.Wrap; leftPadding: 10
               rightPadding: 10; topPadding: 6; bottomPadding: 2
               text: win.selectedNote(win.rev).title || qsTr("Untitled")
               textFormat: Text.PlainText
               color: Theme.text; font.family: Theme.font
               font.pixelSize: Theme.fontSize; font.weight: Font.DemiBold
               elide: Text.ElideRight; maximumLineCount: 1 }
        Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap; leftPadding: 10
               rightPadding: 10; bottomPadding: 6
               visible: win.selectedShut()
               text: qsTr("This note is locked. Unlock it to share or export.")
               color: Theme.muted; font.family: Theme.font
               font.pixelSize: Theme.callout }
        MenuRow { visible: win.selectedShut(); label: qsTr("Unlock Note…")
                  icon: "unlock"
                  onPicked: { win.menuOpen = ""; win.openPassword("unlock") } }
        MenuRow { label: qsTr("Mail Note"); icon: "mail"
                  enabledRow: !win.selectedShut()
                  onPicked: { win.menuOpen = ""; win.flushSave()
                              win.reportResult(Notes.mailNote(win.selectedId),
                                               qsTr("Opening Mail…")) } }
        MenuRow { label: qsTr("Email as PDF…"); icon: "mail"
                  enabledRow: !win.selectedShut()
                  onPicked: { win.menuOpen = ""; win.flushSave()
                              win.reportResult(Notes.emailNotePdf(win.selectedId),
                                               qsTr("Opening Mail with PDF…")) } }
        MenuRow { label: qsTr("Copy Note"); icon: "copy"
                  enabledRow: !win.selectedShut()
                  onPicked: { win.menuOpen = ""; win.flushSave()
                              win.reportResult(Notes.copyNote(win.selectedId),
                                               qsTr("Copied")) } }
        Rectangle { width: parent.width; height: 1; color: Theme.separator }
        Text { textFormat: Text.PlainText; leftPadding: 10; topPadding: 4; bottomPadding: 2
               text: qsTr("Export"); color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.subhead
               font.weight: Font.DemiBold }
        MenuRow { label: qsTr("Export as PDF…"); icon: "download"
                  enabledRow: !win.selectedShut()
                  onPicked: { win.menuOpen = ""; win.startExport("pdf") } }
        MenuRow { label: qsTr("Export as Markdown…"); icon: "document"
                  enabledRow: !win.selectedShut()
                  onPicked: { win.menuOpen = ""; win.startExport("md") } }
        MenuRow { label: qsTr("Export as Text…"); icon: "document"
                  enabledRow: !win.selectedShut()
                  onPicked: { win.menuOpen = ""; win.startExport("txt") } } }
    FolderDialog { id: syncFolderDialog
        title: qsTr("Choose sync folder")
        onAccepted: {
            if (Notes.setSyncFolder(selectedFolder)) win.runSync(true)
            else win.showToast(Notes.syncError) } }
    FileDialog { id: exportDialog; title: qsTr("Export note")
        fileMode: FileDialog.SaveFile
        onAccepted: {
            var r = Notes.exportNote(win.selectedId, win.exportFormat,
                                     selectedFile)
            win.reportResult(r, qsTr("Exported to %1")
                                 .arg(r.path ? r.path.split("/").pop() : "")) } }
    MenuPop { menuId: "attach"; menuName: qsTr("Attach")
        MenuRow { label: qsTr("Attach File…")
                  onPicked: { win.menuOpen = ""; attachDialog.open() } }
        Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap; leftPadding: 10
               topPadding: 6; bottomPadding: 6
               text: Notes.syncConfigured
                   ? qsTr("Copied into this note (25 MB max) and included in folder sync.")
                   : qsTr("Copied into this note on this device (25 MB max).")
               color: Theme.muted; font.family: Theme.font
               font.pixelSize: Theme.callout } }
    FileDialog { id: attachDialog; title: qsTr("Attach file")
        onAccepted: if (!win.selectedShut()) Notes.addAttachment(win.selectedId, selectedFile) }
    MenuPop { menuId: "note"; menuName: qsTr("Note options")
        MenuRow { label: win.selectedNote(win.rev).pinned ? qsTr("Unpin Note")
                                                          : qsTr("Pin Note")
                  onPicked: { Notes.togglePin(win.selectedId); win.menuOpen = "" } }
        MenuRow { label: qsTr("Duplicate Note")
                  onPicked: { win.menuOpen = ""
                              var id = Notes.duplicateNote(win.selectedId)
                              if (id.length > 0) win.openNote(Notes.noteById(id)) } }
        MenuRow { visible: !win.selectedLocked()
                  label: qsTr("Lock Note…"); icon: "lock"
                  onPicked: { win.menuOpen = ""; win.flushSave()
                              win.openPassword("set") } }
        MenuRow { visible: win.selectedShut()
                  label: qsTr("Unlock Note…"); icon: "unlock"
                  onPicked: { win.menuOpen = ""; win.openPassword("unlock") } }
        MenuRow { visible: win.selectedLocked() && !win.selectedShut()
                  label: qsTr("Lock Now"); icon: "lock"
                  onPicked: { win.menuOpen = ""; win.relockSelected() } }
        MenuRow { visible: win.selectedLocked()
                  label: qsTr("Change Password…")
                  onPicked: { win.menuOpen = ""; win.openPassword("change") } }
        MenuRow { visible: win.selectedLocked()
                  label: qsTr("Remove Lock…")
                  onPicked: { win.menuOpen = ""; win.openPassword("remove") } }
        Rectangle { width: parent.width; height: 1; color: Theme.separator }
        Text { textFormat: Text.PlainText; leftPadding: 10; topPadding: 4; bottomPadding: 2
               text: qsTr("Move to Folder"); color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.subhead
               font.weight: Font.DemiBold }
        Repeater { model: Notes.folders
            MenuRow { required property string modelData
                      label: modelData
                      checkable: true
                      checked: win.selectedNote(win.rev).folder === modelData
                      onPicked: { Notes.setFolder(win.selectedId, modelData)
                                  win.menuOpen = "" } } }
        Rectangle { width: parent.width; height: 1; color: Theme.separator }
        MenuRow { visible: win.folder !== "Recently Deleted"
                  label: qsTr("Delete Note"); danger: true
                  onPicked: { win.menuOpen = ""; Notes.removeNote(win.selectedId)
                              win.selectAfterRemoval() } }
        MenuRow { visible: win.folder === "Recently Deleted"
                  label: qsTr("Restore Note")
                  onPicked: { win.menuOpen = ""; Notes.restoreNote(win.selectedId)
                              win.selectAfterRemoval() } }
        MenuRow { visible: win.folder === "Recently Deleted"
                  label: qsTr("Delete Forever"); danger: true
                  onPicked: { win.menuOpen = ""; win.pendingPurge = true
                              purgeDialog.open() } } }

    // ---- body ---------------------------------------------------------
    Row {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        // Ancestor of sidebar/list/editor: unaccepted printable
        // keys bubble here (text fields accept theirs first).
        Keys.onPressed: event => win.typeToCreate(event)

        // Integrated folders sidebar (animated collapse, interruptible)
        Item { id: sidebarItem
            width: win.sidebarOpen ? Theme.sidebarWidth : 0
            height: parent.height; clip: true
            Behavior on width { NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.sidebarAnimMs
                                                  easing.type: Easing.OutCubic } }
            GlassSidebar { anchors.fill: parent; scrollEdge: true
                opacity: win.sidebarOpen ? 1 : 0
                Behavior on opacity { NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.sidebarAnimMs } }
                Flickable { anchors.fill: parent; clip: true
                            contentHeight: sideCol.implicitHeight + 24
                            boundsBehavior: Flickable.DragAndOvershootBounds
                            flickDeceleration: 2200
                            maximumFlickVelocity: 4200
                    Column { id: sideCol
                             anchors.left: parent.left
                             anchors.right: parent.right
                             anchors.top: parent.top; anchors.topMargin: 12
                             anchors.leftMargin: 10; anchors.rightMargin: 10
                             spacing: Theme.space12
                        Item { width: parent.width; height: 28
                            Row { anchors.right: parent.right; spacing: 2
                                GlassIconButton { icon: "folder"; label: qsTr("New folder")
                                    implicitWidth: 30; implicitHeight: 28
                                    onClicked: win.newFolder() }
                            }
                            TrafficLights { anchors.left: parent.left
                                            anchors.leftMargin: 2
                                            anchors.verticalCenter: parent.verticalCenter
                                            onCloseClicked: win.close()
                                            onMinimiseClicked: win.showMinimized()
                                            onZoomClicked: win.toggleMaximised() } }
                        Column { width: parent.width; spacing: 4
                            GlassSidebarSection { text: qsTr("On My Vision"); compact: true; inset: 8 }
                            Column { width: parent.width; spacing: 2
                                Repeater { model: [
                                        { name: "All Notes", icon: "note" },
                                        { name: "Pinned", icon: "star" } ]
                                    SideRow {
                                        required property var modelData
                                        label: qsTr(modelData.name)
                                        icon: modelData.icon
                                        selected: win.folder === modelData.name
                                        badge: { var t = win.rev
                                                 return Notes.folderCount(modelData.name) }
                                        onClicked: win.folder = modelData.name } } } }
                        Column { width: parent.width; spacing: 4
                            GlassSidebarSection { text: qsTr("Folders"); compact: true; inset: 8 }
                            Column { width: parent.width; spacing: 2
                                Repeater { model: Notes.folders
                                    Rectangle { id: fRow
                                        required property string modelData
                                        width: parent.width
                                        height: Theme.sidebarRow; radius: Theme.sidebarRowRadius
                                        border.width: fRow.activeFocus ? 1 : 0
                                        border.color: Theme.focusRing
                                        activeFocusOnTab: true
                                        onActiveFocusChanged: if (activeFocus)
                                            win.revealFocus(fRow)
                                        Keys.onSpacePressed:
                                            win.folder = fRow.modelData
                                        Keys.onReturnPressed:
                                            win.folder = fRow.modelData
                                        Keys.onEnterPressed:
                                            win.folder = fRow.modelData
                                        color: fArea.pressed
                                               ? Theme.sidebarSelectionHover
                                               : win.folder === fRow.modelData
                                               ? Theme.sidebarSelection
                                               : (fArea.containsMouse
                                                  ? Theme.hover
                                                  : "transparent")
                                        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                                        GlassIcon { name: "folder"
                                            anchors.left: parent.left
                                            anchors.leftMargin: 8
                                            anchors.verticalCenter: parent.verticalCenter
                                            width: 16; height: 16
                                            color: win.notesAccent }
                                        Text { textFormat: Text.PlainText; anchors.left: parent.left
                                               anchors.leftMargin: 32
                                               anchors.right: parent.right
                                               anchors.rightMargin: 52
                                               anchors.verticalCenter: parent.verticalCenter
                                               text: fRow.modelData
                                               color: win.folder === fRow.modelData
                                                      ? win.notesAccent : Theme.text
                                               font.family: Theme.font
                                               font.pixelSize: Theme.fontSize
                                               font.weight: win.folder === fRow.modelData
                                                            ? Font.DemiBold
                                                            : Font.Normal
                                               elide: Text.ElideRight }
                                        Row { anchors.right: parent.right
                                              anchors.rightMargin: 4
                                              anchors.verticalCenter: parent.verticalCenter
                                              spacing: 0
                                              visible: (fArea.containsMouse
                                                       || fRow.activeFocus
                                                       || fRenameBtn.activeFocus
                                                       || fDeleteBtn.activeFocus)
                                                       && fRow.modelData !== "Notes"
                                            GlassIconButton { id: fRenameBtn
                                                icon: "edit"
                                                label: qsTr("Rename folder")
                                                implicitWidth: 26
                                                onClicked: {
                                                    win.renamingFolder = fRow.modelData
                                                    folderField.text = fRow.modelData
                                                    win.focusFolderField() } }
                                            GlassIconButton { id: fDeleteBtn
                                                icon: "trash"
                                                label: qsTr("Delete folder")
                                                implicitWidth: 26
                                                onClicked: {
                                                    win.pendingFolderDelete = fRow.modelData
                                                    folderDialog.open() } } }
                                        Text { textFormat: Text.PlainText; anchors.right: parent.right
                                               anchors.rightMargin: 10
                                               anchors.verticalCenter: parent.verticalCenter
                                               visible: (!fArea.containsMouse
                                                        && !fRow.activeFocus
                                                        && !fRenameBtn.activeFocus
                                                        && !fDeleteBtn.activeFocus)
                                                        || fRow.modelData === "Notes"
                                               text: { var t = win.rev
                                                       return Notes.folderCount(fRow.modelData) }
                                               color: Theme.muted
                                               font.family: Theme.font
                                               font.pixelSize: Theme.subhead }
                                        DropArea { anchors.fill: parent
                                            onDropped: drop => {
                                                if (drop.source && drop.source.noteId)
                                                    Notes.setFolder(drop.source.noteId, fRow.modelData) } }
                                        MouseArea { id: fArea
                                                    anchors.fill: parent; z: -1
                                                    hoverEnabled: true
                                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                                    onClicked: mouse => {
                                                        if (mouse.button === Qt.RightButton
                                                                && fRow.modelData !== "Notes") {
                                                            win.renamingFolder = fRow.modelData
                                                            folderField.text = fRow.modelData
                                                            win.focusFolderField() }
                                                        else win.folder = fRow.modelData }
                                                    onDoubleClicked: {
                                                        if (fRow.modelData !== "Notes") {
                                                            win.renamingFolder = fRow.modelData
                                                            folderField.text = fRow.modelData
                                                            win.focusFolderField() } } }
                                        Accessible.role: Accessible.ListItem
                                        Accessible.focusable: true
                                        Accessible.selected: win.folder === fRow.modelData
                                        Accessible.name: fRow.modelData
                                        Accessible.onPressAction:
                                            win.folder = fRow.modelData } } } }
                        Column { width: parent.width; spacing: 4
                            visible: Notes.smartFolders.length > 0
                            GlassSidebarSection { text: qsTr("Smart Folders"); compact: true; inset: 8 }
                            Column { width: parent.width; spacing: 2
                                Repeater { model: Notes.smartFolders
                                    Rectangle { id: smartRow
                                        required property var modelData
                                        width: parent.width
                                        height: Theme.sidebarRow; radius: Theme.sidebarRowRadius
                                        border.width: smartRow.activeFocus ? 1 : 0
                                        border.color: Theme.focusRing
                                        activeFocusOnTab: true
                                        onActiveFocusChanged: if (activeFocus)
                                            win.revealFocus(smartRow)
                                        Keys.onSpacePressed: win.folder
                                            = "smart:" + smartRow.modelData.id
                                        Keys.onReturnPressed: win.folder
                                            = "smart:" + smartRow.modelData.id
                                        Keys.onEnterPressed: win.folder
                                            = "smart:" + smartRow.modelData.id
                                        color: smartArea.pressed
                                               ? Theme.sidebarSelectionHover
                                               : win.folder === "smart:" + smartRow.modelData.id
                                               ? Theme.sidebarSelection
                                               : (smartArea.containsMouse
                                                  ? Theme.hover
                                                  : "transparent")
                                        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                                        // Filter, not gear: gear reads
                                        // as Settings, and the New
                                        // Smart Folder row already
                                        // uses the filter glyph.
                                        GlassIcon { name: "filter"
                                            anchors.left: parent.left
                                            anchors.leftMargin: 8
                                            anchors.verticalCenter: parent.verticalCenter
                                            width: 16; height: 16
                                            color: Theme.accentText }
                                        Text { textFormat: Text.PlainText; anchors.left: parent.left
                                               anchors.leftMargin: 32
                                               anchors.right: parent.right
                                               anchors.rightMargin: 52
                                               anchors.verticalCenter: parent.verticalCenter
                                               text: smartRow.modelData.name
                                               color: Theme.text
                                               font.family: Theme.font
                                               font.pixelSize: Theme.fontSize
                                               font.weight: win.folder === "smart:" + smartRow.modelData.id
                                                            ? Font.DemiBold
                                                            : Font.Normal
                                               elide: Text.ElideRight }
                                        Row { anchors.right: parent.right
                                              anchors.rightMargin: 4
                                              anchors.verticalCenter: parent.verticalCenter
                                              spacing: 0
                                              visible: smartArea.containsMouse
                                                       || smartRow.activeFocus
                                                       || smartEditBtn.activeFocus
                                                       || smartDeleteBtn.activeFocus
                                            GlassIconButton { id: smartEditBtn
                                                icon: "edit"
                                                label: qsTr("Edit smart folder")
                                                implicitWidth: 26
                                                onClicked: win.openSmartEditor(
                                                    smartRow.modelData, "") }
                                            GlassIconButton { id: smartDeleteBtn
                                                icon: "trash"
                                                label: qsTr("Delete smart folder")
                                                implicitWidth: 26
                                                onClicked: {
                                                    win.pendingSmartDelete = smartRow.modelData.id
                                                    win.pendingSmartDeleteName = smartRow.modelData.name
                                                    smartDialog.open() } } }
                                        Text { textFormat: Text.PlainText; anchors.right: parent.right
                                               anchors.rightMargin: 10
                                               anchors.verticalCenter: parent.verticalCenter
                                               visible: !smartArea.containsMouse
                                                        && !smartRow.activeFocus
                                                        && !smartEditBtn.activeFocus
                                                        && !smartDeleteBtn.activeFocus
                                               text: smartRow.modelData.count
                                               color: Theme.muted
                                               font.family: Theme.font
                                               font.pixelSize: Theme.subhead }
                                        MouseArea { id: smartArea
                                                    anchors.fill: parent; z: -1
                                                    hoverEnabled: true
                                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                                    onClicked: mouse => {
                                                        if (mouse.button === Qt.RightButton)
                                                            win.openSmartEditor(smartRow.modelData, "")
                                                        else win.folder = "smart:" + smartRow.modelData.id }
                                                    onDoubleClicked: win.openSmartEditor(smartRow.modelData, "") }
                                        Accessible.role: Accessible.ListItem
                                        Accessible.focusable: true
                                        Accessible.selected: win.folder === "smart:" + smartRow.modelData.id
                                        Accessible.name: smartRow.modelData.name + ", " + smartRow.modelData.count
                                        Accessible.onPressAction: win.folder
                                            = "smart:" + smartRow.modelData.id } } }
                            MenuRow { label: qsTr("New Smart Folder…")
                                      icon: "plus"
                                      onPicked: win.openSmartEditor(null, "") } }
                        Column { width: parent.width; spacing: 4
                            visible: Notes.tags.length > 0
                            GlassSidebarSection { text: qsTr("Tags"); compact: true; inset: 8 }
                            Text { textFormat: Text.PlainText; visible: Notes.tags.length === 0
                                   width: parent.width; wrapMode: Text.Wrap
                                   leftPadding: 8; rightPadding: 8
                                   text: qsTr("No tags yet. Add one under a note's title and it appears here.")
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.caption
                                   lineHeight: Theme.lineHeightBody }
                            Column { width: parent.width; spacing: 2
                                Repeater { model: Notes.tags
                                    Column { id: tagRow
                                        required property var modelData
                                        width: parent.width; spacing: 2
                                    Rectangle { id: tagSideRow
                                        width: parent.width
                                        height: Theme.sidebarRow; radius: Theme.sidebarRowRadius
                                        border.width: tagSideRow.activeFocus ? 1 : 0
                                        border.color: Theme.focusRing
                                        activeFocusOnTab: true
                                        onActiveFocusChanged: if (activeFocus)
                                            win.revealFocus(tagSideRow)
                                        Keys.onSpacePressed: win.folder
                                            = "tag:" + tagRow.modelData.name
                                        Keys.onReturnPressed: win.folder
                                            = "tag:" + tagRow.modelData.name
                                        Keys.onEnterPressed: win.folder
                                            = "tag:" + tagRow.modelData.name
                                        color: tagArea.pressed
                                               ? Theme.sidebarSelectionHover
                                               : win.folder === "tag:" + tagRow.modelData.name
                                               ? Theme.sidebarSelection
                                               : (tagArea.containsMouse
                                                  ? Theme.hover
                                                  : "transparent")
                                        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                                        GlassIcon { name: "tag"
                                            anchors.left: parent.left
                                            anchors.leftMargin: 8
                                            anchors.verticalCenter: parent.verticalCenter
                                            width: 16; height: 16
                                            color: tagRow.modelData.color
                                                   ? tagRow.modelData.color
                                                   : Theme.accentText }
                                        Text { textFormat: Text.PlainText; anchors.left: parent.left
                                               anchors.leftMargin: 32
                                               anchors.right: parent.right
                                               anchors.rightMargin: 80
                                               anchors.verticalCenter: parent.verticalCenter
                                               text: "#" + tagRow.modelData.name
                                               color: Theme.text
                                               font.family: Theme.font
                                               font.pixelSize: Theme.fontSize
                                               font.weight: win.folder === "tag:" + tagRow.modelData.name
                                                            ? Font.DemiBold
                                                            : Font.Normal
                                               elide: Text.ElideRight }
                                        Row { anchors.right: parent.right
                                              anchors.rightMargin: 4
                                              anchors.verticalCenter: parent.verticalCenter
                                              spacing: 0
                                              visible: tagArea.containsMouse
                                                       || tagSideRow.activeFocus
                                                       || tagColourBtn.activeFocus
                                                       || tagRenameBtn.activeFocus
                                                       || tagDeleteBtn.activeFocus
                                            Rectangle { id: tagColourBtn
                                                width: 26; height: 26
                                                radius: 13
                                                color: tagColourArea.containsMouse
                                                       ? Theme.hover
                                                       : "transparent"
                                                border.width: tagColourBtn.activeFocus ? 1 : 0
                                                border.color: Theme.focusRing
                                                activeFocusOnTab: true
                                                Keys.onSpacePressed: tagColourBtn.toggle()
                                                Keys.onReturnPressed: tagColourBtn.toggle()
                                                Keys.onEnterPressed: tagColourBtn.toggle()
                                                function toggle() {
                                                    win.colorTag =
                                                        win.colorTag === tagRow.modelData.name
                                                        ? "" : tagRow.modelData.name }
                                                Rectangle {
                                                    anchors.centerIn: parent
                                                    width: 13; height: 13
                                                    radius: 6.5
                                                    color: tagRow.modelData.color
                                                           ? tagRow.modelData.color
                                                           : "transparent"
                                                    border.width: 1.5
                                                    border.color: tagRow.modelData.color
                                                                  ? tagRow.modelData.color
                                                                  : Theme.muted }
                                                MouseArea { id: tagColourArea
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                                    onClicked: tagColourBtn.toggle() }
                                                Accessible.role: Accessible.Button
                                                Accessible.focusable: true
                                                Accessible.name: qsTr("Colour for tag %1")
                                                    .arg(tagRow.modelData.name)
                                                Accessible.onPressAction:
                                                    tagColourBtn.toggle() }
                                            GlassIconButton { id: tagRenameBtn
                                                icon: "edit"
                                                label: qsTr("Rename tag")
                                                implicitWidth: 26
                                                onClicked: {
                                                    win.renamingTag = tagRow.modelData.name
                                                    tagField.text = tagRow.modelData.name
                                                    tagField.forceFocus() } }
                                            GlassIconButton { id: tagDeleteBtn
                                                icon: "trash"
                                                label: qsTr("Delete tag")
                                                implicitWidth: 26
                                                onClicked: {
                                                    win.pendingTagDelete = tagRow.modelData.name
                                                    tagDialog.open() } } }
                                        Text { textFormat: Text.PlainText; anchors.right: parent.right
                                               anchors.rightMargin: 10
                                               anchors.verticalCenter: parent.verticalCenter
                                               visible: !tagArea.containsMouse
                                                        && !tagSideRow.activeFocus
                                                        && !tagColourBtn.activeFocus
                                                        && !tagRenameBtn.activeFocus
                                                        && !tagDeleteBtn.activeFocus
                                               text: tagRow.modelData.count
                                               color: Theme.muted
                                               font.family: Theme.font
                                               font.pixelSize: Theme.subhead }
                                        MouseArea { id: tagArea
                                                    anchors.fill: parent; z: -1
                                                    hoverEnabled: true
                                                    acceptedButtons: Qt.LeftButton
                                                                     | Qt.RightButton
                                                    onClicked: function(mouse) {
                                                        if (mouse.button === Qt.RightButton)
                                                            win.colorTag =
                                                                win.colorTag === tagRow.modelData.name
                                                                ? "" : tagRow.modelData.name
                                                        else
                                                            win.folder = "tag:" + tagRow.modelData.name } } }
                                    // Colour palette for this tag: fixed
                                    // Finder-grammar colours + None. The
                                    // ring marks the current colour.
                                    Row { width: parent.width
                                          leftPadding: 10; spacing: 4
                                          visible: win.colorTag === tagRow.modelData.name
                                          Repeater { model: Notes.tagPalette
                                              Rectangle { id: swatch
                                                  required property var modelData
                                                  width: 16; height: 16
                                                  radius: 8
                                                  color: swatch.modelData.hex
                                                  scale: swatchArea.containsMouse
                                                         && !Theme.reduceMotion
                                                         ? 1.15 : 1
                                                  Behavior on scale {
                                                      NumberAnimation {
                                                          duration: Theme.reduceMotion
                                                                    ? 0 : Theme.pressMs
                                                          easing.type: Easing.OutCubic } }
                                                  border.width:
                                                      swatch.activeFocus ? 2
                                                      : tagRow.modelData.colorName === swatch.modelData.name
                                                      ? 2 : 1
                                                  border.color:
                                                      swatch.activeFocus ? Theme.accentText
                                                      : tagRow.modelData.colorName === swatch.modelData.name
                                                      ? Theme.text : Theme.hairline
                                                  activeFocusOnTab: true
                                                  Keys.onSpacePressed: swatchArea.clicked(null)
                                                  Keys.onReturnPressed: swatchArea.clicked(null)
                                                  Keys.onEnterPressed: swatchArea.clicked(null)
                                                  MouseArea { id: swatchArea
                                                      anchors.fill: parent
                                                      anchors.margins: -4
                                                      hoverEnabled: true
                                                      onClicked: {
                                                          var r = Notes.setTagColor(
                                                              tagRow.modelData.name,
                                                              swatch.modelData.name)
                                                          if (r.ok) {
                                                              win.showToast(qsTr("Tag #%1 is now %2")
                                                                  .arg(tagRow.modelData.name)
                                                                  .arg(swatch.modelData.name))
                                                              win.colorTag = "" }
                                                          else win.showToast(r.error) } }
                                                  Accessible.role: Accessible.RadioButton
                                                  Accessible.focusable: true
                                                  Accessible.name: qsTr("Colour %1")
                                                      .arg(swatch.modelData.name)
                                                  Accessible.checked:
                                                      tagRow.modelData.colorName
                                                      === swatch.modelData.name
                                                  Accessible.onPressAction:
                                                      swatchArea.clicked(null) } }
                                          Rectangle { id: noColourSwatch
                                              width: 16; height: 16
                                              radius: 8; color: "transparent"
                                              border.width: noColourSwatch.activeFocus
                                                            ? 2
                                                            : tagRow.modelData.colorName ? 1 : 2
                                              border.color: noColourSwatch.activeFocus
                                                            ? Theme.focusRing
                                                            : tagRow.modelData.colorName
                                                            ? Theme.hairline : Theme.text
                                              activeFocusOnTab: true
                                              Keys.onSpacePressed: noColourArea.clicked(null)
                                              Keys.onReturnPressed: noColourArea.clicked(null)
                                              Keys.onEnterPressed: noColourArea.clicked(null)
                                              GlassIcon { anchors.centerIn: parent
                                                     name: "x"
                                                     width: 10; height: 10
                                                     color: Theme.muted }
                                              MouseArea { id: noColourArea
                                                  anchors.fill: parent
                                                  anchors.margins: -4
                                                  hoverEnabled: true
                                                  onClicked: {
                                                      var r = Notes.setTagColor(
                                                          tagRow.modelData.name, "none")
                                                      if (r.ok) {
                                                          win.showToast(qsTr("Colour cleared for #%1")
                                                              .arg(tagRow.modelData.name))
                                                          win.colorTag = "" }
                                                      else win.showToast(r.error) } }
                                              Accessible.role: Accessible.RadioButton
                                              Accessible.focusable: true
                                              Accessible.name: qsTr("No colour")
                                              Accessible.checked:
                                                  !tagRow.modelData.colorName
                                              Accessible.onPressAction:
                                                  noColourArea.clicked(null) } } } } }
                            Row { width: parent.width; spacing: 6
                                  visible: win.renamingTag.length > 0
                                Field { id: tagField
                                        width: parent.width - 42; icon: "tag"
                                        placeholder: qsTr("Rename tag")
                                        onAccepted: tagSave.clicked() }
                                GlassGroup {
                                    GlassIconButton { id: tagSave
                                        icon: "check"
                                        label: qsTr("Save tag")
                                        onClicked: {
                                            if (tagField.text.trim().length === 0) return
                                            var r = Notes.renameTag(
                                                win.renamingTag, tagField.text)
                                            if (r.ok) {
                                                if (win.folder === "tag:" + win.renamingTag)
                                                    win.folder = "tag:" + r.tag
                                                win.showToast(qsTr("Tag renamed to #%1 on %2 note%3")
                                                    .arg(r.tag).arg(r.count)
                                                    .arg(r.count === 1 ? "" : "s"))
                                                win.renamingTag = ""
                                                tagField.text = "" }
                                            else win.showToast(r.error) } } } } }
                        SideRow { label: qsTr("Recently Deleted")
                                      icon: "trash"
                                      selected: win.folder === "Recently Deleted"
                                      badge: { var t = win.rev
                                               return Notes.folderCount("Recently Deleted") }
                                      onClicked: win.folder = "Recently Deleted" }
                        Row { width: parent.width; spacing: 6
                            Field { id: folderField
                                    width: parent.width - 42; icon: "folder"
                                    placeholder: win.renamingFolder.length > 0
                                                 ? qsTr("Rename folder")
                                                 : qsTr("New folder")
                                    onAccepted: folderAdd.clicked() }
                            GlassGroup {
                                GlassIconButton { id: folderAdd
                                    icon: win.renamingFolder.length > 0
                                          ? "check" : "plus"
                                    label: win.renamingFolder.length > 0
                                           ? qsTr("Save folder")
                                           : qsTr("Add folder")
                                    onClicked: {
                                        if (win.renamingFolder.length === 0) {
                                            win.newFolder(); return }
                                        if (folderField.text.trim().length === 0) {
                                            win.focusFolderField(); return }
                                        if (win.renamingFolder.length > 0) {
                                            if (Notes.renameFolder(win.renamingFolder,
                                                                   folderField.text)) {
                                                if (win.folder === win.renamingFolder)
                                                    win.folder = folderField.text.trim()
                                                if (Notes.syncConfigured)
                                                    win.showToast(qsTr("Folder renamed — its notes stay in it, and the rename syncs to your other devices"))
                                                win.renamingFolder = ""
                                                folderField.text = "" }
                                        } else if (Notes.createFolder(folderField.text)) {
                                            win.folder = folderField.text.trim()
                                            folderField.text = "" } } } } }
                        Text { textFormat: Text.PlainText; visible: Notes.error.length > 0
                               Accessible.role: Accessible.AlertMessage
                               Accessible.name: Notes.error
                               text: Notes.error; color: Theme.dangerText
                               font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               width: parent.width; wrapMode: Text.Wrap }
                    } } }
        }

        // Note list
        Item {
            width: 302; height: parent.height
            Column { anchors.fill: parent
                     anchors.leftMargin: Theme.margin
                     anchors.rightMargin: 12
                     anchors.topMargin: Theme.toolbarHeight + 14; anchors.bottomMargin: 12
                     spacing: 10
                Row { width: parent.width; spacing: 8
                    visible: win.folder === "Recently Deleted"
                             && win.listFor(win.rev).length > 0
                    Text { textFormat: Text.PlainText; width: parent.width - 44
                           text: qsTr("Recently Deleted")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout
                           anchors.verticalCenter: parent.verticalCenter }
                    GlassGroup {
                        visible: win.folder === "Recently Deleted"
                                 && win.listFor(win.rev).length > 0
                        anchors.verticalCenter: parent.verticalCenter
                        GlassIconButton { icon: "trash"
                            label: qsTr("Empty Recently Deleted")
                            onClicked: emptyTrashDialog.open() } } }
                Flickable { width: parent.width
                            height: parent.height - 76; clip: true
                            contentHeight: listCol.implicitHeight
                            boundsBehavior: Flickable.DragAndOvershootBounds
                            flickDeceleration: 2200
                            maximumFlickVelocity: 4200
                    Flow { id: listCol; width: parent.width
                           spacing: win.viewMode === "gallery" ? 10 : 2
                        Item { width: parent.width
                               height: Math.max(320, win.height - 230)
                            visible: win.listFor(win.rev).length === 0
                            // Same disc+title+detail grammar as
                            // the editor empty state (was a lone
                            // muted text pair in this column).
                            EmptyState { anchors.centerIn: parent
                                width: 240
                                icon: win.query.trim().length > 0
                                      ? "search"
                                      : win.folder === "Recently Deleted"
                                      ? "trash"
                                      : win.folder === "Pinned" ? "star"
                                      : win.tagName().length > 0 ? "tag"
                                      : win.smartId().length > 0
                                      ? "filter" : "note"
                                title: win.query.trim().length > 0
                                       ? qsTr("No matches")
                                       : win.folder === "Recently Deleted"
                                         ? qsTr("Nothing deleted")
                                         : win.folder === "Pinned"
                                           ? qsTr("No pinned notes")
                                           : win.tagName().length > 0
                                             ? qsTr("No notes tagged #%1").arg(win.tagName())
                                             : win.smartId().length > 0
                                               ? qsTr("No matching notes")
                                               : qsTr("No Notes")
                                detail: win.query.trim().length > 0
                                        ? qsTr("Nothing matches “%1”.").arg(win.query)
                                        : win.folder === "Pinned"
                                          ? qsTr("Pin a note and it stays at the top here.")
                                          : win.tagName().length > 0
                                          ? qsTr("Compose here and the new note carries this tag, or add it under an existing note's title.")
                                          : win.smartId().length > 0
                                            ? qsTr("No note matches %1 yet. Notes appear here on their own as they start to match.")
                                                  .arg(Notes.describeSmartFolder(win.smartId()))
                                            : win.folder === "Recently Deleted"
                                              ? qsTr("Deleted notes wait here until restored or erased.")
                                              : qsTr("Compose a note and it appears here.") } }
                        Repeater { model: win.listFor(win.rev)
                            Column { id: cardWrap; required property var modelData
                                required property int index
                                width: win.viewMode === "gallery"
                                       ? (listCol.width - 10) / 2 : listCol.width
                                spacing: 6
                                Text { textFormat: Text.PlainText; width: parent.width
                                    visible: win.viewMode === "list"
                                        && (cardWrap.index === 0
                                            || win.dateBucket(cardWrap.modelData.updated)
                                               !== win.dateBucket(
                                                   win.listFor(win.rev)[cardWrap.index - 1].updated))
                                    text: win.dateBucket(cardWrap.modelData.updated)
                                    color: Theme.text; font.family: Theme.font
                                    font.pixelSize: Theme.fontSize
                                    font.weight: Font.DemiBold
                                    topPadding: cardWrap.index === 0 ? 2 : 10
                                    bottomPadding: 2 }
                                Rectangle { id: card
                                property var modelData: cardWrap.modelData
                                width: parent.width
                                radius: Theme.radiusMedia
                                height: win.viewMode === "gallery" ? 150
                                        : cardCol.implicitHeight + 20
                                clip: true
                                border.color: card.activeFocus ? Theme.focusRing
                                              : win.viewMode === "gallery"
                                              ? Theme.hairline : "transparent"
                                border.width: card.activeFocus ? 1 : 1
                                activeFocusOnTab: true
                                onActiveFocusChanged: if (activeFocus) {
                                    win.listFocused = true
                                    win.revealFocus(card) }
                                property string noteId: card.modelData.id
                                Drag.active: cardArea.drag.active
                                Drag.hotSpot.x: width / 2
                                Drag.hotSpot.y: height / 2
                                Keys.onSpacePressed: win.openNote(card.modelData)
                                Keys.onReturnPressed: { win.openNote(card.modelData)
                                    if (!win.selectedShut()) noteBody.forceActiveFocus() }
                                Keys.onEnterPressed: { win.openNote(card.modelData)
                                    if (!win.selectedShut()) noteBody.forceActiveFocus() }
                                Keys.onDownPressed: win.moveSelection(1)
                                Keys.onUpPressed: win.moveSelection(-1)
                                // No Keys.onHome/End/PageUp/PageDownPressed in
                                // QtQuick: any one fails the whole component
                                // load. Generic dispatch (shell-degraded fix).
                                Keys.onPressed: event => {
                                    if (event.key === Qt.Key_Home) { win.moveSelection(-1000000); event.accepted = true }
                                    else if (event.key === Qt.Key_End) { win.moveSelection(1000000); event.accepted = true }
                                    else if (event.key === Qt.Key_PageDown) { win.moveSelection(10); event.accepted = true }
                                    else if (event.key === Qt.Key_PageUp) { win.moveSelection(-10); event.accepted = true }
                                }
                                Keys.onDeletePressed: win.deleteSelected()
                                readonly property bool isSel:
                                    win.selectedId === card.modelData.id
                                readonly property bool isHot:
                                    card.isSel && win.listFocused
                                color: cardArea.pressed
                                       ? Theme.sidebarSelectionHover
                                       : card.isHot
                                       ? win.notesSelection
                                       : card.isSel ? Theme.sidebarSelection
                                       : (cardArea.containsMouse ? Theme.hover
                                          : "transparent")
                                GlassTooltip { text: card.modelData.title
                                    shown: cardArea.containsMouse }
                                Accessible.role: Accessible.ListItem
                                Accessible.focusable: true
                                Accessible.selected: card.isSel
                                Accessible.description: win.cardSummary(card.modelData)
                                Accessible.name: card.modelData.title.length > 0
                                    ? card.modelData.title : qsTr("Untitled")
                                Accessible.onPressAction:
                                    win.openNote(card.modelData)
                                Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
                                Column { id: cardCol
                                    anchors.left: parent.left; anchors.leftMargin: 12
                                    anchors.right: parent.right; anchors.rightMargin: 12
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: Theme.space4
                                    Row { width: parent.width; spacing: 6
                                        GlassIcon { visible: card.modelData.pinned
                                               name: "star"; color: Theme.accentText
                                               width: 12; height: 12
                                               anchors.verticalCenter: parent.verticalCenter }
                                        GlassIcon { visible: card.modelData.locked === true
                                               name: "lock"
                                               color: card.modelData.sessionUnlocked
                                                      ? Theme.muted : Theme.accentText
                                               width: 12; height: 12
                                               anchors.verticalCenter: parent.verticalCenter }
                                        // batch891: PlainText everywhere in Notes -- synced
                                        // title/folder/preview are untrusted (folder
                                        // sync); AutoText fetched <img> URLs on open.
                                        Text { textFormat: Text.PlainText; text: card.modelData.title.length > 0
                                                     ? card.modelData.title
                                                     : qsTr("Untitled")
                                               color: card.isHot && !Theme.dark ? "#1c1c20"
                                                      : Theme.text
                                               font.family: Theme.font
                                               font.pixelSize: Theme.fontSize
                                               font.weight: Font.DemiBold
                                               elide: Text.ElideRight
                                               width: parent.width
                                                   - (card.modelData.pinned ? 18 : 0)
                                                   - (card.modelData.locked === true
                                                      ? 18 : 0) } }
                                    Text { textFormat: Text.PlainText; text: win.dateLabel(card.modelData.updated)
                                               + (card.modelData.locked === true
                                                  && card.modelData.sessionUnlocked !== true
                                                  ? "   " + qsTr("Locked")
                                                  : card.modelData.preview.length > 0
                                                    ? "   " + card.modelData.preview : "")
                                           color: card.isHot && !Theme.dark
                                                  ? Qt.rgba(0.11,0.11,0.13,0.72)
                                                  : Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: Theme.callout
                                           wrapMode: Text.Wrap
                                           maximumLineCount: 2; elide: Text.ElideRight
                                           width: parent.width
                                           lineHeight: Theme.lineHeightBody }
                                    Text { textFormat: Text.PlainText; visible: win.folder === "All Notes"
                                                  || win.folder === "Pinned"
                                                  || win.tagName().length > 0
                                                  || win.query.trim().length > 0
                                           text: card.modelData.folder
                                           color: Theme.muted; font.family: Theme.font
                                           width: parent.width
                                           elide: Text.ElideRight
                                           font.pixelSize: Theme.caption
                                           font.weight: Font.DemiBold }
                                    Text { visible: (card.modelData.tags || []).length > 0
                                           textFormat: Text.PlainText
                                           text: { var t = win.rev
                                               return (card.modelData.tags || [])
                                               .map(function(tag) {
                                                   // Tag colour is a dot
                                                   // elsewhere; as text a
                                                   // yellow tag vanished
                                                   // on the light body.
                                                   // Base colour is
                                                   // accentText.
                                                   return "#" + tag })
                                               .join("  ") }
                                           color: Theme.accentText; font.family: Theme.font
                                           width: parent.width
                                           elide: Text.ElideRight
                                           font.pixelSize: Theme.caption
                                           font.weight: Font.DemiBold } }
                                Rectangle { visible: win.viewMode === "list"
                                    anchors.bottom: parent.bottom
                                    anchors.left: parent.left; anchors.leftMargin: 12
                                    anchors.right: parent.right
                                    height: 1; color: Theme.separator }
                                MouseArea { id: cardArea; anchors.fill: parent
                                            hoverEnabled: true
                                            acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                                            drag.target: card
                                            drag.axis: Drag.XAndYAxis
                                            onClicked: mouse => {
                                                win.listFocused = true
                                                win.openNote(card.modelData)
                                                if (mouse.button === Qt.RightButton)
                                                    win.menuOpen = "note"
                                                else if (mouse.button === Qt.MiddleButton
                                                         && !win.selectedShut())
                                                    noteBody.forceActiveFocus() }
                                            onDoubleClicked: {
                                                win.openNote(card.modelData)
                                                if (!win.selectedShut())
                                                    noteBody.forceActiveFocus() }
                                            onReleased: card.Drag.drop() } }
                            } }
                    } }
            }
            Rectangle { anchors.right: parent.right; width: 1
                        height: parent.height; color: Theme.separator }
        }

        // Editor
        Item {
            id: editorPane
            width: parent.width - (win.sidebarOpen ? Theme.sidebarWidth + 16 : 0) - 302
            Behavior on width { NumberAnimation { duration: Theme.springMs
                                                  easing.type: Easing.OutCubic } }
            height: parent.height
            // Same empty-state grammar as the list column and
            // the other apps (icon disc + title + detail), not a
            // lone muted line floating in the editor pane.
            MouseArea { id: emptyArea; anchors.fill: parent
                visible: win.selectedId.length === 0
                hoverEnabled: true
                cursorShape: Qt.PointingHandCursor
                onClicked: win.newNote() }
            GlassTooltip { text: qsTr("New Note")
                shown: emptyArea.containsMouse
                       && win.selectedId.length === 0 }
            EmptyState { anchors.centerIn: parent
                width: Math.min(340, editorPane.width - 40)
                visible: win.selectedId.length === 0
                icon: "note"
                title: win.listFor(win.rev).length > 0
                      ? qsTr("No note selected") : qsTr("No notes")
                detail: win.listFor(win.rev).length > 0
                      ? qsTr("Pick a note from the list, or just start typing to create a new one.")
                      : qsTr("Just start typing, or press Ctrl+N, to create your first note.") }
            GlassButton { anchors.horizontalCenter: editorPane.horizontalCenter
                anchors.top: parent.verticalCenter; anchors.topMargin: 96
                visible: win.selectedId.length === 0
                label: qsTr("New Note"); primary: true
                onClicked: win.newNote() }
            // Locked-and-shut editor: title + lock only, no body anywhere.
            Column { anchors.centerIn: parent; spacing: 12
                     visible: win.selectedId.length > 0 && win.selectedShut()
                Rectangle { anchors.horizontalCenter: parent.horizontalCenter
                    width: 72; height: 72; radius: 36; color: Theme.capsule
                    border.color: Theme.hairline; border.width: 1
                    GlassIcon { anchors.centerIn: parent; name: "lock"
                                width: 30; height: 30; color: Theme.accentText } }
                Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter
                    width: Math.min(implicitWidth, editorPane.width - 80)
                    elide: Text.ElideRight
                    text: win.selectedNote(win.rev).title || qsTr("Untitled")
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.title3; font.weight: Font.DemiBold }
                Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter
                    text: qsTr("This note is locked.")
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: Theme.fontSize }
                GlassButton { anchors.horizontalCenter: parent.horizontalCenter
                    label: qsTr("Unlock Note"); primary: true
                    onClicked: win.openPassword("unlock") }
                TagChips { anchors.horizontalCenter: parent.horizontalCenter
                           width: Math.min(420, editorPane.width - 80) } }
            Column { anchors.fill: parent; anchors.margins: Theme.margin
                     anchors.topMargin: Theme.toolbarHeight + 14; spacing: 12
                     visible: win.selectedId.length > 0 && !win.selectedShut()
                // writing column
                Flickable { id: editScroll; width: parent.width
                            height: parent.height - 24; clip: true
                            contentHeight: writeCol.implicitHeight + 30
                            boundsBehavior: Flickable.DragAndOvershootBounds
                            flickDeceleration: 2200
                            maximumFlickVelocity: 4200
                    Column { id: writeCol; spacing: 8
                             width: Math.min(680, editScroll.width - 8)
                             anchors.horizontalCenter: parent.horizontalCenter
                        TextInput { id: noteTitle; width: parent.width
                            Accessible.role: Accessible.EditableText
                            Accessible.name: qsTr("Note title")
                            onActiveFocusChanged: if (activeFocus) win.listFocused = false
                            color: Theme.text; font.family: Theme.font
                            font.pixelSize: Theme.largeTitle
                            font.weight: Font.DemiBold; clip: true
                            selectionColor: Theme.selection
                            selectedTextColor: Theme.text
                            onTextChanged: win.queueSave()
                            Keys.onReturnPressed: noteBody.forceActiveFocus()
                            Keys.onEnterPressed: noteBody.forceActiveFocus() // keypad
                            Text { textFormat: Text.PlainText; visible: noteTitle.text.length === 0
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: qsTr("Title"); color: Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.largeTitle
                                   font.weight: Font.DemiBold } }
                        // Wrap, never elide: at minimum width the
                        // elided tail was the save status itself.
                        Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               Accessible.role: Accessible.AlertMessage
                               Accessible.name: win.saveStatus
                               text: qsTr("Edited %1").arg(win.dateLabel(win.selectedNote(win.rev).updated))
                                     + (win.saveStatus.length > 0
                                        ? "  ·  " + win.saveStatus : "") }
                        TagChips { width: parent.width }
                        Rectangle { width: parent.width; height: 1
                                    color: Theme.separator }
                        Flow { width: parent.width; spacing: 6
                            visible: (win.selectedNote(win.rev).attachments || []).length > 0
                            Repeater { model: win.selectedNote(win.rev).attachments || []
                                Rectangle { id: chip; required property var modelData
                                    height: 28; radius: 14
                                    color: chipArea.pressed ? Theme.selection
                                         : chipArea.containsMouse
                                           ? Theme.capsuleHover : Theme.hover
                                    border.width: chip.activeFocus ? 1 : 0
                                    border.color: Theme.focusRing
                                    activeFocusOnTab: true
                                    Keys.onSpacePressed: chip.open()
                                    Keys.onReturnPressed: chip.open()
                                    Keys.onEnterPressed: chip.open()
                                    function open() {
                                        var r = Notes.openAttachment(
                                            chip.modelData.path)
                                        if (!r.ok) win.showToast(
                                            r.error || qsTr(
                                                "That attachment did not open.")) }
                                    Accessible.role: Accessible.Button
                                    Accessible.focusable: true
                                    Accessible.name: qsTr("Open attachment %1")
                                        .arg(chip.modelData.name)
                                    Accessible.onPressAction: chip.open()
                                    Behavior on color { ColorAnimation {
                                        duration: Theme.fadeMs } }
                                    width: Math.min(chipText.implicitWidth + 44,
                                                    writeCol.width)
                                    Text { textFormat: Text.PlainText; id: chipText; anchors.left: parent.left
                                           anchors.leftMargin: 12
                                           anchors.verticalCenter: parent.verticalCenter
                                           text: chip.modelData.name; color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.callout
                                           width: Math.min(implicitWidth,
                                                       writeCol.width - 44)
                                           elide: Text.ElideRight }
                                    MouseArea { id: chipArea; anchors.fill: parent
                                        hoverEnabled: true
                                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                                        onClicked: mouse => {
                                            if (mouse.button === Qt.RightButton)
                                                chipX.remove()
                                            else chip.open() } }
                                    GlassIcon { id: chipX
                                           anchors.right: parent.right
                                           anchors.rightMargin: 10
                                           anchors.verticalCenter: parent.verticalCenter
                                           name: "x"; width: 12; height: 12
                                           color: chipX.activeFocus
                                                  ? Theme.accentText : Theme.muted
                                           activeFocusOnTab: true
                                           Keys.onSpacePressed: chipX.remove()
                                           Keys.onReturnPressed: chipX.remove()
                                           Keys.onEnterPressed: chipX.remove()
                                           function remove() {
                                               Notes.removeAttachment(
                                                   win.selectedId,
                                                   chip.modelData.id) }
                                           MouseArea { anchors.fill: parent
                                               anchors.margins: -6
                                               hoverEnabled: true
                                               onClicked: chipX.remove() }
                                           Accessible.role: Accessible.Button
                                           Accessible.focusable: true
                                           Accessible.name: qsTr("Remove attachment %1")
                                               .arg(chip.modelData.name)
                                           Accessible.onPressAction:
                                               chipX.remove() } } } }
                        Item { width: parent.width
                               height: Math.max(noteBody.implicitHeight, 320)
                            TextEdit { id: noteBody; anchors.fill: parent
                                Accessible.role: Accessible.EditableText
                                Accessible.name: qsTr("Note body")
                                onActiveFocusChanged: if (activeFocus) win.listFocused = false
                                color: Theme.text; font.family: Theme.font
                                font.pixelSize: 14
                                textFormat: TextEdit.RichText
                                Component.onCompleted:
                                    Notes.applyLineHeight(textDocument, 1.4)
                                cursorDelegate: Rectangle {
                                    width: 2; color: win.notesAccent
                                    visible: noteBody.activeFocus }
                                wrapMode: TextEdit.Wrap
                                selectByMouse: true
                                selectionColor: win.notesSelection
                                selectedTextColor: Theme.text
                                onTextChanged: {
                                    Notes.applyLineHeight(textDocument, 1.4)
                                    win.queueSave() }
                                onCursorRectangleChanged: {
                                    var y = cursorRectangle.y
                                    if (y < editScroll.contentY)
                                        editScroll.contentY = Math.max(0, y - 40)
                                    else if (y + 30 > editScroll.contentY
                                             + editScroll.height)
                                        editScroll.contentY = y - editScroll.height + 80 } }
                            Text { textFormat: Text.PlainText; visible: Notes.plainText(noteBody.text).trim().length === 0
                                   anchors.top: parent.top; anchors.left: parent.left
                                   text: qsTr("Start writing…")
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: 14; lineHeight: 1.4 } }
                    } }
            }
        }
    }

    GlassDialog { id: folderDialog; destructive: true
        title: qsTr("Delete folder “%1”?").arg(win.pendingFolderDelete)
        message: qsTr("Its notes move to the Notes folder. No note is deleted. If folder sync is on, the deletion syncs to your other devices and its notes there move to Notes too.")
        confirmLabel: qsTr("Delete folder"); cancelLabel: qsTr("Cancel")
        onConfirmed: {
            if (win.folder === win.pendingFolderDelete) win.folder = "All Notes"
            Notes.removeFolder(win.pendingFolderDelete) } }
    GlassDialog { id: tagDialog; destructive: true
        title: qsTr("Delete tag #%1?").arg(win.pendingTagDelete)
        message: qsTr("The tag is removed from every note that has it. No note is deleted.")
        confirmLabel: qsTr("Delete tag"); cancelLabel: qsTr("Cancel")
        onConfirmed: {
            if (win.folder === "tag:" + win.pendingTagDelete)
                win.folder = "All Notes"
            var r = Notes.deleteTag(win.pendingTagDelete)
            win.showToast(r.ok
                ? qsTr("Tag #%1 removed from %2 note%3")
                      .arg(win.pendingTagDelete).arg(r.count)
                      .arg(r.count === 1 ? "" : "s")
                : r.error) } }
    GlassDialog { id: smartDialog; destructive: true
        title: qsTr("Delete smart folder “%1”?")
                   .arg(win.pendingSmartDeleteName)
        message: qsTr("Only the saved search is deleted. No note is deleted, and notes it matched stay where they are. If folder sync is on, the deletion syncs to your other devices.")
        confirmLabel: qsTr("Delete smart folder"); cancelLabel: qsTr("Cancel")
        onConfirmed: {
            if (win.folder === "smart:" + win.pendingSmartDelete)
                win.folder = "All Notes"
            var r = Notes.deleteSmartFolder(win.pendingSmartDelete)
            win.showToast(r.ok ? qsTr("Smart folder deleted") : r.error) } }
    GlassDialog { id: purgeDialog; destructive: true
        title: qsTr("Delete this note forever?")
        message: qsTr("This cannot be undone.")
        confirmLabel: qsTr("Delete forever"); cancelLabel: qsTr("Cancel")
        onConfirmed: { Notes.purgeNote(win.selectedId)
                       win.selectAfterRemoval() } }
    GlassDialog { id: emptyTrashDialog; destructive: true
        title: qsTr("Empty Recently Deleted?")
        message: qsTr("Every note in Recently Deleted is erased forever.")
        confirmLabel: qsTr("Empty"); cancelLabel: qsTr("Cancel")
        onConfirmed: { Notes.emptyTrash(); win.selectAfterRemoval() } }

    // Smart-folder editor: name + rules. Every rule left unset is
    // "any"; the backend refuses a folder with no rules at all.
    GlassSheet { id: smartSheet; sheetWidth: 480; sheetHeight: 640
        title: win.editingSmartId.length > 0
               ? qsTr("Edit Smart Folder") : qsTr("New Smart Folder")
        // Sheet height clamps to the window (640 > 580 minimum):
        // without a Flickable the Create/Cancel row is clipped
        // off the bottom at minimum height.
        Flickable { anchors.fill: parent; clip: true
                    contentHeight: sfCol.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
        Column { id: sfCol; width: parent.width; spacing: 12
            Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   lineHeight: Theme.lineHeightBody
                   text: qsTr("Notes matching every rule below appear here automatically. Deleted notes never do, and a locked note matches on its title and tags until it is unlocked.") }
            Field { id: sfNameField; width: parent.width; icon: "folder"
                    placeholder: qsTr("Smart folder name")
                    onAccepted: sfQueryField.forceFocus() }
            Field { id: sfQueryField; width: parent.width; icon: "search"
                    placeholder: qsTr("Contains text (optional)")
                    onAccepted: sfTagField.forceFocus() }
            Field { id: sfTagField; width: parent.width; icon: "tag"
                    placeholder: qsTr("Tag, e.g. #work (optional)")
                    onAccepted: win.saveSmartEditor() }
            Column { width: parent.width; spacing: 6
                SectionLabel { text: qsTr("Folder") }
                Flow { width: parent.width; spacing: 6
                    ChoiceChip { label: qsTr("Every folder")
                                 chosen: win.sfFolder.length === 0
                                 onPicked: win.sfFolder = "" }
                    Repeater { model: Notes.folders
                        ChoiceChip { required property string modelData
                                     label: modelData
                                     chosen: win.sfFolder === modelData
                                     onPicked: win.sfFolder = modelData } } } }
            Column { width: parent.width; spacing: 6
                SectionLabel { text: qsTr("Edited") }
                Flow { width: parent.width; spacing: 6
                    Repeater { model: [
                            { label: qsTr("Any time"), days: 0 },
                            { label: qsTr("Today"), days: 1 },
                            { label: qsTr("Last 7 days"), days: 7 },
                            { label: qsTr("Last 30 days"), days: 30 },
                            { label: qsTr("Last 90 days"), days: 90 },
                            { label: qsTr("Last year"), days: 365 } ]
                        ChoiceChip { required property var modelData
                                     label: modelData.label
                                     chosen: win.sfDays === modelData.days
                                     onPicked: win.sfDays = modelData.days } } } }
            Column { width: parent.width; spacing: 6
                SectionLabel { text: qsTr("Tag colour") }
                Flow { width: parent.width; spacing: 6
                    ChoiceChip { label: qsTr("Any colour")
                                 chosen: win.sfTagColor.length === 0
                                 onPicked: win.sfTagColor = "" }
                    ChoiceChip { label: qsTr("Coloured tag")
                                 chosen: win.sfTagColor === "any"
                                 onPicked: win.sfTagColor = "any" }
                    Repeater { model: Notes.tagPalette
                        ChoiceChip { required property var modelData
                                     label: modelData.name
                                     chosen: win.sfTagColor === modelData.name
                                     onPicked: win.sfTagColor = modelData.name } } }
                Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.callout
                       text: qsTr("Matches notes carrying a tag of that colour. Colour a tag from the sidebar Tags section.") } }
            Row { width: parent.width
                Text { textFormat: Text.PlainText; width: parent.width - 54; height: 26
                       verticalAlignment: Text.AlignVCenter
                       elide: Text.ElideRight
                       text: qsTr("Pinned notes only"); color: Theme.text
                       font.family: Theme.font
                       font.pixelSize: Theme.fontSize }
                GlassToggle { on: win.sfPinned
                              label: qsTr("Pinned notes only")
                              onToggled: value => win.sfPinned = value } }
            Row { width: parent.width
                Text { textFormat: Text.PlainText; width: parent.width - 54; height: 26
                       verticalAlignment: Text.AlignVCenter
                       elide: Text.ElideRight
                       text: qsTr("With attachments"); color: Theme.text
                       font.family: Theme.font
                       font.pixelSize: Theme.fontSize }
                GlassToggle { on: win.sfAttachments
                              label: qsTr("With attachments")
                              onToggled: value => win.sfAttachments = value } }
            Text { textFormat: Text.PlainText; visible: win.sfError.length > 0; width: parent.width
                   wrapMode: Text.Wrap; text: win.sfError
                   color: Theme.dangerText; font.family: Theme.font
                   font.pixelSize: Theme.callout }
            Row { anchors.right: parent.right; spacing: 10
                GlassButton { label: qsTr("Cancel")
                              onClicked: smartSheet.close() }
                GlassButton { primary: true
                              label: win.editingSmartId.length > 0
                                     ? qsTr("Save") : qsTr("Create")
                              onClicked: win.saveSmartEditor() } } } } }

    // Password sheet: set / unlock / remove / change. The backend call
    // (PBKDF2, ~0.25 s) is deferred one tick so the busy label paints.
    GlassSheet { id: passwordSheet; sheetWidth: 440
        sheetHeight: win.pwMode === "change" ? 380 : 320
        title: win.pwMode === "set" ? qsTr("Lock Note")
             : win.pwMode === "unlock" ? qsTr("Unlock Note")
             : win.pwMode === "remove" ? qsTr("Remove Lock")
             : qsTr("Change Password")
        onShownChanged: if (shown)
            (win.pwMode === "change" ? pwCurrentField : pwField).forceFocus()
        onCancelled: { pwTimer.stop(); win.pwBusy = false }
        Column { width: parent.width; spacing: 12
            Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   lineHeight: Theme.lineHeightBody
                   text: win.pwMode === "set"
                       ? qsTr("The note body and its attachments are encrypted with this password (AES-256). The title stays visible. If you forget the password, the note cannot be recovered — there is no reset.")
                       : win.pwMode === "unlock"
                       ? qsTr("Enter the password for “%1”. It stays unlocked until you lock it or quit Notes.")
                             .arg(win.selectedNote(win.rev).title || qsTr("Untitled"))
                       : win.pwMode === "remove"
                       ? qsTr("Enter the password to remove the lock. The note and its attachments become readable on this device again.")
                       : qsTr("Enter the current password, then a new one. The note is re-encrypted with the new password.") }
            Field { id: pwCurrentField; width: parent.width; secret: true
                    icon: "lock"; visible: win.pwMode === "change"
                    placeholder: qsTr("Current password")
                    onAccepted: pwField.forceFocus() }
            Field { id: pwField; width: parent.width; secret: true
                    icon: "lock"
                    placeholder: win.pwMode === "change"
                                 ? qsTr("New password (at least 6 characters)")
                                 : win.pwMode === "set"
                                   ? qsTr("Password (at least 6 characters)")
                                   : qsTr("Password")
                    onAccepted: (win.pwMode === "set" || win.pwMode === "change")
                                ? pwConfirmField.forceFocus()
                                : win.submitPassword() }
            Field { id: pwConfirmField; width: parent.width; secret: true
                    icon: "lock"
                    visible: win.pwMode === "set" || win.pwMode === "change"
                    placeholder: qsTr("Verify password")
                    onAccepted: win.submitPassword() }
            Text { textFormat: Text.PlainText; visible: win.pwError.length > 0; width: parent.width
                   wrapMode: Text.Wrap; text: win.pwError
                   color: Theme.dangerText; font.family: Theme.font
                   font.pixelSize: Theme.callout }
            Row { anchors.right: parent.right; spacing: 10
                GlassButton { label: qsTr("Cancel"); enabled: !win.pwBusy
                              onClicked: passwordSheet.cancel() }
                GlassButton { primary: true; enabled: !win.pwBusy
                    label: win.pwBusy ? qsTr("Working…")
                         : win.pwMode === "set" ? qsTr("Lock Note")
                         : win.pwMode === "unlock" ? qsTr("Unlock")
                         : win.pwMode === "remove" ? qsTr("Remove Lock")
                         : qsTr("Change Password")
                    onClicked: win.submitPassword() } } } }
    function submitPassword() {
        if (win.pwBusy || win.selectedId.length === 0) return
        if ((win.pwMode === "set" || win.pwMode === "change")) {
            if (pwField.text.length < 6) {
                win.pwError = qsTr("Use a password of at least 6 characters.")
                return }
            if (pwField.text !== pwConfirmField.text) {
                win.pwError = qsTr("The passwords do not match."); return } }
        if (win.pwMode === "set") win.flushSave()
        win.pwError = ""; win.pwBusy = true
        pwTimer.restart() }
    Timer { id: pwTimer; interval: 40
        onTriggered: {
            var id = win.selectedId, r
            if (win.pwMode === "set") r = Notes.lockNote(id, pwField.text)
            else if (win.pwMode === "unlock") r = Notes.unlockNote(id, pwField.text)
            else if (win.pwMode === "remove") r = Notes.removeLock(id, pwField.text)
            else r = Notes.changeLockPassword(id, pwCurrentField.text, pwField.text)
            win.pwBusy = false
            if (!r.ok) { win.pwError = r.error; pwField.forceFocus(); return }
            passwordSheet.close()
            pwField.text = ""; pwConfirmField.text = ""; pwCurrentField.text = ""
            if (win.pwMode === "unlock" || win.pwMode === "remove")
                win.openNote(Notes.noteById(id)) // load decrypted body
            win.showToast(r.warning ? r.warning
                : win.pwMode === "set" ? qsTr("Note locked — tap the lock to hide it")
                : win.pwMode === "unlock" ? qsTr("Note unlocked")
                : win.pwMode === "remove" ? qsTr("Lock removed")
                : qsTr("Password changed")) } }

    // Transient status pill (export/copy/lock confirmations).
    Rectangle { anchors.fill: toastPill; anchors.margins: -2
                anchors.topMargin: 4; anchors.bottomMargin: -6
                radius: toastPill.radius + 2; color: Theme.shadowSoft
                z: 299; visible: toastPill.visible
                opacity: toastPill.opacity
                         * (Theme.reduceTransparency ? 0 : 0.55) }
    Rectangle { id: toastPill; z: 300
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: win.toast.length > 0 ? 28 : 12
        width: Math.min(toastText.implicitWidth + 36, parent.width - 80)
        // Wrap instead of eliding: long sync/error toasts lost
        // their tail (the part that says what happened).
        height: Math.max(36, toastText.implicitHeight + 18)
        radius: Math.min(18, height / 2)
        color: Theme.panelColor
        Accessible.role: Accessible.AlertMessage // Accessible.Alert is QAccessible::Event, not a Role (sets MenuBar)
        Accessible.name: win.toast
        border.color: Theme.hairline; border.width: 1
        opacity: win.toast.length > 0 ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        Behavior on anchors.bottomMargin {
            NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.springMs
                              easing.type: Easing.OutCubic } }
        Text { textFormat: Text.PlainText; id: toastText; anchors.centerIn: parent
               width: parent.width - 36; horizontalAlignment: Text.AlignHCenter
               wrapMode: Text.Wrap; text: win.toast
               color: Theme.text; font.family: Theme.font
               font.pixelSize: Theme.fontSize } }
    Timer { id: toastTimer; interval: 3200; onTriggered: win.toast = "" }
}
