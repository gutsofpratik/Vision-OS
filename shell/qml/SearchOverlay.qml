// NO pragma ComponentBehavior: Bound here (hover segfault class,
// GlassSegmented Dec 20; Search click crashed whole shell in VMware).
import QtQuick
import QtQuick.Window
import GlassShell
import GlassUI as GlassUI
// Spotlight (video f-0049..f-0056, f-0207/f-0208/f-0220):
// first open = onboarding Continue card teaching the four
// locations, then resting capsule + 4 circular chips
// (Applications/Files/Actions/Clipboard). Chip click or
// Cmd/Ctrl+1..4 at rest enters that location (header glyph
// + name swap, panel grows down); the same keys while a
// term is typed activate the result row carrying that pill
// (documented resolution of the video's two grammars).
// "/" filters the locations, Up recalls recent searches.
// Typed prefix grammar still works for keyboard users:
//   > actions   a: apps   f: files   c: controls & settings   = calculate
// but mode entry never shows literal prefix text.
// No prefix mixes all of them. Hinglish synonyms map to real targets
// (awaz -> Sound settings, tasveer -> Photos, hisaab -> Calculator...).
// Calculator is a small recursive-descent parser, never eval().
// Settings rows launch the Settings app; pane deep-linking is not wired in
// glass-settings yet and the row detail says so instead of faking it.
Window {
    id: win
    objectName: "search"; property bool open: ShellState.searchOpen
    // Persistent surface (Dec 23 panel fix): configured by
    // main.cpp at startup like Dock/MenuBar, maps on open.
    // Loader-created panel windows never presented in VM
    // (gen648/659: state toggled, highlight persisted,
    // no surface) -- no Loader, no entered gate.
    // closing keeps the surface mapped through the reverse
    // fade/scale (closeTimer hides it); visible:open alone
    // cut dismissal in one frame wherever the binding held.
    // Gen745 paint-arch: Main.qml incubates panels after
    // the first core frame and flips surfaceReady only
    // after SurfaceHost.configure() -- visible:open must
    // never map an unconfigured layer surface.
    property bool surfaceReady: false
    visible: (open || closing) && surfaceReady
    color: "transparent"
    // batch897 F3: clamp to narrow displays.
    flags: Qt.FramelessWindowHint
    width: Math.min(512, Screen.width - 16)
    // Resting state (video f-0055): floating capsule + 4 circular
    // chips, group ~500 wide top-centre, no panel, no results.
    // Typing / a mode grows the frosted panel downward from the
    // field (video f-0220: field top, hairline, results below).
    // The large panel in f-0050 is the first-run Continue sheet,
    // not the resting state -- no panel/chips invented at rest.
    readonly property bool expanded: win.introOpen
        || win.results.length > 0
        || win.mode !== "" || field.text.trim() !== ""
    // First-run onboarding card (video f-0050): shown until
    // Continue (or typing / a location key) marks it seen in
    // ShellPrefs; Esc leaves it unseen for next open.
    property bool introOpen: false
    // Location entered via chip / Cmd+1..4 / "/" filter, as
    // opposed to a typed prefix: field text is the bare term.
    property string explicitMode: ""
    property int historyIndex: -1
    property string historyDraft: ""
    property bool applyingHistory: false
    property string appCategory: ""
    property int gridIndex: 0
    readonly property var locations: [
        { mode: "apps", name: "Applications", icon: "store",
          keys: "\u23181", desc: "Search applications only." },
        { mode: "files", name: "Files", icon: "folder",
          keys: "\u23182", desc: "Search files and folders only." },
        { mode: "actions", name: "Actions", icon: "layers",
          keys: "\u23183", desc: "Run an action or shortcut." },
        { mode: "clipboard", name: "Clipboard", icon: "paste",
          keys: "\u23184", desc: "Search clipboard history." } ]
    function modeName(m) {
        for (var i = 0; i < win.locations.length; ++i)
            if (win.locations[i].mode === m)
                return win.locations[i].name
        return m === "filter" ? "Filter"
             : m === "controls" ? "Controls"
             : m === "calc" ? "Calculator" : "Spotlight Search"
    }
    function modeGlyph(m) {
        for (var i = 0; i < win.locations.length; ++i)
            if (win.locations[i].mode === m)
                return win.locations[i].icon
        return m === "filter" ? "filter" : "search"
    }
    readonly property bool appsGrid: win.mode === "apps"
        && win.term === "" && !win.introOpen && win.showApps
    // Animation gates on the user's Reduce Motion only:
    // Theme.reduceMotion also flips on VMware/software GL,
    // which made Spotlight pop with zero animation there
    // (Pratik Dec 23). Transform/opacity/height springs on
    // this one surface are cheap even in software.
    // Gen747: software/VM joins motionOff. Search was the
    // one panel still springing/morphing on software GL
    // (380 ms morph + field-width spring repainting the
    // alpha surface every frame on llvmpipe/TCG while the
    // first frame + typing queued behind it -- Spotlight
    // black, typed text invisible). Every other panel is
    // already instant on software; hardware keeps morph.
    readonly property bool motionOff: Theme.reduceMotionUser
        || Theme.softwareGlass
    // Clear veil, counted ONCE (Pratik VMware photo Dec 23:
    // capsule+chips opaque navy over blue sky). Root cause:
    // vmwgfx -> softwareGlass -> Canvas backdrop off, and
    // the dark veil was painted twice (base + overlay,
    // alpha 0.16 x2 = 0.29) with a heavy piece shadow.
    // Fallback without the effect is still light clear:
    // wallpaper colour carries the surface in both modes;
    // milky/charcoal only via Tinted (tintT), solid a11y
    // states keep Theme.glass.
    readonly property color searchVeil: Theme._solid
        ? Theme.glass
        : Theme.light
          ? Qt.rgba(1, 1, 1, 0.10 + 0.68 * Theme.tintT)
          : Qt.rgba(0.07, 0.08, 0.10, 0.16 + 0.56 * Theme.tintT)
    // Reverse close: surface stays mapped while the panel
    // fades/scales out, then hides itself (Main no longer
    // hides Search imperatively).
    property bool closing: false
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
                              } }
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
                (win.introOpen ? 592
                : win.appsGrid ? 592
                : win.expanded
                ? 248 + Math.min(340, Math.max(46,
                    win.results.length * 46 - 2
                    + win.sectionCount * 24))
                : 244) + win.statusH)
    // Liquid split morph 0..1 (video 08:33, ~0.4 s): one long
    // capsule necks, pinches off a gooey blob, chips separate.
    property real morph: 0
    NumberAnimation { id: morphAnim; target: win; property: "morph"
        from: 0; to: 1; duration: win.motionOff ? 0 : 380
        easing.type: Easing.OutQuint }
    // Spring, not timed: typing retargets mid-flight and the glass
    // keeps its velocity instead of restarting an easing curve.
    Behavior on height { enabled: !win.motionOff && !Theme.softwareGlass
        SpringAnimation { spring: Theme.springPanel
        damping: Theme.springDamping; epsilon: 0.25 } }
    property bool primed: true
    // Reverse close (video dismissal is a quick fade/scale,
    // not a hard cut): stay mapped 190ms while the panel
    // animates out, then hide. Reopen mid-close re-preps
    // (visible never flipped, so onVisibleChanged won't).
    Timer { id: closeTimer; interval: 190
            onTriggered: { win.closing = false; win.hide() } }
    onOpenChanged: {
        if (win.open) {
            if (win.closing) { win.closing = false
                               closeTimer.stop()
                               win.prepareOpen() }
        } else if (win.visible) {
            win.closing = true
            if (win.motionOff) { win.closing = false; win.hide() }
            else closeTimer.restart() } }
    property bool rebuilding: false
    Timer { id: primeTimer; interval: 400
            onTriggered: win.primed = true }
    // Entries load on open (onVisibleChanged); Apps.entries()
    // is C++-cached. No idle prewarm (panel rebuild Dec 22).
    property var appEntries: []
    property var results: []
    property int sectionCount: 0
    property string mode: ""
    // Mode/filter switch crossfade (results pane only; the
    // capsule/header stay put like the video morph).
    onModeChanged: if (win.open && !win.motionOff)
                       modeFade.restart()
    NumberAnimation { id: modeFade; target: resultsCard
        property: "opacity"; from: 0.35; to: 1; duration: 170
        easing.type: Easing.OutQuint }
    property string term: ""
    property string status: ""
    readonly property int statusH: win.status !== "" ? 18 : 0
    property string termRaw: ""
    property string _lastRebuildQuery: "\u0000"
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
            ["Calendar","apps/scalable/calendar.svg"],
            ["Camera","apps/scalable/accessories-camera.svg"],
            ["Clock","apps/scalable/accessories-clock.svg"],
            ["Disks","apps/scalable/partitions.svg"],
            ["Files","apps/scalable/file-manager.svg"],
            ["Activity Monitor","apps/scalable/utilities-system-monitor.svg"],
            ["Music","apps/scalable/multimedia-audio-player.svg"],
            ["Notes","apps/scalable/accessories-notes.svg"],
            ["Photos","apps/scalable/photo.svg"],
            ["Reminders","apps/scalable/planner.svg"],
            ["Screenshot","apps/scalable/accessories-screenshot.svg"],
            ["Settings","apps/scalable/preferences-system.svg"],
            ["Store","apps/scalable/softwarecenter.svg"],
            ["Terminal","apps/scalable/utilities-terminal.svg"],
            ["Text Editor","apps/scalable/text-editor.svg"],
            ["Translate","apps/scalable/gtranslator.svg"],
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
            win._historyCache = Array.isArray(arr) ? arr.filter(function(h) { return typeof h === "string" }) : []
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
    // batch897 F8: one-letter queries match word prefixes only,
    // not any substring inside keys/labels (no "a" flood).
    function keyMatch(hay, t) {
        if (t === "") return true
        if (t.length >= 2) return hay.indexOf(t) >= 0
        var words = hay.split(/[^a-z0-9]+/)
        for (var i = 0; i < words.length; ++i)
            if (words[i].indexOf(t) === 0) return true
        return false
    }
    function settingsResults(t, limit) {
        if (!win.showSettings) return []
        var out = [], alias = win.aliases[t]
        for (var i = 0; i < win.settingsPanes.length && out.length < limit; ++i) {
            var s = win.settingsPanes[i]
            if (t === "" || win.keyMatch(win.settingsPanesLower[i], t)
                    || win.keyMatch(s.keys, t)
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
            if (t === "" || win.keyMatch(a.labelLower, t) || win.keyMatch(a.keys, t))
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
                m = /^[0-9]*\.?[0-9]+(?:[eE][+-]?[0-9]+)?/.exec(s.substring(i))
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
                // batch897 F7: macOS trig is degrees.
                var deg = Math.PI / 180
                var fns = { sqrt: Math.sqrt, abs: Math.abs, round: Math.round,
                            floor: Math.floor, ceil: Math.ceil,
                            sin: function(x) { return Math.sin(x * deg) },
                            cos: function(x) { return Math.cos(x * deg) },
                            tan: function(x) { return Math.tan(x * deg) },
                            log: Math.log10,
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
    function groupNumber(str) {
        var neg = str.charAt(0) === "-"
        var body = neg ? str.substring(1) : str
        var dot = body.indexOf(".")
        var intPart = dot >= 0 ? body.substring(0, dot) : body
        var rest = dot >= 0 ? body.substring(dot) : ""
        if (/^[0-9]+$/.test(intPart))
            intPart = intPart.replace(/\B(?=(\d{3})+(?!\d))/g, ",")
        return (neg ? "-" : "") + intPart + rest
    }
    function formatNumber(v) {
        if (Math.abs(v - Math.round(v)) < 1e-10)
            return win.groupNumber(String(Math.round(v)))
        return win.groupNumber(String(parseFloat(v.toPrecision(12))))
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
                    || win.keyMatch(all[i][1], t))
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
        // batch897 F6: preserve selection only when the query is
        // unchanged (toggle action / async scan / prefs rebuild);
        // typing a new query still selects the top hit.
        var prev = list.currentIndex >= 0
            && list.currentIndex < win.results.length
            ? win.results[list.currentIndex] : null
        var prevKey = prev && field.text === win._lastRebuildQuery
            ? [prev.kind, prev.label, prev.action || "",
               prev.path || "", prev.index === undefined ? "" : prev.index,
               prev.value || ""].join("|") : ""
        win._lastRebuildQuery = field.text
        win.termRaw = q
        win.mode = ""; win.term = t
        var out = []
        if (win.introOpen) {
            // Onboarding card replaces results until Continue.
            win.sectionCount = 0; win.results = []
            list.currentIndex = -1; return
        }
        if (q.indexOf("/") === 0) {
            // "/" filter (video f-0050): locations, narrowed
            // by the text after the slash; Enter/click enters.
            win.mode = "filter"
            win.term = q.substring(1).trim().toLowerCase()
            win.termRaw = q.substring(1).trim()
            for (var li = 0; li < win.locations.length; ++li) {
                var loc = win.locations[li]
                if (win.term === ""
                        || loc.name.toLowerCase().indexOf(win.term) >= 0)
                    out.push({ kind: "location", label: loc.name,
                               detail: loc.desc, icon: "",
                               glyph: loc.icon, mode: loc.mode,
                               keys: loc.keys })
            }
        } else if (win.explicitMode !== "") {
            // Location from chip / Cmd+1..4 / filter: the field
            // holds the bare term, header carries glyph+name.
            win.mode = win.explicitMode; win.term = t
            if (win.mode === "apps")
                out = t === "" ? [] : win.appResults(t, 12)
            else if (win.mode === "files")
                out = t === "" ? win.downloadRows()
                               : win.fileResults(t, 12)
            else if (win.mode === "actions")
                out = win.actionResults(t, 12, false)
            else if (win.mode === "clipboard")
                out = win.clipboardResults(t, 12)
        } else if (q.indexOf(">") === 0) {
            win.mode = "actions"; win.term = q.substring(1).trim().toLowerCase()
            win.termRaw = q.substring(1).trim()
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
            win.termRaw = q.substring(2).trim()
            if (prefix === "a") { win.mode = "apps"; out = win.term === "" ? [] : win.appResults(win.term, 12) }
            else if (prefix === "f") { win.mode = "files"; out = win.term === "" ? win.downloadRows() : win.fileResults(win.term, 12) }
            else {
                win.mode = "controls"
                out = win.appendAll(win.settingsResults(win.term, 9),
                                    win.actionResults(win.term, 7, true))
            }
        } else if (q.indexOf("clip:") === 0) {
            win.mode = "clipboard"
            win.term = q.substring(5).trim().toLowerCase()
            win.termRaw = q.substring(5).trim()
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
            // Grouped in location order first (Applications,
            // Files, Actions, Clipboard), then the rest.
            // Push into one array: the concat chain copied the
            // growing result list ~12 times per keystroke.
            win.appendAll(out, win.appResults(t, 6))
            if (t.length >= 2)
                win.appendAll(out, win.fileResults(t, 4))
            win.appendAll(out, win.actionResults(t, 3, false))
            if (t.length >= 2)
                win.appendAll(out, win.clipboardResults(t, 3))
            win.appendAll(out, win.settingsResults(t, 3))
            win.appendAll(out, win.emojiResults(t, 3))
            if (t.length >= 2) {
                win.appendAll(out, win.calendarResults(t, 3))
                win.appendAll(out, win.contactResults(t, 3))
                win.appendAll(out, win.dictionaryResults(t, 2))
                win.appendAll(out, win.mailMessageResults(t, 3))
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
        var sel = out.length > 0 && field.text.trim() !== "" ? 0 : -1
        if (prevKey !== "")
            for (var pi = 0; pi < out.length; ++pi) {
                var o = out[pi]
                if ([o.kind, o.label, o.action || "", o.path || "",
                     o.index === undefined ? "" : o.index,
                     o.value || ""].join("|") === prevKey
                    // Toggle labels flip (Wi-Fi On/Off): same action
                    // still counts as the same row.
                    || (prev.action && o.action === prev.action
                        && o.kind === prev.kind)) { sel = pi; break }
            }
        list.currentIndex = sel
        if (sel >= 0) list.positionViewAtIndex(sel, ListView.Contain)
        win.rebuilding = false
    }
    function kindLabel(kind) {
        return kind === "app" ? "Applications"
             : kind === "file" ? "Files"
             : kind === "location" ? "Filter"
             : kind === "settings" ? "Settings"
             : kind === "action" ? "Actions"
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
        if (win.mode === "filter")
            return "No locations match “" + win.term + "”"
        if (win.mode === "files") return win.term === "" ? "No downloads yet — type a filename to search your folders"
                                                         : "No files match “" + win.term + "”"
        if (win.mode === "apps") return "No apps match “" + win.term + "”"
        if (win.mode === "actions") return "No actions match “" + win.term + "”"
        if (win.mode === "controls") return "No controls match “" + win.term + "”"
        return "No results for “" + win.term + "”"
    }
    // Files location at rest: recent Downloads (real files,
    // newest first) instead of a blank panel; typing searches
    // folders as before. Honest empty text when none.
    function downloadRows() {
        if (!win.showFiles) return []
        var items = Apps.downloadsItems(8), out = []
        for (var i = 0; i < items.length; ++i)
            out.push({ kind: "file", label: items[i].name,
                       detail: items[i].isDir
                           ? "Downloads · Folder" : "Downloads",
                       icon: "", path: items[i].path })
        return out
    }
    // Same category buckets as the Launcher chips (video
    // f-0208 category row over the Applications grid).
    readonly property var categoryNames: ["Utilities",
        "Productivity & Finance", "Entertainment", "Creativity",
        "Social", "Other"]
    function bucketOf(a) {
        var cats = (a.categoryList && a.categoryList.length)
            ? a.categoryList.join(";") : (a.categories || "")
        cats = cats.toLowerCase()
        if (/utility|system|settings|accessibility|security/.test(cats))
            return "Utilities"
        if (/office|productivity|finance|texteditor|spreadsheet|presentation|calendar|contact|email/.test(cats))
            return "Productivity & Finance"
        if (/graphics|photography|audio|video|multimedia|music|drawing/.test(cats))
            return "Creativity"
        if (/game|entertainment|player/.test(cats))
            return "Entertainment"
        if (/network|chat|social|instantmessaging|webbrowser/.test(cats))
            return "Social"
        return "Other"
    }
    function gridEntries() {
        var out = win.appEntries.filter(function(a) {
            return win.appCategory === ""
                || win.bucketOf(a) === win.appCategory })
        out.sort(function(a, b) {
            return a.name.localeCompare(b.name) })
        return out
    }
    function dismissIntro() {
        if (!win.introOpen) return
        ShellPrefs.setString("search/intro-seen", "1")
        win.introOpen = false
        // Continue morphs card -> capsule + chips (f-0051/52).
        win.morph = 0; morphAnim.restart()
        win.rebuild(); field.forceActiveFocus()
    }
    // Enter a location, or toggle it off when already there
    // with an empty term (chip / Cmd+1..4 / filter row).
    function setMode(m) {
        win.dismissIntro()
        if (win.mode === m && field.text.trim() === "") {
            win.explicitMode = ""; win.appCategory = ""
            field.text = ""; win.rebuild()
        } else {
            win.explicitMode = m
            if (m === "apps") { win.appCategory = ""
                                win.gridIndex = 0 }
            // Drop filter/prefix text; keep a bare typed term.
            if (win.mode === "filter" || win.mode === "apps"
                    || win.mode === "files" || win.mode === "actions"
                    || win.mode === "clipboard"
                    || win.mode === "controls" || win.mode === "calc")
                field.text = win.mode === "filter" ? "" : win.termRaw
            win.rebuild()
        }
        field.forceActiveFocus()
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
        return ok
    }
    // batch897 F9: history only after a successful activation;
    // calc/emoji/clipboard copies never pollute Recent.
    function recordOnSuccess() {
        win.recordHistory(win.mode === "" ? field.text : win.termRaw)
    }
    function doAction(id) {
        if (id === "lock") ShellState.requestLock()
        else if (id === "launcher") { ShellState.closeOverlays(); ShellState.showPanel("launcher") }
        else if (id === "controls") {
            ShellState.closeOverlays(); ShellState.showPanel("controlcentre"); System.refresh()
        } else if (id === "accessibility") {
            ShellState.closeOverlays(); ShellState.showPanel("accessibility")
        } else if (id === "settings") return win.launchSettings()
        else if (id === "files" || id === "terminal") {
            var entry = win.hasApp(id === "files" ? "glass-files" : "glass-terminal")
            if (entry && Apps.launch(entry.index)) { ShellState.closeOverlays(); return true }
            else { win.status = "That app isn't available"; return false }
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
        return win.status === ""
    }
    function activate(r) {
        if (!r || r.kind === "none") return
        if (r.kind === "location") { win.setMode(r.mode); return }
        if (r.kind === "history") {
            win.recordHistory(r.label) // refresh recency
            field.text = r.label; return }
        if (r.kind === "clipboard") {
            win.status = System.copyText(r.value)
                ? "Copied from clipboard history" : "Copy failed"
            return
        }
        if (r.kind === "web") {
            if (Apps.openWebSearch(r.query)) {
                win.recordOnSuccess(); ShellState.closeOverlays() }
            else win.status = "Couldn't open the browser"
        } else if (r.kind === "app" || r.kind === "related") {
            if (Apps.launch(r.index)) {
                win.recordOnSuccess(); ShellState.closeOverlays() }
            else win.status = "Could not launch " + r.label
        } else if (r.kind === "file") {
            if (Apps.openPath(r.path)) {
                win.recordOnSuccess(); ShellState.closeOverlays() }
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
                    || Apps.launchExec(bin)) {
                win.recordOnSuccess(); ShellState.closeOverlays() }
            else win.status = "That app isn't available"
        } else if (r.kind === "settings") {
            if (win.launchSettings()) win.recordOnSuccess()
        } else if (r.kind === "action") {
            if (win.doAction(r.action)) win.recordOnSuccess()
        } else if (r.kind === "calc" || r.kind === "emoji")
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
                acceptedButtons: Qt.LeftButton
                enabled: win.open
                onClicked: ShellState.closeOverlays() }
    GlassPanel { id: panel; objectName: "searchPanel"
        // batch897 F10: mirror fully in RTL locales.
        LayoutMirroring.enabled:
            Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        enabled: win.open
        color: "transparent"
        borderColor: "transparent"; shadow: false; material: false
        swipePages: win.open
        opacity: win.open ? 1 : 0
        scale: win.open ? 1 : 0.96
        transformOrigin: Item.Top
        transform: Translate { y: win.open ? 0 : -14
            Behavior on y { enabled: !win.motionOff
                SpringAnimation { spring: Theme.springPanel
                damping: Theme.springDamping; epsilon: 0.1 } } }
        Behavior on opacity { NumberAnimation {
            duration: win.motionOff ? 0 : win.open ? 220 : 170
            easing.type: Easing.OutQuint } }
        Behavior on scale { enabled: !win.motionOff
            SpringAnimation { spring: Theme.springPanel
            damping: Theme.springDamping; epsilon: 0.002 } }
        anchors.fill: parent; anchors.margins: 8
        anchors.topMargin: Math.max(8, Math.min(180, Screen.height - win.height - 8)) // upper third, clamped short displays (batch897 F3)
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
                duration: win.motionOff ? 0
                    : win.expanded ? 200 : 150
                easing.type: Easing.OutQuint } }
            anchors.left: parent.left; anchors.right: parent.right
            anchors.top: parent.top
            height: morphRow.height
                + (win.introOpen ? introCard.height
                                 : resultsCard.height)
                + win.statusH
            radius: 22; color: "transparent"
            border.color: Theme.hairline; border.width: 1
            GlassBackdrop { anchors.fill: parent
                visible: !Theme.reduceTransparency
                surface: "search"; anchorKind: "top-centre"
                bezel: 14; rimShift: 13; rimExponent: 1.8
                radius: 22 }
            // batch897 F2: RT hides only the backdrop effect;
            // the solid veil (Theme._solid) must stay.
            Rectangle { anchors.fill: parent; radius: 22
                color: win.searchVeil }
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
                            opacity: modelData * 0.45 } } } } }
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
                    color: win.searchVeil
                    border.color: Theme.hairline; border.width: 1 }
                Rectangle { id: blob
                    visible: neck.visible
                    x: 330 + 140 * win.morph
                    width: 70 + 110 * win.morph
                    height: 44 - 10 * win.morph
                    radius: height / 2
                    anchors.verticalCenter: parent.verticalCenter
                    color: win.searchVeil
                    border.color: Theme.hairline; border.width: 1 }
            // Dec 26: cursor contour glow removed -- a light
            // line chasing the pointer is the fake sweep
            // Pratik flagged; hover changes nothing painted.
            TextFieldLike { id: field; height: 48; radius: 24
                fill: win.searchVeil; bare: win.expanded
                width: win.expanded ? morphRow.width
                       : Math.min(292 + 204 * (1 - win.morph),
                           Math.max(140, morphRow.width - 204 * win.morph))
                Behavior on width { enabled: !win.motionOff
                        && (win.expanded || win.collapsing)
                    SpringAnimation { spring: Theme.springPanel
                    damping: Theme.springDamping; epsilon: 0.25 } }
                onWidthChanged: { 
                    if (!win.expanded && win.collapsing
                            && Math.abs(width
                                - (292 + 204 * (1 - win.morph))) < 0.5)
                        win.collapsing = false }
                // Video f-0055 wording; mode entry swaps the
                // header to mode glyph + name (f-0207).
                placeholder: win.mode === "" || win.introOpen
                    ? "Spotlight Search" : win.modeName(win.mode)
                glyphName: win.introOpen ? "search"
                    : win.modeGlyph(win.mode)
                gridArrows: win.appsGrid
                navigateKeys: true; pageKeys: true; quickKeys: true // batch677 F8
                fontSize: 18 // capsule type at video scale
                backdropSurface: "search"
                backdropAnchor: "top-centre"
                backdropBezel: 10; backdropRimShift: 11
                backdropRimExponent: 1.8
                accessibleName: "Spotlight Search"
                // Look up: searching the word surfaces its
                // Dictionary definition row (Results From gate
                // still applies, as for typed searches).
                onLookUp: word => { field.text = word
                                    field.forceActiveFocus() }
                onTextChanged: { if (field.text !== "") win.primed = true
                                 if (!win.applyingHistory)
                                     win.historyIndex = -1
                                 // Typing past the onboarding
                                 // card counts as seen.
                                 if (win.introOpen
                                         && field.text !== "")
                                     win.dismissIntro()
                                 win.status = ""
                                 rebuildTimer.restart() }
                onAccepted: {
                    win.flushRebuild()
                    if (win.introOpen) { win.dismissIntro(); return }
                    if (win.appsGrid) {
                        var entries = win.gridEntries()
                        if (win.gridIndex >= 0
                                && win.gridIndex < entries.length) {
                            if (Apps.launch(entries[win.gridIndex].index)) {
                                win.recordHistory(entries[win.gridIndex].name)
                                ShellState.closeOverlays() }
                            else win.status = "Could not launch "
                                + entries[win.gridIndex].name }
                        return }
                    if (list.currentIndex >= 0)
                        win.activate(win.results[list.currentIndex]) }
                onArrowPressed: (dx, dy) => {
                    if (!win.appsGrid || dx === 0) return
                    var n = win.gridEntries().length
                    if (n > 0) win.gridIndex = Math.max(0,
                        Math.min(n - 1, win.gridIndex + dx)) }
                onNavigate: dir => {
                    if (win.appsGrid) {
                        var gn = win.gridEntries().length
                        if (gn > 0) win.gridIndex = Math.max(0,
                            Math.min(gn - 1, win.gridIndex + dir * 6))
                        return }
                    // Up at rest recalls recent searches
                    // (video f-0050); Down walks back to the
                    // draft. Browsing continues past the
                    // recalled text until manual typing.
                    if (!win.introOpen && win.mode === ""
                            && (win.historyIndex >= 0
                                || (dir < 0
                                    && field.text.trim() === ""))) {
                        var hist = win.searchHistory()
                        if (hist.length > 0) {
                            if (win.historyIndex < 0)
                                win.historyDraft = field.text
                            var next = win.historyIndex - dir
                            if (next >= hist.length) return
                            win.historyIndex = next
                            win.applyingHistory = true
                            field.text = next < 0
                                ? win.historyDraft : hist[next]
                            win.applyingHistory = false
                            return } }
                    if (win.results.length === 0) return
                    list.currentIndex = Math.max(0, Math.min(
                        win.results.length - 1, list.currentIndex + dir))
                    list.positionViewAtIndex(list.currentIndex,
                                            ListView.Contain)
                }
                // ~7 rows visible in the capped list: page by that.
                onPageNavigate: dir => {
                    if (win.appsGrid) {
                        var gn2 = win.gridEntries().length
                        if (gn2 > 0) {
                            win.gridIndex = Math.max(0, Math.min(
                                gn2 - 1, win.gridIndex + dir * 18))
                            appGrid.positionViewAtIndex(
                                win.gridIndex, GridView.Contain) }
                        return }
                    if (win.results.length === 0) return
                    list.currentIndex = Math.max(0, Math.min(
                        win.results.length - 1,
                        list.currentIndex + dir * 7))
                    list.positionViewAtIndex(list.currentIndex,
                                            ListView.Contain)
                }
                onHomeEndNavigate: dir => {
                    if (win.appsGrid) {
                        var gn3 = win.gridEntries().length
                        if (gn3 > 0) {
                            win.gridIndex = dir < 0 ? 0 : gn3 - 1
                            appGrid.positionViewAtIndex(
                                win.gridIndex, GridView.Contain) }
                        return }
                    if (win.results.length > 0) {
                        list.currentIndex = dir < 0 ? 0
                            : win.results.length - 1
                        list.positionViewAtIndex(
                            list.currentIndex, ListView.Contain) } }
                homeEndEnabled: win.expanded
                onTabNavigate: dir => {
                    if (win.appsGrid) {
                        var gn4 = win.gridEntries().length
                        if (gn4 > 0) {
                            win.gridIndex = (win.gridIndex + dir + gn4) % gn4
                            appGrid.positionViewAtIndex(
                                win.gridIndex, GridView.Contain) }
                        return }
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
                        // Chips exist only at rest (faded out
                        // when expanded): Tab lands there only
                        // then, else wraps the result list --
                        // never focus an invisible chip.
                        if (!win.expanded)
                            win.focusChip(dir > 0 ? 0
                                : chipRepeater.count - 1)
                        else if (win.results.length > 0) {
                            list.currentIndex = dir > 0 ? 0
                                : win.results.length - 1
                            list.positionViewAtIndex(
                                list.currentIndex, ListView.Contain) }
                        return }
                    list.currentIndex = next
                    list.positionViewAtIndex(list.currentIndex,
                                            ListView.Contain)
                }
                onQuickKey: index => {
                    // Cmd/Ctrl+1..4 = locations at rest, in
                    // the onboarding card, in a location with
                    // an empty term (toggle/switch), and in
                    // "/" filter. With a term typed the same
                    // keys activate the pill row instead.
                    if (index < 4 && (win.introOpen
                            || win.mode === "filter"
                            || field.text.trim() === "")) {
                        win.setMode(win.locations[index].mode)
                        return }
                    if (index < win.results.length) {
                        list.currentIndex = index
                        win.activate(win.results[index]) } }
                onEscapePressed: {
                    // batch897 F8: Esc unwinds one level first
                    // (filter / explicit / prefix mode), then closes.
                    if (win.mode === "filter") {
                        field.text = ""; field.forceActiveFocus() }
                    else if (!win.introOpen && (win.explicitMode !== ""
                            || win.mode !== "")) {
                        win.explicitMode = ""; win.appCategory = ""
                        var keep = win.termRaw
                        if (field.text === keep) win.rebuild()
                        else field.text = keep
                        field.forceActiveFocus() }
                    else ShellState.closeTopmost() } }
            // Location chips: tap enters that location (header
            // glyph+name, no literal prefix text); tapping the
            // active location toggles back to the capsule.
            // Tab-reachable at rest under Keyboard navigation,
            // Space/Return/keypad-Enter and Accessible press
            // share one activate(), focus returns to the
            // field. Escape returns to the field.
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
            Repeater { id: chipRepeater; model: win.locations
                Rectangle { id: chip; required property var modelData
                    required property int index
                    readonly property real local: Math.max(0, Math.min(1,
                        (win.morph - chip.index * 0.08) / 0.76))
                    readonly property bool active:
                        win.mode === chip.modelData.mode
                    width: 44; height: 44; radius: 22
                    x: (340 + chip.index * 12) * (1 - chip.local)
                       + (Math.min(298, morphRow.width - 198)
                          + chip.index * 50) * chip.local
                    anchors.verticalCenter: parent.verticalCenter
                    scale: (0.55 + 0.45 * chip.local)
                           * (chipArea.pressed ? Theme.pressScale : 1)
                    opacity: win.expanded ? 0
                             : Math.max(0, Math.min(1,
                                   (win.morph - 0.12) / 0.25))
                    visible: opacity > 0.01
                    color: "transparent" // veil once, below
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
                                    opacity: modelData * 0.45 } } } }
                    function activate() {
                        win.setMode(chip.modelData.mode) }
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
                        bezel: 10; rimShift: 11; rimExponent: 1.8
                        radius: 22 }
                    Rectangle { anchors.fill: parent; radius: 22
                        color: chipHover.hovered ? Theme.cardHover
                                                  : win.searchVeil }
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
                        acceptedButtons: Qt.LeftButton
                        hoverEnabled: true
                        onEntered: chip.dwellStart(mouseX, mouseY)
                        onExited: chip.dwellCancel()
                        onPositionChanged: mouse => {
                            if (Math.abs(mouse.x - chip.dwellX) > 8
                                    || Math.abs(mouse.y - chip.dwellY) > 8)
                                chip.dwellStart(mouse.x, mouse.y) }
                        onClicked: chip.activate() } } }
            }
            // First-run onboarding card body (video f-0050):
            // three explainer sections + honest privacy line +
            // blue Continue. Vision wording only: search runs
            // on this device, history/clipboard stay local and
            // are switchable in Settings (real prefs, above).
            Item { id: introCard; width: parent.width
                   visible: height > 1; clip: true
                   enabled: win.introOpen
                   height: win.introOpen ? Math.min(356, Math.max(180, Screen.height - 220)) : 0
                   Behavior on height { enabled: !win.motionOff
                       SpringAnimation { spring: Theme.springPanel
                       damping: Theme.springDamping; epsilon: 0.25 } }
                Column { anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: 44; anchors.rightMargin: 44
                    y: 20; spacing: 18
                    Row { spacing: 14; width: parent.width
                        Rectangle { width: 30; height: 30; radius: 8
                            color: Theme.card
                            border.color: Theme.hairline
                            border.width: 1
                            GlassUI.GlassIcon { anchors.centerIn: parent
                                name: "grid"; width: 17; height: 17
                                color: Theme.text } }
                        Column { spacing: 6
                            Text { textFormat: Text.PlainText; text: "Browse More Locations"
                                color: Theme.text
                                font.family: Theme.font
                                font.pixelSize: 13; font.bold: true }
                            Grid { columns: 2; columnSpacing: 28
                                   rowSpacing: 5
                                Repeater { model: win.locations
                                    Item { id: introLoc
                                        required property var modelData
                                        width: 150; height: 20
                                        // batch897 F5
                                        activeFocusOnTab: Theme.keyboardNavigation
                                        Accessible.role: Accessible.Button
                                        Accessible.name: modelData.name
                                        Accessible.description: modelData.desc
                                        Accessible.onPressAction: win.setMode(modelData.mode)
                                        Keys.onSpacePressed: win.setMode(modelData.mode)
                                        Keys.onReturnPressed: win.setMode(modelData.mode)
                                        Keys.onEnterPressed: win.setMode(modelData.mode)
                                        Rectangle { anchors.fill: parent; radius: 6
                                            color: introLocHover.hovered ? Theme.cardHover : "transparent"
                                            border.color: Theme.focusRing; border.width: introLoc.activeFocus ? 1 : 0 }
                                        HoverHandler { id: introLocHover }
                    property real dwellProgress: 0
                    property bool dwellDone: false
                    property real dwellX: 0; property real dwellY: 0
                    NumberAnimation { id: introLocDwellAnim
                        target: introLoc; property: "dwellProgress"
                        from: 0; to: 1; duration: Theme.dwellMs
                        onFinished: { introLoc.dwellDone = true
                            if (Theme.dwellControl && win.open) win.setMode(introLoc.modelData.mode) } }
                    function dwellStart(x, y) { introLoc.dwellX = x; introLoc.dwellY = y
                        if (Theme.dwellControl && !introLoc.dwellDone) introLocDwellAnim.restart() }
                    function dwellCancel() { introLocDwellAnim.stop()
                        introLoc.dwellProgress = 0; introLoc.dwellDone = false }
                    Rectangle { height: 2; radius: 1; color: Theme.accent
                        anchors.left: parent.left; anchors.leftMargin: 6
                        anchors.right: parent.right; anchors.rightMargin: 6
                        anchors.bottom: parent.bottom; anchors.bottomMargin: 2
                        visible: introLoc.dwellProgress > 0 && !introLoc.dwellDone }
                                      Row { spacing: 6; height: 20
                                        Rectangle {
                                            width: kbd.implicitWidth + 12
                                            height: 18; radius: 5
                                            color: Theme.card
                                            border.color: Theme.hairline
                                            border.width: 1
                                            Text { textFormat: Text.PlainText; id: kbd
                                                anchors.centerIn: parent
                                                text: modelData.keys
                                                color: Theme.text
                                                font.family: Theme.font
                                                font.pixelSize: 11 } }
                                        Text { textFormat: Text.PlainText;
                                            anchors.verticalCenter: parent.verticalCenter
                                            text: "for " + modelData.name
                                            color: win.searchMuted
                                            style: win.searchTextStyle
                                            styleColor: win.searchHalo
                                            font.family: Theme.font
                                            font.pixelSize: 12
                                            font.weight: win.searchMutedWeight }
                                      }
                                      MouseArea { anchors.fill: parent
                                            acceptedButtons: Qt.LeftButton
                                            hoverEnabled: true
                                            onEntered: introLoc.dwellStart(mouseX, mouseY)
                                            onExited: introLoc.dwellCancel()
                                            onPositionChanged: mouse => {
                                                if (Math.abs(mouse.x-introLoc.dwellX)>8 || Math.abs(mouse.y-introLoc.dwellY)>8)
                                                    introLoc.dwellStart(mouse.x, mouse.y) }
                                            onClicked: win.setMode(
                                                modelData.mode) } } } } } }
                    Row { spacing: 14; width: parent.width
                        Rectangle { width: 30; height: 30; radius: 8
                            color: Theme.accent
                            GlassUI.GlassIcon { anchors.centerIn: parent
                                name: "layers"; width: 17; height: 17
                                color: "white" } }
                        Column { spacing: 3
                            Text { textFormat: Text.PlainText; text: "Run Actions and Shortcuts"
                                color: Theme.text
                                font.family: Theme.font
                                font.pixelSize: 13; font.bold: true }
                            Text { textFormat: Text.PlainText; text: "Use app actions and shortcuts directly from Spotlight."
                                color: win.searchMuted
                                style: win.searchTextStyle
                                styleColor: win.searchHalo
                                font.family: Theme.font
                                font.pixelSize: 12
                                font.weight: win.searchMutedWeight } } }
                    Row { spacing: 14; width: parent.width
                        Rectangle { width: 30; height: 30; radius: 8
                            color: Theme.accent
                            GlassUI.GlassIcon { anchors.centerIn: parent
                                name: "filter"; width: 17; height: 17
                                color: "white" } }
                        Column { spacing: 6
                            Text { textFormat: Text.PlainText; text: "Filter and Find Recent Searches"
                                color: Theme.text
                                font.family: Theme.font
                                font.pixelSize: 13; font.bold: true }
                            Row { spacing: 28
                                Row { spacing: 6; height: 20
                                    Rectangle { width: 24; height: 18
                                        radius: 5; color: Theme.card
                                        border.color: Theme.hairline
                                        border.width: 1
                                        Text { textFormat: Text.PlainText; anchors.centerIn: parent
                                            text: "/"; color: Theme.text
                                            font.family: Theme.font
                                            font.pixelSize: 11 } }
                                    Text { textFormat: Text.PlainText;
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: "to filter your search"
                                        color: win.searchMuted
                                        style: win.searchTextStyle
                                        styleColor: win.searchHalo
                                        font.family: Theme.font
                                        font.pixelSize: 12
                                        font.weight: win.searchMutedWeight } }
                                Row { spacing: 6; height: 20
                                    Rectangle { width: 24; height: 18
                                        radius: 5; color: Theme.card
                                        border.color: Theme.hairline
                                        border.width: 1
                                        Text { textFormat: Text.PlainText; anchors.centerIn: parent
                                            text: "\u2191"
                                            color: Theme.text
                                            font.family: Theme.font
                                            font.pixelSize: 11 } }
                                    Text { textFormat: Text.PlainText;
                                        anchors.verticalCenter: parent.verticalCenter
                                        text: "for search history"
                                        color: win.searchMuted
                                        style: win.searchTextStyle
                                        styleColor: win.searchHalo
                                        font.family: Theme.font
                                        font.pixelSize: 12
                                        font.weight: win.searchMutedWeight } } } } }
                    Text { textFormat: Text.PlainText; width: parent.width
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.WordWrap
                        text: "Spotlight searches this device. Recent searches and clipboard history stay here, and you can turn them off in Settings."
                        color: win.searchMuted
                        style: win.searchTextStyle
                        styleColor: win.searchHalo
                        font.family: Theme.font; font.pixelSize: 11
                        font.weight: win.searchMutedWeight }
                    Rectangle { id: continueBtn
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: 104; height: 30; radius: 15
                        color: Theme.accent
                        opacity: continueHover.hovered ? 0.88 : 1
                        border.color: Theme.focusRing
                        border.width: activeFocus ? 2 : 0
                        // batch897 F5
                        activeFocusOnTab: Theme.keyboardNavigation
                        Accessible.role: Accessible.Button
                        Accessible.name: "Continue"
                        Accessible.onPressAction: win.dismissIntro()
                        Keys.onSpacePressed: win.dismissIntro()
                        Keys.onReturnPressed: win.dismissIntro()
                        Keys.onEnterPressed: win.dismissIntro()
                        HoverHandler { id: continueHover }
                    property real dwellProgress: 0
                    property bool dwellDone: false
                    property real dwellX: 0; property real dwellY: 0
                    NumberAnimation { id: continueBtnDwellAnim
                        target: continueBtn; property: "dwellProgress"
                        from: 0; to: 1; duration: Theme.dwellMs
                        onFinished: { continueBtn.dwellDone = true
                            if (Theme.dwellControl && win.open) win.dismissIntro() } }
                    function dwellStart(x, y) { continueBtn.dwellX = x; continueBtn.dwellY = y
                        if (Theme.dwellControl && !continueBtn.dwellDone) continueBtnDwellAnim.restart() }
                    function dwellCancel() { continueBtnDwellAnim.stop()
                        continueBtn.dwellProgress = 0; continueBtn.dwellDone = false }
                    Rectangle { height: 2; radius: 1; color: Theme.accent
                        anchors.left: parent.left; anchors.leftMargin: 6
                        anchors.right: parent.right; anchors.rightMargin: 6
                        anchors.bottom: parent.bottom; anchors.bottomMargin: 2
                        visible: continueBtn.dwellProgress > 0 && !continueBtn.dwellDone }
                        Text { textFormat: Text.PlainText; anchors.centerIn: parent
                            text: "Continue"; color: "white"
                            font.family: Theme.font
                            font.pixelSize: 13; font.bold: true }
                        MouseArea { anchors.fill: parent
                            acceptedButtons: Qt.LeftButton
                            hoverEnabled: true
                            onEntered: continueBtn.dwellStart(mouseX, mouseY)
                            onExited: continueBtn.dwellCancel()
                            onPositionChanged: mouse => {
                                if (Math.abs(mouse.x-continueBtn.dwellX)>8 || Math.abs(mouse.y-continueBtn.dwellY)>8)
                                    continueBtn.dwellStart(mouse.x, mouse.y) }
                            onClicked: win.dismissIntro() } } } }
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
                   height: win.introOpen ? 0
                       : win.appsGrid ? Math.min(356, Math.max(180, Screen.height - 220))
                       : win.expanded
                       ? Math.min(356, Math.max(62,
                             win.results.length * 46 + 16
                             + win.sectionCount * 24)) : 0
                   Behavior on height { enabled: !win.motionOff
                       SpringAnimation { spring: Theme.springPanel
                       damping: Theme.springDamping; epsilon: 0.25 } }
                                  radius: 20; color: "transparent"
                   border.color: "transparent"; border.width: 0
                Item { anchors.fill: parent; anchors.margins: 8
                // Applications location (video f-0208): category
                // chip row + icon grid; typing switches to the
                // grouped list below. Chips toggle the filter.
                Item { id: appsPane; anchors.fill: parent
                    visible: win.appsGrid
                    Flickable { id: catFlick; height: 26
                        width: parent.width; clip: true
                        contentWidth: catRow.width; contentHeight: 26
                        boundsBehavior: Flickable.StopAtBounds
                        flickableDirection: Flickable.HorizontalFlick
                    Row { id: catRow; spacing: 6; height: 26
                        Repeater { model: win.categoryNames
                            Rectangle { id: catChip
                                required property var modelData
                                readonly property bool active:
                                    win.appCategory === modelData
                                width: catText.implicitWidth + 18
                                height: 26; radius: 13
                                scale: catArea.pressed ? Theme.pressScale : 1
                                color: active || catHover.hovered
                                    ? Theme.cardHover : Theme.card
                                border.color: activeFocus ? Theme.focusRing
                                    : active ? Theme.accent : Theme.hairline
                                border.width: 1
                                function toggle() {
                                    win.appCategory = active ? "" : modelData
                                    win.gridIndex = 0 }
                                // batch897 F4/F5
                                activeFocusOnTab: Theme.keyboardNavigation
                                onActiveFocusChanged: if (activeFocus)
                                    catFlick.contentX = Math.max(0, Math.min(
                                        catFlick.contentWidth - catFlick.width,
                                        x - 8))
                                Accessible.role: Accessible.RadioButton
                                Accessible.name: modelData
                                Accessible.checked: active
                                Accessible.onPressAction: toggle()
                                Keys.onSpacePressed: toggle()
                                Keys.onReturnPressed: toggle()
                                Keys.onEnterPressed: toggle()
                                HoverHandler { id: catHover }
                    property real dwellProgress: 0
                    property bool dwellDone: false
                    property real dwellX: 0; property real dwellY: 0
                    NumberAnimation { id: catChipDwellAnim
                        target: catChip; property: "dwellProgress"
                        from: 0; to: 1; duration: Theme.dwellMs
                        onFinished: { catChip.dwellDone = true
                            if (Theme.dwellControl && win.open) catChip.toggle() } }
                    function dwellStart(x, y) { catChip.dwellX = x; catChip.dwellY = y
                        if (Theme.dwellControl && !catChip.dwellDone) catChipDwellAnim.restart() }
                    function dwellCancel() { catChipDwellAnim.stop()
                        catChip.dwellProgress = 0; catChip.dwellDone = false }
                    Rectangle { height: 2; radius: 1; color: Theme.accent
                        anchors.left: parent.left; anchors.leftMargin: 6
                        anchors.right: parent.right; anchors.rightMargin: 6
                        anchors.bottom: parent.bottom; anchors.bottomMargin: 2
                        visible: catChip.dwellProgress > 0 && !catChip.dwellDone }
                                Text { textFormat: Text.PlainText; id: catText
                                    anchors.centerIn: parent
                                    text: modelData
                                    color: Theme.text
                                    font.family: Theme.font
                                    font.pixelSize: 11
                                    font.bold: active }
                                MouseArea { id: catArea; anchors.fill: parent
                                    acceptedButtons: Qt.LeftButton
                                    hoverEnabled: true
                                    onEntered: catChip.dwellStart(mouseX, mouseY)
                                    onExited: catChip.dwellCancel()
                                    onPositionChanged: mouse => {
                                        if (Math.abs(mouse.x-catChip.dwellX)>8 || Math.abs(mouse.y-catChip.dwellY)>8)
                                            catChip.dwellStart(mouse.x, mouse.y) }
                                    onClicked: { catChip.toggle()
                                        field.forceActiveFocus() } } } } }
                    }
                    GridView { id: appGrid
                        anchors.left: parent.left
                        anchors.right: parent.right
                        anchors.top: catFlick.bottom
                        anchors.topMargin: 8
                        anchors.bottom: parent.bottom
                        clip: true
                        cellWidth: Math.floor(width / 6)
                        cellHeight: 92
                        model: win.appsGrid ? win.gridEntries() : []
                        currentIndex: win.gridIndex
                        boundsBehavior: Flickable.StopAtBounds
                        delegate: Item { id: gridItem
                            required property var modelData
                            required property int index
                            width: appGrid.cellWidth; height: 92
                            function launch() {
                                win.gridIndex = index
                                if (Apps.launch(modelData.index)) {
                                    win.recordHistory(modelData.name)
                                    ShellState.closeOverlays() }
                                else win.status = "Could not launch "
                                    + modelData.name }
                            // batch897 F5
                            activeFocusOnTab: Theme.keyboardNavigation
                            onActiveFocusChanged: if (activeFocus)
                                win.gridIndex = index
                            Keys.onSpacePressed: launch()
                            Keys.onReturnPressed: launch()
                            Keys.onEnterPressed: launch()
                            Accessible.role: Accessible.ListItem
                            Accessible.name: modelData.name
                            Accessible.description: index === win.gridIndex
                                ? "Selected" : ""
                            Accessible.onPressAction: launch()
                    property real dwellProgress: 0
                    property bool dwellDone: false
                    property real dwellX: 0; property real dwellY: 0
                    NumberAnimation { id: gridItemDwellAnim
                        target: gridItem; property: "dwellProgress"
                        from: 0; to: 1; duration: Theme.dwellMs
                        onFinished: { gridItem.dwellDone = true
                            if (Theme.dwellControl && win.open) gridItem.launch() } }
                    function dwellStart(x, y) { gridItem.dwellX = x; gridItem.dwellY = y
                        if (Theme.dwellControl && !gridItem.dwellDone) gridItemDwellAnim.restart() }
                    function dwellCancel() { gridItemDwellAnim.stop()
                        gridItem.dwellProgress = 0; gridItem.dwellDone = false }
                    Rectangle { height: 2; radius: 1; color: Theme.accent
                        anchors.left: parent.left; anchors.leftMargin: 6
                        anchors.right: parent.right; anchors.rightMargin: 6
                        anchors.bottom: parent.bottom; anchors.bottomMargin: 2
                        visible: gridItem.dwellProgress > 0 && !gridItem.dwellDone }
                            Rectangle { anchors.fill: parent
                                anchors.margins: 3; radius: 14
                                color: index === win.gridIndex
                                    ? Theme.cardHover : "transparent"
                                border.color: Theme.focusRing
                                border.width: gridItem.activeFocus ? 1 : 0 }
                            Column { anchors.centerIn: parent
                                spacing: 5; width: parent.width - 8
                                Image { id: gridIcon
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: 46; height: 46
                                    source: modelData.icon
                                        ? "file://" + modelData.icon : ""
                                    sourceSize.width: 92
                                    sourceSize.height: 92
                                    asynchronous: true
                                    visible: status === Image.Ready }
                                GlassUI.GlassIcon {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    name: "app-window"
                                    width: 40; height: 40
                                    color: win.searchMuted
                                    visible: gridIcon.status
                                        !== Image.Ready }
                                Text { textFormat: Text.PlainText; width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    elide: Text.ElideRight
                                    maximumLineCount: 2
                                    wrapMode: Text.WordWrap
                                    text: modelData.name
                                    color: Theme.text
                                    font.family: Theme.font
                                    font.pixelSize: 11 } }
                            MouseArea { anchors.fill: parent
                                acceptedButtons: Qt.LeftButton
                                hoverEnabled: true
                                onEntered: gridItem.dwellStart(mouseX, mouseY)
                                onExited: gridItem.dwellCancel()
                                onPositionChanged: mouse => {
                                    win.gridIndex = index
                                    if (Math.abs(mouse.x-gridItem.dwellX)>8 || Math.abs(mouse.y-gridItem.dwellY)>8)
                                        gridItem.dwellStart(mouse.x, mouse.y) }
                                onClicked: gridItem.launch() } } }
                    Text { textFormat: Text.PlainText; anchors.centerIn: parent
                        visible: win.appsGrid
                            && win.gridEntries().length === 0
                        text: win.appCategory === ""
                            ? "No applications found"
                            : "No applications in " + win.appCategory
                        color: win.searchMuted
                        style: win.searchTextStyle
                        styleColor: win.searchHalo
                        font.family: Theme.font
                        font.pixelSize: Theme.fontSize
                        font.weight: win.searchMutedWeight } }
                // Sliding selection pill behind the rows (own item:
                // ListView highlight component proved unreliable here).
                Rectangle { visible: !win.appsGrid
                    width: parent.width; height: 44; radius: Theme.radiusCard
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
                                    && !win.motionOff
                        SpringAnimation {
                        spring: Theme.springSnap
                        damping: Theme.springDamping; epsilon: 0.1 } }
                    Behavior on opacity { NumberAnimation {
                        duration: win.motionOff ? 0 : 120 } } }
                ListView { id: list; anchors.fill: parent; clip: true
                    visible: !win.appsGrid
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
                        Text { textFormat: Text.PlainText; visible: row.headerH > 0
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
                                duration: win.motionOff ? 0
                                    : Math.min(row.index, 8) * 8 }
                            NumberAnimation { target: row
                                property: "entered"; from: 0; to: 1
                                duration: win.motionOff ? 0 : 140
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
                                name: row.modelData.glyph
                                      ? row.modelData.glyph
                                      : row.modelData.kind === "settings"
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
                            // Security batch851: label/detail are verbatim file/app/
                            // calendar/contact/mail/clipboard names -- PlainText
                            // (all Text sinks here) so <img ...> in a name is
                            // shown literally, never fetched on search.
                            Text { textFormat: Text.PlainText; text: row.modelData.label; elide: Text.ElideRight
                                width: parent.width
                                color: Theme.text
                                font.family: Theme.font; font.pixelSize: 14 }
                            Text { textFormat: Text.PlainText; text: row.modelData.detail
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
                            // Pill: location rows carry their
                            // Cmd+1..4 key; result rows carry a
                            // quick key only while a term is
                            // typed (at rest Cmd+1..4 switches
                            // location instead, see onQuickKey).
                            Rectangle { visible: row.modelData.kind
                                    === "location"
                                || (row.index < 9 && win.term !== "")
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
                                Text { textFormat: Text.PlainText; id: quickText
                                    anchors.centerIn: parent
                                    text: row.modelData.keys
                                        ? row.modelData.keys
                                        : "\u2318" + (row.index + 1)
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
                            acceptedButtons: Qt.LeftButton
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
                    surfaceName: qsTr("Search scroll bar")
                    anchors.right: Qt.application.layoutDirection === Qt.RightToLeft ? undefined : parent.right
                    anchors.left: Qt.application.layoutDirection === Qt.RightToLeft ? parent.left : undefined
                    anchors.top: parent.top
                    anchors.bottom: parent.bottom }
                Text { textFormat: Text.PlainText; anchors.centerIn: parent
                       visible: win.results.length === 0 && !win.appsGrid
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
            Text { textFormat: Text.PlainText; text: win.status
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
    onVisibleChanged: if (visible && !win.closing)
                          win.prepareOpen()
    // First-frame-first (gen745, Launcher gen664 pattern):
    // Apps.entries() + rebuild() ran synchronously in
    // onVisibleChanged, before the capsule's first frame
    // could commit -- on a software VM that GUI-thread work
    // is exactly the unpainted-Spotlight window. Light
    // state paints first; entries/results land 34 ms on.
    // Typing paints first, results follow (gen747): rebuild
    // ran synchronously in onTextChanged -- app/file/action/
    // calendar/contact scans + result delegates on the GUI
    // thread per keystroke, so typed glyphs themselves
    // never presented on software GL (black/invisible
    // typing). 60 ms after the last keystroke is still
    // instant-feeling; Enter flushes first (onAccepted).
    Timer { id: rebuildTimer; interval: 60
            onTriggered: if (win.open) win.rebuild() }
    function flushRebuild() {
        if (rebuildTimer.running) {
            rebuildTimer.stop(); win.rebuild() } }
    Timer { id: prepareTimer; interval: 34
            onTriggered: if (win.open) {
                win.appEntries = win.qaEntries()
                    || Apps.entries()
                win.rebuild() } }
    // F5 (batch994): fn-key emoji handoff while Spotlight is
    // already open applies live instead of going stale.
    function applyPendingSearchText() {
        if (ShellState.pendingSearchText.length === 0) return
        field.text = ShellState.pendingSearchText
        ShellState.pendingSearchText = ""
        win.introOpen = false; win.morph = 0
        win.rebuild(); field.forceActiveFocus()
    }
    function prepareOpen() {
        // Take keyboard focus on open: layer-shell OnDemand
        // alone grants focus only on interaction WITH this
        // surface, and the opening click landed on the menu
        // bar -- without this, typing/Escape went to the app
        // behind until the panel itself was clicked.
        win.requestActivate()
        win.explicitMode = ""; win.appCategory = ""
        win.historyIndex = -1; win.gridIndex = 0
        // First open ever = onboarding card (f-0050); a
        // pending handoff (emoji/look-up) skips straight to
        // results and leaves the card for a plain open.
        win.introOpen = ShellPrefs.getString(
                "search/intro-seen", "") !== "1"
            && ShellState.pendingSearchText.length === 0
        win.morph = win.introOpen ? 1 : 0
        if (!win.introOpen) morphAnim.restart()
        win.primed = false; primeTimer.restart()
        prepareTimer.restart()
        win.status = ""
        field.clear()
        // Pending handoff text (emoji/look-up) applies after
        // the clear, or onVisibleChanged wiped it (was set in
        // onOpenChanged, which fires first).
        if (ShellState.pendingSearchText.length > 0) {
            field.text = ShellState.pendingSearchText
            ShellState.pendingSearchText = "" }
        // Results rebuild deferred with entries (above);
        // field text changes rebuild immediately as before.
        // Batch107: the clear above is a reopen, not a
        // collapse -- the liquid morph owns width on open.
        win.collapsing = false
        field.forceActiveFocus()
    }
    // Gen741 Esc FAIL: Search was the only panel without
    // an Escape Shortcut -- Esc lived only in the field's
    // Keys handler, so focus anywhere else (chips, list)
    // or a field that never took focus made Esc dead.
    // Same unwind grammar as the field: clear text first,
    // then mode, then close.
    Shortcut { sequence: "Escape"; enabled: win.open
               onActivated: {
                   if (field.text !== "") field.clear()
                   else if (win.mode === "filter") {
                       field.text = ""
                       field.forceActiveFocus() }
                   else if (!win.introOpen
                            && (win.explicitMode !== ""
                                || win.mode !== "")) {
                       win.explicitMode = ""
                       win.appCategory = ""
                       var keep = win.termRaw
                       if (field.text === keep) win.rebuild()
                       else field.text = keep
                       field.forceActiveFocus() }
                   else ShellState.closeTopmost() } }
}
