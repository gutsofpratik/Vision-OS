import QtQuick
import QtQuick.Window
import Qt.labs.folderlistmodel
import GlassUI
// Vision file picker: the xdg-desktop-portal FileChooser surface
// (Save Image As, Open, Save from foreign apps). Mac sheet
// grammar, not a raw GTK/Qt chooser: frosted sidebar places
// flush left (cut out of the opaque body so wallpaper colour
// carries the frost, Clear truly clear / Tinted charcoal in
// dark, never white), quiet list with repo folder/document
// glyphs, filename field on save, Cancel / Save|Open pills
// bottom-right, Esc always cancels, Return is the default
// button (Space activates the focused control), arrows move a
// visible selection, type-ahead jumps, Cmd+Up parent,
// Cmd+Shift+. hidden, Cmd+Shift+G go-to-folder, double-click a
// folder enters it, double-click a file accepts it. Overwrite
// asks inline (Replace) bound to the exact path instead of a
// second foreign dialog. The window is a first-party dialog:
// KWin's org.glassos.* rule keeps server decoration off it
// (types includes dialog), so no titlebar grows above the sheet.
// Batch647 fixes testing batch644 F1-F12.
Window {
    id: win
    width: 780; height: 520
    minimumWidth: 620; minimumHeight: 420
    flags: Qt.Dialog
    modality: Qt.ApplicationModal
    title: Portal.title
    color: "transparent"
    visible: Portal.active
    Accessible.role: Accessible.Dialog
    Accessible.name: Portal.title

    readonly property bool rtl:
        Qt.application.layoutDirection === Qt.RightToLeft
    property string folder: Portal.initialFolder
    property var selected: []        // absolute paths (open/directory)
    property bool confirmingReplace: false
    property string replacePath: ""  // exact path Replace is armed for
    property string replaceName: ""  // named in the warning (F2/F7)
    property bool showHidden: false
    property int filterIndex: 0
    property int anchorIndex: -1     // Shift-range anchor (F11)
    property string errorText: ""
    property string typeAhead: ""
    property bool _syncing: false
    property bool goVisible: false
    property bool newFolderVisible: false
    property double _lastAcceptMs: 0

    readonly property var filterGroups: Portal.filterGroups
    readonly property var activeGlobs: {
        if (win.filterGroups.length > 0
                && win.filterIndex < win.filterGroups.length)
            return win.filterGroups[win.filterIndex].globs
        return Portal.nameFilters
    }
    readonly property string folderState: Portal.active
        ? Portal.folderState(win.folder) : "ok"
    readonly property var collisions: {
        if (Portal.mode !== "savefiles") return []
        const out = []
        for (let i = 0; i < Portal.saveNames.length; ++i) {
            const p = win.joinPath(win.folder, Portal.saveNames[i])
            if (Portal.exists(p)) out.push(Portal.saveNames[i])
        }
        return out
    }
    readonly property string extensionHint: {
        if (Portal.mode !== "save") return ""
        const name = nameField.text.trim()
        const dot = name.lastIndexOf(".")
        if (dot <= 0) return ""
        const ext = name.substring(dot + 1).toLowerCase()
        const globs = win.activeGlobs
        if (!globs || globs.length === 0) return ""
        for (let i = 0; i < globs.length; ++i) {
            const g = String(globs[i]).toLowerCase()
            if (g === "*.*" || g === "*") return ""
            if (g === "*." + ext) return ""
        }
        return qsTr("The name does not match the selected format (%1).")
            .arg(globs.join(", "))
    }
    readonly property bool acceptEnabled: {
        if (win.folderState === "missing"
                || win.folderState === "unreadable") return false
        if (Portal.mode === "save")
            return win.validSaveName(nameField.text.trim())
                && win.folderState !== "readonly"
        if (Portal.mode === "savefiles")
            return win.folderState !== "readonly"
        if (Portal.directory) return true
        return win.selected.length > 0
    }
    readonly property string acceptHint: {
        if (win.folderState === "missing")
            return qsTr("This folder no longer exists.")
        if (win.folderState === "unreadable")
            return qsTr("You do not have permission to open this folder.")
        if ((Portal.mode === "save" || Portal.mode === "savefiles")
                && win.folderState === "readonly")
            return qsTr("This folder is read-only.")
        if (Portal.mode === "save") {
            const name = nameField.text.trim()
            if (!name) return qsTr("Type a file name to save.")
            if (!win.validSaveName(name))
                return qsTr("Use a plain file name, without \"/\".")
            return win.extensionHint
        }
        if (Portal.mode === "open" && !Portal.directory
                && win.selected.length === 0)
            return qsTr("Select a file to open.")
        return ""
    }

    Component.onCompleted: applyPrefs()
    function applyPrefs() {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }
    // F8: every appearance pref live in the long-lived portal
    // process, not just dark/accent.
    Connections {
        target: Prefs
        function onDarkChanged() { win.applyPrefs() }
        function onAccentChanged() { win.applyPrefs() }
        function onGlassAlphaChanged() { win.applyPrefs() }
        function onReduceTransparencyChanged() { win.applyPrefs() }
        function onIncreaseContrastChanged() { win.applyPrefs() }
        function onReduceMotionChanged() { win.applyPrefs() }
    }
    Connections {
        target: Portal
        function onChanged() {
            if (!Portal.active) return
            win.applyPrefs()
            win.showHidden = false
            win.filterIndex = Portal.initialFilterIndex
            win.errorText = ""
            win.goVisible = false
            win.newFolderVisible = false
            win.folder = Portal.initialFolder
            win.selected = []
            win.confirmingReplace = false
            win.replacePath = ""
            nameField.text = Portal.initialName
            win.raise(); win.requestActivate()
            if (Portal.mode === "save") {
                nameField.forceActiveFocus()
                win.selectStem()
            } else {
                list.forceActiveFocus()
            }
        }
    }
    onClosing: close => {
        // Traffic-light / Alt+F4 close is a cancel, never a hang:
        // the requesting app is blocked on our reply.
        if (Portal.active) Portal.cancel()
        close.accepted = true
    }
    // F2: any folder change disarms Replace and drops the stale
    // selection; the overwrite question is bound to one path.
    onFolderChanged: {
        win.confirmingReplace = false
        win.replacePath = ""
        win.selected = []
        win.anchorIndex = -1
        win.errorText = ""
        win._syncing = true
        list.currentIndex = -1
        win._syncing = false
    }

    function joinPath(dir, name) {
        return dir === "/" ? "/" + name : dir + "/" + name
    }
    // F3: one plain file name, never a path out of the shown folder.
    function validSaveName(name) {
        return name.length > 0 && name !== "." && name !== ".."
            && name.indexOf("/") < 0 && name.indexOf("\0") < 0
    }
    // F10: strip bidi/control characters for display so a name
    // cannot spoof its extension; the real path is untouched.
    function cleanName(name) {
        return String(name).replace(
            /[\u0000-\u001f\u007f\u200e\u200f\u202a-\u202e\u2066-\u2069]/g,
            "")
    }
    // F12: mac save panel selects the stem, typing replaces it
    // and keeps the extension.
    function selectStem() {
        const name = nameField.text
        const dot = name.lastIndexOf(".")
        if (dot > 0) nameField.select(0, dot)
        else nameField.selectAll()
    }
    function goParent() {
        if (win.folder === "/") return
        const i = win.folder.lastIndexOf("/")
        win.folder = i <= 0 ? "/" : win.folder.substring(0, i)
    }
    function currentPath() {
        if (list.currentIndex < 0) return ""
        return String(folderModel.get(list.currentIndex, "filePath") || "")
    }
    function currentIsDir() {
        if (list.currentIndex < 0) return false
        return !!folderModel.get(list.currentIndex, "fileIsDir")
    }
    // F4/F5: selection follows the visible current row.
    function syncSelectionToCurrent() {
        if (win._syncing || list.currentIndex < 0) return
        const path = win.currentPath()
        if (!path) return
        const isDir = win.currentIsDir()
        if (Portal.mode === "save") {
            if (!isDir)
                nameField.text = String(
                    folderModel.get(list.currentIndex, "fileName") || "")
            win.selected = []
        } else if (Portal.mode === "savefiles") {
            win.selected = isDir ? [path] : []
        } else if (Portal.directory) {
            win.selected = isDir ? [path] : []
        } else {
            win.selected = isDir ? [] : [path]
        }
    }
    function selectIndex(index, modifiers) {
        if (index < 0 || index >= folderModel.count) return
        const path = String(folderModel.get(index, "filePath") || "")
        const isDir = !!folderModel.get(index, "fileIsDir")
        win._syncing = true
        list.currentIndex = index
        win._syncing = false
        const toggle = (modifiers & Qt.ControlModifier)
            || (modifiers & Qt.MetaModifier)
        const range = (modifiers & Qt.ShiftModifier)
            && Portal.multiple && Portal.mode === "open" && !isDir
        if (range && win.anchorIndex >= 0) {
            // F11: Shift-click / Shift-arrow range in multiple-open.
            const lo = Math.min(win.anchorIndex, index)
            const hi = Math.max(win.anchorIndex, index)
            const next = []
            for (let i = lo; i <= hi; ++i) {
                if (!folderModel.get(i, "fileIsDir"))
                    next.push(String(folderModel.get(i, "filePath")))
            }
            win.selected = next
            return
        }
        win.anchorIndex = index
        if (Portal.mode === "save") {
            if (!isDir)
                nameField.text = String(
                    folderModel.get(index, "fileName") || "")
            win.selected = []
        } else if (isDir) {
            win.selected = (Portal.directory
                || Portal.mode === "savefiles") ? [path] : []
        } else if (Portal.mode === "open" && toggle) {
            win.toggleSelected(path, true)
        } else if (Portal.mode === "open") {
            win.selected = [path]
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
    function activateCurrent() {
        // Double-click / context Open on the current row.
        const path = win.currentPath()
        if (!path) return
        if (win.currentIsDir()) {
            win.folder = path
        } else if (Portal.mode === "open") {
            win.selected = [path]
            win.accept()
        } else if (Portal.mode === "save") {
            nameField.text = String(folderModel.get(
                list.currentIndex, "fileName") || "")
            win.accept()
        }
        // savefiles: files are informational; the names being
        // placed are shown in the banner, folders are entered.
    }
    function accept() {
        // One Return must never arm Replace and confirm it in
        // the same keypress (shortcut + field accepted).
        const now = Date.now()
        if (now - win._lastAcceptMs < 300) return
        win._lastAcceptMs = now
        if (win.goVisible) { win.commitGo(); return }
        if (win.newFolderVisible) { win.commitNewFolder(); return }
        win.errorText = ""
        if (Portal.mode === "save") {
            const name = nameField.text.trim()
            if (!win.validSaveName(name)) {
                win.errorText = qsTr(
                    "Use a plain file name, without \"/\".")
                return
            }
            const path = win.joinPath(win.folder, name)
            if (Portal.exists(path) && Portal.isDir(path)) {
                win.errorText = qsTr(
                    "A folder with this name already exists.")
                return
            }
            if (Portal.exists(path)
                    && (!win.confirmingReplace
                        || win.replacePath !== path)) {
                win.confirmingReplace = true
                win.replacePath = path
                win.replaceName = name
                return
            }
            if (!Portal.accept([path]))
                win.errorText = qsTr(
                    "Could not save into this folder.")
        } else if (Portal.mode === "savefiles") {
            const target = win.selected.length > 0
                ? win.selected[0] : win.folder
            const hits = []
            for (let i = 0; i < Portal.saveNames.length; ++i) {
                if (Portal.exists(win.joinPath(target,
                        Portal.saveNames[i])))
                    hits.push(Portal.saveNames[i])
            }
            if (hits.length > 0
                    && (!win.confirmingReplace
                        || win.replacePath !== target)) {
                win.confirmingReplace = true
                win.replacePath = target
                win.replaceName = hits.join(", ")
                return
            }
            if (!Portal.accept([target]))
                win.errorText = qsTr(
                    "Could not save into this folder.")
        } else if (Portal.directory) {
            // F5: the highlighted folder is the chosen folder.
            const target = win.selected.length > 0
                ? win.selected[0] : win.folder
            if (!Portal.accept([target]))
                win.errorText = qsTr("That folder no longer exists.")
        } else {
            // Open: Return on a folder enters it (F4); a stale
            // selection is pruned, never accepted (F9).
            if (win.selected.length === 0 && win.currentIsDir()) {
                win.folder = win.currentPath()
                return
            }
            const alive = win.selected.filter(p => Portal.exists(p))
            if (alive.length !== win.selected.length) {
                win.selected = alive
                win.errorText = qsTr(
                    "A selected file no longer exists.")
                return
            }
            if (alive.length > 0 && !Portal.accept(alive))
                win.errorText = qsTr(
                    "A selected file no longer exists.")
        }
    }
    function commitGo() {
        if (!win.goVisible) return
        const target = Portal.expandPath(goField.text.trim())
        if (!target) {
            win.errorText = qsTr("That folder does not exist.")
            return
        }
        win.goVisible = false
        win.folder = target
        list.forceActiveFocus()
    }
    function commitNewFolder() {
        if (!win.newFolderVisible) return
        const name = newFolderField.text.trim()
        if (!win.validSaveName(name)) {
            win.errorText = qsTr(
                "Use a plain folder name, without \"/\".")
            return
        }
        if (!Portal.makeFolder(win.folder, name)) {
            win.errorText = qsTr(
                "Could not create that folder here.")
            return
        }
        win.newFolderVisible = false
        win.folder = win.joinPath(win.folder, name)
        if (Portal.mode === "save") {
            nameField.forceActiveFocus()
            win.selectStem()
        } else {
            list.forceActiveFocus()
        }
    }
    function openFilterMenu() {
        const model = []
        for (let i = 0; i < win.filterGroups.length; ++i)
            model.push({ label: win.cleanName(
                             win.filterGroups[i].label),
                         id: String(i),
                         checked: i === win.filterIndex })
        menu.model = model
        menu.minWidth = filterButton.width
        const p = filterButton.mapToItem(null, 0, -menu.menuHeight - 4)
        menu.openAt(p.x, Math.max(4, p.y))
    }
    function openRowMenu(x, y) {
        const isDir = win.currentIsDir()
        const model = []
        if (isDir)
            model.push({ label: qsTr("Open Folder"), id: "enter" })
        else if (Portal.mode === "open")
            model.push({ label: qsTr("Open"), id: "open" })
        else if (Portal.mode === "save")
            model.push({ label: qsTr("Use This Name"), id: "usename" })
        if (Portal.directory && isDir)
            model.push({ label: qsTr("Choose This Folder"),
                         id: "choose" })
        model.push({ label: qsTr("Parent Folder"), id: "parent",
                     enabled: win.folder !== "/" })
        model.push({ label: win.showHidden
                         ? qsTr("Hide Hidden Files")
                         : qsTr("Show Hidden Files"),
                     id: "hidden" })
        menu.model = model
        menu.minWidth = 0
        menu.openAt(x, y)
    }

    // F6: Esc always cancels (overlays/menu first), Return is the
    // default button wherever focus sits; Space stays with the
    // focused control. Menu open gates both (menu owns its keys).
    Shortcut { sequence: "Escape"
        enabled: Portal.active && !menu.shown
        onActivated: {
            if (win.goVisible) win.goVisible = false
            else if (win.newFolderVisible) win.newFolderVisible = false
            else Portal.cancel()
        } }
    Shortcut { sequences: ["Return", "Enter"]
        enabled: Portal.active && !menu.shown
        onActivated: win.accept() }
    Shortcut { sequences: ["Ctrl+Shift+.", "Meta+Shift+."]
        enabled: Portal.active
        onActivated: win.showHidden = !win.showHidden }
    Shortcut { sequences: ["Ctrl+Shift+G", "Meta+Shift+G"]
        enabled: Portal.active
        onActivated: {
            win.goVisible = true
            goField.text = win.folder
            goField.forceActiveFocus()
            goField.selectAll()
        } }
    Shortcut { sequences: ["Ctrl+Shift+N", "Meta+Shift+N"]
        enabled: Portal.active && Portal.mode !== "open"
        onActivated: {
            win.newFolderVisible = true
            newFolderField.text = qsTr("untitled folder")
            newFolderField.forceActiveFocus()
            newFolderField.selectAll()
        } }

    Rectangle {
        id: root
        anchors.fill: parent
        radius: Theme.radiusDialog
        color: "transparent"
        border.color: Theme.hairline; border.width: 1
        clip: true
        LayoutMirroring.enabled: win.rtl
        LayoutMirroring.childrenInherit: true

        // Content body cut out under the sidebar (F8): the
        // sidebar is the one transparent pane, wallpaper colour
        // carries its frost; content stays pure/opaque. No
        // random shadows anywhere on the sheet.
        Rectangle {
            anchors.top: parent.top; anchors.bottom: parent.bottom
            anchors.left: parent.left; anchors.right: parent.right
            anchors.leftMargin: sidebar.width
            color: Theme.windowBody
        }

        // Sidebar places, flush + frosted (Files grammar).
        Rectangle {
            id: sidebar
            width: 184; anchors.top: parent.top
            anchors.bottom: parent.bottom; anchors.left: parent.left
            color: Theme.sidebarGlass
            MouseArea { // F11: title-area drag moves the dialog
                anchors.fill: parent; z: -1
                acceptedButtons: Qt.LeftButton
                onPressed: win.startSystemMove()
            }
            Column {
                anchors.fill: parent; anchors.margins: 10
                spacing: 2
                Text {
                    text: win.cleanName(Portal.title)
                    textFormat: Text.PlainText
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.fontSize
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight; width: parent.width
                    horizontalAlignment: win.rtl
                        ? Text.AlignRight : Text.AlignLeft
                    topPadding: 4; bottomPadding: 10
                    Accessible.role: Accessible.Heading
                    Accessible.name: Portal.title
                }
                Repeater {
                    model: Portal.places()
                    SidebarItem {
                        width: sidebar.width - 20
                        label: modelData.label
                        icon: modelData.icon
                        selected: win.folder === modelData.path
                        onClicked: win.folder = modelData.path
                        onRightClicked: (x, y) => {
                            win.folder = modelData.path
                            win.openRowMenu(x, y)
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

            MouseArea { // drag strip behind the path bar
                anchors.left: parent.left; anchors.right: parent.right
                anchors.top: parent.top; height: 40; z: -1
                acceptedButtons: Qt.LeftButton
                onPressed: win.startSystemMove()
            }
            Text {
                id: pathLabel
                anchors.left: parent.left; anchors.leftMargin: 16
                anchors.right: upButton.left; anchors.rightMargin: 10
                anchors.top: parent.top; anchors.topMargin: 12
                text: win.cleanName(win.folder)
                textFormat: Text.PlainText
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.subhead
                elide: Text.ElideMiddle
                horizontalAlignment: win.rtl
                    ? Text.AlignRight : Text.AlignLeft
                Accessible.role: Accessible.StaticText
                Accessible.name: qsTr("Folder: %1").arg(win.folder)
                GlassTooltip { text: win.folder
                    shown: pathHover.containsMouse }
                MouseArea { id: pathHover; anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.NoButton }
            }
            // F6: Up is a real focusable, named control.
            Rectangle {
                id: upButton
                anchors.right: parent.right; anchors.rightMargin: 16
                anchors.top: parent.top; anchors.topMargin: 8
                width: upText.implicitWidth + 16; height: 24
                radius: Theme.radiusRow
                color: upArea.containsMouse && win.folder !== "/"
                    ? Theme.hover : "transparent"
                border.width: upButton.activeFocus
                    && Theme.keyboardNavigation ? 2 : 0
                border.color: Theme.focusRing
                visible: win.folder !== "/"
                activeFocusOnTab: win.folder !== "/"
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Parent folder")
                Accessible.onPressAction: win.goParent()
                Text {
                    id: upText
                    anchors.centerIn: parent
                    text: qsTr("Up")
                    color: Theme.accentText; font.family: Theme.font
                    font.pixelSize: Theme.subhead
                }
                MouseArea {
                    id: upArea
                    anchors.fill: parent; hoverEnabled: true
                    onClicked: {
                        Theme.noteMouseFocus()
                        win.goParent()
                        list.forceActiveFocus()
                    }
                }
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Space) {
                        win.goParent(); event.accepted = true
                    }
                }
            }
            Text {
                id: saveFilesBanner
                visible: Portal.mode === "savefiles"
                anchors.left: parent.left; anchors.leftMargin: 16
                anchors.right: parent.right; anchors.rightMargin: 16
                anchors.top: pathLabel.bottom; anchors.topMargin: 6
                text: qsTr("Saving %1 file(s): %2")
                    .arg(Portal.saveNames.length)
                    .arg(Portal.saveNames.map(
                        n => win.cleanName(n)).join(", "))
                textFormat: Text.PlainText
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.subhead
                elide: Text.ElideRight
                Accessible.role: Accessible.StaticText
                Accessible.name: text
                GlassTooltip {
                    text: Portal.saveNames.join(", ")
                    shown: bannerHover.containsMouse }
                MouseArea { id: bannerHover; anchors.fill: parent
                    hoverEnabled: true
                    acceptedButtons: Qt.NoButton }
            }

            ListView {
                id: list
                anchors.left: parent.left; anchors.leftMargin: 10
                anchors.right: parent.right; anchors.rightMargin: 10
                anchors.top: Portal.mode === "savefiles"
                    ? saveFilesBanner.bottom : pathLabel.bottom
                anchors.topMargin: 8
                anchors.bottom: footer.top; anchors.bottomMargin: 8
                clip: true
                focus: true
                keyNavigationEnabled: true
                Accessible.role: Accessible.List
                Accessible.name: Portal.title
                model: FolderListModel {
                    id: folderModel
                    // F9: percent-encoded, '#'/'?'/'%' folders load.
                    folder: Theme.fileUrl(win.folder)
                    showDirs: true
                    showFiles: !Portal.directory
                    showHidden: win.showHidden
                    sortField: FolderListModel.Name
                    nameFilters: win.activeGlobs
                        && win.activeGlobs.length > 0
                        ? win.activeGlobs : ["*"]
                }
                onCurrentIndexChanged: win.syncSelectionToCurrent()
                delegate: Rectangle {
                    required property string fileName
                    required property string filePath
                    required property bool fileIsDir
                    required property int index
                    readonly property bool isCurrent:
                        ListView.isCurrentItem
                    width: list.width; height: 28
                    radius: Theme.radiusRow
                    color: win.selected.indexOf(filePath) >= 0
                        ? Theme.selection
                        : (rowHover.containsMouse || isCurrent
                           ? Theme.hover : "transparent")
                    border.width: isCurrent && list.activeFocus
                        && Theme.keyboardNavigation ? 1 : 0
                    border.color: Theme.focusRing
                    Accessible.role: Accessible.ListItem
                    Accessible.name: qsTr("%1, %2")
                        .arg(win.cleanName(fileName))
                        .arg(fileIsDir ? qsTr("folder")
                                       : qsTr("file"))
                    Accessible.selected:
                        win.selected.indexOf(filePath) >= 0
                    Accessible.focusable: true
                    Accessible.onPressAction: {
                        list.forceActiveFocus()
                        win.selectIndex(index, 0)
                    }
                    GlassIcon {
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        width: 16; height: 16
                        name: fileIsDir ? "folder" : "document"
                        color: Theme.muted
                    }
                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 34
                        anchors.right: parent.right
                        anchors.rightMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        text: win.cleanName(fileName)
                        textFormat: Text.PlainText
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        elide: Text.ElideRight
                        horizontalAlignment: win.rtl
                            ? Text.AlignRight : Text.AlignLeft
                    }
                    GlassTooltip {
                        text: win.cleanName(fileName)
                        shown: rowHover.containsMouse
                    }
                    MouseArea {
                        id: rowHover
                        anchors.fill: parent; hoverEnabled: true
                        acceptedButtons: Qt.LeftButton
                            | Qt.RightButton
                        onClicked: mouse => {
                            Theme.noteMouseFocus()
                            list.forceActiveFocus()
                            win.selectIndex(index, mouse.modifiers)
                            if (mouse.button === Qt.RightButton) {
                                const p = parent.mapToItem(
                                    null, mouse.x, mouse.y)
                                win.openRowMenu(p.x, p.y)
                            }
                        }
                        onDoubleClicked: mouse => {
                            if (mouse.button !== Qt.LeftButton)
                                return
                            win.selectIndex(index, 0)
                            win.activateCurrent()
                        }
                    }
                }
                Keys.onPressed: event => {
                    Theme.noteKeyboard()
                    const cmd = (event.modifiers
                        & Qt.MetaModifier)
                        || (event.modifiers & Qt.ControlModifier)
                    if (event.key === Qt.Key_Up && cmd) {
                        win.goParent(); event.accepted = true
                    } else if (event.key === Qt.Key_Backspace
                            && Portal.mode !== "save") {
                        win.goParent(); event.accepted = true
                    } else if ((event.key === Qt.Key_Up
                            || event.key === Qt.Key_Down)
                            && (event.modifiers & Qt.ShiftModifier)
                            && Portal.multiple
                            && Portal.mode === "open") {
                        const next = Math.max(0, Math.min(
                            folderModel.count - 1,
                            list.currentIndex
                                + (event.key === Qt.Key_Down ? 1 : -1)))
                        win.selectIndex(next, Qt.ShiftModifier)
                        event.accepted = true
                    } else if (event.key === Qt.Key_Home) {
                        win.selectIndex(0, event.modifiers)
                        event.accepted = true
                    } else if (event.key === Qt.Key_End) {
                        win.selectIndex(folderModel.count - 1,
                                        event.modifiers)
                        event.accepted = true
                    } else if (event.key === Qt.Key_PageDown
                            || event.key === Qt.Key_PageUp) {
                        const step = Math.max(1,
                            Math.floor(list.height / 28))
                        const next = Math.max(0, Math.min(
                            folderModel.count - 1,
                            list.currentIndex
                                + (event.key === Qt.Key_PageDown
                                   ? step : -step)))
                        win.selectIndex(next, event.modifiers)
                        list.positionViewAtIndex(next,
                            ListView.Contain)
                        event.accepted = true
                    } else if (event.text
                            && event.text.length === 1
                            && event.text >= " "
                            && !cmd) {
                        // F4: type-ahead jumps by name prefix.
                        win.typeAhead += event.text.toLowerCase()
                        typeAheadTimer.restart()
                        for (let k = 1; k <= folderModel.count; ++k) {
                            const i = (list.currentIndex + k)
                                % folderModel.count
                            const n = String(folderModel.get(
                                i, "fileName") || "").toLowerCase()
                            if (n.indexOf(win.typeAhead) === 0) {
                                win.selectIndex(i, 0)
                                list.positionViewAtIndex(i,
                                    ListView.Contain)
                                break
                            }
                        }
                        event.accepted = true
                    }
                    // Up/Down plain: ListView moves currentIndex,
                    // syncSelectionToCurrent paints+selects (F4).
                }
                Timer { id: typeAheadTimer; interval: 700
                    onTriggered: win.typeAhead = "" }
            }
            GlassScrollBar {
                target: list
                anchors.right: parent.right; anchors.rightMargin: 2
                anchors.top: list.top; anchors.bottom: list.bottom
            }
            EmptyState {
                anchors.centerIn: list
                visible: folderModel.count === 0
                icon: "folder"
                title: win.folderState === "missing"
                        || win.folderState === "unreadable"
                    ? qsTr("Folder Unavailable")
                    : folderModel.status === FolderListModel.Loading
                    ? qsTr("Loading…")
                    : win.activeGlobs && win.activeGlobs.length > 0
                    ? qsTr("No Matching Files")
                    : qsTr("Empty Folder")
                detail: win.folderState === "missing"
                    ? qsTr("This folder no longer exists.")
                    : win.folderState === "unreadable"
                    ? qsTr("You do not have permission to open this folder.")
                    : folderModel.status === FolderListModel.Loading
                    ? ""
                    : win.activeGlobs && win.activeGlobs.length > 0
                    ? qsTr("No files here match the selected format.")
                    : qsTr("There are no files in this folder.")
            }

            Item {
                id: footer
                anchors.left: parent.left; anchors.right: parent.right
                anchors.bottom: parent.bottom
                height: Portal.mode === "save" ? 128 : 88
                Rectangle {
                    anchors.top: parent.top; width: parent.width
                    height: 1; color: Theme.separator
                }
                Row {
                    visible: Portal.mode === "save"
                    anchors.left: parent.left; anchors.leftMargin: 16
                    anchors.right: parent.right
                    anchors.rightMargin: 16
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
                        // F10: shrink with the window, never fixed.
                        width: Math.max(140, Math.min(360,
                            footer.width - 120))
                        placeholder: qsTr("File name")
                        label: qsTr("Save As")
                        onAccepted: win.accept()
                        // F2: editing the name disarms Replace.
                        onTextChanged: {
                            win.confirmingReplace = false
                            win.replacePath = ""
                        }
                        MouseArea {
                            anchors.fill: parent
                            acceptedButtons: Qt.RightButton
                            onClicked: mouse => {
                                nameField.forceActiveFocus()
                                menu.model = [
                                    { label: qsTr("Cut"),
                                      id: "cut" },
                                    { label: qsTr("Copy"),
                                      id: "copy" },
                                    { label: qsTr("Paste"),
                                      id: "paste" },
                                    { separator: true },
                                    { label: qsTr("Select All"),
                                      id: "selectall" } ]
                                menu.minWidth = 0
                                const p = nameField.mapToItem(
                                    null, mouse.x, mouse.y)
                                menu.openAt(p.x, p.y)
                            }
                        }
                    }
                }
                // Warning / error / hint / count, bottom-left.
                Text {
                    id: footerNote
                    anchors.left: parent.left; anchors.leftMargin: 16
                    anchors.right: buttonRow.left
                    anchors.rightMargin: 10
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 16
                    text: win.confirmingReplace
                        ? qsTr("“%1” already exists. Replace it?")
                            .arg(win.cleanName(win.replaceName))
                        : win.errorText
                        ? win.errorText
                        : win.acceptHint
                        ? win.acceptHint
                        : countLabel
                    textFormat: Text.PlainText
                    color: win.confirmingReplace || win.errorText
                        ? Theme.dangerText : Theme.muted
                    font.family: Theme.font
                    font.pixelSize: Theme.subhead
                    elide: Text.ElideRight
                    horizontalAlignment: win.rtl
                        ? Text.AlignRight : Text.AlignLeft
                    Accessible.role: win.confirmingReplace
                        ? Accessible.AlertMessage
                        : Accessible.StaticText
                    Accessible.name: text
                    readonly property string countLabel:
                        Portal.mode === "open" && Portal.multiple
                            && win.selected.length > 0
                        ? qsTr("%1 selected").arg(win.selected.length)
                        : ""
                }
                Row {
                    anchors.left: parent.left; anchors.leftMargin: 16
                    anchors.top: parent.top
                    anchors.topMargin: Portal.mode === "save" ? 52 : 12
                    spacing: 10
                    GlassButton {
                        visible: Portal.mode !== "open"
                        label: qsTr("New Folder")
                        small: true
                        onClicked: {
                            win.newFolderVisible = true
                            newFolderField.text =
                                qsTr("untitled folder")
                            newFolderField.forceActiveFocus()
                            newFolderField.selectAll()
                        }
                    }
                    // F12: format/filter chooser when the app
                    // offers several; one group is a static label.
                    Rectangle {
                        id: filterButton
                        visible: win.filterGroups.length > 1
                        width: Math.min(220,
                            filterText.implicitWidth + 36)
                        height: 24; radius: Theme.radiusField
                        color: filterArea.containsMouse
                            ? Theme.capsuleHover : Theme.capsule
                        border.width: filterButton.activeFocus
                            && Theme.keyboardNavigation ? 2 : 1
                        border.color: filterButton.activeFocus
                            ? Theme.appAccent : Theme.hairline
                        activeFocusOnTab: visible
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Format: %1").arg(
                            win.filterGroups.length > 0
                                ? win.filterGroups[
                                      Math.min(win.filterIndex,
                                          win.filterGroups.length - 1)
                                      ].label : "")
                        Accessible.onPressAction: win.openFilterMenu()
                        Text {
                            id: filterText
                            anchors.left: parent.left
                            anchors.leftMargin: 10
                            anchors.right: parent.right
                            anchors.rightMargin: 24
                            anchors.verticalCenter: parent.verticalCenter
                            text: win.filterGroups.length > 0
                                ? win.cleanName(win.filterGroups[
                                      Math.min(win.filterIndex,
                                          win.filterGroups.length - 1)
                                      ].label) : ""
                            textFormat: Text.PlainText
                            color: Theme.text
                            font.family: Theme.font
                            font.pixelSize: Theme.callout
                            elide: Text.ElideRight
                        }
                        GlassIcon {
                            anchors.right: parent.right
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            width: 11; height: 11
                            name: "chevron-down"; color: Theme.muted
                        }
                        MouseArea {
                            id: filterArea
                            anchors.fill: parent; hoverEnabled: true
                            onClicked: {
                                Theme.noteMouseFocus()
                                filterButton.forceActiveFocus()
                                win.openFilterMenu()
                            }
                        }
                        Keys.onPressed: event => {
                            if (event.key === Qt.Key_Space) {
                                win.openFilterMenu()
                                event.accepted = true
                            }
                        }
                    }
                    Text {
                        visible: win.filterGroups.length === 1
                        anchors.verticalCenter: parent.verticalCenter
                        text: win.filterGroups.length === 1
                            ? win.cleanName(
                                  win.filterGroups[0].label) : ""
                        textFormat: Text.PlainText
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.subhead
                        elide: Text.ElideRight
                        width: Math.min(implicitWidth, 220)
                    }
                }
                Row {
                    id: buttonRow
                    anchors.right: parent.right
                    anchors.rightMargin: 16
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 12
                    spacing: 10
                    GlassButton {
                        label: qsTr("Cancel")
                        onClicked: Portal.cancel()
                    }
                    GlassButton {
                        // F10: long app label elides inside a
                        // bounded pill, never over the sidebar.
                        width: Math.min(implicitWidth, 220)
                        label: win.confirmingReplace
                            ? qsTr("Replace") : Portal.acceptLabel
                        primary: true
                        enabled: win.acceptEnabled
                        onClicked: win.accept()
                    }
                }
            }
        }

        // Go-to-folder / New Folder sheet (F6), hairline panel,
        // no shadow.
        Rectangle {
            visible: win.goVisible || win.newFolderVisible
            anchors.centerIn: parent
            width: Math.min(440, parent.width - 80)
            height: 132
            radius: Theme.radiusDialog
            color: Theme.windowBody
            border.color: Theme.hairline; border.width: 1
            z: 100
            Column {
                anchors.fill: parent; anchors.margins: 16
                spacing: 12
                Text {
                    text: win.goVisible
                        ? qsTr("Go to Folder")
                        : qsTr("New Folder")
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.fontSize
                    font.weight: Font.DemiBold
                }
                GlassTextField {
                    id: goField
                    visible: win.goVisible
                    width: parent.width
                    placeholder: qsTr("Path")
                    label: qsTr("Go to Folder")
                    onAccepted: win.commitGo()
                }
                GlassTextField {
                    id: newFolderField
                    visible: win.newFolderVisible
                    width: parent.width
                    placeholder: qsTr("Folder name")
                    label: qsTr("New Folder")
                    onAccepted: win.commitNewFolder()
                }
                Row {
                    anchors.right: parent.right
                    spacing: 10
                    GlassButton {
                        label: qsTr("Cancel")
                        onClicked: {
                            win.goVisible = false
                            win.newFolderVisible = false
                        }
                    }
                    GlassButton {
                        label: win.goVisible ? qsTr("Go")
                                             : qsTr("Create")
                        primary: true
                        onClicked: win.goVisible
                            ? win.commitGo()
                            : win.commitNewFolder()
                    }
                }
            }
        }
        GlassContextMenu {
            id: menu
            onTriggered: (index, id) => {
                if (id === "enter" || id === "open"
                        || id === "usename")
                    win.activateCurrent()
                else if (id === "choose")
                    win.accept()
                else if (id === "parent")
                    win.goParent()
                else if (id === "hidden")
                    win.showHidden = !win.showHidden
                else if (id === "cut") nameField.cut()
                else if (id === "copy") nameField.copy()
                else if (id === "paste") nameField.paste()
                else if (id === "selectall") nameField.selectAll()
                else if (id !== "") {
                    // Filter group pick (numeric id).
                    const i = parseInt(id)
                    if (!isNaN(i) && i !== win.filterIndex) {
                        win.filterIndex = i
                        win.selected = []
                        win.anchorIndex = -1
                        list.currentIndex = -1
                    }
                }
            }
            onDismissed: {
                if (Portal.mode === "save")
                    nameField.forceActiveFocus()
                else
                    list.forceActiveFocus()
            }
        }
    }
}
