pragma ComponentBehavior: Bound
import QtQuick
import QtQml
import QtQuick.Window
import QtQuick.Dialogs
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
    // Edit-menu Undo/Redo (menu bar) act on the per-tab snapshot
    // history (backend), with real availability published to the
    // shell. The native QTextDocument stack cannot be used: one
    // editor surface serves every tab and assigning text on a tab
    // switch clears it, which used to lose undo across switches.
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
            else if (args[i] === "--open") win.openDialogFor()
            else if (args[i] === "--save-as") win.saveAsDialogFor()
            else if (args[i] === "--goto") win.openGoTo()
            else if (args[i] === "--prefs") prefsSheet.open()
            else win.openPath(args[i])
        }
    }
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
    property string findStatus: ""
    property bool sidebarOpen: true
    property bool wrap: true
    property bool mono: false
    property int fontSize: 15
    property string language: qsTr("plain text")
    property bool syncing: false // programmatic editor loads aren't edits
    property int nextDocId: 1
    property int historyRev: 0 // bumps so canUndo/canRedo re-read
    property string lastText: "" // text before the current edit
    property int lastCursor: 0
    property var recentsList: []
    property var outlineList: []
    Timer { id: outlineTimer; interval: 350
            onTriggered: win.outlineList = win.outline() }
    property var folderList: []
    readonly property var doc: (current >= 0 && current < docs.length) ? docs[current] : null
    function baseName(p) { var parts = String(p).split("/")
                            return parts[parts.length - 1] || qsTr("untitled") }
    function untitledPath() {
        if (win.docs.length === 0) return Doc.defaultPath()
        return "~/Documents/untitled-" + (win.docs.length + 1) + ".txt" }
    function newTab(path, text, format) {
        win.docs = win.docs.concat([{ id: win.nextDocId++,
                                       path: path, text: text,
                                       savedText: text, dirty: false,
                                       status: qsTr("new document"),
                                       format: format || qsTr("UTF-8 · LF") }])
        win.current = win.docs.length - 1; win.syncEditor() }
    function syncEditor() {
        if (!win.doc) return
        pathField.text = win.doc.path
        if (editor.text !== win.doc.text) {
            win.syncing = true; editor.text = win.doc.text; win.syncing = false }
        Qt.callLater(function() {
            if (win.doc) win.language = Doc.attachHighlighter(
                editor.textDocument, win.doc.path, Theme.dark) })
        win.lastText = win.doc.text
        win.lastCursor = editor.cursorPosition
        Doc.historyBreakGroup(win.doc.id)
        win.historyRev++
        win.outlineList = win.outline()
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
        var r = Doc.loadFile(pathField.text)
        var copy = win.docs.slice()
        copy[win.current] = Object.assign({}, copy[win.current])
        if (r.ok) { copy[win.current].text = r.text; copy[win.current].path = r.path
                    copy[win.current].format = r.format
                    copy[win.current].savedText = r.text
                    copy[win.current].dirty = false; copy[win.current].status = qsTr("opened")
                    win.syncing = true; editor.text = r.text; win.syncing = false
                    Doc.historyReset(copy[win.current].id)
                    Doc.noteRecent(r.path) }
        else copy[win.current].status = qsTr("could not open: %1").arg(r.error)
        win.docs = copy; win.syncEditor() }
    function saveCurrent() {
        if (!win.doc) return
        var r = Doc.saveFile(pathField.text, editor.text)
        var copy = win.docs.slice()
        copy[win.current] = Object.assign({}, copy[win.current],
                                          { path: pathField.text, text: editor.text })
        if (r.ok) { copy[win.current].savedText = editor.text
                    copy[win.current].dirty = false
                    copy[win.current].format = r.format
                    copy[win.current].status = r.throughLink
                        ? qsTr("saved through link") : qsTr("saved")
                    Doc.noteRecent(pathField.text) }
        else copy[win.current].status = qsTr("could not save: %1").arg(r.error)
        win.docs = copy; win.syncEditor() }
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
        var seed = Doc.dialogSeed(pathField.text)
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
        pathField.text = path
        win.saveCurrent() }
    function closeTab(idx) {
        if (idx < 0 || idx >= win.docs.length) return
        if (idx === win.current) win.stash()
        if (win.docs[idx].dirty && win.pendingClose !== idx) {
            win.pendingClose = idx
            win.setStatus(idx, qsTr("unsaved changes — close again to discard"))
            return }
        Doc.historyForget(win.docs[idx].id)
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
                             title: line.trim(), pos: pos })
            else {
                var f = line.match(/^\s*(?:function|class|def|struct|enum|component)\s+([A-Za-z_][\w]*)/)
                if (f) items.push({ level: 2, title: f[1] + "()", pos: pos }) }
            pos += line.length + 1 }
        return items }
    function matchCount() {
        if (!findField.text) return 0
        return Doc.countMatches(editor.textDocument, findField.text,
                                win.matchCase) }
    function findNext(backwards) {
        var needle = findField.text
        if (!needle) { win.findStatus = qsTr("Type something to find"); return }
        // Same backend search as the count and Replace All, so the
        // highlighted match is always one of the counted matches.
        var at = Doc.findMatch(editor.textDocument, needle,
                               backwards ? editor.selectionStart
                                         : editor.cursorPosition,
                               backwards, win.matchCase)
        if (at < 0) { win.findStatus = qsTr("Not found"); return }
        editor.selectAndShow(at, at + needle.length)
        win.findStatus = qsTr("%1 matches").arg(win.matchCount()) }
    function replaceOne() {
        if (!findField.text) return
        var sel = editor.selectedText
        var matches = win.matchCase ? sel === findField.text
                                    : sel.toLowerCase() === findField.text.toLowerCase()
        if (!matches) { win.findNext(false); return }
        var at = editor.selectionStart
        Doc.historyRecord(win.doc.id, editor.text,
                          editor.cursorPosition, true)
        // Edit the document, never assign editor.text here: the
        // snapshot above is the undo step for this replace.
        var r = Doc.replaceRange(editor.textDocument, at,
                                 editor.selectionEnd, replaceField.text)
        if (!r.ok) { win.findStatus = qsTr("could not replace: %1").arg(r.error); return }
        editor.selectAndShow(at, at + replaceField.text.length)
        win.findNext(false) }
    function replaceAll() {
        if (!findField.text) { win.findStatus = qsTr("Type something to find"); return }
        // One forced snapshot + one backend edit block: the whole
        // Replace All is a single Undo step (Edit menu / Ctrl+Z).
        Doc.historyRecord(win.doc.id, editor.text,
                          editor.cursorPosition, true)
        var r = Doc.replaceAll(editor.textDocument, findField.text,
                               replaceField.text, win.matchCase)
        if (!r.ok) { win.findStatus = qsTr("could not replace: %1").arg(r.error); return }
        win.findStatus = r.count === 0 ? qsTr("Not found")
            : r.count === 1 ? qsTr("replaced 1 occurrence — undo to revert")
            : qsTr("replaced %1 occurrences — undo to revert").arg(r.count) }
    function refreshDirty() {
        // Highlighter/format passes can emit textChanged without an
        // edit, and undo can return to the saved text: dirty is
        // recomputed against savedText, never latched on.
        if (!win.doc) return
        var dirty = editor.text !== win.doc.savedText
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
    function cursorLineCol() {
        var before = editor.text.substring(0, editor.cursorPosition)
        var line = before.split("\n").length
        var col = editor.cursorPosition - before.lastIndexOf("\n")
        return qsTr("Ln %1, Col %2").arg(line).arg(col) }
    function wordCount() {
        var t = editor.text.trim()
        return t ? t.split(/\s+/).length : 0 }
    function setFontSize(n) {
        win.fontSize = Math.max(11, Math.min(20, n))
        Doc.setSetting("fontSize", String(win.fontSize)) }

    component SectionHeader: Text {
        leftPadding: Theme.groupHeaderLeft
        color: Theme.muted; font.family: Theme.font
        font.pixelSize: Theme.subhead; font.weight: Font.DemiBold
    }

    // ---- Toolbar: icon capsules only ----
    GlassToolbar {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; z: 10
        TrafficLights { visible: !win.sidebarOpen
                        anchors.left: parent.left; anchors.leftMargin: 20
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        Row { anchors.left: parent.left
              anchors.leftMargin: 106 + 162 * (sidebarItem.width / 248)
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            Text { text: win.doc ? win.baseName(win.doc.path) : qsTr("Text Editor")
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.title3; font.weight: Font.DemiBold
                   elide: Text.ElideRight
                   width: Math.min(implicitWidth, Math.max(70,
                       win.width - sidebarItem.width - 470))
                   anchors.verticalCenter: parent.verticalCenter }
            Rectangle { visible: scale > 0.01
                        scale: win.doc && win.doc.dirty ? 1 : 0
                        // Critically damped, no bounce on chrome.
                        Behavior on scale { NumberAnimation {
                            duration: Theme.reduceMotion ? 0 : Theme.fadeMs
                            easing.type: Easing.OutCubic } }
                        width: 8; height: 8; radius: 4; color: Theme.accent
                        anchors.verticalCenter: parent.verticalCenter } }
        Row { anchors.right: parent.right; anchors.rightMargin: 20
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            Rectangle { id: searchCapsule
                        width: 168; height: Theme.searchHeight; radius: 16
                        anchors.verticalCenter: parent.verticalCenter
                        color: searchArea.containsMouse
                               ? Theme.capsuleHover : Theme.capsule
                        Behavior on color { ColorAnimation {
                            duration: Theme.hoverMs } }
                        border.color: win.findOpen
                                      || searchCapsule.activeFocus
                                      ? Theme.accent : Theme.hairline
                        border.width: searchCapsule.activeFocus ? 2 : 1
                        activeFocusOnTab: true
                        Keys.onSpacePressed: { win.findOpen = true
                                               findField.forceActiveFocus() }
                        Keys.onReturnPressed: { win.findOpen = true
                                                findField.forceActiveFocus() }
                        Keys.onEnterPressed: { win.findOpen = true
                                               findField.forceActiveFocus() }
                        scale: searchArea.pressed && !Theme.reduceMotion
                               ? Theme.pressScale : 1
                        Behavior on scale { NumberAnimation {
                            duration: Theme.reduceMotion ? 0 : Theme.pressMs
                            easing.type: Easing.OutCubic } }
                GlassIcon { anchors.left: parent.left; anchors.leftMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            name: "search"; width: 15; height: 15
                            color: Theme.muted }
                Text { anchors.left: parent.left; anchors.leftMargin: 34
                       anchors.right: parent.right; anchors.rightMargin: 12
                       elide: Text.ElideRight
                       anchors.verticalCenter: parent.verticalCenter
                       text: qsTr("Search"); color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.fontSize }
                MouseArea { id: searchArea; anchors.fill: parent
                            hoverEnabled: true
                    onClicked: { win.findOpen = true
                                 findField.forceActiveFocus() } }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Find and replace")
                Accessible.focusable: true
                Accessible.onPressAction: { win.findOpen = true
                                            findField.forceActiveFocus() } }
            GlassGroup { anchors.verticalCenter: parent.verticalCenter
                GlassIconButton { icon: "sidebar"; label: qsTr("Documents")
                                  selected: win.sidebarOpen
                    onClicked: { win.sidebarOpen = !win.sidebarOpen
                        Doc.setSetting("sidebar", win.sidebarOpen ? "1" : "0") } }
                GlassIconButton { icon: "plus"; label: qsTr("New document")
                    onClicked: { win.stash(); win.newTab(win.untitledPath(), "") } } }
            GlassGroup { anchors.verticalCenter: parent.verticalCenter
                GlassIconButton { icon: "save"; label: qsTr("Save")
                                  selected: win.doc && win.doc.dirty
                    onClicked: win.saveCurrent() }
                GlassIconButton { icon: "gear"; label: qsTr("Preferences")
                    onClicked: prefsSheet.open() } } }
    }

    Row { anchors.fill: parent; spacing: 0
        // ---- Floating documents sidebar ----
        Item { id: sidebarItem; visible: width > 1; clip: true
               width: win.sidebarOpen ? 248 : 0
               Behavior on width { NumberAnimation { duration: Theme.springMs
                                                     easing.type: Easing.OutCubic } }
               height: parent.height
            Rectangle { x: 6; y: 12; width: 236
                        height: parent.height - 14
                        radius: Theme.radiusCard + 2
                        color: Theme.shadowSoft
                        opacity: Theme.reduceTransparency ? 0 : 0.55 }
            GlassSidebar { width: Theme.sidebarWidth
                           height: parent.height - 16
                           x: 8; y: 8
                Flickable { anchors.fill: parent; anchors.margins: 12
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
                                        label: win.baseName(docItem.modelData.path)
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
                                                border.width: activeFocus ? 2 : 0
                                                border.color: Theme.accent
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
                                                        ? Theme.danger : Theme.muted }
                                        MouseArea { id: docCloseArea
                                                    anchors.fill: parent
                                                    hoverEnabled: true
                                            onClicked: win.closeTab(docItem.index) }
                                        Accessible.role: Accessible.Button
                                        Accessible.focusable: true
                                        Accessible.name: qsTr("Close %1")
                                            .arg(win.baseName(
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
                                        x: (outItem.modelData.level - 1) * 16
                                        width: sideCol.width - x
                                        label: outItem.modelData.title
                                        icon: "list"
                                        onClicked: editor.selectAndShow(
                                            outItem.modelData.pos,
                                            outItem.modelData.pos) } } } }
                        Column { width: parent.width; spacing: Theme.sectionHeaderGap
                                 visible: win.recentsList.length > 0
                            SectionHeader { text: qsTr("Recent") }
                            Repeater { model: win.recentsList
                                delegate: SidebarItem {
                                    required property var modelData
                                    width: sideCol.width
                                    label: modelData.name; icon: "file"
                                    onClicked: win.openPath(modelData.path) } } }
                        Column { width: parent.width; spacing: Theme.sectionHeaderGap
                                 visible: win.folderList.length > 0
                            SectionHeader { text: qsTr("In this folder") }
                            Repeater { model: win.folderList
                                delegate: SidebarItem {
                                    required property var modelData
                                    width: sideCol.width
                                    label: modelData.name; icon: "file"
                                    onClicked: win.openPath(modelData.path) } } }
                    } } } }
        // ---- Main column ----
        Item { id: mainArea
               width: parent.width - sidebarItem.width
               height: parent.height
            Column { anchors.fill: parent
                     anchors.leftMargin: 20; anchors.rightMargin: 20
                     anchors.topMargin: Theme.toolbarHeight + 8
                     anchors.bottomMargin: 8
                     spacing: 8
                // Tab pills + path
                Row { width: parent.width; height: 32; spacing: 8
                    Flickable { width: parent.width - 330; height: 32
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
                                    border.width: pill.activeFocus ? 2 : 1
                                    border.color: pill.activeFocus
                                        ? Theme.accent
                                        : (pill.index === win.pendingClose
                                           ? Theme.danger : Theme.hairline)
                                    activeFocusOnTab: true
                                    Keys.onSpacePressed:
                                        win.switchTo(pill.index)
                                    Keys.onReturnPressed:
                                        win.switchTo(pill.index)
                                    Keys.onEnterPressed:
                                        win.switchTo(pill.index)
                                    Accessible.role: Accessible.PageTab
                                    Accessible.name: win.baseName(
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
                                           text: win.baseName(pill.modelData.path)
                                           color: pill.index === win.current
                                               ? Theme.accent : Theme.text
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
                                                border.width: activeFocus ? 2 : 0
                                                border.color: Theme.accent
                                                activeFocusOnTab: true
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
                                                        ? Theme.danger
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
                    GlassTextField { id: pathField; width: 240
                                     placeholder: qsTr("~/Documents/untitled.txt")
                                     anchors.verticalCenter: parent.verticalCenter
                                     onAccepted: win.openCurrent() }
                    GlassGroup { anchors.verticalCenter: parent.verticalCenter
                        GlassIconButton { icon: "folder"; label: qsTr("Open…")
                            onClicked: win.openDialogFor() }
                        GlassIconButton { icon: "save"; label: qsTr("Save")
                            onClicked: win.saveCurrent() } } }
                TextAreaLike { id: editor; width: parent.width
                               // Crossfade on tab switch (see switchTo).
                               NumberAnimation { id: editorFade
                                   target: editor; property: "opacity"
                                   to: 1; duration: Theme.fadeMs
                                   easing.type: Easing.OutCubic }
                               height: parent.height - 72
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
                               } }
                Row { width: parent.width; height: 20; spacing: 16
                    Text { color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           text: qsTr("%1 words · %2 characters · %3 lines")
                               .arg(win.wordCount()).arg(editor.text.length)
                               .arg(editor.text.length
                                    ? editor.text.split("\n").length : 0) }
                    Text { id: lineColText
                           color: activeFocus ? Theme.accent : Theme.muted
                           font.family: Theme.monoFont
                           font.pixelSize: Theme.subhead
                           text: win.cursorLineCol()
                           activeFocusOnTab: true
                        Keys.onSpacePressed: win.openGoTo()
                        Keys.onReturnPressed: win.openGoTo()
                        Keys.onEnterPressed: win.openGoTo()
                        MouseArea { anchors.fill: parent
                                    cursorShape: Qt.PointingHandCursor
                            onClicked: win.openGoTo() }
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Go to line")
                        Accessible.focusable: true
                        Accessible.onPressAction: win.openGoTo() }
                    Text { visible: mainArea.width >= 760
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           text: win.language }
                    Text { visible: mainArea.width >= 760
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           text: win.doc && win.doc.format
                                 ? win.doc.format : "" }
                    Text { color: win.doc && win.doc.dirty
                               ? Theme.accent : Theme.muted
                           font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           elide: Text.ElideRight
                           width: Math.max(60, parent.width
                               - (mainArea.width >= 760 ? 486 : 300))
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
                        width: findRow.implicitWidth + 16; height: 46; radius: 23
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
                Row { id: findRow; anchors.centerIn: parent; spacing: 8
                    GlassTextField { id: findField
                                     width: mainArea.width < 640 ? 104 : 170
                                     placeholder: qsTr("Find")
                                     anchors.verticalCenter: parent.verticalCenter
                                     onTextChanged: win.findStatus = findField.text
                                         ? qsTr("%1 matches").arg(win.matchCount()) : ""
                                     onAccepted: win.findNext(false) }
                    GlassTextField { id: replaceField
                                     width: mainArea.width < 640 ? 104 : 170
                                     placeholder: qsTr("Replace with")
                                     anchors.verticalCenter: parent.verticalCenter }
                    Text { visible: mainArea.width >= 640
                           width: 104; elide: Text.ElideRight
                           horizontalAlignment: Text.AlignHCenter
                           text: win.findStatus; color: Theme.muted
                           font.family: Theme.font
                           font.pixelSize: Theme.callout
                           anchors.verticalCenter: parent.verticalCenter }
                    GlassGroup { anchors.verticalCenter: parent.verticalCenter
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
                        // Match case is "Aa" in mac find bars; an
                        // eye glyph promised show/hide instead.
                        // Same geometry/states as GlassIconButton.
                        Rectangle { id: matchCaseButton
                                    width: Theme.iconButtonW
                                    height: Theme.iconButtonH
                                    radius: Theme.radiusCard
                                    anchors.verticalCenter: parent.verticalCenter
                                    scale: matchCaseArea.pressed
                                           && !Theme.reduceMotion
                                        ? Theme.pressScale : 1
                                    Behavior on scale { NumberAnimation {
                                        duration: Theme.reduceMotion
                                            ? 0 : Theme.pressMs
                                        easing.type: Easing.OutCubic } }
                                    color: win.matchCase ? Theme.selection
                                        : (matchCaseArea.containsMouse
                                           ? Theme.hover : "transparent")
                                    Behavior on color { ColorAnimation {
                                        duration: Theme.hoverMs } }
                                    border.width: activeFocus ? 2 : 0
                                    border.color: Theme.accent
                                    activeFocusOnTab: true
                            Keys.onSpacePressed: win.matchCase = !win.matchCase
                            Keys.onReturnPressed: win.matchCase = !win.matchCase
                            Keys.onEnterPressed: win.matchCase = !win.matchCase
                            Text { anchors.centerIn: parent
                                   text: qsTr("Aa")
                                   color: win.matchCase ? Theme.accent
                                                         : Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.callout
                                   font.weight: Font.DemiBold }
                            MouseArea { id: matchCaseArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                onClicked: { matchCaseButton.forceActiveFocus()
                                             win.matchCase = !win.matchCase } }
                            Accessible.role: Accessible.CheckBox
                            Accessible.name: qsTr("Match case")
                            Accessible.checked: win.matchCase
                            Accessible.onPressAction:
                                win.matchCase = !win.matchCase }
                        GlassIconButton { icon: "x"; label: qsTr("Close find")
                            onClicked: win.findOpen = false } } } }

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
                    Text { visible: mainArea.width >= 640
                           width: 260; elide: Text.ElideRight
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

            // Format capsule — floating over the editor.
            Rectangle { z: 19; anchors.fill: formatCapsule
                        anchors.margins: -2
                        anchors.topMargin: 4; anchors.bottomMargin: -6
                        radius: formatCapsule.radius + 2
                        color: Theme.shadowSoft
                        opacity: Theme.reduceTransparency ? 0 : 0.55 }
            Rectangle { id: formatCapsule; z: 20
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom; anchors.bottomMargin: 40
                        width: formatRow.implicitWidth + 16; height: 42
                        radius: 21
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
                Row { id: formatRow; anchors.centerIn: parent; spacing: 8
                    GlassGroup { anchors.verticalCenter: parent.verticalCenter
                        GlassIconButton { icon: "lyrics"; label: qsTr("Wrap lines")
                                          selected: win.wrap
                            onClicked: { win.wrap = !win.wrap
                                Doc.setSetting("wrap", win.wrap ? "1" : "0") } }
                        GlassIconButton { icon: "terminal"
                                          label: qsTr("Monospaced")
                                          selected: win.mono
                            onClicked: { win.mono = !win.mono
                                Doc.setSetting("mono", win.mono ? "1" : "0") } } }
                    GlassGroup { anchors.verticalCenter: parent.verticalCenter
                        GlassIconButton { id: sortButton; icon: "sort"
                                          label: qsTr("Lines")
                            onClicked: {
                                var p = sortButton.mapToItem(null, 0, 0)
                                sortMenu.openAt(p.x,
                                    p.y - sortMenu.menuHeight - 6) } } }
                    GlassGroup { anchors.verticalCenter: parent.verticalCenter
                        GlassIconButton { icon: "minus"; label: qsTr("Smaller text")
                            onClicked: win.setFontSize(win.fontSize - 1) }
                        GlassIconButton { icon: "plus"; label: qsTr("Larger text")
                            onClicked: win.setFontSize(win.fontSize + 1) } }
                    Text { text: win.fontSize + " px"; color: Theme.muted
                           font.family: Theme.monoFont
                           font.pixelSize: Theme.callout
                           anchors.verticalCenter: parent.verticalCenter } } }
        }
    }
    Shortcut { sequence: "Ctrl+O"; onActivated: win.openDialogFor() }
    Shortcut { sequence: "Ctrl+S"; onActivated: win.saveCurrent() }
    Shortcut { sequence: "Ctrl+Shift+S"
               onActivated: win.saveAsDialogFor() }
    Shortcut { sequence: "Ctrl+Z"; onActivated: win.undoEdit() }
    Shortcut { sequence: "Ctrl+Shift+Z"; onActivated: win.redoEdit() }
    Shortcut { sequence: "Ctrl+Y"; onActivated: win.redoEdit() }
    Shortcut { sequence: "Ctrl+T"
               onActivated: { win.stash(); win.newTab(win.untitledPath(), "") } }
    Shortcut { sequence: "Ctrl+W"; onActivated: win.closeTab(win.current) }
    Shortcut { sequence: "Ctrl+F"
               onActivated: { win.findOpen = !win.findOpen
                              if (win.findOpen) findField.forceActiveFocus()
                              else editor.forceActiveFocus() } }
    Shortcut { sequence: "Ctrl+G"; onActivated: win.openGoTo() }
    Shortcut { sequence: "Ctrl+Shift+A"
               onActivated: win.sortLines(false) }
    Shortcut { sequence: "Ctrl+Shift+D"
               onActivated: win.sortLines(true) }
    Shortcut { sequence: "Alt+Up"; onActivated: win.moveLines("up") }
    Shortcut { sequence: "Alt+Down"; onActivated: win.moveLines("down") }
    Shortcut { sequence: "Alt+Shift+Up"
               onActivated: win.moveLines("duplicate-up") }
    Shortcut { sequence: "Alt+Shift+Down"
               onActivated: win.moveLines("duplicate-down") }
    Shortcut { sequence: "Escape"; enabled: win.findOpen || win.gotoOpen
               onActivated: { win.findOpen = false; win.gotoOpen = false
                              editor.forceActiveFocus() } }
    Shortcut { sequence: "Ctrl+,"
               onActivated: prefsSheet.open() }

    // Platform file dialogs (portal chooser where the session
    // provides one; Qt's own dialog otherwise — never a typed
    // path as the only route). Open takes several files, one
    // tab each; Save As seeds the current name and defaults a
    // missing extension to .txt.
    FileDialog { id: openDialog; title: qsTr("Open")
                 fileMode: FileDialog.OpenFiles
                 nameFilters: Doc.dialogNameFilters()
        onAccepted: win.openUrls(selectedFiles) }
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
              id: "desc", shortcut: "Ctrl+Shift+D" } ]
        onTriggered: (index, id) => (id === "asc" || id === "desc")
            ? win.sortLines(id === "desc") : win.moveLines(id) }

    // Preferences — a sheet is the mac grammar here (TextEdit
    // Settings); every control writes the same saved settings the
    // format capsule uses, so the two never disagree.
    GlassSheet { id: prefsSheet; title: qsTr("Preferences")
                 sheetWidth: 480; sheetHeight: 330
        Column { anchors.fill: parent; spacing: 16
            GroupedSection { width: parent.width
                SettingsRow { label: qsTr("Wrap lines")
                    GlassToggle { on: win.wrap
                        onToggled: function(v) { win.wrap = v
                            Doc.setSetting("wrap", v ? "1" : "0") } } }
                SettingsRow { label: qsTr("Monospaced font")
                    GlassToggle { on: win.mono
                        onToggled: function(v) { win.mono = v
                            Doc.setSetting("mono", v ? "1" : "0") } } }
                SettingsRow { label: qsTr("Documents sidebar"); last: true
                    GlassToggle { on: win.sidebarOpen
                        onToggled: function(v) { win.sidebarOpen = v
                            Doc.setSetting("sidebar", v ? "1" : "0") } } } }
            GroupedSection { width: parent.width
                SettingsRow { label: qsTr("Text size"); last: true
                    Text { text: win.fontSize + " px"; color: Theme.muted
                           font.family: Theme.monoFont
                           font.pixelSize: Theme.callout
                           anchors.verticalCenter: parent.verticalCenter }
                    GlassSlider { width: 170; from: 11; to: 20; step: 1
                                  value: win.fontSize; suffix: " px"
                                  label: qsTr("Text size")
                        onMoved: function(v) { win.setFontSize(Math.round(v)) } } } }
            Text { width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   text: qsTr("Documents are plain text; each file's encoding and line endings are preserved on save. Preferences apply immediately and are saved for next time.") }
            Row { anchors.right: parent.right; spacing: 8
                GlassButton { label: qsTr("Done"); primary: true
                              onClicked: prefsSheet.close() } } } }
    Shortcut { sequence: "Ctrl++"; onActivated: win.setFontSize(win.fontSize + 1) }
    Shortcut { sequence: "Ctrl+-"; onActivated: win.setFontSize(win.fontSize - 1) }
}
