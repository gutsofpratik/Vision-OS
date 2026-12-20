// Real shell-surface screenshot proof (shell/tests).
//
// Instantiates ONE real overlay surface (Search / Launcher /
// NotificationCentre / Widgets / LockScreen) from shell/qml over
// the real wallpaper asset and grabs it composited in-scene at
// desktop geometry, same recipe as desktop-proof.qml: only the
// C++ backends are data stubs from the runner, every pixel of
// the surface is the shipped QML. No compositor, so KWin
// refraction/blur behind the clear glass is NOT proven here.
//
//   qml -I <import-root> surfaces-proof.qml -- \
//       --surface=search|launcher|nc|widgets|lock \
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

    SearchOverlay { id: searchWin }
    Launcher { id: launcherWin }
    NotificationCentre { id: ncWin }
    WidgetsPanel { id: widgetsWin }
    LockScreen { id: lockWin }
    Wallpaper { id: desktopWin }

    function target() {
        if (root.surface === "launcher") return launcherWin
        if (root.surface === "nc") return ncWin
        if (root.surface === "widgets") return widgetsWin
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
            ShellState.searchOpen = true }
        else if (root.surface === "launcher")
            ShellState.launcherOpen = true
        else if (root.surface === "nc")
            ShellState.notificationsOpen = true
        else if (root.surface === "widgets")
            ShellState.widgetsOpen = true
        else if (root.surface === "lock") ShellState.locked = true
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
            desktopWin.deskMenuX = 980
            desktopWin.deskMenuY = 300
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
        x: root.surface === "nc" || root.surface === "widgets"
           ? root.width - width - 8
           : (root.width - width) / 2
        // Search is layer-shell top-anchored in session (its
        // 180 top pad is inside the surface): composite at
        // y=0, not centred, or the proof floats it mid-screen.
        y: root.surface === "lock" || root.surface === "desktop"
           || root.surface === "search" ? 0
           : root.surface === "nc" || root.surface === "widgets"
             ? 36 : Math.max(36, (root.height - height) / 2)
        Image { id: surfImg } }

    Timer {
        id: grabTimer
        interval: 3000 // layout, icons, entrance settle
        onTriggered: {
            // Surface onCompleted may re-read appearance from
            // prefs; re-assert the variant before grabbing
            // (desktop-proof lesson).
            Theme.light = root.variant === "light"
            if (root.surface === "desktop")
                desktopWin.source = "file://" + root.wallpaper
            grabDelay.start()
        }
    }
    Timer {
        id: grabDelay
        interval: 1000
        onTriggered: {
            var win = root.target()
            console.log("surfaces-proof " + root.surface
                        + " visible=" + win.visible
                        + " size=" + win.width + "x" + win.height)
            // Grab the panel item itself for Launcher: the
            // shipped window is transparent with the panel
            // inset 8px, and grabbing the whole contentItem
            // composites that transparent margin (and the
            // rounded corners) as opaque black in the
            // software renderer -- the black frame the
            // compositor never draws. The panel then sits
            // exactly where its GlassBackdrop qa offset
            // already places it.
            var grabItem = win.contentItem
            var grabW = win.width, grabH = win.height
            if (root.surface === "launcher") {
                var kids = win.contentItem.children
                for (var k = 0; k < kids.length; ++k)
                    if (kids[k].objectName === "launcherPanel") {
                        grabItem = kids[k]
                        grabW = kids[k].width
                        grabH = kids[k].height
                    }
            }
            grabItem.grabToImage(function(r) {
                surfImg.source = r.url
                surfImg.x = 0; surfImg.y = 0
                surfImg.width = grabW
                surfImg.height = grabH
                surfWrap.width = grabW
                surfWrap.height = grabH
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
