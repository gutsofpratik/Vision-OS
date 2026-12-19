#!/bin/sh
# Real desktop screenshot proof: render desktop-proof.qml, which
# instantiates the REAL MenuBar/Dock/ControlCentre QML over the
# real wallpaper asset, dark + light. Only C++ backends are data
# stubs (generated below); GlassIcon's qrc: icon path is rewritten
# to the vendored MacTahoe files on disk (same SVGs the package
# embeds). Fresh timestamped filenames, never overwrite a proof.
#
# Usage: sh shell/tests/run-desktop-proof.sh [output-dir]
# Needs Qt6 Quick qml tool (QML_BIN overrides lookup).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
shell=$(dirname -- "$here")
root=$(dirname -- "$shell")
outdir=${1:-"$root/screenshots"}
mkdir -p "$outdir"
outdir=$(CDPATH= cd -- "$outdir" && pwd)

qml_bin=${QML_BIN:-}
if [ -z "$qml_bin" ]; then
    for cand in qml6 qml /usr/lib/qt6/bin/qml \
                /usr/libexec/qt6/qml /usr/lib/qt6/libexec/qml; do
        if command -v "$cand" >/dev/null 2>&1; then
            qml_bin=$cand; break
        fi
    done
fi
if [ -z "$qml_bin" ]; then
    echo "run-desktop-proof: no Qt6 qml tool found" >&2; exit 1
fi

ICON_DIR=${ICON_DIR:-/usr/share/icons/MacTahoe}
work=$(mktemp -d)
[ -n "${KEEP_WORK:-}" ] || trap 'rm -rf "$work"' EXIT
echo "work: $work" >&2
mkdir -p "$work/GlassShell" "$work/GlassUI" "$work/home"
cp "$shell"/qml/*.qml "$work/GlassShell/"
cp "$root"/apps/glass-ui/qml/*.qml "$root"/apps/glass-ui/qml/*.js \
   "$work/GlassUI/"
# Same MacTahoe SVGs, file path instead of embedded qrc:.
sed -i "s|qrc:/glass-ui/system-icons/|file://$root/assets/system-icons/mactahoe/|g" \
    "$work/GlassUI/GlassIcon.qml"

# ---- backend data stubs (values only, no UI) ----
cat > "$work/GlassShell/System.qml" <<'EOF'
pragma Singleton
import QtQuick
QtObject {
    signal changed()
    property int battery: 86
    property bool wifiOn: true
    property bool wifiAvailable: true
    property bool bluetoothOn: true
    property bool bluetoothAvailable: true
    property bool vpnActive: false
    property string vpnName: ""
    property int brightness: 72
    property int volume: 45
    property bool volumeMuted: false
    property string userName: "Pratik"
    property string dictationState: "idle"
    property string dictationStatus: ""
    property var displayModes: []
    function refresh() {}
    function setWifi(v) { wifiOn = v }
    function setBluetooth(v) { bluetoothOn = v }
    function setBrightness(v) { brightness = v }
    function setVolume(v) { volume = v }
    function setMuted(v) { volumeMuted = v }
    function setDisplayMode(m) {}
    function dictationToggle() {}
    function playEarcon(n) {}
    function overview() {}
    function showDesktop() {}
    function switchDesktop(n) {}
    function minimiseFocusedWindow() { return false }
    function applyHoldOptionTiling() {}
    function applyHotCornerModifier() {}
}
EOF
cat > "$work/GlassShell/Apps.qml" <<EOF
pragma Singleton
import QtQuick
QtObject {
    signal countChanged()
    signal trashChanged()
    // QA pinned set (Dock.qml qaPinned names) with icon files from
    // the installed theme dir the runner resolved (ICON_DIR).
    property var dock: [
        { name: "Files", exec: "", running: true, recent: false,
          icon: "$ICON_DIR/apps/scalable/file-manager.svg" },
        { name: "Settings", exec: "", running: false, recent: false,
          icon: "$ICON_DIR/apps/scalable/preferences-system.svg" },
        { name: "Terminal", exec: "", running: false, recent: false,
          icon: "$ICON_DIR/apps/scalable/terminal.svg" },
        { name: "Text Editor", exec: "", running: false, recent: false,
          icon: "$ICON_DIR/apps/scalable/accessories-text-editor.svg" },
        { name: "Calculator", exec: "", running: false, recent: false,
          icon: "$ICON_DIR/apps/scalable/accessories-calculator.svg" },
        { name: "Photos", exec: "", running: false, recent: false,
          icon: "$ICON_DIR/apps/scalable/org.gnome.Loupe.svg" },
        { name: "Store", exec: "", running: false, recent: false,
          icon: "$ICON_DIR/apps/scalable/org.glassos.Store.svg" },
        { name: "Activity Monitor", exec: "", running: false,
          recent: false,
          icon: "$ICON_DIR/apps/scalable/org.glassos.ActivityMonitor.svg" } ]
    property int trashCount: 0
    property bool trashEmpty: true
    function resolveIconName(n) {
        if (n === "org.glassos.Launchpad")
            return "$ICON_DIR/apps/scalable/view-app-grid.svg"
        if (n.indexOf("user-trash") === 0)
            return "$ICON_DIR/places/scalable/user-trash.svg"
        if (n === "org.glassos.Downloads")
            return "$ICON_DIR/places/scalable/folder-download.svg"
        return ""
    }
    function refreshRunning() {}
    function refreshTrash() {}
    function reload() {}
    function launchExec(e) {}
    function openDownloads() {}
    function openTrash() {}
    function emptyTrash() {}
}
EOF
cat > "$work/GlassShell/FocusedApp.qml" <<'EOF'
pragma Singleton
import QtQuick
QtObject {
    signal changed()
    property string appName: "Files"
    property bool isGlass: true
    property bool canBack: false
    property bool canUndo: false
    property bool canRedo: false
    property var menus: [
        { title: "File", items: [] },
        { title: "Edit", items: [] },
        { title: "View", items: [] },
        { title: "Go", items: [] },
        { title: "Window", items: [] },
        { title: "Help", items: [] } ]
    function invokeAction(a, i) {}
}
EOF
cat > "$work/GlassShell/ShellPrefs.qml" <<'EOF'
pragma Singleton
import QtQuick
QtObject {
    signal sharedPrefsChanged()
    function appearanceLight() {
        // Follow --variant so CC onCompleted cannot reset the
        // light proof back to dark ink on light wallpaper.
        var args = Qt.application.arguments
        for (var i = 0; i < args.length; ++i)
            if (args[i] === "--variant=light") return true
        return false
    }
    function setAppearanceLight(v) {}
    function getString(k, d) { return d }
    function setString(k, v) {}
    function sharedGet(k, d) { return d }
    function sharedSet(k, v) {}
    function inputLayouts() { return "us" }
    function sessionCount() { return 1 }
    function userFullName() { return "Pratik" }
    function wallpaperSource() { return "" }
    function wallpaperFill() { return "fill" }
    function wallpaperAverageColour() { return "transparent" }
    function publishGlassRects(r) {}
}
EOF
cat > "$work/GlassShell/Mpris.qml" <<'EOF'
pragma Singleton
import QtQuick
QtObject {
    signal changed()
    property bool available: false
    property string title: ""
    property string artist: ""
    property string album: ""
    property string artUrl: ""
    property string playerName: ""
    property string playbackStatus: "Stopped"
    property bool canPlayPause: false
    property bool canNext: false
    property bool canPrev: false
    function playPause() {}
    function next() {}
    function previous() {}
}
EOF
cat > "$work/GlassShell/Notifications.qml" <<'EOF'
pragma Singleton
import QtQuick
QtObject {
    signal changed()
    property var items: []
    property int count: 0
    property int badgeCount: 0
    property bool hideBadges: false
    property string focusMode: ""
    property string focusModeName: ""
    function setFocusMode(m) { focusMode = m }
}
EOF

# qmldir for both modules from the copied files.
{
    echo "module GlassShell"
    echo "singleton Theme 1.0 Theme.qml"
    echo "singleton ShellState 1.0 ShellState.qml"
    for n in System Apps FocusedApp ShellPrefs Mpris Notifications; do
        echo "singleton $n 1.0 $n.qml"
    done
    for f in "$work"/GlassShell/*.qml; do
        b=$(basename "$f" .qml)
        case "$b" in Theme|ShellState|System|Apps|FocusedApp|\
            ShellPrefs|Mpris|Notifications) continue;; esac
        echo "$b 1.0 $b.qml"
    done
} > "$work/GlassShell/qmldir"
cat > "$work/GlassUI/IconTint.qml" <<'EOF'
pragma Singleton
import QtQuick
// Harness-only tint (production uses C++ IconTint, no XHR/env):
// read vendored SVG, swap placeholder white, return data URI.
QtObject {
    property var _cache: ({})
    function tintedSource(url, hex) {
        var key = url + "|" + hex
        if (_cache[key]) return _cache[key]
        var xhr = new XMLHttpRequest()
        xhr.open("GET", url, false); xhr.send()
        var svg = xhr.responseText.replace(/#ffffff/gi, hex)
        var out = "data:image/svg+xml;utf8," + encodeURIComponent(svg)
        _cache[key] = out; return out
    }
}
EOF
cat > "$work/GlassUI/Prefs.qml" <<'EOF'
pragma Singleton
import QtQuick
// Theme mirrors Prefs live; the proof has no C++ backend, so
// stub the values (dark Clear defaults, variant flips Theme
// itself in desktop-proof.qml).
QtObject {
    property bool dark: true
    property string accent: "#0a84ff"
    property real glassAlpha: 0.2
    property bool reduceTransparency: false
    property bool increaseContrast: false
    property bool reduceMotion: false
}
EOF
{
    echo "module GlassUI"
    echo "singleton Theme 1.0 Theme.qml"
    echo "singleton Prefs 1.0 Prefs.qml"
    echo "singleton IconTint 1.0 IconTint.qml"
    for f in "$work"/GlassUI/*.qml; do
        b=$(basename "$f" .qml)
        case "$b" in Theme|Prefs|IconTint) continue;; esac
        echo "$b 1.0 $b.qml"
    done
} > "$work/GlassUI/qmldir"

stamp=$(date +%Y%m%d-%H%M%S)-$$
for variant in dark light; do
    out="$outdir/desktop-real-$stamp-$variant.png"
    wall="$root/assets/wallpapers/glass-aurora-glass-$variant.jpg"
    HOME="$work/home" XDG_CONFIG_HOME="$work/home/.config" \
    XDG_DATA_HOME="$work/home/.local/share" \
    QT_QPA_PLATFORM=${QT_QPA_PLATFORM:-offscreen} QSG_RHI_BACKEND=software \
    QML_XHR_ALLOW_FILE_READ=1 \
    QT_FORCE_STDERR_LOGGING=1 \
        timeout 60 "$qml_bin" -I "$work" \
            "$here/desktop-proof.qml" -- \
            "--variant=$variant" "--out=$out" "--wallpaper=$wall"
    if [ ! -s "$out" ]; then
        echo "run-desktop-proof: $variant produced no image" >&2
        exit 1
    fi
    echo "$variant: $out"
done
echo "DESKTOP PROOF SAVED (dark, light)"
