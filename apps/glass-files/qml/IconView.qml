pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassFiles
// Finder icon view: large drawn icons / image thumbnails, name below,
// multi-select + context, double-click open.
Item {
    id: root
    property var selectedRows: []
    signal selectionChanged(var rows)
    signal contextRequested(int row, real x, real y)
    signal backgroundContext(real x, real y)
    signal newFolderRequested()
    function clickRow(row, modifiers) {
        let rows = selectedRows.slice()
        if (modifiers & (Qt.ControlModifier | Qt.MetaModifier)) {
            const at = rows.indexOf(row)
            if (at >= 0) rows.splice(at, 1); else rows.push(row)
        } else rows = [row]
        selectedRows = rows; selectionChanged(rows)
    }
    GridView {
        id: grid; anchors.fill: parent; anchors.margins: 20; clip: true
        cellWidth: 112; cellHeight: 108; model: Files
        delegate: Rectangle {
            id: cell
            required property int index; required property string name
            required property string path; required property bool isDir
            required property bool isImage; required property string suffix
            required property string kind; required property var tags
            width: 104; height: 100; radius: 12
            color: root.selectedRows.indexOf(cell.index) >= 0 ? Theme.selection
                   : (area.containsMouse ? Theme.hover : "transparent")
            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
            scale: area.pressed ? 0.97 : 1
            Behavior on scale { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
            Column { anchors.fill: parent; anchors.margins: 6; spacing: 4
                Item { width: parent.width; height: 56
                    Image { anchors.fill: parent; visible: cell.isImage
                        source: cell.isImage ? Files.fileUrl(cell.path) : ""
                        asynchronous: true; cache: true
                        fillMode: Image.PreserveAspectFit
                        sourceSize.width: 192; sourceSize.height: 112 }
                    FileIcon { anchors.centerIn: parent; visible: !cell.isImage
                        width: 52; height: 52; name: cell.name
                        suffix: cell.suffix; kind: cell.kind; isDir: cell.isDir } }
                Text { width: parent.width; text: cell.name; color: Theme.text
                    font.family: Theme.font; font.pixelSize: 11
                    horizontalAlignment: Text.AlignHCenter
                    elide: Text.ElideMiddle; maximumLineCount: 2; wrapMode: Text.Wrap }
                TagDots { anchors.horizontalCenter: parent.horizontalCenter; tags: cell.tags } }
            MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                onClicked: mouse => {
                    if (mouse.button === Qt.RightButton) {
                        if (root.selectedRows.indexOf(cell.index) < 0) root.clickRow(cell.index, 0)
                        const p = cell.mapToItem(null, mouse.x, mouse.y)
                        root.contextRequested(cell.index, p.x, p.y)
                    } else root.clickRow(cell.index, mouse.modifiers) }
                onDoubleClicked: Files.openIndex(cell.index) }
        }
    }
    MouseArea { anchors.fill: grid; z: -1; acceptedButtons: Qt.RightButton
        onClicked: mouse => { const p = grid.mapToItem(null, mouse.x, mouse.y)
                              root.backgroundContext(p.x, p.y) } }
    Column { anchors.centerIn: parent; spacing: 14
        visible: Files.count === 0
        EmptyState { icon: "folder"; title: qsTr("Nothing here")
            detail: qsTr("This folder is empty, or the search matches nothing.") }
        GlassButton { anchors.horizontalCenter: parent.horizontalCenter
            label: qsTr("New Folder"); primary: true
            onClicked: root.newFolderRequested() } }
}
