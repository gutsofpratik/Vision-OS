import QtQuick
import QtQuick.Window
import GlassUI
import GlassSpreadsheet
// Frontend batch592 (testing589 F1-F12): responsive toolbar, sticky
// headers + scrollbars + ensure-visible, type-to-edit/Tab/Home/End/
// Page keys, undo/redo + dirty + confirms (no silent loss), material
// law colours, live Prefs flip, menus/shortcuts/context menu/clipboard,
// PlainText cells, document title, AT names, numeric right-align,
// selected header highlight, column resize, RTL traffic-light order.
GlassWindow {
    id: win
    width: 1024; height: 680; visible: true
    title: (win.dirty ? "• " : "") + (win.docName.length > 0
           ? win.docName + " — " + qsTr("Spreadsheet") : qsTr("Spreadsheet"))
    color: "transparent" // rounded GlassSurface paints the body; an opaque window colour squares the corners
    GlassSurface { anchors.fill: parent; z: -1; color: Theme.contentSurface }
    appId: "org.glassos.spreadsheet"; appName: qsTr("Spreadsheet")
    canUndo: win.undoStack.length > 0
    canRedo: win.redoStack.length > 0
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Open"), action: "app:open" },
            { label: qsTr("Save"), action: "app:save" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Undo"), action: "app:undo" },
            { label: qsTr("Redo"), action: "app:redo" },
            { sep: true },
            { label: qsTr("Cut"), action: "app:cut" },
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { sep: true },
            { label: qsTr("Clear Cell"), action: "app:clear" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Spreadsheet"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "open") win.requestOpen()
        else if (actionId === "save") win.requestSave()
        else if (actionId === "undo") win.undo()
        else if (actionId === "redo") win.redo()
        else if (actionId === "copy") win.copyCell()
        else if (actionId === "cut") win.cutCell()
        else if (actionId === "paste") win.pasteCell()
        else if (actionId === "clear") win.clearCell()
    }
    onUndoRequested: win.undo()
    onRedoRequested: win.redo()
    closeGuard: function() {
        if (!win.dirty) return true
        discardAlert.open()
        return false
    }

    readonly property int cols: 12
    readonly property int rows: 20
    readonly property int rowH: 26
    readonly property int headH: 24
    readonly property int rowHeadW: 36
    property var cells: Array(240).fill("")
    property var shown: []
    property int selected: 0
    property bool dirty: false
    property string docPath: ""
    readonly property string docName: win.docPath.length > 0
        ? win.docPath.split("/").pop() : ""
    property var undoStack: []
    property var redoStack: []
    property var colWidths: Array(12).fill(84)
    property string status: qsTr("Click a cell or type to edit. Try =SUM(A1:A3).")
    readonly property bool narrow: win.width < 640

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
    Component.onCompleted: { win.applyPrefs(); win.recompute() }

    function colName(c) { return "ABCDEFGHIJKL".charAt(c) }
    function cellName(i) { return win.colName(i % win.cols) + (Math.floor(i / win.cols) + 1) }
    function colX(c) { var x = 0; for (var k = 0; k < c; ++k) x += win.colWidths[k]; return x }
    function gridW() { return win.colX(win.cols) }
    function isError(s) { return s === "#ERR" || s === "#REF" || s === "#VALUE"
                                 || s === "#DIV/0" || s === "#CIRC" }
    function isNumericShown(s) { return /^-?[0-9]/.test(s) && !win.isError(s) }
    function recompute() { win.shown = Spreadsheet.compute(win.cells, win.cols, win.rows) }

    function pushUndo() {
        var u = win.undoStack.slice(); u.push(win.cells.slice())
        if (u.length > 100) u.shift()
        win.undoStack = u; win.redoStack = []
    }
    function setCells(a) {
        win.cells = a; win.dirty = true; win.recompute()
    }
    function undo() {
        if (win.undoStack.length === 0) return
        var u = win.undoStack.slice(); var prev = u.pop()
        var r = win.redoStack.slice(); r.push(win.cells.slice())
        win.undoStack = u; win.redoStack = r
        win.cells = prev; win.dirty = true; win.recompute()
        formulaField.text = win.cells[win.selected]
        win.status = qsTr("Undone.")
    }
    function redo() {
        if (win.redoStack.length === 0) return
        var r = win.redoStack.slice(); var next = r.pop()
        var u = win.undoStack.slice(); u.push(win.cells.slice())
        win.redoStack = r; win.undoStack = u
        win.cells = next; win.dirty = true; win.recompute()
        formulaField.text = win.cells[win.selected]
        win.status = qsTr("Redone.")
    }
    // An uncommitted formula-bar edit is committed before selection
    // moves (Numbers grammar) -- never silently discarded (F3).
    function commitPending() {
        if (formulaField.text === win.cells[win.selected]) return false
        win.pushUndo()
        var a = win.cells.slice(); a[win.selected] = formulaField.text
        win.setCells(a)
        win.status = win.cellName(win.selected) + " = " + win.shown[win.selected]
        return true
    }
    function commitAndMove(dr, dc) {
        win.commitPending()
        var r = Math.max(0, Math.min(win.rows - 1, Math.floor(win.selected / win.cols) + dr))
        var c = Math.max(0, Math.min(win.cols - 1, (win.selected % win.cols) + dc))
        win.select(r * win.cols + c, false)
    }
    function select(i, commitFirst) {
        if (commitFirst !== false) win.commitPending()
        win.selected = Math.max(0, Math.min(239, i))
        formulaField.text = win.cells[win.selected]
        win.ensureVisible()
    }
    function ensureVisible() {
        var c = win.selected % win.cols
        var r = Math.floor(win.selected / win.cols)
        var x = gridArea.rtl ? win.gridW() - win.colX(c) - win.colWidths[c]
                             : win.colX(c)
        var w = win.colWidths[c]
        var y = r * win.rowH
        if (x < flick.contentX) flick.contentX = x
        else if (x + w > flick.contentX + flick.width)
            flick.contentX = Math.max(0, x + w - flick.width)
        if (y < flick.contentY) flick.contentY = y
        else if (y + win.rowH > flick.contentY + flick.height)
            flick.contentY = Math.max(0, y + win.rowH - flick.height)
    }
    function clearCell() {
        if (win.cells[win.selected] === "") return
        win.pushUndo()
        var a = win.cells.slice(); a[win.selected] = ""
        win.setCells(a); formulaField.text = ""
        win.status = win.cellName(win.selected) + qsTr(" cleared.")
    }
    function copyCell() {
        Spreadsheet.copyText(win.cells[win.selected])
        win.status = qsTr("Copied ") + win.cellName(win.selected) + "."
    }
    function cutCell() { win.copyCell(); win.clearCell() }
    function pasteCell() {
        var t = Spreadsheet.clipboardText()
        win.pushUndo()
        var a = win.cells.slice(); a[win.selected] = t
        win.setCells(a); formulaField.text = t
        win.status = win.cellName(win.selected) + " = " + win.shown[win.selected]
    }
    function requestSave() {
        win.commitPending()
        var p = pathField.text.trim()
        if (p.length > 0 && Spreadsheet.fileExists(p)
                && Spreadsheet.canonicalPath(p) !== win.docPath) {
            overwriteAlert.message = qsTr("A file already exists at %1. Replace it?").arg(p)
            overwriteAlert.open()
            return
        }
        win.doSave()
    }
    function doSave() {
        var r = Spreadsheet.saveFile(pathField.text, win.cells, win.cols, win.rows)
        win.status = r["ok"] ? qsTr("Saved ") + r["path"] : r["error"]
        if (r.ok) { pathField.text = r.path; win.docPath = r.path; win.dirty = false }
    }
    function requestOpen() {
        win.commitPending()
        if (win.dirty) { openAlert.open(); return }
        win.doOpen()
    }
    function doOpen() {
        var r = Spreadsheet.loadFile(pathField.text, win.cols, win.rows)
        if (r.ok) {
            win.pushUndo()
            win.cells = r.cells; win.recompute()
            win.docPath = r.path; win.dirty = false
            win.select(0, false)
            win.status = qsTr("Loaded ") + r.path
                + (r.truncated ? qsTr(" (only the first 12×20 cells fit this grid)") : "")
        } else win.status = r.error
    }

    GlassAlert { id: overwriteAlert; destructive: true
        title: qsTr("Replace existing file?")
        confirmLabel: qsTr("Replace")
        onConfirmed: win.doSave() }
    GlassAlert { id: openAlert; destructive: true
        title: qsTr("Discard unsaved changes?")
        message: qsTr("Opening another sheet will replace the current grid, which has unsaved changes.")
        confirmLabel: qsTr("Open")
        onConfirmed: win.doOpen() }
    GlassAlert { id: discardAlert; destructive: true
        title: qsTr("Close without saving?")
        message: qsTr("This sheet has unsaved changes.")
        confirmLabel: qsTr("Close")
        onConfirmed: { win.dirty = false; win.close() } }
    GlassContextMenu { id: cellMenu
        model: [{ label: qsTr("Copy"), id: "copy" },
                { label: qsTr("Paste"), id: "paste" },
                { separator: true },
                { label: qsTr("Clear Cell"), id: "clear", danger: true }]
        onTriggered: (index, id) => {
            if (id === "copy") win.copyCell()
            else if (id === "paste") win.pasteCell()
            else if (id === "clear") win.clearCell()
            gridArea.forceActiveFocus() } }

    Shortcut { sequence: "Ctrl+S"; onActivated: win.requestSave() }
    Shortcut { sequence: "Ctrl+O"; onActivated: win.requestOpen() }

    GlassPanel {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; radius: 0; z: 2
        // Traffic lights keep mac order even in RTL (F12).
        Item { x: win.contentItem.LayoutMirroring.enabled ? parent.width - width - 14 : 14
               anchors.verticalCenter: parent.verticalCenter
               width: 68; height: 20
               LayoutMirroring.enabled: false
               LayoutMirroring.childrenInherit: true
            TrafficLights { anchors.left: parent.left
                            anchors.verticalCenter: parent.verticalCenter
                            onCloseClicked: win.close()
                            onMinimiseClicked: win.showMinimized()
                            onZoomClicked: win.visibility === Window.Maximized
                                ? win.showNormal() : win.showMaximized() } }
        Text { anchors.left: parent.left; anchors.leftMargin: 96
                anchors.verticalCenter: parent.verticalCenter
                visible: !win.narrow
                text: win.docName.length > 0 ? win.docName : qsTr("Spreadsheet")
                textFormat: Text.PlainText; elide: Text.ElideMiddle
                width: Math.max(0, win.width - 96 - toolbarRow.width - 28)
                color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { id: toolbarRow
              anchors.right: parent.right; anchors.rightMargin: 54
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { id: pathField
                             width: Math.max(90, Math.min(260, win.width - 300))
                             placeholder: qsTr("~/Documents/sheet.csv or .json")
                             Accessible.name: qsTr("Sheet file path")
                             onAccepted: win.requestOpen() }
            GlassButton { label: qsTr("Open"); onClicked: win.requestOpen() }
            GlassButton { label: qsTr("Save"); primary: true
                          onClicked: win.requestSave() } }
    }

    Column { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight; spacing: 8
        Item { width: 1; height: 4 }
        Row { x: 16; spacing: 8
            Text { width: 44; anchors.verticalCenter: parent.verticalCenter
                   text: win.cellName(win.selected); textFormat: Text.PlainText
                   color: Theme.text
                   font.family: Theme.monoFont; font.pixelSize: Theme.fontSize; font.bold: true
                   Accessible.role: Accessible.StaticText
                   Accessible.name: qsTr("Selected cell %1").arg(win.cellName(win.selected)) }
            GlassTextField { id: formulaField
                             width: Math.max(120, win.width - 190)
                             placeholder: qsTr("Value or formula, e.g. =AVERAGE(B1:B5)")
                             Accessible.name: qsTr("Formula bar for %1").arg(win.cellName(win.selected))
                             onAccepted: { win.commitAndMove(1, 0); gridArea.forceActiveFocus() }
                             Keys.onEscapePressed: function(event) {
                                 formulaField.text = win.cells[win.selected]
                                 gridArea.forceActiveFocus(); event.accepted = true }
                             Keys.onTabPressed: function(event) {
                                 win.commitAndMove(0, 1)
                                 gridArea.forceActiveFocus(); event.accepted = true }
                             Keys.onBacktabPressed: function(event) {
                                 win.commitAndMove(0, -1)
                                 gridArea.forceActiveFocus(); event.accepted = true } }
            GlassButton { label: qsTr("Apply")
                          onClicked: { win.commitPending(); gridArea.forceActiveFocus() } } }
        Item { id: gridArea; x: 16; width: parent.width - 32
               height: parent.height - 132; focus: true; activeFocusOnTab: true
               Accessible.role: Accessible.Table
               Accessible.name: qsTr("Spreadsheet grid, 12 columns by 20 rows")
               readonly property bool rtl: LayoutMirroring.enabled
               Keys.onTabPressed: function(event) {
                   var c = win.selected % win.cols
                   var r = Math.floor(win.selected / win.cols)
                   win.select(r * win.cols + Math.min(win.cols - 1, c + 1))
                   event.accepted = true }
               Keys.onBacktabPressed: function(event) {
                   var c = win.selected % win.cols
                   var r = Math.floor(win.selected / win.cols)
                   win.select(r * win.cols + Math.max(0, c - 1))
                   event.accepted = true }
            Keys.onPressed: function(event) {
                var c = win.selected % win.cols
                var r = Math.floor(win.selected / win.cols)
                var page = Math.max(1, Math.floor(flick.height / win.rowH))
                if (event.modifiers & Qt.ControlModifier) {
                    if (event.key === Qt.Key_Z) { win.undo(); event.accepted = true }
                    else if (event.key === Qt.Key_Y) { win.redo(); event.accepted = true }
                    else if (event.key === Qt.Key_C) { win.copyCell(); event.accepted = true }
                    else if (event.key === Qt.Key_X) { win.cutCell(); event.accepted = true }
                    else if (event.key === Qt.Key_V) { win.pasteCell(); event.accepted = true }
                    return
                }
                if (event.key === Qt.Key_Right) win.select(r * win.cols + Math.min(win.cols - 1, c + 1))
                else if (event.key === Qt.Key_Left) win.select(r * win.cols + Math.max(0, c - 1))
                else if (event.key === Qt.Key_Down) win.select(Math.min(win.rows - 1, r + 1) * win.cols + c)
                else if (event.key === Qt.Key_Up) win.select(Math.max(0, r - 1) * win.cols + c)
                else if (event.key === Qt.Key_Home) win.select(r * win.cols)
                else if (event.key === Qt.Key_End) win.select(r * win.cols + win.cols - 1)
                else if (event.key === Qt.Key_PageDown)
                    win.select(Math.min(win.rows - 1, r + page) * win.cols + c)
                else if (event.key === Qt.Key_PageUp)
                    win.select(Math.max(0, r - page) * win.cols + c)
                else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter
                         || event.key === Qt.Key_F2) {
                    formulaField.forceActiveFocus()
                    formulaField.cursorPosition = formulaField.text.length
                } else if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace) {
                    win.clearCell()
                } else if (event.text.length === 1 && event.text >= " "
                           && !(event.modifiers & Qt.AltModifier)) {
                    // Type-to-edit: first keystroke replaces the cell.
                    formulaField.text = event.text
                    formulaField.forceActiveFocus()
                    formulaField.cursorPosition = 1
                } else return
                event.accepted = true
            }
            // Corner + sticky column headers (sync with flick.contentX)
            Rectangle { id: corner; width: win.rowHeadW; height: win.headH
                        x: gridArea.rtl ? parent.width - win.rowHeadW : 0
                        color: Theme.contentSurface; z: 3
                        border.color: Theme.hairline; border.width: 1 }
            Item { x: gridArea.rtl ? 0 : win.rowHeadW
                   width: parent.width - win.rowHeadW
                   height: win.headH; clip: true; z: 3
                Item { x: -flick.contentX; width: win.gridW(); height: win.headH
                    Repeater { model: win.cols
                        Rectangle { id: headRect; required property int index
                            x: gridArea.rtl
                               ? win.gridW() - win.colX(headRect.index)
                                 - win.colWidths[headRect.index]
                               : win.colX(headRect.index)
                            width: win.colWidths[headRect.index]; height: win.headH
                            color: (win.selected % win.cols) === headRect.index
                                   ? Theme.selection : Theme.contentSurface
                            border.color: Theme.hairline; border.width: 1
                            Accessible.role: Accessible.StaticText
                            Accessible.name: qsTr("Column %1").arg(win.colName(headRect.index))
                            Text { anchors.centerIn: parent
                                   color: (win.selected % win.cols) === headRect.index
                                          ? Theme.text : Theme.muted
                                   textFormat: Text.PlainText
                                   font.family: Theme.font; font.pixelSize: 12; font.bold: true
                                   text: win.colName(headRect.index) }
                            MouseArea { anchors.right: parent.right; width: 8
                                        anchors.top: parent.top; anchors.bottom: parent.bottom
                                        cursorShape: Qt.SizeHorCursor
                                        property real startX: 0
                                        property int startW: 84
                                        onPressed: function(mouse) {
                                            startX = mouse.x
                                            startW = win.colWidths[headRect.index] }
                                        onPositionChanged: function(mouse) {
                                            if (!pressed) return
                                            var w = win.colWidths.slice()
                                            w[headRect.index] = Math.max(36, Math.min(320,
                                                startW + mouse.x - startX))
                                            win.colWidths = w } } } } } }
            // Sticky row headers (sync with flick.contentY)
            Item { y: win.headH; width: win.rowHeadW
                   x: gridArea.rtl ? parent.width - win.rowHeadW : 0
                   height: parent.height - win.headH; clip: true; z: 3
                Column { y: -flick.contentY; spacing: 0
                    Repeater { model: win.rows
                        Rectangle { id: rowRect; required property int index
                            width: win.rowHeadW; height: win.rowH
                            color: Math.floor(win.selected / win.cols) === rowRect.index
                                   ? Theme.selection : Theme.contentSurface
                            border.color: Theme.hairline; border.width: 1
                            Accessible.role: Accessible.StaticText
                            Accessible.name: qsTr("Row %1").arg(rowRect.index + 1)
                            Text { anchors.centerIn: parent
                                   color: Math.floor(win.selected / win.cols) === rowRect.index
                                          ? Theme.text : Theme.muted
                                   textFormat: Text.PlainText
                                   font.family: Theme.font; font.pixelSize: 12
                                   text: rowRect.index + 1 } } } } }
            Flickable { id: flick
                        x: gridArea.rtl ? 0 : win.rowHeadW; y: win.headH
                        width: parent.width - win.rowHeadW
                        height: parent.height - win.headH
                        clip: true; boundsBehavior: Flickable.StopAtBounds
                        contentWidth: win.gridW()
                        contentHeight: win.rows * win.rowH
                Item { width: win.gridW(); height: win.rows * win.rowH
                    Repeater { model: win.cols * win.rows
                        Rectangle { id: cellRect; required property int index
                            readonly property int col: index % win.cols
                            readonly property int row: Math.floor(index / win.cols)
                            readonly property string shownText:
                                win.shown.length > index ? win.shown[index] : ""
                            x: gridArea.rtl ? win.gridW() - win.colX(col)
                                              - win.colWidths[col]
                                            : win.colX(col)
                            y: row * win.rowH
                            width: win.colWidths[col]; height: win.rowH
                            color: win.selected === index ? Theme.selection : "transparent"
                            border.color: win.selected === index ? Theme.accent : Theme.hairline
                            border.width: win.selected === index ? 2 : 1
                            Accessible.role: Accessible.Cell
                            Accessible.name: win.cellName(index)
                                + (shownText.length > 0 ? ", " + shownText : qsTr(", empty"))
                            Accessible.selected: win.selected === index
                            Text { anchors.fill: parent
                                   anchors.leftMargin: 6; anchors.rightMargin: 6
                                   verticalAlignment: Text.AlignVCenter
                                   horizontalAlignment: win.isNumericShown(cellRect.shownText)
                                       || win.isError(cellRect.shownText)
                                       ? Text.AlignRight : Text.AlignLeft
                                   elide: Text.ElideRight
                                   textFormat: Text.PlainText
                                   color: win.isError(cellRect.shownText)
                                          ? Theme.dangerText : Theme.text
                                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                                   text: cellRect.shownText }
                            MouseArea { anchors.fill: parent
                                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                                                         | Qt.MiddleButton
                                        onClicked: function(mouse) {
                                            win.select(cellRect.index)
                                            gridArea.forceActiveFocus()
                                            if (mouse.button === Qt.RightButton) {
                                                var p = cellRect.mapToItem(win.contentItem,
                                                                           mouse.x, mouse.y)
                                                cellMenu.openAt(p.x, p.y)
                                            } }
                                        onDoubleClicked: {
                                            win.select(cellRect.index)
                                            formulaField.forceActiveFocus()
                                            formulaField.cursorPosition = formulaField.text.length } } } } } }
            GlassScrollBar { target: flick; mode: "always"
                             anchors.right: parent.right; anchors.top: flick.top
                             anchors.bottom: flick.bottom; z: 4 }
            // Horizontal thumb (GlassScrollBar is vertical-only).
            Rectangle { id: hbar; z: 4; height: 8; radius: 4
                        visible: flick.contentWidth > flick.width + 1
                        y: parent.height - 10
                        x: win.rowHeadW + (flick.width - width)
                           * (flick.contentWidth > flick.width
                              ? flick.contentX / (flick.contentWidth - flick.width) : 0)
                        width: Math.max(40, flick.width * flick.width
                                        / Math.max(1, flick.contentWidth))
                        color: Theme.off
                        Accessible.role: Accessible.ScrollBar
                        Accessible.name: qsTr("Horizontal scroll bar") }
        }
        Text { x: 16; width: parent.width - 32; height: 20
               elide: Text.ElideRight; textFormat: Text.PlainText
               color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.fontSize
               text: win.status + (win.dirty ? qsTr("  • Unsaved changes") : "")
               Accessible.role: Accessible.StaticText
               Accessible.name: text } }
}
