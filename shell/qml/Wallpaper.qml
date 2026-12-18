pragma ComponentBehavior: Bound
import QtQuick
import QtQml
import QtQuick.Window
import GlassShell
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
    property bool stageOn: false
    function refresh() {
        win.source = ShellPrefs.wallpaperSource(false, Theme.light, win.qaDir)
        win.fill = ShellPrefs.wallpaperFill(false)
        win.revealMode = String(ShellPrefs.sharedGet(
            "customize/desktop-dock-click-wallpaper-to-reveal-desktop",
            "Always"))
        var st = ShellPrefs.sharedGet(
            "customize/desktop-dock-stage-manager", "")
        win.stageOn = st === true || st === "true" || st === 1
                      || st === "1"
        win.refreshShuffle()
    }
    MouseArea { anchors.fill: parent
        onClicked: {
            if (win.revealMode === "Always"
                    || (win.revealMode === "Only in Stage"
                        && win.stageOn))
                System.showDesktop()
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
        shuffleTimer.interval = win.shuffleCadence === "Every day"
            ? 24 * 60 * 60 * 1000 : 60 * 60 * 1000
        shuffleTimer.running = win.shuffle
            && win.shuffleCadence !== "At login"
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
        // "At login" cadence: one rotation per shell start.
        if (win.shuffle && win.shuffleCadence === "At login")
            win.rotateWallpaper()
    }
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() { win.refresh() } }
    Connections { target: Theme
                  function onLightChanged() { win.refresh() } }
    // Procedural fallback: broad architectural folds, luminous shoulder,
    // calm centre — same geometry the shipped art was rendered from.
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
    Canvas { anchors.fill: parent
        visible: art.status !== Image.Ready
                 || win.fill === "fit" || win.fill === "centre"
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
    }
    // AnimatedImage so a GIF/WebP picture actually animates;
    // Accessibility > Auto-play animated images gates playback
    // (off = first frame, still shown).
    AnimatedImage { id: art; anchors.fill: parent
        asynchronous: true; cache: false
        playing: Theme.autoPlayAnimated
        source: win.source
        fillMode: win.fill === "fit" ? Image.PreserveAspectFit
                : win.fill === "stretch" ? Image.Stretch
                : win.fill === "centre" ? Image.Pad
                : Image.PreserveAspectCrop
    }
}
