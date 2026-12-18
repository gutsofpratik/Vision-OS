pragma ComponentBehavior: Bound
import QtQuick
import QtQml
import QtQuick.Window
import GlassUI
import GlassTerminal
// Terminal — reference chrome: slim 36px titlebar (white in light,
// dark grey in dark), traffic lights left, folder glyph + bold
// "user — shell — cols×rows" title centred, dark navy content
// edge-to-edge below it, prompt small at top-left (the input sits
// inline right after the shell's own prompt). NO toolbar clutter by
// default: tabs / split / find / profile live in a glass capsule
// that reveals on hover at the top-right (and on keyboard: Ctrl+T,
// Ctrl+Tab, Ctrl+Shift+D/E, Ctrl+F, Ctrl+Shift+P). Real PTY per
// pane, split panes, profiles persisted, find in transcript,
// OSC title + cwd.
GlassWindow {
    id: win
    // Sized so the default PTY is honestly 120x30 at 13px.
    width: 992; height: 592; minimumWidth: 560; minimumHeight: 360
    visible: true; color: "transparent"
    toolbarHeight: win.titlebarH // GlassWindow drag strip = titlebar
    title: (win.revision, win.width, win.height, win.fontSize,
            win.current, win.titleText())
    appId: "org.glassos.Terminal"; appName: qsTr("Terminal")
    // No sub-dialog forced: Clear Scrollback is unconfirmed in macOS
    // Terminal too, the profile panel already exists, and a
    // close-tab confirm is only mac grammar while a foreground
    // process runs -- the backend exposes no such signal, so
    // confirming every idle-shell close would be wrong grammar.
    appMenus: [
        { title: qsTr("Shell"), items: [
            { label: qsTr("New Tab"), action: "app:new-tab" },
            { label: qsTr("Split Right"), action: "app:split-right" },
            { label: qsTr("Split Below"), action: "app:split-below" },
            { label: qsTr("Reopen Closed Tab"), action: "app:reopen-tab" },
            { sep: true },
            { label: qsTr("Export Transcript…"), action: "app:export" },
            { label: qsTr("Close Pane"), action: "app:close-pane" },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"), action: "app:select-all" },
            { sep: true },
            { label: qsTr("Find…"), action: "app:find" },
            { label: qsTr("Clear Scrollback"), action: "app:clear" } ] },
        { title: qsTr("View"), items: [
            { label: qsTr("Profile…"), action: "app:profile" },
            { label: qsTr("Bigger Text"), action: "app:bigger" },
            { label: qsTr("Smaller Text"), action: "app:smaller" },
            { label: qsTr("Actual Size"), action: "app:actual-size" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Terminal"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "new-tab") win.newTab()
        else if (actionId === "split-right") win.splitPane("right")
        else if (actionId === "split-below") win.splitPane("below")
        else if (actionId === "reopen-tab") win.reopenTab()
        else if (actionId === "export") win.exportTranscript()
        else if (actionId === "close-pane" && win.tab)
            win.closePaneAt(win.current, win.tab.active)
        else if (actionId === "find") { win.findOpen = true
                                        findField.forceActiveFocus() }
        else if (actionId === "clear" && win.pane)
            win.clearPane(win.pane.sid)
        else if (actionId === "profile") win.profileOpen = !win.profileOpen
        else if (actionId === "bigger") win.setFontSize(win.fontSize + 1)
        else if (actionId === "smaller") win.setFontSize(win.fontSize - 1)
        else if (actionId === "actual-size") win.setFontSize(13)
    }

    readonly property int titlebarH: 36
    readonly property color titlebarBg: Theme.dark ? "#38383a" : "#ffffff"
    readonly property color titlebarText: Theme.dark ? "#f2f2f5" : "#1c1c20"
    readonly property color titlebarSep: Theme.dark
        ? Qt.rgba(0, 0, 0, 0.45) : Qt.rgba(0, 0, 0, 0.14)

    readonly property var profiles: [
        { id: "midnight", name: qsTr("Midnight"), bg: "#0a1128", fg: "#e8edff",
          muted: "#8b9cc9", accent: "#7aa2f7", selection: "#24365e" },
        { id: "glass-dark", name: qsTr("Glass Dark"), bg: "#0e1424", fg: "#f2f4fa",
          muted: "#9aa3b8", accent: "#0a84ff", selection: "#264f78" },
        { id: "glass-light", name: qsTr("Glass Light"), bg: "#ffffff", fg: "#1c1c20",
          muted: "#6b6b73", accent: "#0a5cff", selection: "#bcd7ff" },
        { id: "paper", name: qsTr("Paper"), bg: "#f7f3ea", fg: "#3b3428",
          muted: "#8a7f6a", accent: "#b45309", selection: "#eadfc6" },
        { id: "forest", name: qsTr("Forest"), bg: "#0e1a14", fg: "#d9f2e2",
          muted: "#7fae90", accent: "#46b96a", selection: "#1f4630" } ]
    // Reference default: dark navy content under either titlebar.
    property string profileId: "midnight"
    readonly property var profile: {
        for (var i = 0; i < win.profiles.length; i++)
            if (win.profiles[i].id === win.profileId) return win.profiles[i]
        return win.profiles[0] }
    property int fontSize: 13
    property string fontFamily: ""
    property string cursorStyle: "block" // block | bar | underline
    property bool broadcast: false
    property string statusText: ""
    property var closedCwds: []
    readonly property var monoFamilies: {
        var all = Qt.fontFamilies(), out = []
        for (var i = 0; i < all.length; i++)
            if (/mono|code|courier|consol|menlo|jetbrains|fira|hack|source/i.test(all[i]))
                out.push(all[i])
        return out.length > 0 ? out : [Theme.monoFont] }
    readonly property string effectiveFont: win.fontFamily.length > 0
        ? win.fontFamily : Theme.monoFont
    // Preferences panel follows the profile's own light/dark, so a
    // Paper/Glass Light terminal never gets a navy slab over it.
    readonly property bool profileLight: win.profileId === "glass-light"
                                        || win.profileId === "paper"
    readonly property color panelBg: win.profileLight
        ? Qt.rgba(1, 1, 1, 0.94) : Qt.rgba(0.10, 0.12, 0.20, 0.92)
    readonly property color panelText: win.profileLight
        ? "#1c1c20" : "#eef1f8"
    readonly property color panelMuted: win.profileLight
        ? Qt.rgba(0, 0, 0, 0.55) : Qt.rgba(1, 1, 1, 0.6)
    readonly property color panelChip: win.profileLight
        ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(1, 1, 1, 0.08)
    readonly property color panelHairline: win.profileLight
        ? Qt.rgba(0, 0, 0, 0.14) : Qt.rgba(1, 1, 1, 0.20)
    property bool profileOpen: false
    property bool findOpen: false
    property string findStatus: ""
    property int findIndex: -1
    // Hover-reveal chrome: shown while the pointer is in the top-right
    // titlebar corner / on the capsule, or while find/profile is open.
    property bool chromeHover: false
    readonly property bool chromeShown: win.chromeHover
        || win.profileOpen || win.findOpen
    function pokeChrome() { win.chromeHover = true; chromeTimer.restart() }
