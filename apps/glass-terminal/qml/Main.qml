import QtQuick
import QtQml
import QtQuick.Window
import GlassUI
import GlassTerminal
// Security batch836: OSC title/cwd and every other chrome
// string are plain text, never AutoText markup (tab title is
// remote-controlled OSC 0/2 payload verbatim).
// Terminal — reference chrome: slim 36px titlebar (white in light,
// dark grey in dark), traffic lights left, folder glyph + bold
// "user — shell — cols×rows" title centred, dark navy content
// edge-to-edge below it, prompt small at top-left (the input sits
// inline right after the shell's own prompt). NO toolbar clutter by
// default: tabs / split / find / profile live in a glass capsule
// that reveals on hover at the top-right (and on keyboard: Ctrl+T,
// Ctrl+Tab, Ctrl+Shift+D/E, Ctrl+F, Ctrl+Shift+P). Real PTY per
// pane, split panes, profiles persisted, find in transcript,
// OSC title + cwd, OSC 133 prompt marks (Ctrl+Shift+Up/Down jumps
// between prompts, last exit status in the capsule).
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
            { label: qsTr("Save Transcript…"), action: "app:export" },
            { label: qsTr("Close Pane"), action: "app:close-pane" },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"), action: "app:select-all" },
            { sep: true },
            { label: qsTr("Find in Terminal…"), action: "app:find" },
            { label: qsTr("Clear Scrollback"), action: "app:clear" } ] },
        { title: qsTr("View"), items: [
            { label: qsTr("Previous Prompt"), action: "app:prev-prompt" },
            { label: qsTr("Next Prompt"), action: "app:next-prompt" },
            { sep: true },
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
        else if (actionId === "find") { win.profileOpen = false
                                        win.findOpen = true
                                        findField.forceActiveFocus() }
        else if (actionId === "clear" && win.pane)
            win.clearPane(win.pane.sid)
        else if (actionId === "profile") { win.findOpen = false
                                           win.profileOpen = !win.profileOpen
                                           if (win.profileOpen) doneBtn.forceActiveFocus() }
        else if (actionId === "prev-prompt") win.jumpPrompt(-1)
        else if (actionId === "next-prompt") win.jumpPrompt(1)
        else if (actionId === "copy") win.copySelection()
        else if (actionId === "paste") win.pasteClipboard()
        else if (actionId === "select-all") win.selectAllTranscript()
        else if (actionId === "bigger") win.setFontSize(win.fontSize + 1)
        else if (actionId === "smaller") win.setFontSize(win.fontSize - 1)
        else if (actionId === "actual-size") win.setFontSize(13)
    }

    readonly property int titlebarH: 40
    readonly property color titlebarBg: Theme.dark ? "#2c2c2e" : "#f6f6f6"
    readonly property color titlebarText: Theme.dark ? "#f2f2f5" : "#1c1c20"
    readonly property color titlebarSep: Theme.dark
        ? Qt.rgba(0, 0, 0, 0.45) : Qt.rgba(0, 0, 0, 0.14)

    readonly property var profiles: [
        // Video 14:37: content is neutral near-black, zero glass,
        // under a white titlebar -- that is the default. Midnight
        // navy stays as an option, it is just not the first face.
        { id: "graphite", name: qsTr("Graphite"), bg: "#23262b", fg: "#f2f2f2",
          muted: "#9a9aa0", accent: "#d7d7dc", selection: "#3a3f47" },
        { id: "midnight", name: qsTr("Midnight"), bg: "#0a1128", fg: "#e8edff",
          muted: "#8b9cc9", accent: "#7aa2f7", selection: "#24365e" },
        { id: "glass-dark", name: qsTr("Glass Dark"), bg: "#0e1424", fg: "#f2f4fa",
          muted: "#9aa3b8", accent: "#0a84ff", selection: "#264f78" },
        { id: "glass-light", name: qsTr("Glass Light"), bg: "#ffffff", fg: "#1c1c20",
          muted: "#6b6b73", accent: "#0a5cff", selection: "#bcd7ff" },
        { id: "paper", name: qsTr("Paper"), bg: "#f7f3ea", fg: "#3b3428",
          muted: "#6f6350", accent: "#b45309", selection: "#eadfc6" },
        { id: "forest", name: qsTr("Forest"), bg: "#0e1a14", fg: "#d9f2e2",
          muted: "#7fae90", accent: "#46b96a", selection: "#1f4630" } ]
    // Default profile follows system appearance (Graphite dark /
    // Glass Light) until the user picks one; a saved profile below
    // always wins over appearance.
    property string profileId: "graphite"
    property bool profileSaved: false // batch637 F14: unsaved follows appearance flips
    readonly property var profile: {
        for (var i = 0; i < win.profiles.length; i++)
            if (win.profiles[i].id === win.profileId) return win.profiles[i]
        return win.profiles[0] }
    property int fontSize: 13
    property string fontFamily: ""
    property string cursorStyle: "block" // block | bar | underline
    property bool broadcast: false
    property string statusText: ""
    // ToolBtn tooltip state (window-level overlay below: the
    // capsule/panels clip their contents, so a tooltip child of
    // the button would be cut off -- label was AT-only before).
    property string tipText: ""
    property var tipOwner: null
    property real tipX: 0
    property real tipY: 0
    property bool tipShown: false
    property var closedCwds: []
    readonly property var monoFamilies: {
        var all = Qt.fontFamilies(), out = []
        for (var i = 0; i < all.length; i++)
            if (/mono|code|courier|consol|menlo|jetbrains|fira|hack|source/i.test(all[i]))
                out.push(all[i])
        return out.length > 0 ? out : [Theme.monoFont] }
    // Installed mono family, not a guessed name: if the named
    // family is absent Qt may render typed text invisibly in
    // some VM font stacks (Enter worked, characters unseen).
    readonly property string effectiveFont: win.fontFamily.length > 0
        ? win.fontFamily : win.monoFamilies[0]
    // Preferences panel follows the profile's own light/dark, so a
    // Paper/Glass Light terminal never gets a navy slab over it.
    readonly property bool profileLight: win.profileId === "glass-light"
                                        || win.profileId === "paper"
    // Profile accent as a colour: selected chips/tabs/tool buttons
    // hardcoded Midnight blue, so Paper/Forest/Glass Light chrome
    // wore a foreign accent.
    readonly property color profileAccent: win.profile.accent
    // Clear/Tinted (batch1047 F6): capsule/panel alpha follows
    // Theme.glassAlpha (Clear 0.2 truly clearer, Tinted 0.78
    // near the old slab) instead of a fixed 0.86-0.94 alpha in
    // every appearance; reduceTransparency stays solid,
    // increaseContrast near-solid. Blur/refraction itself is
    // the compositor's, untouched.
    readonly property real _glassGa: isFinite(Theme.glassAlpha)
        ? Math.max(0, Math.min(1, Theme.glassAlpha)) : 0.2
    readonly property bool rtl:
        Qt.application.layoutDirection === Qt.RightToLeft
    readonly property color panelBg: Theme.solidGlass
        ? (win.profileLight ? "#ffffff" : "#1c1c20")
        : win.profileLight
        ? Qt.rgba(1, 1, 1, Theme.increaseContrast ? 0.97
                            : 0.66 + win._glassGa * 0.34)
        : Qt.rgba(0.11, 0.11, 0.12, Theme.increaseContrast ? 0.97
                                    : 0.62 + win._glassGa * 0.38)
    readonly property color panelText: win.profileLight
        ? "#1c1c20" : "#eef1f8"
    readonly property color panelMuted: win.profileLight
        ? Qt.rgba(0, 0, 0, Theme.increaseContrast ? 0.85 : 0.55)
        : Qt.rgba(1, 1, 1, Theme.increaseContrast ? 0.92 : 0.6)
    readonly property color panelChip: win.profileLight
        ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(1, 1, 1, 0.08)
    readonly property color panelHairline: win.profileLight
        ? Qt.rgba(0, 0, 0, Theme.increaseContrast ? 0.45 : 0.14)
        : Qt.rgba(1, 1, 1, Theme.increaseContrast ? 0.55 : 0.20)
    // Hover capsule follows the profile too: a navy slab over a
    // Paper / Glass Light terminal read as a foreign window.
    readonly property color capsuleBg: Theme.solidGlass
        ? (win.profileLight ? "#ffffff" : "#1c1c20")
        : win.profileLight
        ? Qt.rgba(1, 1, 1, Theme.increaseContrast ? 0.97
                            : 0.60 + win._glassGa * 0.40)
        : Qt.rgba(0.11, 0.11, 0.12, Theme.increaseContrast ? 0.97
                                    : 0.55 + win._glassGa * 0.45)
    readonly property color capsuleText: win.profileLight
        ? "#1c1c20" : "#eef1f8"
    readonly property color capsuleMuted: win.profileLight
        ? Qt.rgba(0, 0, 0, Theme.increaseContrast ? 0.85 : 0.55)
        : Qt.rgba(1, 1, 1, Theme.increaseContrast ? 0.92 : 0.55)
    readonly property color capsuleChip: win.profileLight
        ? Qt.rgba(0, 0, 0, 0.06) : Qt.rgba(1, 1, 1, 0.08)
    readonly property color capsuleHairline: win.profileLight
        ? Qt.rgba(0, 0, 0, Theme.increaseContrast ? 0.45 : 0.14)
        : Qt.rgba(1, 1, 1, Theme.increaseContrast ? 0.55 : 0.20)
    property bool profileOpen: false
    property bool findOpen: false
    property string findStatus: ""
    property int findIndex: -1
    // Hover-reveal chrome: shown while the pointer is in the top-right
    // titlebar corner / on the capsule, or while find/profile is open.
    property bool chromeHover: false
    readonly property bool chromeShown: win.chromeHover
        || win.profileOpen || win.findOpen
    function pokeChrome(holdMs) { win.chromeHover = true
        chromeTimer.interval = holdMs || 800; chromeTimer.restart() }
    // batch637 F2: every status (paste warning above all) pokes
    // the capsule open long enough to read -- keyboard/menu
    // actions must not warn into a hidden capsule.
    function showStatus(msg) { win.statusText = msg
        statusTimer.restart(); win.pokeChrome(6000) }
    Timer { id: chromeTimer; interval: 800
            onTriggered: win.chromeHover = false }

    // tabs: [{tid,title,cwd,split:"none|right|below",active,panes:[{sid,log,history,histIdx,alive}]}]
    property var tabs: []
    property int current: -1
    property int nextTid: 1
    property int nextFakeSid: -1 // batch637 F13: failed panes never collide
    property var paneViews: ({}) // sid -> delegate item (find/focus)
    // Pane/tab objects are mutated in place and revision bumped, so output
    // chunks never recreate pane delegates (which would eat typed input).
    property int revision: 0
    readonly property var tab: (current >= 0 && current < tabs.length) ? tabs[current] : null
    readonly property var pane: (tab && tab.active >= 0 && tab.active < tab.panes.length)
                                ? tab.panes[tab.active] : null

    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        var saved = Term.setting("profile", "")
        if (saved) { win.profileId = saved; win.profileSaved = true }
        else win.profileId = Theme.dark ? "graphite" : "glass-light"
        win.fontSize = Math.max(11, Math.min(18,
            parseInt(Term.setting("fontSize", "13")) || 13))
        win.fontFamily = Term.setting("fontFamily", "")
        win.cursorStyle = Term.setting("cursorStyle", "block")
        Term.setProfileColors(win.profile.fg, win.profile.bg)
        win.newTab()
    }
    function setProfile(id) {
        win.profileId = id; win.profileSaved = true
        Term.setSetting("profile", id)
        Term.setProfileColors(win.profile.fg, win.profile.bg) }
    // batch637 F14: live appearance/accessibility flips.
    Connections { target: Prefs
        function onDarkChanged() { Theme.dark = Prefs.dark
            if (!win.profileSaved) {
                win.profileId = Theme.dark ? "graphite" : "glass-light"
                Term.setProfileColors(win.profile.fg, win.profile.bg) } }
        function onAccentChanged() { Theme.accent = Prefs.accent }
        function onGlassAlphaChanged() { Theme.glassAlpha = Prefs.glassAlpha }
        function onReduceTransparencyChanged() {
            Theme.reduceTransparency = Prefs.reduceTransparency }
        function onIncreaseContrastChanged() {
            Theme.increaseContrast = Prefs.increaseContrast }
        function onReduceMotionChanged() {
            Theme.reduceMotion = Prefs.reduceMotion } }
    function setFontSize(n) {
        win.fontSize = Math.max(11, Math.min(18, n))
        Term.setSetting("fontSize", String(win.fontSize)); win.resizeAll() }
    // batch637 F3/F6: geometry is per-tab (cols x rows kept on
    // the tab, so right-then-below is a 2x2 grid, never a
    // reshuffle of every pane into one stack).
    function colsFor(t) { return t ? (t.cols || 1) : 1 }
    function rowsFor(t) { return t ? (t.rows || 1) : 1 }
    function gridCols() { return win.colsFor(win.tab) }
    function gridRows() { return win.rowsFor(win.tab) }
    function paneColsFor(t) {
        var w = win.width / win.colsFor(t) - 24
        return Math.max(20, Math.floor(w / (win.fontSize * 0.62))) }
    function paneRowsFor(t) {
        var h = (win.height - win.titlebarH) / win.rowsFor(t) - 20
        return Math.max(5, Math.floor(h / (win.fontSize * 1.35))) }
    function paneCols() { return win.paneColsFor(win.tab) }
    function paneRows() { return win.paneRowsFor(win.tab) }
    function resizeAll() {
        for (var i = 0; i < win.tabs.length; i++)
            for (var j = 0; j < win.tabs[i].panes.length; j++)
                if (win.tabs[i].panes[j].alive) {
                    Term.setCellPixelSize(win.tabs[i].panes[j].sid,
                        Math.round(win.fontSize * 0.62),
                        Math.round(win.fontSize * 1.35))
                    Term.resize(win.tabs[i].panes[j].sid,
                        win.paneColsFor(win.tabs[i]),
                        win.paneRowsFor(win.tabs[i])) } }
    onWidthChanged: win.resizeAll()
    onHeightChanged: win.resizeAll()

    // Title: real user / shell / PTY size. User only when the shell
    // has actually told us (OSC 7 cwd under /home/<user>, /Users/<user>
    // or /root, or an OSC title "user@host…"); otherwise the segment
    // is omitted rather than invented.
    function shellName() {
        var parts = String(Term.shell || "").split("/")
        return parts[parts.length - 1] || "shell" }
    function userName() {
        if (Term.userName) return Term.userName
        var cwd = (win.tab && win.tab.cwd) ? win.tab.cwd : ""
        var m = cwd.match(/^\/(?:home|Users)\/([^\/]+)/)
        if (m) return m[1]
        if (/^\/root(\/|$)/.test(cwd)) return "root"
        var t = (win.tab && win.tab.title) ? win.tab.title : ""
        m = t.match(/^([A-Za-z0-9._-]+)@/)
        return m ? m[1] : "" }
    function titleText() {
        var parts = new Array()
        var u = win.userName()
        if (u) parts.push(u)
        parts.push(win.shellName())
        parts.push(win.paneCols() + "×" + win.paneRows())
        return parts.join(" — ") }

    function makePane(cwd) {
        var sid = Term.createSessionIn(win.paneCols(), win.paneRows(),
                                       cwd || (win.tab && win.tab.cwd) || "")
        return { sid: sid > 0 ? sid : win.nextFakeSid--,
                 alive: sid > 0, history: [], histIdx: -1,
                 marks: [], markIdx: -1, // OSC 133 prompts; -1 = live end
                 mouseMode: 0, bracketed: false, focusRep: false,
                 scrollback: 0,
                 log: sid > 0 ? "" : qsTr("Could not start %1 — see error below.\n").arg(Term.shell) } }
    function newTab(cwd) {
        var p = win.makePane(cwd)
        var t = { tid: win.nextTid++, title: qsTr("Shell %1").arg(win.tabs.length + 1),
                  cwd: "", split: "none", cols: 1, rows: 1, active: 0, panes: [p] }
        win.tabs = win.tabs.concat([t]); win.current = win.tabs.length - 1
        win.focusActive() }
    function cycleTab(dir) {
        if (win.tabs.length < 2) return
        win.current = ((win.current + dir) % win.tabs.length
                       + win.tabs.length) % win.tabs.length
        win.focusActive() }
    function splitPane(dir) {
        if (!win.tab) return
        if (win.tab.panes.length >= 4) { // batch637 F6: say why
            win.showStatus(qsTr("Four panes is the limit for one tab"))
            return }
        var p = win.makePane()
        var copy = win.tabs.slice()
        var t = Object.assign({}, copy[win.current])
        t.panes = t.panes.concat([p]); t.split = dir
        // Grow only the split axis; existing panes keep geometry.
        if (dir === "right") t.cols = Math.min(4, (t.cols || 1) + 1)
        else t.rows = Math.min(4, (t.rows || 1) + 1)
        while (t.cols * t.rows < t.panes.length)
            if (dir === "right") t.cols++; else t.rows++
        t.active = t.panes.length - 1
        copy[win.current] = t; win.tabs = copy
        win.resizeAll(); win.focusActive() }
    function closePaneAt(tabIdx, paneIdx) {
        if (tabIdx < 0 || tabIdx >= win.tabs.length) return
        var t = win.tabs[tabIdx]
        if (paneIdx < 0 || paneIdx >= t.panes.length) return
        if (t.panes.length === 1) { // last pane: same path as
            win.closeTab(tabIdx); return } // closeTab (records cwd, F5)
        if (t.panes[paneIdx].alive) Term.closeSession(t.panes[paneIdx].sid)
        var copy = win.tabs.slice()
        var nt = Object.assign({}, copy[tabIdx])
        nt.panes = nt.panes.slice(); nt.panes.splice(paneIdx, 1)
        if (nt.panes.length === 1) { nt.split = "none"; nt.cols = 1; nt.rows = 1 }
        else { // shrink the axis that no longer needs cells
            while (nt.cols > 1 && (nt.cols - 1) * nt.rows >= nt.panes.length) nt.cols--
            while (nt.rows > 1 && nt.cols * (nt.rows - 1) >= nt.panes.length) nt.rows-- }
        // F5: closing before the active pane keeps focus on it.
        if (paneIdx < nt.active) nt.active--
        nt.active = Math.min(nt.active, nt.panes.length - 1)
        copy[tabIdx] = nt; win.tabs = copy
        win.resizeAll(); win.focusActive() }
    function closeTab(idx) {
        if (idx < 0 || idx >= win.tabs.length) return
        for (var i = 0; i < win.tabs[idx].panes.length; i++)
            if (win.tabs[idx].panes[i].alive)
                Term.closeSession(win.tabs[idx].panes[i].sid)
        if (win.tabs[idx].cwd) win.closedCwds = win.closedCwds.concat([win.tabs[idx].cwd])
        var rest = win.tabs.slice(); rest.splice(idx, 1); win.tabs = rest
        if (idx < win.current) win.current-- // F5: same tab stays focused
        win.current = Math.min(win.current, win.tabs.length - 1)
        if (win.tabs.length === 0) win.newTab(); else win.focusActive() }
    function reopenTab() {
        if (win.closedCwds.length === 0) { win.newTab(); return }
        var cwd = win.closedCwds[win.closedCwds.length - 1]
        win.closedCwds = win.closedCwds.slice(0, -1)
        win.newTab(cwd) }
    function exportTranscript() {
        if (!win.pane) return
        var path = Term.saveTranscript(win.pane.log,
                                       (win.tab ? win.tab.title : "terminal"))
        win.showStatus(path ? qsTr("Saved %1").arg(path)
                            : qsTr("Could not save transcript")) }
    Timer { id: statusTimer; interval: 4000; onTriggered: win.statusText = "" }
    // Paste-warning: multi-line clipboard into a shell that has
    // not enabled bracketed paste runs line by line. First Paste
    // arms and explains; a second Paste within the window sends.
    property string pasteArmedText: ""
    // The arm is bound to the pane it was shown for: arming in
    // one pane and pasting again in another (e.g. a root shell)
    // must warn again there, not inherit the first pane's
    // confirmation (security batch26).
    property int pasteArmedSid: -1
    Timer { id: pasteArmTimer; interval: 6000
            onTriggered: { win.pasteArmedText = ""
                           win.pasteArmedSid = -1 } }
    function copySelection() {
        var view = win.pane ? win.paneViews[win.pane.sid] : null
        var sel = view ? view.selectedText() : ""
        if (sel.length > 0 && Term.copyText(sel)) {
            win.showStatus(qsTr("Copied")) }
        else {
            win.showStatus(qsTr("Select text first (Shift-drag while an app captures the mouse)")) } }
    function selectAllTranscript() {
        var view = win.pane ? win.paneViews[win.pane.sid] : null
        if (view) view.selectAll() }
    function pasteClipboard() {
        if (!win.pane || !win.pane.alive) return
        var text = Term.clipboardText()
        if (text.length === 0) {
            win.showStatus(qsTr("Clipboard is empty")); return }
        // CR counts too: encodePaste normalises \r (and \r\n) to
        // \n, so a CR-only paste runs line by line exactly like
        // an LF one and must warn the same way.
        var multiline = text.indexOf("\n") >= 0
                        || text.indexOf("\r") >= 0
        if (multiline && !Term.bracketedPaste(win.pane.sid)
                && (win.pasteArmedText !== text
                    || win.pasteArmedSid !== win.pane.sid)) {
            win.pasteArmedText = text
            win.pasteArmedSid = win.pane.sid
            pasteArmTimer.restart()
            win.showStatus(qsTr("Multi-line paste will run line by line — Paste again to send")); return }
        win.pasteArmedText = ""; win.pasteArmedSid = -1
        pasteArmTimer.stop()
        Term.pasteText(win.pane.sid, text)
        win.focusActive() }
    function patchPane(sid, fn) {
        for (var i = 0; i < win.tabs.length; i++)
            for (var j = 0; j < win.tabs[i].panes.length; j++)
                if (win.tabs[i].panes[j].sid === sid) {
                    fn(win.tabs[i].panes[j]); win.revision++; return } }
    function patchTabOf(sid, fn) {
        for (var i = 0; i < win.tabs.length; i++)
            for (var j = 0; j < win.tabs[i].panes.length; j++)
                if (win.tabs[i].panes[j].sid === sid) {
                    fn(win.tabs[i]); win.revision++; return } }
    function resetFind() { win.findIndex = -1; win.findStatus = "" }
    onCurrentChanged: win.resetFind()
    function setActivePane(idx) {
        if (!win.tab || win.tab.active === idx) return
        win.tab.active = idx; win.revision++; win.resetFind() }
    Timer { id: focusTimer; interval: 0; onTriggered: {
        if (win.pane && win.paneViews[win.pane.sid])
            win.paneViews[win.pane.sid].focusInput() } }
    function focusActive() { focusTimer.restart() }
    // batch637 F1: typed input honours Broadcast -- every
    // keystroke path goes through here, not Term.write directly.
    function writePane(sid, data) {
        if (win.broadcast && win.tab && win.tab.panes.length > 1) {
            var sent = false
            for (var k = 0; k < win.tab.panes.length; k++)
                if (win.tab.panes[k].alive) {
                    Term.write(win.tab.panes[k].sid, data); sent = true }
            if (sent) return
        }
        Term.write(sid, data) }
    function sendLine(sid, line) {
        var p = null
        for (var i = 0; i < win.tabs.length && !p; i++)
            for (var j = 0; j < win.tabs[i].panes.length; j++)
                if (win.tabs[i].panes[j].sid === sid) p = win.tabs[i].panes[j]
        if (!p || !p.alive) return
        win.patchPane(sid, function(t) { t.markIdx = -1 }) // back to live end
        if (line.trim().length > 0) {
            var h = p.history.concat([line])
            win.patchPane(sid, function(t) { t.history = h; t.histIdx = -1 }) }
        win.writePane(sid, line + "\n") }
    function historyStep(sid, dir) {
        var view = win.paneViews[sid]; if (!view) return null
        var p = null
        for (var i = 0; i < win.tabs.length && !p; i++)
            for (var j = 0; j < win.tabs[i].panes.length; j++)
                if (win.tabs[i].panes[j].sid === sid) p = win.tabs[i].panes[j]
        if (!p || p.history.length === 0) return null
        var idx = p.histIdx
        idx = idx < 0 ? (dir < 0 ? p.history.length - 1 : -1)
                      : Math.max(0, Math.min(p.history.length - 1, idx + dir))
        win.patchPane(sid, function(t) { t.histIdx = idx })
        return idx >= 0 ? p.history[idx] : "" }
    function clearPane(sid) {
        Term.clearSession(sid)
        win.patchPane(sid, function(t) { t.log = ""; t.rich = ""
                                         t.marks = []; t.markIdx = -1 }) }
    // OSC 133 prompt jump. markIdx -1 means "at the live end";
    // stepping down past the newest prompt returns there (and
    // re-enables autoscroll). No marks = shell integration is not
    // set up in that shell: say so instead of silently doing nothing.
    function jumpPrompt(dir) {
        if (!win.pane) return
        var marks = win.pane.marks || []
        if (marks.length === 0) {
            win.showStatus(qsTr("No prompt marks — enable shell integration (see Terminal README)")); return }
        var idx = win.pane.markIdx === undefined ? -1 : win.pane.markIdx
        idx = dir < 0 ? (idx < 0 ? marks.length - 1 : Math.max(0, idx - 1))
                      : (idx < 0 ? -1 : idx + 1)
        var view = win.paneViews[win.pane.sid]
        if (idx < 0 || idx >= marks.length) {
            win.patchPane(win.pane.sid, function(t) { t.markIdx = -1 })
            if (view) view.scrollEnd()
            win.showStatus(qsTr("Latest output")); return }
        win.patchPane(win.pane.sid, function(t) { t.markIdx = idx })
        if (view) view.showLine(marks[idx].line)
        var m = marks[idx]
        win.statusText = (m.finished && m.exitCode >= 0)
            ? qsTr("Prompt %1 of %2 · exit %3").arg(idx + 1)
                  .arg(marks.length).arg(m.exitCode)
            : qsTr("Prompt %1 of %2").arg(idx + 1).arg(marks.length)
        statusTimer.restart() }
    function lastExit() { // newest finished mark's code, or -2 = none
        var p = win.pane
        if (!p || !p.marks) return -2
        for (var i = p.marks.length - 1; i >= 0; i--)
            if (p.marks[i].finished && p.marks[i].exitCode >= 0)
                return p.marks[i].exitCode
        return -2 }
    function findStep(dir) {
        if (!win.pane) return
        var needle = findField.text
        if (!needle) { win.findStatus = qsTr("Type something to find"); return }
        // F4: search the rendered plain text (TextEdit document
        // positions), not pane.log -- one coordinate space even
        // under SGR rich spans.
        var view0 = win.paneViews[win.pane.sid]
        var plain = view0 && view0.plainText ? view0.plainText() : win.pane.log
        var hay = plain.toLowerCase(), ndl = needle.toLowerCase()
        var hits = [], at = hay.indexOf(ndl)
        while (at >= 0) { hits.push(at); at = hay.indexOf(ndl, at + 1) }
        if (hits.length === 0) {
            win.findStatus = qsTr("Not found"); win.findIndex = -1; return }
        win.findIndex = ((win.findIndex + dir) % hits.length + hits.length) % hits.length
        var view = win.paneViews[win.pane.sid]
        if (view) view.showMatch(hits[win.findIndex], needle.length)
        win.findStatus = qsTr("%1 of %2").arg(win.findIndex + 1).arg(hits.length) }

    // Small round button for the hover capsule / panels (dark glass,
    // white glyphs — readable over the navy content in either theme).
    component ToolBtn: Rectangle {
        id: btn
        property string icon: ""
        property string glyph: "" // "split-right" | "split-below"
        property string label: ""
        property bool selected: false
        property bool checkable: false // toggle ToolBtns only
        // Why disabled (batch1047 F7): mac toolbar still shows
        // the help tag on a disabled item, with the limit.
        property string disabledReason: ""
        // Own liveness, NOT Item.enabled (batch1047 F7):
        // enabled=false disables the whole subtree's input,
        // killing hover -- so a disabled-with-reason button
        // could never show its tooltip. Call sites set live;
        // _live folds in ancestor enabled (hidden capsule /
        // closed panel still inert).
        property bool live: true
        readonly property bool _live: btn.live && btn.enabled
        // Where focus goes when this button hides/disables
        // under it (F3): pane, or next enabled sibling (font
        // +/- at the bound keeps the user in the panel).
        property string focusFallback: "pane"
        readonly property bool isToolBtn: true
        // Item.enabled is the disabled gate (GlassButton grammar):
        // no tab stop, no press, glyph desaturates to muted.
        property color fg: "#eef1f8" // capsule navy; panels pass panelText
        signal clicked()
        property int _heldKey: 0 // armed Space/Return/Enter (F2)
        width: 30; height: 26; radius: 13
        border.width: activeFocus && btn._live ? 1 : 0
        border.color: win.profileAccent
        // F10: a blank button is never a Tab stop.
        activeFocusOnTab: btn._live && btn.label.length > 0
        function _moveFocus(dir) { // F5, RTL-aware, wraps
            if (!btn.parent) return
            var sibs = []
            for (var i = 0; i < btn.parent.children.length; i++) {
                var c = btn.parent.children[i]
                if (c.isToolBtn && c.visible && c._live
                        && c.label.length > 0) sibs.push(c)
            }
            if (sibs.length < 2) return
            var at = sibs.indexOf(btn)
            if (at < 0) return
            var step = win.rtl ? -dir : dir
            sibs[(at + step + sibs.length) % sibs.length]
                .forceActiveFocus()
        }
        function _relinquishFocus() { // F3
            btn._heldKey = 0
            if (win.tipOwner === btn) win.tipShown = false
            if (!btn.activeFocus) return
            if (btn.focusFallback === "sibling" && btn.parent) {
                for (var i = 0; i < btn.parent.children.length; i++) {
                    var c = btn.parent.children[i]
                    if (c !== btn && c.isToolBtn && c.visible
                            && c._live && c.label.length > 0) {
                        c.forceActiveFocus(); return
                    }
                }
            }
            win.focusActive()
        }
        onVisibleChanged: if (!btn.visible) btn._relinquishFocus()
        onEnabledChanged: if (!btn.enabled) btn._relinquishFocus()
        onLiveChanged: if (!btn.live) btn._relinquishFocus()
        onActiveFocusChanged: if (!btn.activeFocus) btn._heldKey = 0
        // F8: capsule reflow strands the tip at the old spot.
        onXChanged: if (win.tipOwner === btn) win.tipShown = false
        onYChanged: if (win.tipOwner === btn) win.tipShown = false
        Keys.onPressed: function(event) {
            if (!btn._live) return
            if (event.key === Qt.Key_Escape) { // F2 cancel / F5 leave
                if (btn._heldKey !== 0) btn._heldKey = 0
                else {
                    if (win.profileOpen) win.profileOpen = false
                    if (win.findOpen) win.findOpen = false
                    win.focusActive()
                }
                event.accepted = true
            } else if (event.key === Qt.Key_Left) {
                btn._moveFocus(-1); event.accepted = true
            } else if (event.key === Qt.Key_Right) {
                btn._moveFocus(1); event.accepted = true
            } else if (event.key === Qt.Key_Space
                       || event.key === Qt.Key_Return
                       || event.key === Qt.Key_Enter) {
                // Arm on press, fire on release (mac grammar);
                // auto-repeat never re-arms or re-fires, so
                // holding Space cannot spam tabs/panes/closes.
                if (!event.isAutoRepeat && btn._heldKey === 0)
                    btn._heldKey = event.key
                event.accepted = true
            }
        }
        Keys.onReleased: function(event) {
            if (btn._heldKey !== 0 && event.key === btn._heldKey) {
                btn._heldKey = 0
                if (!event.isAutoRepeat && btn._live
                        && btn.visible) btn.clicked()
                event.accepted = true
            }
        }
        anchors.verticalCenter: parent ? parent.verticalCenter : undefined
        // F4: checked stays visible disabled (dimmed-but-on),
        // agreeing with Accessible.checked.
        color: btn.selected
               ? Qt.rgba(win.profileAccent.r, win.profileAccent.g,
                         win.profileAccent.b,
                         btn._live ? 0.38 : 0.18)
             : btn._live && btnArea.containsMouse
               ? (win.profileLight ? Qt.rgba(0, 0, 0, 0.08)
                                   : Qt.rgba(1, 1, 1, 0.14))
             : "transparent"
        Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
        scale: ((btnArea.pressed && btnArea.containsMouse)
                || btn._heldKey !== 0)
               && btn._live && !Theme.reduceMotion
               ? Theme.pressScaleIcon : 1
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.pressMs
            easing.type: Easing.OutCubic } }
        // F10: icon XOR glyph, never two glyphs overlapped.
        GlassIcon { visible: btn.icon.length > 0 && btn.glyph.length === 0
                    anchors.centerIn: parent; name: btn.icon
                    width: 16; height: 16
                    color: btn.selected
                           ? Qt.rgba(win.profileAccent.r,
                                     win.profileAccent.g,
                                     win.profileAccent.b,
                                     btn._live ? 1 : 0.55)
                           : !btn._live
                           ? (win.profileLight
                              ? Qt.rgba(0, 0, 0, 0.35)
                              : Qt.rgba(1, 1, 1, 0.35))
                           : btn.fg }
        GlassIcon { visible: btn.glyph.length > 0
                    anchors.centerIn: parent; name: btn.glyph
                    width: 16; height: 16
                    color: btn._live ? btn.fg
                           : (win.profileLight
                              ? Qt.rgba(0, 0, 0, 0.35)
                              : Qt.rgba(1, 1, 1, 0.35)) }
        // F1: mouse click never steals keyboard focus from the
        // pane/find field (mac toolbar); if the button held
        // keyboard focus, hand it back to the pane after the
        // action unless the action moved it (Find). F7: hover
        // stays live while disabled for the reason tooltip.
        // F10: right/middle/wheel are swallowed, never fall
        // through to the pane menu/scroll under the capsule;
        // hit target grows 2px into the 4px row spacing.
        MouseArea { id: btnArea; anchors.fill: parent
                    anchors.margins: -2
                    hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                     | Qt.MiddleButton
                    onWheel: function(wheel) { wheel.accepted = true }
                    onClicked: function(mouse) {
                        if (mouse.button !== Qt.LeftButton
                                || !btn._live) return
                        var _hadFocus = btn.activeFocus
                        btn.clicked()
                        if (_hadFocus && btn.activeFocus)
                            win.focusActive()
                    } }
        // Tooltip: 450 ms settle on hover (incl. disabled, F7)
        // AND keyboard focus, shown by the win overlay; never
        // for an invisible button (F3).
        readonly property bool _tipWanted: btn.label.length > 0
            && btn.visible
            && (btnArea.containsMouse
                || (btn.activeFocus && btn._live))
        on_TipWantedChanged: {
            if (btn._tipWanted) tipTimer.restart()
            else { tipTimer.stop()
                   if (win.tipOwner === btn) win.tipShown = false } }
        onClicked: win.tipShown = false
        Timer { id: tipTimer; interval: 450 // F14: comment was right, value was not
                onTriggered: if (btn._tipWanted) {
                    var p = btn.mapToItem(null, btn.width / 2,
                                          btn.height)
                    win.tipText = (!btn._live
                                   && btn.disabledReason.length > 0)
                        ? btn.label + " — " + btn.disabledReason
                        : btn.label
                    win.tipOwner = btn
                    win.tipX = p.x; win.tipY = p.y
                    win.tipShown = true } }
        Accessible.role: Accessible.Button
        Accessible.name: btn.label.length > 0 ? btn.label
                                              : qsTr("Tool button")
        Accessible.focusable: btn._live && btn.label.length > 0
        Accessible.checkable: btn.checkable
        Accessible.checked: btn.selected
        Accessible.description: !btn._live
            ? btn.disabledReason : ""
        Accessible.onPressAction: if (btn._live) btn.clicked()
    }

    // Navy content fills the window (rounded corners); the titlebar
    // slab sits over its top edge, panes run edge-to-edge below it.
    GlassSurface { anchors.fill: parent; z: -1
                   color: win.profile.bg
                   Behavior on color { ColorAnimation {
                       duration: Theme.fadeMs } } }

    // ---- Panes: edge-to-edge under the titlebar ----
    Item { id: paneArea; z: 0
           opacity: 1
           Connections { target: win; function onCurrentChanged() { tabFade.restart() } }
           SequentialAnimation { id: tabFade
               NumberAnimation { target: paneArea; property: "opacity"
                   from: 0.35; to: 1; duration: Theme.fadeMs
                   easing.type: Easing.OutCubic } }
           anchors.top: parent.top; anchors.topMargin: win.titlebarH
           anchors.left: parent.left; anchors.right: parent.right
           anchors.bottom: parent.bottom
        Grid { anchors.fill: parent; spacing: 0
               columns: win.gridCols(); rows: win.gridRows()
            Repeater { model: win.tab ? win.tab.panes : []
                delegate: Rectangle {
                    id: paneItem; required property var modelData
                    required property int index
                    readonly property bool isActive: win.revision >= 0 && (win.tab
                        && paneItem.index === win.tab.active)
                    readonly property bool split: win.tab
                        && win.tab.panes.length > 1
                    width: paneArea.width / win.gridCols()
                    height: paneArea.height / win.gridRows()
                    clip: true; color: "transparent"
                    function focusInput() { cmd.forceActiveFocus() }
                    function showMatch(at, len) { out.selectAndShow(at, at + len) }
                    function showLine(line) { out.scrollToLine(line) }
                    function scrollEnd() { out.scrollToEnd() }
                    function selectedText() { return out.selectedText }
                    function plainText() { return out.plainText() }
                    function selectAll() { out.selectAll() }
                    Component.onCompleted: {
                        win.paneViews[paneItem.modelData.sid] = paneItem
                        if (paneItem.isActive) Qt.callLater(paneItem.focusInput) }
                    Component.onDestruction: delete win.paneViews[paneItem.modelData.sid]
                    // The revision binding alone does not re-evaluate in
                    // the AOT-compiled delegate (QA: prompt invisible
                    // while pane.log held it), so push explicitly.
                    Connections { target: win
                        function onRevisionChanged() {
                            // modelData is a QVariantMap snapshot copy;
                            // read the live pane object by index.
                            var live = win.tab ? win.tab.panes[paneItem.index] : null
                            if (live) { out.text = live.log
                                        out.richText = live.rich || ""
                                        paneItem.placeInput(live) } } }
                    // cmd x/y bindings read the modelData snapshot
                    // (cursorCol frozen at 0: block cursor sat on
                    // the prompt's first glyph). Push from the
                    // live pane like out.text above.
                    function placeInput(live) {
                        cmd.cursorX = 8 + (live.cursorCol || 0) * out.charWidth
                        cmd.cursorY = 6 + (live.cursorLine || 0)
                            * out.lineHeight - out.contentY }
                    onWidthChanged: { var l = win.tab
                        ? win.tab.panes[paneItem.index] : null
                        if (l) placeInput(l) }
                    onHeightChanged: { var l = win.tab
                        ? win.tab.panes[paneItem.index] : null
                        if (l) placeInput(l) }
                    // Split dividers + active-pane hairline (no cards).
                    Rectangle { visible: paneItem.split && win.gridCols() > 1
                                   && paneItem.index < win.tab.panes.length - 1
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.bottom: parent.bottom
                                width: 1; opacity: 0.45
                                color: win.profile.muted }
                    Rectangle { visible: paneItem.split && win.gridRows() > 1
                                   && paneItem.index < win.tab.panes.length - 1
                                anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.right: parent.right; height: 1
                                opacity: 0.45; color: win.profile.muted }
                    Rectangle { visible: paneItem.split && paneItem.isActive
                                anchors.top: parent.top
                                anchors.left: parent.left
                                anchors.right: parent.right; height: 2
                                color: win.profile.accent; opacity: 0.8 }
                    TextAreaLike { id: out
                        anchors.fill: parent
                        anchors.leftMargin: 8; anchors.rightMargin: 8
                        anchors.topMargin: 6; anchors.bottomMargin: 6
                        text: paneItem.modelData.log
                        readOnly: true; mono: true; fontFamily: win.effectiveFont
                        bgColor: "transparent"; fgColor: win.profile.fg
                        selectionColor: win.profile.selection
                        fontSize: win.fontSize; border.width: 0
                        onClicked: Qt.callLater(paneItem.focusInput)
                        // Autoscroll only at the live end: while the
                        // user has jumped to an earlier prompt
                        // (markIdx >= 0) new output must not yank
                        // the view away from what they are reading.
                        onTextChanged: {
                            var live = win.tab
                                ? win.tab.panes[paneItem.index] : null
                            if (!live || live.markIdx === undefined
                                    || live.markIdx < 0)
                                out.scrollToEnd() } }
                    // REAL terminal input: every keystroke goes
                    // straight to the PTY and the shell echoes it
                    // in the grid. The old separate TextInput line
                    // editor was why typing sucked in the VM: text
                    // rendered offset from the prompt, sudo
                    // passwords showed in clear, Tab completion /
                    // arrows / Ctrl keys never reached the shell,
                    // and Enter was the only thing sent.
                    // F11: TextInput (not plain Item) so IME
                    // composition/dead keys work; invisible, the
                    // VT grid is the display. Keys handler below
                    // accepts ordinary keys before insertion;
                    // composed text lands in onTextChanged.
                    TextInput { id: cmd; font.family: Theme.font
                        anchors.fill: parent; z: 4
                        focus: true; color: "transparent"
                        selectionColor: "transparent"
                        selectedTextColor: "transparent"
                        cursorVisible: false
                        inputMethodHints: Qt.ImhNoPredictiveText
                                          | Qt.ImhNoAutoUppercase
                        onTextChanged: if (cmd.text.length > 0
                                          && !cmd.inputMethodComposing) {
                            var t = cmd.text; cmd.text = ""
                            win.writePane(paneItem.modelData.sid, t)
                            out.scrollToEnd() }
                        // Cursor cell, pushed from the live pane by
                        // placeInput() on every screen change.
                        property real cursorX: 9
                        property real cursorY: 6
                        onActiveFocusChanged: {
                            if (activeFocus)
                                win.setActivePane(paneItem.index)
                            Term.sendFocus(paneItem.modelData.sid,
                                           activeFocus) }
                        Keys.onPressed: function(event) {
                            var sid = paneItem.modelData.sid
                            var live = win.tab
                                ? win.tab.panes[paneItem.index] : null
                            if (!live || !live.alive) return
                            var ctrl = (event.modifiers & Qt.ControlModifier) !== 0
                            var shift = (event.modifiers & Qt.ShiftModifier) !== 0
                            var alt = (event.modifiers & Qt.AltModifier) !== 0
                            var meta = (event.modifiers & Qt.MetaModifier) !== 0
                            // Copy/paste: Ctrl+Shift+C/V and Cmd+C/V.
                            // Plain Ctrl+C stays SIGINT, Ctrl+V stays
                            // quoted-insert, as in every real terminal.
                            if ((ctrl && shift && event.key === Qt.Key_C)
                                    || (meta && event.key === Qt.Key_C)) {
                                win.copySelection(); event.accepted = true; return }
                            if ((ctrl && shift && event.key === Qt.Key_V)
                                    || (meta && event.key === Qt.Key_V)) {
                                win.pasteClipboard(); event.accepted = true; return }
                            // Shift+PageUp/Down scrolls scrollback
                            // locally; plain keys go to the app.
                            if (shift && event.key === Qt.Key_PageUp) {
                                out.scrollBy(-out.height * 0.9)
                                event.accepted = true; return }
                            if (shift && event.key === Qt.Key_PageDown) {
                                out.scrollBy(out.height * 0.9)
                                event.accepted = true; return }
                            // F11: Shift+arrows/Home/End scroll
                            // locally (selection-scroll grammar).
                            if (shift && event.key === Qt.Key_Up) {
                                out.scrollBy(-out.lineHeight * 3)
                                event.accepted = true; return }
                            if (shift && event.key === Qt.Key_Down) {
                                out.scrollBy(out.lineHeight * 3)
                                event.accepted = true; return }
                            if (shift && event.key === Qt.Key_Home) {
                                out.scrollBy(-1e9)
                                event.accepted = true; return }
                            if (shift && event.key === Qt.Key_End) {
                                out.scrollToEnd()
                                event.accepted = true; return }
                            if (alt && event.key === Qt.Key_Backspace) {
                                win.writePane(sid, "\u001b\u007f")
                                event.accepted = true; return }
                            // F11: Ctrl+[ ] \ ^ _ / @ (xterm):
                            // ESC, GS, FS, RS, US, DEL-ish, NUL.
                            if (ctrl) {
                                var punct = {}
                                punct[Qt.Key_BracketLeft] = "\u001b"
                                punct[Qt.Key_BracketRight] = "\u001d"
                                punct[Qt.Key_Backslash] = "\u001c"
                                punct[Qt.Key_AsciiCircum] = "\u001e"
                                punct[Qt.Key_Underscore] = "\u001f"
                                punct[Qt.Key_Slash] = "\u001f"
                                punct[Qt.Key_At] = "\u0000"
                                if (punct[event.key] !== undefined) {
                                    win.writePane(sid, punct[event.key])
                                    out.scrollToEnd()
                                    event.accepted = true; return } }
                            var seq = ""
                            switch (event.key) {
                            case Qt.Key_Return:
                            case Qt.Key_Enter: seq = "\r"; break
                            case Qt.Key_Backspace: seq = "\u007f"; break
                            case Qt.Key_Tab: seq = "\t"; break
                            case Qt.Key_Backtab: seq = "\u001b[Z"; break
                            case Qt.Key_Escape: seq = "\u001b"; break
                            case Qt.Key_Up: seq = "\u001b[A"; break
                            case Qt.Key_Down: seq = "\u001b[B"; break
                            case Qt.Key_Right: seq = "\u001b[C"; break
                            case Qt.Key_Left: seq = "\u001b[D"; break
                            case Qt.Key_Home: seq = "\u001b[H"; break
                            case Qt.Key_End: seq = "\u001b[F"; break
                            case Qt.Key_PageUp: seq = "\u001b[5~"; break
                            case Qt.Key_PageDown: seq = "\u001b[6~"; break
                            case Qt.Key_Insert: seq = "\u001b[2~"; break
                            case Qt.Key_Delete: seq = "\u001b[3~"; break
                            case Qt.Key_F1: seq = "\u001bOP"; break
                            case Qt.Key_F2: seq = "\u001bOQ"; break
                            case Qt.Key_F3: seq = "\u001bOR"; break
                            case Qt.Key_F4: seq = "\u001bOS"; break
                            case Qt.Key_F5: seq = "\u001b[15~"; break
                            case Qt.Key_F6: seq = "\u001b[17~"; break
                            case Qt.Key_F7: seq = "\u001b[18~"; break
                            case Qt.Key_F8: seq = "\u001b[19~"; break
                            case Qt.Key_F9: seq = "\u001b[20~"; break
                            case Qt.Key_F10: seq = "\u001b[21~"; break
                            case Qt.Key_F11: seq = "\u001b[23~"; break
                            case Qt.Key_F12: seq = "\u001b[24~"; break
                            }
                            if (seq.length > 0) {
                                if (alt) seq = "\u001b" + seq
                                win.writePane(sid, seq)
                                out.scrollToEnd()
                                event.accepted = true; return }
                            if (ctrl && event.key >= Qt.Key_A
                                    && event.key <= Qt.Key_Z) {
                                win.writePane(sid, String.fromCharCode(
                                    event.key - Qt.Key_A + 1))
                                out.scrollToEnd()
                                event.accepted = true; return }
                            if (ctrl && event.key === Qt.Key_Space) {
                                win.writePane(sid, "\u0000")
                                event.accepted = true; return }
                            if (event.text.length > 0) {
                                win.writePane(sid, alt
                                    ? "\u001b" + event.text : event.text)
                                out.scrollToEnd()
                                event.accepted = true } }
                        Accessible.role: Accessible.EditableText
                        Accessible.name: qsTr("Terminal input") }
                    // Block/bar/underline cursor at the VT cell.
                    Rectangle { id: curRect; z: 6
                        visible: (win.revision >= 0
                                  && paneItem.modelData.alive === true)
                        x: cmd.cursorX
                        y: cmd.cursorY + (win.cursorStyle === "underline"
                               ? Math.round(win.fontSize * 1.3) : 1)
                        width: win.cursorStyle === "bar" ? 2
                             : Math.max(7, win.fontSize * 0.62)
                        height: win.cursorStyle === "underline" ? 2
                              : Math.round(win.fontSize * 1.25)
                        color: win.profile.accent
                        opacity: cmd.activeFocus ? 0.85 : 0.4
                        SequentialAnimation on opacity {
                            running: cmd.activeFocus && !Theme.reduceMotion
                            onRunningChanged: if (!running)
                                curRect.opacity = cmd.activeFocus ? 0.85 : 0.4
                            loops: Animation.Infinite
                            NumberAnimation { from: 0.85; to: 0.15; duration: 530 }
                            NumberAnimation { from: 0.15; to: 0.85; duration: 530 } } }
                    // F13: dead-pane note is a bottom pill, never
                    // painted over the first log line.
                    Rectangle { visible: !(win.revision >= 0 && paneItem.modelData.alive)
                           anchors.left: parent.left; anchors.leftMargin: 9
                           anchors.bottom: parent.bottom; anchors.bottomMargin: 8
                           width: Math.min(parent.width - 18, 360); height: 24
                           radius: 12; color: win.capsuleBg
                           border.color: win.capsuleHairline; border.width: 1
                    Text { anchors.fill: parent; anchors.leftMargin: 10
                           textFormat: Text.PlainText
                           anchors.rightMargin: 10
                           elide: Text.ElideRight
                           verticalAlignment: Text.AlignVCenter
                           text: qsTr("Shell exited — Ctrl+T for a new tab")
                           color: win.profile.muted
                           font.family: Theme.monoFont
                           font.pixelSize: win.fontSize } }
                    // F10: right-click menu + middle-click paste
                    // when the app has not captured the mouse
                    // (mouseCapture below owns it then; Shift
                    // still selects). Left button untouched, so
                    // TextEdit word/line selection survives.
                    MouseArea { anchors.fill: parent; z: 7
                        visible: !(win.revision,
                                   paneItem.modelData.mouseMode > 0)
                        acceptedButtons: Qt.RightButton | Qt.MiddleButton
                        onClicked: function(mouse) {
                            // Selecting a split can rebuild the pane delegate.
                            // Snapshot before activation and finish outside delivery.
                            const pt = paneItem.mapToItem(null, mouse.x, mouse.y)
                            const sid = paneItem.modelData.sid
                            const paste = mouse.button === Qt.MiddleButton
                            win.setActivePane(paneItem.index)
                            Qt.callLater(function() {
                                if (!win.pane || win.pane.sid !== sid || !win.visible) return
                                if (paste) win.pasteClipboard()
                                else paneMenu.openAt(pt.x, pt.y)
                            }) } }
                    MouseArea { anchors.fill: parent; z: -1
                                onClicked: { win.setActivePane(paneItem.index)
                                    cmd.forceActiveFocus() } }
                    // Mouse reporting: while the app captured the
                    // mouse (DECSET 1000/1002/1003) pointer events
                    // go to the PTY; Shift bypasses to selection,
                    // as in macOS Terminal.
                    MouseArea { id: mouseCapture
                        anchors.fill: parent; z: 5
                        visible: (win.revision,
                                  paneItem.modelData.mouseMode > 0)
                        hoverEnabled: visible
                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                                         | Qt.RightButton
                        property int heldButton: -1
                        function cellX(x) {
                            return Math.max(1, Math.floor(
                                (x - 8) / out.charWidth) + 1) }
                        function cellY(y) {
                            var live = win.tab
                                ? win.tab.panes[paneItem.index] : null
                            var sb = live ? (live.scrollback || 0) : 0
                            var line = Math.floor(
                                (y - 6 + out.contentY) / out.lineHeight)
                            return Math.max(1, line - sb + 1) }
                        function mods(m) {
                            return (m & Qt.ShiftModifier ? 4 : 0)
                                 | (m & Qt.AltModifier ? 8 : 0)
                                 | (m & Qt.ControlModifier ? 16 : 0) }
                        function btn(b) {
                            return b === Qt.LeftButton ? 0
                                 : b === Qt.MiddleButton ? 1 : 2 }
                        onPressed: function(mouse) {
                            if (mouse.modifiers & Qt.ShiftModifier) {
                                mouse.accepted = false; return }
                            win.setActivePane(paneItem.index)
                            cmd.forceActiveFocus()
                            mouseCapture.heldButton = btn(mouse.button)
                            Term.sendMouse(paneItem.modelData.sid,
                                mouseCapture.heldButton, true, false,
                                cellX(mouse.x), cellY(mouse.y),
                                mods(mouse.modifiers)) }
                        onReleased: function(mouse) {
                            if (mouseCapture.heldButton < 0) return
                            Term.sendMouse(paneItem.modelData.sid,
                                btn(mouse.button), false, false,
                                cellX(mouse.x), cellY(mouse.y),
                                mods(mouse.modifiers))
                            mouseCapture.heldButton = -1 }
                        onPositionChanged: function(mouse) {
                            if (mouse.modifiers & Qt.ShiftModifier) return
                            var held = mouseCapture.heldButton >= 0
                            Term.sendMouse(paneItem.modelData.sid,
                                held ? mouseCapture.heldButton : 3,
                                held, true,
                                cellX(mouse.x), cellY(mouse.y),
                                mods(mouse.modifiers)) }
                        onWheel: function(wheel) {
                            if (wheel.modifiers & Qt.ShiftModifier) {
                                wheel.accepted = false; return }
                            var up = wheel.angleDelta.y > 0
                            var horiz = Math.abs(wheel.angleDelta.x)
                                        > Math.abs(wheel.angleDelta.y)
                            Term.sendMouse(paneItem.modelData.sid,
                                horiz ? (wheel.angleDelta.x > 0 ? 67 : 66)
                                      : (up ? 64 : 65),
                                true, false,
                                cellX(wheel.x), cellY(wheel.y),
                                mods(wheel.modifiers))
                            wheel.accepted = true } } } } }
    }

    // ---- Slim titlebar: traffic left, folder + title beside it (f-0878) ----
    Item { id: titlebar; z: 10
                LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
                LayoutMirroring.childrenInherit: true
           anchors.top: parent.top; anchors.left: parent.left
           anchors.right: parent.right; height: win.titlebarH
        Rectangle { anchors.fill: parent; color: win.titlebarBg
                    Behavior on color { ColorAnimation {
                        duration: Theme.fadeMs } }
                    radius: win.chromeActive ? Theme.windowRadius : 0 }
        Rectangle { anchors.left: parent.left; anchors.right: parent.right
                    anchors.bottom: parent.bottom; height: 18
                    color: win.titlebarBg } // square off the bottom corners
        Rectangle { anchors.left: parent.left; anchors.right: parent.right
                    anchors.bottom: parent.bottom; height: 1
                    color: win.titlebarSep }
        TrafficLights {
                        anchors.left: parent.left; anchors.leftMargin: 12
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        Row { anchors.left: parent.left; anchors.leftMargin: 72
              anchors.verticalCenter: parent.verticalCenter; spacing: 5
            GlassIcon { name: "folder"; width: 14; height: 14
                        anchors.verticalCenter: parent.verticalCenter
                        color: Theme.dark ? "#98989f" : "#8e8e93" }
            Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                   text: (win.revision, win.width, win.height,
                          win.fontSize, win.current, win.titleText())
                   color: win.titlebarText; font.family: Theme.font
                   font.pixelSize: Theme.fontSize; font.weight: Font.DemiBold
                   elide: Text.ElideRight
                   width: Math.min(implicitWidth,
                                   Math.max(120, win.width - 220)) } }
        // Options, always visible (Dec 26: the gear lived only
        // in the hover capsule, so the toolbar showed no
        // options icon at rest). MacTahoe symbolic gear --
        // same glyph/action as the capsule's Profile button.
        Rectangle { id: optionsBtn
                    anchors.right: parent.right
                    anchors.rightMargin: win.isFullScreen ? 12 : 54
                    anchors.verticalCenter: parent.verticalCenter
                    width: 30; height: 26; radius: 11
                    color: win.profileOpen
                           ? Theme.sidebarSelection
                           : optionsArea.containsMouse
                             ? Theme.hover : "transparent"
                    border.width: optionsBtn.activeFocus ? 1 : 0
                    border.color: Theme.focusRing
                    activeFocusOnTab: true
                    Keys.onSpacePressed: optionsBtn.toggle()
                    Keys.onReturnPressed: optionsBtn.toggle()
                    Keys.onEnterPressed: optionsBtn.toggle()
                    function toggle() {
                        win.findOpen = false
                        win.profileOpen = !win.profileOpen
                        if (win.profileOpen) win.pokeChrome() }
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Profile options")
                    Accessible.checkable: true
                    Accessible.checked: win.profileOpen
                    Accessible.onPressAction: optionsBtn.toggle()
                    GlassIcon { anchors.centerIn: parent
                                name: "gear"
                                width: 15; height: 15
                                color: win.titlebarText }
                    MouseArea { id: optionsArea
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: optionsBtn.toggle() } }
    }

    // Hover zone: top-right corner of the titlebar reveals the capsule.
    // No buttons accepted, so titlebar drag still works through it.
    MouseArea { z: 20; hoverEnabled: true; acceptedButtons: Qt.NoButton
                anchors.top: parent.top; anchors.right: parent.right
                width: 320; height: win.titlebarH
                onEntered: win.pokeChrome()
                onPositionChanged: win.pokeChrome() }

    // ---- Hover-reveal glass capsule, top-right over the content ----
    Rectangle { z: 29; anchors.fill: capsule
                anchors.margins: -2
                anchors.topMargin: 4; anchors.bottomMargin: -6
                radius: capsule.radius + 2; color: Theme.shadowSoft
                opacity: Theme.reduceTransparency ? 0
                         : capsule.opacity * 0.55
                visible: capsule.visible }
    Rectangle { id: capsule; z: 30
                LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
                LayoutMirroring.childrenInherit: true
                anchors.top: parent.top
                anchors.topMargin: win.titlebarH + 8
                anchors.right: parent.right; anchors.rightMargin: 12
                width: Math.min(capsuleRow.implicitWidth + 12,
                                win.width - 24)
                height: 34; radius: 17; clip: true
                color: win.capsuleBg
                border.color: win.capsuleHairline; border.width: 1
                opacity: win.chromeShown ? 1 : 0
                visible: opacity > 0.01
                enabled: win.chromeShown
                scale: win.chromeShown ? 1 : 0.97
                transformOrigin: Item.TopRight
                Behavior on opacity { NumberAnimation {
                    duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
                Behavior on scale { NumberAnimation {
                    duration: Theme.reduceMotion ? 0 : Theme.fadeMs
                    easing.type: Easing.OutCubic } }
        Rectangle { anchors.top: parent.top; anchors.topMargin: 1
                    visible: !Theme.reduceTransparency
                    anchors.left: parent.left; anchors.right: parent.right
                    anchors.leftMargin: 18; anchors.rightMargin: 18
                    height: 1; color: win.profileLight ? Qt.rgba(1, 1, 1, 0.85)
                                                  : Qt.rgba(1, 1, 1, 0.35) }
        MouseArea { anchors.fill: parent; hoverEnabled: true
                    onEntered: win.pokeChrome()
                    onPositionChanged: win.pokeChrome() }
        Row { id: capsuleRow; spacing: 4
              LayoutMirroring.enabled: win.rtl
              anchors.right: parent.right; anchors.rightMargin: 6
              anchors.verticalCenter: parent.verticalCenter
            Text { textFormat: Text.PlainText; visible: win.statusText.length > 0
                   text: win.statusText
                   // Profile accent, not Midnight blue on
                   // Paper/Forest capsules.
                   color: win.profileLight ? win.profileAccent
                          : Qt.lighter(win.profileAccent, 1.6)
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   elide: Text.ElideMiddle
                   width: Math.min(implicitWidth, Math.max(180, win.width * 0.45))
                   Accessible.role: Accessible.AlertMessage // F14 live
                   Accessible.name: win.statusText
                   anchors.verticalCenter: parent.verticalCenter }
            Text { textFormat: Text.PlainText; visible: win.statusText.length === 0
                            && (win.revision, win.lastExit() >= 0)
                   text: (win.revision, qsTr("exit %1").arg(win.lastExit()))
                   color: (win.revision, win.lastExit() === 0)
                       ? (win.profileLight ? "#1a7f37" : "#46b96a")
                       : (win.profileLight ? "#c92a2a" : "#ff7a72")
                   font.family: Theme.monoFont; font.pixelSize: Theme.subhead
                   anchors.verticalCenter: parent.verticalCenter }
            Text { textFormat: Text.PlainText; visible: win.statusText.length === 0
                            && win.width >= 780
                                + Math.max(0, win.tabs.length - 1) * 150
                            && (win.revision, win.tab && win.tab.cwd.length > 0)
                   text: (win.revision, win.tab) ? win.tab.cwd : ""
                   color: win.capsuleMuted
                   font.family: Theme.monoFont; font.pixelSize: Theme.subhead
                   elide: Text.ElideMiddle
                   width: Math.min(implicitWidth, 170)
                   anchors.verticalCenter: parent.verticalCenter }
            // F12: tab strip scrolls horizontally; every tab
            // stays reachable at min width, current scrolled in.
            Flickable { id: tabFlick; visible: win.tabs.length > 1
                  anchors.verticalCenter: parent.verticalCenter
                  height: 26; clip: true
                  width: Math.min(tabRow.implicitWidth,
                                  Math.max(120, win.width - 420))
                  contentWidth: tabRow.implicitWidth; contentHeight: 26
                  boundsBehavior: Flickable.StopAtBounds
                  Connections { target: win
                      function onCurrentChanged() {
                          var x = win.current * 90
                          tabFlick.contentX = Math.max(0, Math.min(x,
                              Math.max(0, tabFlick.contentWidth - tabFlick.width))) } }
            Row { id: tabRow; spacing: 4
                Repeater { model: win.tabs
                    delegate: Rectangle {
                        id: tabPill; required property var modelData
                        required property int index
                        width: tabLabel.width + 40; height: 26; radius: 13
                        anchors.verticalCenter: parent.verticalCenter
                        activeFocusOnTab: win.chromeShown // F9
                        Keys.onSpacePressed:function(event) { if (!event.isAutoRepeat) { win.current = tabPill.index }
                                               win.focusActive() }
                        Keys.onReturnPressed:function(event) { if (!event.isAutoRepeat) { win.current = tabPill.index }
                                                win.focusActive() }
                        Keys.onEnterPressed:function(event) { if (!event.isAutoRepeat) { win.current = tabPill.index }
                                               win.focusActive() }
                        Accessible.role: Accessible.PageTab
                        Accessible.name: tabLabel.text
                        Accessible.checked: tabPill.index === win.current
                        Accessible.focusable: win.chromeShown
                        Accessible.onPressAction: {
                            win.current = tabPill.index; win.focusActive() }
                        scale: tabArea.pressed && !Theme.reduceMotion
                               ? Theme.pressScale : 1
                        Behavior on scale { NumberAnimation {
                            duration: Theme.reduceMotion ? 0 : Theme.pressMs
                            easing.type: Easing.OutCubic } }
                        color: tabPill.index === win.current
                               ? Qt.rgba(win.profileAccent.r, win.profileAccent.g,
                                          win.profileAccent.b, 0.38)
                               : tabArea.containsMouse
                                 ? Qt.rgba(win.profileAccent.r, win.profileAccent.g,
                                          win.profileAccent.b, 0.20)
                                 : win.capsuleChip
                        border.width: tabPill.activeFocus ? 1 : 1
                        border.color: tabPill.activeFocus ? win.profileAccent
                               : tabPill.index === win.current
                               ? Qt.rgba(win.profileAccent.r, win.profileAccent.g,
                                          win.profileAccent.b, 0.65)
                               : win.capsuleHairline
                        Behavior on color { ColorAnimation {
                            duration: Theme.fadeMs } }
                        Behavior on border.color { ColorAnimation {
                            duration: Theme.fadeMs } }
                        Rectangle { width: 6; height: 6; radius: 3
                                    anchors.left: parent.left
                                    anchors.leftMargin: 9
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: (win.revision,
                                            tabPill.modelData.panes[0].alive)
                                           ? (win.profileLight ? "#2e8b4f" : "#46b96a")
                                           : (win.profileLight
                                              ? Qt.rgba(0, 0, 0, 0.35)
                                              : Qt.rgba(1, 1, 1, 0.4)) }
                        Text { textFormat: Text.PlainText; id: tabLabel; anchors.left: parent.left
                               anchors.leftMargin: 20
                               anchors.verticalCenter: parent.verticalCenter
                               text: (win.revision >= 0 && win.tabs[tabPill.index]
                                      ? win.tabs[tabPill.index].title
                                      : tabPill.modelData.title)
                                   + (tabPill.modelData.panes.length > 1
                                      ? "  · " + tabPill.modelData.panes.length : "")
                               color: win.capsuleText; font.family: Theme.font
                               font.pixelSize: Theme.callout
                               font.weight: tabPill.index === win.current
                                   ? Font.DemiBold : Font.Normal
                               elide: Text.ElideRight
                               // Shrink with tab count: fixed
                               // caps overflowed the clipped
                               // capsule (left tabs unreachable)
                               // at min width with 3+ tabs.
                               width: Math.min(implicitWidth,
                                   Math.max(34, Math.min(
                                       win.width < 780 ? 76 : 130,
                                       (win.width - 380)
                                           / Math.max(1, win.tabs.length)
                                           - 40))) }
                        Rectangle { anchors.right: parent.right
                                    anchors.rightMargin: 3
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 20; height: 20; radius: 10
                                    color: tabCloseArea.containsMouse
                                           ? (win.profileLight
                                              ? Qt.rgba(0, 0, 0, 0.10)
                                              : Qt.rgba(1, 1, 1, 0.16))
                                           : "transparent"
                                    border.width: activeFocus ? 1 : 0
                                    border.color: win.profileAccent
                                    activeFocusOnTab: win.chromeShown // F9
                                    Keys.onSpacePressed:
                                        function(event) { if (!event.isAutoRepeat) win.closeTab(tabPill.index) }
                                    Keys.onReturnPressed:
                                        function(event) { if (!event.isAutoRepeat) win.closeTab(tabPill.index) }
                                    Keys.onEnterPressed:
                                        function(event) { if (!event.isAutoRepeat) win.closeTab(tabPill.index) }
                                    Accessible.role: Accessible.Button
                                    Accessible.name: qsTr("Close tab %1")
                                        .arg(tabLabel.text)
                                    Accessible.focusable: win.chromeShown
                                    Accessible.onPressAction:
                                        win.closeTab(tabPill.index)
                                    Behavior on color { ColorAnimation {
                                        duration: Theme.hoverMs } }
                            GlassIcon { anchors.centerIn: parent; name: "x"
                                        width: 11; height: 11
                                        color: win.capsuleMuted }
                            MouseArea { id: tabCloseArea; anchors.fill: parent
                                        anchors.margins: -3
                                        hoverEnabled: true
                                        onClicked: win.closeTab(tabPill.index) } }
                        MouseArea { id: tabArea; anchors.fill: parent; z: -1
                                    hoverEnabled: true
                                    onClicked: { win.current = tabPill.index
                                                 win.focusActive() } } } } } }
            Rectangle { visible: win.tabs.length > 1
                        width: 1; height: 18
                        anchors.verticalCenter: parent.verticalCenter
                        color: win.capsuleHairline }
            ToolBtn { fg: win.capsuleText; icon: "plus"; label: qsTr("New tab (Ctrl+T)")
                      onClicked: win.newTab() }
            ToolBtn { fg: win.capsuleText; glyph: "split-right"; label: qsTr("Split right (Ctrl+Shift+D)")
                      disabledReason: qsTr("Maximum of 4 panes")
                      live: !!win.tab && win.tab.panes.length < 4
                      onClicked: win.splitPane("right") }
            ToolBtn { fg: win.capsuleText; glyph: "split-below"; label: qsTr("Split below (Ctrl+Shift+E)")
                      disabledReason: qsTr("Maximum of 4 panes")
                      live: !!win.tab && win.tab.panes.length < 4
                      onClicked: win.splitPane("below") }
            ToolBtn { visible: win.tab && win.tab.panes.length > 1
                      fg: win.capsuleText
                      icon: "x"; label: qsTr("Close pane (Ctrl+W)")
                      onClicked: win.closePaneAt(win.current, win.tab.active) }
            Rectangle { width: 1; height: 18
                        anchors.verticalCenter: parent.verticalCenter
                        color: win.capsuleHairline }
            ToolBtn { fg: win.capsuleText; icon: "search"; label: qsTr("Find (Ctrl+F)")
                      checkable: true; selected: win.findOpen
                      onClicked: { win.profileOpen = false
                                   win.findOpen = !win.findOpen
                                   if (win.findOpen)
                                       findField.forceActiveFocus()
                                   else win.focusActive() } }
            ToolBtn { fg: win.capsuleText; icon: "users"; label: qsTr("Broadcast input to all panes")
                      visible: win.width >= 700
                      disabledReason: qsTr("Split a pane first")
                      live: !!win.tab && win.tab.panes.length > 1
                      checkable: true; selected: win.broadcast
                      onClicked: win.broadcast = !win.broadcast }
            ToolBtn { fg: win.capsuleText; icon: "save"; label: qsTr("Save transcript (Ctrl+Shift+S)")
                      visible: win.width >= 640
                      onClicked: win.exportTranscript() }
            ToolBtn { fg: win.capsuleText; icon: "gear"; label: qsTr("Profile (Ctrl+Shift+P)")
                      checkable: true; selected: win.profileOpen
                      onClicked: { win.findOpen = false
                                   win.profileOpen = !win.profileOpen
                                   if (win.profileOpen) doneBtn.forceActiveFocus() } } }
    }

    // ---- Preferences: floating glass panel, top-right under the
    // capsule. One popover (mac grammar), not a settings window:
    // profile chips, then aligned label rows. Slides/fades in from
    // the capsule; Esc or Done closes and returns focus to the pane.
    Rectangle { z: 30; anchors.fill: profilePanel
                anchors.margins: -2
                anchors.topMargin: 4; anchors.bottomMargin: -6
                radius: profilePanel.radius + 2; color: Theme.shadowSoft
                opacity: Theme.reduceTransparency ? 0
                         : profilePanel.opacity * 0.55
                visible: profilePanel.visible }
    Rectangle { id: profilePanel; z: 31
                LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
                LayoutMirroring.childrenInherit: true
                enabled: win.profileOpen
                visible: opacity > 0.01
                opacity: win.profileOpen ? 1 : 0
                Behavior on opacity { NumberAnimation {
                    duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
                transform: Translate {
                    y: win.profileOpen ? 0 : -8
                    Behavior on y { NumberAnimation {
                        duration: Theme.springMs
                        easing.type: Easing.OutCubic } } }
                anchors.top: parent.top
                anchors.topMargin: win.titlebarH + 50
                anchors.right: parent.right; anchors.rightMargin: 12
                width: Math.min(364, win.width - 24); clip: true
                height: Math.min(profileCol.implicitHeight + 32,
                                 win.height - win.titlebarH - 64)
                radius: Theme.radiusPopover; color: win.panelBg
                border.color: win.panelHairline; border.width: 1
        Keys.onEscapePressed: { win.profileOpen = false
                                win.focusActive() }
        Flickable { id: profileFlick; anchors.fill: parent; anchors.margins: 16
                    // Tabbing chips/rows walked focus below the
                    // capped panel fold; reveal the control.
                    Connections { target: win
                        function onActiveFocusItemChanged() {
                            var item = win.activeFocusItem
                            if (!item || !win.profileOpen) return
                            for (var n = item; n; n = n.parent)
                                if (n === profileCol) {
                                    var y = item.mapToItem(profileCol, 0, 0).y
                                    if (y < profileFlick.contentY)
                                        profileFlick.contentY = Math.max(0, y - 8)
                                    else if (y + item.height
                                             > profileFlick.contentY + profileFlick.height)
                                        profileFlick.contentY = y + item.height
                                                                - profileFlick.height + 8
                                    return
                                }
                        } }
                    clip: true; contentWidth: width
                    contentHeight: profileCol.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
        Column { id: profileCol
                 width: parent.width
                 spacing: 12
            Row { width: parent.width
                Text { textFormat: Text.PlainText; id: profTitle; text: qsTr("Profiles"); color: win.panelText
                       font.family: Theme.font; font.pixelSize: Theme.title3
                       font.weight: Font.DemiBold
                       anchors.verticalCenter: parent.verticalCenter }
                Item { width: Math.max(0, parent.width
                        - profTitle.implicitWidth - doneBtn.width); height: 1 }
                GlassButton { id: doneBtn; label: qsTr("Done"); primary: true
                    anchors.verticalCenter: parent.verticalCenter
                    onClicked: { win.profileOpen = false
                                 win.focusActive() } } }
            Flow { width: parent.width; spacing: 6
                Repeater { model: win.profiles
                    delegate: Rectangle {
                        id: chip; required property var modelData
                        readonly property bool chosen:
                            win.profileId === chip.modelData.id
                        width: chipLabel.implicitWidth + 40; height: 28
                        radius: 14
                        color: chip.chosen
                               ? Qt.rgba(win.profileAccent.r, win.profileAccent.g,
                                          win.profileAccent.b, 0.32)
                               : (chipArea.containsMouse
                                  ? Qt.rgba(win.profileAccent.r, win.profileAccent.g,
                                          win.profileAccent.b, 0.16)
                                  : win.panelChip)
                        border.color: chip.activeFocus ? win.profileAccent
                               : chip.chosen
                               ? win.profileAccent : win.panelHairline
                        Behavior on color { ColorAnimation {
                            duration: Theme.fadeMs } }
                        scale: chipArea.pressed && !Theme.reduceMotion
                               ? Theme.pressScale : 1
                        Behavior on scale { NumberAnimation {
                            duration: Theme.reduceMotion ? 0
                                      : Theme.pressMs
                            easing.type: Easing.OutCubic } }
                        Rectangle { width: 15; height: 15; radius: 7.5
                                    anchors.left: parent.left
                                    anchors.leftMargin: 7
                                    anchors.verticalCenter: parent.verticalCenter
                                    color: chip.modelData.bg
                                    border.width: 1
                                    border.color: win.panelHairline
                            GlassIcon { anchors.centerIn: parent
                                        name: "terminal"
                                        width: 10; height: 10
                                        color: chip.modelData.accent } }
                        Text { textFormat: Text.PlainText; id: chipLabel; anchors.left: parent.left
                               anchors.leftMargin: 28
                               anchors.verticalCenter: parent.verticalCenter
                               text: chip.modelData.name
                               color: win.panelText
                               font.family: Theme.font; font.pixelSize: Theme.callout
                               font.weight: chip.chosen
                                   ? Font.DemiBold : Font.Normal }
                        border.width: chip.activeFocus ? 1 : 1
                        activeFocusOnTab: win.profileOpen // F9
                        Keys.onSpacePressed: function(event) { if (!event.isAutoRepeat) win.setProfile(chip.modelData.id) }
                        Keys.onReturnPressed: function(event) { if (!event.isAutoRepeat) win.setProfile(chip.modelData.id) }
                        Keys.onEnterPressed: function(event) { if (!event.isAutoRepeat) win.setProfile(chip.modelData.id) }
                        MouseArea { id: chipArea; anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: { chip.forceActiveFocus()
                                                 win.setProfile(
                                                     chip.modelData.id) } }
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: chip.modelData.name
                        Accessible.checkable: true
                        Accessible.checked: chip.chosen
                        Accessible.focusable: win.profileOpen
                        Accessible.onPressAction:
                            win.setProfile(chip.modelData.id) } } }
            Rectangle { width: parent.width; height: 1
                        color: win.panelHairline }
            // Aligned preference rows: 76px label column, controls on
            // one left edge (mac Settings grammar).
            Row { spacing: 8
                Text { textFormat: Text.PlainText; text: qsTr("Text size"); width: 76
                       color: win.panelMuted
                       font.family: Theme.font; font.pixelSize: Theme.callout
                       anchors.verticalCenter: parent.verticalCenter }
                ToolBtn { fg: win.panelText; icon: "minus"; label: qsTr("Smaller text (Ctrl+-)")
                          disabledReason: qsTr("Minimum text size")
                          focusFallback: "sibling"
                          live: win.fontSize > 11
                          onClicked: win.setFontSize(win.fontSize - 1) }
                Text { textFormat: Text.PlainText; text: win.fontSize; width: 28
                       horizontalAlignment: Text.AlignHCenter
                       color: win.panelText; font.family: Theme.monoFont
                       font.pixelSize: Theme.callout
                       anchors.verticalCenter: parent.verticalCenter }
                ToolBtn { fg: win.panelText; icon: "plus"; label: qsTr("Larger text (Ctrl++)")
                          disabledReason: qsTr("Maximum text size")
                          focusFallback: "sibling"
                          live: win.fontSize < 18
                          onClicked: win.setFontSize(win.fontSize + 1) } }
            Row { spacing: 8
                Text { textFormat: Text.PlainText; text: qsTr("Font"); width: 76
                       color: win.panelMuted
                       font.family: Theme.font; font.pixelSize: Theme.callout
                       anchors.verticalCenter: parent.verticalCenter }
                Rectangle { width: Math.min(fontLabel.implicitWidth + 24, 224)
                            height: 26
                            radius: 13
                            color: fontChipArea.containsMouse
                                   ? Qt.rgba(win.profileAccent.r, win.profileAccent.g,
                                          win.profileAccent.b, 0.16)
                                   : win.panelChip
                            Behavior on color { ColorAnimation {
                                duration: Theme.fadeMs } }
                            border.width: activeFocus ? 1 : 1
                            border.color: activeFocus ? win.profileAccent
                                                      : win.panelHairline
                            activeFocusOnTab: win.profileOpen // F9
                            scale: fontChipArea.pressed
                                   && !Theme.reduceMotion
                                   ? Theme.pressScale : 1
                            Behavior on scale { NumberAnimation {
                                duration: Theme.reduceMotion ? 0
                                          : Theme.pressMs
                                easing.type: Easing.OutCubic } }
                            Keys.onSpacePressed: function(event) { if (!event.isAutoRepeat) fontChipArea.cycle() }
                            Keys.onReturnPressed: function(event) { if (!event.isAutoRepeat) fontChipArea.cycle() }
                            Keys.onEnterPressed: function(event) { if (!event.isAutoRepeat) fontChipArea.cycle() }
                            anchors.verticalCenter: parent.verticalCenter
                    GlassIcon { anchors.right: parent.right
                                anchors.rightMargin: 6
                                anchors.verticalCenter: parent.verticalCenter
                                // Click cycles the family; a
                                // chevron promised a menu.
                                name: "repeat"; width: 12; height: 12
                                color: win.panelMuted }
                    Text { textFormat: Text.PlainText; id: fontLabel; anchors.centerIn: parent
                           width: parent.width - 36; elide: Text.ElideRight
                           horizontalAlignment: Text.AlignHCenter
                           text: win.effectiveFont; color: win.panelText
                           font.family: win.effectiveFont; font.pixelSize: Theme.callout }
                    MouseArea { id: fontChipArea; anchors.fill: parent
                                hoverEnabled: true
                                function cycle() {
                                    var fams = win.monoFamilies
                                    var at = fams.indexOf(win.effectiveFont)
                                    win.fontFamily =
                                        fams[(at + 1) % fams.length]
                                    Term.setSetting("fontFamily",
                                                    win.fontFamily) }
                                onClicked: cycle() }
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("Cycle monospace font")
                    Accessible.description: win.effectiveFont
                    Accessible.focusable: win.profileOpen
                    Accessible.onPressAction: fontChipArea.cycle() } }
            Row { spacing: 8
                Text { textFormat: Text.PlainText; text: qsTr("Cursor"); width: 76
                       color: win.panelMuted
                       font.family: Theme.font; font.pixelSize: Theme.callout
                       anchors.verticalCenter: parent.verticalCenter }
                Repeater { model: ["block", "bar", "underline"]
                    delegate: Rectangle { id: curChip
                        required property string modelData
                        readonly property bool chosen:
                            win.cursorStyle === curChip.modelData
                        width: curLabel.implicitWidth + 22; height: 26
                        radius: 13
                        anchors.verticalCenter: parent.verticalCenter
                        color: curChip.chosen
                               ? Qt.rgba(win.profileAccent.r, win.profileAccent.g,
                                          win.profileAccent.b, 0.32)
                               : (curChipArea.containsMouse
                                  ? Qt.rgba(win.profileAccent.r, win.profileAccent.g,
                                          win.profileAccent.b, 0.16)
                                  : win.panelChip)
                        Behavior on color { ColorAnimation {
                            duration: Theme.fadeMs } }
                        border.width: curChip.activeFocus ? 1 : 1
                        border.color: curChip.activeFocus ? win.profileAccent
                               : curChip.chosen
                               ? win.profileAccent : win.panelHairline
                        activeFocusOnTab: win.profileOpen // F9
                        scale: curChipArea.pressed && !Theme.reduceMotion
                               ? Theme.pressScale : 1
                        Behavior on scale { NumberAnimation {
                            duration: Theme.reduceMotion ? 0 : Theme.pressMs
                            easing.type: Easing.OutCubic } }
                        Keys.onSpacePressed: function(event) { if (!event.isAutoRepeat) curChipArea.pick() }
                        Keys.onReturnPressed: function(event) { if (!event.isAutoRepeat) curChipArea.pick() }
                        Keys.onEnterPressed: function(event) { if (!event.isAutoRepeat) curChipArea.pick() }
                        Behavior on border.color { ColorAnimation {
                            duration: Theme.fadeMs } }
                        Text { textFormat: Text.PlainText; id: curLabel; anchors.centerIn: parent
                               text: curChip.modelData === "block" ? qsTr("Block")
                                   : curChip.modelData === "bar"
                                   ? qsTr("Bar") : qsTr("Underline")
                               color: win.panelText
                               font.family: Theme.font; font.pixelSize: Theme.callout }
                        MouseArea { id: curChipArea
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    function pick() {
                                        win.cursorStyle = curChip.modelData
                                        Term.setSetting("cursorStyle",
                                                        win.cursorStyle) }
                                    onClicked: { curChip.forceActiveFocus()
                                                 pick() } }
                        Accessible.role: Accessible.RadioButton
                        Accessible.name: curLabel.text
                        Accessible.checkable: true
                        Accessible.checked: curChip.chosen
                        Accessible.focusable: win.profileOpen
                        Accessible.onPressAction: curChipArea.pick()
                        } } }
            Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                   color: win.panelMuted; font.family: Theme.font
                   font.pixelSize: Theme.subhead; lineHeight: 1.35
                   text: qsTr("Real PTY per pane with a VT screen grid — full-screen apps redraw in place, and CJK/emoji take two cells. Mouse reporting (SGR, urxvt and X10 encodings; Shift-drag still selects), bracketed paste and a multi-line paste warning are built in. Prompt marks (Ctrl+Shift+Up/Down) need shell integration; see the Terminal README.") } } }
    }

    // ---- Find: floating glass capsule under the hover capsule ----
    Rectangle { z: 31; anchors.fill: findBar
                anchors.margins: -2
                anchors.topMargin: 4; anchors.bottomMargin: -6
                radius: findBar.radius + 2; color: Theme.shadowSoft
                opacity: Theme.reduceTransparency ? 0
                         : findBar.opacity * 0.55; visible: findBar.visible }
    Rectangle { id: findBar; z: 32
                LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
                LayoutMirroring.childrenInherit: true
                enabled: win.findOpen
                visible: opacity > 0.01
                opacity: win.findOpen ? 1 : 0
                Behavior on opacity { NumberAnimation {
                    duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
                transform: Translate {
                    y: win.findOpen ? 0 : -8
                    Behavior on y { NumberAnimation {
                        duration: Theme.springMs
                        easing.type: Easing.OutCubic } } }
                anchors.top: parent.top
                anchors.topMargin: win.titlebarH + 50
                anchors.horizontalCenter: parent.horizontalCenter
                width: findRow.implicitWidth + 16; height: 44; radius: 22
                color: win.panelBg
                border.color: win.panelHairline; border.width: 1
        Row { id: findRow; anchors.centerIn: parent; spacing: 6
            LayoutMirroring.enabled: win.rtl
            GlassTextField { id: findField; width: 240
                             placeholder: qsTr("Find in transcript")
                             anchors.verticalCenter: parent.verticalCenter
                             onTextChanged: { win.findIndex = -1
                                              win.findStatus = "" }
                             onAccepted: win.findStep(1) }
            Text { textFormat: Text.PlainText; visible: win.findStatus.length > 0
                   text: win.findStatus; color: win.panelMuted
                   font.family: Theme.font; font.pixelSize: Theme.callout
                   anchors.verticalCenter: parent.verticalCenter }
            ToolBtn { fg: win.panelText; icon: win.rtl ? "chevron-right" : "chevron-left"; label: qsTr("Previous match")
                      onClicked: win.findStep(-1) }
            ToolBtn { fg: win.panelText; icon: win.rtl ? "chevron-left" : "chevron-right"; label: qsTr("Next match")
                      onClicked: win.findStep(1) }
            ToolBtn { fg: win.panelText; icon: "x"; label: qsTr("Close find")
                      onClicked: { win.findOpen = false
                                   win.focusActive() } } } }

    // ToolBtn tooltip pill (profile panel colours, clamped
    // inside the window; resize dismisses rather than strands it).
    Rectangle { id: toolTip; z: 60
                visible: opacity > 0.01 && win.tipText.length > 0
                opacity: win.tipShown ? 1 : 0
                Behavior on opacity { NumberAnimation {
                    duration: Theme.fadeMs } }
                width: Math.min(tipLabel.implicitWidth + 20, 280)
                height: Math.max(24, tipLabel.implicitHeight + 10)
                radius: Math.min(12, height / 2)
                x: Math.max(8, Math.min(win.width - width - 8,
                                        win.tipX - width / 2))
                y: Math.max(8, Math.min(win.height - height - 8,
                                        win.tipY + 8))
                color: win.panelBg
                border.color: win.panelHairline; border.width: 1
        Connections { target: win
                      function onWidthChanged() { win.tipShown = false }
                      function onHeightChanged() { win.tipShown = false } }
        Text { textFormat: Text.PlainText; id: tipLabel; anchors.centerIn: parent
               width: Math.min(implicitWidth, 260)
               wrapMode: Text.Wrap
               horizontalAlignment: Text.AlignHCenter
               text: toolTip.opacity > 0.01 ? win.tipText : ""
               color: win.panelText; font.family: Theme.font
               font.pixelSize: Theme.callout } }

    GlassContextMenu { id: paneMenu // F10 macOS Terminal menu
        model: [ { label: qsTr("Copy"), id: "copy", shortcut: "Ctrl+Shift+C" },
                 { label: qsTr("Paste"), id: "paste", shortcut: "Ctrl+Shift+V" },
                 { label: qsTr("Select All"), id: "select-all" },
                 { separator: true },
                 { label: qsTr("Clear Scrollback"), id: "clear", shortcut: "Ctrl+K" } ]
        onTriggered: function(index, id) {
            if (id === "copy") win.copySelection()
            else if (id === "paste") win.pasteClipboard()
            else if (id === "select-all") win.selectAllTranscript()
            else if (id === "clear" && win.pane) win.clearPane(win.pane.sid)
            win.focusActive() }
        onDismissed: win.focusActive() }
    Rectangle { id: bellFlash; anchors.fill: parent; z: 40
                color: win.profile.fg; opacity: 0; visible: opacity > 0.01
                Accessible.role: Accessible.AlertMessage
                Accessible.name: qsTr("Bell")
        SequentialAnimation { id: bellAnim
            NumberAnimation { target: bellFlash; property: "opacity"
                              to: 0.16; duration: Theme.reduceMotion ? 0 : 70 }
            NumberAnimation { target: bellFlash; property: "opacity"
                              to: 0; duration: Theme.reduceMotion ? 0 : 220; easing.type: Easing.OutCubic } } }
    Connections { target: Term
        function onBell(id) { if (!Theme.reduceMotion) bellAnim.restart() }
        function onScreenChanged(id, rich, plain, cursorLine, cursorCol, alt, scrollback) {
            if (win.findOpen && win.pane && id === win.pane.sid)
                win.findIndex = -1 // F4: offsets moved under us
            win.patchPane(id, function(p) {
                p.rich = rich; p.log = plain
                p.cursorLine = cursorLine; p.cursorCol = cursorCol
                p.alternate = alt; p.scrollback = scrollback }) }
        function onModesChanged(id, mouseMode, bracketed, focusRep) {
            win.patchPane(id, function(p) {
                p.mouseMode = mouseMode; p.bracketed = bracketed
                p.focusRep = focusRep }) }
        function onPromptMarksChanged(id, marks) {
            win.patchPane(id, function(p) { p.marks = marks
                if (p.markIdx >= marks.length) p.markIdx = -1 }) }
        function onTitleChanged(id, title) {
            win.patchTabOf(id, function(t) { t.title = title }) }
        function onCwdChanged(id, cwd) {
            if (cwd) win.patchTabOf(id, function(t) { t.cwd = cwd }) }
        function onFinished(id, code) {
            win.patchPane(id, function(p) { p.alive = false
                p.log += code >= 0 ? qsTr("\n[process exited %1]\n").arg(code)
                                   : qsTr("\n[process ended by signal]\n") }) }
        function onError(id, message) {
            if (id > 0) win.patchPane(id, function(p) {
                p.log += qsTr("[error: %1]\n").arg(message) })
            else if (win.pane) win.patchPane(win.pane.sid, function(p) {
                p.log += qsTr("[error: %1]\n").arg(message) }) } }
    Shortcut { sequence: "Escape"
               enabled: win.profileOpen || win.findOpen
               onActivated: { win.profileOpen = false; win.findOpen = false
                              win.focusActive() } }
    readonly property bool textFieldFocused: findField.activeFocus // F7
    Shortcut { sequence: "Ctrl+T"; enabled: !win.textFieldFocused; onActivated: win.newTab() }
    Shortcut { sequence: "Ctrl+Tab"; enabled: !win.textFieldFocused; onActivated: win.cycleTab(1) }
    Shortcut { sequence: "Ctrl+Shift+Tab"; enabled: !win.textFieldFocused; onActivated: win.cycleTab(-1) }
    Shortcut { sequence: "Ctrl+PageDown"; enabled: !win.textFieldFocused; onActivated: win.cycleTab(1) }
    Shortcut { sequence: "Ctrl+PageUp"; enabled: !win.textFieldFocused; onActivated: win.cycleTab(-1) }
    Shortcut { sequence: "Ctrl+W"; enabled: !win.textFieldFocused
               onActivated: if (win.tab) win.closePaneAt(win.current, win.tab.active) }
    Shortcut { sequence: "Ctrl+Shift+D"; enabled: !win.textFieldFocused; onActivated: win.splitPane("right") }
    Shortcut { sequence: "Ctrl+Shift+E"; enabled: !win.textFieldFocused; onActivated: win.splitPane("below") }
    Shortcut { sequence: "Ctrl+F"; enabled: !win.textFieldFocused; onActivated: { win.profileOpen = false
                                                  win.findOpen = true
                                                  findField.forceActiveFocus() } }
    Shortcut { sequence: "Ctrl+Shift+P"; enabled: !win.textFieldFocused
               onActivated: { win.findOpen = false
                              win.profileOpen = !win.profileOpen
                              if (win.profileOpen) doneBtn.forceActiveFocus() } }
    Shortcut { sequence: "Ctrl+K"; enabled: !win.textFieldFocused
               onActivated: if (win.pane) win.clearPane(win.pane.sid) }
    Shortcut { sequences: ["Ctrl++", "Ctrl+="] // = needs no Shift
               enabled: !win.textFieldFocused
               onActivated: win.setFontSize(win.fontSize + 1) }
    Shortcut { sequence: "Ctrl+-"; enabled: !win.textFieldFocused; onActivated: win.setFontSize(win.fontSize - 1) }
    Shortcut { sequence: "Ctrl+0"; enabled: !win.textFieldFocused; onActivated: win.setFontSize(13) }
    Shortcut { sequence: "Ctrl+Shift+S"; enabled: !win.textFieldFocused; onActivated: win.exportTranscript() }
    Shortcut { sequence: "Ctrl+Shift+Up"; onActivated: win.jumpPrompt(-1) }
    Shortcut { sequence: "Ctrl+Shift+Down"; onActivated: win.jumpPrompt(1) }
    Shortcut { sequence: "Ctrl+Shift+T"; enabled: !win.textFieldFocused; onActivated: win.reopenTab() }
    Shortcut { sequence: "Ctrl+Shift+C"; enabled: !win.textFieldFocused; onActivated: win.copySelection() }
    Shortcut { sequence: "Ctrl+Shift+V"; enabled: !win.textFieldFocused; onActivated: win.pasteClipboard() }
    Shortcut { sequence: "Ctrl+1"; enabled: !win.textFieldFocused; onActivated: if (win.tabs.length > 0) { win.current = 0; win.focusActive() } }
    Shortcut { sequence: "Ctrl+2"; enabled: !win.textFieldFocused; onActivated: if (win.tabs.length > 1) { win.current = 1; win.focusActive() } }
    Shortcut { sequence: "Ctrl+3"; enabled: !win.textFieldFocused; onActivated: if (win.tabs.length > 2) { win.current = 2; win.focusActive() } }
    Shortcut { sequence: "Ctrl+4"; enabled: !win.textFieldFocused; onActivated: if (win.tabs.length > 3) { win.current = 3; win.focusActive() } }
}
