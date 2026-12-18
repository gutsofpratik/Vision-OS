pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassFiles
// Gallery view: real thumbnails for images (async, capped decode),
// honest glyph tiles for everything else. Same model/selection as list.
Item {
    id: root
    property var selectedRows: []
    signal selectionChanged(var rows)
    signal contextRequested(int row, real x, real y)
    signal backgroundContext(real x, real y)
    signal newFolderRequested()
    GridView {
        anchors.fill: parent; anchors.margins: 20; clip: true
        cellWidth: 152; cellHeight: 138
        model: Files
        delegate: Rectangle {
            id: cell
            required property int index
            required property string name
            required property string path
            required property bool isDir
            required property bool isImage
            required property var tags
            required property string suffix
            required property string kind
            width: 144; height: 130; radius: 12
            color: root.selectedRows.indexOf(cell.index) >= 0 ? Theme.selection
                   : (area.containsMouse ? Theme.hover : "transparent")
            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
            scale: area.pressed ? 0.97 : 1
            Behavior on scale { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
            Column { anchors.fill: parent; anchors.margins: 8; spacing: 6
                Item { width: parent.width; height: 84
                    Image { anchors.fill: parent
                            visible: cell.isImage
                            source: cell.isImage ? Files.fileUrl(cell.path) : ""
                            asynchronous: true; cache: true
                            fillMode: Image.PreserveAspectCrop
                            sourceSize.width: 288; sourceSize.height: 168 }
                    FileIcon { anchors.centerIn: parent; visible: !cell.isImage
                           width: 64; height: 64; name: cell.name
                           suffix: cell.suffix; kind: cell.kind; isDir: cell.isDir } }
                Text { width: parent.width; text: cell.name; color: Theme.text
                       font.family: Theme.font; font.pixelSize: 11
                       horizontalAlignment: Text.AlignHCenter
                       elide: Text.ElideMiddle; maximumLineCount: 2
                       wrapMode: Text.Wrap }
                TagDots { anchors.horizontalCenter: parent.horizontalCenter
                          tags: cell.tags } }
            MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: mouse => {
                            if (mouse.button === Qt.RightButton) {
                                root.selectedRows = [cell.index]
                                root.selectionChanged(root.selectedRows)
                                const pt = cell.mapToItem(null, mouse.x, mouse.y)
                                root.contextRequested(cell.index, pt.x, pt.y)
                            } else { root.selectedRows = [cell.index]
                                     root.selectionChanged(root.selectedRows) } }
                        onDoubleClicked: Files.openIndex(cell.index) }
        }
    }
    Column { anchors.centerIn: parent; spacing: 14
        visible: Files.count === 0
        EmptyState { icon: "gallery"; title: qsTr("Nothing here")
            detail: qsTr("This folder is empty, or the search matches nothing.") }
        GlassButton { anchors.horizontalCenter: parent.horizontalCenter
            label: qsTr("New Folder"); primary: true
            onClicked: root.newFolderRequested() } }
}
