import QtQuick
import QtQuick.Window
import GlassUI
import GlassDisks
// Disks — Disk Utility grammar from Pratik's reference, Glass naming.
// Real lsblk + /proc/mounts data only; nothing is ever formatted,
// partitioned or restored from here (no invented Erase/Partition
// verbs, batch987 F10).
GlassWindow {
    id: win
    // The body cutout follows the ANIMATED sidebar width frame by
    // frame: binding it to the bool snapped the content seam
    // 248->0 in one frame while the pane slid (jump, not mac).
    sidebarPaneWidth: win.sidebarAnim
    width: 1060; height: 720; visible: true; title: qsTr("Disks")
    minimumWidth: 860; minimumHeight: 580
    color: "transparent"
    toolbarHeight: 68
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }
    // Tabbing used to walk focus below the sidebar/detail fold
    // (eject buttons clipped, ring invisible): reveal the
    // focused item in its innermost scroller.
    onActiveFocusItemChanged: {
        var item = win.activeFocusItem
        if (!item) return
        for (var n = item.parent; n; n = n.parent) {
            if (n.contentY === undefined
                    || n.contentHeight === undefined
                    || n.contentItem === undefined) continue
            var pos = item.mapToItem(n.contentItem, 0, 0)
            if (n.contentHeight > n.height && item.height < n.height) {
                if (pos.y < n.contentY)
                    n.contentY = Math.max(0, pos.y - 8)
                else if (pos.y + item.height > n.contentY + n.height)
                    n.contentY = Math.min(n.contentHeight - n.height,
                        pos.y + item.height - n.height + 8)
            }
            if (n.contentWidth > n.width && item.width < n.width) {
                if (pos.x < n.contentX)
                    n.contentX = Math.max(0, pos.x - 8)
                else if (pos.x + item.width > n.contentX + n.width)
                    n.contentX = Math.min(n.contentWidth - n.width,
                        pos.x + item.width - n.width + 8)
            }
            return
        }
    }
    property string selectedKey: ""
    property bool sidebarVisible: true
    // Mac sidebar motion: ~320ms on the mac ease curve, retargets
    // mid-flight from the current width, never snaps. Reduce
    // Motion = instant (Theme contract).
    readonly property int sidebarFullWidth: Theme.sidebarWidth
    property real sidebarAnim: win.sidebarVisible
                               ? win.sidebarFullWidth : 0
    Behavior on sidebarAnim { NumberAnimation {
        duration: Theme.reduceMotion ? 0 : 320
        easing.type: Easing.BezierSpline
        easing.bezierCurve: [0.32, 0.72, 0, 1, 1, 1] } }
    property bool infoVisible: true
    property string selectionNote: "" // batch987 F8 announce
    property int lastSelectedIndex: -1
    property string lastSelectedName: ""
    property bool reconciling: false
    property string typeBuffer: ""
    Timer { id: typeTimer; interval: 800
            onTriggered: win.typeBuffer = "" }
    onSelectedKeyChanged: if (!win.reconciling) win.selectionNote = ""
    // batch987 F9 + batch482: usage bar and legend share the
    // Theme usage tokens (usageUsed/usageOther/usageFree), never
    // hardcoded greys or divergent muted/off substitutes.
    Connections { target: Disks
        function onChanged() { win.reconcileSelection() } }
    // batch987 F8: never silently retarget to root/first volume.
    function reconcileSelection() {
        var vols = Array.from(Disks.mounts)
        if (vols.length === 0) {
            if (win.selectedKey !== "") {
                win.reconciling = true; win.selectedKey = ""
                win.reconciling = false
            }
            return
        }
        for (var i = 0; i < vols.length; i++)
            if (win.keyOf(vols[i]) === win.selectedKey) {
                win.lastSelectedIndex = i
                win.lastSelectedName = vols[i].name
                return
            }
        win.reconciling = true
        if (win.selectedKey === "") {
            var first = win.selected() // initial root/first, explicit now
            win.selectedKey = win.keyOf(first)
            win.lastSelectedIndex = vols.indexOf(first)
            win.lastSelectedName = first.name
        } else {
            var at = Math.max(0, Math.min(vols.length - 1,
                                          win.lastSelectedIndex))
            var gone = win.lastSelectedName
            win.selectedKey = win.keyOf(vols[at])
            win.lastSelectedIndex = at
            win.lastSelectedName = vols[at].name
            win.selectionNote = qsTr("%1 is no longer listed — %2 selected.")
                .arg(gone).arg(vols[at].name)
            if (!win.activeFocusItem && win.sidebarVisible)
                sidebar.forceActiveFocus()
        }
        win.reconciling = false
    }
    function keyOf(v) { return v ? v.device + "|" + v.mountPoint : "" }
    function selected() {
        var vols = Array.from(Disks.mounts), root = null
        for (var i = 0; i < vols.length; i++) {
            if (win.keyOf(vols[i]) === win.selectedKey) return vols[i]
            if (vols[i].mountPoint === "/") root = vols[i]
        }
        return root !== null ? root : (vols.length > 0 ? vols[0] : null)
    }
    function siblingCount(v) {
        if (!v || !v.parentDevice) return 1
        var vols = Array.from(Disks.mounts), n = 0
        for (var i = 0; i < vols.length; i++)
            if (vols[i].parentDevice === v.parentDevice) n++
        return Math.max(1, n)
    }
    function sidebarRows() {
        // Internal > disk > Volumes > volume, each disk header
        // exactly once even if backend order interleaves parents
        // (the Dec 23 photo re-emitted volumes under "efivars").
        var rows = new Array(), vols = Array.from(Disks.mounts)
        var groups = ["Internal", "External"]
        for (var g = 0; g < groups.length; g++) {
            var inGroup = vols.filter(function(v) {
                return v.group === groups[g] })
            if (inGroup.length === 0) continue
            rows.push({ kind: "header", label: groups[g] })
            var parents = [], byParent = {}
            for (var i = 0; i < inGroup.length; i++) {
                var p = inGroup[i].parentDevice || ""
                if (!byParent[p]) { byParent[p] = []; parents.push(p) }
                byParent[p].push(inGroup[i])
            }
            for (var k = 0; k < parents.length; k++) {
                var kids = byParent[parents[k]]
                if (parents[k] !== "") {
                    var pn = kids[0].parentName || ""
                    rows.push({ kind: "disk",
                        label: (pn && pn.indexOf("/dev/") !== 0)
                               ? pn : (groups[g] === "External"
                               ? qsTr("External Disk")
                               : qsTr("Internal Disk")), sub: "" })
                    rows.push({ kind: "volumes", label: qsTr("Volumes") })
                }
                for (var j = 0; j < kids.length; j++)
                    rows.push({ kind: "volume", vol: kids[j],
                                indent: parents[k] !== "" })
            }
        }
        return rows
    }
    // Y of the selected volume row inside the sidebar list, for
    // the sliding selection pill (heights mirror the delegate).
    // batch987 F3: one shared row height for delegate and pill.
    function rowHeight(kind) { return Theme.sidebarRow }
    function selectedRowY() {
        var rows = win.sidebarRows(), y = 0, sel = win.selected()
        if (!sel) return -100
        for (var i = 0; i < rows.length; i++) {
            var h = win.rowHeight(rows[i].kind)
            if (rows[i].kind === "volume"
                    && win.keyOf(rows[i].vol) === win.keyOf(sel))
                return y + 1
            y += h
        }
        return -100
    }
    // Keyboard selection walks the volume rows only (headers/disks
    // are structure, not selectable). batch987 F5: clamp at the
    // ends like a mac sidebar (no wrap), Home/End/Page/type-select.
    function selectIndex(at) {
        var vols = Array.from(Disks.mounts)
        if (vols.length === 0) return
        at = Math.max(0, Math.min(vols.length - 1, at))
        win.selectedKey = win.keyOf(vols[at])
        var rows = win.sidebarRows()
        for (var r = 0; r < rows.length; r++)
            if (rows[r].kind === "volume"
                && win.keyOf(rows[r].vol) === win.selectedKey) {
                sidebar.positionViewAtIndex(r, ListView.Contain)
                break
            }
    }
    function currentIndex() {
        var vols = Array.from(Disks.mounts), cur = win.selected()
        for (var i = 0; i < vols.length; i++)
            if (cur && win.keyOf(vols[i]) === win.keyOf(cur)) return i
        return -1
    }
    function moveSelection(dir) {
        var at = win.currentIndex()
        win.selectIndex(at < 0 ? 0 : at + dir)
    }
    function typeSelect(text) {
        win.typeBuffer += text.toLowerCase()
        typeTimer.restart()
        var vols = Array.from(Disks.mounts), start = win.currentIndex()
        for (var n = 1; n <= vols.length; n++) {
            var v = vols[(start + n) % vols.length]
            if (v.name.toLowerCase().indexOf(win.typeBuffer) === 0) {
                win.selectIndex((start + n) % vols.length); return
            }
        }
        // No match for the whole buffer: retry with just this key.
        if (win.typeBuffer.length > 1) {
            win.typeBuffer = text.toLowerCase()
            win.typeSelect("")
        }
    }
    function openVolumeMenu(vol, x, y) {
        if (!vol) return
        win.selectedKey = win.keyOf(vol)
        volumeMenu.device = vol.device
        volumeMenu.mountPoint = vol.mountPoint
        // batch987 F4: only applicable verbs are listed (Pratik:
        // inapplicable options removed, not faded). Busy is the
        // only transient disable. No invented options.
        var items = []
        if (vol.mounted)
            items.push({ label: qsTr("Open in Files"), id: "reveal" })
        if (!vol.mounted)
            items.push({ label: qsTr("Mount"), id: "mount",
                         enabled: !Disks.busy })
        else if (vol.canUnmount)
            items.push({ label: qsTr("Unmount"), id: "unmount",
                         enabled: !Disks.busy })
        if (vol.removable && (!vol.mounted || vol.canUnmount))
            items.push({ label: qsTr("Eject"), id: "eject",
                         enabled: !Disks.busy })
        items.push({ label: qsTr("First Aid"), id: "smart",
                     enabled: !Disks.busy })
        items.push({ separator: true })
        if (vol.mounted && vol.mountPoint.length > 0)
            items.push({ label: qsTr("Copy Mount Point"), id: "copyMount" })
        items.push({ label: qsTr("Copy Device"), id: "copyDevice" })
        if (vol.uuid.length > 0)
            items.push({ label: qsTr("Copy Volume UUID"), id: "copyUuid" })
        items.push({ label: qsTr("Copy Volume Info"), id: "copyInfo" })
        volumeMenu.model = items
        volumeMenu.openAt(x, y)
    }

    component ToolAction: Item {
        id: ta
        property string icon: "info"
        property string label: ""
        property bool enabled: true
        property bool danger: false
        property bool selected: false
        property bool toggle: false // View/Info only
        property string accessibleName: ""
        property string why: ""
        signal clicked()
        width: 62; height: 56
        objectName: "localFocus"
        activeFocusOnTab: ta.enabled
        Keys.onSpacePressed: function(event) {
            if (!event.isAutoRepeat && ta.enabled) ta.clicked() }
        Keys.onReturnPressed: function(event) {
            if (!event.isAutoRepeat && ta.enabled) ta.clicked() }
        Keys.onEnterPressed: function(event) { // keypad
            if (!event.isAutoRepeat && ta.enabled) ta.clicked() }
        Rectangle { anchors.fill: parent; anchors.margins: 1
                    radius: Theme.radiusCard
                    color: "transparent"
                    visible: ta.activeFocus
                    border.width: 1; border.color: Theme.focusRing }
        // Disabled desaturates (Theme grammar), never blanket opacity.
        scale: taArea.pressed && ta.enabled && !Theme.reduceMotion
               ? Theme.pressScale : 1
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.pressMs
            easing.type: Easing.OutCubic } }
        Rectangle { // toolbar button soft shadow (video pills)
            anchors.horizontalCenter: parent.horizontalCenter; y: 4
            width: 32; height: 32; radius: 16
            color: Theme.toolbarShadow; opacity: 0.6 }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter; y: 2
            width: 32; height: 32; radius: 16
            color: !ta.enabled ? Theme.disabledCapsule
                 : taArea.pressed ? Theme.selection
                 : ta.selected ? Theme.selection
                 : (taArea.containsMouse ? Theme.capsuleHover
                                         : Theme.capsule)
            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
            border.color: Theme.hairline; border.width: 1
            GlassIcon { anchors.centerIn: parent; name: ta.icon
                        width: Theme.iconGlyph; height: Theme.iconGlyph
                        color: !ta.enabled ? Theme.disabledText
                             : ta.danger ? Theme.dangerText
                             : ta.selected ? Theme.accentText : Theme.text }
        }
        Text { anchors.horizontalCenter: parent.horizontalCenter; y: 38
               textFormat: Text.PlainText
               width: parent.width; elide: Text.ElideRight
               horizontalAlignment: Text.AlignHCenter
               text: ta.label
               color: ta.enabled ? Theme.muted : Theme.disabledText
               font.family: Theme.font
               font.pixelSize: Theme.subhead }
        // Hover stays live while disabled so the tooltip can
        // say WHY (the reason was AT-only); click stays gated.
        MouseArea { id: taArea; anchors.fill: parent; hoverEnabled: true
                    onClicked: if (ta.enabled) ta.clicked() }
        readonly property string _tipText: ta.enabled
            ? (ta.accessibleName.length > 0 ? ta.accessibleName : ta.label)
            : (ta.why.length > 0
               ? (ta.accessibleName.length > 0 ? ta.accessibleName
                                               : ta.label)
                 + " — " + ta.why : ta.label)
        readonly property bool _tipWanted: ta._tipText.length > 0
            && (taArea.containsMouse || ta.activeFocus)
        property bool _tipShown: false
        property real _tipX: 0
        function _placeTip() {
            var centred = (ta.width - taTip.width) / 2
            if (!win) { ta._tipX = centred; return }
            var origin = ta.mapToItem(null, 0, 0)
            var lo = 4 - origin.x
            var hi = win.width - taTip.width - 4 - origin.x
            ta._tipX = hi < lo ? lo
                       : Math.max(lo, Math.min(hi, centred))
        }
        on_TipShownChanged: if (ta._tipShown) ta._placeTip()
        on_TipWantedChanged: {
            if (ta._tipWanted) taTipTimer.restart()
            else { taTipTimer.stop(); ta._tipShown = false }
        }
        Timer { id: taTipTimer; interval: 150
                onTriggered: if (ta._tipWanted) ta._tipShown = true }
        Rectangle { id: taTip; z: 60; visible: opacity > 0.01
            opacity: ta._tipShown ? 1 : 0
            Behavior on opacity { NumberAnimation {
                duration: Theme.fadeMs } }
            x: ta._tipX; y: parent.height + 6
            width: Math.min(taTipText.implicitWidth + 20, 260)
            height: 24; radius: 12
            color: Theme.panelColor
            border.color: Theme.hairline; border.width: 1
            Text { id: taTipText; anchors.centerIn: parent
                   textFormat: Text.PlainText
                   width: Math.min(implicitWidth, 240)
                   elide: Text.ElideRight
                   text: taTip.opacity > 0.01 ? ta._tipText : ""
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.subhead } }
        Accessible.role: Accessible.Button
        Accessible.name: ta.accessibleName.length > 0
                         ? ta.accessibleName : ta.label
        Accessible.checkable: ta.toggle
        Accessible.checked: ta.selected
        Accessible.description: !ta.enabled ? ta.why : ""
        Accessible.onPressAction: if (ta.enabled) ta.clicked()
    }
    // Usage-bar legend (batch482, testing479 F1-F7). Static
    // text: the bar's ProgressBar name is the one AT surface,
    // so the legend and its children are AT-ignored instead of
    // 12 unnamed stops. Dot colour comes from the same Theme
    // usage token as its bar segment. Truncated text gets a
    // hover tooltip with the full label+value; clicks and
    // wheel still fall through (HoverHandler consumes neither,
    // wheel keeps scrolling the detail pane).
    component Legend: Item {
        id: lg
        // var, not color: an invalid/transparent value must be
        // detectable and fall back to muted instead of coercing
        // to invisible black/transparent (F6).
        property var dot: Theme.usageUsed
        property string label: ""
        property string value: ""
        function clean(t) {
            return String(t === null || t === undefined ? "" : t)
                .replace(/[\u0000-\u001f\u007f-\u009f\u200e\u200f\u202a-\u202e\u2066-\u2069\ufeff]/g, "")
        }
        readonly property string _label: clean(label)
        readonly property string _value: clean(value)
        readonly property bool _empty: _label.length === 0
                                       && _value.length === 0
        readonly property bool _single: (_label.length === 0)
                                        !== (_value.length === 0)
        readonly property bool _live: visible && opacity > 0.99
                                      && enabled && !_empty
        readonly property bool _showDot: width >= 40
        readonly property bool _rtl: LayoutMirroring.enabled
        readonly property color _dot: {
            if (!enabled) return Theme.disabledGlyph
            try {
                var c = Qt.color(dot)
                return c.a < 0.05 ? Theme.muted : c
            } catch (e) { return Theme.muted }
        }
        readonly property real _textW: Math.max(0, width
            - (_showDot ? 18 : 4))
        // 38: value line (y19 + 17) stays inside the box (F7);
        // both-empty collapses instead of a blank band (F4).
        height: _empty ? 0 : 38
        visible: !_empty
        LayoutMirroring.childrenInherit: true
        Accessible.ignored: true
        Rectangle { id: dotRect; width: 8; height: 8; radius: 4
                    visible: lg._showDot
                    x: lg._rtl ? lg.width - 8 : 0; y: 4
                    color: lg._dot
                    border.width: 1; border.color: Theme.hairline
                    Accessible.ignored: true }
        Text { id: labelText; elide: Text.ElideRight
               textFormat: Text.PlainText; maximumLineCount: 1
               visible: lg._label.length > 0
               x: lg._rtl ? Math.max(0, lg.width - (lg._showDot ? 14 : 0)
                                     - lg._textW)
                          : (lg._showDot ? 14 : 0)
               y: lg._single ? Math.round((lg.height - height) / 2) : 0
               width: lg._textW
               // AlignLeft always: LayoutMirroring flips it to
               // the trailing side under RTL (AlignRight would
               // double-mirror back to the left).
               horizontalAlignment: Text.AlignLeft
               text: lg._label
               color: lg.enabled ? Theme.text : Theme.disabledText
               font.family: Theme.font; font.pixelSize: Theme.callout
               font.weight: Font.DemiBold
               Accessible.ignored: true }
        Text { id: valueText; elide: Text.ElideRight
               textFormat: Text.PlainText; maximumLineCount: 1
               visible: lg._value.length > 0
               x: labelText.x; width: lg._textW
               y: lg._single ? Math.round((lg.height - height) / 2) : 19
               horizontalAlignment: labelText.horizontalAlignment
               text: lg._value
               color: lg.enabled ? Theme.muted : Theme.disabledGlyph
               font.family: Theme.font; font.pixelSize: Theme.callout
               Accessible.ignored: true }
        HoverHandler { id: hover; enabled: lg._live }
        GlassTooltip {
            text: (labelText.truncated || valueText.truncated)
                  ? (lg._value.length > 0
                     ? lg._label + "  " + lg._value : lg._label) : ""
            shown: hover.hovered && lg._live
        }
    }
    // DetailCell (batch467, testing464 F1-F8): backend strings are
    // plain text, never rich text; the full value is copyable
    // (double-click / Ctrl+C / right-click Copy, mac Get Info
    // grammar) and readable whole via tooltip + AT even when
    // elided; empty shows a muted dash; control/bidi characters
    // cannot spill across rows; narrow cells stack.
    component DetailCell: Item {
        id: cell
        property string label: ""
        property string value: ""
        property bool last: false
        property bool middle: false
        property bool mono: false
        // Pointer/focus gate while the details grid fades (F7):
        // call sites bind this to grid opacity, so mid-fade clicks
        // never land on content under an invisible grid.
        property bool interactive: true
        signal copyRequested(string value, string label)
        signal contextRequested(real x, real y, string value,
                                string label)
        function clean(s) {
            return String(s === undefined || s === null ? "" : s)
                .replace(/[\u0000-\u001f\u007f\u200e\u200f\u202a-\u202e\u2066-\u2069\ufeff]+/g, " ")
                .replace(/ {2,}/g, " ").trim()
        }
        readonly property string _label: clean(label)
        readonly property string _value: clean(value)
        readonly property bool _bothEmpty: _label === ""
                                           && _value === ""
        readonly property bool _stacked: width < 200
        visible: !_bothEmpty
        height: _bothEmpty ? 0 : (_stacked ? 52 : 34)
        opacity: enabled || !interactive
                 ? 1 : Theme.menuDisabledOpacity
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
        activeFocusOnTab: interactive && _value !== ""
        Accessible.role: Accessible.StaticText
        Accessible.name: _label + ": "
                         + (_value !== "" ? _value : "\u2014")
        Accessible.ignored: _bothEmpty
        onInteractiveChanged: if (!interactive && activeFocus)
                                  focus = false
        Keys.onPressed: function(event) {
            if ((event.modifiers & Qt.ControlModifier
                    || event.modifiers & Qt.MetaModifier)
                    && event.key === Qt.Key_C && _value !== "") {
                copyRequested(_value, _label)
                event.accepted = true
            }
        }
        Rectangle { anchors.fill: parent; radius: 6; color: "transparent"
                    border.width: 2; border.color: Theme.accent
                    visible: cell.activeFocus
                             && Theme.keyboardNavigation
                    Accessible.ignored: true }
        TextMetrics { id: labelMeasure
                      font: labelText.font
                      text: cell._label }
        Text { id: labelText
               x: 0; y: cell._stacked ? 4 : (cell.height - height) / 2
               width: cell._stacked ? cell.width
                      : Math.min(Math.ceil(labelMeasure.advanceWidth), cell.width * 0.42)
               elide: Text.ElideRight; clip: true; maximumLineCount: 1
               textFormat: Text.PlainText
               text: cell._label; color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.callout
               Accessible.ignored: true }
        Text { id: valueText
               x: cell._stacked ? 0
                  : labelText.width + 12
               y: cell._stacked ? 26 : (cell.height - height) / 2
               width: Math.max(0, cell.width - x)
               elide: cell.middle ? Text.ElideMiddle : Text.ElideRight
               clip: true; maximumLineCount: 1
               textFormat: Text.PlainText
               horizontalAlignment: cell._stacked ? Text.AlignLeft
                                                  : Text.AlignRight
               text: cell._value !== "" ? cell._value : "\u2014"
               color: cell._value !== "" ? Theme.text : Theme.muted
               font.family: cell.mono ? Theme.monoFont : Theme.font
               font.pixelSize: Theme.callout
               Accessible.ignored: true }
        Rectangle { visible: !cell.last
                    anchors.bottom: parent.bottom; anchors.left: parent.left
                    anchors.right: parent.right
                    height: 1; color: Theme.separator
                    Accessible.ignored: true }
        // Always enabled so clicks are swallowed, never fall
        // through to content under a fading grid (F7); handlers
        // ignore input while not interactive.
        MouseArea { id: area; anchors.fill: parent
                    acceptedButtons: Qt.AllButtons
                    hoverEnabled: cell.interactive
                    cursorShape: cell.interactive && cell._value !== ""
                                 ? Qt.IBeamCursor : Qt.ArrowCursor
                    Accessible.ignored: true
                    onClicked: function(mouse) {
                        if (!cell.interactive) return
                        if (cell._value !== "")
                            cell.forceActiveFocus()
                        if (mouse.button === Qt.RightButton
                                && cell._value !== "") {
                            var p = cell.mapToItem(null, mouse.x,
                                                   mouse.y)
                            cell.contextRequested(p.x, p.y,
                                                  cell._value,
                                                  cell._label)
                        }
                    }
                    onDoubleClicked: function(mouse) {
                        if (cell.interactive
                                && mouse.button === Qt.LeftButton
                                && cell._value !== "")
                            cell.copyRequested(cell._value, cell._label)
                    } }
        GlassTooltip { text: cell._value
                       above: cell.last
                       shown: cell.interactive && valueText.truncated
                              && (area.containsMouse
                                  || cell.activeFocus) }
    }

    // ---- Toolbar: View · title · Volume/First Aid/…/Info circles ----
    Item {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: win.toolbarHeight; z: 2
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 20
                        anchors.top: parent.top; anchors.topMargin: 18
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        GlassGroup { x: 78; y: 5; z: 60
            GlassSidebarToggle { sidebarOpen: win.sidebarVisible
                onToggled: win.sidebarVisible = !win.sidebarVisible } }
        // Title lives on the CONTENT side of the seam and rides
        // sidebarAnim, so it is never sliced by the sidebar edge
        // (Dec 23 photo: "Disks" clipped at the seam) and slides
        // with the pane instead of jumping when it toggles.
        // Min x clears the fixed toggle cluster (78..116).
        Text { x: Math.max(128, win.sidebarAnim + 20)
               textFormat: Text.PlainText
               anchors.top: parent.top; anchors.topMargin: 16
               width: Math.max(60, parent.width - x - 280)
               elide: Text.ElideRight
               text: qsTr("Disks"); color: Theme.text
               font.family: Theme.font; font.pixelSize: Theme.title3
               font.weight: Font.DemiBold }
        Row {
            anchors.right: parent.right; anchors.rightMargin: 54
            anchors.top: parent.top; anchors.topMargin: 6; spacing: 2
            ToolAction { icon: "plus"; label: qsTr("Mount")
                accessibleName: qsTr("Mount Volume")
                why: Disks.busy ? qsTr("Busy")
                     : win.selected() === null ? qsTr("No volume selected")
                     : qsTr("Already mounted")
                enabled: !Disks.busy && win.selected() !== null
                         && !win.selected().mounted
                onClicked: {
                    if (win.selected() && !win.selected().mounted)
                        Disks.mountVolume(win.selected().device, win.selected().mountPoint)
                } }
            ToolAction { icon: "first-aid"; label: qsTr("First Aid")
                why: Disks.busy ? qsTr("Busy") : qsTr("No volume selected")
                enabled: !Disks.busy && win.selected() !== null
                onClicked: Disks.checkSmart(win.selected().device, win.selected().mountPoint) }
            ToolAction { icon: "eject"; label: qsTr("Unmount")
                why: Disks.busy ? qsTr("Busy")
                     : win.selected() === null
                       ? qsTr("No volume selected")
                       : !win.selected().mounted ? qsTr("Not mounted")
                       : qsTr("System volume")
                enabled: !Disks.busy && win.selected() !== null
                         && win.selected().mounted
                         && win.selected().canUnmount
                onClicked: Disks.unmountVolume(win.selected().device, win.selected().mountPoint) }
            ToolAction { icon: "info"; label: qsTr("Info"); toggle: true
                selected: win.infoVisible
                onClicked: win.infoVisible = !win.infoVisible }
        }
        Rectangle { anchors.bottom: parent.bottom; anchors.left: parent.left
                    anchors.leftMargin: sidebarPane.width
                    anchors.right: parent.right; height: 1
                    color: Theme.separator }
    }

    Item { anchors.fill: parent
        // ---- Sidebar tree: Internal → disk → Volumes → volume ----
        // Full-height flush frosted sidebar (f-0232/f-1486): the
        // pane runs under the traffic lights/View and to the
        // window bottom -- not an inset card between toolbar and
        // footer (Dec 23 photo). Material = shared Theme token
        // via GlassSidebar; width = the animated value.
        GlassSidebar { id: sidebarPane
            visible: width > 1; clip: true; scrollEdge: true
            anchors.left: parent.left
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: win.sidebarAnim
            ListView { id: sidebar; width: win.sidebarFullWidth - 20
                       height: parent.height - win.toolbarHeight - 46
                       x: 10; y: win.toolbarHeight + 8; clip: true
                       // Mac list motion: rows glide on model
                       // change, selection pill slides (below).
                       add: Transition { NumberAnimation {
                           property: "opacity"; from: 0; to: 1
                           duration: Theme.reduceMotion ? 0 : 220 } }
                       displaced: Transition { NumberAnimation {
                           property: "y"
                           duration: Theme.reduceMotion ? 0 : 280
                           easing.type: Easing.BezierSpline
                           easing.bezierCurve: [0.32, 0.72, 0, 1, 1, 1] } }
                       model: win.sidebarRows()
                       objectName: "localFocus"
                       activeFocusOnTab: win.sidebarVisible
                       keyNavigationEnabled: false
                       Accessible.role: Accessible.List
                       Accessible.name: qsTr("Volumes")
                       Accessible.description:
                           qsTr("Arrow keys move the selection.")
                       Keys.onUpPressed: win.moveSelection(-1)
                       Keys.onDownPressed: win.moveSelection(1)
                       // batch987 F5: Return opens, Menu/Shift+F10
                       // opens the volume menu, from sidebar focus.
                       Keys.onReturnPressed: function(event) {
                           if (!event.isAutoRepeat && win.selected()
                                   && win.selected().mounted)
                               Disks.revealVolume(win.selected().device,
                                                  win.selected().mountPoint) }
                       Keys.onEnterPressed: function(event) {
                           if (!event.isAutoRepeat && win.selected()
                                   && win.selected().mounted)
                               Disks.revealVolume(win.selected().device,
                                                  win.selected().mountPoint) }
                       Keys.onPressed: function(event) {
                           if (event.key === Qt.Key_Menu
                                   || (event.key === Qt.Key_F10
                                       && (event.modifiers
                                           & Qt.ShiftModifier))) {
                               var pt = sidebar.mapToItem(null, 40, 40)
                               win.openVolumeMenu(win.selected(), pt.x, pt.y)
                               event.accepted = true
                           } else if (event.key === Qt.Key_Home) {
                               win.selectIndex(0); event.accepted = true
                           } else if (event.key === Qt.Key_End) {
                               win.selectIndex(Disks.mounts.length - 1)
                               event.accepted = true
                           } else if (event.key === Qt.Key_PageUp) {
                               win.moveSelection(-10); event.accepted = true
                           } else if (event.key === Qt.Key_PageDown) {
                               win.moveSelection(10); event.accepted = true
                           } else if (event.text.length === 1
                                      && !(event.modifiers
                                           & (Qt.ControlModifier
                                              | Qt.AltModifier
                                              | Qt.MetaModifier))
                                      && event.text.trim().length === 1) {
                               win.typeSelect(event.text)
                               event.accepted = true
                           } }
                // Sliding selection pill: one accent capsule that
                // springs between rows (mac sidebar), instead of
                // each row snapping its own fill on/off.
                Rectangle { parent: sidebar.contentItem; z: -1
                    width: sidebar.width
                    height: Theme.sidebarRow - 2
                    radius: Theme.sidebarRowRadius
                    color: Theme.accent
                    y: win.selectedRowY()
                    opacity: y >= 0 ? 1 : 0
                    Behavior on y { NumberAnimation {
                        duration: Theme.reduceMotion ? 0 : 300
                        easing.type: Easing.BezierSpline
                        easing.bezierCurve: [0.32, 0.72, 0, 1, 1, 1] } }
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.reduceMotion ? 0 : 160 } } }
                delegate: Item { id: srow; required property var modelData
                    width: sidebar.width
                    height: win.rowHeight(srow.modelData.kind)
                    Accessible.role: srow.modelData.kind === "volume"
                                     ? Accessible.NoRole
                                     : Accessible.StaticText
                    Accessible.name: srow.modelData.kind === "volume"
                                     ? "" : srow.modelData.label
                    Text { visible: srow.modelData.kind === "header"
                           textFormat: Text.PlainText
                           x: Theme.groupHeaderLeft
                           anchors.bottom: parent.bottom
                           anchors.bottomMargin: 5
                           width: parent.width - Theme.groupHeaderLeft - 8
                           elide: Text.ElideRight
                           text: srow.modelData.kind === "header"
                                 ? srow.modelData.label : ""
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           font.weight: Font.DemiBold }
                    Row { visible: srow.modelData.kind === "disk"
                          x: 14; anchors.verticalCenter: parent.verticalCenter
                          spacing: 8; width: parent.width - 20
                        GlassIcon { name: "disk"; width: Theme.sidebarGlyph; height: Theme.sidebarGlyph
                                    color: Theme.muted
                                    anchors.verticalCenter: parent.verticalCenter }
                        Text { width: parent.width - 24; elide: Text.ElideRight
                               textFormat: Text.PlainText
                               text: srow.modelData.kind === "disk"
                                     ? srow.modelData.label : ""
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               font.weight: Font.DemiBold
                               anchors.verticalCenter: parent.verticalCenter } }
                    Row { visible: srow.modelData.kind === "volumes"
                          x: 28; anchors.verticalCenter: parent.verticalCenter
                          spacing: 8; width: parent.width - 34
                        GlassIcon { name: "collections"
                                    width: Theme.sidebarGlyph
                                    height: Theme.sidebarGlyph
                                    color: Theme.muted
                                    anchors.verticalCenter: parent.verticalCenter }
                        Text { textFormat: Text.PlainText
                               text: srow.modelData.kind === "volumes"
                                     ? srow.modelData.label : ""
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               anchors.verticalCenter: parent.verticalCenter } }
                    Rectangle { visible: srow.modelData.kind === "volume"
                        anchors.fill: parent; anchors.topMargin: 1
                        anchors.bottomMargin: 1
                        radius: Theme.sidebarRowRadius
                        // Focused selection is accent + accent ink
                        // (video 13:21 / 20:10 grammar).
                        // Selected fill is the sliding pill above;
                        // this rect carries hover/press only, faded
                        // mac-smooth (not a 1-frame snap).
                        color: sideArea.pressed
                               ? Theme.sidebarSelection
                               : (sideArea.containsMouse ? Theme.hover
                                                         : "transparent")
                        Behavior on color { ColorAnimation {
                            duration: Theme.reduceMotion ? 0 : 160 } }
                        Row { x: srow.modelData.kind === "volume"
                                 && srow.modelData.indent ? 42 : 14
                              anchors.verticalCenter: parent.verticalCenter
                              spacing: 8; width: parent.width - x - 8
                            GlassIcon { name: "disk"; width: Theme.sidebarGlyph; height: Theme.sidebarGlyph
                                anchors.verticalCenter: parent.verticalCenter
                                color: srow.modelData.kind === "volume"
                                       && win.selected() !== null
                                       && win.keyOf(srow.modelData.vol)
                                          === win.keyOf(win.selected())
                                       ? Theme.accentInk : Theme.muted }
                            Text { elide: Text.ElideRight
                                   textFormat: Text.PlainText
                                   width: parent.width - 24
                                          - (ejectBtn.visible ? 28 : 0)
                                          - (roleText.visible
                                             ? roleText.implicitWidth + 6 : 0)
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: srow.modelData.kind === "volume"
                                         ? srow.modelData.vol.name : ""
                                   color: srow.modelData.kind === "volume"
                                          && win.selected() !== null
                                          && win.keyOf(srow.modelData.vol)
                                             === win.keyOf(win.selected())
                                          ? Theme.accentInk : Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.fontSize
                                   font.weight: srow.modelData.kind
                                                === "volume"
                                       && win.selected() !== null
                                       && win.keyOf(srow.modelData.vol)
                                          === win.keyOf(win.selected())
                                       ? Font.DemiBold : Font.Normal }
                            Text { id: roleText
                                   textFormat: Text.PlainText
                                   visible: srow.modelData.kind === "volume"
                                            && !!srow.modelData.vol.role
                                   anchors.verticalCenter: parent.verticalCenter
                                   width: Math.min(implicitWidth, 90)
                                   elide: Text.ElideRight
                                   text: visible ? srow.modelData.vol.role : ""
                                   color: win.selected() !== null
                                          && win.keyOf(srow.modelData.vol)
                                             === win.keyOf(win.selected())
                                          ? Theme.accentInk : Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead } }
                        GlassIcon { id: ejectBtn; z: 1 // above sideArea
                            // Opacity, not visible: a hover-only
                            // visible:false button can never take
                            // keyboard focus. Eligible rows reserve
                            // the slot (name width above), so the
                            // label no longer shifts on hover.
                            visible: srow.modelData.kind === "volume"
                                     && srow.modelData.vol.removable
                                     && srow.modelData.vol.mounted
                                     && srow.modelData.vol.canUnmount
                            opacity: sideArea.containsMouse
                                     || ejectArea.containsMouse
                                     || ejectBtn.activeFocus ? 1 : 0
                            Behavior on opacity { NumberAnimation {
                                duration: Theme.fadeMs } }
                            objectName: "localFocus"
                            activeFocusOnTab: visible && win.sidebarVisible && !Disks.busy
                            function _eject(event) {
                                if (event.isAutoRepeat || !win.sidebarVisible
                                        || Disks.busy) return
                                Disks.ejectVolume(srow.modelData.vol.device,
                                                  srow.modelData.vol.mountPoint) }
                            Keys.onSpacePressed: function(event) { ejectBtn._eject(event) }
                            Keys.onReturnPressed: function(event) { ejectBtn._eject(event) }
                            Keys.onEnterPressed: function(event) { ejectBtn._eject(event) }
                            anchors.right: parent.right
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            name: "eject"; width: 14; height: 14
                            color: win.selected() !== null
                                   && win.keyOf(srow.modelData.vol)
                                      === win.keyOf(win.selected())
                                   ? Theme.accentInk
                                   : (ejectArea.containsMouse
                                      || ejectBtn.activeFocus
                                      ? Theme.text : Theme.muted)
                            Rectangle { anchors.fill: parent
                                        anchors.margins: -3; radius: 7
                                        color: "transparent"
                                        visible: ejectBtn.activeFocus
                                        border.width: 1
                                        border.color: Theme.focusRing }
                            MouseArea { id: ejectArea
                                        anchors.fill: parent
                                        anchors.margins: -7
                                        hoverEnabled: true
                                        enabled: ejectBtn.opacity > 0.01 && win.sidebarVisible && !Disks.busy
                                        onClicked:
                                            Disks.ejectVolume(
                                                srow.modelData.vol.device,
                                                srow.modelData.vol.mountPoint) }
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("Eject %1").arg(
                                srow.modelData.kind === "volume"
                                ? srow.modelData.vol.name : "")
                            Accessible.onPressAction:
                                if (srow.modelData.kind === "volume"
                                        && win.sidebarVisible && !Disks.busy)
                                    Disks.ejectVolume(
                                        srow.modelData.vol.device,
                                                srow.modelData.vol.mountPoint) }
                        MouseArea { id: sideArea; anchors.fill: parent
                                    hoverEnabled: true
                                    enabled: srow.modelData.kind === "volume"
                                    acceptedButtons: Qt.LeftButton
                                                     | Qt.RightButton
                                    onDoubleClicked: function(mouse) {
                                        if (mouse.button === Qt.LeftButton
                                                && srow.modelData.vol.mounted)
                                            Disks.revealVolume(
                                                srow.modelData.vol.device,
                                                srow.modelData.vol.mountPoint) }
                                    onClicked: function(mouse) {
                                        if (mouse.button === Qt.RightButton) {
                                            var pt = sideArea.mapToItem(
                                                null, mouse.x, mouse.y)
                                            win.openVolumeMenu(
                                                srow.modelData.vol,
                                                pt.x, pt.y)
                                        } else win.selectedKey
                                            = win.keyOf(srow.modelData.vol)
                                    } }
                        Accessible.role: srow.modelData.kind === "volume"
                                         ? Accessible.ListItem
                                         : Accessible.NoRole
                        Accessible.name: srow.modelData.kind === "volume"
                            ? srow.modelData.vol.name + ", "
                              + (srow.modelData.vol.mounted
                                 ? srow.modelData.vol.mountPoint
                                 : qsTr("not mounted"))
                            : ""
                        Accessible.selected: srow.modelData.kind === "volume"
                            && win.selected() !== null
                            && win.keyOf(srow.modelData.vol)
                               === win.keyOf(win.selected())
                        Accessible.onPressAction:
                            if (srow.modelData.kind === "volume")
                                win.selectedKey
                                    = win.keyOf(srow.modelData.vol) } } }
        }

        GlassScrollBar { target: sidebar; mode: "always"
                         visible: win.sidebarVisible
                         anchors.right: sidebarPane.right
                         anchors.top: sidebarPane.top
                         anchors.topMargin: win.toolbarHeight + 8
                         anchors.bottom: sidebarPane.bottom
                         anchors.bottomMargin: 38; z: 4 }
        GlassScrollBar { target: detailFlick; mode: "always"
                         anchors.right: detailFlick.right
                         anchors.top: detailFlick.top
                         anchors.bottom: detailFlick.bottom; z: 4 }
        Rectangle { anchors.fill: sidebarPane
                    anchors.leftMargin: 8; anchors.rightMargin: 8
                    anchors.topMargin: win.toolbarHeight + 6
                    anchors.bottomMargin: 44
                    radius: Theme.sidebarRowRadius; color: "transparent"
                    border.width: 1; border.color: Theme.focusRing
                    visible: sidebar.activeFocus && win.sidebarVisible
                    z: 3 }
        // ---- Detail ----
        Flickable { id: detailFlick
                    // Rides the animated seam; 20px right margin
                    // always, so capacity bar/detail grid can
                    // never clip at the window edge.
                    x: win.sidebarAnim + 20
                    width: Math.max(320, parent.width - x - 20)
                    anchors.top: parent.top; anchors.topMargin: win.toolbarHeight
                    anchors.bottom: parent.bottom; anchors.bottomMargin: 38
                    clip: true; contentHeight: detailCol.implicitHeight + 48
                    objectName: "localFocus"
                    activeFocusOnTab: contentHeight > height
                    Accessible.role: Accessible.Grouping
                    Accessible.name: qsTr("Volume details")
                    Accessible.description:
                        qsTr("Arrow keys scroll the details.")
                    function scrollBy(dy) {
                        detailFlick.contentY = Math.max(0, Math.min(
                            detailFlick.contentHeight - detailFlick.height,
                            detailFlick.contentY + dy)) }
                    Keys.onUpPressed: detailFlick.scrollBy(-48)
                    Keys.onDownPressed: detailFlick.scrollBy(48)
                    Keys.onPressed: function(event) {
                        if (event.key === Qt.Key_PageUp) {
                            detailFlick.scrollBy(-detailFlick.height)
                            event.accepted = true }
                        else if (event.key === Qt.Key_PageDown) {
                            detailFlick.scrollBy(detailFlick.height)
                            event.accepted = true }
                        else if (event.key === Qt.Key_Home) {
                            detailFlick.contentY = 0
                            event.accepted = true }
                        else if (event.key === Qt.Key_End) {
                            detailFlick.scrollBy(1000000)
                            event.accepted = true } }
            Column { id: detailCol; y: 22; width: parent.width; spacing: 20
                // Gentle crossfade when the selection changes.
                ParallelAnimation { id: detailFade
                    NumberAnimation { target: detailCol
                        property: "opacity"; to: 1
                        duration: Theme.reduceMotion ? 0 : 240
                        easing.type: Easing.OutCubic }
                    NumberAnimation { target: detailCol
                        property: "scale"; to: 1
                        duration: Theme.reduceMotion ? 0 : 320
                        easing.type: Easing.BezierSpline
                        easing.bezierCurve: [0.32, 0.72, 0, 1, 1, 1] } }
                Connections { target: win
                    function onSelectedKeyChanged() {
                        detailFlick.contentY = 0
                        if (!Theme.reduceMotion) {
                            detailCol.opacity = 0.35
                            detailCol.scale = 0.995
                            detailCol.transformOrigin = Item.Top
                            detailFade.restart()
                        } } }
                Text { visible: Disks.error.length > 0
                       Accessible.role: Accessible.StaticText
                       Accessible.name: text
                       // No Accessible.liveRegion in QtQuick (load-fatal,

                       // Dec 26): announce text changes instead.

                       onTextChanged: if (text) Accessible.announce(text)
                       textFormat: Text.PlainText
                       width: parent.width; wrapMode: Text.Wrap
                       color: Theme.dangerText; font.family: Theme.font
                       font.pixelSize: Theme.fontSize; text: Disks.error }
                Item { width: 1; height: 72; visible: win.selected() === null }
                EmptyState { visible: win.selected() === null
                             anchors.horizontalCenter: parent.horizontalCenter
                             icon: "disk"; title: qsTr("No volumes")
                             detail: qsTr("No storage volumes were found on this machine.") }
                Column { visible: win.selected() !== null
                         width: parent.width; spacing: 20
                    // Header: drive icon, bold name, subtitle, capacity box
                    Item { width: parent.width; height: 76
                        Rectangle { id: driveIcon; width: 58; height: 58
                                    radius: Theme.radiusMedia
                                    color: Theme.grouped
                                    border.color: Theme.hairline
                                    border.width: 1
                            GlassIcon { anchors.centerIn: parent
                                        name: "disk"; width: 34
                                        height: 34; color: Theme.text } }
                        Column { anchors.left: driveIcon.right
                                 anchors.leftMargin: 16
                                 anchors.right: capBox.left
                                 anchors.rightMargin: 16
                                 anchors.verticalCenter: parent.verticalCenter
                                 spacing: 3
                            Text { width: parent.width; elide: Text.ElideRight
                                   textFormat: Text.PlainText
                                   text: win.selected() ? win.selected().name : ""
                                   color: Theme.text; font.family: Theme.font
                                   font.pixelSize: Theme.title1; font.weight: Font.Bold }
                            Text { width: parent.width; elide: Text.ElideRight
                                   textFormat: Text.PlainText
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout
                                   text: win.selected()
                                       ? win.selected().fsType.toUpperCase()
                                         + (win.selected().role
                                            ? " " + win.selected().role : "")
                                         + qsTr(" volume")
                                         + (win.selected().model
                                            ? " · " + win.selected().model : "")
                                         + (win.selected().readOnly
                                            ? qsTr(" · read-only") : "")
                                       : "" }
                            Text { width: parent.width; elide: Text.ElideMiddle
                                   textFormat: Text.PlainText
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.subhead
                                   text: win.selected()
                                       ? (win.selected().mounted
                                          ? qsTr("Mounted at %1").arg(
                                                win.selected().mountPoint === "/"
                                                ? qsTr("System") : win.selected().mountPoint)
                                          : qsTr("Not mounted")) : "" } }
                        Column { id: capBox; anchors.right: parent.right
                                 anchors.verticalCenter: parent.verticalCenter
                                 spacing: 4
                            Rectangle { width: 118; height: 38
                                        radius: Theme.radiusRow
                                        color: Theme.grouped
                                        border.color: Theme.hairline
                                        border.width: 1
                                Text { anchors.centerIn: parent
                                       textFormat: Text.PlainText
                                       width: parent.width - 12
                                       elide: Text.ElideRight
                                       horizontalAlignment: Text.AlignHCenter
                                       text: win.selected()
                                             ? win.selected().totalText : ""
                                       color: Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.title3
                                       font.weight: Font.DemiBold } }
                            Text { width: 118; horizontalAlignment: Text.AlignHCenter
                                   textFormat: Text.PlainText
                                   elide: Text.ElideRight
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.caption
                                   font.letterSpacing: 0.8
                                   text: win.siblingCount(win.selected()) === 1
                                         ? qsTr("1 VOLUME")
                                         : qsTr("%1 VOLUMES")
                                               .arg(win.siblingCount(win.selected())) } } }
                    // Usage bar + legend
                    Column { width: parent.width; spacing: 10
                        Rectangle { width: parent.width; height: 22
                                    radius: height / 2
                                    color: Theme.usageFree; clip: true
                                    border.color: Theme.hairline; border.width: 1
                                    Accessible.role: Accessible.ProgressBar
                                    Accessible.name: win.selected()
                                        ? qsTr("Used %1, reserved %2, free %3")
                                              .arg(win.selected().usedText)
                                              .arg(win.selected().otherText)
                                              .arg(win.selected().availText)
                                        : qsTr("Volume usage")
                            Rectangle { height: parent.height; color: Theme.usageUsed
                                radius: height / 2
                                width: win.selected()
                                       && win.selected().usedFraction > 0
                                       ? Math.max(3, parent.width
                                           * Math.min(1, win.selected().usedFraction))
                                       : 0
                                Behavior on width { NumberAnimation {
                                    duration: Theme.reduceMotion ? 0 : 380
                                    easing.type: Easing.BezierSpline
                                    easing.bezierCurve: [0.32, 0.72, 0, 1, 1, 1] } } }
                            Rectangle { height: parent.height
                                color: Theme.usageOther
                                x: parent.width * (win.selected()
                                   ? Math.min(1, win.selected().usedFraction) : 0)
                                width: win.selected()
                                       && win.selected().otherFraction > 0
                                       ? Math.max(0, Math.min(parent.width - x,
                                           Math.max(3, parent.width
                                           * Math.min(1, win.selected().otherFraction))))
                                       : 0
                                Behavior on x { NumberAnimation {
                                    duration: Theme.reduceMotion ? 0 : 380
                                    easing.type: Easing.BezierSpline
                                    easing.bezierCurve: [0.32, 0.72, 0, 1, 1, 1] } }
                                Behavior on width { NumberAnimation {
                                    duration: Theme.reduceMotion ? 0 : 380
                                    easing.type: Easing.BezierSpline
                                    easing.bezierCurve: [0.32, 0.72, 0, 1, 1, 1] } } } }
                        // Flow, not Row: under ~160px per legend
                        // the three stack vertically instead of
                        // truncating in equal thirds (F5). RTL
                        // mirrors the order (F6).
                        Flow { width: parent.width
                            LayoutMirroring.childrenInherit: true
                            Legend { width: parent.width < 480
                                            ? parent.width
                                            : parent.width / 3
                                     dot: Theme.usageUsed
                                     label: qsTr("Used")
                                     value: win.selected()
                                            ? win.selected().usedText : "" }
                            Legend { width: parent.width < 480
                                            ? parent.width
                                            : parent.width / 3
                                     dot: Theme.usageOther
                                     label: qsTr("Reserved")
                                     value: win.selected()
                                            ? win.selected().otherText : "" }
                            Legend { width: parent.width < 480
                                            ? parent.width
                                            : parent.width / 3
                                     dot: Theme.usageFree; label: qsTr("Free")
                                     value: win.selected()
                                            ? win.selected().availText : "" } }
                        Text { textFormat: Text.PlainText
                               visible: win.selected() !== null
                                        && !win.selected().mounted
                               width: parent.width; wrapMode: Text.Wrap
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.callout
                               text: qsTr("Not mounted — mount it to see used and free space.") } }
                    // Details grid
                    Column { id: detailsGrid
                             visible: height > 1; clip: true
                             opacity: win.infoVisible ? 1 : 0
                             height: win.infoVisible ? implicitHeight : 0
                             Behavior on height { NumberAnimation {
                                 duration: Theme.reduceMotion ? 0 : 320
                                 easing.type: Easing.BezierSpline
                                 easing.bezierCurve: [0.32, 0.72, 0, 1, 1, 1] } }
                             Behavior on opacity { NumberAnimation {
                                 duration: Theme.fadeMs } }
                             width: parent.width; spacing: 0
                        Row { width: parent.width; spacing: 24
                            DetailCell { width: (parent.width - 24) / 2
                                interactive: detailsGrid.opacity > 0.99
                                onCopyRequested: (v, l) => win.detailCopy(v, l)
                                onContextRequested: (x, y, v, l) => win.detailContext(x, y, v, l)
                                middle: true; mono: true
                                label: qsTr("Mount Point")
                                value: win.selected()
                                    ? (win.selected().mounted
                                       ? win.selected().mountPoint
                                         + (win.selected().readOnly
                                            ? qsTr(" (Read-Only)") : "")
                                       : qsTr("Not mounted")) : "" }
                            DetailCell { width: (parent.width - 24) / 2
                                interactive: detailsGrid.opacity > 0.99
                                onCopyRequested: (v, l) => win.detailCopy(v, l)
                                onContextRequested: (x, y, v, l) => win.detailContext(x, y, v, l)
                                label: qsTr("Type")
                                value: win.selected()
                                    ? win.selected().fsType.toUpperCase()
                                      + (win.selected().role
                                         ? " " + win.selected().role : "")
                                    : "" } }
                        Row { width: parent.width; spacing: 24
                            DetailCell { width: (parent.width - 24) / 2
                                interactive: detailsGrid.opacity > 0.99
                                onCopyRequested: (v, l) => win.detailCopy(v, l)
                                onContextRequested: (x, y, v, l) => win.detailContext(x, y, v, l)
                                label: qsTr("Capacity")
                                value: win.selected() ? win.selected().totalText : "" }
                            DetailCell { width: (parent.width - 24) / 2
                                interactive: detailsGrid.opacity > 0.99
                                onCopyRequested: (v, l) => win.detailCopy(v, l)
                                onContextRequested: (x, y, v, l) => win.detailContext(x, y, v, l)
                                label: qsTr("Model")
                                value: win.selected()
                                    ? (win.selected().model
                                       || qsTr("Not reported")) : "" } }
                        Row { width: parent.width; spacing: 24
                            DetailCell { width: (parent.width - 24) / 2
                                interactive: detailsGrid.opacity > 0.99
                                onCopyRequested: (v, l) => win.detailCopy(v, l)
                                onContextRequested: (x, y, v, l) => win.detailContext(x, y, v, l)
                                label: qsTr("Available")
                                value: win.selected() ? win.selected().availText : "" }
                            DetailCell { width: (parent.width - 24) / 2
                                interactive: detailsGrid.opacity > 0.99
                                onCopyRequested: (v, l) => win.detailCopy(v, l)
                                onContextRequested: (x, y, v, l) => win.detailContext(x, y, v, l)
                                label: qsTr("Connection")
                                value: win.selected()
                                    ? (win.selected().transport
                                       ? win.selected().transport.toUpperCase()
                                       : (win.selected().removable
                                          ? qsTr("External")
                                          : qsTr("Internal"))) : "" } }
                        Row { width: parent.width; spacing: 24
                            DetailCell { width: (parent.width - 24) / 2
                                interactive: detailsGrid.opacity > 0.99
                                onCopyRequested: (v, l) => win.detailCopy(v, l)
                                onContextRequested: (x, y, v, l) => win.detailContext(x, y, v, l)
                                last: !(win.selected() !== null
                                        && (win.selected().uuid.length > 0
                                            || Disks.smartDevice === win.selected().device))
                                label: qsTr("Used")
                                value: win.selected() ? win.selected().usedText : "" }
                            DetailCell { width: (parent.width - 24) / 2
                                interactive: detailsGrid.opacity > 0.99
                                onCopyRequested: (v, l) => win.detailCopy(v, l)
                                onContextRequested: (x, y, v, l) => win.detailContext(x, y, v, l)
                                middle: true; mono: true
                                last: !(win.selected() !== null
                                        && (win.selected().uuid.length > 0
                                            || Disks.smartDevice === win.selected().device))
                                label: qsTr("Device")
                                value: win.selected() ? win.selected().device : "" } }
                        Row { width: parent.width; spacing: 24
                            // batch987 F1: Health shows whenever a
                            // check was run, even with no UUID.
                            visible: win.selected() !== null
                                     && (win.selected().uuid.length > 0
                                         || Disks.smartDevice === win.selected().device)
                            DetailCell { width: (parent.width - 24) / 2
                                interactive: detailsGrid.opacity > 0.99
                                onCopyRequested: (v, l) => win.detailCopy(v, l)
                                onContextRequested: (x, y, v, l) => win.detailContext(x, y, v, l)
                                middle: true; last: true; mono: true
                                label: qsTr("Volume UUID")
                                value: win.selected() ? win.selected().uuid : "" }
                            DetailCell { width: (parent.width - 24) / 2
                                interactive: detailsGrid.opacity > 0.99
                                onCopyRequested: (v, l) => win.detailCopy(v, l)
                                onContextRequested: (x, y, v, l) => win.detailContext(x, y, v, l)
                                last: true
                                label: qsTr("Health")
                                value: win.selected() !== null
                                       && Disks.smartDevice
                                          === win.selected().device
                                       ? Disks.smartStatus
                                       : qsTr("Not checked — First Aid") } } }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           textFormat: Text.PlainText
                           visible: win.selected() !== null
                                    && win.selected().mounted
                                    && !win.selected().canUnmount
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout
                           text: win.selected() ? win.selected().unmountReason : "" }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           textFormat: Text.PlainText
                           visible: win.selected() !== null
                                    && !!win.selected().subvolumes
                                    && win.selected().subvolumes.length > 1
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout; lineHeight: 1.35
                           text: visible
                               ? qsTr("Subvolumes: %1").arg(
                                     win.selected().subvolumes.join(", "))
                               : "" }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           textFormat: Text.PlainText
                           visible: Disks.smartDevice.length > 0
                                    && win.selected() !== null
                                    && Disks.smartDevice === win.selected().device
                                    && Disks.smartDetail.length > 0
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout; lineHeight: 1.35
                           text: Disks.smartDetail } } } }
        Rectangle { anchors.fill: detailFlick; anchors.margins: 2
                    radius: Theme.radiusCard; color: "transparent"
                    border.width: 1; border.color: Theme.focusRing
                    visible: detailFlick.activeFocus; z: 3 }
    }

    Item { x: win.sidebarAnim; width: parent.width - x
           anchors.bottom: parent.bottom; height: 38
        Rectangle { anchors.top: parent.top; anchors.left: parent.left
                    anchors.leftMargin: 20; anchors.right: parent.right
                    anchors.rightMargin: 20; height: 1; color: Theme.separator }
        Text { anchors.left: parent.left; anchors.leftMargin: 20
               textFormat: Text.PlainText
               anchors.right: statusAction.visible ? statusAction.left
                                                    : parent.right
               anchors.rightMargin: statusAction.visible ? 12 : 20
               anchors.verticalCenter: parent.verticalCenter
               elide: Text.ElideRight
               Accessible.role: Accessible.StaticText
               Accessible.name: text
               // No Accessible.liveRegion in QtQuick (load-fatal,

               // Dec 26): announce text changes instead.

               onTextChanged: if (text) Accessible.announce(text)
               text: win.selectionNote.length > 0 ? win.selectionNote
                     : Disks.status.length > 0 ? Disks.status
                     : Disks.mounts.length === 1
                       ? qsTr("1 volume")
                       : qsTr("%1 volumes").arg(Disks.mounts.length)
               color: Disks.isError ? Theme.dangerText : Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.callout }
        // Cancel a running job, or a quiet refreshing note while
        // lsblk merges in — the list itself never blocks on either.
        Text { id: statusAction
               textFormat: Text.PlainText
               anchors.right: parent.right; anchors.rightMargin: 20
               anchors.verticalCenter: parent.verticalCenter
               visible: Disks.busy || Disks.refreshing
               text: Disks.busy ? qsTr("Cancel") : qsTr("Refreshing…")
               color: !Disks.busy ? Theme.muted
                    : statusArea.pressed
                      ? Qt.darker(Theme.accentText, 1.25) : Theme.accentText
               font.family: Theme.font; font.pixelSize: Theme.callout
               font.weight: Disks.busy ? Font.DemiBold : Font.Normal
               font.underline: (statusArea.containsMouse
                                || statusAction.activeFocus) && Disks.busy
               objectName: "localFocus"
               activeFocusOnTab: Disks.busy
               Keys.onSpacePressed: function(event) {
                   if (!event.isAutoRepeat) Disks.cancelAction() }
               Keys.onReturnPressed: function(event) {
                   if (!event.isAutoRepeat) Disks.cancelAction() }
               Keys.onEnterPressed: function(event) {
                   if (!event.isAutoRepeat) Disks.cancelAction() }
               MouseArea { id: statusArea; anchors.fill: parent
                           anchors.margins: -6
                           enabled: Disks.busy; hoverEnabled: true
                           cursorShape: Qt.PointingHandCursor
                           onClicked: Disks.cancelAction() }
               Accessible.role: Accessible.Button
               Accessible.name: qsTr("Cancel")
               Accessible.onPressAction:
                   if (Disks.busy) Disks.cancelAction() } }

    // Bare-focus arrows only: a focused toolbar/sidebar/eject
    // control owns Up/Down (the sidebar handles them itself, so
    // the global shortcut would double-move the selection).
    Shortcut { sequence: "Down"
               enabled: !volumeMenu.shown
                        && !(win.activeFocusItem
                             && win.activeFocusItem.objectName
                                === "localFocus")
               onActivated: win.moveSelection(1) }
    Shortcut { sequence: "Up"
               enabled: !volumeMenu.shown
                        && !(win.activeFocusItem
                             && win.activeFocusItem.objectName
                                === "localFocus")
               onActivated: win.moveSelection(-1) }
    Shortcut { sequence: "Ctrl+R"; enabled: !volumeMenu.shown
               onActivated: Disks.refresh() }
    Shortcut { sequence: "Ctrl+I"; enabled: !volumeMenu.shown
               onActivated: win.infoVisible = !win.infoVisible }
    Shortcut { sequences: ["Return", "Enter"] // main + keypad
               enabled: !volumeMenu.shown
                        && !(win.activeFocusItem
                             && win.activeFocusItem.objectName === "localFocus")
                        && win.selected() !== null
                        && win.selected().mounted
               onActivated: Disks.revealVolume(win.selected().device, win.selected().mountPoint) }
    function detailCopy(v, l) { Disks.copyText(v, l) }
    function detailContext(x, y, v, l) {
        detailMenu.copyValue = v; detailMenu.copyLabel = l
        detailMenu.openAt(x, y)
    }
    GlassContextMenu { id: detailMenu
        property string copyValue: ""
        property string copyLabel: ""
        model: [{ label: qsTr("Copy"), id: "copy",
                  shortcut: "Ctrl+C" }]
        onTriggered: (index, id) => {
            if (id === "copy")
                Disks.copyText(detailMenu.copyValue,
                               detailMenu.copyLabel) } }
    GlassContextMenu { id: volumeMenu
        property string device: ""
        property string mountPoint: ""
        onTriggered: (index, id) => {
            var vol = null, vols = Array.from(Disks.mounts)
            for (var i = 0; i < vols.length; i++)
                if (vols[i].device === volumeMenu.device
                        && vols[i].mountPoint === volumeMenu.mountPoint) vol = vols[i]
            if (!vol) return
            if (id === "reveal") Disks.revealVolume(vol.device, vol.mountPoint)
            else if (id === "mount") Disks.mountVolume(vol.device, vol.mountPoint)
            else if (id === "unmount") Disks.unmountVolume(vol.device, vol.mountPoint)
            else if (id === "eject") Disks.ejectVolume(vol.device, vol.mountPoint)
            else if (id === "smart") Disks.checkSmart(vol.device, vol.mountPoint)
            else if (id === "copyMount")
                Disks.copyText(vol.mountPoint, qsTr("mount point"))
            else if (id === "copyDevice")
                Disks.copyText(vol.device, qsTr("device"))
            else if (id === "copyUuid")
                Disks.copyText(vol.uuid, qsTr("volume UUID"))
            else if (id === "copyInfo")
                Disks.copyText(Disks.volumeInfoText(vol.device, vol.mountPoint),
                               qsTr("volume info")) } }
}
