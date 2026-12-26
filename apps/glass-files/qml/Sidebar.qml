import QtQuick
import GlassUI
import GlassFiles
// Finder sidebar: integrated flush pane (video f-0232:
// flush left/top/bottom, frosted, scrollbar on its right
// edge), quiet section headers, 26px icon+label rows. Real targets
// via QStandardPaths (missing = exact error from the backend).
// Dual pane: rows navigate the ACTIVE pane's model; favourites,
// volumes and Trash are drop targets, tags tag the dropped files.
GlassSidebar {
    id: root
    // Dark sidebar darker than content (Finder dark frame).
    color: Theme.sidebarGlass // only transparent pane (Pratik Dec 20)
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
    // Middle-click / "Open in New Tab" (existing New Tab action
    // in Main; kind: path|tag|saved). No other new options.
    signal openInNewTab(string kind, string value)
    LayoutMirroring.enabled:
        Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    // Roving focus (batch1037 F2/F3): the sidebar is ONE list --
    // one Tab stop, Up/Down/Home/End + type-ahead move, focus
    // scrolls the row into view. _roving is the current stop.
    property var _roving: null
    property string _typeBuffer: ""
    property double _typeStamp: 0
    property string _lastKey: ""
    property double _lastStamp: 0
    property bool _hideFavorites: false
    property bool _hideLocations: false
    property bool _hideTags: false
    property bool _hideSaved: false
    function _rows() {
        const out = []
        function walk(item) {
            for (let i = 0; i < item.children.length; ++i) {
                const c = item.children[i]
                if (c.sidebarRow === true && c.visible && c.height > 0
                        && c._usable !== false)
                    out.push(c)
                walk(c)
            }
        }
        walk(col)
        return out
    }
    function _tabStop(item) {
        const r = root._rows()
        if (r.length === 0) return false
        return r.indexOf(root._roving) >= 0
               ? root._roving === item : r[0] === item
    }
    function _ensureVisible(item) {
        if (!item) return
        const top = col.y + item.mapToItem(col, 0, 0).y
        const bottom = top + item.height
        if (top < sideFlick.contentY)
            sideFlick.contentY = Math.max(0, top - 8)
        else if (bottom > sideFlick.contentY + sideFlick.height)
            sideFlick.contentY = Math.min(
                Math.max(0, sideFlick.contentHeight - sideFlick.height),
                bottom - sideFlick.height + 8)
    }
    function _focusRow(item) {
        if (!item) return
        root._roving = item
        Theme.noteKeyboard()
        item.forceActiveFocus()
        root._ensureVisible(item)
    }
    function _move(from, delta) {
        const r = root._rows()
        const i = r.indexOf(from)
        if (i < 0 || r.length === 0) return
        root._focusRow(r[Math.max(0, Math.min(r.length - 1, i + delta))])
    }
    function _typeAhead(from, text) {
        const now = Date.now()
        root._typeBuffer = now - root._typeStamp > 800
                           ? text : root._typeBuffer + text
        root._typeStamp = now
        const r = root._rows()
        const start = r.indexOf(from)
        for (let k = 1; k <= r.length; ++k) {
            const c = r[(start + k) % r.length]
            if ((c.rowLabel || "").toLowerCase()
                    .startsWith(root._typeBuffer.toLowerCase())) {
                root._focusRow(c); return
            }
        }
    }
    function _rowKeys(event, item) {
        if (event.key === Qt.Key_Up) { root._move(item, -1); return true }
        if (event.key === Qt.Key_Down) { root._move(item, 1); return true }
        if (event.key === Qt.Key_Home) {
            const r = root._rows(); if (r.length) root._focusRow(r[0])
            return true }
        if (event.key === Qt.Key_End) {
            const r = root._rows()
            if (r.length) root._focusRow(r[r.length - 1])
            return true }
        if (event.text.length === 1 && event.text !== " "
                && (event.modifiers & ~Qt.ShiftModifier) === 0) {
            root._typeAhead(item, event.text); return true }
        return false
    }
    // Double-click / held-key repeat guard (F5): the same row
    // action inside 400ms fires once (double-eject included).
    function _once(key) {
        const now = Date.now()
        if (root._lastKey === key && now - root._lastStamp < 400)
            return false
        root._lastKey = key; root._lastStamp = now; return true
    }
    function _openRowMenu(item, x, y, openAction, kind, value,
                          ejectAction) {
        rowMenu.openAction = openAction
        rowMenu.newTabKind = kind; rowMenu.newTabValue = value
        rowMenu.ejectAction = ejectAction || null
        const pt = item.mapToItem(null, x, y)
        rowMenu.openAt(pt.x, pt.y)
    }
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
    component Section: Item {
        id: section
        property string text: ""
        property bool collapsed: false
        signal toggled()
        width: parent ? parent.width : 200
        height: header.implicitHeight
        GlassSidebarSection { id: header; text: section.text
            width: parent.width }
        Text { id: toggle
            anchors.right: parent.right; anchors.rightMargin: 2
            anchors.verticalCenter: parent.verticalCenter
            text: section.collapsed ? qsTr("Show") : qsTr("Hide")
            visible: secArea.containsMouse || toggle.activeFocus
                     || section.collapsed
            color: Theme.muted; font.family: Theme.font
            font.pixelSize: Theme.subhead
            activeFocusOnTab: toggle.visible
            Keys.onSpacePressed: event => {
                if (!event.isAutoRepeat) section.toggled() }
            Keys.onReturnPressed: event => {
                if (!event.isAutoRepeat) section.toggled() }
            Keys.onEnterPressed: event => {
                if (!event.isAutoRepeat) section.toggled() }
            Accessible.role: Accessible.Button
            Accessible.focusable: toggle.visible
            Accessible.name: section.collapsed
                ? qsTr("Show %1").arg(section.text)
                : qsTr("Hide %1").arg(section.text)
            Accessible.onPressAction: section.toggled()
            MouseArea { anchors.fill: parent; anchors.margins: -6
                onClicked: section.toggled() } }
        MouseArea { id: secArea; anchors.fill: parent; z: -1
            hoverEnabled: true; acceptedButtons: Qt.NoButton } }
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
        readonly property bool sidebarRow: true
        readonly property string rowLabel: dropRow.label
        signal clicked()
        activeFocusOnTab: root._tabStop(dropRow) && dropRow._usable
        Keys.onPressed: event => {
            Theme.noteKeyboard()
            if (!dropRow._usable) return
            if (root._rowKeys(event, dropRow)) event.accepted = true }
        Keys.onSpacePressed: event => {
            if (!event.isAutoRepeat
                    && root._once("drop:" + dropRow.label))
                dropRow.activate() }
        Keys.onReturnPressed: event => {
            if (!event.isAutoRepeat
                    && root._once("drop:" + dropRow.label))
                dropRow.activate() }
        Keys.onEnterPressed: event => {
            if (!event.isAutoRepeat
                    && root._once("drop:" + dropRow.label))
                dropRow.activate() }
        onActiveFocusChanged: if (activeFocus) {
            Theme.noteFocusArrival()
            root._roving = dropRow; root._ensureVisible(dropRow) }
        readonly property bool isDropRow: true
        // An empty label (e.g. a standardPath-derived name gone
        // blank) is inert: never tabbable, fireable or spoken
        // (batch349 F3).
        readonly property bool _valid:
            dropRow.label.trim().length > 0
        // Ancestor visible/enabled walk (batch349 F4): closing
        // the sidebar or disabling an ancestor gates focus,
        // activation, drop, ink and AT, releases held focus.
        property bool _live: true
        property bool _ready: false
        readonly property bool _usable: dropRow._valid
                                        && dropRow._live
        width: parent ? parent.width : 200
        height: Theme.sidebarRow
        function _computeLive() {
            var it = dropRow
            while (it) {
                if (!it.visible || !it.enabled) return false
                it = it.parent
            }
            return true
        }
        function _refreshLive() {
            dropRow._live = dropRow._computeLive()
        }
        property var _liveWatched: []
        function _rewireLive() {
            for (var n = 0; n < dropRow._liveWatched.length; n++) {
                dropRow._liveWatched[n].visibleChanged
                    .disconnect(dropRow._refreshLive)
                dropRow._liveWatched[n].enabledChanged
                    .disconnect(dropRow._refreshLive)
            }
            dropRow._liveWatched = []
            var it = dropRow
            while (it) {
                it.visibleChanged.connect(dropRow._refreshLive)
                it.enabledChanged.connect(dropRow._refreshLive)
                dropRow._liveWatched.push(it)
                it = it.parent
            }
            dropRow._refreshLive()
        }
        function _syncTab() {
            if (!dropRow._usable && dropRow.activeFocus)
                dropRow.focus = false
        }
        on_UsableChanged: if (dropRow._ready) dropRow._syncTab()
        onParentChanged: if (dropRow._ready) dropRow._rewireLive()
        Component.onCompleted: {
            dropRow._rewireLive(); dropRow._ready = true
            dropRow._syncTab()
        }
        Component.onDestruction: {
            for (var n = 0; n < dropRow._liveWatched.length; n++) {
                dropRow._liveWatched[n].visibleChanged
                    .disconnect(dropRow._refreshLive)
                dropRow._liveWatched[n].enabledChanged
                    .disconnect(dropRow._refreshLive)
            }
        }
        function activate() {
            if (dropRow._usable) dropRow.clicked()
        }
        // Finder selection grammar (video 03:51): pale pill +
        // blue glyph + blue semibold label. Local row because
        // the shared SidebarItem greys the selected label.
        // Selected hover/press deepens like volume/tag rows;
        // drag-off drops the pressed paint (batch349 F2).
        Rectangle { id: pill; anchors.fill: parent
            radius: Theme.sidebarRowRadius
            readonly property bool _hot: rowArea.containsMouse
            color: !dropRow._usable
                 ? (dropRow.selected ? Theme.disabledCapsule
                                     : "transparent")
                 : dropRow.selected
                 ? (pill._hot ? Theme.sidebarSelectionHover
                              : Theme.sidebarSelection)
                 : (rowArea.pressed && rowArea.containsMouse)
                 ? Theme.sidebarSelection
                 : rowArea.containsMouse ? Theme.hover
                                         : "transparent"
            // Focus ring only for keyboard navigation; no
            // constant black hairline (batch349 F1).
            border.width: dropRow.activeFocus && dropRow._usable
                          && Theme.keyboardNavigation
                          ? Theme.focusRingWidth : 0
            border.color: Theme.focusRing
            Behavior on color {
                ColorAnimation { duration: Theme.sidebarFadeMs } }
            GlassIcon { anchors.left: parent.left
                // Glyph collapses on narrow rows so the label
                // keeps usable width (batch349 F3).
                visible: dropRow.width >= 90
                anchors.leftMargin: Theme.sidebarPad
                anchors.verticalCenter: parent.verticalCenter
                name: dropRow.icon; width: Theme.sidebarGlyph
                height: Theme.sidebarGlyph
                color: !dropRow._usable ? Theme.disabledGlyph
                     : dropRow.selected ? Theme.accentText
                                        : Theme.muted }
            Text { id: labelText; anchors.left: parent.left
                anchors.leftMargin: dropRow.width >= 90
                                    ? Theme.sidebarLabelX
                                    : Theme.sidebarPad
                anchors.right: parent.right; anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                elide: Text.ElideRight; text: dropRow.label
                color: !dropRow._usable ? Theme.disabledText
                     : dropRow.selected ? Theme.accentText : Theme.text
                font.family: Theme.font
                font.pixelSize: Theme.fontSize
                font.weight: dropRow.selected ? Font.DemiBold
                                              : Font.Medium }
            MouseArea { id: rowArea; anchors.fill: parent
                enabled: dropRow._usable
                hoverEnabled: dropRow._usable
                acceptedButtons: Qt.LeftButton | Qt.RightButton
                                 | Qt.MiddleButton
                cursorShape: Qt.ArrowCursor // mac sidebar arrow
                onClicked: mouse => {
                    Theme.noteMouseFocus(); root._roving = dropRow
                    if (!dropRow.activeFocus)
                        dropRow.forceActiveFocus()
                    if (mouse.button === Qt.RightButton)
                        root._openRowMenu(dropRow, mouse.x, mouse.y,
                            () => dropRow.activate(),
                            dropRow.dest.length > 0 ? "path" : "",
                            dropRow.dest, null)
                    else if (mouse.button === Qt.MiddleButton) {
                        if (dropRow.dest.length > 0)
                            root.openInNewTab("path", dropRow.dest)
                    } else if (root._once("drop:" + dropRow.label))
                        dropRow.activate() }
                onDoubleClicked: mouse => { mouse.accepted = true } } }
        // Truncated labels name themselves on hover (F3).
        GlassTooltip { text: dropRow.label
                       shown: rowArea.containsMouse
                              && labelText.truncated }
        Rectangle { anchors.fill: parent
            radius: Theme.sidebarRowRadius
            color: "transparent"
            visible: dropRow.activeFocus && Theme.keyboardNavigation
            border.width: Theme.focusRingWidth
            border.color: Theme.focusRing }
        Rectangle { anchors.fill: parent; radius: Theme.sidebarRowRadius
            color: "transparent"
            visible: rowDrop.containsDrag
            border.width: 2; border.color: Theme.focusRing }
        SpringProgress {
            anchors.left: parent.left; anchors.right: parent.right
            anchors.leftMargin: 8; anchors.rightMargin: 8
            anchors.bottom: parent.bottom; anchors.bottomMargin: 3
            loader: root.springLoader
            surface: rowDrop
            label: dropRow.label }
        // performDrop can return "mixed" (some copy, some
        // move): promise both, never plain Copy (batch349 F5).
        function _dropAction(a) {
            return a === "move" ? Qt.MoveAction
                 : a === "mixed" ? (Qt.CopyAction | Qt.MoveAction)
                                 : Qt.CopyAction
        }
        DropArea { id: rowDrop; anchors.fill: parent
            enabled: dropRow.dest.length > 0 && dropRow._usable
            keys: ["text/uri-list"]
            onExited: if (root.springLoader)
                          root.springLoader.disarm(dropRow.dest,
                                                  dropRow.destModel)
            onEntered: drag => {
                const a = dropRow.handler
                    ? dropRow.handler("probe", drag, dropRow.dest,
                                      dropRow.destModel) : ""
                if (a.length > 0) {
                    drag.accept(dropRow._dropAction(a))
                    if (root.springLoader)
                        root.springLoader.arm(dropRow.dest,
                                              dropRow.destModel,
                                              null, rowDrop)
                } else drag.accepted = false }
            onDropped: drop => {
                if (root.springLoader) root.springLoader.commit()
                const a = dropRow.handler
                    ? dropRow.handler("drop", drop, dropRow.dest,
                                      dropRow.destModel) : ""
                if (a.length > 0)
                    drop.accept(dropRow._dropAction(a))
                else drop.accepted = false } }
        Accessible.role: Accessible.ListItem
        Accessible.name: dropRow._valid ? dropRow.label : ""
        Accessible.description: dropRow.dest
        Accessible.selected: dropRow.selected
        Accessible.focusable: dropRow._usable
        Accessible.onPressAction: dropRow.activate()
    }
    Flickable { id: sideFlick; anchors.fill: parent; clip: true
        contentHeight: col.implicitHeight + 64
        Column { id: col; anchors.left: parent.left; anchors.right: parent.right
            anchors.leftMargin: 10; anchors.rightMargin: 10
            y: 40; spacing: 0
            // Recents sits unheaded at the top (Finder grammar);
            // Favourites stays short so Tags fit at default height.
            DropRow { label: qsTr("Recents"); icon: "recents"
                selected: root.model.specialMode === "recents"
                onClicked: root.model.showRecents() }
            Section { text: qsTr("Favorites"); collapsed: root._hideFavorites
                onToggled: root._hideFavorites = !root._hideFavorites }
            Repeater {
                model: [
                    { kind: "applications", label: qsTr("Applications"), icon: "grid" },
                    { kind: "desktop", label: qsTr("Desktop"), icon: "display" },
                    { kind: "documents", label: qsTr("Documents"), icon: "file" },
                    { kind: "downloads", label: qsTr("Downloads"), icon: "download" } ]
                delegate: DropRow { required property var modelData
                    visible: !root._hideFavorites
                    label: modelData.label; icon: modelData.icon
                    dest: root.model.standardPath(modelData.kind)
                    destModel: root.model; handler: root.dropHandler
                    selected: root.model.tagFilter.length === 0
                              && root.model.specialMode.length === 0
                              && root.model.path === dest
                    onClicked: root.model.navigateStandard(modelData.kind) } }
            Section { text: qsTr("Locations"); collapsed: root._hideLocations
                onToggled: root._hideLocations = !root._hideLocations }
            DropRow { visible: !root._hideLocations
                label: { const p = root.model.standardPath("home")
                                const b = p.split("/").filter(
                                    function(x) { return x.length > 0 }).pop()
                                return b && b !== "root" ? b : qsTr("Home") }
                icon: "home"
                dest: root.model.standardPath("home")
                destModel: root.model; handler: root.dropHandler
                selected: root.model.tagFilter.length === 0
                          && root.model.specialMode.length === 0
                          && root.model.path === dest
                onClicked: root.model.navigateStandard("home") }
            DropRow { id: computerRow; visible: !root._hideLocations
                label: qsTr("Computer"); icon: "disk"
                dest: "/"; destModel: root.model; handler: root.dropHandler
                selected: root.model.tagFilter.length === 0
                          && root.model.specialMode.length === 0
                          && root.model.path === "/"
                onClicked: root.model.navigateStandard("computer") }
            Repeater { model: (root.model.path, root.model.volumes())
                delegate: Rectangle { id: volItem
                    required property var modelData
                    // Backend volumes() is already Finder-shaped:
                    // internal disk + real removable only, human
                    // names. "/" is the Computer row above.
                    readonly property bool pseudo:
                        modelData.mount === "/"
                    readonly property string humanName: {
                        const n = modelData.name || ""
                        if (n.length > 0 && !n.startsWith("/")) return n
                        const base = modelData.mount.split("/")
                            .filter(s => s.length > 0).pop() || ""
                        return base.length > 0
                            ? base.charAt(0).toUpperCase() + base.slice(1)
                            : qsTr("Volume") }
                    readonly property bool removable:
                        modelData.ejectable === true
                    readonly property bool sidebarRow: true
                    readonly property string rowLabel: volItem.humanName
                    // Same guard as Favorites/Home/Trash (F4): a
                    // tag/Recents/saved view never double-selects.
                    readonly property bool selected:
                        root.model.tagFilter.length === 0
                        && root.model.specialMode.length === 0
                        && root.model.path === volItem.modelData.mount
                    property bool ejecting: false
                    function eject() {
                        if (volItem.ejecting
                                || !root._once("eject:"
                                    + volItem.modelData.device)) return
                        volItem.ejecting = true
                        // Let the busy state paint before the
                        // blocking unmount; hand focus to the
                        // Computer row when this row vanishes (F6).
                        Qt.callLater(() => {
                            const ok = root.model.ejectVolume(
                                volItem.modelData.device)
                            volItem.ejecting = false
                            if (ok) root._focusRow(computerRow)
                            else ejectBtn.forceActiveFocus()
                        })
                    }
                    visible: !pseudo && !root._hideLocations
                    width: parent ? parent.width : 200
                    height: pseudo ? 0 : Theme.sidebarRow
                    radius: Theme.sidebarRowRadius
                    // Pseudo "/" row is the Computer row above:
                    // never a Tab/AT stop (F1).
                    activeFocusOnTab: !volItem.pseudo
                                      && root._tabStop(volItem)
                    Keys.onPressed: event => {
                        if (root._rowKeys(event, volItem))
                            event.accepted = true }
                    Keys.onSpacePressed: event => {
                        if (!volItem.pseudo && !event.isAutoRepeat
                                && root._once("vol:"
                                    + volItem.modelData.mount))
                            root.model.navigate(
                                volItem.modelData.mount) }
                    Keys.onReturnPressed: event => {
                        if (!volItem.pseudo && !event.isAutoRepeat
                                && root._once("vol:"
                                    + volItem.modelData.mount))
                            root.model.navigate(
                                volItem.modelData.mount) }
                    Keys.onEnterPressed: event => {
                        if (!volItem.pseudo && !event.isAutoRepeat
                                && root._once("vol:"
                                    + volItem.modelData.mount))
                            root.model.navigate(
                                volItem.modelData.mount) }
                    onActiveFocusChanged: if (activeFocus) {
                        root._roving = volItem
                        root._ensureVisible(volItem) }
                    color: volItem.selected
                           ? (volArea.containsMouse || volArea.pressed
                              ? Theme.sidebarSelectionHover
                              : Theme.sidebarSelection)
                           : volArea.pressed ? Theme.sidebarSelection
                           : (volArea.containsMouse ? Theme.hover
                                                    : "transparent")
                    border.width: volDrop.containsDrag
                                  || (volItem.activeFocus
                                      && Theme.keyboardNavigation)
                                  ? Theme.focusRingWidth : 0
                    border.color: Theme.focusRing // focus + drop ring
                    Behavior on color { ColorAnimation { duration: Theme.sidebarFadeMs } }
                    GlassIcon { anchors.left: parent.left; anchors.leftMargin: Theme.sidebarPad
                        anchors.verticalCenter: parent.verticalCenter
                        name: "disk"; width: Theme.sidebarGlyph
                        height: Theme.sidebarGlyph
                        color: volItem.selected
                               ? Theme.accentText : Theme.muted }
                    Text { id: volLabel
                        anchors.left: parent.left; anchors.leftMargin: Theme.sidebarLabelX
                        anchors.right: freeText.visible ? freeText.left
                                       : (ejectBtn.visible ? ejectBtn.left
                                                           : parent.right)
                        anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: volItem.humanName
                        color: volItem.selected
                               ? Theme.accentText : Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        font.weight: volItem.selected
                                     ? Font.DemiBold : Font.Medium }
                    Text { id: freeText
                        visible: volArea.containsMouse
                                 || volItem.activeFocus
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
                        // Focus = shared focusRing (F9), glyph
                        // accentText (raw accent can vanish on
                        // the light/Clear sidebar).
                        activeFocusOnTab: ejectBtn.visible
                                          && !volItem.ejecting
                        opacity: volItem.ejecting ? 0.4 : 1
                        Keys.onSpacePressed: event => {
                            if (!event.isAutoRepeat) volItem.eject() }
                        Keys.onReturnPressed: event => {
                            if (!event.isAutoRepeat) volItem.eject() }
                        Keys.onEnterPressed: event => {
                            if (!event.isAutoRepeat) volItem.eject() }
                        color: ejectBtn.activeFocus ? Theme.accentText
                             : ejectArea.containsMouse
                               ? Theme.text : Theme.muted
                        Rectangle { anchors.fill: parent
                            anchors.margins: -3; radius: 4
                            color: "transparent"
                            visible: ejectBtn.activeFocus
                                     && Theme.keyboardNavigation
                            border.width: Theme.focusRingWidth
                            border.color: Theme.focusRing }
                        MouseArea { id: ejectArea; anchors.fill: parent
                            anchors.margins: -7; hoverEnabled: true
                            onClicked: volItem.eject()
                            onDoubleClicked: mouse => {
                                mouse.accepted = true } }
                        Accessible.role: Accessible.Button
                        Accessible.focusable: ejectBtn.visible
                                              && !volItem.ejecting
                        Accessible.name: volItem.ejecting
                            ? qsTr("Ejecting %1…").arg(volItem.humanName)
                            : qsTr("Eject %1").arg(volItem.humanName)
                        Accessible.onPressAction: volItem.eject() }
                    MouseArea { id: volArea; anchors.fill: parent; z: -1
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                                         | Qt.MiddleButton
                        onClicked: mouse => {
                            Theme.noteMouseFocus()
                            root._roving = volItem
                            volItem.forceActiveFocus()
                            if (mouse.button === Qt.RightButton)
                                root._openRowMenu(volItem, mouse.x,
                                    mouse.y,
                                    () => root.model.navigate(
                                        volItem.modelData.mount),
                                    "path", volItem.modelData.mount,
                                    volItem.removable
                                        ? () => volItem.eject() : null)
                            else if (mouse.button === Qt.MiddleButton)
                                root.openInNewTab("path",
                                    volItem.modelData.mount)
                            else if (root._once("vol:"
                                         + volItem.modelData.mount))
                                root.model.navigate(
                                    volItem.modelData.mount) }
                        onDoubleClicked: mouse => {
                            mouse.accepted = true } }
                    GlassTooltip { text: volItem.humanName
                        shown: volArea.containsMouse
                               && volLabel.truncated }
                    SpringProgress {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: 8; anchors.rightMargin: 8
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 3
                        loader: root.springLoader
                        surface: volDrop
                        label: volItem.humanName }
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
                                        root.model, null, volDrop)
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
                    Accessible.focusable: !volItem.pseudo
                    Accessible.name: volItem.humanName
                    // Free space + mount + ejectable spoken, not
                    // hover-only (F6/F7 same-named volumes).
                    Accessible.description: qsTr("%1, %2 free%3")
                        .arg(volItem.modelData.mount)
                        .arg(volItem.modelData.avail)
                        .arg(volItem.removable
                             ? qsTr(", ejectable") : "")
                    Accessible.selected: volItem.selected
                    Accessible.onPressAction: {
                        if (!volItem.pseudo)
                            root.model.navigate(
                                volItem.modelData.mount) } } }
            DropRow { label: qsTr("Trash"); icon: "trash"
                dest: root.model.standardPath("trash")
                destModel: root.model; handler: root.dropHandler
                selected: root.model.tagFilter.length === 0
                          && root.model.specialMode.length === 0
                          && root.model.path === dest
                onClicked: root.model.navigateStandard("trash") }
            Section { text: qsTr("Tags"); collapsed: root._hideTags
                onToggled: root._hideTags = !root._hideTags }
            Repeater { model: {
                    const colours = ["Red", "Orange", "Yellow", "Green",
                                     "Blue", "Purple", "Gray"]
                    const out = colours.slice()
                    // Case-fold dedupe (F7): "red" never duplicates
                    // the built-in "Red" row.
                    const seen = colours.map(c => c.toLowerCase())
                    for (const t of root.model.allTags)
                        if (seen.indexOf(t.toLowerCase()) < 0) {
                            seen.push(t.toLowerCase()); out.push(t) }
                    return out }
                delegate: Rectangle { id: tagItem
                    required property string modelData
                    LayoutMirroring.enabled:
                        Qt.application.layoutDirection === Qt.RightToLeft
                    Accessible.role: Accessible.ListItem
                    Accessible.name: qsTr("%1 tag").arg(tagItem.modelData)
                    Accessible.selected: root.model.tagFilter
                                         === tagItem.modelData
                    Accessible.onPressAction:
                        root.model.showTag(tagItem.modelData)
                    readonly property bool sidebarRow: true
                    readonly property string rowLabel: tagItem.modelData
                    visible: !root._hideTags
                    width: parent ? parent.width : 200
                    height: Theme.sidebarRow
                    radius: Theme.sidebarRowRadius
                    activeFocusOnTab: root._tabStop(tagItem)
                    Keys.onPressed: event => {
                        if (root._rowKeys(event, tagItem))
                            event.accepted = true }
                    Keys.onSpacePressed: event => {
                        if (!event.isAutoRepeat
                                && root._once("tag:" + tagItem.modelData))
                            root.model.showTag(tagItem.modelData) }
                    Keys.onReturnPressed: event => {
                        if (!event.isAutoRepeat
                                && root._once("tag:" + tagItem.modelData))
                            root.model.showTag(tagItem.modelData) }
                    Keys.onEnterPressed: event => {
                        if (!event.isAutoRepeat
                                && root._once("tag:" + tagItem.modelData))
                            root.model.showTag(tagItem.modelData) }
                    onActiveFocusChanged: if (activeFocus) {
                        root._roving = tagItem
                        root._ensureVisible(tagItem) }
                    color: root.model.tagFilter === tagItem.modelData
                           ? (tagArea.containsMouse || tagArea.pressed
                              ? Theme.sidebarSelectionHover
                              : Theme.sidebarSelection)
                           : tagArea.pressed ? Theme.sidebarSelection
                           : (tagArea.containsMouse ? Theme.hover
                                                    : "transparent")
                    border.width: tagDrop.containsDrag
                                  || (tagItem.activeFocus
                                      && Theme.keyboardNavigation)
                                  ? Theme.focusRingWidth : 0
                    border.color: Theme.focusRing // focus + drop ring
                    Behavior on color { ColorAnimation {
                        duration: Theme.sidebarFadeMs } }
                    TagDots { anchors.left: parent.left
                        // centred in the 16px glyph column
                        anchors.leftMargin: Theme.sidebarPad + 4
                        anchors.verticalCenter: parent.verticalCenter
                        tooltipEnabled: false
                        selected: root.model.tagFilter
                                  === tagItem.modelData
                        tags: [tagItem.modelData] }
                    Text { id: tagLabel
                        anchors.left: parent.left; anchors.leftMargin: Theme.sidebarLabelX
                        anchors.right: parent.right; anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: tagItem.modelData
                        color: root.model.tagFilter === tagItem.modelData
                               ? Theme.accentText : Theme.text
                        font.family: Theme.font; font.pixelSize: Theme.fontSize
                        font.weight: root.model.tagFilter === tagItem.modelData
                                     ? Font.DemiBold : Font.Medium }
                    MouseArea { id: tagArea; anchors.fill: parent; hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                                         | Qt.MiddleButton
                        onClicked: mouse => {
                            Theme.noteMouseFocus()
                            root._roving = tagItem
                            tagItem.forceActiveFocus()
                            if (mouse.button === Qt.RightButton)
                                root._openRowMenu(tagItem, mouse.x,
                                    mouse.y,
                                    () => root.model.showTag(
                                        tagItem.modelData),
                                    "tag", tagItem.modelData, null)
                            else if (mouse.button === Qt.MiddleButton)
                                root.openInNewTab("tag",
                                                  tagItem.modelData)
                            else if (root._once("tag:"
                                         + tagItem.modelData))
                                root.model.showTag(tagItem.modelData) }
                        onDoubleClicked: mouse => {
                            mouse.accepted = true } }
                    GlassTooltip { text: tagItem.modelData
                        shown: tagArea.containsMouse
                               && tagLabel.truncated }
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
                    Accessible.focusable: true
                    Accessible.name: tagItem.modelData
                    Accessible.description: qsTr("Tag")
                    Accessible.selected:
                        root.model.tagFilter === tagItem.modelData
                    Accessible.onPressAction:
                        root.model.showTag(tagItem.modelData) } }
            DropRow { visible: !root._hideTags
                label: qsTr("All Tags…"); icon: "tag"
                selected: root.model.specialMode === "alltags"
                onClicked: root.model.showAllTags() }
            Text { visible: root.model.tagScanRunning
                          && !root._hideTags
                Accessible.role: Accessible.StaticText
                Accessible.name: text
                text: qsTr("Searching for tagged items…")
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.subhead
                wrapMode: Text.WordWrap; width: parent.width - 8
                leftPadding: 10; topPadding: 2; lineHeight: 1.3 }
            Section { visible: root.model.savedSearches.length > 0
                      text: qsTr("Saved Searches")
                      collapsed: root._hideSaved
                      onToggled: root._hideSaved = !root._hideSaved }
            Repeater { model: root.model.savedSearches
                delegate: Rectangle { id: savedItem
                    required property var modelData
                    required property int index
                    readonly property bool sidebarRow: true
                    readonly property string rowLabel:
                        savedItem.modelData.name
                    // Backend names are unique case-insensitively;
                    // match that here so case drift never splits
                    // identity (F7). Menu acts by index+name check.
                    readonly property bool isActive:
                        root.model.specialMode === "saved"
                        && root.model.activeSavedSearch.toLowerCase()
                           === savedItem.modelData.name.toLowerCase()
                    visible: !root._hideSaved
                    width: parent ? parent.width : 200
                    height: Theme.sidebarRow
                    radius: Theme.sidebarRowRadius
                    activeFocusOnTab: root._tabStop(savedItem)
                    Keys.onPressed: event => {
                        if (root._rowKeys(event, savedItem))
                            event.accepted = true }
                    Keys.onSpacePressed: event => {
                        if (!event.isAutoRepeat
                                && root._once("saved:"
                                    + savedItem.modelData.name))
                            root.model.showSavedSearch(
                                savedItem.modelData.name) }
                    Keys.onReturnPressed: event => {
                        if (!event.isAutoRepeat
                                && root._once("saved:"
                                    + savedItem.modelData.name))
                            root.model.showSavedSearch(
                                savedItem.modelData.name) }
                    Keys.onEnterPressed: event => {
                        if (!event.isAutoRepeat
                                && root._once("saved:"
                                    + savedItem.modelData.name))
                            root.model.showSavedSearch(
                                savedItem.modelData.name) }
                    onActiveFocusChanged: if (activeFocus) {
                        root._roving = savedItem
                        root._ensureVisible(savedItem) }
                    border.color: Theme.focusRing
                    border.width: savedItem.activeFocus
                                  && Theme.keyboardNavigation
                                  ? Theme.focusRingWidth : 0
                    color: savedItem.isActive
                           ? (savedArea.containsMouse || savedArea.pressed
                              ? Theme.sidebarSelectionHover
                              : Theme.sidebarSelection)
                           : savedArea.pressed ? Theme.sidebarSelection
                           : (savedArea.containsMouse ? Theme.hover
                                                      : "transparent")
                    Behavior on color { ColorAnimation {
                        duration: Theme.sidebarFadeMs } }
                    GlassIcon { anchors.left: parent.left
                        anchors.leftMargin: Theme.sidebarPad
                        anchors.verticalCenter: parent.verticalCenter
                        name: "search"; width: Theme.sidebarGlyph
                        height: Theme.sidebarGlyph
                        color: savedItem.isActive ? Theme.accentText
                                                  : Theme.muted }
                    Text { id: savedLabel
                        anchors.left: parent.left; anchors.leftMargin: Theme.sidebarLabelX
                        anchors.right: parent.right; anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        elide: Text.ElideRight
                        text: savedItem.modelData.name
                        color: savedItem.isActive ? Theme.accentText
                                                  : Theme.text
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        font.weight: savedItem.isActive
                                     ? Font.DemiBold : Font.Medium }
                    MouseArea { id: savedArea; anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                                         | Qt.MiddleButton
                        onClicked: mouse => {
                            Theme.noteMouseFocus()
                            root._roving = savedItem
                            savedItem.forceActiveFocus()
                            if (mouse.button === Qt.RightButton) {
                                savedMenu.pendingName =
                                    savedItem.modelData.name
                                savedMenu.pendingIndex = savedItem.index
                                const pt = savedItem.mapToItem(
                                    null, mouse.x, mouse.y)
                                savedMenu.openAt(pt.x, pt.y)
                            } else if (mouse.button
                                       === Qt.MiddleButton) {
                                root.openInNewTab("saved",
                                    savedItem.modelData.name)
                            } else if (root._once("saved:"
                                         + savedItem.modelData.name)) {
                                root.model.showSavedSearch(
                                    savedItem.modelData.name)
                            } }
                        onDoubleClicked: mouse => {
                            mouse.accepted = true } }
                    GlassTooltip { text: savedItem.modelData.name
                        shown: savedArea.containsMouse
                               && savedLabel.truncated }
                    Accessible.role: Accessible.ListItem
                    Accessible.focusable: true
                    Accessible.name: savedItem.modelData.name
                    Accessible.description: savedItem.modelData.summary
                    Accessible.selected: savedItem.isActive
                    Accessible.onPressAction: root.model.showSavedSearch(
                                                  savedItem.modelData.name)
                    } }
        }
    }
    // Finder-style overlay scrollbar: thick pill thumb at the
    // sidebar's right edge, always visible on overflow (video
    // f-0232), draggable via the shared bar.
    GlassScrollBar { target: sideFlick; mode: "always"
        anchors.right: parent.right; anchors.rightMargin: 2
        anchors.top: parent.top; anchors.topMargin: 44
        anchors.bottom: parent.bottom; anchors.bottomMargin: 6 }
    GlassContextMenu { id: rowMenu
        property var openAction: null
        property string newTabKind: ""
        property string newTabValue: ""
        property var ejectAction: null
        model: {
            const m = [{ label: qsTr("Open"), id: "open" }]
            if (rowMenu.newTabKind.length > 0)
                m.push({ label: qsTr("Open in New Tab"), id: "newtab" })
            if (rowMenu.ejectAction) {
                m.push({ separator: true })
                m.push({ label: qsTr("Eject"), id: "eject" }) }
            return m }
        onTriggered: (index, id) => {
            if (id === "open" && rowMenu.openAction)
                rowMenu.openAction()
            else if (id === "newtab")
                root.openInNewTab(rowMenu.newTabKind,
                                  rowMenu.newTabValue)
            else if (id === "eject" && rowMenu.ejectAction)
                rowMenu.ejectAction() } }
    GlassContextMenu { id: savedMenu
        property string pendingName: ""
        property int pendingIndex: -1
        model: [
            { label: qsTr("Open"), id: "open" },
            { label: qsTr("Open in New Tab"), id: "newtab" },
            { separator: true },
            { label: qsTr("Edit Saved Search…"), id: "edit" },
            { separator: true },
            { label: qsTr("Delete Saved Search…"), id: "delete",
              danger: true } ]
        onTriggered: (index, id) => {
            // Act only if the row at pendingIndex is still the
            // search that was right-clicked (F7 stale-menu guard).
            const list = root.model.savedSearches
            if (savedMenu.pendingIndex < 0
                    || savedMenu.pendingIndex >= list.length
                    || list[savedMenu.pendingIndex].name
                       !== savedMenu.pendingName) return
            if (id === "open")
                root.model.showSavedSearch(savedMenu.pendingName)
            else if (id === "newtab")
                root.openInNewTab("saved", savedMenu.pendingName)
            else if (id === "edit")
                root.editSavedSearch(savedMenu.pendingName)
            else if (id === "delete")
                root.deleteSavedSearch(savedMenu.pendingName) } }
}
