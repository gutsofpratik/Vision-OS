pragma ComponentBehavior: Bound
import QtQuick
import QtQml
import QtQuick.Window
import GlassUI
import GlassTextEditor
// Text Editor — floating documents sidebar, quiet editor with generous
// margins, floating format capsule. Tabs with unsaved dots, outline,
// recents, find & replace, word count, syntax tint. UTF-8 plain text.
GlassWindow {
    id: win
    width: 980; height: 660; minimumWidth: 720; minimumHeight: 480
    visible: true; title: qsTr("Text Editor")
    property bool closeArmed: false
    // closeGuard (not an onClosing override) so GlassWindow keeps
    // its animated-close interception: return false to veto.
    closeGuard: function() {
        win.stash()
        var dirty = false
        for (var i = 0; i < win.docs.length; i++)
            if (win.docs[i].dirty) dirty = true
        if (dirty && !win.closeArmed) {
            win.closeArmed = true
            if (win.current >= 0)
                win.setStatus(win.current,
                    qsTr("unsaved changes — close again to discard"))
            return false
        }
        return true
    }
    color: "transparent"
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
        win.sidebarOpen = Doc.setting("sidebar", "1") === "1"
        win.wrap = Doc.setting("wrap", "1") === "1"
        win.mono = Doc.setting("mono", "0") === "1"
        win.fontSize = Math.max(11, Math.min(20,
            parseInt(Doc.setting("fontSize", "15")) || 15))
        win.newTab(win.untitledPath(), "")
        win.refreshSidebar()
        // Open a file passed on the command line (desktop Exec %f).
        var args = Qt.application.arguments
        for (var i = 1; i < args.length; i++) {
            if (args[i] === "--find") win.findOpen = true
            else if (args[i] === "--prefs") prefsSheet.open()
            else win.openPath(args[i])
        }
    }
    // docs: [{path, text, dirty, status}]
    property var docs: []
    property int current: -1
    property int pendingClose: -1
    property bool findOpen: false
    property bool matchCase: false
    property string findStatus: ""
    property bool sidebarOpen: true
    property bool wrap: true
    property bool mono: false
    property int fontSize: 15
    property string language: qsTr("plain text")
    property bool syncing: false // programmatic editor loads aren't edits
    property var recentsList: []
    property var folderList: []
    readonly property var doc: (current >= 0 && current < docs.length) ? docs[current] : null
    function baseName(p) { var parts = String(p).split("/")
                            return parts[parts.length - 1] || qsTr("untitled") }
    function untitledPath() {
        if (win.docs.length === 0) return Doc.defaultPath()
        return "~/Documents/untitled-" + (win.docs.length + 1) + ".txt" }
    function newTab(path, text) {
        win.docs = win.docs.concat([{ path: path, text: text, dirty: false,
                                       status: qsTr("new document") }])
        win.current = win.docs.length - 1; win.syncEditor() }
    function syncEditor() {
        if (!win.doc) return
        pathField.text = win.doc.path
        if (editor.text !== win.doc.text) {
            win.syncing = true; editor.text = win.doc.text; win.syncing = false }
        Qt.callLater(function() {
            if (win.doc) win.language = Doc.attachHighlighter(
                editor.textDocument, win.doc.path, Theme.dark) })
        win.refreshSidebar() }
    function stash() {
        if (!win.doc) return
        var copy = win.docs.slice()
        copy[win.current] = Object.assign({}, copy[win.current],
                                          { text: editor.text, path: pathField.text })
        win.docs = copy }
    function switchTo(idx) {
        if (idx === win.current || idx < 0 || idx >= win.docs.length) return
        win.stash(); win.current = idx; win.pendingClose = -1; win.syncEditor()
        if (!Theme.reduceMotion) editorFade.restart() }
    function openPath(path) { // sidebar/recents: switch if already open
        for (var i = 0; i < win.docs.length; i++)
            if (win.docs[i].path === path) { win.switchTo(i); return }
        win.stash()
        var r = Doc.loadFile(path)
        if (r.ok) { win.newTab(r.path, r.text); Doc.noteRecent(r.path)
                    win.setStatus(win.current, qsTr("opened")) }
        else {
            // No empty tab for a failed open: Save on it would
            // overwrite the very file that could not be read.
            if (win.current >= 0)
                win.setStatus(win.current, qsTr("could not open: %1").arg(r.error)) }
        win.refreshSidebar() }
    function setStatus(idx, status) {
        var copy = win.docs.slice()
        copy[idx] = Object.assign({}, copy[idx], { status: status })
        win.docs = copy }
    function openCurrent() {
        if (!win.doc) return
        var r = Doc.loadFile(pathField.text)
        var copy = win.docs.slice()
        copy[win.current] = Object.assign({}, copy[win.current])
        if (r.ok) { copy[win.current].text = r.text; copy[win.current].path = r.path
                    copy[win.current].dirty = false; copy[win.current].status = qsTr("opened")
                    win.syncing = true; editor.text = r.text; win.syncing = false
                    Doc.noteRecent(r.path) }
        else copy[win.current].status = qsTr("could not open: %1").arg(r.error)
        win.docs = copy; win.syncEditor() }
    function saveCurrent() {
        if (!win.doc) return
        var r = Doc.saveFile(pathField.text, editor.text)
        var copy = win.docs.slice()
        copy[win.current] = Object.assign({}, copy[win.current],
                                          { path: pathField.text, text: editor.text })
        if (r.ok) { copy[win.current].dirty = false; copy[win.current].status = qsTr("saved")
                    Doc.noteRecent(pathField.text) }
        else copy[win.current].status = qsTr("could not save: %1").arg(r.error)
        win.docs = copy; win.syncEditor() }
    function closeTab(idx) {
        if (idx < 0 || idx >= win.docs.length) return
        if (idx === win.current) win.stash()
        if (win.docs[idx].dirty && win.pendingClose !== idx) {
            win.pendingClose = idx
            win.setStatus(idx, qsTr("unsaved changes — close again to discard"))
            return }
        var rest = win.docs.slice(); rest.splice(idx, 1); win.docs = rest
        win.pendingClose = -1
        win.current = Math.min(win.current, win.docs.length - 1)
        if (win.docs.length === 0) win.newTab(win.untitledPath(), "")
        else win.syncEditor() }
    function refreshSidebar() {
        win.recentsList = Doc.recents()
        win.folderList = win.doc ? Doc.folderFiles(win.doc.path) : [] }
    function outline() {
        var items = [], lines = editor.text.split("\n"), pos = 0
        for (var i = 0; i < lines.length; i++) {
            var line = lines[i], m = line.match(/^\s{0,3}(#{1,6})\s+(.+)$/)
            if (m) items.push({ level: m[1].length, title: m[2].trim(), pos: pos })
            else if (i + 1 < lines.length && /^(=+|-+)\s*$/.test(lines[i + 1])
                     && line.trim().length > 0 && line.trim().length < 80)
                items.push({ level: lines[i + 1][0] === "=" ? 1 : 2,
