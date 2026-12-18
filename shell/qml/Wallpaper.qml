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
    function refresh() {
        win.source = ShellPrefs.wallpaperSource(false, Theme.light, win.qaDir)
        win.fill = ShellPrefs.wallpaperFill(false)
    }
    Component.onCompleted: win.refresh()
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
    Repeater { model: [
            { x: 0.16, y: 0.10, r: 980, d: "#3a4a86", l: "#f7e3c2", o: 0.55 },
            { x: 0.86, y: 0.22, r: 820, d: "#5b3f7d", l: "#e8cfe0", o: 0.45 },
            { x: 0.58, y: 0.92, r: 1080, d: "#1d4e6e", l: "#c9d8e8", o: 0.50 },
            { x: 0.30, y: 0.62, r: 640, d: "#7a4a3a", l: "#f2d7bd", o: 0.34 } ]
        delegate: Rectangle { id: pool; required property var modelData
            visible: art.status !== Image.Ready
                     || win.fill === "fit" || win.fill === "centre"
            width: pool.modelData.r; height: pool.modelData.r
            radius: pool.modelData.r / 2
            x: win.width * pool.modelData.x - width / 2
            y: win.height * pool.modelData.y - height / 2
            opacity: pool.modelData.o
            color: Theme.light ? pool.modelData.l : pool.modelData.d } }
    Image { id: art; anchors.fill: parent
        asynchronous: true; cache: false
        source: win.source
        fillMode: win.fill === "fit" ? Image.PreserveAspectFit
                : win.fill === "stretch" ? Image.Stretch
                : win.fill === "centre" ? Image.Pad
                : Image.PreserveAspectCrop
    }
}
