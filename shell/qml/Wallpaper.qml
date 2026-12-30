// NO pragma ComponentBehavior: Bound here (GlassWindow/GlassIcon
// trap, glass-ui bdc695f): on Qt 6.4 a Loader cannot instantiate
// ANY bound sourceComponent -- "Cannot instantiate bound
// component outside its creation context", item stays null.
// Under Bound the procedural fallback-art Canvas behind
// a not-ready/fit/centre picture silently never existed. Unbound, Loader captures of id.*
// work and delegates' required modelData/index still bind.
// Accesses stay id-qualified; the captures are what qmllint
// calls unqualified without Bound, so silence only that check.
// qmllint disable unqualified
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
    // Settings > Desktop & Dock > Stage (shared customize/*,
    // live): the strip itself is its own layer surface now
    // (Main.qml StageStrip, above this background surface so
    // the glass effect can refract it; app windows still cover
    // it like desktop widgets). Wallpaper only needs the bool
    // for Click-wallpaper-to-reveal "Only in Stage" above.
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
    // Single overlay owner (ShellState, Dec 23 crash family):
    // desktop context (empty-desktop + item menu) claims
    // "desktop" ownership, closing top-bar menu / panel / Dock
    // context first; another overlay claiming closes these.
    // Desktop right-click used to open this menu while the
    // top-bar dropdown stayed live -- the reported crash.
    function _syncDesktopOverlay() {
        if (win.deskCtxOpen || win.deskMenuPath !== "")
            ShellState.claimOverlay("desktop")
        else ShellState.releaseOverlay("desktop")
    }
    onDeskCtxOpenChanged: win._syncDesktopOverlay()
    onDeskMenuPathChanged: win._syncDesktopOverlay()
    function closeDesktopMenus() {
        win.deskCtxOpen = false; win.deskMenuPath = ""
        win.deskSubMenu = ""; win.deskHi = -1
        win.deskSubHi = -1; win.deskTypeBuffer = "" }
    Connections { target: ShellState
                  function onCloseOverlayRequested(owner) {
                      if (owner === "desktop")
                          win.closeDesktopMenus() } }
    // Batch49: the desktop context menus (empty-desktop +
    // submenu + item menu) are single weak Theme.glass veil
    // panels (dark 0.30 Clear, same as MenuBar dropdowns
    // batch48) but cursor-positioned anywhere -- over the
    // pale lavender band Dark white labels/glyphs sat
    // unhaloed at ~3:1 and the muted chevrons washed out
    // (batch48 only scouted them over saturated bands;
    // banners/NC cards double-glassStrong + Stage/Dock-
    // context glassStrong legible, not duplicated). Same
    // CC/MenuBar recipe: Dark Text.Outline black 0.65 halo
    // + muted ink white 0.88 (Increase Contrast / Light
    // keep Theme.muted), Light Raised white halo; hover
    // rows keep white-on-accent with no halo. No scrim/
    // slab, Clear/Tinted and the veil untouched.
    readonly property color deskMenuMuted:
        Theme.increaseContrast || Theme.light
        ? Theme.muted : Qt.rgba(1, 1, 1, 0.88)
    readonly property int deskMenuTextStyle: Theme.light
        ? Text.Raised : Text.Outline
    readonly property color deskMenuHalo: Theme.light
        ? Theme.menuTextHalo : Qt.rgba(0, 0, 0, 0.65)
    property string deskSubMenu: ""
    // Keyboard/press-drag highlight (testing394 F2/F8):
    // index into deskCtxItems / the open submenu's items,
    // -1 = none. Hover sets the same model, so mouse and
    // keyboard share one accent pill.
    property int deskHi: -1
    property int deskSubHi: -1
    property string deskTypeBuffer: ""
    // Clean Up By arranges once (testing394 F1): a transient
    // arrange key driving the icon order without persisting
    // Sort By; choosing Sort By (or relaunch) clears it.
    property string deskArrangeBy: ""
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
    // batch902 (Testing898 F1/F3-F10; F2 PlainText is
    // security861 READY, DeskSlider internals frontend687
    // READY, tile-preview RM frontend877 READY -- not
    // duplicated): keyboard/AT desktop, View Options
    // escape/clamp/popups, cell budget/overflow, icon
    // identity, gesture decay, art-error status, real
    // stack piles, human units, Get Info/status, RTL.
    readonly property bool deskRtl:
        Qt.application.layoutDirection === Qt.RightToLeft
    property int deskFocusIndex: -1
    property int deskItemHi: -1
    property string deskPopup: ""
    property string deskStacksExpanded: ""
    property string deskStatus: ""
    property string deskIconTypeBuffer: ""
    readonly property int deskCellHeight: win.deskLabelRight
        ? Math.max(win.deskIconSize,
                   win.deskTextSize * 2 + 14
                   + (win.deskShowInfo ? win.deskTextSize + 4 : 0))
        : win.deskIconSize + 3 + win.deskTextSize * 2 + 10
          + (win.deskShowInfo ? win.deskTextSize + 4 : 0)
    readonly property int deskRows: Math.max(1, Math.floor(
        Math.max(96, win.height - 150)
        / (win.deskCellHeight + win.deskGridSpacing)))
    readonly property int deskMaxCols: Math.max(1, Math.floor(
        (win.width - 28) / ((win.deskLabelRight ? 168 : 88)
                            + Math.max(2, win.deskGridSpacing - 4))))
    readonly property int deskOverflowCount: Math.max(0,
        desktopModel.count - win.deskRows * win.deskMaxCols)
    function deskHumanSize(bytes) {
        var n = Number(bytes) || 0
        if (n < 1024) return n + " B"
        if (n < 1024 * 1024)
            return Math.round(n / 1024) + " KB"
        if (n < 1024 * 1024 * 1024)
            return (n / 1048576).toFixed(1) + " MB"
        return (n / 1073741824).toFixed(2) + " GB" }
    function deskStackKind(isDir, suffix) {
        if (isDir) return "Folders"
        var e = String(suffix || "").toLowerCase()
        if (["png","jpg","jpeg","webp","gif","bmp","svg"].indexOf(e) >= 0)
            return "Images"
        if (["mp3","wav","flac","ogg","m4a"].indexOf(e) >= 0)
            return "Audio"
        if (["mp4","mov","mkv","webm"].indexOf(e) >= 0) return "Video"
        if (["pdf","doc","docx","odt","txt","md","rtf"].indexOf(e) >= 0)
            return "Documents"
        if (["zip","tar","gz","xz","7z","rar"].indexOf(e) >= 0)
            return "Archives"
        return "Other" }
    function deskIconNameFor(isDir, suffix) {
        if (isDir) return "folder"
        var e = String(suffix || "").toLowerCase()
        if (e === "pdf") return "application-pdf"
        if (["zip","tar","gz","xz","7z","rar","bz2"].indexOf(e) >= 0)
            return "package-x-generic"
        if (["mp3","wav","flac","ogg","m4a","aac"].indexOf(e) >= 0)
            return "audio-x-generic"
        if (["mp4","mov","mkv","webm","avi"].indexOf(e) >= 0)
            return "video-x-generic"
        if (["png","jpg","jpeg","webp","gif","bmp","svg"].indexOf(e) >= 0)
            return "image-x-generic"
        if (["desktop","appimage"].indexOf(e) >= 0)
            return "application-x-executable"
        if (["doc","docx","odt","rtf"].indexOf(e) >= 0)
            return "x-office-document"
        if (["xls","xlsx","ods","csv"].indexOf(e) >= 0)
            return "x-office-spreadsheet"
        if (["ppt","pptx","odp"].indexOf(e) >= 0)
            return "x-office-presentation"
        return "text-x-generic" }
    function deskStackCount(kind) {
        var n = 0
        for (var i = 0; i < desktopModel.count; ++i)
            if (win.deskStackKind(desktopModel.get(i, "fileIsDir"),
                    desktopModel.get(i, "fileSuffix")) === kind) n++
        return n }
    function deskIsStackHead(index, isDir, suffix) {
        var kind = win.deskStackKind(isDir, suffix)
        for (var i = 0; i < index; ++i)
            if (win.deskStackKind(desktopModel.get(i, "fileIsDir"),
                    desktopModel.get(i, "fileSuffix")) === kind)
                return false
        return true }
    function deskSelectIndex(i) {
        if (desktopModel.count === 0) return
        i = Math.max(0, Math.min(desktopModel.count - 1, i))
        win.deskFocusIndex = i
        win.selectedDesktopItem =
            String(desktopModel.get(i, "filePath")) }
    function deskMoveSelection(delta) {
        var cur = win.deskFocusIndex >= 0 ? win.deskFocusIndex : 0
        win.deskSelectIndex(cur + delta) }
    function deskTypeAheadIcon(ch) {
        win.deskIconTypeBuffer += ch
        deskIconTypeTimer.restart()
        for (var n = 1; n <= desktopModel.count; ++n) {
            var i = (Math.max(0, win.deskFocusIndex) + n)
                    % desktopModel.count
            if (String(desktopModel.get(i, "fileName"))
                    .toLowerCase().indexOf(
                        win.deskIconTypeBuffer) === 0) {
                win.deskSelectIndex(i); return } } }
    function deskTrashPath(path) {
        if (Apps.moveToTrash(path)) {
            win.selectedDesktopItem = ""
            win.deskStatus = qsTr("Moved to Trash")
        } else win.deskStatus = qsTr("Could not move to Trash")
        deskStatusTimer.restart() }
    function deskItemActivateHi() {
        var actions = ["open", "info", "trash"]
        var p = win.deskMenuPath, n = win.deskMenuName
        var a = actions[win.deskItemHi]
        win.deskMenuPath = ""; win.deskItemHi = -1
        if (p === "" || ShellState.locked || !a) return
        if (a === "open") {
            if (!Apps.openPath(p)) {
                win.deskStatus = qsTr("Could not open ") + n
                deskStatusTimer.restart() }
        } else if (a === "info") {
            win.deskStatus = n; deskStatusTimer.restart()
        } else win.deskTrashPath(p) }
    Timer { id: deskIconTypeTimer; interval: 800
            onTriggered: win.deskIconTypeBuffer = "" }
    Timer { id: deskStatusTimer; interval: 4000
            onTriggered: win.deskStatus = "" }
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
        win.deskSort = name; win.deskArrangeBy = ""
        win.saveDeskPref("sort", name) }
    function newDesktopFolder() {
        var taken = {}
        for (var i = 0; i < desktopModel.count; ++i)
            taken[desktopModel.get(i, "fileName")] = true
        var name = "untitled folder", n = 2
        while (taken[name]) name = "untitled folder " + (n++)
        // Native creation (security batch67): no spawned bare
        // coreutil for a PATH shadow to impersonate.
        if (Apps.makeFolder(win.desktopDir + "/" + name)) {
            win.selectedDesktopItem = win.desktopDir + "/" + name
            win.deskStatus = qsTr("Folder created: ") + name
        } else win.deskStatus = qsTr("Could not create folder")
        deskStatusTimer.restart() }
    function setDeskTextSize(delta) {
        win.deskTextSize = Math.max(9, Math.min(16,
            win.deskTextSize + delta))
        win.saveDeskPref("text-size", win.deskTextSize) }
    function deskAction(action) {
        if (ShellState.locked) return
        // Separator AT press handed undefined here and threw
        // on indexOf (testing394 F4); non-strings are inert.
        if (typeof action !== "string") return
        if (action === "new-folder") win.newDesktopFolder()
        else if (action === "get-info") {
            win.deskStatus = qsTr("Desktop — ")
                + desktopModel.count + qsTr(" items, ")
                + win.desktopDir
            deskStatusTimer.restart() }
        else if (action === "wallpaper")
            Apps.launchExec("glass-settings --pane=Wallpaper")
        else if (action === "widgets") ShellState.toggleWidgets()
        else if (action === "stacks") {
            win.deskStacks = !win.deskStacks
            win.saveDeskPref("stacks", win.deskStacks) }
        else if (action === "clean-up") {
            win.deskArrangeBy = "Name"
            win.selectedDesktopItem = "" }
        else if (action.indexOf("cleanup:") === 0)
            win.deskArrangeBy = action.substring(8)
        else if (action === "view-options") win.viewOptionsOpen = true
        else if (action.indexOf("sort:") === 0)
            win.setDeskSort(action.substring(5))
        else if (action === "snap") {
            win.deskSnap = !win.deskSnap
            win.saveDeskPref("snap", win.deskSnap) }
        win.deskCtxOpen = false; win.deskSubMenu = ""
        win.deskHi = -1; win.deskSubHi = -1 }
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
    // Clean Up By is NOT Sort By (testing394 F1): the same
    // five arrange keys macOS offers, no None, no Snap
    // toggle, no checkmarks -- a one-off arrange that never
    // rewrites the persisted Sort By / Snap choices.
    readonly property var deskCleanUpItems: [
        { label: "Name", glyph: "sort", action: "cleanup:Name" },
        { label: "Kind", glyph: "file", action: "cleanup:Kind" },
        { label: "Date Modified", glyph: "clock",
          action: "cleanup:Date Modified" },
        { label: "Date Added", glyph: "clock",
          action: "cleanup:Date Added" },
        { label: "Size", glyph: "sort", action: "cleanup:Size" } ]
    function deskSubItems() {
        return win.deskSubMenu === "cleanupby"
            ? win.deskCleanUpItems : win.deskSortItems }
    function deskFirstIndex(items) {
        for (var i = 0; i < items.length; ++i)
            if (!items[i].sep) return i
        return -1 }
    // Arrows move the active list (submenu once entered,
    // else main), skipping separators, wrapping like macOS.
    function deskMove(dir) {
        var inSub = win.deskSubMenu !== "" && win.deskSubHi >= 0
        var items = inSub ? win.deskSubItems() : win.deskCtxItems
        var i = inSub ? win.deskSubHi : win.deskHi
        for (var n = 0; n < items.length; ++n) {
            i = (i + dir + items.length) % items.length
            if (!items[i].sep) break }
        if (inSub) win.deskSubHi = i
        else { win.deskHi = i
               win.deskSubMenu = items[i].submenu || ""
               win.deskSubHi = -1 } }
    function deskJump(last) {
        var inSub = win.deskSubMenu !== "" && win.deskSubHi >= 0
        var items = inSub ? win.deskSubItems() : win.deskCtxItems
        var i = last ? items.length - 1 : 0
        while (i >= 0 && i < items.length && items[i].sep)
            i += last ? -1 : 1
        if (i < 0 || i >= items.length) return
        if (inSub) win.deskSubHi = i
        else { win.deskHi = i
               win.deskSubMenu = items[i].submenu || ""
               win.deskSubHi = -1 } }
    function deskActivateAt(inSub, index) {
        var items = inSub ? win.deskSubItems() : win.deskCtxItems
        var it = items[index]
        if (!it || it.sep) return
        if (it.submenu) {
            // Second click toggles closed (testing394 F6).
            win.deskSubMenu = win.deskSubMenu === it.submenu
                ? "" : it.submenu
            win.deskSubHi = -1; return }
        win.deskAction(it.action) }
    function deskActivateHi() {
        if (win.deskSubMenu !== "" && win.deskSubHi >= 0)
            win.deskActivateAt(true, win.deskSubHi)
        else if (win.deskHi >= 0) {
            var it = win.deskCtxItems[win.deskHi]
            if (it && it.submenu) {
                win.deskSubMenu = it.submenu
                win.deskSubHi = win.deskFirstIndex(
                    win.deskSubItems()) }
            else win.deskActivateAt(false, win.deskHi) } }
    function deskTypeAhead(ch) {
        win.deskTypeBuffer += ch
        deskTypeTimer.restart()
        var inSub = win.deskSubMenu !== "" && win.deskSubHi >= 0
        var items = inSub ? win.deskSubItems() : win.deskCtxItems
        var cur = inSub ? win.deskSubHi : win.deskHi
        for (var n = 1; n <= items.length; ++n) {
            var i = (cur + n) % items.length
            var it = items[i]
            if (!it.sep && it.label
                    && it.label.toLowerCase().indexOf(
                        win.deskTypeBuffer) === 0) {
                if (inSub) win.deskSubHi = i
                else { win.deskHi = i
                       win.deskSubMenu = it.submenu || ""
                       win.deskSubHi = -1 }
                return } } }
    // Row index under a column-space y (press-drag, F8);
    // row heights are the component's own 28 / sep 9.
    function deskIndexAtY(inSub, y) {
        var items = inSub ? win.deskSubItems() : win.deskCtxItems
        var top = 0
        for (var i = 0; i < items.length; ++i) {
            var h = items[i].sep ? 9 : 28
            if (y >= top && y < top + h)
                return items[i].sep ? -1 : i
            top += h }
        return -1 }
    Timer { id: deskTypeTimer; interval: 800
            onTriggered: win.deskTypeBuffer = "" }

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
        // One-time migration off stock KWin Overview (user
        // kwinrc overrides profile defaults); no-op after.
        if (!win.prefsApplied) System.applyMissionControlDefaults()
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
        // Guard every input: a 0-size surface during output
        // hotplug/resize made every position a "corner", and
        // an undefined modifiers value threw in the handler.
        if (!win.cornerModifier || ShellState.locked) return
        if (!(win.width > 8) || !(win.height > 8)) return
        if (typeof mx !== "number" || typeof my !== "number"
                || typeof modifiers !== "number") return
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
        // "Overview" is the legacy parked label: it means
        // Mission Control now, never the stock effect.
        else if (action === "MissionControl"
                 || action === "Overview") System.missionControl()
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
        if (on) { win.zoomPx = px; win.zoomPy = py }
        var s = on ? 1.6 : 1
        artWrap.scale = s
        artWrap.x = Math.max(win.width * (1 - s),
                             Math.min(0, px * (1 - s)))
        artWrap.y = Math.max(win.height * (1 - s),
                              Math.min(0, py * (1 - s)))
    }
    property real gestureAccum: 0
    property double gestureLastAt: 0
    property double pinchWheelUntil: 0
    property real zoomPx: 0
    property real zoomPy: 0
    function reclampZoom() {
        if (win.zoomed) win.setZoom(true, win.zoomPx, win.zoomPy) }
    onWidthChanged: win.reclampZoom()
    onHeightChanged: win.reclampZoom()
    onSourceChanged: win.reclampZoom()
    property double gestureCooldownUntil: 0
    function noteDesktopScroll(deltaX, atRightEdge) {
        if (ShellState.locked) return
        var now = Date.now()
        if (now < win.gestureCooldownUntil) return
        // Incidental scrolls must not sum forever: a pause
        // or a direction change starts a fresh gesture.
        if (now - win.gestureLastAt > 400
                || (win.gestureAccum !== 0
                    && (deltaX > 0) !== (win.gestureAccum > 0)))
            win.gestureAccum = 0
        win.gestureLastAt = now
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
            // One fire per ctrl-wheel gesture, not per notch.
            if (Date.now() < win.pinchWheelUntil) {
                event.accepted = true; return }
            win.notePinch(event.angleDelta.y > 0 ? 1.35 : 0.7)
            if (win.pinchFired)
                win.pinchWheelUntil = Date.now() + 700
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
            if (!win.rotateGesture || ShellState.locked
                    || Theme.reduceMotion) return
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
                // Claim FIRST: closes top-bar menu / panel /
                // Dock context synchronously before this menu
                // opens. Right-click used to close nothing --
                // menu + desktop menu live together was the
                // Dec 23 shell crash (Pratik report).
                ShellState.claimOverlay("desktop")
                win.deskMenuPath = ""; win.deskSubMenu = ""
                win.deskMenuX = mouse.x; win.deskMenuY = mouse.y
                win.deskCtxOpen = true
                return
            }
            // Desktop click-away (mac grammar, VM proof Dec 23):
            // panels are narrow top-right surfaces and the
            // grown menu-bar strip covers only the top, so a
            // click on the desktop never reaches their
            // click-away MouseAreas, and the wallpaper surface
            // (keyboard None) does not deactivate OnDemand
            // overlays. The desktop owns that click: dismiss
            // EVERY overlay family (menu, panel, Dock context,
            // desktop menus) and consume it -- no reveal/
            // showDesktop on the dismissing click.
            var hadOverlay = ShellState.overlayOwner !== ""
                || win.deskCtxOpen || win.deskMenuPath !== ""
                || win.viewOptionsOpen
            win.viewOptionsOpen = false; win.deskPopup = ""
            win.closeDesktopMenus()
            win.selectedDesktopItem = ""
            // Always dismiss, owner or not: the Dock preview
            // and a stuck magnification hover are not overlay
            // owners, and this click is the user's dismiss
            // gesture for them (Dec 25 crash audit). Only the
            // reveal below is gated on hadOverlay.
            ShellState.closeOverlays()
            if (hadOverlay) return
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
        var cadence = String(ShellPrefs.sharedGet(
            "customize/wallpaper-col-change-picture", "Every hour"))
        var deskCadenceValid = ["Every hour", "Every day",
            "At login"].indexOf(cadence) >= 0
        win.shuffleCadence = deskCadenceValid ? cadence
                                              : "Every hour"
        // Assign only on change: touching interval/running on
        // every shared-store write restarted the hour/day
        // countdown, so a busy Settings session could starve
        // the shuffle indefinitely.
        var interval = win.shuffleCadence === "Every day"
            ? 24 * 60 * 60 * 1000 : 60 * 60 * 1000
        if (shuffleTimer.interval !== interval)
            shuffleTimer.interval = interval
        var running = win.shuffle && !ShellState.locked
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
                === next) {
            // Lock follows desktop by default: greeter mirror too.
            ShellPrefs.syncGreeterWallpaper()
            win.refresh()
        }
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
    // Desktop-freeze P0 (gen739): this full-screen gradient
    // painted under the opaque picture on every wallpaper
    // repaint -- a second 1280x800 software fill per frame
    // for zero visible pixels. It is the fallback behind
    // Fit/Centre/error only; crop/stretch cover it fully.
    Rectangle { anchors.fill: parent
        visible: art.status !== Image.Ready
            || win.fill === "fit" || win.fill === "centre"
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
    // gesture and springs back on release. Desktop icons and
    // the Stage surface are outside both -- UI never zooms.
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
        active: art.status === Image.Error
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
        // Bilinear full-screen resample per repaint is a
        // software-raster frame cost on VM (gen739 desktop
        // freeze); the picture is already screen-sized by
        // Settings-side downscale, nearest is invisible
        // there and hardware keeps smooth.
        smooth: !Theme.softwareGlass
        // Nobody sees the desktop while locked (the lock screen
        // has its own picture): decoding GIF/WebP frames behind
        // it is pure battery. Resume on unlock.
        playing: Theme.autoPlayAnimated && !ShellState.locked
        // No sourceSize cap: AnimatedImage.sourceSize is
        // read-only on Qt 6.4 (assigning it fails the whole
        // Wallpaper type load), so decode size is the
        // picture's own -- Settings-side downscale owns that.
        source: win.source
        fillMode: win.fill === "fit" ? Image.PreserveAspectFit
                : win.fill === "stretch" ? Image.Stretch
                : win.fill === "centre" ? Image.Pad
                : Image.PreserveAspectCrop
    }
        }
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
        // Stacks groups by kind; a Clean Up By arrange wins
        // over the persisted Sort By until Sort By is chosen
        // again; otherwise the Sort By choice.
        readonly property string effectiveSort:
            win.deskArrangeBy !== "" ? win.deskArrangeBy
                                     : win.deskSort
        sortField: win.deskStacks ? FolderListModel.Type
            : effectiveSort === "Kind" ? FolderListModel.Type
            : effectiveSort === "Date Modified"
              || effectiveSort === "Date Added" ? FolderListModel.Time
            : effectiveSort === "Size" ? FolderListModel.Size
            : effectiveSort === "None" ? FolderListModel.Unsorted
            : FolderListModel.Name }
    Grid { id: desktopIcons
        visible: win.showDesktopItems && !ShellState.locked
        LayoutMirroring.enabled: win.deskRtl
        LayoutMirroring.childrenInherit: true
        x: win.deskRtl ? 14
                       : Math.max(0, win.width - width - 14)
        anchors.top: parent.top; anchors.topMargin: 40
        height: Math.max(96, win.height - 150)
        flow: Grid.TopToBottom
        rows: win.deskRows
        layoutDirection: win.deskRtl ? Qt.LeftToRight
                                     : Qt.RightToLeft
        rowSpacing: win.deskGridSpacing
        columnSpacing: Math.max(2, win.deskGridSpacing - 4)
        Repeater { model: desktopModel
            delegate: Item { id: deskItem
                required property int index
                required property string fileName
                required property string filePath
                required property url fileUrl
                required property bool fileIsDir
                required property string fileSuffix
                width: win.deskLabelRight ? 168 : 88
                height: win.deskCellHeight
                readonly property string stackKind:
                    win.deskStackKind(deskItem.fileIsDir,
                                      deskItem.fileSuffix)
                // Real stacks: one pile head per kind with a
                // count badge; click expands that kind.
                // Overflow past the usable columns hides
                // behind the "+N more" pill, never off-edge.
                visible: deskItem.index
                        < win.deskRows * win.deskMaxCols
                    && (!win.deskStacks
                        || win.deskStacksExpanded
                           === deskItem.stackKind
                        || win.deskIsStackHead(deskItem.index,
                               deskItem.fileIsDir,
                               deskItem.fileSuffix))
                readonly property bool selected:
                    win.selectedDesktopItem === deskItem.filePath
                readonly property bool isImage: win.deskShowPreview
                    && ["png","jpg","jpeg","webp","gif","bmp","svg"]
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
                        Rectangle { id: deskIconWash
                            anchors.fill: parent; radius: 10
                            color: deskItem.selected
                                ? Qt.rgba(Theme.accent.r,
                                          Theme.accent.g,
                                          Theme.accent.b, 0.45)
                                : "transparent" }
                        Rectangle { anchors.fill: parent
                            radius: 8; clip: true
                            color: "transparent"
                            border.width: deskItem.isImage ? 1 : 0
                            border.color: Theme.hairline
                        Image { anchors.fill: parent
                            visible: deskItem.isImage
                            source: deskItem.isImage
                                    ? deskItem.fileUrl : ""
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true; cache: false
                            sourceSize.width: Math.round(
                                win.deskIconSize
                                * Screen.devicePixelRatio)
                            sourceSize.height: Math.round(
                                win.deskIconSize
                                * Screen.devicePixelRatio) } }
                        Image { id: deskIcon; anchors.fill: parent
                            visible: !deskItem.isImage
                                     && status === Image.Ready
                            source: { var scanTick = Apps.count
                                var r = Apps.resolveIconName(
                                    win.deskIconNameFor(
                                        deskItem.fileIsDir,
                                        deskItem.fileSuffix))
                                return r !== "" ? "file://" + r : "" }
                            asynchronous: true
                            sourceSize.width: Math.round(
                                win.deskIconSize
                                * Screen.devicePixelRatio)
                            sourceSize.height: Math.round(
                                win.deskIconSize
                                * Screen.devicePixelRatio) }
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
                        // batch861: desktop label is the on-disk
                        // file name verbatim -- PlainText, never
                        // AutoText markup that would fetch an
                        // <img> URL at login with no click.
                        Text { textFormat: Text.PlainText; id: deskLabel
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
                            // Batch46: desktop labels float on
                            // the wallpaper with NO veil at all
                            // (weakest surface in the shell);
                            // white 10px + Raised offset shadow
                            // washed out on the pale lavender
                            // band, same study wallpaper, both
                            // modes (same class as NC batch38/41,
                            // Widgets 42, CC 43, Accessibility
                            // 44, Launcher 45; banner toast /
                            // Stage strip sit on glassStrong,
                            // legible class, not duplicated).
                            // mac grammar keeps the label white
                            // in Light too, so ink stays white
                            // both modes; established halo:
                            // Text.Outline black 0.65 + DemiBold.
                            // No scrim/slab/pill invented.
                            color: "white"
                            style: Text.Outline
                            styleColor: Qt.rgba(0, 0, 0, 0.65)
                            font.family: Theme.font
                            font.weight: Font.DemiBold
                            font.pixelSize: win.deskTextSize } }
                    Text { textFormat: Text.PlainText; visible: win.deskShowInfo
                           x: win.deskLabelRight
                              ? deskLabelPill.x + 5
                              : (parent.width - width) / 2
                           y: deskLabelPill.y
                              + deskLabelPill.height + 1
                           text: deskItem.fileIsDir ? "Folder"
                               : win.deskHumanSize(
                                     deskItem.fileSize)
                           // Batch46: same no-veil halo as the
                           // label above (info line is smaller).
                           color: "white"
                           style: Text.Outline
                           styleColor: Qt.rgba(0, 0, 0, 0.65)
                           font.family: Theme.font
                           font.weight: Font.DemiBold
                           font.pixelSize: Math.max(8, win.deskTextSize - 1) } }
                activeFocusOnTab: Theme.keyboardNavigation
                    && deskItem.visible
                Keys.onUpPressed: win.deskMoveSelection(-1)
                Keys.onDownPressed: win.deskMoveSelection(1)
                Keys.onLeftPressed: win.deskMoveSelection(
                    win.deskRtl ? win.deskRows : -win.deskRows)
                Keys.onRightPressed: win.deskMoveSelection(
                    win.deskRtl ? -win.deskRows : win.deskRows)
                Keys.onReturnPressed:
                    if (!ShellState.locked)
                        Apps.openPath(deskItem.filePath)
                Keys.onEnterPressed:
                    if (!ShellState.locked)
                        Apps.openPath(deskItem.filePath)
                Keys.onSpacePressed:
                    win.deskSelectIndex(deskItem.index)
                Keys.onDeletePressed:
                    if (!ShellState.locked)
                        win.deskTrashPath(deskItem.filePath)
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Backspace
                            && (event.modifiers
                                & Qt.ControlModifier)
                            && !ShellState.locked)
                        win.deskTrashPath(deskItem.filePath)
                    else if (event.text.length === 1
                            && event.text >= "a"
                            && event.text <= "z")
                        win.deskTypeAheadIcon(event.text) }
                Connections { target: win
                    function onDeskFocusIndexChanged() {
                        if (win.deskFocusIndex === deskItem.index
                                && Theme.keyboardNavigation)
                            deskItem.forceActiveFocus() } }
                Rectangle { visible: win.deskStacks
                        && win.deskStacksExpanded
                           !== deskItem.stackKind
                        && win.deskStackCount(
                               deskItem.stackKind) > 1
                    z: 2; radius: 8; height: 16
                    width: stackCountText.implicitWidth + 10
                    anchors.right: parent.right
                    anchors.top: parent.top
                    color: Theme.accent
                    Text { textFormat: Text.PlainText; id: stackCountText
                        anchors.centerIn: parent
                        text: win.deskStackCount(
                                  deskItem.stackKind)
                        color: "white"; font.family: Theme.font
                        font.pixelSize: 10
                        font.weight: Font.DemiBold } }
                HoverHandler { id: deskHoverItem }
                Rectangle { id: deskFullNameTip
                    visible: (deskHoverItem.hovered
                              || deskItem.selected)
                        && deskItem.fileName.length > 18
                    z: 3; radius: 6; height: 20
                    width: Math.min(260,
                        fullNameText.implicitWidth + 14)
                    x: Math.max(0, Math.min(
                        (parent.width - width) / 2,
                        win.width - width))
                    y: -22; color: Qt.rgba(0, 0, 0, 0.72)
                    Text { textFormat: Text.PlainText; id: fullNameText
                        anchors.centerIn: parent
                        width: parent.width - 12
                        elide: Text.ElideMiddle
                        horizontalAlignment: Text.AlignHCenter
                        text: deskItem.fileName; color: "white"
                        font.family: Theme.font
                        font.pixelSize: 11 } }
                Accessible.role: Accessible.Button
                Accessible.checkable: true
                Accessible.checked: deskItem.selected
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
                        win.deskFocusIndex = deskItem.index
                        if (win.deskStacks
                                && mouse.button === Qt.LeftButton
                                && win.deskStackCount(
                                       deskItem.stackKind) > 1)
                            win.deskStacksExpanded =
                                win.deskStacksExpanded
                                === deskItem.stackKind
                                ? "" : deskItem.stackKind
                        if (mouse.button === Qt.RightButton
                                && !ShellState.locked) {
                            var pt = deskItem.mapToItem(null,
                                                        mouse.x, mouse.y)
                            // Claim first (closes menu/panel/Dock
                            // context), then open the item menu.
                            ShellState.claimOverlay("desktop")
                            win.deskCtxOpen = false
                            win.deskMenuPath = deskItem.filePath
                            win.deskMenuName = deskItem.fileName
                            win.deskMenuX = pt.x; win.deskMenuY = pt.y
                        } else {
                            win.deskMenuPath = ""
                            // Left-click an icon while another
                            // overlay is up dismisses it (mac);
                            // selection above still lands.
                            if (ShellState.overlayOwner !== ""
                                    && ShellState.overlayOwner
                                       !== "desktop")
                                ShellState.closeOverlays()
                        } }
                    onDoubleClicked: if (!ShellState.locked
                            && !Apps.openPath(deskItem.filePath)) {
                        win.deskStatus =
                            qsTr("Could not open ") + deskItem.fileName
                        deskStatusTimer.restart() } } } } }
        // Context menu: Open / Move to Trash (recoverable).
        // Window child, NOT a Grid cell: inside desktopIcons the
        // positioner overrode x/y and anchors.fill meant the grid.
        MouseArea { anchors.fill: parent; z: 40
            visible: win.deskMenuPath !== ""
            // Both buttons: right-click outside the item menu
            // is a fresh desktop right-click (empty-desktop
            // menu at the pointer), not a dead click.
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            onClicked: mouse => {
                win.deskMenuPath = ""
                if (mouse.button === Qt.RightButton
                        && !ShellState.locked) {
                    win.deskSubMenu = ""
                    win.deskMenuX = mouse.x
                    win.deskMenuY = mouse.y
                    win.deskCtxOpen = true
                } } }
        // Batch102: desktop menus + View Options were the only
        // GlassPanels that popped in/out instantly (visible:
        // toggle, no fade/scale) while MenuBar/Dock menus fade+
        // scale (popInMs/popOutMs, 0.97). Same recipe here, so
        // panel+shadow+backdrop arrive together; x/y still snap
        // to the click point (no glide trail, Dec 20). enabled
        // gates row clicks during the exit fade.
        GlassPanel { z: 41
            visible: win.deskMenuPath !== "" || opacity > 0.01
            enabled: win.deskMenuPath !== ""
            opacity: win.deskMenuPath !== "" ? 1 : 0
            scale: win.deskMenuPath !== "" ? 1 : 0.97
            transformOrigin: Item.TopRight
            Behavior on opacity { NumberAnimation {
                duration: Theme.reduceMotion ? 0 : Theme.popInMs
                easing.type: Easing.OutQuint } }
            Behavior on scale { enabled: !Theme.reduceMotion
                NumberAnimation { duration: win.deskMenuPath !== ""
                                  ? Theme.popInMs : Theme.popOutMs
                    easing.type: Easing.OutQuint } }
            backdropSurface: "wallpaper"; backdropAnchor: "full"
            width: 228; height: deskMenuCol.implicitHeight + 12
            radius: Theme.radiusMenu; color: Theme.glass
            x: Math.max(6, Math.min(win.deskMenuX - width,
                                    win.width - width - 6))
            y: Math.max(34, Math.min(win.deskMenuY,
                                     win.height - height - 14))
            Column { id: deskMenuCol; anchors.fill: parent
                     anchors.margins: 6; spacing: 0
                Repeater { model: [
                    { label: "Open", action: "open", glyph: "folder-open" },
                    { label: "Get Info", action: "info", glyph: "info" },
                    { label: "Move to Trash", action: "trash",
                      glyph: "trash" } ]
                    Item { id: deskCtxItem
                        required property var modelData
                        required property int index
                        readonly property bool lit:
                            deskHover.hovered
                            || win.deskItemHi === deskCtxItem.index
                        width: deskMenuCol.width; height: 28
                        Accessible.role: Accessible.MenuItem
                        Accessible.name: deskCtxItem.modelData.label + " "
                                         + win.deskMenuName
                        Accessible.onPressAction: deskRow.activate()
                        Rectangle { id: deskRowBg; anchors.fill: parent
                            radius: Theme.radiusMenuItem
                            color: deskCtxItem.lit
                                   ? Theme.accent : "transparent" }
                        HoverHandler { id: deskHover
                            onHoveredChanged: if (hovered)
                                win.deskItemHi = deskCtxItem.index }
                        GlassUI.GlassIcon { anchors.left: parent.left
                            anchors.leftMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            name: deskCtxItem.modelData.glyph; width: 16; height: 16
                            haloColor: deskHover.hovered
                                       ? "transparent" : win.deskMenuHalo
                            color: deskCtxItem.lit ? "white" : Theme.text }
                        Text { textFormat: Text.PlainText; anchors.left: parent.left
                               anchors.leftMargin: 32
                               anchors.verticalCenter: parent.verticalCenter
                               text: deskCtxItem.modelData.label
                               color: deskHover.hovered
                                      ? "white" : Theme.text
                               style: deskHover.hovered
                                      ? Text.Normal : win.deskMenuTextStyle
                               styleColor: win.deskMenuHalo
                               font.family: Theme.font
                               font.pixelSize: Theme.fontSize }
                        MouseArea { id: deskRow; anchors.fill: parent
                            function activate() {
                                var p = win.deskMenuPath
                                var n = win.deskMenuName
                                win.deskMenuPath = ""
                                win.deskItemHi = -1
                                if (p === "" || ShellState.locked) return
                                if (deskCtxItem.modelData.action === "open") {
                                    if (!Apps.openPath(p)) {
                                        win.deskStatus =
                                            qsTr("Could not open ") + n
                                        deskStatusTimer.restart() }
                                } else if (deskCtxItem.modelData.action
                                           === "info") {
                                    win.deskStatus = n
                                    deskStatusTimer.restart()
                                } else win.deskTrashPath(p) }
                            onClicked: activate() } } } } }
    // ---- Empty-desktop context menu (round 2 B A2) ----
    // Frosted menu at the cursor, glyph every row, accent
    // hover pill inverts glyph+text, separators, submenus
    // overlap the parent slightly and top-align to their row.
    component DeskMenuRow: Item {
        id: deskMenuRow
        required property var modelData
        required property int index
        // Submenus (Sort By) are checkmark + label only, mac
        // grammar: a glyph AND a check crowding the gutter
        // read stock (Pratik Dec 23 premium menu).
        property bool showGlyph: true
        property bool inSubmenu: false
        // One lit state for hover + keyboard + press-drag
        // highlight (testing394 F2/F8), same accent recipe.
        readonly property bool lit: !deskMenuRow.modelData.sep
            && (rowHover.hovered
                || (deskMenuRow.inSubmenu
                    ? win.deskSubHi === deskMenuRow.index
                    : win.deskHi === deskMenuRow.index))
        width: parent ? parent.width : 228
        height: deskMenuRow.modelData.sep ? 9 : 28
        Accessible.role: deskMenuRow.modelData.sep ? Accessible.NoRole
                                       : Accessible.MenuItem
        Accessible.name: (deskMenuRow.modelData.label || "")
            + (deskMenuRow.modelData.submenu ? ", submenu" : "")
        Accessible.checkable:
            deskMenuRow.modelData.checked !== undefined
        Accessible.checked: deskMenuRow.modelData.checked === true
        Accessible.onPressAction: rowArea.activate()
        Rectangle { anchors.left: parent.left
            anchors.leftMargin: deskMenuRow.showGlyph ? 42 : 28
            anchors.right: parent.right; anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            height: 1
            color: Theme.hairline; visible: deskMenuRow.modelData.sep === true }
        Rectangle { anchors.fill: parent; radius: Theme.radiusMenuItem
            color: deskMenuRow.lit ? Theme.accent : "transparent" }
        HoverHandler { id: rowHover
            onHoveredChanged: {
                if (!hovered || deskMenuRow.modelData.sep) return
                if (deskMenuRow.inSubmenu)
                    win.deskSubHi = deskMenuRow.index
                else { win.deskHi = deskMenuRow.index
                       win.deskSubMenu =
                           deskMenuRow.modelData.submenu || ""
                       win.deskSubHi = -1 } } }
        // Checked main-menu row: the check takes the glyph
        // slot instead of crowding beside it (testing394 F7).
        GlassUI.GlassIcon { visible: !deskMenuRow.modelData.sep
                                     && deskMenuRow.showGlyph
                                     && deskMenuRow.modelData.checked
                                        !== true
            anchors.left: parent.left; anchors.leftMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            name: deskMenuRow.modelData.glyph || "more"; width: 16; height: 16
            haloColor: deskMenuRow.lit
                       ? "transparent" : win.deskMenuHalo
            color: deskMenuRow.lit ? "white" : Theme.text }
        GlassUI.GlassIcon { visible: deskMenuRow.modelData.checked === true
            anchors.left: parent.left
            anchors.leftMargin: deskMenuRow.showGlyph ? 8 : 7
            anchors.verticalCenter: parent.verticalCenter
            name: "check"; width: 13; height: 13
            haloColor: deskMenuRow.lit
                       ? "transparent" : win.deskMenuHalo
            color: deskMenuRow.lit ? "white" : Theme.accent }
        Text { textFormat: Text.PlainText; visible: !deskMenuRow.modelData.sep
            anchors.left: parent.left
            anchors.leftMargin: deskMenuRow.showGlyph ? 42 : 28
            anchors.right: parent.right; anchors.rightMargin: 24
            anchors.verticalCenter: parent.verticalCenter
            elide: Text.ElideRight; text: deskMenuRow.modelData.label || ""
            color: deskMenuRow.lit ? "white" : Theme.text
            style: deskMenuRow.lit
                   ? Text.Normal : win.deskMenuTextStyle
            styleColor: win.deskMenuHalo
            font.family: Theme.font; font.pixelSize: Theme.fontSize }
        GlassUI.GlassIcon { visible: !!deskMenuRow.modelData.submenu
            anchors.right: parent.right; anchors.rightMargin: 8
            anchors.verticalCenter: parent.verticalCenter
            name: "chevron-right"; width: 13; height: 13
            haloColor: deskMenuRow.lit
                       ? "transparent" : win.deskMenuHalo
            color: deskMenuRow.lit ? "white" : win.deskMenuMuted }
        MouseArea { id: rowArea; anchors.fill: parent
            // Right/middle inside an open menu are inert and
            // swallowed here, never a fresh desktop click
            // teleporting the menu (testing394 F3).
            acceptedButtons: Qt.LeftButton | Qt.RightButton
                             | Qt.MiddleButton
            property int pressIndex: -1
            property bool dragActivated: false
            function activate() {
                if (deskMenuRow.modelData.sep) return
                win.deskActivateAt(deskMenuRow.inSubmenu,
                                   deskMenuRow.index) }
            onPressed: mouse => {
                rowArea.dragActivated = false
                rowArea.pressIndex = mouse.button === Qt.LeftButton
                    ? deskMenuRow.index : -1 }
            // Press-drag tracking (testing394 F8): highlight
            // follows the row under the held cursor.
            onPositionChanged: mouse => {
                if (!rowArea.pressed
                        || rowArea.pressIndex < 0) return
                var pt = rowArea.mapToItem(deskMenuRow.parent,
                                           mouse.x, mouse.y)
                var i = win.deskIndexAtY(deskMenuRow.inSubmenu,
                                         pt.y)
                if (i < 0) return
                if (deskMenuRow.inSubmenu) win.deskSubHi = i
                else { win.deskHi = i
                       var it = win.deskCtxItems[i]
                       win.deskSubMenu = it.submenu || ""
                       win.deskSubHi = -1 } }
            onReleased: mouse => {
                if (mouse.button !== Qt.LeftButton
                        || rowArea.pressIndex < 0) return
                var pt = rowArea.mapToItem(deskMenuRow.parent,
                                           mouse.x, mouse.y)
                var i = win.deskIndexAtY(deskMenuRow.inSubmenu,
                                         pt.y)
                rowArea.pressIndex = -1
                // Released on a different row than pressed:
                // activate that row; same row falls through
                // to onClicked, off-menu activates nothing.
                if (i >= 0 && i !== deskMenuRow.index) {
                    rowArea.dragActivated = true
                    win.deskActivateAt(deskMenuRow.inSubmenu, i) } }
            onClicked: mouse => {
                if (mouse.button !== Qt.LeftButton) return
                if (rowArea.dragActivated) {
                    rowArea.dragActivated = false; return }
                rowArea.activate() } } }
    MouseArea { anchors.fill: parent; z: 42
        visible: win.deskCtxOpen
        acceptedButtons: Qt.LeftButton | Qt.RightButton
        onClicked: mouse => {
            if (mouse.button === Qt.RightButton) {
                win.deskMenuX = mouse.x; win.deskMenuY = mouse.y
                win.deskSubMenu = ""
            } else { win.deskCtxOpen = false; win.deskSubMenu = "" } } }
    // Batch98: bottom clamp leaves 14px (was 6) so the
    // GlassPanel shadow stack (widest layer -14) falls off
    // fully instead of cutting hard at the screen edge when
    // a desktop menu opens near the bottom; same for the
    // item menu + submenu above/below. Menu size/rows and
    // the 6px side clamp (shadow is side-inset) unchanged.
    GlassPanel { id: deskCtx; z: 43
        visible: win.deskCtxOpen || opacity > 0.01
        enabled: win.deskCtxOpen
        opacity: win.deskCtxOpen ? 1 : 0
        scale: win.deskCtxOpen ? 1 : 0.98
        transformOrigin: win.deskMenuX > x + width / 2
                         ? Item.TopRight : Item.TopLeft
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.popInMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            NumberAnimation { duration: win.deskCtxOpen
                              ? Theme.popInMs : Theme.popOutMs
                easing.type: Easing.OutQuint } }
        backdropSurface: "wallpaper"; backdropAnchor: "full"
        width: 240; height: deskCtxCol.implicitHeight + 12
        radius: Theme.radiusMenu; color: Theme.glass
        x: Math.max(6, Math.min(win.deskMenuX, win.width - width - 6))
        y: Math.max(34, Math.min(win.deskMenuY,
                                 win.height - height - 14))
        Column { id: deskCtxCol; anchors.fill: parent
                 anchors.margins: 6; spacing: 0
            Repeater { model: win.deskCtxItems
                DeskMenuRow { } } } }
    GlassPanel { z: 44
        visible: (win.deskCtxOpen && win.deskSubMenu !== "")
                 || opacity > 0.01
        enabled: win.deskCtxOpen && win.deskSubMenu !== ""
        opacity: win.deskCtxOpen && win.deskSubMenu !== "" ? 1 : 0
        scale: win.deskCtxOpen && win.deskSubMenu !== "" ? 1 : 0.97
        transformOrigin: x > deskCtx.x ? Item.TopLeft
                                       : Item.TopRight
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.popInMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            NumberAnimation {
                duration: win.deskCtxOpen && win.deskSubMenu !== ""
                          ? Theme.popInMs : Theme.popOutMs
                easing.type: Easing.OutQuint } }
        backdropSurface: "wallpaper"; backdropAnchor: "full"
        width: 228; height: deskSubCol.implicitHeight + 12
        radius: Theme.radiusMenu; color: Theme.glass
        x: win.deskRtl
           ? (deskCtx.x - width + 4 >= 6
              ? deskCtx.x - width + 4
              : deskCtx.x + deskCtx.width - 4)
           : (deskCtx.x + deskCtx.width - 4 + width
                  <= win.width - 6
              ? deskCtx.x + deskCtx.width - 4
              : Math.max(6, deskCtx.x - width + 4))
        y: Math.max(34, Math.min(
            deskCtx.y + (win.deskSubMenu === "sort" ? 158 : 214),
            win.height - height - 14))
        Column { id: deskSubCol; anchors.fill: parent
                 anchors.margins: 6; spacing: 0
            Repeater { model: win.deskSubItems()
                DeskMenuRow { showGlyph: false; inSubmenu: true } } } }

    // Desktop-menu keyboard grammar (testing394 F2), Dock
    // context-menu pattern: Esc is the basic exit, arrows
    // skip separators, Right enters / Left leaves a submenu,
    // Return/Space activates, letters type-ahead.
    Shortcut { sequence: "Escape"
               enabled: win.deskCtxOpen || win.deskMenuPath !== ""
                        || win.viewOptionsOpen || win.zoomed
               onActivated: {
                   if (win.deskPopup !== "") win.deskPopup = ""
                   else if (win.viewOptionsOpen)
                       win.viewOptionsOpen = false
                   else if (win.deskCtxOpen
                            || win.deskMenuPath !== "")
                       win.closeDesktopMenus()
                   else if (win.zoomed) win.setZoom(false, 0, 0) } }
    Shortcut { sequence: "Down"
               enabled: win.deskMenuPath !== ""
               onActivated: win.deskItemHi =
                   (win.deskItemHi + 1) % 3 }
    Shortcut { sequence: "Up"
               enabled: win.deskMenuPath !== ""
               onActivated: win.deskItemHi =
                   (win.deskItemHi + 2) % 3 }
    Shortcut { sequence: "Return"
               enabled: win.deskMenuPath !== ""
                        && win.deskItemHi >= 0
               onActivated: win.deskItemActivateHi() }
    Shortcut { sequence: "Space"
               enabled: win.deskMenuPath !== ""
                        && win.deskItemHi >= 0
               onActivated: win.deskItemActivateHi() }
    Shortcut { sequence: "Down"; enabled: win.deskCtxOpen
               onActivated: win.deskMove(1) }
    Shortcut { sequence: "Up"; enabled: win.deskCtxOpen
               onActivated: win.deskMove(-1) }
    Shortcut { sequence: "Home"; enabled: win.deskCtxOpen
               onActivated: win.deskJump(false) }
    Shortcut { sequence: "End"; enabled: win.deskCtxOpen
               onActivated: win.deskJump(true) }
    Shortcut { sequence: "Right"; enabled: win.deskCtxOpen
               onActivated: {
                   var it = win.deskCtxItems[win.deskHi]
                   if (win.deskSubHi < 0 && it && it.submenu) {
                       win.deskSubMenu = it.submenu
                       win.deskSubHi = win.deskFirstIndex(
                           win.deskSubItems()) } } }
    Shortcut { sequence: "Left"; enabled: win.deskCtxOpen
               onActivated: if (win.deskSubHi >= 0) {
                   win.deskSubMenu = ""; win.deskSubHi = -1 } }
    Shortcut { sequence: "Return"; enabled: win.deskCtxOpen
               onActivated: win.deskActivateHi() }
    Shortcut { sequence: "Enter"; enabled: win.deskCtxOpen
               onActivated: win.deskActivateHi() }
    Shortcut { sequence: "Space"; enabled: win.deskCtxOpen
               onActivated: win.deskActivateHi() }
    Shortcut { sequence: "a"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("a") }
    Shortcut { sequence: "b"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("b") }
    Shortcut { sequence: "c"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("c") }
    Shortcut { sequence: "d"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("d") }
    Shortcut { sequence: "e"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("e") }
    Shortcut { sequence: "f"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("f") }
    Shortcut { sequence: "g"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("g") }
    Shortcut { sequence: "h"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("h") }
    Shortcut { sequence: "i"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("i") }
    Shortcut { sequence: "j"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("j") }
    Shortcut { sequence: "k"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("k") }
    Shortcut { sequence: "l"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("l") }
    Shortcut { sequence: "m"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("m") }
    Shortcut { sequence: "n"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("n") }
    Shortcut { sequence: "o"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("o") }
    Shortcut { sequence: "p"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("p") }
    Shortcut { sequence: "q"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("q") }
    Shortcut { sequence: "r"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("r") }
    Shortcut { sequence: "s"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("s") }
    Shortcut { sequence: "t"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("t") }
    Shortcut { sequence: "u"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("u") }
    Shortcut { sequence: "v"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("v") }
    Shortcut { sequence: "w"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("w") }
    Shortcut { sequence: "x"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("x") }
    Shortcut { sequence: "y"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("y") }
    Shortcut { sequence: "z"; enabled: win.deskCtxOpen
               onActivated: win.deskTypeAhead("z") }

    // ---- View Options inspector (round 2 B A2) ----
    // Free-floating non-modal panel, title + close dot, popup
    // fields / sliders / stepper / radios / checkboxes, all
    // live on the desktop icons and persisted.
    // Batch59: this panel is FIXED top-right on glassStrong
    // (dark 0.42 Clear), so on the study wallpaper it always
    // sits over the pale lavender band + pale diagonal stripe
    // crossing the lower rows -- full-panel labels sat
    // unhaloed Theme.text at ~3.9-4.3:1 in Dark (measured
    // same-wallpaper harness; batch58 scouted close-dot/
    // chevrons legible and left it, full ink was the gap).
    // Same recipe as the desktop menus above (batch49) /
    // Dock context batch57: Dark Text.Outline black 0.65
    // halo, Light Raised white halo, muted glyph ink white
    // 0.88 Dark (IC/Light keep Theme.muted). No scrim/slab/
    // invented options, Clear/Tinted veil untouched,
    // close dot + radio/checkbox borders scouted legible,
    // unchanged.
    component DeskSlider: Item {
        id: deskSlider
        property string label: ""
        property string unit: ""
        property int value: 0
        property int minValue: 0
        property int maxValue: 100
        signal moved(int v)
        signal released(int v)
        width: parent ? parent.width : 220; height: 34
        // Batch687 (testing684 F1-F10): this was a bare
        // Item+MouseArea -- mouse-only in an otherwise
        // AT-complete panel, dwell ignored, press in the
        // expanded hit padding slammed min/max, moved()
        // spammed per pixel into saveDeskPref, flat knob,
        // Theme.off track near-invisible Light/IC/RT, hard
        // LTR, knob half outside the track, no value
        // readout, no wheel. Mirror SliderLike grammar;
        // Clear truly clear + blur/refraction untouched,
        // no scrim/slab, jo hai wahi kro.
        readonly property bool rtl:
            Qt.application.layoutDirection === Qt.RightToLeft
        readonly property int range:
            Math.max(0, maxValue - minValue)
        readonly property int clampedValue:
            Math.max(minValue, Math.min(maxValue, value))
        // F8: frac clamped once; fill + knob derive from it,
        // an out-of-range value can no longer overflow the
        // panel and maxValue<=minValue parks at the start.
        readonly property real frac: range > 0
            ? Math.max(0, Math.min(1,
                (clampedValue - minValue) / range)) : 0
        readonly property int stepSize:
            Math.max(1, Math.round(range / 20))
        function setTo(v) {
            var next = Math.max(minValue,
                                Math.min(maxValue, Math.round(v)))
            // F4: changed-only emit, commit on released --
            // holding an arrow at an end never re-persists.
            if (next === deskSlider.clampedValue) return
            deskSlider.moved(next)
            deskSlider.released(next) }
        function step(d) { setTo(clampedValue + d) }
        // F1: full slider AT/keyboard grammar (SliderLike),
        // gated on Theme.keyboardNavigation.
        Accessible.role: Accessible.Slider
        Accessible.name: deskSlider.label
        Accessible.description: deskSlider.clampedValue
            + (deskSlider.unit !== "" ? " " + deskSlider.unit : "")
        Accessible.onIncreaseAction: deskSlider.step(stepSize)
        Accessible.onDecreaseAction: deskSlider.step(-stepSize)
        activeFocusOnTab: Theme.keyboardNavigation
        Keys.onLeftPressed: event => deskSlider.step(
            (event.modifiers & Qt.AltModifier ? 1 : stepSize)
            * (deskSlider.rtl ? 1 : -1))
        Keys.onRightPressed: event => deskSlider.step(
            (event.modifiers & Qt.AltModifier ? 1 : stepSize)
            * (deskSlider.rtl ? -1 : 1))
        Keys.onDownPressed: event => deskSlider.step(
            event.modifiers & Qt.AltModifier ? -1 : -stepSize)
        Keys.onUpPressed: event => deskSlider.step(
            event.modifiers & Qt.AltModifier ? 1 : stepSize)
        Keys.onPressed: event => {
            if (event.key === Qt.Key_PageUp) {
                deskSlider.step(stepSize * 5); event.accepted = true }
            else if (event.key === Qt.Key_PageDown) {
                deskSlider.step(-stepSize * 5); event.accepted = true }
            else if (event.key === Qt.Key_Home) {
                deskSlider.setTo(minValue); event.accepted = true }
            else if (event.key === Qt.Key_End) {
                deskSlider.setTo(maxValue); event.accepted = true } }
        // F2: dwell rest-to-set (SliderLike recipe): rest
        // 1.2 s on the track sets the value at the pointer
        // through setTo(); press consumes the entry, leaving
        // / hiding / disabling cancels, finish re-checks the
        // panel is still open. Padding rest never sets.
        property real dwellProgress: 0
        property bool dwellDone: false
        property real dwellX: 0
        property real dwellY: 0
        NumberAnimation { id: dwellAnim; target: deskSlider
            property: "dwellProgress"; from: 0; to: 1
            duration: Theme.dwellMs
            onFinished: { deskSlider.dwellDone = true
                if (!Theme.dwellControl || !deskSlider.enabled
                        || !win.viewOptionsOpen || area.pressed)
                    return
                var mx = area.mouseX - 8
                if (mx < 0 || mx > track.width) return
                var f = mx / Math.max(1, track.width)
                deskSlider.setTo(minValue
                    + (deskSlider.rtl ? 1 - f : f) * range) } }
        function dwellStart(x, y) {
            if (area.pressed) return
            dwellX = x; dwellY = y
            if (Theme.dwellControl && enabled && !dwellDone)
                dwellAnim.restart() }
        function dwellCancel() {
            dwellAnim.stop(); dwellProgress = 0; dwellDone = false }
        function dwellConsume() {
            dwellAnim.stop(); dwellProgress = 0; dwellDone = true }
        onEnabledChanged: if (!enabled) dwellCancel()
        onVisibleChanged: if (!visible) dwellCancel()
        // F7/F9: label elides inside the panel, mirrors in
        // RTL; value readout opposite (also the
        // differentiateWithoutColour text cue, F6).
        Text { textFormat: Text.PlainText; id: valueText; text: deskSlider.clampedValue
               anchors.right: deskSlider.rtl ? undefined : parent.right
               anchors.left: deskSlider.rtl ? parent.left : undefined
               color: win.deskMenuMuted
               style: win.deskMenuTextStyle
               styleColor: win.deskMenuHalo
               font.family: Theme.font; font.pixelSize: Theme.callout }
        Text { textFormat: Text.PlainText; text: deskSlider.label; color: Theme.text
               anchors.left: deskSlider.rtl ? undefined : parent.left
               anchors.right: deskSlider.rtl ? parent.right : undefined
               width: parent.width - valueText.width - 8
               elide: Text.ElideRight
               horizontalAlignment: deskSlider.rtl
                   ? Text.AlignRight : Text.AlignLeft
               style: win.deskMenuTextStyle
               styleColor: win.deskMenuHalo
               font.family: Theme.font; font.pixelSize: Theme.callout }
        Rectangle { id: track; anchors.bottom: parent.bottom
            width: parent.width; height: 6; radius: 3
            // F5/F6: canonical 6px rail; SliderLike non-CC
            // alphas (0.18/0.34), strengthened under IC/RT so
            // Light Clear/Tinted and the RT solid panel keep
            // a readable unfilled track. No scrim -- Clear
            // stays clear.
            color: Theme.increaseContrast
                   || Theme.reduceTransparency
                ? (Theme.light ? Qt.rgba(0, 0, 0, 0.45)
                               : Qt.rgba(1, 1, 1, 0.55))
                : Theme.light ? Qt.rgba(0, 0, 0, 0.18)
                              : Qt.rgba(1, 1, 1, 0.34)
            Rectangle { height: parent.height; radius: 3
                color: Theme.accent
                anchors.left: deskSlider.rtl ? undefined : parent.left
                anchors.right: deskSlider.rtl ? parent.right : undefined
                width: parent.width * deskSlider.frac }
            // Batch76 knobShadow underside, kept.
            Rectangle { width: 16; height: 16; radius: 8
                anchors.verticalCenter: parent.verticalCenter
                anchors.verticalCenterOffset: 2
                x: deskKnob.x; color: Theme.knobShadow
                opacity: Theme.knobShadowOpacity }
            Rectangle { id: deskKnob
                width: 16; height: 16; radius: 8
                color: "white"
                // F1/F5: focus ring border, hover/pressed
                // lift (RM-gated), GlassEdge specular.
                border.color: deskSlider.activeFocus
                    ? Theme.focusRing : Theme.hairline
                border.width: deskSlider.activeFocus ? 2 : 1
                anchors.verticalCenter: parent.verticalCenter
                scale: area.pressed ? 1.14
                     : area.containsMouse ? 1.06 : 1.0
                Behavior on scale { enabled: !Theme.reduceMotion
                    SpringAnimation { spring: Theme.springSnap
                    damping: Theme.springDamping; epsilon: 0.002 } }
                // F8: knob clamped inside the track both ends.
                x: Math.max(0, Math.min(track.width - 16,
                    (deskSlider.rtl ? 1 - deskSlider.frac
                                    : deskSlider.frac)
                    * track.width - 8))
                GlassEdge { anchors.fill: parent; radius: 8 } }
            // Dwell pause filling along the track foot.
            Loader { anchors.fill: parent
                active: deskSlider.dwellProgress > 0
                        && !deskSlider.dwellDone
                sourceComponent: Item {
                    Rectangle { height: 2; radius: 1
                        color: Theme.focusRing
                        y: parent.height - 3
                        width: parent.width
                               * deskSlider.dwellProgress } } }
            MouseArea { id: area; anchors.fill: parent
                anchors.margins: -8
                hoverEnabled: true
                preventStealing: true
                cursorShape: Qt.PointingHandCursor
                property real grabOffset: 0
                property real pressX: 0
                property int pressValue: 0
                property bool dragMoved: false
                // mx is in track coords (area starts 8px left).
                function valueAt(mx) {
                    var f = Math.max(0, Math.min(1,
                        mx / Math.max(1, track.width)))
                    return Math.round(minValue
                        + (deskSlider.rtl ? 1 - f : f) * range) }
                function dragTo(mx, modifiers) {
                    var next
                    if (modifiers & Qt.AltModifier) {
                        // F10: Option fine drag, quarter rate
                        // from the press anchor.
                        var d = (mx - pressX) * range
                                / Math.max(1, track.width) * 0.25
                        next = Math.round(pressValue
                            + (deskSlider.rtl ? -d : d))
                        next = Math.max(minValue,
                                        Math.min(maxValue, next))
                    } else next = valueAt(mx - grabOffset)
                    // F4: emit only on rounded change.
                    if (next !== deskSlider.clampedValue) {
                        dragMoved = true
                        deskSlider.moved(next) } }
                onEntered: if (!pressed) {
                    deskSlider.dwellDone = false
                    deskSlider.dwellStart(mouseX, mouseY) }
                onExited: if (!pressed) deskSlider.dwellCancel()
                onPressed: mouse => {
                    deskSlider.dwellConsume()
                    deskSlider.forceActiveFocus()
                    var mx = mouse.x - 8
                    // F3: padding/gap press never slams
                    // min/max; only track/knob presses act.
                    if (mx < 0 || mx > track.width) return
                    pressX = mx; dragMoved = false
                    // F3: knob grab preserves offset, track
                    // press jumps to the pointer (existing).
                    grabOffset = (mx >= deskKnob.x
                                  && mx <= deskKnob.x + 16)
                        ? mx - (deskKnob.x + 8) : 0
                    if (grabOffset === 0)
                        dragTo(mx, mouse.modifiers)
                    pressValue = deskSlider.clampedValue }
                onPositionChanged: mouse => {
                    if (pressed) dragTo(mouse.x - 8,
                                         mouse.modifiers)
                    else if (Math.abs(mouse.x - deskSlider.dwellX) > 8
                            || Math.abs(mouse.y - deskSlider.dwellY) > 8)
                        deskSlider.dwellStart(mouse.x, mouse.y) }
                onReleased: {
                    // F4: persist once, on release.
                    if (dragMoved)
                        deskSlider.released(
                            deskSlider.clampedValue)
                    dragMoved = false }
                onCanceled: { deskSlider.dwellConsume()
                    if (dragMoved)
                        deskSlider.released(
                            deskSlider.clampedValue)
                    dragMoved = false }
                // F10: wheel-over-slider step (GlassSlider
                // grammar), same changed-only commit.
                onWheel: wheel => {
                    var d = wheel.angleDelta.y !== 0
                        ? wheel.angleDelta.y : wheel.pixelDelta.y
                    if (d === 0) return
                    deskSlider.step(d > 0 ? stepSize : -stepSize)
                    wheel.accepted = true } } } }
    GlassPanel { id: viewOpts; z: 45
        LayoutMirroring.enabled: win.deskRtl
        LayoutMirroring.childrenInherit: true
        visible: (win.viewOptionsOpen && !ShellState.locked)
                 || opacity > 0.01
        enabled: win.viewOptionsOpen && !ShellState.locked
        opacity: win.viewOptionsOpen ? 1 : 0
        scale: win.viewOptionsOpen ? 1 : 0.96
        transformOrigin: Item.TopRight
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.panelInMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            NumberAnimation { duration: win.viewOptionsOpen
                              ? Theme.panelInMs : Theme.panelOutMs
                easing.type: Easing.OutQuint } }
        backdropSurface: "wallpaper"; backdropAnchor: "full"
        width: Math.min(252, win.width - 12)
        height: Math.min(356, win.height - 88)
        radius: 12; color: Theme.glassStrong
        x: win.deskRtl ? 24
                       : Math.max(6, win.width - width - 24)
        y: 44
        Flickable { anchors.fill: parent; clip: true
            contentWidth: width
            contentHeight: viewOptsCol.implicitHeight + 28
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
                Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: "Desktop"
                       color: Theme.text
                       style: win.deskMenuTextStyle
                       styleColor: win.deskMenuHalo; font.family: Theme.font
                       font.pixelSize: Theme.fontSize; font.bold: true } }
            Row { width: parent.width; spacing: 8
                Text { textFormat: Text.PlainText; text: "Stack By"; width: 76; color: Theme.text
                       style: win.deskMenuTextStyle
                       styleColor: win.deskMenuHalo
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
                    Text { textFormat: Text.PlainText; anchors.left: parent.left
                           anchors.leftMargin: 10
                           anchors.verticalCenter: parent.verticalCenter
                           text: win.deskStacks ? "Kind" : "None"
                           color: Theme.text
                           style: win.deskMenuTextStyle
                           styleColor: win.deskMenuHalo; font.family: Theme.font
                           font.pixelSize: Theme.callout }
                    GlassUI.GlassIcon { anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        name: "chevron-down"; width: 11; height: 11
                        color: win.deskMenuMuted
                        haloColor: win.deskMenuHalo }
                    MouseArea { id: stackArea; anchors.fill: parent
                        function activate() {
                            win.deskPopup = win.deskPopup === "stack"
                                ? "" : "stack" }
                        onClicked: activate() } } }
            Row { width: parent.width; spacing: 8
                Text { textFormat: Text.PlainText; text: "Sort By"; width: 76; color: Theme.text
                       style: win.deskMenuTextStyle
                       styleColor: win.deskMenuHalo
                       anchors.verticalCenter: parent.verticalCenter
                       font.family: Theme.font
                       font.pixelSize: Theme.callout }
                Rectangle { width: parent.width - 84; height: 26
                    radius: 8; color: Theme.card
                    border.color: Theme.hairline; border.width: 1
                    Accessible.role: Accessible.Button
                    Accessible.name: "Sort by " + win.deskSort
                    Accessible.onPressAction: sortArea.activate()
                    Text { textFormat: Text.PlainText; anchors.left: parent.left
                           anchors.leftMargin: 10
                           anchors.verticalCenter: parent.verticalCenter
                           text: win.deskSort; color: Theme.text
                           style: win.deskMenuTextStyle
                           styleColor: win.deskMenuHalo
                           font.family: Theme.font
                           font.pixelSize: Theme.callout }
                    GlassUI.GlassIcon { anchors.right: parent.right
                        anchors.rightMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        name: "chevron-down"; width: 11; height: 11
                        color: win.deskMenuMuted
                        haloColor: win.deskMenuHalo }
                    MouseArea { id: sortArea; anchors.fill: parent
                        function activate() {
                            win.deskPopup = win.deskPopup === "sort"
                                ? "" : "sort" }
                        onClicked: activate() } } }
            DeskSlider { label: "Icon size"; unit: "pixels"
                value: win.deskIconSize; minValue: 32; maxValue: 72
                onMoved: v => { win.deskIconSize = v }
                onReleased: v => win.saveDeskPref("icon-size", v) }
            DeskSlider { label: "Grid spacing"; unit: "pixels"
                value: win.deskGridSpacing; minValue: 2; maxValue: 32
                onMoved: v => { win.deskGridSpacing = v }
                onReleased: v => win.saveDeskPref("grid-spacing", v) }
            Row { width: parent.width; spacing: 8
                Text { textFormat: Text.PlainText; text: "Text size"; width: 76; color: Theme.text
                       style: win.deskMenuTextStyle
                       styleColor: win.deskMenuHalo
                       anchors.verticalCenter: parent.verticalCenter
                       font.family: Theme.font
                       font.pixelSize: Theme.callout }
                Rectangle { width: 64; height: 26; radius: 8
                    color: Theme.card; border.color: Theme.hairline
                    border.width: 1
                    Text { textFormat: Text.PlainText; anchors.centerIn: parent
                           text: win.deskTextSize; color: Theme.text
                           style: win.deskMenuTextStyle
                           styleColor: win.deskMenuHalo
                           font.family: Theme.font
                           font.pixelSize: Theme.callout } }
                Rectangle { width: 26; height: 26; radius: 8
                    color: Theme.card; border.color: Theme.hairline
                    border.width: 1
                    Accessible.role: Accessible.Button
                    Accessible.name: "Smaller text"
                    Accessible.onPressAction: win.setDeskTextSize(-1)
                    Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: "\u2212"
                           color: Theme.text
                    style: win.deskMenuTextStyle
                    styleColor: win.deskMenuHalo; font.family: Theme.font }
                    MouseArea { anchors.fill: parent
                        onClicked: win.setDeskTextSize(-1) } }
                Rectangle { width: 26; height: 26; radius: 8
                    color: Theme.card; border.color: Theme.hairline
                    border.width: 1
                    Accessible.role: Accessible.Button
                    Accessible.name: "Larger text"
                    Accessible.onPressAction: win.setDeskTextSize(1)
                    Text { textFormat: Text.PlainText; anchors.centerIn: parent; text: "+"
                           color: Theme.text
                    style: win.deskMenuTextStyle
                    styleColor: win.deskMenuHalo; font.family: Theme.font }
                    MouseArea { anchors.fill: parent
                        onClicked: win.setDeskTextSize(1) } } }
            Text { textFormat: Text.PlainText; text: "Label position"; color: Theme.text
                   style: win.deskMenuTextStyle
                   styleColor: win.deskMenuHalo
                   font.family: Theme.font; font.pixelSize: Theme.callout }
            Row { spacing: 16
                Repeater { model: ["Bottom", "Right"]
                    Item { id: radioItem
                        required property string modelData
                        width: radioRow.implicitWidth; height: 20
                    Row { id: radioRow; spacing: 6
                        Rectangle { width: 16; height: 16; radius: 8
                            anchors.verticalCenter: parent.verticalCenter
                            color: "transparent"
                            border.color: Theme.muted; border.width: 1
                            Rectangle { anchors.centerIn: parent
                                width: 8; height: 8; radius: 4
                                color: Theme.accent
                                visible: (radioItem.modelData === "Right")
                                         === win.deskLabelRight } }
                        Text { textFormat: Text.PlainText; text: radioItem.modelData
                               color: Theme.text
                               style: win.deskMenuTextStyle
                               styleColor: win.deskMenuHalo
                               anchors.verticalCenter: parent.verticalCenter
                               font.family: Theme.font
                               font.pixelSize: Theme.callout } }
                    // Sibling of the Row, not a Row child: a fill
                    // anchor inside Row is illegal ("Row will not
                    // function", 4 warnings per delegate pair).
                    MouseArea { anchors.fill: parent
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: "Label position "
                                         + radioItem.modelData
                        Accessible.checked:
                            (radioItem.modelData === "Right")
                            === win.deskLabelRight
                        onClicked: {
                            win.deskLabelRight =
                                radioItem.modelData === "Right"
                            win.saveDeskPref("label-position",
                                             radioItem.modelData) } } } } }
            Repeater { model: [
                    { label: "Show item info", key: "show-info" },
                    { label: "Show icon preview", key: "show-preview" } ]
                Item { id: checkItem
                    required property var modelData
                    width: checkRow.implicitWidth; height: 20
                    readonly property bool on:
                        checkItem.modelData.key === "show-info"
                        ? win.deskShowInfo : win.deskShowPreview
                Row { id: checkRow; spacing: 8
                    Rectangle { width: 16; height: 16; radius: 4
                        anchors.verticalCenter: parent.verticalCenter
                        color: checkItem.on ? Theme.accent : "transparent"
                        border.color: Theme.muted; border.width: 1
                        GlassUI.GlassIcon { anchors.centerIn: parent
                            visible: checkItem.on
                            name: "check"; width: 11; height: 11
                            color: "white" } }
                    Text { textFormat: Text.PlainText; text: checkItem.modelData.label
                           color: Theme.text
                           style: win.deskMenuTextStyle
                           styleColor: win.deskMenuHalo
                           anchors.verticalCenter: parent.verticalCenter
                           font.family: Theme.font
                           font.pixelSize: Theme.callout } }
                // Sibling of the Row (fill anchor inside Row is
                // illegal, as the radio rows above).
                MouseArea { anchors.fill: parent
                    Accessible.role: Accessible.CheckBox
                    Accessible.name: checkItem.modelData.label
                    Accessible.checked: checkItem.on
                    onClicked: {
                        if (checkItem.modelData.key === "show-info") {
                            win.deskShowInfo = !win.deskShowInfo
                            win.saveDeskPref("show-info",
                                             win.deskShowInfo)
                        } else {
                            win.deskShowPreview = !win.deskShowPreview
                            win.saveDeskPref("show-preview",
                                             win.deskShowPreview) } } } } }
        } } }
    // Real Stack By / Sort By popups (was cycle-on-click
    // with a chevron promising a menu that never opened).
    readonly property var deskPopupOptions: win.deskPopup === "stack"
        ? ["None", "Kind"]
        : ["None", "Name", "Kind", "Date Modified",
           "Date Added", "Size"]
    GlassPanel { z: 46
        visible: win.viewOptionsOpen && win.deskPopup !== ""
                 && !ShellState.locked
        backdropSurface: "wallpaper"; backdropAnchor: "full"
        width: 180
        height: win.deskPopupOptions.length * 28 + 12
        radius: Theme.radiusMenu; color: Theme.glass
        x: win.deskRtl ? viewOpts.x + 84
                       : Math.max(6, viewOpts.x + viewOpts.width
                                     - width - 14)
        y: viewOpts.y + (win.deskPopup === "stack" ? 66 : 102)
        Column { anchors.fill: parent; anchors.margins: 6
            Repeater { model: win.deskPopupOptions
                Item { id: popupRow
                    required property string modelData
                    width: parent.width; height: 28
                    readonly property bool current:
                        win.deskPopup === "stack"
                        ? (win.deskStacks
                           === (popupRow.modelData === "Kind"))
                        : win.deskSort === popupRow.modelData
                    Accessible.role: Accessible.MenuItem
                    Accessible.name: popupRow.modelData
                    Accessible.checked: popupRow.current
                    Accessible.onPressAction: popupArea.activate()
                    Rectangle { anchors.fill: parent
                        radius: Theme.radiusMenuItem
                        color: popupHover.hovered
                            ? Theme.accent : "transparent" }
                    HoverHandler { id: popupHover }
                    Text { textFormat: Text.PlainText; anchors.left: parent.left
                        anchors.leftMargin: 28
                        anchors.verticalCenter: parent.verticalCenter
                        text: popupRow.modelData
                        color: popupHover.hovered
                            ? "white" : Theme.text
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSize }
                    GlassUI.GlassIcon {
                        visible: popupRow.current
                        anchors.left: parent.left
                        anchors.leftMargin: 8
                        anchors.verticalCenter: parent.verticalCenter
                        name: "check"; width: 13; height: 13
                        color: popupHover.hovered
                            ? "white" : Theme.accent }
                    MouseArea { id: popupArea
                        anchors.fill: parent
                        function activate() {
                            if (win.deskPopup === "stack") {
                                win.deskStacks =
                                    popupRow.modelData === "Kind"
                                win.deskStacksExpanded = ""
                                win.saveDeskPref("stacks",
                                                 win.deskStacks)
                            } else win.setDeskSort(
                                         popupRow.modelData)
                            win.deskPopup = "" }
                        onClicked: activate() } } } } }

    Rectangle { z: 47; radius: 10; height: 28
        visible: win.deskStatus !== "" && !ShellState.locked
        width: Math.min(win.width - 24,
                        statusText.implicitWidth + 24)
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom; anchors.bottomMargin: 96
        color: Qt.rgba(0, 0, 0, 0.72)
        Accessible.role: Accessible.AlertMessage
        Accessible.name: win.deskStatus
        Text { textFormat: Text.PlainText; id: statusText; anchors.centerIn: parent
            width: parent.width - 16; elide: Text.ElideMiddle
            horizontalAlignment: Text.AlignHCenter
            text: win.deskStatus; color: "white"
            font.family: Theme.font; font.pixelSize: 12 } }
    Rectangle { z: 47; radius: 10; height: 28
        visible: win.deskOverflowCount > 0
                 && win.showDesktopItems && !ShellState.locked
        width: overflowText.implicitWidth + 24
        x: win.deskRtl ? 14 : win.width - width - 14
        anchors.bottom: parent.bottom; anchors.bottomMargin: 56
        color: Qt.rgba(0, 0, 0, 0.72)
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Show all desktop items in Files")
        Accessible.onPressAction: Apps.openPath(win.desktopDir)
        Text { textFormat: Text.PlainText; id: overflowText; anchors.centerIn: parent
            text: "+" + win.deskOverflowCount + qsTr(" more")
            color: "white"; font.family: Theme.font
            font.pixelSize: 12; font.weight: Font.DemiBold }
        MouseArea { anchors.fill: parent
            onClicked: Apps.openPath(win.desktopDir) } }
    Rectangle { z: 47; radius: 10; height: 28
        visible: art.status === Image.Error && win.source !== ""
                 && !ShellState.locked
        width: Math.min(win.width - 24,
                        artErrorText.implicitWidth + 24)
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.top: parent.top; anchors.topMargin: 44
        color: Qt.rgba(0, 0, 0, 0.72)
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Picture unavailable. Open Wallpaper settings")
        Accessible.onPressAction:
            Apps.launchExec("glass-settings --pane=Wallpaper")
        Text { textFormat: Text.PlainText; id: artErrorText; anchors.centerIn: parent
            text: qsTr("Picture unavailable — showing fallback")
            color: "white"; font.family: Theme.font
            font.pixelSize: 12 }
        MouseArea { anchors.fill: parent
            onClicked: Apps.launchExec(
                "glass-settings --pane=Wallpaper") } }

    // Drag-to-edge tile preview (prototype): accent rect +
    // label pill, shown while dragging a window to an edge,
    // committed on release by the KWin tile manager. Painted
    // on the wallpaper (Background) layer: below the dragged
    // window, above the picture -- no extra layer surface to
    // steal the drag. Rect is global compositor coordinates;
    // this surface is anchored full-output at 0,0.
    Rectangle {
        id: tilePreview
        z: 500
        visible: FocusedApp.tilePreviewZone !== ""
        x: FocusedApp.tilePreviewX - win.x
        y: FocusedApp.tilePreviewY - win.y
        width: FocusedApp.tilePreviewWidth
        height: FocusedApp.tilePreviewHeight
        radius: 18
        // batch877 F8: RT/IC strengthen the wash + border;
        // Clear stays truly clear (accent wash only, no veil,
        // no shadow). Behaviours are reduceMotion-gated.
        color: Qt.rgba(Theme.accent.r, Theme.accent.g,
                       Theme.accent.b,
                       (Theme.increaseContrast
                        || Theme.reduceTransparency) ? 0.38 : 0.22)
        border.width: (Theme.increaseContrast
                       || Theme.reduceTransparency) ? 3 : 2
        border.color: Theme.accent
        Accessible.role: Accessible.AlertMessage
        Accessible.name: FocusedApp.tilePreviewLabel
        Behavior on x { enabled: !Theme.reduceMotion
            NumberAnimation { duration: 150
                easing.type: Easing.OutCubic } }
        Behavior on y { enabled: !Theme.reduceMotion
            NumberAnimation { duration: 150
                easing.type: Easing.OutCubic } }
        Behavior on width { enabled: !Theme.reduceMotion
            NumberAnimation { duration: 150
                easing.type: Easing.OutCubic } }
        Behavior on height { enabled: !Theme.reduceMotion
            NumberAnimation { duration: 150
                easing.type: Easing.OutCubic } }
        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.top: parent.top; anchors.topMargin: 12
            // batch877 F8/F10: pill capped to the preview rect,
            // label elides, PlainText, RTL mirrors; stronger
            // backing under IC/RT. No shadow (Dec 24 removal).
            width: Math.min(tilePreviewLabel.implicitWidth + 24,
                            Math.max(48, tilePreview.width - 24))
            height: 24; radius: 12
            clip: true
            LayoutMirroring.enabled: Qt.application.layoutDirection
                                     === Qt.RightToLeft
            color: Qt.rgba(0, 0, 0,
                           (Theme.increaseContrast
                            || Theme.reduceTransparency) ? 0.8 : 0.55)
            Text {
                id: tilePreviewLabel
                anchors.centerIn: parent
                width: parent.width - 24
                horizontalAlignment: Text.AlignHCenter
                text: FocusedApp.tilePreviewLabel
                textFormat: Text.PlainText
                elide: Text.ElideRight
                color: "white"; font.family: Theme.font
                font.pixelSize: 12; font.weight: Font.DemiBold
            }
        }
    }
}
