// Real shell-surface screenshot proof (shell/tests).
//
// Instantiates ONE real overlay surface (Search / Launcher /
// NotificationCentre / BannerToasts / StageStrip / Widgets / Accessibility / LockScreen) from shell/qml over
// the real wallpaper asset and grabs it composited in-scene at
// desktop geometry, same recipe as desktop-proof.qml: only the
// C++ backends are data stubs from the runner, every pixel of
// the surface is the shipped QML. No compositor, so KWin
// refraction/blur behind the clear glass is NOT proven here.
//
//   qml -I <import-root> surfaces-proof.qml -- \
//       --surface=search|launcher|nc|banners|stage|widgets|accessibility|lock \
//       --variant=dark|light --out=/path/out.png \
//       --wallpaper=/path/wall.jpg
import QtQuick
import QtQuick.Window
import GlassShell

Window {
    id: root
    width: 1600; height: 1000
    visible: true
    color: "black"
    title: "Vision surfaces proof"

    property string surface: "search"
    property string variant: "dark"
    property string outPath: ""
    property string wallpaper: ""
    property string searchText: ""
    property string widgetsState: ""
    property string deskMenuX: ""
    property string deskMenuY: ""

    SearchOverlay { id: searchWin }
    Launcher { id: launcherWin }
    NotificationCentre { id: ncWin }
    BannerToasts { id: bannersWin }
    StageStrip { id: stageWin }
    WidgetsPanel { id: widgetsWin }
    AccessibilityPanel { id: accessibilityWin }
    LockScreen { id: lockWin }
    Wallpaper { id: desktopWin }

    function target() {
        if (root.surface === "launcher") return launcherWin
        if (root.surface === "nc") return ncWin
        if (root.surface === "banners") return bannersWin
        if (root.surface === "stage") return stageWin
        if (root.surface === "widgets") return widgetsWin
        if (root.surface === "accessibility") return accessibilityWin
        if (root.surface === "lock") return lockWin
        if (root.surface === "desktop") return desktopWin
        return searchWin
    }

    Component.onCompleted: {
        var args = Qt.application.arguments
        for (var i = 0; i < args.length; ++i) {
            if (args[i].indexOf("--surface=") === 0)
                root.surface = args[i].substring(10)
            else if (args[i].indexOf("--variant=") === 0)
                root.variant = args[i].substring(10)
            else if (args[i].indexOf("--out=") === 0)
                root.outPath = args[i].substring(6)
            else if (args[i].indexOf("--wallpaper=") === 0)
                root.wallpaper = args[i].substring(12)
            else if (args[i].indexOf("--search-text=") === 0)
                root.searchText = args[i].substring(14)
            else if (args[i].indexOf("--widgets-state=") === 0)
                root.widgetsState = args[i].substring(16)
            else if (args[i].indexOf("--desk-menu-x=") === 0)
                root.deskMenuX = args[i].substring(14)
            else if (args[i].indexOf("--desk-menu-y=") === 0)
                root.deskMenuY = args[i].substring(14)
        }
        Theme.light = root.variant === "light"
        Theme.reduceMotion = true
        var win = root.target()
        // Native surface geometry (Search 512 wide, NC/widgets
        // one right column, Launcher 896x648); only the lock
        // screen is a full-desktop surface.
        if (root.surface === "lock" || root.surface === "desktop") {
            win.width = root.width
            win.height = root.height
        }
        if (root.surface === "search") {
            // Typing proof: real pending-handoff path SearchOverlay
            // itself consumes on visible (emoji/look-up handoff).
            if (root.searchText !== "")
                ShellState.pendingSearchText = root.searchText
            ShellState.showPanel("search") }
        else if (root.surface === "launcher")
            ShellState.showPanel("launcher")
        else if (root.surface === "nc")
            ShellState.showPanel("notifications")
        // Banners show themselves from the seeded store
        // (GLASS_QA_NOTIFICATIONS=1); nothing to open.
        else if (root.surface === "widgets")
            ShellState.showPanel("widgets")
        else if (root.surface === "accessibility")
            ShellState.showPanel("accessibility")
        else if (root.surface === "lock") ShellState.locked = true
        if (win.entered !== undefined) win.entered = true
        win.visible = true
        // No injected backdrop rectangle (batch4: the stretched
        // wallpaper inset read as a broken hard-edged panel).
        // Each surface's own GlassBackdrop paints the blurred+
        // refracted wallpaper inside its glass, aligned via
        // qa/surface-offset-* to where surfImg composites it;
        // transparent areas grab as transparent over the proof
        // wallpaper, like the compositor.
        if (root.surface === "desktop") {
            // Desktop right-click proof: mac context strings
            // (New Folder / Change Wallpaper / Sort By...).
            desktopWin.deskMenuX = root.deskMenuX !== ""
                ? Number(root.deskMenuX) : 980
            desktopWin.deskMenuY = root.deskMenuY !== ""
                ? Number(root.deskMenuY) : 300
            // Batch58: GLASS_QA_DESKTOP=viewoptions (qa/desktop)
            // opens View Options in Wallpaper.onCompleted; do
            // not also open the context menu over it.
            if (ShellPrefs.getString("qa/desktop", "")
                    !== "viewoptions")
                desktopWin.deskCtxOpen = true
        }
        grabTimer.start()
    }

    Image {
        anchors.fill: parent
        source: root.wallpaper !== "" ? "file://" + root.wallpaper : ""
        fillMode: Image.PreserveAspectCrop
        smooth: true
    }
    // Margin crop wrapper: clip Item sized to the surface
    // minus its transparent margin, grab image offset by
    // -inset inside it. (Image.sourceClipRect proved
    // unreliable here -- crop dropped, black frame stayed.)
    Item { id: surfWrap; clip: true
        // Desktop placement: Search/Launcher centred, NC and
        // widgets in the right column under the menu bar,
        // lock full-bleed.
        x: root.surface === "stage" ? 0
           : root.surface === "nc" || root.surface === "banners"
           || root.surface === "widgets"
           || root.surface === "accessibility"
           ? root.width - width - 8
           : (root.width - width) / 2
        // Search is layer-shell top-anchored in session (its
        // 180 top pad is inside the surface): composite at
        // y=0, not centred, or the proof floats it mid-screen.
        y: root.surface === "lock" || root.surface === "desktop"
           || root.surface === "search" ? 0
           : root.surface === "nc" || root.surface === "banners"
             || root.surface === "widgets"
             || root.surface === "accessibility"
             ? 36 : Math.max(36, (root.height - height) / 2)
        Image { id: surfImg } }

    // Settle gate (batch19: proof was lying): a fixed timer
    // grabbed before async app icons / GlassBackdrop canvas
    // paints landed -- Launcher dark lost 18/20 icons, Search
    // rest showed a black slab, and which variant broke
    // flipped between runs. Poll until no Image is Loading,
    // every GlassBackdrop has painted, and the item count is
    // stable across two polls (delegates still being created
    // change it). Timeout logs loudly instead of silently
    // saving a lying proof.
    property int settleWaits: 0
    property int settleLastCount: -1
    function settleState(item, st) {
        if (!item) return
        if ("painted" in item && "effSource" in item) {
            st.backdrops++
            if (item.visible && item.effSource !== ""
                    && !item.painted) st.pending++
        }
        if ("status" in item && "fillMode" in item
                && "sourceSize" in item) {
            st.images++
            if (item.status === Image.Loading) st.pending++
        }
        var kids = item.children || []
        for (var i = 0; i < kids.length; ++i)
            root.settleState(kids[i], st)
    }
    Timer {
        id: grabTimer
        interval: 3000 // layout, icons, entrance settle
        onTriggered: {
            // Surface onCompleted may re-read appearance from
            // prefs; re-assert the variant before the settle
            // poll so any repaint it triggers is waited out
            // (desktop-proof lesson).
            Theme.light = root.variant === "light"
            // Widgets editing/empty proof (batch42): seed the
            // layout here, after the panel's own onCompleted
            // loadLayout, so the floating Removed/empty text
            // layer renders over the wallpaper in-scene.
            // Scroll-bar proof (batch75): qa/scrollbars seeds
            // Theme.scrollBars (e.g. Always) so an overflowing
            // list's thumb renders at rest; empty = Automatic
            // shipped default, which hides at rest.
            var qaBars = ShellPrefs.getString("qa/scrollbars", "")
            if (qaBars !== "") Theme.scrollBars = qaBars
            if (root.surface === "widgets"
                    && root.widgetsState !== "") {
                var lay = widgetsWin.defaults()
                for (var wi = 0; wi < lay.length; ++wi) {
                    // large (batch75): weather card large so
                    // its H/L + as-of line renders; largeall:
                    // every card large, so the column overflows
                    // and the scroll-bar thumb can render.
                    lay[wi].visible = root.widgetsState === "large"
                        || root.widgetsState === "largeall"
                        || (root.widgetsState === "editing"
                            && wi === 0)
                    lay[wi].large = root.widgetsState === "largeall"
                        || (root.widgetsState === "large"
                            && lay[wi].id === "weather")
                }
                widgetsWin.layout = lay
                widgetsWin.refreshLayoutCaches()
                widgetsWin.editing = root.widgetsState
                    === "editing"
                console.log("surfaces-proof widgets-state "
                            + root.widgetsState + " shown="
                            + widgetsWin.shown().length
                            + " hidden="
                            + widgetsWin.hidden().length)
            }
            if (root.surface === "desktop")
                desktopWin.source = "file://" + root.wallpaper
            var st = { images: 0, backdrops: 0, pending: 0 }
            root.settleState(root.target().contentItem, st)
            var count = st.images + st.backdrops
            var stable = count === root.settleLastCount
            root.settleLastCount = count
            if ((st.pending > 0 || !stable)
                    && root.settleWaits < 80) {
                ++root.settleWaits
                grabTimer.interval = 250
                grabTimer.restart()
                return
            }
            console.log("surfaces-proof settle " + root.surface
                        + " " + root.variant
                        + " images=" + st.images
                        + " backdrops=" + st.backdrops
                        + " pending=" + st.pending
                        + " waits=" + root.settleWaits
                        + (st.pending > 0
                           ? " SETTLE-TIMEOUT proof may lie" : ""))
            grabDelay.start()
        }
    }
    Timer {
        id: grabDelay
        interval: 400
        onTriggered: {
            var win = root.target()
            console.log("surfaces-proof " + root.surface
                        + " visible=" + win.visible
                        + " size=" + win.width + "x" + win.height)
            // Grab the panel item itself for Launcher/Search:
            // the shipped window is transparent around the
            // panel (Launcher 8px inset; Search 180px top pad
            // + 8px sides), and grabbing the whole contentItem
            // composites that transparent area as opaque black
            // in the software renderer -- the black slab/frame
            // the compositor never draws (batch19 Search-rest
            // slab root cause: harness, not product). The
            // panel composites at its real desktop offset.
            var grabItem = win.contentItem
            var grabW = win.width, grabH = win.height
            var panelName = root.surface === "launcher"
                ? "launcherPanel"
                : root.surface === "search" ? "searchPanel" : ""
            if (panelName !== "") {
                var kids = win.contentItem.children
                for (var k = 0; k < kids.length; ++k)
                    if (kids[k].objectName === panelName) {
                        grabItem = kids[k]
                        grabW = kids[k].width
                        grabH = kids[k].height
                    }
            }
            var originX = (root.width - win.width) / 2
            var originY = root.surface === "search" ? 0
                : Math.max(36, (root.height - win.height) / 2)
            grabItem.grabToImage(function(r) {
                surfImg.source = r.url
                surfImg.x = 0; surfImg.y = 0
                surfImg.width = grabW
                surfImg.height = grabH
                surfWrap.width = grabW
                surfWrap.height = grabH
                if (grabItem !== win.contentItem) {
                    surfWrap.x = originX + grabItem.x
                    surfWrap.y = originY + grabItem.y
                }
                saveTimer.start()
            }, Qt.size(grabW, grabH))
        }
    }
    Timer {
        id: saveTimer
        interval: 400
        onTriggered: {
            root.contentItem.grabToImage(function(r) {
                if (r.saveToFile(root.outPath)) {
                    console.log("surfaces-proof: saved "
                                + root.surface + " " + root.variant
                                + " -> " + root.outPath)
                    Qt.exit(0)
                } else {
                    console.error("surfaces-proof: save failed")
                    Qt.exit(2)
                }
            }, Qt.size(root.width, root.height))
        }
    }
}
