import QtQuick
import QtQuick.Window
import GlassUI
import GlassAbout

// System Information (Pratik refs Dec 18): floating inset tree
// sidebar — Hardware / Network / Software, expandable children,
// blue selected pill — right side label:value overview read live
// from this Linux device, bottom breadcrumb. No serial numbers,
// MAC or IP addresses are collected.
GlassWindow {
    id: win
    sidebarPaneWidth: sidebar.width
    // Video f-0205: About opens as a tall narrow card (device art,
    // name, Processor/Graphics/Memory, More Info…). The full
    // System Information tree is behind More Info, not the face.
    property bool details: false
    // batch717 F8: card is fixed-size (macOS About card); only the
    // System Information face resizes/zooms/full-screens.
    resizable: win.details
    width: details ? 920 : 308; height: details ? 640 : 486
    minimumWidth: details ? 860 : 308; minimumHeight: details ? 560 : 486
    maximumWidth: details ? 10000 : 308; maximumHeight: details ? 10000 : 486
    // Face switch recentres on the old centre, clamped on-screen,
    // so a card at a corner never pushes details off-screen.
    function setDetails(v) {
        if (win.details === v) return
        var nw = v ? 920 : 308, nh = v ? 640 : 486
        var cx = win.x + win.width / 2, cy = win.y + win.height / 2
        win.details = v
        var g = win.screen ? win.screen.availableGeometry : null
        var nx = Math.round(cx - nw / 2), ny = Math.round(cy - nh / 2)
        if (g) {
            nx = Math.max(g.x, Math.min(nx, g.x + g.width - nw))
            ny = Math.max(g.y, Math.min(ny, g.y + g.height - nh))
        }
        win.x = nx; win.y = ny
    }
    visible: true
    title: details ? qsTr("System Information") : qsTr("About This Computer")
    color: "transparent"
    appId: "org.glassos.About"; appName: qsTr("About")
    // No sub-dialog: this window IS the details surface and nothing
    // here is destructive; Help > About is the core GlassWindow one.
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Refresh"), action: "app:refresh" },
            { label: qsTr("Copy Report"), action: "app:copy-report" },
            { label: qsTr("Save Report…"), action: "app:save-report" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Select All"), action: "app:select-all" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About System Information"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "refresh") win.doRefresh()
        else if (actionId === "copy-report") win.copyReport()
        else if (actionId === "save-report") win.saveReport()
        else if (actionId === "copy") win.copySelectedRow()
        else if (actionId === "select-all") win.selectAllRows()
    }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }
    // Shared danger-as-text step (was a local copy: raw danger
    // in dark, #c62f35 in light).
    readonly property color dangerText: Theme.dangerText
    // Refresh feedback: the shared GlassIconButton exposes no
    // glyph to spin, so the button takes the selected wash +
    // "Refreshing" name briefly instead of acting silently.
    property bool refreshing: false
    // batch717 F6: one status, shown on BOTH faces, kept until the
    // next action (no auto-vanish), failures surfaced like saves.
    property bool copied: false
    property string saveStatus: ""
    property bool saveFailed: false
    function clearStatus() {
        win.copied = false; win.saveStatus = ""; win.saveFailed = false
    }
    function copyReport() {
        win.copied = About.copySummary()
        win.saveFailed = !win.copied
        win.saveStatus = win.copied ? "" : qsTr("Could not copy report")
    }
    function doRefresh() {
        if (win.refreshing) return
        win.clearStatus(); win.refreshing = true
        // Busy state paints first; the synchronous sweep runs after.
        Qt.callLater(function() {
            About.refresh(); win.revalidateSelection()
            win.refreshing = false
        })
    }
    function saveReport() {
        var r = About.saveSummary()
        win.copied = false
        win.saveFailed = !r["ok"]
        win.saveStatus = r["ok"]
            ? qsTr("Saved to %1").arg(r["path"])
            : r["error"]
    }
    Shortcut { sequence: "Ctrl+S"; onActivated: win.saveReport() }
    Shortcut { sequence: "Ctrl+Shift+C"; onActivated: win.copyReport() }
    Shortcut { sequence: "Ctrl+R"; onActivated: win.doRefresh() }
    // batch717 F1: Esc returns details -> card (fullscreen Esc is
    // GlassWindow's own, hence the guard).
    Shortcut { sequence: "Escape"
               enabled: win.details && !win.isFullScreen
               onActivated: win.setDetails(false) }
    // batch717 F2: selected detail row(s) for Edit > Copy.
    property int selectedRow: -1
    property bool allRowsSelected: false
    function rowText(r) { return r.label + ": " + r.value }
    function copySelectedRow() {
        if (!win.currentNode || win.currentNode.rows.length === 0) return
        var text = ""
        if (win.allRowsSelected)
            text = win.currentNode.rows.map(win.rowText).join("\n")
        else if (win.selectedRow >= 0
                 && win.selectedRow < win.currentNode.rows.length)
            text = win.rowText(win.currentNode.rows[win.selectedRow])
        else return
        if (!About.copyText(text)) {
            win.saveFailed = true
            win.saveStatus = qsTr("Could not copy report")
        } else { win.saveFailed = false
                 win.saveStatus = qsTr("Row copied") }
    }
    function selectAllRows() {
        win.allRowsSelected = true; win.selectedRow = -1
    }

    // Selection: category index + child name ("" = category overview).
    property int catIndex: 0
    property string childName: ""
    property var expanded: ({ "Hardware": true, "Network": true,
                              "Software": true })
    readonly property var category: About.tree.length > win.catIndex
                                    ? About.tree[win.catIndex] : null
    readonly property var currentNode: {
        if (!win.category) return null
        if (win.childName.length === 0) return win.category
        for (var i = 0; i < win.category.children.length; ++i)
            if (win.category.children[i].key === win.childName)
                return win.category.children[i]
        return win.category
    }
    // batch717 F7: after refresh, a vanished child must not leave
    // breadcrumb/title claiming it with no tree row selected.
    function revalidateSelection() {
        if (win.catIndex >= About.tree.length) {
            win.catIndex = 0; win.childName = ""; return
        }
        if (win.childName.length === 0) return
        var kids = win.category ? win.category.children : []
        for (var i = 0; i < kids.length; ++i)
            if (kids[i].key === win.childName) return
        win.childName = ""
    }
    function select(cat, child) {
        if (cat === win.catIndex && child === win.childName) return
        win.catIndex = cat; win.childName = child
        win.selectedRow = -1; win.allRowsSelected = false
        rowsFlick.contentY = 0
        if (!Theme.reduceMotion) {
            rowsCol.opacity = 0.35; rowsFade.restart()
        }
    }
    function toggleExpand(name) {
        var e = Object.assign({}, win.expanded)
        e[name] = !e[name]; win.expanded = e
    }
    // batch1132 F4: expanding reveals children, collapsing clamps.
    function revealDisclosure(catItem, discItem, expanded) {
        var maxY = Math.max(0, treeFlick.contentHeight - treeFlick.height)
        if (!expanded) {
            treeFlick.contentY = Math.min(treeFlick.contentY, maxY)
            return
        }
        var top = catItem.mapToItem(treeFlick.contentItem, 0, 0).y
        var bottom = top + catItem.height
        if (bottom > treeFlick.contentY + treeFlick.height)
            treeFlick.contentY = Math.min(maxY,
                bottom - treeFlick.height + 16)
        else if (top < treeFlick.contentY)
            treeFlick.contentY = Math.max(0, top - 8)
    }

    // One tree row (category or child).
    component TreeRow: Rectangle {
        id: tr
        property string label: ""
        property bool selected: false
        property bool isCategory: false
        property bool isExpanded: true
        // batch1132 F2: chevron rides disclosure progress, one clock.
        property real expandProgress: tr.isExpanded ? 1 : 0
        // Collapsed children stay in the tree (height 0, clipped)
        // but must leave Tab order / AT focus, and a focus that
        // outlives a mouse collapse must not activate invisibly.
        property bool tabbable: true
        property var flick: null // sidebar scroller, focus reveal
        signal clicked()
        signal chevronClicked()
        readonly property bool _isTreeRow: true
        readonly property bool _hasLabel: tr.label.trim().length > 0
        // Ancestor visible/enabled walk (batch337, testing334 F4):
        // hiding the sidebar or disabling an ancestor must gate
        // focus, activation, ink and AT focusability, not just
        // this row's own tabbable flag.
        property bool _live: true
        property bool _ready: false
        readonly property bool _usable: tr.tabbable && tr._live
                                        && tr._hasLabel
        // activeFocusOnTab flips through _syncTab(), never by
        // direct binding: releasing focus first avoids Qt's
        // "Cannot set activeFocusOnTab to false once item is
        // the active focus item" warning on collapse/hide.
        property bool _tabFlag: true
        implicitWidth: 96
        width: Math.max(96, parent ? parent.width : 220)
        height: Theme.sidebarRow
        radius: Theme.sidebarRowRadius
        objectName: "localFocus"
        activeFocusOnTab: tr._tabFlag
        function _refreshLive() {
            var it = tr, live = true
            while (it) {
                if (!it.visible || !it.enabled) { live = false; break }
                it = it.parent
            }
            tr._live = live
        }
        property var _liveWatched: []
        function _rewireLive() {
            for (var n = 0; n < tr._liveWatched.length; n++) {
                tr._liveWatched[n].visibleChanged
                    .disconnect(tr._refreshLive)
                tr._liveWatched[n].enabledChanged
                    .disconnect(tr._refreshLive)
            }
            tr._liveWatched = []
            var it = tr
            while (it) {
                it.visibleChanged.connect(tr._refreshLive)
                it.enabledChanged.connect(tr._refreshLive)
                tr._liveWatched.push(it)
                it = it.parent
            }
            tr._refreshLive()
        }
        Component.onCompleted: {
            tr._ready = true; tr._rewireLive(); tr._syncTab()
        }
        onParentChanged: if (tr._ready) tr._rewireLive()
        Component.onDestruction: {
            for (var n = 0; n < tr._liveWatched.length; n++) {
                tr._liveWatched[n].visibleChanged
                    .disconnect(tr._refreshLive)
                tr._liveWatched[n].enabledChanged
                    .disconnect(tr._refreshLive)
            }
        }
        function _syncTab() {
            if (!tr._usable && tr.activeFocus) {
                // Collapse of a focused child lands focus on the
                // nearest usable row above (its category, mac
                // outline grammar); hide/disable just releases.
                var rows = tr._live ? tr._rows() : []
                var root = tr.flick ? tr.flick.contentItem : tr
                if (!tr.flick)
                    while (root.parent) root = root.parent
                var selfY = tr.mapToItem(root, 0, 0).y
                var target = null
                for (var i = 0; i < rows.length; ++i)
                    if (rows[i].mapToItem(root, 0, 0).y < selfY)
                        target = rows[i]
                try {
                    if (target) target.forceActiveFocus()
                    else tr.focus = false
                } catch (e) {}
            }
            tr._tabFlag = tr._usable
        }
        on_UsableChanged: if (tr._ready) tr._syncTab()
        // Visible usable rows in visual order, found by marker
        // under the sidebar scroller (or the top ancestor).
        function _rows() {
            var root = tr.flick ? tr.flick.contentItem : tr
            if (!tr.flick)
                while (root.parent) root = root.parent
            var out = []
            function walk(it) {
                if (it !== tr && it._isTreeRow && it._usable)
                    out.push(it)
                var ch = it.children || []
                for (var i = 0; i < ch.length; ++i) walk(ch[i])
            }
            walk(root)
            if (tr._usable) out.push(tr)
            out.sort(function(a, b) {
                var ya = a.mapToItem(root, 0, 0).y
                var yb = b.mapToItem(root, 0, 0).y
                return ya !== yb ? ya - yb
                       : a.mapToItem(root, 0, 0).x
                         - b.mapToItem(root, 0, 0).x
            })
            return out
        }
        function _focusRow(row) {
            if (row && row !== tr) row.forceActiveFocus()
        }
        // Up/Down/Home/End roving focus (clamped, no wrap, mac
        // outline grammar); Right descends into an expanded
        // category, Left ascends from a child to its category.
        function _move(dir) {
            var rows = tr._rows(), i = rows.indexOf(tr)
            if (i < 0) return
            var t = dir === 0 ? rows[0]
                  : dir === 2 ? rows[rows.length - 1]
                  : rows[i + dir]
            tr._focusRow(t)
        }
        property string _typeBuffer: ""
        Timer { id: typeTimer; interval: 900
                onTriggered: tr._typeBuffer = "" }
        function _typeAhead(text) {
            tr._typeBuffer += text.toLowerCase()
            typeTimer.restart()
            var needle = tr._typeBuffer
            // Repeated same letter cycles through matches.
            var same = true
            for (var n = 1; n < needle.length; ++n)
                if (needle[n] !== needle[0]) same = false
            if (same && needle.length > 1) needle = needle[0]
            var rows = tr._rows(), start = rows.indexOf(tr)
            for (var k = 1; k <= rows.length; ++k) {
                var row = rows[(start + k) % rows.length]
                if (row.label.toLowerCase().indexOf(needle) === 0) {
                    tr._focusRow(row); return
                }
            }
        }
        property bool _keyHeld: false
        onActiveFocusChanged: {
            if (tr.activeFocus) {
                Theme.noteFocusArrival()
                if (tr.flick) {
                    var y = tr.mapToItem(tr.flick.contentItem, 0, 0).y
                    if (y < tr.flick.contentY)
                        tr.flick.contentY = Math.max(0, y - 4)
                    else if (y + tr.height
                             > tr.flick.contentY + tr.flick.height)
                        tr.flick.contentY = y + tr.height
                                            - tr.flick.height + 4
                }
            } else tr._keyHeld = false
        }
        Keys.onPressed: event => {
            Theme.noteKeyboard()
            if (!tr._usable) return
            if (event.key === Qt.Key_Up) tr._move(-1)
            else if (event.key === Qt.Key_Down) tr._move(1)
            else if (event.key === Qt.Key_Home) tr._move(0)
            else if (event.key === Qt.Key_End) tr._move(2)
            else if (event.key === Qt.Key_Left) {
                if (tr.isCategory && tr.isExpanded)
                    tr.chevronClicked()
                else if (!tr.isCategory) {
                    var rows = tr._rows()
                    for (var i = rows.indexOf(tr) - 1; i >= 0; --i)
                        if (rows[i].isCategory) {
                            tr._focusRow(rows[i]); break
                        }
                }
            } else if (event.key === Qt.Key_Right) {
                if (tr.isCategory && !tr.isExpanded)
                    tr.chevronClicked()
                else if (tr.isCategory) {
                    var rows2 = tr._rows()
                    var next = rows2[rows2.indexOf(tr) + 1]
                    if (next && !next.isCategory) tr._focusRow(next)
                }
            }
            // Space/Return/Enter arm on press, fire on release;
            // auto-repeat never re-fires (GlassButton grammar).
            else if (event.key === Qt.Key_Space
                     || event.key === Qt.Key_Return
                     || event.key === Qt.Key_Enter) {
                if (!event.isAutoRepeat) tr._keyHeld = true
            } else if (event.text.length === 1
                       && event.text.trim().length === 1
                       && !(event.modifiers
                            & (Qt.ControlModifier | Qt.MetaModifier
                               | Qt.AltModifier)))
                tr._typeAhead(event.text)
            else return
            event.accepted = true
        }
        Keys.onReleased: event => {
            if (event.key !== Qt.Key_Space
                    && event.key !== Qt.Key_Return
                    && event.key !== Qt.Key_Enter) return
            var fire = tr._keyHeld && !event.isAutoRepeat
                       && tr._usable
            tr._keyHeld = false
            if (fire) tr.clicked()
            event.accepted = true
        }
        border.width: tr.activeFocus && Theme.keyboardNavigation
                      ? Theme.focusRingWidth : 0
        border.color: Theme.focusRing
        // White on a light user accent (yellow/orange) is unreadable;
        // pick the foreground by accent luminance, as Calendar does.
        readonly property color selectedFg: Theme.accentInk
        readonly property bool _pressed: trArea.pressed
                                         && trArea.containsMouse
        color: !tr._live
             ? (tr.selected ? Theme.disabledFill : "transparent")
             : tr.selected
             ? (tr._pressed ? Qt.darker(Theme.accent, 1.25)
                : trArea.containsMouse ? Qt.darker(Theme.accent, 1.12)
                : Theme.accent)
             : tr._pressed ? Theme.sidebarSelection
             : (trArea.containsMouse ? Theme.hover : "transparent")
        Behavior on color { ColorAnimation { duration: Theme.sidebarFadeMs } }
        GlassIcon { visible: tr.isCategory
            anchors.left: parent.left; anchors.leftMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            name: "chevron-right"
            rotation: tr.expandProgress * 90
            width: 11; height: 11
            color: !tr._live ? Theme.disabledText
                 : tr.selected ? tr.selectedFg : Theme.muted
            Rectangle { anchors.centerIn: parent
                        width: 19; height: 19; radius: 9.5; z: -1
                        visible: chevronArea.containsMouse
                        color: tr.selected ? Qt.rgba(1, 1, 1, 0.22)
                                           : Theme.sidebarSelection }
            MouseArea { id: chevronArea
                        anchors.fill: parent; anchors.margins: -4
                        hoverEnabled: true; enabled: tr._usable
                        cursorShape: Qt.PointingHandCursor
                        onClicked: {
                            Theme.noteMouseFocus()
                            tr.forceActiveFocus()
                            tr.chevronClicked()
                        } } }
        Text { id: labelText
               textFormat: Text.PlainText
               anchors.left: parent.left
               anchors.leftMargin: tr.isCategory ? 24 : 38
               anchors.right: parent.right; anchors.rightMargin: 8
               elide: Text.ElideRight
               anchors.verticalCenter: parent.verticalCenter
               text: tr.label
               color: !tr._live ? Theme.disabledText
                    : tr.selected ? tr.selectedFg : Theme.text
               font.family: Theme.font; font.pixelSize: Theme.sidebarFontSize
               font.weight: tr.isCategory || tr.selected ? Font.DemiBold : Font.Medium }
        MouseArea { id: trArea; anchors.fill: parent; hoverEnabled: true
                    enabled: tr._usable
                    cursorShape: Qt.PointingHandCursor
                    z: -1
                    onClicked: {
                        Theme.noteMouseFocus()
                        tr.forceActiveFocus(); tr.clicked()
                    } }
        // Truncated labels name themselves on hover (mac help tag).
        GlassTooltip { text: tr.label
                       shown: trArea.containsMouse
                              && labelText.truncated && tr._usable }
        Accessible.role: Accessible.ListItem; Accessible.name: tr.label
        Accessible.focusable: tr._usable
        Accessible.description: tr.isCategory
            ? (tr.isExpanded ? qsTr("Expanded. Left arrow collapses.")
                             : qsTr("Collapsed. Right arrow expands."))
            : ""
        Accessible.selected: tr.selected
        // batch1132 F9: real expand/collapse AT action + state.
        Accessible.checkable: tr.isCategory
        Accessible.checked: tr.isCategory && tr.isExpanded
        Accessible.onToggleAction: if (tr._usable && tr.isCategory)
                                       tr.chevronClicked()
        Accessible.onPressAction: if (tr._usable) tr.clicked()
    }

    // Integrated tree sidebar; traffic lights live inside it.
    GlassSidebar { id: sidebar; visible: width > 1; clip: true
                 LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
                 LayoutMirroring.childrenInherit: true
                 scrollEdge: true
                 anchors.top: parent.top; anchors.bottom: parent.bottom
                 anchors.left: parent.left
                 width: win.details ? Theme.sidebarWidth : 0
                 opacity: win.details ? 1 : 0
                 Behavior on width { NumberAnimation {
                     duration: Theme.sidebarAnimMs
                     easing.type: Easing.OutCubic } }
                 Behavior on opacity { NumberAnimation {
                     duration: Theme.sidebarAnimMs } }
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.top: parent.top; anchors.topMargin: 14; z: 2
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        Flickable { id: treeFlick
                    anchors.fill: parent; anchors.topMargin: 36; clip: true
                    contentHeight: treeCol.y + treeCol.implicitHeight + 16
                    boundsBehavior: Flickable.StopAtBounds
                    activeFocusOnTab: win.details
                    // No Keys.onHome/End/PageUp/PageDownPressed in
                    // QtQuick: any one fails the whole component
                    // load. Generic dispatch (shell-degraded fix).
                    Keys.onPressed: event => {
                        if (event.key === Qt.Key_PageDown) { contentY = Math.min( Math.max(0, contentHeight - height), contentY + height * 0.9); event.accepted = true }
                        else if (event.key === Qt.Key_PageUp) { contentY = Math.max(0, contentY - height * 0.9); event.accepted = true }
                    }
            Column { id: treeCol
                     anchors.left: parent.left; anchors.right: parent.right
                     anchors.leftMargin: Theme.sidebarPad
                     anchors.rightMargin: Theme.sidebarPad
                     y: 8; spacing: 1
                Repeater { model: About.tree
                    delegate: Column { id: cat
                        required property var modelData
                        required property int index
                        width: parent ? parent.width : 232; spacing: 1
                        topPadding: cat.index > 0 ? 10 : 0
                        TreeRow { label: cat.modelData.name; isCategory: true
                            flick: treeFlick
                            expandProgress: disc.progress
                            isExpanded: win.expanded[cat.modelData.key] === true
                            selected: win.catIndex === cat.index
                                      && win.childName.length === 0
                            onClicked: win.select(cat.index, "")
                            onChevronClicked: win.toggleExpand(cat.modelData.key) }
                        GlassDisclosure { id: disc
                                 width: parent.width
                                 expanded: win.expanded[cat.modelData.key] === true
                                 contentHeight: childCol.implicitHeight
                                 onSettled: expanded =>
                                     win.revealDisclosure(cat, disc, expanded)
                            Column { id: childCol
                                 width: parent.width; spacing: 1
                            Repeater { model: cat.modelData.children
                                delegate: TreeRow { id: childRow
                                    required property var modelData
                                    flick: treeFlick
                                    tabbable: disc.interactive
                                    label: childRow.modelData.name
                                    selected: win.catIndex === cat.index
                                              && win.childName
                                                 === childRow.modelData.key
                                    onClicked: win.select(cat.index,
                                                          childRow.modelData.key) } } } } } } } }

    }

    GlassScrollBar { target: treeFlick
                     anchors.right: sidebar.right
                     anchors.top: sidebar.top; anchors.topMargin: 36
                     anchors.bottom: sidebar.bottom }
    // Right: device title, overview rows, breadcrumb.
    Item { id: content; visible: win.details
           LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
           LayoutMirroring.childrenInherit: true
           x: sidebar.x + sidebar.width + 8; y: 0
           width: parent.width - x; height: parent.height
        Text { id: statusText
               textFormat: Text.PlainText
               anchors.top: parent.top; anchors.topMargin: 21
               Accessible.role: Accessible.StaticText
               Accessible.name: statusText.text
               anchors.left: parent.left
               // Status label; the hero card carries device + byline.
               anchors.leftMargin: Theme.pageMargin
               anchors.right: parent.right
               anchors.rightMargin: actionGroup.width + 32
               visible: opacity > 0.01
               opacity: (win.copied || win.saveStatus.length > 0) ? 1 : 0
               Behavior on opacity { NumberAnimation {
                   duration: Theme.fadeMs } }
               text: win.saveStatus.length > 0 ? win.saveStatus
                                               : qsTr("Report copied")
               color: win.saveFailed && win.saveStatus.length > 0
                      ? win.dangerText : Theme.accentText
               elide: Text.ElideMiddle
               horizontalAlignment: Text.AlignRight
               font.family: Theme.font; font.pixelSize: Theme.callout
               font.weight: Font.DemiBold }
        GlassGroup { id: actionGroup
                     anchors.top: parent.top; anchors.topMargin: 10
                     anchors.right: parent.right; anchors.rightMargin: 16
            GlassIconButton { icon: "refresh"
                          label: win.refreshing ? qsTr("Refreshing")
                                                : qsTr("Refresh")
                          selected: win.refreshing
                          onClicked: win.doRefresh() }
            GlassIconButton { icon: win.copied ? "check" : "copy"
                          // The check + wash are visual only; the
                          // accessible name carries the outcome too.
                          label: win.copied ? qsTr("Report copied")
                                            : qsTr("Copy report")
                          selected: win.copied
                          onClicked: win.copyReport() }
            GlassIconButton { icon: "export"
                          label: qsTr("Save report to Documents")
                          onClicked: win.saveReport() } }
        Flickable { id: rowsFlick
                    anchors.top: parent.top; anchors.topMargin: 52
                    anchors.bottom: breadcrumb.top
                    anchors.left: parent.left; anchors.right: parent.right
                    clip: true; contentHeight: rowsCol.implicitHeight + 32
                    boundsBehavior: Flickable.StopAtBounds
                    activeFocusOnTab: win.details
                    // No Keys.onHome/End/PageUp/PageDownPressed in
                    // QtQuick: any one fails the whole component
                    // load. Generic dispatch (shell-degraded fix).
                    Keys.onPressed: event => {
                        if (event.key === Qt.Key_PageDown) { contentY = Math.min( Math.max(0, contentHeight - height), contentY + height * 0.9); event.accepted = true }
                        else if (event.key === Qt.Key_PageUp) { contentY = Math.max(0, contentY - height * 0.9); event.accepted = true }
                    }
                    Keys.onDownPressed: contentY = Math.min(
                        Math.max(0, contentHeight - height), contentY + 40)
                    Keys.onUpPressed: contentY = Math.max(0, contentY - 40)
            Column { id: rowsCol
                     NumberAnimation { id: rowsFade; target: rowsCol
                         property: "opacity"; to: 1
                         duration: Theme.fadeMs
                         easing.type: Easing.OutCubic }
                     anchors.left: parent.left; anchors.right: parent.right
                     anchors.leftMargin: Theme.pageMargin
                     anchors.rightMargin: Theme.pageMargin
                     y: 4; spacing: 4
                Rectangle { visible: win.catIndex === 0
                                     && win.childName.length === 0
                            width: parent.width; height: 108
                            radius: Theme.radiusPanel; color: Theme.grouped
                            border.color: Theme.hairline; border.width: 1
                    Row { anchors.centerIn: parent; spacing: 20
                        Rectangle { width: 64; height: 64; radius: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    gradient: Gradient {
                                        GradientStop { position: 0
                                            color: Theme.grouped }
                                        GradientStop { position: 1
                                            color: Theme.hover } }
                            VisionLogo { anchors.centerIn: parent
                                         width: 40; height: 40
                                         dark: Theme.dark } }
                        Column { anchors.verticalCenter: parent.verticalCenter
                                 spacing: 3
                            Text { text: About.deviceName; color: Theme.text
                                   textFormat: Text.PlainText
                                   width: Math.min(implicitWidth, 380)
                                   elide: Text.ElideRight
                                   font.family: Theme.font
                                   font.pixelSize: 24; font.weight: Font.Bold }
                            Text { text: qsTr("Vision OS by Open Horizon Lab")
                                   textFormat: Text.PlainText
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.fontSize }
                            Text { textFormat: Text.PlainText
                                   text: [About.chipSummary || qsTr("(unknown)"),
                                          About.memorySummary]
                                         .filter(function(x) { return !!x })
                                         .join("  ·  ")
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout
                                   elide: Text.ElideRight
                                   width: Math.min(implicitWidth, 380) } } } }
                Text { textFormat: Text.PlainText
                       text: (win.currentNode ? win.currentNode.name : "")
                             + (win.childName.length === 0
                                ? qsTr(" Overview") : "")
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: Theme.title2; font.weight: Font.DemiBold
                       bottomPadding: 8 }
                Repeater { model: win.currentNode ? win.currentNode.rows : []
                    delegate: Rectangle { id: kv
                        required property var modelData
                        required property int index
                        width: parent ? parent.width : 560
                        height: kvRow.implicitHeight + 4; radius: 6
                        color: (win.allRowsSelected
                                || win.selectedRow === kv.index)
                               ? Theme.selection : "transparent"
                        border.width: kv.activeFocus ? 1 : 0
                        border.color: Theme.focusRing
                        activeFocusOnTab: win.details
                        objectName: "localFocus"
                        Accessible.role: Accessible.ListItem
                        Accessible.name: kv.modelData.label + ": " + kv.modelData.value
                        Accessible.selected: win.allRowsSelected
                                             || win.selectedRow === kv.index
                        Accessible.focusable: true
                        Accessible.onPressAction: {
                            win.selectedRow = kv.index
                            win.allRowsSelected = false }
                        Keys.onSpacePressed: { win.selectedRow = kv.index
                                               win.allRowsSelected = false }
                        MouseArea { anchors.fill: parent
                            onClicked: { kv.forceActiveFocus()
                                         win.selectedRow = kv.index
                                         win.allRowsSelected = false } }
                      Row { id: kvRow; anchors.fill: parent
                            anchors.margins: 2; spacing: 12
                        Text { width: 168; horizontalAlignment: Text.AlignRight
                               textFormat: Text.PlainText
                               elide: Text.ElideMiddle
                               text: kv.modelData.label + ":"
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.callout }
                        Text { width: parent.width - 180
                               textFormat: Text.PlainText
                               text: kv.modelData.value
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.callout; wrapMode: Text.Wrap
                               lineHeight: Theme.lineHeightBody } } } }
                Text { visible: !win.currentNode
                       textFormat: Text.PlainText
                                || win.currentNode.rows.length === 0
                       width: parent.width; wrapMode: Text.Wrap
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.callout
                       text: qsTr("No information available for this section.") }
                Item { width: 1; height: 14 }
                // Usage bars stay on the Hardware overview only.
                Column { visible: win.catIndex === 0
                                  && win.childName.length === 0
                         width: parent.width; spacing: 12
                    Repeater { model: [
                            { label: qsTr("Memory"),
                              detail: About.memoryDetail,
                              fraction: About.memoryUsedFraction },
                            { label: qsTr("Storage"),
                              detail: About.storageDetail,
                              fraction: About.storageUsedFraction } ]
                        delegate: Column { id: usage
                            required property var modelData
                            width: parent ? parent.width : 560; spacing: Theme.space6
                            Row { id: usageHead; width: parent.width
                                Text { id: usageLabel
                                       textFormat: Text.PlainText
                                       text: usage.modelData.label
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.callout
                                       font.weight: Font.DemiBold }
                                Item { height: 1
                                       width: Math.max(0, usageHead.width
                                           - usageLabel.width
                                           - usageDetail.width - 12) }
                                Text { id: usageDetail
                                       textFormat: Text.PlainText
                                       width: Math.min(340, Math.max(120,
                                           usageHead.width
                                           - usageLabel.width - 24))
                                       elide: Text.ElideMiddle
                                       horizontalAlignment: Text.AlignRight
                                       text: usage.modelData.fraction >= 0
                                           ? usage.modelData.detail + " · "
                                             + qsTr("%1% used").arg(Math.round(
                                                 usage.modelData.fraction * 100))
                                           : usage.modelData.detail
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.callout } }
                            Rectangle { width: parent.width; height: 6; radius: 3
                                        visible: usage.modelData.fraction >= 0
                                        color: Theme.off
                                        Accessible.role: Accessible.ProgressBar
                                        Accessible.name: usage.modelData.label
                                        // No Accessible.value/minimumValue/
                                        // maximumValue in QtQuick (load-fatal,
                                        // Dec 26): percent rides in description.
                                        Accessible.description: usage.modelData.detail
                                            + " (" + Math.round(Math.max(0,
                                                Math.min(1, usage.modelData.fraction)) * 100)
                                            + "%)"
                                Rectangle { height: parent.height; radius: 3
                                    color: Theme.accent
                                    width: usage.modelData.fraction > 0
                                        ? parent.width
                                           * Math.min(1, usage.modelData.fraction)
                                        : 0
                                    Behavior on width { NumberAnimation {
                                        duration: Theme.springMs
                                        easing.type: Easing.OutCubic } } } } } } }
                } }
        GlassScrollBar { target: rowsFlick
                         anchors.right: parent.right
                         anchors.top: parent.top; anchors.topMargin: 52
                         anchors.bottom: breadcrumb.top }
        // Bottom breadcrumb: device > category (> child).
        Item { id: breadcrumb
               anchors.bottom: parent.bottom
               anchors.left: parent.left; anchors.right: parent.right
               height: 30
            Rectangle { anchors.top: parent.top; anchors.left: parent.left
                        anchors.right: parent.right; height: 1
                        color: Theme.separator }
            Row { anchors.left: parent.left
                  anchors.leftMargin: Theme.pageMargin
                  anchors.verticalCenter: parent.verticalCenter; spacing: 6
                GlassIcon { name: "display"; width: 15; height: 15
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.muted }
                Text { id: crumbDevice
                       textFormat: Text.PlainText
                       text: About.deviceName; color: Theme.muted
                       elide: Text.ElideRight
                       width: Math.min(implicitWidth, 120)
                       font.family: Theme.font; font.pixelSize: Theme.callout
                       anchors.verticalCenter: parent.verticalCenter
                       objectName: "localFocus"
                       activeFocusOnTab: win.details
                       font.underline: crumbDevice.activeFocus
                       Keys.onSpacePressed: win.setDetails(false)
                       Keys.onReturnPressed: win.setDetails(false)
                       Accessible.role: Accessible.Button
                       Accessible.name: qsTr("Back to About card")
                       Accessible.onPressAction: win.setDetails(false)
                    MouseArea { anchors.fill: parent; anchors.margins: -4
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: win.setDetails(false) } }
                GlassIcon { name: "chevron-right"; width: 11; height: 11
                       color: Theme.muted
                       anchors.verticalCenter: parent.verticalCenter }
                Text { id: crumbCategory
                       textFormat: Text.PlainText
                       width: Math.min(implicitWidth, 140)
                       elide: Text.ElideRight
                       text: win.category ? win.category.name : ""
                       color: win.childName.length === 0 ? Theme.text
                             : (crumbArea.containsMouse
                                || crumbCategory.activeFocus
                                ? Theme.text : Theme.muted)
                       Behavior on color { ColorAnimation {
                           duration: Theme.hoverMs } }
                       font.family: Theme.font; font.pixelSize: Theme.callout
                       font.underline: crumbCategory.activeFocus
                       anchors.verticalCenter: parent.verticalCenter
                       objectName: "localFocus"
                       activeFocusOnTab: win.childName.length > 0
                       Keys.onSpacePressed: win.select(win.catIndex, "")
                       Keys.onReturnPressed: win.select(win.catIndex, "")
                       Keys.onEnterPressed: win.select(win.catIndex, "")
                       Accessible.role: Accessible.Button
                       Accessible.name: win.childName.length > 0
                           ? qsTr("Back to %1 overview")
                                 .arg(crumbCategory.text)
                           : crumbCategory.text
                       Accessible.onPressAction:
                           if (win.childName.length > 0)
                               win.select(win.catIndex, "")
                    MouseArea { id: crumbArea; anchors.fill: parent
                                anchors.margins: -4; hoverEnabled: true
                                enabled: win.childName.length > 0
                                cursorShape: Qt.PointingHandCursor
                                onClicked: win.select(win.catIndex, "") } }
                GlassIcon { visible: win.childName.length > 0
                       name: "chevron-right"; width: 11; height: 11
                       color: Theme.muted
                       anchors.verticalCenter: parent.verticalCenter }
                Text { visible: win.childName.length > 0
                       textFormat: Text.PlainText
                       width: Math.min(implicitWidth, 170)
                       elide: Text.ElideRight
                       text: win.currentNode ? win.currentNode.name : ""
                       color: Theme.text
                       font.family: Theme.font; font.pixelSize: Theme.callout
                       anchors.verticalCenter: parent.verticalCenter } } } }

    // ---- About card (f-0205) ----
    Item { anchors.fill: parent; visible: !win.details
           LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
           LayoutMirroring.childrenInherit: true
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.top: parent.top; anchors.topMargin: 14; z: 2
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        Column { anchors.horizontalCenter: parent.horizontalCenter
                 anchors.top: parent.top; anchors.topMargin: 52
                 width: parent.width - 44; spacing: 0
            // Device art: screen + chin + stand, drawn (no copied asset)
            Item { width: 150; height: 112
                   anchors.horizontalCenter: parent.horizontalCenter
                Rectangle { width: 150; height: 94; radius: 7
                            color: Theme.grouped
                            border.color: Theme.hairline; border.width: 1
                    Rectangle { anchors.fill: parent; anchors.margins: 6
                                anchors.bottomMargin: 16; radius: 3
                                gradient: Gradient {
                                    GradientStop { position: 0; color: Qt.lighter(Theme.accent, 1.35) }
                                    GradientStop { position: 1; color: Qt.darker(Theme.accent, 1.25) } }
                        VisionLogo { anchors.centerIn: parent
                                     width: 44; height: 44
                                     dark: (0.2126 * Theme.accent.r + 0.7152 * Theme.accent.g + 0.0722 * Theme.accent.b) < 0.6 } } }
                Rectangle { width: 34; height: 10; y: 94
                            anchors.horizontalCenter: parent.horizontalCenter
                            color: Theme.off }
                Rectangle { width: 64; height: 5; y: 104; radius: 2
                            anchors.horizontalCenter: parent.horizontalCenter
                            color: Theme.off } }
            Item { width: 1; height: 18 }
            Text { width: parent.width; horizontalAlignment: Text.AlignHCenter
                   textFormat: Text.PlainText
                   elide: Text.ElideRight; text: About.deviceName
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: 21; font.weight: Font.Bold }
            Item { width: 1; height: 14 }
            Repeater { model: [
                    [qsTr("Processor"), About.chipSummary || qsTr("(unknown)")],
                    [qsTr("Graphics"), About.graphicsSummary],
                    [qsTr("Memory"), About.memorySummary] ]
                delegate: Row { required property var modelData
                    width: parent.width; spacing: 6; height: 21
                    Text { width: 96; horizontalAlignment: Text.AlignRight
                           textFormat: Text.PlainText
                           text: modelData[0]; color: Theme.muted
                           font.family: Theme.font; font.pixelSize: 12
                           font.weight: Font.DemiBold }
                    Text { width: parent.width - 102; elide: Text.ElideRight
                           textFormat: Text.PlainText
                           text: modelData[1]; color: Theme.text
                           font.family: Theme.font; font.pixelSize: 12 } } }
            Item { width: 1; height: 8 }
            Text { width: parent.width; horizontalAlignment: Text.AlignHCenter
                   textFormat: Text.PlainText
                   text: qsTr("Vision OS by Open Horizon Lab")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: 12 }
            Item { width: 1; height: 20 }
            GlassButton { anchors.horizontalCenter: parent.horizontalCenter
                          label: qsTr("More Info…")
                          onClicked: win.setDetails(true) }
            Item { width: 1; height: 16 }
            Text { width: parent.width; horizontalAlignment: Text.AlignHCenter
                   textFormat: Text.PlainText
                   wrapMode: Text.Wrap; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: 10
                   text: qsTr("openhorizonlab.org") }
            Item { width: 1; height: 10 }
            Text { id: cardStatus
                   textFormat: Text.PlainText
                   width: parent.width; horizontalAlignment: Text.AlignHCenter
                   wrapMode: Text.Wrap
                   visible: win.copied || win.saveStatus.length > 0
                   text: win.saveStatus.length > 0 ? win.saveStatus
                                                   : qsTr("Report copied")
                   color: win.saveFailed && win.saveStatus.length > 0
                          ? win.dangerText : Theme.accentText
                   Accessible.role: Accessible.StaticText
                   Accessible.name: cardStatus.text
                   font.family: Theme.font; font.pixelSize: 11 } } }
}
