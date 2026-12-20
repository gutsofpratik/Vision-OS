#!/bin/sh
# Real desktop screenshot proof: render desktop-proof.qml, which
# instantiates the REAL MenuBar/Dock/ControlCentre QML over the
# real wallpaper asset, dark + light. Only C++ backends are data
# stubs (generated below); GlassIcon's qrc: icon path is rewritten
# to the vendored MacTahoe files on disk (same SVGs the package
# embeds). Fresh timestamped filenames, never overwrite a proof.
#
# Usage: sh shell/tests/run-desktop-proof.sh [output-dir] [surface]
#   surface (optional): search|launcher|nc|widgets|lock renders
#   surfaces-proof.qml for that one overlay instead of the
#   desktop trio.
# GLASS_QA_FOCUSED=desktop|files|linux|wine|waydroid|darling picks the
# focused-app stub (mirroring FocusedApp::applyQaFixture +
# genericMenus profile titles/items: foreign Window verbs and
# Close Window are real/enabled, Edit stays "In the app");
# GLASS_QA_OPEN_MENU=<title>
# opens that menu in the shot. Default: Files, no menu open.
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
mkdir -p "$work/GlassShell" "$work/GlassUI" "$work/home/Desktop/Projects"
# Seed desktop items so the desktop surface renders real icons.
: > "$work/home/Desktop/Notes.txt"
cp "$root/assets/wallpapers/glass-aurora-glass-dark.jpg" "$work/home/Desktop/Screenshot.jpg"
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
    // Surfaces-proof members (Search/Launcher/NC/Widgets/Lock).
    property bool authAvailable: true
    property bool authenticating: false
    property bool capsLock: false
    property bool capsLockKnown: true
    property string capsLockSource: ""
    property string passwordHint: ""
    function authenticate(p) {}
    function setCapsLockPolling(v) {}
    function refreshCapsLock() {}
    function noteCapsLockInference(v) {}
    function refreshBatteryOnly() {}
    function copyText(t) {}
    function clearClipboardHistory() {}
    function clipboardHistory() { return [] }
    function calendarEvents() { return [] }
    function contactResults(q) { return [] }
    function dictionaryResults(q) { return [] }
    function mailMessageResults(q) { return [] }
    function weatherWidget() {
        return { available: true, hasPlace: true, name: "Pune",
                 temp: 29, hi: 32, lo: 21, fahrenheit: false,
                 condition: "Sunny", stale: false } }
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
        if (n === "folder")
            return "$ICON_DIR/places/scalable/folder.svg"
        if (n === "text-x-generic")
            return "$ICON_DIR/mimes/scalable/text-x-generic.svg"
        return ""
    }
    function refreshRunning() {}
    function refreshTrash() {}
    function reload() {}
    function reloadIfChanged() {}
    function entries() { return [] }
    function launch(i) {}
    function searchFiles(q) { return [] }
    function openPath(p) {}
    function openWebSearch(q) {}
    function launchExec(e) {}
    function moveToTrash(p) {}
    function openDownloads() {}
    function openTrash() {}
    function emptyTrash() {}
}
EOF
# Focused-app stub values mirror the C++ QA fixtures
# (focusedapp.cpp applyQaFixture/genericMenus): foreign lanes get
# profile menus with honest disabled items, Files keeps its Go
# menu. Only the data is stubbed; MenuBar.qml is the real one.
qa_focused=${GLASS_QA_FOCUSED:-files}
case "$qa_focused" in
    desktop) qa_name=Files; qa_origin=desktop; qa_runtime=desktop ;;
    browser|linux|foreign) qa_name=Firefox; qa_origin=linux; qa_runtime=linux ;;
    wine) qa_name=Notepad; qa_origin=windows-wine; qa_runtime=wine ;;
    waydroid) qa_name=WhatsApp; qa_origin=android-waydroid; qa_runtime=waydroid ;;
    darling) qa_name=TextEdit; qa_origin=macos-darling; qa_runtime=darling ;;
    *) qa_focused=files; qa_name=Files; qa_origin=glass; qa_runtime=glass ;;
esac
if [ "$qa_focused" = desktop ]; then
    # Desktop fallback regression (Pratik Dec 20): no window
    # focused = Files owns the bar, Finder grammar incl. Go;
    # mirrors focusedapp.cpp desktop menus (Go live, Back gated,
    # selection/window items disabled with the reason).
    qa_is_glass=false; qa_is_foreign=false
    qa_menus='[
        { title: "File", items: [
            { label: "New Folder…", action: "app:new-folder", enabled: true, detail: "" },
            { label: "New Tab", action: "app:new-tab", enabled: true, detail: "" },
            { sep: true },
            { label: "Open", action: "app:open", enabled: false, detail: "Select an item" },
            { label: "Close Window", action: "app:close", enabled: false, detail: "No window" } ] },
        { title: "Edit", items: [
            { label: "Cut", action: "app:cut", enabled: false, detail: "Select an item" },
            { label: "Copy", action: "app:copy", enabled: false, detail: "Select an item" },
            { label: "Paste", action: "app:paste", enabled: false, detail: "Copy a file first" } ] },
        { title: "View", items: [
            { label: "as Icons", action: "app:view-icons", enabled: true, detail: "" },
            { label: "as List", action: "app:view-list", enabled: true, detail: "" },
            { label: "as Columns", action: "app:view-columns", enabled: true, detail: "" },
            { label: "as Gallery", action: "app:view-gallery", enabled: true, detail: "" } ] },
        { title: "Go", items: [
            { label: "Back", action: "app:go-back", enabled: false, detail: "Nowhere to go back to" },
            { label: "Forward", action: "app:go-forward", enabled: false, detail: "Nowhere to go forward to" },
            { sep: true },
            { label: "Home", action: "app:go-home", enabled: true, detail: "" },
            { label: "Desktop", action: "app:go-desktop", enabled: true, detail: "" },
            { label: "Documents", action: "app:go-documents", enabled: true, detail: "" },
            { label: "Downloads", action: "app:go-downloads", enabled: true, detail: "" },
            { label: "Applications", action: "app:go-applications", enabled: true, detail: "" },
            { label: "Computer", action: "app:go-computer", enabled: true, detail: "" },
            { sep: true },
            { label: "Go to Folder…", action: "app:go-to-folder", enabled: true, detail: "" },
            { label: "Trash", action: "app:go-trash", enabled: true, detail: "" } ] },
        { title: "Window", items: [
            { label: "Minimise", action: "app:minimise", enabled: false, detail: "No window" },
            { label: "Zoom", action: "app:zoom", enabled: false, detail: "No window" },
            { label: "Full Screen", action: "app:fullscreen", enabled: false, detail: "No window" },
            { sep: true },
            { label: "Close Shell Panels", action: "close-panels", enabled: true, detail: "" } ] },
        { title: "Help", items: [
            { label: "About Files", action: "app:about", enabled: true, detail: "" },
            { label: "Search Actions…", action: "search", enabled: true, detail: "" } ] } ]'
elif [ "$qa_focused" = files ]; then
    qa_is_glass=true; qa_is_foreign=false
    qa_menus='[
        { title: "File", items: [] },
        { title: "Edit", items: [] },
        { title: "View", items: [] },
        { title: "Go", items: [] },
        { title: "Window", items: [] },
        { title: "Help", items: [] } ]'
elif [ "$qa_focused" = browser ] || [ "$qa_focused" = linux ] || [ "$qa_focused" = foreign ]; then
    # Browser category profile (focusedapp.cpp categoryFor):
    # History/Bookmarks/Tabs/Develop with app shortcuts.
    qa_is_glass=false; qa_is_foreign=true
    qa_menus='[
        { title: "File", items: [
            { label: "New Tab", action: "app:key:ctrl+t", enabled: true, shortcut: "Ctrl+T" },
            { label: "New Window", action: "app:key:ctrl+n", enabled: true, shortcut: "Ctrl+N" },
            { sep: true },
            { label: "Close Tab", action: "app:key:ctrl+w", enabled: true, shortcut: "Ctrl+W" } ] },
        { title: "Edit", items: [
            { label: "Copy", action: "app:key:ctrl+c", enabled: true, shortcut: "Ctrl+C" },
            { label: "Paste", action: "app:key:ctrl+v", enabled: true, shortcut: "Ctrl+V" },
            { sep: true },
            { label: "Find…", action: "app:key:ctrl+f", enabled: true, shortcut: "Ctrl+F" } ] },
        { title: "View", items: [
            { label: "Reload Page", action: "app:key:ctrl+r", enabled: true, shortcut: "Ctrl+R" },
            { label: "Zoom In", action: "app:key:ctrl+plus", enabled: true, shortcut: "Ctrl++" } ] },
        { title: "History", items: [
            { label: "Back", action: "app:key:alt+Left", enabled: true, shortcut: "Alt+Left" },
            { label: "Forward", action: "app:key:alt+Right", enabled: true, shortcut: "Alt+Right" },
            { sep: true },
            { label: "Reopen Closed Tab", action: "app:key:ctrl+shift+t", enabled: true, shortcut: "Ctrl+Shift+T" },
            { label: "History", action: "app:key:ctrl+h", enabled: true, shortcut: "Ctrl+H" },
            { sep: true },
            { label: "Clear Browsing Data…", action: "app:key:ctrl+shift+Delete", enabled: true, shortcut: "Ctrl+Shift+Delete" } ] },
        { title: "Bookmarks", items: [
            { label: "Bookmark This Tab…", action: "app:key:ctrl+d", enabled: true, shortcut: "Ctrl+D" },
            { label: "Bookmark All Tabs…", action: "app:key:ctrl+shift+d", enabled: true, shortcut: "Ctrl+Shift+D" },
            { sep: true },
            { label: "Bookmarks Manager", action: "app:key:ctrl+shift+o", enabled: true, shortcut: "Ctrl+Shift+O" },
            { label: "Show Bookmarks Bar", action: "app:key:ctrl+shift+b", enabled: true, shortcut: "Ctrl+Shift+B" } ] },
        { title: "Tabs", items: [
            { label: "New Tab", action: "app:key:ctrl+t", enabled: true, shortcut: "Ctrl+T" },
            { label: "Next Tab", action: "app:key:ctrl+Tab", enabled: true, shortcut: "Ctrl+Tab" },
            { label: "Previous Tab", action: "app:key:ctrl+shift+Tab", enabled: true, shortcut: "Ctrl+Shift+Tab" } ] },
        { title: "Develop", items: [
            { label: "Developer Tools", action: "app:key:F12", enabled: true, shortcut: "F12" },
            { label: "View Source", action: "app:key:ctrl+u", enabled: true, shortcut: "Ctrl+U" },
            { label: "JavaScript Console", action: "app:key:ctrl+shift+j", enabled: true, shortcut: "Ctrl+Shift+J" } ] },
        { title: "Window", items: [
            { label: "Minimise", action: "app:minimise", enabled: true, detail: "" },
            { label: "Zoom", action: "app:zoom", enabled: true, detail: "" },
            { label: "Full Screen", action: "app:fullscreen", enabled: true, detail: "" } ] },
        { title: "Help", items: [
            { label: "About Firefox", action: "app:about", enabled: false, detail: "In the app" },
            { label: "Search Actions…", action: "search", enabled: true, detail: "" } ] } ]'
else
    qa_is_glass=false; qa_is_foreign=true
    qa_menus='[
        { title: "File", items: [
            { label: "Open Files", action: "files", enabled: true, detail: "" },
            { label: "Open Terminal", action: "terminal", enabled: true, detail: "" },
            { sep: true },
            { label: "Close Window", action: "app:close", enabled: true, detail: "" } ] },
        { title: "Edit", items: [
            { label: "Undo", action: "app:undo", enabled: false, detail: "In the app" },
            { label: "Copy", action: "app:copy", enabled: false, detail: "In the app" },
            { label: "Paste", action: "app:paste", enabled: false, detail: "In the app" },
            { sep: true },
            { label: "Search…", action: "search", enabled: true, detail: "" } ] },
        { title: "View", items: [
            { label: "Search", action: "search", enabled: true, detail: "" },
            { label: "Control Centre", action: "controls", enabled: true, detail: "" },
            { label: "Widgets", action: "widgets", enabled: true, detail: "" },
            { sep: true },
            { label: "Light Appearance", action: "appearance", enabled: true, detail: "" } ] },
        { title: "Window", items: [
            { label: "Minimise", action: "app:minimise", enabled: true, detail: "" },
            { label: "Zoom", action: "app:zoom", enabled: true, detail: "" },
            { label: "Full Screen", action: "app:fullscreen", enabled: true, detail: "" },
            { sep: true },
            { label: "Close Window", action: "app:close", enabled: true, detail: "" },
            { sep: true },
            { label: "Close Shell Panels", action: "close-panels", enabled: true, detail: "" } ] },
        { title: "Help", items: [
            { label: "About '"$qa_name"'", action: "app:about", enabled: false, detail: "In the app" },
            { label: "Search Actions…", action: "search", enabled: true, detail: "" } ] } ]'
fi
cat > "$work/GlassShell/FocusedApp.qml" <<EOF
pragma Singleton
import QtQuick
QtObject {
    signal changed()
    property string appName: "$qa_name"
    property string origin: "$qa_origin"
    property string runtime: "$qa_runtime"
    property bool isGlass: $qa_is_glass
    property bool isForeign: $qa_is_foreign
    property bool windowFullScreen: false
    property bool windowMinimized: false
    property bool canBack: false
    property bool canUndo: false
    property bool canRedo: false
    property var menus: $qa_menus
    function invokeAction(a, i) {}
}
EOF
cat > "$work/GlassShell/ShellPrefs.qml" <<EOF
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
    function getString(k, d) {
        // QA icon dir so Search/Launcher render the real
        // MacTahoe app set instead of letter tiles.
        if (k === "qa/icon-dir") return "$ICON_DIR"
        return d }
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
    property var items: [
        { id: 1, app: "Mail", summary: "Design review", actions: [], urgency: 1,
          body: "The new glass build is ready to check.",
          time: "now", grouping: "Automatic", icon: "" },
        { id: 2, app: "Calendar", summary: "Standup in 15 minutes", actions: [], urgency: 1,
          body: "Vision OS daily sync", time: "4:15 PM",
          grouping: "Automatic", icon: "" } ]
    property var banners: []
    property var lockItems: items
    property int count: 2
    property int badgeCount: 2
    property int snoozedCount: 0
    property bool hideBadges: false
    property bool dimLockScreen: false
    property bool serviceRegistered: true
    property string focusMode: ""
    property string focusModeName: ""
    function setFocusMode(m) { focusMode = m }
    function clearAll() {}
    function dismiss(id) {}
    function dismissBanner(id) {}
    function dismissGroup(app) {}
    function invokeAction(id, a) {}
    function invokeDefaultAction(id) {}
    function snooze(id) {}
}
EOF

cat > "$work/GlassShell/TrayHost.qml" <<'EOF'
pragma Singleton
import QtQuick
QtObject {
    signal changed()
    property var items: []
    function activate(s, p, x, y) {}
    function secondaryActivate(s, p, x, y) {}
    function scroll(s, p, d, o) {}
}
EOF
# qmldir for both modules from the copied files.
{
    echo "module GlassShell"
    echo "singleton Theme 1.0 Theme.qml"
    echo "singleton ShellState 1.0 ShellState.qml"
    for n in System Apps FocusedApp ShellPrefs Mpris Notifications TrayHost; do
        echo "singleton $n 1.0 $n.qml"
    done
    for f in "$work"/GlassShell/*.qml; do
        b=$(basename "$f" .qml)
        case "$b" in Theme|ShellState|System|Apps|FocusedApp|\
            ShellPrefs|Mpris|Notifications|TrayHost) continue;; esac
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

surface=${2:-}
stamp=$(date +%Y%m%d-%H%M%S)-$$
for variant in dark light; do
    if [ -n "$surface" ]; then
        proof="$here/surfaces-proof.qml"
        out="$outdir/surface-$surface-real-$stamp-$variant.png"
    else
        proof="$here/desktop-proof.qml"
        out="$outdir/desktop-real-$qa_focused-$stamp-$variant.png"
    fi
    wall="$root/assets/wallpapers/glass-aurora-glass-$variant.jpg"
    HOME="$work/home" XDG_CONFIG_HOME="$work/home/.config" \
    XDG_DATA_HOME="$work/home/.local/share" \
    QT_QPA_PLATFORM=${QT_QPA_PLATFORM:-offscreen} QSG_RHI_BACKEND=software \
    QML_XHR_ALLOW_FILE_READ=1 \
    QT_FORCE_STDERR_LOGGING=1 \
        timeout 60 "$qml_bin" -I "$work" \
            "$proof" -- \
            "--surface=$surface" \
            "--variant=$variant" "--out=$out" "--wallpaper=$wall" \
            "--open-menu=${GLASS_QA_OPEN_MENU:-}"
    if [ ! -s "$out" ]; then
        echo "run-desktop-proof: $variant produced no image" >&2
        exit 1
    fi
    echo "$variant: $out"
done
echo "PROOF SAVED (dark, light)${surface:+ surface=$surface}"
