import QtQuick
import QtQuick.Window
import GlassUI
import GlassCode
// Code (frontend602, testing599 F1-F14): editor with Recent,
// line numbers and local run. Material law: pure
// contentSurface detail, one heavily frosted flush
// GlassSidebar (wallpaper colour carries it, Clear truly
// clear / Tinted firmer via Theme.sidebarGlass), window
// transparent so the sidebar pane cut-out works. Unsaved
// edits are never silently discarded (Save/Discard/Cancel
// on open/new/close), the gutter shares the editor's exact
// line height, output is PlainText and selectable. No
// invented options: only what the backend actually does
// (open/save/run python3/node, 5 s timeout) is offered; no
// debugger or language server is claimed.
GlassWindow {
    id: win
    width: 1024; height: 680; visible: true; title: qsTr("Code")
    color: "transparent" // rounded GlassSurface paints the body; an opaque window colour squares the corners
    GlassSurface { anchors.fill: parent; z: -1; color: Theme.contentSurface }
    sidebarPaneWidth: win.sidebarWidth
    appId: "org.glassos.Code"; appName: qsTr("Code")
    glassControls: false
    canUndo: editor.canUndo; canRedo: editor.canRedo
    onUndoRequested: editor.undo()
    onRedoRequested: editor.redo()
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("New"), action: "app:new" },
            { label: qsTr("Open"), action: "app:open" },
            { label: qsTr("Save"), action: "app:save" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Undo"), action: "app:undo" },
            { label: qsTr("Redo"), action: "app:redo" },
            { sep: true },
            { label: qsTr("Find"), action: "app:find" },
            { label: qsTr("Select All"), action: "app:select-all" } ] },
        { title: qsTr("Run"), items: [
            { label: qsTr("Run"), action: "app:run" },
            { sep: true },
            { label: qsTr("Python"), action: "app:lang-python" },
            { label: qsTr("JavaScript"), action: "app:lang-javascript" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Code"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "new") win.requestNew()
        else if (actionId === "open") pathField.forceActiveFocus()
        else if (actionId === "save") win.save()
        else if (actionId === "undo") editor.undo()
        else if (actionId === "redo") editor.redo()
        else if (actionId === "find") win.openFind()
        else if (actionId === "select-all") {
            editor.forceActiveFocus(); editor.selectAll()
        } else if (actionId === "run") win.run()
        else if (actionId === "lang-python") win.setLanguage("python")
        else if (actionId === "lang-javascript")
            win.setLanguage("javascript")
    }
    // Veto close while dirty; the alert's Discard re-closes
    // with _closeArmed set. Save-then-close saves first and
    // only closes when the write actually landed.
    property bool _closeArmed: false
    closeGuard: function() {
        if (!win.dirty || win._closeArmed) return true
        win._pendingAction = "close"
        dirtyAlert.open()
        return false
    }

    readonly property int sidebarWidth: win.width < 640
        ? Math.max(132, Math.round(win.width * 0.34)) : 220
    readonly property bool narrow: win.width < 640
    readonly property bool shortWin: win.height < 480
    property string currentPath: ""
    property string savedText: ""
    property string language: "python"
    property string interp: ""
    property string output: ""
    property string status: qsTr("New buffer. Open a .py/.js file or type a path and Save.")
    property bool statusError: false
    property bool findOpen: false
    property string _pendingAction: ""   // open:<path> | new | close
    property string _menuPath: ""
    property double _lastOpenAt: 0
    property string _lastOpenPath: ""
    readonly property bool dirty: editor.text !== win.savedText
    readonly property int lineCount: editor.text.split("\n").length
    // Stored recents may be legacy/corrupt (duplicates, far
    // over the remember() cap of 12): dedupe for display,
    // keep every entry reachable in the scrolling sidebar.
    readonly property var recentList: {
        var seen = ({}), out = []
        var r = Code.recent || []
        for (var i = 0; i < r.length; ++i) {
            var p = String(r[i])
            if (p.length > 0 && !seen[p]) { seen[p] = true; out.push(p) }
        }
        return out
    }
    // One shared line metric: gutter and editor must never
    // drift (F3). lineHeightMode Fixed pins both to 18px.
    readonly property int editorLineHeight: 18

    function applyPrefs() {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }
    Connections { target: Prefs
        function onDarkChanged() { win.applyPrefs() }
        function onAccentChanged() { win.applyPrefs() }
        function onGlassAlphaChanged() { win.applyPrefs() }
        function onReduceTransparencyChanged() { win.applyPrefs() }
        function onIncreaseContrastChanged() { win.applyPrefs() }
        function onReduceMotionChanged() { win.applyPrefs() } }
    Component.onCompleted: { win.applyPrefs(); win.refreshInterp() }

    function refreshInterp() { win.interp = Code.interpreterFor(win.language) }
    function setLanguage(lang) { win.language = lang; win.refreshInterp() }
    function baseName(p) {
        var s = String(p), i = s.lastIndexOf("/")
        return i >= 0 ? s.substring(i + 1) : s
    }
    function parentName(p) {
        var s = String(p), i = s.lastIndexOf("/")
        if (i <= 0) return ""
        var j = s.lastIndexOf("/", i - 1)
        return s.substring(j + 1, i)
    }
    // Case-insensitive extension map; unknown extensions
    // reset to python instead of keeping a stale language.
    function languageForPath(p) {
        var s = String(p).toLowerCase()
        if (s.endsWith(".js") || s.endsWith(".mjs")
                || s.endsWith(".cjs")) return "javascript"
        return "python"
    }
    function setStatus(msg, isError) {
        win.status = msg; win.statusError = !!isError
    }
    function focusRecentRow() {
        for (var i = 0; i < recentCol.children.length; ++i) {
            var c = recentCol.children[i]
            if (c.isSidebarItem && c.recentPath === win.currentPath) {
                c.forceActiveFocus(); return
            }
        }
    }
    function doOpen(p) {
        var r = Code.readFile(p)
        if (r.ok) {
            editor.text = r.text; win.savedText = r.text
            win.currentPath = r.path; pathField.text = r.path
            win.setLanguage(win.languageForPath(r.path))
            win.setStatus(qsTr("Opened ") + r.path, false)
            flick.contentX = 0; flick.contentY = 0
            // remember() reorders Recent and rebuilds the
            // delegates, which used to drop keyboard focus
            // to the root (F5): restore it to the opened row
            // once the new delegates exist. A second open of
            // the same file in quick succession is a
            // double-click: focus the editor instead.
            var now = Date.now()
            var dbl = win._lastOpenPath === r.path
                      && now - win._lastOpenAt < 1000
            win._lastOpenPath = r.path; win._lastOpenAt = now
            Qt.callLater(function() {
                if (dbl) editor.forceActiveFocus()
                else win.focusRecentRow()
            })
        } else win.setStatus(r.error, true)
    }
    function requestOpen(p) {
        if (String(p).trim().length === 0) {
            win.setStatus(qsTr("Type a file path first, e.g. ~/code/main.py"), true)
            return
        }
        if (win.dirty && p !== win.currentPath) {
            win._pendingAction = "open:" + p
            dirtyAlert.open()
            return
        }
        win.doOpen(p)
    }
    function doNew() {
        editor.text = ""; win.savedText = ""; win.currentPath = ""
        pathField.text = ""; win.output = ""
        win.setLanguage("python")
        win.setStatus(qsTr("New buffer. Open a .py/.js file or type a path and Save."), false)
        editor.forceActiveFocus()
    }
    function requestNew() {
        if (win.dirty) {
            win._pendingAction = "new"; dirtyAlert.open(); return
        }
        win.doNew()
    }
    function runPending() {
        var a = win._pendingAction; win._pendingAction = ""
        if (a === "new") win.doNew()
        else if (a === "close") { win._closeArmed = true; win.close() }
        else if (a.indexOf("open:") === 0) win.doOpen(a.substring(5))
    }
    // Returns true only when the buffer is actually saved.
    function save() {
        if (pathField.text.trim().length === 0) {
            win.setStatus(qsTr("Type a file path first, e.g. ~/code/main.py"), true)
            pathField.forceActiveFocus()
            return false
        }
        // Warn instead of silently writing one language into
        // the other's file (F6): first Save explains, the
        // language buttons / path fix it, nothing is written.
        var want = win.languageForPath(pathField.text.trim())
        var lower = pathField.text.trim().toLowerCase()
        var known = lower.endsWith(".py") || lower.endsWith(".js")
                    || lower.endsWith(".mjs") || lower.endsWith(".cjs")
        if (known && want !== win.language) {
            win.setStatus(qsTr("Not saved: this is a %1 buffer but the path is a %2 file. Switch language or change the path.")
                .arg(win.language === "python" ? "Python" : "JavaScript")
                .arg(want === "python" ? "Python" : "JavaScript"), true)
            return false
        }
        var r = Code.writeFile(pathField.text, editor.text)
        if (r.ok) {
            win.savedText = editor.text; win.currentPath = r.path
            pathField.text = r.path
            win.setStatus(qsTr("Saved ") + r.path, false)
            return true
        }
        win.setStatus(r.error, true)
        return false
    }
    function run() {
        if (win.interp.length === 0) {
            var r0 = Code.runBuffer(win.language, editor.text)
            win.output = r0.output
            win.setStatus(r0.error, true)
            return
        }
        win.setStatus(qsTr("Running…"), false)
        var r = Code.runBuffer(win.language, editor.text)
        win.output = r.output
        win.setStatus(r.error.length > 0 ? r.error
            : qsTr("Finished, exit code ") + r.exitCode,
            r.error.length > 0)
    }
    function lineNumbers() {
        var a = []
        for (var i = 1; i <= win.lineCount; ++i) a.push(i)
        return a.join("\n")
    }
    property real _menuX: 0; property real _menuY: 0
    function openRecentMenu(x, y) {
        // Timer, not callLater: the delegate that asked is
        // destroyed by remember()'s reorder mid-handler, and
        // the menu must open after doOpen's focus restore or
        // it steals focus and dismisses itself.
        win._menuX = x; win._menuY = y; menuTimer.restart()
    }
    function focusEditor() { editor.forceActiveFocus() }
    function openFind() {
        win.findOpen = true
        findField.forceActiveFocus(); findField.selectAll()
    }
    function findNext() {
        var q = findField.text
        if (q.length === 0) return
        var from = Math.max(editor.selectionEnd, editor.cursorPosition)
        var idx = editor.text.indexOf(q, from)
        if (idx < 0) idx = editor.text.indexOf(q, 0)
        if (idx < 0) {
            win.setStatus(qsTr("Not found: ") + q, true); return
        }
        editor.select(idx, idx + q.length)
        editor.cursorPosition = idx + q.length
        win.setStatus(qsTr("Found at character ") + (idx + 1), false)
    }

    Shortcut { sequence: "Ctrl+S"; enabled: !dirtyAlert.shown
               onActivated: win.save() }
    Shortcut { sequence: "Ctrl+N"; enabled: !dirtyAlert.shown
               onActivated: win.requestNew() }
    Shortcut { sequence: "Ctrl+O"; enabled: !dirtyAlert.shown
               onActivated: pathField.forceActiveFocus() }
    Shortcut { sequence: "Ctrl+F"; enabled: !dirtyAlert.shown
               onActivated: win.openFind() }
    Shortcut { sequence: "Ctrl+R"; enabled: !dirtyAlert.shown
               onActivated: win.run() }

    GlassAlert { id: dirtyAlert
        title: qsTr("Save changes before continuing?")
        message: qsTr("This buffer has unsaved changes. Save them, discard them, or cancel and keep editing.")
        buttons: [
            { label: qsTr("Save"), role: "primary", id: "save" },
            { label: qsTr("Discard"), role: "destructive", id: "discard" },
            { label: qsTr("Cancel"), role: "secondary", id: "cancel" } ]
        onButtonClicked: id => {
            if (id === "save") { if (win.save()) win.runPending() }
            else if (id === "discard") win.runPending()
            else win._pendingAction = ""
        } }
    Timer { id: menuTimer; interval: 80
        onTriggered: recentMenu.openAt(win._menuX, win._menuY) }
    GlassContextMenu { id: recentMenu
        model: [{ label: qsTr("Open"), id: "open" }]
        onTriggered: (index, id) => {
            if (id === "open") win.requestOpen(win._menuPath)
        } }

    // ---- Sidebar: the one transparent, heavily frosted
    // pane, flush full-height; traffic lights live in it.
    GlassSidebar { id: sidebar; clip: true; scrollEdge: true
        anchors.top: parent.top; anchors.bottom: parent.bottom
        anchors.left: parent.left; width: win.sidebarWidth
        TrafficLights { LayoutMirroring.enabled: false
                        anchors.left: parent.left
                        anchors.leftMargin: 14
                        anchors.top: parent.top; anchors.topMargin: 15
                        z: 2
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.visibility === Window.Maximized
                            ? win.showNormal() : win.showMaximized() }
        Text { x: 12; y: Theme.toolbarHeight + 4
               text: qsTr("Recent"); color: Theme.muted
               textFormat: Text.PlainText
               font.family: Theme.font; font.pixelSize: Theme.fontSize
               font.bold: true }
        EmptyState { width: parent.width - 16
                     anchors.horizontalCenter: parent.horizontalCenter
                     y: Theme.toolbarHeight + 44
                     visible: win.recentList.length === 0
                     icon: "code"
                     title: qsTr("Nothing recent")
                     detail: qsTr("Files you open or save appear here.") }
        Flickable { id: recentFlick; clip: true
            anchors.top: parent.top
            anchors.topMargin: Theme.toolbarHeight + 30
            anchors.bottom: parent.bottom; anchors.bottomMargin: 8
            anchors.left: parent.left; anchors.right: parent.right
            contentHeight: recentCol.height
            contentWidth: width
            Column { id: recentCol; x: 8; width: recentFlick.width - 16
                     spacing: 2
                Repeater { model: win.recentList
                    SidebarItem { required property string modelData
                        property string recentPath: modelData
                        label: win.baseName(modelData)
                        badge: win.parentName(modelData)
                        selected: win.currentPath === modelData
                        Accessible.name: modelData
                        onClicked: win.requestOpen(modelData)
                        onRightClicked: (x, y) => {
                            // Menu first: requestOpen rebuilds
                            // this delegate, killing the context.
                            win._menuPath = modelData
                            win.openRecentMenu(x, y)
                            if (win.currentPath !== modelData)
                                win.requestOpen(modelData)
                        }
                        // Middle-click opens too; the overlay
                        // accepts only the middle button, left
                        // and right reach the row beneath.
                        MouseArea { anchors.fill: parent
                            acceptedButtons: Qt.MiddleButton
                            onClicked: win.requestOpen(parent.recentPath) }
                    } } } }
        // Double-click a Recent row focuses the editor. At
        // sidebar level, not delegate level: remember()
        // rebuilds delegates after the first click.
        MouseArea { anchors.fill: recentFlick; z: 3
            acceptedButtons: Qt.LeftButton
            propagateComposedEvents: true
            onClicked: mouse => { mouse.accepted = false }
            onDoubleClicked: mouse => {
                mouse.accepted = false
                Qt.callLater(win.focusEditor)
            } }
        GlassScrollBar { target: recentFlick
            anchors.right: parent.right; anchors.rightMargin: 2
            anchors.top: recentFlick.top; anchors.bottom: recentFlick.bottom } }

    // ---- Content: pure opaque surface, never glass.
    Rectangle { id: content; color: Theme.contentSurface
        anchors.top: parent.top; anchors.bottom: parent.bottom
        anchors.left: sidebar.right; anchors.right: parent.right

        Item { id: toolbar; height: Theme.toolbarHeight
            anchors.top: parent.top; anchors.left: parent.left
            anchors.right: parent.right
            Text { anchors.left: parent.left; anchors.leftMargin: 16
                   anchors.verticalCenter: parent.verticalCenter
                   width: Math.max(0, toolbarRow.x - 24)
                   elide: Text.ElideRight; textFormat: Text.PlainText
                   text: (win.currentPath.length > 0
                          ? win.baseName(win.currentPath) : qsTr("Code"))
                         + (win.dirty ? " •" : "")
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: 15; font.bold: true }
            Row { id: toolbarRow; spacing: 8
                  anchors.right: parent.right; anchors.rightMargin: 54
                  anchors.verticalCenter: parent.verticalCenter
                GlassButton { label: qsTr("Save")
                    enabled: win.dirty
                              || pathField.text.trim().length > 0
                    onClicked: win.save() }
                GlassButton { label: qsTr("Run"); primary: true
                    enabled: win.interp.length > 0
                    onClicked: win.run() } } }

        Row { id: pathRow; spacing: 8
            anchors.top: toolbar.bottom; anchors.topMargin: 2
            anchors.left: parent.left; anchors.leftMargin: 16
            anchors.right: parent.right; anchors.rightMargin: 16
            height: 32
            GlassTextField { id: pathField
                width: parent.width - openBtn.width - 8
                label: qsTr("File path")
                placeholder: qsTr("~/code/main.py")
                onAccepted: win.requestOpen(text)
                Keys.onEscapePressed: function(event) {
                    pathField.text = win.currentPath
                    editor.forceActiveFocus(); event.accepted = true
                } }
            GlassButton { id: openBtn; label: qsTr("Open")
                onClicked: win.requestOpen(pathField.text) } }

        Row { id: findRow; spacing: 8; visible: win.findOpen
            anchors.top: pathRow.bottom; anchors.topMargin: 6
            anchors.left: parent.left; anchors.leftMargin: 16
            anchors.right: parent.right; anchors.rightMargin: 16
            height: visible ? 32 : 0
            GlassTextField { id: findField
                width: parent.width - findBtn.width - 8
                label: qsTr("Find"); placeholder: qsTr("Find")
                onAccepted: win.findNext()
                Keys.onEscapePressed: function(event) {
                    win.findOpen = false
                    editor.forceActiveFocus(); event.accepted = true
                } }
            GlassButton { id: findBtn; label: qsTr("Find Next")
                onClicked: win.findNext() } }

        Row { id: editorRow; spacing: 0
            anchors.top: findRow.bottom; anchors.topMargin: 8
            anchors.left: parent.left; anchors.leftMargin: 8
            anchors.right: parent.right; anchors.rightMargin: 8
            anchors.bottom: outputHeader.top; anchors.bottomMargin: 6
            Flickable { id: lineFlick; width: 48
                        height: parent.height
                        clip: true; interactive: false
                        contentHeight: lineText.height
                Text { id: lineText; width: 40
                       horizontalAlignment: Text.AlignRight
                       color: Theme.muted; font.family: Theme.monoFont
                       font.pixelSize: 13; textFormat: Text.PlainText
                       lineHeight: win.editorLineHeight
                       lineHeightMode: Text.FixedHeight
                       text: win.lineNumbers() } }
            Flickable { id: flick; width: parent.width - 48
                        height: parent.height; clip: true
                        contentHeight: Math.max(editor.height, height)
                        contentWidth: Math.max(editor.width, width)
                        onContentYChanged: lineFlick.contentY = contentY
                TextEdit { id: editor
                    width: Math.max(implicitWidth, flick.width)
                    height: Math.max(implicitHeight, flick.height)
                    color: Theme.text; font.family: Theme.monoFont
                    font.pixelSize: 13; textFormat: TextEdit.PlainText
                    // TextEdit has no FixedHeight line mode; its
                    // natural 13px line is 18px, which is exactly
                    // what the gutter pins itself to (F3).
                    wrapMode: TextEdit.NoWrap; selectByMouse: true
                    selectionColor: Theme.selection
                    Accessible.role: Accessible.EditableText
                    Accessible.name: qsTr("Code editor")
                    Keys.onTabPressed: function(event) {
                        editor.insert(editor.cursorPosition, "    ")
                        event.accepted = true
                    }
                    Keys.onBacktabPressed: function(event) {
                        // Shift+Tab dedents the current line.
                        var pos = editor.cursorPosition
                        var start = editor.text.lastIndexOf("\n", pos - 1) + 1
                        var n = 0
                        while (n < 4 && editor.text.charAt(start + n) === " ")
                            ++n
                        if (n > 0) editor.remove(start, start + n)
                        event.accepted = true
                    }
                    onCursorRectangleChanged: {
                        var r = cursorRectangle
                        if (r.y + r.height > flick.contentY + flick.height)
                            flick.contentY = r.y + r.height - flick.height
                        else if (r.y < flick.contentY)
                            flick.contentY = r.y
                        if (r.x + r.width > flick.contentX + flick.width)
                            flick.contentX = r.x + r.width - flick.width
                        else if (r.x < flick.contentX)
                            flick.contentX = Math.max(0, r.x - 8)
                    } } } }
        GlassScrollBar { target: flick
            anchors.right: parent.right; anchors.rightMargin: 2
            anchors.top: editorRow.top; anchors.bottom: editorRow.bottom }

        Item { id: outputHeader; height: 26
            anchors.left: parent.left; anchors.right: parent.right
            anchors.bottom: outputFlick.top; anchors.bottomMargin: 2
            Text { anchors.left: parent.left; anchors.leftMargin: 16
                   anchors.verticalCenter: parent.verticalCenter
                   visible: !win.narrow
                   text: qsTr("Output"); color: Theme.muted
                   textFormat: Text.PlainText
                   font.family: Theme.font
                   font.pixelSize: Theme.fontSize; font.bold: true }
            Row { spacing: 6
                  anchors.right: parent.right; anchors.rightMargin: 12
                  anchors.verticalCenter: parent.verticalCenter
                GlassButton { label: qsTr("Python"); small: true
                    primary: win.language === "python"
                    onClicked: win.setLanguage("python") }
                GlassButton { label: qsTr("JavaScript"); small: true
                    primary: win.language === "javascript"
                    onClicked: win.setLanguage("javascript") }
                GlassButton { label: qsTr("Clear"); small: true
                    enabled: win.output.length > 0
                    onClicked: win.output = "" } } }
        Flickable { id: outputFlick; clip: true
            anchors.left: parent.left; anchors.leftMargin: 16
            anchors.right: parent.right; anchors.rightMargin: 16
            anchors.bottom: statusText.top; anchors.bottomMargin: 4
            height: win.shortWin ? 52 : 104
            contentHeight: Math.max(outText.height, height)
            TextEdit { id: outText; width: outputFlick.width
                readOnly: true; selectByMouse: true
                wrapMode: TextEdit.Wrap
                textFormat: TextEdit.PlainText
                color: Theme.text; font.family: Theme.monoFont
                font.pixelSize: 12
                Accessible.role: Accessible.StaticText
                Accessible.name: qsTr("Program output")
                text: win.output.length > 0 ? win.output
                    : qsTr("(no output yet — Run executes the current buffer)") } }
        Text { id: statusText
            anchors.left: parent.left; anchors.leftMargin: 16
            anchors.right: parent.right; anchors.rightMargin: 16
            anchors.bottom: parent.bottom; anchors.bottomMargin: 6
            height: 18; elide: Text.ElideRight
            textFormat: Text.PlainText
            color: win.statusError ? Theme.dangerText : Theme.muted
            font.family: Theme.font; font.pixelSize: Theme.fontSize
            Accessible.role: Accessible.StaticText
            Accessible.name: text
            text: win.status
                + (win.narrow ? "" : qsTr(" · Interpreter: ")
                    + (win.interp.length > 0 ? win.interp
                       : qsTr("not found on PATH for ") + win.language)
                    + qsTr(" · 5s run timeout, no debugger or language server yet.")) } }
}
