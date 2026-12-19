pragma ComponentBehavior: Bound
import QtQuick
import QtQml
import QtQuick.Window
import QtCore
import Qt.labs.folderlistmodel
import GlassShell
import GlassUI as GlassUI
// Desktop background (layer-shell Background): the picture the user
// chose in Settings ▸ Wallpaper (built-in dark/light pair following
// appearance, or their own picture), read from the shared store
// (common/glasswallpaper.h) and re-read live when Settings rewrites
// it. The procedural fold below is only the fallback for when no real
// picture resolves (built-ins not installed, custom file deleted) or
// as the backdrop behind Fit/Centre — never a watermark, never stripes.
Window {
    id: win
    objectName: "wallpaper"; visible: false
    color: Theme.light ? "#e8e2da" : "#141824"
    flags: Qt.FramelessWindowHint
    property string source: ""
    property string fill: "fill"
    // QA only: point at the tree's wallpaper art in the sandbox.
    readonly property string qaDir: ShellPrefs.getString("qa/wallpaper-dir", "")
    // Settings > Desktop & Dock > Click wallpaper to reveal
    // desktop (customize/*, live): Always / Only in Stage / Never.
    // A click on the empty desktop asks KWin to show the desktop
    // (System.showDesktop); Never and Stage-off clicks do nothing.
    property string revealMode: "Always"
    // Settings > Desktop & Dock > Stage + Show recent apps /
    // items / widgets in Stage (shared customize/*, live): the
    // Stage strip on the desktop's left edge (below). It lives
    // on the background surface, so app windows cover it like
    // desktop widgets -- it is a recent-apps strip, not window
    // grouping, and the Settings rows say exactly that.
    property bool stageOn: false
    // Settings > Desktop & Dock > Show items on Desktop
    // (default on, video: file icon top-right, selectable).
    property bool showDesktopItems: true
    property string selectedDesktopItem: ""
    // Desktop-icon context menu (S9): right-click an item.
    property string deskMenuPath: ""
    property string deskMenuName: ""
    property real deskMenuX: 0
    property real deskMenuY: 0
    // Empty-desktop right-click menu + View Options (round 2
    // B A2): glyph-led rows, accent hover, Sort/Clean Up By
    // submenus, floating inspector. View prefs persist in the
    // shared store and drive the icon delegate live.
    property bool deskCtxOpen: false
    property string deskSubMenu: ""
    property bool viewOptionsOpen: false
    property int deskIconSize: 48
    property int deskGridSpacing: 10
    property int deskTextSize: 10
    property bool deskLabelRight: false
    property bool deskShowInfo: false
    property bool deskShowPreview: true
    property string deskSort: "Name"
    property bool deskStacks: false
    property bool deskSnap: true
    readonly property string desktopDir: {
        var u = String(StandardPaths.writableLocation(
            StandardPaths.DesktopLocation))
        return u.indexOf("file://") === 0 ? u.substring(7) : u }
    function deskPref(key, fallback) {
        var v = ShellPrefs.sharedGet("customize/desktop-view-" + key, "")
        return v === "" || v === undefined || v === null ? fallback : v }
    function saveDeskPref(key, value) {
        ShellPrefs.sharedSet("customize/desktop-view-" + key, value) }
    function refreshDeskView() {
        win.deskIconSize = Math.max(32, Math.min(72,
            Number(win.deskPref("icon-size", 48)) || 48))
        win.deskGridSpacing = Math.max(2, Math.min(32,
            Number(win.deskPref("grid-spacing", 10)) || 10))
        win.deskTextSize = Math.max(9, Math.min(16,
            Number(win.deskPref("text-size", 10)) || 10))
        win.deskLabelRight =
            win.deskPref("label-position", "Bottom") === "Right"
        win.deskShowInfo = win.deskPref("show-info", false) === true
            || win.deskPref("show-info", false) === "true"
        win.deskShowPreview =
            !(win.deskPref("show-preview", true) === false
              || win.deskPref("show-preview", true) === "false")
        win.deskSort = String(win.deskPref("sort", "Name"))
        win.deskStacks = win.deskPref("stacks", false) === true
            || win.deskPref("stacks", false) === "true"
        win.deskSnap = !(win.deskPref("snap", true) === false
            || win.deskPref("snap", true) === "false") }
    function setDeskSort(name) {
        win.deskSort = name; win.saveDeskPref("sort", name) }
    function newDesktopFolder() {
        var taken = {}
        for (var i = 0; i < desktopModel.count; ++i)
            taken[desktopModel.get(i, "fileName")] = true
        var name = "untitled folder", n = 2
        while (taken[name]) name = "untitled folder " + (n++)
        // Quoted single arg: QProcess::splitCommand honours it,
        // so a Desktop path with spaces stays one argument.
        Apps.launchExec('mkdir "' + win.desktopDir + "/" + name + '"') }
    function setDeskTextSize(delta) {
        win.deskTextSize = Math.max(9, Math.min(16,
            win.deskTextSize + delta))
        win.saveDeskPref("text-size", win.deskTextSize) }
    function deskAction(action) {
        if (ShellState.locked) return
        if (action === "new-folder") win.newDesktopFolder()
        else if (action === "get-info") Apps.openPath(win.desktopDir)
        else if (action === "wallpaper")
            Apps.launchExec("glass-settings --pane=Wallpaper")
        else if (action === "widgets") ShellState.toggleWidgets()
        else if (action === "stacks") {
            win.deskStacks = !win.deskStacks
            win.saveDeskPref("stacks", win.deskStacks) }
        else if (action === "clean-up") {
            win.setDeskSort("Name"); win.selectedDesktopItem = "" }
        else if (action === "view-options") win.viewOptionsOpen = true
        else if (action.indexOf("sort:") === 0)
            win.setDeskSort(action.substring(5))
        else if (action === "snap") {
            win.deskSnap = !win.deskSnap
            win.saveDeskPref("snap", win.deskSnap) }
        win.deskCtxOpen = false; win.deskSubMenu = "" }
    readonly property var deskCtxItems: [
        { label: "New Folder", glyph: "folder", action: "new-folder" },
        { sep: true },
        { label: "Get Info", glyph: "info", action: "get-info" },
        { label: "Change Wallpaper\u2026", glyph: "image",
          action: "wallpaper" },
        { label: "Edit Widgets\u2026", glyph: "widgets",
          action: "widgets" },
        { sep: true },
        { label: "Use Stacks", glyph: "grid", action: "stacks",
          checked: win.deskStacks },
        { label: "Sort By", glyph: "sort", submenu: "sort" },
        { label: "Clean Up", glyph: "grid", action: "clean-up" },
        { label: "Clean Up By", glyph: "sort", submenu: "cleanupby" },
        { label: "Show View Options", glyph: "gear",
          action: "view-options" } ]
    readonly property var deskSortItems: [
        { label: "None", glyph: "minus", action: "sort:None",
          checked: win.deskSort === "None" },
        { sep: true },
        { label: "Snap to Grid", glyph: "grid", action: "snap",
          checked: win.deskSnap },
        { sep: true },
        { label: "Name", glyph: "sort", action: "sort:Name",
          checked: win.deskSort === "Name" },
        { label: "Kind", glyph: "file", action: "sort:Kind",
          checked: win.deskSort === "Kind" },
        { label: "Date Modified", glyph: "clock",
          action: "sort:Date Modified",
          checked: win.deskSort === "Date Modified" },
        { label: "Date Added", glyph: "clock", action: "sort:Date Added",
          checked: win.deskSort === "Date Added" },
        { label: "Size", glyph: "sort", action: "sort:Size",
          checked: win.deskSort === "Size" } ]

    property bool stageRecent: true
    property bool stageItems: false
    property bool stageWidgets: false
    readonly property var stageRecents: {
        // Stage off (the default): don't walk the Dock list on
        // every dock change for a strip that is not on screen.
        if (!win.stageOn) return []
        var out = [], list = Apps.dock
        for (var i = 0; i < list.length; ++i)
            if (list[i].recent === true) out.push(list[i])
        return out }
    property string stageClock: ""
    function prefBool(key, fallback) {
        var v = ShellPrefs.sharedGet("customize/" + key, "")
        if (v === "" || v === undefined || v === null) return fallback
        return v === true || v === "true" || v === 1 || v === "1"
    }
    // Art vs prefs split: an appearance flip only changes which
    // picture of the pair shows; re-reading fifteen customize
    // keys (and re-applying the kwinrc park/restore below) on
    // every light/dark toggle was invisible work. Shared-store
    // changes still refresh both (wallpaper choice lives there).
    function refreshArt() {
        win.source = ShellPrefs.wallpaperSource(false, Theme.light, win.qaDir)
        win.fill = ShellPrefs.wallpaperFill(false)
    }
    property bool prefsApplied: false
    property bool holdOption: false
    function refresh() {
        win.refreshArt()
        win.revealMode = String(ShellPrefs.sharedGet(
            "customize/desktop-dock-click-wallpaper-to-reveal-desktop",
            "Always"))
        win.stageOn = win.prefBool(
            "desktop-dock-stage-manager", false)
        win.showDesktopItems = win.prefBool(
            "desktop-dock-show-items-on-desktop", true)
        win.stageRecent = win.prefBool(
            "desktop-dock-show-recent-apps-in-stage-manager", true)
        win.stageItems = win.prefBool(
            "desktop-dock-show-items-in-stage-manager", false)
        win.stageWidgets = win.prefBool(
            "desktop-dock-show-widgets-in-stage-manager", false)
        if (win.stageOn) Apps.refreshRunning()
        // Settings > Trackpad/Mouse gestures (shared customize/*):
        // enforced on the desktop surface, the one place the shell
        // itself receives the gesture (app windows get their own
        // scroll/pinch events; KWin's built-in desktop swipes are
        // not configurable, so these rows govern the shell's).
        // Wheel events do not say how many fingers sent them, so
        // the finger-count choices share one switch: Off on either
        // Swipe-between-full-screen-apps row disables it.
        win.ncGesture = String(ShellPrefs.sharedGet(
            "customize/trackpad-notification-centre",
            "Swipe left from the right edge with two fingers")) !== "Off"
        win.launcherGesture = String(ShellPrefs.sharedGet(
            "customize/trackpad-launchpad",
            "Pinch with thumb and three fingers")) !== "Off"
        win.showDesktopGesture = String(ShellPrefs.sharedGet(
            "customize/trackpad-show-desktop",
            "Spread with thumb and three fingers")) !== "Off"
        win.swipeSpaces = String(ShellPrefs.sharedGet(
            "customize/trackpad-swipe-between-full-screen-apps",
            "Swipe with three fingers")) !== "Off"
            && String(ShellPrefs.sharedGet(
                "customize/mouse-swipe-between-full-screen-apps",
                "Swipe with two fingers")) !== "Off"
        // Settings > Mouse/Trackpad > Smart zoom + Trackpad >
        // Rotate (shared customize/*, live): a double-click /
        // two-finger double-tap on the desktop zooms the picture
        // to that point (again to return), and a two-finger
        // rotate turns the picture with the gesture, springing
        // back on release. Qt does not say whether a double-tap
        // came from mouse or trackpad, so -- like swipeSpaces
        // above -- Off on either Smart zoom row disables it.
        win.smartZoom = win.prefBool("mouse-smart-zoom", true)
            && win.prefBool(
                "trackpad-smart-zoom-double-tap-with-two-fingers",
                true)
        if (!win.smartZoom && win.zoomed) win.setZoom(false, 0, 0)
        win.rotateGesture = win.prefBool("trackpad-rotate", true)
        if (!win.rotateGesture) win.artRotation = 0
        // Settings > Hot Corners > Require modifier key
        // (shared customize/*): System parks KWin's electric
        // borders while the row is on (restores them when off);
        // the corner hover below then fires the saved action
        // only with Option held, on the desktop surface.
        var cornerMod = win.prefBool(
            "hot-corners-require-modifier-key", false)
        // applyHotCornerModifier streams kwinrc once per corner;
        // it only has work when the row flips (or first apply).
        // Running it on every shared-store write (a Settings
        // slider drag fires many) re-read the file five times
        // per write for a state that had not changed.
        if (!win.prefsApplied || cornerMod !== win.cornerModifier)
            System.applyHotCornerModifier()
        win.cornerModifier = cornerMod
        // Settings > Desktop & Dock > Hold Option while
        // dragging to tile: System parks KWin edge tiling
        // while the row is on and enables it only while
        // Option is held (evdev watcher in System, which calls
        // applyHoldOptionTiling itself on the key edge). Same
        // flip-only gate as hot corners above.
        var holdOpt = win.prefBool(
            "desktop-dock-hold-option-while-dragging-to-tile",
            false)
        if (!win.prefsApplied || holdOpt !== win.holdOption)
            System.applyHoldOptionTiling()
        win.holdOption = holdOpt
        win.prefsApplied = true
        win.refreshDeskView()
        win.refreshShuffle()
    }
    property bool ncGesture: true
    property bool launcherGesture: true
    property bool showDesktopGesture: true
    property bool swipeSpaces: true
    property bool smartZoom: true
    property bool rotateGesture: true
    property bool cornerModifier: false
    property double cornerCooldownUntil: 0
    function noteCornerHover(mx, my, modifiers) {
        if (!win.cornerModifier || ShellState.locked) return
        if ((modifiers & Qt.AltModifier) === 0) return
        var now = Date.now()
        if (now < win.cornerCooldownUntil) return
        var corner = mx <= 3 && my <= 3 ? "TopLeft"
            : mx >= win.width - 4 && my <= 3 ? "TopRight"
            : mx <= 3 && my >= win.height - 4 ? "BottomLeft"
            : mx >= win.width - 4 && my >= win.height - 4
              ? "BottomRight" : ""
        if (corner === "") return
        var action = String(ShellPrefs.sharedGet(
            "customize/hot-corners-saved-" + corner, ""))
        if (action === "" || action === "None") return
        win.cornerCooldownUntil = now + 1200
        if (action === "LockScreen") {
            ShellState.requestLock()
        } else if (action === "ShowDesktop") System.showDesktop()
        else if (action === "Overview") System.overview()
        else if (action === "KRunner"
                 || action === "ApplicationLauncher") {
            if (!ShellState.searchOpen) ShellState.toggleSearch()
        }
    }
    property bool zoomed: false
    property real artRotation: 0
    property bool pinchActive: false
    // Smart zoom (above): scale the picture about the tapped
    // point, clamped so its edges never leave the screen.
    function setZoom(on, px, py) {
        win.zoomed = on
        var s = on ? 1.6 : 1
        artWrap.scale = s
        artWrap.x = Math.max(win.width * (1 - s),
                             Math.min(0, px * (1 - s)))
        artWrap.y = Math.max(win.height * (1 - s),
                              Math.min(0, py * (1 - s)))
    }
    property real gestureAccum: 0
    property double gestureCooldownUntil: 0
    function noteDesktopScroll(deltaX, atRightEdge) {
        if (ShellState.locked) return
        var now = Date.now()
        if (now < win.gestureCooldownUntil) return
        win.gestureAccum += deltaX
        if (Math.abs(win.gestureAccum) < 120) return
        var dir = win.gestureAccum > 0 ? 1 : -1
        win.gestureAccum = 0
        win.gestureCooldownUntil = now + 700
        if (atRightEdge && win.ncGesture) {
            if (!ShellState.notificationsOpen)
                ShellState.toggleNotifications()
        } else if (win.swipeSpaces) {
            System.switchDesktop(dir)
        }
    }
    property bool pinchFired: false
    function notePinch(scale) {
        if (ShellState.locked || win.pinchFired) return
        if (scale < 0.78 && win.launcherGesture) {
            win.pinchFired = true
            if (!ShellState.launcherOpen) ShellState.toggleLauncher()
        } else if (scale > 1.28 && win.showDesktopGesture) {
            win.pinchFired = true
            System.showDesktop()
        }
    }
    // Stage strip cells (below) are click targets on a surface
    // that never takes keyboard focus (surfaces.h: wallpaper is
    // KeyboardInteractivityNone), so their non-pointer routes
    // are Accessible press and dwell. DwellArea is the same
    // grammar as MenuBar's: rest 1.2 s to click, >8px move
    // restarts, leaving cancels, once per entry, a physical
    // press supersedes the pause, and nothing fires while
    // locked or after Stage is switched off mid-pause.
    component DwellArea: MouseArea {
        id: dwellArea
        hoverEnabled: true
        cursorShape: Qt.PointingHandCursor
        property bool dwellArmed: true
        signal dwellActivated()
        property real dwellProgress: 0
        property bool dwellDone: false
        property real dwellX: 0
        property real dwellY: 0
        NumberAnimation { id: dwellAnim; target: dwellArea
            property: "dwellProgress"; from: 0; to: 1; duration: Theme.dwellMs
            onFinished: { dwellArea.dwellDone = true
                if (Theme.dwellControl && dwellArea.dwellArmed
                        && !ShellState.locked)
                    dwellArea.dwellActivated() } }
        function dwellStart(x, y) {
            dwellArea.dwellX = x; dwellArea.dwellY = y
            if (Theme.dwellControl && dwellArea.dwellArmed
                    && !dwellArea.dwellDone && !ShellState.locked)
                dwellAnim.restart()
        }
        function dwellCancel() {
            dwellAnim.stop(); dwellArea.dwellProgress = 0
            dwellArea.dwellDone = false
        }
        onDwellArmedChanged: if (!dwellArmed) dwellCancel()
        onPressed: { dwellAnim.stop(); dwellArea.dwellProgress = 0
                     dwellArea.dwellDone = true }
        Connections { target: ShellState
            function onLockedChanged() {
                if (ShellState.locked) dwellArea.dwellCancel() } }
        Connections { target: Theme
            function onDwellControlChanged() {
                if (!Theme.dwellControl) dwellArea.dwellCancel() } }
        HoverHandler {
            onHoveredChanged: {
                if (hovered)
                    dwellArea.dwellStart(point.position.x,
                                         point.position.y)
                else dwellArea.dwellCancel() }
            onPointChanged: {
                if (!hovered || dwellArea.dwellDone) return
                if (!dwellAnim.running
                        || Math.abs(point.position.x
                                    - dwellArea.dwellX) > 8
                        || Math.abs(point.position.y
                                    - dwellArea.dwellY) > 8)
                    dwellArea.dwellStart(point.position.x,
                                         point.position.y) } }
        Rectangle { height: 2; radius: 1; color: Theme.focusRing
            anchors.left: parent.left; anchors.leftMargin: 6
            anchors.bottom: parent.bottom; anchors.bottomMargin: 1
            width: Math.max(0, parent.width - 12)
                   * dwellArea.dwellProgress
            visible: dwellArea.dwellProgress > 0
                     && !dwellArea.dwellDone }
    }
    // Desktop gestures (above): horizontal two-finger scroll on
    // the desktop, pinch in for Launcher, spread for Show
    // Desktop. Ctrl+wheel is how many trackpads report pinch to
    // Qt, so it feeds the same pinch path.
    WheelHandler {
        acceptedModifiers: Qt.NoModifier
        onWheel: event => {
            if (Math.abs(event.angleDelta.x)
                    <= Math.abs(event.angleDelta.y)) return
            win.noteDesktopScroll(event.angleDelta.x,
                                  event.x > win.width - 56)
            event.accepted = true
        } }
    WheelHandler {
        acceptedModifiers: Qt.ControlModifier
        onWheel: event => {
            win.notePinch(event.angleDelta.y > 0 ? 1.35 : 0.7)
            win.pinchFired = false
            event.accepted = true
        } }
    PinchHandler {
        id: pinch
        // PinchHandler scale/rotation are cumulative across
        // gestures, so judge each gesture by its delta from the
        // value at grab time -- absolute thresholds would fire
        // instantly on every gesture after the first.
        property real startScale: 1
        property real startRotation: 0
        onActiveChanged: {
            win.pinchActive = active
            if (active) {
                pinch.startScale = scale
                pinch.startRotation = rotation
            } else {
                win.pinchFired = false
                win.artRotation = 0
            }
        }
        onScaleChanged: if (pinch.startScale > 0)
            win.notePinch(scale / pinch.startScale)
        onRotationChanged: {
            if (!win.rotateGesture || ShellState.locked) return
            win.artRotation = Math.max(-24, Math.min(24,
                rotation - pinch.startRotation))
        }
    }
    MouseArea { anchors.fill: parent
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        hoverEnabled: win.cornerModifier
        onPositionChanged: mouse => win.noteCornerHover(
            mouse.x, mouse.y, mouse.modifiers)
        onClicked: mouse => {
            if (ShellState.locked) return
            if (mouse.button === Qt.RightButton) {
                win.deskMenuPath = ""; win.deskSubMenu = ""
                win.deskMenuX = mouse.x; win.deskMenuY = mouse.y
                win.deskCtxOpen = true
                return
            }
            win.deskCtxOpen = false; win.deskSubMenu = ""
            win.selectedDesktopItem = ""
            if (win.revealMode === "Always"
                    || (win.revealMode === "Only in Stage"
                        && win.stageOn))
                System.showDesktop()
        }
        // Smart zoom (see refresh): the two single clicks above
        // still reveal the desktop first, as on macOS; the
        // double-tap then zooms the picture to the tap point.
        onDoubleClicked: mouse => {
            if (win.smartZoom && !ShellState.locked)
                win.setZoom(!win.zoomed, mouse.x, mouse.y)
        } }
    // Settings > Wallpaper > Shuffle wallpapers + Change picture
    // (shared customize/wallpaper-col-*): rotates the built-in
    // desktop picture on the chosen cadence. A custom picture is
    // never replaced -- shuffle only runs while a built-in is
    // selected. The write goes to the shared store and is
    // confirmed by re-reading it before the surface refreshes.
    readonly property var builtinIds: ["first-light", "abyss",
        "graphite", "aurora-glass", "ember", "glacier"]
    property bool shuffle: false
    property string shuffleCadence: "Every hour"
    function refreshShuffle() {
        var v = ShellPrefs.sharedGet(
            "customize/wallpaper-col-shuffle-wallpapers", "")
        win.shuffle = v === true || v === "true" || v === 1
                      || v === "1"
        win.shuffleCadence = String(ShellPrefs.sharedGet(
            "customize/wallpaper-col-change-picture", "Every hour"))
        // Assign only on change: touching interval/running on
        // every shared-store write restarted the hour/day
        // countdown, so a busy Settings session could starve
        // the shuffle indefinitely.
        var interval = win.shuffleCadence === "Every day"
            ? 24 * 60 * 60 * 1000 : 60 * 60 * 1000
        if (shuffleTimer.interval !== interval)
            shuffleTimer.interval = interval
        var running = win.shuffle
            && win.shuffleCadence !== "At login"
        if (shuffleTimer.running !== running)
            shuffleTimer.running = running
    }
    function rotateWallpaper() {
        if (!win.shuffle) return
        var current = String(ShellPrefs.sharedGet(
            "wallpaper/desktopId", "first-light"))
        if (win.builtinIds.indexOf(current) < 0) return
        var next = current
        while (next === current)
            next = win.builtinIds[Math.floor(
                Math.random() * win.builtinIds.length)]
        ShellPrefs.sharedSet("wallpaper/desktopId", next)
        if (String(ShellPrefs.sharedGet("wallpaper/desktopId", ""))
                === next)
            win.refresh()
    }
    Timer { id: shuffleTimer; repeat: true
            onTriggered: win.rotateWallpaper() }
    Component.onCompleted: {
        win.refresh()
        var qaDesk = ShellPrefs.getString("qa/desktop", "")
        if (qaDesk === "ctx") {
            win.deskMenuX = win.width * 0.55
            win.deskMenuY = 120; win.deskCtxOpen = true
        } else if (qaDesk === "viewoptions")
            win.viewOptionsOpen = true
        // "At login" cadence: one rotation per shell start.
        if (win.shuffle && win.shuffleCadence === "At login")
            win.rotateWallpaper()
    }
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() { win.refresh() } }
    Connections { target: Theme
                  function onLightChanged() { win.refreshArt() } }
    // Procedural fallback: broad architectural folds, luminous shoulder,
    // calm centre — same geometry the shipped art was rendered from.
    // The gradient field stays unrotated/unzoomed behind the
    // picture, so a Rotate gesture reveals it at the corners
    // instead of the bare window colour.
    Rectangle { anchors.fill: parent
        gradient: Gradient {
            GradientStop { position: 0.0
                color: Theme.light ? "#f2e9dd" : "#232a44" }
            GradientStop { position: 0.45
                color: Theme.light ? "#e3d5c8" : "#1a2036" }
            GradientStop { position: 1.0
                color: Theme.light ? "#cfc4d4" : "#10131f" }
        } }
    // Smart zoom scales/translates this wrapper about the tap
    // point (setZoom); Rotate turns the inner item with the
    // gesture and springs back on release. The Stage strip
    // below is outside both -- UI never zooms or rotates.
    Item { id: artWrap
        width: win.width; height: win.height
        transformOrigin: Item.TopLeft
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : 320
            easing.type: Easing.OutCubic } }
        Behavior on x { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : 320
            easing.type: Easing.OutCubic } }
        Behavior on y { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : 320
            easing.type: Easing.OutCubic } }
        Item { id: artRotate
            anchors.fill: parent
            rotation: win.artRotation
            Behavior on rotation { enabled: !win.pinchActive
                NumberAnimation {
                    duration: Theme.reduceMotion ? 0 : 380
                    easing.type: Easing.OutBack } }
    // Loader-built only while the fallback actually shows:
    // a full-screen Canvas FBO sat allocated behind every
    // ready picture for the whole session.
    Loader { anchors.fill: parent
        active: art.status !== Image.Ready
                || win.fill === "fit" || win.fill === "centre"
        sourceComponent: Canvas {
        property bool lightSnapshot: Theme.light
        onLightSnapshotChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            var ctx = getContext("2d"); ctx.reset()
            var pools = [
                { x: 0.16, y: 0.10, r: 0.62, d: "58,74,134", l: "247,227,194", o: 0.55 },
                { x: 0.86, y: 0.22, r: 0.52, d: "91,63,125", l: "232,207,224", o: 0.45 },
                { x: 0.58, y: 0.92, r: 0.68, d: "29,78,110", l: "201,216,232", o: 0.50 },
                { x: 0.30, y: 0.62, r: 0.40, d: "122,74,58", l: "242,215,189", o: 0.34 } ]
            for (var i = 0; i < pools.length; ++i) {
                var p = pools[i]
                var cx = width * p.x, cy = height * p.y
                var r = Math.max(width, height) * p.r
                var g = ctx.createRadialGradient(cx, cy, 0, cx, cy, r)
                var rgb = Theme.light ? p.l : p.d
                g.addColorStop(0, "rgba(" + rgb + "," + p.o + ")")
                g.addColorStop(1, "rgba(" + rgb + ",0)")
                ctx.fillStyle = g
                ctx.fillRect(0, 0, width, height)
            }
        }
    } }
    // AnimatedImage so a GIF/WebP picture actually animates;
    // Accessibility > Auto-play animated images gates playback
    // (off = first frame, still shown).
    AnimatedImage { id: art; anchors.fill: parent
        asynchronous: true; cache: false
        // Nobody sees the desktop while locked (the lock screen
        // has its own picture): decoding GIF/WebP frames behind
        // it is pure battery. Resume on unlock.
        playing: Theme.autoPlayAnimated && !ShellState.locked
        // Decode at display size, not the picture's native size:
        // a 6K photo as wallpaper otherwise holds a 6K pixmap.
        sourceSize.width: Math.ceil(Math.max(win.width, win.height) / 64) * 64
        source: win.source
        fillMode: win.fill === "fit" ? Image.PreserveAspectFit
                : win.fill === "stretch" ? Image.Stretch
                : win.fill === "centre" ? Image.Pad
                : Image.PreserveAspectCrop
    }
        }
    }
    // Stage glass rect: the strip is the one floating glass
    // surface that published nothing, so its edge could not
    // refract like every other shell plate. Published under
    // its own stem with claimIdentity false -- Stage coexists
    // with the top-right overlays and must never steal their
    // identity marker -- and tracked through the entrance/
    // exit spring and height changes (Theme.rectTrackMs
    // grammar), releasing with an empty publish once the
    // exit fade is actually done.
    function publishStageRects() {
        if (!win.stageOn && stageStrip.opacity <= 0.01) return
        var p = stageStrip.mapToItem(null, 0, 0)
        var q = stageStrip.mapToItem(null, stageStrip.width,
                                     stageStrip.height)
        ShellPrefs.publishGlassRects("stage",
            [[p.x, p.y, q.x - p.x, q.y - p.y,
              stageStrip.radius * (q.x - p.x)
              / stageStrip.width]], false)
    }
    property int stageRectTicks: 0
    function trackStageRects() {
        win.stageRectTicks = Theme.rectTrackTicks
        stageRectTimer.restart() }
    Timer { id: stageRectTimer; interval: Theme.rectTrackMs
            repeat: true
            onTriggered: { win.publishStageRects()
                           if (--win.stageRectTicks <= 0) { stop()
                               if (!win.stageOn
                                       || ShellState.locked)
                                   ShellPrefs.publishGlassRects(
                                       "stage", [], false) } } }
    onStageOnChanged: { win.publishStageRects()
                        win.trackStageRects() }
    Connections { target: ShellState
                  function onLockedChanged() {
                      win.trackStageRects() } }
    // Stage strip (see stageOn above): recent apps launch on
    // click, items open Downloads/Trash, the widget card shows
    // the real clock/battery and opens the Widgets panel.
    // Sections appear only while their Settings check is on;
    // with every section off the strip says so instead of
    // vanishing while Stage itself is on.
    // Minute-aligned: hh:mm changes once a minute, so wake on
    // the boundary instead of polling every 20 s (3x the wakeups
    // for the same text, and up to 20 s late at the flip).
    Timer { id: stageClockTimer; repeat: true
            running: win.stageOn && win.stageWidgets && !ShellState.locked
            triggeredOnStart: true
            onTriggered: { var now = new Date()
                           win.stageClock = Qt.formatDateTime(
                               now, "hh:mm")
                           interval = 60000
                               - (now.getSeconds() * 1000
                                  + now.getMilliseconds()) + 50 } }
    Rectangle { id: stageStrip
        // Entrance/exit: slide+scale from the left edge with
        // the panel spring grammar; visible through the exit
        // (visible: stageOn cut the fade-out dead) and hidden
        // while locked, so recent apps never sit under the
        // lock surface waiting to reappear.
        visible: win.stageOn || opacity > 0.01
        anchors.left: parent.left; anchors.leftMargin: 12
        anchors.verticalCenter: parent.verticalCenter
        width: 84; radius: Theme.windowRadius
        // Cap by the desktop height (menu bar + Dock reserve):
        // a long recents list centred itself off both screen
        // edges with the end cells unreachable. The column
        // scrolls inside the cap.
        height: Math.min(stageCol.implicitHeight + 24,
                         Math.max(180, win.height - 128))
        Behavior on height { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.25 } }
        onHeightChanged: win.trackStageRects()
        onYChanged: win.trackStageRects()
        color: Theme.glassStrong
        border.color: Theme.hairline; border.width: 1
        opacity: win.stageOn && !ShellState.locked ? 1 : 0
        scale: win.stageOn && !ShellState.locked ? 1 : 0.96
        transformOrigin: Item.Left
        transform: Translate {
            x: win.stageOn && !ShellState.locked ? 0 : -18
            Behavior on x { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springPanel
                damping: Theme.springDamping; epsilon: 0.1 } } }
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? 0
                : win.stageOn ? Theme.panelInMs : Theme.panelOutMs
            easing.type: Easing.OutCubic } }
        Behavior on scale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.002 } }
        Flickable { id: stageFlick; anchors.fill: parent
            anchors.margins: 12; clip: true
            boundsBehavior: Flickable.StopAtBounds
            contentHeight: stageCol.implicitHeight
        Column { id: stageCol
            width: stageFlick.width
            spacing: 10
            Text { width: parent.width; text: qsTr("Stage")
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.caption; font.bold: true
                   horizontalAlignment: Text.AlignHCenter }
            Text { width: parent.width
                   visible: !win.stageRecent && !win.stageItems
                            && !win.stageWidgets
                   text: qsTr("Nothing shown — turn on recent apps, items or widgets in Settings.")
                   wrapMode: Text.WordWrap
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.caption
                   horizontalAlignment: Text.AlignHCenter }
            Column { width: parent.width; spacing: 8
                visible: win.stageRecent
                Text { width: parent.width
                       visible: win.stageRecents.length === 0
                       text: qsTr("No recent apps yet")
                       wrapMode: Text.WordWrap
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.caption
                       horizontalAlignment: Text.AlignHCenter }
                Repeater { model: win.stageRecents
                    delegate: Item { id: stageApp
                        required property var modelData
                        width: stageCol.width
                        height: stageAppCol.implicitHeight
                        Column { id: stageAppCol
                            anchors.fill: parent; spacing: 2
                            Item { width: 40; height: 40
                                anchors.horizontalCenter:
                                    parent.horizontalCenter
                                // Broken/missing icon: initial
                                // plate, never an empty slot
                                // (Launcher/Dock parity).
                                Rectangle { anchors.fill: parent
                                    radius: Theme.radiusMedia
                                    color: Theme.off
                                    visible: stageIcon.status
                                             !== Image.Ready
                                    Text { anchors.centerIn: parent
                                        text: stageApp.modelData.name
                                              .charAt(0).toUpperCase()
                                        color: Theme.text
                                        font.family: Theme.font
                                        font.pixelSize: Theme.title3
                                        font.bold: true } }
                                Image { id: stageIcon
                                    anchors.fill: parent
                                    source: stageApp.modelData.icon
                                        ? "file://"
                                          + stageApp.modelData.icon : ""
                                    sourceSize.width: 80
                                    sourceSize.height: 80
                                    asynchronous: true
                                    visible: status === Image.Ready } }
                            Text { width: parent.width
                                   Accessible.ignored: true
                                   text: stageApp.modelData.name
                                   elide: Text.ElideRight
                                   color: Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.caption
                                   horizontalAlignment:
                                       Text.AlignHCenter } }
                        Rectangle { anchors.fill: parent; radius: Theme.radiusMedia
                            color: Theme.cardHover
                            opacity: stageAppArea.containsMouse
                                     && !ShellState.locked ? 1 : 0
                            Behavior on opacity { NumberAnimation {
                                duration: Theme.reduceMotion
                                          ? 0 : Theme.fadeMs } } }
                        DwellArea { id: stageAppArea
                            anchors.fill: parent
                            dwellArmed: win.stageOn
                            onClicked: if (!ShellState.locked)
                                Apps.launchExec(
                                    stageApp.modelData.exec)
                            onDwellActivated: Apps.launchExec(
                                stageApp.modelData.exec) }
                        Accessible.role: Accessible.Button
                        Accessible.name: stageApp.modelData.name
                        Accessible.description: qsTr("Recent app")
                        Accessible.onPressAction:
                            if (!ShellState.locked)
                                Apps.launchExec(
                                    stageApp.modelData.exec) } } }
            Column { width: parent.width; spacing: 8
                visible: win.stageItems
                Repeater { model: ["Downloads", "Trash"]
                    delegate: Item { id: stageItem
                        required property string modelData
                        width: stageCol.width
                        height: stageItemCol.implicitHeight
                        Column { id: stageItemCol
                            anchors.fill: parent; spacing: 2
                            GlassUI.GlassIcon {
                                anchors.horizontalCenter:
                                    parent.horizontalCenter
                                name: stageItem.modelData === "Trash"
                                      ? "trash" : "download"
                                width: 28; height: 28
                                color: Theme.text }
                            Text { width: parent.width
                                   Accessible.ignored: true
                                   text: stageItem.modelData
                                         === "Trash"
                                         && !Apps.trashEmpty
                                       ? qsTr("Trash (%1)").arg(
                                             Apps.trashCount)
                                       : stageItem.modelData
                                   elide: Text.ElideRight
                                   color: Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.caption
                                   horizontalAlignment:
                                       Text.AlignHCenter } }
                        Rectangle { anchors.fill: parent; radius: Theme.radiusMedia
                            color: Theme.cardHover
                            opacity: stageItemArea.containsMouse
                                     && !ShellState.locked ? 1 : 0
                            Behavior on opacity { NumberAnimation {
                                duration: Theme.reduceMotion
                                          ? 0 : Theme.fadeMs } } }
                        DwellArea { id: stageItemArea
                            anchors.fill: parent
                            dwellArmed: win.stageOn
                            onClicked: if (!ShellState.locked)
                                stageItem.activate()
                            onDwellActivated: stageItem.activate() }
                        function activate() {
                            if (stageItem.modelData === "Trash")
                                Apps.openTrash()
                            else Apps.openDownloads()
                        }
                        Accessible.role: Accessible.Button
                        Accessible.name: stageItem.modelData === "Trash"
                            && !Apps.trashEmpty
                            ? qsTr("Trash, %1 items").arg(Apps.trashCount)
                            : stageItem.modelData
                        Accessible.onPressAction:
                            if (!ShellState.locked) stageItem.activate()
                        } } }
            Item { id: stageWidget
                width: parent.width
                height: stageWidgetCol.implicitHeight
                visible: win.stageWidgets
                Column { id: stageWidgetCol
                    anchors.fill: parent; spacing: 2
                    Text { width: parent.width
                           Accessible.ignored: true
                           text: win.stageClock
                           color: Theme.text
                           font.family: Theme.font
                           font.pixelSize: Theme.title3
                           font.bold: true
                           horizontalAlignment: Text.AlignHCenter }
                    Text { width: parent.width
                           Accessible.ignored: true
                           text: System.battery >= 0
                               ? qsTr("Battery %1%").arg(
                                     System.battery)
                               : qsTr("Mains power")
                           color: Theme.muted
                           font.family: Theme.font
                           font.pixelSize: Theme.caption
                           horizontalAlignment: Text.AlignHCenter } }
                Rectangle { anchors.fill: parent; radius: Theme.radiusMedia
                    color: Theme.cardHover
                    opacity: stageWidgetArea.containsMouse
                             && !ShellState.locked ? 1 : 0
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.reduceMotion
                                  ? 0 : Theme.fadeMs } } }
                DwellArea { id: stageWidgetArea
                    anchors.fill: parent
                    dwellArmed: win.stageOn && win.stageWidgets
                    onClicked: if (!ShellState.locked)
                        ShellState.toggleWidgets()
                    onDwellActivated: ShellState.toggleWidgets() }
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Widgets")
                Accessible.description: (win.stageClock !== ""
                    ? win.stageClock + ", " : "")
                    + (System.battery >= 0
                       ? qsTr("Battery %1%").arg(System.battery)
                       : qsTr("Mains power"))
                Accessible.onPressAction:
                    if (!ShellState.locked)
                        ShellState.toggleWidgets() }
        }
        }
        GlassScrollBar { target: stageFlick
            anchors.right: parent.right; anchors.rightMargin: 2
            anchors.top: parent.top; anchors.topMargin: 12
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 12 }
    }

    // Desktop icons (video 08:40-31:14): real ~/Desktop items,
    // right-edge column under the menu bar, icon + label below,
    // click selects (blue label pill, white text), double-click
    // opens. Lives on the background surface so windows cover
    // it like macOS; hidden while locked.
    FolderListModel { id: desktopModel
        folder: StandardPaths.writableLocation(
                    StandardPaths.DesktopLocation)
        showDirs: true; showFiles: true; showHidden: false
        // Stacks groups by kind; otherwise the Sort By choice.
        sortField: win.deskStacks ? FolderListModel.Type
            : win.deskSort === "Kind" ? FolderListModel.Type
            : win.deskSort === "Date Modified"
              || win.deskSort === "Date Added" ? FolderListModel.Time
            : win.deskSort === "Size" ? FolderListModel.Size
            : win.deskSort === "None" ? FolderListModel.Unsorted
            : FolderListModel.Name }
    Grid { id: desktopIcons
        visible: win.showDesktopItems && !ShellState.locked
        anchors.right: parent.right; anchors.rightMargin: 14
        anchors.top: parent.top; anchors.topMargin: 40
        height: Math.max(96, win.height - 150)
        flow: Grid.TopToBottom
        rows: Math.max(1, Math.floor(
            height / (win.deskIconSize + 42 + win.deskGridSpacing)))
        layoutDirection: Qt.RightToLeft
        rowSpacing: win.deskGridSpacing
        columnSpacing: Math.max(2, win.deskGridSpacing - 4)
        Repeater { model: desktopModel
            delegate: Item { id: deskItem
                required property string fileName
                required property string filePath
                required property url fileUrl
                required property bool fileIsDir
                required property string fileSuffix
                width: win.deskLabelRight ? 168 : 88
                height: win.deskLabelRight
                    ? Math.max(win.deskIconSize, 44)
                    : win.deskIconSize + 40
                readonly property bool selected:
                    win.selectedDesktopItem === deskItem.filePath
                readonly property bool isImage: win.deskShowPreview
                    && ["png","jpg","jpeg","webp","gif","bmp"]
                        .indexOf(deskItem.fileSuffix.toLowerCase()) >= 0
                required property var fileSize
                required property var fileModified
                Item { anchors.fill: parent
                    Item { id: deskIconBox
                           width: win.deskIconSize
                           height: win.deskIconSize
                           x: win.deskLabelRight ? 0
                              : (parent.width - width) / 2
                           y: win.deskLabelRight
                              ? (parent.height - height) / 2 : 0
                        Image { anchors.fill: parent
                            visible: deskItem.isImage
                            source: deskItem.isImage
                                    ? deskItem.fileUrl : ""
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true; cache: false
                            sourceSize.width: 96
                            sourceSize.height: 96 }
                        Image { id: deskIcon; anchors.fill: parent
                            visible: !deskItem.isImage
                                     && status === Image.Ready
                            source: { var r = Apps.resolveIconName(
                                deskItem.fileIsDir ? "folder"
                                                   : "text-x-generic")
                                return r !== "" ? "file://" + r : "" }
                            asynchronous: true
                            sourceSize.width: 96
                            sourceSize.height: 96 }
                        GlassUI.GlassIcon {
                            anchors.centerIn: parent
                            visible: !deskItem.isImage
                                     && deskIcon.status !== Image.Ready
                            name: deskItem.fileIsDir ? "folder"
                                                     : "file"
                            width: win.deskIconSize - 4
                            height: win.deskIconSize - 4
                            color: "white" } }
                    Rectangle { id: deskLabelPill; radius: 5
                        x: win.deskLabelRight
                           ? win.deskIconSize + 6
                           : (parent.width - width) / 2
                        y: win.deskLabelRight
                           ? (parent.height - height) / 2
                             - (win.deskShowInfo ? 7 : 0)
                           : win.deskIconSize + 3
                        width: Math.min(win.deskLabelRight
                                        ? parent.width
                                          - win.deskIconSize - 6
                                        : parent.width,
                                        deskLabel.implicitWidth + 10)
                        height: deskLabel.implicitHeight + 4
                        color: deskItem.selected ? Theme.accent
                                                 : "transparent"
                        Text { id: deskLabel
                            anchors.centerIn: parent
                            width: Math.min(implicitWidth,
                                            win.deskLabelRight
                                            ? 104 : 74)
                            text: deskItem.fileName
                            elide: Text.ElideMiddle
                            maximumLineCount: 2
                            wrapMode: Text.Wrap
                            horizontalAlignment: win.deskLabelRight
                                ? Text.AlignLeft : Text.AlignHCenter
                            color: "white"
                            style: Text.Raised
                            styleColor: Qt.rgba(0, 0, 0, 0.55)
                            font.family: Theme.font
                            font.pixelSize: win.deskTextSize } }
                    Text { visible: win.deskShowInfo
                           x: win.deskLabelRight
                              ? deskLabelPill.x + 5
                              : (parent.width - width) / 2
                           y: deskLabelPill.y
                              + deskLabelPill.height + 1
                           text: deskItem.fileIsDir ? "Folder"
                               : Math.max(1, Math.round(
                                     Number(deskItem.fileSize) / 1024))
                                 + " KB"
                           color: "white"
                           style: Text.Raised
                           styleColor: Qt.rgba(0, 0, 0, 0.55)
                           font.family: Theme.font
                           font.pixelSize: Math.max(8, win.deskTextSize - 1) } }
                Accessible.role: Accessible.Button
                Accessible.name: deskItem.fileName
                Accessible.description: deskItem.fileIsDir
                    ? qsTr("Folder on the desktop. Press to open.")
                    : qsTr("File on the desktop. Press to open.")
                Accessible.onPressAction:
                    if (!ShellState.locked)
                        Apps.openPath(deskItem.filePath)
                MouseArea { anchors.fill: parent
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: mouse => {
                        win.selectedDesktopItem = deskItem.filePath
                        if (mouse.button === Qt.RightButton
                                && !ShellState.locked) {
                            var pt = deskItem.mapToItem(null,
                                                        mouse.x, mouse.y)
                            win.deskCtxOpen = false
                            win.deskMenuPath = deskItem.filePath
                            win.deskMenuName = deskItem.fileName
                            win.deskMenuX = pt.x; win.deskMenuY = pt.y
                        } else win.deskMenuPath = "" }
                    onDoubleClicked: if (!ShellState.locked)
                        Apps.openPath(deskItem.filePath) } } }
        // Context menu: Open / Move to Trash (recoverable).
        MouseArea { anchors.fill: parent; z: 40
            visible: win.deskMenuPath !== ""
            onClicked: win.deskMenuPath = "" }
        GlassPanel { z: 41; visible: win.deskMenuPath !== ""
            width: 220; height: deskMenuCol.implicitHeight + 12
            radius: Theme.radiusMenu; color: Theme.glassStrong
            x: Math.max(6, Math.min(win.deskMenuX - width,
                                    win.width - width - 6))
            y: Math.max(34, Math.min(win.deskMenuY,
                                     win.height - height - 6))
            Column { id: deskMenuCol; anchors.fill: parent
                     anchors.margins: 6; spacing: 0
                Repeater { model: [
                    { label: "Open", action: "open", glyph: "folder-open" },
                    { label: "Move to Trash", action: "trash",
                      glyph: "trash" } ]
                    Item { required property var modelData
                        width: deskMenuCol.width; height: 28
                        Accessible.role: Accessible.MenuItem
                        Accessible.name: modelData.label + " "
                                         + win.deskMenuName
                        Accessible.onPressAction: deskRow.activate()
                        Rectangle { id: deskRowBg; anchors.fill: parent
                            radius: Theme.radiusChip
                            color: deskHover.hovered
                                   ? Theme.accent : "transparent" }
                        HoverHandler { id: deskHover }
                        GlassUI.GlassIcon { anchors.left: parent.left
                            anchors.leftMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            name: modelData.glyph; width: 15; height: 15
                            color: deskHover.hovered ? "white" : Theme.text }
                        Text { anchors.left: parent.left
                               anchors.leftMargin: 31
                               anchors.verticalCenter: parent.verticalCenter
                               text: modelData.label
                               color: deskHover.hovered
                                      ? "white" : Theme.text
                               font.family: Theme.font
                               font.pixelSize: Theme.fontSize }
                        MouseArea { id: deskRow; anchors.fill: parent
                            function activate() {
                                var p = win.deskMenuPath
                                win.deskMenuPath = ""
                                if (p === "" || ShellState.locked) return
                                if (modelData.action === "open")
                                    Apps.openPath(p)
                                else if (Apps.moveToTrash(p))
                                    win.selectedDesktopItem = "" }
                            onClicked: activate() } } } } }
    }
    // ---- Empty-desktop context menu (round 2 B A2) ----
    // Frosted menu at the cursor, glyph every row, accent
    // hover pill inverts glyph+text, separators, submenus
    // overlap the parent slightly and top-align to their row.
    component DeskMenuRow: Item {
        required property var modelData
        width: parent ? parent.width : 220
        height: modelData.sep ? 9 : 27
        Accessible.role: modelData.sep ? Accessible.NoRole
                                       : Accessible.MenuItem
        Accessible.name: modelData.label || ""
        Accessible.checked: modelData.checked === true
        Accessible.onPressAction: rowArea.activate()
        Rectangle { anchors.centerIn: parent
            width: parent.width - 16; height: 1
            color: Theme.hairline; visible: modelData.sep === true }
        Rectangle { anchors.fill: parent; radius: 7
            color: rowHover.hovered && !modelData.sep
                   ? Theme.accent : "transparent" }
        HoverHandler { id: rowHover
            onHoveredChanged: if (hovered && !modelData.sep)
                win.deskSubMenu = modelData.submenu || "" }
        GlassUI.GlassIcon { visible: !modelData.sep
            anchors.left: parent.left; anchors.leftMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            name: modelData.glyph || "more"; width: 15; height: 15
            color: rowHover.hovered ? "white" : Theme.text }
        GlassUI.GlassIcon { visible: modelData.checked === true
            anchors.left: parent.left; anchors.leftMargin: 24
            anchors.verticalCenter: parent.verticalCenter
            name: "check"; width: 11; height: 11
            color: rowHover.hovered ? "white" : Theme.accent }
        Text { visible: !modelData.sep
            anchors.left: parent.left; anchors.leftMargin: 40
            anchors.right: parent.right; anchors.rightMargin: 24
            anchors.verticalCenter: parent.verticalCenter
            elide: Text.ElideRight; text: modelData.label || ""
            color: rowHover.hovered ? "white" : Theme.text
            font.family: Theme.font; font.pixelSize: Theme.fontSize }
        GlassUI.GlassIcon { visible: !!modelData.submenu
            anchors.right: parent.right; anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            name: "chevron-right"; width: 12; height: 12
            color: rowHover.hovered ? "white" : Theme.muted }
        MouseArea { id: rowArea; anchors.fill: parent
            enabled: !modelData.sep
            function activate() {
                if (modelData.submenu) {
                    win.deskSubMenu = modelData.submenu; return }
                win.deskAction(modelData.action) }
            onClicked: activate() } }
    MouseArea { anchors.fill: parent; z: 42
        visible: win.deskCtxOpen
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            if (mouse.button === Qt.RightButton) {
                win.deskMenuX = mouse.x; win.deskMenuY = mouse.y
                win.deskSubMenu = ""
            } else { win.deskCtxOpen = false; win.deskSubMenu = "" } } }
    GlassPanel { id: deskCtx; z: 43; visible: win.deskCtxOpen
        width: 232; height: deskCtxCol.implicitHeight + 12
        radius: Theme.radiusMenu; color: Theme.glassStrong
        x: Math.max(6, Math.min(win.deskMenuX, win.width - width - 6))
        y: Math.max(34, Math.min(win.deskMenuY,
                                 win.height - height - 6))
        Column { id: deskCtxCol; anchors.fill: parent
                 anchors.margins: 6; spacing: 0
            Repeater { model: win.deskCtxItems
                DeskMenuRow { } } } }
    GlassPanel { z: 44; visible: win.deskCtxOpen
                                 && win.deskSubMenu !== ""
        width: 220; height: deskSubCol.implicitHeight + 12
        radius: Theme.radiusMenu; color: Theme.glassStrong
        x: deskCtx.x + deskCtx.width - 4 + width <= win.width - 6
           ? deskCtx.x + deskCtx.width - 4
           : Math.max(6, deskCtx.x - width + 4)
        y: Math.max(34, Math.min(
            deskCtx.y + (win.deskSubMenu === "sort" ? 150 : 204),
            win.height - height - 6))
        Column { id: deskSubCol; anchors.fill: parent
                 anchors.margins: 6; spacing: 0
            Repeater { model: win.deskSortItems
                DeskMenuRow { } } } }

    // ---- View Options inspector (round 2 B A2) ----
    // Free-floating non-modal panel, title + close dot, popup
    // fields / sliders / stepper / radios / checkboxes, all
    // live on the desktop icons and persisted.
    component DeskSlider: Item {
        property string label: ""
        property int value: 0
        property int minValue: 0
        property int maxValue: 100
        signal moved(int v)
        width: parent ? parent.width : 220; height: 34
        Text { text: label; color: Theme.text
               font.family: Theme.font; font.pixelSize: Theme.callout }
        Rectangle { id: track; anchors.bottom: parent.bottom
            width: parent.width; height: 4; radius: 2
            color: Theme.off
            Rectangle { height: parent.height; radius: 2
                color: Theme.accent
                width: parent.width * (value - minValue)
                       / Math.max(1, maxValue - minValue) }
            Rectangle { width: 16; height: 16; radius: 8
                color: "white"; border.color: Theme.hairline
                border.width: 1; anchors.verticalCenter: parent.verticalCenter
                x: parent.width * (value - minValue)
                   / Math.max(1, maxValue - minValue) - 8 }
            MouseArea { anchors.fill: parent; anchors.margins: -8
                onPressed: mouse => dragTo(mouse.x)
                onPositionChanged: mouse => { if (pressed) dragTo(mouse.x) }
                function dragTo(mx) {
                    var f = Math.max(0, Math.min(1,
                        (mx - 8) / Math.max(1, track.width)))
                    moved(Math.round(minValue
                          + f * (maxValue - minValue))) } } } }
    GlassPanel { id: viewOpts; z: 45; visible: win.viewOptionsOpen
        width: 252; height: 356
        radius: 12; color: Theme.glassStrong
        x: Math.max(6, win.width - width - 24); y: 44
        Column { id: viewOptsCol
                 anchors.left: parent.left; anchors.right: parent.right
                 anchors.top: parent.top; anchors.margins: 14
                 spacing: 10
            Item { width: parent.width; height: 20
                Rectangle { width: 12; height: 12; radius: 6
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.muted
                    Accessible.role: Accessible.Button
                    Accessible.name: "Close View Options"
                    Accessible.onPressAction: win.viewOptionsOpen = false
                    MouseArea { anchors.fill: parent; anchors.margins: -6
                        onClicked: win.viewOptionsOpen = false } }
                Text { anchors.centerIn: parent; text: "Desktop"
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: Theme.fontSize; font.bold: true } }
            Row { width: parent.width; spacing: 8
                Text { text: "Stack By"; width: 76; color: Theme.text
                       anchors.verticalCenter: parent.verticalCenter
                       font.family: Theme.font
                       font.pixelSize: Theme.callout }
                Rectangle { width: parent.width - 84; height: 26
                    radius: 8; color: Theme.card
                    border.color: Theme.hairline; border.width: 1
                    Accessible.role: Accessible.Button
                    Accessible.name: "Stack by "
                        + (win.deskStacks ? "Kind" : "None")
                    Accessible.onPressAction: stackArea.activate()
                    Text { anchors.left: parent.left
                           anchors.leftMargin: 10
                           anchors.verticalCenter: parent.verticalCenter
                           text: win.deskStacks ? "Kind" : "None"
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.callout }
                    GlassUI.GlassIcon { anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        name: "chevron-down"; width: 11; height: 11
                        color: Theme.muted }
                    MouseArea { id: stackArea; anchors.fill: parent
                        function activate() {
                            win.deskStacks = !win.deskStacks
                            win.saveDeskPref("stacks", win.deskStacks) }
                        onClicked: activate() } } }
            Row { width: parent.width; spacing: 8
                Text { text: "Sort By"; width: 76; color: Theme.text
                       anchors.verticalCenter: parent.verticalCenter
                       font.family: Theme.font
                       font.pixelSize: Theme.callout }
                Rectangle { width: parent.width - 84; height: 26
                    radius: 8; color: Theme.card
                    border.color: Theme.hairline; border.width: 1
                    Accessible.role: Accessible.Button
                    Accessible.name: "Sort by " + win.deskSort
                    Accessible.onPressAction: sortArea.activate()
                    Text { anchors.left: parent.left
                           anchors.leftMargin: 10
                           anchors.verticalCenter: parent.verticalCenter
                           text: win.deskSort; color: Theme.text
                           font.family: Theme.font
                           font.pixelSize: Theme.callout }
                    GlassUI.GlassIcon { anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        name: "chevron-down"; width: 11; height: 11
                        color: Theme.muted }
                    MouseArea { id: sortArea; anchors.fill: parent
                        function activate() {
                            var opts = ["None", "Name", "Kind",
                                        "Date Modified", "Size"]
                            var i = opts.indexOf(win.deskSort)
                            win.setDeskSort(opts[(i + 1) % opts.length]) }
                        onClicked: activate() } } }
            DeskSlider { label: "Icon size"
                value: win.deskIconSize; minValue: 32; maxValue: 72
                onMoved: v => { win.deskIconSize = v
                                win.saveDeskPref("icon-size", v) } }
            DeskSlider { label: "Grid spacing"
                value: win.deskGridSpacing; minValue: 2; maxValue: 32
                onMoved: v => { win.deskGridSpacing = v
                                win.saveDeskPref("grid-spacing", v) } }
            Row { width: parent.width; spacing: 8
                Text { text: "Text size"; width: 76; color: Theme.text
                       anchors.verticalCenter: parent.verticalCenter
                       font.family: Theme.font
                       font.pixelSize: Theme.callout }
                Rectangle { width: 64; height: 26; radius: 8
                    color: Theme.card; border.color: Theme.hairline
                    border.width: 1
                    Text { anchors.centerIn: parent
                           text: win.deskTextSize; color: Theme.text
                           font.family: Theme.font
                           font.pixelSize: Theme.callout } }
                Rectangle { width: 26; height: 26; radius: 8
                    color: Theme.card; border.color: Theme.hairline
                    border.width: 1
                    Accessible.role: Accessible.Button
                    Accessible.name: "Smaller text"
                    Accessible.onPressAction: win.setDeskTextSize(-1)
                    Text { anchors.centerIn: parent; text: "\u2212"
                           color: Theme.text; font.family: Theme.font }
                    MouseArea { anchors.fill: parent
                        onClicked: win.setDeskTextSize(-1) } }
                Rectangle { width: 26; height: 26; radius: 8
                    color: Theme.card; border.color: Theme.hairline
                    border.width: 1
                    Accessible.role: Accessible.Button
                    Accessible.name: "Larger text"
                    Accessible.onPressAction: win.setDeskTextSize(1)
                    Text { anchors.centerIn: parent; text: "+"
                           color: Theme.text; font.family: Theme.font }
                    MouseArea { anchors.fill: parent
                        onClicked: win.setDeskTextSize(1) } } }
            Text { text: "Label position"; color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.callout }
            Row { spacing: 16
                Repeater { model: ["Bottom", "Right"]
                    Item { required property string modelData
                        width: radioRow.implicitWidth; height: 20
                    Row { id: radioRow; spacing: 6
                        Rectangle { width: 16; height: 16; radius: 8
                            anchors.verticalCenter: parent.verticalCenter
                            color: "transparent"
                            border.color: Theme.muted; border.width: 1
                            Rectangle { anchors.centerIn: parent
                                width: 8; height: 8; radius: 4
                                color: Theme.accent
                                visible: (modelData === "Right")
                                         === win.deskLabelRight } }
                        Text { text: modelData; color: Theme.text
                               anchors.verticalCenter: parent.verticalCenter
                               font.family: Theme.font
                               font.pixelSize: Theme.callout }
                        MouseArea { anchors.fill: parent
                            Accessible.role: Accessible.RadioButton
                            Accessible.name: "Label position " + modelData
                            Accessible.checked: (modelData === "Right")
                                                === win.deskLabelRight
                            onClicked: {
                                win.deskLabelRight = modelData === "Right"
                                win.saveDeskPref("label-position",
                                                 modelData) } } } } } }
            Repeater { model: [
                    { label: "Show item info", key: "show-info" },
                    { label: "Show icon preview", key: "show-preview" } ]
                Item { required property var modelData
                    width: checkRow.implicitWidth; height: 20
                    readonly property bool on: modelData.key === "show-info"
                        ? win.deskShowInfo : win.deskShowPreview
                Row { id: checkRow; spacing: 8
                    Rectangle { width: 16; height: 16; radius: 4
                        anchors.verticalCenter: parent.verticalCenter
                        color: checkRow.parent.on ? Theme.accent : "transparent"
                        border.color: Theme.muted; border.width: 1
                        GlassUI.GlassIcon { anchors.centerIn: parent
                            visible: checkRow.parent.on
                            name: "check"; width: 11; height: 11
                            color: "white" } }
                    Text { text: modelData.label; color: Theme.text
                           anchors.verticalCenter: parent.verticalCenter
                           font.family: Theme.font
                           font.pixelSize: Theme.callout }
                    MouseArea { anchors.fill: parent
                        Accessible.role: Accessible.CheckBox
                        Accessible.name: modelData.label
                        Accessible.checked: checkRow.parent.on
                        onClicked: {
                            if (modelData.key === "show-info") {
                                win.deskShowInfo = !win.deskShowInfo
                                win.saveDeskPref("show-info",
                                                 win.deskShowInfo)
                            } else {
                                win.deskShowPreview = !win.deskShowPreview
                                win.saveDeskPref("show-preview",
                                                 win.deskShowPreview) } } } } } }
        } }

}
