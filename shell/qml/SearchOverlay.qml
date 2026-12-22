// NO pragma ComponentBehavior: Bound here (hover segfault class,
// GlassSegmented Dec 20; Search click crashed whole shell in VMware).
import QtQuick
import QtQuick.Window
import GlassShell
import GlassUI as GlassUI
// Universal search with the prototype prefix grammar:
//   > actions   a: apps   f: files   c: controls & settings   = calculate
// No prefix mixes all of them. Hinglish synonyms map to real targets
// (awaz -> Sound settings, tasveer -> Photos, hisaab -> Calculator...).
// Calculator is a small recursive-descent parser, never eval().
// Settings rows launch the Settings app; pane deep-linking is not wired in
// glass-settings yet and the row detail says so instead of faking it.
Window {
    id: win
    objectName: "search"; property bool open: ShellState.searchOpen
    property bool surfaceConfigured: false

    // Focus retry + outside-click dismiss (bug hunt Dec 22:
    // dead Vision/CC/WiFi/clock clicks): requestActivate()
    // in onVisibleChanged can fire before the layer surface
    // is mapped/exposed and KWin drops it, leaving Escape/
    // typing with the app behind. Retry on Exposed and on
    // the first swapped frames of each open (bounded).
    // Losing activation while open = outside click (mac
    // grammar): dismiss after a short delay so the menu-bar
    // click that toggles this panel -- focus loss lands
    // before its click handler -- cannot close-then-reopen.
    property int _focusRetries: 0
    // Never-activated guard (Lane A Dec 22): layer-shell
    // OnDemand activation is not guaranteed (requestActivate
    // before map is dropped; KWin may activate+deactivate on
    // the opening menubar click release). Dismissing on ANY
    // focus loss closed panels 200ms after opening -- flash/
    // not viewable, dead CC/Search/clock. Only a panel that
    // WAS active, past a 600ms open grace, can outside-click
    // dismiss; a never-activated panel closes via menubar
    // toggle, Esc, or its in-surface click-away.
    property bool _wasActive: false
    property double _openedAtMs: 0
    function _retryFocus() {
        if (!win.open || win.active || win._focusRetries >= 10)
            return
        ++win._focusRetries
        win.requestActivate()
        field.forceActiveFocus()
    }
    Timer { id: dismissTimer; interval: 200
            onTriggered: if (win.open && !win.active
                             && win._wasActive
                             && Date.now() - win._openedAtMs > 600)
                             ShellState.searchOpen = false }
    Connections { target: win
        function onOpenChanged() {
            if (win.open) { win._focusRetries = 0
                                win._wasActive = win.active
                                win._openedAtMs = Date.now() }
            else dismissTimer.stop() }
        function onVisibilityChanged() {
            if (win.visibility === Window.Exposed)
                win._retryFocus() }
        function onFrameSwapped() { win._retryFocus() }
        function onActiveChanged() {
            if (win.active) { win._wasActive = true
                              dismissTimer.stop() }
            else if (win.open && win._wasActive
                     && Date.now() - win._openedAtMs > 600)
                dismissTimer.restart() } }
    visible: surfaceConfigured && (open || panel.opacity > 0.01); color: "transparent"
    flags: Qt.FramelessWindowHint; width: 512
    // Resting state (video f-0055): floating capsule + 4 circular
    // chips, group ~500 wide top-centre, no panel, no results.
    // Typing / a mode grows the frosted panel downward from the
    // field (video f-0220: field top, hairline, results below).
    // The large panel in f-0050 is the first-run Continue sheet,
    // not the resting state -- no panel/chips invented at rest.
    readonly property bool expanded: win.results.length > 0
        || win.mode !== "" || field.text.trim() !== ""
    // Batch107: field width sprang open (Behavior enabled
    // only while expanded) but snapped 496->292 in one frame
    // on clear, while chips faded and the window height
    // sprang -- the return morph (video f-0218) slammed.
    // collapsing keeps the width Behavior alive through the
    // spring back to rest; it is NOT set on open (the liquid
    // morph drives width then, a spring would chase it) and
    // clears on re-expand or once settled (field handler).
    property bool collapsing: false
    onExpandedChanged: {
        if (win.expanded) win.collapsing = false
        else if (win.open) { win.collapsing = true
                             win.trackRects() } }
    // Batch50: expanded panel is double Theme.glass (dark
    // 0.30 Clear x2) yet its muted lines -- section headers,
    // row detail, kind tag, quick-key, empty text, fallback
    // glyph -- sat at white 0.72 with no halo, ~3:1 over the
    // mustard/green bands in Dark on the study wallpaper
    // (batch48 scouted only the short "files" panel; a full
    // results list reaches the bright bands). Same recipe as
    // MenuBar batch48: Dark muted white 0.88 (Increase
    // Contrast / Light keep Theme.muted) + Text.Outline black
    // 0.65 halo + DemiBold muted Dark only; Light dark ink +
    // Raised white halo + regular. Selection wash is neutral
    // cardHover (no accent row), so halo stays on. No scrim/
    // slab, Clear/Tinted veil untouched.
    readonly property color searchMuted: Theme.increaseContrast
        || Theme.light ? Theme.muted : Qt.rgba(1, 1, 1, 0.88)
    readonly property int searchTextStyle: Theme.light
        ? Text.Raised : Text.Outline
    readonly property color searchHalo: Theme.light
        ? Theme.menuTextHalo : Qt.rgba(0, 0, 0, 0.65)
    readonly property int searchMutedWeight: Theme.light
        ? Font.Normal : Font.DemiBold
    // +12 expanded (batch92): room under the expanded panel
    // for its piece shadow, which the surface edge clipped
    // (6px gap before); panel stays anchored exactly as
    // before, resting height untouched.
    height: Math.min(Screen.height - 16,
                win.expanded
                ? 248 + Math.min(340, Math.max(46,
                    win.results.length * 46 - 2
                    + win.sectionCount * 24))
                : 244)
    // Liquid split morph 0..1 (video 08:33, ~0.4 s): one long
    // capsule necks, pinches off a gooey blob, chips separate.
    property real morph: 0
    NumberAnimation { id: morphAnim; target: win; property: "morph"
        from: 0; to: 1; duration: Theme.reduceMotion ? 0 : 140
        easing.type: Easing.OutQuint }
    // Spring, not timed: typing retargets mid-flight and the glass
    // keeps its velocity instead of restarting an easing curve.
    Behavior on height { enabled: !Theme.reduceMotion
        SpringAnimation { spring: Theme.springPanel
        damping: Theme.springDamping; epsilon: 0.25 } }
    property bool primed: true
    onOpenChanged: { // Publish now + track through the spring:
                     // waiting for settle left the first frames
                     // with offset/no per-rect glass, and closing
                     // dropped it under the exit fade.
                     win.publishRects(); win.trackRects() }
    // Per-rect refraction: panel plate + search capsule bend at
    // their own edges (effect reads glass-rects-search.json).
    function publishRects() {
        if (!win.open && !win.visible) return
        var out = []
        // Opposite corners too: mapToItem carries the entrance
        // scale/translate, width does not. Resting rects are the
        // capsule + chips; expanded adds the results card.
        var fp = field.mapToItem(null, 0, 0)
        var fq = field.mapToItem(null, field.width, field.height)
        out.push([fp.x, fp.y, fq.x - fp.x, fq.y - fp.y,
                  (fq.y - fp.y) / 2])
        for (var i = 0; i < chipRepeater.count; ++i) {
            var chip = chipRepeater.itemAt(i)
            if (chip && chip.opacity > 0.05) {
                var cp = chip.mapToItem(null, 0, 0)
                var cq = chip.mapToItem(null, chip.width, chip.height)
                out.push([cp.x, cp.y, cq.x - cp.x, cq.y - cp.y,
                          (cq.x - cp.x) / 2]) } }
        // Height, not expanded: the card springs shut on
        // collapse (batch106), so its refraction rect must
        // ride the shrink instead of dropping under the
        // still-fading panel.
        if (resultsCard.height > 1) {
            var rp = resultsCard.mapToItem(null, 0, 0)
            var rq = resultsCard.mapToItem(null, resultsCard.width,
                                           resultsCard.height)
            out.push([rp.x, rp.y, rq.x - rp.x, rq.y - rp.y, 22]) }
        ShellPrefs.publishGlassRects("search", out, win.open)
    }
    property int rectTrackTicks: 0
    function trackRects() { win.rectTrackTicks = Theme.rectTrackTicks
                             rectTimer.restart() }
    // Bounded tracking through the entrance/exit springs (see
    // Theme.rectTrackMs): rects follow the panel geometry frame
    // by frame, then the final empty publish releases identity
    // once the exit fade is actually done -- closing used to
    // drop the backdrop instantly under a still-visible panel.
    Timer { id: rectTimer; interval: Theme.rectTrackMs; repeat: true
            onTriggered: { if (win.open || win.visible)
                               win.publishRects()
                           if (--win.rectTrackTicks <= 0) { stop()
                               if (!win.open)
                                   ShellPrefs.publishGlassRects(
                                       "search", []) } } }
    onHeightChanged: win.trackRects()
    property bool rebuilding: false
    Timer { id: primeTimer; interval: 400
            onTriggered: win.primed = true }
    // First-open prewarm (delay round 2): appEntries was empty
    // until the first show, so first open paid the .desktop
    // scan/icon resolve before the first keystroke could rank
    // anything. Load at idle (staggered after menu/launcher);
    // Apps.entries() is C++-cached, so the onVisibleChanged
    // refresh stays cheap and current. Never while locked.
    // Capped tries (bug hunt Dec 22): with zero app entries
    // (scan failure / empty dirs) the uncapped timer rescanned
    // the applications dirs every 1.3 s forever -- a permanent
    // wakeup + stat walk on VM disks. First real open still
    // loads entries via onVisibleChanged.
    property int _prewarmTries: 0
    Timer { id: prewarmTimer; interval: 1300; repeat: true
            running: !ShellState.locked
        onTriggered: {
            if (ShellState.locked) return
            if (++win._prewarmTries > 10) { stop(); return }
            if (win.appEntries.length === 0 && !win.open) {
                Apps.reloadIfChanged()
                win.appEntries = win.qaEntries() || Apps.entries() }
            if (win.appEntries.length > 0) stop() } }
    property var appEntries: []
    property var results: []
    property int sectionCount: 0
    property string mode: ""
    property string term: ""
    property string status: ""
    // Settings > Search > Results From (shared customize/*, live
    // via watcher): a category switched off contributes no rows,
    // in mixed results and in its prefix mode alike. Sources:
    // apps, files, settings, calculator, calendar, contacts,
    // dictionary, mail/messages, clipboard, history.
    property bool showApps: true
    property bool showFiles: true
    property bool showSettings: true
    property bool showCalc: true
    // Settings > Search suggestions: recent searches + clipboard
    // history, both live via watcher. Turning either off clears
    // its store (privacy), not just hides the rows.
    property bool showHistory: true
    property bool showClipboard: true
    property bool showCalendar: true
    property bool showContacts: true
    property bool showDictionary: true
    property bool showMailMessages: false
    // Settings > Search > Show related content / Web suggestions:
    // related = same-category apps as the top app hit; web = one
    // row that opens a web search in the default browser (the
    // query leaves the device only when that row is chosen).
    property bool showRelated: true
    property bool showWeb: false
    function asBool(v, fallback) {
        if (v === undefined || v === null || v === "") return fallback
        return v === true || v === "true" || v === 1 || v === "1"
    }
    function pref(key, fallback) {
        return win.asBool(ShellPrefs.sharedGet("customize/" + key, ""),
                          fallback)
    }
    function refreshPrefs() {
        var before = [win.showApps, win.showFiles, win.showSettings,
                      win.showCalc, win.showHistory,
                      win.showClipboard, win.showCalendar,
                      win.showContacts, win.showDictionary,
                      win.showMailMessages, win.showRelated,
                      win.showWeb].join(",")
        win.showApps = win.pref("search-applications", true)
        win.showFiles = win.pref("search-files-and-folders", true)
        win.showSettings = win.pref("search-system-settings", true)
        win.showCalc = win.pref("search-calculator-and-conversions",
                                true)
        win.showHistory = win.pref("search-show-search-history", true)
        win.showClipboard = win.pref("search-clipboard-history-in-search",
                                     true)
            && win.pref("search-clipboard-history", true)
        win.showCalendar = win.pref("search-calendar-events", true)
        win.showContacts = win.pref("search-contacts", true)
        win.showDictionary = win.pref(
            "search-dictionary-definitions", true)
        win.showMailMessages = win.pref(
            "search-mail-and-messages", false)
        win.showRelated = win.pref("search-show-related-content", true)
        win.showWeb = win.pref("search-web-suggestions", false)
        if (!win.showHistory)
            ShellPrefs.setString("search/history", "[]")
        if (!win.showClipboard) System.clearClipboardHistory()
        // The watcher fires for any shared-store write (wallpaper,
        // appearance...); only a category change rebuilds results,
        // so an unrelated write never resets the selection.
        if (win.open && before !== [win.showApps, win.showFiles,
                win.showSettings, win.showCalc, win.showHistory,
                win.showClipboard, win.showCalendar, win.showContacts,
                win.showDictionary, win.showMailMessages,
                win.showRelated, win.showWeb].join(","))
            win.rebuild()
    }
    Connections { target: ShellPrefs
                  function onSharedPrefsChanged() {
                      win.refreshPrefs() } }
    // Async Apps scan (Dec 20 lane A): entries land via
    // countChanged, possibly while Search is already open
    // (first open during startup scan, reload-apps action).
    Connections { target: Apps
                  function onCountChanged() {
                      win.appEntries = win.qaEntries()
                          || Apps.entries()
                      if (win.open) win.rebuild() } }
    readonly property var settingsPanes: [
        { pane: "Sound", keys: "awaz awaaz awaaj volume speaker audio sound mute" },
        { pane: "Wi-Fi", keys: "wifi wi-fi internet net network" },
        { pane: "Bluetooth", keys: "bluetooth bt pair" },
        { pane: "Display", keys: "display brightness roshni chamak screen" },
        { pane: "Appearance", keys: "appearance theme glass dikhawa look dark light" },
        { pane: "General", keys: "general bhasha language region" },
        { pane: "Accessibility", keys: "accessibility" },
        { pane: "Users", keys: "users account user" },
        { pane: "Privacy", keys: "privacy suraksha permissions" }
    ]
    readonly property var aliases: ({
        "awaz": "sound", "awaaz": "sound", "tasveer": "photos",
        "hisaab": "calculator", "roshni": "display", "bhasha": "general",
        "suraksha": "privacy", "dikhawa": "appearance"
    })

    // QA only: sandbox has no installed Glass apps; with qa/icon-dir set,
    // screenshot the shipped 20 with MacTahoe alias icons. Inert live.
    function qaEntries() {
        var dir = ShellPrefs.getString("qa/icon-dir", "")
        if (dir === "") return null
        var apps = [["About","apps/scalable/help-about.svg"],
            ["Archive","apps/scalable/archive-manager.svg"],
            ["Calculator","apps/scalable/accessories-calculator.svg"],
            ["Calendar","apps/scalable/calendar-blue-31.svg"],
            ["Camera","apps/scalable/accessories-camera.svg"],
            ["Clock","apps/scalable/accessories-clock.svg"],
            ["Disks","apps/scalable/partitions.svg"],
            ["Files","apps/scalable/file-manager.svg"],
            ["Activity Monitor","apps/scalable/utilities-system-monitor.svg"],
            ["Music","apps/scalable/multimedia-audio-player.svg"],
            ["Notes","apps/scalable/accessories-notes.svg"],
            ["Photos","apps/scalable/photo.svg"],
            ["Reminders","apps/scalable/stock_tasks.svg"],
            ["Screenshot","apps/scalable/accessories-screenshot.svg"],
            ["Settings","apps/scalable/preferences-system.svg"],
            ["Store","apps/scalable/softwarecenter.svg"],
            ["Terminal","apps/scalable/utilities-terminal.svg"],
            ["Text Editor","apps/scalable/text-editor.svg"],
            ["Translate","apps/scalable/translator.svg"],
            ["Weather","apps/scalable/weather.svg"]]
        return apps.map(function(a, i) {
            return { name: a[0], comment: "", keywords: "", categories: "",
                     exec: "", index: i, icon: dir + "/" + a[1] } })
    }
    // hasApp scanned every entry 3x per keystroke (actionList);
    // cache per entries-array identity (reassigned on reload).
    property var _hasAppFor: null
    property var _hasAppCache: ({})
    function hasApp(bin) {
        if (win._hasAppFor !== win.appEntries) {
            win._hasAppFor = win.appEntries
            win._hasAppCache = {}
        }
        if (bin in win._hasAppCache) return win._hasAppCache[bin]
        var found = null
        for (var i = 0; i < win.appEntries.length; ++i)
            if (win.appEntries[i].exec.indexOf(bin) >= 0) {
                found = win.appEntries[i]; break }
        win._hasAppCache[bin] = found
        return found
    }
    function appRow(a) {
        return { kind: "app", label: a.name, detail: a.comment || a.categories || "",
                 icon: a.icon, index: a.index }
    }
    function appResults(t, limit) {
        if (!win.showApps) return []
        var out = [], i, a
        if (t === "") {
            for (i = 0; i < Math.min(limit, win.appEntries.length); ++i)
                out.push(win.appRow(win.appEntries[i]))
            return out
        }
        // Score buckets (100/95/80/70/60/50 are the only
        // scores): allocating {score,row} for every match and
        // localeCompare-sorting all of them to keep `limit`
        // rows was the per-keystroke cost on broad queries.
        // Bucket by score, sort only until the limit fills,
        // build rows only for survivors. Tie order inside a
        // bucket stays label localeCompare, as before.
        var buckets = { 100: [], 95: [], 80: [], 70: [],
                        60: [], 50: [] }
        // Hoisted out of the per-app loop: alias lookup and the
        // multi-word split were redone for every installed app on
        // every keystroke.
        var alias = win.aliases[t]
        var parts = t.indexOf(" ") > 0 ? t.split(/\s+/) : null
        for (i = 0; i < win.appEntries.length; ++i) {
            a = win.appEntries[i]
            // Apps.entries() precomputes these per scan; the
            // fallback covers the QA fixture entries only.
            var name = a.nameLower || a.name.toLowerCase()
            var hay = a.searchText || (a.name + " " + a.keywords
                    + " " + a.comment + " " + a.categories).toLowerCase()
            var score = 0
            if (name.indexOf(t) === 0) score = 100
            else if (name.indexOf(t) >= 0) score = 80
            else if ((a.keywordsLower
                      || (a.keywords || "").toLowerCase()).indexOf(t) >= 0) score = 60
            else if (hay.indexOf(t) >= 0) score = 50
            if (alias && hay.indexOf(alias) >= 0) score = Math.max(score, 95)
            if (score === 0 && parts) {
                var all = true
                for (var p = 0; p < parts.length; ++p)
                    if (hay.indexOf(parts[p]) < 0) all = false
                if (all) score = 70
            }
            if (score > 0) buckets[score].push(a)
        }
        var order = [100, 95, 80, 70, 60, 50]
        for (var b = 0; b < order.length && out.length < limit; ++b) {
            var bucket = buckets[order[b]]
            if (bucket.length === 0) continue
            bucket.sort(function(x, y) {
                return x.name.localeCompare(y.name) })
            for (i = 0; i < bucket.length && out.length < limit; ++i)
                out.push(win.appRow(bucket[i]))
        }
        return out
    }
    property string _historyRaw: "\u0000"
    property var _historyCache: []
    function searchHistory() {
        if (!win.showHistory) return []
        // JSON.parse per keystroke before; parse only on change.
        var raw = ShellPrefs.getString("search/history", "[]")
        if (raw === win._historyRaw) return win._historyCache
        win._historyRaw = raw
        try {
            var arr = JSON.parse(raw)
            win._historyCache = Array.isArray(arr) ? arr : []
        } catch (e) { win._historyCache = [] }
        return win._historyCache
    }
    function recordHistory(q) {
        if (!win.showHistory || q.trim() === "") return
        var hist = win.searchHistory().filter(function(h) {
            return h.toLowerCase() !== q.trim().toLowerCase() })
        hist.unshift(q.trim())
        ShellPrefs.setString("search/history",
                             JSON.stringify(hist.slice(0, 8)))
    }
    function historyResults(t, limit) {
        var out = [], hist = win.searchHistory()
        for (var i = 0; i < hist.length && out.length < limit; ++i)
            if (t === "" || hist[i].toLowerCase().indexOf(t) >= 0)
                out.push({ kind: "history", label: hist[i],
                           detail: "Recent search", icon: "" })
        return out
    }
    function clipboardResults(t, limit) {
        if (!win.showClipboard) return []
        if (t.length < 2 && win.mode !== "clipboard") return []
        var out = [], hist = System.clipboardHistory()
        for (var i = 0; i < hist.length && out.length < limit; ++i)
            if (hist[i].toLowerCase().indexOf(t) >= 0)
                out.push({ kind: "clipboard",
                           label: hist[i].split("\n")[0].substring(0, 80),
                           detail: "Clipboard", icon: "",
                           value: hist[i] })
        return out
    }
    function calendarResults(t, limit) {
        if (!win.showCalendar || t.length < 2) return []
        var evs = System.calendarEvents(t, limit), out = []
        for (var i = 0; i < evs.length; ++i) {
            var e = evs[i]
            var when = e.date + (e.time ? " " + e.time : "")
            out.push({ kind: "calendar", label: e.title,
                       detail: "Calendar \u00b7 " + when
                           + (e.location ? " \u00b7 " + e.location : ""),
                       icon: "" })
        }
        return out
    }
    function contactResults(t, limit) {
        if (!win.showContacts || t.length < 2) return []
        var cs = System.contactResults(t, limit), out = []
        for (var i = 0; i < cs.length; ++i)
            out.push({ kind: "contact", label: cs[i].name,
                       detail: "Contact"
                           + (cs[i].detail ? " \u00b7 " + cs[i].detail
                                           : ""),
                       icon: "" })
        return out
    }
    function dictionaryResults(t, limit) {
        if (!win.showDictionary || t.length < 2) return []
        var ds = System.dictionaryResults(t, limit), out = []
        for (var i = 0; i < ds.length; ++i)
            out.push({ kind: "dictionary", label: ds[i].word,
                       detail: ds[i].definition
                           ? ds[i].definition : "Dictionary",
                       icon: "" })
        return out
    }
    function mailMessageResults(t, limit) {
        if (!win.showMailMessages || t.length < 2) return []
        var ms = System.mailMessageResults(t, limit), out = []
        for (var i = 0; i < ms.length; ++i)
            out.push({ kind: "mailmessage", label: ms[i].label,
                       detail: ms[i].detail, icon: "",
                       app: ms[i].app })
        return out
    }
    function relatedResults(t, existing, limit) {
        if (!win.showRelated || !win.showApps || t.length < 2)
            return []
        var top = null, seen = {}
        for (var i = 0; i < existing.length; ++i) {
            if (existing[i].kind === "app") {
                seen[existing[i].index] = true
                if (!top) top = existing[i]
            }
        }
        if (!top) return []
        var cats = []
        for (var j = 0; j < win.appEntries.length; ++j)
            if (win.appEntries[j].index === top.index) {
                cats = (win.appEntries[j].categoryList
                        || (win.appEntries[j].categories || "")
                            .split(/\s+/)).filter(function(c) {
                        return c.length > 2 })
                break
            }
        if (cats.length === 0) return []
        var out = []
        for (var k = 0; k < win.appEntries.length
             && out.length < limit; ++k) {
            var a = win.appEntries[k]
            if (seen[a.index]) continue
            var ac = a.categoryList
                     || (a.categories || "").split(/\s+/)
            var shared = ""
            for (var m = 0; m < cats.length; ++m)
                if (ac.indexOf(cats[m]) >= 0) { shared = cats[m]; break }
            if (shared === "") continue
            out.push({ kind: "related", label: a.name,
                       detail: "Related \u00b7 " + shared
                           + " \u00b7 like " + top.label,
                       icon: a.icon, index: a.index })
        }
        return out
    }
    function webResults(q, t) {
        if (!win.showWeb || t.length < 2) return []
        return [{ kind: "web",
                  label: "Search the web for \u201c" + q.trim() + "\u201d",
                  detail: "Opens in your default browser",
                  icon: "", query: q.trim() }]
    }
    readonly property var settingsPanesLower:
        win.settingsPanes.map(function(s) {
            return s.pane.toLowerCase() })
    function settingsResults(t, limit) {
        if (!win.showSettings) return []
        var out = [], alias = win.aliases[t]
        for (var i = 0; i < win.settingsPanes.length && out.length < limit; ++i) {
            var s = win.settingsPanes[i]
            if (t === "" || win.settingsPanesLower[i].indexOf(t) >= 0
                    || s.keys.indexOf(t) >= 0
                    || alias === win.settingsPanesLower[i])
                out.push({ kind: "settings", label: s.pane, pane: s.pane, icon: "",
                           detail: "Settings" })
        }
        return out
    }
    // Rebuilt only when a label input flips (wifi/bluetooth/mute
    // state or the app list), not per keystroke: 12-15 objects +
    // lowercased labels each rebuild before.
    property var _actionCache: null
    property string _actionCacheKey: ""
    function actionList() {
        var key = [System.wifiOn, System.bluetoothOn,
                   System.volumeMuted,
                   win.appEntries.length].join(",")
        if (win._actionCache && win._actionCacheKey === key
                && win._hasAppFor === win.appEntries)
            return win._actionCache
        var list = [
            { action: "lock", label: "Lock", keys: "lock band karo screen" },
            { action: "launcher", label: "Open Launcher", keys: "launcher apps grid" },
            { action: "controls", label: "Open Control Centre", keys: "controls control centre panel" },
            { action: "accessibility", label: "Open Accessibility Shortcuts", keys: "accessibility shortcuts type to speak screen reader zoom dwell" },
            { action: "wifi", label: (System.wifiOn ? "Turn Wi-Fi Off" : "Turn Wi-Fi On"),
              keys: "wifi wi-fi internet net" },
            { action: "bluetooth", label: (System.bluetoothOn ? "Turn Bluetooth Off" : "Turn Bluetooth On"),
              keys: "bluetooth bt" },
            { action: "mute", label: (System.volumeMuted ? "Unmute" : "Mute"), keys: "mute awaz sound volume" },
            { action: "vol-up", label: "Volume Up", keys: "volume awaz sound up" },
            { action: "vol-down", label: "Volume Down", keys: "volume awaz sound down" },
            { action: "bright-up", label: "Brightness Up", keys: "brightness roshni display up" },
            { action: "bright-down", label: "Brightness Down", keys: "brightness roshni display down" },
            { action: "reload-apps", label: "Reload App List", keys: "reload refresh apps rescan" }
        ]
        if (win.hasApp("glass-settings"))
            list[list.length] = { action: "settings", label: "Open Settings", keys: "settings preferences" }
        if (win.hasApp("glass-files"))
            list[list.length] = { action: "files", label: "Open Files", keys: "files finder folder" }
        if (win.hasApp("glass-terminal"))
            list[list.length] = { action: "terminal", label: "Open Terminal", keys: "terminal shell console" }
        for (var j = 0; j < list.length; ++j)
            list[j].labelLower = list[j].label.toLowerCase()
        win._actionCache = list
        win._actionCacheKey = key
        return list
    }
    function actionResults(t, limit, controlsOnly) {
        var out = [], list = win.actionList()
        for (var i = 0; i < list.length && out.length < limit; ++i) {
            var a = list[i]
            if (controlsOnly && ["wifi", "bluetooth", "mute", "vol-up", "vol-down",
                                 "bright-up", "bright-down"].indexOf(a.action) < 0) continue
            if (t === "" || a.labelLower.indexOf(t) >= 0 || a.keys.indexOf(t) >= 0)
                out.push({ kind: "action", label: a.label, detail: "Action", icon: "", action: a.action })
        }
        return out
    }
    function fileResults(t, limit) {
        if (!win.showFiles || t === "") return []
        var files = Apps.searchFiles(t, limit), out = []
        for (var i = 0; i < files.length; ++i)
            out.push({ kind: "file", label: files[i].name, detail: files[i].detail,
                       icon: "", path: files[i].path })
        return out
    }
    // --- calculator: + - * / % ^ ( ) unary, pi/e, sqrt/abs/round/floor/
    // ceil/sin/cos/tan/log/ln/exp, implicit multiplication, postfix %
    // with macOS percent context (200 + 10% = 220, like Calculator;
    // a parenthesised or multiplied percent stays a plain /100).
    function calculate(expr) {
        var tokens = [], i = 0, m
        var s = expr.replace(/,/g, "")
        while (i < s.length) {
            var ch = s.charAt(i)
            if (ch === " " || ch === "\t") { ++i; continue }
            if (/[0-9.]/.test(ch)) {
                m = /^[0-9]*\.?[0-9]+/.exec(s.substring(i))
                if (!m) return { ok: false }
                tokens.push({ t: "num", v: parseFloat(m[0]) }); i += m[0].length; continue
            }
            if (/[a-zA-Z]/.test(ch)) {
                m = /^[a-zA-Z]+/.exec(s.substring(i))
                tokens.push({ t: "name", v: m[0].toLowerCase() }); i += m[0].length; continue
            }
            if ("+-*/%^".indexOf(ch) >= 0) { tokens.push({ t: "op", v: ch }); ++i; continue }
            if (ch === "(") { tokens.push({ t: "lp" }); ++i; continue }
            if (ch === ")") { tokens.push({ t: "rp" }); ++i; continue }
            return { ok: false }
        }
        if (tokens.length === 0) return { ok: false }
        var pos = 0
        function peek() { return pos < tokens.length ? tokens[pos] : null }
        function parseExpr() {
            var v = parseTerm()
            while (peek() && peek().t === "op" && (peek().v === "+" || peek().v === "-")) {
                var op = tokens[pos++].v
                var start = pos, rhs = parseTerm()
                // Percent context: the whole right-hand term is one
                // postfix-% factor (10%, sqrt(16)%, -10%) with no
                // multiplication/division/power inside it, so it means
                // that percent OF the running total. "(10%)" ends in
                // ")" and "2*10%" contains "*", so both stay plain.
                var pct = pos - start >= 2
                    && tokens[pos - 1].t === "op" && tokens[pos - 1].v === "%"
                    && !(tokens[pos - 2].t === "op" && tokens[pos - 2].v === "%")
                for (var k = start; pct && k < pos - 1; ++k)
                    if (tokens[k].t === "op" && "*/%^".indexOf(tokens[k].v) >= 0)
                        pct = false
                if (pct) rhs = v * rhs
                v = op === "+" ? v + rhs : v - rhs
            }
            return v
        }
        function parseTerm() {
            var v = parseFactor()
            while (peek()) {
                var tk = peek()
                if (tk.t === "op" && (tk.v === "*" || tk.v === "/" || tk.v === "%")) {
                    ++pos
                    var rhs = parseFactor()
                    v = tk.v === "*" ? v * rhs : tk.v === "/" ? v / rhs : v % rhs
                } else if (tk.t === "lp" || tk.t === "name" || tk.t === "num") {
                    v = v * parseFactor() // implicit multiplication: 2pi, 2(3+4)
                } else break
            }
            return v
        }
        function parseFactor() {
            var tk = peek()
            if (tk && tk.t === "op" && tk.v === "-") { ++pos; return -parseFactor() }
            if (tk && tk.t === "op" && tk.v === "+") { ++pos; return parseFactor() }
            return parsePower()
        }
        function parsePower() {
            var v = parseAtom()
            var tk = peek()
            if (tk && tk.t === "op" && tk.v === "^") { ++pos; v = Math.pow(v, parseFactor()) }
            // Postfix percent only when % is not a binary modulo.
            while (peek() && peek().t === "op" && peek().v === "%") {
                var next = pos + 1 < tokens.length ? tokens[pos + 1] : null
                if (next && (next.t === "num" || next.t === "lp" || next.t === "name")) break
                ++pos; v = v / 100
            }
            return v
        }
        function parseAtom() {
            var tk = peek()
            if (!tk) throw "end"
            if (tk.t === "num") { ++pos; return tk.v }
            if (tk.t === "lp") {
                ++pos
                var v = parseExpr()
                if (!peek() || peek().t !== "rp") throw "paren"
                ++pos; return v
            }
            if (tk.t === "name") {
                ++pos
                if (tk.v === "pi") return Math.PI
                if (tk.v === "e") return Math.E
                var fns = { sqrt: Math.sqrt, abs: Math.abs, round: Math.round,
                            floor: Math.floor, ceil: Math.ceil, sin: Math.sin,
                            cos: Math.cos, tan: Math.tan, log: Math.log10,
                            ln: Math.log, exp: Math.exp }
                if (!fns[tk.v]) throw "name"
                if (!peek() || peek().t !== "lp") throw "call"
                ++pos
                var arg = parseExpr()
                if (!peek() || peek().t !== "rp") throw "paren"
                ++pos
                return fns[tk.v](arg)
            }
            throw "atom"
        }
        try {
            var value = parseExpr()
            if (pos !== tokens.length || !isFinite(value)) return { ok: false }
            return { ok: true, value: value }
        } catch (e) {
            return { ok: false }
        }
    }
    function formatNumber(v) {
        if (Math.abs(v - Math.round(v)) < 1e-10) return String(Math.round(v))
        return String(parseFloat(v.toPrecision(12)))
    }
    function calcRow(expr) {
        if (!win.showCalc) return null
        var r = win.calculate(expr)
        if (!r.ok) return null
        return { kind: "calc", label: "= " + win.formatNumber(r.value),
                 detail: expr + "  ·  Enter copies the result", icon: "",
                 value: win.formatNumber(r.value) }
    }
    // Emoji & Symbols (Settings > Keyboard > Press fn key to
    // opens Search here): a named set, matched by name or by
    // the word "emoji"; picking one copies it for pasting --
    // Search fields are the shell's, so copy is the honest
    // insert. Symbols ride along (© ® ™ ° ± × ÷ → ← ↑ ↓ ♥ ★).
    // Static table: built once, not 45 fresh arrays per keystroke.
    readonly property var emojiTable: [
            ["😀", "grinning face smile"], ["😂", "joy laugh tears"],
            ["🙂", "slight smile"], ["😉", "wink"],
            ["😍", "heart eyes love"], ["🤔", "thinking"],
            ["😴", "sleepy"], ["😢", "cry sad"],
            ["😡", "angry"], ["👍", "thumbs up yes"],
            ["👎", "thumbs down no"], ["👏", "clap applause"],
            ["🙏", "please thanks pray"], ["💪", "strong muscle"],
            ["🔥", "fire hot"], ["✨", "sparkles shine"],
            ["🎉", "party celebration"], ["❤️", "heart love"],
            ["💔", "broken heart"], ["⭐", "star"],
            ["☀️", "sun sunny"], ["🌙", "moon night"],
            ["☔", "umbrella rain"], ["⚡", "lightning bolt"],
            ["🍎", "apple"], ["☕", "coffee"],
            ["🚀", "rocket launch"], ["💡", "idea bulb"],
            ["📌", "pin"], ["✅", "check done yes"],
            ["❌", "cross no"], ["⚠️", "warning"],
            ["©", "copyright symbol"], ["®", "registered symbol"],
            ["™", "trademark symbol"], ["°", "degree symbol"],
            ["±", "plus minus symbol"], ["×", "multiply symbol"],
            ["÷", "divide symbol"], ["→", "arrow right symbol"],
            ["←", "arrow left symbol"], ["↑", "arrow up symbol"],
            ["↓", "arrow down symbol"], ["♥", "heart suit symbol"],
        ["★", "star symbol"]
    ]
    function emojiResults(t, limit) {
        var all = win.emojiTable
        var out = new Array()
        for (var i = 0; i < all.length && out.length < limit; ++i) {
            if (t === "emoji" || t === "symbol"
                    || all[i][1].indexOf(t) >= 0)
                out.push({ kind: "emoji",
                           label: all[i][0] + "  " + all[i][1],
                           detail: "Enter copies it", icon: "",
                           value: all[i][0] })
        }
        return out
    }
    function appendAll(out, rows) {
        for (var i = 0; i < rows.length; ++i) out.push(rows[i])
        return out
    }
    function rebuild() {
        var q = field.text.trim(), t = q.toLowerCase()
        win.mode = ""; win.term = t
        var out = []
        if (q.indexOf(">") === 0) {
            win.mode = "actions"; win.term = q.substring(1).trim().toLowerCase()
            out = win.actionResults(win.term, 12, false)
        } else if (q.indexOf("=") === 0) {
            win.mode = "calc"; win.term = q.substring(1).trim()
            var row = win.term === "" ? null : win.calcRow(win.term)
            out = !win.showCalc
                ? [{ kind: "none", icon: "",
                     label: "Calculator results are turned off",
                     detail: "Turn on Calculator and conversions in Settings" }]
                : row ? [row] : [{ kind: "none", icon: "",
                label: win.term === "" ? "Type an expression, e.g. = 12 * (3 + 4)" : "Not a valid expression",
                detail: "Calculator: + - * / % ^ ( ) sqrt() pi" }]
        } else if (/^[afc]:/i.test(q)) {
            var prefix = q.charAt(0).toLowerCase()
            win.term = q.substring(2).trim().toLowerCase()
            if (prefix === "a") { win.mode = "apps"; out = win.appResults(win.term, 12) }
            else if (prefix === "f") { win.mode = "files"; out = win.fileResults(win.term, 12) }
            else {
                win.mode = "controls"
                out = win.appendAll(win.settingsResults(win.term, 9),
                                    win.actionResults(win.term, 7, true))
            }
        } else if (q.indexOf("clip:") === 0) {
            win.mode = "clipboard"
            win.term = q.substring(5).trim().toLowerCase()
            out = win.clipboardResults(win.term, 12)
        } else if (t === "emoji" || t === "symbol") {
            out = win.emojiResults(t, 12)
        } else if (t === "") {
            // Resting capsule shows nothing below it (video).
            out = []
        } else {
            if ((/^[0-9]/.test(t) || t.charAt(0) === "(" || t.charAt(0) === ".")
                    && /[+\-*/%^]/.test(t)) {
                var crow = win.calcRow(q)
                if (crow) out.push(crow)
            }
            // Push into one array: the concat chain copied the
            // growing result list ~12 times per keystroke.
            win.appendAll(out, win.emojiResults(t, 3))
            win.appendAll(out, win.settingsResults(t, 3))
            win.appendAll(out, win.appResults(t, 6))
            win.appendAll(out, win.actionResults(t, 3, false))
            if (t.length >= 2) {
                win.appendAll(out, win.fileResults(t, 4))
                win.appendAll(out, win.calendarResults(t, 3))
                win.appendAll(out, win.contactResults(t, 3))
                win.appendAll(out, win.dictionaryResults(t, 2))
                win.appendAll(out, win.mailMessageResults(t, 3))
                win.appendAll(out, win.clipboardResults(t, 3))
                win.appendAll(out, win.historyResults(t, 2))
            }
            win.appendAll(out, win.relatedResults(t, out, 3))
            win.appendAll(out, win.webResults(q, t))
        }
        var sections = 0, lastKind = ""
        for (var si = 0; si < out.length; ++si)
            if (out[si].kind !== lastKind) {
                lastKind = out[si].kind
                if (lastKind !== "none") ++sections }
        win.sectionCount = sections
        win.rebuilding = true
        win.results = out
        list.currentIndex = out.length > 0 && field.text.trim() !== "" ? 0 : -1
        win.rebuilding = false
    }
    function kindLabel(kind) {
        return kind === "app" ? "App" : kind === "file" ? "File"
             : kind === "settings" ? "Settings" : kind === "action" ? "Action"
             : kind === "calc" ? "Calculator"
             : kind === "history" ? "Recent"
             : kind === "clipboard" ? "Clipboard"
             : kind === "calendar" ? "Calendar"
             : kind === "contact" ? "Contact"
             : kind === "dictionary" ? "Dictionary"
             : kind === "mailmessage" ? "Mail/Messages"
             : kind === "related" ? "Related"
             : kind === "emoji" ? "Emoji"
             : kind === "web" ? "Web" : ""
    }
    function emptyText() {
        if (win.mode === "apps" && !win.showApps)
            return "Applications are turned off in Settings"
        if (win.mode === "files" && !win.showFiles)
            return "Files and folders are turned off in Settings"
        if (win.mode === "clipboard")
            return "Clipboard history is empty"
        if (win.term === "" && win.mode === "") return "Type to search"
        if (win.mode === "files") return win.term === "" ? "Type a filename to search your folders"
                                                         : "No files match “" + win.term + "”"
        if (win.mode === "apps") return "No apps match “" + win.term + "”"
        if (win.mode === "actions") return "No actions match “" + win.term + "”"
        if (win.mode === "controls") return "No controls match “" + win.term + "”"
        return "No results for “" + win.term + "”"
    }
    // Keyboard route to the prefix chips: Tab from the field
    // cycles results first, then lands here (see onTabNavigate);
    // the chip endpoint handlers wrap back to the field.
    function focusChip(index) {
        var chip = chipRepeater.itemAt(index)
        if (chip) chip.forceActiveFocus()
    }
    function launchSettings() {
        var entry = win.hasApp("glass-settings")
        var ok = entry ? Apps.launch(entry.index) : Apps.launchExec("glass-settings")
        if (ok) ShellState.closeOverlays()
        else win.status = "Settings isn't available"
    }
    function doAction(id) {
        if (id === "lock") ShellState.requestLock()
        else if (id === "launcher") { ShellState.closeOverlays(); ShellState.launcherOpen = true }
        else if (id === "controls") {
            ShellState.closeOverlays(); ShellState.controlCentreOpen = true; System.refresh()
        } else if (id === "accessibility") {
            ShellState.closeOverlays(); ShellState.accessibilityOpen = true
        } else if (id === "settings") win.launchSettings()
        else if (id === "files" || id === "terminal") {
            var entry = win.hasApp(id === "files" ? "glass-files" : "glass-terminal")
            if (entry && Apps.launch(entry.index)) ShellState.closeOverlays()
            else win.status = "That app isn't available"
        } else if (id === "wifi") {
            win.status = System.setWifi(!System.wifiOn) ? "" : "Wi-Fi couldn't change"
            win.rebuild()
        } else if (id === "bluetooth") {
            win.status = System.setBluetooth(!System.bluetoothOn) ? "" : "Bluetooth couldn't change"
            win.rebuild()
        } else if (id === "mute") {
            win.status = System.setMuted(!System.volumeMuted) ? "" : "Sound couldn't change"
            win.rebuild()
        } else if (id === "vol-up" || id === "vol-down") {
            if (System.volume < 0) win.status = "Volume isn't available"
            else win.status = System.setVolume(System.volume + (id === "vol-up" ? 10 : -10))
                              ? "" : "Volume couldn't change"
            win.rebuild()
        } else if (id === "bright-up" || id === "bright-down") {
            if (System.brightness < 0) win.status = "Brightness isn't available"
            else win.status = System.setBrightness(System.brightness + (id === "bright-up" ? 10 : -10))
                              ? "" : "Brightness couldn't change"
            win.rebuild()
        } else if (id === "reload-apps") {
            Apps.reload(); win.appEntries = Apps.entries(); win.rebuild()
            win.status = ""
        }
    }
    function activate(r) {
        if (!r || r.kind === "none") return
        if (r.kind === "history") { field.text = r.label; return }
        if (r.kind === "clipboard") {
            win.status = System.copyText(r.value)
                ? "Copied from clipboard history" : "Copy failed"
            return
        }
        win.recordHistory(field.text)
        if (r.kind === "web") {
            if (Apps.openWebSearch(r.query)) ShellState.closeOverlays()
            else win.status = "Couldn't open the browser"
        } else if (r.kind === "app" || r.kind === "related") {
            if (Apps.launch(r.index)) ShellState.closeOverlays()
            else win.status = "Could not launch " + r.label
        } else if (r.kind === "file") {
            if (Apps.openPath(r.path)) ShellState.closeOverlays()
            else win.status = "Could not open " + r.label
        } else if (r.kind === "calendar"
                   || r.kind === "contact"
                   || r.kind === "dictionary"
                   || r.kind === "mailmessage") {
            var bin = r.kind === "calendar" ? "glass-calendar"
                    : r.kind === "contact" ? "glass-contacts"
                    : r.kind === "dictionary" ? "glass-dictionary"
                    : (r.app || "glass-mail")
            var entry = win.hasApp(bin)
            if ((entry && Apps.launch(entry.index))
                    || Apps.launchExec(bin))
                ShellState.closeOverlays()
            else win.status = "That app isn't available"
        } else if (r.kind === "settings") win.launchSettings()
        else if (r.kind === "action") win.doAction(r.action)
        else if (r.kind === "calc" || r.kind === "emoji")
            win.status = System.copyText(r.value) ? "Copied " + r.value : "Copy failed"
    }

    // No backing plate at rest: capsule + chips float on the
    // wallpaper; only the expanded results get a glass card.
    // Click-away (mac grammar): a click on the panel surface
    // outside its content closes it. Without this a mapped but
    // invisible/stuck panel had no pointer recovery at all --
    // its transparent surface swallowed icon clicks and only
    // Escape (if the surface held keys) could dismiss it
    // (Pratik Dec 20 2026). Content controls sit above (z)
    // and consume their own clicks first.
    MouseArea { anchors.fill: parent; z: -1
                onClicked: ShellState.closeOverlays() }
    GlassPanel { id: panel; objectName: "searchPanel"
        color: "transparent"
        borderColor: "transparent"; shadow: false; material: false
        swipePages: win.open
        opacity: win.open ? 1 : 0
        scale: win.open ? 1 : 0.96
        transformOrigin: Item.Top
        transform: Translate { y: win.open ? 0 : -14
            Behavior on y { enabled: !Theme.reduceMotion
                SpringAnimation { spring: Theme.springPanel
                damping: Theme.springDamping; epsilon: 0.1 } } }
        Behavior on opacity { NumberAnimation {
            duration: win.open ? Theme.panelInMs : Theme.panelOutMs
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !Theme.reduceMotion
            SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.002 } }
        anchors.fill: parent; anchors.margins: 8
        anchors.topMargin: 180 // group floats in the upper third (video)
        // Batch106: the expanded panel popped in/out in one
        // frame (visible: expanded) while the field width
        // and window height sprang -- the video morph
        // (f-0218 capsule+chips -> f-0220 one glass panel)
        // grows as a single piece. Fade with the panel
        // timings and stay visible through the fade; the
        // height itself now springs via resultsCard below,
        // so bg, shadow and hairline ride the same growth.
        // Settled expanded/resting identical to before.
        Rectangle { id: expandedBg; visible: opacity > 0.01
            opacity: win.expanded ? 1 : 0
            Behavior on opacity { NumberAnimation {
                duration: win.expanded ? Theme.panelInMs
                                       : Theme.panelOutMs
                easing.type: Easing.OutQuint } }
            anchors.left: parent.left; anchors.right: parent.right
            anchors.top: parent.top
            height: morphRow.height + resultsCard.height
            radius: 22; color: Theme.glass
            border.color: Theme.hairline; border.width: 1
            GlassBackdrop { anchors.fill: parent
                visible: !Theme.reduceTransparency
                surface: "search"; anchorKind: "top-centre"
                radius: 22 }
            Rectangle { anchors.fill: parent; radius: 22
                visible: !Theme.reduceTransparency
                color: Theme.glass }
            // Video expanded panel: field sits in the panel
            // top, hairline under it, results below (f-0050).
            Rectangle { anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: 16; anchors.rightMargin: 16
                y: morphRow.height; height: 1
                color: Theme.separator }
            GlassEdge { anchors.fill: parent; radius: 22 }
            // Batch92: the expanded panel floated hairline-
            // only on the wallpaper, flat pasted-on in both
            // modes, while the video's expanded Spotlight
            // panel (f-0220) and every other panel-less
            // piece (batch85-91) cast a soft underside
            // shadow. Batch89 shadowed the resting capsule
            // + chips and gated the capsule shadow off when
            // expanded, leaving this panel flat. Same
            // clipped-strip pieceShadow recipe, so the
            // translucent glass interior is never greyed by
            // its own shadow. Child of expandedBg: rides
            // the panel entrance scale/opacity and hides
            // with it at rest for free.
            Loader { z: -1
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.top: parent.bottom
                height: Theme.pieceShadowOffsetY + 4
                sourceComponent: Item {
                    anchors.fill: parent; clip: true
                    Repeater {
                        model: Theme.pieceShadowOpacities
                        Rectangle {
                            required property var modelData
                            required property int index
                            readonly property int _inset:
                                [10, 6, 2][index]
                            x: _inset
                            width: parent.width - _inset * 2
                            height: expandedBg.height
                            y: -expandedBg.height
                               + [6, 4, 2][index]
                            radius: Math.max(0,
                                expandedBg.radius - _inset)
                            color: Theme.pieceShadow
                            opacity: modelData } } } } }
        Column { anchors.fill: parent
            spacing: win.expanded ? 0 : 10
            Item { id: morphRow; width: parent.width; height: 48
                // Metaball bridges: the neck between capsule and
                // chip blob pinches shut as the morph settles.
                Rectangle { id: neck
                    visible: win.morph > 0.05 && win.morph < 0.9
                             && !win.expanded
                    x: field.width - 18
                    width: Math.max(0, 496 - field.width)
                    height: 38 * (1 - win.morph) + 4
                    radius: height / 2
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.glass
                    border.color: Theme.hairline; border.width: 1 }
                Rectangle { id: blob
                    visible: neck.visible
                    x: 330 + 140 * win.morph
                    width: 70 + 110 * win.morph
                    height: 44 - 10 * win.morph
                    radius: height / 2
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.glass
                    border.color: Theme.hairline; border.width: 1 }
            // Tahoe contour glow (MacShell): outline lights up
            // nearest the cursor while hovering the capsule.
            GlassUI.GlassContourGlow { id: capsuleGlow
                anchors.fill: field; cornerR: 24; z: 2
                amount: capsuleHover.hovered && !win.expanded ? 1 : 0
                mouse: capsuleHover.point.position }
            HoverHandler { id: capsuleHover; target: field }
            TextFieldLike { id: field; height: 48; radius: 24
                fill: Theme.glass; bare: win.expanded
                width: win.expanded ? morphRow.width
                       : 292 + 204 * (1 - win.morph)
                Behavior on width { enabled: !Theme.reduceMotion
                        && (win.expanded || win.collapsing)
                    SpringAnimation { spring: Theme.springPanel
                    damping: Theme.springDamping; epsilon: 0.25 } }
                onWidthChanged: { win.trackRects()
                    if (!win.expanded && win.collapsing
                            && Math.abs(width
                                - (292 + 204 * (1 - win.morph))) < 0.5)
                        win.collapsing = false }
                // Video f-0055/f-0212 wording (batch18).
                placeholder: "Spotlight Search"
                fontSize: 18 // capsule type at video scale
                backdropSurface: "search"
                backdropAnchor: "top-centre"
                accessibleName: "Spotlight Search"
                // Look up: searching the word surfaces its
                // Dictionary definition row (Results From gate
                // still applies, as for typed searches).
                onLookUp: word => { field.text = word
                                    field.forceActiveFocus() }
                onTextChanged: { if (field.text !== "") win.primed = true
                                 win.status = ""; win.rebuild() }
                onAccepted: if (list.currentIndex >= 0)
                                win.activate(win.results[list.currentIndex])
                onNavigate: dir => {
                    if (win.results.length === 0) return
                    list.currentIndex = Math.max(0, Math.min(
                        win.results.length - 1, list.currentIndex + dir))
                    list.positionViewAtIndex(list.currentIndex,
                                            ListView.Contain)
                }
                // ~7 rows visible in the capped list: page by that.
                onPageNavigate: dir => {
                    if (win.results.length === 0) return
                    list.currentIndex = Math.max(0, Math.min(
                        win.results.length - 1,
                        list.currentIndex + dir * 7))
                    list.positionViewAtIndex(list.currentIndex,
                                            ListView.Contain)
                }
                onTabNavigate: dir => {
                    // One Tab cycle under Keyboard navigation:
                    // results, then the prefix chips, then back
                    // to the field (the chips' endpoint handlers
                    // reset the selection to the far end, so the
                    // cycle restarts). Typing never leaves the
                    // field until Tab; arrows still move the
                    // selection directly. With no results Tab
                    // goes straight to the chips instead of
                    // doing nothing.
                    var next = list.currentIndex + dir
                    if (win.results.length === 0 || next < 0
                            || next >= win.results.length) {
                        win.focusChip(dir > 0 ? 0
                            : chipRepeater.count - 1)
                        return }
                    list.currentIndex = next
                    list.positionViewAtIndex(list.currentIndex,
                                            ListView.Contain)
                }
                onQuickKey: index => {
                    if (index < win.results.length) {
                        list.currentIndex = index
                        win.activate(win.results[index]) } }
                onEscapePressed: ShellState.closeOverlays() }
            // Prefix grammar chips: tap inserts the prefix
            // (discoverable, no forced dialog). Active chip =
            // current mode. They were mouse/typing-only: now
            // Tab-reachable under Keyboard navigation (the Tab
            // cycle above lands here after the last result),
            // Space/Return/keypad-Enter and Accessible press
            // insert the same prefix through one activate(),
            // and activation hands focus back to the field so
            // typing continues with the term kept. Escape
            // returns to the field; Escape there closes.
            // Dwell control rests here too (same 1.2 s pause,
            // move-restart, leave-cancel, once-per-entry as
            // PillButton/ToggleTile/Dock): the chips were the
            // one Search control a dwell user could not reach.
            // Four circular mode chips (video f-0055):
            // Applications = App Store "A" (MacTahoe store
            // glyph, batch18 -- was grid-squares), Files,
            // Actions = stacked-layers diamond (MacTahoe
            // layers-button-symbolic vendored batch19 -- was
            // copy-stack overlapping squares), Clipboard.
            // Icon-only, no active
            // fill at rest; click expands into that mode.
            Repeater { id: chipRepeater; model: [
                    { icon: "store", prefix: "a: ", mode: "apps",
                      name: "Applications",
                      desc: "Search applications only." },
                    { icon: "folder", prefix: "f: ", mode: "files",
                      name: "Files",
                      desc: "Search files and folders only." },
                    { icon: "layers", prefix: "> ", mode: "actions",
                      name: "Actions",
                      desc: "Run an action or shortcut." },
                    { icon: "paste", prefix: "clip: ", mode: "clipboard",
                      name: "Clipboard",
                      desc: "Search clipboard history." } ]
                Rectangle { id: chip; required property var modelData
                    required property int index
                    readonly property real local: Math.max(0, Math.min(1,
                        (win.morph - chip.index * 0.08) / 0.76))
                    readonly property bool active:
                        win.mode === chip.modelData.mode
                    width: 44; height: 44; radius: 22
                    x: (340 + chip.index * 12) * (1 - chip.local)
                       + (298 + chip.index * 50) * chip.local
                    anchors.verticalCenter: parent.verticalCenter
                    scale: (0.55 + 0.45 * chip.local)
                           * (chipArea.pressed ? Theme.pressScale : 1)
                    opacity: win.expanded ? 0
                             : Math.max(0, Math.min(1,
                                   (win.morph - 0.12) / 0.25))
                    visible: opacity > 0.01
                    color: chipHover.hovered ? Theme.cardHover
                                             : Theme.glass
                    border.color: chip.activeFocus ? Theme.focusRing
                                                   : Theme.hairline
                    border.width: chip.activeFocus ? 1 : 1
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.fadeMs } }
                    Behavior on color { ColorAnimation {
                        duration: Theme.fadeMs } }
                    // Batch89: the four mode chips float on
                    // the wallpaper beside the capsule (video
                    // f-0055) but cast no shadow -- hairline
                    // only, flat pasted-on both modes, while
                    // the video chips cast a soft underside
                    // shadow. Same clipped-strip pieceShadow
                    // recipe as the capsule (TextFieldLike);
                    // child of the chip, so it follows the
                    // morph scale/opacity and vanishes when
                    // expanded (chip opacity 0). Launcher
                    // category chips sit inside their glass
                    // panel -- flush by design, untouched.
                    Loader { z: -1
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: parent.bottom
                        height: Theme.pieceShadowOffsetY + 4
                        sourceComponent: Item {
                            anchors.fill: parent; clip: true
                            Repeater {
                                model: Theme.pieceShadowOpacities
                                Rectangle {
                                    required property var modelData
                                    required property int index
                                    readonly property int _inset:
                                        [8, 5, 2][index]
                                    x: _inset
                                    width: parent.width - _inset * 2
                                    height: chip.height
                                    y: -chip.height + [6, 4, 2][index]
                                    radius: Math.max(0,
                                        chip.radius - _inset)
                                    color: Theme.pieceShadow
                                    opacity: modelData } } } }
                    function activate() {
                        field.text = chip.modelData.prefix
                            + (win.mode === "" ? win.term : "")
                        field.forceActiveFocus() }
                    property real dwellProgress: 0
                    property bool dwellDone: false
                    property real dwellX: 0
                    property real dwellY: 0
                    NumberAnimation { id: chipDwellAnim
                        target: chip; property: "dwellProgress"
                        from: 0; to: 1; duration: Theme.dwellMs
                        onFinished: { chip.dwellDone = true
                            if (Theme.dwellControl && win.open)
                                chip.activate() } }
                    function dwellStart(x, y) {
                        chip.dwellX = x; chip.dwellY = y
                        if (Theme.dwellControl && !chip.dwellDone)
                            chipDwellAnim.restart()
                    }
                    function dwellCancel() {
                        chipDwellAnim.stop()
                        chip.dwellProgress = 0
                        chip.dwellDone = false
                    }
                    Connections { target: win
                        function onVisibleChanged() {
                            if (!win.visible) chip.dwellCancel()
                        } }
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: chip.modelData.name
                    Accessible.description: chip.modelData.desc
                    Accessible.checked: chip.active
                    Accessible.onPressAction: chip.activate()
                    activeFocusOnTab: Theme.keyboardNavigation
                    Keys.onSpacePressed: chip.activate()
                    Keys.onReturnPressed: chip.activate()
                    Keys.onEnterPressed: chip.activate()
                    Keys.onEscapePressed: event => {
                        field.forceActiveFocus()
                        event.accepted = true }
                    Keys.onTabPressed: event => {
                        if (chip.index >= chipRepeater.count - 1) {
                            field.forceActiveFocus()
                            event.accepted = true
                        } else event.accepted = false }
                    Keys.onBacktabPressed: event => {
                        if (chip.index <= 0) {
                            field.forceActiveFocus()
                            event.accepted = true
                        } else event.accepted = false }
                    GlassBackdrop { anchors.fill: parent
                        visible: !Theme.reduceTransparency
                        surface: "search"; anchorKind: "top-centre"
                        radius: 22 }
                    Rectangle { anchors.fill: parent; radius: 22
                        visible: !Theme.reduceTransparency
                        color: chip.color }
                    GlassUI.GlassIcon { anchors.centerIn: parent
                        name: chip.modelData.icon; weight: "bold"
                        width: 20; height: 20; color: Theme.text
                        // Glyphs appear only after separation.
                        opacity: Math.max(0, Math.min(1,
                            (chip.local - 0.55) / 0.45)) }
                    Rectangle { height: 2; radius: 1
                        color: Theme.accent
                        anchors.left: parent.left
                        anchors.leftMargin: 14
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 7
                        width: (parent.width - 28)
                               * chip.dwellProgress
                        visible: chip.dwellProgress > 0
                                 && !chip.dwellDone }
                    HoverHandler { id: chipHover }
                    MouseArea { id: chipArea; anchors.fill: parent
                        hoverEnabled: true
                        onEntered: chip.dwellStart(mouseX, mouseY)
                        onExited: chip.dwellCancel()
                        onPositionChanged: mouse => {
                            if (Math.abs(mouse.x - chip.dwellX) > 8
                                    || Math.abs(mouse.y - chip.dwellY) > 8)
                                chip.dwellStart(mouse.x, mouse.y) }
                        onClicked: chip.activate() } } }
            }
            Rectangle { id: resultsCard; width: parent.width
                   // Batch106: height was instant, so results
                   // slammed to full height under a springing
                   // window/field. Same panel spring as the
                   // window height: typing retargets mid-
                   // flight with velocity kept, collapse
                   // springs shut. Clip so rows never spill
                   // past the shrinking card; enabled gate so
                   // no click/dwell lands during collapse.
                   visible: height > 1
                   enabled: win.expanded
                   clip: true
                   height: win.expanded
                       ? Math.min(356, Math.max(62,
                             win.results.length * 46 + 16
                             + win.sectionCount * 24)) : 0
                   Behavior on height { enabled: !Theme.reduceMotion
                       SpringAnimation { spring: Theme.springPanel
                       damping: Theme.springDamping; epsilon: 0.25 } }
                   onHeightChanged: win.trackRects()
                   radius: 20; color: "transparent"
                   border.color: "transparent"; border.width: 0
                Item { anchors.fill: parent; anchors.margins: 8
                // Sliding selection pill behind the rows (own item:
                // ListView highlight component proved unreliable here).
                Rectangle { width: parent.width; height: 44; radius: Theme.radiusCard
                    // Pale row wash (video f-0220, batch18):
                    // Theme.selection is accent at 0.28 and read
                    // saturated teal; neutral cardHover-strength
                    // wash keeps the row readable on Clear glass.
                    color: Theme.cardHover
                    y: (list.currentItem
                        ? list.currentItem.y
                          + (list.currentItem.headerH || 0) : 0)
                       - list.contentY
                    opacity: list.currentIndex >= 0 ? 1 : 0
                    Behavior on y { enabled: !list.moving
                                    && !win.rebuilding
                                    && !Theme.reduceMotion
                        SpringAnimation {
                        spring: Theme.springSnap
                        damping: Theme.springDamping; epsilon: 0.1 } }
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.reduceMotion ? 0 : 120 } } }
                ListView { id: list; anchors.fill: parent; clip: true
                    boundsBehavior: Flickable.StopAtBounds
                    spacing: 2; model: win.results
                    delegate: Rectangle { id: row; required property var modelData
                        required property int index
                        // Expanded section header (video 03:39):
                        // first row of each kind run carries the
                        // header (ListView section delegates do
                        // not instantiate for JS-array models).
                        readonly property int headerH:
                            row.modelData.kind !== "none"
                            && (row.index === 0
                                || win.results[row.index - 1].kind
                                   !== row.modelData.kind) ? 24 : 0
                        width: list.width
                        height: 44 + row.headerH
                        radius: Theme.radiusCard
                        Text { visible: row.headerH > 0
                            anchors.left: parent.left
                            anchors.leftMargin: 12; y: 7
                            text: win.kindLabel(row.modelData.kind)
                            color: win.searchMuted
                            style: win.searchTextStyle
                            styleColor: win.searchHalo
                            font.family: Theme.font
                            font.pixelSize: Theme.subhead
                            font.bold: true
                            Accessible.role: Accessible.StaticText
                            Accessible.name: text }
                        color: "transparent"
                        // Screen-reader route to a result: keyboard
                        // focus stays in the field (arrows + Enter),
                        // so rows take no Tab stop, but a reader
                        // user can hear label/kind/detail and press
                        // runs the same activate() as click/Enter.
                        // "Selected" mirrors the accent pill.
                        Accessible.role: Accessible.ListItem
                        Accessible.name: row.modelData.label
                        Accessible.description:
                            [win.kindLabel(row.modelData.kind),
                             row.modelData.detail || "",
                             row.index === list.currentIndex
                                 ? "Selected" : ""]
                                .filter(function(s) { return s !== "" })
                                .join(". ")
                        Accessible.onPressAction: {
                            list.currentIndex = row.index
                            win.activate(row.modelData) }
                        // Dwell control (Theme, live): the chips
                        // dwell, the results did not -- resting on
                        // a row now activates it after the same
                        // 1.2 s pause, through the same activate()
                        // as click/Enter/Accessible press. Moving
                        // >8px restarts, leaving cancels, once per
                        // entry; win.open guard so a pause that
                        // outlives Search cannot fire into it.
                        property real dwellProgress: 0
                        property bool dwellDone: false
                        property real dwellX: 0
                        property real dwellY: 0
                        NumberAnimation { id: rowDwellAnim
                            target: row; property: "dwellProgress"
                            from: 0; to: 1; duration: Theme.dwellMs
                            onFinished: { row.dwellDone = true
                                if (Theme.dwellControl && win.open) {
                                    list.currentIndex = row.index
                                    win.activate(row.modelData)
                                } } }
                        function dwellStart(x, y) {
                            row.dwellX = x; row.dwellY = y
                            if (Theme.dwellControl && !row.dwellDone)
                                rowDwellAnim.restart()
                        }
                        function dwellCancel() {
                            rowDwellAnim.stop()
                            row.dwellProgress = 0
                            row.dwellDone = false
                        }
                        property real entered: win.primed ? 1 : 0
                        opacity: entered
                        transform: Translate {
                            y: (1 - row.entered) * 8 }
                        SequentialAnimation {
                            PauseAnimation {
                                duration: Theme.reduceMotion ? 0
                                    : Math.min(row.index, 8) * Theme.cascadeStepMs }
                            NumberAnimation { target: row
                                property: "entered"; from: 0; to: 1
                                duration: Theme.cascadeRowMs
                                easing.type: Easing.OutQuint }
                            running: !win.primed }
                        Rectangle { id: tile; width: 32; height: 32; radius: Theme.radiusTile
                            color: "transparent"
                            anchors.left: parent.left; anchors.leftMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.verticalCenterOffset: row.headerH / 2
                            Image { id: iconImg; anchors.centerIn: parent
                                width: 26; height: 26
                                source: row.modelData.icon
                                        ? "file://" + row.modelData.icon : ""
                                sourceSize.width: 60; sourceSize.height: 60
                                asynchronous: true
                                visible: status === Image.Ready }
                            GlassUI.GlassIcon { anchors.centerIn: parent
                                width: 18; height: 18
                                name: row.modelData.kind === "settings"
                                      ? "gear"
                                      : row.modelData.kind === "calc"
                                        ? "calculator"
                                        : row.modelData.kind === "file"
                                          ? "file"
                                          : row.modelData.kind === "action"
                                            ? "star"
                                            : row.modelData.kind === "app"
                                              ? "app-window" : "search"
                                color: win.searchMuted
                                haloColor: win.searchHalo
                                // Visible until the real icon is
                                // Ready, not only on Error: while
                                // Loading (or Null for a missing
                                // path) the tile was blank -- the
                                // dark typing row icon-missing P2.
                                visible: iconImg.status
                                         !== Image.Ready } }
                        Column { anchors.left: tile.right
                            anchors.leftMargin: 11
                            anchors.right: tagRow.left
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.verticalCenterOffset: row.headerH / 2
                            spacing: 1
                            Text { text: row.modelData.label; elide: Text.ElideRight
                                width: parent.width
                                color: Theme.text
                                font.family: Theme.font; font.pixelSize: 14 }
                            Text { text: row.modelData.detail
                                elide: Text.ElideRight; width: parent.width
                                visible: text !== ""
                                color: win.searchMuted
                                style: win.searchTextStyle
                                styleColor: win.searchHalo
                                font.family: Theme.font; font.pixelSize: Theme.callout
                                font.weight: win.searchMutedWeight } }
                        Row { id: tagRow; anchors.right: parent.right
                            anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            anchors.verticalCenterOffset: row.headerH / 2
                            spacing: 8
                            Text { anchors.verticalCenter: parent.verticalCenter
                                text: row.modelData.kind === "app" ? ""
                                      : win.kindLabel(row.modelData.kind)
                                color: win.searchMuted
                                style: win.searchTextStyle
                                styleColor: win.searchHalo
                                font.family: Theme.font
                                font.pixelSize: Theme.subhead
                                font.weight: win.searchMutedWeight }
                            // Quick-key pill (video 03:39): Cmd+1..9
                            // activates the row (field quickKey).
                            Rectangle { visible: row.index < 9
                                anchors.verticalCenter: parent.verticalCenter
                                width: quickText.implicitWidth + 12
                                height: 20; radius: 10
                                // Pale pill (f-0220): barely-there
                                // frost, not a solid card chip.
                                color: Qt.rgba(Theme.card.r,
                                               Theme.card.g,
                                               Theme.card.b,
                                               Theme.card.a * 0.45)
                                border.color: Theme.hairline
                                border.width: 1
                                Text { id: quickText
                                    anchors.centerIn: parent
                                    text: "\u2318" + (row.index + 1)
                                    color: win.searchMuted
                                    style: win.searchTextStyle
                                    styleColor: win.searchHalo
                                    font.family: Theme.font
                                    font.pixelSize: Theme.subhead
                                    font.weight: win.searchMutedWeight } } }
                        // Dwell pause filling along the row foot
                        // (white on the accent selection pill, like
                        // the active chip).
                        Rectangle { height: 2; radius: 1
                            color: Theme.accent
                            anchors.left: parent.left
                            anchors.leftMargin: 12
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 3
                            width: (parent.width - 24)
                                   * row.dwellProgress
                            visible: row.dwellProgress > 0
                                     && !row.dwellDone }
                        MouseArea { anchors.fill: parent; hoverEnabled: true
                            // Arm coords only: a row scrolling under
                            // a stationary cursor fires onEntered
                            // with no pointer motion, and must not
                            // dwell-activate while keyboarding.
                            // Real motion (below) starts the pause.
                            onEntered: { row.dwellX = mouseX
                                         row.dwellY = mouseY }
                            onExited: row.dwellCancel()
                            // Select on real pointer motion only:
                            // keyboard-scrolling the list under a
                            // stationary cursor fired onEntered and
                            // yanked the selection back to the mouse.
                            // Dwell likewise restarts only on real
                            // motion >8px, never on list scroll.
                            property real lastX: -1
                            property real lastY: -1
                            onPositionChanged: mouse => {
                                var p = mapToItem(list, mouse.x, mouse.y)
                                if (Math.abs(p.x - lastX) > 2
                                        || Math.abs(p.y - lastY) > 2)
                                    list.currentIndex = row.index
                                var realMotion =
                                    Math.abs(p.x - lastX) > 2
                                    || Math.abs(p.y - lastY) > 2
                                lastX = p.x; lastY = p.y
                                if (realMotion
                                        && (row.dwellProgress === 0
                                            || Math.abs(mouse.x
                                                        - row.dwellX) > 8
                                            || Math.abs(mouse.y
                                                        - row.dwellY) > 8))
                                    row.dwellStart(mouse.x, mouse.y) }
                            onClicked: win.activate(row.modelData) }
                    }
                }
                GlassScrollBar { target: list
                    anchors.right: parent.right
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom }
                Text { anchors.centerIn: parent
                       visible: win.results.length === 0
                       width: parent.width - 48; elide: Text.ElideRight
                       horizontalAlignment: Text.AlignHCenter
                       text: win.emptyText(); color: win.searchMuted
                       style: win.searchTextStyle
                       styleColor: win.searchHalo
                       font.family: Theme.font; font.pixelSize: Theme.fontSize
                       font.weight: win.searchMutedWeight
                       Accessible.role: Accessible.StaticText
                       Accessible.name: win.emptyText() }
            }
                }
            // Status is feedback (Copied / couldn't launch), not
            // decoration: full text colour, not muted.
            Text { text: win.status
                   height: win.status !== "" ? 14 : 0
                   visible: win.status !== ""
                   color: Theme.text; elide: Text.ElideRight
                   width: parent.width
                   font.family: Theme.font; font.pixelSize: Theme.callout
                   Accessible.role: Accessible.StaticText
                   Accessible.name: win.status }
        }
    }
    Connections { target: System
        function onSetterFailed(kind) {
            if (!win.open) return
            win.status = kind === "wifi" ? "Wi-Fi couldn't change"
                : kind === "bluetooth" ? "Bluetooth couldn't change"
                : kind === "brightness" ? "Brightness couldn't change"
                : "Sound couldn't change" } }
    Component.onCompleted: win.refreshPrefs()
    onVisibleChanged: if (visible) {
        // Take keyboard focus on open: layer-shell OnDemand
        // alone grants focus only on interaction WITH this
        // surface, and the opening click landed on the menu
        // bar -- without this, typing/Escape went to the app
        // behind until the panel itself was clicked.
        win.requestActivate()
        win.morph = 0; morphAnim.restart()
        win.primed = false; primeTimer.restart()
        win.appEntries = win.qaEntries() || Apps.entries()
        win.status = ""
        field.clear()
        // Pending handoff text (emoji/look-up) applies after
        // the clear, or onVisibleChanged wiped it (was set in
        // onOpenChanged, which fires first).
        if (ShellState.pendingSearchText.length > 0) {
            field.text = ShellState.pendingSearchText
            ShellState.pendingSearchText = "" }
        win.rebuild()
        // Batch107: the clear above is a reopen, not a
        // collapse -- the liquid morph owns width on open.
        win.collapsing = false
        field.forceActiveFocus()
    }
}
