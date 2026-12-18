pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassFiles
// Column (Miller) view: click a folder to open the next column,
// click a file for a preview column with tag editing. Double-click
// navigates/opens for real. Root column follows Files.path; drilling
// down does not change it until you double-click.
Item {
    id: root
    property var columns: []
    property var selections: []
    property string rootPath: ""
    property string previewPath: ""
    property var preview: null
    property var previewTags: []
    property int refreshTick: 0
    function reset() {
        rootPath = Files.path
        columns = [Files.path]; selections = [""]
        previewPath = ""; preview = null; previewTags = []
    }
    function entries(path, tick) {
        // tick is a dependency only: bump it to re-read a column after
        // tags/filter change without losing the drill-down.
        return tick >= 0 ? Files.entriesFor(path) : []
    }
    function select(colIndex, entry) {
        selections = selections.slice(0, colIndex).concat([entry.path])
        if (entry.isDir) {
            columns = columns.slice(0, colIndex + 1).concat([entry.path])
            previewPath = ""; preview = null; previewTags = []
        } else {
            columns = columns.slice(0, colIndex + 1)
            previewPath = entry.path; preview = entry
            previewTags = Files.tagsForPath(entry.path)
        }
    }
    Component.onCompleted: reset()
    Connections { target: Files as QtObject
        function onPathChanged() { if (Files.path !== root.rootPath) root.reset() }
        function onTagsChanged() {
            root.refreshTick++
            if (root.previewPath.length > 0)
                root.previewTags = Files.tagsForPath(root.previewPath)
        }
        function onFilterChanged() { root.refreshTick++ } }
    Flickable { id: flick; anchors.fill: parent; clip: true
        contentWidth: row.implicitWidth; contentHeight: height
        flickableDirection: Flickable.HorizontalFlick
        Row { id: row; height: flick.height
            Repeater { model: root.columns
                delegate: Rectangle { id: column
                    required property int index
                    required property string modelData
                    property int colIndex: column.index
                    property string colPath: column.modelData
                    width: 240; height: row.height; color: "transparent"
                    Rectangle { anchors.right: parent.right; width: 1
                                height: parent.height; color: Theme.separator }
                    ListView { id: list; anchors.fill: parent
                        anchors.margins: 8; clip: true
                        model: root.entries(column.colPath, root.refreshTick)
                        delegate: Rectangle { id: entryRow
                            required property var modelData
                            width: list.width; height: 30; radius: 8
                            color: root.selections[column.colIndex]
                                       === entryRow.modelData.path
                                   ? Theme.selection
                                   : (area.containsMouse ? Theme.hover : "transparent")
                            FileIcon { anchors.left: parent.left; anchors.leftMargin: 5
                                   anchors.verticalCenter: parent.verticalCenter
                                   width: 20; height: 20
                                   name: entryRow.modelData.name
                                   suffix: entryRow.modelData.suffix || ""
                                   kind: entryRow.modelData.kind || ""
                                   isDir: entryRow.modelData.isDir }
                            Text { anchors.left: parent.left; anchors.leftMargin: 31
                                   anchors.right: dots.left; anchors.rightMargin: 6
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: entryRow.modelData.name
                                   color: Theme.text; elide: Text.ElideRight
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            TagDots { id: dots
                                      anchors.right: chevron.left
                                      anchors.rightMargin: 4
                                      anchors.verticalCenter: parent.verticalCenter
                                      tags: entryRow.modelData.tags }
                            GlassIcon { id: chevron; anchors.right: parent.right
                                   anchors.rightMargin: 8
                                   anchors.verticalCenter: parent.verticalCenter
                                   visible: entryRow.modelData.isDir
                                   name: "chevron-right"; width: 12; height: 12
                                   color: Theme.muted }
                            MouseArea { id: area; anchors.fill: parent
                                hoverEnabled: true
                                onClicked: root.select(column.colIndex,
                                                       entryRow.modelData)
                                onDoubleClicked: Files.openPath(
                                                     entryRow.modelData.path) } } }
                    Text { anchors.centerIn: parent; visible: list.count === 0
                           text: qsTr("Empty"); color: Theme.muted
                           font.family: Theme.font; font.pixelSize: 11 } } }
            // Preview column
            Rectangle { visible: root.previewPath.length > 0
                        width: visible ? 260 : 0; height: row.height
                        color: "transparent"
                Column { anchors.fill: parent; anchors.margins: 20; spacing: 10
                    Item { width: parent.width; height: 150
                        Image { anchors.fill: parent
                                visible: root.preview !== null && root.preview.isImage
                                source: visible ? Files.fileUrl(root.previewPath) : ""
                                asynchronous: true; cache: true
                                fillMode: Image.PreserveAspectFit
                                sourceSize.width: 464; sourceSize.height: 300 }
                        FileIcon { anchors.centerIn: parent
                               visible: root.preview === null || !root.preview.isImage
                               width: 96; height: 96
                               name: root.preview !== null ? root.preview.name : ""
                               suffix: root.preview !== null ? (root.preview.suffix || "") : ""
                               kind: root.preview !== null ? (root.preview.kind || "") : ""
                               isDir: false } }
                    Text { width: parent.width
                           text: root.preview !== null ? root.preview.name : ""
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.title3; font.weight: Font.DemiBold
                           wrapMode: Text.Wrap }
                    Text { width: parent.width
                           text: root.preview !== null
                                 ? root.preview.size + " · " + root.preview.modified
                                 : ""
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: 11; wrapMode: Text.Wrap }
                    TagDots { tags: root.previewTags }
                    Flow { width: parent.width; spacing: 6
                        Repeater { model: root.previewTags
                            delegate: Rectangle { id: chip
                                required property string modelData
                                width: chipText.implicitWidth + 30; height: 24
                                radius: 12; color: Theme.capsule
                                border.color: Theme.hairline; border.width: 1
                                Text { id: chipText; anchors.left: parent.left
                                       anchors.leftMargin: 10
                                       anchors.verticalCenter: parent.verticalCenter
                                       text: chip.modelData
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: Theme.subhead }
                                GlassIcon { anchors.right: parent.right
                                       anchors.rightMargin: 7
                                       anchors.verticalCenter: parent.verticalCenter
                                       name: "x"; width: 10; height: 10
                                       color: Theme.muted }
                                MouseArea { anchors.fill: parent
                                    onClicked: Files.setTagsForPath(
                                        root.previewPath,
                                        root.previewTags.filter(
                                            function(t) { return t !== chip.modelData })) } } } }
                    Row { spacing: 8
                        GlassTextField { id: newTag; width: 150
                                         placeholder: qsTr("Add a tag")
                                         onAccepted: addTagButton.clicked() }
                        GlassButton { id: addTagButton; label: qsTr("Add")
                            onClicked: {
                                if (newTag.text.trim().length === 0) return
                                Files.setTagsForPath(root.previewPath,
                                    root.previewTags.concat([newTag.text.trim()]))
                                newTag.text = ""
                            } } }
                    GlassButton { label: qsTr("Open"); primary: true
                                  onClicked: Files.openPath(root.previewPath) } } } } }
}
