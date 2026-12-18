pragma ComponentBehavior: Bound
import QtQuick
import QtQml
import QtQuick.Window
import GlassShell
// Prototype Dock: floating clear-glass plate centred at the bottom,
// real app icons, separator before Downloads/Trash, running dots,
// warped-ruler magnification upward from a fixed plate (Dec 16 rule:
// plate height/top/bottom never move). Pixel centring: plate 64px,
// icon 46px => 9px top and bottom gaps exactly, dot in the bottom gap.
Window {
    id: win
    objectName: "dock"; visible: false; color: "transparent"
    flags: Qt.FramelessWindowHint
    width: 29 + (win.entries.length + 2) * win.pitch
    // Surface grows upward (bottom-anchored) for the context menu;
    // plate stays glued to the bottom edge, never moves on screen.
    // Height fits the actual menu (Trash has more rows than an app).
    // 124: plate (64) + bottom margin (8) + room for the tooltip
    // above a fully magnified icon without clipping at the surface top.
    height: win.contextName !== ""
            ? Math.max(244, contextPanel.height + win.iconSize + 54) : 124
    Behavior on height { SpringAnimation { spring: Theme.springPanel
        damping: Theme.springDamping; epsilon: 0.25 } }
    // Settings ▸ Desktop & Dock (shared customize/*, live via watcher).
    // Defaults reproduce the original 46px icon / 64px plate geometry.
    property real iconSize: 46
    readonly property real pitch: win.iconSize + 14
    property bool magnify: true
    property real magAmount: 0.5
    property bool autoHide: false
    property bool indicators: true
    property bool animateOpening: true
    // Settings > Appearance > Folder colour (Downloads stack).
    property string folderColour: "Automatic"
    property bool revealed: false
    function asBool(v, fallback) {
        if (v === undefined || v === null || v === "") return fallback
        return v === true || v === "true" || v === 1 || v === "1"
    }
    function refreshPrefs() {
        var size = Number(ShellPrefs.sharedGet(
            "customize/desktop-dock-size", 0.5))
        win.iconSize = 36 + 20 * Math.min(1, Math.max(0, size))
        win.magnify = win.asBool(ShellPrefs.sharedGet(
            "customize/desktop-dock-magnification", ""), true)
        win.magAmount = Math.min(1, Math.max(0, Number(ShellPrefs.sharedGet(
            "customize/desktop-dock-magnification-amount", 0.5))))
        win.autoHide = win.asBool(ShellPrefs.sharedGet(
            "customize/desktop-dock-automatically-hide-and-show-the-dock",
            ""), false)
        win.indicators = win.asBool(ShellPrefs.sharedGet(
            "customize/desktop-dock-show-indicators-for-open-applications",
            ""), true)
        win.animateOpening = win.asBool(ShellPrefs.sharedGet(
            "customize/desktop-dock-animate-opening-applications",
            ""), true)
        if (!win.animateOpening) win.launchingName = ""
        if (!win.autoHide) win.revealed = false
        win.folderColour = String(ShellPrefs.sharedGet(
            "customize/appearance-folder-colour", "Automatic"))
        // Accessibility > Hover text (a11y/*): holding Option
        // while hovering a Dock icon shows its label large.
        win.hoverTextOn = win.asBool(ShellPrefs.sharedGet(
            "a11y/accessibility-hover-text", ""), false)
        if (!win.hoverTextOn) win.hoverLarge = false
        // Recent-apps membership is read in Apps.dock(); re-read it
        // when the shared store changes (toggle flips live).
        Apps.refreshRunning()
    }
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() { win.refreshPrefs() } }
    property real pointerX: -9999
    property string hoverLabel: ""
    property real hoverCentre: 0
    property bool hoverTextOn: false
    property bool hoverLarge: false
    // Dwell control (Accessibility > Pointer Control, Theme live):
    // resting the pointer on an icon clicks it after a pause;
    // moving more than a few px restarts the pause, leaving
    // cancels, once per entry, never while the context menu is
    // open. The bar under the icon shows the pause filling.
    property string dwellKey: ""
    property real dwellProgress: 0
    property bool dwellDone: false
    property real dwellX: 0
    property real dwellY: 0
    property var dwellAction: null
    NumberAnimation { id: dwellAnim; target: win
        property: "dwellProgress"; from: 0; to: 1; duration: 1200
        onFinished: { win.dwellDone = true
            var action = win.dwellAction
            if (Theme.dwellControl && win.contextName === ""
                    && action)
                action() } }
    function dwellStart(key, x, y, action) {
        if (win.dwellKey !== key) win.dwellDone = false
        win.dwellKey = key; win.dwellX = x; win.dwellY = y
        win.dwellAction = action
        if (Theme.dwellControl && !win.dwellDone
                && win.contextName === "")
            dwellAnim.restart()
    }
    function dwellMove(x, y) {
        if (win.dwellKey === "") return
        if (Math.abs(x - win.dwellX) > 8
                || Math.abs(y - win.dwellY) > 8)
            win.dwellStart(win.dwellKey, x, y, win.dwellAction)
    }
    function dwellCancel(key) {
        if (win.dwellKey !== key) return
        dwellAnim.stop(); win.dwellProgress = 0
        win.dwellKey = ""; win.dwellDone = false
        win.dwellAction = null
    }
    function activateEntry(name, exec, running) {
        win.closeContext()
        if (!exec) return
        if (running !== true && win.animateOpening) {
            win.launchingName = name; launchTimer.restart() }
        Apps.launchExec(exec)
    }
    function activateStack(name) {
        win.closeContext()
        if (name === "Trash") Apps.openTrash()
        else Apps.openDownloads()
    }
    // Right-click context menu (mac Dock grammar): Open + honest
    // running state for apps; Open + item count + Empty Trash (with
    // a confirm step, it is permanent) for Trash. No pin/quit fakes
    // -- no backend for either yet.
    property string contextName: ""
    property string contextExec: ""
    property bool contextRunning: false
    property real contextCentre: 0
    property string contextKind: "app" // app | downloads | trash
    property bool contextConfirmEmpty: false
    property string contextMessage: ""
    property var contextItems: []
    property int contextHighlight: -1
    function moveContext(dir) {
        var items = win.contextItems
        if (items.length === 0) return
        var i = win.contextHighlight
        for (var step = 0; step < items.length; ++step) {
            i = (i + dir + items.length) % items.length
            if (items[i].enabled !== false) {
                win.contextHighlight = i; return }
        }
    }
    function trashStatus() {
        return Apps.trashEmpty ? "Empty"
            : Apps.trashCount + (Apps.trashCount === 1 ? " item" : " items")
    }
    function rebuildContext() {
        if (win.contextKind === "trash") {
            win.contextItems = [
                { label: "Open", action: "open" },
                { label: win.contextMessage !== "" ? win.contextMessage
                         : win.trashStatus(),
                  action: "", enabled: false },
                { label: win.contextConfirmEmpty
                         ? "Empty Trash permanently?" : "Empty Trash…",
                  action: win.contextConfirmEmpty ? "confirm-empty" : "empty",
                  enabled: !Apps.trashEmpty } ]
        } else if (win.contextKind === "downloads") {
            win.contextItems = [
                { label: "Open", action: "open" },
                { label: "Downloads folder", action: "", enabled: false } ]
        } else {
            win.contextItems = [
                { label: "Open", action: "open" },
                { label: win.contextRunning ? "Running" : "Not running",
                  action: "", enabled: false } ]
        }
    }
    function openContext(name, exec, running, centre, kind) {
        win.contextName = name; win.contextExec = exec
        win.contextRunning = running; win.contextCentre = centre
        win.contextKind = kind || "app"
        win.contextConfirmEmpty = false; win.contextMessage = ""
        win.contextHighlight = -1
        win.hoverLabel = ""; win.hoverStack = ""
        if (win.contextKind === "trash") Apps.refreshTrash()
        win.rebuildContext()
    }
    function closeContext() {
        win.contextName = ""; win.contextConfirmEmpty = false
        win.contextMessage = ""; win.contextHighlight = -1
    }
    function contextAction(action) {
        if (action === "empty") {
            // First click only arms the confirm row; nothing deleted.
            win.contextConfirmEmpty = true; win.contextMessage = ""
            win.rebuildContext(); return
        }
        if (action === "confirm-empty") {
            if (Apps.emptyTrash()) { win.closeContext(); return }
            win.contextConfirmEmpty = false
            win.contextMessage = "Couldn't empty Trash"
            win.rebuildContext(); return
        }
        if (action !== "open") return
        var kind = win.contextKind, exec = win.contextExec
        win.closeContext()
        if (kind === "trash") Apps.openTrash()
        else if (kind === "downloads") Apps.openDownloads()
        else if (exec) Apps.launchExec(exec)
    }
    property string hoverStack: ""
    Connections { target: Apps
        function onTrashChanged() {
            if (win.hoverStack === "Trash")
                win.hoverLabel = "Trash — " + win.trashStatus()
            if (win.contextName !== "" && win.contextKind === "trash")
                win.rebuildContext()
        } }
    // QA only (sandbox has no installed Glass apps / icon theme): when
    // qa/icon-dir points at the MacTahoe tree, show the pinned set with
    // those icons so the desktop can be screenshot-judged. Inert in a
    // real session, where Apps.dock resolves installed apps + theme.
    readonly property string qaIconDir: ShellPrefs.getString("qa/icon-dir", "")
    readonly property var qaPinned: [
        { name: "Files", icon: "places/scalable/folder-blue.svg" },
        { name: "Settings", icon: "apps/scalable/preferences-system.svg" },
        { name: "Terminal", icon: "apps/scalable/utilities-terminal.svg" },
        { name: "Text Editor", icon: "apps/scalable/accessories-text-editor.svg" },
        { name: "Calculator", icon: "apps/scalable/accessories-calculator.svg" },
        { name: "Photos", icon: "apps/scalable/org.gnome.Loupe.svg" },
        { name: "Store", icon: "apps/scalable/synaptic.svg" },
        { name: "Activity Monitor", icon: "apps/scalable/utilities-system-monitor.svg" } ]
    readonly property var entries: Apps.dock.length > 0 ? Apps.dock
        : (win.qaIconDir !== "" ? win.qaPinned.map(function(p) {
               return { name: p.name, exec: "", running: p.name === "Files",
                        icon: win.qaIconDir + "/" + p.icon } }) : [])
    function scaleFor(centreX) {
        if (!win.magnify || Theme.reduceMotion) return 1
        var d = centreX - win.pointerX
        // Falloff width tracks icon size + amount: a fixed 86px
        // sigma over-magnified small docks and under-magnified big.
        var sigma = win.pitch * (1.1 + 0.7 * win.magAmount)
        return 1 + (0.15 + 0.5 * win.magAmount)
                   * Math.exp(-(d / sigma) * (d / sigma))
    }
    // Warped-ruler displacement: neighbours ease outward from the
    // magnified peak instead of being overlapped by it. Zero at the
    // peak and far away, max one pitch out; plate never moves.
    function shiftFor(centreX) {
        if (!win.magnify || Theme.reduceMotion) return 0
        var d = centreX - win.pointerX
        if (Math.abs(d) < 1 || Math.abs(d) > win.pitch * 3.2) return 0
        var peak = (0.15 + 0.5 * win.magAmount) * win.iconSize * 0.34
        var fall = Math.exp(-Math.pow((Math.abs(d) - win.pitch)
                                      / (win.pitch * 1.35), 2))
        return Math.sign(d) * peak * fall
               * Math.min(1, Math.abs(d) / win.pitch)
    }
    property string launchingName: ""
    Timer { id: launchTimer; interval: 2400
            onTriggered: win.launchingName = "" }
    function cellCentre(index) {
        return plate.width / 2 - row.width / 2 + index * win.pitch
               + (win.iconSize + 6) / 2
    }
    function stackCentre(index) {
        return plate.width / 2 - row.width / 2
               + win.entries.length * win.pitch + 17
               + index * win.pitch + (win.iconSize + 6) / 2
    }
    function stackIcon(name) {
        if (win.qaIconDir !== "" && Apps.dock.length === 0)
            return "file://" + win.qaIconDir + "/places/scalable/"
                   + (name === "Trash" ? "user-trash.svg" : "folder-download.svg")
        return "file:///usr/share/icons/MacTahoe/places/scalable/"
               + (name === "Trash"
                  ? (Theme.light ? "user-trash.svg" : "user-trash-dark.svg")
                  : "folder-download.svg")
    }
    // Full-trash variant, layered over the empty icon only when it
    // actually loads: a theme without user-trash-full must degrade to
    // the empty icon + count badge, never a letter tile.
    function stackIconFull(name) {
        if (name !== "Trash" || Apps.trashEmpty) return ""
        if (win.qaIconDir !== "" && Apps.dock.length === 0)
            return "file://" + win.qaIconDir
                   + "/places/scalable/user-trash-full.svg"
        return "file:///usr/share/icons/MacTahoe/places/scalable/"
               + (Theme.light ? "user-trash-full.svg"
                              : "user-trash-full-dark.svg")
    }
    function stackLabel(name) {
        return name === "Trash" ? "Trash — " + win.trashStatus() : name
    }
    Timer { interval: 3000; running: true; repeat: true
            onTriggered: { Apps.refreshRunning(); Apps.refreshTrash() } }
    // Tooltip settle delay (mac grammar): sweeping across the Dock
    // must not flash a label per icon; once shown it glides between
    // icons instantly, and hiding re-arms the delay.
    property bool tipReady: false
    Timer { id: tipTimer; interval: 450
            onTriggered: if (win.hoverLabel !== "") win.tipReady = true }
    onHoverLabelChanged: {
        if (win.hoverLabel === "") { win.tipReady = false; tipTimer.stop() }
        else if (!win.tipReady) tipTimer.restart()
    }
    Rectangle { id: tooltip; visible: opacity > 0.01
        opacity: win.hoverLabel !== ""
                 && (win.tipReady || win.hoverLarge)
                 && win.contextName === "" ? 1 : 0
        scale: win.hoverLabel !== "" ? 1 : 0.94
        transformOrigin: Item.Bottom
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : 140
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springSnap
            damping: Theme.springDamping; epsilon: 0.002 } }
        x: Math.max(2, Math.min(win.hoverCentre - width / 2, win.width - width - 2))
        // Glide between icons only while shown; a fresh tooltip must
        // appear at its icon, not slide in from the previous one.
        Behavior on x { enabled: tooltip.opacity > 0.5
                        && !Theme.reduceMotion
            SpringAnimation { spring: Theme.springSnap
            damping: Theme.springDamping; epsilon: 0.1 } }
        Behavior on width { enabled: tooltip.opacity > 0.5
                            && !Theme.reduceMotion
            SpringAnimation { spring: Theme.springSnap
            damping: Theme.springDamping; epsilon: 0.1 } }
        // Above the magnified icon top, whatever the magnification.
        y: plate.y + (plate.height + win.iconSize) / 2
           - win.iconSize * win.scaleFor(win.hoverCentre - plate.x)
           - 30 - (win.hoverLarge ? 22 : 0)
        Behavior on y { enabled: tooltip.opacity > 0.5
                        && !Theme.reduceMotion
            SpringAnimation { spring: Theme.springDock
            damping: Theme.springDamping; epsilon: 0.1 } }
        width: tipText.implicitWidth + (win.hoverLarge ? 36 : 20)
        height: win.hoverLarge ? 46 : 24
        radius: height / 2
        color: Theme.glassStrong; border.color: Theme.hairline; border.width: 1
        Behavior on height { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.fadeMs } }
        Text { id: tipText; anchors.centerIn: parent; text: win.hoverLabel
               color: Theme.text; font.family: Theme.font
               font.pixelSize: win.hoverLarge ? 28 : Theme.callout
               font.bold: win.hoverLarge } }
    GlassPanel { id: plate
        anchors.left: parent.left; anchors.right: parent.right
        anchors.bottom: parent.bottom
        anchors.leftMargin: 4; anchors.rightMargin: 4
        // Auto-hide slides the plate below the surface's bottom edge;
        // the 6px reveal strip under it brings it back. (The layer
        // exclusive zone stays reserved — main.cpp owns that; noted
        // honestly in Settings, windows don't reclaim the space yet.)
        anchors.bottomMargin: win.autoHide && !win.revealed
                              && win.contextName === ""
                              ? -(plate.height + 6) : 8
        Behavior on anchors.bottomMargin { SpringAnimation {
            spring: Theme.springPanel; damping: Theme.springDamping
            epsilon: 0.25 } }
        height: win.iconSize + 18; radius: 20; color: Theme.stylePlate
        HoverHandler { id: plateHover
            // Plate coords, same space as cellCentre()/stackCentre():
            // adding plate.x shifted the magnification peak 4px right.
            onPointChanged: win.pointerX = point.position.x
            onHoveredChanged: { if (hovered) win.revealed = true
                                else { win.pointerX = -9999
                                       win.hoverLabel = ""
                                       win.hoverLarge = false
                                       hideTimer.restart() } } }
        Timer { id: hideTimer; interval: 700
                onTriggered: if (!plateHover.hovered) win.revealed = false }
        Row { id: row; anchors.centerIn: parent; spacing: 8
            Repeater { model: win.entries
                delegate: Item { id: cell; required property var modelData
                    required property int index
                    width: win.iconSize + 6; height: win.iconSize + 2
                    // Separator before the recent-apps group.
                    Rectangle { width: 1; height: win.iconSize - 6
                        color: Theme.hairline
                        anchors.left: parent.left; anchors.leftMargin: -4
                        anchors.verticalCenter: parent.verticalCenter
                        visible: cell.modelData.recent === true
                            && (cell.index === 0
                                || win.entries[cell.index - 1].recent
                                   !== true) }
                    z: Math.round(iconRect.scale * 100)
                    Rectangle { id: iconRect; anchors.centerIn: parent
                        width: win.iconSize; height: win.iconSize; radius: 12
                        color: iconImg.status === Image.Error
                               || !cell.modelData.icon
                               ? Theme.off : "transparent"
                        scale: win.scaleFor(win.cellCentre(cell.index))
                               * (cellMouse.pressed ? 0.96 : 1.0)
                        transformOrigin: Item.Bottom
                        transform: Translate {
                            x: win.shiftFor(win.cellCentre(cell.index))
                            y: bounce.y
                            Behavior on x { SpringAnimation {
                                spring: Theme.springDock
                                damping: Theme.springDamping
                                epsilon: 0.1 } } }
                        // Launch bounce until the app reports running
                        // (or the timer gives up): mac grammar, and
                        // honest feedback the click landed.
                        QtObject { id: bounce; property real y: 0 }
                        // Settings > Animate opening applications
                        // gates the bounce; clearing it (or the app
                        // reporting running) settles the icon back
                        // instead of freezing it mid-bounce.
                        readonly property bool bouncing:
                            win.animateOpening
                            && win.launchingName === cell.modelData.name
                            && cell.modelData.running !== true
                            && !Theme.reduceMotion
                        onBouncingChanged: if (!bouncing) bounce.y = 0
                        SequentialAnimation {
                            running: cell.bouncing
                            loops: Animation.Infinite
                            NumberAnimation { target: bounce; property: "y"
                                to: -win.iconSize * 0.55; duration: 320
                                easing.type: Easing.OutQuad }
                            NumberAnimation { target: bounce; property: "y"
                                to: 0; duration: 380
                                easing.type: Easing.OutBounce } }
                        Behavior on scale { SpringAnimation {
                            spring: Theme.springDock
                            damping: Theme.springDamping; epsilon: 0.002 } }
                        Text { anchors.centerIn: parent
                               text: cell.modelData.name.charAt(0)
                               visible: iconImg.status === Image.Error || !cell.modelData.icon
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: 18; font.bold: true }
                        Image { id: iconImg; anchors.centerIn: parent
                                width: win.iconSize; height: win.iconSize
                                source: cell.modelData.icon
                                        ? "file://" + cell.modelData.icon : ""
                                sourceSize.width: 184; sourceSize.height: 184 }
                        MouseArea { id: cellMouse; anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onPositionChanged: mouse => {
                                win.hoverLarge = win.hoverTextOn
                                    && (mouse.modifiers
                                        & Qt.AltModifier) !== 0
                                win.dwellMove(mouse.x, mouse.y) }
                            onEntered: { win.hoverLabel = cell.modelData.name
                                + (cell.modelData.recent === true
                                   ? " (Recent)" : "")
                                win.hoverCentre = win.cellCentre(cell.index)
                                                  + plate.x
                                var dwellName = cell.modelData.name
                                var dwellExec = cell.modelData.exec
                                var dwellRunning =
                                    cell.modelData.running === true
                                win.dwellStart(
                                    "app:" + dwellName,
                                    mouseX, mouseY, function() {
                                        win.activateEntry(
                                            dwellName, dwellExec,
                                            dwellRunning) }) }
                            // Clear in gaps/separator, not only on plate
                            // exit (tooltip stuck). Guarded so entering
                            // the next icon first is not undone.
                            onExited: { win.dwellCancel(
                                              "app:" + cell.modelData.name)
                                if (win.hoverLabel.indexOf(
                                              cell.modelData.name) === 0)
                                          win.hoverLabel = "" }
                            onClicked: mouse => {
                                if (mouse.button === Qt.RightButton)
                                    win.openContext(cell.modelData.name,
                                        cell.modelData.exec || "",
                                        cell.modelData.running === true,
                                        win.cellCentre(cell.index) + plate.x,
                                        "app")
                                else win.activateEntry(
                                    cell.modelData.name,
                                    cell.modelData.exec,
                                    cell.modelData.running === true) } }
                    }
                    // Running dot: fixed size/place, never magnified.
                    Rectangle {
                        // Differentiate without colour: running is a
                        // bar, not just a dot.
                        width: Theme.differentiateWithoutColour ? 14 : 4
                        height: 4; radius: 2
                        color: Theme.text; opacity: 0.85
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: -5
                        visible: win.indicators
                                 && cell.modelData.running === true }
                    // Dwell pause filling under the icon.
                    Rectangle { height: 3; radius: 1.5
                        color: Theme.accent
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: -5
                        width: win.iconSize * win.dwellProgress
                        visible: win.dwellKey
                                     === "app:" + cell.modelData.name
                                 && win.dwellProgress > 0
                                 && !win.dwellDone }
                }
            }
            Rectangle { width: 1; height: win.iconSize - 6
                        color: Theme.hairline
                        anchors.verticalCenter: parent.verticalCenter }
            Repeater { model: ["Downloads", "Trash"]
                delegate: Item { id: stackCell; required property string modelData
                    required property int index
                    width: win.iconSize + 6; height: win.iconSize + 2
                    z: Math.round(stackRect.scale * 100)
                    Rectangle { id: stackRect; anchors.centerIn: parent
                        width: win.iconSize; height: win.iconSize; radius: 12
                        color: stackIcon.status === Image.Error
                               ? Theme.off : "transparent"
                        Image { id: stackIcon; anchors.centerIn: parent
                                width: win.iconSize; height: win.iconSize
                                source: win.stackIcon(stackCell.modelData)
                                sourceSize.width: 184; sourceSize.height: 184 }
                        // Folder colour: tint wash over the Downloads
                        // folder (Accent / Graphite; Automatic = none).
                        Rectangle { anchors.centerIn: parent
                            width: win.iconSize; height: win.iconSize
                            radius: 12
                            visible: stackCell.modelData === "Downloads"
                                && win.folderColour !== "Automatic"
                            color: win.folderColour === "Accent"
                                ? Qt.rgba(Theme.accent.r, Theme.accent.g,
                                          Theme.accent.b, 0.35)
                                : Qt.rgba(0.45, 0.45, 0.48, 0.45) }
                        // Full state: full-trash icon when the theme
                        // ships one (see stackIconFull), count badge
                        // always -- empty vs full is never ambiguous.
                        Image { anchors.centerIn: parent
                                width: win.iconSize; height: win.iconSize
                                source: win.stackIconFull(stackCell.modelData)
                                sourceSize.width: 184; sourceSize.height: 184
                                visible: status === Image.Ready }
                        Rectangle { visible: stackCell.modelData === "Trash"
                                             && !Apps.trashEmpty
                            anchors.right: parent.right; anchors.top: parent.top
                            anchors.rightMargin: -3; anchors.topMargin: -3
                            width: Math.max(16, badgeText.implicitWidth + 8)
                            height: 16; radius: 8; color: Theme.accent
                            border.color: Theme.glassStrong; border.width: 1
                            Text { id: badgeText; anchors.centerIn: parent
                                   text: Apps.trashCount > 99 ? "99+"
                                                              : Apps.trashCount
                                   color: "white"; font.family: Theme.font
                                   font.pixelSize: Theme.caption; font.bold: true } }
                        Text { anchors.centerIn: parent
                               text: stackCell.modelData.charAt(0)
                               color: Theme.text
                               visible: stackIcon.status === Image.Error
                               font.family: Theme.font; font.pixelSize: 18 }
                        scale: win.scaleFor(win.stackCentre(stackCell.index))
                               * (stackMouse.pressed ? 0.96 : 1.0)
                        transformOrigin: Item.Bottom
                        transform: Translate {
                            x: win.shiftFor(win.stackCentre(stackCell.index))
                            Behavior on x { SpringAnimation {
                                spring: Theme.springDock
                                damping: Theme.springDamping
                                epsilon: 0.1 } } }
                        Behavior on scale { SpringAnimation {
                            spring: Theme.springDock
                            damping: Theme.springDamping; epsilon: 0.002 } }
                        // Dwell pause filling under the icon.
                        Rectangle { height: 3; radius: 1.5
                            color: Theme.accent
                            anchors.horizontalCenter: parent.horizontalCenter
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: -5
                            width: win.iconSize * win.dwellProgress
                            visible: win.dwellKey
                                         === "stack:"
                                             + stackCell.modelData
                                     && win.dwellProgress > 0
                                     && !win.dwellDone }
                        MouseArea { id: stackMouse; anchors.fill: parent
                            hoverEnabled: true
                            acceptedButtons: Qt.LeftButton | Qt.RightButton
                            onPositionChanged: mouse => {
                                win.hoverLarge = win.hoverTextOn
                                    && (mouse.modifiers
                                        & Qt.AltModifier) !== 0
                                win.dwellMove(mouse.x, mouse.y) }
                            onEntered: {
                                if (stackCell.modelData === "Trash")
                                    Apps.refreshTrash()
                                win.hoverStack = stackCell.modelData
                                win.hoverLabel =
                                    win.stackLabel(stackCell.modelData)
                                win.hoverCentre =
                                    win.stackCentre(stackCell.index) + plate.x
                                var dwellStack = stackCell.modelData
                                win.dwellStart(
                                    "stack:" + dwellStack,
                                    mouseX, mouseY, function() {
                                        win.activateStack(
                                            dwellStack) }) }
                            onExited: { win.dwellCancel(
                                            "stack:"
                                            + stackCell.modelData)
                                if (win.hoverStack
                                          === stackCell.modelData) {
                                          win.hoverStack = ""
                                          // Only clear our own label: the
                                          // next icon may have set its
                                          // tooltip already.
                                          if (win.hoverLabel.indexOf(
                                                  stackCell.modelData) === 0)
                                              win.hoverLabel = "" } }
                            onClicked: mouse => {
                                if (mouse.button === Qt.RightButton)
                                    win.openContext(stackCell.modelData,
                                        "", false,
                                        win.stackCentre(stackCell.index)
                                        + plate.x,
                                        stackCell.modelData === "Trash"
                                            ? "trash" : "downloads")
                                // Real locations, not Files home:
                                // Trash -> trash:// in Files,
                                // Downloads -> the folder itself.
                                else win.activateStack(
                                    stackCell.modelData) } }
                    }
                }
            }
        }
    }

    // Context menu panel above the plate, spring in, Esc closes.
    GlassPanel { id: contextPanel
        visible: opacity > 0.01
        opacity: win.contextName !== "" ? 1 : 0
        scale: win.contextName !== "" ? 1 : 0.96
        transformOrigin: Item.Bottom
        Behavior on opacity { NumberAnimation { duration: Theme.popInMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.002 } }
        width: 200; height: contextCol.implicitHeight + 12; radius: 14
        color: Theme.glassStrong
        x: Math.max(2, Math.min(win.contextCentre - width / 2,
                                win.width - width - 2))
        Behavior on x { enabled: contextPanel.opacity > 0.5
                        && !Theme.reduceMotion
            SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.1 } }
        y: plate.y - height - 10
        Column { id: contextCol; anchors.left: parent.left
                 anchors.right: parent.right; anchors.top: parent.top
                 anchors.margins: 6; spacing: 0
            Text { text: win.contextName; color: Theme.muted
                   width: contextCol.width; elide: Text.ElideRight
                   leftPadding: 10; rightPadding: 10
                   topPadding: 4; bottomPadding: 4
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   font.bold: true }
            Repeater { model: win.contextItems
                Item { id: ctxItem; required property var modelData
                    required property int index
                    width: contextCol.width; height: 28
                    Rectangle { anchors.fill: parent; radius: 6
                        color: (ctxHover.hovered
                                || win.contextHighlight === ctxItem.index)
                               && ctxItem.modelData.enabled !== false
                               ? Theme.accent : "transparent"
                        Behavior on color { ColorAnimation {
                            duration: Theme.hoverMs } } }
                    Text { anchors.left: parent.left; anchors.leftMargin: 10
                           anchors.right: parent.right; anchors.rightMargin: 10
                           elide: Text.ElideRight
                           anchors.verticalCenter: parent.verticalCenter
                           text: ctxItem.modelData.label
                           color: ctxItem.modelData.enabled === false
                                  ? Theme.muted
                                  : (ctxHover.hovered
                                     || win.contextHighlight === ctxItem.index)
                                    ? "white" : Theme.text
                           Behavior on color { ColorAnimation {
                               duration: Theme.hoverMs } }
                           font.family: Theme.font; font.pixelSize: Theme.fontSize }
                    HoverHandler { id: ctxHover
                        onHoveredChanged: if (hovered
                                && ctxItem.modelData.enabled !== false)
                            win.contextHighlight = ctxItem.index }
                    MouseArea { anchors.fill: parent
                        enabled: ctxItem.modelData.enabled !== false
                        onClicked: win.contextAction(
                                       ctxItem.modelData.action) } } }
        }
    }
    // Auto-hide reveal strip along the bottom edge (only while hidden,
    // so it never eats Dock clicks).
    MouseArea { anchors.left: parent.left; anchors.right: parent.right
        anchors.bottom: parent.bottom; height: 6; hoverEnabled: true
        visible: win.autoHide && !win.revealed
        onEntered: win.revealed = true }
    Shortcut { sequence: "Escape"; enabled: win.contextName !== ""
               onActivated: win.closeContext() }
    Shortcut { sequence: "Down"; enabled: win.contextName !== ""
               onActivated: win.moveContext(1) }
    Shortcut { sequence: "Up"; enabled: win.contextName !== ""
               onActivated: win.moveContext(-1) }
    Shortcut { sequence: "Return"; enabled: win.contextName !== ""
               onActivated: {
                   var it = win.contextItems[win.contextHighlight]
                   if (it && it.enabled !== false)
                       win.contextAction(it.action) } }
    // Layer-shell dock has no keyboard focus: click-away inside the
    // surface + a quiet timeout close the menu in a real session.
    MouseArea { anchors.fill: parent; z: -1
        visible: win.contextName !== ""
        onClicked: win.closeContext() }
    Timer { interval: 8000; running: win.contextName !== ""
            onTriggered: win.closeContext() }
    Component.onCompleted: {
        win.refreshPrefs()
        // QA only: screenshot the context menu enlarged.
        if (ShellPrefs.getString("qa/dock-context", "") === "1"
                && win.entries.length > 0)
            win.openContext(win.entries[0].name, "", true,
                            win.cellCentre(0) + 4)
    }
}
