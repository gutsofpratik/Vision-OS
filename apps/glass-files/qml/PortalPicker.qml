import QtQuick
import QtQuick.Window
import Qt.labs.folderlistmodel
import GlassUI
// Vision file picker: the xdg-desktop-portal FileChooser surface
// (Save Image As, Open, Save from foreign apps). Mac sheet
// grammar, not a raw GTK/Qt chooser: frosted sidebar places
// flush left, quiet list, filename field on save, Cancel /
// Save|Open pills bottom-right, Esc cancels, Enter accepts,
// double-click a folder enters it, double-click a file accepts
// it. Overwrite asks inline (Replace) instead of a second
// foreign dialog. The window is a first-party dialog: KWin's
// org.glassos.* rule keeps server decoration off it (types
// includes dialog), so no titlebar grows above the sheet.
Window {
    id: win
    width: 780; height: 520
    minimumWidth: 620; minimumHeight: 420
    flags: Qt.Dialog
    modality: Qt.ApplicationModal
    title: Portal.title
    color: "transparent"
    visible: Portal.active

    property string folder: Portal.initialFolder
    property var selected: []        // absolute paths (open mode)
    property bool confirmingReplace: false

    Component.onCompleted: applyPrefs()
    function applyPrefs() {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }
    Connections {
        target: Prefs
        function onDarkChanged() { win.applyPrefs() }
        function onAccentChanged() { win.applyPrefs() }
    }
    Connections {
        target: Portal
        function onChanged() {
            if (!Portal.active) return
            win.folder = Portal.initialFolder
            win.selected = []
            win.confirmingReplace = false
            nameField.text = Portal.initialName
            win.raise(); win.requestActivate()
            if (Portal.mode === "save")
                nameField.forceActiveFocus()
            else
                list.forceActiveFocus()
        }
    }
    onClosing: close => {
        // Traffic-light / Alt+F4 close is a cancel, never a hang:
        // the requesting app is blocked on our reply.
        if (Portal.active) Portal.cancel()
        close.accepted = true
    }

    function accept() {
        if (Portal.mode === "save") {
            const name = nameField.text.trim()
            if (!name) return
            const path = win.folder + "/" + name
            if (Portal.exists(path) && !win.confirmingReplace) {
                win.confirmingReplace = true
                return
            }
            Portal.accept([path])
        } else if (Portal.mode === "savefiles" || Portal.directory) {
            Portal.accept([win.folder])
        } else if (win.selected.length > 0) {
            Portal.accept(win.selected)
        }
    }
    function toggleSelected(path, multi) {
        if (!Portal.multiple || !multi) {
            win.selected = [path]
            return
        }
        const next = win.selected.slice()
        const i = next.indexOf(path)
        if (i >= 0) next.splice(i, 1); else next.push(path)
        win.selected = next
    }

    Rectangle {
        anchors.fill: parent
        radius: Theme.radiusDialog
        color: Theme.windowBody
        border.color: Theme.hairline; border.width: 1
        clip: true

        // Sidebar places, flush + frosted (Files grammar).
        Rectangle {
            id: sidebar
            width: 184; anchors.top: parent.top
            anchors.bottom: parent.bottom; anchors.left: parent.left
            color: Theme.sidebarGlass
            Column {
                anchors.fill: parent; anchors.margins: 10
                spacing: 2
                Text {
                    text: Portal.title
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.fontSize
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight; width: parent.width
                    topPadding: 4; bottomPadding: 10
                }
                Repeater {
                    model: Portal.places()
                    SidebarItem {
                        width: sidebar.width - 20
                        label: modelData.label
                        selected: win.folder === modelData.path
                        onClicked: {
                            win.folder = modelData.path
                            win.selected = []
                            win.confirmingReplace = false
                        }
                    }
                }
            }
            Rectangle {
                anchors.right: parent.right; width: 1
                anchors.top: parent.top; anchors.bottom: parent.bottom
                color: Theme.separator
            }
        }

        // Main column: path, list, filename (save), footer.
        Item {
            anchors.left: sidebar.right; anchors.right: parent.right
            anchors.top: parent.top; anchors.bottom: parent.bottom

            Text {
                id: pathLabel
                anchors.left: parent.left; anchors.leftMargin: 16
                anchors.right: parent.right; anchors.rightMargin: 16
                anchors.top: parent.top; anchors.topMargin: 12
                text: win.folder
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.subhead
                elide: Text.ElideMiddle
            }
            Text {
                anchors.right: parent.right; anchors.rightMargin: 16
                anchors.top: parent.top; anchors.topMargin: 12
                text: qsTr("Up")
                color: Theme.accentText; font.family: Theme.font
                font.pixelSize: Theme.subhead
                visible: win.folder !== "/"
                MouseArea {
                    anchors.fill: parent; anchors.margins: -6
                    onClicked: {
                        const i = win.folder.lastIndexOf("/")
                        win.folder = i <= 0 ? "/" : win.folder.substring(0, i)
                        win.selected = []
                    }
                }
            }

            ListView {
                id: list
                anchors.left: parent.left; anchors.leftMargin: 10
                anchors.right: parent.right; anchors.rightMargin: 10
                anchors.top: pathLabel.bottom; anchors.topMargin: 8
                anchors.bottom: footer.top; anchors.bottomMargin: 8
                clip: true
                focus: true
                model: FolderListModel {
                    folder: "file://" + win.folder
                    showDirs: true
                    showFiles: !Portal.directory
                    showHidden: false
                    sortField: FolderListModel.Name
                    nameFilters: Portal.nameFilters.length > 0
                        ? Portal.nameFilters : ["*"]
                }
                delegate: Rectangle {
                    required property string fileName
                    required property string filePath
                    required property bool fileIsDir
                    width: list.width; height: 28
                    radius: Theme.radiusRow
                    color: win.selected.indexOf(filePath) >= 0
                        ? Theme.selection
                        : (rowHover.containsMouse ? Theme.hover
                                                  : "transparent")
                    Text {
                        anchors.left: parent.left; anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        text: (fileIsDir ? "▸ " : "    ") + fileName
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        elide: Text.ElideRight
                        width: parent.width - 20
                    }
                    MouseArea {
                        id: rowHover
                        anchors.fill: parent; hoverEnabled: true
                        onClicked: mouse => {
                            list.forceActiveFocus()
                            if (fileIsDir) {
                                win.selected = [filePath]
                            } else if (Portal.mode === "save") {
                                nameField.text = fileName
                                win.confirmingReplace = false
                            } else {
                                win.toggleSelected(filePath,
                                    mouse.modifiers & Qt.ControlModifier)
                            }
                        }
                        onDoubleClicked: {
                            if (fileIsDir) {
                                win.folder = filePath
                                win.selected = []
                            } else if (Portal.mode === "open") {
                                win.selected = [filePath]
                                win.accept()
                            } else if (Portal.mode === "save") {
                                nameField.text = fileName
                                win.accept()
                            }
                        }
                    }
                }
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Escape) {
                        Portal.cancel(); event.accepted = true
                    } else if (event.key === Qt.Key_Return
                               || event.key === Qt.Key_Enter) {
                        win.accept(); event.accepted = true
                    }
                }
            }

            Item {
                id: footer
                anchors.left: parent.left; anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: Portal.mode === "save" ? 96 : 56
                Rectangle {
                    anchors.top: parent.top; width: parent.width
                    height: 1; color: Theme.separator
                }
                Row {
                    visible: Portal.mode === "save"
                    anchors.left: parent.left; anchors.leftMargin: 16
                    anchors.top: parent.top; anchors.topMargin: 12
                    spacing: 10
                    Text {
                        text: qsTr("Save As:")
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        anchors.verticalCenter: parent.verticalCenter
                    }
                    GlassTextField {
                        id: nameField
                        width: 320
                        placeholder: qsTr("File name")
                        onAccepted: win.accept()
                        Keys.onPressed: event => {
                            if (event.key === Qt.Key_Escape) {
                                Portal.cancel(); event.accepted = true
                            }
                        }
                    }
                }
                Text {
                    visible: win.confirmingReplace
                    anchors.left: parent.left; anchors.leftMargin: 16
                    anchors.bottom: parent.bottom; anchors.bottomMargin: 16
                    text: qsTr("A file with this name already exists.")
                    color: Theme.danger; font.family: Theme.font
                    font.pixelSize: Theme.subhead
                }
                Row {
                    anchors.right: parent.right; anchors.rightMargin: 16
                    anchors.bottom: parent.bottom; anchors.bottomMargin: 12
                    spacing: 10
                    GlassButton {
                        label: qsTr("Cancel")
                        onClicked: Portal.cancel()
                    }
                    GlassButton {
                        label: win.confirmingReplace
                            ? qsTr("Replace") : Portal.acceptLabel
                        primary: true
                        enabled: Portal.mode === "save"
                            ? nameField.text.trim().length > 0
                            : (Portal.mode === "savefiles"
                               || Portal.directory
                               || win.selected.length > 0)
                        onClicked: win.accept()
                    }
                }
            }
        }
    }
}
