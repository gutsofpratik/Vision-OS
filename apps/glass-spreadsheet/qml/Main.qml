pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassSpreadsheet
GlassWindow {
    id: win
    width: 1024; height: 680; visible: true; title: qsTr("Spreadsheet")
    color: Theme.dark ? "#17171c" : "#ececf0"
    Rectangle { anchors.fill: parent; z: -1; color: Theme.dark ? "#17171c" : "#ececf0" }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        win.recompute()
    }
    readonly property int cols: 12
    readonly property int rows: 20
    property var cells: Array(240).fill("")
    property var shown: []
    property int selected: 0
    property string status: qsTr("Click a cell, type in the formula bar, press Enter. Try =SUM(A1:A3) or =A1*B1.")
    function colName(c) { return "ABCDEFGHIJKL".charAt(c) }
    function cellName(i) { return win.colName(i % win.cols) + (Math.floor(i / win.cols) + 1) }
    function recompute() { win.shown = Spreadsheet.compute(win.cells, win.cols, win.rows) }
    function select(i) {
        win.selected = i
        formulaField.text = win.cells[i]
        gridArea.forceActiveFocus()
    }
    function commit() {
        var a = win.cells.slice(); a[win.selected] = formulaField.text
        win.cells = a; win.recompute()
        win.status = win.cellName(win.selected) + " = " + win.shown[win.selected]
    }
    function save() {
        var r = Spreadsheet.saveFile(pathField.text, win.cells, win.cols, win.rows)
        win.status = r["ok"] ? qsTr("Saved ") + r["path"] : r["error"]
        if (r.ok) pathField.text = r.path
    }
    function load() {
        var r = Spreadsheet.loadFile(pathField.text, win.cols, win.rows)
        if (r.ok) {
            win.cells = r.cells; win.recompute(); win.select(0)
            win.status = qsTr("Loaded ") + r.path
        } else win.status = r.error
    }

    GlassPanel {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; radius: 0; z: 2
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.visibility === Window.Maximized
                            ? win.showNormal() : win.showMaximized() }
        Text { anchors.left: parent.left; anchors.leftMargin: 84
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Spreadsheet"); color: Theme.text
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 14
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { id: pathField; width: 260
                             placeholder: qsTr("~/Documents/sheet.csv or .json") }
            GlassButton { label: qsTr("Open"); onClicked: win.load() }
            GlassButton { label: qsTr("Save"); primary: true; onClicked: win.save() } }
    }

    Column { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight; spacing: 8
        Item { width: 1; height: 4 }
        Row { x: 16; spacing: 8
            Text { width: 44; anchors.verticalCenter: parent.verticalCenter
                   text: win.cellName(win.selected); color: Theme.text
                   font.family: Theme.monoFont; font.pixelSize: Theme.fontSize; font.bold: true }
            GlassTextField { id: formulaField; width: win.width - 190
                             placeholder: qsTr("Value or formula, e.g. =AVERAGE(B1:B5)")
                             onAccepted: win.commit() }
            GlassButton { label: qsTr("Apply"); onClicked: win.commit() } }
        Item { id: gridArea; x: 16; width: parent.width - 32
               height: parent.height - 150; focus: true
            Keys.onPressed: function(event) {
                var i = win.selected
                if (event.key === Qt.Key_Right) i = Math.min(239, i + 1)
                else if (event.key === Qt.Key_Left) i = Math.max(0, i - 1)
                else if (event.key === Qt.Key_Down) i = Math.min(239, i + win.cols)
                else if (event.key === Qt.Key_Up) i = Math.max(0, i - win.cols)
                else if (event.key === Qt.Key_Delete || event.key === Qt.Key_Backspace) {
                    var a = win.cells.slice(); a[i] = ""; win.cells = a
                    formulaField.text = ""; win.recompute(); event.accepted = true; return
                } else return
                win.select(i); event.accepted = true
            }
            Flickable { anchors.fill: parent; clip: true
                        contentWidth: gridCol.width; contentHeight: gridCol.height
                Column { id: gridCol; spacing: 0
                    Row { spacing: 0
                        Rectangle { width: 36; height: 24; color: Theme.off
                                    border.color: Theme.hairline; border.width: 1 }
                        Repeater { model: win.cols
                            Rectangle { id: headRect; required property int index
                                width: 84; height: 24; color: Theme.off
                                border.color: Theme.hairline; border.width: 1
                                Text { anchors.centerIn: parent; color: Theme.muted
                                       font.family: Theme.font; font.pixelSize: 12; font.bold: true
                                       text: win.colName(headRect.index) } } } }
                    Row { spacing: 0
                        Column { spacing: 0
                            Repeater { model: win.rows
                                Rectangle { id: rowRect; required property int index
                                    width: 36; height: 26; color: Theme.off
                                    border.color: Theme.hairline; border.width: 1
                                    Text { anchors.centerIn: parent; color: Theme.muted
                                           font.family: Theme.font; font.pixelSize: 12
                                           text: rowRect.index + 1 } } } }
                        Grid { columns: win.cols; spacing: 0
                            Repeater { model: win.cols * win.rows
                                Rectangle { id: cellRect; required property int index
                                    width: 84; height: 26
                                    color: win.selected === index ? Theme.selection : "transparent"
                                    border.color: win.selected === index ? Theme.accent : Theme.hairline
                                    border.width: win.selected === index ? 2 : 1
                                    Text { anchors.left: parent.left; anchors.leftMargin: 6
                                           anchors.right: parent.right; anchors.rightMargin: 6
                                           anchors.verticalCenter: parent.verticalCenter
                                           elide: Text.ElideRight; color: Theme.text
                                           font.family: Theme.font; font.pixelSize: Theme.fontSize
                                           text: win.shown.length > cellRect.index ? win.shown[cellRect.index] : "" }
                                    MouseArea { anchors.fill: parent
                                                onClicked: win.select(cellRect.index)
                                                onDoubleClicked: formulaField.forceActiveFocus() } } } } } } } }
        Text { x: 16; width: parent.width - 32; wrapMode: Text.Wrap; color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.fontSize
               text: win.status + qsTr(" 12×20 grid. Formulas: + − * /, parentheses, cell refs, SUM/AVERAGE/MIN/MAX/COUNT over ranges. Arrow keys move, Delete clears.") } }
}
