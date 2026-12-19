pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
import GlassFiles
// Inspector: preview, name/kind, metadata rows, real tag editing
// (xattr on the file; refusal surfaces the exact OS error).
GlassPanel {
    id: root
    property int row: -1; radius: Theme.radiusCard; color: Theme.grouped
    property var model: Files // active pane's model (dual pane)
    border.width: 0
    property var currentTags: []
    property var info: ({})
    signal quickLookRequested()
    signal openWithRequested()
    signal trashed()
    function refresh() {
        currentTags = row >= 0 ? root.model.tagsForRow(row) : []
        info = row >= 0 ? root.model.infoMap(row) : ({})
    }
    onRowChanged: refresh()
    onModelChanged: refresh()
    Component.onCompleted: refresh()
    Connections { target: root.model as QtObject
        function onTagsChanged() { root.refresh() }
        function onPathChanged() { root.refresh() }
        // A new default app arrives as a notice; keep the
        // "Open with:" row honest without a reselection.
        function onNotice(message) { root.refresh() } }
    component MetaRow: Row {
        property string label: ""; property string value: ""
        property bool middle: false
        width: parent ? parent.width : 232; spacing: 8
        Text { width: 74; text: parent.label; color: Theme.muted
            font.family: Theme.font; font.pixelSize: Theme.subhead
            horizontalAlignment: Text.AlignRight }
        Text { width: parent.width - 82; text: parent.value; color: Theme.text
            font.family: Theme.font; font.pixelSize: Theme.subhead
            wrapMode: parent.middle ? Text.NoWrap : Text.WrapAnywhere
            elide: parent.middle ? Text.ElideMiddle : Text.ElideNone }
    }
    // One Sharing & Permissions class: name + Finder access words,
    // then Read/Write/Execute toggles (real chmod via the backend;
    // disabled with the reason shown when not editable).
    component PermRow: Column {
        id: permRow
        property string who: ""      // owner | group | everyone
        property string cap: ""      // Owner | Group | Everyone
        property string label: ""
        width: parent ? parent.width : 232; spacing: 4
        Row { width: parent.width; spacing: 8
            Text { width: 74; text: permRow.label
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead
                   horizontalAlignment: Text.AlignRight }
            Text { width: parent.width - 82
                   text: root.info["perm" + permRow.cap + "Label"] || "—"
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.subhead; elide: Text.ElideRight } }
        Row { x: 82; spacing: 6
            Repeater { model: [["read", qsTr("Read")],
                               ["write", qsTr("Write")],
                               ["execute", qsTr("Execute")]]
                delegate: Rectangle { id: permChip
                    required property var modelData
                    readonly property bool on:
                        root.info["perm" + permRow.cap
                                  + permChip.modelData[0].charAt(0).toUpperCase()
                                  + permChip.modelData[0].slice(1)] === true
                    objectName: "localFocus"
                    activeFocusOnTab: root.info.canEditPermissions === true
                    Keys.onSpacePressed: permChip.toggle()
                    Keys.onReturnPressed: permChip.toggle()
                    function toggle() {
                        if (root.info.canEditPermissions === true)
                            root.model.setPermissionForRow(
                                root.row, permRow.who,
                                permChip.modelData[0], !permChip.on) }
                    width: permText.implicitWidth + 18; height: 22
                    radius: 11
                    color: root.info.canEditPermissions !== true
                           ? Theme.disabledCapsule
                           : permArea.pressed ? Theme.selection
                           : permChip.on ? Theme.selection
                           : permArea.containsMouse ? Theme.capsuleHover
                                         : Theme.capsule
                    Behavior on color { ColorAnimation {
                        duration: Theme.hoverMs } }
                    border.width: permChip.activeFocus ? 2 : 1
                    border.color: permChip.activeFocus ? Theme.accent
                                  : permChip.on ? Theme.accent
                                                : Theme.hairline
                    Text { id: permText; anchors.centerIn: parent
                           text: permChip.modelData[1]
                           color: root.info.canEditPermissions === true
                                  ? Theme.text : Theme.disabledText
                           font.family: Theme.font
                           font.pixelSize: Theme.caption
                           font.weight: permChip.on ? Font.DemiBold
                                                    : Font.Normal }
                    MouseArea { id: permArea; anchors.fill: parent
                                hoverEnabled: true
                                enabled: root.info.canEditPermissions === true
                                onClicked: permChip.toggle() }
                    Accessible.role: Accessible.CheckBox
                    Accessible.name: qsTr("%1 %2")
                        .arg(permRow.label)
                        .arg(permChip.modelData[1])
                    Accessible.checked: permChip.on
                    Accessible.onToggleAction: permChip.toggle() } } } }
    Flickable { anchors.fill: parent; clip: true
        contentHeight: col.implicitHeight + 28
        Column { id: col; anchors.left: parent.left; anchors.right: parent.right
            anchors.margins: 16; y: 16; spacing: 10
            Item { width: parent.width; height: 128
                Rectangle { anchors.fill: parent
                            radius: Theme.radiusMedia
                            color: Theme.capsule; clip: true
                    Image { id: previewImg
                        anchors.fill: parent; anchors.margins: 6
                        visible: root.info.isImage === true
                        source: visible
                                ? root.model.fileUrl(root.info.path) : ""
                        asynchronous: true; cache: true
                        fillMode: Image.PreserveAspectFit
                        sourceSize.width: 464
                        sourceSize.height: 256 } }
                FileIcon { anchors.centerIn: parent
                    visible: root.info.isImage !== true
                             || previewImg.status === Image.Error
                    width: 88; height: 88
                    name: root.info.name || ""; suffix: root.info.suffix || ""
                    kind: root.info.kind || ""; isDir: root.info.isDir === true } }
            Text { width: parent.width; text: root.info.name || ""
                color: Theme.text; font.family: Theme.font
                font.pixelSize: Theme.title3; font.weight: Font.DemiBold
                wrapMode: Text.Wrap; maximumLineCount: 3
                elide: Text.ElideMiddle }
            Text { width: parent.width
                text: (root.info.kind || "") + " · " + (root.info.size || "")
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.subhead; elide: Text.ElideRight }
            Rectangle { width: parent.width; height: 1; color: Theme.separator }
            MetaRow { label: qsTr("Modified"); value: root.info.modified || "—" }
            MetaRow { label: qsTr("Created"); value: root.info.created || "—" }
            MetaRow { label: qsTr("Where"); middle: true
                      value: root.info.where || "—" }
            MetaRow { visible: root.info.isDir === true
                label: qsTr("Items"); value: String(root.info.items || 0) }
            MetaRow { label: qsTr("Access")
                value: (root.info.readable ? qsTr("Read") : qsTr("No read"))
                       + (root.info.writable ? qsTr(" & Write") : "") }
            MetaRow { visible: root.info.isDir !== true
                label: qsTr("Open with")
                value: root.info.defaultApp
                       ? String(root.info.defaultApp)
                       : qsTr("No default app") }
            Rectangle { width: parent.width; height: 1; color: Theme.separator }
            Text { text: qsTr("Sharing & Permissions"); color: Theme.muted
                font.family: Theme.font; font.pixelSize: Theme.subhead
                font.weight: Font.DemiBold }
            MetaRow { label: qsTr("Owner")
                      value: root.info.owner || "—" }
            MetaRow { label: qsTr("Group")
                      value: root.info.group || "—" }
            MetaRow { label: qsTr("Mode")
                      value: (root.info.permSymbolic || "—")
                             + "  (" + (root.info.permMode || "—") + ")" }
            PermRow { who: "owner"; cap: "Owner"; label: qsTr("Owner") }
            PermRow { who: "group"; cap: "Group"; label: qsTr("Group") }
            PermRow { who: "everyone"; cap: "Everyone"
                      label: qsTr("Everyone") }
            Text { visible: root.info.canEditPermissions !== true
                            && (root.info.permEditWhy || "").length > 0
                   width: parent.width; wrapMode: Text.Wrap
                   text: root.info.permEditWhy || ""
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.caption }
            // POSIX ACL beyond the mode classes: named users/
            // groups, mask (with effective perms), folder
            // defaults. Read-only for now, and labelled so.
            Text { visible: root.info.hasAcl === true
                   text: qsTr("Access control list")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold }
            Repeater { model: root.info.aclRows || []
                delegate: Text { required property string modelData
                    width: col.width; wrapMode: Text.Wrap
                    text: modelData; color: Theme.text
                    font.family: Theme.font
                    font.pixelSize: Theme.subhead } }
            Text { visible: root.info.hasAcl === true
                   width: parent.width; wrapMode: Text.Wrap
                   text: qsTr("ACL entries are shown read-only; "
                              + "editing named-user access is "
                              + "not yet available.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.caption }
            Text { visible: (root.info.aclNote || "").length > 0
                   width: parent.width; wrapMode: Text.Wrap
                   text: root.info.aclNote || ""
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.caption }
            Rectangle { width: parent.width; height: 1; color: Theme.separator }
            Text { text: qsTr("Tags"); color: Theme.muted
                font.family: Theme.font; font.pixelSize: Theme.subhead
                font.weight: Font.DemiBold }
            Flow { width: parent.width; spacing: 6
                Repeater { model: root.currentTags
                    delegate: Rectangle { id: chip
                        required property string modelData
                        width: Math.min(chipText.implicitWidth + 30,
                                        parent.width); height: 24
                        radius: height / 2
                        activeFocusOnTab: true
                        function remove() {
                            root.model.setTagsForRow(root.row,
                                root.currentTags.filter(
                                    function(t) {
                                        return t !== chip.modelData })) }
                        Keys.onSpacePressed: remove()
                        Keys.onReturnPressed: remove()
                        Keys.onDeletePressed: remove()
                        color: chipArea.pressed ? Theme.selection
                             : chipArea.containsMouse
                               ? Theme.capsuleHover : Theme.capsule
                        Behavior on color { ColorAnimation {
                            duration: Theme.hoverMs } }
                        border.color: chip.activeFocus
                                      ? Theme.accent : Theme.hairline
                        border.width: chip.activeFocus ? 2 : 1
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Remove tag %1")
                                              .arg(chip.modelData)
                        Accessible.onPressAction: remove()
                        Text { id: chipText; anchors.left: parent.left
                            anchors.leftMargin: 10
                            anchors.right: parent.right
                            anchors.rightMargin: 22; elide: Text.ElideRight
                            anchors.verticalCenter: parent.verticalCenter
                            text: chip.modelData; color: Theme.text
                            font.family: Theme.font; font.pixelSize: Theme.subhead }
                        GlassIcon { anchors.right: parent.right
                            anchors.rightMargin: 7
                            anchors.verticalCenter: parent.verticalCenter
                            name: "x"; width: 10; height: 10
                            color: chipArea.containsMouse
                                   ? Theme.text : Theme.muted }
                        MouseArea { id: chipArea; anchors.fill: parent
                            hoverEnabled: true
                            onClicked: chip.remove() } } } }
            Row { spacing: 6
                Repeater { model: ["Red", "Orange", "Yellow", "Green", "Blue", "Purple", "Grey"]
                    delegate: Rectangle { id: preset
                        required property string modelData
                        width: 18; height: 18; radius: 9
                        activeFocusOnTab: true
                        function toggle() { presetArea.clicked(null) }
                        Keys.onSpacePressed: toggle()
                        Keys.onReturnPressed: toggle()
                        scale: presetArea.pressed && !Theme.reduceMotion
                               ? Theme.pressScaleIcon
                               : presetArea.containsMouse
                                 && !Theme.reduceMotion ? 1.12 : 1
                        Behavior on scale { NumberAnimation {
                            duration: Theme.hoverMs
                            easing.type: Easing.OutCubic } }
                        color: dots.tagColor(preset.modelData)
                        border.color: preset.activeFocus ? Theme.accent
                            : root.currentTags.indexOf(preset.modelData) >= 0
                                      ? Theme.text : Theme.hairline
                        border.width: preset.activeFocus
                            || root.currentTags.indexOf(preset.modelData) >= 0
                            ? 2 : 1
                        Accessible.role: Accessible.CheckBox
                        Accessible.name: qsTr("%1 tag").arg(preset.modelData)
                        Accessible.checked:
                            root.currentTags.indexOf(preset.modelData) >= 0
                        Accessible.onToggleAction: toggle()
                        MouseArea { id: presetArea; anchors.fill: parent
                            hoverEnabled: true; onClicked: {
                            if (root.currentTags.indexOf(preset.modelData) >= 0)
                                root.model.setTagsForRow(root.row, root.currentTags.filter(
                                    function(t) { return t !== preset.modelData }))
                            else root.model.setTagsForRow(root.row,
                                root.currentTags.concat([preset.modelData])) } } } }
                TagDots { id: dots; visible: false; tags: [] } }
            Row { spacing: 8
                GlassTextField { id: newTag; width: 140
                    placeholder: qsTr("Custom tag"); onAccepted: addButton.clicked() }
                GlassButton { id: addButton; label: qsTr("Add")
                    enabled: newTag.text.trim().length > 0
                    onClicked: {
                    if (newTag.text.trim().length === 0) return
                    root.model.setTagsForRow(root.row, root.currentTags.concat([newTag.text.trim()]))
                    newTag.text = "" } } }
            Row { width: parent.width; spacing: 8
                GlassButton { width: (parent.width - 8) / 2
                    label: qsTr("Open"); primary: true
                    onClicked: root.model.openIndex(root.row) }
                GlassButton { width: (parent.width - 8) / 2
                    label: qsTr("Quick Look")
                    onClicked: root.quickLookRequested() } }
            GlassButton { width: parent.width
                label: qsTr("Open With…")
                onClicked: root.openWithRequested() }
            GlassButton { width: parent.width
                label: qsTr("Move to Trash"); danger: true
                onClicked: { root.model.trashIndex(root.row); root.trashed() } }
        }
    }
}
