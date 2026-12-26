import QtQuick
import GlassUI
// One Icons/Gallery cell, shared by both views and by their
// grouped (sectioned) layouts: thumbnail or drawn icon, name
// below, tag dots, selection, context menu, drag out, folder
// drop + spring-loading. The owning view supplies itself as
// `view` (selection, press/click grammar, drop handler and
// spring loader live there, identical for every layout) and the
// cell's row in the pane model; size and thumbnail geometry are
// the only differences between Icons and Gallery.
Rectangle {
    id: cell
    required property var view
    required property int row
    required property string name
    required property string path
    required property bool isDir
    required property bool isImage
    required property string suffix
    required property string kind
    required property var tags
    required property string iconUrl
    required property string displayName
    property string size: ""
    property string added: ""
    property int thumbHeight: 56
    property int iconSize: 52
    property int contentMargin: 6
    property int contentSpacing: 4
    property int imageFillMode: Image.PreserveAspectFit
    property int sourceWidth: 192
    property int sourceHeight: 112
    // Group header label in grouped layouts, so a screen
    // reader hears the grouping, not a flat list (batch704 F5).
    property string groupLabel: ""
    radius: Theme.radiusMedia
    // AT + Tab focus (batch697 testing694 F6): kind/folder/tags
    // were colour-only, press only selected, no tab stop/ring.
    // batch962 F5 roving focus + richer AT.
    activeFocusOnTab: view.selectedRows.length > 0
        ? view.selectedRows[0] === cell.row : cell.row === 0
    Keys.onSpacePressed: view.clickRow(cell.row, 0)
    Keys.onReturnPressed: view.model.openIndex(cell.row)
    Keys.onEnterPressed: view.model.openIndex(cell.row)
    Accessible.role: Accessible.ListItem
    Accessible.focusable: true
    Accessible.name: cell.displayName.length > 0 ? cell.displayName : cell.name
    Accessible.description: (cell.groupLabel.length > 0
                             ? qsTr("Group: %1, ").arg(cell.groupLabel)
                             : "")
        + (cell.isDir ? qsTr("Folder")
           : cell.kind.length > 0 ? cell.kind
           : qsTr("File"))
        + (cell.size.length > 0 ? ", " + cell.size : "")
        + (cell.tags.length > 0
           ? qsTr(", tagged %1").arg(cell.tags.join(", ")) : "")
        + (view.selectedRows.length > 1
           ? qsTr(", %1 selected").arg(view.selectedRows.length) : "")
    Accessible.selected: view.selectedRows.indexOf(cell.row) >= 0
    Accessible.onPressAction: view.clickRow(cell.row, 0)
    color: view.selectedRows.indexOf(cell.row) >= 0
           ? (view.paneActive ? Theme.selection
                              : Theme.sidebarSelection)
           : (area.containsMouse ? Theme.hover : "transparent")
    // Focus ring, and a selected edge under Increase Contrast
    // where alpha fill alone was the only distinction (F10).
    border.width: folderDrop.containsDrag || cell.activeFocus ? 2
        : (Theme.increaseContrast
           && view.selectedRows.indexOf(cell.row) >= 0) ? 1 : 0
    border.color: Theme.focusRing
    opacity: dragHandler.active ? 0.55 : 1
    Behavior on opacity { NumberAnimation {
        duration: Theme.fadeMs
        easing.type: Easing.OutCubic } }
    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
    scale: area.pressed && !Theme.reduceMotion ? Theme.pressScale : 1
    Behavior on scale { NumberAnimation {
        duration: Theme.reduceMotion ? 0 : Theme.pressMs
        easing.type: Easing.OutCubic } }
    Column { anchors.fill: parent
        anchors.margins: cell.contentMargin
        spacing: cell.contentSpacing
        Item { id: thumbBox; width: parent.width
               height: cell.thumbHeight
            // Frame hugs the painted image in Fit mode (Icons): a
            // full-cell frame left portrait thumbnails as a narrow
            // pillar inside a wide empty bordered slab. Crop mode
            // (Gallery) fills the frame by design.
            Rectangle { id: thumbFrame
                        anchors.centerIn: parent
                        visible: cell.isImage
                        readonly property real aspect:
                            thumb.implicitHeight > 0
                                ? thumb.implicitWidth
                                  / thumb.implicitHeight : 0
                        width: cell.imageFillMode
                                   === Image.PreserveAspectCrop
                               || aspect <= 0
                               ? parent.width
                               : Math.min(parent.width,
                                          parent.height * aspect)
                        height: cell.imageFillMode
                                    === Image.PreserveAspectCrop
                                || aspect <= 0
                                ? parent.height
                                : width / aspect
                        radius: Theme.radiusMedia; clip: true
                        color: "transparent"
                        border.width: 1; border.color: Theme.hairline
            Image { id: thumb; anchors.fill: parent
                source: cell.isImage
                        ? cell.view.model.fileUrl(cell.path) : ""
                asynchronous: true; cache: true
                fillMode: cell.imageFillMode
                sourceSize.width: cell.sourceWidth
                sourceSize.height: cell.sourceHeight } }
            FileIcon { anchors.centerIn: parent
                // A corrupt/undecodable image falls back to the
                // drawn icon instead of an empty tile.
                visible: !cell.isImage || thumb.status === Image.Error
                width: cell.iconSize; height: cell.iconSize
                name: cell.name; suffix: cell.suffix
                kind: cell.kind; isDir: cell.isDir
                iconSource: cell.iconUrl } }
        // Fixed two-line name box + reserved dots row: cells in
        // a row used to ragged-align by name length/tag presence.
        Text { id: nameText; width: parent.width
            // Literal filename, never markup (F10).
            textFormat: Text.PlainText
            text: cell.displayName.length > 0 ? cell.displayName : cell.name
            height: Math.ceil(Theme.subhead * 1.3) * 2
            verticalAlignment: Text.AlignTop
            color: Theme.text
            font.family: Theme.font; font.pixelSize: Theme.subhead
            horizontalAlignment: Text.AlignHCenter
            elide: Text.ElideRight; maximumLineCount: 2
            wrapMode: Text.Wrap }
        Item { width: parent.width; height: 9
            TagDots { anchors.horizontalCenter: parent.horizontalCenter
                anchors.verticalCenter: parent.verticalCenter
                maxWidth: parent.width
                selected: view.selectedRows.indexOf(cell.row) >= 0
                tags: cell.tags } } }
    MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
        acceptedButtons: Qt.LeftButton | Qt.RightButton
                         | Qt.MiddleButton
        onPressed: mouse => {
            if (mouse.button === Qt.LeftButton)
                cell.view.pressRow(cell.row, mouse.modifiers)
            else cell.view.paneActivated() }
        onClicked: mouse => {
            if (mouse.button === Qt.MiddleButton)
                cell.view.middleRequested(cell.row)
            else if (mouse.button === Qt.RightButton) {
                if (cell.view.selectedRows.indexOf(cell.row) < 0)
                    cell.view.clickRow(cell.row, 0)
                const p = cell.mapToItem(null, mouse.x, mouse.y)
                cell.view.contextRequested(cell.row, p.x, p.y)
            } else cell.view.releaseRow(cell.row) }
        // Right button never opens (F1): double-right-click used
        // to open after the context menu.
        onDoubleClicked: mouse => {
            if (mouse.button === Qt.LeftButton)
                cell.view.model.openIndex(cell.row) } }
    GlassTooltip { text: cell.displayName.length > 0
                         ? cell.displayName : cell.name
                   shown: area.containsMouse && nameText.truncated }
    DragHandler { id: dragHandler; target: null
        acceptedButtons: Qt.LeftButton; dragThreshold: 10
        grabPermissions: PointerHandler.CanTakeOverFromItems
            | PointerHandler.CanTakeOverFromHandlersOfDifferentType
        onActiveChanged: {
            cell.view.dragging = active
            if (active) { cell.view.paneActivated()
                          cell.view.suppressClick = true } } }
    Drag.active: dragHandler.active
    Drag.dragType: Drag.Automatic
    Drag.supportedActions: Qt.CopyAction | Qt.MoveAction
    Drag.proposedAction: view.dragForceCopy ? Qt.CopyAction
                                            : Qt.MoveAction
    Drag.keys: ["text/uri-list", "application/x-vision-files"]
    Drag.mimeData: view.dragMime(cell.row)
    Drag.hotSpot.x: width / 2; Drag.hotSpot.y: height / 2
    DropArea { id: folderDrop; anchors.fill: parent
        enabled: cell.isDir; keys: ["text/uri-list"]
        // Hover counted once per entry and released on exit,
        // drop, or delegate destruction: springing navigates
        // the pane and destroys this delegate mid-drag, and
        // onExited may never fire -- a stuck count would keep
        // the pane background DropArea disabled for good.
        property bool hoverCounted: false
        function endHover() {
            if (hoverCounted) {
                hoverCounted = false
                cell.view.folderDropHover =
                    Math.max(0, cell.view.folderDropHover - 1) } }
        Component.onDestruction: {
            endHover()
            if (cell.view.springLoader)
                cell.view.springLoader.disarm(cell.path,
                                              cell.view.model) }
        onExited: {
            endHover()
            if (cell.view.springLoader)
                cell.view.springLoader.disarm(cell.path,
                                              cell.view.model) }
        onEntered: drag => {
            if (!hoverCounted) {
                hoverCounted = true; cell.view.folderDropHover++ }
            const a = cell.view.dropHandler
                ? cell.view.dropHandler("probe", drag, cell.path,
                                        cell.view.model)
                : ""
            if (a.length > 0) {
                drag.accept(a === "move" ? Qt.MoveAction
                                         : Qt.CopyAction)
                // Accepted folder: spring-load after the delay.
                if (cell.view.springLoader)
                    cell.view.springLoader.arm(cell.path,
                                               cell.view.model,
                                               null, folderDrop)
            } else drag.accepted = false }
        onDropped: drop => {
            endHover()
            if (cell.view.springLoader)
                cell.view.springLoader.commit()
            const a = cell.view.dropHandler
                ? cell.view.dropHandler("drop", drop, cell.path,
                                        cell.view.model)
                : ""
            if (a.length > 0)
                drop.accept(a === "move" ? Qt.MoveAction
                                         : Qt.CopyAction)
            else drop.accepted = false } }
    SpringProgress {
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: 8; anchors.rightMargin: 8
        anchors.bottom: parent.bottom; anchors.bottomMargin: 3
        loader: cell.view.springLoader
        surface: folderDrop
        paneActive: cell.view.paneActive
        label: cell.displayName.length > 0 ? cell.displayName
                                           : cell.name }
}
