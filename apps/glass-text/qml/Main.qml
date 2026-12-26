import QtQuick
import QtQml
import QtQuick.Window
import QtQuick.Dialogs
import GlassUI
import GlassTextEditor
// Text Editor — mac TextEdit grammar: traffic + sidebar toggle,
// undo/redo left, title, open/save + new/tools trailing; integrated
// frosted documents sidebar, clean Untitled page (no ruler, no path
// pill), tabs only when several documents are open, tools capsule on
// demand. Outline, recents, find & replace, syntax tint. UTF-8 text.
GlassWindow {
    id: win
    sidebarPaneWidth: sidebarItem.width
    width: 980; height: 660; minimumWidth: 720; minimumHeight: 480
    visible: true; title: qsTr("Text Editor")
    property bool closeArmed: false
    // Warn-again arms (batch969 F1-F3): each names the exact
    // discard/replace the user was warned about and expires on
    // any edit, save or path change -- a stale arm must never
    // discard text the warning never covered.
    property string pendingOpenPath: ""
    property string saveArmPath: ""
    function disarmClose() {
        win.closeArmed = false; win.pendingClose = -1
        win.pendingOpenPath = ""; win.saveArmPath = "" }
    // Sheets are modal and fields own their keys (macOS): while
    // either holds focus, document shortcuts stay out of the way
    // (Ctrl+F / Escape / Ctrl+, excepted at their definitions).
    readonly property bool sheetOpen: printSheet.shown
        || prefsSheet.shown || statsSheet.shown
        || spellSheet.shown || diffSheet.shown
        || extractSheet.shown || openDialog.visible
        || saveDialog.visible || pdfDialog.visible
    readonly property bool fieldFocused: findField.activeFocus
        || replaceField.activeFocus || pathField.activeFocus
        || gotoField.activeFocus
    readonly property bool docShortcutsEnabled:
        !win.sheetOpen && !win.fieldFocused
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
        // Clean quit, or the user confirmed discarding: either
        // way the recovery snapshot must not resurrect these
        // documents on the next launch.
        Doc.clearRecovery()
        win.saveSession()
        return true
    }
    color: "transparent"
    // Edit-menu Undo/Redo (menu bar) act on the per-tab snapshot
    // history (backend), with real availability published to the
    // shell. The native QTextDocument stack cannot be used: one
    // editor surface serves every tab and assigning text on a tab
    // switch clears it, which used to lose undo across switches.
    // Undo/Redo are top-toolbar buttons (below); without this
    // GlassWindow injects its floating bottom-right
    // back/undo/redo capsule over the page (Pratik Dec 23:
    // buttons belong at the top, not the bottom).
    glassControls: false
    canUndo: (win.historyRev, win.doc
              ? Doc.historyCanUndo(win.doc.id) : false)
    canRedo: (win.historyRev, win.doc
              ? Doc.historyCanRedo(win.doc.id) : false)
    onUndoRequested: win.undoEdit()
    onRedoRequested: win.redoEdit()
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        win.sidebarOpen = Doc.setting("sidebar", "0") === "1"
        win.wrap = Doc.setting("wrap", "1") === "1"
        win.mono = Doc.setting("mono", "0") === "1"
        win.fontSize = Math.max(11, Math.min(20,
            parseInt(Doc.setting("fontSize", "13")) || 13))
        win.tabWidth = [2, 4, 8].indexOf(
            parseInt(Doc.setting("tabWidth", "4"))) >= 0
            ? parseInt(Doc.setting("tabWidth", "4")) : 4
        win.recoverUnsaved = Doc.setting("recoverUnsaved", "1") === "1"
        win.restoreSession = Doc.setting("restoreSession", "1") === "1"
        win.ignoredCount = Doc.ignoredSpellCount()
        win.autosaveSec = [0, 30, 60, 300].indexOf(
            parseInt(Doc.setting("autosaveSec", "0"))) >= 0
            ? parseInt(Doc.setting("autosaveSec", "0")) : 0
        // Unsaved-changes recovery: tabs that were dirty when
        // the app last stopped come back, marked recovered,
        // instead of a blank untitled document.
        var recovered = win.recoverUnsaved ? Doc.readRecovery() : []
        if (recovered.length > 0) {
            for (var r = 0; r < recovered.length; r++)
                win.newTab(recovered[r].path, recovered[r].text,
                           recovered[r].format || qsTr("UTF-8 · LF"),
                           recovered[r].savedText,
                           qsTr("recovered unsaved changes"),
                           { savedFormat: recovered[r].savedFormat
                                 || recovered[r].format
                                 || qsTr("UTF-8 · LF"),
                             formatDirty: !!recovered[r].savedFormat
                                 && recovered[r].format
                                     !== recovered[r].savedFormat })
            win.current = 0; win.syncEditor()
        } else if (!win.restoreSessionTabs())
            win.newTab(win.untitledPath(), "")
        win.refreshSidebar()
        // Open a file passed on the command line (desktop Exec %f).
        var args = Qt.application.arguments
        var wantEditorFocus = true
        for (var i = 1; i < args.length; i++) {
            if (args[i] === "--find") win.findOpen = true
            else if (args[i] === "--open") {
                wantEditorFocus = false; win.openDialogFor() }
            else if (args[i] === "--save-as") {
                wantEditorFocus = false; win.saveAsDialogFor() }
            else if (args[i] === "--goto") win.openGoTo()
            else if (args[i] === "--prefs") {
                wantEditorFocus = false; prefsSheet.open() }
            // Unknown --flags are launcher/QA switches, never
            // documents: opening one as a path only produced a
            // spurious "could not open" on an otherwise fine launch.
            else if (args[i].indexOf("-") !== 0) win.openPath(args[i])
        }
        // Typing must work the moment the window opens: caret in
        // the document, no click first (unless a dialog/sheet/
        // find bar was explicitly requested above).
        if (wantEditorFocus && !win.findOpen && !win.gotoOpen)
            Qt.callLater(function() { editor.forceActiveFocus() })
    }
    // Returning to the window with nothing focused (click on
    // chrome, Alt-Tab back) must not leave typing dead.
    onActiveChanged: if (win.active
                            && (!win.activeFocusItem
                                || win.activeFocusItem
                                   === win.contentItem)
                            && !win.findOpen && !win.gotoOpen)
                         editor.forceActiveFocus()
    // docs: [{path, text, savedText, dirty, status, format}]
    // savedText is the last loaded/saved content; dirty is always
    // "editor differs from savedText", so undoing back to the saved
    // text clears the unsaved dot instead of leaving it stuck on.
    property var docs: []
    property int current: -1
    property int pendingClose: -1
    property bool findOpen: false
    property bool gotoOpen: false
    property string gotoStatus: ""
    property bool matchCase: false
    property bool useRegex: false
    property bool wholeWord: false
    property bool findInSelection: false
    property bool findAllTabs: false
    property bool previewOpen: false
    property bool restoreSession: true
    property int autosaveSec: 0
    property var spellData: null
    property var spellSel: null // word picked in the spell sheet
    property var spellSuggestions: []
    property string spellChoice: ""
    property string spellSuggestError: ""
    property int ignoredCount: 0
    property var extractData: []
    property var readabilityData: null
    property var indentData: null
    property var diffData: null
    property string diffMode: "disk" // or "clipboard"
    property var insightsData: null
    property var hashData: null
    property var topWords: []
    property string sessionJson: ""
    property int findScopeStart: 0
    property int findScopeEnd: -1
    property int tabWidth: 4
    property bool recoverUnsaved: true
    property var closedStack: [] // reopen-closed-tab (Ctrl+Shift+T)
    property var statsData: null
    property var selStatsData: null
    property string findStatus: ""
    property bool sidebarOpen: false
    // Clean face (mac TextEdit plain-text grammar): the tools
    // capsule is on demand, never floating over the page by
    // default. No fake rich-text formatting is shown.
    property bool toolsOpen: false
    property bool wrap: true
    property bool mono: false
    property int fontSize: 13
    property string language: qsTr("plain text")
    property bool syncing: false // programmatic editor loads aren't edits
    property int nextDocId: 1
    property int historyRev: 0 // bumps so canUndo/canRedo re-read
    property string currentPath: "" // real path of current doc; "" = untitled, no file yet
    property string lastText: "" // text before the current edit
    property int lastCursor: 0
    property var recentsList: []
    property var outlineList: []
    Timer { id: outlineTimer; interval: 350
            onTriggered: win.outlineList = win.outline() }
    Timer { id: recoveryTimer; interval: 2500
            onTriggered: win.snapshotRecovery() }
    // Session snapshot (open paths + cursors) kept current so a
    // crash or quit restores the same tabs; writes only on change.
    Timer { interval: 4000; repeat: true; running: win.restoreSession
            onTriggered: win.saveSession() }
    Timer { id: autosaveTimer; repeat: true
            running: win.autosaveSec > 0
            interval: Math.max(1, win.autosaveSec) * 1000
            onTriggered: win.autosave() }
    property var folderList: []
    readonly property var doc: (current >= 0 && current < docs.length) ? docs[current] : null
    function baseName(p) { var parts = String(p).split("/")
                            return parts[parts.length - 1] || qsTr("untitled") }
    function untitledPath() {
        if (win.docs.length === 0) return Doc.defaultPath()
        // First unused untitled-N (same candidate loop as
        // duplicateTab): length+1 collided after a middle tab
        // closed, giving two tabs one path.
        var n = 2
        while (true) {
            var candidate = "~/Documents/untitled-" + n + ".txt"
            var taken = false
            for (var i = 0; i < win.docs.length; i++)
                if (Doc.samePath(win.docs[i].path, candidate))
                    taken = true
            if (!taken) return candidate
            n++ } }
    function newTab(path, text, format, savedText, status, extra) {
        var saved = savedText !== undefined ? savedText : text
        var fmt = format || qsTr("UTF-8 · LF")
        extra = extra || {}
        win.docs = win.docs.concat([{ id: win.nextDocId++,
                                       path: path, text: text,
                                       savedText: saved,
                                       dirty: text !== saved
                                           || extra.formatDirty === true,
                                       formatDirty:
                                           extra.formatDirty === true,
                                       status: status
                                           || qsTr("New document"),
                                       format: fmt,
                                       savedFormat: extra.savedFormat
                                           || fmt,
                                       cursor: extra.cursor || 0,
                                       bookmarks: extra.bookmarks
                                           || [] }])
        win.current = win.docs.length - 1; win.syncEditor() }
    function syncEditor() {
        if (!win.doc) return
        // Untitled documents have no file yet: never show the
        // invented ~/Documents/untitled-N.txt as if it existed.
        win.currentPath = win.isUntitled(win.doc.path) ? "" : win.doc.path
        if (editor.text !== win.doc.text) {
            win.syncing = true; editor.text = win.doc.text; win.syncing = false }
        Qt.callLater(function() {
            if (win.doc) win.language = Doc.attachHighlighter(
                editor.textDocument, win.doc.path, Theme.dark) })
        if (win.doc.cursor !== undefined
                && editor.cursorPosition !== win.doc.cursor)
            editor.cursorPosition = Math.min(win.doc.cursor,
                                             editor.text.length)
        win.lastText = win.doc.text
        win.lastCursor = editor.cursorPosition
        Doc.historyBreakGroup(win.doc.id)
        win.historyRev++
        win.outlineList = win.outline()
        win.refreshSidebar()
        // Every caller is a document operation (open, tab
        // switch, new, save, close): land keyboard focus in
        // the text so typing continues without a click.
        // Find/Go-to keep their field focus.
        if (!win.findOpen && !win.gotoOpen)
            editor.forceActiveFocus() }
    function stash() {
        if (!win.doc) return
        // No churn when nothing changed: the session timer and
        // all-tabs counting stash often, and reassigning docs
        // would rebuild every tab/sidebar delegate each time.
        if (win.doc.text === editor.text) {
            win.doc.cursor = editor.cursorPosition
            return }
        // Never adopt the typed path here: merely typing a path
        // must not re-identify the document, or the session
        // timer / autosave would write this text over that
        // file unconfirmed. doc.path changes only on a
        // confirmed Open/Save.
        var copy = win.docs.slice()
        copy[win.current] = Object.assign({}, copy[win.current],
                                          { text: editor.text,
                                            cursor: editor.cursorPosition })
        win.docs = copy }
    function switchTo(idx) {
        if (idx === win.current || idx < 0 || idx >= win.docs.length) return
        win.stash(); win.current = idx; win.disarmClose(); win.syncEditor()
        if (!Theme.reduceMotion) {
            editor.opacity = 0.3; editorFade.restart()
        } }
    function openPath(path) { // sidebar/recents/dialog: switch if already open
        for (var i = 0; i < win.docs.length; i++)
            // samePath, not string equality: "~/a.txt", "/home/u/a.txt"
            // and a symlink to it are one file, one tab.
            if (Doc.samePath(win.docs[i].path, path)) {
                win.switchTo(i); return }
        win.stash()
        var r = Doc.loadFile(path)
        if (r.ok) { win.newTab(r.path, r.text, r.format); Doc.noteRecent(r.path)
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
        // Typed-path Open replaces this tab: never discard
        // unsaved work (and its undo history) silently -- warn
        // once for this exact path, Return again to discard.
        if ((editor.text !== win.doc.savedText
                || win.doc.formatDirty)
                && win.pendingOpenPath !== pathField.text) {
            win.pendingOpenPath = pathField.text
            win.setStatus(win.current, qsTr(
                "unsaved changes — open again to discard and open %1")
                .arg(win.baseName(pathField.text)))
            return }
        win.pendingOpenPath = ""
        var r = Doc.loadFile(pathField.text)
        var copy = win.docs.slice()
        copy[win.current] = Object.assign({}, copy[win.current])
        if (r.ok) { copy[win.current].text = r.text; copy[win.current].path = r.path
                    copy[win.current].format = r.format
                    copy[win.current].savedFormat = r.format
                    copy[win.current].formatDirty = false
                    copy[win.current].savedText = r.text
                    copy[win.current].dirty = false; copy[win.current].status = qsTr("opened")
                    win.syncing = true; editor.text = r.text; win.syncing = false
                    Doc.historyReset(copy[win.current].id)
                    Doc.noteRecent(r.path) }
        else copy[win.current].status = qsTr("could not open: %1").arg(r.error)
        win.docs = copy; win.disarmClose(); win.syncEditor() }
    function saveCurrent() {
        if (!win.doc) return
        if (pathField.text.length === 0) { win.saveAsDialogFor(); return }
        // Same guards as the Save-As dialog route: never write
        // over a file another tab is editing, and replacing an
        // existing different file takes a second, warned Save.
        for (var i = 0; i < win.docs.length; i++)
            if (i !== win.current
                    && Doc.samePath(win.docs[i].path, pathField.text)) {
                win.setStatus(win.current, qsTr(
                    "%1 is open in another tab — not overwriting it")
                    .arg(win.baseName(pathField.text)))
                return }
        if (!Doc.samePath(win.doc.path, pathField.text)
                && Doc.fileExists(pathField.text)
                && win.saveArmPath !== pathField.text) {
            win.saveArmPath = pathField.text
            win.setStatus(win.current, qsTr(
                "%1 already exists — save again to replace it")
                .arg(win.baseName(pathField.text)))
            return }
        // A converted encoding/line-ending was registered for
        // the path at conversion time; if the path field has
        // since changed (Save As), register it for the new
        // path too or the conversion would silently not apply.
        if (win.doc.formatDirty) {
            var parts = String(win.doc.format).split(" · ")
            if (parts.length === 2)
                Doc.setFileFormat(win.currentPath, parts[0], parts[1])
        }
        var r = Doc.saveFile(win.currentPath, editor.text)
        var copy = win.docs.slice()
        copy[win.current] = Object.assign({}, copy[win.current],
                                          { path: win.currentPath, text: editor.text })
        if (r.ok) { copy[win.current].savedText = editor.text
                    copy[win.current].dirty = false
                    copy[win.current].formatDirty = false
                    copy[win.current].format = r.format
                    copy[win.current].savedFormat = r.format
                    copy[win.current].status = r.throughLink
                        ? qsTr("saved through link") : qsTr("saved")
                    Doc.noteRecent(win.currentPath) }
        else copy[win.current].status = qsTr("could not save: %1").arg(r.error)
        win.docs = copy; if (r.ok) win.disarmClose()
        win.syncEditor(); win.snapshotRecovery() }
    // Open / Save As: platform file dialog (portal chooser where
    // the session provides one), seeded from the current tab.
    // The typed path field still works (Enter opens it).
    function openDialogFor() {
        var seed = Doc.dialogSeed(win.doc ? win.doc.path : "")
        if (seed.folderUrl) openDialog.currentFolder = seed.folderUrl
        openDialog.open() }
    function saveAsDialogFor() {
        if (!win.doc) return
        win.stash()
        var seed = Doc.dialogSeed(win.doc.path)
        if (seed.folderUrl) saveDialog.currentFolder = seed.folderUrl
        if (seed.fileUrl) saveDialog.currentFile = seed.fileUrl
        saveDialog.open() }
    function openUrls(urls) {
        for (var i = 0; i < urls.length; i++) {
            var path = Doc.localPathFromUrl(String(urls[i]))
            if (path) win.openPath(path)
            else if (win.current >= 0)
                win.setStatus(win.current,
                    qsTr("could not open: not a local file")) } }
    function saveAsUrl(url) {
        var path = Doc.localPathFromUrl(String(url))
        if (!path) {
            if (win.current >= 0)
                win.setStatus(win.current,
                    qsTr("could not save: not a local file"))
            return }
        // Never Save-As over a file another tab is editing: that
        // tab's next save would silently clobber this one back.
        for (var i = 0; i < win.docs.length; i++)
            if (i !== win.current && Doc.samePath(win.docs[i].path, path)) {
                win.setStatus(win.current, qsTr(
                    "%1 is open in another tab — not overwriting it")
                    .arg(win.baseName(path)))
                return }
        win.currentPath = path
        // The dialog already confirmed replacing this file.
        win.saveArmPath = path
        win.saveCurrent() }
    function closeTab(idx) {
        if (idx < 0 || idx >= win.docs.length) return
        if (idx === win.current) win.stash()
        if (win.docs[idx].dirty && win.pendingClose !== idx) {
            win.pendingClose = idx
            win.setStatus(idx, qsTr("unsaved changes — close again to discard"))
            return }
        Doc.historyForget(win.docs[idx].id)
        // Reopen Closed Tab (Ctrl+Shift+T) restores text,
        // saved text and format, dirty state included.
        win.closedStack = win.closedStack.concat([{
            path: win.docs[idx].path, text: win.docs[idx].text,
            savedText: win.docs[idx].savedText,
            format: win.docs[idx].format,
            savedFormat: win.docs[idx].savedFormat,
            formatDirty: win.docs[idx].formatDirty,
            cursor: win.docs[idx].cursor,
            bookmarks: win.docs[idx].bookmarks }]).slice(-10)
        var rest = win.docs.slice(); rest.splice(idx, 1); win.docs = rest
        win.pendingClose = -1
        win.current = Math.min(win.current, win.docs.length - 1)
        if (win.docs.length === 0) win.newTab(win.untitledPath(), "")
        else win.syncEditor()
        win.snapshotRecovery() }
    function reopenClosedTab() {
        if (win.closedStack.length === 0) {
            if (win.current >= 0)
                win.setStatus(win.current,
                              qsTr("no closed tab to reopen"))
            return }
        var stack = win.closedStack.slice()
        var entry = stack.pop(); win.closedStack = stack
        win.stash()
        win.newTab(entry.path, entry.text, entry.format,
                   entry.savedText, qsTr("reopened closed tab"),
                   { savedFormat: entry.savedFormat,
                     formatDirty: entry.formatDirty,
                     cursor: entry.cursor,
                     bookmarks: entry.bookmarks }) }
    // Snapshot every dirty tab for unsaved-changes recovery.
    // Debounced through recoveryTimer on edits; called
    // directly after save/close/convert. An all-clean list
    // clears the snapshot in the backend.
    function snapshotRecovery() {
        if (!win.recoverUnsaved) { Doc.clearRecovery(); return }
        win.stash()
        var dirty = []
        for (var i = 0; i < win.docs.length; i++)
            if (win.docs[i].dirty || win.docs[i].formatDirty)
                dirty.push({ path: win.docs[i].path,
                             text: win.docs[i].text,
                             savedText: win.docs[i].savedText,
                             format: win.docs[i].format,
                             savedFormat: win.docs[i].savedFormat })
        Doc.writeRecovery(dirty) }
    function refreshSidebar() {
        win.recentsList = Doc.recents()
        win.folderList = win.doc ? Doc.folderFiles(win.doc.path) : [] }
    function outline() {
        // Backend symbol outline (src/depth.h): markdown
        // headings outside fenced code, plus function/class
        // definitions across the languages the tint knows.
        return Doc.outlineItems(editor.text) }
    function findScope() {
        return win.findInSelection
            ? [win.findScopeStart, win.findScopeEnd] : [0, -1] }
    function matchCount() {
        if (!findField.text) return 0
        var scope = win.findScope()
        return Doc.countMatchesEx(editor.textDocument, findField.text,
                                  win.matchCase, win.useRegex,
                                  win.wholeWord, scope[0], scope[1]) }
    function refreshFindStatus() {
        if (!findField.text) { win.findStatus = ""; return }
        var err = Doc.findError(findField.text, win.useRegex)
        if (err) { win.findStatus = qsTr("bad pattern: %1").arg(err)
                   return }
        if (win.findAllTabs) {
            var all = win.countAllTabs()
            win.findStatus = all.count === 0 ? qsTr("Not found")
                : qsTr("%1 in %2 tabs").arg(all.count).arg(all.tabs)
            return }
        var scope = win.findScope()
        // Replace preview: with replacement text present, show
        // what the first match becomes ($1 etc. expanded for
        // regex) before anything is replaced.
        if (replaceField.text) {
            var pv = Doc.replacePreview(editor.textDocument,
                findField.text, replaceField.text, win.matchCase,
                win.useRegex, win.wholeWord, scope[0], scope[1])
            win.findStatus = pv.count === 0 ? qsTr("Not found")
                : qsTr("%1 matches → %2").arg(pv.count).arg(pv.sample)
            return }
        var n = win.matchCount()
        win.findStatus = n === 0 ? qsTr("Not found")
            : win.findInSelection
                ? qsTr("%1 in selection").arg(n)
                : qsTr("%1 matches").arg(n) }
    function findNext(backwards) {
        var needle = findField.text
        if (!needle) { win.findStatus = qsTr("Type something to find"); return }
        var err = Doc.findError(needle, win.useRegex)
        if (err) { win.findStatus = qsTr("bad pattern: %1").arg(err)
                   return }
        // Same backend search as the count, preview and
        // Replace All, so the highlighted match is always one
        // of the counted matches, scope included.
        var scope = win.findScope()
        var hit = Doc.findMatchRangeEx(editor.textDocument, needle,
                               backwards ? editor.selectionStart
                                         : editor.cursorPosition,
                               backwards, win.matchCase, win.useRegex,
                               win.wholeWord, scope[0], scope[1])
        if (hit.start < 0) { win.findStatus = qsTr("Not found"); return }
        editor.selectAndShow(hit.start, hit.start + hit.length)
        win.refreshFindStatus() }
    function replaceOne() {
        if (!findField.text) return
        var err = Doc.findError(findField.text, win.useRegex)
        if (err) { win.findStatus = qsTr("bad pattern: %1").arg(err)
                   return }
        // Replace inside the current selection only when it
        // holds exactly one match; otherwise just find next,
        // the classic find-bar behaviour.
        var inSel = editor.selectionEnd > editor.selectionStart
            ? Doc.countMatchesEx(editor.textDocument, findField.text,
                                 win.matchCase, win.useRegex,
                                 win.wholeWord,
                                 editor.selectionStart,
                                 editor.selectionEnd)
            : 0
        if (inSel !== 1) { win.findNext(false); return }
        var at = editor.selectionStart
        Doc.historyRecord(win.doc.id, editor.text,
                          editor.cursorPosition, true)
        var r = Doc.replaceAllEx(editor.textDocument, findField.text,
                                 replaceField.text, win.matchCase,
                                 win.useRegex, win.wholeWord,
                                 editor.selectionStart,
                                 editor.selectionEnd)
        if (!r.ok) { win.findStatus = qsTr("could not replace: %1").arg(r.error); return }
        editor.selectAndShow(at, at)
        win.findNext(false) }
    function replaceAll() {
        if (win.findAllTabs) { win.replaceAllTabs(); return }
        if (!findField.text) { win.findStatus = qsTr("Type something to find"); return }
        var err = Doc.findError(findField.text, win.useRegex)
        if (err) { win.findStatus = qsTr("bad pattern: %1").arg(err)
                   return }
        // One forced snapshot + one backend edit block: the whole
        // Replace All is a single Undo step (Edit menu / Ctrl+Z).
        Doc.historyRecord(win.doc.id, editor.text,
                          editor.cursorPosition, true)
        var scope = win.findScope()
        var r = Doc.replaceAllEx(editor.textDocument, findField.text,
                               replaceField.text, win.matchCase,
                               win.useRegex, win.wholeWord,
                               scope[0], scope[1])
        if (!r.ok) { win.findStatus = qsTr("could not replace: %1").arg(r.error); return }
        // The scope offsets are stale after replacing inside
        // it; drop Find in Selection rather than search the
        // wrong range next time.
        if (win.findInSelection) win.findInSelection = false
        win.findStatus = r.count === 0 ? qsTr("Not found")
            : r.count === 1 ? qsTr("replaced 1 occurrence — undo to revert")
            : qsTr("replaced %1 occurrences — undo to revert").arg(r.count) }
    function refreshDirty() {
        // Any edit/undo expires warn-again arms (F1).
        win.disarmClose()
        // Highlighter/format passes can emit textChanged without an
        // edit, and undo can return to the saved text: dirty is
        // recomputed against savedText, never latched on.
        if (!win.doc) return
        var dirty = editor.text !== win.doc.savedText
            || win.doc.formatDirty === true
        if (dirty === win.doc.dirty) return
        var copy = win.docs.slice()
        copy[win.current] = Object.assign({}, copy[win.current],
                                          { dirty: dirty })
        win.docs = copy }
    function applyHistory(r) {
        if (!r.ok) return
        win.syncing = true; editor.text = r.text; win.syncing = false
        editor.cursorPosition = Math.min(r.cursor, editor.text.length)
        win.lastText = editor.text
        win.lastCursor = editor.cursorPosition
        win.historyRev++
        win.refreshDirty(); outlineTimer.restart()
        editor.forceActiveFocus() }
    function undoEdit() {
        if (win.doc) win.applyHistory(Doc.historyUndo(
            win.doc.id, editor.text, editor.cursorPosition)) }
    function redoEdit() {
        if (win.doc) win.applyHistory(Doc.historyRedo(
            win.doc.id, editor.text, editor.cursorPosition)) }
    function openGoTo() {
        win.gotoOpen = true
        var before = editor.text.substring(0, editor.cursorPosition)
        gotoField.text = String(before.split("\n").length)
        win.gotoStatus = qsTr("of %1 lines — 12:5 for a column, +5 / -2 to move")
            .arg(editor.text.split("\n").length)
        gotoField.forceActiveFocus(); gotoField.selectAll() }
    function goToLine() {
        var r = Doc.goToLineTarget(editor.text, gotoField.text,
                                   editor.cursorPosition)
        if (!r.ok) { win.gotoStatus = r.error; return }
        win.gotoOpen = false
        // No column given: select the whole line so the landing
        // spot is unmissable; with a column, place the cursor.
        if (r.hasColumn) editor.selectAndShow(r.offset, r.offset)
        else editor.selectAndShow(r.lineStart, r.lineEnd)
        if (win.current >= 0)
            win.setStatus(win.current, r.clamped
                ? qsTr("line %1 of %2 (clamped)").arg(r.line).arg(r.totalLines)
                : qsTr("line %1 of %2").arg(r.line).arg(r.totalLines)) }
    function sortLines(descending) {
        if (!win.doc) return
        // Pure backend ordering (src/linesort.h): a selection
        // expands to whole lines, no selection sorts the
        // document. Applied via replaceRange under one forced
        // snapshot, so the whole sort is a single Undo step;
        // already-sorted records nothing (no phantom undo).
        var r = Doc.sortLines(editor.text, editor.selectionStart,
                              editor.selectionEnd, descending)
        var order = descending ? qsTr("Z–A") : qsTr("A–Z")
        if (!r.changed) {
            editor.selectAndShow(r.selectionStart, r.selectionEnd)
            win.setStatus(win.current, r.lineCount < 2
                ? qsTr("nothing to sort — one line")
                : qsTr("already sorted %1").arg(order))
            return }
        Doc.historyRecord(win.doc.id, editor.text,
                          editor.cursorPosition, true)
        var applied = Doc.replaceRange(editor.textDocument, r.rangeStart,
                                       r.rangeEnd, r.replacement)
        if (!applied.ok) {
            win.setStatus(win.current,
                qsTr("could not sort: %1").arg(applied.error))
            return }
        editor.selectAndShow(r.selectionStart, r.selectionEnd)
        win.setStatus(win.current,
            qsTr("sorted %1 lines %2 — undo to revert")
                .arg(r.lineCount).arg(order)) }
    function moveLines(op) {
        if (!win.doc) return
        // Pure backend block math (src/linemove.h): selection
        // expands to whole lines, cursor-only keeps its column,
        // the block stays selected so Alt+Down can repeat.
        // Applied via replaceRange under one forced snapshot —
        // one Undo step; at the document edge nothing is
        // recorded (no phantom undo) and the status says so.
        var r = Doc.moveLines(editor.text, editor.selectionStart,
                              editor.selectionEnd, op)
        if (!r.changed) {
            win.setStatus(win.current, op === "up"
                ? qsTr("already at the top")
                : qsTr("already at the bottom"))
            return }
        Doc.historyRecord(win.doc.id, editor.text,
                          editor.cursorPosition, true)
        var applied = Doc.replaceRange(editor.textDocument, r.rangeStart,
                                       r.rangeEnd, r.replacement)
        if (!applied.ok) {
            win.setStatus(win.current,
                qsTr("could not move lines: %1").arg(applied.error))
            return }
        editor.selectAndShow(r.selectionStart, r.selectionEnd)
        var what = op === "duplicate-up" || op === "duplicate-down"
            ? qsTr("duplicated") : qsTr("moved")
        win.setStatus(win.current, r.lineCount === 1
            ? qsTr("%1 1 line — undo to revert").arg(what)
            : qsTr("%1 %2 lines — undo to revert")
                  .arg(what).arg(r.lineCount)) }
    function applyTransform(op, doneLabel, unchangedLabel, width) {
        if (!win.doc) return
        // Pure backend transform (src/transform.h), applied
        // via replaceRange under one forced snapshot: one
        // Undo reverts it; unchanged records no phantom undo.
        var r = Doc.transformText(editor.text, editor.selectionStart,
                                  editor.selectionEnd, op,
                                  width || win.tabWidth)
        if (!r.changed) {
            win.setStatus(win.current, unchangedLabel)
            return }
        Doc.historyRecord(win.doc.id, editor.text,
                          editor.cursorPosition, true)
        var applied = Doc.replaceRange(editor.textDocument,
                                       r.rangeStart, r.rangeEnd,
                                       r.replacement)
        if (!applied.ok) {
            win.setStatus(win.current,
                qsTr("could not transform: %1").arg(applied.error))
            return }
        editor.selectAndShow(r.selectionStart, r.selectionEnd)
        win.setStatus(win.current,
            qsTr("%1 — undo to revert").arg(doneLabel)) }
    function duplicateSelection() {
        if (!win.doc) return
        var r = Doc.duplicateSelection(editor.text,
                                       editor.selectionStart,
                                       editor.selectionEnd)
        if (!r.changed) {
            win.setStatus(win.current,
                          qsTr("nothing to duplicate — select text first"))
            return }
        Doc.historyRecord(win.doc.id, editor.text,
                          editor.cursorPosition, true)
        var applied = Doc.replaceRange(editor.textDocument,
                                       r.rangeStart, r.rangeEnd,
                                       r.replacement)
        if (!applied.ok) {
            win.setStatus(win.current,
                qsTr("could not duplicate: %1").arg(applied.error))
            return }
        editor.selectAndShow(r.selectionStart, r.selectionEnd)
        win.setStatus(win.current,
                      qsTr("duplicated selection — undo to revert")) }
    function selectLine() {
        var r = Doc.selectLineRange(editor.text, editor.cursorPosition)
        editor.selectAndShow(r.start, r.end) }
    function insertDateTime() {
        if (!win.doc) return
        var stamp = Qt.formatDateTime(new Date(),
                                      "yyyy-MM-dd HH:mm")
        Doc.historyRecord(win.doc.id, editor.text,
                          editor.cursorPosition, true)
        var at = editor.selectionStart
        var r = Doc.replaceRange(editor.textDocument, at,
                                 editor.selectionEnd, stamp)
        if (!r.ok) {
            win.setStatus(win.current,
                qsTr("could not insert: %1").arg(r.error))
            return }
        editor.selectAndShow(at + stamp.length, at + stamp.length)
        win.setStatus(win.current,
                      qsTr("inserted %1 — undo to revert").arg(stamp)) }
    function convertFormat(encoding, lineEnding) {
        if (!win.doc) return
        var parts = String(win.doc.format).split(" · ")
        var enc = encoding || parts[0]
        var eol = lineEnding || parts[1]
        if (enc === parts[0] && eol === parts[1]) {
            win.setStatus(win.current,
                qsTr("already %1").arg(win.doc.format))
            return }
        var label = Doc.setFileFormat(win.doc.path, enc, eol)
        if (!label) {
            win.setStatus(win.current,
                          qsTr("unknown encoding or line ending"))
            return }
        var copy = win.docs.slice()
        copy[win.current] = Object.assign({}, copy[win.current],
            { format: label, formatDirty: true, dirty: true,
              status: qsTr("will save as %1").arg(label) })
        win.docs = copy; win.disarmClose()
        win.snapshotRecovery() }
    function openStats() {
        win.statsData = Doc.textStats(editor.text)
        win.hashData = Doc.hashText(
            editor.selectionEnd > editor.selectionStart
                ? editor.selectedText : editor.text)
        win.topWords = Doc.wordFrequency(editor.text, 5)
        win.selStatsData = editor.selectionEnd > editor.selectionStart
            ? Doc.textStats(editor.selectedText) : null
        win.readabilityData = Doc.readability(editor.text)
        win.indentData = Doc.detectIndentation(editor.text)
        win.insightsData = Doc.textInsights(editor.text)
        statsSheet.open() }
    function cursorLineCol() {
        var before = editor.text.substring(0, editor.cursorPosition)
        var line = before.split("\n").length
        var col = editor.cursorPosition - before.lastIndexOf("\n")
        return qsTr("Ln %1, Col %2").arg(line).arg(col) }
    function wordCount() {
        var t = editor.text.trim()
        return t ? t.split(/\s+/).length : 0 }

    // ---- Depth batch tools -------------------------------------
    // One apply path for src/depth.h ops, same contract as
    // applyTransform: one forced snapshot, one Undo, no
    // phantom step when unchanged, errors named in status.
    function applyDepth(op, doneLabel, arg) {
        if (!win.doc) return
        var r = Doc.depthOp(editor.text, editor.selectionStart,
                            editor.selectionEnd, op, arg || 0)
        if (!r.ok) {
            win.setStatus(win.current, r.error)
            return }
        if (!r.changed) {
            win.setStatus(win.current,
                          qsTr("already in that form — nothing changed"))
            return }
        Doc.historyRecord(win.doc.id, editor.text,
                          editor.cursorPosition, true)
        var applied = Doc.replaceRange(editor.textDocument,
                                       r.rangeStart, r.rangeEnd,
                                       r.replacement)
        if (!applied.ok) {
            win.setStatus(win.current,
                qsTr("could not apply: %1").arg(applied.error))
            return }
        editor.selectAndShow(r.selectionStart, r.selectionEnd)
        win.setStatus(win.current,
            qsTr("%1 — undo to revert").arg(doneLabel)) }
    // Depth batch 3 (src/depth2.h): same one-Undo contract.
    function applyDepth2(op, doneLabel, arg, argText) {
        if (!win.doc) return
        var r = Doc.depth2Op(editor.text, editor.selectionStart,
                             editor.selectionEnd, op, arg || 0,
                             argText || "")
        if (!r.ok) {
            win.setStatus(win.current, r.error)
            return }
        if (!r.changed) {
            win.setStatus(win.current,
                          qsTr("already in that form — nothing changed"))
            return }
        Doc.historyRecord(win.doc.id, editor.text,
                          editor.cursorPosition, true)
        var applied = Doc.replaceRange(editor.textDocument,
                                       r.rangeStart, r.rangeEnd,
                                       r.replacement)
        if (!applied.ok) {
            win.setStatus(win.current,
                qsTr("could not apply: %1").arg(applied.error))
            return }
        editor.selectAndShow(r.selectionStart, r.selectionEnd)
        win.setStatus(win.current,
            qsTr("%1 — undo to revert").arg(doneLabel)) }
    // Depth batch 4 (src/depth3.h): same one-Undo contract.
    function applyDepth3(op, doneLabel, arg, argText) {
        if (!win.doc) return
        var r = Doc.depth3Op(editor.text, editor.selectionStart,
                             editor.selectionEnd, op, arg || 0,
                             argText || "")
        if (!r.ok) {
            win.setStatus(win.current, r.error)
            return }
        if (!r.changed) {
            win.setStatus(win.current,
                          qsTr("already in that form — nothing changed"))
            return }
        Doc.historyRecord(win.doc.id, editor.text,
                          editor.cursorPosition, true)
        var applied = Doc.replaceRange(editor.textDocument,
                                       r.rangeStart, r.rangeEnd,
                                       r.replacement)
        if (!applied.ok) {
            win.setStatus(win.current,
                qsTr("could not apply: %1").arg(applied.error))
            return }
        editor.selectAndShow(r.selectionStart, r.selectionEnd)
        win.setStatus(win.current,
            qsTr("%1 — undo to revert").arg(doneLabel)) }
    // Depth batch 5 (src/depth4.h): same one-Undo contract;
    // unchangedLabel names the no-op case honestly (paragraph
    // moves at the document edge, already-sorted blocks…).
    function applyDepth4(op, doneLabel, unchangedLabel) {
        if (!win.doc) return
        var r = Doc.depth4Op(editor.text, editor.selectionStart,
                             editor.selectionEnd, op, 0, "")
        if (!r.ok) {
            win.setStatus(win.current, r.error)
            return }
        if (!r.changed) {
            win.setStatus(win.current, unchangedLabel
                || qsTr("already in that form — nothing changed"))
            return }
        Doc.historyRecord(win.doc.id, editor.text,
                          editor.cursorPosition, true)
        var applied = Doc.replaceRange(editor.textDocument,
                                       r.rangeStart, r.rangeEnd,
                                       r.replacement)
        if (!applied.ok) {
            win.setStatus(win.current,
                qsTr("could not apply: %1").arg(applied.error))
            return }
        editor.selectAndShow(r.selectionStart, r.selectionEnd)
        win.setStatus(win.current,
            qsTr("%1 — undo to revert").arg(doneLabel)) }
    function jumpParagraph(forward) {
        if (!win.doc) return
        var at = Doc.paragraphJump(editor.text,
                                   editor.cursorPosition, forward)
        if (at < 0) {
            win.setStatus(win.current, forward
                ? qsTr("no next paragraph")
                : qsTr("no previous paragraph"))
            return }
        editor.selectAndShow(at, at) }
    function copyWordFrequency() {
        if (!win.doc) return
        var report = Doc.wordFrequencyReport(editor.text, 50)
        if (!report) {
            win.setStatus(win.current,
                          qsTr("no words to count in this document"))
            return }
        Doc.copyText(report)
        win.setStatus(win.current,
            qsTr("copied word counts (top %1, tab-separated)")
                .arg(report.split("\n").length)) }
    function compareClipboard() {
        if (!win.doc) return
        var scope = editor.selectionEnd > editor.selectionStart
            ? editor.selectedText : editor.text
        var r = Doc.compareWithClipboard(scope)
        if (!r.ok) {
            win.setStatus(win.current, r.error)
            return }
        win.diffMode = "clipboard"
        win.diffData = r
        diffSheet.open() }
    function countSelectionOccurrences() {
        if (!win.doc) return
        if (editor.selectionEnd <= editor.selectionStart) {
            win.setStatus(win.current, qsTr(
                "select text first — occurrences are counted "
                + "for the selection"))
            return }
        var r = Doc.countOccurrences(editor.text, editor.selectedText)
        win.setStatus(win.current, r.count === 1
            ? qsTr("1 occurrence of the selection (case-insensitive)")
            : qsTr("%1 occurrences of the selection "
                   + "(case-insensitive)").arg(r.count)) }
    function copyExtracted(kind) {
        if (!win.doc) return
        var items = kind === "numbers"
            ? Doc.extractNumbers(editor.text)
            : Doc.extractDates(editor.text)
        if (items.length === 0) {
            win.setStatus(win.current, kind === "numbers"
                ? qsTr("no numbers found in this document")
                : qsTr("no valid dates found in this document"))
            return }
        Doc.copyText(items.map(function(it) {
            return it.label }).join("\n"))
        win.setStatus(win.current, kind === "numbers"
            ? qsTr("copied %1 unique numbers").arg(items.length)
            : qsTr("copied %1 unique dates").arg(items.length)) }
    function copyCharCodes() {
        if (!win.doc) return
        var scope = editor.selectedText
        if (!scope) {
            var at = Math.min(editor.cursorPosition,
                              Math.max(0, editor.text.length - 1))
            scope = editor.text.substring(at, at + 1) }
        var r = Doc.charCodes(scope)
        if (!r.ok) {
            win.setStatus(win.current, r.error)
            return }
        Doc.copyText(r.report)
        win.setStatus(win.current, r.truncated
            ? qsTr("copied character codes for the first 256 "
                   + "of %1 characters").arg(r.count)
            : qsTr("copied character codes for %1 characters")
                  .arg(r.count)) }
    function copyChecksum(algorithm, label) {
        if (!win.doc) return
        var scope = editor.selectionEnd > editor.selectionStart
            ? editor.selectedText : editor.text
        var hash = Doc.checksum(scope, algorithm)
        if (!hash) {
            win.setStatus(win.current,
                          qsTr("unknown checksum algorithm"))
            return }
        Doc.copyText(hash)
        win.setStatus(win.current,
            qsTr("%1 %2… copied").arg(label)
                .arg(hash.substring(0, 16))) }
    function copyFileName() {
        if (!win.doc) return
        Doc.copyText(win.baseName(win.doc.path))
        win.setStatus(win.current,
            qsTr("copied %1").arg(win.baseName(win.doc.path))) }
    function goToPercent(pct) {
        if (!win.doc) return
        var at = Doc.goToPercentOffset(editor.text, pct)
        editor.selectAndShow(at, at)
        win.setStatus(win.current,
                      qsTr("%1% through the document").arg(pct)) }
    function insertPassword() {
        var password = Doc.generatePassword(16)
        if (!password) {
            win.setStatus(win.current,
                          qsTr("could not generate a password"))
            return }
        // Status names the length only, never the password.
        win.insertText(password,
                       qsTr("inserted 16-character password")) }
    // Duplicate the current tab into a fresh untitled document
    // beside it: the same path must never be open twice (Save
    // would fight the original tab), so the copy starts dirty
    // under an unused untitled path, bookmarks included.
    function duplicateTab() {
        if (!win.doc) return
        win.stash()
        var path = win.untitledPath()
        var copy = win.docs.slice()
        copy.splice(win.current + 1, 0, {
            id: win.nextDocId++, path: path, text: win.doc.text,
            savedText: "", dirty: win.doc.text !== "",
            formatDirty: false,
            status: qsTr("duplicated tab — Save As to keep it"),
            format: win.doc.format, savedFormat: win.doc.format,
            cursor: editor.cursorPosition,
            bookmarks: (win.doc.bookmarks || []).slice() })
        win.docs = copy
        win.current = win.current + 1
        win.syncEditor()
        win.snapshotRecovery() }
    function toggleComment() {
        if (!win.doc) return
        var token = Doc.commentToken(win.doc.path)
        if (!token) {
            win.setStatus(win.current, qsTr(
                "no line-comment syntax known for this file type"))
            return }
        win.applyDepth2("comment-toggle",
                        qsTr("toggled comments"), 0, token) }
    function insertText(stamp, doneLabel) {
        if (!win.doc) return
        Doc.historyRecord(win.doc.id, editor.text,
                          editor.cursorPosition, true)
        var at = editor.selectionStart
        var r = Doc.replaceRange(editor.textDocument, at,
                                 editor.selectionEnd, stamp)
        if (!r.ok) {
            win.setStatus(win.current,
                qsTr("could not insert: %1").arg(r.error))
            return }
        editor.selectAndShow(at + stamp.length, at + stamp.length)
        win.setStatus(win.current,
                      qsTr("%1 — undo to revert").arg(doneLabel)) }
    function expandSelectionStep() {
        var r = Doc.expandSelection(editor.text,
                                    editor.selectionStart,
                                    editor.selectionEnd)
        if (r.start === editor.selectionStart
                && r.end === editor.selectionEnd) {
            win.setStatus(win.current,
                          qsTr("whole document selected"))
            return }
        editor.selectAndShow(r.start, r.end) }
    function gotoMatchingBracket() {
        var at = Doc.matchingBracket(editor.text,
                                     editor.cursorPosition)
        if (at < 0) {
            win.setStatus(win.current, qsTr(
                "no matching bracket — put the cursor on ( [ { ) ] }"))
            return }
        editor.selectAndShow(at, at + 1) }
    function openExtract() {
        win.extractData = Doc.extractItems(editor.text)
        extractSheet.open() }
    function checkBrackets() {
        var r = Doc.bracketCheck(editor.text)
        if (r.balanced) {
            win.setStatus(win.current, r.pairs === 1
                ? qsTr("brackets balanced — 1 pair")
                : qsTr("brackets balanced — %1 pairs").arg(r.pairs))
            return }
        editor.selectAndShow(r.offset, r.offset + 1)
        win.setStatus(win.current, r.error) }
    function detectIndent() {
        var r = Doc.detectIndentation(editor.text)
        if (r.kind === "spaces" && [2, 4, 8].indexOf(r.width) >= 0) {
            win.tabWidth = r.width
            Doc.setSetting("tabWidth", String(r.width))
            win.setStatus(win.current,
                qsTr("indentation: %1 spaces — tab width set to %1")
                    .arg(r.width))
        } else if (r.kind === "spaces")
            win.setStatus(win.current,
                qsTr("indentation: %1 spaces").arg(r.width))
        else if (r.kind === "tabs")
            win.setStatus(win.current, qsTr("indentation: tabs"))
        else if (r.kind === "mixed")
            win.setStatus(win.current, qsTr(
                "indentation: mixed — %1 tab lines, %2 space lines")
                .arg(r.tabLines).arg(r.spaceLines))
        else
            win.setStatus(win.current,
                          qsTr("no indentation in this document")) }
    function moveTab(dir) {
        var to = win.current + dir
        if (to < 0 || to >= win.docs.length) {
            win.setStatus(win.current, dir < 0
                ? qsTr("already the first tab")
                : qsTr("already the last tab"))
            return }
        win.stash()
        var copy = win.docs.slice()
        var held = copy[win.current]
        copy[win.current] = copy[to]
        copy[to] = held
        win.docs = copy
        win.current = to
        win.syncEditor() }
    // Close every tab except the current one, or those to its
    // right. Refuses outright while any of them is dirty —
    // bulk-close must never silently discard work; closed tabs
    // still land on the reopen stack.
    function closeTabs(rightOnly) {
        win.closeTabsMode(rightOnly ? "right" : "others") }
    function closeTabsMode(mode) {
        win.stash()
        var keep = [], closing = []
        for (var i = 0; i < win.docs.length; i++) {
            if (i === win.current
                    || (mode === "right" && i < win.current)
                    || (mode === "left" && i > win.current))
                keep.push(win.docs[i])
            else closing.push(win.docs[i]) }
        if (closing.length === 0) {
            win.setStatus(win.current, mode === "right"
                ? qsTr("no tabs to the right")
                : mode === "left" ? qsTr("no tabs to the left")
                : qsTr("no other tabs"))
            return }
        var dirty = 0
        for (var j = 0; j < closing.length; j++)
            if (closing[j].dirty) dirty++
        if (dirty > 0) {
            win.setStatus(win.current, qsTr(
                "%1 of those tabs have unsaved changes — not closing")
                .arg(dirty))
            return }
        var stack = win.closedStack.slice()
        for (var k = 0; k < closing.length; k++) {
            Doc.historyForget(closing[k].id)
            stack.push({ path: closing[k].path,
                         text: closing[k].text,
                         savedText: closing[k].savedText,
                         format: closing[k].format,
                         savedFormat: closing[k].savedFormat,
                         formatDirty: closing[k].formatDirty,
                         cursor: closing[k].cursor,
                         bookmarks: closing[k].bookmarks }) }
        win.closedStack = stack.slice(-10)
        win.docs = keep
        win.current = mode === "right" ? win.current : 0
        win.pendingClose = -1
        win.syncEditor()
        win.snapshotRecovery()
        win.setStatus(win.current, closing.length === 1
            ? qsTr("closed 1 tab — Ctrl+Shift+T reopens")
            : qsTr("closed %1 tabs — Ctrl+Shift+T reopens")
                  .arg(closing.length)) }
    function copyPath() {
        if (!win.doc) return
        Doc.copyText(win.doc.path)
        win.setStatus(win.current,
                      qsTr("copied %1").arg(win.doc.path)) }
    // Vision print sheet, not the stock Qt print dialog
    // (Dec 23 2026 dialog audit): real CUPS queues, copies,
    // Cancel/Print mac grammar over the dimmed document.
    property var printQueues: []
    property string printQueue: ""
    property int printCopies: 1
    function printDoc() {
        if (!win.doc) return
        win.printQueues = Doc.printers()
        win.printQueue = ""
        for (var i = 0; i < win.printQueues.length; i++)
            if (win.printQueues[i].isDefault)
                win.printQueue = win.printQueues[i].name
        if (!win.printQueue && win.printQueues.length > 0)
            win.printQueue = win.printQueues[0].name
        win.printCopies = 1
        printSheet.open() }
    function confirmPrint() {
        var lower = win.doc.path.toLowerCase()
        var markdown = lower.slice(-3) === ".md"
            || lower.slice(-9) === ".markdown"
        var r = Doc.printToPrinter(win.printQueue, win.printCopies,
                                   editor.text,
                                   win.baseName(win.doc.path),
                                   markdown)
        printSheet.close()
        win.setStatus(win.current, r.ok
            ? qsTr("sent to printer")
            : qsTr("could not print: %1").arg(r.error)) }
    function spellPick(wordData) {
        win.spellSel = wordData
        var r = Doc.spellSuggest(wordData.word)
        win.spellSuggestions = r.available ? r.suggestions : []
        win.spellChoice = win.spellSuggestions.length > 0
            ? win.spellSuggestions[0] : ""
        win.spellSuggestError = r.available ? "" : r.error }
    function spellReplace(all) {
        if (!win.spellSel || !win.spellChoice) return
        var word = win.spellSel.word
        // The sheet's offsets go stale if the text changed
        // behind it; verify before touching anything.
        if (!all && editor.text.substring(win.spellSel.offset,
                win.spellSel.offset + word.length) !== word) {
            win.setStatus(win.current, qsTr(
                "text changed since the check — run Check Spelling again"))
            spellSheet.close()
            return }
        Doc.historyRecord(win.doc.id, editor.text,
                          editor.cursorPosition, true)
        var count = 1
        if (all) {
            var r = Doc.replaceAllEx(editor.textDocument, word,
                                     win.spellChoice, false, false,
                                     true, 0, -1)
            if (!r.ok) {
                win.setStatus(win.current,
                    qsTr("could not replace: %1").arg(r.error))
                return }
            count = r.count
        } else {
            var applied = Doc.replaceRange(
                editor.textDocument, win.spellSel.offset,
                win.spellSel.offset + word.length, win.spellChoice)
            if (!applied.ok) {
                win.setStatus(win.current,
                    qsTr("could not replace: %1").arg(applied.error))
                return } }
        win.setStatus(win.current, count === 1
            ? qsTr("replaced “%1” with “%2” — undo to revert")
                  .arg(word).arg(win.spellChoice)
            : qsTr("replaced %1 × “%2” with “%3” — undo to revert")
                  .arg(count).arg(word).arg(win.spellChoice))
        win.spellSel = null
        win.spellSuggestions = []
        win.spellChoice = ""
        win.spellData = Doc.spellCheck(editor.text) }
    function spellIgnore() {
        if (!win.spellSel) return
        Doc.ignoreSpellWord(win.spellSel.word)
        win.ignoredCount = Doc.ignoredSpellCount()
        win.setStatus(win.current, qsTr(
            "“%1” ignored from now on").arg(win.spellSel.word))
        win.spellSel = null
        win.spellSuggestions = []
        win.spellChoice = ""
        win.spellData = Doc.spellCheck(editor.text) }
    function currentLine() {
        return editor.text.substring(0, editor.cursorPosition)
                   .split("\n").length }
    function toggleBookmark() {
        if (!win.doc) return
        var line = win.currentLine()
        var marks = Doc.bookmarkToggle(win.doc.bookmarks || [], line)
        var copy = win.docs.slice()
        copy[win.current] = Object.assign({}, copy[win.current],
                                          { bookmarks: marks })
        win.docs = copy
        win.setStatus(win.current, marks.indexOf(line) >= 0
            ? qsTr("bookmarked line %1").arg(line)
            : qsTr("bookmark removed from line %1").arg(line)) }
    function gotoBookmark(backwards) {
        if (!win.doc) return
        var total = editor.text.split("\n").length
        var marks = Doc.bookmarkPrune(win.doc.bookmarks || [], total)
        var line = Doc.bookmarkNext(marks, win.currentLine(), backwards)
        if (line < 0) {
            win.setStatus(win.current,
                qsTr("no bookmarks — Ctrl+F2 adds one"))
            return }
        var r = Doc.goToLineTarget(editor.text, String(line),
                                   editor.cursorPosition)
        editor.selectAndShow(r.lineStart, r.lineEnd)
        win.setStatus(win.current,
                      qsTr("bookmark at line %1").arg(line)) }
    function countAllTabs() {
        win.stash()
        var count = 0, tabs = 0
        for (var i = 0; i < win.docs.length; i++) {
            var n = Doc.countInText(win.docs[i].text, findField.text,
                                    win.matchCase, win.useRegex,
                                    win.wholeWord)
            if (n > 0) tabs++
            count += n }
        return { count: count, tabs: tabs } }
    function replaceAllTabs() {
        if (!findField.text) {
            win.findStatus = qsTr("Type something to find"); return }
        var err = Doc.findError(findField.text, win.useRegex)
        if (err) { win.findStatus = qsTr("bad pattern: %1").arg(err)
                   return }
        win.stash()
        var total = 0, tabs = 0, copy = win.docs.slice()
        for (var i = 0; i < copy.length; i++) {
            if (i === win.current) {
                Doc.historyRecord(copy[i].id, editor.text,
                                  editor.cursorPosition, true)
                var r = Doc.replaceAllEx(editor.textDocument,
                    findField.text, replaceField.text, win.matchCase,
                    win.useRegex, win.wholeWord, 0, -1)
                if (r.ok && r.count > 0) {
                    total += r.count; tabs++
                    copy[i] = Object.assign({}, copy[i],
                                            { text: editor.text,
                                              dirty: editor.text
                                                  !== copy[i].savedText
                                                  || copy[i].formatDirty }) }
            } else {
                var rr = Doc.replaceInText(copy[i].text, findField.text,
                    replaceField.text, win.matchCase, win.useRegex,
                    win.wholeWord)
                if (rr.ok && rr.count > 0) {
                    // Forced snapshot per tab: each tab's
                    // Replace All is its own single Undo.
                    Doc.historyRecord(copy[i].id, copy[i].text,
                                      copy[i].cursor || 0, true)
                    total += rr.count; tabs++
                    copy[i] = Object.assign({}, copy[i],
                        { text: rr.text,
                          dirty: rr.text !== copy[i].savedText
                              || copy[i].formatDirty }) } } }
        win.docs = copy
        win.historyRev++
        win.snapshotRecovery()
        win.findStatus = total === 0 ? qsTr("Not found")
            : qsTr("replaced %1 in %2 tabs — undo per tab")
                  .arg(total).arg(tabs) }
    function openSpell() {
        win.spellData = Doc.spellCheck(editor.text)
        spellSheet.open() }
    function openDiff() {
        if (!win.doc) return
        win.diffMode = "disk"
        win.diffData = Doc.diffAgainstDisk(win.doc.path, editor.text)
        diffSheet.open() }
    function hashSelection() {
        var scope = editor.selectionEnd > editor.selectionStart
            ? editor.selectedText : editor.text
        var h = Doc.hashText(scope)
        Doc.copyText(h.sha256)
        win.setStatus(win.current,
            qsTr("SHA-256 %1… copied").arg(h.sha256.substring(0, 16))) }
    function exportPdfUrl(url) {
        var path = Doc.localPathFromUrl(String(url))
        if (!path || !win.doc) return
        var lower = win.doc.path.toLowerCase()
        var markdown = lower.slice(-3) === ".md"
            || lower.slice(-9) === ".markdown"
        var r = Doc.exportPdf(path, editor.text,
                              win.baseName(win.doc.path), markdown)
        win.setStatus(win.current, r.ok
            ? qsTr("exported PDF to %1").arg(win.baseName(path))
            : qsTr("could not export PDF: %1").arg(r.error)) }
    // Autosave only ever writes tabs whose file already exists
    // on disk, at their own path — never a typed-but-unsaved
    // path, never a brand-new untitled document.
    function autosave() {
        win.stash()
        var saved = 0, copy = win.docs.slice()
        for (var i = 0; i < copy.length; i++) {
            if (!copy[i].dirty || !Doc.fileExists(copy[i].path))
                continue
            if (copy[i].formatDirty) {
                var parts = String(copy[i].format).split(" · ")
                if (parts.length === 2)
                    Doc.setFileFormat(copy[i].path, parts[0], parts[1]) }
            var r = Doc.saveFile(copy[i].path, copy[i].text)
            if (r.ok) {
                saved++
                copy[i] = Object.assign({}, copy[i],
                    { savedText: copy[i].text, dirty: false,
                      formatDirty: false, format: r.format,
                      savedFormat: r.format,
                      status: qsTr("autosaved %1").arg(
                          Qt.formatTime(new Date(), "HH:mm")) }) } }
        if (saved > 0) {
            win.docs = copy; win.disarmClose()
            win.snapshotRecovery() } }
    function saveSession() {
        if (!win.restoreSession) return
        win.stash()
        var tabs = []
        for (var i = 0; i < win.docs.length; i++)
            if (Doc.fileExists(win.docs[i].path))
                tabs.push({ path: win.docs[i].path,
                            cursor: win.docs[i].cursor || 0,
                            current: i === win.current })
        var json = JSON.stringify(tabs)
        if (json === win.sessionJson) return
        win.sessionJson = json
        Doc.writeSession(tabs) }
    function restoreSessionTabs() {
        if (!win.restoreSession) return false
        var entries = Doc.readSession()
        var opened = 0, currentIdx = 0
        for (var i = 0; i < entries.length; i++) {
            if (!Doc.fileExists(entries[i].path)) continue
            var r = Doc.loadFile(entries[i].path)
            if (!r.ok) continue
            win.newTab(r.path, r.text, r.format, r.text,
                       qsTr("restored from last session"),
                       { cursor: entries[i].cursor })
            if (entries[i].current) currentIdx = opened
            opened++ }
        if (opened === 0) return false
        win.current = currentIdx
        win.syncEditor()
        return true }
    function setFontSize(n) {
        win.fontSize = Math.max(11, Math.min(20, n))
        Doc.setSetting("fontSize", String(win.fontSize)) }

    // Find-bar toggle ("Aa" in mac find bars; same geometry
    // and states as GlassIconButton, checkbox semantics).
    component FindToggle: Rectangle {
        id: toggle
        property string label: ""
        property bool checked: false
        property string accessibleName: ""
        signal toggled()
        width: Theme.iconButtonW; height: Theme.iconButtonH
        radius: Theme.radiusCard
        anchors.verticalCenter: parent.verticalCenter
        scale: toggleArea.pressed && !Theme.reduceMotion
            ? Theme.pressScale : 1
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.pressMs
            easing.type: Easing.OutCubic } }
        color: toggle.checked ? Theme.selection
            : (toggleArea.containsMouse ? Theme.hover : "transparent")
        Behavior on color { ColorAnimation {
            duration: Theme.hoverMs } }
        border.width: activeFocus ? 1 : 0
        border.color: Theme.focusRing
        activeFocusOnTab: true
        Keys.onSpacePressed: toggle.toggled()
        Keys.onReturnPressed: toggle.toggled()
        Keys.onEnterPressed: toggle.toggled()
        Text { anchors.centerIn: parent
               text: toggle.label
               color: toggle.checked ? Theme.accentText : Theme.text
               font.family: Theme.font
               font.pixelSize: Theme.callout
               font.weight: Font.DemiBold }
        MouseArea { id: toggleArea; anchors.fill: parent
                    hoverEnabled: true
            onClicked: { toggle.forceActiveFocus(); toggle.toggled() } }
        Accessible.role: Accessible.CheckBox
        Accessible.name: toggle.accessibleName
        Accessible.checked: toggle.checked
        Accessible.focusable: true
        Accessible.onPressAction: toggle.toggled() }

    component SectionHeader: GlassSidebarSection {
        compact: true
    }

    // Fixed left toggle both states (mac toggles are left):
    // traffic lights 12..66, toggle capsule 78..116. Nothing
    // else may start before x=124 while the sidebar is closed
    // -- the title used to start at 76, exactly under the
    // toggle circle (Pratik Dec 26 photo: toggle on "Untitled").
    GlassGroup { x: 78; y: 5; z: 60
        GlassSidebarToggle { sidebarOpen: win.sidebarOpen
            onToggled: { win.sidebarOpen = !win.sidebarOpen
                Doc.setSetting("sidebar", win.sidebarOpen ? "1" : "0") } } }
    // ---- Toolbar (mac TextEdit grammar) ----
    // Left, in order: [traffic][sidebar toggle] undo/redo,
    // then the document title. Trailing: open/save, then
    // new-document + tools. Undo/Redo live ONLY here (and
    // Ctrl+Z / Ctrl+Shift+Z): never in the shell top bar,
    // whose menus strip them (Pratik Dec 19) -- this app
    // publishes no appMenus, so nothing re-adds them there.
    GlassToolbar {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; z: 10
        TrafficLights { visible: !win.sidebarOpen;
                        anchors.left: parent.left; anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        Row { id: toolbarLeft; anchors.left: parent.left
              // Closed: clear traffic + toggle (124). Open (or
              // mid-spring): clear the real animated sidebar
              // width by 16, so undo/redo + title ride the
              // pane edge and can never slide under the toggle
              // at any width or animation frame.
              anchors.leftMargin: Math.max(124, sidebarItem.width + 16)
              anchors.verticalCenter: parent.verticalCenter; spacing: 10
            // Undo/Redo LEFT (Pratik Dec 26), availability from
            // the same per-tab history as Ctrl+Z; applyHistory
            // returns focus to the editor.
            GlassGroup { id: undoGroup
                         anchors.verticalCenter: parent.verticalCenter
                GlassIconButton { icon: "undo"; label: qsTr("Undo")
                                  enabled: win.canUndo
                    onClicked: win.undoEdit() }
                GlassIconButton { icon: "redo"; label: qsTr("Redo")
                                  enabled: win.canRedo
                    onClicked: win.redoEdit() } }
            Text { text: win.doc ? win.displayName(win.doc.path)
                                 : qsTr("Untitled")
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.fontSize
                   font.weight: Font.DemiBold
                   elide: Text.ElideRight
                   // Bounded by both action rows: the title
                   // elides, it never runs under a capsule.
                   width: Math.min(implicitWidth, Math.max(48,
                       win.width - toolbarLeft.x - undoGroup.width
                       - toolbarRight.width - 52))
                   anchors.verticalCenter: parent.verticalCenter }
            Rectangle { visible: scale > 0.01
                        scale: win.doc && win.doc.dirty ? 1 : 0
                        // Critically damped, no bounce on chrome.
                        Behavior on scale { NumberAnimation {
                            duration: Theme.reduceMotion ? 0 : Theme.fadeMs
                            easing.type: Easing.OutCubic } }
                        width: 8; height: 8; radius: 4; color: Theme.accent
                        anchors.verticalCenter: parent.verticalCenter } }
        Row { id: toolbarRight; anchors.right: parent.right
              anchors.rightMargin: 16
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            // Clear save flow, always on the face (it used to
            // hide in the multi-tab row): Save is lit only
            // when there is something to save; an Untitled
            // document asks where (Save As seeded with its
            // shown name), a saved file writes in place.
            GlassGroup { anchors.verticalCenter: parent.verticalCenter
                GlassIconButton { icon: "folder"; label: qsTr("Open…")
                    onClicked: win.openDialogFor() }
                GlassIconButton { icon: "save"; label: qsTr("Save")
                                  enabled: win.doc !== null
                                      && win.doc.dirty
                    onClicked: win.saveCurrent() } }
            GlassGroup { anchors.verticalCenter: parent.verticalCenter
                GlassIconButton { icon: "plus"
                                  label: qsTr("New document")
                    onClicked: win.newDocument() }
                GlassIconButton { icon: "more"; label: qsTr("Tools")
                                  selected: win.toolsOpen
                    onClicked: win.toolsOpen = !win.toolsOpen } } }
    }

    Row { anchors.fill: parent; spacing: 0
        // ---- Integrated documents sidebar ----
        Item { id: sidebarItem; visible: width > 1; clip: true
               enabled: win.sidebarOpen // hidden pane takes no Tab focus
               width: win.sidebarOpen ? Theme.sidebarWidth : 0
               Behavior on width { NumberAnimation { duration: Theme.sidebarAnimMs
                                                     easing.type: Easing.OutCubic } }
               height: parent.height
            GlassSidebar { width: Theme.sidebarWidth; scrollEdge: true
                           height: parent.height
                           x: 0; y: 0
                Flickable { anchors.fill: parent; anchors.leftMargin: 10
                            anchors.rightMargin: 10; anchors.topMargin: 12
                            anchors.bottomMargin: 12
                            clip: true; contentWidth: width
                            contentHeight: sideCol.implicitHeight
                    Column { id: sideCol; width: parent.width; spacing: 16
                        Item { width: parent.width; height: 28
                            TrafficLights {
                                anchors.left: parent.left
                                anchors.leftMargin: 2
                                anchors.verticalCenter: parent.verticalCenter
                                onCloseClicked: win.close()
                                onMinimiseClicked: win.showMinimized()
                                onZoomClicked: win.toggleMaximised() } }
                        Column { width: parent.width; spacing: Theme.sectionHeaderGap
                            SectionHeader { text: qsTr("Documents") }
                            Repeater { model: win.docs
                                delegate: Item { id: docItem
                                    required property var modelData
                                    required property int index
                                    width: sideCol.width; height: Theme.sidebarRow
                                    HoverHandler { id: docHover }
                                    SidebarItem {
                                        label: win.displayName(docItem.modelData.path)
                                        icon: "file"
                                        selected: docItem.index === win.current
                                        // Dirty dot lives on the tab pill;
                                        // a badge here would sit under the
                                        // close button.
                                        badge: ""
                                        onClicked: win.switchTo(docItem.index) }
                                    Rectangle { anchors.right: parent.right
                                                anchors.rightMargin: 4
                                                anchors.verticalCenter: parent.verticalCenter
                                                width: 24; height: 24; radius: 12
                                                visible: docItem.index === win.current
                                                    || docHover.hovered
                                                    || activeFocus
                                                color: docCloseArea.containsMouse
                                                    ? Theme.hover : Theme.capsule
                                                Behavior on color {
                                                    ColorAnimation {
                                                        duration: Theme.hoverMs } }
                                                border.width: activeFocus ? 1 : 0
                                                border.color: Theme.focusRing
                                                activeFocusOnTab: true
                                                Keys.onSpacePressed:
                                                    win.closeTab(docItem.index)
                                                Keys.onReturnPressed:
                                                    win.closeTab(docItem.index)
                                                Keys.onEnterPressed:
                                                    win.closeTab(docItem.index)
                                                scale: docCloseArea.pressed
                                                       && !Theme.reduceMotion
                                                       ? Theme.pressScaleIcon : 1
                                                Behavior on scale {
                                                    NumberAnimation {
                                                        duration: Theme.reduceMotion
                                                            ? 0 : Theme.pressMs
                                                        easing.type: Easing.OutCubic } }
                                        GlassIcon { anchors.centerIn: parent
                                                    name: "x"; width: 11; height: 11
                                                    color: docItem.index
                                                           === win.pendingClose
                                                        ? Theme.dangerText : Theme.muted }
                                        MouseArea { id: docCloseArea
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                            onClicked: win.closeTab(docItem.index) }
                                        Accessible.role: Accessible.Button
                                        Accessible.focusable: true
                                        Accessible.name: qsTr("Close %1")
                                            .arg(win.displayName(
                                                docItem.modelData.path))
                                        Accessible.onPressAction:
                                            win.closeTab(docItem.index) } } } }
                        Column { width: parent.width; spacing: Theme.sectionHeaderGap
                            SectionHeader { text: qsTr("Outline") }
                            Text { visible: win.outlineList.length === 0
                                   width: parent.width; wrapMode: Text.Wrap
                                   text: qsTr("Headings will appear here.")
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout }
                            Repeater { model: win.outlineList
                                delegate: Item { id: outItem
                                    required property var modelData
                                    width: sideCol.width; height: Theme.sidebarRow
                                    SidebarItem {
                                        x: Math.min(64, (outItem.modelData.level - 1) * 16)
                                        width: sideCol.width - x
                                        label: outItem.modelData.title
                                        icon: "list"
                                        onClicked: editor.selectAndShow(
                                            outItem.modelData.pos,
                                            outItem.modelData.pos) } } } }
                        Column { width: parent.width; spacing: Theme.sectionHeaderGap
                                 visible: win.doc
                                     && (win.doc.bookmarks || []).length > 0
                            SectionHeader { text: qsTr("Bookmarks") }
                            Repeater { model: win.doc
                                           ? (win.doc.bookmarks || []) : []
                                delegate: SidebarItem {
                                    required property var modelData
                                    width: sideCol.width
                                    label: qsTr("Line %1").arg(modelData)
                                    icon: "list"
                                    onClicked: {
                                        var r = Doc.goToLineTarget(
                                            editor.text,
                                            String(modelData),
                                            editor.cursorPosition)
                                        editor.selectAndShow(
                                            r.lineStart, r.lineEnd) } } } }
                        Column { width: parent.width; spacing: Theme.sectionHeaderGap
                                 visible: win.recentsList.length > 0
                            Item { width: parent.width; height: 18
                                // Reserve the clear button's 22px
                                // (+ gap) so a long/translated
                                // label elides before it, never
                                // under it; x flips in RTL where
                                // the button mirrors to the left
                                // (testing524 F1/F2).
                                SectionHeader { text: qsTr("Recent")
                                    x: LayoutMirroring.enabled ? 30 : 0
                                    width: Math.max(0, parent.width - 30)
                                    anchors.verticalCenter: parent.verticalCenter }
                                Rectangle { anchors.right: parent.right
                                            anchors.verticalCenter: parent.verticalCenter
                                            width: 22; height: 22; radius: 11
                                            color: clearRecentsArea.containsMouse
                                                ? Theme.hover : "transparent"
                                            activeFocusOnTab: true
                                            border.width: activeFocus ? 1 : 0
                                            border.color: Theme.focusRing
                                    GlassIcon { anchors.centerIn: parent
                                                name: "x"; width: 11
                                                height: 11
                                                color: Theme.muted }
                                    MouseArea { id: clearRecentsArea
                                                anchors.fill: parent
                                                hoverEnabled: true
                                        onClicked: { Doc.clearRecents()
                                                     win.refreshSidebar() } }
                                    Keys.onSpacePressed: {
                                        Doc.clearRecents()
                                        win.refreshSidebar() }
                                    Keys.onReturnPressed: {
                                        Doc.clearRecents()
                                        win.refreshSidebar() }
                                    Keys.onEnterPressed: {
                                        Doc.clearRecents()
                                        win.refreshSidebar() }
                                    Accessible.role: Accessible.Button
                                    Accessible.name: qsTr("Clear recent documents")
                                    Accessible.focusable: true
                                    Accessible.onPressAction: {
                                        Doc.clearRecents()
                                        win.refreshSidebar() } } }
                            Repeater { model: win.recentsList
                                delegate: SidebarItem {
                                    required property var modelData
                                    width: sideCol.width
                                    label: win.displayName(modelData.path); icon: "file"
                                    onClicked: win.openPath(modelData.path) } } }
                        Column { width: parent.width; spacing: Theme.sectionHeaderGap
                                 visible: win.folderList.length > 0
                            SectionHeader { text: qsTr("In this folder") }
                            Repeater { model: win.folderList
                                delegate: SidebarItem {
                                    required property var modelData
                                    width: sideCol.width
                                    label: win.displayName(modelData.path); icon: "file"
                                    onClicked: win.openPath(modelData.path) } } }
                    } } } }
        // ---- Main column ----
        Item { id: mainArea
               width: parent.width - sidebarItem.width
               height: parent.height
            Column { anchors.fill: parent
                     anchors.leftMargin: 0; anchors.rightMargin: 0
                     anchors.topMargin: Theme.toolbarHeight
                     anchors.bottomMargin: 0
                     spacing: 0
                // Tab pills + path
                // Always shown (even one document): path/Open/
                // Save stay reachable and the editor never jumps
                // 32px when a second tab opens or closes.
                Row { x: 12; width: parent.width - 24; height: 32; spacing: 8
                    Flickable { id: tabFlick
                                width: parent.width - pathField.width - 90; height: 32
                                clip: true; contentWidth: tabRow.implicitWidth
                        Row { id: tabRow; spacing: 6
                            Repeater { model: win.docs
                                delegate: Rectangle {
                                    id: pill; required property var modelData
                                    required property int index
                                    width: Math.min(pillLabel.implicitWidth
                                        + (pill.modelData.dirty ? 56 : 44), 220)
                                    height: 30; radius: 15
                                    color: pill.index === win.current
                                        ? Theme.capsuleHover
                                        : (pillHover.containsMouse
                                           ? Theme.hover : Theme.capsule)
                                    Behavior on color { ColorAnimation {
                                        duration: Theme.fadeMs } }
                                    border.width: pill.activeFocus ? 1 : 1
                                    border.color: pill.activeFocus
                                        ? Theme.focusRing
                                        : (pill.index === win.pendingClose
                                           ? Theme.dangerText : Theme.hairline)
                                    activeFocusOnTab: true
                                    // Tab can land on a pill scrolled
                                    // out of the strip: reveal it or
                                    // the focus ring is invisible.
                                    function reveal() {
                                        var maxX = Math.max(0,
                                            tabFlick.contentWidth
                                            - tabFlick.width)
                                        if (pill.x < tabFlick.contentX)
                                            tabFlick.contentX =
                                                Math.max(0, pill.x - 6)
                                        else if (pill.x + pill.width
                                                 > tabFlick.contentX
                                                   + tabFlick.width)
                                            tabFlick.contentX = Math.min(
                                                maxX, pill.x + pill.width
                                                      - tabFlick.width + 6) }
                                    onActiveFocusChanged:
                                        if (activeFocus) reveal()
                                    Keys.onSpacePressed:
                                        win.switchTo(pill.index)
                                    Keys.onReturnPressed:
                                        win.switchTo(pill.index)
                                    Keys.onEnterPressed:
                                        win.switchTo(pill.index)
                                    Accessible.role: Accessible.PageTab
                                    Accessible.name: win.displayName(
                                        pill.modelData.path)
                                        + (pill.modelData.dirty
                                           ? qsTr(", unsaved") : "")
                                    Accessible.checked:
                                        pill.index === win.current
                                    Accessible.focusable: true
                                    Accessible.onPressAction:
                                        win.switchTo(pill.index)
                                    Behavior on border.color { ColorAnimation {
                                        duration: Theme.fadeMs } }
                                    Rectangle { visible: pill.modelData.dirty
                                                width: 7; height: 7; radius: 3.5
                                                color: Theme.accent
                                                anchors.left: parent.left
                                                anchors.leftMargin: 12
                                                anchors.verticalCenter: parent.verticalCenter }
                                    Text { id: pillLabel
                                           anchors.left: parent.left
                                           anchors.leftMargin:
                                               pill.modelData.dirty ? 24 : 12
                                           anchors.right: parent.right
                                           anchors.rightMargin: 30
                                           elide: Text.ElideRight
                                           anchors.verticalCenter: parent.verticalCenter
                                           text: win.displayName(pill.modelData.path)
                                           color: pill.index === win.current
                                               ? Theme.accentText : Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.callout
                                           font.weight: pill.index === win.current
                                               ? Font.DemiBold : Font.Normal }
                                    Rectangle { anchors.right: parent.right
                                                anchors.rightMargin: 6
                                                anchors.verticalCenter: parent.verticalCenter
                                                width: 22; height: 22; radius: 11
                                                color: pillCloseArea.containsMouse
                                                    ? Theme.hover : "transparent"
                                                Behavior on color {
                                                    ColorAnimation {
                                                        duration: Theme.hoverMs } }
                                                border.width: activeFocus ? 1 : 0
                                                border.color: Theme.focusRing
                                                activeFocusOnTab: true
                                                onActiveFocusChanged:
                                                    if (activeFocus)
                                                        pill.reveal()
                                                Keys.onSpacePressed:
                                                    win.closeTab(pill.index)
                                                Keys.onReturnPressed:
                                                    win.closeTab(pill.index)
                                                Keys.onEnterPressed:
                                                    win.closeTab(pill.index)
                                                scale: pillCloseArea.pressed
                                                       && !Theme.reduceMotion
                                                       ? Theme.pressScaleIcon : 1
                                                Behavior on scale {
                                                    NumberAnimation {
                                                        duration: Theme.reduceMotion
                                                            ? 0 : Theme.pressMs
                                                        easing.type: Easing.OutCubic } }
                                        GlassIcon { anchors.centerIn: parent
                                                    name: "x"; width: 11; height: 11
                                                    color: pill.index
                                                           === win.pendingClose
                                                        ? Theme.dangerText
                                                        : Theme.muted }
                                        MouseArea { id: pillCloseArea
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                            onClicked: win.closeTab(pill.index) }
                                        Accessible.role: Accessible.Button
                                        Accessible.focusable: true
                                        Accessible.name: qsTr("Close %1")
                                            .arg(win.baseName(
                                                pill.modelData.path))
                                        Accessible.onPressAction:
                                            win.closeTab(pill.index) }
                                    MouseArea { id: pillHover
                                        anchors.fill: parent; z: -1
                                        hoverEnabled: true
                                        onClicked: win.switchTo(pill.index) } } } } }
                    GlassTextField { id: pathField
                                     width: mainArea.width < 640 ? 156 : 240
                                     placeholder: win.doc && win.isUntitled(win.doc.path)
                                         ? qsTr("Untitled — not saved yet")
                                         : qsTr("Path to a text file…")
                                     anchors.verticalCenter: parent.verticalCenter
                                     onTextChanged: {
                                         if (text !== win.pendingOpenPath)
                                             win.pendingOpenPath = ""
                                         if (text !== win.saveArmPath)
                                             win.saveArmPath = "" }
                                     onAccepted: win.openCurrent() }
                    GlassGroup { anchors.verticalCenter: parent.verticalCenter
                        GlassIconButton { icon: "folder"; label: qsTr("Open…")
                            onClicked: win.openDialogFor() }
                        GlassIconButton { icon: "save"; label: qsTr("Save")
                            onClicked: win.saveCurrent() } } }
                // Ruler strip (f-0913): ticks every 12, numbered
                // every 48, scale follows the actual page width.
                Item { id: ruler; width: parent.width; height: 18; clip: true
                    Rectangle { anchors.fill: parent; color: Theme.capsule }
                    Repeater { model: Math.max(0, Math.floor(ruler.width / 12))
                        Rectangle { required property int index
                            x: index * 12; y: index % 4 === 0 ? 9 : 13
                            width: 1; height: index % 4 === 0 ? 9 : 5
                            color: Theme.muted; opacity: 0.55 } }
                    Repeater { model: Math.max(0, Math.floor(ruler.width / 48))
                        Text { required property int index
                            x: index * 48 + 2; y: 0; text: index * 2
                            color: Theme.muted; font.family: Theme.font
                            font.pixelSize: 8 } } }
                Row { width: parent.width
                      height: parent.height - 32 - 18 - 20
                      spacing: 8
                TextAreaLike { id: editor
                               width: win.previewOpen
                                   ? (parent.width - 8) / 2
                                   : parent.width
                               // Crossfade on tab switch (see switchTo).
                               NumberAnimation { id: editorFade
                                   target: editor; property: "opacity"
                                   to: 1; duration: Theme.fadeMs
                                   easing.type: Easing.OutCubic }
                               height: parent.height
                               mono: win.mono; wrap: win.wrap
                               fontSize: win.fontSize
                               onTextEdited: if (!win.syncing && win.doc) {
                                   Doc.historyRecord(win.doc.id,
                                       win.lastText, win.lastCursor,
                                       false)
                                   win.lastText = editor.text
                                   win.lastCursor = editor.cursorPosition
                                   win.historyRev++
                                   win.refreshDirty(); outlineTimer.restart()
                                   recoveryTimer.restart()
                               }
                               onIndentRequested: function(outdent) {
                                   win.applyTransform(
                                       outdent ? "outdent" : "indent",
                                       outdent ? qsTr("outdented")
                                               : qsTr("indented"),
                                       qsTr("nothing to outdent")) } }
                Rectangle { visible: win.previewOpen
                            width: (parent.width - 8) / 2
                            height: parent.height
                            radius: Theme.radiusCard
                            color: Theme.contentGlass
                            border.width: 1
                            border.color: Theme.separator
                            clip: true
                    Flickable { id: previewFlick
                                anchors.fill: parent; clip: true
                                contentWidth: width
                                contentHeight: previewText.implicitHeight
                                               + 56
                                activeFocusOnTab: true
                                Accessible.role: Accessible.Pane
                                Accessible.name: qsTr("Markdown preview")
                                Keys.onPageDownPressed: contentY =
                                    Math.min(contentHeight - height,
                                             contentY + height * 0.9)
                                Keys.onPageUpPressed: contentY =
                                    Math.max(0, contentY - height * 0.9)
                                Keys.onHomePressed: contentY = 0
                                Keys.onEndPressed: contentY =
                                    Math.max(0, contentHeight - height)
                        TextEdit { id: previewText
                               readOnly: true; selectByMouse: true
                               activeFocusOnTab: true
                               Accessible.role: Accessible.StaticText
                               Accessible.name: qsTr("Markdown preview text")
                               selectionColor: Theme.selection
                               selectedTextColor: Theme.text
                               x: 28; y: 28
                               width: parent.width - 56
                               textFormat: TextEdit.MarkdownText
                               text: editor.text
                               wrapMode: Text.Wrap
                               color: Theme.text
                               font.family: Theme.font
                               font.pixelSize: win.fontSize
                               onLinkActivated: function(link) {
                                   var r = Doc.openLink(link)
                                   if (!r.ok && win.current >= 0)
                                       win.setStatus(win.current,
                                           qsTr("could not open link: %1")
                                               .arg(r.error)) } }
                    GlassScrollBar { target: previewFlick
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom } } } }
                Row { x: 12; width: parent.width - 24; height: 20; spacing: 16
                    Text { id: selText
                           visible: editor.selectionEnd
                                        > editor.selectionStart
                           color: Theme.accentText; font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           text: qsTr("%1 selected")
                               .arg(editor.selectionEnd
                                    - editor.selectionStart) }
                    Rectangle { id: lineColBtn
                           width: lineColText.implicitWidth + 16
                           height: 20; radius: 10
                           anchors.verticalCenter: parent.verticalCenter
                           color: activeFocus ? Theme.selection
                                  : lineColArea.containsMouse
                                    ? Theme.hover : "transparent"
                           Behavior on color { ColorAnimation {
                               duration: Theme.hoverMs } }
                           border.width: activeFocus ? 1 : 0
                           border.color: Theme.focusRing
                           activeFocusOnTab: true
                        Keys.onSpacePressed: win.openGoTo()
                        Keys.onReturnPressed: win.openGoTo()
                        Keys.onEnterPressed: win.openGoTo()
                        Text { id: lineColText
                               anchors.centerIn: parent
                               color: lineColBtn.activeFocus
                                      ? Theme.accentText : Theme.muted
                               font.family: Theme.monoFont
                               font.pixelSize: Theme.subhead
                               text: win.cursorLineCol() }
                        MouseArea { id: lineColArea; anchors.fill: parent
                                    hoverEnabled: true
                                    cursorShape: Qt.PointingHandCursor
                            onClicked: win.openGoTo() }
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Go to line")
                        Accessible.focusable: true
                        Accessible.onPressAction: win.openGoTo() }
                    Text { color: win.doc && win.doc.dirty
                               ? Theme.accentText : Theme.muted
                           font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           elide: Text.ElideRight
                           // Subtract every visible sibling +
                           // its spacing, or the selection
                           // count pushed status off-row.
                           // Counts/language/format live in
                           // Statistics + Encoding menus; the
                           // face keeps status + Ln/Col only.
                           width: Math.max(60, parent.width
                               - lineColBtn.width
                               - (selText.visible ? selText.width + 16 : 0)
                               - 32)
                           text: win.doc ? win.doc.status
                                         + (win.doc.dirty
                                            ? qsTr(" · unsaved") : "") : "" } } }

            // Find & replace — floating glass capsule.
            Rectangle { z: 29; anchors.fill: findCapsule
                        anchors.topMargin: 6; anchors.bottomMargin: -6
                        radius: findCapsule.radius + 2
                        color: Theme.shadowSoft
                        opacity: Theme.reduceTransparency ? 0
                                 : findCapsule.opacity * 0.55
                        visible: findCapsule.visible }
            Rectangle { id: findCapsule
                        enabled: win.findOpen
                        visible: opacity > 0.01; z: 30
                        opacity: win.findOpen ? 1 : 0
                        scale: win.findOpen || Theme.reduceMotion ? 1 : Theme.popoverScaleFrom
                        Behavior on opacity { NumberAnimation {
                            duration: Theme.fadeMs } }
                        Behavior on scale { NumberAnimation {
                            duration: Theme.springMs
                            easing.type: Easing.OutCubic } }
                        anchors.top: parent.top
                        anchors.topMargin: Theme.toolbarHeight + 48
                                           + (win.findOpen ? 0 : -8)
                        Behavior on anchors.topMargin { NumberAnimation {
                            duration: Theme.springMs
                            easing.type: Easing.OutCubic } }
                        anchors.horizontalCenter: parent.horizontalCenter
                        // Responsive: the single row needs ~654px
                        // even shrunk, but mainArea is ~472px at
                        // the 720 minimum with the sidebar open --
                        // the capsule used to overflow both edges
                        // with controls clipped unreachable. Cap
                        // to the pane and let the Flow wrap the
                        // control group onto a second line; the
                        // capsule grows taller, radius softens.
                        readonly property bool findCompact:
                            mainArea.width < 680
                        // Explicit tiers (not implicitWidth: the
                        // Flow's width derives from the capsule,
                        // so implicit would loop): full 820,
                        // shrunk-fields 654, wrapped 392.
                        width: Math.min(mainArea.width - 24,
                            findCompact ? 392
                            : mainArea.width < 840 ? 654 : 820)
                        height: findRow.implicitHeight + 16
                        radius: findCompact ? 18 : 23
                        Behavior on width { NumberAnimation {
                            duration: Theme.springMs
                            easing.type: Easing.OutCubic } }
                        Behavior on height { NumberAnimation {
                            duration: Theme.springMs
                            easing.type: Easing.OutCubic } }
                        color: Theme.sidebarGlass
                        border.color: Theme.hairline; border.width: 1
                // Specular top edge (GlassPanel grammar); gone
                // under Reduce Transparency, where the capsule
                // is near-opaque with a firmer border instead.
                Rectangle { anchors.top: parent.top; anchors.topMargin: 1
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: Theme.specularInset
                            anchors.rightMargin: Theme.specularInset
                            height: Theme.hairlineWidth
                            color: Theme.specular
                            opacity: Theme.reduceTransparency ? 0 : 0.55 }
                Flow { id: findRow; anchors.centerIn: parent; spacing: 8
                    // Wrap width = capsule interior; in wide
                    // mode everything fits on one line as before.
                    width: findCapsule.width - 16
                    GlassTextField { id: findField
                                     width: findCapsule.findCompact ? 104
                                          : mainArea.width < 840 ? 92 : 132
                                     placeholder: qsTr("Find")
                                     onTextChanged: win.refreshFindStatus()
                                     onAccepted: win.findNext(false) }
                    GlassTextField { id: replaceField
                                     width: findCapsule.findCompact ? 104
                                          : mainArea.width < 840 ? 92 : 132
                                     placeholder: qsTr("Replace with")
                                     onTextChanged: win.refreshFindStatus() }
                    // Status ("Not found") must not vanish at
                    // narrow width: it shrinks, never hides.
                    Text { width: findCapsule.findCompact ? 120
                                : mainArea.width < 840 ? 64 : 150
                           height: Theme.iconButtonH
                           verticalAlignment: Text.AlignVCenter
                           elide: Text.ElideRight
                           horizontalAlignment: Text.AlignHCenter
                           text: win.findStatus; color: Theme.muted
                           font.family: Theme.font
                           font.pixelSize: Theme.callout }
                    GlassGroup {
                        GlassIconButton { icon: "chevron-left"
                                          label: qsTr("Previous match")
                            onClicked: win.findNext(true) }
                        GlassIconButton { icon: "chevron-right"
                                          label: qsTr("Next match")
                            onClicked: win.findNext(false) }
                        GlassIconButton { icon: "edit"; label: qsTr("Replace")
                            onClicked: win.replaceOne() }
                        GlassIconButton { icon: "repeat"
                                          label: qsTr("Replace all")
                            onClicked: win.replaceAll() }
                        FindToggle { label: qsTr("Aa")
                                     accessibleName: qsTr("Match case")
                                     checked: win.matchCase
                            onToggled: { win.matchCase = !win.matchCase
                                         win.refreshFindStatus() } }
                        FindToggle { label: ".*"
                                     accessibleName: qsTr("Regular expression")
                                     checked: win.useRegex
                            onToggled: { win.useRegex = !win.useRegex
                                         win.refreshFindStatus() } }
                        FindToggle { label: qsTr("W")
                                     accessibleName: qsTr("Whole word")
                                     checked: win.wholeWord
                            onToggled: { win.wholeWord = !win.wholeWord
                                         win.refreshFindStatus() } }
                        FindToggle { label: qsTr("Sel")
                                     accessibleName: qsTr("Find in selection")
                                     checked: win.findInSelection
                            onToggled: {
                                if (win.findInSelection) {
                                    win.findInSelection = false
                                } else if (editor.selectionEnd
                                           > editor.selectionStart) {
                                    win.findScopeStart =
                                        editor.selectionStart
                                    win.findScopeEnd =
                                        editor.selectionEnd
                                    win.findInSelection = true
                                } else {
                                    win.findStatus = qsTr(
                                        "select text first, then Sel")
                                    return }
                                win.refreshFindStatus() } }
                        FindToggle { label: qsTr("Tabs")
                                     accessibleName: qsTr("Find in all tabs")
                                     checked: win.findAllTabs
                            onToggled: { win.findAllTabs = !win.findAllTabs
                                         if (win.findAllTabs)
                                             win.findInSelection = false
                                         win.refreshFindStatus() } }
                        GlassIconButton { icon: "x"; label: qsTr("Close find")
                            onClicked: { win.findOpen = false
                                         editor.forceActiveFocus() } } } } }

            // Go to Line — floating glass capsule (Ctrl+G, or
            // click Ln/Col). Same motion grammar as Find.
            Rectangle { z: 29; anchors.fill: gotoCapsule
                        anchors.topMargin: 6; anchors.bottomMargin: -6
                        radius: gotoCapsule.radius + 2
                        color: Theme.shadowSoft
                        opacity: Theme.reduceTransparency ? 0
                                 : gotoCapsule.opacity * 0.55
                        visible: gotoCapsule.visible }
            Rectangle { id: gotoCapsule
                        enabled: win.gotoOpen
                        visible: opacity > 0.01; z: 30
                        opacity: win.gotoOpen ? 1 : 0
                        scale: win.gotoOpen || Theme.reduceMotion ? 1 : Theme.popoverScaleFrom
                        Behavior on opacity { NumberAnimation {
                            duration: Theme.fadeMs } }
                        Behavior on scale { NumberAnimation {
                            duration: Theme.springMs
                            easing.type: Easing.OutCubic } }
                        anchors.top: parent.top
                        anchors.topMargin: Theme.toolbarHeight + 48
                                           + (win.gotoOpen ? 0 : -8)
                        Behavior on anchors.topMargin { NumberAnimation {
                            duration: Theme.springMs
                            easing.type: Easing.OutCubic } }
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: gotoRow.implicitWidth + 16; height: 46; radius: 23
                        Behavior on width { NumberAnimation {
                            duration: Theme.springMs
                            easing.type: Easing.OutCubic } }
                        color: Theme.sidebarGlass
                        border.color: Theme.hairline; border.width: 1
                // Specular top edge (GlassPanel grammar); gone
                // under Reduce Transparency, where the capsule
                // is near-opaque with a firmer border instead.
                Rectangle { anchors.top: parent.top; anchors.topMargin: 1
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: Theme.specularInset
                            anchors.rightMargin: Theme.specularInset
                            height: Theme.hairlineWidth
                            color: Theme.specular
                            opacity: Theme.reduceTransparency ? 0 : 0.55 }
                Row { id: gotoRow; anchors.centerIn: parent; spacing: 8
                    Text { text: qsTr("Go to line"); color: Theme.text
                           font.family: Theme.font
                           font.pixelSize: Theme.callout
                           font.weight: Font.DemiBold
                           anchors.verticalCenter: parent.verticalCenter }
                    GlassTextField { id: gotoField; width: 110
                                     placeholder: qsTr("Line[:column]")
                                     anchors.verticalCenter: parent.verticalCenter
                                     onAccepted: win.goToLine() }
                    // Same: a goto error hidden at minimum width
                    // reads as "nothing happened".
                    Text { width: mainArea.width < 640 ? 110 : 260
                           elide: Text.ElideRight
                           text: win.gotoStatus; color: Theme.muted
                           font.family: Theme.font
                           font.pixelSize: Theme.callout
                           anchors.verticalCenter: parent.verticalCenter }
                    GlassGroup { anchors.verticalCenter: parent.verticalCenter
                        GlassIconButton { icon: "chevron-right"
                                          label: qsTr("Go")
                            onClicked: win.goToLine() }
                        GlassIconButton { icon: "x"
                                          label: qsTr("Close go to line")
                            onClicked: { win.gotoOpen = false
                                         editor.forceActiveFocus() } } } } }

            // Tools capsule — on demand only (toolbar "more"),
            // floating over the editor while open.
            Rectangle { z: 19; anchors.fill: formatCapsule
                        visible: formatCapsule.visible
                        anchors.margins: -2
                        anchors.topMargin: 4; anchors.bottomMargin: -6
                        radius: formatCapsule.radius + 2
                        color: Theme.shadowSoft
                        opacity: Theme.reduceTransparency ? 0 : 0.55 }
            Rectangle { id: formatCapsule; z: 20
                        visible: opacity > 0.01
                        opacity: win.toolsOpen ? 1 : 0
                        Behavior on opacity { NumberAnimation {
                            duration: Theme.reduceMotion ? 0
                                      : Theme.fadeMs
                            easing.type: Easing.OutCubic } }
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom; anchors.bottomMargin: 40
                        // Same overflow class as Find: ~482px of
                        // groups vs ~472px pane at minimum width
                        // with sidebar -- wrap to two lines
                        // instead of clipping the end groups.
                        readonly property bool formatCompact:
                            mainArea.width < 500
                        width: Math.min(mainArea.width - 24,
                            formatCompact ? 420
                            : mainArea.width < 640 ? 482 : 530)
                        height: formatRow.implicitHeight + 10
                        radius: formatCompact ? 18 : 21
                        Behavior on width { NumberAnimation {
                            duration: Theme.springMs
                            easing.type: Easing.OutCubic } }
                        Behavior on height { NumberAnimation {
                            duration: Theme.springMs
                            easing.type: Easing.OutCubic } }
                        color: Theme.sidebarGlass
                        border.color: Theme.hairline; border.width: 1
                // Specular top edge (GlassPanel grammar); gone
                // under Reduce Transparency, where the capsule
                // is near-opaque with a firmer border instead.
                Rectangle { anchors.top: parent.top; anchors.topMargin: 1
                            anchors.left: parent.left
                            anchors.right: parent.right
                            anchors.leftMargin: Theme.specularInset
                            anchors.rightMargin: Theme.specularInset
                            height: Theme.hairlineWidth
                            color: Theme.specular
                            opacity: Theme.reduceTransparency ? 0 : 0.55 }
                Flow { id: formatRow; anchors.centerIn: parent; spacing: 8
                    width: formatCapsule.width - 16
                    GlassGroup {
                        GlassIconButton { toolTipAbove: true; icon: "list"; label: qsTr("Wrap lines")
                                          selected: win.wrap
                            onClicked: { win.wrap = !win.wrap
                                Doc.setSetting("wrap", win.wrap ? "1" : "0") } }
                        GlassIconButton { toolTipAbove: true; icon: "font"
                                          label: qsTr("Monospaced")
                                          selected: win.mono
                            onClicked: { win.mono = !win.mono
                                Doc.setSetting("mono", win.mono ? "1" : "0") } } }
                    GlassGroup {
                        GlassIconButton { toolTipAbove: true; id: sortButton; icon: "sort"
                                          label: qsTr("Lines")
                            onClicked: {
                                var p = sortButton.mapToItem(null, 0, 0)
                                sortMenu.openAt(p.x,
                                    p.y - sortMenu.menuHeight - 6) } }
                        GlassIconButton { toolTipAbove: true; id: transformButton; icon: "edit"
                                          label: qsTr("Transform")
                            onClicked: {
                                var p = transformButton.mapToItem(null, 0, 0)
                                transformMenu.openAt(p.x,
                                    p.y - transformMenu.menuHeight - 6) } }
                        GlassIconButton { toolTipAbove: true; id: cleanupButton; icon: "wrench"
                                          label: qsTr("Clean up")
                            onClicked: {
                                var p = cleanupButton.mapToItem(null, 0, 0)
                                cleanupMenu.openAt(p.x,
                                    p.y - cleanupMenu.menuHeight - 6) } }
                        GlassIconButton { toolTipAbove: true; id: encodingButton; icon: "globe"
                                          label: qsTr("Encoding and line endings")
                            onClicked: {
                                var p = encodingButton.mapToItem(null, 0, 0)
                                encodingMenu.openAt(p.x,
                                    p.y - encodingMenu.menuHeight - 6) } }
                        GlassIconButton { toolTipAbove: true; id: convertButton
                                          icon: "repeat"
                                          label: qsTr("Convert")
                            onClicked: {
                                var p = convertButton.mapToItem(null, 0, 0)
                                convertMenu.openAt(p.x,
                                    p.y - convertMenu.menuHeight - 6) } }
                        GlassIconButton { toolTipAbove: true; icon: "note"
                                          label: qsTr("Statistics")
                            onClicked: win.openStats() }
                        GlassIconButton { toolTipAbove: true; icon: "eye"
                                          label: qsTr("Markdown preview")
                                          selected: win.previewOpen
                            onClicked: win.previewOpen = !win.previewOpen }
                        GlassIconButton { toolTipAbove: true; id: toolsButton; icon: "more"
                                          label: qsTr("Tools")
                            onClicked: {
                                var p = toolsButton.mapToItem(null, 0, 0)
                                toolsMenu.openAt(p.x,
                                    p.y - toolsMenu.menuHeight - 6) } } }
                    GlassGroup {
                        GlassIconButton { toolTipAbove: true; icon: "minus"; label: qsTr("Smaller text")
                            enabled: win.fontSize > 11
                            onClicked: win.setFontSize(win.fontSize - 1) }
                        GlassIconButton { toolTipAbove: true; icon: "plus"; label: qsTr("Larger text")
                            enabled: win.fontSize < 20
                            onClicked: win.setFontSize(win.fontSize + 1) } }
                    Text { visible: mainArea.width >= 640
                           text: win.fontSize; color: Theme.muted
                           font.family: Theme.monoFont
                           font.pixelSize: Theme.callout
                           height: Theme.iconButtonH
                           verticalAlignment: Text.AlignVCenter } } }
        }
    }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+O"; onActivated: win.openDialogFor() }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+S"; onActivated: win.saveCurrent() }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+Shift+S"
               onActivated: win.saveAsDialogFor() }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+Z"; onActivated: win.undoEdit() }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+Shift+Z"; onActivated: win.redoEdit() }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+Y"; onActivated: win.redoEdit() }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+T"
               onActivated: { win.stash(); win.newTab(win.untitledPath(), "") } }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+W"; onActivated: win.closeTab(win.current) }
    Shortcut { enabled: !win.sheetOpen; sequence: "Ctrl+F"
               onActivated: {
                   // Open but unfocused: refocus+select (macOS),
                   // never close; toggle only from the field.
                   if (!win.findOpen || !findField.activeFocus) {
                       win.findOpen = true
                       findField.forceActiveFocus()
                       findField.selectAll()
                   } else { win.findOpen = false
                            editor.forceActiveFocus() } } }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+G"; onActivated: win.openGoTo() }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+Shift+A"
               onActivated: win.sortLines(false) }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+Shift+D"
               onActivated: win.sortLines(true) }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Alt+Up"; onActivated: win.moveLines("up") }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Alt+Down"; onActivated: win.moveLines("down") }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Alt+Shift+Up"
               onActivated: win.moveLines("duplicate-up") }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Alt+Shift+Down"
               onActivated: win.moveLines("duplicate-down") }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+Shift+T"
               onActivated: win.reopenClosedTab() }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+PageDown"
               onActivated: win.switchTo(
                   (win.current + 1) % Math.max(1, win.docs.length)) }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+PageUp"
               onActivated: win.switchTo(
                   (win.current - 1 + win.docs.length)
                   % Math.max(1, win.docs.length)) }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+0"; onActivated: win.setFontSize(13) }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+L"; onActivated: win.selectLine() }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+Shift+K"
               onActivated: win.applyTransform("delete-line",
                   qsTr("deleted line"), qsTr("nothing to delete")) }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Alt+Shift+D"
               onActivated: win.duplicateSelection() }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+]"
               onActivated: win.applyTransform("indent",
                   qsTr("indented"), qsTr("nothing to indent")) }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+["
               onActivated: win.applyTransform("outdent",
                   qsTr("outdented"), qsTr("nothing to outdent")) }
    Shortcut { sequence: "Escape"
               enabled: win.findOpen || win.gotoOpen || win.toolsOpen
               onActivated: { win.findOpen = false; win.gotoOpen = false
                              win.toolsOpen = false
                              editor.forceActiveFocus() } }
    Shortcut { enabled: !win.sheetOpen; sequence: "Ctrl+,"
               onActivated: prefsSheet.open() }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+F2"; onActivated: win.toggleBookmark() }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "F2"; onActivated: win.gotoBookmark(false) }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Shift+F2"; onActivated: win.gotoBookmark(true) }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+Shift+M"
               onActivated: win.previewOpen = !win.previewOpen }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Alt+="
               onActivated: win.applyDepth("increment",
                   qsTr("incremented number"), 1) }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Alt+-"
               onActivated: win.applyDepth("decrement",
                   qsTr("decremented number"), 1) }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+P"; onActivated: win.printDoc() }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+/"; onActivated: win.toggleComment() }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Alt+Shift+Right"
               onActivated: win.expandSelectionStep() }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+Shift+\\"
               onActivated: win.gotoMatchingBracket() }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+Shift+PageDown"
               onActivated: win.moveTab(1) }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+Shift+PageUp"
               onActivated: win.moveTab(-1) }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+Down"
               onActivated: win.jumpParagraph(true) }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+Up"
               onActivated: win.jumpParagraph(false) }

    // Platform file dialogs (portal chooser where the session
    // provides one; Qt's own dialog otherwise — never a typed
    // path as the only route). Open takes several files, one
    // tab each; Save As seeds the current name and defaults a
    // missing extension to .txt.
    FileDialog { id: openDialog; title: qsTr("Open")
                 fileMode: FileDialog.OpenFiles
                 nameFilters: Doc.dialogNameFilters()
        onAccepted: win.openUrls(selectedFiles) }
    FileDialog { id: pdfDialog; title: qsTr("Export as PDF")
                 fileMode: FileDialog.SaveFile
                 defaultSuffix: "pdf"
                 nameFilters: [qsTr("PDF (*.pdf)")]
        onAccepted: win.exportPdfUrl(selectedFile) }
    FileDialog { id: saveDialog; title: qsTr("Save As")
                 fileMode: FileDialog.SaveFile
                 defaultSuffix: "txt"
                 nameFilters: Doc.dialogNameFilters()
        onAccepted: win.saveAsUrl(selectedFile) }

    // Lines menu (format capsule): move / duplicate / sort.
    // Labels name the scope the backend will use — the cursor
    // line, the selected lines, or (sort only) the whole
    // document when nothing is selected.
    GlassContextMenu { id: sortMenu
        model: [
            { label: editor.selectionStart !== editor.selectionEnd
                  ? qsTr("Move Selected Lines Up")
                  : qsTr("Move Line Up"),
              id: "up", shortcut: "Alt+Up" },
            { label: editor.selectionStart !== editor.selectionEnd
                  ? qsTr("Move Selected Lines Down")
                  : qsTr("Move Line Down"),
              id: "down", shortcut: "Alt+Down" },
            { label: editor.selectionStart !== editor.selectionEnd
                  ? qsTr("Duplicate Selected Lines")
                  : qsTr("Duplicate Line"),
              id: "duplicate-down", shortcut: "Alt+Shift+Down" },
            { label: editor.selectionStart !== editor.selectionEnd
                  ? qsTr("Sort Selected Lines Ascending")
                  : qsTr("Sort All Lines Ascending"),
              id: "asc", shortcut: "Ctrl+Shift+A" },
            { label: editor.selectionStart !== editor.selectionEnd
                  ? qsTr("Sort Selected Lines Descending")
                  : qsTr("Sort All Lines Descending"),
              id: "desc", shortcut: "Ctrl+Shift+D" },
            { label: qsTr("Sort and Remove Duplicates"),
              id: "sort-unique" },
            { label: qsTr("Sort by Line Length"), id: "sort-length" },
            { label: qsTr("Sort by Last Word"), id: "sort-last-word" },
            { label: qsTr("Sort by First Number"),
              id: "sort-numeric" },
            { label: qsTr("Sort by First Number, Descending"),
              id: "sort-numeric-desc" },
            { label: qsTr("Shuffle Lines"), id: "shuffle-lines" },
            { separator: true },
            { label: qsTr("Sort Paragraphs Ascending"),
              id: "sort-paragraphs" },
            { label: qsTr("Sort Paragraphs Descending"),
              id: "sort-paragraphs-desc" },
            { label: qsTr("Move Paragraph Up"),
              id: "move-paragraph-up" },
            { label: qsTr("Move Paragraph Down"),
              id: "move-paragraph-down" },
            { label: qsTr("Next Paragraph"), id: "paragraph-next",
              shortcut: "Ctrl+Down" },
            { label: qsTr("Previous Paragraph"),
              id: "paragraph-prev", shortcut: "Ctrl+Up" },
            { separator: true },
            { label: qsTr("Number Lines"), id: "number-lines" },
            { label: qsTr("Remove Line Numbers"),
              id: "strip-line-numbers" },
            { label: qsTr("Align Equals Signs"), id: "align-equals" },
            { separator: true },
            { label: qsTr("Expand Selection"), id: "expand-selection",
              shortcut: "Alt+Shift+Right" },
            { label: qsTr("Go to Matching Bracket"),
              id: "matching-bracket", shortcut: "Ctrl+Shift+\\" },
            { label: qsTr("Go to 25% of Document"), id: "goto-25" },
            { label: qsTr("Go to 50% of Document"), id: "goto-50" },
            { label: qsTr("Go to 75% of Document"), id: "goto-75" },
            { separator: true },
            { label: qsTr("Toggle Bookmark"), id: "bookmark",
              shortcut: "Ctrl+F2" },
            { label: qsTr("Next Bookmark"), id: "bookmark-next",
              shortcut: "F2" },
            { label: qsTr("Previous Bookmark"), id: "bookmark-prev",
              shortcut: "Shift+F2" } ]
        onTriggered: function(index, id) {
            if (id === "asc" || id === "desc")
                win.sortLines(id === "desc")
            else if (id === "sort-unique" || id === "sort-length")
                win.applyDepth(id, id === "sort-unique"
                    ? qsTr("sorted, duplicates removed")
                    : qsTr("sorted by line length"), 0)
            else if (id === "sort-numeric"
                    || id === "sort-numeric-desc")
                win.applyDepth3(id, id === "sort-numeric"
                    ? qsTr("sorted by first number")
                    : qsTr("sorted by first number, descending"),
                    0, "")
            else if (id === "sort-paragraphs"
                    || id === "sort-paragraphs-desc"
                    || id === "move-paragraph-up"
                    || id === "move-paragraph-down")
                win.applyDepth4(id,
                    { "sort-paragraphs": qsTr("sorted paragraphs"),
                      "sort-paragraphs-desc":
                          qsTr("sorted paragraphs descending"),
                      "move-paragraph-up": qsTr("moved paragraph up"),
                      "move-paragraph-down":
                          qsTr("moved paragraph down") }[id],
                    id.indexOf("move-") === 0
                        ? qsTr("no paragraph that way — nothing moved")
                        : qsTr("paragraphs already in that order"))
            else if (id === "paragraph-next") win.jumpParagraph(true)
            else if (id === "paragraph-prev") win.jumpParagraph(false)
            else if (id.indexOf("goto-") === 0)
                win.goToPercent(parseInt(id.substring(5)))
            else if (id === "expand-selection")
                win.expandSelectionStep()
            else if (id === "matching-bracket")
                win.gotoMatchingBracket()
            else if (id === "sort-last-word"
                    || id === "shuffle-lines"
                    || id === "number-lines"
                    || id === "strip-line-numbers"
                    || id === "align-equals")
                win.applyDepth2(id,
                    { "sort-last-word": qsTr("sorted by last word"),
                      "shuffle-lines": qsTr("shuffled lines"),
                      "number-lines": qsTr("numbered lines"),
                      "strip-line-numbers":
                          qsTr("removed line numbers"),
                      "align-equals": qsTr("aligned equals signs") }[id],
                    id === "shuffle-lines"
                        ? Math.floor(Math.random() * 1000000000) : 0, "")
            else if (id === "bookmark") win.toggleBookmark()
            else if (id === "bookmark-next") win.gotoBookmark(false)
            else if (id === "bookmark-prev") win.gotoBookmark(true)
            else win.moveLines(id) } }

    // Transform menu: case (selection, else word at cursor),
    // join, duplicate selection, delete/select line, insert
    // date & time. Labels name the scope the backend uses.
    GlassContextMenu { id: transformMenu
        model: [
            { label: editor.selectionStart !== editor.selectionEnd
                  ? qsTr("Make Uppercase") : qsTr("Make Word Uppercase"),
              id: "upper" },
            { label: editor.selectionStart !== editor.selectionEnd
                  ? qsTr("Make Lowercase") : qsTr("Make Word Lowercase"),
              id: "lower" },
            { label: qsTr("Title Case"), id: "title" },
            { label: qsTr("Smart Title Case"), id: "smart-title" },
            { label: qsTr("Sentence Case"), id: "sentence" },
            { label: qsTr("Invert Case"), id: "invert-case" },
            { label: qsTr("Capitalise Each Line"),
              id: "capitalise-lines" },
            { label: qsTr("Split Sentences onto Lines"),
              id: "split-sentences" },
            { separator: true },
            { label: editor.selectionStart !== editor.selectionEnd
                  ? qsTr("Join Selected Lines")
                  : qsTr("Join with Next Line"),
              id: "join" },
            { label: qsTr("Duplicate Selection"), id: "duplicate",
              shortcut: "Alt+Shift+D" },
            { label: qsTr("Delete Line"), id: "delete-line",
              shortcut: "Ctrl+Shift+K" },
            { label: qsTr("Select Line"), id: "select-line",
              shortcut: "Ctrl+L" },
            { separator: true },
            { label: qsTr("Increment Number"), id: "increment",
              shortcut: "Alt+=" },
            { label: qsTr("Decrement Number"), id: "decrement",
              shortcut: "Alt+-" },
            { label: qsTr("Reverse Selection"), id: "reverse-selection" },
            { separator: true },
            { label: qsTr("Toggle Comment"), id: "comment",
              shortcut: "Ctrl+/" },
            { label: qsTr("Toggle Quote (>)"), id: "quote-toggle" },
            { label: qsTr("Quote / Unquote Lines"),
              id: "quote-lines" },
            { label: qsTr("Reverse Word Order"), id: "reverse-words" },
            { label: qsTr("Surround with ( )"), id: "surround-parens" },
            { label: qsTr("Surround with \" \""), id: "surround-quotes" },
            { label: qsTr("Surround with ** **"), id: "surround-bold" },
            { label: qsTr("Surround with ` `"), id: "surround-code" },
            { separator: true },
            { label: qsTr("Insert Date & Time"), id: "datetime" },
            { label: qsTr("Insert Date"), id: "insert-date" },
            { label: qsTr("Insert ISO Timestamp"), id: "insert-iso" },
            { label: qsTr("Insert UUID"), id: "uuid" },
            { label: qsTr("Insert Lorem Ipsum"), id: "lorem" },
            { label: qsTr("Insert 3 Lorem Paragraphs"),
              id: "lorem-3" },
            { label: qsTr("Insert Password (16 Characters)"),
              id: "password" },
            { separator: true },
            { label: qsTr("Insert File Name"), id: "insert-name" },
            { label: qsTr("Insert File Path"), id: "insert-path" },
            { label: qsTr("Insert Time"), id: "insert-time" },
            { label: qsTr("Insert Long Date"),
              id: "insert-long-date" } ]
        onTriggered: function(index, id) {
            if (id === "increment" || id === "decrement"
                    || id === "reverse-selection")
                win.applyDepth(id, { "increment":
                        qsTr("incremented number"),
                    "decrement": qsTr("decremented number"),
                    "reverse-selection":
                        qsTr("reversed selection") }[id], 1)
            else if (id === "quote-lines" || id === "reverse-words")
                win.applyDepth4(id, id === "quote-lines"
                    ? qsTr("toggled line quotes")
                    : qsTr("reversed word order"),
                    qsTr("nothing to change"))
            else if (id === "insert-name")
                win.insertText(win.doc ? win.baseName(win.doc.path) : "",
                               qsTr("inserted file name"))
            else if (id === "insert-path")
                win.insertText(win.doc ? win.doc.path : "",
                               qsTr("inserted file path"))
            else if (id === "insert-time")
                win.insertText(Qt.formatDateTime(new Date(),
                                                 "HH:mm:ss"),
                               qsTr("inserted time"))
            else if (id === "insert-long-date")
                win.insertText(Qt.formatDateTime(new Date(),
                                                 "dddd, d MMMM yyyy"),
                               qsTr("inserted long date"))
            else if (id === "comment") win.toggleComment()
            else if (id === "quote-toggle")
                win.applyDepth2(id, qsTr("toggled quote"), 0, "")
            else if (id.indexOf("surround-") === 0)
                win.applyDepth2("surround", qsTr("surrounded"), 0,
                    { "surround-parens": "(|)",
                      "surround-quotes": "\"|\"",
                      "surround-bold": "**|**",
                      "surround-code": "`|`" }[id])
            else if (id === "smart-title" || id === "invert-case"
                    || id === "capitalise-lines"
                    || id === "split-sentences")
                win.applyDepth3(id,
                    { "smart-title": qsTr("smart title case applied"),
                      "invert-case": qsTr("case inverted"),
                      "capitalise-lines":
                          qsTr("capitalised each line"),
                      "split-sentences":
                          qsTr("split sentences onto lines") }[id],
                    0, "")
            else if (id === "insert-date")
                win.insertText(Qt.formatDateTime(new Date(),
                                                 "yyyy-MM-dd"),
                               qsTr("inserted date"))
            else if (id === "insert-iso")
                win.insertText(new Date().toISOString(),
                               qsTr("inserted ISO timestamp"))
            else if (id === "lorem-3")
                win.insertText(Doc.loremParagraphs(3),
                               qsTr("inserted 3 lorem paragraphs"))
            else if (id === "password") win.insertPassword()
            else if (id === "uuid")
                win.insertText(Doc.newUuid(), qsTr("inserted UUID"))
            else if (id === "lorem")
                win.insertText(Doc.loremIpsum(),
                               qsTr("inserted lorem ipsum"))
            else if (id === "duplicate") win.duplicateSelection()
            else if (id === "select-line") win.selectLine()
            else if (id === "datetime") win.insertDateTime()
            else win.applyTransform(id,
                { "upper": qsTr("made uppercase"),
                  "lower": qsTr("made lowercase"),
                  "title": qsTr("title case applied"),
                  "sentence": qsTr("sentence case applied"),
                  "join": qsTr("joined lines"),
                  "delete-line": qsTr("deleted line") }[id]
                    || qsTr("transformed"),
                id === "join" ? qsTr("no next line to join")
                    : qsTr("nothing to transform")) } }

    // Cleanup menu: whitespace and line hygiene. No selection
    // means the whole document; labels say so.
    GlassContextMenu { id: cleanupMenu
        model: [
            { label: editor.selectionStart !== editor.selectionEnd
                  ? qsTr("Trim Trailing Whitespace in Selection")
                  : qsTr("Trim Trailing Whitespace"),
              id: "trim-trailing" },
            { label: qsTr("Tabs to Spaces (2)"),
              id: "tabs-to-spaces-2" },
            { label: qsTr("Tabs to Spaces (4)"),
              id: "tabs-to-spaces-4" },
            { label: qsTr("Tabs to Spaces (8)"),
              id: "tabs-to-spaces-8" },
            { label: qsTr("Leading Spaces to Tabs (%1)").arg(win.tabWidth),
              id: "spaces-to-tabs" },
            { separator: true },
            { label: qsTr("Remove Duplicate Lines"), id: "unique" },
            { label: qsTr("Squeeze Blank Lines"), id: "squeeze-blank" },
            { label: qsTr("Remove Blank Lines"), id: "remove-blank" },
            { label: qsTr("Reverse Lines"), id: "reverse" },
            { separator: true },
            { label: qsTr("Indent"), id: "indent", shortcut: "Ctrl+]" },
            { label: qsTr("Outdent"), id: "outdent", shortcut: "Ctrl+[" },
            { label: qsTr("Ensure Final Newline"), id: "final-newline" },
            { separator: true },
            { label: editor.selectionStart !== editor.selectionEnd
                  ? qsTr("Wrap Selected Lines at 72")
                  : qsTr("Wrap Paragraph at 72"),
              id: "wrap-paragraph" },
            { label: editor.selectionStart !== editor.selectionEnd
                  ? qsTr("Unwrap Selected Lines")
                  : qsTr("Unwrap Paragraph"),
              id: "unwrap-paragraph" },
            { label: qsTr("Collapse Repeated Spaces"),
              id: "collapse-spaces" },
            { separator: true },
            { label: qsTr("Remove Duplicate Paragraphs"),
              id: "dedupe-paragraphs" },
            { label: qsTr("Number Paragraphs"),
              id: "number-paragraphs" },
            { label: qsTr("Make Bulleted List (- )"),
              id: "bullet-lines" },
            { label: qsTr("Add Semicolons to Lines"),
              id: "semicolon-lines" },
            { label: qsTr("Strip Leading Whitespace"),
              id: "strip-leading" },
            { label: qsTr("Trim Blank Lines at Edges"),
              id: "trim-blank-edges" },
            { separator: true },
            { label: qsTr("Wrap at 80 Columns"), id: "wrap-80" },
            { label: qsTr("Wrap at 100 Columns"), id: "wrap-100" },
            { separator: true },
            { label: editor.selectionStart !== editor.selectionEnd
                  ? qsTr("Join Paragraphs in Selection")
                  : qsTr("Join Paragraphs"),
              id: "join-paragraphs" },
            { label: qsTr("Make Checklist (- [ ] )"),
              id: "checklist-lines" },
            { label: qsTr("Strip List Markers"),
              id: "strip-list-markers" },
            { label: qsTr("Trim Lines (Both Ends)"),
              id: "trim-lines" },
            { label: qsTr("Remove Duplicates, Keep Last"),
              id: "dedupe-keep-last" },
            { label: qsTr("Collapse Repeated Words"),
              id: "collapse-repeated-words" } ]
        onTriggered: function(index, id) {
            if (id.indexOf("tabs-to-spaces-") === 0) {
                var w = parseInt(id.substring(15))
                win.applyTransform("tabs-to-spaces",
                    qsTr("converted tabs to %1 spaces").arg(w),
                    qsTr("no tabs to convert"), w)
                return }
            if (id === "join-paragraphs"
                    || id === "checklist-lines"
                    || id === "strip-list-markers"
                    || id === "trim-lines"
                    || id === "dedupe-keep-last"
                    || id === "collapse-repeated-words") {
                win.applyDepth4(id,
                    { "join-paragraphs": qsTr("joined paragraphs"),
                      "checklist-lines": qsTr("made checklist"),
                      "strip-list-markers":
                          qsTr("stripped list markers"),
                      "trim-lines": qsTr("trimmed lines"),
                      "dedupe-keep-last":
                          qsTr("removed duplicates, kept last"),
                      "collapse-repeated-words":
                          qsTr("collapsed repeated words") }[id],
                    qsTr("already clean — nothing changed"))
                return }
            if (id === "dedupe-paragraphs"
                    || id === "number-paragraphs"
                    || id === "strip-leading"
                    || id === "trim-blank-edges") {
                win.applyDepth3(id,
                    { "dedupe-paragraphs":
                          qsTr("removed duplicate paragraphs"),
                      "number-paragraphs": qsTr("numbered paragraphs"),
                      "strip-leading":
                          qsTr("stripped leading whitespace"),
                      "trim-blank-edges":
                          qsTr("trimmed blank lines at edges") }[id],
                    0, "")
                return }
            if (id === "bullet-lines") {
                win.applyDepth3("prefix-lines",
                                qsTr("made bulleted list"), 0, "- ")
                return }
            if (id === "semicolon-lines") {
                win.applyDepth3("suffix-lines",
                                qsTr("added semicolons"), 0, ";")
                return }
            if (id === "wrap-80" || id === "wrap-100") {
                var width = id === "wrap-80" ? 80 : 100
                win.applyDepth3("wrap-column",
                                qsTr("wrapped at %1 columns")
                                    .arg(width), width, "")
                return }
            if (id === "collapse-spaces") {
                win.applyDepth2(id, qsTr("collapsed spaces"), 0, "")
                return }
            if (id === "wrap-paragraph" || id === "unwrap-paragraph") {
                win.applyDepth(id, id === "wrap-paragraph"
                    ? qsTr("wrapped at 72 columns")
                    : qsTr("unwrapped"), 72)
                return }
            win.applyTransform(id,
                { "trim-trailing": qsTr("trimmed trailing whitespace"),
                  "tabs-to-spaces": qsTr("converted tabs to spaces"),
                  "spaces-to-tabs": qsTr("converted leading spaces to tabs"),
                  "unique": qsTr("removed duplicate lines"),
                  "squeeze-blank": qsTr("squeezed blank lines"),
                  "remove-blank": qsTr("removed blank lines"),
                  "reverse": qsTr("reversed lines"),
                  "indent": qsTr("indented"),
                  "outdent": qsTr("outdented"),
                  "final-newline": qsTr("added final newline") }[id]
                    || qsTr("cleaned up"),
                qsTr("already clean — nothing changed")) } }

    // Tools menu: hash, spell, diff, extraction, checks,
    // preview, PDF, print, tab/document actions. Format and
    // codec conversions live in the Convert menu.
    GlassContextMenu { id: toolsMenu
        model: [
            { label: editor.selectionStart !== editor.selectionEnd
                  ? qsTr("Copy SHA-256 of Selection")
                  : qsTr("Copy SHA-256 of Document"),
              id: "hash" },
            { label: qsTr("Check Spelling…"), id: "spell" },
            { label: qsTr("Compare with File on Disk…"), id: "diff" },
            { label: qsTr("Extract Links, Emails & TODOs…"),
              id: "extract" },
            { label: qsTr("Check Brackets"), id: "brackets" },
            { label: qsTr("Detect Indentation"), id: "indent" },
            { label: qsTr("Count Occurrences of Selection"),
              id: "count-selection" },
            { label: qsTr("Copy Numbers Found"), id: "copy-numbers" },
            { label: qsTr("Copy Dates Found"), id: "copy-dates" },
            { label: qsTr("Copy Character Codes"),
              id: "char-codes" },
            { label: qsTr("Copy Word Counts (Top 50)"),
              id: "word-frequency" },
            { label: editor.selectionStart !== editor.selectionEnd
                  ? qsTr("Compare Selection with Clipboard…")
                  : qsTr("Compare Document with Clipboard…"),
              id: "compare-clipboard" },
            { separator: true },
            { label: editor.selectionStart !== editor.selectionEnd
                  ? qsTr("Copy MD5 of Selection")
                  : qsTr("Copy MD5 of Document"), id: "md5" },
            { label: editor.selectionStart !== editor.selectionEnd
                  ? qsTr("Copy SHA-1 of Selection")
                  : qsTr("Copy SHA-1 of Document"), id: "sha1" },
            { separator: true },
            { label: win.previewOpen ? qsTr("Hide Markdown Preview")
                                     : qsTr("Show Markdown Preview"),
              id: "preview", shortcut: "Ctrl+Shift+M" },
            { label: qsTr("Export as PDF…"), id: "pdf" },
            { label: qsTr("Print…"), id: "print",
              shortcut: "Ctrl+P" },
            { separator: true },
            { label: qsTr("Copy File Path"), id: "copy-path" },
            { label: qsTr("Copy File Name"), id: "copy-name" },
            { label: qsTr("Duplicate Tab"), id: "duplicate-tab" },
            { label: qsTr("Move Tab Left"), id: "tab-left",
              shortcut: "Ctrl+Shift+PageUp" },
            { label: qsTr("Move Tab Right"), id: "tab-right",
              shortcut: "Ctrl+Shift+PageDown" },
            { label: qsTr("Close Other Tabs"), id: "close-others" },
            { label: qsTr("Close Tabs to the Left"),
              id: "close-left" },
            { label: qsTr("Close Tabs to the Right"),
              id: "close-right" } ]
        onTriggered: function(index, id) {
            if (id === "hash") win.hashSelection()
            else if (id === "spell") win.openSpell()
            else if (id === "diff") win.openDiff()
            else if (id === "extract") win.openExtract()
            else if (id === "brackets") win.checkBrackets()
            else if (id === "indent") win.detectIndent()
            else if (id === "preview")
                win.previewOpen = !win.previewOpen
            else if (id === "print") win.printDoc()
            else if (id === "count-selection")
                win.countSelectionOccurrences()
            else if (id === "copy-numbers")
                win.copyExtracted("numbers")
            else if (id === "copy-dates") win.copyExtracted("dates")
            else if (id === "char-codes") win.copyCharCodes()
            else if (id === "word-frequency") win.copyWordFrequency()
            else if (id === "compare-clipboard")
                win.compareClipboard()
            else if (id === "md5") win.copyChecksum("md5", "MD5")
            else if (id === "sha1") win.copyChecksum("sha1", "SHA-1")
            else if (id === "copy-path") win.copyPath()
            else if (id === "copy-name") win.copyFileName()
            else if (id === "duplicate-tab") win.duplicateTab()
            else if (id === "close-left") win.closeTabsMode("left")
            else if (id === "tab-left") win.moveTab(-1)
            else if (id === "tab-right") win.moveTab(1)
            else if (id === "close-others") win.closeTabs(false)
            else if (id === "close-right") win.closeTabs(true)
            else if (id === "pdf") {
                var seed = Doc.dialogSeed(win.doc ? win.doc.path : "")
                if (seed.folderUrl)
                    pdfDialog.currentFolder = seed.folderUrl
                pdfDialog.open() } } }

    // Convert menu: format/validate, codecs, identifier cases,
    // escapes (direction auto-detected from the content) and
    // value converters. Scope is selection else whole document,
    // except identifier cases (selection else word at cursor).
    GlassContextMenu { id: convertMenu
        model: [
            { label: qsTr("Format JSON"), id: "json-format" },
            { label: qsTr("Minify JSON"), id: "json-minify" },
            { label: qsTr("Format XML"), id: "xml-format" },
            { separator: true },
            { label: qsTr("Base64 Encode"), id: "base64-encode" },
            { label: qsTr("Base64 Decode"), id: "base64-decode" },
            { label: qsTr("URL Encode"), id: "url-encode" },
            { label: qsTr("URL Decode"), id: "url-decode" },
            { separator: true },
            { label: qsTr("camelCase"), id: "identifier-camel" },
            { label: qsTr("snake_case"), id: "identifier-snake" },
            { label: qsTr("kebab-case"), id: "identifier-kebab" },
            { label: qsTr("PascalCase"), id: "identifier-pascal" },
            { label: qsTr("CONSTANT_CASE"),
              id: "identifier-constant" },
            { label: qsTr("Slugify"), id: "slugify" },
            { label: qsTr("Fold Accents to ASCII"),
              id: "fold-accents" },
            { separator: true },
            { label: qsTr("HTML Escape / Unescape"), id: "html-escape" },
            { label: qsTr("JSON String Escape / Unescape"),
              id: "json-string" },
            { label: qsTr("Unicode \\u Escape / Unescape"),
              id: "unicode-escape" },
            { label: qsTr("Hex Encode / Decode"), id: "hex-toggle" },
            { label: qsTr("ROT13"), id: "rot13" },
            { separator: true },
            { label: qsTr("Table ⇄ Markdown Table"),
              id: "table-convert" },
            { label: qsTr("Epoch ⇄ ISO Date"), id: "epoch-convert" },
            { label: qsTr("Colour #hex ⇄ rgb()"),
              id: "color-convert" },
            { label: qsTr("Evaluate Maths"), id: "math-eval" },
            { separator: true },
            { label: qsTr("Normalise Punctuation to ASCII"),
              id: "normalize-punctuation" },
            { label: qsTr("Smarten Quotes & Dashes"),
              id: "smarten-quotes" },
            { label: qsTr("Sort Key = Value Lines"),
              id: "sort-key-value" },
            { separator: true },
            { label: qsTr("URL Query to Key = Value Lines"),
              id: "url-query-parse" },
            { label: qsTr("Key = Value Lines to URL Query"),
              id: "url-query-build" },
            { label: qsTr("Flatten JSON to Path = Value"),
              id: "flatten-json" },
            { label: qsTr("JSON Lines to JSON Array"),
              id: "ndjson-to-array" },
            { label: qsTr("JSON Array to JSON Lines"),
              id: "array-to-ndjson" } ]
        onTriggered: function(index, id) {
            if (id === "identifier-pascal"
                    || id === "identifier-constant"
                    || id === "normalize-punctuation"
                    || id === "smarten-quotes"
                    || id === "sort-key-value"
                    || id === "url-query-parse"
                    || id === "url-query-build"
                    || id === "flatten-json"
                    || id === "ndjson-to-array"
                    || id === "array-to-ndjson")
                win.applyDepth4(id,
                    { "identifier-pascal": qsTr("PascalCase applied"),
                      "identifier-constant":
                          qsTr("CONSTANT_CASE applied"),
                      "normalize-punctuation":
                          qsTr("punctuation normalised to ASCII"),
                      "smarten-quotes": qsTr("quotes smartened"),
                      "sort-key-value":
                          qsTr("sorted key = value lines"),
                      "url-query-parse": qsTr("query parsed"),
                      "url-query-build": qsTr("query built"),
                      "flatten-json": qsTr("JSON flattened"),
                      "ndjson-to-array":
                          qsTr("converted to a JSON array"),
                      "array-to-ndjson":
                          qsTr("converted to JSON lines") }[id],
                    qsTr("already in that form — nothing changed"))
            else if (id === "fold-accents")
                win.applyDepth3(id, qsTr("accents folded to ASCII"),
                                0, "")
            else if (id === "json-format" || id === "json-minify"
                    || id === "xml-format"
                    || id.indexOf("base64-") === 0
                    || id.indexOf("url-") === 0)
                win.applyDepth(id,
                    { "json-format": qsTr("formatted JSON"),
                      "json-minify": qsTr("minified JSON"),
                      "xml-format": qsTr("formatted XML"),
                      "base64-encode": qsTr("Base64 encoded"),
                      "base64-decode": qsTr("Base64 decoded"),
                      "url-encode": qsTr("URL encoded"),
                      "url-decode": qsTr("URL decoded") }[id], 0)
            else
                win.applyDepth2(id,
                    { "identifier-camel": qsTr("camelCase applied"),
                      "identifier-snake": qsTr("snake_case applied"),
                      "identifier-kebab": qsTr("kebab-case applied"),
                      "slugify": qsTr("slugified"),
                      "html-escape": qsTr("HTML escape toggled"),
                      "json-string": qsTr("JSON string escape toggled"),
                      "unicode-escape":
                          qsTr("unicode escape toggled"),
                      "hex-toggle": qsTr("hex conversion applied"),
                      "rot13": qsTr("ROT13 applied"),
                      "table-convert": qsTr("table converted"),
                      "epoch-convert": qsTr("date converted"),
                      "color-convert": qsTr("colour converted"),
                      "math-eval": qsTr("evaluated") }[id]
                        || qsTr("converted"), 0, "") } }

    // Encoding / line-ending conversion: checked rows are the
    // format the next save will write; picking another marks
    // the tab dirty even when the text is untouched.
    GlassContextMenu { id: encodingMenu
        model: [
            { label: qsTr("UTF-8"), id: "enc:UTF-8",
              checked: win.doc
                  && String(win.doc.format).indexOf("UTF-8 ·") === 0 },
            { label: qsTr("UTF-8 with BOM"), id: "enc:UTF-8 BOM",
              checked: win.doc
                  && String(win.doc.format).indexOf("UTF-8 BOM") === 0 },
            { label: qsTr("UTF-16LE"), id: "enc:UTF-16LE",
              checked: win.doc
                  && String(win.doc.format).indexOf("UTF-16LE") === 0 },
            { label: qsTr("UTF-16BE"), id: "enc:UTF-16BE",
              checked: win.doc
                  && String(win.doc.format).indexOf("UTF-16BE") === 0 },
            { separator: true },
            { label: qsTr("Line Endings: LF (Unix)"), id: "eol:LF",
              checked: win.doc
                  && String(win.doc.format).slice(-2) === "LF"
                  && String(win.doc.format).slice(-4) !== "CRLF" },
            { label: qsTr("Line Endings: CRLF (Windows)"), id: "eol:CRLF",
              checked: win.doc
                  && String(win.doc.format).slice(-4) === "CRLF" },
            { label: qsTr("Line Endings: CR (Classic Mac)"), id: "eol:CR",
              checked: win.doc
                  && String(win.doc.format).slice(-3) === "· CR" } ]
        onTriggered: function(index, id) {
            if (id.indexOf("enc:") === 0)
                win.convertFormat(id.substring(4), null)
            else win.convertFormat(null, id.substring(4)) } }

    // Preferences — a sheet is the mac grammar here (TextEdit
    // Settings); every control writes the same saved settings the
    // format capsule uses, so the two never disagree.
    GlassSheet { id: printSheet; title: qsTr("Print")
                 sheetWidth: 440; sheetHeight: 340
        Column { anchors.fill: parent; spacing: 14
            Text { width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   text: win.printQueues.length > 0
                       ? qsTr("Choose a printer for this document.")
                       : qsTr("No printers are set up yet. Add one in Settings, or export as PDF instead.") }
            Repeater { model: win.printQueues
                Rectangle { id: printRow; required property var modelData
                            width: parent.width; height: 36
                            radius: Theme.radiusRow
                            color: win.printQueue === modelData.name
                                ? Theme.selection : Theme.capsule
                            border.color: activeFocus
                                ? Theme.focusRing : Theme.hairline
                            border.width: activeFocus ? 2 : 1
                            activeFocusOnTab: true
                            Keys.onSpacePressed:
                                win.printQueue = modelData.name
                            Keys.onReturnPressed:
                                win.printQueue = modelData.name
                            Keys.onEnterPressed:
                                win.printQueue = modelData.name
                            Accessible.role: Accessible.RadioButton
                            Accessible.name: (modelData.description
                                ? modelData.description
                                : modelData.name)
                                + (modelData.isDefault
                                   ? qsTr(", default") : "")
                            Accessible.checked:
                                win.printQueue === modelData.name
                            Accessible.focusable: true
                            Accessible.onPressAction:
                                win.printQueue = modelData.name
                    Text { anchors.left: parent.left
                           anchors.leftMargin: 12
                           anchors.right: defaultLabel.left
                           anchors.rightMargin: 12
                           elide: Text.ElideRight
                           anchors.verticalCenter: parent.verticalCenter
                           text: modelData.description
                               ? modelData.description
                               : modelData.name
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.fontSize }
                    Text { id: defaultLabel
                           width: visible ? implicitWidth : 0
                           anchors.right: parent.right
                           anchors.rightMargin: 12
                           anchors.verticalCenter: parent.verticalCenter
                           visible: modelData.isDefault
                           text: qsTr("Default")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead }
                    MouseArea { anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                        onClicked: { win.printQueue = modelData.name
                                     printRow.forceActiveFocus() } } } }
            Row { spacing: 10
                Text { text: qsTr("Copies")
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: Theme.fontSize
                       anchors.verticalCenter: parent.verticalCenter }
                GlassButton { label: "−"; small: true
                              enabled: win.printCopies > 1
                              onClicked: win.printCopies-- }
                Text { text: win.printCopies
                       color: Theme.text; font.family: Theme.monoFont
                       font.pixelSize: Theme.fontSize
                       anchors.verticalCenter: parent.verticalCenter }
                GlassButton { label: "+"; small: true
                              enabled: win.printCopies < 99
                              onClicked: win.printCopies++ } }
            Item { width: parent.width; height: 1 }
            Row { anchors.right: parent.right; spacing: 8
                GlassButton { label: qsTr("Cancel")
                              onClicked: printSheet.close() }
                GlassButton { label: qsTr("Print"); primary: true
                              enabled: win.printQueue.length > 0
                              onClicked: win.confirmPrint() } } } }
    GlassSheet { id: prefsSheet; title: qsTr("Preferences")
                 sheetWidth: 480
                 sheetHeight: Math.min(624, win.height - 96)
        Flickable { anchors.fill: parent; clip: true
                    contentWidth: width
                    contentHeight: prefsCol.implicitHeight
        Column { id: prefsCol; width: parent.width; spacing: 16
            GroupedSection { width: parent.width
                SettingsRow { label: qsTr("Wrap lines")
                    GlassToggle { on: win.wrap
                        onToggled: function(v) { win.wrap = v
                            Doc.setSetting("wrap", v ? "1" : "0") } } }
                SettingsRow { label: qsTr("Monospaced font")
                    GlassToggle { on: win.mono
                        onToggled: function(v) { win.mono = v
                            Doc.setSetting("mono", v ? "1" : "0") } } }
                SettingsRow { label: qsTr("Documents sidebar")
                    GlassToggle { on: win.sidebarOpen
                        onToggled: function(v) { win.sidebarOpen = v
                            Doc.setSetting("sidebar", v ? "1" : "0") } } }
                SettingsRow { label: qsTr("Recover unsaved changes")
                    GlassToggle { on: win.recoverUnsaved
                        onToggled: function(v) {
                            win.recoverUnsaved = v
                            Doc.setSetting("recoverUnsaved",
                                           v ? "1" : "0")
                            if (v) win.snapshotRecovery()
                            else Doc.clearRecovery() } } }
                SettingsRow { label: qsTr("Restore tabs on launch")
                    GlassToggle { on: win.restoreSession
                        onToggled: function(v) {
                            win.restoreSession = v
                            Doc.setSetting("restoreSession",
                                           v ? "1" : "0")
                            if (v) win.saveSession()
                            else Doc.clearSession() } } }
                SettingsRow { label: qsTr("Autosave")
                    GlassSegmented { equalWidths: false
                                     label: qsTr("Autosave")
                                     options: [
                                         { label: qsTr("Off"), value: "0" },
                                         { label: "30s", value: "30" },
                                         { label: "1m", value: "60" },
                                         { label: "5m", value: "300" } ]
                                     value: String(win.autosaveSec)
                        onChanged: function(v) {
                            win.autosaveSec = parseInt(v)
                            Doc.setSetting("autosaveSec", v) } } }
                SettingsRow { label: qsTr("Tab width"); last: true
                    GlassSegmented { equalWidths: false
                                     label: qsTr("Tab width")
                                     options: [
                                         { label: "2", value: "2" },
                                         { label: "4", value: "4" },
                                         { label: "8", value: "8" } ]
                                     value: String(win.tabWidth)
                        onChanged: function(v) {
                            win.tabWidth = parseInt(v)
                            Doc.setSetting("tabWidth", v) } } } }
            GroupedSection { width: parent.width
                SettingsRow { label: qsTr("Ignored spellings")
                    Text { text: String(win.ignoredCount)
                           color: Theme.muted; font.family: Theme.monoFont
                           font.pixelSize: Theme.callout
                           anchors.verticalCenter: parent.verticalCenter }
                    GlassButton { label: qsTr("Clear")
                                  enabled: win.ignoredCount > 0
                                  anchors.verticalCenter: parent.verticalCenter
                        onClicked: { Doc.clearIgnoredSpellWords()
                                     win.ignoredCount = 0 } } }
                SettingsRow { label: qsTr("Text size"); last: true
                    Text { text: win.fontSize; color: Theme.muted
                           font.family: Theme.monoFont
                           font.pixelSize: Theme.callout
                           anchors.verticalCenter: parent.verticalCenter }
                    GlassSlider { width: 170; from: 11; to: 20; step: 1
                                  value: win.fontSize; suffix: ""
                                  label: qsTr("Text size")
                        onMoved: function(v) { win.setFontSize(Math.round(v)) } } } }
            Text { width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   text: qsTr("Documents are plain text; each file's encoding and line endings are preserved on save. Preferences apply immediately and are saved for next time.") }
            Row { anchors.right: parent.right; spacing: 8
                GlassButton { label: qsTr("Done"); primary: true
                              onClicked: prefsSheet.close() } } } } }
    // Statistics sheet: document counts from the backend
    // (src/transform.h), plus the selection when there is one.
    GlassSheet { id: statsSheet; title: qsTr("Statistics")
                 sheetWidth: 440
                 sheetHeight: Math.min(win.selStatsData ? 698 : 608,
                                       win.height - 96)
        Flickable { anchors.fill: parent; clip: true
                    contentWidth: width
                    contentHeight: statsCol.implicitHeight
        Column { id: statsCol; width: parent.width; spacing: 16
            GroupedSection { width: parent.width
                SettingsRow { label: qsTr("Words")
                    Text { text: win.statsData
                               ? String(win.statsData.words) : "0"
                           color: Theme.muted; font.family: Theme.monoFont
                           font.pixelSize: Theme.callout
                           anchors.verticalCenter: parent.verticalCenter } }
                SettingsRow { label: qsTr("Characters")
                    Text { text: win.statsData
                               ? String(win.statsData.characters) : "0"
                           color: Theme.muted; font.family: Theme.monoFont
                           font.pixelSize: Theme.callout
                           anchors.verticalCenter: parent.verticalCenter } }
                SettingsRow { label: qsTr("Characters, no spaces")
                    Text { text: win.statsData
                               ? String(win.statsData.charactersNoSpaces)
                               : "0"
                           color: Theme.muted; font.family: Theme.monoFont
                           font.pixelSize: Theme.callout
                           anchors.verticalCenter: parent.verticalCenter } }
                SettingsRow { label: qsTr("Lines")
                    Text { text: win.statsData
                               ? String(win.statsData.lines) : "0"
                           color: Theme.muted; font.family: Theme.monoFont
                           font.pixelSize: Theme.callout
                           anchors.verticalCenter: parent.verticalCenter } }
                SettingsRow { label: qsTr("Paragraphs")
                    Text { text: win.statsData
                               ? String(win.statsData.paragraphs) : "0"
                           color: Theme.muted; font.family: Theme.monoFont
                           font.pixelSize: Theme.callout
                           anchors.verticalCenter: parent.verticalCenter } }
                SettingsRow { label: qsTr("Sentences")
                    Text { text: win.statsData
                               ? String(win.statsData.sentences) : "0"
                           color: Theme.muted; font.family: Theme.monoFont
                           font.pixelSize: Theme.callout
                           anchors.verticalCenter: parent.verticalCenter } }
                SettingsRow { label: qsTr("Longest line")
                    Text { text: win.statsData
                               ? qsTr("%1 characters")
                                     .arg(win.statsData.longestLine)
                               : "0"
                           color: Theme.muted; font.family: Theme.monoFont
                           font.pixelSize: Theme.callout
                           anchors.verticalCenter: parent.verticalCenter } }
                SettingsRow { label: qsTr("Reading time"); last: true
                    Text { text: win.statsData
                               ? (win.statsData.readingMinutes < 1
                                  ? qsTr("under a minute")
                                  : qsTr("%1 min").arg(Math.round(
                                        win.statsData.readingMinutes)))
                               : "0"
                           color: Theme.muted; font.family: Theme.monoFont
                           font.pixelSize: Theme.callout
                           anchors.verticalCenter: parent.verticalCenter } } }
            Text { visible: win.topWords.length > 0
                   width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   text: qsTr("Most used: %1").arg(
                       win.topWords.map(function(w) {
                           return w.word + " (" + w.count + ")"
                       }).join(", ")) }
            Text { visible: win.readabilityData
                                && win.readabilityData.ok
                   width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   text: win.readabilityData
                       ? qsTr("Reading ease %1 · grade level %2%3")
                             .arg(Math.round(win.readabilityData.flesch))
                             .arg(Math.max(0, win.readabilityData.grade)
                                      .toFixed(1))
                             .arg(win.indentData
                                  && win.indentData.kind !== "none"
                                  ? qsTr(" · indentation: %1%2")
                                        .arg(win.indentData.kind)
                                        .arg(win.indentData.kind
                                                 === "spaces"
                                             ? " (" + win.indentData.width
                                                   + ")"
                                             : "")
                                  : "")
                       : "" }
            Text { visible: win.insightsData
                                && win.insightsData.totalWords > 0
                   width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   text: win.insightsData
                       ? qsTr("%1 unique words · average %2 letters"
                              + " · longest %3 · speaking time %4")
                             .arg(win.insightsData.uniqueWords)
                             .arg(win.insightsData
                                      .averageWordLength.toFixed(1))
                             .arg(win.insightsData.longestWord)
                             .arg(win.insightsData.speakingMinutes < 1
                                  ? qsTr("under a minute")
                                  : qsTr("%1 min").arg(Math.round(
                                        win.insightsData
                                            .speakingMinutes)))
                       : "" }
            Row { width: parent.width; spacing: 8
                Text { width: parent.width - 92; elide: Text.ElideMiddle
                       color: Theme.muted; font.family: Theme.monoFont
                       font.pixelSize: Theme.callout
                       anchors.verticalCenter: parent.verticalCenter
                       text: win.hashData
                           ? "SHA-256 " + win.hashData.sha256 : "" }
                GlassButton { label: qsTr("Copy")
                              enabled: win.hashData !== null
                              anchors.verticalCenter: parent.verticalCenter
                    onClicked: if (win.hashData)
                                   Doc.copyText(win.hashData.sha256) } }
            Text { width: parent.width; elide: Text.ElideMiddle
                   color: Theme.muted; font.family: Theme.monoFont
                   font.pixelSize: Theme.callout
                   text: win.hashData
                       ? "MD5 " + win.hashData.md5
                         + "\nSHA-1 " + win.hashData.sha1 : "" }
            Text { visible: win.selStatsData !== null
                   width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   text: win.selStatsData
                       ? qsTr("Selection: %1 words · %2 characters · %3 lines")
                             .arg(win.selStatsData.words)
                             .arg(win.selStatsData.characters)
                             .arg(win.selStatsData.lines)
                       : "" }
            Row { anchors.right: parent.right; spacing: 8
                GlassButton { label: qsTr("Done"); primary: true
                              onClicked: statsSheet.close() } } } } }
    // Spell check sheet: misspellings from hunspell/aspell when
    // installed (honest absence otherwise). Pick a word for
    // suggestions; Replace fixes that occurrence, Replace All
    // every whole-word occurrence, Ignore remembers the word.
    GlassSheet { id: spellSheet; title: qsTr("Spelling")
                 sheetWidth: 460
        sheetHeight: Math.min(560, win.height - 96)
        Column { anchors.fill: parent; spacing: 12
            Text { width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   text: !win.spellData ? ""
                       : !win.spellData.available
                           ? win.spellData.error
                           : win.spellData.words.length === 0
                               ? qsTr("No misspellings found (%1).")
                                     .arg(win.spellData.checker)
                               : qsTr("%1 possibly misspelled (%2)%3 — pick one for suggestions")
                                     .arg(win.spellData.words.length)
                                     .arg(win.spellData.checker)
                                     .arg(win.spellData.truncated
                                         ? qsTr(", first 200k characters")
                                         : "") }
            Flickable { id: spellFlick
                        width: parent.width; clip: true
                        height: Math.max(90, Math.min(236,
                                                      win.height - 430))
                        contentWidth: width
                        contentHeight: spellCol.implicitHeight
                Column { id: spellCol; width: parent.width; spacing: 2
                    Repeater { model: win.spellData
                                          ? win.spellData.words : []
                        delegate: Item { id: spellRow
                            required property var modelData
                            width: spellCol.width; height: 28
                            activeFocusOnTab: true
                            // Tabbing past the fold must scroll
                            // the focused row into view.
                            onActiveFocusChanged: if (activeFocus) {
                                var y = spellRow.mapToItem(
                                    spellFlick.contentItem, 0, 0).y
                                if (y < spellFlick.contentY)
                                    spellFlick.contentY = Math.max(0, y)
                                else if (y + height > spellFlick.contentY
                                         + spellFlick.height)
                                    spellFlick.contentY = y + height
                                        - spellFlick.height }
                            Keys.onSpacePressed: win.spellPick(modelData)
                            Keys.onReturnPressed: win.spellPick(modelData)
                            Keys.onEnterPressed: win.spellPick(modelData)
                            Rectangle { anchors.fill: parent
                                        radius: Theme.radiusCard
                                        color: win.spellSel
                                               && win.spellSel.word
                                                  === modelData.word
                                            ? Theme.selection
                                            : spellArea.containsMouse
                                              ? Theme.hover
                                              : "transparent"
                                        border.width:
                                            spellRow.activeFocus ? 2 : 0
                                        border.color: Theme.focusRing }
                            Text { anchors.left: parent.left
                                   anchors.leftMargin: 8
                                   anchors.verticalCenter: parent.verticalCenter
                                   width: parent.width - 16
                                   elide: Text.ElideRight
                                   text: modelData.word
                                       + (modelData.count > 1
                                           ? "  ×" + modelData.count : "")
                                   color: Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.callout }
                            MouseArea { id: spellArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                onClicked: win.spellPick(modelData) }
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("Suggestions for %1")
                                                 .arg(modelData.word)
                            Accessible.focusable: true
                            Accessible.onPressAction:
                                win.spellPick(modelData) } } } }
            Text { visible: win.spellSel !== null
                   width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   text: !win.spellSel ? ""
                       : win.spellSuggestError
                           ? win.spellSuggestError
                           : win.spellSuggestions.length === 0
                               ? qsTr("No suggestions for “%1”.")
                                     .arg(win.spellSel.word)
                               : qsTr("Replace “%1” with:")
                                     .arg(win.spellSel.word) }
            Flow { visible: win.spellSel !== null
                   width: parent.width; spacing: 8
                Repeater { model: win.spellSuggestions
                    delegate: GlassButton {
                        required property var modelData
                        label: modelData
                        primary: win.spellChoice === modelData
                        onClicked: win.spellChoice = modelData } } }
            Row { visible: win.spellSel !== null; spacing: 8
                GlassButton { label: qsTr("Replace")
                              primary: win.spellChoice !== ""
                              enabled: win.spellChoice !== ""
                              onClicked: win.spellReplace(false) }
                GlassButton { label: qsTr("Replace All")
                              enabled: win.spellChoice !== ""
                              onClicked: win.spellReplace(true) }
                GlassButton { label: qsTr("Ignore")
                              onClicked: win.spellIgnore() }
                GlassButton { label: qsTr("Jump to Word")
                    onClicked: {
                        spellSheet.close()
                        editor.selectAndShow(
                            win.spellSel.offset,
                            win.spellSel.offset
                                + win.spellSel.word.length) } } }
            Row { anchors.right: parent.right; spacing: 8
                GlassButton { label: qsTr("Done"); primary: true
                              onClicked: spellSheet.close() } } } }
    // Diff sheet: editor vs the file on disk (unified, context 3).
    GlassSheet { id: diffSheet
                 title: win.diffMode === "clipboard"
                     ? qsTr("Compare with Clipboard")
                     : qsTr("Compare with Disk")
                 sheetWidth: 640
                 sheetHeight: Math.min(560, win.height - 96)
        Column { anchors.fill: parent; spacing: 12
            Text { width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   text: !win.diffData ? ""
                       : !win.diffData.ok ? win.diffData.error
                       : win.diffData.identical
                           ? (win.diffMode === "clipboard"
                                  ? qsTr("Identical to the clipboard.")
                                  : qsTr("Identical to the file on disk."))
                           : (win.diffMode === "clipboard"
                                  ? qsTr("%1 lines added, %2 removed "
                                         + "vs clipboard")
                                  : qsTr("%1 lines added, %2 removed "
                                         + "vs disk"))
                                 .arg(win.diffData.added)
                                 .arg(win.diffData.removed) }
            Flickable { width: parent.width; clip: true
                        height: Math.max(120, Math.min(420,
                                                       win.height - 220))
                        contentWidth: Math.max(width,
                                               diffText.implicitWidth)
                        contentHeight: diffText.implicitHeight
                Text { id: diffText
                       text: win.diffData && win.diffData.ok
                           ? win.diffData.text : ""
                       color: Theme.text; font.family: Theme.monoFont
                       font.pixelSize: Theme.callout } }
            Row { anchors.right: parent.right; spacing: 8
                GlassButton { label: qsTr("Done"); primary: true
                              onClicked: diffSheet.close() } } } }
    // Extract sheet: links, emails and TODO/FIXME lines with
    // click-to-jump and copy-all.
    GlassSheet { id: extractSheet; title: qsTr("Links, Emails & TODOs")
                 sheetWidth: 520
        sheetHeight: Math.min(520, win.height - 96)
        Column { anchors.fill: parent; spacing: 12
            Text { width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   text: win.extractData.length === 0
                       ? qsTr("No links, emails or TODOs in this document.")
                       : qsTr("%1 found — click to jump")
                             .arg(win.extractData.length) }
            Flickable { id: extractFlick
                        width: parent.width; clip: true
                        height: Math.max(120, Math.min(360,
                                                       win.height - 260))
                        contentWidth: width
                        contentHeight: extractCol.implicitHeight
                Column { id: extractCol; width: parent.width; spacing: 2
                    Repeater { model: win.extractData
                        delegate: Rectangle {
                            id: extractRow
                            required property var modelData
                            width: extractCol.width; height: 28
                            radius: Theme.radiusRow
                            color: extractArea.containsMouse
                                   ? Theme.hover : "transparent"
                            border.width: activeFocus ? 1 : 0
                            border.color: Theme.focusRing
                            activeFocusOnTab: true
                            function jump() {
                                extractSheet.close()
                                editor.selectAndShow(
                                    modelData.offset,
                                    modelData.offset
                                        + modelData.label.length) }
                            Keys.onSpacePressed: extractRow.jump()
                            Keys.onReturnPressed: extractRow.jump()
                            Keys.onEnterPressed: extractRow.jump()
                            onActiveFocusChanged: if (activeFocus) {
                                var y = extractRow.mapToItem(
                                    extractFlick.contentItem, 0, 0).y
                                if (y < extractFlick.contentY)
                                    extractFlick.contentY = Math.max(0, y)
                                else if (y + height
                                         > extractFlick.contentY
                                           + extractFlick.height)
                                    extractFlick.contentY = y + height
                                        - extractFlick.height }
                            Text { anchors.left: parent.left
                                   anchors.leftMargin: 8
                                   anchors.right: extractLine.left
                                   anchors.rightMargin: 12
                                   elide: Text.ElideRight
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: modelData.label
                                   color: Theme.text
                                   font.family: Theme.monoFont
                                   font.pixelSize: Theme.callout }
                            Text { id: extractLine
                                   anchors.right: parent.right
                                   anchors.rightMargin: 8
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: qsTr("line %1")
                                             .arg(modelData.line)
                                   color: Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.callout }
                            MouseArea { id: extractArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        cursorShape: Qt.PointingHandCursor
                                onClicked: extractRow.jump() }
                            Accessible.role: Accessible.Button
                            Accessible.name: modelData.label
                            Accessible.focusable: true
                            Accessible.onPressAction: extractRow.jump()
                            } } } }
            Row { anchors.right: parent.right; spacing: 8
                GlassButton { label: qsTr("Copy All")
                              visible: win.extractData.length > 0
                    onClicked: {
                        Doc.copyText(win.extractData.map(
                            function(item) { return item.label })
                            .join("\n"))
                        win.setStatus(win.current, qsTr(
                            "copied %1 items")
                            .arg(win.extractData.length)) } }
                GlassButton { label: qsTr("Done"); primary: true
                              onClicked: extractSheet.close() } } } }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl++"; onActivated: win.setFontSize(win.fontSize + 1) }
    Shortcut { enabled: win.docShortcutsEnabled; sequence: "Ctrl+-"; onActivated: win.setFontSize(win.fontSize - 1) }
}
