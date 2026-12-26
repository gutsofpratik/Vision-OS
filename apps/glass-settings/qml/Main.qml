import QtQuick
import QtQuick.Window
import QtQuick.Controls
import GlassUI
import GlassSettings
// System Settings, macOS-first: profile + search + grouped sidebar
// with icon chips, quiet 13px grouped inset lists, search-to-row
// (Hinglish included). No Windows layout or naming.
GlassWindow {
    id: win
    // Sidebar metrics: shared Theme tokens (Settings Dec 23
    // local fix promoted Dec 23 evening, ref f-1486): width
    // 216, row 30 (pitch 32), chip 24 r7, 8px chip->label,
    // 10px insets, pill radius 10. Label stays 14px here
    // (f-1486 Settings label is a step up from Finder 13).
    readonly property int sideWidth: Theme.sidebarWidth
    readonly property int sideRowH: Theme.sidebarRow
    readonly property int sidePad: Theme.sidebarPad
    readonly property int sideChip: Theme.sidebarChip
    readonly property int sideLabelX: Theme.sidebarChipLabelX
    sidebarPaneWidth: win.sideWidth
    // Tall, narrow pane column like the reference, not a wide
    // landscape slab: label and value stay neighbours.
    width: 800; height: 660; minimumWidth: 760; minimumHeight: 560; visible: true; title: qsTr("Settings")
    appId: "org.glassos.Settings"; appName: qsTr("Settings")
    // Sheets/dialogs already exist where grammar needs them (Add
    // User, Change Password, Join Network, Forget Network); no new
    // surface forced. Real back state for the capsule/menu bar:
    canBack: win.history.length > 0 || win.activeSub.length > 0
    // Back/Forward live at the top (video grammar); no injected
    // bottom-right back/undo/redo capsule in Settings.
    glassControls: false
    onBackRequested: win.goBack()
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Search Settings"), action: "app:search" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"), action: "app:select-all" } ] },
        { title: qsTr("View"), items: [
            { label: qsTr("Back"), action: "app:back" },
            { label: qsTr("General"), action: "app:general" },
            { label: qsTr("Users"), action: "app:users" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Settings"), action: "app:about" } ] } ]
    // "Settings Settings…" in the app menu lands here: this app
    // IS the settings surface, so focus its search (mac grammar).
    hasSettings: true
    onSettingsRequested: searchInput.forceActiveFocus()
    onMenuAction: actionId => {
        if (actionId === "search") searchInput.forceActiveFocus()
        else if (actionId === "back") win.goBack()
        else if (actionId === "general") win.goPane("General")
        else if (actionId === "users") win.goPane("Users")
    }
    color: "transparent" // Liquid Glass body from GlassWindow
    // Foreground on an accent fill: the accent picker offers pale
    // colours (yellow/teal) where white text is unreadable.
    readonly property color onAccent: Theme.accentInk
    property string pane: Backend.initialPane
    // Open lag: shell paints first, pane after (Dec 23) made
    // first-open SERIAL -- pane compile waited for frameSwapped,
    // and when the swap stalled (software GL/occlusion) the
    // 1200 ms fallback below guaranteed a blank window. Dec 26:
    // the WANTED pane's async Loader starts immediately, in
    // parallel with first paint (asynchronous incubation compiles
    // off the GUI thread and creates gradually); only the
    // non-wanted preload groups still wait for shellPainted.
    property bool shellPainted: false
    // True only after a frame actually swapped with the wanted
    // pane's content laid out. The old spinner keyed off
    // contentHeight alone, which flips before paint, so it hid
    // during exactly the blank window it exists for.
    property bool contentPainted: false
    onPaneChanged: { win.contentPainted = false
                     Qt.callLater(win.revealSidebar) }
    // Fallback: if frameSwapped stalls (software GL / occluded
    // first frame), content must still load -- keying pane
    // creation solely to frameSwapped left first-open content
    // stuck blank/input-dead (Pratik Dec 23).
    Timer { interval: 1200; running: !win.shellPainted
            onTriggered: win.shellPainted = true }
    Connections { target: win
        function onFrameSwapped() {
            if (!win.shellPainted) win.shellPainted = true
            if (!win.contentPainted && win.activePaneItem
                    && win.activePaneItem.contentHeight > 200)
                win.contentPainted = true } }
    // Internal pane names stay stable for deep links; the sidebar
    // and header show the video names.
    function displayName(name) {
        // `name` is the stable untranslated pane id (batch857);
        // only the label localises. Video names: Spotlight /
        // Privacy & Security / Users & Groups.
        switch (name) {
        case "Wi-Fi": return qsTr("Wi-Fi")
        case "Bluetooth": return qsTr("Bluetooth")
        case "Network": return qsTr("Network")
        case "Energy": return qsTr("Energy")
        case "General": return qsTr("General")
        case "Accessibility": return qsTr("Accessibility")
        case "Appearance": return qsTr("Appearance")
        case "Desktop & Dock": return qsTr("Desktop & Dock")
        case "Displays": return qsTr("Displays")
        case "Menu Bar": return qsTr("Menu Bar")
        case "Search": return qsTr("Spotlight")
        case "Wallpaper": return qsTr("Wallpaper")
        case "Notifications": return qsTr("Notifications")
        case "Sound": return qsTr("Sound")
        case "Focus": return qsTr("Focus")
        case "Screen Time": return qsTr("Screen Time")
        case "Lock Screen": return qsTr("Lock Screen")
        case "Privacy": return qsTr("Privacy & Security")
        case "Security": return qsTr("Security")
        case "Users": return qsTr("Users & Groups")
        case "Family": return qsTr("Family")
        case "Internet Accounts": return qsTr("Internet Accounts")
        case "Passwords & Keys": return qsTr("Passwords & Keys")
        case "Apps": return qsTr("Apps")
        case "Devices": return qsTr("Devices")
        case "VPN": return qsTr("VPN")
        case "Keyboard": return qsTr("Keyboard")
        case "Trackpad": return qsTr("Trackpad")
        case "Mouse": return qsTr("Mouse")
        case "Printers & Scanners": return qsTr("Printers & Scanners")
        case "Advanced": return qsTr("Advanced")
        default: return name
        }
    }
    // batch1007 (Testing batch1004 F1-F10)
    property int hitIndex: 0
    property string searchTargetRow: ""
    property var pendingSub: null
    property bool manualNav: true
    property var navGuard: ({ key: "", at: 0 })
    property var helpGuard: 0
    readonly property bool updateSelected:
        win.pane === "General" && win.activeSub === "update"
    function clearSearch() { if (search.text.length > 0) search.text = "" }
    function displayHit(label) {
        var parts = label.split(" › ")
        return parts.length > 1
            ? win.displayName(parts[0]) + " › " + parts.slice(1).join(" › ")
            : win.displayName(label) }
    function firstGrapheme(t) {
        try { var seg = new Intl.Segmenter(undefined,
                { granularity: "grapheme" })
              for (var x of seg.segment(t)) return x.segment }
        catch (e) {}
        return t.length ? String.fromCodePoint(t.codePointAt(0)) : "" }
    function guardNav(key) {
        var now = Date.now()
        if (win.navGuard.key === key && now - win.navGuard.at < 450)
            return false
        win.navGuard = { key: key, at: now }; return true }
    function flatPanes() {
        var out = []
        var groups = Backend.paneGroups()
        for (var i = 0; i < groups.length; i++)
            for (var j = 0; j < groups[i].panes.length; j++)
                out.push(groups[i].panes[j])
        return out }
    function revealSidebar() {
        var panes = win.flatPanes(), idx = panes.indexOf(win.pane)
        if (idx < 0) return
        var y = 48 + 30 + 54 + 48 + 40 + idx * (win.sideRowH + 2)
        if (y < sideFlick.contentY)
            sideFlick.contentY = Math.max(0, y - 8)
        else if (y + win.sideRowH > sideFlick.contentY + sideFlick.height)
            sideFlick.contentY = y + win.sideRowH - sideFlick.height + 8 }
    function moveSidebar(delta) {
        var panes = win.flatPanes(), idx = panes.indexOf(win.pane)
        idx = Math.max(0, Math.min(panes.length - 1, idx + delta))
        win.goPane(panes[idx]); win.revealSidebar() }
    function typeAhead(ch) {
        var panes = win.flatPanes()
        for (var i = 0; i < panes.length; i++)
            if (win.displayName(panes[i]).toLowerCase()
                    .indexOf(ch.toLowerCase()) === 0) {
                win.goPane(panes[i]); win.revealSidebar(); return } }
    function queueSub(paneName, sub, title) {
        win.pendingSub = { pane: paneName, sub: sub, title: title,
                           tries: 0 } }
    Timer { interval: 150; repeat: true
            running: win.pendingSub !== null
            onTriggered: {
                var q = win.pendingSub
                if (!q || win.pane !== q.pane || ++q.tries > 60) {
                    win.pendingSub = null; return }
                var item = win.activePaneItem
                if (item && item.pane === win.pane && item.goSub) {
                    win.manualNav = false
                    item.goSub(q.title, q.sub)
                    win.manualNav = true
                    win.pendingSub = null } } }
    Shortcut { sequence: "Ctrl+F"
               onActivated: searchInput.forceActiveFocus() }
    Shortcut { sequence: "Meta+F"
               onActivated: searchInput.forceActiveFocus() }
    // Auto appearance: Light 07:00-19:00, Dark otherwise, applied
    // live here and persisted via Prefs.dark for every other app
    // (they read it at startup). Re-checked every minute.
    function applyAppearance() {
        var mode = Backend.prefGet("glass-settings-team1",
                                   "appearance-mode", "")
        if (mode !== "auto") return
        var h = new Date().getHours()
        var dark = h >= 19 || h < 7
        if (Prefs.dark !== dark) Prefs.dark = dark
        Theme.dark = dark
    }
    Timer { interval: 60000; repeat: true; running: true
            onTriggered: win.applyAppearance() }
    property var history: []
    // Forward entries: {pane, sub, title} so Forward re-enters a
    // subpage popped by Back, mac grammar.
    property var forwardStack: []
    // The visible pane-group item (same routing as activePaneFlick).
    readonly property var activePaneItem:
        (win.pane === "Wi-Fi" || win.pane === "Bluetooth"
         || win.pane === "Network" || win.pane === "VPN"
         || win.pane === "Energy") ? connectLoader.item
        : (win.pane === "Sound" || win.pane === "Focus"
           || win.pane === "Screen Time" || win.pane === "Lock Screen"
           || win.pane === "Family" || win.pane === "Users"
           || win.pane === "Privacy" || win.pane === "Security")
          ? systemLoader.item
        : (win.pane === "Internet Accounts"
           || win.pane === "Passwords & Keys" || win.pane === "Apps"
           || win.pane === "Devices" || win.pane === "Keyboard"
           || win.pane === "Trackpad" || win.pane === "Mouse"
           || win.pane === "Printers & Scanners"
           || win.pane === "Advanced") ? inputLoader.item
        : personalLoader.item
    // Not a binding: QML does not track .sub through a var-held
    // item, so the binding went stale and sidebar re-click /
    // canBack missed open subpages (Dec 23 VM proof). Synced by
    // the Connections below + direct reads in goBack/goPane.
    property string activeSub: ""
    function syncActiveSub() {
        var prevSub = win.activeSub
        win.activeSub = win.activePaneItem
                        && win.activePaneItem.sub
                        ? win.activePaneItem.sub : ""
        // Manual subpage nav invalidates Forward (F6).
        if (win.manualNav && prevSub !== win.activeSub
                && win.forwardStack.length > 0)
            win.forwardStack = [] }
    onActivePaneItemChanged: win.syncActiveSub()
    Connections { target: connectLoader.item
                  ignoreUnknownSignals: true
                  function onSubChanged() { win.syncActiveSub() } }
    Connections { target: personalLoader.item
                  ignoreUnknownSignals: true
                  function onSubChanged() { win.syncActiveSub() } }
    Connections { target: systemLoader.item
                  ignoreUnknownSignals: true
                  function onSubChanged() { win.syncActiveSub() } }
    Connections { target: inputLoader.item
                  ignoreUnknownSignals: true
                  function onSubChanged() { win.syncActiveSub() } }
    function goPane(name) {
        win.clearSearch()
        if (name === win.pane) {
            // Sidebar re-click on the current pane returns to its
            // root (mac grammar) instead of stranding a subpage.
            if (win.activePaneItem && win.activePaneItem.sub
                    && win.activePaneItem.sub.length > 0)
                win.activePaneItem.resetSub()
            return
        }
        win.history = win.history.concat([{ pane: win.pane,
            sub: win.activeSub,
            title: win.activePaneItem ? win.activePaneItem.subTitle : "" }])
        win.forwardStack = []
        win.searchTargetRow = ""
        win.pane = name
    }
    function goBack() {
        win.clearSearch()
        // Subpage pops before pane history (mac grammar): the top
        // chevron is the only back affordance, no in-content
        // back-to-pane buttons (Pratik Dec 23).
        if (win.activePaneItem && win.activePaneItem.sub
                && win.activePaneItem.sub.length > 0) {
            win.forwardStack = win.forwardStack.concat(
                [{ pane: win.pane, sub: win.activePaneItem.sub,
                   title: win.activePaneItem.subTitle }])
            win.activePaneItem.goBack()
            return
        }
        if (win.history.length === 0) return
        win.forwardStack = win.forwardStack.concat(
            [{ pane: win.pane, sub: win.activeSub,
               title: win.activePaneItem
                      ? win.activePaneItem.subTitle : "" }])
        var prev = win.history[win.history.length - 1]
        win.history = win.history.slice(0, -1)
        win.manualNav = false
        win.pane = typeof prev === "string" ? prev : prev.pane
        win.manualNav = true
        if (prev && prev.sub) win.queueSub(win.pane, prev.sub, prev.title)
    }
    // batch642 F4/F6: history labels + multi-step jump.
    function backHistoryList() {
        var out = []
        if (win.activeSub.length > 0)
            out.push({ label: win.displayName(win.pane), id: "0" })
        for (var i = win.history.length - 1; i >= 0; --i)
            out.push({ label: win.displayName(win.history[i]),
                       id: String(out.length) })
        return out
    }
    function forwardHistoryList() {
        var out = []
        for (var i = win.forwardStack.length - 1; i >= 0; --i) {
            var e = win.forwardStack[i]
            out.push({ label: e.title && e.title.length > 0 ? e.title
                        : win.displayName(e.pane), id: String(out.length) })
        }
        return out
    }
    function jumpBack(index) {
        for (var i = 0; i <= index
             && (win.history.length > 0 || win.activeSub.length > 0); ++i)
            win.goBack()
    }
    function jumpForward(index) {
        for (var i = 0; i <= index && win.forwardStack.length > 0; ++i)
            win.goForward()
    }
    function goForward() {
        win.clearSearch()
        if (win.forwardStack.length === 0) return
        var next = win.forwardStack[win.forwardStack.length - 1]
        win.forwardStack = win.forwardStack.slice(0, -1)
        if (next.pane !== win.pane) {
            win.history = win.history.concat([{ pane: win.pane,
                sub: win.activeSub, title: "" }])
            win.manualNav = false; win.pane = next.pane
            win.manualNav = true
        }
        if (next.sub && next.sub.length > 0)
            win.queueSub(win.pane, next.sub, next.title)
    }
    Shortcut { sequence: "Ctrl+[" // batch642 F1
               enabled: win.history.length > 0 || win.activeSub.length > 0
               onActivated: win.goBack() }
    Shortcut { sequence: "Ctrl+]"
               enabled: win.forwardStack.length > 0
               onActivated: win.goForward() }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = "#0a84ff" // Settings blue (frame)
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        win.applyAppearance()
    }
    readonly property var activePaneFlick:
        (win.pane === "Wi-Fi" || win.pane === "Bluetooth"
         || win.pane === "Network" || win.pane === "VPN"
         || win.pane === "Energy") ? connectLoader.item
        : (win.pane === "Sound" || win.pane === "Focus"
           || win.pane === "Screen Time" || win.pane === "Lock Screen"
           || win.pane === "Family" || win.pane === "Users"
           || win.pane === "Privacy" || win.pane === "Security")
          ? systemLoader.item
        : (win.pane === "Internet Accounts"
           || win.pane === "Passwords & Keys" || win.pane === "Apps"
           || win.pane === "Devices" || win.pane === "Keyboard"
           || win.pane === "Trackpad" || win.pane === "Mouse"
           || win.pane === "Printers & Scanners"
           || win.pane === "Advanced") ? inputLoader.item : personalLoader.item
    // Re-read on pane change so Appearance picker applies without
    // reopening Settings.
    // Search index scan once per keystroke: the results Repeater
    // and the empty state each called Backend.search() in their
    // own bindings, rescanning the whole index per evaluation.
    // Deduped: the backend index carries duplicate labels
    // (Wallpaper, Bluetooth Discoverable) and results showed
    // the same row twice.
    readonly property var searchHits: {
        if (search.text.length === 0) return []
        var seen = ({}), out = []
        var hits = Backend.search(search.text)
        for (var i = 0; i < hits.length; ++i)
            if (!seen[hits[i]]) { seen[hits[i]] = true
                                  out.push(hits[i]) }
        return out
    }
    readonly property string scrollBarMode: {
        var dep = win.pane
        var v = Backend.prefGet("glass-settings-team1",
                                "appearance-show-scroll-bars", "")
        return v === "Always" ? "always"
             : v === "When scrolling" ? "scrolling" : "automatic"
    }
    // Sidebar Software Update must land on the update subpage
    // even when the Personal pane is still incubating async:
    // the old one-shot dropped openSub and left the user on
    // General (reproduced Xvfb Dec 22). Retry until the loader
    // lands, unless the user navigates away first.
    property bool pendingUpdateOpen: false
    Timer { id: pendingUpdateTimer; interval: 200; repeat: true
            running: win.pendingUpdateOpen
            property int tries: 0
            onTriggered: {
                if (win.pane !== "General" || ++tries > 50) {
                    win.pendingUpdateOpen = false; tries = 0; return }
                if (personalLoader.item) {
                    win.pendingUpdateOpen = false; tries = 0
                    personalLoader.item.openSub(
                        "update", qsTr("Software Update")) } } }
    function openUpdate() {
        if (!win.guardNav("update")) return
        win.clearSearch()
        win.goPane("General")
        if (personalLoader.item)
            personalLoader.item.openSub("update", qsTr("Software Update"))
        else
            win.pendingUpdateOpen = true
    }
    function openResult(label) {
        if (!win.guardNav("hit:" + label)) return
        var parts = label.split(" › ")
        var paneName = parts[0], row = parts.slice(1).join(" › ")
        var subs = { "Known Networks": "wifi-known",
            "Software Update": "update", "About this computer": "about",
            "Sharing": "sharing", "Storage": "storage",
            "Login Items": "login-items", "Firewall": "firewall",
            "Join a network": "join-other" }
        win.searchTargetRow = row
        win.goPane(paneName)
        win.clearSearch()
        clickShield.visible = true; shieldTimer.restart()
        if (subs[row]) win.queueSub(paneName, subs[row], row)
        sidebar.forceActiveFocus()
    }
    // Flush sidebar (macOS System Settings grammar): full-height,
    // rounded left corners following the window, hairline separator;
    // traffic lights live inside it. Not a floating card.
    GlassSidebar { id: sidebar; scrollEdge: true
                 LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
                 LayoutMirroring.childrenInherit: true
                 anchors.top: parent.top; anchors.bottom: parent.bottom
                 anchors.left: parent.left
                 width: win.sideWidth
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.top: parent.top; anchors.topMargin: 14; z: 2
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        // Pinned search header (f-1486): search used to live
        // INSIDE the scrolling column, so scrolling the
        // sidebar slid it under the traffic lights and mixed
        // with the first rows (Dec 26). It now sits fixed
        // below the lights; only profile/groups scroll.
        Rectangle { id: search; z: 2
                    anchors.top: parent.top; anchors.topMargin: 48
                    anchors.left: parent.left
                    anchors.leftMargin: win.sidePad
                    anchors.right: parent.right
                    anchors.rightMargin: win.sidePad
                         height: 30; radius: height / 2
                         color: Theme.capsule
                         border.width: 1
                         border.color: searchInput.activeFocus
                                       ? Theme.focusRing : Theme.hairline
                         Behavior on border.color {
                             ColorAnimation {
                                 duration: Theme.fadeMs } }
                         property alias text: searchInput.text
            GlassIcon { anchors.left: parent.left; anchors.leftMargin: 10
                anchors.verticalCenter: parent.verticalCenter
                name: "search"; width: 14; height: 14; color: Theme.muted }
            TextInput { id: searchInput; anchors.fill: parent
                anchors.leftMargin: 30
                anchors.rightMargin: searchInput.text.length > 0
                                     ? 32 : 12
                verticalAlignment: TextInput.AlignVCenter; clip: true
                color: Theme.text; font.family: Theme.font
                font.pixelSize: Theme.fontSize
                selectionColor: Theme.selection
                selectedTextColor: Theme.text
                Accessible.role: Accessible.EditableText
                Accessible.name: qsTr("Search settings")
                onAccepted: {
                    if (win.searchHits.length > 0)
                        win.openResult(win.searchHits[0])
                }
                Keys.onEscapePressed: text = "" }
            Text { visible: searchInput.text.length === 0
                anchors.left: parent.left; anchors.leftMargin: 30
                anchors.right: parent.right; anchors.rightMargin: 12
                elide: Text.ElideRight
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Search"); color: Theme.muted
                font.family: Theme.font; font.pixelSize: Theme.fontSize }
            Rectangle { id: clearSearchBtn
                visible: searchInput.text.length > 0
                width: 18; height: 18; radius: 9
                anchors.right: parent.right; anchors.rightMargin: 7
                anchors.verticalCenter: parent.verticalCenter
                color: clearSearchArea.pressed ? Theme.selection
                     : clearSearchArea.containsMouse
                     ? Theme.capsuleHover : Theme.off
                Behavior on color { ColorAnimation {
                    duration: Theme.fadeMs } }
                border.width: clearSearchBtn.activeFocus ? 1 : 0
                border.color: Theme.focusRing
                activeFocusOnTab: clearSearchBtn.visible
                Keys.onSpacePressed: clearSearchBtn.clear()
                Keys.onReturnPressed: clearSearchBtn.clear()
                Keys.onEnterPressed: clearSearchBtn.clear()
                function clear() { searchInput.text = ""
                                   searchInput.forceActiveFocus() }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Clear search")
                Accessible.onPressAction: clearSearchBtn.clear()
                GlassIcon { anchors.centerIn: parent; name: "x"
                            width: 10; height: 10
                            color: Theme.text }
                MouseArea { id: clearSearchArea
                            anchors.fill: parent
                            anchors.margins: -6
                            hoverEnabled: true
                            onClicked: clearSearchBtn.clear() } } }
        Flickable { id: sideFlick; anchors.fill: parent; clip: true
                    anchors.topMargin: 90
                    boundsBehavior: Flickable.DragOverBounds
                    flickDeceleration: 6000
                    maximumFlickVelocity: 1400
                    // Native wheel+drag scroll (see Team1 panes).
                    flickableDirection: Flickable.VerticalFlick
                    pressDelay: 50

                    contentHeight: sideCol.y + sideCol.implicitHeight + 20
            Column { id: sideCol; anchors.left: parent.left; anchors.right: parent.right
                // RTL: chips/labels mirror to the trailing edge
                // instead of staying physical-left (batch857).
                LayoutMirroring.enabled:
                    Qt.application.layoutDirection === Qt.RightToLeft
                LayoutMirroring.childrenInherit: true
                     anchors.leftMargin: win.sidePad
                     anchors.rightMargin: win.sidePad
                     y: 48; spacing: 2
                Item { width: 1; height: 2 }
                Rectangle { id: search; width: parent.width
                                 height: 30; radius: height / 2
                                 color: Theme.capsule
                                 border.width: 1
                                 border.color: searchInput.activeFocus
                                               ? Theme.focusRing : Theme.hairline
                                 Behavior on border.color {
                                     ColorAnimation {
                                         duration: Theme.fadeMs } }
                                 property alias text: searchInput.text
                    GlassIcon { anchors.left: parent.left; anchors.leftMargin: 10
                        anchors.verticalCenter: parent.verticalCenter
                        name: "search"; width: 14; height: 14; color: Theme.muted }
                    TextInput { id: searchInput; anchors.fill: parent
                        anchors.leftMargin: 30
                        anchors.rightMargin: searchInput.text.length > 0
                                             ? 32 : 12
                        verticalAlignment: TextInput.AlignVCenter; clip: true
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        selectionColor: Theme.selection
                        selectedTextColor: Theme.text
                        Accessible.role: Accessible.EditableText
                        Accessible.name: qsTr("Search settings")
                        onTextChanged: { win.hitIndex = 0
                                         resFlick.contentY = 0 }
                        onAccepted: {
                            var hits = Backend.search(text)
                            if (hits.length > 0)
                                win.openResult(hits[Math.min(
                                    win.hitIndex, hits.length - 1)])
                        }
                        Keys.onDownPressed: {
                            if (win.searchHits.length > 0)
                                win.hitIndex = Math.min(
                                    win.hitIndex + 1,
                                    win.searchHits.length - 1) }
                        Keys.onUpPressed:
                            win.hitIndex = Math.max(0, win.hitIndex - 1)
                        Keys.onEscapePressed: {
                            if (text.length > 0) text = ""
                            else sidebar.forceActiveFocus() } }
                    Text { visible: searchInput.text.length === 0
                        anchors.left: parent.left; anchors.leftMargin: 30
                        anchors.right: parent.right; anchors.rightMargin: 12
                        elide: Text.ElideRight
                        anchors.verticalCenter: parent.verticalCenter
                        text: qsTr("Search"); color: Theme.muted
                        font.family: Theme.font; font.pixelSize: Theme.fontSize }
                    Rectangle { id: clearSearchBtn
                        visible: searchInput.text.length > 0
                        width: 18; height: 18; radius: 9
                        anchors.right: parent.right; anchors.rightMargin: 7
                        anchors.verticalCenter: parent.verticalCenter
                        color: clearSearchArea.pressed && clearSearchArea.containsMouse ? Theme.selection
                             : clearSearchArea.containsMouse
                             ? Theme.capsuleHover : Theme.off
                        Behavior on color { ColorAnimation {
                            duration: Theme.fadeMs } }
                        border.width: clearSearchBtn.activeFocus ? 1 : 0
                        border.color: Theme.focusRing
                        activeFocusOnTab: clearSearchBtn.visible
                        Keys.onSpacePressed: clearSearchBtn.clear()
                        Keys.onReturnPressed: clearSearchBtn.clear()
                        Keys.onEnterPressed: clearSearchBtn.clear()
                        function clear() { searchInput.text = ""
                                           searchInput.forceActiveFocus() }
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Clear search")
                        Accessible.onPressAction: clearSearchBtn.clear()
                        GlassIcon { anchors.centerIn: parent; name: "x"
                                    width: 10; height: 10
                                    color: Theme.text }
                        MouseArea { id: clearSearchArea
                                    anchors.fill: parent
                                    anchors.margins: -6
                                    hoverEnabled: true
                            acceptedButtons: Qt.LeftButton
                                    onClicked: clearSearchBtn.clear() } } }
                Item { id: profileRow; width: parent.width; height: 54
                Rectangle { anchors.fill: parent; radius: Theme.radiusRow
                    color: profileArea.pressed && profileArea.containsMouse
                           ? Theme.sidebarSelectionHover
                           : win.pane === "Users" ? Theme.accent
                           : profileArea.containsMouse ? Theme.hover
                                                     : "transparent"
                    border.width: profileRow.activeFocus ? 1 : 0
                    border.color: Theme.focusRing
                    Behavior on color { ColorAnimation {
                        duration: Theme.fadeMs } } }
                activeFocusOnTab: true
                Keys.onSpacePressed: if (win.guardNav("profile")) win.goPane("Users")
                Keys.onReturnPressed: if (win.guardNav("profile")) win.goPane("Users")
                Keys.onEnterPressed: if (win.guardNav("profile")) win.goPane("Users")
                Keys.onDownPressed: win.moveSidebar(1)
                Keys.onUpPressed: win.moveSidebar(-1)
                Accessible.role: Accessible.Button
                Accessible.name: Backend.userDisplayName.length > 0
                    ? Backend.userDisplayName
                    : qsTr("Local account")
                Accessible.onPressAction: win.goPane("Users")
                Row { spacing: 11; height: 54; leftPadding: 8
                    Rectangle { width: 38; height: 38; radius: 19
                        anchors.verticalCenter: parent.verticalCenter
                        gradient: Gradient {
                            GradientStop { position: 0; color: Theme.dark ? "#636366" : "#aeaeb2" }
                            GradientStop { position: 1; color: Theme.dark ? "#48484a" : "#8e8e93" } }
                        border.color: Qt.rgba(1, 1, 1, 0.25); border.width: 1
                        Text { anchors.centerIn: parent
                               visible: Backend.userDisplayName.length > 0
                               text: Backend.userDisplayName.length > 0
                                     ? win.firstGrapheme(Backend.userDisplayName).toUpperCase() : ""
                               color: "white"
                               font.family: Theme.font; font.pixelSize: Theme.title3
                               font.weight: Font.DemiBold }
                        GlassIcon { anchors.centerIn: parent
                               visible: Backend.userDisplayName.length === 0
                               name: "user"; width: 18; height: 18
                               color: "white" } }
                    Column { anchors.verticalCenter: parent.verticalCenter; spacing: 1
                             width: 148
                        Text { text: Backend.userDisplayName.length > 0
                                     ? Backend.userDisplayName
                                     : qsTr("Local account")
                               color: Theme.text
                               width: parent.width; elide: Text.ElideRight
                               font.family: Theme.font; font.pixelSize: Theme.fontSize
                               font.weight: Font.DemiBold }
                        Text { text: qsTr("Local account")
                               color: Theme.muted
                               width: parent.width; elide: Text.ElideRight
                               font.family: Theme.font; font.pixelSize: Theme.subhead } }
                }
                GlassIcon { name: "chevron-right"; width: 13; height: 13
                            scale: LayoutMirroring.enabled ? -1 : 1
                            color: Theme.muted
                            anchors.right: parent.right
                            anchors.rightMargin: 10
                            anchors.verticalCenter: parent.verticalCenter }
                MouseArea { id: profileArea; anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton
                            cursorShape: Qt.PointingHandCursor
                            onClicked: { profileRow.forceActiveFocus()
                                         if (win.guardNav("profile")) win.goPane("Users") }
                            onDoubleClicked: {} } }
                Item { width: 1; height: 8 }
                // Software Update row (no fake badge: checks live in
                // General / Store, nothing claims an update exists).
                Rectangle { id: updateRow
                    width: parent.width; height: 48; radius: Theme.radiusRow
                    color: updateArea.pressed && updateArea.containsMouse
                           ? Theme.sidebarSelectionHover
                           : win.updateSelected ? Theme.accent
                           : updateArea.containsMouse ? Theme.hover
                                                      : "transparent"
                    border.width: updateRow.activeFocus ? 1 : 0
                    border.color: Theme.focusRing
                    activeFocusOnTab: true
                    Keys.onSpacePressed: win.openUpdate()
                    Keys.onReturnPressed: win.openUpdate()
                    Keys.onEnterPressed: win.openUpdate()
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Software Update")
                    Accessible.onPressAction: win.openUpdate()
                    Behavior on color { ColorAnimation {
                        duration: Theme.fadeMs } }
                    PaneIcon { pane: "Software Update"; chipSize: win.sideChip
                               windowActive: win.active
                               anchors.left: parent.left
                               anchors.leftMargin: win.sidePad
                               anchors.verticalCenter: parent.verticalCenter }
                    Column { anchors.left: parent.left
                             anchors.leftMargin: win.sideLabelX
                             anchors.right: parent.right
                             anchors.rightMargin: 30
                             anchors.verticalCenter: parent.verticalCenter
                             spacing: 1
                        Text { text: qsTr("Software Update"); color: Theme.text
                               width: parent.width; elide: Text.ElideRight
                               font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               font.weight: Font.DemiBold }
                        Text { text: qsTr("Check for updates")
                               width: parent.width; elide: Text.ElideRight
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead } }
                    MouseArea { id: updateArea; anchors.fill: parent
                                hoverEnabled: true
                            acceptedButtons: Qt.LeftButton
                                cursorShape: Qt.PointingHandCursor
                                onClicked: { updateRow.forceActiveFocus(); win.openUpdate() }
                                onDoubleClicked: {} } }
                Item { width: 1; height: 4 }
                Repeater { model: Backend.paneGroups()
                    delegate: Column { id: grp
                        required property var modelData
                        required property int index
                        width: parent ? parent.width : 204; spacing: 2
                        Item { visible: grp.index > 0
                               width: 1; height: 14 }
                        GlassSidebarSection {
                               text: grp.modelData.title
                               topPadding: grp.index > 0 ? 2 : 14 }
                        Repeater { model: grp.modelData.panes
                            delegate: Rectangle { id: item
                                required property string modelData
                                width: parent ? parent.width : 204
                                height: win.sideRowH
                                radius: Theme.sidebarRowRadius
                                border.width: item.activeFocus ? 1 : 0
                                border.color: Theme.focusRing
                                activeFocusOnTab: win.pane === item.modelData
                                Keys.onDownPressed: win.moveSidebar(1)
                                Keys.onUpPressed: win.moveSidebar(-1)
                                Keys.onHomePressed: win.moveSidebar(-999)
                                Keys.onEndPressed: win.moveSidebar(999)
                                Keys.onPressed: event => {
                                    if (event.text.length === 1)
                                        win.typeAhead(event.text) }
                                Keys.onSpacePressed: {
                                    win.goPane(item.modelData)
                                    search.text = "" }
                                Keys.onReturnPressed: {
                                    win.goPane(item.modelData)
                                    search.text = "" }
                                Keys.onEnterPressed: {
                                    win.goPane(item.modelData)
                                    search.text = "" }
                                color: area.pressed && area.containsMouse
                                       ? (win.pane === item.modelData
                                          && win.active
                                          ? Qt.darker(Theme.accent, 1.18)
                                          : Theme.sidebarSelectionHover)
                                       : win.pane === item.modelData
                                       ? (win.active ? Theme.accent
                                                     : Theme.sidebarSelection)
                                       : (area.containsMouse ? Theme.hover : "transparent")
                                Behavior on color { ColorAnimation { duration: Theme.sidebarFadeMs } }
                                PaneIcon { pane: item.modelData
                                           chipSize: win.sideChip
                                           selected: win.pane === item.modelData
                                                     && search.text.length === 0
                                           windowActive: win.active
                                           anchors.left: parent.left
                                           anchors.leftMargin: win.sidePad
                                           anchors.verticalCenter: parent.verticalCenter }
                                Text { anchors.left: parent.left
                                       anchors.leftMargin: win.sideLabelX
                                       anchors.right: parent.right
                                       anchors.rightMargin: 8
                                       elide: Text.ElideRight
                                       anchors.verticalCenter: parent.verticalCenter
                                       text: win.displayName(item.modelData)
                                       ToolTip.text: win.displayName(item.modelData)
                                       ToolTip.visible: area.containsMouse && truncated
                                       color: win.pane === item.modelData
                                               && win.active
                                               ? win.onAccent : Theme.text
                                       font.family: Theme.font; font.pixelSize: 14
                                       font.letterSpacing: -0.15
                                       font.weight: win.pane === item.modelData
                                                    ? Font.DemiBold : Font.Normal }
                                MouseArea { id: area; anchors.fill: parent; hoverEnabled: true
                            acceptedButtons: Qt.LeftButton
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: { item.forceActiveFocus()
                                                         if (win.guardNav("pane:" + item.modelData)) win.goPane(item.modelData) }
                                            onDoubleClicked: {} }
                                Accessible.role: Accessible.ListItem
                                Accessible.name: win.displayName(item.modelData)
                                Accessible.selected:
                                    win.pane === item.modelData
                                Accessible.onPressAction: {
                                    win.goPane(item.modelData)
                                    search.text = "" } } } } } } }
        GlassScrollBar { target: sideFlick; mode: win.scrollBarMode
                         anchors.right: parent.right
                         anchors.top: parent.top
                         anchors.bottom: parent.bottom; z: 6 } }
    Item { id: content
           LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
           LayoutMirroring.childrenInherit: true
           anchors.top: parent.top; anchors.bottom: parent.bottom
           anchors.left: sidebar.right
           anchors.right: parent.right
        Row { visible: search.text.length === 0
              anchors.top: parent.top; anchors.topMargin: 14
              anchors.left: parent.left; anchors.leftMargin: 20
              spacing: 12
            GlassNavButtons {
                anchors.verticalCenter: parent.verticalCenter
                canBack: win.history.length > 0
                         || win.activeSub.length > 0
                canForward: win.forwardStack.length > 0
                backDestination: win.activeSub.length > 0
                    ? win.displayName(win.pane)
                    : win.history.length > 0
                      ? win.displayName(win.history[win.history.length - 1]) : ""
                forwardDestination: win.forwardStack.length > 0
                    ? (win.forwardStack[win.forwardStack.length - 1].title
                       || win.displayName(win.forwardStack[win.forwardStack.length - 1].pane)) : ""
                backHistory: win.backHistoryList()
                forwardHistory: win.forwardHistoryList()
                onBack: win.goBack()
                onForward: win.goForward()
                onBackHistoryChosen: index => win.jumpBack(index)
                onForwardHistoryChosen: index => win.jumpForward(index) }
            Text { text: win.displayName(win.pane); color: Theme.text
                   width: Math.min(implicitWidth, 420, Math.max(0, win.width - 320)) // batch642 F12
                   elide: Text.ElideRight
                   anchors.verticalCenter: parent.verticalCenter
                   font.family: Theme.font; font.pixelSize: 14
                   font.weight: Font.DemiBold
                   ToolTip.text: win.displayName(win.pane)
                   ToolTip.visible: truncated } }
        Text { visible: search.text.length === 0
                      && win.searchTargetRow.length > 0
               anchors.top: parent.top; anchors.topMargin: 38
               anchors.left: parent.left; anchors.leftMargin: 20; z: 3
               text: qsTr("› %1").arg(win.searchTargetRow)
               color: Theme.accent; font.family: Theme.font
               font.pixelSize: Theme.subhead
               font.weight: Font.DemiBold }
        // Search-to-row results replace the pane while searching.
        // z:1 — the pane container below is declared after this
        // Flickable, so its contentSurface rectangle (z:-1 only
        // inside that container) stacked above and occluded every
        // result row below the toolbar (Lane I Dec 22: title
        // visible, rows invisible, wheel still scrolled).
        Flickable { id: resFlick; visible: search.text.length > 0
                    z: 1
                    anchors.fill: parent; clip: true
                    boundsBehavior: Flickable.DragOverBounds
                    flickableDirection: Flickable.VerticalFlick
                    pressDelay: 50
                    contentHeight: resCol.implicitHeight + 40
                    // Tabbing results walked focus below the fold.
                    Connections { target: win
                        function onActiveFocusItemChanged() {
                            var item = win.activeFocusItem
                            if (!item || !resFlick.visible) return
                            for (var n = item; n; n = n.parent)
                                if (n === resCol) {
                                    var y = item.mapToItem(resCol, 0, 0).y
                                    if (y < resFlick.contentY)
                                        resFlick.contentY = Math.max(0, y - 8)
                                    else if (y + item.height
                                             > resFlick.contentY + resFlick.height)
                                        resFlick.contentY = y + item.height
                                                            - resFlick.height + 8
                                    return
                                }
                        } }
            Column { id: resCol; anchors.left: parent.left; anchors.right: parent.right
                LayoutMirroring.enabled:
                    Qt.application.layoutDirection === Qt.RightToLeft
                LayoutMirroring.childrenInherit: true
                     anchors.leftMargin: Theme.formMargin
                     anchors.rightMargin: Theme.formMargin
                     y: 24; spacing: 2
                GlassTitle { title: qsTr("Results for “%1”").arg(search.text)
                             width: parent.width
                             size: Theme.title1 }
                Item { width: 1; height: 12 }
                Repeater { model: win.searchHits
                    delegate: Rectangle { id: hit
                        required property string modelData
                        required property int index
                        width: parent ? parent.width : 520; height: 46
                        radius: Theme.radiusMedia
                        color: hitArea.pressed && hitArea.containsMouse ? Theme.selection
                             : hit.index === win.hitIndex ? Theme.selection
                             : hitArea.containsMouse ? Theme.hover
                                                     : Theme.grouped
                        Behavior on color { ColorAnimation {
                            duration: Theme.fadeMs } }
                        border.width: hit.activeFocus ? 1 : 0
                        border.color: Theme.focusRing
                        activeFocusOnTab: true
                        Keys.onSpacePressed: win.openResult(hit.modelData)
                        Keys.onReturnPressed: win.openResult(hit.modelData)
                        Keys.onEnterPressed: win.openResult(hit.modelData)
                        Accessible.role: Accessible.Button
                        Accessible.name: win.displayHit(hit.modelData)
                        Accessible.selected: hit.index === win.hitIndex
                        Accessible.onPressAction:
                            win.openResult(hit.modelData)
                        PaneIcon { pane: hit.modelData.split(" › ")[0]
                                   chipSize: win.sideChip
                                   windowActive: win.active
                                   anchors.left: parent.left
                                   anchors.leftMargin: win.sidePad
                                   anchors.verticalCenter: parent.verticalCenter }
                        Text { anchors.left: parent.left
                               anchors.leftMargin: win.sideLabelX
                               anchors.right: parent.right
                               anchors.rightMargin: 36
                               anchors.verticalCenter: parent.verticalCenter
                               elide: Text.ElideRight
                               text: win.displayHit(hit.modelData); color: Theme.text
                               ToolTip.text: win.displayHit(hit.modelData)
                               ToolTip.visible: hitArea.containsMouse && truncated
                               font.family: Theme.font; font.pixelSize: Theme.fontSize }
                        GlassIcon { anchors.right: parent.right; anchors.rightMargin: 12
                               anchors.verticalCenter: parent.verticalCenter
                               name: "chevron-right"; width: 13; height: 13
                            scale: LayoutMirroring.enabled ? -1 : 1
                               color: Theme.muted }
                        MouseArea { id: hitArea; anchors.fill: parent; hoverEnabled: true
                            acceptedButtons: Qt.LeftButton
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: win.openResult(hit.modelData)
                                    onDoubleClicked: {} } } }
                EmptyState { visible: win.searchHits.length === 0
                             anchors.horizontalCenter: parent.horizontalCenter
                             icon: "search"; title: qsTr("No matches")
                             detail: qsTr("Try “awaz” for Sound, “roshni” for Brightness, or “glass” for Appearance.") } } }
        // Live panes: lazy Loader per group + idle preload (Pratik
        // Dec 20: every click delayed). Startup instantiates only
        // the visible group; remaining groups preload staggered
        // after first frame, then clicks are instant visibility
        // flips. Preload incubation is ASYNC and the stagger is
        // wide (first at 600 ms, then 800 ms apart): synchronous
        // instantiation of these 1.3k-3.2k-line groups at 80 ms
        // intervals froze the window right after open, and clicks
        // queued behind it read as select lag/crash (optimisation
        // lane Dec 20). A wanted pane that is still incubating
        // finishes in the background over the content surface
        // instead of blocking the click.
        Item { anchors.top: parent.top; anchors.topMargin: 56
               anchors.bottom: parent.bottom
               anchors.left: parent.left; anchors.right: parent.right
               // Hidden while searching: its surface rectangle
               // occluded the search results (see resFlick z).
               // Loaders/Timer inside keep incubating unseen.
               visible: search.text.length === 0
            // Real bottom-right window corner; square where it
            // meets the sidebar divider / toolbar (Dec 26).
            GlassSurface { anchors.fill: parent; z: -1
                           color: Theme.contentSurface
                           radiusTopLeft: 0; radiusTopRight: 0
                           radiusBottomLeft: 0 }
            property int preload: 0
            // Preload starts only once the wanted pane has painted
            // and then staggers wide: starting at 600 ms made the
            // other three groups compete with first paint and the
            // window sat blank (Dec 23 VM proof, TCG-inflated but
            // the contention is real on slow hardware too).
            // Was 45000/20000: for the first ~2 minutes every
            // other group incubated ON CLICK (select lag).
            // Async incubation after the wanted pane painted
            // does not block input; 2.5s + 1.5s stagger keeps
            // it off first paint without stranding clicks.
            Timer { interval: parent.preload === 0 ? 2500 : 1500
                    repeat: true
                    running: parent.preload < 4
                             && win.activePaneItem !== null
                             && win.activePaneItem !== undefined
                             && win.activePaneItem.contentHeight > 200
                    onTriggered: parent.preload++ }
            Loader { id: connectLoader; anchors.fill: parent
                     asynchronous: true
                     readonly property bool wanted: ["Wi-Fi","Bluetooth","Network","VPN","Energy"].indexOf(win.pane) >= 0
                     active: wanted || (win.shellPainted && parent.preload >= 1)
                     visible: search.text.length === 0 && wanted
                     source: "Team1ConnectPane.qml"
                     // Bound components cannot capture win from an
                     // inline Component (blank panes, Dec 20): load
                     // by URL and bind pane after creation.
                     onLoaded: { item.anchors.fill = item.parent
                                 item.pane = Qt.binding(
                                     function() { return win.pane }) } }
            Loader { id: personalLoader; anchors.fill: parent
                     asynchronous: true
                     readonly property bool wanted: ["General","Accessibility","Appearance","Menu Bar","Desktop & Dock","Displays","Search","Wallpaper","Notifications"].indexOf(win.pane) >= 0
                     active: wanted || (win.shellPainted && parent.preload >= 2)
                     visible: search.text.length === 0 && wanted
                     source: "Team1PersonalPane.qml"
                     // Bound components cannot capture win from an
                     // inline Component (blank panes, Dec 20): load
                     // by URL and bind pane after creation.
                     onLoaded: { item.anchors.fill = item.parent
                                 item.pane = Qt.binding(
                                     function() { return win.pane }) } }
            Loader { id: systemLoader; anchors.fill: parent
                     asynchronous: true
                     readonly property bool wanted: ["Sound","Focus","Screen Time","Lock Screen","Family","Users","Privacy","Security"].indexOf(win.pane) >= 0
                     active: wanted || (win.shellPainted && parent.preload >= 3)
                     visible: search.text.length === 0 && wanted
                     source: "Team1SystemPane.qml"
                     // Bound components cannot capture win from an
                     // inline Component (blank panes, Dec 20): load
                     // by URL and bind pane after creation.
                     onLoaded: { item.anchors.fill = item.parent
                                 item.pane = Qt.binding(
                                     function() { return win.pane }) } }
            Loader { id: inputLoader; anchors.fill: parent
                     asynchronous: true
                     readonly property bool wanted: ["Internet Accounts","Passwords & Keys","Apps","Devices","Keyboard","Trackpad","Mouse","Printers & Scanners","Advanced"].indexOf(win.pane) >= 0
                     active: wanted || (win.shellPainted && parent.preload >= 4)
                     visible: search.text.length === 0 && wanted
                     source: "Team1InputPane.qml"
                     // Bound components cannot capture win from an
                     // inline Component (blank panes, Dec 20): load
                     // by URL and bind pane after creation.
                     onLoaded: { item.anchors.fill = item.parent
                                 item.pane = Qt.binding(
                                     function() { return win.pane }) } } }
        // Slow-open affordance: a quiet spinner only if the wanted
        // pane has not painted after 350 ms (fast opens never
        // flash it); hides itself the moment content lands.
        Item { id: paneSpinner
               anchors.centerIn: parent
               width: 28; height: 28; z: 4
               visible: opacity > 0
               opacity: 0
               Behavior on opacity { NumberAnimation {
                   duration: Theme.fadeMs } }
               Timer { interval: 350; repeat: false
                       running: search.text.length === 0
                                && !win.contentPainted
                       onTriggered: paneSpinner.opacity = 1
                       onRunningChanged: if (!running)
                           paneSpinner.opacity = 0 }
               Canvas { id: spinnerArc; anchors.fill: parent
                        property real angle: 0
                        onAngleChanged: requestPaint()
                        onPaint: {
                            var ctx = getContext("2d")
                            ctx.clearRect(0, 0, width, height)
                            ctx.strokeStyle = Theme.muted
                            ctx.lineWidth = 2.5
                            ctx.lineCap = "round"
                            ctx.beginPath()
                            ctx.arc(width / 2, height / 2,
                                    width / 2 - 3, angle,
                                    angle + Math.PI * 1.25)
                            ctx.stroke() }
                        NumberAnimation on angle {
                            from: 0; to: Math.PI * 2
                            duration: 900; loops: Animation.Infinite
                            running: paneSpinner.visible
                                     && !Theme.reduceMotion } }
               Accessible.role: Accessible.ProgressBar
               Accessible.name: qsTr("Loading settings") }
        // Overlay scrollbars (video: thin grey thumb, sidebar +
        // content). Mode follows Appearance > Show scroll bars.
        GlassScrollBar { target: win.activePaneFlick
                         mode: win.scrollBarMode
                         visible: search.text.length === 0
                         anchors.right: parent.right
                         anchors.top: parent.top; anchors.topMargin: 56
                         anchors.bottom: parent.bottom; z: 6 }
        GlassScrollBar { target: resFlick; mode: win.scrollBarMode
                         visible: search.text.length > 0
                         anchors.right: parent.right
                         anchors.top: parent.top
                         anchors.bottom: parent.bottom; z: 6 }
        GlassIconButton { icon: "help"; label: qsTr("Help")
                          anchors.right: parent.right
                          anchors.rightMargin: 16
                          anchors.top: parent.top
                          anchors.topMargin: 10; z: 5
                          onClicked: {
                              var now = Date.now()
                              if (now - win.helpGuard < 800) return
                              win.helpGuard = now
                              Backend.openHelp() } }
        Rectangle { id: helpErrorBanner
                    visible: Backend.helpError.length > 0
                    anchors.left: parent.left; anchors.right: parent.right
                    anchors.leftMargin: 20; anchors.rightMargin: 20
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 14; height: 36; z: 7
                    radius: Theme.radiusRow; color: Theme.grouped
                    border.width: 1; border.color: Theme.hairline
            Text { anchors.fill: parent; anchors.margins: 10
                   elide: Text.ElideRight
                   verticalAlignment: Text.AlignVCenter
                   text: Backend.helpError; color: Theme.text
                   font.family: Theme.font
                   font.pixelSize: Theme.subhead
                   ToolTip.text: Backend.helpError
                   ToolTip.visible: truncated } }
        MouseArea { id: clickShield; anchors.fill: parent; z: 8
                    visible: false; acceptedButtons: Qt.AllButtons
                    onClicked: {} onDoubleClicked: {}
                    Timer { id: shieldTimer; interval: 400
                            onTriggered: clickShield.visible = false } } }
}
