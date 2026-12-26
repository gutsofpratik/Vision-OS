#!/bin/sh
# Real desktop screenshot proof: render desktop-proof.qml, which
# instantiates the REAL MenuBar/Dock/ControlCentre QML over the
# real wallpaper asset, dark + light. Only C++ backends are data
# stubs (generated below); GlassIcon's qrc: icon path is rewritten
# to the vendored MacTahoe files on disk (same SVGs the package
# embeds). Fresh timestamped filenames, never overwrite a proof.
#
# Usage: sh shell/tests/run-desktop-proof.sh [output-dir] [surface]
#   surface (optional): search|launcher|nc|banners|stage|widgets|accessibility|lock renders
#   surfaces-proof.qml for that one overlay instead of the
#   desktop trio.
# GLASS_QA_FOCUSED=desktop|files|linux|wine|waydroid|darling picks the
# focused-app stub (mirroring FocusedApp::applyQaFixture +
# genericMenus: foreign apps exporting no menus get only the
# honest-minimum real Window menu, nothing invented);
# GLASS_QA_OPEN_MENU=<title>
# opens that menu in the shot. Default: Files, no menu open.
# GLASS_QA_SEARCH_TEXT=<text> types into Search (surface=search)
# via the real pendingSearchText handoff; empty = resting state.
# GLASS_QA_SEARCH_INTRO=1 shows the first-run onboarding card
# (default: intro-seen seeded, resting capsule+chips proof).
# GLASS_QA_SEARCH_HISTORY=<json-array> seeds recent searches.
# GLASS_QA_WIDGETS_STATE=editing|empty|large|largeall seeds the
# Widgets panel layout (surface=widgets) so its floating
# Removed/empty text layer (editing/empty), the large weather
# card's H/L line (large, batch75) or an overflowing column
# (largeall, batch75) renders; empty = default layout.
# GLASS_QA_SCROLLBARS=Always seeds Theme.scrollBars so an
# overflowing list's thumb renders at rest (batch75); empty =
# Automatic shipped default (hides at rest).
# GLASS_QA_LOCK_MESSAGE=1 seeds the Lock screen's opt-in lock
# message + battery glyph (surface=lock) so its floating
# small lines render; empty = resting lock.
# GLASS_QA_LOCK_AUTH=1 seeds a typed lock password + Caps
# Lock on (surface=lock, LockScreen qa/lock-auth + System
# stub) so the submit chevron / caps pill render; combine
# with GLASS_QA_NOTIFICATIONS=1 for the lock notif bell.
# GLASS_QA_LOCK_ERROR=1 seeds the Lock auth-error pill +
# session-action pill (surface=lock, LockScreen qa/lock-error
# + System stub sessionActionMessage) so their warning text
# renders; empty = no error/session pill.
# GLASS_QA_PILL_STATE=hover|focus renders that PillButton
# state (surface=nc + GLASS_QA_BANNER_HOVER=1 for in-card
# pills); empty = resting.
# GLASS_QA_WEATHER=1 seeds an available weather snapshot in
# the System stub (surface=widgets) so the available-state
# weather glyph/temp render; empty = honest empty state.
# GLASS_QA_DESK_MENU_X/Y move the desktop context menu in
# the surface=desktop shot (default 980,300) so it can be
# judged over a pale wallpaper band, not only saturated ones.
# GLASS_QA_STAGE=1 turns Stage + all its sections on in the
# ShellPrefs stub (surface=stage) so its muted caption lines
# render; empty = Stage off (the shipped default).
# GLASS_QA_FOCUS=1 seeds Focus on in the Notifications stub
# (surface=nc) so the NC header Focus On pill renders;
# empty = Focus off (the shipped default).
# GLASS_QA_NOTIFICATIONS=1 seeds the Notifications stub with
# three items / two banners (surface=nc|banners) so the real
# NotificationCard text renders; empty = no notifications.
# GLASS_QA_CC_VIEW=edit|add|wifi|bluetooth|focus|display|sound
# opens that Control Centre view in the desktop shot (CC
# qa/cc-view) so its edit/Add Controls picker text renders;
# empty = main view.
# GLASS_QA_LAUNCHER_SORT=1 seeds the Launcher sort menu open
# (surface=launcher, Launcher qa/launcher-sort) so its floating
# menu plate renders; empty = closed shipped default.
# GLASS_QA_NIGHT_SHIFT=1 seeds Night Shift on in the System
# stub so the CC Display detail circle/On label render
# (batch97); empty = off (the stub default).
# GLASS_QA_LAUNCHER_CATEGORY=<chip name> seeds the Launcher
# category token (surface=launcher, Launcher qa/launcher-
# category) so its selection-wash text/x render; empty =
# all-view with chips.
# GLASS_QA_BANNER_HOVER=1 renders the banner hover state
# (surface=banners, NotificationCard qa/banner-hover) so
# its close badge/action pills render; empty = resting.
# GLASS_QA_STAGE_BROKEN=1 seeds Stage recents in the Apps
# stub (surface=stage + GLASS_QA_STAGE=1): two broken-icon
# recents (initial plate) + one real-icon recent; empty =
# no recents (the stub default).
# GLASS_QA_DESKTOP=viewoptions opens View Options instead of
# the desktop context menu (surface=desktop, batch58).
# GLASS_QA_DOCK_CONTEXT=1|files-running|pinned|pinned-running|
# recent|recent-running|downloads|apps|trash-empty|trash-full|
# stack|tooltip (batch58: stack seeds downloadsItems below,
# tooltip opens the hover pill over the Downloads cell)
# opens that Dock right-click menu state in the shot (Dock.qml
# qa/dock-context; trash-full also stubs Apps.trashCount=3 so
# Empty Trash renders enabled, trash-empty leaves it disabled).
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
# QA wallpaper for in-scene backdrop alignment; empty = the
# per-variant built-in asset (resolved in the loop below, so
# the stub falls back to the dark asset path shape only when
# no override is given -- proof runs pass GLASS_QA_WALLPAPER
# for same-wallpaper judging).
QA_WALL_URL=""
[ -n "${GLASS_QA_WALLPAPER:-}" ] && QA_WALL_URL="file://$GLASS_QA_WALLPAPER"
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
    property int battery: -1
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
        // Honest empty state (batch4: fake Pune/29 fixture was
        // presented as NC proof). Real backend or nothing.
        return { available: false, hasPlace: false, name: "",
                 temp: 0, hi: 0, lo: 0, fahrenheit: false,
                 condition: "", stale: false } }
    function overview() {}
    function showDesktop() {}
    function switchDesktop(n) {}
    function minimiseFocusedWindow() { return false }
    function applyHoldOptionTiling() {}
    function applyHotCornerModifier() {}
    // Batch29 stub lag: LockScreen/MenuBar read these; a
    // missing sessionActionMessage rendered an orange
    // "undefined" pill in proof shots (real C++ has it,
    // systemcontroller.h). Values only, no UI.
    property string sessionActionMessage: ""
    property string sessionActionName: ""
    property bool sessionActionPending: false
    function sessionAction(a) { return true }
    function clearSessionActionMessage() {}
    function autoLoginUser() { return "" }
    function passwordlessAccount() { return false }
    function lockRecoveryNeeded() { return false }
    function noteLockState(v) {}
    function noteLockSurfacePresented(n) {}
    property bool nightShiftState: false
    function nightShiftEnabled() { return nightShiftState }
    function setNightShift(v) { nightShiftState = v; return true }
    function colourFiltersEnabled() { return false }
    function screenReaderEnabled() { return false }
    function zoomEffectEnabled() { return false }
    function setColourFilters(v) {}
    function setScreenReader(v) {}
    function setZoomEffect(v) {}
    function speakTyped(t) {}
    function speakTypingFeedback(t) {}
    function voiceControlToggle() {}
}
EOF
# Battery fixture for GLASS_QA_LOCK_MESSAGE=1: the lock's
# top-right battery glyph only renders with a real level.
if [ "${GLASS_QA_LOCK_MESSAGE:-}" = "1" ]; then
    sed -i 's/property int battery: -1/property int battery: 82/' \
        "$work/GlassShell/System.qml"
fi
# Night Shift fixture for GLASS_QA_NIGHT_SHIFT=1 (batch97):
# the CC Display detail on-disc + "On" label only render
# with the stub state on.
if [ "${GLASS_QA_NIGHT_SHIFT:-}" = "1" ]; then
    sed -i 's/property bool nightShiftState: false/property bool nightShiftState: true/' \
        "$work/GlassShell/System.qml"
fi
# Caps fixture for GLASS_QA_LOCK_AUTH=1 (batch70): the caps
# pill only renders with capsLock on in the stub.
if [ "${GLASS_QA_LOCK_AUTH:-}" = "1" ]; then
    sed -i 's/property bool capsLock: false/property bool capsLock: true/' \
        "$work/GlassShell/System.qml"
fi
# Session fixture for GLASS_QA_LOCK_ERROR=1 (batch74): the
# session-action pill only renders with a message in the stub.
if [ "${GLASS_QA_LOCK_ERROR:-}" = "1" ]; then
    sed -i 's/property string sessionActionMessage: ""/property string sessionActionMessage: "Couldn'"'"'t log out — you'"'"'re still signed in"/' \
        "$work/GlassShell/System.qml"
fi
# Weather fixture for GLASS_QA_WEATHER=1 (batch70): the
# available-state glyph/temp only render with a snapshot in
# the stub -- product never fakes one.
if [ "${GLASS_QA_WEATHER:-}" = "1" ]; then
    sed -i -e 's/available: false, hasPlace: false, name: ""/available: true, hasPlace: true, name: "Pune"/' \
        -e 's/temp: 0, hi: 0, lo: 0/temp: 29, hi: 32, lo: 21/' \
        -e 's/condition: "", stale: false/condition: "Partly cloudy", stale: false, updated: "9:41 AM"/' \
        "$work/GlassShell/System.qml"
fi
# Trash fixture for GLASS_QA_DOCK_CONTEXT=trash-full (batch34):
# Dock.qml reads the real Apps.trashCount/trashEmpty, so the
# stub is where the full state lives -- product never fakes it.
qa_trash_count=0; qa_trash_empty=true
if [ "${GLASS_QA_DOCK_CONTEXT:-}" = "trash-full" ]; then
    qa_trash_count=3; qa_trash_empty=false
fi
# Stage broken-icon recents fixture (batch68): the initial
# plate only renders for a recent app whose icon fails, and
# the stub dock has no recents -- seed them here, product
# never fakes them.
qa_recent1=false; qa_recent2=false; qa_recent3=false
qa_icon1="$ICON_DIR/apps/scalable/file-manager.svg"
qa_icon2="$ICON_DIR/apps/scalable/preferences-system.svg"
if [ "${GLASS_QA_STAGE_BROKEN:-}" = "1" ]; then
    qa_recent1=true; qa_recent2=true; qa_recent3=true
    qa_icon1="/nonexistent/vision-qa-broken-icon.svg"
    qa_icon2="/nonexistent/vision-qa-broken-icon.svg"
fi
cat > "$work/GlassShell/Apps.qml" <<EOF
pragma Singleton
import QtQuick
QtObject {
    signal countChanged()
    signal trashChanged()
    // QA pinned set (Dock.qml qaPinned names) with icon files from
    // the installed theme dir the runner resolved (ICON_DIR).
    property var dock: [
        { name: "Files", exec: "glass-files", running: true, recent: $qa_recent1,
          icon: "$qa_icon1" },
        { name: "Settings", exec: "glass-settings", running: false, recent: $qa_recent2,
          icon: "$qa_icon2" },
        { name: "Terminal", exec: "glass-terminal", running: false, recent: $qa_recent3,
          icon: "$ICON_DIR/apps/scalable/utilities-terminal.svg" },
        { name: "Text Editor", exec: "glass-text", running: false, recent: false,
          icon: "$ICON_DIR/apps/scalable/text-editor.svg" },
        { name: "Calculator", exec: "glass-calculator", running: false, recent: false,
          icon: "$ICON_DIR/apps/scalable/accessories-calculator.svg" },
        { name: "Photos", exec: "glass-photos", running: false, recent: false,
          icon: "$ICON_DIR/apps/scalable/photo.svg" },
        { name: "Store", exec: "glass-store", running: false, recent: false,
          icon: "$ICON_DIR/apps/scalable/softwarecenter.svg" },
        { name: "Activity Monitor", exec: "glass-monitor", running: false,
          recent: false,
          icon: "$ICON_DIR/apps/scalable/utilities-system-monitor.svg" } ]
    property int trashCount: $qa_trash_count
    property bool trashEmpty: $qa_trash_empty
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
    function recentApps() { return [] }
    function launch(i) {}
    function searchFiles(q) { return [] }
    function openPath(p) {}
    function openWebSearch(q) {}
    function launchExec(e) {}
    function moveToTrash(p) {}
    function openDownloads() {}
    function openTrash() {}
    function emptyTrash() {}
    // Batch29: Dock calls prewarmDockApps (TypeError in
    // proof log) + downloads stack / dock-order persist.
    function prewarmDockApps() {}
    // Batch58: sample Downloads items so GLASS_QA_DOCK_CONTEXT=stack
    // renders the real stack panel; inert unless activateStack runs.
    function downloadsItems(n) { return [
        { name: "Vision-OS-notes.pdf", path: "/tmp/Vision-OS-notes.pdf", isDir: false },
        { name: "wallpaper-study.png", path: "/tmp/wallpaper-study.png", isDir: false },
        { name: "Projects", path: "/tmp/Projects", isDir: true },
        { name: "invoice-2026.pdf", path: "/tmp/invoice-2026.pdf", isDir: false },
        { name: "screen-recording.mov", path: "/tmp/screen-recording.mov", isDir: false },
        { name: "Archive", path: "/tmp/Archive", isDir: true } ] }
    function setDockOrder(list) {}
    // Batch32 Dock menu backends (real AppsModel in product).
    function quitApp(e) { return true }
    function setDockPinned(e, keep) { return true }
    function showInFiles(e) { return true }
}
EOF
# Focused-app stub values mirror the C++ QA fixtures
# (focusedapp.cpp applyQaFixture/genericMenus): foreign lanes get
# honest-minimum Window menu only, Files keeps its Go
# menu. Only the data is stubbed; MenuBar.qml is the real one.
qa_focused=${GLASS_QA_FOCUSED:-files}
case "$qa_focused" in
    desktop) qa_name=Files; qa_origin=desktop; qa_runtime=desktop ;;
    browser|linux|foreign) qa_name=Firefox; qa_origin=linux; qa_runtime=linux ;;
    wine) qa_name=Notepad; qa_origin=windows-wine; qa_runtime=wine ;;
    waydroid) qa_name=WhatsApp; qa_origin=android-waydroid; qa_runtime=waydroid ;;
    darling) qa_name=TextEdit; qa_origin=macos-darling; qa_runtime=darling ;;
    collision) qa_name=Files; qa_origin=glass; qa_runtime=glass ;;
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
            { label: "Open", action: "app:open", enabled: false, detail: "" },
            { label: "Close Window", action: "app:close", enabled: false, detail: "" } ] },
        { title: "Edit", items: [
            { label: "Cut", action: "app:cut", enabled: false, detail: "" },
            { label: "Copy", action: "app:copy", enabled: false, detail: "" },
            { label: "Paste", action: "app:paste", enabled: false, detail: "" } ] },
        { title: "View", items: [
            { label: "as Icons", action: "app:view-icons", enabled: true, detail: "" },
            { label: "as List", action: "app:view-list", enabled: true, detail: "" },
            { label: "as Columns", action: "app:view-columns", enabled: true, detail: "" },
            { label: "as Gallery", action: "app:view-gallery", enabled: true, detail: "" } ] },
        { title: "Go", items: [
            { label: "Back", action: "app:go-back", enabled: false, detail: "" },
            { label: "Forward", action: "app:go-forward", enabled: false, detail: "" },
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
            { label: "Minimise", action: "app:minimise", enabled: false, detail: "" },
            { label: "Zoom", action: "app:zoom", enabled: false, detail: "" },
            { label: "Full Screen", action: "app:fullscreen", enabled: false, detail: "" },
            { sep: true },
            { label: "Close Window", action: "app:close", enabled: false, detail: "No window" } ] },
        { title: "Help", items: [
            { label: "About Files", action: "app:about", enabled: true, detail: "" },
            { label: "Search Actions…", action: "search", enabled: true, detail: "" } ] } ]'
elif [ "$qa_focused" = collision ]; then
    # Title-collision regression (Pratik Dec 20, Files/File):
    # an app exporting menus titled like itself / Vision, plus
    # mnemonic + case duplicates, must still render exactly
    # Vision Files File Edit View Go Window Help -- File is a
    # real menu, not a duplicate of bold Files. Colliding
    # items merge into the app menu (Preferences survives).
    qa_is_glass=true; qa_is_foreign=false
    qa_menus='[
        { title: "Files", items: [
            { label: "About Files", action: "app:about", enabled: true, detail: "" },
            { label: "Preferences\u2026", action: "app:preferences", enabled: true, detail: "" } ] },
        { title: "Vision", items: [
            { label: "About Vision", action: "about", enabled: true, detail: "" } ] },
        { title: "&File", items: [] },
        { title: "File", items: [] },
        { title: "Edit", items: [] },
        { title: "edit", items: [] },
        { title: "View", items: [] },
        { title: "Go", items: [] },
        { title: "Window", items: [] },
        { title: "Help", items: [] } ]'
elif [ "$qa_focused" = files ]; then
    # Mirror real Files appMenus (apps/glass-files/qml/Main.qml)
    # in its no-selection state: empty items made menu:File/Edit
    # unopenable in harness only (batch30 re-test item 4) -- a
    # published empty title never falls through to builtin.
    qa_is_glass=true; qa_is_foreign=false
    qa_menus='[
        { title: "File", items: [
            { label: "New Folder\u2026", action: "app:new-folder", enabled: true, detail: "Ctrl+Shift+N" },
            { label: "New Tab", action: "app:new-tab", enabled: true, detail: "Ctrl+T" },
            { sep: true },
            { label: "Open", action: "app:open", enabled: false, detail: "Select an item" },
            { label: "Get Info", action: "app:info", enabled: false, detail: "Ctrl+I" },
            { label: "Duplicate", action: "app:duplicate", enabled: false, detail: "Ctrl+D" },
            { sep: true },
            { label: "Move to Trash", action: "app:trash", enabled: false, detail: "" },
            { sep: true },
            { label: "Close Window", action: "app:close", enabled: true, detail: "Ctrl+W" } ] },
        { title: "Edit", items: [
            { label: "Cut", action: "app:cut", enabled: false, detail: "Ctrl+X" },
            { label: "Copy", action: "app:copy", enabled: false, detail: "Ctrl+C" },
            { label: "Paste", action: "app:paste", enabled: false, detail: "Copy a file first" },
            { sep: true },
            { label: "Select All", action: "app:select-all", enabled: true, detail: "Ctrl+A" } ] },
        { title: "View", items: [
            { label: "as Icons", action: "app:view-icons", enabled: true, checked: true, detail: "Ctrl+1" },
            { label: "as List", action: "app:view-list", enabled: true, detail: "Ctrl+2" },
            { label: "as Columns", action: "app:view-columns", enabled: true, detail: "Ctrl+3" },
            { label: "as Gallery", action: "app:view-gallery", enabled: true, detail: "Ctrl+4" },
            { sep: true },
            { label: "Show Hidden Files", action: "app:hidden", enabled: true },
            { label: "Show Inspector", action: "app:inspector", enabled: true },
            { label: "Show Second Pane", action: "app:dual-pane", enabled: true } ] },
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
            { label: "Go to Folder\u2026", action: "app:go-to-folder", enabled: true, detail: "Ctrl+Shift+G" },
            { label: "Trash", action: "app:go-trash", enabled: true, detail: "" } ] },
        { title: "Window", items: [
            { label: "Minimise", action: "app:minimise", enabled: true, detail: "" },
            { label: "Zoom", action: "app:zoom", enabled: true, detail: "" },
            { label: "Full Screen", action: "app:fullscreen", enabled: true, detail: "" } ] },
        { title: "Help", items: [
            { label: "About Files", action: "app:about", enabled: true, detail: "" } ] } ]'
else
    # Foreign app exporting no menus: honest minimum only
    # (focusedapp.cpp genericMenus) -- name + real Window menu.
    # No invented File/Edit/View/History/Bookmarks options.
    qa_is_glass=false; qa_is_foreign=true
    qa_menus='[
        { title: "Window", items: [
            { label: "Minimise", action: "app:minimise", enabled: true, detail: "" },
            { label: "Zoom", action: "app:zoom", enabled: true, detail: "" },
            { label: "Full Screen", action: "app:fullscreen", enabled: true, detail: "" },
            { sep: true },
            { label: "Close Window", action: "app:close", enabled: true, detail: "" } ] } ]'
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
    function qaEnabled() { return true }
    function getString(k, d) {
        // QA icon dir so Search/Launcher render the real
        // MacTahoe app set instead of letter tiles.
        if (k === "qa/icon-dir") return "$ICON_DIR"
        if (k === "search/intro-seen")
            return "${GLASS_QA_SEARCH_INTRO:-}" === "1" ? "" : "1"
        if (k === "search/history")
            return '${GLASS_QA_SEARCH_HISTORY:-[]}'
        if (k === "qa/dock-context")
            return "${GLASS_QA_DOCK_CONTEXT:-}"
        if (k === "qa/cc-view")
            return "${GLASS_QA_CC_VIEW:-}"
        if (k === "qa/launcher-category")
            return "${GLASS_QA_LAUNCHER_CATEGORY:-}"
        if (k === "qa/launcher-sort")
            return "${GLASS_QA_LAUNCHER_SORT:-}"
        if (k === "qa/banner-hover")
            return "${GLASS_QA_BANNER_HOVER:-}"
        if (k === "qa/lock-auth")
            return "${GLASS_QA_LOCK_AUTH:-}"
        if (k === "qa/lock-error")
            return "${GLASS_QA_LOCK_ERROR:-}"
        if (k === "qa/pill-state")
            return "${GLASS_QA_PILL_STATE:-}"
        if (k === "qa/desktop")
            return "${GLASS_QA_DESKTOP:-}"
        if (k === "qa/scrollbars")
            return "${GLASS_QA_SCROLLBARS:-}"
        // In-scene GlassBackdrop proof geometry: same wallpaper
        // the proof composites over, 1600x1000 screen, and the
        // composite offset per surface (desktop-proof CC at
        // right-8/y36; surfaces-proof centred/right column).
        if (k === "qa/wallpaper") {
            if ("$QA_WALL_URL" !== "") return "$QA_WALL_URL"
            return "file://$root/assets/wallpapers/glass-aurora-glass-"
                + (appearanceLight() ? "light" : "dark") + ".jpg" }
        if (k === "qa/screen") return "1600x1000"
        if (k === "qa/surface-offset-controlcentre")
            return "1253,36"
        if (k === "qa/surface-offset-search") return "544,0"
        if (k === "qa/surface-offset-launcher") return "352,176"
        if (k === "qa/surface-offset-notifications")
            return "1220,36"
        if (k === "qa/surface-offset-widgets") return "1220,36"
        if (k === "qa/surface-offset-menubar") return "0,0"
        if (k === "qa/surface-offset-wallpaper") return "0,0"
        if (k === "qa/surface-offset-accessibility")
            return "1220,36"
        if (k === "qa/surface-offset-banners") return "1220,36"
        return d }
    function setString(k, v) {}
    function sharedGet(k, d) {
        // GLASS_QA_LOCK_MESSAGE=1: opt-in lock message on.
        if ("${GLASS_QA_STAGE:-}" === "1"
                && k.indexOf("customize/desktop-dock-") === 0)
            return true
        if ("${GLASS_QA_LOCK_MESSAGE:-}" === "1") {
            if (k === "customize/lock-screen-show-a-message-when-locked")
                return true
            if (k === "customize/lock-screen-lock-message")
                return "This computer is locked" }
        return d }
    function sharedSet(k, v) {}
    function inputLayouts() { return "us" }
    function sessionCount() { return 1 }
    function userFullName() { return "Pratik" }
    function wallpaperSource() { return getString("qa/wallpaper", "") }
    function wallpaperFill() { return "fill" }
    function wallpaperAverageColour() { return "transparent" }
    function publishGlassRects(r) {}
    // No compositor in the harness: the in-scene Dock
    // backdrop (GlassBackdrop) is the layer under proof.
    function glassEffectDockActive() { return false }
    function glassEffectActive(s) { return false }
    // GLASS_QA_SOFTWARE_GLASS=1: VMware fallback (Canvas
    // backdrop off, veil only) proof.
    function softwareGlass() {
        return "${GLASS_QA_SOFTWARE_GLASS:-}" === "1" }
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
    property var banners: []
    property var lockItems: items
    property int count: 0
    property int badgeCount: 0
    property int snoozedCount: 0
    property bool hideBadges: false
    property bool dimLockScreen: false
    property bool serviceRegistered: true
    property bool focusMode: false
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

# Notification fixture for GLASS_QA_NOTIFICATIONS=1 (batch49):
# the card body/time muted lines only render with real items
# in the stub -- product never fakes them.
if [ "${GLASS_QA_NOTIFICATIONS:-}" = "1" ]; then
    cat > "$work/GlassShell/Notifications.qml" <<'QEOF'
pragma Singleton
import QtQuick
QtObject {
    signal changed()
    property var items: [
        { id: 1, app: "Mail", icon: "", urgency: 1,
          time: "9:41 AM", grouping: "Automatic",
          summary: "Design review moved to Friday",
          body: "The weekly review now starts at 10 AM in the main studio. Bring the latest prototype.",
          actions: [{ key: "default", label: "Open" },
                    { key: "reply", label: "Reply" }] },
        { id: 2, app: "Mail", icon: "", urgency: 1,
          time: "8:15 AM", grouping: "Automatic",
          summary: "Your receipt is ready",
          body: "A copy was sent to your inbox for your records.",
          actions: [{ key: "default", label: "Open" }] },
        { id: 3, app: "Calendar", icon: "", urgency: 2,
          time: "now", grouping: "Automatic",
          summary: "Standup in 15 minutes",
          body: "Daily standup with the whole team, bring blockers.",
          actions: [{ key: "default", label: "Open" }] } ]
    property var banners: [items[2], items[0]]
    property var lockItems: items
    property int count: 3
    property int badgeCount: 3
    property int snoozedCount: 0
    property bool hideBadges: false
    property bool dimLockScreen: false
    property bool serviceRegistered: true
    property bool focusMode: false
    property string focusModeName: ""
    function setFocusMode(m) { focusMode = m }
    function clearAll() {}
    function dismiss(id) {}
    function dismissBanner(id) {}
    function dismissGroup(app) {}
    function invokeAction(id, a) {}
    function invokeDefaultAction(id) { return true }
    function snooze(id) {}
}
QEOF
fi
# GLASS_QA_FOCUS=1 (batch90): Focus on, so the NC header
# Focus On primary pill (visible only while Focus is on)
# renders for judging; name matches a real mode label.
if [ "${GLASS_QA_FOCUS:-}" = "1" ]; then
    sed -i 's/property bool focusMode: false/property bool focusMode: true/; s/property string focusModeName: ""/property string focusModeName: "Focus"/' "$work/GlassShell/Notifications.qml"
fi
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
    # GLASS_QA_WALLPAPER: judge Clear against a specific backdrop
    # (e.g. Pratik's video wallpaper extracted locally for proof
    # only -- never committed/shipped as a product asset).
    wall=${GLASS_QA_WALLPAPER:-"$root/assets/wallpapers/glass-aurora-glass-$variant.jpg"}
    HOME="$work/home" XDG_CONFIG_HOME="$work/home/.config" \
    XDG_DATA_HOME="$work/home/.local/share" \
    QT_QPA_PLATFORM=${QT_QPA_PLATFORM:-offscreen} QSG_RHI_BACKEND=software \
    QML_XHR_ALLOW_FILE_READ=1 \
    QT_FORCE_STDERR_LOGGING=1 \
        timeout 60 "$qml_bin" -I "$work" \
            "$proof" -- \
            "--surface=$surface" \
            "--variant=$variant" "--out=$out" "--wallpaper=$wall" \
            "--open-menu=${GLASS_QA_OPEN_MENU:-}" \
            "--search-text=${GLASS_QA_SEARCH_TEXT:-}" \
            "--widgets-state=${GLASS_QA_WIDGETS_STATE:-}" \
            "--open-menu-x=${GLASS_QA_OPEN_MENU_X:-}" \
            "--desk-menu-x=${GLASS_QA_DESK_MENU_X:-}" \
            "--desk-menu-y=${GLASS_QA_DESK_MENU_Y:-}"
    if [ ! -s "$out" ]; then
        echo "run-desktop-proof: $variant produced no image" >&2
        exit 1
    fi
    echo "$variant: $out"
done
echo "PROOF SAVED (dark, light)${surface:+ surface=$surface}"
