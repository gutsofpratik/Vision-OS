import QtQuick
import QtQuick.Window
import QtQuick.Dialogs
import GlassUI
import GlassArchive
// Archive — drop an archive to inspect its contents, extract beside it
// or into a fresh folder, or drop files to create one. Create never
// overwrites; extraction refuses unsafe entry paths before writing and
// never overwrites silently — existing destination items pause the
// extract with their real names listed (Replace / Skip Existing /
// Cancel). Password-protected zip/7z archives pause for their
// password (fed to 7z on stdin by the backend, never argv/logged);
// creating one is offered for Zip (AES-256) and 7z (headers too).
// Several entries can be selected (Command/Control-click toggles,
// Shift-click and Shift+arrows extend a range, Command/Control+A
// selects all shown) and extracted together via Extract Selected.
// Jobs show progress and can be cancelled; failures show the
// real error. The pre-extract safety/conflict probe is async too
// (Arc.probing): the window stays responsive, progress counts
// listing lines checked, and Cancel stops it before any writing.
GlassWindow {
    id: win
    width: 920; height: 620; visible: true; title: qsTr("Archive")
    appId: "org.glassos.Archive"; appName: qsTr("Archive")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Open Archive"), action: "app:mode-open" },
            { label: qsTr("New Archive"), action: "app:mode-create" },
            { label: qsTr("Extract…"), action: "app:extract" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        // No Copy/Paste: no clipboard verb exists in this app, so
        // dead menu items are dropped (jo hai wahi kro).
        { title: qsTr("Edit"), items: [
            { label: qsTr("Select All"), action: "app:select-all" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Archive"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "mode-open") win.setMode("open")
        else if (actionId === "mode-create") win.setMode("create")
        else if (actionId === "select-all" && win.mode === "open")
            win.selectAllContents()
        else if (actionId === "extract" && win.mode === "open"
                 && win.canExtractAll)
            win.requestExtract()
    }
    // No generic confirm: the backend extracts at once when nothing
    // would be overwritten (always true for a fresh new folder), and
    // pauses with the real conflict list when same-named items already
    // exist in the destination -- the dialog below is that pause.
    function requestExtract() {
        // Menu/Extract while a conflict/password pause is up
        // would start a second job behind the modal dialog.
        if (Arc.extractConflictPending || Arc.passwordPending) return
        Arc.extract(win.archivePath, win.extractNewFolder)
    }
    minimumWidth: 760; minimumHeight: 520
    color: "transparent"
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        win.rebuildVisible()
        var args = Qt.application.arguments
        if (args.length > 1 && args[1] === "--create") {
            // Screenshot QA / "compress these" entry: rest are sources.
            win.mode = "create"
            var rest = []
            for (var j = 2; j < args.length; j++) rest[rest.length] = args[j]
            if (rest.length > 0) Arc.addSources(rest)
        } else if (args.length > 2 && args[1] === "--qa-extract-conflict") {
            // Screenshot QA of the conflict dialog: a real extract
            // beside the archive, which pauses only if the QA fixture
            // really has same-named files next to it (else it extracts).
            win.archivePath = args[2]
            Arc.extract(args[2], false)
        } else if (args.length > 2 && args[1] === "--qa-password") {
            // Screenshot QA of the password dialog: listing a
            // header-encrypted archive pauses for its password.
            win.archivePath = args[2]
            Arc.list(args[2])
        } else if (args.length > 1 && Arc.isArchivePath(args[1])) {
            win.archivePath = args[1]
            Arc.list(args[1])
        }
    }
    property string mode: "open"
    property string archivePath: ""
    // No row is selected until the user picks one: ListView's
    // default currentIndex 0 tinted row 0 on open (and a model
    // reset re-tints it), so selection is gated on a real pick.
    property bool contentsPicked: false
    // Multi-select by row identity (index in Arc.rows), never by
    // name: ZIPs legally carry duplicate names, and name-keying
    // highlighted/counted both rows as one pick. Names are only
    // resolved (deduped) at the extract call, where the backend
    // extracts every entry carrying a picked name.
    property var selectedIds: []
    property int contentsAnchor: -1
    property var visibleCache: []
    readonly property bool narrow: win.width < 860
    readonly property bool isRtl:
        Qt.application.layoutDirection === Qt.RightToLeft
    readonly property bool emptyArchive: win.archivePath.length > 0
        && Arc.rows.length === 0 && !Arc.busy && !Arc.isError
    readonly property bool listFailed: win.archivePath.length > 0
        && Arc.rows.length === 0 && !Arc.busy && Arc.isError
    readonly property bool selectedUnsafe: {
        for (let i = 0; i < win.visibleCache.length; i++)
            if (win.visibleCache[i].unsafe
                    && win.selectedIds.indexOf(win.visibleCache[i]._id) >= 0)
                return true
        return false
    }
    readonly property bool canExtractSelection: !Arc.busy
        && win.selectedIds.length > 0 && !win.selectedUnsafe
        && !Arc.extractConflictPending && !Arc.passwordPending
    readonly property bool canExtractAll: !Arc.busy
        && Arc.rows.length > 0 && Arc.unsafeCount === 0
        && !Arc.extractConflictPending && !Arc.passwordPending
    function rebuildVisible() {
        var list = []
        var f = win.filter.toLowerCase()
        for (var i = 0; i < Arc.rows.length; i++) {
            var r = Arc.rows[i]
            if (f && String(r.name).toLowerCase().indexOf(f) < 0) continue
            list.push({ _id: i, name: r.name, kind: r.kind,
                        sizeText: r.sizeText, folder: r.folder,
                        unsafe: r.unsafe })
        }
        win.visibleCache = list
    }
    function isSelectedId(id) { return win.selectedIds.indexOf(id) >= 0 }
    function selectedNamesList() {
        const names = []
        for (let i = 0; i < win.visibleCache.length; i++)
            if (win.isSelectedId(win.visibleCache[i]._id)
                    && names.indexOf(win.visibleCache[i].name) < 0)
                names.push(win.visibleCache[i].name)
        return names
    }
    function extractSelected() {
        if (win.canExtractSelection)
            Arc.extractEntries(win.archivePath, win.selectedNamesList(),
                               win.extractNewFolder)
    }
    function setMode(v) {
        if (win.mode === v) return
        win.mode = v
        Qt.callLater(win.focusModePane)
    }
    function focusModePane() {
        if (win.mode === "open") {
            if (Arc.rows.length > 0) contents.forceActiveFocus()
            else openBtn.forceActiveFocus()
        } else addPath.forceActiveFocus()
    }
    function selectAllContents() {
        const rows = win.visibleCache, ids = []
        for (let i = 0; i < rows.length; i++) ids.push(rows[i]._id)
        win.selectedIds = ids
        win.contentsPicked = ids.length > 0
        win.contentsAnchor = rows.length > 0 ? 0 : -1
    }
    function pickRow(index, modifiers) {
        const rows = win.visibleCache
        if (index < 0 || index >= rows.length) return
        const cmd = (modifiers & (Qt.ControlModifier
                                | Qt.MetaModifier)) !== 0
        const shift = (modifiers & Qt.ShiftModifier) !== 0
        let ids
        if (shift && win.contentsAnchor >= 0) {
            const lo = Math.min(win.contentsAnchor, index)
            const hi = Math.max(win.contentsAnchor, index)
            ids = cmd ? win.selectedIds.slice() : []
            for (let i = lo; i <= hi; i++)
                if (ids.indexOf(rows[i]._id) < 0) ids.push(rows[i]._id)
        } else if (cmd) {
            ids = win.selectedIds.slice()
            const at = ids.indexOf(rows[index]._id)
            if (at >= 0) ids.splice(at, 1)
            else ids.push(rows[index]._id)
            win.contentsAnchor = index
        } else {
            ids = [rows[index]._id]
            win.contentsAnchor = index
        }
        win.selectedIds = ids
        win.contentsPicked = ids.length > 0
    }
    property bool sourcePicked: false
    property string lastArchiveName: ""
    // archiveName notifies via the shared `changed` signal, so
    // watch for an actual name change to clear a stale pick.
    Connections { target: Arc
        function onChanged() {
            if (win.lastArchiveName !== Arc.archiveName) {
                win.lastArchiveName = Arc.archiveName
                win.contentsPicked = false
                win.selectedIds = []
                win.contentsAnchor = -1 }
            win.rebuildVisible() } }
    property bool extractNewFolder: true
    property string filter: ""
    property string format: ".zip"
    property bool encrypt: false
    // Encryption follows the destination name the user actually
    // typed, not just the format picker.
    readonly property bool encryptable: {
        var t = destPath.text.toLowerCase()
        return t.endsWith(".zip") || t.endsWith(".7z")
    }
    readonly property bool passwordReady: !win.encrypt
        || (win.encryptable && createPw.text.length > 0
            && createPw.text === createPw2.text)
    // Status bar grows smoothly when a job starts (no layout jump).
    property real statusH: Arc.busy ? 84 : 44
    Behavior on statusH { NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.springMs
                                            easing.type: Easing.OutCubic } }
    function visibleRows() { return win.visibleCache }
    function applyFormat(ext) {
        win.format = ext
        var t = destPath.text
        // Backend-owned, longest first, aliases included — a typed
        // ".tar.zst"/".tlz4" is stripped, never stacked under the
        // newly picked extension.
        var known = Arc.createExtensions()
        for (var i = 0; i < known.length; i++) {
            if (t.toLowerCase().endsWith(known[i])) {
                destPath.text = t.slice(0, t.length - known[i].length) + ext
                return
            }
        }
        destPath.text = (t.length > 0 ? t : "~/Documents/archive") + ext
    }
    // Detail line for the format the destination name actually
    // carries (typed names count, aliases map to their format);
    // "" for an extension create() would refuse.
    function formatDetail() {
        var t = destPath.text.toLowerCase()
        var alias = { ".tgz": ".tar.gz", ".tzst": ".tar.zst",
                      ".tlz4": ".tar.lz4" }
        var fmts = Arc.createFormats()
        for (var i = 0; i < fmts.length; i++)
            if (t.endsWith(fmts[i].value))
                return fmts[i].label + " — " + fmts[i].detail
        for (var a in alias)
            if (t.endsWith(a))
                for (var j = 0; j < fmts.length; j++)
                    if (fmts[j].value === alias[a])
                        return fmts[j].label + " — " + fmts[j].detail
        return ""
    }
    // Typing an extension by hand moves the picker to match, so
    // the highlighted segment never lies about what Create makes.
    function syncFormatFromDest() {
        var t = destPath.text.toLowerCase()
        var alias = { ".tgz": ".tar.gz", ".tzst": ".tar.zst",
                      ".tlz4": ".tar.lz4" }
        var fmts = Arc.createFormats()
        for (var i = 0; i < fmts.length; i++)
            if (t.endsWith(fmts[i].value)) { win.format = fmts[i].value; return }
        for (var a in alias)
            if (t.endsWith(a)) { win.format = alias[a]; return }
    }
    function addTypedPath() {
        if (addPath.text.trim().length === 0) return
        var before = Arc.sources.length
        Arc.addSources([addPath.text.trim()])
        if (Arc.sources.length > before) addPath.text = ""
    }
    function handleDrop(urls) {
        if (Arc.extractConflictPending || Arc.passwordPending) return
        var paths = []
        for (var i = 0; i < urls.length; i++) paths.push(String(urls[i]))
        if (paths.length === 1 && Arc.isArchivePath(paths[0])) {
            win.setMode("open")
            win.archivePath = paths[0]
            Arc.list(paths[0])
        } else {
            win.setMode("create")
            Arc.addSources(paths)
        }
    }

    component PasswordField: Rectangle {
        id: pf
        property alias text: pfInput.text
        property string placeholder: ""
        property string accessibleName: ""
        height: Theme.fieldH; radius: Theme.radiusCapsule
        color: Theme.capsule
        border.color: pfInput.activeFocus ? Theme.focusRing : Theme.hairline
        border.width: pfInput.activeFocus ? 1 : 1
        // The inner TextInput is the one Tab stop; the wrapper
        // taking Tab too made Shift+Tab bounce wrapper->input
        // forever (backtab trap) and doubled the stop forward.
        activeFocusOnTab: false
        TextInput { id: pfInput; anchors.fill: parent
                    anchors.leftMargin: Theme.space10
                    anchors.rightMargin: Theme.space10
                    verticalAlignment: TextInput.AlignVCenter
                    clip: true; echoMode: TextInput.Password
                    selectionColor: Theme.selection
                    selectedTextColor: Theme.text
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.fontSize
                    Accessible.role: Accessible.EditableText
                    Accessible.name: pf.accessibleName }
        Text { visible: pfInput.text.length === 0
               textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
               anchors.left: parent.left; anchors.right: parent.right
               anchors.leftMargin: Theme.space10
               anchors.rightMargin: Theme.space10
               anchors.verticalCenter: parent.verticalCenter
               elide: Text.ElideRight
               Accessible.ignored: true // field name carries it
               text: pf.placeholder; color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.fontSize }
    }

    GlassToolbar {
        LayoutMirroring.enabled: win.isRtl
        LayoutMirroring.childrenInherit: true
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; z: 2
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 20
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        Text { anchors.left: parent.left; anchors.leftMargin: 86
               anchors.verticalCenter: parent.verticalCenter
               text: qsTr("Archive"); color: Theme.text
               font.family: Theme.font; font.pixelSize: Theme.title3
               font.weight: Font.DemiBold }
        GlassSegmented { anchors.horizontalCenter: parent.horizontalCenter
                         anchors.verticalCenter: parent.verticalCenter
                         equalWidths: false
                         label: qsTr("Archive mode")
                         value: win.mode
                         options: [ { label: qsTr("Inspect"), value: "open" },
                                    { label: qsTr("Create"), value: "create" } ]
                         onChanged: function(v) { win.setMode(v) } }
    }

    // ---- Open / inspect ----
    Item { visible: opacity > 0.01; enabled: win.mode === "open"
           LayoutMirroring.enabled: win.isRtl
           LayoutMirroring.childrenInherit: true
           opacity: win.mode === "open" ? 1 : 0
           scale: win.mode === "open" || Theme.reduceMotion ? 1 : 0.995
           Behavior on opacity { NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
           Behavior on scale { NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.springMs
                                                easing.type: Easing.OutCubic } }
           anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
           anchors.leftMargin: 20; anchors.rightMargin: 20
           anchors.bottomMargin: win.statusH
        // Quiet empty state until an archive is open (no dashed
        // drop-zone card, no typed path field: Open… or drop a file)
        Column { id: dropCol; visible: Arc.rows.length === 0
                 anchors.centerIn: parent
                 width: Math.min(440, parent.width - 80); spacing: Theme.space16
            EmptyState { anchors.horizontalCenter: parent.horizontalCenter
                         icon: "archive"
                         title: win.listFailed
                             ? qsTr("Could not list this archive")
                             : win.emptyArchive ? qsTr("Empty archive")
                             : qsTr("No archive open")
                         detail: win.listFailed ? Arc.status
                             : win.emptyArchive
                               ? qsTr("%1 contains no entries.").arg(Arc.archiveName)
                               : qsTr("Open a ZIP, tar or 7z archive to see its contents before extracting.") }
            GlassButton { id: openBtn
                          anchors.horizontalCenter: parent.horizontalCenter
                          label: qsTr("Open…"); primary: true
                          enabled: !Arc.busy
                          onClicked: openArchiveDialog.open() } }
        FileDialog { id: openArchiveDialog
                     title: qsTr("Open Archive")
                     onAccepted: { win.archivePath = String(selectedFile).replace(/^file:\/\//, "")
                                   Arc.list(win.archivePath) } }
        Column { visible: Arc.rows.length > 0
                 anchors.fill: parent; spacing: 12
            Item { width: 1; height: 2 }
            GlassTitle { id: openTitle; width: parent.width; clip: true
                         size: Theme.title1
                         title: Arc.archiveName
                         subtitle: Arc.archiveInfo }
            Flow { id: extractRow; width: parent.width; spacing: 10
                GlassSegmented { id: destSeg; equalWidths: false
                                 label: qsTr("Extract destination")
                                                     value: win.extractNewFolder ? "new" : "beside"
                    options: [ { label: qsTr("New folder"), value: "new" },
                               { label: qsTr("Beside archive"), value: "beside" } ]
                    onChanged: function(v) { win.extractNewFolder = v === "new" } }
                Text { id: filterCount; visible: win.filter.length > 0
                       textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
                       anchors.verticalCenter: parent.verticalCenter
                       text: qsTr("%1 of %2").arg(win.visibleCache.length)
                             .arg(Arc.rows.length)
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.callout
                       Accessible.role: Accessible.StaticText
                       Accessible.name: text
                       // No Accessible.liveRegion in QtQuick (load-fatal,

                       // Dec 26): announce text changes instead.

                       onTextChanged: if (text) Accessible.announce(text) }
                Item { height: 1; visible: !win.narrow
                       width: Math.max(0, extractRow.width - destSeg.width
                           - filterField.width - extractBtn.width
                           - selectedBtn.width - verifyBtn.width - 20
                           - (filterCount.visible ? filterCount.width + 10 : 0)
                           - 30) }
                GlassTextField { id: filterField
                                 // 210 fixed pushed Extract off the
                                 // right edge at the 820 minimum
                                 // (segmented+buttons+filter > 780).
                                 width: Math.max(120, Math.min(210,
                                     extractRow.width - destSeg.width
                                     - verifyBtn.width - selectedBtn.width
                                     - extractBtn.width - 60
                                     - (filterCount.visible
                                        ? filterCount.width + 10 : 0)))
                                 placeholder: qsTr("Filter")
                                                                  label: qsTr("Filter entries")
                                 Keys.onEscapePressed: {
                                     filterField.text = ""
                                     contents.forceActiveFocus() }
                                 onTextChanged: {
                                     win.filter = text
                                     win.rebuildVisible()
                                     const ids = []
                                     for (let i = 0; i < win.visibleCache.length; i++)
                                         if (win.isSelectedId(win.visibleCache[i]._id))
                                             ids.push(win.visibleCache[i]._id)
                                     win.selectedIds = ids
                                     win.contentsPicked = ids.length > 0
                                     win.contentsAnchor = -1
                                     contents.currentIndex = -1 } }
                GlassButton { id: verifyBtn
                              label: qsTr("Verify")
                              enabled: !Arc.busy && Arc.rows.length > 0
                                                            onClicked: Arc.verify(win.archivePath) }
                GlassButton { id: selectedBtn
                              label: win.selectedIds.length > 1
                                  ? qsTr("Extract %1 Selected")
                                        .arg(win.selectedIds.length)
                                  : qsTr("Extract Selected")
                              enabled: win.canExtractSelection
                              Accessible.description: win.selectedUnsafe
                                  ? qsTr("A selected entry points outside the destination and cannot be extracted.")
                                  : ""
                                                            onClicked: win.extractSelected() }
                GlassButton { id: extractBtn
                              label: qsTr("Extract"); primary: true
                              enabled: win.canExtractAll
                              Accessible.description: Arc.unsafeCount > 0
                                  ? qsTr("Unsafe entries block extraction.")
                                  : ""
                                                            onClicked: win.requestExtract() } }
            Text { id: destText; width: parent.width; elide: Text.ElideMiddle
                   textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
                   color: Theme.muted; font.family: Theme.monoFont
                   font.pixelSize: Theme.subhead
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text
                   text: qsTr("Extracts into  %1")
                         .arg(Arc.extractDestination(win.archivePath,
                                                     win.extractNewFolder)) }
            Text { id: unsafeText; visible: Arc.unsafeCount > 0
                   textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
                   width: parent.width; wrapMode: Text.Wrap
                   color: Theme.dangerText; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text
                   // No Accessible.liveRegion in QtQuick (load-fatal,

                   // Dec 26): announce text changes instead.

                   onTextChanged: if (text) Accessible.announce(text)
                   text: qsTr("%n entry(ies) point outside the destination and block extraction.", "", Arc.unsafeCount) }
            Rectangle { id: contentsCard; width: parent.width; radius: Theme.radiusCard
                        color: Theme.glass
                        border.width: contents.activeFocus ? 1 : 1
                        border.color: contents.activeFocus
                                      ? Theme.focusRing : Theme.hairline
                        clip: true
                        // Fill to the status bar from the real heights
                        // above (title wraps/elides, unsafe note wraps):
                        // spacer 2 + 12px gaps between the column items.
                        height: Math.max(120, parent.height - 2
                            - openTitle.height - extractRow.height
                            - destText.height
                            - (Arc.unsafeCount > 0
                               ? unsafeText.height + 12 : 0) - 60)
                Column { anchors.fill: parent; spacing: 0
                    Row { width: parent.width; height: 32; spacing: 0
                        Text { width: parent.width - 292; height: 32
                               leftPadding: 42
                               verticalAlignment: Text.AlignVCenter
                               text: qsTr("Name"); color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               font.weight: Font.DemiBold }
                        Text { width: 130; height: 32; elide: Text.ElideRight
                               verticalAlignment: Text.AlignVCenter
                               text: qsTr("Kind"); color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               font.weight: Font.DemiBold }
                        Text { width: 110; height: 32; rightPadding: 14
                               elide: Text.ElideRight
                               verticalAlignment: Text.AlignVCenter
                               horizontalAlignment: Text.AlignRight
                               text: qsTr("Size"); color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               font.weight: Font.DemiBold }
                        Item { width: 52; height: 1 } }
                    Rectangle { width: parent.width; height: 1
                                color: Theme.separator }
                    // Keyboard route (rows were hover-only): Tab
                    // lands on the list, arrows/Page/Home/End move
                    // the selection and scroll it into view; focus
                    // lives on the list, never a delegate (the
                    // filtered model recreates delegates).
                    ListView { id: contents; width: parent.width
                               height: parent.height - 33; clip: true
                               boundsBehavior: Flickable.StopAtBounds
                               model: win.visibleCache
                               currentIndex: -1
                               onModelChanged: if (!win.contentsPicked)
                                                   currentIndex = -1
                               objectName: "localFocus"
                               activeFocusOnTab: count > 0
                               keyNavigationEnabled: false
                               Accessible.role: Accessible.List
                               Accessible.name: qsTr("Archive contents")
                               Accessible.description: qsTr("Arrow keys move the selection. Shift extends it; Command or Control plus A selects all shown. Return extracts the selection.")
                               function moveBy(delta, modifiers) {
                                   if (contents.count === 0) return
                                   var from = contents.currentIndex
                                   contents.currentIndex = Math.max(0,
                                       Math.min(contents.count - 1,
                                           from < 0
                                               ? (delta >= 0 ? 0
                                                             : contents.count - 1)
                                               : from + delta))
                                   // Shift+arrow extends the range
                                   // from the anchor (set on the
                                   // first plain move); a plain move
                                   // picks just the landed row.
                                   if ((modifiers & Qt.ShiftModifier)
                                           && from >= 0) {
                                       if (win.contentsAnchor < 0)
                                           win.contentsAnchor = from
                                       win.pickRow(contents.currentIndex,
                                                   Qt.ShiftModifier)
                                   } else {
                                       win.pickRow(contents.currentIndex, 0)
                                   }
                                   contents.positionViewAtIndex(
                                       contents.currentIndex,
                                       ListView.Contain)
                               }
                               onCountChanged: if (currentIndex >= count)
                                                   currentIndex = count - 1
                               Keys.onUpPressed: function(event) {
                                   contents.moveBy(-1, event.modifiers) }
                               Keys.onDownPressed: function(event) {
                                   contents.moveBy(1, event.modifiers) }
                               function extractSelection() {
                                   if (win.selectedIds.length > 0)
                                       win.extractSelected()
                                   else if (contents.currentIndex >= 0
                                           && win.visibleCache.length > 0
                                           && !Arc.busy
                                           && !win.visibleCache[contents.currentIndex].unsafe
                                           && !Arc.extractConflictPending
                                           && !Arc.passwordPending)
                                       Arc.extractEntry(win.archivePath,
                                           win.visibleCache[contents.currentIndex].name,
                                           win.extractNewFolder) }
                               property string typeAhead: ""
                               property double typeAheadAt: 0
                               function typeAheadJump(ch) {
                                   var now = Date.now()
                                   if (now - contents.typeAheadAt > 800)
                                       contents.typeAhead = ""
                                   contents.typeAheadAt = now
                                   contents.typeAhead += ch.toLowerCase()
                                   for (var i = 0; i < win.visibleCache.length; i++)
                                       if (String(win.visibleCache[i].name).toLowerCase().indexOf(contents.typeAhead) === 0) {
                                           contents.currentIndex = i
                                           win.pickRow(i, 0)
                                           contents.positionViewAtIndex(i, ListView.Contain)
                                           return }
                               }
                               Keys.onReturnPressed: contents.extractSelection()
                               Keys.onEnterPressed: contents.extractSelection()
                               Keys.onPressed: function(event) {
                                   if (event.key === Qt.Key_PageUp) {
                                       contents.moveBy(-10, event.modifiers)
                                       event.accepted = true }
                                   else if (event.key === Qt.Key_PageDown) {
                                       contents.moveBy(10, event.modifiers)
                                       event.accepted = true }
                                   else if (event.key === Qt.Key_Home) {
                                       contents.moveBy(-1000000,
                                                       event.modifiers)
                                       event.accepted = true }
                                   else if (event.key === Qt.Key_End) {
                                       contents.moveBy(1000000,
                                                       event.modifiers)
                                       event.accepted = true }
                                   else if (event.key === Qt.Key_Space
                                            && contents.currentIndex >= 0) {
                                       win.pickRow(contents.currentIndex,
                                                   Qt.ControlModifier)
                                       event.accepted = true }
                                   else if (event.key === Qt.Key_Left) {
                                       contents.moveBy(-1000000, event.modifiers)
                                       event.accepted = true }
                                   else if (event.key === Qt.Key_Right) {
                                       contents.moveBy(1000000, event.modifiers)
                                       event.accepted = true }
                           else if ((event.key === Qt.Key_Delete
                                             || event.key === Qt.Key_Backspace)
                                            && win.selectedIds.length > 0) {
                                       win.selectedIds = []
                                       win.contentsPicked = false
                                       event.accepted = true }
                                   else if (event.text.length === 1
                                            && event.text >= " "
                                            && !(event.modifiers & (Qt.ControlModifier | Qt.MetaModifier))) {
                                       contents.typeAheadJump(event.text)
                                       event.accepted = true }
                                   else if (event.key === Qt.Key_A
                                            && (event.modifiers
                                                & (Qt.ControlModifier
                                                   | Qt.MetaModifier))) {
                                       win.selectAllContents()
                                       event.accepted = true } }
                               add: Transition { NumberAnimation {
                                   property: "opacity"; from: 0; to: 1
                                   duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
                               displaced: Transition { NumberAnimation {
                                   property: "y"; duration: Theme.reduceMotion ? 0 : Theme.springMs
                                   easing.type: Easing.OutCubic } }
                        delegate: Item { id: row; required property var modelData
                            required property int index
                            readonly property bool selected:
                                win.isSelectedId(row.modelData._id)
                            width: contents.width; height: 30
                            Rectangle { anchors.fill: parent
                                border.color: Theme.focusRing
                                border.width: row.index
                                              === contents.currentIndex
                                              && contents.activeFocus ? 1 : 0
                                color: row.modelData.unsafe
                                       ? Qt.rgba(Theme.danger.r, Theme.danger.g,
                                                 Theme.danger.b,
                                                 row.selected ? 0.22 : 0.12)
                                       : row.selected ? Theme.selection
                                       : (rowHover.containsMouse
                                          ? Theme.hover : "transparent")
                                Behavior on color { ColorAnimation {
                                    duration: Theme.reduceMotion ? 0 : Theme.fadeMs } } }
                            MouseArea { id: rowHover; anchors.fill: parent
                                        hoverEnabled: true; z: -1
                                        acceptedButtons: Qt.LeftButton
                                            | Qt.RightButton | Qt.MiddleButton
                                        onClicked: function(mouse) {
                                            if (mouse.button === Qt.RightButton) {
                                                if (!row.selected)
                                                    win.pickRow(row.index, 0)
                                                contents.currentIndex = row.index
                                                contents.forceActiveFocus()
                                                var pt = rowHover.mapToItem(win, mouse.x, mouse.y)
                                                contentsMenu.openAt(pt.x, pt.y)
                                                return }
                                            win.pickRow(row.index,
                                                mouse.button === Qt.MiddleButton
                                                    ? Qt.ControlModifier
                                                    : mouse.modifiers)
                                            contents.currentIndex = row.index
                                            contents.forceActiveFocus() }
                                        onDoubleClicked: function(mouse) {
                                            if (mouse.button !== Qt.LeftButton) return
                                            win.pickRow(row.index, 0)
                                            contents.currentIndex = row.index
                                            if (!Arc.busy && !row.modelData.unsafe
                                                    && !Arc.extractConflictPending
                                                    && !Arc.passwordPending)
                                                Arc.extractEntry(
                                                    win.archivePath,
                                                    row.modelData.name,
                                                    win.extractNewFolder) } }
                            Row { anchors.fill: parent; spacing: 0
                                Item { width: 42; height: 30
                                    GlassIcon { anchors.centerIn: parent
                                        name: row.modelData.folder
                                              ? "folder" : "file"
                                        width: 16; height: 16
                                        color: row.modelData.unsafe
                                               ? Theme.dangerText : Theme.muted } }
                                Text { width: row.width - 334; height: 30
                                       textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
                                       verticalAlignment: Text.AlignVCenter
                                       elide: Text.ElideMiddle
                                       text: row.modelData.name
                                       color: row.modelData.unsafe
                                              ? Theme.dangerText : Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize }
                                Text { width: 130; height: 30
                                       textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
                                       elide: Text.ElideRight
                                       verticalAlignment: Text.AlignVCenter
                                       text: row.modelData.kind
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.callout }
                                Text { width: 110; height: 30; rightPadding: 14
                                       textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
                                       elide: Text.ElideRight
                                       verticalAlignment: Text.AlignVCenter
                                       horizontalAlignment: Text.AlignRight
                                       text: row.modelData.sizeText
                                       color: Theme.muted
                                       font.family: Theme.monoFont
                                       font.pixelSize: Theme.callout }
                                Item { width: 52; height: 30
                                    GlassIcon { anchors.centerIn: parent
                                        visible: row.modelData.unsafe
                                        name: "warning"; width: 15; height: 15
                       color: Theme.dangerText } } }
                            Rectangle { anchors.bottom: parent.bottom
                                        anchors.left: parent.left
                                        anchors.leftMargin: 42
                                        anchors.right: parent.right; height: 1
                                        color: Theme.separator; opacity: 0.55 }
                            Accessible.role: Accessible.ListItem
                            Accessible.name: row.modelData.name
                            Accessible.selectable: true
                            Accessible.selected: row.selected
                            Accessible.onPressAction: {
                                win.pickRow(row.index, 0)
                                contents.currentIndex = row.index }
                            Accessible.description: row.modelData.unsafe
                                ? qsTr("%1, %2, unsafe path")
                                      .arg(row.modelData.kind)
                                      .arg(row.modelData.sizeText)
                                : qsTr("%1, %2").arg(row.modelData.kind)
                                      .arg(row.modelData.sizeText) } } } }
        }
    }

    Column { anchors.centerIn: parent; spacing: Theme.space8
           anchors.verticalCenterOffset:
               (Theme.toolbarHeight - win.statusH) / 2
           width: Math.min(560, parent.width - 80)
           visible: win.mode === "open" && Arc.rows.length > 0
                    && win.visibleCache.length === 0
        GlassIcon { anchors.horizontalCenter: parent.horizontalCenter
                    name: "search"; width: 24; height: 24
                    color: Theme.muted }
        Text { width: parent.width
               textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
               horizontalAlignment: Text.AlignHCenter
               elide: Text.ElideRight
               text: qsTr("No entries match \u201c%1\u201d").arg(win.filter)
               color: Theme.muted; font.family: Theme.font
               font.pixelSize: Theme.fontSize } }

    // ---- Create ----
    Column { visible: opacity > 0.01; enabled: win.mode === "create"
             LayoutMirroring.enabled: win.isRtl
             LayoutMirroring.childrenInherit: true
             opacity: win.mode === "create" ? 1 : 0
             scale: win.mode === "create" || Theme.reduceMotion ? 1 : 0.995
             Behavior on opacity { NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
             Behavior on scale { NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.springMs
                                                  easing.type: Easing.OutCubic } }
             anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
             anchors.leftMargin: 20; anchors.rightMargin: 20
             anchors.bottomMargin: win.statusH; spacing: 12
        Item { width: 1; height: 2 }
        GlassTitle { id: createTitle; width: parent.width; clip: true
                     size: Theme.largeTitle
                     title: qsTr("New Archive")
                     subtitle: Arc.sources.length > 0
                               ? qsTr("%n item(s) · %1", "", Arc.sources.length)
                                     .arg(Arc.sourcesTotalText)
                               : qsTr("Drop files or folders anywhere in this window") }
        Row { id: addRow; width: parent.width; spacing: 8
            GlassTextField { id: addPath
                             width: parent.width - addGroup.width
                                 - clearBtn.width - Theme.space16
                             placeholder: qsTr("Path to a file or folder")
                             anchors.verticalCenter: parent.verticalCenter
                             onAccepted: win.addTypedPath() }
            GlassGroup { id: addGroup
                         anchors.verticalCenter: parent.verticalCenter
                GlassIconButton { icon: "plus"; label: qsTr("Add")
                                  enabled: addPath.text.trim().length > 0
                                  onClicked: win.addTypedPath() } }
            GlassButton { id: clearBtn; label: qsTr("Clear")
                          enabled: Arc.sources.length > 0
                          anchors.verticalCenter: parent.verticalCenter
                          onClicked: Arc.clearSources() } }
        Rectangle { id: sourceCard; width: parent.width; radius: Theme.radiusCard
                    color: Theme.glass
                    border.width: sourceList.activeFocus ? 1 : 1
                    border.color: sourceList.activeFocus
                                  ? Theme.focusRing : Theme.hairline
                    clip: true
                    height: Math.max(90, parent.height - createTitle.height
                        - addRow.height - formatRow.height - pwRow.height
                        - destRow.height - createNote.height - 86)
            // Same keyboard route as the contents list, plus
            // Delete removes the selected source (the row's ×
            // button stays for mouse/Tab users).
            ListView { id: sourceList; anchors.fill: parent; clip: true
                       boundsBehavior: Flickable.StopAtBounds
                       model: Arc.sources
                       currentIndex: -1
                       onModelChanged: if (!win.sourcePicked)
                                           currentIndex = -1
                       objectName: "localFocus"
                       activeFocusOnTab: count > 0
                       keyNavigationEnabled: false
                       Accessible.role: Accessible.List
                       Accessible.name: qsTr("Files to archive")
                       Accessible.description: qsTr("Arrow keys move the selection. Delete removes the selected file.")
                       function moveBy(delta) {
                           if (sourceList.count === 0) return
                           win.sourcePicked = true
                           sourceList.currentIndex = Math.max(0,
                               Math.min(sourceList.count - 1,
                                   sourceList.currentIndex < 0
                                       ? (delta >= 0 ? 0
                                                     : sourceList.count - 1)
                                       : sourceList.currentIndex + delta))
                           sourceList.positionViewAtIndex(
                               sourceList.currentIndex, ListView.Contain)
                       }
                       onCountChanged: {
                           if (count === 0) win.sourcePicked = false
                           if (currentIndex >= count)
                               currentIndex = count - 1 }
                       Keys.onUpPressed: sourceList.moveBy(-1)
                       Keys.onDownPressed: sourceList.moveBy(1)
                       Keys.onPressed: function(event) {
                           if (event.key === Qt.Key_PageUp) {
                               sourceList.moveBy(-10)
                               event.accepted = true }
                           else if (event.key === Qt.Key_PageDown) {
                               sourceList.moveBy(10)
                               event.accepted = true }
                           else if (event.key === Qt.Key_Home) {
                               sourceList.moveBy(-1000000)
                               event.accepted = true }
                           else if (event.key === Qt.Key_End) {
                               sourceList.moveBy(1000000)
                               event.accepted = true }
                                   else if (event.key === Qt.Key_Space
                                    && sourceList.currentIndex >= 0) {
                               win.sourcePicked = !win.sourcePicked
                               event.accepted = true }
                           else if (event.key === Qt.Key_A
                                    && (event.modifiers
                                        & (Qt.ControlModifier | Qt.MetaModifier))
                                    && sourceList.count > 0) {
                               win.sourcePicked = true
                               sourceList.currentIndex = 0
                               event.accepted = true }
                           else if (event.key === Qt.Key_Return
                                    || event.key === Qt.Key_Enter) {
                               addPath.forceActiveFocus()
                               event.accepted = true }
                           else if ((event.key === Qt.Key_Delete
                                     || event.key === Qt.Key_Backspace)
                                    && sourceList.currentIndex >= 0) {
                               Arc.removeSource(sourceList.currentIndex)
                               event.accepted = true } }
                       add: Transition { NumberAnimation {
                           property: "opacity"; from: 0; to: 1
                           duration: Theme.reduceMotion ? 0 : Theme.fadeMs }
                           NumberAnimation { property: "y"
                               duration: Theme.reduceMotion ? 0 : Theme.springMs
                               easing.type: Easing.OutCubic } }
                       remove: Transition { NumberAnimation {
                           property: "opacity"; to: 0
                           duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
                       displaced: Transition { NumberAnimation {
                           property: "y"; duration: Theme.reduceMotion ? 0 : Theme.springMs
                           easing.type: Easing.OutCubic } }
                delegate: Item { id: srow; required property var modelData
                    required property int index
                    readonly property bool selected:
                        win.sourcePicked
                        && srow.index === sourceList.currentIndex
                    width: sourceList.width; height: 48
                    Rectangle { anchors.fill: parent; radius: Theme.radiusRow
                                border.color: Theme.focusRing
                                border.width: srow.selected
                                              && sourceList.activeFocus
                                              ? 1 : 0
                                color: srow.selected ? Theme.selection
                                       : srowHover.containsMouse
                                       ? Theme.hover : "transparent"
                                Behavior on color { ColorAnimation {
                                    duration: Theme.reduceMotion ? 0 : Theme.fadeMs } } }
                    MouseArea { id: srowHover; anchors.fill: parent
                                hoverEnabled: true; z: -1
                                acceptedButtons: Qt.LeftButton
                                    | Qt.RightButton | Qt.MiddleButton
                                onClicked: function(mouse) {
                                    win.sourcePicked = true
                                    sourceList.currentIndex = srow.index
                                    sourceList.forceActiveFocus()
                                    if (mouse.button === Qt.RightButton) {
                                        var pt = srowHover.mapToItem(win, mouse.x, mouse.y)
                                        sourceMenu.openAt(pt.x, pt.y) } } }
                    Item { width: 42; height: parent.height
                        GlassIcon { anchors.centerIn: parent
                                    name: srow.modelData.kind === "Folder"
                                          ? "folder" : "file"
                                    width: 17; height: 17; color: Theme.muted } }
                    Column { anchors.left: parent.left; anchors.leftMargin: 42
                             anchors.right: parent.right
                             anchors.rightMargin: 230
                             anchors.verticalCenter: parent.verticalCenter
                             spacing: 1
                        Text { width: parent.width; elide: Text.ElideRight
                               textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
                               text: srow.modelData.name; color: Theme.text
                               font.family: Theme.font
                               font.pixelSize: Theme.fontSize }
                        Text { width: parent.width; elide: Text.ElideMiddle
                               textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
                               text: srow.modelData.path; color: Theme.muted
                               font.family: Theme.monoFont
                               font.pixelSize: Theme.subhead } }
                    Text { anchors.right: parent.right; anchors.rightMargin: 58
                           textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
                           anchors.verticalCenter: parent.verticalCenter
                           width: 164; elide: Text.ElideRight
                           horizontalAlignment: Text.AlignRight
                           text: srow.modelData.kind + " · "
                                 + srow.modelData.sizeText
                           color: Theme.muted; font.family: Theme.monoFont
                           font.pixelSize: Theme.callout }
                    GlassIconButton { icon: "x"
                                      // Last row: tooltip below is
                                      // clipped by the list.
                                      toolTipAbove:
                                          srow.index
                                          === sourceList.count - 1
                                      label: qsTr("Remove %1")
                                                 .arg(srow.modelData.name)
                                      anchors.right: parent.right
                                      anchors.rightMargin: 10
                                      anchors.verticalCenter: parent.verticalCenter
                                      onClicked: Arc.removeSource(srow.index) }
                    Rectangle { anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.leftMargin: 42
                                anchors.right: parent.right; height: 1
                                color: Theme.separator; opacity: 0.55 }
                    Accessible.role: Accessible.ListItem
                    Accessible.name: srow.modelData.name
                    Accessible.selectable: true
                    Accessible.selected: srow.selected
                    Accessible.onPressAction: {
                        win.sourcePicked = true
                        sourceList.currentIndex = srow.index }
                    Accessible.description: qsTr("%1, %2")
                        .arg(srow.modelData.kind)
                        .arg(srow.modelData.sizeText) } }
            EmptyState { anchors.centerIn: parent
                         visible: Arc.sources.length === 0
                         icon: "archive"; title: qsTr("Nothing to archive yet")
                         detail: qsTr("Drop files or folders here. Their total size is shown before you create anything.") } }
        Column { id: formatRow; width: parent.width; spacing: 4
            Row { width: parent.width; spacing: 12
                Text { text: qsTr("Format"); color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.fontSize
                       anchors.verticalCenter: parent.verticalCenter }
                // Backend-owned list (Arc.createFormats): every
                // format create() accepts is pickable, tar.zst /
                // tar.lz4 / tar.lzma / tar.bz2 / plain tar
                // included. Natural widths — nine equal cells
                // would overflow the window.
                GlassSegmented { anchors.verticalCenter: parent.verticalCenter
                    equalWidths: false
                    label: qsTr("Format")
                    value: win.format
                    options: Arc.createFormats()
                    onChanged: function(v) { win.applyFormat(v) } } }
            Text { width: parent.width; wrapMode: Text.Wrap
                   textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
                   visible: text.length > 0
                   text: win.formatDetail(); color: Theme.muted
                   font.family: Theme.font
                   font.pixelSize: Theme.callout } }
        Flow { id: pwRow; width: parent.width; spacing: 12
            Text { id: pwLabel; text: qsTr("Password-protect")
                   color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   }
            GlassToggle { id: pwToggle; on: win.encrypt
                          label: qsTr("Password-protect")
                                                    onToggled: v => { win.encrypt = v
                              if (!v) { createPw.text = ""
                                        createPw2.text = "" } } }
            PasswordField { id: createPw
                            visible: win.encrypt
                            width: 190
                                                        placeholder: qsTr("Password")
                            accessibleName: qsTr("New archive password") }
            PasswordField { id: createPw2
                            visible: win.encrypt
                            width: 190
                                                        placeholder: qsTr("Confirm password")
                            accessibleName: qsTr("Confirm new archive password") }
            Text { visible: win.encrypt
                   width: win.narrow ? pwRow.width
                       : Math.max(90, pwRow.width - pwLabel.width
                           - pwToggle.width - createPw.width
                           - createPw2.width - 48)
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text
                   // No Accessible.liveRegion in QtQuick (load-fatal,

                   // Dec 26): announce text changes instead.

                   onTextChanged: if (text) Accessible.announce(text)
                   wrapMode: Text.Wrap
                                      // A missing password is a hint, not an error; only
                   // mismatch / unencryptable format read as danger.
                   color: !win.encryptable
                          || (createPw.text.length > 0
                              && createPw2.text.length > 0
                              && createPw.text !== createPw2.text)
                          ? Theme.dangerText : Theme.muted
                   font.family: Theme.font
                   font.pixelSize: Theme.callout
                   text: !win.encryptable
                         ? qsTr("Zip or 7z only — tar cannot be encrypted.")
                         : createPw.text.length === 0
                           || createPw2.text.length === 0
                           ? qsTr("Enter a password and confirm it to create the archive.")
                         : createPw.text !== createPw2.text
                           ? qsTr("Passwords do not match.") : "" } }
        Row { id: destRow; width: parent.width; spacing: 8
            GlassTextField { id: destPath
                             width: parent.width - createBtn.width
                                 - Theme.space8
                             text: "~/Documents/archive.zip"
                             placeholder: qsTr("~/Documents/archive.zip")
                             anchors.verticalCenter: parent.verticalCenter
                             onTextChanged: win.syncFormatFromDest()
                             onAccepted: if (createBtn.enabled) createBtn.clicked() }
            GlassButton { id: createBtn
                          label: qsTr("Create Archive"); primary: true
                          enabled: !Arc.busy && Arc.sources.length > 0
                                   && destPath.text.trim().length > 0
                                   && win.passwordReady
                                   && !Arc.destinationExists(destPath.text)
                          anchors.verticalCenter: parent.verticalCenter
                          onClicked: {
                              Arc.createFromSources(
                                  destPath.text,
                                  win.encrypt ? createPw.text : "")
                              createPw.text = ""; createPw2.text = ""
                          } } }
        Text { id: createNote; width: parent.width; wrapMode: Text.Wrap
               color: Arc.destinationExists(destPath.text)
                      ? Theme.dangerText : Theme.muted
               Behavior on color { ColorAnimation { duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
               font.family: Theme.font; font.pixelSize: Theme.callout
               Accessible.role: Accessible.StaticText
               Accessible.name: text
               // No Accessible.liveRegion in QtQuick (load-fatal,

               // Dec 26): announce text changes instead.

               onTextChanged: if (text) Accessible.announce(text)
               text: Arc.destinationExists(destPath.text)
                   ? qsTr("That file already exists — pick a new name. Create never overwrites.")
                   : win.encrypt
                       ? (destPath.text.toLowerCase().endsWith(".7z")
                          ? qsTr("7z encrypts the contents and the file names. Keep the password safe — it cannot be recovered.")
                          : qsTr("Zip encrypts the contents (AES-256); file names stay visible. Keep the password safe — it cannot be recovered."))
                       : qsTr("An existing file is never overwritten.") } }

    // ---- Status / progress ----
    Item { anchors.left: parent.left; anchors.right: parent.right
           anchors.bottom: parent.bottom; height: win.statusH; clip: true
        Rectangle { anchors.top: parent.top; anchors.left: parent.left
                    anchors.leftMargin: 20; anchors.right: parent.right
                    anchors.rightMargin: 20; height: 1; color: Theme.separator }
        Column { anchors.left: parent.left; anchors.leftMargin: 20
                 anchors.right: parent.right; anchors.rightMargin: 20
                 anchors.verticalCenter: parent.verticalCenter; spacing: 6
            Row { width: parent.width; spacing: 10
                Text { width: parent.width
                               textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
                               - (Arc.busy ? cancelJobBtn.width + 10 : 0)
                       wrapMode: Text.Wrap; maximumLineCount: 2
                       elide: Text.ElideRight; text: Arc.status.indexOf("Drop ") === 0 ? qsTr("Open an archive to see its contents.") : Arc.status
                       Accessible.role: Accessible.StaticText
                       Accessible.name: text
                       // No Accessible.liveRegion in QtQuick (load-fatal,

                       // Dec 26): announce text changes instead.

                       onTextChanged: if (text) Accessible.announce(text)
                       color: Arc.isError ? Theme.dangerText : Theme.muted
                       font.family: Theme.font; font.pixelSize: Theme.callout
                       anchors.verticalCenter: parent.verticalCenter }
                GlassButton { id: cancelJobBtn
                              label: qsTr("Cancel"); visible: Arc.busy
                              anchors.verticalCenter: parent.verticalCenter
                              onClicked: Arc.cancel() } }
            Rectangle { width: parent.width; height: 5; radius: 3
                        visible: Arc.busy; color: Theme.off; clip: true
                        Accessible.role: Accessible.ProgressBar
                        Accessible.name: Arc.jobLabel
                        Accessible.description: Arc.progressPercent >= 0
                            ? qsTr("%1%").arg(Arc.progressPercent)
                            : qsTr("Working")
                Rectangle { id: progressFill; height: parent.height; radius: 3
                            color: Arc.progressPercent < 0
                                   && Theme.reduceMotion
                                   ? Qt.rgba(Theme.accent.r, Theme.accent.g,
                                             Theme.accent.b, 0.35)
                                   : Theme.accent
                            width: Arc.progressPercent >= 0
                                   ? parent.width * Arc.progressPercent / 100
                                   : Theme.reduceMotion ? parent.width
                                                        : parent.width * 0.28
                            x: Arc.progressPercent >= 0 ? 0 : progressAnim.value
                            Behavior on width { NumberAnimation {
                                duration: Theme.reduceMotion ? 0 : Theme.fadeMs } } }
                QtObject { id: progressAnim; property real value: 0 }
                NumberAnimation { target: progressAnim; property: "value"
                                  from: -progressFill.width; to: win.width
                                  duration: Theme.reduceMotion ? 0 : 1300
                                  loops: Animation.Infinite
                                  running: Arc.busy
                                           && Arc.progressPercent < 0
                                           && !Theme.reduceMotion } }
            Text { visible: Arc.busy; color: Theme.muted
                   textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
                   width: parent.width; elide: Text.ElideRight
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   text: Arc.progressPercent >= 0
                         ? qsTr("%1% · %2").arg(Arc.progressPercent)
                               .arg(Arc.jobLabel)
                         : Arc.probing
                           ? qsTr("%n listing line(s) checked · %1 — nothing written yet", "", Arc.progressLines).arg(Arc.jobLabel)
                           : qsTr("%n file(s) processed · %1", "", Arc.progressLines).arg(Arc.jobLabel) } } }

    // ---- Extract conflict dialog ----
    // GlassDialog grammar (dim backdrop, centred near-opaque panel,
    // glyph disc, hairline, soft shadow, fade+scale, Esc cancels) with
    // the three-way choice a two-button alert cannot express. The safe
    // choice, Skip Existing, is the default (Return + initial focus);
    // Replace is red and never the default. Names listed are the real
    // destination conflicts from the backend, capped with a count.
    Item { id: conflictDlg; anchors.fill: parent; z: 20000
        readonly property bool shown: Arc.extractConflictPending
        visible: shown || panel.opacity > 0.01
        onShownChanged: {
            if (shown) skipBtn.forceActiveFocus()
            // Closing must not strand focus on a hidden button:
            // hand it back to Extract (or the list while a job
            // has Extract disabled).
            else if (extractBtn.enabled) extractBtn.forceActiveFocus()
            else contents.forceActiveFocus()
        }
        Accessible.role: Accessible.Dialog
        Accessible.name: conflictTitle.text
        Rectangle { anchors.fill: parent; color: Theme.backdrop
                    opacity: conflictDlg.shown ? 1 : 0
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.reduceMotion
                            ? Theme.reduceMotionFadeMs : Theme.backdropMs } }
                    MouseArea { anchors.fill: parent
                                enabled: conflictDlg.shown
                                onClicked: skipBtn.forceActiveFocus() } }
        Rectangle { x: panel.x; y: panel.y + 6; width: panel.width
                    height: panel.height; radius: Theme.radiusDialog
                    color: Theme.shadowSoft; opacity: panel.opacity }
        Rectangle { id: panel; anchors.centerIn: parent
                    width: Math.max(320, Math.min(460, win.width - 40))
                    height: Math.min(col.implicitHeight + 44,
                                     Math.max(200, win.height - 40))
                    radius: Theme.radiusDialog
                    color: Theme.panelColor
                    border.color: Theme.hairline; border.width: 1
                    opacity: conflictDlg.shown ? 1 : 0
                    scale: conflictDlg.shown || Theme.reduceMotion
                           ? 1 : Theme.dialogScaleFrom
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.reduceMotion
                            ? Theme.reduceMotionFadeMs
                            : conflictDlg.shown ? Theme.dialogInMs
                                                : Theme.dialogOutMs
                        easing.type: Easing.OutCubic } }
                    Behavior on scale { NumberAnimation {
                        duration: Theme.reduceMotion ? 0
                            : conflictDlg.shown ? Theme.dialogInMs
                                                : Theme.dialogOutMs
                        easing.type: Easing.OutCubic } }
            Column { id: col; anchors.fill: parent; anchors.margins: 22
                     spacing: 10
                GlassIcon { name: "warning"; width: 40; height: 40
                            color: Theme.danger }
                Text { id: conflictTitle; width: parent.width
                       textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
                       wrapMode: Text.Wrap
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: Theme.title3
                       font.weight: Font.DemiBold
                       text: Arc.extractConflicts.length === 1
                           ? qsTr("1 item already exists")
                           : qsTr("%1 items already exist")
                                 .arg(Arc.extractConflicts.length) }
                Text { width: parent.width; wrapMode: Text.Wrap
                       textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.fontSize; lineHeight: 1.25
                       text: qsTr("Extracting into %1 would replace:")
                                 .arg(Arc.extractConflictDestination) }
                Rectangle { width: parent.width; radius: Theme.radiusRow; clip: true
                            color: Theme.glass
                            border.width: 1; border.color: Theme.hairline
                            height: nameCol.implicitHeight + 16
                    Column { id: nameCol; anchors.left: parent.left
                             anchors.right: parent.right
                             anchors.verticalCenter: parent.verticalCenter
                             anchors.leftMargin: 14; anchors.rightMargin: 14
                             spacing: 3
                        Repeater { model: Array.from(Arc.extractConflicts)
                                              .slice(0, 6)
                            Text { required property string modelData
                                   textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
                                   width: nameCol.width
                                   elide: Text.ElideMiddle
                                   text: modelData; color: Theme.text
                                   font.family: Theme.monoFont
                                   font.pixelSize: Theme.callout } }
                        Text { visible: Arc.extractConflicts.length > 6
                               textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
                               width: nameCol.width; color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.callout
                               text: qsTr("…and %1 more")
                                     .arg(Arc.extractConflicts.length - 6) } } }
                Text { width: parent.width; wrapMode: Text.Wrap
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.fontSize; lineHeight: 1.25
                       text: qsTr("Replace overwrites them. Skip Existing keeps them and extracts everything else. Nothing has been written yet.") }
                Item { width: 1; height: 4 }
                // Stacked full-width pills (GlassDialog
                // grammar): safe primary on top, destructive
                // as red text on grey, Cancel last.
                Column { width: parent.width; spacing: 8
                    GlassButton { id: skipBtn; label: qsTr("Skip Existing")
                                  primary: true
                                  width: parent.width
                                  height: Theme.alertButtonH
                                  radius: Theme.alertButtonH / 2
                                  KeyNavigation.tab: replaceBtn
                                  KeyNavigation.backtab: cancelBtn
                                  onClicked: Arc.resolveExtractConflict(false) }
                    GlassButton { id: replaceBtn; label: qsTr("Replace")
                                  labelColor: Theme.danger
                                  width: parent.width
                                  height: Theme.alertButtonH
                                  radius: Theme.alertButtonH / 2
                                  KeyNavigation.tab: cancelBtn
                                  KeyNavigation.backtab: skipBtn
                                  onClicked: Arc.resolveExtractConflict(true) }
                    GlassButton { id: cancelBtn; label: qsTr("Cancel")
                                  width: parent.width
                                  height: Theme.alertButtonH
                                  radius: Theme.alertButtonH / 2
                                  KeyNavigation.tab: skipBtn
                                  KeyNavigation.backtab: replaceBtn
                                  onClicked: Arc.cancelExtractConflict() } } } }
        Shortcut { sequence: "Escape"; enabled: conflictDlg.shown
                   onActivated: Arc.cancelExtractConflict() }
        // Focused button's Return wins; unfocused Return takes the safe
        // default, never Replace.
        Shortcut { sequence: "Return"; enabled: conflictDlg.shown
                   onActivated: cancelBtn.activeFocus
                       ? Arc.cancelExtractConflict()
                       : replaceBtn.activeFocus
                         ? Arc.resolveExtractConflict(true)
                         : Arc.resolveExtractConflict(false) }
        Shortcut { sequence: "Enter"; enabled: conflictDlg.shown
                   onActivated: cancelBtn.activeFocus
                       ? Arc.cancelExtractConflict()
                       : replaceBtn.activeFocus
                         ? Arc.resolveExtractConflict(true)
                         : Arc.resolveExtractConflict(false) } }

    // ---- Password dialog ----
    // Same GlassDialog grammar as the conflict dialog. The field is
    // cleared on show and on submit; the password itself only ever
    // goes to Arc.submitPassword (backend feeds 7z via stdin).
    Item { id: pwDlg; anchors.fill: parent; z: 21000
        readonly property bool shown: Arc.passwordPending
        visible: shown || pwPanel.opacity > 0.01
        onShownChanged: {
            if (shown) { pwField.text = ""; pwField.forceActiveFocus() }
            else if (Arc.rows.length > 0) filterField.forceActiveFocus()
            else if (win.mode === "open") openBtn.forceActiveFocus()
            else addPath.forceActiveFocus()
        }
        Accessible.role: Accessible.Dialog
        Accessible.name: pwTitle.text
        Rectangle { anchors.fill: parent; color: Theme.backdrop
                    opacity: pwDlg.shown ? 1 : 0
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.reduceMotion
                            ? Theme.reduceMotionFadeMs : Theme.backdropMs } }
                    MouseArea { anchors.fill: parent
                                enabled: pwDlg.shown
                                onClicked: pwField.forceActiveFocus() } }
        Rectangle { x: pwPanel.x; y: pwPanel.y + 6; width: pwPanel.width
                    height: pwPanel.height; radius: Theme.radiusDialog
                    color: Theme.shadowSoft; opacity: pwPanel.opacity }
        Rectangle { id: pwPanel; anchors.centerIn: parent
                    width: Math.max(320, Math.min(420, win.width - 40))
                    height: Math.min(pwCol.implicitHeight + 44,
                                     Math.max(200, win.height - 40))
                    radius: Theme.radiusDialog
                    color: Theme.panelColor
                    border.color: Theme.hairline; border.width: 1
                    opacity: pwDlg.shown ? 1 : 0
                    scale: pwDlg.shown || Theme.reduceMotion
                           ? 1 : Theme.dialogScaleFrom
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.reduceMotion
                            ? Theme.reduceMotionFadeMs
                            : pwDlg.shown ? Theme.dialogInMs
                                          : Theme.dialogOutMs
                        easing.type: Easing.OutCubic } }
                    Behavior on scale { NumberAnimation {
                        duration: Theme.reduceMotion ? 0
                            : pwDlg.shown ? Theme.dialogInMs
                                          : Theme.dialogOutMs
                        easing.type: Easing.OutCubic } }
            Column { id: pwCol; anchors.fill: parent; anchors.margins: 22
                     spacing: 10
                GlassIcon { name: "lock"; width: 40; height: 40
                            color: Theme.appAccentText }
                Text { id: pwTitle; width: parent.width
                       wrapMode: Text.Wrap
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: Theme.title3
                       font.weight: Font.DemiBold
                       text: qsTr("Password required") }
                Text { width: parent.width; wrapMode: Text.Wrap
                       textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.fontSize; lineHeight: 1.25
                       text: qsTr("%1 is password-protected. Enter its password to continue — it is kept in memory for this session only.")
                                 .arg(Arc.passwordArchiveName) }
                Rectangle { width: parent.width; height: Theme.fieldH
                            radius: Theme.radiusCapsule
                            color: Theme.capsule
                            border.width: pwField.activeFocus ? 1 : 1
                            border.color: pwField.activeFocus
                                ? Theme.focusRing : Theme.hairline
                    TextInput { id: pwField; anchors.fill: parent
                                anchors.leftMargin: Theme.space10
                                anchors.rightMargin: Theme.space10
                                verticalAlignment: TextInput.AlignVCenter
                                clip: true; echoMode: TextInput.Password
                                selectionColor: Theme.selection
                                selectedTextColor: Theme.text
                                color: Theme.text; font.family: Theme.font
                                font.pixelSize: Theme.fontSize
                                Accessible.role: Accessible.EditableText
                                Accessible.name: qsTr("Archive password")
                                KeyNavigation.tab: pwCancelBtn
                                KeyNavigation.backtab: pwUnlockBtn
                                onAccepted: pwDlg.submit() }
                    Text { visible: pwField.text.length === 0
                           anchors.left: parent.left
                           anchors.leftMargin: Theme.space10
                           anchors.verticalCenter: parent.verticalCenter
                           Accessible.ignored: true // field name carries it
                           text: qsTr("Password"); color: Theme.muted
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize } }
                Text { visible: Arc.passwordError.length > 0
                       textFormat: Text.PlainText // batch761: archive/file text, never AutoText markup
                       width: parent.width; wrapMode: Text.Wrap
                       color: Theme.dangerText; font.family: Theme.font
                       font.pixelSize: Theme.callout
                       text: Arc.passwordError }
                Item { width: 1; height: 4 }
                Column { width: parent.width; spacing: 8
                    GlassButton { id: pwUnlockBtn; label: qsTr("Unlock"); primary: true
                                  width: parent.width
                                  height: Theme.alertButtonH
                                  radius: Theme.alertButtonH / 2
                                  KeyNavigation.tab: pwCancelBtn
                                  KeyNavigation.backtab: pwField
                                  enabled: pwField.text.length > 0
                                  onClicked: pwDlg.submit() }
                    GlassButton { id: pwCancelBtn; label: qsTr("Cancel")
                                  width: parent.width
                                  height: Theme.alertButtonH
                                  radius: Theme.alertButtonH / 2
                                  KeyNavigation.tab: pwField
                                  KeyNavigation.backtab: pwUnlockBtn
                                  onClicked: { pwField.text = ""
                                               Arc.cancelPassword() } } } } }
        function submit() {
            if (pwField.text.length === 0) return
            var pw = pwField.text
            pwField.text = ""
            Arc.submitPassword(pw)
        }
        Shortcut { sequence: "Escape"; enabled: pwDlg.shown
                   onActivated: { pwField.text = ""
                                  Arc.cancelPassword() } } }

    GlassScrollBar { parent: contentsCard; target: contents; mode: "always"
                     anchors.right: parent.right; anchors.top: parent.top
                     anchors.topMargin: 33; anchors.bottom: parent.bottom }
    GlassScrollBar { parent: sourceCard; target: sourceList; mode: "always"
                     anchors.right: parent.right; anchors.top: parent.top
                     anchors.bottom: parent.bottom }
    GlassContextMenu { id: contentsMenu
        model: [
            { label: qsTr("Extract Selected"), id: "extract-selected",
              enabled: win.canExtractSelection,
              why: win.selectedUnsafe
                  ? qsTr("A selected entry is unsafe") : "" },
            { label: qsTr("Select All"), id: "select-all" } ]
        onTriggered: function(index, id) {
            if (id === "extract-selected") win.extractSelected()
            else if (id === "select-all") win.selectAllContents() } }
    GlassContextMenu { id: sourceMenu
        model: [
            { label: qsTr("Remove"), id: "remove" },
            { label: qsTr("Clear"), id: "clear",
              enabled: Arc.sources.length > 0 } ]
        onTriggered: function(index, id) {
            if (id === "remove" && sourceList.currentIndex >= 0)
                Arc.removeSource(sourceList.currentIndex)
            else if (id === "clear") Arc.clearSources() } }
    DropArea { anchors.fill: parent; z: 50
        enabled: !conflictDlg.shown && !pwDlg.shown
        onDropped: function(drop) {
            if (drop.hasUrls) win.handleDrop(drop.urls)
            drop.acceptProposedAction()
        }
        Rectangle { anchors.fill: parent; anchors.margins: 12; radius: Theme.radiusPanel
                    visible: opacity > 0.01
                    opacity: parent.containsDrag ? 1 : 0
                    scale: parent.containsDrag || Theme.reduceMotion ? 1 : 0.99
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
                    Behavior on scale { NumberAnimation {
                        duration: Theme.reduceMotion ? 0 : Theme.springMs
                        easing.type: Easing.OutCubic } }
                    color: Qt.rgba(Theme.accent.r, Theme.accent.g,
                                   Theme.accent.b, 0.12)
                    border.width: 2; border.color: Theme.accentText
            Column { anchors.centerIn: parent; spacing: 10
                GlassIcon { anchors.horizontalCenter: parent.horizontalCenter
                            name: "archive"; width: 36; height: 36
                            color: Theme.accentText }
                Text { anchors.horizontalCenter: parent.horizontalCenter
                       width: Math.min(implicitWidth, win.width - 80)
                       wrapMode: Text.Wrap
                                              text: qsTr("Drop to open, or to add to a new archive")
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: Theme.title3
                       font.weight: Font.DemiBold } } } }
}
