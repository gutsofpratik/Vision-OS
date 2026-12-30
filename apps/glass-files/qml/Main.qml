import QtQuick
import QtQuick.Window
import GlassUI
import GlassFiles
// Finder-like Files: unified toolbar (back/forward, title, view
// switcher, sort, search), translucent sidebar, list/icons/columns/
// gallery, breadcrumb path bar + status, inspector, context menus,
// archives browsed as read-only folders (double-click walks in),
// Quick Look, rename/new-folder sheets. Dual pane (toolbar toggle /
// Ctrl+backslash): a second FilePane with its own FilesPane model, path and
// selection; F6 or a click switches the keyboard pane (batch962:
// Tab is focus traversal again, Testing batch958 F1), and the
// toolbar/sidebar/path bar/inspector always act on that pane.
// Drag-and-drop: DragHandler sources in every view, DropAreas on
// pane backgrounds, folders, sidebar rows and breadcrumbs; internal
// and external text/uri-list, Option-drag copies, same-volume moves,
// other-volume copies. Tabs (Finder grammar; pattern cross-checked
// against gelenmedya/rustyfiles tabs + rask TabStrip, both MIT --
// concept port, no code copied): Ctrl+T new tab in the same place,
// Ctrl+W close, Ctrl+Tab/Ctrl+Shift+Tab cycle, tab bar only with
// 2+ tabs as on macOS; each tab remembers folder/Recents/tag/saved
// search, filter and view mode. Spring-loaded folders: resting an accepted
// drag over a folder/sidebar row/breadcrumb opens it after a delay
// (SpringLoader), drag-leave or Escape cancels, Space opens at
// once. macOS-first, no ribbon.
GlassWindow {
    id: win
    // batch962 F10 RTL: mirror the whole surface (sidebar, toolbar,
    // tabs, breadcrumbs, columns) in RTL locales.
    LayoutMirroring.enabled:
        Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    // Track the ANIMATED sidebar width: the bool snap moved
    // the body cut-out instantly while the pane slid, painting
    // opaque body under / clear wallpaper beside the sidebar
    // for the whole animation (Dec 26 strip).
    sidebarPaneWidth: sidebar.width
    // True when no control holds keyboard focus (root item / no
    // Accessible role), so bare-key shortcuts may fire; a focused
    // button/field/segmented owns Space/Return/arrows instead
    // (Shortcut otherwise wins over the focused item's Keys).
    function focusIsBare() { const r = win.roleOf(win.activeFocusItem)
        // File cells/rows are selection surfaces with no Keys of
        // their own (batch697 F6 tab stops): bare keys still act
        // on the selection while one holds focus.
        return r === Accessible.NoRole || r === Accessible.ListItem
               || r === Accessible.List }
    function roleOf(item: Item): int {
        // qmllint disable plugin
        return item ? item.Accessible.role : Accessible.NoRole
        // qmllint enable plugin
    }
    // Tabbing used to walk focus past the fold of the sidebar,
    // inspector and breadcrumb scrollers (focused row clipped,
    // ring invisible). Reveal it in its scroller; instant, so
    // no spatial travel to gate under Reduce Motion. Items
    // taller/wider than the viewport are left while any of
    // them shows.
    onActiveFocusItemChanged: {
        var item = win.activeFocusItem
        if (!item) return
        // Innermost scroller ancestor (sidebar, inspector,
        // breadcrumbs, column preview, sheet lists): the old
        // fixed list missed the preview column's field/buttons.
        for (var n = item.parent; n; n = n.parent) {
            if (n.contentY === undefined
                    || n.contentHeight === undefined
                    || n.contentItem === undefined) continue
            var pos = item.mapToItem(n.contentItem, 0, 0)
            if (n.contentHeight > n.height
                    && item.height < n.height) {
                if (pos.y < n.contentY)
                    n.contentY = Math.max(0, pos.y - 8)
                else if (pos.y + item.height
                         > n.contentY + n.height)
                    n.contentY = Math.min(
                        n.contentHeight - n.height,
                        pos.y + item.height - n.height + 8)
            }
            if (n.contentWidth > n.width
                    && item.width < n.width) {
                if (pos.x < n.contentX)
                    n.contentX = Math.max(0, pos.x - 8)
                else if (pos.x + item.width
                         > n.contentX + n.width)
                    n.contentX = Math.min(
                        n.contentWidth - n.width,
                        pos.x + item.width - n.width + 8)
            }
            return
        }
    }
    // Protected root/system folder in the selection: the
    // menu bar fades Move to Trash/Cut with the reason
    // (menu-bar grammar); the context menu removes them.
    readonly property bool selectionProtected:
        (win.selected, win.hasSelection
         && win.activeModel.pathsProtected(win.selectedPaths()))
    width: 1120; height: 680; minimumWidth: 720; minimumHeight: 440 // video f-0934 narrow state must be reachable
    visible: true; title: qsTr("Files")
    // Finder grammar in the menu bar: Vision, bold Files, then
    // File Edit View Go Window Help (focusedapp.cpp genericMenus
    // carries the same profile for the pre-publish path). Files
    // had no appId/appName/appMenus, so it published the generic
    // defaults -- no View/Go at all, and bare actions the shell
    // dropped. Every item below runs a real Files action via
    // onMenuAction; selection/archive-gated items disable with
    // the reason on the right, mac-style.
    appId: "org.glassos.files"; appName: qsTr("Files")
    // batch702 F3: columns selection counts (was selectedRows
    // only, so Space/Ctrl+D/menus were dead in column view).
    readonly property bool hasSelection: win.activePaneItem.hasSelection
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("New Folder…"), action: "app:new-folder",
              enabled: !win.activeModel.inArchive,
              detail: win.activeModel.inArchive
                      ? qsTr("Archives are read-only") : "Ctrl+Shift+N" },
            { label: qsTr("New Tab"), action: "app:new-tab",
              detail: "Ctrl+T" },
            { sep: true },
            { label: qsTr("Open"), action: "app:open",
              enabled: win.hasSelection,
              detail: win.hasSelection ? "" : qsTr("Select an item") },
            { label: qsTr("Get Info"), action: "app:info",
              enabled: win.hasSelection, detail: "Ctrl+I" },
            { label: qsTr("Duplicate"), action: "app:duplicate",
              enabled: win.hasSelection
                       && !win.activeModel.inArchive,
              detail: win.activeModel.inArchive
                      ? qsTr("Archives are read-only") : "Ctrl+D" },
            { sep: true },
            { label: qsTr("Move to Trash"), action: "app:trash",
              enabled: win.hasSelection
                       && !win.activeModel.inArchive
                       && !win.selectionProtected,
              detail: win.activeModel.inArchive
                      ? qsTr("Archives are read-only")
                      : win.selectionProtected
                        ? qsTr("System folder") : "" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close",
              detail: "Ctrl+W" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Cut"), action: "app:cut",
              enabled: win.hasSelection
                       && !win.activeModel.inArchive
                       && !win.selectionProtected,
              detail: win.activeModel.inArchive
                      ? qsTr("Archives are read-only")
                      : win.selectionProtected
                        ? qsTr("System folder") : "Ctrl+X" },
            { label: qsTr("Copy"), action: "app:copy",
              enabled: win.hasSelection, detail: "Ctrl+C" },
            { label: qsTr("Paste"), action: "app:paste",
              enabled: win.activeModel.clipboardHasFiles
                       && !win.activeModel.inArchive,
              detail: win.activeModel.inArchive
                      ? qsTr("Archives are read-only")
                      : win.activeModel.clipboardHasFiles
                        ? "Ctrl+V" : qsTr("Copy a file first") },
            { sep: true },
            { label: qsTr("Select All"), action: "app:select-all",
              detail: "Ctrl+A" } ] },
        { title: qsTr("View"), items: [
            { label: qsTr("as Icons"), action: "app:view-icons",
              checked: win.activeModel.viewMode === "icons",
              detail: "Ctrl+1" },
            { label: qsTr("as List"), action: "app:view-list",
              checked: win.activeModel.viewMode === "list",
              detail: "Ctrl+2" },
            { label: qsTr("as Columns"), action: "app:view-columns",
              checked: win.activeModel.viewMode === "columns",
              detail: "Ctrl+3" },
            { label: qsTr("as Gallery"), action: "app:view-gallery",
              checked: win.activeModel.viewMode === "gallery",
              detail: "Ctrl+4" },
            { sep: true },
            { label: qsTr("Show Hidden Files"), action: "app:hidden",
              checked: win.activeModel.showHidden },
            { label: qsTr("Show Inspector"), action: "app:inspector",
              checked: win.inspectorOn },
            { label: qsTr("Show Second Pane"), action: "app:dual-pane",
              checked: win.dualPane } ] },
        { title: qsTr("Go"), items: [
            { label: qsTr("Back"), action: "app:go-back",
              enabled: win.activeModel.canGoBack,
              detail: win.activeModel.canGoBack
                      ? "Ctrl+[" : qsTr("Nowhere to go back to") },
            { label: qsTr("Forward"), action: "app:go-forward",
              enabled: win.activeModel.canGoForward,
              detail: win.activeModel.canGoForward
                      ? "Ctrl+]" : qsTr("Nowhere to go forward to") },
            { sep: true },
            { label: qsTr("Home"), action: "app:go-home" },
            { label: qsTr("Desktop"), action: "app:go-desktop" },
            { label: qsTr("Documents"), action: "app:go-documents" },
            { label: qsTr("Downloads"), action: "app:go-downloads" },
            { label: qsTr("Applications"),
              action: "app:go-applications" },
            { label: qsTr("Computer"), action: "app:go-computer" },
            { sep: true },
            { label: qsTr("Go to Folder…"), action: "app:go-to-folder",
              detail: "Ctrl+Shift+G" },
            { label: qsTr("Trash"), action: "app:go-trash" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Files"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        // Standard verbs (close/minimise/zoom/fullscreen/about/
        // hide/settings) are GlassWindow's; cut/copy/paste/
        // select-all reach here only when no text field took
        // them first, so they act on the file selection.
        if (actionId === "new-folder") newFolderSheet.open()
        else if (actionId === "new-tab") win.newTab()
        else if (actionId === "open") win.fileAction("open")
        else if (actionId === "info") win.fileAction("info")
        else if (actionId === "duplicate") win.fileAction("duplicate")
        else if (actionId === "trash") win.fileAction("trash")
        else if (actionId === "cut") win.fileAction("cut")
        else if (actionId === "copy") win.fileAction("copy")
        else if (actionId === "paste") {
            win.activeModel.pasteHere(); win.refreshOtherPane() }
        else if (actionId === "select-all") win.selectAll()
        else if (actionId === "view-icons")
            win.activeModel.viewMode = "icons"
        else if (actionId === "view-list")
            win.activeModel.viewMode = "list"
        else if (actionId === "view-columns") {
            win.activeModel.clearTag()
            win.activeModel.viewMode = "columns" }
        else if (actionId === "view-gallery")
            win.activeModel.viewMode = "gallery"
        else if (actionId === "hidden")
            win.activeModel.showHidden = !win.activeModel.showHidden
        else if (actionId === "inspector")
            win.inspectorOn = !win.inspectorOn
        else if (actionId === "dual-pane") win.toggleDualPane()
        else if (actionId === "go-back") win.activeModel.goBack()
        else if (actionId === "go-forward")
            win.activeModel.goForward()
        else if (actionId === "go-to-folder") goToSheet.open()
        else if (actionId.indexOf("go-") === 0)
            win.activeModel.navigateStandard(actionId.substring(3))
    }
    color: "transparent" // Liquid Glass body from GlassWindow
    property bool sidebarOpen: true
    property bool dualPane: Files.dualPane
    // Bare-key shortcuts (Space/Return/Delete/arrows…) are live only
    // when no control holds keyboard focus and no sheet, dialog or
    // Quick Look is up; otherwise the key belongs to that surface.
    // batch962 F2: one sheet/dialog gate + text-editing gate for
    // every Ctrl shortcut (they used to fire inside Rename/Search).
    readonly property bool sheetOpen:
        quickLook.visible || newFolderSheet.visible
        || renameSheet.visible || goToSheet.visible
        || batchSheet.visible || compressSheet.visible
        || archiveSheet.visible || checksumSheet.visible
        || installSheet.visible
        || openWithSheet.visible || savedSearchSheet.visible
        || emptyTrashAlert.shown || deleteSavedAlert.shown
    readonly property bool textEditing: searchField.inputFocus
        || win.roleOf(win.activeFocusItem) === Accessible.EditableText
    readonly property bool ctrlKeysLive:
        !win.textEditing && !win.sheetOpen
    readonly property bool bareKeysLive:
        !win.textEditing && !win.sheetOpen && win.focusIsBare()
    // Batch742 F1: a modal sheet/alert (or any EditableText
    // focus) owns Ctrl+A/C/X/V/Z/... -- window Shortcuts win
    // over the focused item, so ungated they acted on the
    // files behind the sheet instead of the text in it.
    // (sheetOpen itself is the batch962 union above, which
    // also covers quickLook; one definition only.)
    readonly property bool editingText:
        win.roleOf(win.activeFocusItem) === Accessible.EditableText
    readonly property bool fileKeysLive:
        !win.sheetOpen && !quickLook.visible && !win.editingText
    // Batch742 F8: shared Edit menu for SheetFields (removal-
    // based rows, never faded -- inapplicable rows are absent).
    function openSheetEditMenu(field, x, y) {
        const rows = []
        if (field.hasSelection) {
            rows.push({ label: qsTr("Cut"), id: "cut",
                        shortcut: "Ctrl+X" })
            rows.push({ label: qsTr("Copy"), id: "copy",
                        shortcut: "Ctrl+C" })
        }
        if (field.canPaste) {
            if (rows.length > 0) rows.push({ separator: true })
            rows.push({ label: qsTr("Paste"), id: "paste",
                        shortcut: "Ctrl+V" })
        }
        if (field.text.length > 0 && !field.allSelected) {
            if (rows.length > 0) rows.push({ separator: true })
            rows.push({ label: qsTr("Select All"),
                        id: "select-all", shortcut: "Ctrl+A" })
        }
        if (rows.length === 0) return
        sheetEditMenu.targetField = field
        sheetEditMenu.model = rows
        sheetEditMenu.openAt(x, y)
    }
    property int activePane: 0
    property bool pane2Ready: false
    property real paneRatio: 0.5
    // Per-window token so a drop marker from another Files window is
    // never mistaken for one of this window's panes.
    readonly property string windowToken:
        "w" + Math.floor(Math.random() * 1000000000)
    FilesPane { id: pane2Model }
    readonly property var activeModel:
        dualPane && activePane === 1 ? pane2Model : Files
    readonly property var activePaneItem:
        dualPane && activePane === 1 ? pane2 : pane1
    readonly property var selectedRows: activePaneItem.selectedRows
    readonly property int selected: activePaneItem.selected
    // Finder grammar: preview inspector + path/status bar are
    // opt-in, OFF by default (empty inspector ate 264px and the
    // breadcrumb capsule duplicated the count on first launch).
    property bool inspectorOn: false
    property bool pathBarOn: false
    property string lastDropSig: ""
    property double lastDropAt: 0
    property string errorText: ""
    property string noticeText: ""
    property var checksum: null
    property string pendingDeleteSaved: ""
    function setSelection(rows) { activePaneItem.setSelection(rows) }
    function selectedPaths() { return activePaneItem.selectedPaths() }
    // batch702 F3: info for the primary selected item in any
    // view; a columns item may live outside the pane model's
    // rows, so fall back to its parent column's entry.
    function primaryInfo() {
        if (win.selected >= 0) return win.activeModel.infoMap(win.selected)
        const p = win.activePaneItem.primaryPath
        if (!p) return ({})
        const parent = p.substring(0, p.lastIndexOf("/")) || "/"
        const list = win.activeModel.entriesFor(parent)
        for (let i = 0; i < list.length; ++i)
            if (list[i].path === p) return list[i]
        return { name: p.substring(p.lastIndexOf("/") + 1), path: p }
    }
    // The one selected archive Browse Archive can open, else "".
    // Reads selectedRows so menu bindings re-evaluate on
    // selection change; the suffix set mirrors the backend's
    // extractPath/archiveListing gate (.zip, .tgz, .tar.*).
    function singleArchivePath() {
        if (selectedPaths().length !== 1) return ""
        const p = String(selectedPaths()[0] || "")
        return /\.(zip|tgz|tar(\..+)?)$/i.test(p) ? p : ""
    }
    function folderTitle() { return activePaneItem.title() }
    function activatePane(index) {
        if (!dualPane) index = 0
        if (activePane === index) return
        activePane = index
        // Search is per pane: show the newly active pane's filter.
        searchField.text = activeModel.filter
    }
    function switchPane() {
        if (dualPane) activatePane(activePane === 0 ? 1 : 0)
    }
    // After a mutating verb in the active pane, the other pane may
    // show the same folder (moved-away ghosts, missing arrivals).
    function refreshOtherPane() {
        if (!dualPane) return
        if (activePane === 0) pane2Model.refresh()
        else Files.refresh()
    }
    function toggleDualPane() {
        if (!dualPane && !pane2Ready) {
            // Second pane opens where the first one is (Home when the
            // first shows Recents/a tag, which have no folder).
            if (Files.specialMode.length === 0
                    && Files.tagFilter.length === 0)
                pane2Model.navigate(Files.path)
            pane2Ready = true
        }
        dualPane = !dualPane
        Files.dualPane = dualPane
        if (!dualPane) activatePane(0)
    }
    // ---- Tabs ----
    property var tabs: [null]
    property int activeTab: 0
    function tabSnapshot() {
        const m = win.activeModel
        return { title: win.folderTitle(), path: m.path,
                 special: m.specialMode, tag: m.tagFilter,
                 saved: m.activeSavedSearch, filter: m.filter,
                 viewMode: m.viewMode }
    }
    function saveActiveTab() {
        const copy = win.tabs.slice()
        copy[win.activeTab] = win.tabSnapshot()
        win.tabs = copy
    }
    function restoreTab(snap) {
        if (!snap) return
        const m = win.activeModel
        m.viewMode = snap.viewMode
        if (snap.special === "recents") m.showRecents()
        else if (snap.special === "saved" && snap.saved.length > 0)
            m.showSavedSearch(snap.saved)
        else if (snap.tag.length > 0) m.showTag(snap.tag)
        else if (snap.path.length > 0) m.navigate(snap.path)
        searchField.text = snap.filter
        m.filter = snap.filter
    }
    function newTab() {
        win.saveActiveTab()
        const copy = win.tabs.slice()
        copy.splice(win.activeTab + 1, 0, win.tabSnapshot())
        win.tabs = copy
        win.activeTab = win.activeTab + 1
    }
    function switchTab(index) {
        if (index === win.activeTab || index < 0
                || index >= win.tabs.length) return
        win.saveActiveTab()
        win.activeTab = index
        win.restoreTab(win.tabs[index])
    }
    function closeTab(index) {
        if (win.tabs.length <= 1) return
        win.saveActiveTab()
        const copy = win.tabs.slice()
        copy.splice(index, 1)
        win.tabs = copy
        if (index < win.activeTab) win.activeTab = win.activeTab - 1
        else if (index === win.activeTab) {
            win.activeTab = Math.min(index, copy.length - 1)
            win.restoreTab(copy[win.activeTab])
        }
    }
    function cycleTab(step) {
        if (win.tabs.length <= 1) return
        win.switchTab((win.activeTab + step + win.tabs.length)
                      % win.tabs.length)
    }
    // batch962 F5/F6 tab grammar: middle-click folder/sidebar row,
    // Close Others / Close Tabs to Right, drag reorder.
    function openInNewTab(path) {
        if (!path) return
        win.newTab(); win.activeModel.navigate(path)
    }
    function closeOtherTabs(index) {
        win.switchTab(index)
        win.tabs = [win.tabSnapshot()]; win.activeTab = 0
    }
    function closeTabsToRight(index) {
        if (index >= win.tabs.length - 1) return
        win.saveActiveTab()
        win.tabs = win.tabs.slice(0, index + 1)
        if (win.activeTab > index) {
            win.activeTab = index
            win.restoreTab(win.tabs[index]) }
    }
    function moveTab(from, to) {
        if (from === to || from < 0 || to < 0
                || from >= win.tabs.length
                || to >= win.tabs.length) return
        win.saveActiveTab()
        const copy = win.tabs.slice()
        const item = copy.splice(from, 1)[0]
        copy.splice(to, 0, item)
        win.tabs = copy
        if (win.activeTab === from) win.activeTab = to
        else if (from < win.activeTab && to >= win.activeTab)
            win.activeTab = win.activeTab - 1
        else if (from > win.activeTab && to <= win.activeTab)
            win.activeTab = win.activeTab + 1
    }
    // One spring-loader for the window (see SpringLoader.qml):
    // folder rows/cells, sidebar rows and breadcrumbs arm it.
    SpringLoader { id: springLoader }
    // Single drop entry point for every DropArea (pane, folder,
    // sidebar, breadcrumb). mode "probe" only asks the backend
    // which action would happen (for highlight/label); "drop"
    // performs it. Returns "copy"/"move"/"mixed"/"" (refused).
    function performDrop(mode, event, destDir, destModel) {
        // A landed drop ends any pending spring, wherever it fell.
        if (mode === "drop") springLoader.commit()
        let paths = []
        let forceCopy = false, forceMove = false, sourcePane = ""
        if (event.formats.indexOf("application/x-vision-files") >= 0) {
            const lines = event.getDataAsString(
                              "application/x-vision-files").split("\n")
            if (lines.length > 2) {
                sourcePane = lines[0]
                forceCopy = lines[1] === "copy"
                paths = lines.slice(2)
            }
        }
        if (paths.length === 0 && event.hasUrls) {
            for (let i = 0; i < event.urls.length; ++i)
                paths.push(String(event.urls[i]))
            // External source: honour its proposed action (a file
            // manager proposes Copy under Ctrl/Option, Move under
            // Shift; browsers propose Copy). No proposal = auto.
            if (event.proposedAction === Qt.CopyAction) forceCopy = true
            else if (event.proposedAction === Qt.MoveAction)
                forceMove = true
        }
        if (paths.length === 0) return ""
        const action = destModel.dropActionFor(paths, destDir,
                                               forceCopy, forceMove)
        if (action.length === 0 || mode === "probe") return action
        // Overlapping DropAreas (folder row inside pane/column)
        // can both deliver the same drop; the identical payload
        // landing again within a beat is that echo, not a second
        // user drop. First delivery wins (deepest area probes
        // first), the echo is refused.
        const sig = paths.join("\n") + "->" + destDir
        const now = Date.now()
        if (sig === win.lastDropSig && now - win.lastDropAt < 400)
            return ""
        win.lastDropSig = sig; win.lastDropAt = now
        const ok = destModel.dropUrls(paths, destDir,
                                      forceCopy ? "copy"
                                      : forceMove ? "move" : "auto")
        // Refresh the other pane and clear the source selection even
        // when the drop only partly succeeded: some items may have
        // moved, and a stale pane would show (and act on) ghosts.
        if (destModel !== Files) Files.refresh()
        if (dualPane && destModel !== pane2Model) pane2Model.refresh()
        if (action !== "copy") {
            if (sourcePane === windowToken + ":0") pane1.setSelection([])
            else if (sourcePane === windowToken + ":1")
                pane2.setSelection([])
        }
        return ok ? action : ""
    }
    // batch962 F9: banners stack, are dismissible, long errors
    // persist until dismissed; AT role on the panels below.
    function showError(message) {
        win.errorText = message
        if (String(message).length < 120) errorTimer.restart()
        else errorTimer.stop()
    }
    function showNotice(message) {
        win.noticeText = message; noticeTimer.restart() }
    function dismissError() { win.errorText = ""; errorTimer.stop() }
    function dismissNotice() { win.noticeText = ""; noticeTimer.stop() }
    Connections { target: Files as QtObject
        function onError(message) { win.showError(message) }
        function onNotice(message) { win.showNotice(message) }
        function onAppInstallRequested(info) { installSheet.openFor(info) } }
    Connections { target: pane2Model as QtObject
        function onError(message) { win.showError(message) }
        function onNotice(message) { win.showNotice(message) }
        function onAppInstallRequested(info) { installSheet.openFor(info) } }
    Timer { id: errorTimer; interval: 6000; onTriggered: win.errorText = "" }
    Timer { id: noticeTimer; interval: 4000; onTriggered: win.noticeText = "" }
    // Resident reopen deep link (Dock Trash/Downloads while
    // Files is resident-hidden): navigate the existing
    // window instead of spawning a second Files process.
    function openResidentLocation(loc) {
        if (loc === "trash://" || loc === "trash:///")
            Files.navigateStandard("trash")
        else if (loc && loc.length > 0)
            Files.goToPath(loc)
    }
    Component.onCompleted: {
        if (initialLocation === "trash://" || initialLocation === "trash:///")
            Files.navigateStandard("trash")
        else if (initialLocation.length > 0)
            Files.goToPath(initialLocation)
        if (dualPane && !pane2Ready) {
            if (Files.specialMode.length === 0
                    && Files.tagFilter.length === 0)
                pane2Model.navigate(Files.path)
            pane2Ready = true
        }
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        // Screenshot QA hooks (inert in normal use, Music precedent):
        // --view=icons|columns|gallery|list, --qa-select=<row>.
        var args = Qt.application.arguments
        var qaRow = -1
        for (var i = 0; i < args.length; i++) {
            if (args[i].indexOf("--view=") === 0)
                Files.viewMode = args[i].substring(7)
            else if (args[i].indexOf("--qa-select=") === 0)
                qaRow = parseInt(args[i].substring(12))
        }
        if (qaRow >= 0) Qt.callLater(function() {
            pane1.qaSelect(qaRow) })
    }
    // Search pill: magnifier + capsule field (toolbar right, mac grammar).
    component SearchPill: Rectangle {
        id: pill
        property alias text: pillInput.text
        readonly property bool inputFocus: pillInput.activeFocus
        property string placeholder: qsTr("Search")
        implicitWidth: 200; implicitHeight: 32; radius: 16
        // batch962 F10 Clear truly clear: glass capsule token in
        // both modes, no opaque white slab, no own shadow.
        color: Theme.capsule
        border.color: pillInput.activeFocus ? Theme.focusRing : Theme.hairline
        border.width: 1
        GlassIcon { anchors.left: parent.left; anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            name: "search"; width: 14; height: 14; color: Theme.muted }
        TextInput { id: pillInput; anchors.fill: parent
            anchors.leftMargin: 30
            anchors.rightMargin: pillInput.text.length > 0 ? 30 : 12
            verticalAlignment: TextInput.AlignVCenter; clip: true
            color: Theme.text; font.family: Theme.font
            font.pixelSize: Theme.fontSize
            selectionColor: Theme.selection
            selectedTextColor: Theme.text
            Accessible.role: Accessible.EditableText
            Accessible.name: pill.placeholder }
        function focusInput() { pillInput.forceActiveFocus() }
        Text { visible: pillInput.text.length === 0
            anchors.left: parent.left; anchors.leftMargin: 30
            anchors.right: parent.right; anchors.rightMargin: 12
            elide: Text.ElideRight
            anchors.verticalCenter: parent.verticalCenter
            text: pill.placeholder; color: Theme.muted
            font.family: Theme.font; font.pixelSize: Theme.fontSize }
        Rectangle { id: clearBtn; visible: pillInput.text.length > 0
            anchors.right: parent.right; anchors.rightMargin: 7
            anchors.verticalCenter: parent.verticalCenter
            width: 18; height: 18; radius: 9
            // Keyboard route: was mouse/AT-only (no tab stop, no
            // focus ring). accentText ring: raw accent vanishes
            // for pale accents on the light capsule.
            activeFocusOnTab: clearBtn.visible
            Keys.onSpacePressed: { pillInput.text = ""
                                   pillInput.forceActiveFocus() }
            Keys.onReturnPressed: { pillInput.text = ""
                                    pillInput.forceActiveFocus() }
            Keys.onEnterPressed: { pillInput.text = ""
                                   pillInput.forceActiveFocus() }
            border.width: clearBtn.activeFocus ? 1 : 0
            border.color: Theme.focusRing
            color: clearArea.pressed ? Theme.selection
                 : clearArea.containsMouse ? Theme.capsuleHover
                                           : Theme.off
            Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
            GlassIcon { anchors.centerIn: parent; name: "x"
                        width: 10; height: 10; color: Theme.text }
            MouseArea { id: clearArea; anchors.fill: parent
                        hoverEnabled: true
                        onClicked: { pillInput.text = ""
                                     pillInput.forceActiveFocus() } }
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Clear search")
            Accessible.focusable: clearBtn.visible
            Accessible.onPressAction: { pillInput.text = ""
                                        pillInput.forceActiveFocus() } }
    }
    // ---- Integrated sidebar (flush, traffic lights inside it) ----
    Sidebar { id: sidebar; scrollEdge: true
        anchors.top: parent.top; anchors.bottom: parent.bottom
        anchors.left: parent.left
        width: win.sidebarOpen ? Theme.sidebarWidth : 0
        visible: width > 1; clip: true
        Behavior on width { NumberAnimation { duration: Theme.springMs
                                              easing.type: Easing.OutCubic } }
        model: win.activeModel; dropHandler: win.performDrop
        springLoader: springLoader
        onOpenInNewTab: (kind, value) => {
            if (kind === "path") win.openInNewTab(value)
            else { win.newTab()
                   if (kind === "tag") win.activeModel.showTag(value)
                   else if (kind === "saved")
                       win.activeModel.showSavedSearch(value) } }
        onEditSavedSearch: name => savedSearchSheet.openEdit(name)
        onDeleteSavedSearch: name => {
            win.pendingDeleteSaved = name
            deleteSavedAlert.open() } }
    TrafficLights { id: lights
        anchors.left: sidebar.left; anchors.leftMargin: 14
        anchors.top: sidebar.top; anchors.topMargin: 14
        onCloseClicked: win.close()
        onMinimiseClicked: win.showMinimized()
        onZoomClicked: win.toggleMaximised() }
    // Fixed after the traffic lights in BOTH states (never jumps):
    // inside the sidebar header when open, beside the lights when
    // hidden. Same x/y in every sidebar app (Dec 23 standard).
    GlassGroup { x: 78; y: 5; z: 60
        GlassSidebarToggle { sidebarOpen: win.sidebarOpen
            onToggled: win.sidebarOpen = !win.sidebarOpen } }
    // ---- Toolbar: icon groups in glass capsules, no slab ----
    GlassToolbar {
        id: toolbar; anchors.top: parent.top; anchors.left: sidebar.right
        // Hidden: clear the fixed traffic+toggle cluster (x14..116)
        // so back/title never slide under it (Photos regression).
        anchors.leftMargin: win.sidebarOpen ? 4 : 120
        Behavior on anchors.leftMargin { NumberAnimation {
            duration: Theme.springMs; easing.type: Easing.OutCubic } }
        anchors.right: parent.right
        height: Theme.toolbarHeight
        scrolled: win.activePaneItem.scrolledTop
        Row { anchors.left: parent.left; anchors.leftMargin: 8
            anchors.verticalCenter: parent.verticalCenter; spacing: 12
            GlassNavButtons {
                canBack: win.activeModel.canGoBack
                canForward: win.activeModel.canGoForward
                backDestination: win.activeModel.backDestination
                forwardDestination: win.activeModel.forwardDestination
                backHistory: win.activeModel.backHistory
                forwardHistory: win.activeModel.forwardHistory
                onBack: win.activeModel.goBack()
                onForward: win.activeModel.goForward()
                onBackHistoryChosen: index => win.activeModel.jumpBack(index)
                onForwardHistoryChosen: index => win.activeModel.jumpForward(index) }
            Text { anchors.verticalCenter: parent.verticalCenter
                text: win.folderTitle(); color: Theme.text
                    // Title gets what the right groups + search
                    // actually leave (measured, not guessed: at
                    // 760 wide with search focused the guessed
                    // 575 overlapped the view pill).
                    width: Math.min(implicitWidth, Math.max(0,
                        toolbar.width - rightRow.width - 116))
                    elide: Text.ElideRight
                    font.family: Theme.font; font.pixelSize: Theme.title3
                    font.weight: Font.DemiBold } }
        Row { id: rightRow; anchors.right: parent.right; anchors.rightMargin: 54
            anchors.verticalCenter: parent.verticalCenter; spacing: 8
            // View modes: 4-up pill wide, single icon+chevron
            // menu narrow (video f-0934). Search collapses to a
            // circle at the same widths; both were unreachable
            // behind the old 1040 minimum width.
            GlassGroup { visible: toolbar.width >= 700
                GlassIconButton { icon: "grid"; label: qsTr("Icons")
                    selected: win.activeModel.viewMode === "icons"
                    onClicked: win.activeModel.viewMode = "icons" }
                GlassIconButton { icon: "list"; label: qsTr("List")
                    selected: win.activeModel.viewMode === "list"
                    onClicked: win.activeModel.viewMode = "list" }
                GlassIconButton { icon: "columns"; label: qsTr("Columns")
                    selected: win.activeModel.viewMode === "columns"
                    onClicked: { win.activeModel.clearTag(); win.activeModel.viewMode = "columns" } }
                GlassIconButton { icon: "gallery"; label: qsTr("Gallery")
                    selected: win.activeModel.viewMode === "gallery"
                    onClicked: win.activeModel.viewMode = "gallery" } }
            GlassGroup { visible: toolbar.width < 700
                GlassIconButton { id: viewBtn
                    icon: win.activeModel.viewMode === "icons" ? "grid"
                        : win.activeModel.viewMode === "columns" ? "columns"
                        : win.activeModel.viewMode === "gallery" ? "gallery"
                        : "list"
                    label: qsTr("View")
                    onClicked: { const p = viewBtn.mapToItem(null, 0, viewBtn.height)
                                 viewMenu.openAt(p.x, p.y + 6) } }
                GlassIconButton { icon: "chevron-down"; label: qsTr("View options")
                    implicitWidth: 20
                    onClicked: { const p = viewBtn.mapToItem(null, 0, viewBtn.height)
                                 viewMenu.openAt(p.x, p.y + 6) } } }
            // Group pill: dotted-grid glyph + chevron (video
            // f-0232), opens the group/sort menu. Hidden at
            // narrow toolbar widths: sort stays in More menu
            // grammar rather than overlapping search/nav.
            GlassGroup { visible: toolbar.width >= 560
                GlassIconButton { id: sortBtn; icon: "collections"; label: qsTr("Group")
                    onClicked: { const p = sortBtn.mapToItem(null, 0, sortBtn.height)
                                 sortMenu.openAt(p.x, p.y + 6) } }
                GlassIconButton { icon: "chevron-down"; label: qsTr("Group options")
                    implicitWidth: 20
                    onClicked: { const p = sortBtn.mapToItem(null, 0, sortBtn.height)
                                 sortMenu.openAt(p.x, p.y + 6) } } }
            // Action pill: share / tag / more only (video).
            // The three-dot More menu owns the pane toggles
            // (Dec 26); right-click no longer duplicates them.
            GlassGroup {
                GlassIconButton { id: shareBtn; icon: "share"; label: qsTr("Share")
                    visible: toolbar.width >= 640
                    enabled: win.hasSelection
                    onClicked: { sharePop.refresh(); sharePop.openAt(shareBtn) } }
                GlassIconButton { icon: "tag"; label: qsTr("Tags and Info")
                    visible: toolbar.width >= 640
                    selected: win.inspectorOn // batch962 F7 state must not lie
                    onClicked: win.inspectorOn = !win.inspectorOn }
                GlassIconButton { id: moreBtn; icon: "more"; label: qsTr("More")
                    onClicked: { const p = moreBtn.mapToItem(null, 0, moreBtn.height)
                                 moreMenu.model = win.buildMoreMenuModel()
                                 moreMenu.openAt(p.x, p.y + 6) } } }
            SearchPill { id: searchField
                // batch962 F8 scope named in the pill.
                placeholder: win.activeModel.searchRecursive
                    ? qsTr("Search %1 and subfolders")
                          .arg(win.folderTitle())
                    : qsTr("Search %1").arg(win.folderTitle())
                // Toolbar-relative (Dec 26): with the sidebar
                // open a 900px window has a ~680px toolbar, so
                // the old win.width breakpoints expanded search
                // into the nav/title. Collapsed circle until
                // the toolbar can hold it; expanded width is
                // clamped to what the other groups leave.
                width: toolbar.width < 620 && text.length === 0
                       && !inputFocus ? 32
                     : Math.max(120, Math.min(
                           toolbar.width < 860 ? 170 : 230,
                           toolbar.width - 330))
                Behavior on width { NumberAnimation {
                    duration: Theme.springMs; easing.type: Easing.OutCubic } }
                onTextChanged: win.activeModel.filter = text } }
    }
    // Tab bar: only with 2+ tabs (macOS Finder). batch962 F6:
    // tabs shrink then scroll (the + stays reachable), close x on
    // active/hover, middle-click closes, right-click menu, drag
    // reorder, Tab-focusable cells.
    Item { id: tabBar
        anchors.top: toolbar.bottom
        anchors.left: sidebar.right; anchors.leftMargin: 8
        anchors.right: parent.right; anchors.rightMargin: 8
        height: win.tabs.length > 1 ? 30 : 0
        visible: height > 0
        clip: true
        readonly property real tabWidth: Math.max(64, Math.min(210,
            (tabBar.width - 44) / Math.max(1, win.tabs.length) - 4))
        Flickable { id: tabFlick
            anchors.left: parent.left; anchors.right: plusBtn.left
            anchors.rightMargin: 4
            anchors.top: parent.top; anchors.bottom: parent.bottom
            clip: true
            contentWidth: tabRow.implicitWidth
            contentHeight: height
            flickableDirection: Flickable.HorizontalFlick
            function revealActive() {
                const x = win.activeTab * (tabBar.tabWidth + 4)
                if (x < contentX) contentX = x
                else if (x + tabBar.tabWidth > contentX + width)
                    contentX = Math.max(0,
                        x + tabBar.tabWidth - width) }
            Connections { target: win
                function onActiveTabChanged() {
                    Qt.callLater(tabFlick.revealActive) } }
        Row { id: tabRow; spacing: 4
            Repeater { model: win.tabs
                delegate: Rectangle { id: tabCell
                    required property var modelData
                    required property int index
                    readonly property bool isActive:
                        tabCell.index === win.activeTab
                    width: tabBar.tabWidth
                    height: 26; y: 2; radius: 8
                    z: tabDrag.active ? 2 : 0
                    transform: Translate {
                        x: tabDrag.active ? tabDrag.translation.x : 0 }
                    color: tabCell.isActive ? Theme.selection
                         : tabHover.hovered ? Theme.capsuleHover
                                            : Theme.capsule
                    border.width: tabCell.activeFocus ? 1 : 0
                    border.color: Theme.focusRing
                    Behavior on color {
                        ColorAnimation { duration: Theme.hoverMs } }
                    activeFocusOnTab: true
                    Keys.onSpacePressed: win.switchTab(tabCell.index)
                    Keys.onReturnPressed: win.switchTab(tabCell.index)
                    Keys.onEnterPressed: win.switchTab(tabCell.index)
                    Keys.onDeletePressed: win.closeTab(tabCell.index)
                    Text { anchors.centerIn: parent
                        width: parent.width - 44
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: tabCell.isActive ? win.folderTitle()
                              : (tabCell.modelData
                                 ? tabCell.modelData.title : "")
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.callout
                        font.weight: tabCell.isActive
                                     ? Font.DemiBold : Font.Normal }
                    Text { anchors.left: parent.left
                        anchors.leftMargin: 7
                        anchors.verticalCenter: parent.verticalCenter
                        visible: tabHover.hovered || tabCell.isActive
                        text: "\u00d7"; color: Theme.muted
                        font.family: Theme.font; font.pixelSize: 13
                        MouseArea { anchors.fill: parent
                            anchors.margins: -5; z: 3
                            onClicked: win.closeTab(tabCell.index) } }
                    HoverHandler { id: tabHover }
                    MouseArea { anchors.fill: parent; z: -1
                        acceptedButtons: Qt.LeftButton
                            | Qt.RightButton | Qt.MiddleButton
                        onClicked: mouse => {
                            if (mouse.button === Qt.MiddleButton)
                                win.closeTab(tabCell.index)
                            else if (mouse.button === Qt.RightButton) {
                                tabMenu.pendingIndex = tabCell.index
                                const p = tabCell.mapToItem(
                                    null, mouse.x, mouse.y)
                                tabMenu.openAt(p.x, p.y)
                            } else win.switchTab(tabCell.index) } }
                    DragHandler { id: tabDrag; target: null
                        acceptedButtons: Qt.LeftButton
                        dragThreshold: 14
                        xAxis.enabled: true; yAxis.enabled: false
                        onActiveChanged: {
                            if (active) return
                            const slots = Math.round(
                                translation.x / (tabBar.tabWidth + 4))
                            if (slots !== 0)
                                win.moveTab(tabCell.index,
                                    Math.max(0, Math.min(
                                        win.tabs.length - 1,
                                        tabCell.index + slots))) } }
                    Accessible.role: Accessible.PageTab
                    Accessible.name: tabCell.isActive
                        ? win.folderTitle()
                        : (tabCell.modelData
                           ? tabCell.modelData.title : "")
                    Accessible.selected: tabCell.isActive
                    Accessible.onPressAction:
                        win.switchTab(tabCell.index) } } } }
        Rectangle { id: plusBtn
            anchors.right: parent.right
            width: 26; height: 26; y: 2; radius: 8
            color: plusHover.hovered ? Theme.capsuleHover
                                     : Theme.capsule
            border.width: plusBtn.activeFocus ? 1 : 0
            border.color: Theme.focusRing
            activeFocusOnTab: true
            Keys.onSpacePressed: win.newTab()
            Keys.onReturnPressed: win.newTab()
            Keys.onEnterPressed: win.newTab()
            Text { anchors.centerIn: parent; text: "+"
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: 15 }
            HoverHandler { id: plusHover }
            MouseArea { anchors.fill: parent
                onClicked: win.newTab() }
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("New Tab")
            Accessible.onPressAction: win.newTab() }
    }
    Item { id: content
        anchors.top: tabBar.bottom; anchors.bottom: pathBar.top
        anchors.bottomMargin: pathBar.visible ? 6 : 0
        anchors.left: sidebar.right; anchors.leftMargin: 2
        anchors.right: info.visible && win.width >= 1120 ? info.left : parent.right
        anchors.rightMargin: 8
        FilePane { id: pane1
            anchors.top: parent.top; anchors.bottom: parent.bottom
            anchors.left: parent.left
            width: win.dualPane
                   ? Math.min(Math.max(240, content.width - 249), Math.max(240, (content.width - 9) * win.paneRatio))
                   : content.width
            model: Files; paneId: win.windowToken + ":0"
            dual: win.dualPane; active: win.activePane === 0
            dropHandler: win.performDrop; springLoader: springLoader
            onActivated: win.activatePane(0)
            onContextRequested: (row, x, y) => win.openFileMenu(x, y)
            onBackgroundContext: (x, y) => win.openBgMenu(x, y)
            onNewFolderRequested: newFolderSheet.open()
            onMiddleRequested: (path, isDir) => { if (isDir) win.openInNewTab(path) } }
        // Draggable hairline divider (dual mode); ratio clamped so
        // neither pane collapses below a usable list width.
        Item { id: divider; visible: win.dualPane; width: 9
            anchors.top: parent.top; anchors.bottom: parent.bottom
            anchors.left: pane1.right
            activeFocusOnTab: win.dualPane
            Keys.onLeftPressed:
                win.paneRatio = Math.max(0.25, win.paneRatio - 0.02)
            Keys.onRightPressed:
                win.paneRatio = Math.min(0.75, win.paneRatio + 0.02)
            Accessible.role: Accessible.Slider
            Accessible.name: qsTr("Pane divider")
            Accessible.onIncreaseAction:
                win.paneRatio = Math.min(0.75, win.paneRatio + 0.02)
            Accessible.onDecreaseAction:
                win.paneRatio = Math.max(0.25, win.paneRatio - 0.02)
            Rectangle { anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: parent.top; anchors.bottom: parent.bottom
                anchors.topMargin: 8; anchors.bottomMargin: 8
                width: dividerDrag.active || dividerHover.hovered
                       || divider.activeFocus ? 3 : 1
                Behavior on width { NumberAnimation {
                    duration: Theme.reduceMotion ? 0 : Theme.hoverMs } }
                radius: 1.5
                color: dividerDrag.active || divider.activeFocus
                       ? Theme.accentText : Theme.separator }
            HoverHandler { id: dividerHover
                cursorShape: Qt.SplitHCursor }
            DragHandler { id: dividerDrag; target: null
                acceptedButtons: Qt.LeftButton; dragThreshold: 2
                xAxis.enabled: true; yAxis.enabled: false
                property real startWidth: 0
                onActiveChanged: if (active) startWidth = pane1.width
                onTranslationChanged: {
                    if (!active) return
                    // startWidth, not pane1.width: the width moves
                    // with the ratio, so adding translation to the
                    // live width would feed back on itself.
                    win.paneRatio = Math.max(0.25, Math.min(0.75,
                        (startWidth + translation.x)
                        / Math.max(1, content.width - 9))) } } }
        FilePane { id: pane2; visible: win.dualPane
            anchors.top: parent.top; anchors.bottom: parent.bottom
            anchors.left: divider.right; anchors.right: parent.right
            model: pane2Model; paneId: win.windowToken + ":1"
            dual: win.dualPane; active: win.activePane === 1
            dropHandler: win.performDrop; springLoader: springLoader
            onActivated: win.activatePane(1)
            onContextRequested: (row, x, y) => win.openFileMenu(x, y)
            onBackgroundContext: (x, y) => win.openBgMenu(x, y)
            onNewFolderRequested: newFolderSheet.open()
            onMiddleRequested: (path, isDir) => { if (isDir) win.openInNewTab(path) } } }
    GetInfo { id: info
        // batch962 F7: overlay at narrow widths (was silently
        // vanished), Columns included (F4).
        visible: win.inspectorOn
        z: win.width >= 1120 ? 0 : 30
        anchors.top: toolbar.bottom; anchors.bottom: pathBar.top
        anchors.bottomMargin: 6
        anchors.right: parent.right; anchors.rightMargin: 8
        width: Math.min(264, win.width - 32)
        row: win.selected; model: win.activeModel
        selectionCount: win.activePaneItem.selectedCount
        selectionPaths: win.selectedPaths()
        opacity: visible ? 1 : 0
        transform: Translate { x: info.visible ? 0 : 16
            Behavior on x { NumberAnimation { duration: Theme.springMs; easing.type: Easing.OutCubic } } }
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
        onQuickLookRequested: quickLook.open()
        onOpenWithRequested: openWithSheet.openForSelection()
        onTrashed: win.refreshOtherPane() }
    // No bottom frost band: content (zebra rows) runs to the
    // window's bottom edge in the video; an always-on bottom
    // gradient washed the last rows at rest.
    // ---- Path bar: breadcrumbs + status ----
    GlassPanel { id: pathBar; anchors.bottom: parent.bottom
        visible: win.pathBarOn // batch962 F7 no silent vanish
        height: visible ? 32 : 0
        anchors.bottomMargin: visible ? 8 : 0
        anchors.left: sidebar.right; anchors.leftMargin: 8
        anchors.right: parent.right; anchors.rightMargin: 8
        radius: 16; color: Theme.capsule
        // Deep paths scroll so the current folder (rightmost
        // crumb) is always the one in view, never clipped away.
        Flickable { id: crumbFlick
            anchors.left: parent.left; anchors.leftMargin: 12
            anchors.right: pathStatus.left; anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            height: 22; clip: true
            contentWidth: crumbRow.implicitWidth; contentHeight: height
            flickableDirection: Flickable.HorizontalFlick
            visible: win.activeModel.tagFilter.length === 0 && win.activeModel.specialMode.length === 0
            function scrollToEnd() {
                contentX = Math.max(0, contentWidth - width) }
            onContentWidthChanged: Qt.callLater(scrollToEnd)
            onWidthChanged: Qt.callLater(scrollToEnd)
        Row { id: crumbRow; spacing: 2
            Repeater { model: (win.activeModel.path, win.activeModel.pathParts())
                delegate: Item { id: crumb
                    required property int index
                    required property string modelData
                    visible: crumb.index % 2 === 0
                    width: visible ? crumbText.width + 20 : 0; height: 22
                    activeFocusOnTab: visible
                    Keys.onSpacePressed: crumbArea.clicked(null)
                    Keys.onReturnPressed: crumbArea.clicked(null)
                    Keys.onEnterPressed: crumbArea.clicked(null)
                    Accessible.role: Accessible.Button
                    Accessible.name: crumb.modelData
                    Accessible.onPressAction: crumbArea.clicked(null)
                    Rectangle { anchors.fill: parent
                        anchors.leftMargin: -6; anchors.rightMargin: 2
                        radius: Theme.radiusChip
                        color: crumbArea.pressed ? Theme.selection
                             : crumbArea.containsMouse ? Theme.hover
                                                       : "transparent"
                        border.color: crumb.activeFocus
                                      ? Theme.focusRing : "transparent"
                        border.width: crumb.activeFocus ? 1 : 0
                        Behavior on color { ColorAnimation {
                            duration: Theme.hoverMs } } }
                    Text { id: crumbText; anchors.left: parent.left
                        width: Math.min(implicitWidth, 160)
                        elide: Text.ElideMiddle
                        anchors.verticalCenter: parent.verticalCenter
                        text: crumb.modelData
                        color: crumb.index >= win.activeModel.pathParts().length - 2
                               ? Theme.text : Theme.muted
                        font.family: Theme.font; font.pixelSize: Theme.subhead
                        font.weight: crumb.index >= win.activeModel.pathParts().length - 2
                                     ? Font.DemiBold : Font.Normal }
                    GlassIcon { anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        visible: crumb.index < win.activeModel.pathParts().length - 2
                        name: LayoutMirroring.enabled ? "chevron-left" : "chevron-right"; width: 10; height: 10
                        color: Theme.muted }
                    Rectangle { anchors.fill: parent
                        radius: Theme.radiusChip
                        color: "transparent"
                        visible: crumbDrop.containsDrag
                        border.width: 2; border.color: Theme.focusRing }
                    MouseArea { id: crumbArea; anchors.fill: parent
                        hoverEnabled: true
                        onClicked: win.activeModel.navigate(win.activeModel.pathParts()[crumb.index + 1]) }
                    SpringProgress {
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.leftMargin: 8; anchors.rightMargin: 8
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 3
                        loader: springLoader
                        surface: crumbDrop
                        label: crumb.modelData }
                    DropArea { id: crumbDrop; anchors.fill: parent
                        keys: ["text/uri-list"]
                        onExited: springLoader.disarm(
                            win.activeModel.pathParts()[crumb.index + 1],
                            win.activeModel)
                        onEntered: drag => {
                            const dest = win.activeModel.pathParts()[
                                             crumb.index + 1]
                            const a = win.performDrop("probe", drag,
                                dest, win.activeModel)
                            if (a.length > 0) {
                                drag.accept(a === "move" ? Qt.MoveAction
                                                          : Qt.CopyAction)
                                springLoader.arm(dest, win.activeModel, null, crumbDrop)
                            } else drag.accepted = false }
                        onDropped: drop => {
                            const a = win.performDrop("drop", drop,
                                win.activeModel.pathParts()[crumb.index + 1],
                                win.activeModel)
                            if (a.length > 0)
                                drop.accept(a === "move" ? Qt.MoveAction
                                                          : Qt.CopyAction)
                            else drop.accepted = false } } } } } }
        Text { anchors.left: parent.left; anchors.leftMargin: 14
            anchors.right: pathStatus.left; anchors.rightMargin: 10
            elide: Text.ElideRight
            anchors.verticalCenter: parent.verticalCenter
            visible: win.activeModel.tagFilter.length > 0 || win.activeModel.specialMode.length > 0
            text: win.activeModel.specialMode === "recents"
                  ? qsTr("Recently opened files")
                  : win.activeModel.specialMode === "saved"
                    ? (win.activeModel.savedSearches,
                       win.activeModel.savedSearch(
                           win.activeModel.activeSavedSearch).summary || "")
                      + (win.activeModel.savedSearchTruncated
                         ? qsTr(" · showing the first %1 matches — narrow the search to see the rest")
                               .arg(win.activeModel.count)
                         : "")
                    : qsTr("Files tagged “%1”").arg(win.activeModel.tagFilter)
            color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.subhead }
        Text { id: pathStatus
            anchors.right: parent.right; anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter
            width: Math.min(implicitWidth, parent.width * 0.42)
            elide: Text.ElideRight; horizontalAlignment: Text.AlignRight
            text: win.activePaneItem.selectedCount > 0
                  ? qsTr("%1 of %2 selected").arg(win.activePaneItem.selectedCount).arg(win.activeModel.count)
                    + (win.activeModel.selectionSummary(win.selectedRows).length > 0
                       ? ", " + win.activeModel.selectionSummary(win.selectedRows) : "")
                  : qsTr("%1 items").arg(win.activeModel.count)
                    + (win.activeModel.searchTruncated
                       ? qsTr(" · search stopped early — narrow it to see the rest")
                       : "")
                    + (win.activeModel.inArchive
                       ? qsTr(" · read-only archive") : "")
                    + (win.activeModel.archiveTruncated
                       ? qsTr(" · showing the first %1 entries")
                             .arg(win.activeModel.count) : "")
            color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.subhead } }
    // ---- Menus ----
    GlassContextMenu { id: viewMenu
        model: [
            { label: qsTr("Icons"), id: "icons", icon: "grid",
              checked: win.activeModel.viewMode === "icons" },
            { label: qsTr("List"), id: "list", icon: "list",
              checked: win.activeModel.viewMode === "list" },
            { label: qsTr("Columns"), id: "columns", icon: "columns",
              checked: win.activeModel.viewMode === "columns" },
            { label: qsTr("Gallery"), id: "gallery", icon: "gallery",
              checked: win.activeModel.viewMode === "gallery" } ]
        onTriggered: (index, id) => {
            if (id === "columns") win.activeModel.clearTag()
            win.activeModel.viewMode = id } }
    // Adaptive share sheet (Dec 23): targets are the installed
    // apps that can receive this selection, scanned fresh at
    // open (ShareTargets) -- WhatsApp/Mail/browsers/Files/mime
    // handlers appear only while installed, with their real
    // names and icons; inapplicable apps are absent, never
    // faded. Copy utilities stay below the app rows.
    GlassSharePopover { id: sharePop
        title: win.hasSelection
               ? win.primaryInfo().name || "" : ""
        subtitle: qsTr("Files"); icon: "folder"
        property var sharePaths: []
        function refresh() {
            sharePaths = win.selectedPaths()
            const apps = ShareTargets.targetsFor(
                "files", sharePaths, "", "", "org.glassos.Files.desktop")
            const rows = apps.slice()
            if (rows.length === 0)
                rows.push({ empty: true,
                    label: qsTr("No apps can receive this yet"),
                    detail: qsTr("Install an app like WhatsApp or Mail and it will appear here.") })
            rows.push({ separator: true })
            rows.push({ label: qsTr("Copy"), id: "copy", icon: "copy" })
            rows.push({ label: qsTr("Copy Path"), id: "copypath",
                        icon: "copy" })
            model = rows
        }
        onTriggered: (index, id) => {
            if (id === "copy")
                win.activeModel.copyPaths(sharePaths, false)
            else if (id === "copypath")
                win.activeModel.copyPathText(sharePaths)
            else {
                const r = ShareTargets.shareTo(
                    id, "files", sharePaths, "", "",
                    sharePaths.length > 0
                        ? String(sharePaths[0]).split("/").pop() : "")
                win.showNotice(r.message)
            } } }
    // Group menu, video shape (f-0254): plain labels, check on
    // the current group, Sort By as a submenu. Hidden-files /
    // subfolder toggles live in the More menu, not here.
    GlassContextMenu { id: sortMenu
        model: [
            { label: qsTr("None"), id: "group:none", checked: win.activeModel.groupBy === "none" },
            { separator: true },
            { label: qsTr("Name"), id: "group:name", checked: win.activeModel.groupBy === "name" },
            { label: qsTr("Kind"), id: "group:kind", checked: win.activeModel.groupBy === "kind" },
            { label: qsTr("Date Added"), id: "group:added", checked: win.activeModel.groupBy === "added" },
            { label: qsTr("Date Modified"), id: "group:modified", checked: win.activeModel.groupBy === "modified" },
            { label: qsTr("Size"), id: "group:size", checked: win.activeModel.groupBy === "size" },
            { label: qsTr("Tags"), id: "group:tags", checked: win.activeModel.groupBy === "tags" },
            { separator: true },
            { label: qsTr("Sort By"), id: "sort", submenu: [
                { label: qsTr("Name"), id: "sort:name", checked: win.activeModel.sortKey === "name" },
                { label: qsTr("Date Added"), id: "sort:added", checked: win.activeModel.sortKey === "added" },
                { label: qsTr("Date Modified"), id: "sort:modified", checked: win.activeModel.sortKey === "modified" },
                { label: qsTr("Size"), id: "sort:size", checked: win.activeModel.sortKey === "size" },
                { label: qsTr("Kind"), id: "sort:kind", checked: win.activeModel.sortKey === "kind" } ] },
            { label: qsTr("Ascending"), id: "asc", checked: win.activeModel.sortAscending } ]
        onTriggered: (index, id) => {
            if (id === "asc") win.activeModel.sortAscending = !win.activeModel.sortAscending
            else if (id.indexOf("group:") === 0) win.activeModel.groupBy = id.substring(6)
            else if (id.indexOf("sort:") === 0) win.activeModel.sortKey = id.substring(5) } }
    // File + background context menus (Dec 23 rule): the model
    // is built fresh at open time from the backend's applicable
    // id list (src/contextmenu.*) -- an inapplicable action is
    // absent entirely, never a faded/disabled row. An image
    // shows Open / Open With > real installed apps / Set as
    // Wallpaper > Desktop, Lock Screen and never Browse
    // Archive / Extract Here / Put Back; an archive keeps its
    // archive verbs; read-only/trash/batch selections lose the
    // verbs that cannot act on them.
    function buildFileMenuModel() {
        const paths = win.selectedPaths()
        const ids = win.activeModel.contextMenuIds(paths)
        const labels = {
            "open": { label: qsTr("Open"), shortcut: "Return" },
            "install": { label: qsTr("Install…") },
            "terminal": { label: qsTr("Open Terminal Here") },
            "quicklook": { label: qsTr("Quick Look"),
                           shortcut: "Space" },
            "duplicate": { label: qsTr("Duplicate"),
                           shortcut: "Ctrl+D" },
            "copy": { label: qsTr("Copy"), shortcut: "Ctrl+C" },
            "cut": { label: qsTr("Cut"), shortcut: "Ctrl+X" },
            "rename": { label: qsTr("Rename…"),
                        shortcut: "F2" },
            "info": { label: qsTr("Get Info"),
                      shortcut: "Ctrl+I" },
            "browsearchive": { label: qsTr("Browse Archive…") },
            "extract": { label: qsTr("Extract Here") },
            "compress": { label: qsTr("Compress…") },
            "alias": { label: qsTr("Make Alias") },
            "copypath": { label: qsTr("Copy Path"),
                          shortcut: "Ctrl+Shift+C" },
            "checksum": { label: qsTr("Checksum (SHA-256)…") },
            "batchrename": { label: qsTr("Rename Items…") },
            "putback": { label: qsTr("Put Back") },
            "trash": { label: qsTr("Move to Trash"),
                       shortcut: "Delete", danger: true } }
        const model = []
        for (let i = 0; i < ids.length; ++i) {
            const id = String(ids[i])
            if (id === "separator") { model.push({ separator: true }); continue }
            if (id === "openwith") {
                // Real installed apps for this kind (default
                // checked), then Other… for the full chooser
                // (show-all + always-open-with live there).
                const apps = paths.length > 0
                    ? win.activeModel.openWithApps(paths[0]) : []
                const sub = []
                for (let a = 0; a < apps.length; ++a)
                    sub.push({ label: String(apps[a].name),
                               id: "openwithapp:" + apps[a].id,
                               checked: apps[a].isDefault === true })
                if (sub.length > 0) sub.push({ separator: true })
                sub.push({ label: qsTr("Other…"), id: "openwith" })
                model.push({ label: qsTr("Open With"), id: "openwith",
                             submenu: sub })
                continue
            }
            if (id === "wallpaper") {
                model.push({ label: qsTr("Set as Wallpaper"),
                             id: "wallpaper", submenu: [
                    { label: qsTr("Desktop"),
                      id: "wallpaper:desktop" },
                    { label: qsTr("Lock Screen"),
                      id: "wallpaper:lock" } ] })
                continue
            }
            const entry = labels[id]
            if (entry) {
                const row = { label: entry.label, id: id }
                if (entry.shortcut) row.shortcut = entry.shortcut
                if (entry.danger) row.danger = true
                model.push(row)
            }
        }
        return model
    }
    function buildBgMenuModel() {
        const ids = win.activeModel.backgroundMenuIds(win.tabs.length)
        const sortSub = [
            { label: qsTr("Name"), id: "sort:name", checked: win.activeModel.sortKey === "name" },
            { label: qsTr("Date Added"), id: "sort:added", checked: win.activeModel.sortKey === "added" },
            { label: qsTr("Date Modified"), id: "sort:modified", checked: win.activeModel.sortKey === "modified" },
            { label: qsTr("Size"), id: "sort:size", checked: win.activeModel.sortKey === "size" },
            { label: qsTr("Kind"), id: "sort:kind", checked: win.activeModel.sortKey === "kind" } ]
        const labels = {
            "newfolder": { label: qsTr("New Folder…"),
                           shortcut: "Ctrl+Shift+N" },
            "new": { label: qsTr("+ New"), submenu: [
                { label: qsTr("Folder"), id: "new:folder" },
                { label: qsTr("Text File"), id: "new:text" },
                { label: qsTr("Markdown File"),
                  id: "new:markdown" },
                { label: qsTr("HTML File"), id: "new:html" } ] },
            "paste": { label: qsTr("Paste"), shortcut: "Ctrl+V" },
            "sort": { label: qsTr("Sort By"), submenu: sortSub },
            "inspector": { label: win.inspectorOn
                               ? qsTr("Hide Inspector")
                               : qsTr("Show Inspector"),
                           icon: "info", checked: win.inspectorOn },
            "terminal": { label: qsTr("Open Terminal Here") },
            "undo": { label: qsTr("Undo %1").arg(win.activeModel.undoLabel),
                      shortcut: "Ctrl+Z" },
            "closetab": { label: qsTr("Close Tab"),
                          shortcut: "Ctrl+W" },
            "emptytrash": { label: qsTr("Empty Trash…"),
                            danger: true } }
        const model = []
        for (let i = 0; i < ids.length; ++i) {
            const id = String(ids[i])
            if (id === "separator") { model.push({ separator: true }); continue }
            const entry = labels[id]
            if (!entry) continue
            const row = { label: entry.label, id: id }
            if (entry.icon) row.icon = entry.icon
            if (entry.shortcut) row.shortcut = entry.shortcut
            if (entry.checked !== undefined) row.checked = entry.checked
            if (entry.danger) row.danger = true
            if (entry.submenu) row.submenu = entry.submenu
            model.push(row)
        }
        return model
    }
    // Three-dot More menu (Dec 26): owns Select All, Show
    // Hidden Files, Search Subfolders, Show Second Pane, Go
    // to Folder, Save Search and Find Tags -- removed from
    // right-click so the two menus never duplicate.
    function buildMoreMenuModel() {
        const ids = win.activeModel.moreMenuIds()
        const labels = {
            "selectall": { label: qsTr("Select All"),
                           shortcut: "Ctrl+A" },
            "hidden": { label: qsTr("Show Hidden Files"),
                        checked: win.activeModel.showHidden },
            "recursive": { label: qsTr("Search Subfolders"),
                           checked: win.activeModel.searchRecursive },
            "dual": { label: win.dualPane
                          ? qsTr("Hide Second Pane")
                          : qsTr("Show Second Pane"),
                      shortcut: "Ctrl+\\", checked: win.dualPane },
            "goto": { label: qsTr("Go to Folder…"),
                      shortcut: "Ctrl+Shift+G" },
            "savesearch": { label: win.activeModel.specialMode === "saved"
                                ? qsTr("Edit Saved Search…")
                                : qsTr("Save Search…") },
            "findtags": { label: qsTr("Find Tags on This Computer") } }
        const model = []
        for (let i = 0; i < ids.length; ++i) {
            const id = String(ids[i])
            if (id === "separator") { model.push({ separator: true }); continue }
            const entry = labels[id]
            if (!entry) continue
            const row = { label: entry.label, id: id }
            if (entry.shortcut) row.shortcut = entry.shortcut
            if (entry.checked !== undefined) row.checked = entry.checked
            model.push(row)
        }
        return model
    }
    function openFileMenu(x, y) {
        fileMenu.model = win.buildFileMenuModel()
        fileMenu.openAt(x, y)
    }
    function openBgMenu(x, y) {
        bgMenu.model = win.buildBgMenuModel()
        bgMenu.openAt(x, y)
    }
    GlassContextMenu { id: fileMenu
        onTriggered: (index, id) => win.fileAction(id) }
GlassContextMenu { id: tabMenu
    property int pendingIndex: 0
    model: [
        { label: qsTr("Close Tab"), id: "close" },
        { label: qsTr("Close Other Tabs"), id: "others" },
        { label: qsTr("Close Tabs to the Right"),
          id: "right" } ]
    onTriggered: (index, id) => {
        if (id === "close")
            win.closeTab(tabMenu.pendingIndex)
        else if (id === "others")
            win.closeOtherTabs(tabMenu.pendingIndex)
        else if (id === "right")
            win.closeTabsToRight(tabMenu.pendingIndex) } }
    GlassContextMenu { id: bgMenu
        onTriggered: (index, id) => {
            if (id === "newfolder" || id === "new:folder")
                newFolderSheet.open()
            else if (id.indexOf("new:") === 0) {
                win.activeModel.createFile(id.substring(4))
                win.refreshOtherPane() }
            else if (id === "closetab") win.closeTab(win.activeTab)
            else if (id === "paste") { win.activeModel.pasteHere(); win.refreshOtherPane() }
            else if (id === "inspector") win.inspectorOn = !win.inspectorOn
            else if (id.indexOf("sort:") === 0) win.activeModel.sortKey = id.substring(5)
            else if (id === "terminal") win.activeModel.openTerminalHere()
            else if (id === "undo") { win.activeModel.undoLast(); win.refreshOtherPane() }
            else if (id === "emptytrash") emptyTrashAlert.open() } }
    GlassContextMenu { id: moreMenu
        onTriggered: (index, id) => {
            if (id === "selectall") win.selectAll()
            else if (id === "hidden") win.activeModel.showHidden = !win.activeModel.showHidden
            else if (id === "recursive") win.activeModel.searchRecursive = !win.activeModel.searchRecursive
            else if (id === "dual") win.toggleDualPane()
            else if (id === "goto") goToSheet.open()
            else if (id === "savesearch") {
                if (win.activeModel.specialMode === "saved")
                    savedSearchSheet.openEdit(
                        win.activeModel.activeSavedSearch)
                else savedSearchSheet.openCreate() }
            else if (id === "findtags") win.activeModel.findTagsOnThisComputer() } }
    function selectAll() { activePaneItem.selectAll() }
    function fileAction(id) {
        // batch962 F4: act on selectedPaths() so Columns (paths,
        // no rows) verbs work like every other view.
        const paths = win.selectedPaths()
        if (paths.length === 0) return
        if (id.indexOf("openwithapp:") === 0)
            win.activeModel.openWithPaths(paths,
                                          id.substring(12), false)
        else if (id.indexOf("wallpaper:") === 0)
            win.activeModel.setAsWallpaper(paths[0],
                                           id.substring(10))
        else if (id === "open") win.activePaneItem.openSelected()
        else if (id === "install")
            installSheet.openFor(win.activeModel.appInstallInfo(
                                     selectedPaths()[0]))
        else if (id === "openwith") openWithSheet.openForSelection()
        else if (id === "quicklook") quickLook.open()
        else if (id === "duplicate") win.activeModel.duplicatePaths(paths)
        else if (id === "copy") win.activeModel.copyPaths(paths, false)
        else if (id === "cut") win.activeModel.copyPaths(paths, true)
        else if (id === "rename") renameSheet.open()
        else if (id === "info") inspectorOn = true
        else if (id === "terminal")
            win.activeModel.openTerminalAt(selectedPaths()[0])
        else if (id === "compress") compressSheet.open()
        else if (id === "extract") win.activeModel.extractPath(paths[0])
        else if (id === "browsearchive") archiveSheet.openFor(win.singleArchivePath())
        else if (id === "alias") win.activeModel.makeAlias(paths)
        else if (id === "copypath") win.activeModel.copyPathText(paths)
        else if (id === "checksum") { win.checksum = win.activeModel.checksumPath(paths[0]); checksumSheet.open() }
        else if (id === "batchrename") batchSheet.open()
        else if (id === "putback") win.activeModel.putBackPaths(paths)
        else if (id === "trash") win.activeModel.trashPaths(paths)
        if (id === "duplicate" || id === "extract" || id === "alias"
                || id === "putback" || id === "trash")
            win.refreshOtherPane()
    }
    // ---- Sheets ----
    // Sheet field (batch742, Testing batch739 F2-F10): shared
    // GlassTextField paint grammar copied exactly (radiusField
    // soft rect, 2px appAccent ring + glow, content fill on
    // focus, hover step, disabled tokens, space10 margins) --
    // local only for the focus/selection/key-forward API the
    // shared field does not expose. Same sheets/fields, no
    // invented options (jo hai wahi kro).
    component SheetField: Item {
        id: sf
        property alias text: sfInput.text
        property string placeholder: ""
        property string label: "" // AT name; placeholder is visual
        property string invalidText: ""
        property alias maximumLength: sfInput.maximumLength
        property var keyTarget: null // list Up/Down/Page move (F6)
        property bool attempted: false
        readonly property bool showInvalid:
            sf.invalidText.length > 0
            && (sf.attempted || sf.text.includes("/"))
        readonly property bool hasSelection:
            sfInput.selectionEnd > sfInput.selectionStart
        readonly property bool allSelected: sfInput.text.length > 0
            && sfInput.selectionStart === 0
            && sfInput.selectionEnd === sfInput.text.length
        readonly property bool canPaste: sfInput.canPaste
        signal accepted()
        signal contextRequested(var field, real x, real y)
        signal wheelRequested(real deltaY)
        implicitHeight: Theme.fieldH + (sf.showInvalid ? 18 : 0)
        LayoutMirroring.enabled:
            Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        activeFocusOnTab: sf.enabled
        onActiveFocusChanged: if (activeFocus && sf.enabled)
                                  sfInput.forceActiveFocus()
        transform: Translate { id: shakeT; x: 0 }
        SequentialAnimation {
            id: shakeAnim
            PropertyAnimation { target: shakeT; property: "x"
                                to: -6; duration: 40 }
            PropertyAnimation { target: shakeT; property: "x"
                                to: 6; duration: 60 }
            PropertyAnimation { target: shakeT; property: "x"
                                to: 0; duration: 40 }
        }
        function shake() {
            sf.attempted = true
            if (!Theme.reduceMotion) shakeAnim.restart()
        }
        function focusField() {
            sf.attempted = false
            sfInput.forceActiveFocus()
            sfInput.selectAll()
        }
        function focusCursor() { sfInput.forceActiveFocus() }
        function focusBaseName(isDir) {
            sf.attempted = false
            sfInput.forceActiveFocus()
            const t = sfInput.text
            if (isDir) { sfInput.selectAll(); return }
            const dot = t.lastIndexOf(".")
            if (t.charAt(0) === ".")
                // Dotfile: keep the leading dot unselected so
                // typing never un-hides it (F3).
                sfInput.select(1, dot > 1 ? dot : t.length)
            else
                sfInput.select(0, dot > 0 ? dot : t.length)
        }
        function cut() { sfInput.cut() }
        function copy() { sfInput.copy() }
        function paste() { sfInput.paste() }
        function selectAll() { sfInput.selectAll() }
        function moveKeyTarget(delta) {
            const list = sf.keyTarget
            if (!list || list.count === 0) return
            const next = Math.max(0, Math.min(list.count - 1,
                (list.currentIndex < 0 ? 0 : list.currentIndex)
                + delta))
            list.currentIndex = next
            list.positionViewAtIndex(next, ListView.Contain)
        }
        Rectangle {
            id: fieldRect
            width: parent.width; height: Theme.fieldH
            radius: Theme.radiusField
            color: !sf.enabled ? Theme.disabledCapsule
                 : sfInput.activeFocus ? Theme.content
                 : hoverArea.containsMouse ? Theme.capsuleHover
                                           : Theme.capsule
            border.color: sf.showInvalid ? Theme.dangerText
                : sfInput.activeFocus && sf.enabled
                  ? Theme.appAccent
                  : hoverArea.containsMouse && sf.enabled
                    ? Theme.separator : Theme.hairline
            border.width: sfInput.activeFocus && sf.enabled ? 2 : 1
            // Fill + border snap together at hoverMs (0, instant
            // hover; no RM-longer fade, F10).
            Behavior on color {
                ColorAnimation { duration: Theme.hoverMs } }
            Behavior on border.color {
                ColorAnimation { duration: Theme.hoverMs } }
            Rectangle {
                anchors.fill: parent; anchors.margins: -3
                radius: parent.radius + 3; color: "transparent"
                border.width: 3
                border.color: Qt.rgba(Theme.appAccent.r,
                    Theme.appAccent.g, Theme.appAccent.b, 0.28)
                visible: sfInput.activeFocus && sf.enabled
                    && !sf.showInvalid
                z: -1
            }
            TextInput { id: sfInput; anchors.fill: parent
                anchors.leftMargin: Theme.space10
                anchors.rightMargin: Theme.space10
                verticalAlignment: TextInput.AlignVCenter
                horizontalAlignment: TextInput.AlignLeft
                clip: true; enabled: sf.enabled
                activeFocusOnTab: false
                color: sf.enabled ? Theme.text : Theme.disabledText
                font.family: Theme.font
                font.pixelSize: Theme.fontSize
                selectionColor: Theme.selection
                selectedTextColor: Theme.text
                cursorDelegate: Rectangle {
                    width: 2; color: Theme.appAccent
                    visible: sfInput.activeFocus }
                Accessible.role: Accessible.EditableText
                Accessible.name: sf.label.length > 0 ? sf.label
                                                     : sf.placeholder
                Accessible.description: sf.showInvalid
                    ? sf.invalidText : ""
                Accessible.focusable: sf.enabled
                onAccepted: sf.accepted()
                Keys.onDownPressed: event => {
                    if (sf.keyTarget) { sf.moveKeyTarget(1)
                                        event.accepted = true } }
                Keys.onUpPressed: event => {
                    if (sf.keyTarget) { sf.moveKeyTarget(-1)
                                        event.accepted = true } }
                // No Keys.onHome/End/PageUp/PageDownPressed in
                // QtQuick: any one fails the whole component
                // load. Generic dispatch (shell-degraded fix).
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_PageDown) {
                    if (sf.keyTarget) { sf.moveKeyTarget(10)
                                        event.accepted = true }
                    }
                    else if (event.key === Qt.Key_PageUp) {
                    if (sf.keyTarget) { sf.moveKeyTarget(-10)
                                        event.accepted = true }
                    }
                }
            }
            Text { id: phText
                visible: sfInput.text.length === 0
                anchors.left: parent.left
                anchors.leftMargin: Theme.space10
                anchors.right: parent.right
                anchors.rightMargin: Theme.space10
                horizontalAlignment: Text.AlignLeft
                elide: Text.ElideRight
                anchors.verticalCenter: parent.verticalCenter
                text: sf.placeholder
                color: sf.enabled ? Theme.muted : Theme.disabledText
                font.family: Theme.font
                font.pixelSize: Theme.fontSize }
            // Hover + I-beam over the whole field; right-click
            // Edit menu, middle-click swallowed (no stock
            // primary-selection paste), wheel forwarded to the
            // sheet list where one exists (F8). Left press falls
            // through to the TextInput (click/drag/double-word).
            MouseArea { id: hoverArea; anchors.fill: parent
                hoverEnabled: true
                acceptedButtons: Qt.RightButton | Qt.MiddleButton
                cursorShape: sf.enabled ? Qt.IBeamCursor
                                        : Qt.ArrowCursor
                onPressed: mouse => {
                    mouse.accepted = true
                    if (mouse.button === Qt.RightButton
                            && sf.enabled) {
                        sf.focusCursor()
                        const p = sf.mapToItem(null, mouse.x,
                                               mouse.y)
                        sf.contextRequested(sf, p.x, p.y)
                    }
                }
                onWheel: wheel => {
                    wheel.accepted = true
                    sf.wheelRequested(wheel.angleDelta.y)
                } }
            GlassTooltip {
                text: sf.showInvalid ? sf.invalidText
                    : sfInput.text.length > 0 ? sfInput.text
                                              : sf.placeholder
                shown: hoverArea.containsMouse
                    && (sf.showInvalid || phText.truncated
                        || sfInput.contentWidth
                           > sf.width - 2 * Theme.space10) }
        }
        Text {
            visible: sf.showInvalid
            anchors.top: fieldRect.bottom; anchors.topMargin: 2
            anchors.left: parent.left
            anchors.leftMargin: Theme.space10
            anchors.right: parent.right
            horizontalAlignment: Text.AlignLeft
            elide: Text.ElideRight
            text: sf.invalidText; color: Theme.dangerText
            font.family: Theme.font; font.pixelSize: Theme.subhead
        }
    }
    // Shared sheet footer: Cancel left of the primary verb, right-aligned
    // on one baseline (mac sheet grammar), 8px apart. Small pill
    // (Theme.buttonHSmall, the sheet-footer token), equal widths
    // (default button never narrower than Cancel, 64px floor), capped
    // to the parent width so long/localized labels elide inside the
    // sheet instead of pushing Cancel off-panel (testing424 F2/F5).
    // Return/Enter = default (primary) button wherever focus sits in
    // the footer, Space = focused button (mac sheet grammar, F1).
    // One fire per burst: rapid double-click/double-Return and the
    // exit-fade footer cannot re-fire (F3; GlassSheet also disables
    // its content while fading). The latch re-arms on the next
    // presentation and after 600ms, so a sheet a handler keeps open
    // (Go path validation) can still be retried. Field Return goes
    // through confirm(), never the raw signal, so primaryEnabled
    // and the latch gate it too. Empty label = no button at all:
    // hidden, disabled, AT-ignored, not a Tab stop (F4).
    component SheetButtons: Row {
        id: sb
        property string cancelLabel: qsTr("Cancel")
        property string primaryLabel: ""
        property bool primaryEnabled: true
        signal cancelled()
        signal confirmed()
        signal invalidAttempt()
        // batch962 F3 tryConfirm == confirm(): primaryEnabled
        // check + invalid feedback + one-fire latch (below).
        function tryConfirm() { confirm() }
        spacing: 8
        LayoutMirroring.enabled:
            Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        readonly property bool _hasCancel: sb.cancelLabel.length > 0
        readonly property bool _hasPrimary: sb.primaryLabel.length > 0
        readonly property real _avail: sb.parent && sb.parent.width > 0
            ? Math.max(0, sb.parent.width - sb.anchors.rightMargin * 2)
            : 100000
        readonly property real _btnW: {
            const n = (sb._hasCancel ? 1 : 0) + (sb._hasPrimary ? 1 : 0)
            if (n === 0) return 0
            const cap = Math.max(0, (sb._avail - sb.spacing * (n - 1)) / n)
            return Math.min(cap, Math.max(64, cancelBtn.implicitWidth,
                                          primaryBtn.implicitWidth)) }
        property bool _fired: false
        Timer { id: rearm; interval: 600
                onTriggered: sb._fired = false }
        onVisibleChanged: if (sb.visible) {
                              sb._fired = false; rearm.stop() }
        function _live() {
            if (!sb.enabled || !sb.visible) return false
            let o = 1, it = sb
            while (it) { o *= it.opacity
                         if (o <= 0.01) return false
                         it = it.parent }
            return true }
        function _fire(primary) {
            if (sb._fired || !sb._live()) return
            if (primary ? (!sb.primaryEnabled || !sb._hasPrimary)
                        : !sb._hasCancel) {
                if (primary && sb._hasPrimary) sb.invalidAttempt()
                return }
            sb._fired = true; rearm.restart()
            if (primary) confirmed(); else cancelled() }
        function confirm() {
            if (primaryEnabled) sb._fire(true)
            else if (sb._hasPrimary) invalidAttempt() }
        function cancel() { sb._fire(false) }
        GlassButton { id: cancelBtn; label: sb.cancelLabel; small: true
                      width: sb._btnW
                      visible: sb._hasCancel
                      enabled: sb._hasCancel && sb.opacity > 0.01
                      Accessible.ignored: !sb._hasCancel
                      onClicked: sb.cancel()
                      // BeforeItem: Return/Enter reaches the default
                      // button, not GlassButton's own Return handler.
                      Keys.priority: Keys.BeforeItem
                      Keys.onReturnPressed: event => {
                          event.accepted = true
                          if (!event.isAutoRepeat) sb.confirm() }
                      Keys.onEnterPressed: event => {
                          event.accepted = true
                          if (!event.isAutoRepeat) sb.confirm() } }
        GlassButton { id: primaryBtn; label: sb.primaryLabel
                      primary: true; small: true
                      width: sb._btnW
                      visible: sb._hasPrimary
                      enabled: sb.primaryEnabled && sb._hasPrimary
                               && sb.opacity > 0.01
                      Accessible.ignored: !sb._hasPrimary
                      onClicked: sb.confirm() }
    }
    GlassSheet { id: newFolderSheet; title: qsTr("New Folder")
        sheetWidth: 420
        sheetHeight: 216 + (folderName.showInvalid ? 18 : 0)
        onVisibleChanged: if (visible) { folderName.text = ""
                                         folderName.focusField() }
        Column { spacing: 14; width: parent.width
            Text { width: parent.width; wrapMode: Text.Wrap
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.callout; lineHeight: 1.35
                text: qsTr("In “%1”. Leave empty for “untitled folder”.")
                      .arg(win.folderTitle()) }
            SheetField { id: folderName; width: parent.width
                label: qsTr("Folder name"); maximumLength: 255
                placeholder: win.activeModel.uniqueName(qsTr("untitled folder"))
                invalidText: folderName.text.includes("/")
                    ? qsTr("Folder names can't contain “/”.") : ""
                onContextRequested: (field, x, y) =>
                    win.openSheetEditMenu(field, x, y)
                onAccepted: createFolderBtn.confirm() }
            SheetButtons { id: createFolderBtn; anchors.right: parent.right
                primaryLabel: qsTr("Create")
                primaryEnabled: !folderName.text.includes("/")
                onInvalidAttempt: folderName.shake()
                onCancelled: newFolderSheet.close()
                onConfirmed: {
                    win.activeModel.createFolder(folderName.text.trim().length > 0
                        ? folderName.text.trim() : qsTr("untitled folder"))
                    win.refreshOtherPane()
                    folderName.text = ""; newFolderSheet.close() } } } }
    GlassSheet { id: renameSheet; title: qsTr("Rename")
        sheetWidth: 440
        sheetHeight: 244 + (renameField.showInvalid ? 18 : 0)
        property string original: ""
        property string meta: ""
        property string kind: ""
        property bool isDir: false
        property string targetPath: ""
        onVisibleChanged: if (visible && win.hasSelection) {
            const paths = win.selectedPaths()
            renameSheet.targetPath = paths.length > 0 ? paths[0] : ""
            const m = win.primaryInfo()
            renameSheet.original = m.name ? String(m.name)
                : renameSheet.targetPath.split("/").pop()
            renameSheet.kind = m.kind || ""
            renameSheet.isDir = m.isDir === true
            renameSheet.meta = (m.kind || "") + " · " + (m.size || "")
            renameField.text = renameSheet.original
            renameField.focusBaseName(renameSheet.isDir) }
        Column { spacing: 14; width: parent.width
            Row { width: parent.width; spacing: 12
                FileIcon { width: 44; height: 44
                    anchors.verticalCenter: parent.verticalCenter
                    name: renameSheet.original
                    suffix: renameSheet.original.includes(".")
                        ? renameSheet.original.split(".").pop() : ""
                    kind: renameSheet.kind; isDir: renameSheet.isDir
                    iconSource: win.activeModel.iconUrlFor(
                        renameSheet.original, renameSheet.isDir) }
                Column { width: parent.width - 56; spacing: 2
                    anchors.verticalCenter: parent.verticalCenter
                    Text { width: parent.width; elide: Text.ElideMiddle
                        text: renameSheet.original; color: Theme.text
                        font.family: Theme.font; font.pixelSize: Theme.title3
                        font.weight: Font.DemiBold }
                    Text { text: renameSheet.meta; color: Theme.muted
                        font.family: Theme.font
                        font.pixelSize: Theme.subhead } } }
            SheetField { id: renameField; width: parent.width
                label: qsTr("Name"); maximumLength: 255
                placeholder: qsTr("Name")
                invalidText: renameField.text.includes("/")
                    ? qsTr("Names can't contain “/”.")
                    : renameField.text.trim().length === 0
                      ? qsTr("Enter a name.")
                      : renameField.text.trim() === renameSheet.original
                        ? qsTr("The name is unchanged.") : ""
                onContextRequested: (field, x, y) =>
                    win.openSheetEditMenu(field, x, y)
                onAccepted: renameBtn.confirm() }
            SheetButtons { id: renameBtn; anchors.right: parent.right
                primaryLabel: qsTr("Rename")
                primaryEnabled: renameField.text.trim().length > 0
                    && renameField.text.trim() !== renameSheet.original
                    && !renameField.text.includes("/")
                onInvalidAttempt: renameField.shake()
                onCancelled: renameSheet.close()
                onConfirmed: {
                    win.activeModel.renamePath(
                        win.activePaneItem.primaryPath,
                        renameField.text.trim())
                    win.refreshOtherPane()
                    renameSheet.close() } } } }
    // Downloaded-app install sheet (Dec 26, macOS DMG
    // grammar): app icon, arrow, Applications folder.
    // Drag the app onto Applications, or click Install --
    // both run the same backend install (payload to
    // ~/Applications, .desktop registration the Launcher
    // scans). Success state offers Open/Done; failure
    // keeps the sheet up with the real error.
    GlassSheet { id: installSheet
        title: installSheet.state === "done"
               ? qsTr("%1 is installed").arg(installSheet.appName)
               : qsTr("Install %1").arg(installSheet.appName)
        sheetWidth: 560; sheetHeight: 400
        property var info: ({})
        property string state: "ready" // ready | done | failed
        property string errorText: ""
        readonly property string appName:
            info.name ? String(info.name) : ""
        function openFor(map) {
            installSheet.info = map
            installSheet.state = "ready"
            installSheet.errorText = ""
            appTile.x = appTile.homeX; appTile.y = appTile.homeY
            installSheet.open()
        }
        function doInstall() {
            const res = win.activeModel.installApp(
                            String(installSheet.info.path))
            if (res.ok === true) {
                installSheet.state = "done"
                win.refreshOtherPane()
            } else {
                installSheet.state = "failed"
                installSheet.errorText = String(res.error || "")
                appTile.x = appTile.homeX
                appTile.y = appTile.homeY
            }
        }
        Column { spacing: 16; width: parent.width
            Text { width: parent.width; wrapMode: Text.Wrap
                horizontalAlignment: Text.AlignHCenter
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.callout; lineHeight: 1.35
                text: installSheet.state === "done"
                    ? qsTr("%1 is in Applications and the Launcher.")
                          .arg(installSheet.appName)
                    : installSheet.state === "failed"
                      ? installSheet.errorText
                      : installSheet.info.alreadyInstalled === true
                        ? qsTr("%1 is already in Applications. Drag it there again to replace it with this copy.")
                              .arg(installSheet.appName)
                        : qsTr("Drag %1 to Applications to install it.")
                              .arg(installSheet.appName) }
            Item { id: installStage; width: parent.width
                height: 176
                // Applications target (drop + click fallback).
                Item { id: applicationsTile; width: 128; height: 152
                    x: installStage.width - width - 48; y: 8
                    Rectangle { anchors.fill: parent
                        radius: 24
                        color: dropHover.containsDrag
                               ? Theme.selection : Theme.capsule
                        border.width: dropHover.containsDrag
                                      ? 2 : 1
                        border.color: dropHover.containsDrag
                                      ? Theme.accent : Theme.hairline
                        Behavior on color {
                            ColorAnimation {
                                duration: Theme.fadeMs } } }
                    GlassIcon { anchors.horizontalCenter:
                                    parent.horizontalCenter
                        y: 26; name: "folder"; size: 64
                        color: Theme.accentText }
                    Text { anchors.horizontalCenter:
                               parent.horizontalCenter
                        y: 104; text: qsTr("Applications")
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        font.bold: true }
                    // Hover highlight only; the install
                    // itself is judged by tile overlap on
                    // release (below), so drop-event vs
                    // release ordering can never double-run
                    // or lose it.
                    DropArea { id: dropHover; anchors.fill: parent }
                    MouseArea { anchors.fill: parent
                        enabled: installSheet.state !== "done"
                        cursorShape: Qt.PointingHandCursor
                        onClicked: installSheet.doInstall() } }
                Text { anchors.centerIn: parent; text: "→"
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: 40 }
                // The app, draggable onto Applications.
                Item { id: appTile; width: 128; height: 152
                    readonly property real homeX: 48
                    readonly property real homeY: 8
                    x: homeX; y: homeY; z: 2
                    Drag.active: appDrag.drag.active
                    Drag.hotSpot.x: width / 2
                    Drag.hotSpot.y: height / 2
                    Behavior on x { enabled: !appDrag.drag.active
                        NumberAnimation {
                            duration: Theme.springMs
                            easing.type: Easing.OutCubic } }
                    Behavior on y { enabled: !appDrag.drag.active
                        NumberAnimation {
                            duration: Theme.springMs
                            easing.type: Easing.OutCubic } }
                    Rectangle { anchors.fill: parent; radius: 24
                        color: Theme.capsule
                        border.width: 1
                        border.color: Theme.hairline }
                    Image { anchors.horizontalCenter:
                                parent.horizontalCenter
                        y: 22; width: 72; height: 72
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                        visible: installSheet.info.iconUrl
                                 && String(installSheet.info
                                               .iconUrl).length > 0
                        source: visible
                                ? String(installSheet.info.iconUrl)
                                : "" }
                    GlassIcon { anchors.horizontalCenter:
                                    parent.horizontalCenter
                        y: 26; name: "app-window"; size: 64
                        color: Theme.accentText
                        visible: !(installSheet.info.iconUrl
                            && String(installSheet.info.iconUrl)
                                   .length > 0) }
                    Text { anchors.horizontalCenter:
                               parent.horizontalCenter
                        y: 104; width: parent.width - 12
                        horizontalAlignment: Text.AlignHCenter
                        elide: Text.ElideRight
                        text: installSheet.appName
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        font.bold: true }
                    MouseArea { id: appDrag; anchors.fill: parent
                        enabled: installSheet.state !== "done"
                        cursorShape: Qt.OpenHandCursor
                        drag.target: appTile
                        drag.axis: Drag.XAndYAxis
                        onReleased: {
                            const cx = appTile.x + appTile.width / 2
                            const cy = appTile.y + appTile.height / 2
                            const onTarget =
                                cx >= applicationsTile.x
                                && cx <= applicationsTile.x
                                         + applicationsTile.width
                                && cy >= applicationsTile.y
                                && cy <= applicationsTile.y
                                         + applicationsTile.height
                            if (onTarget
                                    && installSheet.state
                                       !== "done")
                                installSheet.doInstall()
                            if (installSheet.state !== "done") {
                                appTile.x = appTile.homeX
                                appTile.y = appTile.homeY
                            } } } }
                GlassIcon { anchors.horizontalCenter:
                                parent.horizontalCenter
                    y: 8; name: "check"; size: 44
                    color: Theme.accentText
                    visible: installSheet.state === "done" } }
            SheetButtons { anchors.right: parent.right
                cancelLabel: installSheet.state === "done"
                             ? qsTr("Done") : qsTr("Cancel")
                primaryLabel: installSheet.state === "done"
                              ? qsTr("Open")
                              : installSheet.info
                                    .alreadyInstalled === true
                                ? qsTr("Replace")
                                : qsTr("Install")
                onCancelled: installSheet.close()
                onConfirmed: {
                    if (installSheet.state === "done") {
                        win.activeModel.openInstalledApp(
                            String(installSheet.info.path))
                        installSheet.close()
                    } else {
                        installSheet.doInstall()
                    } } } } }
    GlassSheet { id: goToSheet; title: qsTr("Go to Folder")
        sheetWidth: 460
        sheetHeight: 216 + (goToField.showInvalid ? 18 : 0)
        onVisibleChanged: if (visible) { goToField.text = ""
                                         goToField.focusField() }
        Column { spacing: 14; width: parent.width
            Text { width: parent.width; wrapMode: Text.Wrap
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.callout; lineHeight: 1.35
                text: qsTr("Type a path. A file opens its containing folder.") }
            SheetField { id: goToField; width: parent.width
                label: qsTr("Path")
                placeholder: qsTr("~/Documents or /home/…")
                invalidText: goToField.text.trim().length === 0
                    ? qsTr("Enter a path.") : ""
                onContextRequested: (field, x, y) =>
                    win.openSheetEditMenu(field, x, y)
                onAccepted: goToBtn.confirm() }
            SheetButtons { id: goToBtn; anchors.right: parent.right
                primaryLabel: qsTr("Go")
                primaryEnabled: goToField.text.trim().length > 0
                onInvalidAttempt: goToField.shake()
                onCancelled: goToSheet.close()
                onConfirmed: { if (win.activeModel.goToPath(goToField.text))
                                   goToSheet.close() } } } }
    GlassSheet { id: batchSheet; title: qsTr("Rename Items")
        sheetWidth: 480
        sheetHeight: 364 + (batchField.showInvalid ? 18 : 0)
        property int startAt: 1
        onVisibleChanged: if (visible) { batchSheet.startAt = 1
                                         batchField.text = ""
                                         batchField.focusField() }
        function preview() {
            const base = batchField.text.trim() || qsTr("Name")
            let lines = []
            const n = Math.min(3, win.selectedPaths().length)
            const paths = win.selectedPaths()
            for (let i = 0; i < n; ++i) {
                const m = i < win.selectedRows.length
                    ? win.activeModel.infoMap(win.selectedRows[i]) : ({})
                const nm = m.name || String(paths[i] || "").split("/").pop()
                const dot = nm.lastIndexOf(".")
                const ext = (!m.isDir && m.suffix) ? "." + m.suffix
                    : (dot > 0 ? nm.substring(dot) : "")
                lines.push(nm + "  →  " + base + " "
                           + (batchSheet.startAt + i) + ext)
            }
            if (win.selectedPaths().length > 3)
                lines.push(qsTr("…and %1 more")
                           .arg(win.selectedPaths().length - 3))
            return lines.join("\n")
        }
        Column { spacing: 12; width: parent.width
            Text { width: parent.width; wrapMode: Text.Wrap
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.callout; lineHeight: 1.35
                text: win.selectedPaths().length === 1
                    ? qsTr("Renames 1 selected item, keeping its extension. Undo works.")
                    : qsTr("Renames %1 selected items, keeping extensions. Undo works.")
                      .arg(win.selectedPaths().length) }
            SheetField { id: batchField; width: parent.width
                label: qsTr("Name"); maximumLength: 255
                placeholder: qsTr("New name")
                invalidText: batchField.text.includes("/")
                    ? qsTr("Names can't contain “/”.")
                    : batchField.text.trim().length === 0
                      ? qsTr("Enter a name.") : ""
                onContextRequested: (field, x, y) =>
                    win.openSheetEditMenu(field, x, y)
                onAccepted: batchBtn.confirm() }
            Row { spacing: 8
                Text { text: qsTr("Start numbering at")
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.fontSize }
                GlassButton { label: "-"; enabled: batchSheet.startAt > 1
                    onClicked: batchSheet.startAt-- }
                Text { text: batchSheet.startAt
                    anchors.verticalCenter: parent.verticalCenter
                    width: 28; horizontalAlignment: Text.AlignHCenter
                    color: Theme.text; font.family: Theme.monoFont
                    font.pixelSize: Theme.fontSize }
                GlassButton { label: "+"
                    onClicked: batchSheet.startAt++ } }
            Rectangle { width: parent.width; radius: Theme.radiusMedia
                color: Theme.grouped
                height: batchPreview.implicitHeight + 24
                Text { id: batchPreview
                    anchors.left: parent.left; anchors.leftMargin: 14
                    anchors.right: parent.right; anchors.rightMargin: 14
                    anchors.verticalCenter: parent.verticalCenter
                    text: batchSheet.preview(); color: Theme.text
                    font.family: Theme.monoFont
                    font.pixelSize: Theme.callout; lineHeight: 1.45
                    maximumLineCount: 4
                    wrapMode: Text.WrapAnywhere
                    elide: Text.ElideMiddle } }
            SheetButtons { id: batchBtn; anchors.right: parent.right
                primaryLabel: qsTr("Rename")
                primaryEnabled: batchField.text.trim().length > 0
                    && !batchField.text.includes("/")
                onInvalidAttempt: batchField.shake()
                onCancelled: batchSheet.close()
                onConfirmed: {
                    win.activeModel.batchRename(win.selectedPaths(),
                                      batchField.text.trim(),
                                      batchSheet.startAt)
                    win.refreshOtherPane()
                    batchSheet.close() } } } }
    GlassSheet { id: compressSheet; title: qsTr("Compress")
        sheetWidth: 460
        sheetHeight: 284 + (archiveField.showInvalid ? 18 : 0)
        onVisibleChanged: if (visible) {
            if (win.selectedPaths().length === 1) {
                const m = win.selected >= 0
                    ? win.activeModel.infoMap(win.selected) : ({})
                const nm = String(m.name
                    || win.selectedPaths()[0].split("/").pop()
                    || qsTr("Archive"))
                const dot = nm.lastIndexOf(".")
                archiveField.text = (!m.isDir && dot > 0)
                    ? nm.substring(0, dot) : nm
            } else archiveField.text = qsTr("Archive")
            archiveField.focusField() }
        Column { spacing: 12; width: parent.width
            Text { width: parent.width; wrapMode: Text.Wrap
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.callout; lineHeight: 1.35
                text: (win.selectedPaths().length === 1
                       ? qsTr("1 item") : qsTr("%1 items")
                         .arg(win.selectedPaths().length))
                    + (win.activeModel.selectionSummary(win.selectedRows).length > 0
                       ? " · " + win.activeModel.selectionSummary(win.selectedRows)
                       : "")
                    + qsTr(" — creates a .zip in “%1”. Files are stored "
                           + "without recompression, so it may not be "
                           + "much smaller. Undo works.")
                      .arg(win.folderTitle()) }
            Row { width: parent.width; spacing: 8
                LayoutMirroring.enabled:
                    Qt.application.layoutDirection === Qt.RightToLeft
                LayoutMirroring.childrenInherit: true
                SheetField { id: archiveField
                    width: parent.width - 44
                    label: qsTr("Archive name"); maximumLength: 255
                    placeholder: qsTr("Archive name")
                    invalidText: archiveField.text.includes("/")
                        ? qsTr("Names can't contain “/”.")
                        : archiveField.text.trim().length === 0
                          ? qsTr("Enter a name.") : ""
                    onContextRequested: (field, x, y) =>
                        win.openSheetEditMenu(field, x, y)
                    onAccepted: compressBtn.confirm() }
                Text { text: ".zip"; anchors.verticalCenter: parent.verticalCenter
                    color: Theme.muted; font.family: Theme.monoFont
                    font.pixelSize: Theme.fontSize } }
            SheetButtons { id: compressBtn; anchors.right: parent.right
                primaryLabel: qsTr("Compress")
                primaryEnabled: archiveField.text.trim().length > 0
                    && !archiveField.text.includes("/")
                onInvalidAttempt: archiveField.shake()
                onCancelled: compressSheet.close()
                onConfirmed: {
                    win.activeModel.compressPathsAs(win.selectedPaths(),
                                          archiveField.text.trim())
                    win.refreshOtherPane()
                    compressSheet.close() } } } }
    // Browse Archive: the archive's entries as an indented
    // tree, without extracting (backend archiveListing).
    // Traversal entries are flagged unsafe in place and block
    // Extract, exactly as extractPath would refuse them;
    // Esc closes (GlassSheet grammar).
    GlassSheet { id: archiveSheet; title: qsTr("Browse Archive")
        sheetWidth: 560; sheetHeight: 520
        property string archivePath: ""
        property string archiveName: ""
        property var entries: []
        property int total: 0
        property bool truncated: false
        property int unsafeCount: 0
        property string listingError: ""
        function openFor(path) {
            if (!path) return
            archivePath = path
            archiveName = path.split("/").pop()
            const listing = win.activeModel.archiveListing(path)
            entries = listing.entries || []
            total = listing.total || 0
            truncated = listing.truncated === true
            unsafeCount = listing.unsafeCount || 0
            listingError = listing.error || ""
            open()
            archiveList.currentIndex = entries.length > 0 ? 0 : -1
            archiveList.forceActiveFocus()
        }
        function countLine() {
            if (listingError.length > 0) return listingError
            let line = total === 1 ? qsTr("1 item")
                                   : qsTr("%1 items").arg(total)
            if (truncated)
                line += qsTr(" · showing the first %1")
                        .arg(entries.length)
            if (unsafeCount > 0)
                line += qsTr(" · %1 unsafe path — Extract unavailable")
                        .arg(unsafeCount)
            return line
        }
        Column { spacing: 12; width: parent.width
            Row { width: parent.width; spacing: 12
                FileIcon { width: 44; height: 44
                    anchors.verticalCenter: parent.verticalCenter
                    name: archiveSheet.archiveName; suffix: ""
                    kind: "Archive"; isDir: false
                    iconSource: win.activeModel.iconUrlFor(
                        archiveSheet.archiveName, false) }
                Column { width: parent.width - 56; spacing: 2
                    anchors.verticalCenter: parent.verticalCenter
                    Text { width: parent.width; elide: Text.ElideMiddle
                        text: archiveSheet.archiveName
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.title3
                        font.weight: Font.DemiBold }
                    Text { width: parent.width; elide: Text.ElideRight
                        text: archiveSheet.countLine()
                        color: archiveSheet.unsafeCount > 0
                               || archiveSheet.listingError.length > 0
                               ? Theme.dangerText : Theme.muted
                        font.family: Theme.font
                        font.pixelSize: Theme.subhead } } }
            Rectangle { width: parent.width
                // Flexible like the Open With list: a fixed
                // height clipped the footer at minimum window
                // height.
                height: Math.max(120, Math.min(340, win.height - 300))
                radius: Theme.radiusMedia
                color: Theme.grouped; clip: true
                ListView { id: archiveList; anchors.fill: parent
                    anchors.margins: 6; clip: true
                    model: archiveSheet.entries
                    keyNavigationEnabled: true
                    activeFocusOnTab: true
                    Keys.onEscapePressed: archiveSheet.close()
                    delegate: Rectangle { id: archiveRow
                        required property int index
                        required property var modelData
                        readonly property var view: ListView.view
                        readonly property string baseName:
                            String(archiveRow.modelData.name || "")
                                .split("/").pop()
                        width: archiveRow.view.width; height: 26
                        radius: Theme.radiusRow
                        color: archiveRow.view.currentIndex
                               === archiveRow.index
                               ? Theme.selection
                               : archiveArea.containsMouse
                                 ? Theme.hover : "transparent"
                        Behavior on color { ColorAnimation {
                            duration: Theme.hoverMs } }
                        Accessible.role: Accessible.ListItem
                        Accessible.name:
                            String(archiveRow.modelData.name || "")
                        Accessible.selected:
                            archiveRow.view.currentIndex
                            === archiveRow.index
                        Accessible.onPressAction:
                            archiveRow.view.currentIndex
                                = archiveRow.index
                        Row { anchors.fill: parent
                            anchors.leftMargin: 8
                                + Math.min(
                                      archiveRow.modelData.depth || 0,
                                      12) * 16
                            anchors.rightMargin: 10; spacing: 7
                            FileIcon { width: 18; height: 18
                                anchors.verticalCenter:
                                    parent.verticalCenter
                                name: archiveRow.baseName
                                suffix: archiveRow.baseName
                                            .includes(".")
                                        ? archiveRow.baseName
                                              .split(".").pop() : ""
                                kind: ""
                                isDir: archiveRow.modelData.dir
                                       === true }
                            Text {
                                width: parent.width
                                       - (archiveRow.modelData.unsafe
                                              ? unsafeTag.width + 32
                                              : 25)
                                anchors.verticalCenter:
                                    parent.verticalCenter
                                elide: Text.ElideMiddle
                                text: archiveRow.modelData.unsafe
                                      ? String(archiveRow.modelData
                                                   .name || "")
                                      : archiveRow.baseName
                                color: archiveRow.modelData.unsafe
                                       ? Theme.dangerText : Theme.text
                                font.family: Theme.font
                                font.pixelSize: Theme.fontSize }
                            Text { id: unsafeTag
                                visible: archiveRow.modelData.unsafe
                                         === true
                                anchors.verticalCenter:
                                    parent.verticalCenter
                                text: qsTr("unsafe path")
                                color: Theme.dangerText
                                font.family: Theme.font
                                font.pixelSize: Theme.subhead } }
                        MouseArea { id: archiveArea
                            anchors.fill: parent; hoverEnabled: true
                            onClicked: {
                                archiveRow.view.currentIndex
                                    = archiveRow.index
                                archiveRow.view.forceActiveFocus()
                            } } } }
                Text { anchors.centerIn: parent
                    width: parent.width - 40
                    visible: archiveSheet.entries.length === 0
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap; color: Theme.muted
                    font.family: Theme.font
                    font.pixelSize: Theme.callout; lineHeight: 1.35
                    text: archiveSheet.listingError.length > 0
                          ? archiveSheet.listingError
                          : qsTr("This archive is empty.") } }
            SheetButtons { anchors.right: parent.right
                cancelLabel: qsTr("Close")
                primaryLabel: qsTr("Extract")
                primaryEnabled: archiveSheet.listingError.length === 0
                    && archiveSheet.unsafeCount === 0
                    && archiveSheet.total > 0
                onCancelled: archiveSheet.close()
                onConfirmed: {
                    win.activeModel.extractPath(
                        archiveSheet.archivePath)
                    win.refreshOtherPane()
                    archiveSheet.close() } } } }
    // Saved search sheet (Finder smart-folder grammar): criteria
    // rows with popup buttons, scope named up front, limits stated
    // plainly — name/kind/date/size/tag only, no content search
    // (there is no Spotlight index), minimum size excludes folders.
    GlassSheet { id: savedSearchSheet
        title: savedSearchSheet.editingName.length > 0
               ? qsTr("Edit Saved Search") : qsTr("Save Search")
        sheetWidth: 520
        sheetHeight: 580 + (savedNameField.showInvalid ? 18 : 0)
        property string editingName: ""
        property string kind: ""
        property int modifiedDays: 0
        property double minSizeBytes: 0
        property bool recursive: true
        property string scopeLabel: ""
        onVisibleChanged: if (visible) savedNameField.focusField()
        readonly property bool hasCriterion:
            savedQueryField.text.trim().length > 0
            || savedSearchSheet.kind.length > 0
            || savedSearchSheet.modifiedDays > 0
            || savedSearchSheet.minSizeBytes > 0
            || savedTagField.text.trim().length > 0
        function kindLabel() {
            const labels = { "": qsTr("Any kind"),
                "folder": qsTr("Folders"), "image": qsTr("Images"),
                "document": qsTr("Documents"), "audio": qsTr("Audio"),
                "video": qsTr("Video"), "archive": qsTr("Archives"),
                "code": qsTr("Code"), "other": qsTr("Other kinds") }
            return labels[savedSearchSheet.kind] || qsTr("Any kind")
        }
        function daysLabel() {
            if (savedSearchSheet.modifiedDays === 1)
                return qsTr("Last 24 hours")
            if (savedSearchSheet.modifiedDays > 1)
                return qsTr("Last %1 days")
                           .arg(savedSearchSheet.modifiedDays)
            return qsTr("Any time")
        }
        function sizeLabel() {
            const mb = savedSearchSheet.minSizeBytes / 1048576
            if (mb >= 1024) return qsTr("At least 1 GB")
            if (mb > 0) return qsTr("At least %1 MB").arg(mb)
            return qsTr("Any size")
        }
        function openCreate() {
            editingName = ""
            scopeLabel = win.folderTitle()
            savedNameField.text = win.activeModel.filter
            savedQueryField.text = win.activeModel.filter
            kind = ""; modifiedDays = 0; minSizeBytes = 0
            savedTagField.text = ""
            recursive = win.activeModel.filter.length > 0
                        ? win.activeModel.searchRecursive : true
            open()
            savedNameField.focusField()
        }
        function openEdit(name) {
            const m = win.activeModel.savedSearch(name)
            if (!m || !m.name) return
            editingName = String(m.name)
            scopeLabel = String(m.scope || "")
            savedNameField.text = String(m.name)
            savedQueryField.text = String(m.query || "")
            kind = String(m.kind || "")
            modifiedDays = Number(m.modifiedDays || 0)
            minSizeBytes = Number(m.minSizeBytes || 0)
            savedTagField.text = String(m.tag || "")
            recursive = m.recursive !== false
            open()
            savedNameField.focusField()
        }
        component CriteriaButton: Rectangle {
            id: critBtn
            property string label: ""
            signal clicked()
            width: critText.implicitWidth + 44; height: Theme.buttonH
            radius: Theme.radiusButton
            activeFocusOnTab: true
            Keys.onSpacePressed: clicked()
            Keys.onReturnPressed: clicked()
            Keys.onEnterPressed: clicked()
            color: critArea.pressed ? Theme.selection
                 : critArea.containsMouse ? Theme.capsuleHover
                                          : Theme.capsule
            Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
            border.color: critBtn.activeFocus ? Theme.focusRing
                                              : Theme.hairline
            border.width: critBtn.activeFocus ? 1 : 1
            Text { id: critText; anchors.left: parent.left
                anchors.leftMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                text: critBtn.label; color: Theme.text
                font.family: Theme.font; font.pixelSize: Theme.fontSize
                font.weight: Font.DemiBold }
            GlassIcon { name: "chevron-down"; width: 11; height: 11
                anchors.right: parent.right; anchors.rightMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.muted }
            MouseArea { id: critArea; anchors.fill: parent
                hoverEnabled: true; onClicked: critBtn.clicked() }
            Accessible.role: Accessible.Button
            Accessible.name: critBtn.label
            Accessible.onPressAction: critBtn.clicked()
        }
        component CriteriaRow: Row {
            property string label: ""
            spacing: 10; width: parent ? parent.width : 480
            LayoutMirroring.enabled:
                Qt.application.layoutDirection === Qt.RightToLeft
            LayoutMirroring.childrenInherit: true
            Text { width: 128; text: parent.label
                anchors.verticalCenter: parent.verticalCenter
                horizontalAlignment: LayoutMirroring.enabled
                    ? Text.AlignLeft : Text.AlignRight
                elide: Text.ElideRight
                color: Theme.text; font.family: Theme.font
                font.pixelSize: Theme.fontSize }
        }
        Column { spacing: 10; width: parent.width
            Text { width: parent.width; wrapMode: Text.Wrap
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.callout; lineHeight: 1.35
                text: savedSearchSheet.editingName.length > 0
                      ? qsTr("Searches in %1. Results update live — nothing is copied or indexed.")
                            .arg(savedSearchSheet.scopeLabel)
                      : qsTr("Searches in “%1” and appears in the sidebar. Results update live — nothing is copied or indexed.")
                            .arg(savedSearchSheet.scopeLabel) }
            CriteriaRow { label: qsTr("Name")
                SheetField { id: savedNameField
                    width: parent.width - 138
                    label: qsTr("Name"); maximumLength: 255
                    placeholder: qsTr("e.g. Big PDFs")
                    invalidText: savedNameField.text.includes("/")
                        ? qsTr("Names can't contain “/”.")
                        : savedNameField.text.trim().length === 0
                          ? qsTr("Enter a name.")
                          : !savedSearchSheet.hasCriterion
                            ? qsTr("Add at least one criterion.")
                            : ""
                    onContextRequested: (field, x, y) =>
                        win.openSheetEditMenu(field, x, y)
                    onAccepted: savedSearchBtn.confirm() } }
            CriteriaRow { label: qsTr("Name contains")
                SheetField { id: savedQueryField
                    width: parent.width - 138
                    label: qsTr("Name contains")
                    placeholder: qsTr("Optional")
                    onContextRequested: (field, x, y) =>
                        win.openSheetEditMenu(field, x, y)
                    onAccepted: savedSearchBtn.confirm() } }
            CriteriaRow { label: qsTr("Kind")
                CriteriaButton { id: savedKindBtn
                    label: savedSearchSheet.kindLabel()
                    onClicked: {
                        const p = savedKindBtn.mapToItem(
                            null, 0, savedKindBtn.height)
                        savedKindMenu.openAt(p.x, p.y + 6) } } }
            CriteriaRow { label: qsTr("Modified")
                CriteriaButton { id: savedDaysBtn
                    label: savedSearchSheet.daysLabel()
                    onClicked: {
                        const p = savedDaysBtn.mapToItem(
                            null, 0, savedDaysBtn.height)
                        savedDaysMenu.openAt(p.x, p.y + 6) } } }
            CriteriaRow { label: qsTr("Size")
                CriteriaButton { id: savedSizeBtn
                    label: savedSearchSheet.sizeLabel()
                    onClicked: {
                        const p = savedSizeBtn.mapToItem(
                            null, 0, savedSizeBtn.height)
                        savedSizeMenu.openAt(p.x, p.y + 6) } } }
            CriteriaRow { label: qsTr("Tag")
                SheetField { id: savedTagField
                    width: parent.width - 138
                    label: qsTr("Tag")
                    placeholder: win.activeModel.allTags.length > 0
                        ? qsTr("Exact tag, e.g. %1")
                              .arg(win.activeModel.allTags[0])
                        : qsTr("Exact tag name (optional)")
                    onContextRequested: (field, x, y) =>
                        win.openSheetEditMenu(field, x, y)
                    onAccepted: savedSearchBtn.confirm() } }
            CriteriaRow { label: ""
                Row { spacing: 10
                    GlassToggle { id: savedRecursiveToggle
                        label: qsTr("Include subfolders")
                        on: savedSearchSheet.recursive
                        onToggled: value =>
                            savedSearchSheet.recursive = value }
                    Text { text: qsTr("Include subfolders")
                        anchors.verticalCenter: parent.verticalCenter
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize } } }
            Text { width: parent.width; wrapMode: Text.Wrap
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.subhead; lineHeight: 1.35
                text: qsTr("Matches name, kind, date, size and tag only — file contents are not searched. A minimum size excludes folders.") }
            SheetButtons { id: savedSearchBtn
                anchors.right: parent.right
                primaryLabel: savedSearchSheet.editingName.length > 0
                              ? qsTr("Save") : qsTr("Save Search")
                primaryEnabled:
                    savedNameField.text.trim().length > 0
                    && !savedNameField.text.includes("/")
                    && savedSearchSheet.hasCriterion
                onInvalidAttempt: savedNameField.shake()
                onCancelled: savedSearchSheet.close()
                onConfirmed: {
                    const name = savedNameField.text.trim()
                    const ok = savedSearchSheet.editingName.length > 0
                        ? win.activeModel.updateSavedSearch(
                              savedSearchSheet.editingName, name,
                              savedQueryField.text.trim(),
                              savedSearchSheet.kind,
                              savedSearchSheet.modifiedDays,
                              savedSearchSheet.minSizeBytes,
                              savedTagField.text.trim(),
                              savedSearchSheet.recursive)
                        : win.activeModel.saveSearch(
                              name, savedQueryField.text.trim(),
                              savedSearchSheet.kind,
                              savedSearchSheet.modifiedDays,
                              savedSearchSheet.minSizeBytes,
                              savedTagField.text.trim(),
                              savedSearchSheet.recursive)
                    if (ok) {
                        savedSearchSheet.close()
                        // Finder opens the smart folder you just
                        // made, so the criteria prove themselves.
                        if (savedSearchSheet.editingName.length === 0)
                            win.activeModel.showSavedSearch(name)
                    } } } } }
    GlassContextMenu { id: savedKindMenu
        model: [
            { label: qsTr("Any kind"), id: "",
              checked: savedSearchSheet.kind === "" },
            { label: qsTr("Folders"), id: "folder",
              checked: savedSearchSheet.kind === "folder" },
            { label: qsTr("Images"), id: "image",
              checked: savedSearchSheet.kind === "image" },
            { label: qsTr("Documents"), id: "document",
              checked: savedSearchSheet.kind === "document" },
            { label: qsTr("Audio"), id: "audio",
              checked: savedSearchSheet.kind === "audio" },
            { label: qsTr("Video"), id: "video",
              checked: savedSearchSheet.kind === "video" },
            { label: qsTr("Archives"), id: "archive",
              checked: savedSearchSheet.kind === "archive" },
            { label: qsTr("Code"), id: "code",
              checked: savedSearchSheet.kind === "code" },
            { label: qsTr("Other kinds"), id: "other",
              checked: savedSearchSheet.kind === "other" } ]
        onTriggered: (index, id) => savedSearchSheet.kind = id }
    GlassContextMenu { id: savedDaysMenu
        model: [
            { label: qsTr("Any time"), id: "0",
              checked: savedSearchSheet.modifiedDays === 0 },
            { label: qsTr("Last 24 hours"), id: "1",
              checked: savedSearchSheet.modifiedDays === 1 },
            { label: qsTr("Last 7 days"), id: "7",
              checked: savedSearchSheet.modifiedDays === 7 },
            { label: qsTr("Last 30 days"), id: "30",
              checked: savedSearchSheet.modifiedDays === 30 },
            { label: qsTr("Last 365 days"), id: "365",
              checked: savedSearchSheet.modifiedDays === 365 } ]
        onTriggered: (index, id) =>
            savedSearchSheet.modifiedDays = Number(id) }
    GlassContextMenu { id: savedSizeMenu
        model: [
            { label: qsTr("Any size"), id: "0",
              checked: savedSearchSheet.minSizeBytes === 0 },
            { label: qsTr("At least 1 MB"), id: "1048576",
              checked: savedSearchSheet.minSizeBytes === 1048576 },
            { label: qsTr("At least 10 MB"), id: "10485760",
              checked: savedSearchSheet.minSizeBytes === 10485760 },
            { label: qsTr("At least 100 MB"), id: "104857600",
              checked: savedSearchSheet.minSizeBytes === 104857600 },
            { label: qsTr("At least 1 GB"), id: "1073741824",
              checked: savedSearchSheet.minSizeBytes === 1073741824 } ]
        onTriggered: (index, id) =>
            savedSearchSheet.minSizeBytes = Number(id) }
    // Open With chooser (Finder grammar): recommended apps for the
    // kind first with the current default marked, optional "show
    // all applications", filter, and "always open with" which
    // records the real mimeapps.list default. Arrows + Return in
    // the list, double-click opens, Esc cancels (sheet grammar).
    GlassSheet { id: openWithSheet; title: qsTr("Open With")
        sheetWidth: 480; sheetHeight: 548
        property var paths: []
        property var recommended: []
        property var allApps: []
        property bool showAll: false
        property bool always: false
        property bool sameKind: true
        property string fileName: ""
        property string kindLine: ""
        property string filterText: ""
        readonly property var shownApps: {
            const src = showAll ? allApps : recommended
            const q = filterText.trim().toLowerCase()
            if (q.length === 0) return src
            return src.filter(a => String(a.name).toLowerCase().includes(q)
                                   || String(a.comment || "")
                                          .toLowerCase().includes(q))
        }
        function openForSelection() {
            if (win.selectedPaths().length === 0) return
            paths = win.selectedPaths()
            const m = win.selected >= 0
                ? win.activeModel.infoMap(win.selected)
                : ({ name: String(paths[0]).split("/").pop(),
                     kind: "", mime: "" })
            fileName = paths.length === 1 ? String(m.name || "")
                       : qsTr("%1 items").arg(paths.length)
            kindLine = String(m.kind || "")
            sameKind = true
            for (let i = 1; i < win.selectedRows.length; ++i)
                if (win.activeModel.infoMap(win.selectedRows[i]).mime
                        !== m.mime)
                    sameKind = false
            if (win.selected < 0 && paths.length > 1)
                sameKind = false // Columns: kind unknown per path
            recommended = win.activeModel.openWithApps(paths[0])
            allApps = []
            showAll = false; always = false; filterText = ""
            openWithFilter.text = ""
            open()
            resetChoice()
            // Filter is the type-ahead surface (F6): typing
            // filters at once, Up/Down move the list from it.
            openWithFilter.focusField()
        }
        function resetChoice() {
            let idx = 0
            for (let i = 0; i < shownApps.length; ++i)
                if (shownApps[i].isDefault) { idx = i; break }
            appList.currentIndex = shownApps.length > 0 ? idx : -1
            // Never steal focus from the filter field (F6).
        }
        function confirmChoice() {
            if (appList.currentIndex < 0
                    || appList.currentIndex >= shownApps.length) return
            const app = shownApps[appList.currentIndex]
            if (win.activeModel.openWithPaths(paths, app.id,
                                              always && sameKind))
                close()
        }
        onShowAllChanged: {
            if (showAll && allApps.length === 0 && paths.length > 0)
                allApps = win.activeModel.allOpenWithApps(paths[0])
            if (visible) resetChoice()
        }
        onFilterTextChanged: if (visible) resetChoice()
        Column { spacing: 12; width: parent.width
            Row { width: parent.width; spacing: 12
                FileIcon { width: 44; height: 44
                    anchors.verticalCenter: parent.verticalCenter
                    name: openWithSheet.fileName; suffix: ""
                    kind: openWithSheet.kindLine; isDir: false
                    iconSource: win.activeModel.iconUrlFor(
                        openWithSheet.fileName, false) }
                Column { width: parent.width - 56; spacing: 2
                    anchors.verticalCenter: parent.verticalCenter
                    Text { width: parent.width; elide: Text.ElideMiddle
                        text: openWithSheet.fileName; color: Theme.text
                        font.family: Theme.font; font.pixelSize: Theme.title3
                        font.weight: Font.DemiBold }
                    Text { width: parent.width; elide: Text.ElideRight
                        text: openWithSheet.kindLine
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.subhead } } }
            SheetField { id: openWithFilter; width: parent.width
                label: qsTr("Filter applications")
                placeholder: qsTr("Filter applications")
                keyTarget: appList
                onTextChanged: openWithSheet.filterText = text
                onContextRequested: (field, x, y) =>
                    win.openSheetEditMenu(field, x, y)
                onWheelRequested: deltaY => {
                    const maxY = Math.max(0,
                        appList.contentHeight - appList.height)
                    appList.contentY = Math.max(0, Math.min(maxY,
                        appList.contentY - deltaY / 2)) }
                onAccepted: openWithSheet.confirmChoice() }
            Rectangle { width: parent.width
                // Flexible: fixed 252 clipped the Open/Cancel row
                // off the sheet at minimum window height.
                height: Math.max(120, Math.min(252, win.height - 428))
                radius: Theme.radiusMedia
                color: Theme.grouped; clip: true
                ListView { id: appList; anchors.fill: parent
                    property var sheet: openWithSheet
                    anchors.margins: 6; clip: true
                    model: openWithSheet.shownApps
                    keyNavigationEnabled: true
                    Keys.onReturnPressed: openWithSheet.confirmChoice()
                    Keys.onEnterPressed: openWithSheet.confirmChoice()
                    delegate: Rectangle { id: appRow
                        required property int index
                        required property var modelData
                        readonly property var view: ListView.view
                        width: appRow.view.width; height: 48
                        radius: Theme.radiusRow
                        color: appRow.view.currentIndex === appRow.index
                               ? (appArea.pressed || appArea.containsMouse
                                  ? Qt.rgba(Theme.accent.r, Theme.accent.g,
                                            Theme.accent.b, 0.38)
                                  : Theme.selection)
                               : appArea.pressed
                                 ? Theme.sidebarSelection
                                 : appArea.containsMouse ? Theme.hover
                                                         : "transparent"
                        Behavior on color { ColorAnimation {
                            duration: Theme.hoverMs } }
                        Accessible.role: Accessible.ListItem
                        Accessible.name: appRow.modelData.name || ""
                        Accessible.selected:
                            appRow.view.currentIndex === appRow.index
                        Accessible.onPressAction:
                            appRow.view.currentIndex = appRow.index
                        Row { anchors.fill: parent
                            anchors.leftMargin: 8; anchors.rightMargin: 10
                            spacing: 10
                            // Real app artwork (icon-theme or the
                            // desktop entry's own icon file) when
                            // the model resolved one; the drawn
                            // initial tile is only the fallback
                            // for an app the theme has nothing
                            // for, or artwork that fails to load.
                            Rectangle { width: 34; height: 34
                                radius: Theme.radiusRow
                                anchors.verticalCenter: parent.verticalCenter
                                color: appIcon.status === Image.Ready
                                       ? "transparent" : Theme.capsule
                                border.color: Theme.hairline
                                border.width: appIcon.status === Image.Ready
                                              ? 0 : 1
                                Image { id: appIcon
                                    anchors.fill: parent
                                    source: appRow.modelData.iconUrl || ""
                                    asynchronous: true; cache: true
                                    fillMode: Image.PreserveAspectFit
                                    sourceSize.width: 68
                                    sourceSize.height: 68 }
                                Text { anchors.centerIn: parent
                                    visible: appIcon.status !== Image.Ready
                                    text: String(appRow.modelData.name || "?")
                                              .charAt(0).toUpperCase()
                                    color: Theme.accentText
                                    font.family: Theme.font
                                    font.pixelSize: Theme.title3
                                    font.weight: Font.DemiBold } }
                            Column { width: parent.width - 68; spacing: 1
                                anchors.verticalCenter: parent.verticalCenter
                                Text { width: parent.width
                                    elide: Text.ElideRight
                                    text: appRow.modelData.name || ""
                                    color: Theme.text
                                    font.family: Theme.font
                                    font.pixelSize: Theme.fontSize }
                                Text { width: parent.width
                                    elide: Text.ElideRight
                                    visible: text.length > 0
                                    text: appRow.modelData.isDefault
                                          ? qsTr("Default for this kind")
                                          : (appRow.modelData.terminal
                                             ? qsTr("Runs in a terminal")
                                             : String(appRow.modelData.comment || ""))
                                    color: appRow.modelData.isDefault
                                           ? Theme.accentText : Theme.muted
                                    font.family: Theme.font
                                    font.pixelSize: Theme.subhead } }
                            GlassIcon { name: "check"; width: 14; height: 14
                                anchors.verticalCenter: parent.verticalCenter
                                visible: appRow.view.currentIndex === appRow.index
                                color: Theme.accentText } }
                        MouseArea { id: appArea; anchors.fill: parent
                            hoverEnabled: true
                            onClicked: { appRow.view.currentIndex = appRow.index
                                         appRow.view.forceActiveFocus() }
                            onDoubleClicked: {
                                appRow.view.currentIndex = appRow.index
                                appRow.view.sheet.confirmChoice() } } } }
                Text { anchors.centerIn: parent; width: parent.width - 40
                    visible: openWithSheet.shownApps.length === 0
                    horizontalAlignment: Text.AlignHCenter
                    wrapMode: Text.Wrap; color: Theme.muted
                    font.family: Theme.font; font.pixelSize: Theme.callout
                    lineHeight: 1.35
                    text: openWithSheet.filterText.trim().length > 0
                          ? qsTr("No application matches the filter.")
                          : qsTr("No installed application declares it "
                                 + "can open this kind of file. Show "
                                 + "all applications to choose one "
                                 + "anyway.") } }
            Row { width: parent.width; spacing: 8
                GlassToggle { id: showAllToggle
                    anchors.verticalCenter: parent.verticalCenter
                    label: qsTr("Show all applications")
                    on: openWithSheet.showAll
                    onToggled: value => openWithSheet.showAll = value }
                Text { text: qsTr("Show all applications")
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.fontSize } }
            Row { width: parent.width; spacing: 8
                visible: openWithSheet.sameKind
                GlassToggle { id: alwaysToggle
                    anchors.verticalCenter: parent.verticalCenter
                    label: qsTr("Always open with")
                    on: openWithSheet.always
                    onToggled: value => openWithSheet.always = value }
                Text { anchors.verticalCenter: parent.verticalCenter
                    width: parent.width - 60; elide: Text.ElideRight
                    text: appList.currentIndex >= 0
                          ? qsTr("Always open this kind with %1")
                                .arg(openWithSheet.shownApps[appList.currentIndex].name)
                          : qsTr("Always open this kind with the chosen app")
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.fontSize } }
            SheetButtons { anchors.right: parent.right
                primaryLabel: qsTr("Open")
                primaryEnabled: appList.currentIndex >= 0
                onCancelled: openWithSheet.close()
                onConfirmed: openWithSheet.confirmChoice() } } }
    GlassContextMenu { id: sheetEditMenu
        property var targetField: null
        onTriggered: (index, id) => {
            const f = sheetEditMenu.targetField
            if (!f) return
            if (id === "cut") f.cut()
            else if (id === "copy") f.copy()
            else if (id === "paste") f.paste()
            else if (id === "select-all") f.selectAll()
            f.focusCursor()
        } }
    GlassSheet { id: checksumSheet; title: qsTr("Checksum")
        sheetWidth: 520; sheetHeight: 240
        Column { spacing: 10; width: parent.width
            Text { width: parent.width; elide: Text.ElideMiddle
                color: Theme.text; font.family: Theme.font
                font.pixelSize: Theme.fontSize; font.weight: Font.DemiBold
                text: win.checksum ? (win.checksum.name || "") : "" }
            Text { width: parent.width; wrapMode: Text.WrapAnywhere
                color: Theme.muted; font.family: Theme.monoFont
                font.pixelSize: Theme.callout; lineHeight: 1.4
                text: win.checksum ? (win.checksum.error
                    || ("SHA-256  " + win.checksum.sha256 + "\n"
                        + win.checksum.size)) : "" }
            Row { spacing: 8; anchors.right: parent.right
                GlassButton { label: qsTr("Copy")
                    enabled: win.checksum !== null && !win.checksum.error
                    onClicked: win.activeModel.copyPathText([win.checksum.sha256]) }
                GlassButton { label: qsTr("Done"); primary: true
                    onClicked: checksumSheet.close() } } } }
    GlassAlert { id: emptyTrashAlert
        title: qsTr("Empty Trash?")
        message: win.activeModel.count === 1
            ? qsTr("1 item will be permanently deleted. This cannot be undone.")
            : qsTr("%1 items will be permanently deleted. This cannot be undone.").arg(win.activeModel.count)
        confirmLabel: qsTr("Empty Trash"); destructive: true
        onConfirmed: { win.activeModel.emptyTrash(); win.refreshOtherPane() } }
    GlassAlert { id: deleteSavedAlert
        title: qsTr("Delete Saved Search?")
        message: qsTr("“%1” will be removed from the sidebar. No files will be deleted.")
                     .arg(win.pendingDeleteSaved)
        confirmLabel: qsTr("Delete"); destructive: true
        onConfirmed: win.activeModel.deleteSavedSearch(
                         win.pendingDeleteSaved) }
    // ---- Quick Look ----
    Item { id: quickLook; anchors.fill: parent; visible: false; z: 5000
        property var info: ({})
        property string textPreview: ""
        // batch962 F9/F4: step through the whole selection
        // (Columns paths included), Return opens.
        property var qlPaths: []
        property int qlIndex: 0
        function showAt(index) {
            if (qlPaths.length === 0) return
            qlIndex = Math.max(0, Math.min(qlPaths.length - 1, index))
            const path = String(qlPaths[qlIndex])
            const row = win.activeModel.rowForPath(path)
            info = row >= 0 ? win.activeModel.infoMap(row)
                : (win.primaryInfo().path === path ? win.primaryInfo()
                : ({ name: path.split("/").pop(), path: path,
                     kind: "", size: "", isDir: false,
                     isImage: /\.(png|jpe?g|gif|webp|bmp|svg)$/i
                                  .test(path),
                     suffix: path.split(".").pop(), iconUrl: "" }))
            textPreview = info.isImage || info.isDir ? ""
                          : win.activeModel.previewText(path)
        }
        function step(dir) { showAt(qlIndex + dir) }
        function open() {
            qlPaths = win.selectedPaths()
            if (qlPaths.length === 0 || installSheet.visible) return
            showAt(0)
            visible = true; forceActiveFocus()
        }
        function close() { visible = false
                           win.contentItem.forceActiveFocus() }
        focus: visible
        Keys.onEscapePressed: close()
        // Space closes only when QL itself holds focus, not when
        // Open/Close buttons do (they own Space).
        Keys.onSpacePressed: event => {
            if (win.activeFocusItem === quickLook) close()
            else event.accepted = false }
        Keys.onLeftPressed: step(LayoutMirroring.enabled ? 1 : -1)
        Keys.onRightPressed: step(LayoutMirroring.enabled ? -1 : 1)
        Keys.onReturnPressed: {
            win.activeModel.openPath(String(qlPaths[qlIndex]))
            close() }
        Keys.onEnterPressed: {
            win.activeModel.openPath(String(qlPaths[qlIndex]))
            close() }
        opacity: visible ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
        Rectangle { anchors.fill: parent; color: Theme.backdrop
            MouseArea { anchors.fill: parent; onClicked: quickLook.close() } }
        GlassPanel { anchors.centerIn: parent
            scale: quickLook.visible ? 1 : 0.97
            Behavior on scale { NumberAnimation { duration: Theme.springMs; easing.type: Easing.OutCubic } }
            width: Math.min(win.width - 120, 760)
            height: Math.min(win.height - 120, 560)
            radius: Theme.radiusPanel; color: Theme.panelColor
            Column { anchors.fill: parent; anchors.margins: 20; spacing: 10
                Row { width: parent.width; spacing: 10
                    Column { width: parent.width - qlOpenBtn.width
                                         - qlCloseGroup.width - 20
                             spacing: 2
                        Text { text: quickLook.info.displayName || quickLook.info.name || ""; color: Theme.text
                            font.family: Theme.font; font.pixelSize: Theme.title3
                            font.weight: Font.DemiBold; elide: Text.ElideMiddle
                            width: parent.width }
                        Text { text: (quickLook.info.kind || "") + " · "
                                     + (quickLook.info.size || "")
                                     + (quickLook.qlPaths.length > 1
                                        ? qsTr(" · %1 of %2")
                                              .arg(quickLook.qlIndex + 1)
                                              .arg(quickLook.qlPaths.length)
                                        : "")
                            width: parent.width; elide: Text.ElideRight
                            color: Theme.muted; font.family: Theme.font
                            font.pixelSize: Theme.subhead } }
                    GlassButton { id: qlOpenBtn
                        label: qsTr("Open"); primary: true
                        onClicked: {
                            win.activeModel.openPath(
                                String(quickLook.qlPaths[
                                           quickLook.qlIndex]))
                            quickLook.close() } }
                    GlassGroup { id: qlCloseGroup
                        GlassIconButton { icon: "x"
                        label: qsTr("Close"); onClicked: quickLook.close() } } }
                Item { width: parent.width; height: parent.height - 76
                    Image { id: qlImg; anchors.fill: parent
                        visible: quickLook.info.isImage === true
                        source: visible ? win.activeModel.fileUrl(quickLook.info.path) : ""
                        asynchronous: true; cache: false
                        fillMode: Image.PreserveAspectFit
                        // Cap decode like every other preview: an
                        // uncapped Quick Look rasterised huge
                        // photos/SVGs at native size.
                        sourceSize.width: 1600; sourceSize.height: 1200 }
                    FileIcon { anchors.centerIn: parent
                        visible: (quickLook.info.isImage !== true
                                  || qlImg.status === Image.Error)
                                 && quickLook.textPreview.length === 0
                        width: 160; height: 160
                        name: quickLook.info.name || ""
                        suffix: quickLook.info.suffix || ""
                        kind: quickLook.info.kind || ""
                        isDir: quickLook.info.isDir === true
                        iconSource: quickLook.info.iconUrl || "" }
                    Flickable { id: qlFlick
                        anchors.fill: parent; clip: true
                        visible: quickLook.textPreview.length > 0
                        contentHeight: previewTextItem.implicitHeight
                        // batch962 F9 selectable/copyable preview
                        // with a scrollbar + Page keys.
                        TextEdit { id: previewTextItem; width: parent.width
                            text: quickLook.textPreview; color: Theme.text
                            font.family: Theme.monoFont; font.pixelSize: Theme.callout
                            wrapMode: TextEdit.Wrap
                            readOnly: true; selectByMouse: true
                            selectionColor: Theme.selection
                            selectedTextColor: Theme.text } }
                    GlassScrollBar { target: qlFlick; mode: "always"
                        anchors.right: parent.right
                        anchors.top: parent.top
                        anchors.bottom: parent.bottom
                        visible: quickLook.textPreview.length > 0 } } } } }
    // Error/notice banners (batch962 F9: stacked, dismissible,
    // AT alert role; notice no longer suppressed by an error).
    GlassPanel { id: errorBanner
        visible: win.errorText.length > 0; z: 10
        anchors.bottom: pathBar.top; anchors.bottomMargin: 16
        anchors.horizontalCenter: parent.horizontalCenter
        width: errorLabel.width + 56
        height: errorLabel.implicitHeight + 18
        radius: Theme.radiusMedia; color: Theme.panelColor
        Accessible.role: Accessible.AlertMessage
        Accessible.name: win.errorText
        Text { id: errorLabel; anchors.centerIn: parent
            anchors.horizontalCenterOffset: -14
            width: Math.min(implicitWidth, win.width - 96, 520)
            text: win.errorText
            color: Theme.dangerText
            font.family: Theme.font; font.pixelSize: Theme.fontSize
            wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter }
        Text { anchors.right: parent.right; anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            text: "\u00d7"; color: Theme.muted
            font.family: Theme.font; font.pixelSize: 15
            activeFocusOnTab: errorBanner.visible
            Keys.onSpacePressed: win.dismissError()
            Keys.onReturnPressed: win.dismissError()
            MouseArea { anchors.fill: parent; anchors.margins: -6
                onClicked: win.dismissError() }
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Dismiss error")
            Accessible.onPressAction: win.dismissError() } }
    GlassPanel { id: noticeBanner
        visible: win.noticeText.length > 0; z: 10
        anchors.bottom: errorBanner.visible ? errorBanner.top
                                            : pathBar.top
        anchors.bottomMargin: errorBanner.visible ? 8 : 16
        anchors.horizontalCenter: parent.horizontalCenter
        width: noticeLabel.width + 56
        height: noticeLabel.implicitHeight + 18
        radius: Theme.radiusMedia; color: Theme.panelColor
        Accessible.role: Accessible.AlertMessage
        Accessible.name: win.noticeText
        Text { id: noticeLabel; anchors.centerIn: parent
            anchors.horizontalCenterOffset: -14
            width: Math.min(implicitWidth, win.width - 96, 520)
            text: win.noticeText; color: Theme.text
            font.family: Theme.font; font.pixelSize: Theme.fontSize
            wrapMode: Text.WordWrap; horizontalAlignment: Text.AlignHCenter }
        Text { anchors.right: parent.right; anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            text: "\u00d7"; color: Theme.muted
            font.family: Theme.font; font.pixelSize: 15
            activeFocusOnTab: noticeBanner.visible
            Keys.onSpacePressed: win.dismissNotice()
            Keys.onReturnPressed: win.dismissNotice()
            MouseArea { anchors.fill: parent; anchors.margins: -6
                onClicked: win.dismissNotice() }
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Dismiss notice")
            Accessible.onPressAction: win.dismissNotice() } }
    // ---- Shortcuts ----
    // batch962 F1/F2: Tab traverses focus (F6 swaps panes); every
    // Ctrl file verb is gated on ctrlKeysLive so text fields and
    // sheets keep Ctrl+A/C/X/V/Z/1-4/T/W for themselves.
    Shortcut { sequence: "Ctrl+Shift+N"
               enabled: win.fileKeysLive
                   && !win.activeModel.inArchive
               onActivated: newFolderSheet.open() }
    Shortcut { sequence: "Ctrl+\\"; enabled: win.fileKeysLive
               onActivated: win.toggleDualPane() }
    Shortcut { sequence: "Ctrl+T"; enabled: win.fileKeysLive
               onActivated: win.newTab() }
    Shortcut { sequence: "Ctrl+W"; enabled: win.fileKeysLive
               onActivated: win.tabs.length > 1 ? win.closeTab(win.activeTab) : win.close() }
    Shortcut { sequence: "Ctrl+Tab"; enabled: win.fileKeysLive
               onActivated: win.cycleTab(1) }
    Shortcut { sequence: "Ctrl+Shift+Tab"; enabled: win.fileKeysLive
               onActivated: win.cycleTab(-1) }
    Shortcut { sequence: "F6"
               enabled: win.dualPane && !win.sheetOpen
        onActivated: win.switchPane() }
    Shortcut { sequence: "Ctrl+1"; enabled: win.fileKeysLive
               onActivated: win.activeModel.viewMode = "icons" }
    Shortcut { sequence: "Ctrl+2"; enabled: win.fileKeysLive
               onActivated: win.activeModel.viewMode = "list" }
    Shortcut { sequence: "Ctrl+3"; enabled: win.fileKeysLive
               onActivated: { win.activeModel.clearTag(); win.activeModel.viewMode = "columns" } }
    Shortcut { sequence: "Ctrl+4"; enabled: win.fileKeysLive
               onActivated: win.activeModel.viewMode = "gallery" }
    Shortcut { sequence: "Ctrl+A"; enabled: win.fileKeysLive
               onActivated: win.selectAll() }
    Shortcut { sequence: "Ctrl+C"; enabled: win.fileKeysLive
               onActivated: if (win.selectedPaths().length > 0) win.activeModel.copyPaths(win.selectedPaths(), false) }
    Shortcut { sequence: "Ctrl+X"; enabled: win.fileKeysLive
               onActivated: if (win.selectedPaths().length > 0) win.activeModel.copyPaths(win.selectedPaths(), true) }
    Shortcut { sequence: "Ctrl+V"; enabled: win.fileKeysLive
               onActivated: { win.activeModel.pasteHere(); win.refreshOtherPane() } }
    Shortcut { sequence: "Ctrl+D"; enabled: win.fileKeysLive
               onActivated: if (win.hasSelection) { win.activeModel.duplicatePaths(win.selectedPaths()); win.refreshOtherPane() } }
    Shortcut { sequence: "Ctrl+I"; enabled: win.fileKeysLive
               onActivated: win.inspectorOn = !win.inspectorOn }
    Shortcut { sequence: "Ctrl+Alt+P"; enabled: win.fileKeysLive
               onActivated: win.pathBarOn = !win.pathBarOn }
    Shortcut { sequence: "Ctrl+H"; enabled: win.fileKeysLive
               onActivated: win.activeModel.showHidden = !win.activeModel.showHidden }
    // Bare keys yield to a focused control (Space/Return activate
    // it, arrows belong to it) and to any open sheet/dialog/Quick
    // Look — Shortcut otherwise wins over the focused item's Keys.
    Shortcut { sequence: "Delete"; enabled: win.bareKeysLive
               onActivated: if (win.selectedPaths().length > 0) { win.activeModel.trashPaths(win.selectedPaths()); win.refreshOtherPane() } }
    Shortcut { sequence: "Space"; enabled: win.bareKeysLive
               onActivated: {
                   if (springLoader.armed) springLoader.fireNow()
                   else if (win.hasSelection && !quickLook.visible)
                       quickLook.open() } }
    Shortcut { sequence: "Escape"; enabled: springLoader.armed
               onActivated: springLoader.cancel() }
    Shortcut { sequence: "Return"; enabled: win.bareKeysLive
               onActivated: win.activePaneItem.openSelected() }
    Shortcut { sequence: "Enter"; enabled: win.bareKeysLive
               onActivated: win.activePaneItem.openSelected() }
    Shortcut { sequence: "Backspace"; enabled: win.bareKeysLive
               onActivated: win.activeModel.goUp() }
    Shortcut { sequence: "Ctrl+F"; enabled: win.fileKeysLive
               onActivated: searchField.focusInput() }
    // batch642 F1: Cmd-[/] grammar (Ctrl on this keyboard),
    // works from the search field too, gated on real history.
    Shortcut { sequence: "Ctrl+["; enabled: win.activeModel.canGoBack
               onActivated: win.activeModel.goBack() }
    Shortcut { sequence: "Ctrl+]"; enabled: win.activeModel.canGoForward
               onActivated: win.activeModel.goForward() }
    Shortcut { sequence: "Ctrl+Z"; enabled: win.fileKeysLive
               onActivated: { win.activeModel.undoLast(); win.refreshOtherPane() } }
    Shortcut { sequence: "Ctrl+Shift+G"; enabled: win.fileKeysLive
               onActivated: goToSheet.open() }
    Shortcut { sequence: "Ctrl+Shift+C"; enabled: win.fileKeysLive
               onActivated: if (win.selectedPaths().length > 0) win.activeModel.copyPathText(win.selectedPaths()) }
    Shortcut { sequence: "F2"; enabled: win.bareKeysLive
               // Protected system folder: Rename is removed from
               // the menu and refused by the backend; F2 must not
               // open a sheet that can only fail.
               onActivated: if (win.hasSelection
                                && !win.selectionProtected)
                                renameSheet.open() }
    // batch962 F5 selection keyboard: extend, paging, context key.
    Shortcut { sequence: "Down"; enabled: win.bareKeysLive
               onActivated: win.activePaneItem.moveSelection(1, false) }
    Shortcut { sequence: "Up"; enabled: win.bareKeysLive
               onActivated: win.activePaneItem.moveSelection(-1, false) }
    // RTL: Right moves to the visually-next item, which is the
    // previous row in a mirrored grid (batch697 F8).
    Shortcut { sequence: "Right"; enabled: win.bareKeysLive
               && (win.activeModel.viewMode === "icons"
                   || win.activeModel.viewMode === "gallery"
                   || win.activeModel.viewMode === "columns")
               onActivated: win.activePaneItem.moveSelection(
                   Qt.application.layoutDirection === Qt.RightToLeft
                   ? -1 : 1, true) }
    Shortcut { sequence: "Left"; enabled: win.bareKeysLive
               && (win.activeModel.viewMode === "icons"
                   || win.activeModel.viewMode === "gallery"
                   || win.activeModel.viewMode === "columns")
               onActivated: win.activePaneItem.moveSelection(
                   Qt.application.layoutDirection === Qt.RightToLeft
                   ? 1 : -1, true) }
    // Shift+arrow extends, Home/End/Page jump, typing selects
    // by first letters (batch697 F7, Finder grammar).
    Shortcut { sequence: "Shift+Down"; enabled: win.bareKeysLive
               onActivated: win.activePaneItem.moveSelection(1, false, true) }
    Shortcut { sequence: "Shift+Up"; enabled: win.bareKeysLive
               onActivated: win.activePaneItem.moveSelection(-1, false, true) }
    Shortcut { sequence: "Shift+Right"; enabled: win.bareKeysLive
               onActivated: win.activePaneItem.moveSelection(
                   Qt.application.layoutDirection === Qt.RightToLeft
                   ? -1 : 1, true, true) }
    Shortcut { sequence: "Shift+Left"; enabled: win.bareKeysLive
               onActivated: win.activePaneItem.moveSelection(
                   Qt.application.layoutDirection === Qt.RightToLeft
                   ? 1 : -1, true, true) }
    Shortcut { sequence: "Home"; enabled: win.bareKeysLive
               onActivated: win.activePaneItem.jumpSelection("home", false) }
    Shortcut { sequence: "End"; enabled: win.bareKeysLive
               onActivated: win.activePaneItem.jumpSelection("end", false) }
    Shortcut { sequence: "Shift+Home"; enabled: win.bareKeysLive
               onActivated: win.activePaneItem.jumpSelection("home", true) }
    Shortcut { sequence: "Shift+End"; enabled: win.bareKeysLive
               onActivated: win.activePaneItem.jumpSelection("end", true) }
    Shortcut { sequence: "PgUp"; enabled: win.bareKeysLive
               onActivated: win.activePaneItem.jumpSelection("pageUp", false) }
    Shortcut { sequence: "PgDown"; enabled: win.bareKeysLive
               onActivated: win.activePaneItem.jumpSelection("pageDown", false) }
    Instantiator { model: "abcdefghijklmnopqrstuvwxyz0123456789".split("")
        Shortcut { required property string modelData
                   sequence: modelData; enabled: win.bareKeysLive
                   onActivated: win.activePaneItem.typeAhead(modelData) } }
    function openContextAtSelection() {
        const p = win.activePaneItem.mapToItem(
            null, win.activePaneItem.width / 2, 120)
        if (win.hasSelection) win.openFileMenu(p.x, p.y)
        else win.openBgMenu(p.x, p.y)
    }
    Shortcut { sequence: "Menu"; enabled: win.bareKeysLive
               onActivated: win.openContextAtSelection() }
    Shortcut { sequence: "Shift+F10"; enabled: win.bareKeysLive
               onActivated: win.openContextAtSelection() }
}
