pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassFiles
// Finder sidebar: floating glass pane (inset by the caller), quiet
// section headers, 30px icon+label rows, selection pill. Real targets
// via QStandardPaths (missing = exact error from the backend).
// Dual pane: rows navigate the ACTIVE pane's model; favourites,
// volumes and Trash are drop targets, tags tag the dropped files.
GlassSidebar {
    id: root
    // Dark sidebar darker than content (Finder dark frame).
    color: Theme.dark ? "#161618" : Theme.sidebarGlass
    property var model: Files
    property var dropHandler: null
    // Main's SpringLoader: favourite/volume rows spring-load
    // like folder rows (Trash never springs; the loader refuses
    // it). Tags do not spring -- they are not folders.
    property var springLoader: null
    // Saved-search editing lives in Main (sheet + delete alert);
    // the sidebar only names which search was right-clicked.
    property alias flick: sideFlick
    signal editSavedSearch(string name)
    signal deleteSavedSearch(string name)
    function dropPaths(event) {
        if (event.formats.indexOf("application/x-vision-files") >= 0) {
            const lines = event.getDataAsString(
                              "application/x-vision-files").split("\n")
            if (lines.length > 2) return lines.slice(2)
        }
        let out = []
        for (let i = 0; i < event.urls.length; ++i)
            out.push(String(event.urls[i]))
        return out
    }
    // One payload entry (file URL or plain path) -> local path, or
    // "" for anything not on this machine. Handles file://localhost
    // and percent-decoding; a malformed escape is refused, not
    // thrown into the drop handler.
    function localPath(entry) {
        if (entry.startsWith("file://")) {
            let rest = entry.substring(7)
            if (rest.startsWith("localhost/"))
                rest = rest.substring(9)
            else if (!rest.startsWith("/"))
                return "" // file://otherhost/... is not local
            try { return decodeURIComponent(rest) } catch (e) { return "" }
        }
        return entry.startsWith("/") ? entry : ""
    }
    component Section: Text {
        color: Theme.muted; font.family: Theme.font
        font.pixelSize: Theme.subhead; font.weight: Font.DemiBold
        topPadding: 14; bottomPadding: 4; leftPadding: 10
    }
    // Sidebar row that also accepts file drops (empty dest = no drop,
    // e.g. Recents). Highlight is an accent ring, Finder-style.
    component DropRow: Item {
        id: dropRow
        property string label: ""
        property string icon: ""
        property bool selected: false
        property string dest: ""
        property var destModel: null
        property var handler: null
        signal clicked()
        width: parent ? parent.width : 200
        height: Theme.sidebarRow
        // Finder selection grammar (video 03:51): pale pill +
        // blue glyph + blue semibold label. Local row because the
        // shared SidebarItem greys the selected label.
        Rectangle { anchors.fill: parent; radius: Theme.sidebarRowRadius
            color: dropRow.selected ? Theme.sidebarSelection
                 : rowArea.pressed ? Theme.sidebarSelection
                 : rowArea.containsMouse ? Theme.hover : "transparent"
            Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
            GlassIcon { anchors.left: parent.left
                anchors.leftMargin: Theme.sidebarPad
                anchors.verticalCenter: parent.verticalCenter
                name: dropRow.icon; width: Theme.sidebarGlyph
                height: Theme.sidebarGlyph
                color: dropRow.selected ? Theme.accent : Theme.muted }
            Text { anchors.left: parent.left
                anchors.leftMargin: Theme.sidebarLabelX
                anchors.right: parent.right; anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                elide: Text.ElideRight; text: dropRow.label
                color: dropRow.selected ? Theme.accent : Theme.text
                font.family: Theme.font; font.pixelSize: Theme.fontSize
                font.weight: dropRow.selected ? Font.DemiBold
                                              : Font.Normal }
            MouseArea { id: rowArea; anchors.fill: parent
                hoverEnabled: true; onClicked: dropRow.clicked() }
            Accessible.role: Accessible.ListItem
            Accessible.name: dropRow.label
            Accessible.selected: dropRow.selected
            Accessible.onPressAction: dropRow.clicked() }
        Rectangle { anchors.fill: parent; radius: Theme.sidebarRowRadius
            color: "transparent"
            visible: rowDrop.containsDrag
            border.width: 2; border.color: Theme.focusRing }
        SpringProgress {
            anchors.left: parent.left; anchors.right: parent.right
            anchors.leftMargin: 8; anchors.rightMargin: 8
            anchors.bottom: parent.bottom; anchors.bottomMargin: 2
            delayMs: root.springLoader ? root.springLoader.delayMs : 700
            active: root.springLoader !== null
                    && root.springLoader.armed
                    && root.springLoader.pendingPath === dropRow.dest
                    && root.springLoader.pendingModel
                       === dropRow.destModel }
        DropArea { id: rowDrop; anchors.fill: parent
            enabled: dropRow.dest.length > 0; keys: ["text/uri-list"]
            onExited: if (root.springLoader)
                          root.springLoader.disarm(dropRow.dest,
                                                  dropRow.destModel)
            onEntered: drag => {
                const a = dropRow.handler
                    ? dropRow.handler("probe", drag, dropRow.dest,
                                      dropRow.destModel) : ""
                if (a.length > 0) {
                    drag.accept(a === "move" ? Qt.MoveAction : Qt.CopyAction)
                    if (root.springLoader)
                        root.springLoader.arm(dropRow.dest,
                                              dropRow.destModel)
                } else drag.accepted = false }
            onDropped: drop => {
                if (root.springLoader) root.springLoader.commit()
                const a = dropRow.handler
                    ? dropRow.handler("drop", drop, dropRow.dest,
                                      dropRow.destModel) : ""
                if (a.length > 0)
                    drop.accept(a === "move" ? Qt.MoveAction : Qt.CopyAction)
                else drop.accepted = false } }
    }
    Flickable { id: sideFlick; anchors.fill: parent; clip: true
        contentHeight: col.implicitHeight + 64
        Column { id: col; anchors.left: parent.left; anchors.right: parent.right
            anchors.leftMargin: 8; anchors.rightMargin: 8
            y: 44; spacing: 1
            // Recents sits unheaded at the top (Finder grammar);
            // Favourites stays short so Tags fit at default height.
            DropRow { label: qsTr("Recents"); icon: "recents"
                selected: root.model.specialMode === "recents"
                onClicked: root.model.showRecents() }
            Section { text: qsTr("Favourites") }
            Repeater {
                model: [
                    { kind: "applications", label: qsTr("Applications"), icon: "grid" },
                    { kind: "desktop", label: qsTr("Desktop"), icon: "display" },
                    { kind: "documents", label: qsTr("Documents"), icon: "file" },
                    { kind: "downloads", label: qsTr("Downloads"), icon: "download" } ]
                delegate: DropRow { required property var modelData
                    label: modelData.label; icon: modelData.icon
                    dest: root.model.standardPath(modelData.kind)
                    destModel: root.model; handler: root.dropHandler
                    selected: root.model.tagFilter.length === 0
                              && root.model.specialMode.length === 0
                              && root.model.path === dest
                    onClicked: root.model.navigateStandard(modelData.kind) } }
            Section { text: qsTr("Locations") }
            DropRow { label: qsTr("Home"); icon: "home"
                dest: root.model.standardPath("home")
                destModel: root.model; handler: root.dropHandler
                selected: root.model.tagFilter.length === 0
                          && root.model.specialMode.length === 0
                          && root.model.path === dest
                onClicked: root.model.navigateStandard("home") }
            DropRow { label: qsTr("Computer"); icon: "disk"
                dest: "/"; destModel: root.model; handler: root.dropHandler
                selected: root.model.tagFilter.length === 0
                          && root.model.specialMode.length === 0
                          && root.model.path === "/"
                onClicked: root.model.navigateStandard("computer") }
            Repeater { model: (root.model.path, root.model.volumes())
                delegate: Rectangle { id: volItem
                    required property var modelData
                    // Human names only: never a raw mount path in
                    // the sidebar ("/mnt/repo" -> "Repo", "/" is
                    // already the Computer row above). Pseudo
                    // mounts (tmpfs & friends) are not places.
                    readonly property bool pseudo:
                        ["/tmp", "/dev", "/proc", "/sys", "/run"]
                            .indexOf(modelData.mount) >= 0
                        || (modelData.mount.startsWith("/run/")
                            && !modelData.mount.startsWith("/run/media/"))
                        || modelData.mount === "/"
                    readonly property string humanName: {
                        const n = modelData.name || ""
                        if (n.length > 0 && !n.startsWith("/")) return n
                        const base = modelData.mount.split("/")
                            .filter(s => s.length > 0).pop() || ""
                        return base.length > 0
                            ? base.charAt(0).toUpperCase() + base.slice(1)
                            : qsTr("Volume") }
                    readonly property bool removable:
                        modelData.mount.startsWith("/media/")
                        || modelData.mount.startsWith("/run/media/")
                    visible: !pseudo
                    width: parent ? parent.width : 200
                    height: pseudo ? 0 : Theme.sidebarRow
                    radius: Theme.sidebarRowRadius
                    activeFocusOnTab: true
                    Keys.onSpacePressed:
                        root.model.navigate(volItem.modelData.mount)
                    Keys.onReturnPressed:
                        root.model.navigate(volItem.modelData.mount)
                    Keys.onEnterPressed:
                        root.model.navigate(volItem.modelData.mount)
                    color: root.model.path === volItem.modelData.mount
                           ? (volArea.containsMouse || volArea.pressed
                              ? Theme.sidebarSelectionHover
                              : Theme.sidebarSelection)
                           : volArea.pressed ? Theme.sidebarSelection
                           : (volArea.containsMouse ? Theme.hover
                                                    : "transparent")
                    border.width: volDrop.containsDrag
                                  || volItem.activeFocus ? 1 : 0
                    border.color: Theme.focusRing // focus + drop ring
                    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
                    GlassIcon { anchors.left: parent.left; anchors.leftMargin: Theme.sidebarPad
                        anchors.verticalCenter: parent.verticalCenter
                        name: "disk"; width: Theme.sidebarGlyph
                        height: Theme.sidebarGlyph
                        color: root.model.path === volItem.modelData.mount
                               ? Theme.accent : Theme.muted }
                    Text { anchors.left: parent.left; anchors.leftMargin: Theme.sidebarLabelX
                        anchors.right: freeText.left; anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: volItem.humanName
                        color: root.model.path === volItem.modelData.mount
                               ? Theme.accent : Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        font.weight: root.model.path
                                     === volItem.modelData.mount
                                     ? Font.DemiBold : Font.Normal }
                    Text { id: freeText
                        visible: volArea.containsMouse
                        anchors.right: ejectBtn.visible
                                       ? ejectBtn.left : parent.right
                        anchors.rightMargin: ejectBtn.visible ? 4 : 10
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("%1 free").arg(volItem.modelData.avail)
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.subhead }
                    GlassIcon { id: ejectBtn
                        visible: volItem.modelData.ejectable && volItem.removable
                        anchors.right: parent.right; anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        name: "eject"; width: 14; height: 14
                        // Keyboard route: eject was mouse/AT-only.
                        // Focus shows as accentText glyph (raw
                        // accent can vanish on the light sidebar).
                        activeFocusOnTab: ejectBtn.visible
                        Keys.onSpacePressed:
                            root.model.ejectVolume(volItem.modelData.device)
                        Keys.onReturnPressed:
                            root.model.ejectVolume(volItem.modelData.device)
                        Keys.onEnterPressed:
                            root.model.ejectVolume(volItem.modelData.device)
                        color: ejectBtn.activeFocus ? Theme.accent
                             : ejectArea.containsMouse
                               ? Theme.text : Theme.muted
                        MouseArea { id: ejectArea; anchors.fill: parent
                            anchors.margins: -7; hoverEnabled: true
                            onClicked: root.model.ejectVolume(volItem.modelData.device) }
                        Accessible.role: Accessible.Button
                        Accessible.focusable: ejectBtn.visible
                        Accessible.name: qsTr("Eject %1")
                            .arg(volItem.humanName)
                        Accessible.onPressAction:
                            root.model.ejectVolume(
                                volItem.modelData.device) }
                    MouseArea { id: volArea; anchors.fill: parent; z: -1
                        hoverEnabled: true
                        onClicked: root.model.navigate(volItem.modelData.mount) }
                    SpringProgress {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: 8; anchors.rightMargin: 8
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 2
                        delayMs: root.springLoader
                                 ? root.springLoader.delayMs : 700
                        active: root.springLoader !== null
                                && root.springLoader.armed
                                && root.springLoader.pendingPath
                                   === volItem.modelData.mount
                                && root.springLoader.pendingModel
                                   === root.model }
                    DropArea { id: volDrop; anchors.fill: parent
                        keys: ["text/uri-list"]
                        onExited: if (root.springLoader)
                                      root.springLoader.disarm(
                                          volItem.modelData.mount,
                                          root.model)
                        onEntered: drag => {
                            const a = root.dropHandler
                                ? root.dropHandler("probe", drag,
                                      volItem.modelData.mount, root.model)
                                : ""
                            if (a.length > 0) {
                                drag.accept(a === "move" ? Qt.MoveAction
                                                          : Qt.CopyAction)
                                if (root.springLoader)
                                    root.springLoader.arm(
                                        volItem.modelData.mount,
                                        root.model)
                            } else drag.accepted = false }
                        onDropped: drop => {
                            if (root.springLoader)
                                root.springLoader.commit()
                            const a = root.dropHandler
                                ? root.dropHandler("drop", drop,
                                      volItem.modelData.mount, root.model)
                                : ""
                            if (a.length > 0)
                                drop.accept(a === "move" ? Qt.MoveAction
                                                          : Qt.CopyAction)
                            else drop.accepted = false } }
                    Accessible.role: Accessible.ListItem
                    Accessible.name: volItem.humanName
                    Accessible.selected:
                        root.model.path === volItem.modelData.mount
                    Accessible.onPressAction:
                        root.model.navigate(volItem.modelData.mount) } }
            DropRow { label: qsTr("Trash"); icon: "trash"
                dest: root.model.standardPath("trash")
                destModel: root.model; handler: root.dropHandler
                selected: root.model.tagFilter.length === 0
                          && root.model.specialMode.length === 0
                          && root.model.path === dest
                onClicked: root.model.navigateStandard("trash") }
            Section { text: qsTr("Tags") }
            Repeater { model: {
                    const colours = ["Red", "Orange", "Yellow", "Green",
                                     "Blue", "Purple", "Gray"]
                    const out = colours.slice()
                    for (const t of root.model.allTags)
                        if (out.indexOf(t) < 0) out.push(t)
                    return out }
                delegate: Rectangle { id: tagItem
                    required property string modelData
                    width: parent ? parent.width : 200
                    height: Theme.sidebarRow
                    radius: Theme.sidebarRowRadius
                    activeFocusOnTab: true
                    Keys.onSpacePressed: root.model.showTag(tagItem.modelData)
                    Keys.onReturnPressed: root.model.showTag(tagItem.modelData)
                    Keys.onEnterPressed: root.model.showTag(tagItem.modelData)
                    color: root.model.tagFilter === tagItem.modelData
                           ? (tagArea.containsMouse || tagArea.pressed
                              ? Theme.sidebarSelectionHover
                              : Theme.sidebarSelection)
                           : tagArea.pressed ? Theme.sidebarSelection
                           : (tagArea.containsMouse ? Theme.hover
                                                    : "transparent")
                    border.width: tagDrop.containsDrag
                                  || tagItem.activeFocus ? 1 : 0
                    border.color: Theme.focusRing // focus + drop ring
                    Behavior on color { ColorAnimation {
                        duration: Theme.hoverMs } }
                    TagDots { anchors.left: parent.left
                        // centred in the 16px glyph column
                        anchors.leftMargin: Theme.sidebarPad + 3
                        anchors.verticalCenter: parent.verticalCenter
                        tags: [tagItem.modelData] }
                    Text { anchors.left: parent.left; anchors.leftMargin: Theme.sidebarLabelX
                        anchors.right: parent.right; anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: tagItem.modelData
                        color: root.model.tagFilter === tagItem.modelData
                               ? Theme.accent : Theme.text
                        font.family: Theme.font; font.pixelSize: Theme.fontSize
                        font.weight: root.model.tagFilter === tagItem.modelData
                                     ? Font.DemiBold : Font.Normal }
                    MouseArea { id: tagArea; anchors.fill: parent; hoverEnabled: true
                        onClicked: root.model.showTag(tagItem.modelData) }
                    // Dropping files on a tag tags them (no move).
                    // The probe only accepts when at least one local
                    // item would actually gain the tag, so the
                    // highlight never promises a no-op.
                    DropArea { id: tagDrop; anchors.fill: parent
                        keys: ["text/uri-list"]
                        function untaggedPaths(event) {
                            const entries = root.dropPaths(event)
                            let out = []
                            for (let i = 0; i < entries.length; ++i) {
                                const pth = root.localPath(entries[i])
                                if (pth.length > 0
                                        && root.model.pathExists(pth)
                                        && root.model.tagsForPath(pth)
                                               .indexOf(tagItem.modelData) < 0
                                        && out.indexOf(pth) < 0)
                                    out.push(pth)
                            }
                            return out
                        }
                        onEntered: drag => {
                            if (untaggedPaths(drag).length > 0)
                                drag.accept(Qt.CopyAction)
                            else drag.accepted = false }
                        onDropped: drop => {
                            const paths = untaggedPaths(drop)
                            let tagged = 0
                            for (let i = 0; i < paths.length; ++i) {
                                const tags = root.model.tagsForPath(paths[i])
                                if (root.model.setTagsForPath(
                                        paths[i], tags.concat(
                                            [tagItem.modelData])))
                                    tagged++
                            }
                            if (tagged > 0) drop.accept(Qt.CopyAction)
                            else drop.accepted = false } }
                    Accessible.role: Accessible.ListItem
                    Accessible.name: tagItem.modelData
                    Accessible.selected:
                        root.model.tagFilter === tagItem.modelData
                    Accessible.onPressAction:
                        root.model.showTag(tagItem.modelData) } }
            Text { visible: root.model.tagScanRunning
                text: qsTr("Searching for tagged items…")
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.subhead
                wrapMode: Text.WordWrap; width: parent.width - 8
                leftPadding: 10; topPadding: 2; lineHeight: 1.3 }
            Text { visible: false
                text: qsTr("No tags yet.")
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.subhead
                wrapMode: Text.WordWrap; width: parent.width - 8
                leftPadding: 10; topPadding: 2; lineHeight: 1.3 }
            Section { visible: root.model.savedSearches.length > 0
                      text: qsTr("Saved Searches") }
            Repeater { model: root.model.savedSearches
                delegate: Rectangle { id: savedItem
                    required property var modelData
                    readonly property bool isActive:
                        root.model.specialMode === "saved"
                        && root.model.activeSavedSearch
                           === savedItem.modelData.name
                    width: parent ? parent.width : 200
                    height: Theme.sidebarRow
                    radius: Theme.sidebarRowRadius
                    activeFocusOnTab: true
                    Keys.onSpacePressed:
                        root.model.showSavedSearch(savedItem.modelData.name)
                    Keys.onReturnPressed:
                        root.model.showSavedSearch(savedItem.modelData.name)
                    border.color: savedItem.activeFocus
                                  ? Theme.accent : "transparent"
                    border.width: savedItem.activeFocus ? 2 : 0
                    color: savedItem.isActive
                           ? (savedArea.containsMouse || savedArea.pressed
                              ? Theme.sidebarSelectionHover
                              : Theme.sidebarSelection)
                           : savedArea.pressed ? Theme.sidebarSelection
                           : (savedArea.containsMouse ? Theme.hover
                                                      : "transparent")
                    Behavior on color { ColorAnimation {
                        duration: Theme.hoverMs } }
                    GlassIcon { anchors.left: parent.left
                        anchors.leftMargin: Theme.sidebarPad
                        anchors.verticalCenter: parent.verticalCenter
                        name: "search"; width: Theme.sidebarGlyph
                        height: Theme.sidebarGlyph
                        color: savedItem.isActive ? Theme.accent
                                                  : Theme.muted }
                    Text { anchors.left: parent.left; anchors.leftMargin: Theme.sidebarLabelX
                        anchors.right: parent.right; anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: savedItem.modelData.name
                        color: savedItem.isActive ? Theme.accent
                                                  : Theme.text
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        font.weight: savedItem.isActive
                                     ? Font.DemiBold : Font.Normal }
                    MouseArea { id: savedArea; anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: mouse => {
                            if (mouse.button === Qt.RightButton) {
                                savedMenu.pendingName =
                                    savedItem.modelData.name
                                const pt = savedItem.mapToItem(
                                    null, mouse.x, mouse.y)
                                savedMenu.openAt(pt.x, pt.y)
                            } else {
                                root.model.showSavedSearch(
                                    savedItem.modelData.name)
                            } } }
                    Accessible.role: Accessible.ListItem
                    Accessible.name: savedItem.modelData.name
                    Accessible.description: savedItem.modelData.summary
                    Accessible.selected: savedItem.isActive
                    Accessible.onPressAction: root.model.showSavedSearch(
                                                  savedItem.modelData.name)
                    } }
            Text { visible: false
                text: qsTr("None yet — save one from the More menu.")
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.subhead
                wrapMode: Text.WordWrap; width: parent.width - 8
                leftPadding: 10; topPadding: 2; lineHeight: 1.3 }
        }
    }
    // Finder-style overlay scrollbar: thick pill thumb at the
    // sidebar's right inset edge, only when content overflows.
    Rectangle { anchors.right: parent.right; anchors.rightMargin: 3
        width: 6; radius: 3; color: Theme.muted; opacity: 0.55
        visible: sideFlick.contentHeight > sideFlick.height + 4
        height: Math.max(36, sideFlick.height
                         * sideFlick.visibleArea.heightRatio)
        y: 6 + (sideFlick.height - height - 12)
           * (sideFlick.contentHeight > sideFlick.height
              ? sideFlick.contentY
                / (sideFlick.contentHeight - sideFlick.height) : 0) }
    GlassContextMenu { id: savedMenu
        property string pendingName: ""
        model: [
            { label: qsTr("Edit Saved Search…"), id: "edit" },
            { separator: true },
            { label: qsTr("Delete Saved Search…"), id: "delete",
              danger: true } ]
        onTriggered: (index, id) => {
            if (id === "edit")
                root.editSavedSearch(savedMenu.pendingName)
            else if (id === "delete")
                root.deleteSavedSearch(savedMenu.pendingName) } }
}
