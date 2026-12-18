pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassFiles
// Finder list: sortable headers, drawn icons, tag dots, multi-select,
// right-click context, double-click open.
Item {
    id: root
    property var selectedRows: []
    signal selectionChanged(var rows)
    signal contextRequested(int row, real x, real y)
    signal backgroundContext(real x, real y)
    signal newFolderRequested()
    function clickRow(row, modifiers) {
        let rows = selectedRows.slice()
        if ((modifiers & Qt.ShiftModifier) && rows.length > 0) {
            const from = rows[rows.length - 1]; rows = []
            for (let i = Math.min(from, row); i <= Math.max(from, row); ++i) rows.push(i)
        } else if (modifiers & (Qt.ControlModifier | Qt.MetaModifier)) {
            const at = rows.indexOf(row)
            if (at >= 0) rows.splice(at, 1); else rows.push(row)
        } else rows = [row]
        selectedRows = rows; selectionChanged(rows)
    }
    Item {
        id: header; anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: 30
        Repeater {
            model: [
                { label: qsTr("Name"), key: "name", x: 52, w: 0 },
                { label: qsTr("Date Modified"), key: "modified", x: -330, w: 150 },
                { label: qsTr("Size"), key: "size", x: -196, w: 82 },
                { label: qsTr("Kind"), key: "kind", x: -100, w: 90 } ]
            delegate: Item {
                id: colHead; required property var modelData
                x: colHead.modelData.x < 0 ? header.width + colHead.modelData.x : colHead.modelData.x
                width: colHead.modelData.w > 0 ? colHead.modelData.w : Math.max(80, header.width - 374)
                height: header.height
                Text { id: headText; anchors.verticalCenter: parent.verticalCenter
                    text: colHead.modelData.label
                    color: Files.sortKey === colHead.modelData.key ? Theme.text : Theme.muted
                    font.family: Theme.font; font.pixelSize: Theme.subhead
                    font.weight: Files.sortKey === colHead.modelData.key
                                 ? Font.DemiBold : Font.Normal }
                GlassIcon { anchors.left: headText.right; anchors.leftMargin: 3
                    anchors.verticalCenter: parent.verticalCenter
                    visible: Files.sortKey === colHead.modelData.key
                    name: "chevron-down"; width: 10; height: 10
                    color: Theme.muted
                    rotation: Files.sortAscending ? 180 : 0 }
                MouseArea { anchors.fill: parent; onClicked: {
                    if (Files.sortKey === colHead.modelData.key)
                        Files.sortAscending = !Files.sortAscending
                    else { Files.sortKey = colHead.modelData.key; Files.sortAscending = true } } }
            }
        }
        Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left
            anchors.leftMargin: 20; anchors.right: parent.right
            anchors.rightMargin: 20; height: 1; color: Theme.separator }
    }
    ListView {
        id: list; anchors.top: header.bottom; anchors.bottom: parent.bottom
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: 12; anchors.rightMargin: 12
        anchors.topMargin: 4; clip: true; model: Files
        delegate: Rectangle {
            id: row
            required property int index; required property string name
            required property bool isDir; required property string size
            required property string modified; required property string suffix
            required property string kind; required property var tags
            width: list.width; height: 34; radius: 8
            color: root.selectedRows.indexOf(row.index) >= 0 ? Theme.selection
                   : (area.containsMouse ? Theme.hover : "transparent")
            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
            FileIcon { anchors.left: parent.left; anchors.leftMargin: 8
                anchors.verticalCenter: parent.verticalCenter; width: 24; height: 24
                name: row.name; suffix: row.suffix; kind: row.kind; isDir: row.isDir }
            Text { anchors.left: parent.left; anchors.leftMargin: 42
                anchors.right: dots.left; anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                text: row.name; color: Theme.text; elide: Text.ElideRight
                font.family: Theme.font; font.pixelSize: Theme.fontSize }
            TagDots { id: dots; anchors.right: modText.left; anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter; tags: row.tags }
            Text { id: modText; width: 150; anchors.right: sizeText.left
                anchors.verticalCenter: parent.verticalCenter
                text: row.modified; color: Theme.muted; elide: Text.ElideRight
                font.family: Theme.font; font.pixelSize: 11 }
            Text { id: sizeText; width: 82; anchors.right: kindText.left; anchors.rightMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                text: row.size; color: Theme.muted; horizontalAlignment: Text.AlignRight
                font.family: Theme.font; font.pixelSize: 11 }
            Text { id: kindText; width: 90; anchors.right: parent.right; anchors.rightMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                text: row.kind; color: Theme.muted; elide: Text.ElideRight
                font.family: Theme.font; font.pixelSize: 11 }
            MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onClicked: mouse => {
                    if (mouse.button === Qt.RightButton) {
                        if (root.selectedRows.indexOf(row.index) < 0) root.clickRow(row.index, 0)
                        const p = row.mapToItem(null, mouse.x, mouse.y)
                        root.contextRequested(row.index, p.x, p.y)
                    } else root.clickRow(row.index, mouse.modifiers) }
                onDoubleClicked: Files.openIndex(row.index) }
        }
    }
    MouseArea { anchors.fill: list; z: -1; acceptedButtons: Qt.RightButton
        onClicked: mouse => { const p = list.mapToItem(null, mouse.x, mouse.y)
                              root.backgroundContext(p.x, p.y) } }
    Column { anchors.centerIn: parent; spacing: 14
        visible: Files.count === 0
        EmptyState { icon: Files.filter.length > 0 ? "search" : "folder"
            title: Files.filter.length > 0 ? qsTr("No matches")
                   : Files.specialMode === "recents" ? qsTr("No recent files")
                   : Files.tagFilter.length > 0 ? qsTr("Nothing with this tag")
                   : qsTr("Nothing here")
            detail: Files.filter.length > 0
                    ? qsTr("Nothing matches “%1” here.").arg(Files.filter)
                    : qsTr("This folder is empty.") }
        GlassButton { anchors.horizontalCenter: parent.horizontalCenter
            visible: Files.filter.length === 0
                     && Files.specialMode.length === 0
                     && Files.tagFilter.length === 0
            label: qsTr("New Folder"); primary: true
            onClicked: root.newFolderRequested() } }
}
