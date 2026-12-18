pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassShell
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
    visible: open || panel.opacity > 0.01; color: "transparent"
    flags: Qt.FramelessWindowHint; width: 656; height: 532
    property var appEntries: []
    property var results: []
    property string mode: ""
    property string term: ""
    property string status: ""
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
        var apps = [["About","apps/scalable/info.svg"],
            ["Archive","apps/scalable/file-roller.svg"],
            ["Calculator","apps/scalable/accessories-calculator.svg"],
            ["Calendar","apps/scalable/calendar-blue-31.svg"],
            ["Camera","apps/scalable/accessories-camera.svg"],
            ["Clock","apps/scalable/preferences-system-time.svg"],
            ["Disks","devices/scalable/drive-harddisk.svg"],
            ["Files","places/scalable/folder-blue.svg"],
            ["Activity Monitor","apps/scalable/utilities-system-monitor.svg"],
            ["Music","apps/scalable/elisa.svg"],
            ["Notes","apps/scalable/org.gnome.Notes.svg"],
            ["Photos","apps/scalable/org.gnome.Loupe.svg"],
            ["Reminders","apps/scalable/gnome-todo.svg"],
            ["Screenshot","apps/scalable/accessories-screenshot.svg"],
            ["Settings","apps/scalable/preferences-system.svg"],
            ["Store","apps/scalable/synaptic.svg"],
            ["Terminal","apps/scalable/utilities-terminal.svg"],
            ["Text Editor","apps/scalable/accessories-text-editor.svg"],
            ["Translate","apps/scalable/accessories-dictionary.svg"],
            ["Weather","apps/scalable/org.gnome.Weather.svg"]]
        return apps.map(function(a, i) {
            return { name: a[0], comment: "", keywords: "", categories: "",
                     exec: "", index: i, icon: dir + "/" + a[1] } })
    }
    function hasApp(bin) {
        for (var i = 0; i < win.appEntries.length; ++i)
            if (win.appEntries[i].exec.indexOf(bin) >= 0) return win.appEntries[i]
        return null
    }
    function appRow(a) {
        return { kind: "app", label: a.name, detail: a.comment || a.categories || "",
                 icon: a.icon, index: a.index }
    }
    function appResults(t, limit) {
        var out = [], i, a
        if (t === "") {
            for (i = 0; i < Math.min(limit, win.appEntries.length); ++i)
                out.push(win.appRow(win.appEntries[i]))
            return out
        }
        var scored = []
        for (i = 0; i < win.appEntries.length; ++i) {
            a = win.appEntries[i]
            var name = a.name.toLowerCase()
            var hay = (a.name + " " + a.keywords + " " + a.comment + " " + a.categories).toLowerCase()
            var score = 0
            if (name.indexOf(t) === 0) score = 100
            else if (name.indexOf(t) >= 0) score = 80
            else if ((a.keywords || "").toLowerCase().indexOf(t) >= 0) score = 60
            else if (hay.indexOf(t) >= 0) score = 50
            var alias = win.aliases[t]
            if (alias && hay.indexOf(alias) >= 0) score = Math.max(score, 95)
            if (score === 0 && t.indexOf(" ") > 0) {
                var parts = t.split(/\s+/), all = true
                for (var p = 0; p < parts.length; ++p)
                    if (hay.indexOf(parts[p]) < 0) all = false
                if (all) score = 70
            }
            if (score > 0) scored.push({ score: score, row: win.appRow(a) })
        }
        scored.sort(function(x, y) {
            return y.score - x.score || x.row.label.localeCompare(y.row.label)
        })
        for (i = 0; i < Math.min(limit, scored.length); ++i) out.push(scored[i].row)
        return out
    }
    function settingsResults(t, limit) {
        var out = []
        for (var i = 0; i < win.settingsPanes.length && out.length < limit; ++i) {
            var s = win.settingsPanes[i]
            if (t === "" || s.pane.toLowerCase().indexOf(t) >= 0
                    || s.keys.indexOf(t) >= 0 || win.aliases[t] === s.pane.toLowerCase())
                out.push({ kind: "settings", label: s.pane, pane: s.pane, icon: "",
                           detail: "Settings" })
        }
        return out
    }
    function actionList() {
        var list = [
            { action: "lock", label: "Lock", keys: "lock band karo screen" },
            { action: "launcher", label: "Open Launcher", keys: "launcher apps grid" },
            { action: "controls", label: "Open Control Centre", keys: "controls control centre panel" },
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
