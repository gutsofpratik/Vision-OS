import QtQuick
import QtQuick.Window
import GlassUI
import GlassWriter
// Writer (frontend batch577, testing574 F1-F13): dirty-guard sheet
// gates New/Open/recent/close, Save-As overwrite confirm, material
// law (contentSurface + flush GlassSidebar + scroll-edge frost),
// responsive minimum, real File/Edit menus + Ctrl shortcuts, find
// count/wrap with focus kept in the Find field, basename recents in
// a scrollable sidebar, editor/recent context menus (inapplicable
// items removed, never faded), live Prefs, keyboard/AT chain.
// Preview text goes through Writer.previewMarkdown when the
// security285 backend is present (neutralises auto-fetch images);
// at this tip the method is absent and raw text is used, so the
// security285 Main.qml hunk is superseded by this line -- land its
// backend half and this binding picks it up with no further edit.
GlassWindow {
    id: win
    width: 960; height: 640; visible: true
    title: win.docName + (win.dirty ? qsTr(" — Edited") : "")
    color: "transparent" // GlassWindow body paints the rounded content (batch1137: no duplicate GlassSurface over the sidebar cut-out)
    appId: "org.glassos.writer"; appName: qsTr("Writer")
    function applyPrefs() {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }
    Component.onCompleted: win.applyPrefs()
    Connections { target: Prefs
        function onDarkChanged() { win.applyPrefs() }
        function onAccentChanged() { win.applyPrefs() }
        function onGlassAlphaChanged() { win.applyPrefs() }
        function onReduceTransparencyChanged() { win.applyPrefs() }
        function onIncreaseContrastChanged() { win.applyPrefs() }
        function onReduceMotionChanged() { win.applyPrefs() } }
    property string currentPath: ""
    property string savedText: ""
    property string status: qsTr("New document. Type a path like ~/Documents/note.md, then Open or Save.")
    property bool statusError: false
    property bool preview: false
    readonly property bool dirty: editor.text !== win.savedText
    readonly property string docName: win.currentPath.length > 0
        ? win.baseName(win.currentPath) : qsTr("Untitled")
    // Debounced word count (F11): recomputing trim+split over a
    // 2 MB document on every keystroke janks; CJK ideographs count
    // one word each instead of the whole run counting as one.
    property int words: 0
    Timer { id: wordTimer; interval: 300
        onTriggered: {
            var t = editor.text.trim()
            if (t.length === 0) { win.words = 0; return }
            var cjk = (t.match(/[\u3040-\u30ff\u3400-\u9fff\uac00-\ud7af]/g) || []).length
            var rest = t.replace(/[\u3040-\u30ff\u3400-\u9fff\uac00-\ud7af]/g, " ").trim()
            win.words = cjk + (rest.length === 0 ? 0 : rest.split(/\s+/).length)
        } }
    function baseName(p) {
        var s = String(p); var i = s.lastIndexOf("/")
        return i >= 0 ? s.substring(i + 1) : s
    }
    function folderName(p) {
        var s = String(p); var i = s.lastIndexOf("/")
        if (i <= 0) return ""
        var d = s.substring(0, i); var j = d.lastIndexOf("/")
        return j >= 0 ? d.substring(j + 1) : d
    }
    function expandPath(p) {
        var s = String(p || "").trim()
        if (s === "~") return Writer.home
        if (s.indexOf("~/") === 0) return Writer.home + s.substring(1)
        return s
    }
    function setStatus(msg, isError) {
        win.status = msg; win.statusError = !!isError
    }
    // --- F1 dirty guard: one sheet for New/Open/recent/close ---
    property var pendingAction: null
    property bool forceClose: false
    function guarded(action) {
        if (!win.dirty) { action(); return }
        win.pendingAction = action
        discardAlert.open()
    }
    closeGuard: function() {
        if (win.forceClose || !win.dirty) return true
        win.pendingAction = function() {
            win.forceClose = true; win.close() }
        discardAlert.open()
        return false
    }
    function doNew() {
        editor.text = ""; win.savedText = ""; win.currentPath = ""
        pathField.text = ""; win.preview = false
        win.setStatus(qsTr("New document."), false)
        editor.forceActiveFocus()
    }
    function doOpen(p) {
        var r = Writer.readFile(p)
        if (r.ok) {
            editor.text = r.text; win.savedText = r.text
            win.currentPath = r.path; pathField.text = r.path
            win.setStatus(qsTr("Opened ") + r.path, false)
        } else win.setStatus(r.error, true)
    }
    function requestOpen(p) {
        if (win.expandPath(p) === win.currentPath && win.currentPath.length > 0)
            return
        win.guarded(function() { win.doOpen(p) })
    }
    // --- F2 save / save-as overwrite confirm ---
    readonly property bool pathDiffers: pathField.text.trim().length > 0
        && win.expandPath(pathField.text) !== win.currentPath
    function doSave() {
        var r = Writer.writeFile(pathField.text, editor.text)
        if (r.ok) {
            win.savedText = editor.text; win.currentPath = r.path
            pathField.text = r.path
            win.setStatus(qsTr("Saved ") + r.path, false)
            return true
        }
        win.setStatus(r.error, true)
        return false
    }
    function save() {
        if (pathField.text.trim().length === 0) {
            win.setStatus(qsTr("Type a file path first, e.g. ~/Documents/note.md"), true)
            pathField.forceActiveFocus()
            return false
        }
        if (win.pathDiffers && Writer.exists(pathField.text)) {
            overwriteAlert.open()
            return false
        }
        return win.doSave()
    }
    // --- F6 find: count, wrap note, focus stays in Find field ---
    function findNext() {
        var q = findField.text
        if (q.length === 0) return
        if (win.preview) win.preview = false
        var hay = editor.text.toLowerCase(); var needle = q.toLowerCase()
        var total = 0; var at = -1
        for (var i = hay.indexOf(needle); i >= 0; i = hay.indexOf(needle, i + 1))
            total++
        if (total === 0) {
            win.setStatus(qsTr("Not found: ") + q, true); return
        }
        var idx = hay.indexOf(needle, editor.cursorPosition)
        var wrapped = false
        if (idx < 0) { idx = hay.indexOf(needle, 0); wrapped = true }
        var nth = 0
        for (var j = hay.indexOf(needle); j >= 0 && j <= idx;
             j = hay.indexOf(needle, j + 1)) nth++
        editor.select(idx, idx + q.length)
        if (idx < flick.contentY
                || idx >= 0 && editor.positionToRectangle(idx).y
                       > flick.contentY + flick.height)
            flick.contentY = Math.max(0,
                editor.positionToRectangle(idx).y - 40)
        win.setStatus(qsTr("%1 of %2").arg(nth).arg(total)
            + (wrapped ? qsTr(" · wrapped to start") : ""), false)
        findField.forceActiveFocus()
    }
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("New"), action: "app:new" },
            { label: qsTr("Open…"), action: "app:open" },
            { sep: true },
            { label: qsTr("Save"), action: "app:save" },
            { label: qsTr("Save As…"), action: "app:save-as" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Undo"), action: "app:undo" },
            { label: qsTr("Redo"), action: "app:redo" },
            { sep: true },
            { label: qsTr("Cut"), action: "app:cut" },
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"), action: "app:select-all" },
            { sep: true },
            { label: qsTr("Find…"), action: "app:find" },
            { label: qsTr("Find Next"), action: "app:find-next" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Writer"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "new") win.guarded(win.doNew)
        else if (actionId === "open") pathField.forceActiveFocus()
        else if (actionId === "save") win.save()
        else if (actionId === "save-as") {
            pathField.forceActiveFocus(); pathField.selectAll()
            win.setStatus(qsTr("Type the new path, then Save."), false)
        } else if (actionId === "find") findField.forceActiveFocus()
        else if (actionId === "find-next") win.findNext()
    }
    Shortcut { sequence: "Ctrl+S"; onActivated: win.save() }
    Shortcut { sequence: "Ctrl+N"; onActivated: win.guarded(win.doNew) }
    Shortcut { sequence: "Ctrl+O"; onActivated: pathField.forceActiveFocus() }
    Shortcut { sequence: "Ctrl+F"; onActivated: findField.forceActiveFocus() }
    Shortcut { sequence: "Ctrl+G"; onActivated: win.findNext() }
    Shortcut { sequence: "F3"; onActivated: win.findNext() }

    GlassAlert { id: discardAlert
        title: qsTr("Save changes to “%1”?").arg(win.docName)
        message: qsTr("Your changes will be lost if you don't save them.")
        buttons: [
            { label: qsTr("Save"), role: "primary", id: "save" },
            { label: qsTr("Don't Save"), role: "destructive", id: "discard" },
            { label: qsTr("Cancel"), role: "secondary", id: "cancel" } ]
        onButtonClicked: id => {
            var act = win.pendingAction; win.pendingAction = null
            if (id === "save") { if (win.save() && act) act() }
            else if (id === "discard" && act) act()
        } }
    GlassAlert { id: overwriteAlert
        title: qsTr("Replace “%1”?").arg(win.baseName(pathField.text))
        message: qsTr("A file with that name already exists. Replacing it overwrites its contents.")
        buttons: [
            { label: qsTr("Replace"), role: "primary", id: "replace" },
            { label: qsTr("Cancel"), role: "secondary", id: "cancel" } ]
        onButtonClicked: id => { if (id === "replace") win.doSave() } }
    // F8 editor context menu: only applicable items, never faded.
    GlassContextMenu { id: editorMenu
        onTriggered: (index, id) => {
            if (id === "cut") editor.cut()
            else if (id === "copy") editor.copy()
            else if (id === "paste") editor.paste()
            else if (id === "select-all") editor.selectAll()
            else if (id === "find") findField.forceActiveFocus()
            else if (id === "preview-copy") previewText.copy()
            else if (id === "preview-select-all") previewText.selectAll()
        } }
    property string menuRecent: ""
    GlassContextMenu { id: recentMenu
        model: [
            { label: qsTr("Open"), id: "open" },
            { label: qsTr("Copy Path"), id: "copy-path" },
            { separator: true },
            { label: qsTr("Remove from Recents"), id: "remove" } ]
        onTriggered: (index, id) => {
            if (id === "open") win.requestOpen(win.menuRecent)
            else if (id === "remove") Writer.removeRecent(win.menuRecent)
            else if (id === "copy-path") {
                clipHelper.text = win.menuRecent
                clipHelper.selectAll(); clipHelper.copy()
            } } }
    TextEdit { id: clipHelper; visible: false; font.family: Theme.font }

    GlassPanel {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; radius: 0; z: 2
        TrafficLights { documentModified: win.dirty
                        anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.visibility === Window.Maximized
                            ? win.showNormal() : win.showMaximized() }
        Text { anchors.left: parent.left; anchors.leftMargin: 84
                anchors.right: toolbarRow.left; anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                elide: Text.ElideRight; textFormat: Text.PlainText
                text: win.docName + (win.dirty ? " •" : "")
                color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true
                Accessible.role: Accessible.Heading
                Accessible.name: win.docName
                    + (win.dirty ? qsTr(", edited") : "") }
        Row { id: toolbarRow
              anchors.right: parent.right; anchors.rightMargin: 54
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassButton { label: qsTr("New")
                onClicked: win.guarded(win.doNew) }
            GlassButton { label: win.preview ? qsTr("Edit") : qsTr("Preview")
                          onClicked: win.preview = !win.preview }
            GlassButton { label: win.pathDiffers ? qsTr("Save As") : qsTr("Save")
                          primary: true
                          enabled: win.dirty || win.pathDiffers
                          onClicked: win.save() } }
    }

    // F3/F4/F7: flush frosted sidebar, narrows at small widths,
    // recents scroll instead of running off the window.
    GlassSidebar { id: sidebar
        anchors.top: parent.top; anchors.topMargin: Theme.toolbarHeight
        anchors.left: parent.left; anchors.bottom: parent.bottom
        width: win.width < 380 ? 0 : win.width < 620 ? 140 : Theme.sidebarWidth
        visible: width > 0; clip: true; squareTop: true; scrollEdge: true
        Flickable { id: sideFlick; anchors.fill: parent; clip: true
            contentHeight: sideCol.height
            Column { id: sideCol; width: sideFlick.width; spacing: 4
                Item { width: 1; height: 12 }
                Text { x: 12; text: qsTr("Recent"); color: Theme.muted
                       font.family: Theme.font; font.pixelSize: Theme.fontSize
                       font.bold: true; textFormat: Text.PlainText }
                EmptyState { width: Math.max(0, sideCol.width - 20)
                             visible: Writer.recent.length === 0
                             anchors.horizontalCenter: parent.horizontalCenter
                             glyph: "▭"; title: qsTr("Nothing recent")
                             detail: qsTr("Files you open or save appear here.") }
                Repeater { model: Writer.recent
                    SidebarItem { required property string modelData
                        label: win.baseName(modelData)
                        badge: sidebar.width < 180 ? "" : win.folderName(modelData)
                        selected: win.currentPath === modelData
                        onClicked: win.requestOpen(modelData)
                        onRightClicked: (x, y) => {
                            win.menuRecent = modelData
                            recentMenu.openAt(x, y) } } }
                Item { width: 1; height: 8 } } }
        GlassScrollBar { target: sideFlick } }

    Item { id: content
        anchors.top: parent.top; anchors.topMargin: Theme.toolbarHeight
        anchors.left: sidebar.right; anchors.right: parent.right
        anchors.bottom: parent.bottom
        Row { id: pathRow; x: 16; y: 8; width: parent.width - 32; spacing: 8
            GlassTextField { id: pathField
                width: Math.max(70, pathRow.width - openBtn.width
                    - findField.width - (findBtn.visible ? findBtn.width + 8 : 0) - 16)
                placeholder: qsTr("~/Documents/note.md")
                label: qsTr("File path")
                onAccepted: win.requestOpen(text) }
            GlassButton { id: openBtn; label: qsTr("Open")
                onClicked: win.requestOpen(pathField.text) }
            GlassTextField { id: findField
                width: content.width < 560 ? 80 : 130
                placeholder: qsTr("Find"); label: qsTr("Find")
                clearButton: true
                onAccepted: win.findNext()
                Keys.onEscapePressed: {
                    findField.text = ""; editor.forceActiveFocus() } }
            GlassButton { id: findBtn; label: qsTr("Find")
                visible: content.width >= 420
                onClicked: win.findNext() } }
        Flickable { id: flick
            anchors.top: pathRow.bottom; anchors.topMargin: 8
            anchors.left: parent.left; anchors.leftMargin: 16
            anchors.right: parent.right; anchors.rightMargin: 16
            anchors.bottom: statusLine.top; anchors.bottomMargin: 8
            clip: true
            contentHeight: Math.max(editor.height, previewText.height)
            TextEdit { id: editor; visible: !win.preview
                       width: flick.width
                       height: Math.max(implicitHeight, flick.height)
                       leftPadding: 8; rightPadding: 8
                       topPadding: 6; bottomPadding: 6
                       color: Theme.text; font.family: Theme.monoFont
                       font.pixelSize: 14
                       wrapMode: TextEdit.Wrap; selectByMouse: true
                       selectionColor: Theme.selection
                       Accessible.name: qsTr("Document text")
                       onTextChanged: wordTimer.restart()
                       // F10: Tab leaves the document (mac focus
                       // chain) instead of trapping the keyboard.
                       Keys.onTabPressed: findField.forceActiveFocus()
                       Keys.onBacktabPressed: pathField.forceActiveFocus()
                       onCursorRectangleChanged: {
                           if (cursorRectangle.y + cursorRectangle.height > flick.contentY + flick.height)
                               flick.contentY = cursorRectangle.y + cursorRectangle.height - flick.height
                           else if (cursorRectangle.y < flick.contentY)
                               flick.contentY = cursorRectangle.y
                       }
                       MouseArea { anchors.fill: parent
                           acceptedButtons: Qt.RightButton
                           onClicked: mouse => {
                               var items = []
                               if (editor.selectionEnd > editor.selectionStart) {
                                   items.push({ label: qsTr("Cut"), id: "cut" })
                                   items.push({ label: qsTr("Copy"), id: "copy" })
                               }
                               if (editor.canPaste)
                                   items.push({ label: qsTr("Paste"), id: "paste" })
                               if (editor.text.length > 0)
                                   items.push({ label: qsTr("Select All"), id: "select-all" })
                               if (items.length > 0)
                                   items.push({ separator: true })
                               items.push({ label: qsTr("Find…"), id: "find" })
                               editorMenu.model = items
                               var p = editor.mapToItem(null, mouse.x, mouse.y)
                               editorMenu.openAt(p.x, p.y)
                           } } }
            Text { visible: !win.preview && editor.text.length === 0
                   x: 8; y: 6; text: qsTr("Start writing…")
                   color: Theme.muted; font.family: Theme.monoFont
                   font.pixelSize: 14; textFormat: Text.PlainText }
            // F12: selectable preview, accent links, deliberate open.
            TextEdit { id: previewText; visible: win.preview
                       width: flick.width
                       height: Math.max(implicitHeight, flick.height)
                       leftPadding: 8; rightPadding: 8
                       topPadding: 6; bottomPadding: 6
                       readOnly: true; selectByMouse: true
                       wrapMode: TextEdit.Wrap; color: Theme.text
                       font.family: Theme.font; font.pixelSize: 14
                       selectionColor: Theme.selection
                       palette.link: Theme.accentText
                       textFormat: TextEdit.MarkdownText
                       text: Writer.previewMarkdown
                           ? Writer.previewMarkdown(editor.text)
                           : editor.text
                       Accessible.name: qsTr("Preview")
                       onLinkActivated: link => {
                           var r = Writer.openLink(link)
                           if (!r.ok) win.setStatus(r.error, true)
                           else win.setStatus(qsTr("Opened link: ") + link, false)
                       }
                       MouseArea { anchors.fill: parent
                           acceptedButtons: Qt.RightButton
                           onClicked: mouse => {
                               var items = []
                               if (previewText.selectionEnd > previewText.selectionStart)
                                   items.push({ label: qsTr("Copy"), id: "preview-copy" })
                               if (previewText.text.length > 0)
                                   items.push({ label: qsTr("Select All"), id: "preview-select-all" })
                               if (items.length === 0) return
                               editorMenu.model = items
                               var p = previewText.mapToItem(null, mouse.x, mouse.y)
                               editorMenu.openAt(p.x, p.y)
                           } } } }
        GlassScrollEdge { edge: "top"; z: 1
            anchors.top: flick.top; anchors.left: flick.left
            anchors.right: flick.right
            strength: Math.max(0, Math.min(1, flick.contentY / 28))
            active: strength > 0.02 }
        GlassScrollEdge { edge: "bottom"; z: 1
            anchors.bottom: flick.bottom; anchors.left: flick.left
            anchors.right: flick.right
            strength: Math.max(0, Math.min(1, (flick.contentHeight - flick.height - flick.contentY) / 28))
            active: strength > 0.02 }
        GlassScrollBar { target: flick }
        Text { id: statusLine
               anchors.left: parent.left; anchors.leftMargin: 16
               anchors.right: parent.right; anchors.rightMargin: 16
               anchors.bottom: parent.bottom; anchors.bottomMargin: 8
               elide: Text.ElideRight; textFormat: Text.PlainText
               color: win.statusError ? Theme.dangerText : Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.fontSize
               text: win.words + qsTr(" words · ") + editor.text.length
                   + qsTr(" characters · ") + win.status
               Accessible.role: Accessible.StaticText
               Accessible.name: win.status } }
}
