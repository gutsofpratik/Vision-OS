pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassShell
// Prototype launcher: clear glass panel, search capsule centred at top,
// quiet icon grid with real resolved icons. Type to filter, arrows move,
// Enter launches, Escape closes.
Window {
    id: win
    objectName: "launcher"; property bool open: ShellState.launcherOpen
    visible: open || panel.opacity > 0.01; color: "transparent"
    flags: Qt.FramelessWindowHint; width: 896; height: 648
    property var appEntries: []
    property string status: ""
    // Entry cascade plays on open only; filtering/scrolling after
    // that must not replay it (delegates are recreated per keystroke).
    property bool primed: true
    Timer { id: primeTimer; interval: 850
            onTriggered: win.primed = true }
    // Filter cache: the model binding re-evaluates per
    // keystroke and a fresh array recreates every GridView
    // delegate even when the result set is unchanged. Same
    // query + same entries = same array identity; a query
    // that extends the previous one filters only its subset.
    property var filterEntries: null
    property string filterQuery: "\u0000"
    property var filterOut: []
    function filtered(t) {
        var q = t.trim().toLowerCase()
        if (win.filterEntries === win.appEntries
                && q === win.filterQuery)
            return win.filterOut
        var source = win.appEntries
        if (win.filterEntries === win.appEntries
                && win.filterQuery.length > 0
                && q.length > win.filterQuery.length
                && q.indexOf(win.filterQuery) === 0)
            source = win.filterOut
        var out = []
        if (q === "") {
            out = win.appEntries
        } else {
            for (var i = 0; i < source.length; ++i) {
                var a = source[i]
                if ((a.searchText || (a.name + " "
                        + a.keywords + " " + a.comment + " "
                        + a.categories).toLowerCase())
                        .indexOf(q) >= 0)
                    out.push(a)
            }
        }
        win.filterEntries = win.appEntries
        win.filterQuery = q
        win.filterOut = out
        return out
    }
    readonly property string queryTrim: field.text.trim()

    // QA only: sandbox has no installed Glass apps; with qa/icon-dir set,
    // screenshot the shipped 20 with MacTahoe alias icons. Inert live.
    property string qaDir: "\u0000"
    property var qaCache: null
    function qaEntries() {
        var dir = ShellPrefs.getString("qa/icon-dir", "")
        if (dir === win.qaDir) return win.qaCache
        win.qaDir = dir
        if (dir === "") { win.qaCache = null; return null }
        var apps = [["About","apps/scalable/info.svg"],
            ["Archive","apps/scalable/file-roller.svg"],
            ["Calculator","apps/scalable/accessories-calculator.svg"],
            ["Calendar","apps/scalable/calendar-blue-31.svg"],
            ["Camera","apps/scalable/accessories-camera.svg"],
            ["Clock","apps/scalable/preferences-system-time.svg"],
            ["Disks","devices/scalable/drive-harddisk.svg"],
            ["Files","apps/scalable/file-manager.svg"],
            ["Activity Monitor","apps/scalable/utilities-system-monitor.svg"],
            ["Music","apps/scalable/elisa.svg"],
            ["Notes","apps/scalable/org.gnome.Notes.svg"],
            ["Photos","apps/scalable/org.gnome.Loupe.svg"],
            ["Reminders","apps/scalable/gnome-todo.svg"],
            ["Screenshot","apps/scalable/accessories-screenshot.svg"],
            ["Settings","apps/scalable/preferences-system.svg"],
            ["Store","apps/scalable/synaptic.svg"],
            ["Terminal","apps/scalable/utilities-terminal.svg"],
            ["Text Editor","apps/scalable/accessories-text-editor.svg"],
            ["Translate","apps/scalable/accessories-dictionary.svg"],
            ["Weather","apps/scalable/org.gnome.Weather.svg"]]
        win.qaCache = apps.map(function(a, i) {
            return { name: a[0], comment: "", keywords: "", categories: "",
                     searchText: a[0].toLowerCase(),
                     exec: "", index: i, icon: dir + "/" + a[1] } })
        return win.qaCache
    }
    function launchEntry(a) {
        if (!a) return
        // QA entries carry no exec and a synthetic index: launching by
        // index would open an unrelated real app. Refuse plainly.
        if (!a.exec) { win.status = "Couldn't open " + a.name; return }
        if (Apps.launch(a.index)) ShellState.closeOverlays()
        else win.status = "Couldn't open " + a.name
    }
    function launchSelected() {
        if (grid.currentIndex >= 0 && grid.currentIndex < grid.count)
            win.launchEntry(grid.model[grid.currentIndex])
    }
    // Arrow navigation: GridView's own moveCurrentIndex* knows the
    // real column count for the current width (a hardcoded step of 7
    // was wrong at this panel width) and stops at edges instead of
    // wrapping or clamping into another column.
    function moveSelection(dx, dy) {
        if (grid.count === 0) return
        if (grid.currentIndex < 0 || grid.currentIndex >= grid.count)
            grid.currentIndex = 0
        if (dx < 0) grid.moveCurrentIndexLeft()
        else if (dx > 0) grid.moveCurrentIndexRight()
        else if (dy < 0) grid.moveCurrentIndexUp()
        else if (dy > 0) grid.moveCurrentIndexDown()
        grid.positionViewAtIndex(grid.currentIndex, GridView.Contain)
    }
    // PageUp/PageDown jump a screenful of the grid (the field
    // already emits pageNavigate for list surfaces; the grid
    // ignored it, so the keys were dead here). Step is the
    // visible rows x columns at the current panel size.
    function pageSelection(dir) {
        if (grid.count === 0) return
        var cols = Math.max(1, Math.floor(grid.width / grid.cellWidth))
        var rows = Math.max(1, Math.floor(grid.height / grid.cellHeight))
        var at = grid.currentIndex < 0 ? 0 : grid.currentIndex
        grid.currentIndex = Math.max(0, Math.min(grid.count - 1,
                                                 at + dir * cols * rows))
        grid.positionViewAtIndex(grid.currentIndex, GridView.Contain)
    }
    function prepare() {
        win.primed = false; primeTimer.restart()
        // Stat-fingerprint gate: a full .desktop rescan + icon
        // re-resolve on every open was the Launcher's main cost;
        // installed/removed/edited apps still land immediately.
        Apps.reloadIfChanged()
        win.appEntries = win.qaEntries() || Apps.entries()
        win.status = ""
        field.clear()
        grid.currentIndex = grid.count > 0 ? 0 : -1
        field.forceActiveFocus()
    }
    // Per-rect refraction (glass-rects-launcher.json): plate +
    // search capsule, same recipe as Search, own rect file.
    function publishRects() {
        if (!win.open && !win.visible) return
        var out = []
        // Opposite corners too: mapToItem carries the entrance
        // scale/translate, panel.width does not.
        var pp = panel.mapToItem(null, 0, 0)
        var pq = panel.mapToItem(null, panel.width, panel.height)
        out.push([pp.x, pp.y, pq.x - pp.x, pq.y - pp.y,
                  panel.radius * (pq.x - pp.x) / panel.width])
        var fp = field.mapToItem(null, 0, 0)
        var fq = field.mapToItem(null, field.width, field.height)
        out.push([fp.x, fp.y, fq.x - fp.x, fq.y - fp.y,
                  (fq.y - fp.y) / 2])
        ShellPrefs.publishGlassRects("launcher", out, win.open)
    }
    property int rectTrackTicks: 0
    function trackRects() { win.rectTrackTicks = Theme.rectTrackTicks
                             rectTimer.restart() }
    // Bounded tracking through the entrance/exit springs (see
    // Theme.rectTrackMs): rects follow the panel geometry frame
    // by frame, then the final empty publish releases identity
    // once the exit fade is actually done -- closing used to
    // drop the backdrop instantly under a still-visible panel.
    Timer { id: rectTimer; interval: Theme.rectTrackMs; repeat: true
            onTriggered: { if (win.open || win.visible)
                               win.publishRects()
                           if (--win.rectTrackTicks <= 0) { stop()
                               if (!win.open)
                                   ShellPrefs.publishGlassRects(
                                       "launcher", []) } } }
    onOpenChanged: { if (win.open) win.prepare()
                     win.publishRects(); win.trackRects() }
    onHeightChanged: win.trackRects()
    onWidthChanged: win.trackRects()
    // prepare() can run before the surface is mapped; re-assert focus
    // once visible so the first arrow/Enter is never lost.
    onVisibleChanged: if (visible && win.open) field.forceActiveFocus()
    GlassPanel { id: panel
        // Settings > Mouse > Swipe between pages: horizontal
        // scrolling pages to the neighbouring shell panel
        // (ShellState.noteHorizontalScroll); vertical wheel is
        // left unaccepted so lists keep scrolling.
        WheelHandler { enabled: win.open && Theme.mouseSwipePages
            onWheel: event => {
                var horizontal = Math.abs(event.angleDelta.x)
                    > Math.abs(event.angleDelta.y)
                event.accepted = horizontal
                if (horizontal)
                    ShellState.noteHorizontalScroll(
                        event.angleDelta.x) } }
        opacity: win.open ? 1 : 0
        scale: win.open ? 1 : 0.96
        transformOrigin: Item.Center
        transform: Translate { y: win.open ? 0 : -14
            Behavior on y { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springPanel
                damping: Theme.springDamping; epsilon: 0.1 } } }
        Behavior on opacity { NumberAnimation {
            duration: win.open ? Theme.panelInMs : Theme.panelOutMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.002 } }
        anchors.fill: parent; anchors.margins: 8
        // Clicking panel chrome must not strand keyboard focus:
        // arrows/Enter/Escape live in the search field.
        MouseArea { anchors.fill: parent; z: -1
                    onClicked: field.forceActiveFocus() }
        Column { anchors.fill: parent; anchors.margins: 28; spacing: 22
            TextFieldLike { id: field; width: 360; height: 44
                anchors.horizontalCenter: parent.horizontalCenter
                placeholder: "Search"
                accessibleName: qsTr("Search applications")
                gridArrows: true
                onTextChanged: { if (field.text !== "") win.primed = true
                                 grid.currentIndex = grid.count > 0 ? 0 : -1 }
                onAccepted: win.launchSelected()
                onArrowPressed: (dx, dy) => win.moveSelection(dx, dy)
                onPageNavigate: dir => win.pageSelection(dir)
                onTabNavigate: dir => win.moveSelection(dir, 0)
                onEscapePressed: ShellState.closeOverlays()
                onLookUp: word => {
                    ShellState.pendingSearchText = word
                    ShellState.toggleSearch() } }
            Item { width: parent.width; height: parent.height - 110
                // One selection plate glides between cells (arrow
                // keys + hover) instead of per-cell colour swaps.
                Rectangle { id: selPlate; radius: Theme.windowRadius; color: Theme.off
                    GlassEdge { anchors.fill: parent; radius: Theme.windowRadius }
                    border.color: Theme.hairline; border.width: 1
                    width: 112; height: 114
                    readonly property int cols: Math.max(1,
                        Math.floor(grid.width / grid.cellWidth))
                    x: grid.currentIndex >= 0
                       ? (grid.currentIndex % cols) * grid.cellWidth + 4
                         - grid.contentX : -200
                    y: grid.currentIndex >= 0
                       ? Math.floor(grid.currentIndex / cols)
                         * grid.cellHeight + 4 - grid.contentY : -200
                    opacity: grid.currentIndex >= 0 && win.open ? 1 : 0
                    Behavior on x { enabled: !grid.moving
                                    && selPlate.opacity > 0.5
                                    && !Theme.reduceMotion
                        SpringAnimation { spring: Theme.springSnap
                        damping: Theme.springDamping; epsilon: 0.1 } }
                    Behavior on y { enabled: !grid.moving
                                    && selPlate.opacity > 0.5
                                    && !Theme.reduceMotion
                        SpringAnimation { spring: Theme.springSnap
                        damping: Theme.springDamping; epsilon: 0.1 } }
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.reduceMotion ? 0 : 120 } } }
                GridView { id: grid; anchors.fill: parent
                    cellWidth: 120; cellHeight: 122; clip: true
                    // Focus stays in the search field; the grid only
                    // tracks currentIndex (see moveSelection).
                    keyNavigationEnabled: false
                    highlightFollowsCurrentItem: false
                    boundsBehavior: Flickable.StopAtBounds
                    model: win.filtered(field.text)
                    // Filtering can invalidate the selection after the
                    // field's onTextChanged already ran (model binding
                    // order): never leave Enter/arrows with no target
                    // while matches exist.
                    onCountChanged: {
                        if (count === 0) currentIndex = -1
                        else if (currentIndex < 0 || currentIndex >= count)
                            currentIndex = 0
                    }
                    delegate: Item { id: cell; required property var modelData
                        required property int index
                        width: 120; height: 122
                        // Assistive-tech route to the cell click;
                        // keyboard stays in the search field (arrows
                        // + Return), selection is announced so the
                        // highlighted app is not colour/plate only.
                        Accessible.role: Accessible.Button
                        Accessible.name: cell.modelData.name
                        Accessible.description:
                            grid.currentIndex === cell.index
                            ? qsTr("Selected. Press to open.")
                            : qsTr("Press to open.")
                        Accessible.onPressAction: {
                            grid.currentIndex = cell.index
                            win.launchEntry(cell.modelData)
                        }
                        // Dwell control (Theme, live): resting the
                        // pointer on a cell launches it after the
                        // same 1.2 s pause as Dock/PillButton/Search
                        // chips; moving >8px restarts, leaving
                        // cancels, once per entry. The win.open
                        // guard stops a pause that outlives the
                        // launcher (hiding may not deliver onExited)
                        // from launching into a closed overlay.
                        property real dwellProgress: 0
                        property bool dwellDone: false
                        property real dwellX: 0
                        property real dwellY: 0
                        NumberAnimation { id: cellDwellAnim
                            target: cell; property: "dwellProgress"
                            from: 0; to: 1; duration: Theme.dwellMs
                            onFinished: { cell.dwellDone = true
                                if (Theme.dwellControl && win.open) {
                                    grid.currentIndex = cell.index
                                    win.launchEntry(cell.modelData)
                                } } }
                        function dwellStart(x, y) {
                            cell.dwellX = x; cell.dwellY = y
                            if (Theme.dwellControl && !cell.dwellDone)
                                cellDwellAnim.restart()
                        }
                        function dwellCancel() {
                            cellDwellAnim.stop()
                            cell.dwellProgress = 0
                            cell.dwellDone = false
                        }
                        property real entered: win.primed ? 1 : 0
                        opacity: entered
                        transform: Translate { y: (1 - cell.entered) * 14 }
                        SequentialAnimation {
                            PauseAnimation {
                                duration: Theme.reduceMotion ? 0
                                    : Math.min(cell.index, 13) * 24 }
                            NumberAnimation { target: cell
                                property: "entered"; from: 0; to: 1
                                duration: Theme.reduceMotion ? 0 : 380
                                easing.type: Easing.OutQuint }
                            running: !win.primed }
                        // Selection plate lives outside the grid
                        // (selPlate above) so it can glide.
                        Column { anchors.centerIn: parent; spacing: 8
                            scale: cellMouse.pressed ? Theme.pressScaleIcon : 1.0
                            Behavior on scale { enabled: !Theme.reduceMotion
                                SpringAnimation {
                                spring: Theme.springSnap
                                damping: Theme.springDamping
                                epsilon: 0.002 } }
                            Item { width: 72; height: 72
                                anchors.horizontalCenter: parent.horizontalCenter
                                Rectangle { anchors.fill: parent; radius: Theme.radiusLauncherPlate
                                    color: Theme.card
                                    visible: iconImg.status === Image.Error
                                             || !cell.modelData.icon }
                                Image { id: iconImg; anchors.centerIn: parent
                                    width: 72; height: 72
                                    source: cell.modelData.icon
                                            ? "file://" + cell.modelData.icon : ""
                                    sourceSize.width: 144
                                    sourceSize.height: 144
                                    asynchronous: true
                                    visible: status === Image.Ready }
                                Text { anchors.centerIn: parent
                                    color: Theme.text
                                    text: cell.modelData.name.charAt(0)
                                              .toUpperCase()
                                    visible: !cell.modelData.icon
                                              || iconImg.status === Image.Error
                                    font.family: Theme.font
                                    font.pixelSize: Theme.largeTitle; font.bold: true } }
                            Text { text: cell.modelData.name; color: Theme.text
                                   font.family: Theme.font; font.pixelSize: Theme.callout
                                   width: 108
                                   horizontalAlignment: Text.AlignHCenter
                                   elide: Text.ElideRight } }
                        // Dwell pause filling along the cell foot,
                        // inside the selection plate's width.
                        Rectangle { height: 2; radius: 1
                            color: Theme.accent
                            anchors.left: parent.left
                            anchors.leftMargin: 14
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 6
                            width: (parent.width - 28)
                                   * cell.dwellProgress
                            visible: cell.dwellProgress > 0
                                     && !cell.dwellDone }
                        MouseArea { id: cellMouse; anchors.fill: parent
                            hoverEnabled: true
                            // Arm coords only on entry: filtering
                            // recreates cells under a stationary
                            // cursor, and that must not dwell-launch
                            // while typing. Real motion starts it.
                            onEntered: { grid.currentIndex = cell.index
                                         cell.dwellX = mouseX
                                         cell.dwellY = mouseY }
                            onExited: cell.dwellCancel()
                            onPositionChanged: mouse => {
                                if (cell.dwellProgress === 0
                                        || Math.abs(mouse.x
                                                    - cell.dwellX) > 8
                                        || Math.abs(mouse.y
                                                    - cell.dwellY) > 8)
                                    cell.dwellStart(mouse.x, mouse.y) }
                            onClicked: win.launchEntry(cell.modelData) } }
                }
                GlassScrollBar { target: grid
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom }
                Text { anchors.centerIn: parent; visible: grid.count === 0
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text
                    width: parent.width - 48; elide: Text.ElideRight
                    horizontalAlignment: Text.AlignHCenter
                    text: win.queryTrim === "" ? "No applications yet"
                          : "No apps match “" + win.queryTrim + "”"
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: Theme.fontSize }
            }
            Text { text: win.status; visible: win.status !== ""
                   Accessible.role: Accessible.StaticText
                   Accessible.name: win.status
                   color: Theme.muted; height: 16
                   anchors.horizontalCenter: parent.horizontalCenter
                   font.family: Theme.font; font.pixelSize: Theme.callout }
        }
    }
    // Escape/Enter/arrows also work if focus ever leaves the field
    // (click on chrome, compositor focus race on open). Enter/arrows
    // are gated on the field NOT being focused so they cannot double
    // with the field's own accepted/arrow handling.
    Shortcut { sequence: "Escape"; enabled: win.open
               onActivated: ShellState.closeOverlays() }
    Shortcut { sequence: "Return"; enabled: win.open && !field.fieldFocused
               onActivated: win.launchSelected() }
    Shortcut { sequence: "Enter"; enabled: win.open && !field.fieldFocused
               onActivated: win.launchSelected() }
    Shortcut { sequence: "Left"; enabled: win.open && !field.fieldFocused
               onActivated: win.moveSelection(-1, 0) }
    Shortcut { sequence: "Right"; enabled: win.open && !field.fieldFocused
               onActivated: win.moveSelection(1, 0) }
    Shortcut { sequence: "Up"; enabled: win.open && !field.fieldFocused
               onActivated: win.moveSelection(0, -1) }
    Shortcut { sequence: "Down"; enabled: win.open && !field.fieldFocused
               onActivated: win.moveSelection(0, 1) }
    Shortcut { sequence: "PgUp"; enabled: win.open && !field.fieldFocused
               onActivated: win.pageSelection(-1) }
    Shortcut { sequence: "PgDown"; enabled: win.open && !field.fieldFocused
               onActivated: win.pageSelection(1) }
}
