import QtQuick
import QtQml
import QtQuick.Window
import GlassUI
import GlassActivityMonitor
// Activity Monitor — CPU / Memory / Energy / Disk / Network over honest
// system sources. Tab/column/footer patterns follow macOS Activity
// Monitor grammar as also reflected in wieslawsoltes/ActivityMonitor;
// original QML implementation, no code copied. Energy shows battery,
// adapter, frequency and thermals when the hardware reports them and
// says so when it does not; network
// is per-interface (per-process figures are not claimed).
//
// Reference layout (Pratik, Dec 18): pure white light / near-black dark
// window, glass only as chrome — traffic lights + bold title/subtitle
// left, segmented capsule centred, capsule icon buttons and a search
// circle right, quiet alternating table, one centred stats card below
// (System/User/Idle · CPU LOAD graph · Threads/Processes, all real).
GlassWindow {
    id: win
    width: 1120; height: 740; minimumWidth: 960; minimumHeight: 600
    visible: true; title: qsTr("Activity Monitor")
    color: "transparent"
    toolbarHeight: 60
    // batch907 F10: mirror leading/trailing under RTL (mac grammar).
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        win.readyToSample = true
        Qt.callLater(win.sampleIfVisible)
    }
    // Polling pauses while the window is hidden/minimized (and
    // when the user pauses updates): sampling /proc for a window
    // nobody can see only eats CPU. Restoring refreshes at once so
    // the first visible paint is live, never stale.
    property bool updatesPaused: false
    property int updateInterval: 2000
    readonly property bool pollActive: !win.updatesPaused && win.visible
        && win.visibility !== Window.Minimized
        && win.visibility !== Window.Hidden
    // The backend primes the baseline. Sample once after construction
    // and on resume, even if visibility changed during engine.load().
    property bool readyToSample: false
    function sampleIfVisible() { if (win.pollActive) Mon.refresh() }
    onPollActiveChanged: if (win.pollActive && win.readyToSample) Qt.callLater(win.sampleIfVisible)
    Timer { interval: 550; running: win.pollActive
            onTriggered: Mon.refresh() }
    Timer { id: refreshTimer; interval: win.updateInterval
            running: win.pollActive; repeat: true
            onTriggered: Mon.refresh() }

    readonly property color stripe: Theme.dark
        ? Qt.rgba(1, 1, 1, Theme.increaseContrast ? 0.045 : 0.018)
        : Qt.rgba(0, 0, 0, Theme.increaseContrast ? 0.05 : 0.022)
    property string tab: "cpu"
    property string filter: ""
    property string sortKey: "cpu"
    property bool sortAsc: false
    property int selectedPid: -1
    property string selectedName: ""
    // batch907 F1/F2: a collapsed app group is its own selection
    // identity -- actions never silently target its main helper.
    property bool selectedIsGroup: false
    property string selectedGroupKey: ""
    property int selectedChildCount: 0
    property var selectedStartTicks: 0
    property int inspectorPid: -1
    property int samplePid: -1
    property string typeAhead: ""
    readonly property bool modalOpen: inspectorSheet.shown || sampleSheet.shown
        || quitAlert.shown || viewMenu.shown || columnMenu.shown || rowMenu.shown
    readonly property bool canAct: !win.selectedIsGroup && win.selectedPid > 0
        && win.tab !== "network"
    function clearSelection() {
        win.selectedPid = -1; win.selectedName = ""
        win.selectedIsGroup = false; win.selectedGroupKey = ""
        win.selectedChildCount = 0; win.selectedStartTicks = 0 }
    // F2: selection dies with its row (filter/view/exit/reuse),
    // never lingers enabled on an invisible or dead process.
    function validateSelection() {
        if (quitAlert.shown) return // backend identity guard decides
        if (win.selectedIsGroup) {
            var found = win.tableRows.some(function(r) {
                return r.isGroup && r.groupKey === win.selectedGroupKey })
            if (!found) win.clearSelection()
            return }
        if (win.selectedPid <= 0) return
        var vis = win.tableRows.some(function(r) {
            return !r.isGroup && r.pid === win.selectedPid })
        var live = Array.from(Mon.processes).some(function(r) {
            return r.pid === win.selectedPid
                && (!win.selectedStartTicks || !r.startTicks
                    || String(r.startTicks) === String(win.selectedStartTicks)) })
        if (!vis || !live) win.clearSelection() }
    onFilterChanged: win.validateSelection()
    onViewFilterChanged: win.validateSelection()
    Connections { target: Mon; function onChanged() { win.validateSelection() } }
    Timer { id: typeAheadTimer; interval: 800
            onTriggered: win.typeAhead = "" }
    function foldText(t) { // F6 diacritic folding, both sides
        return String(t || "").toLowerCase().normalize("NFD")
            .replace(/[\u0300-\u036f]/g, "") }
    function historyCaption() { // F7/F8 caption follows reality
        if (!refreshTimer.running) return qsTr("Paused · 0–100%")
        return qsTr("Last %1 min · 0–100%")
            .arg(Math.round(60 * refreshTimer.interval / 60000 * 10) / 10) }
    function emptyTitle() { // F6 per-tab/filter empty copy
        if (win.filter) return qsTr("No matches")
        if (win.tab === "network") return qsTr("No interfaces")
        if (!refreshTimer.running) return qsTr("Updates paused")
        return win.viewFilter === "mine" ? qsTr("No processes of yours")
                                        : qsTr("No processes") }
    function emptyDetail() {
        if (win.filter) return qsTr("Nothing matches “%1”.").arg(win.filter)
        if (win.tab === "network")
            return qsTr("Network interfaces appear here as they are reported.")
        if (!refreshTimer.running)
            return qsTr("Resume updates in View options to see live processes.")
        return win.viewFilter === "mine"
            ? (Mon.processCount > 0
               ? qsTr("%1 processes are running system-wide. Choose All Processes in View options to see them.").arg(Mon.processCount)
               : qsTr("Switch to All Processes in View options to see every process."))
            : qsTr("Processes appear here as they run.") }
    property bool searchOpen: false
    function closeSearch() {
        searchInput.text = ""
        searchOpen = false
        searchCapsule.forceActiveFocus()
    }
    // Default ALL processes (Pratik Dec 26): system, services and
    // user apps. "My Processes" stays a View-menu choice.
    property string viewFilter: "all" // mine | all
    property var expandedGroups: ({}) // groupKey -> true (app disclosure)
    property var inspector: null
    property var sample: null
    function openSample() {
        if (!win.canAct) return
        win.samplePid = win.selectedPid // F2 snapshot, not live selection
        win.sample = Mon.sampleProcess(win.samplePid)
        sampleSheet.open()
    }
    // One selection/sort path for mouse, keys and Accessible press.
    function selectRow(p) {
        if (!p || p.pid === undefined) return
        if (p.isGroup) {
            win.selectedPid = -1; win.selectedIsGroup = true
            win.selectedGroupKey = p.groupKey
            win.selectedChildCount = p.childCount || 0
            win.selectedName = p.name; win.selectedStartTicks = 0
        } else {
            win.selectedPid = p.pid; win.selectedName = p.name
            win.selectedIsGroup = false; win.selectedGroupKey = ""
            win.selectedChildCount = 0
            win.selectedStartTicks = p.startTicks || 0 } }
    function focusHeader(i) {
        var cells = []
        for (var j = 0; j < headerRow.children.length; j++)
            if (headerRow.children[j].isHeaderCell)
                cells.push(headerRow.children[j])
        if (cells.length)
            cells[Math.max(0, Math.min(cells.length - 1, i))]
                .forceActiveFocus() }
    function sortBy(col) {
        if (win.sortKey === col.sort) win.sortAsc = !win.sortAsc
        else { win.sortKey = col.sort
               win.sortAsc = col.key === "name" || col.key === "user"
                          || col.key === "state"
                          || col.key === "operstate" } }
    function inspectSelected() {
        if (win.canAct) {
            win.inspectorPid = win.selectedPid
            win.inspector = Mon.processInfo(win.inspectorPid)
            inspectorSheet.open() } }
    // Keyboard selection over the current (sorted/filtered) rows.
    // Delegates are recreated on every refresh, so focus lives on
    // the table itself, never on a row. Network rows have no pid
    // to select (click is inert there too): arrows scroll instead.
    function moveSelection(delta) {
        var list = win.tableRows
        if (list.length === 0) return
        if (win.tab === "network") {
            table.contentY = Math.max(0, Math.min(
                table.contentHeight - table.height,
                table.contentY + delta * 28)); return }
        var idx = -1
        for (var i = 0; i < list.length; i++)
            if (win.selectedIsGroup
                    ? (list[i].isGroup
                       && list[i].groupKey === win.selectedGroupKey)
                    : (!list[i].isGroup
                       && list[i].pid === win.selectedPid)) { idx = i; break }
        idx = idx < 0 ? (delta >= 0 ? 0 : list.length - 1)
                      : Math.max(0, Math.min(list.length - 1, idx + delta))
        win.selectRow(list[idx])
        table.positionViewAtIndex(idx, ListView.Contain) }
    readonly property bool detailVisible: win.tab === "memory"
                                        || win.tab === "energy"
                                        || win.tab === "disk"
    function setTab(id) {
        win.tab = id; win.clearSelection()
        win.sortKey = win.defaultSortKey()
        win.sortAsc = false
    }
    // Column chooser (macOS: right-click a column header). The
    // backend owns the catalog/defaults/persistence (src/columns.*);
    // QML owns labels, widths and the numeric sort companion key.
    function columnDef(key) {
        var defs = {
            "name":       { label: win.tab === "network" ? qsTr("Interface")
                                                         : qsTr("Process Name"), w: 0 },
            "cpu":        { label: qsTr("% CPU"), w: 90, num: true },
            "cpuTimeSec": { label: qsTr("CPU Time"), w: 110, num: true },
            "rssKb":      { label: qsTr("Memory"), w: 110, num: true },
            "swapKb":     { label: qsTr("Swap"), w: 100, num: true },
            "memPercent": { label: qsTr("% Memory"), w: 96, num: true },
            "threads":    { label: qsTr("Threads"), w: 84, num: true },
            "wakeUps":    { label: qsTr("Wake Ups /s"), w: 110, num: true },
            "ioReadKb":   { label: qsTr("Bytes Read"), w: 120, num: true },
            "ioWriteKb":  { label: qsTr("Bytes Written"), w: 130, num: true },
            "ioRate":     { label: qsTr("I/O /s"), w: 110, num: true, sort: "ioRateKb" },
            "gpuPercent": { label: qsTr("% GPU"), w: 90, num: true },
            "gpuMemKb":   { label: qsTr("GPU Memory"), w: 120, num: true },
            "state":      { label: qsTr("State"), w: 104 },
            "user":       { label: qsTr("User"), w: 116 },
            "pid":        { label: qsTr("PID"), w: 72, num: true },
            "ppid":       { label: qsTr("Parent PID"), w: 92, num: true },
            "rxRate":     { label: qsTr("Received /s"), w: 120, num: true, sort: "rxRateKb" },
            "txRate":     { label: qsTr("Sent /s"), w: 120, num: true, sort: "txRateKb" },
            "rxTotal":    { label: qsTr("Received"), w: 120, num: true, sort: "rxTotalKb" },
            "txTotal":    { label: qsTr("Sent"), w: 120, num: true, sort: "txTotalKb" },
            "packets":    { label: qsTr("Packets"), w: 170, num: true, sort: "packetsTotal" },
            "errors":     { label: qsTr("Errors"), w: 150, num: true, sort: "errorsTotal" },
            "dropped":    { label: qsTr("Dropped"), w: 150, num: true, sort: "droppedTotal" },
            "mtu":        { label: qsTr("MTU"), w: 72, num: true },
            "operstate":  { label: qsTr("Link State"), w: 104 } }
        var d = defs[key] || { label: key, w: 110 }
        d.key = key
        if (!d.sort) d.sort = key
        return d
    }
    // Share one column layout across the header, cells and accessibility
    // labels. Building the entire definition table in every cell made
    // even moving the window trigger thousands of allocations.
    readonly property var tableColumns: columns()
    readonly property real fixedColumnWidth: tableColumns.reduce((sum, col) => sum + col.w, 0)
    function columns() {
        var keys = Mon.visibleColumns[win.tab] || Mon.defaultColumns(win.tab)
        return Array.from(keys).map(function(k) { return win.columnDef(k) })
    }
    // Column width for a table of `avail` px: the name column
    // flexes, fixed columns keep their width until the chooser
    // enables so many that name(140)+fixed would overflow --
    // then fixed columns scale down instead of the rightmost
    // ones clipping off the table with no way to reach them.
    function columnWidth(col, avail) {
        const sum = win.fixedColumnWidth
        // Name caps at 340; surplus goes to the fixed columns so
        // numbers do not huddle at the right edge (report 20 #7).
        if (col.w > 0) {
            if (sum + 140 > avail)
                return Math.max(64, col.w * (avail - 140) / sum)
            if (avail - sum > 340 && sum > 0)
                return col.w * (avail - 340) / sum
            return col.w
        }
        return Math.max(140, Math.min(340, avail - sum))
    }
    // F5: total width at honest minimums; beyond the viewport the
    // table scrolls horizontally instead of clipping columns away.
    function tableContentWidth(avail) {
        var sum = 0, cols = win.tableColumns
        for (var i = 0; i < cols.length; i++) sum += Math.max(64, cols[i].w)
        return Math.max(avail, 140 + sum) }
    function defaultSortKey() {
        return win.tab === "memory" ? "rssKb" : win.tab === "energy" ? "cpuTimeSec"
             : win.tab === "disk" ? "ioWriteKb" : win.tab === "network" ? "rateKb" : "cpu"
    }
    function columnMenuModel() {
        var visible = Mon.visibleColumns[win.tab] || []
        var model = Array.from(Mon.columnCatalog(win.tab)).map(function(k) {
            var locked = k === "name"
            return { label: win.columnDef(k).label, id: "col:" + k,
                     checked: visible.indexOf(k) >= 0,
                     enabled: !locked,
                     why: locked ? qsTr("Always shown") : undefined } })
        var isDefault = JSON.stringify(Array.from(visible))
                        === JSON.stringify(Array.from(Mon.defaultColumns(win.tab)))
        model.push({ separator: true })
        model.push({ label: qsTr("Reset Columns"), id: "resetCols",
                     enabled: !isDefault,
                     why: isDefault ? qsTr("Already the default") : undefined })
        return model
    }
    function stateWord(code) {
        var words = { "R": qsTr("Running"), "S": qsTr("Sleeping"),
                      "D": qsTr("Disk sleep"), "Z": qsTr("Zombie"),
                      "T": qsTr("Stopped"), "t": qsTr("Tracing stop"),
                      "X": qsTr("Dead"), "I": qsTr("Idle") }
        return words[code] || code || "—"
    }
    // mac rows carry the app's icon. Backend resolves the real
    // theme icon file from the .desktop entry (iconPath); this
    // symbolic glyph is only the fallback for unmatched processes.
    function iconFor(p) {
        var n = String((p && (p.appName || p.name)) || "").toLowerCase()
        if (win.tab === "network") {
            if (n === "lo") return "refresh" // loopback
            if (/^(wl|wlan|wifi|ath)/.test(n)) return "wifi"
            if (/^(tun|tap|wg|utun|ppp|vpn)/.test(n)) return "vpn"
            return "devices" } // ethernet / other wired
        var exact = { "calculator": "calculator",
                      "activity monitor": "monitor", "files": "folder",
                      "finder": "folder", "music": "music",
                      "terminal": "terminal", "sh": "terminal",
                      "bash": "terminal", "zsh": "terminal",
                      "fish": "terminal", "settings": "gear" }
        return exact[n] || "app-window"
    }
    // batch1178 (sizetb1178): mirror sizefmt.h -- TB/PB units
    // (a 2 TB disk read "2048.00 GB") and the batch944 rounding
    // promotion this QML copy never got (group rows could read
    // "1024 MB"); smaller sizes unchanged.
    function humanKb(kb) {
        var units = ["KB", "MB", "GB", "TB", "PB"], v = kb, u = 0
        while (u < 4 && v >= 1024) { v /= 1024; u++ }
        var d = u >= 2 ? 2 : 0, scale = d ? 100 : 1
        if (u < 4 && Math.round(v * scale) >= 1024 * scale) { v /= 1024; u++ }
        return v.toFixed(u >= 2 ? 2 : 0) + " " + units[u]
    }
    function humanBytes(b) {
        if (b < 0) return "—"
        var units = ["B", "KB", "MB", "GB", "TB", "PB"], v = b, u = 0
        while (u < 5 && v >= 1024) { v /= 1024; u++ }
        var d = u >= 3 ? 2 : (u === 2 ? 1 : 0)
        var scale = d === 2 ? 100 : (d === 1 ? 10 : 1)
        if (u < 5 && Math.round(v * scale) >= 1024 * scale) { v /= 1024; u++ }
        return v.toFixed(u >= 3 ? 2 : (u === 2 ? 1 : 0)) + " " + units[u]
    }
    function cpuTimeStr(sec) {
        var t = Math.floor(sec)
        var m = Math.floor(t / 60), ss = t % 60
        if (t >= 3600) return Math.floor(t / 3600) + ":"
            + String(Math.floor((t % 3600) / 60)).padStart(2, "0") + ":"
            + String(ss).padStart(2, "0")
        return m + ":" + String(ss).padStart(2, "0")
    }
    function toggleGroup(key) {
        var next = Object.assign({}, win.expandedGroups)
        if (next[key]) delete next[key]; else next[key] = true
        win.expandedGroups = next
    }
    function cellText(p, key) {
        if (key === "name") return p.name
            + (p.isGroup ? "  (" + p.childCount
                           + (win.filter ? qsTr(" matching") : "") + ")" : "")
            + (!p.isGroup && p.state && p.state !== "S" && p.state !== "R"
               ? "  (" + p.state + ")" : "")
        if (key === "cpu") return Mon.cpuReady ? p.cpu.toFixed(1) : "…"
        if (key === "rssKb") return p.rss
        if (key === "swapKb") return p.swap
        // Context switches/s in the mac Idle Wake Ups slot; -1 on
        // the first sample is "—", never a fake 0.
        if (key === "wakeUps")
            return p.wakeUps >= 0 ? p.wakeUps.toFixed(0) : "—"
        if (key === "memPercent") return p.memPercent.toFixed(1)
        if (key === "cpuTimeSec") return p.cpuTime
        if (key === "ioReadKb") return p.ioRead
        if (key === "ioWriteKb") return p.ioWrite
        // -1 = unknowable (first sample, other user's process, or
        // a driver without fdinfo stats): "—", never a fake 0.
        if (key === "gpuPercent")
            return p.gpuPercent >= 0 ? p.gpuPercent.toFixed(1) : "—"
        if (key === "gpuMemKb") return p.gpuMem
        if (key === "state") return win.stateWord(p.state)
        if (key === "mtu") return p.mtu > 0 ? String(p.mtu) : "—"
        return String(p[key] !== undefined ? p[key] : "")
    }
    // Reuse the filtered and sorted sample for selection, navigation,
    // accessibility and rendering. PID identity is still rechecked live.
    readonly property var tableRows: rows()
    function rows() {
        var list = Array.from(win.tab === "network" ? Mon.interfaces : Mon.processes)
        if (win.tab !== "network" && win.viewFilter === "mine")
            list = list.filter(function(p) { return p.uid === Mon.ownUid })
        if (win.filter) {
            var f = win.foldText(win.filter)
            list = list.filter(function(p) {
                return win.foldText(p.name).indexOf(f) >= 0
                    || win.foldText(p.appName).indexOf(f) >= 0
                    || win.foldText(p.processName).indexOf(f) >= 0
                    || win.foldText(p.user).indexOf(f) >= 0
                    || win.foldText(win.stateWord(p.state)).indexOf(f) >= 0
                    || String(p.pid || "") === f })
        }
        var k = win.sortKey, asc = win.sortAsc
        function cmp(a, b) {
            var va = a[k], vb = b[k], c
            if (typeof va === "string" || typeof vb === "string")
                c = String(va || "").localeCompare(String(vb || ""))
            else {
                var na = isFinite(va) ? va : -1e18 // unknown, never NaN
                var nb = isFinite(vb) ? vb : -1e18
                c = na - nb }
            if (c === 0) { // tie-break: rows never jump on refresh
                c = String(a.name || "").localeCompare(String(b.name || ""))
                if (c === 0) c = (a.pid || 0) - (b.pid || 0)
                return c }
            return asc ? c : -c }
        if (win.tab === "network") { list.sort(cmp); return list }
        // Group helpers under their app (mac grammar): one row per
        // app with summed figures; disclosure expands the real
        // child processes. Plain unix processes stay individual
        // rows even when the same binary runs many times.
        var groups = {}, order = []
        list.forEach(function(p) {
            var key = p.isApp ? p.groupKey : ("pid:" + p.pid)
            if (!groups[key]) { groups[key] = []; order.push(key) }
            groups[key].push(p) })
        var headers = []
        order.forEach(function(key) {
            var kids = groups[key]
            if (kids.length === 1) { headers.push(kids[0]); return }
            var main = kids.reduce(function(best, child) {
                return child.rssKb > best.rssKb ? child : best })
            var g = Object.assign({}, main)
            g.isGroup = true; g.childCount = kids.length
            g.children = kids
            ;["cpu", "rssKb", "swapKb", "memPercent", "threads",
              "cpuTimeSec"].forEach(function(field) {
                g[field] = kids.reduce(function(sum, p) {
                    return sum + (p[field] || 0) }, 0) })
            ;["wakeUps", "ioReadKb", "ioWriteKb", "gpuPercent",
              "gpuMemKb", "ioRateKb"].forEach(function(field) {
                var known = kids.filter(function(p) {
                    return p[field] >= 0 })
                g[field] = known.length === 0 ? -1
                    : known.reduce(function(sum, p) {
                          return sum + p[field] }, 0) })
            g.rss = win.humanKb(g.rssKb)
            g.swap = win.humanKb(g.swapKb)
            g.cpuTime = win.cpuTimeStr(g.cpuTimeSec)
            g.ioRead = win.humanBytes(g.ioReadKb < 0 ? -1 : g.ioReadKb * 1024)
            g.ioWrite = win.humanBytes(g.ioWriteKb < 0 ? -1 : g.ioWriteKb * 1024)
            g.gpuMem = win.humanBytes(g.gpuMemKb < 0 ? -1 : g.gpuMemKb * 1024)
            g.ioRate = g.ioRateKb < 0 ? "—"
                : win.humanBytes(g.ioRateKb * 1024) + "/s"
            headers.push(g) })
        headers.sort(cmp)
        var out = []
        headers.forEach(function(g) {
            out.push(g)
            if (g.isGroup && win.expandedGroups[g.groupKey])
                g.children.slice().sort(cmp).forEach(function(p) {
                    var child = Object.assign({}, p)
                    child.isChild = true
                    child.name = p.processName || p.name
                    out.push(child) }) })
        return out
    }
    function graphData() {
        return win.tab === "memory" ? Mon.memHistory
             : win.tab === "disk" ? Mon.diskHistory
             : win.tab === "network" ? Mon.netHistory
             : win.tab === "energy" && Mon.batteryPresent ? Mon.batteryHistory
             : Mon.cpuHistory
    }
    function graphCaption() {
        if (win.tab === "memory") return qsTr("MEMORY")
        if (win.tab === "energy") return qsTr("ENERGY")
        if (win.tab === "disk") return qsTr("DISK")
        if (win.tab === "network") return qsTr("NETWORK")
        return qsTr("CPU LOAD")
    }
    function graphValue() {
        if (win.tab === "memory") return qsTr("%1 of %2 (%3%)")
            .arg(Mon.memUsed).arg(Mon.memTotal).arg(Mon.memPercent.toFixed(0))
        if (win.tab === "disk") return qsTr("read %1 · write %2")
            .arg(Mon.diskReadRate).arg(Mon.diskWriteRate)
        if (win.tab === "network") return qsTr("in %1 · out %2")
            .arg(Mon.netRxRate).arg(Mon.netTxRate)
        if (win.tab === "energy") return Mon.batteryPresent
            ? qsTr("Battery %1% — %2").arg(Mon.batteryPercent).arg(Mon.batteryStatus)
            : (Mon.cpuReady ? Mon.cpuPercent.toFixed(0) + "%" : "0%")
        return Mon.cpuReady ? Mon.cpuPercent.toFixed(0) + "%" : "0%"
    }
    // Backend pressure is a sentence ("some 0.00% of the last
    // 10 s stalled on memory"); the stats card has ~100px for
    // the value, so show the figure, not an elided sentence.
    function pressureText() {
        var m = /^some ([0-9.]+)%/.exec(Mon.memPressure)
        if (m) return qsTr("%1% · 10 s").arg(m[1])
        if (Mon.memPressure.indexOf("not reported") >= 0)
            return qsTr("Not reported")
        return Mon.memPressure
    }
    function stats() {
        // mac Memory footer: Physical / Used / Cached Files left,
        // Swap Used / App Memory / Compressed right. Pressure moves
        // to the detail strip below (PSI is not a mac figure).
        if (win.tab === "memory") return [
            { l: qsTr("Physical Memory"), v: Mon.memTotal },
            { l: qsTr("Memory Used"), v: Mon.memUsed },
            { l: qsTr("Cached Files"), v: Mon.memCached },
            { l: qsTr("Swap Used"), v: Mon.swapUsed },
            { l: qsTr("App Memory"), v: Mon.memApp },
            { l: qsTr("Compressed"), v: Mon.memCompressed } ]
        if (win.tab === "energy") return [
            { l: qsTr("Battery"), v: Mon.batteryPresent ? Mon.batteryPercent + "% · " + Mon.batteryStatus
                                                         : qsTr("Not reported") },
            { l: qsTr("Power"), v: Mon.batteryDetail },
            { l: qsTr("Adapter"), v: Mon.acStatus },
            { l: qsTr("CPU Frequency"), v: Mon.cpuFreq },
            { l: qsTr("Governor"), v: Mon.governor },
            { l: qsTr("Uptime"), v: Mon.uptime } ]
        // mac Disk footer: Reads/Writes per sec left, Data
        // read/written per sec right.
        if (win.tab === "disk") return [
            { l: qsTr("Reads /s"), v: Mon.diskReadsPerSec },
            { l: qsTr("Writes /s"), v: Mon.diskWritesPerSec },
            { l: qsTr("Volumes"), v: String(Mon.volumes.length) },
            { l: qsTr("Data Read /s"), v: Mon.diskReadRate },
            { l: qsTr("Data Written /s"), v: Mon.diskWriteRate },
            { l: qsTr("Uptime"), v: Mon.uptime } ]
        // mac Network footer: Packets in/out per sec left, Data
        // received/sent per sec right (per-interface, as the table).
        if (win.tab === "network") return [
            { l: qsTr("Packets In /s"), v: Mon.netPacketsInPerSec },
            { l: qsTr("Packets Out /s"), v: Mon.netPacketsOutPerSec },
            { l: qsTr("Interfaces"), v: String(Mon.interfaces.length) },
            { l: qsTr("Data Received /s"), v: Mon.netRxRate },
            { l: qsTr("Data Sent /s"), v: Mon.netTxRate },
            { l: qsTr("Uptime"), v: Mon.uptime } ]
        return [
            { l: qsTr("System"), v: Mon.cpuReady ? Mon.cpuSystem.toFixed(1) + "%" : "…" },
            { l: qsTr("User"), v: Mon.cpuReady ? Mon.cpuUser.toFixed(1) + "%" : "…" },
            { l: qsTr("Idle"), v: Mon.cpuReady ? Mon.cpuIdle.toFixed(1) + "%" : "…" },
            { l: qsTr("Load Average"), v: Mon.loadAverage },
            { l: qsTr("Processes"), v: String(Mon.processCount) },
            { l: qsTr("Threads"), v: String(Mon.threadCount) } ]
    }

    // One label/value line in the stats card; value right-aligned in a
    // tabular mono so figures line up column-wise (batch492,
    // testing489 F1-F5): truncated label/value shows the full text
    // in a GlassTooltip and click/right-click copies the full value
    // (wheel rejected so any enclosing Flickable still scrolls);
    // AT reads one StaticText "Label, value"; disabled dims on the
    // disabled tokens; both-empty collapses; widths clamped and
    // under 160px the label stacks above the value; RTL mirrors.
    component StatRow: Item {
        id: stat
        property string label: ""
        property string value: ""
        property bool strong: false
        // Call sites toggle this instead of visible so the
        // both-empty collapse below is never overridden.
        property bool shown: true
        function clean(t) {
            return String(t === null || t === undefined ? "" : t)
                .replace(/[\u0000-\u001f\u007f-\u009f\u200b-\u200f\u202a-\u202e\u2066-\u2069\ufeff]/g, "")
        }
        // Tooltip text wrapped to card width: the shared pill
        // centres on the row, so a one-line long value pill
        // would lose both ends. Break at spaces, <=42 chars.
        function tipWrap(t) {
            if (t.length <= 42) return t
            var parts = t.split(/(?<= )/)
            var lines = [], cur = ""
            for (var i = 0; i < parts.length; i++) {
                var seg = parts[i]
                while (seg.length > 42) {
                    if (cur.length > 0) { lines.push(cur); cur = "" }
                    lines.push(seg.slice(0, 42)); seg = seg.slice(42)
                }
                if (cur.length + seg.length > 42 && cur.length > 0) {
                    lines.push(cur); cur = seg
                } else cur += seg
            }
            if (cur.length > 0) lines.push(cur)
            return lines.join("\n")
        }
        readonly property string _label: clean(label)
        readonly property string _value: clean(value)
        readonly property bool _empty: _label.length === 0
                                       && _value.length === 0
        readonly property bool _stacked: width < 160
        readonly property bool _rtl: LayoutMirroring.enabled
        readonly property bool _live: visible && opacity > 0.01
                                      && enabled && !_empty
        readonly property real _labelW: _stacked
            ? Math.max(0, width)
            : Math.max(0, Math.min(width * 0.44,
                                   statLabel.implicitWidth + 4))
        readonly property real _valueW: _stacked
            ? Math.max(0, width)
            : Math.max(0, width - _labelW - 8)
        height: _empty ? 0
            : _stacked ? statLabel.height + statValue.height + 2
                       : (strong ? 34 : 28)
        visible: shown && !_empty
        LayoutMirroring.childrenInherit: true
        Accessible.role: Accessible.StaticText
        Accessible.name: _label.length > 0 && _value.length > 0
            ? qsTr("%1, %2").arg(_label).arg(_value)
            : (_label.length > 0 ? _label : _value)
        Accessible.onPressAction: stat.copyValue()
        function copyValue() {
            if (!stat._live || stat.value.length === 0) return
            if (typeof Mon !== "undefined" && Mon.copyText)
                Mon.copyText(stat.value)
        }
        Text { id: statLabel; text: stat._label
               textFormat: Text.PlainText
               visible: stat._label.length > 0
               // Label takes what it needs (capped); the value
               // gets the rest, so "Load Average" figures
               // never clip.
               width: stat._labelW; maximumLineCount: 1
               x: stat._stacked ? 0
                  : stat._rtl ? Math.max(0, stat.width - stat._labelW)
                              : 0
               y: stat._stacked ? 0
                  : Math.max(0, (stat.height - height) / 2)
               elide: Text.ElideRight
               horizontalAlignment: stat._rtl && !stat._stacked
                   ? Text.AlignRight : Text.AlignLeft
               color: stat.enabled ? Theme.muted
                                   : Theme.disabledText
               font.family: Theme.font
               font.pixelSize: stat.strong ? Theme.fontSize
                                           : Theme.callout
               Accessible.ignored: true }
        Text { id: statValue; text: stat._value
               textFormat: Text.PlainText
               visible: stat._value.length > 0
               width: stat._valueW; maximumLineCount: 1
               x: stat._stacked ? 0
                  : stat._rtl ? 0 : stat._labelW + 8
               y: stat._stacked ? statLabel.height + 2
                  : Math.max(0, (stat.height - height) / 2)
               // Middle-elide a long figure so both the leading
               // magnitude and the tail units survive.
               elide: Text.ElideMiddle
               horizontalAlignment: stat._stacked
                   ? (stat._rtl ? Text.AlignRight : Text.AlignLeft)
                   : (stat._rtl ? Text.AlignLeft : Text.AlignRight)
               color: stat.enabled ? Theme.text
                                   : Theme.disabledGlyph
               font.family: Theme.monoFont
               font.pixelSize: stat.strong ? Theme.title3
                                           : Theme.callout
               font.weight: stat.strong ? Font.DemiBold
                                        : Font.Normal
               Accessible.ignored: true }
        MouseArea { id: statArea; anchors.fill: parent
            enabled: stat._live
            hoverEnabled: true
            acceptedButtons: Qt.LeftButton | Qt.RightButton
            cursorShape: Qt.IBeamCursor
            onClicked: stat.copyValue()
            // Never swallow the wheel: enclosing scroll
            // areas must keep scrolling over rows.
            onWheel: function(wheel) { wheel.accepted = false }
            Accessible.ignored: true }
        GlassTooltip {
            text: stat.tipWrap(statLabel.truncated
                      && statValue.truncated
                ? stat._label + ": " + stat._value
                : statLabel.truncated ? stat._label
                : statValue.truncated ? stat._value : "")
            shown: stat._live && statArea.containsMouse
                   && (statLabel.truncated
                       || statValue.truncated) }
    }

    // ---- Pure content ground: white light / near-black dark ---------
    Rectangle { anchors.fill: parent; z: -2; color: Theme.content
                radius: win.chromeActive ? Theme.windowRadius : 0 }

    // F4: shortcuts never leak through sheets/menus/alerts.
    Shortcut { sequence: "Ctrl+F"; enabled: !win.modalOpen
               onActivated: { win.searchOpen = true; searchInput.forceActiveFocus() } }
    Shortcut { sequence: "Ctrl+1"; enabled: !win.modalOpen; onActivated: win.setTab("cpu") }
    Shortcut { sequence: "Ctrl+2"; enabled: !win.modalOpen; onActivated: win.setTab("memory") }
    Shortcut { sequence: "Ctrl+3"; enabled: !win.modalOpen; onActivated: win.setTab("energy") }
    Shortcut { sequence: "Ctrl+4"; enabled: !win.modalOpen; onActivated: win.setTab("disk") }
    Shortcut { sequence: "Ctrl+5"; enabled: !win.modalOpen; onActivated: win.setTab("network") }
    Shortcut { sequence: "Ctrl+I"; enabled: !win.modalOpen && win.canAct
               onActivated: win.inspectSelected() }
    Shortcut { sequence: "Ctrl+Shift+S"
               enabled: !win.modalOpen && win.canAct
               onActivated: win.openSample() }

    // ---- Toolbar: traffic + title left · segmented centre · right ---
    GlassToolbar {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: win.toolbarHeight; z: 2
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 18
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        Column { anchors.left: parent.left; anchors.leftMargin: 84
                 anchors.verticalCenter: parent.verticalCenter; spacing: 1
            Text { textFormat: Text.PlainText; text: qsTr("Activity Monitor"); color: Theme.text
                   width: 148; elide: Text.ElideRight
                   font.family: Theme.font; font.pixelSize: Theme.title3
                   font.weight: Font.Bold }
            Text { textFormat: Text.PlainText; text: win.tab === "network" ? qsTr("Interfaces · per-interface")
                         : win.viewFilter === "mine" ? qsTr("My Processes")
                         : qsTr("All Processes")
                   color: Theme.muted; font.family: Theme.font
                   width: 148; elide: Text.ElideRight
                   font.pixelSize: Theme.callout } }
        GlassSegmented {
            label: qsTr("View")
anchors.horizontalCenter: parent.horizontalCenter
                         anchors.verticalCenter: parent.verticalCenter
                         value: win.tab
                         options: [ { label: qsTr("CPU"), value: "cpu" },
                                    { label: qsTr("Memory"), value: "memory" },
                                    { label: qsTr("Energy"), value: "energy" },
                                    { label: qsTr("Disk"), value: "disk" },
                                    { label: qsTr("Network"), value: "network" } ]
                         onChanged: function(v) { win.setTab(v) } }
        // rightMargin 54 reserves the GlassWindow tile button
        // (28px at rightMargin 10, z 9995): at 18 it sat over the
        // search disc's right half -- magnifier + columns glyph
        // garbled together (Pratik Dec 26 photo). Same reserve
        // Clock/Archive/Notes already use.
        Row { anchors.right: parent.right; anchors.rightMargin: 54
            z: 3
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassGroup { visible: !win.searchOpen
                enabled: visible
                GlassIconButton { icon: "x"; label: qsTr("Quit Process")
                                  enabled: win.canAct
                                  onClicked: { quitAlert.force = false
                                               quitAlert.open() } }
                GlassIconButton { icon: "info"; label: qsTr("Inspect Process")
                                  enabled: win.canAct
                                  onClicked: win.inspectSelected() }
                GlassIconButton { id: moreBtn; icon: "more"; label: qsTr("View options")
                                  onClicked: { const p = moreBtn.mapToItem(null, 0, moreBtn.height)
                                               viewMenu.openAt(p.x - 180, p.y + 6) } } }
            // Search circle: a glass disc that grows into a capsule field.
            GlassCapsule { id: searchCapsule
                width: win.searchOpen ? 212 : 36; height: 36
                hovered: searchArea.containsMouse
                objectName: "localFocus"
                activeFocusOnTab: !win.searchOpen
                Keys.onSpacePressed: { win.searchOpen = true
                                       searchInput.forceActiveFocus() }
                Keys.onReturnPressed: { win.searchOpen = true
                                        searchInput.forceActiveFocus() }
                Keys.onEnterPressed: { win.searchOpen = true // keypad
                                       searchInput.forceActiveFocus() }
                border.color: searchInput.activeFocus
                              || searchCapsule.activeFocus
                              ? Theme.focusRing : Theme.hairline
                // Keep hit geometry identical to the visible field during expansion.
                MouseArea { id: searchArea; anchors.fill: parent; hoverEnabled: true
                    acceptedButtons: Qt.AllButtons
                    preventStealing: true
                    onClicked: mouse => {
                        if (mouse.button !== Qt.LeftButton) return
                        win.searchOpen = true
                        searchInput.forceActiveFocus()
                    } }
                GlassIcon { name: "search"; width: 17; height: 17; color: Theme.text
                            x: win.searchOpen ? 12 : (parent.width - width) / 2
                            anchors.verticalCenter: parent.verticalCenter
                            Behavior on x { NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.springMs
                                                              easing.type: Easing.OutCubic } } }
                TextInput { id: searchInput
                    anchors.left: parent.left; anchors.leftMargin: 37
                    anchors.right: parent.right; anchors.rightMargin: 30
                    anchors.verticalCenter: parent.verticalCenter
                    visible: win.searchOpen; clip: true
                    selectByMouse: true
                    color: Theme.text; font.family: Theme.font
                    selectionColor: Theme.selection
                    selectedTextColor: Theme.text
                    font.pixelSize: Theme.fontSize
                    onTextChanged: win.filter = text
                    Keys.onShortcutOverride: event => {
                        if (event.key === Qt.Key_Escape && !win.modalOpen)
                            event.accepted = true
                    }
                    Keys.onEscapePressed: event => {
                        event.accepted = !win.modalOpen
                        if (event.accepted) win.closeSearch()
                    }
                    Text { textFormat: Text.PlainText; visible: searchInput.text.length === 0
                           width: parent.width; elide: Text.ElideRight
                           anchors.verticalCenter: parent.verticalCenter
                           text: win.tab === "network" ? qsTr("Search interfaces")
                                                        : qsTr("Search processes")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.fontSize } }
                GlassIcon { id: clearBtn
                            visible: win.searchOpen && searchInput.text.length > 0
                            name: "x"; width: 13; height: 13
                            // Keyboard route: was mouse/AT-only.
                            activeFocusOnTab: clearBtn.visible
                            Keys.onSpacePressed: { searchInput.text = ""
                                                   searchInput.forceActiveFocus() }
                            Keys.onReturnPressed: { searchInput.text = ""
                                                    searchInput.forceActiveFocus() }
                            Keys.onEnterPressed: { searchInput.text = ""
                                                   searchInput.forceActiveFocus() }
                            color: clearBtn.activeFocus ? Theme.text
                                 : clearArea.containsMouse
                                   ? Theme.text : Theme.muted
                            anchors.right: parent.right; anchors.rightMargin: 11
                            anchors.verticalCenter: parent.verticalCenter
                    Accessible.role: Accessible.Button
                    Accessible.focusable: clearBtn.visible
                    Accessible.name: qsTr("Clear search")
                    Accessible.onPressAction: { searchInput.text = ""
                                                searchInput.forceActiveFocus() }
                    MouseArea { id: clearArea; anchors.fill: parent
                                anchors.margins: -7; hoverEnabled: true
                                onClicked: { searchInput.text = ""
                                             searchInput.forceActiveFocus() } } }
                Accessible.role: Accessible.Button; Accessible.name: qsTr("Search")
                Accessible.onPressAction: { win.searchOpen = true
                                            searchInput.forceActiveFocus() }
                Rectangle { z: 60; visible: opacity > 0.01
                    opacity: !win.searchOpen && searchArea.containsMouse ? 1 : 0
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.fadeMs } }
                    anchors.top: parent.bottom; anchors.topMargin: 6
                    anchors.right: parent.right
                    width: searchTipText.implicitWidth + 20; height: 24
                    radius: 12; color: Theme.panelColor
                    border.color: Theme.hairline; border.width: 1
                    Text { textFormat: Text.PlainText; id: searchTipText; anchors.centerIn: parent
                           text: qsTr("Search")
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.subhead } } } }
    }
    Shortcut { sequence: "Escape"
               enabled: win.searchOpen && !win.modalOpen
               onActivated: win.closeSearch() }
    GlassAlert {
        id: quitAlert
        property bool force: false
        title: force ? qsTr("Force Quit “%1”?").arg(win.selectedName)
                     : qsTr("Quit “%1”?").arg(win.selectedName)
        message: force
            ? qsTr("The process (pid %1) will be stopped immediately. Unsaved work in it will be lost.").arg(win.selectedPid)
            : qsTr("The process (pid %1) will be asked to quit. Unsaved work in it may be lost. Use Force Quit below if it does not respond.").arg(win.selectedPid)
        confirmLabel: force ? qsTr("Force Quit") : qsTr("Quit")
        destructive: true
        onConfirmed: { if (win.canAct) Mon.quitProcess(win.selectedPid, force)
                       win.clearSelection() }
    }

    GlassContextMenu { id: viewMenu
        model: [
            { label: qsTr("My Processes"), id: "mine", checked: win.viewFilter === "mine" },
            { label: qsTr("All Processes"), id: "all", checked: win.viewFilter === "all" },
            { separator: true },
            { label: qsTr("Update Every Second"), id: "i1", checked: win.updateInterval === 1000 && !win.updatesPaused },
            { label: qsTr("Update Every 2 Seconds"), id: "i2", checked: win.updateInterval === 2000 && !win.updatesPaused },
            { label: qsTr("Update Every 5 Seconds"), id: "i5", checked: win.updateInterval === 5000 && !win.updatesPaused },
            { label: qsTr("Pause Updates"), id: "pause", checked: win.updatesPaused },
            { separator: true },
            { label: qsTr("Suspend Selected"), id: "stop",
              enabled: win.canAct, why: win.selectedIsGroup ? qsTr("Expand the group and select one process") : qsTr("Select a process first") },
            { label: qsTr("Resume Selected"), id: "continue",
              enabled: win.canAct, why: win.selectedIsGroup ? qsTr("Expand the group and select one process") : qsTr("Select a process first") },
            { label: qsTr("Sample Selected Process"), id: "sample",
              enabled: win.canAct,
              why: win.selectedIsGroup ? qsTr("Expand the group and select one process") : qsTr("Select a process first") },
            // F7: export dumps every process; label its true scope.
            { label: qsTr("Export All Processes (CSV)"), id: "export" },
            { label: qsTr("CPU History"), id: "cpuHistory", checked: cpuHistoryWin.visible },
            { separator: true },
            { label: qsTr("Columns…"), id: "columns" } ]
        onTriggered: (index, id) => {
            if (id === "mine" || id === "all") win.viewFilter = id
            else if (id === "i1") { win.updateInterval = 1000; win.updatesPaused = false }
            else if (id === "i2") { win.updateInterval = 2000; win.updatesPaused = false }
            else if (id === "i5") { win.updateInterval = 5000; win.updatesPaused = false }
            else if (id === "pause") win.updatesPaused = true
            else if (id === "stop" || id === "continue") {
                if (win.canAct) Mon.signalProcess(win.selectedPid, id) }
            else if (id === "sample") win.openSample()
            else if (id === "export") Mon.exportCsv()
            else if (id === "cpuHistory") cpuHistoryWin.visible = !cpuHistoryWin.visible
            else if (id === "columns") {
                const p = moreBtn.mapToItem(null, 0, moreBtn.height)
                columnMenu.model = win.columnMenuModel()
                columnMenu.openAt(p.x - 180, p.y + 6) } } }
    // Right-click a column header (or View options > Columns…):
    // checkmarked chooser, persisted per tab by the backend.
    GlassContextMenu { id: columnMenu
        onTriggered: (index, id) => {
            if (id === "resetCols") {
                Mon.resetColumns(win.tab)
                win.sortKey = win.defaultSortKey(); win.sortAsc = false
            } else if (id.indexOf("col:") === 0) {
                var key = id.slice(4)
                var wasVisible = (Mon.visibleColumns[win.tab] || []).indexOf(key) >= 0
                if (Mon.toggleColumn(win.tab, key) && wasVisible
                        && win.sortKey === win.columnDef(key).sort) {
                    // Never sort by a column that just disappeared.
                    win.sortKey = win.defaultSortKey(); win.sortAsc = false } } } }
    // F3: mac row menu -- right-click / Menu key / Shift+F10.
    GlassContextMenu { id: rowMenu
        model: [
            { label: qsTr("Inspect Process"), id: "inspect", enabled: win.canAct,
              why: win.selectedIsGroup ? qsTr("Expand the group and select one process") : qsTr("Select a process first") },
            { label: qsTr("Sample Process"), id: "sample", enabled: win.canAct,
              why: win.selectedIsGroup ? qsTr("Expand the group and select one process") : qsTr("Select a process first") },
            { separator: true },
            { label: qsTr("Suspend"), id: "stop", enabled: win.canAct,
              why: win.selectedIsGroup ? qsTr("Expand the group and select one process") : qsTr("Select a process first") },
            { label: qsTr("Resume"), id: "continue", enabled: win.canAct,
              why: win.selectedIsGroup ? qsTr("Expand the group and select one process") : qsTr("Select a process first") },
            { separator: true },
            { label: qsTr("Quit Process"), id: "quit", enabled: win.canAct,
              why: win.selectedIsGroup ? qsTr("Expand the group and select one process") : qsTr("Select a process first") },
            { label: qsTr("Force Quit"), id: "forcequit", enabled: win.canAct,
              why: win.selectedIsGroup ? qsTr("Expand the group and select one process") : qsTr("Select a process first") } ]
        onTriggered: (index, id) => {
            if (!win.canAct) return
            if (id === "inspect") win.inspectSelected()
            else if (id === "sample") win.openSample()
            else if (id === "stop" || id === "continue")
                Mon.signalProcess(win.selectedPid, id)
            else if (id === "quit" || id === "forcequit") {
                quitAlert.force = id === "forcequit"; quitAlert.open() } } }
    GlassSheet { id: inspectorSheet; title: qsTr("Process Inspector")
        sheetWidth: 560; sheetHeight: 484
        Column { spacing: 12; width: parent.width
            Row { width: parent.width; spacing: 10
                Column { width: parent.width - statePill.width - 10
                         spacing: 2
                    Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideMiddle
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.title3
                        font.weight: Font.DemiBold
                        text: win.inspector
                            ? (win.inspector.name || qsTr("Process")) : "" }
                    Text { textFormat: Text.PlainText; color: Theme.muted; font.family: Theme.monoFont
                        font.pixelSize: Theme.subhead
                        text: win.inspector
                            ? ("pid " + (win.inspector.pid || "")
                               + "  ·  ppid " + (win.inspector.ppid || "—"))
                            : "" } }
                Rectangle { id: statePill
                    anchors.verticalCenter: parent.verticalCenter
                    width: stateText.implicitWidth + 22; height: 24
                    radius: height / 2; color: Theme.grouped
                    border.color: Theme.hairline; border.width: 1
                    Text { textFormat: Text.PlainText; id: stateText; anchors.centerIn: parent
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.callout
                        font.weight: Font.DemiBold
                        text: win.inspector
                              ? (win.inspector.state || "—") : "—" } } }
            Rectangle { width: parent.width; radius: Theme.radiusMedia
                color: Theme.grouped
                border.color: Theme.hairline; border.width: 1
                height: inspCol.implicitHeight + 8
                Column { id: inspCol; width: parent.width
                    anchors.verticalCenter: parent.verticalCenter
                    Repeater { model: win.inspector ? [
                            { l: qsTr("Threads"), v: win.inspector.threads || "—" },
                            { l: qsTr("Memory"), v: win.inspector.memory || "—" },
                            { l: qsTr("Open files"),
                              v: String(win.inspector.openFiles !== undefined
                                        ? win.inspector.openFiles : "—") },
                            { l: qsTr("Executable"),
                              v: win.inspector.executable || "—" },
                            { l: qsTr("Working directory"),
                              v: win.inspector.cwd || "—" },
                            { l: qsTr("Command"),
                              v: win.inspector.command
                                 || win.inspector.error || "—" } ] : []
                        delegate: Item { id: inspRow
                            required property var modelData
                            required property int index
                            width: inspCol.width
                            height: Math.max(34,
                                inspVal.implicitHeight + 16)
                            Text { textFormat: Text.PlainText; anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.verticalCenter: parent.verticalCenter
                                width: 132; text: inspRow.modelData.l
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.fontSize }
                            Text { textFormat: Text.PlainText; id: inspVal
                                anchors.left: parent.left
                                anchors.leftMargin: 158
                                anchors.right: parent.right
                                anchors.rightMargin: 14
                                anchors.verticalCenter: parent.verticalCenter
                                text: inspRow.modelData.v
                                color: Theme.text
                                font.family: Theme.monoFont
                                font.pixelSize: Theme.callout
                                wrapMode: Text.WrapAnywhere
                                maximumLineCount: 2
                                elide: Text.ElideRight }
                            Rectangle { visible: inspRow.index < 5
                                anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.leftMargin: 14
                                anchors.right: parent.right
                                anchors.rightMargin: 14; height: 1
                                color: Theme.separator } } } } }
            Flow { width: parent.width; spacing: 8
                GlassButton { id: inspSuspend; label: qsTr("Suspend")
                    enabled: win.inspectorPid > 0 && !(win.inspector && win.inspector.error)
                    onClicked: Mon.signalProcess(win.inspectorPid, "stop") }
                GlassButton { id: inspResume; label: qsTr("Resume")
                    enabled: win.inspectorPid > 0 && !(win.inspector && win.inspector.error)
                    onClicked: Mon.signalProcess(win.inspectorPid,
                                                 "continue") }
                GlassButton { id: inspQuit; label: qsTr("Quit"); danger: true
                    enabled: win.inspectorPid > 0 && !(win.inspector && win.inspector.error)
                    onClicked: { inspectorSheet.close()
                                 quitAlert.force = false
                                 quitAlert.open() } }
                GlassButton { id: inspSample; label: qsTr("Sample")
                    enabled: win.inspectorPid > 0 && !(win.inspector && win.inspector.error)
                    onClicked: { win.samplePid = win.inspectorPid
                                 win.sample = Mon.sampleProcess(win.samplePid)
                                 sampleSheet.open() } }
                GlassButton { id: inspRefresh; label: qsTr("Refresh")
                    enabled: win.inspectorPid > 0
                    onClicked: win.inspector =
                        Mon.processInfo(win.inspectorPid) }
                GlassButton { id: inspDone; label: qsTr("Done"); primary: true
                    onClicked: inspectorSheet.close() } } } }
    GlassSheet { id: sampleSheet; title: qsTr("Sample Process")
        sheetWidth: 640; sheetHeight: 520
        Column { spacing: 10; width: parent.width
            Row { width: parent.width; spacing: 10
                Column { width: parent.width - 150; spacing: 2
                    Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideMiddle
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.title3
                        font.weight: Font.DemiBold
                        text: win.sample
                            ? ((win.sample.name || qsTr("Process"))
                               + "  ·  pid " + (win.sample.pid || ""))
                            : "" }
                    Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.subhead
                        text: win.sample
                            ? (win.sample.error
                               || (win.sample.summary + "  ·  "
                                   + qsTr("sampled %1")
                                       .arg(win.sample.sampledAt || "")
                                   + (win.sample.truncated
                                      ? "  ·  " + qsTr("first 256 of %1 threads")
                                            .arg(win.sample.threadTotal)
                                      : "")))
                            : "" } }
                GlassButton { label: qsTr("Sample Again")
                    enabled: win.samplePid > 0
                    onClicked: win.sample =
                        Mon.sampleProcess(win.samplePid) } }
            Rectangle { width: parent.width
                        height: Math.max(140, Math.min(300, win.height - 420))
                        radius: Theme.radiusMedia
                        color: Theme.grouped; clip: true
                        border.color: Theme.hairline; border.width: 1
                ListView { id: sampleList; anchors.fill: parent
                           anchors.margins: 6; clip: true
                           boundsBehavior: Flickable.StopAtBounds
                    model: win.sample && win.sample.threads
                           ? win.sample.threads : []
                    delegate: Item { id: srow
                        required property var modelData
                        required property int index
                        width: sampleList.width; height: 26
                        Rectangle { anchors.fill: parent; radius: Theme.radiusChip
                            color: srow.index % 2 === 1
                                   ? win.stripe : "transparent" }
                        Row { anchors.fill: parent
                              anchors.leftMargin: 10
                              anchors.rightMargin: 10; spacing: 8
                            Text { textFormat: Text.PlainText; width: 150; elide: Text.ElideRight
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: srow.modelData.name
                                         + " (" + srow.modelData.tid + ")"
                                   color: Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.callout }
                            Text { textFormat: Text.PlainText; width: 96; elide: Text.ElideRight
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: win.stateWord(srow.modelData.state)
                                   color: srow.modelData.state === "R"
                                          ? Theme.accentText : Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.callout
                                   font.weight: srow.modelData.state === "R"
                                                ? Font.DemiBold
                                                : Font.Normal }
                            Text { textFormat: Text.PlainText; width: 52; elide: Text.ElideRight
                                   anchors.verticalCenter: parent.verticalCenter
                                   horizontalAlignment: Text.AlignRight
                                   text: srow.modelData.cpuTime
                                   color: Theme.muted
                                   font.family: Theme.monoFont
                                   font.pixelSize: Theme.callout }
                            Text { textFormat: Text.PlainText; width: 44; elide: Text.ElideRight
                                   anchors.verticalCenter: parent.verticalCenter
                                   horizontalAlignment: Text.AlignRight
                                   text: srow.modelData.processor >= 0
                                         ? qsTr("CPU %1")
                                               .arg(srow.modelData.processor)
                                         : "—"
                                   color: Theme.muted
                                   font.family: Theme.monoFont
                                   font.pixelSize: Theme.callout }
                            Text { textFormat: Text.PlainText; width: parent.width - 150 - 96 - 52
                                          - 44 - 32
                                   elide: Text.ElideMiddle
                                   anchors.verticalCenter: parent.verticalCenter
                                   text: srow.modelData.wchan !== "—"
                                         ? srow.modelData.wchan
                                         : srow.modelData.syscall
                                   color: Theme.muted
                                   font.family: Theme.monoFont
                                   font.pixelSize: Theme.callout } }
                        Accessible.role: Accessible.ListItem
                        Accessible.name: qsTr("%1, %2")
                            .arg(srow.modelData.name)
                            .arg(win.stateWord(srow.modelData.state)) } }
                Text { textFormat: Text.PlainText; visible: sampleList.count === 0
                       anchors.centerIn: parent
                       width: parent.width - 40; wrapMode: Text.Wrap
                       horizontalAlignment: Text.AlignHCenter
                       text: win.sample && win.sample.error
                             ? win.sample.error
                             : qsTr("No threads to sample")
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.callout } }
            Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                   text: win.sample ? (win.sample.note || "") : ""
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.caption; lineHeight: 1.35 }
            Row { anchors.right: parent.right; spacing: 8
                GlassButton { label: qsTr("Done"); primary: true
                              onClicked: sampleSheet.close() } } } }
    // ---- Column header: quiet labels, numeric right-aligned ---------
    Item { id: header
        anchors.top: parent.top; anchors.topMargin: win.toolbarHeight + 2
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: 20; anchors.rightMargin: 20; height: 28; z: 1
        clip: true
        Rectangle { anchors.bottom: parent.bottom; width: parent.width; height: 1
                    color: Theme.separator }
        Row { id: headerRow; height: parent.height
              width: win.tableContentWidth(header.width)
              x: -table.contentX
            Repeater { model: win.tableColumns
                delegate: Item { id: hcell; required property var modelData
                    required property int index
                    property bool isHeaderCell: true
                    // F3: one Tab stop for the whole header; arrows move.
                    activeFocusOnTab: hcell.index === 0
                    Keys.onLeftPressed: win.focusHeader(hcell.index - 1)
                    Keys.onRightPressed: win.focusHeader(hcell.index + 1)
                    Keys.onSpacePressed: win.sortBy(hcell.modelData)
                    Keys.onReturnPressed: win.sortBy(hcell.modelData)
                    Keys.onEnterPressed: win.sortBy(hcell.modelData)
                    Rectangle { anchors.fill: parent
                        anchors.topMargin: 2; anchors.bottomMargin: 2
                        radius: Theme.radiusChip
                        color: hcellArea.pressed ? Theme.selection
                             : hcellArea.containsMouse ? Theme.hover
                                                       : "transparent"
                        border.color: hcell.activeFocus
                                      ? Theme.focusRing : "transparent"
                        border.width: hcell.activeFocus ? 1 : 0
                        Behavior on color { ColorAnimation {
                            duration: Theme.hoverMs } } }
                    width: win.columnWidth(hcell.modelData,
                                           win.tableContentWidth(header.width))
                    height: header.height
                    // Sort was mouse-only (right-click = column
                    // chooser). Accessible press sorts like a left
                    // click; the chooser keeps its View options
                    // route, named in the description.
                    Accessible.role: Accessible.Button
                    Accessible.name: hcell.modelData.label
                    Accessible.description:
                        (win.sortKey === hcell.modelData.sort
                            ? qsTr("Sorted %1. ").arg(win.sortAsc
                                  ? qsTr("ascending") : qsTr("descending"))
                            : "")
                        + qsTr("Press to sort. Columns are chosen in View options.")
                    Accessible.onPressAction: win.sortBy(hcell.modelData)
                    Row { anchors.verticalCenter: parent.verticalCenter
                          anchors.right: hcell.modelData.num ? parent.right : undefined
                          anchors.rightMargin: hcell.modelData.num ? 12 : 0
                          anchors.left: hcell.modelData.num ? undefined : parent.left
                          anchors.leftMargin: hcell.modelData.num ? 0 : 12
                          spacing: 3
                        Text { textFormat: Text.PlainText; text: hcell.modelData.label
                               width: Math.min(implicitWidth, hcell.width - 30)
                               elide: Text.ElideRight
                               color: win.sortKey === hcell.modelData.sort
                                      ? Theme.text : Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               font.weight: Font.DemiBold }
                        GlassIcon { visible: win.sortKey === hcell.modelData.sort
                                    name: "chevron-down"; width: 11; height: 11
                                    rotation: win.sortAsc ? 180 : 0
                                    Behavior on rotation { NumberAnimation {
                                        duration: Theme.reduceMotion
                                                  ? 0 : Theme.fadeMs
                                        easing.type: Easing.OutCubic } }
                                    color: Theme.muted
                                    anchors.verticalCenter: parent.verticalCenter } }
                    MouseArea { id: hcellArea; anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onClicked: function(mouse) {
                            if (mouse.button === Qt.RightButton) {
                                var p = hcell.mapToItem(null, mouse.x, mouse.y)
                                columnMenu.model = win.columnMenuModel()
                                columnMenu.openAt(p.x, p.y + 6)
                            } else win.sortBy(hcell.modelData)
                        } } } } }
    }

    // ---- Table: alternating rows, no gridlines, tabular numbers -----
    ListView { id: table
        anchors.top: header.bottom; anchors.left: parent.left
        anchors.right: parent.right; anchors.bottom: summary.top
        anchors.leftMargin: 20; anchors.rightMargin: 20
        anchors.bottomMargin: 12; clip: true
        boundsBehavior: Flickable.StopAtBounds
        opacity: 1
        // Keyboard route to the table (rows were mouse-only):
        // Tab lands here, Up/Down move the selection, Page jumps
        // ten, Home/End hit the ends, Return inspects (the
        // double-click). Focus ring below; delegates recreate on
        // refresh so no row ever holds focus.
        activeFocusOnTab: true
        keyNavigationEnabled: false
        Accessible.role: Accessible.List
        Accessible.name: win.tab === "network" ? qsTr("Interfaces")
                                               : qsTr("Processes")
        Accessible.description: qsTr("Arrow keys move the selection. Return inspects the selected process.")
        Keys.onUpPressed: win.moveSelection(-1)
        Keys.onDownPressed: win.moveSelection(1)
        Keys.onLeftPressed: { // F3 disclosure, mac grammar
            if (win.selectedIsGroup
                    && win.expandedGroups[win.selectedGroupKey])
                win.toggleGroup(win.selectedGroupKey) }
        Keys.onRightPressed: {
            if (win.selectedIsGroup
                    && !win.expandedGroups[win.selectedGroupKey])
                win.toggleGroup(win.selectedGroupKey) }
        Keys.onPressed: function(event) {
            if (event.key === Qt.Key_Menu
                    || (event.key === Qt.Key_F10
                        && (event.modifiers & Qt.ShiftModifier))) {
                var p = table.mapToItem(null, 40, 40)
                rowMenu.openAt(p.x, p.y); event.accepted = true }
            else if (event.text && event.text.length === 1
                    && !(event.modifiers & (Qt.ControlModifier
                                            | Qt.MetaModifier | Qt.AltModifier))) {
                // F3 type-ahead over visible row names.
                win.typeAhead += event.text; typeAheadTimer.restart()
                var list = win.tableRows, start = 0
                for (var i = 0; i < list.length; i++)
                    if (!list[i].isGroup && list[i].pid === win.selectedPid)
                        start = i + 1
                for (var j = 0; j < list.length; j++) {
                    var r = list[(start + j) % list.length]
                    if (win.foldText(r.name).indexOf(
                            win.foldText(win.typeAhead)) === 0) {
                        win.selectRow(r)
                        table.positionViewAtIndex(
                            (start + j) % list.length, ListView.Contain)
                        break } }
                event.accepted = true }
            else if (event.key === Qt.Key_PageUp) {
                win.moveSelection(-10); event.accepted = true }
            else if (event.key === Qt.Key_PageDown) {
                win.moveSelection(10); event.accepted = true }
            else if (event.key === Qt.Key_Home) {
                win.moveSelection(-1000000); event.accepted = true }
            else if (event.key === Qt.Key_End) {
                win.moveSelection(1000000); event.accepted = true } }
        Keys.onReturnPressed: win.inspectSelected()
        Keys.onEnterPressed: win.inspectSelected() // keypad
        Connections { target: win; function onTabChanged() { tableFade.restart() } }
        SequentialAnimation { id: tableFade
            NumberAnimation { target: table; property: "opacity"
                from: Theme.reduceMotion ? 1 : 0.3; to: 1
                duration: Theme.reduceMotion ? 0 : Theme.fadeMs
                easing.type: Easing.OutCubic } }
        contentWidth: win.tableContentWidth(table.width)
        flickableDirection: Flickable.HorizontalAndVerticalFlick
        model: win.tableRows
        delegate: Item { id: row; required property var modelData
            required property int index
            width: win.tableContentWidth(table.width)
            height: Math.max(25, Theme.fontSize + 12) // F5 text size
            readonly property bool selected: row.modelData.isGroup
                ? (win.selectedIsGroup
                   && row.modelData.groupKey === win.selectedGroupKey)
                : (!win.selectedIsGroup && row.modelData.pid !== undefined
                   && row.modelData.pid === win.selectedPid)
            Accessible.role: Accessible.ListItem
            Accessible.name: row.modelData.isGroup
                ? qsTr("%1, group of %2 processes, %3").arg(row.modelData.name)
                      .arg(row.modelData.childCount)
                      .arg(win.expandedGroups[row.modelData.groupKey]
                           ? qsTr("expanded") : qsTr("collapsed"))
                : row.modelData.pid !== undefined
                ? qsTr("%1, pid %2").arg(row.modelData.name)
                                    .arg(row.modelData.pid)
                : String(row.modelData.name)
            Accessible.selected: row.selected
            Accessible.description:
                (row.selected ? qsTr("Selected. ") : "")
                + win.tableColumns.filter(function(c) {
                      return c.key !== "name" }).map(function(c) {
                      return c.label + " "
                           + win.cellText(row.modelData, c.key) })
                  .join(", ")
            Accessible.onPressAction: win.selectRow(row.modelData)
            Rectangle { anchors.fill: parent; radius: 0
                color: row.selected
                       ? (rowArea.pressed || rowArea.containsMouse
                          ? Qt.lighter(Theme.accentFill, 1.12)
                          : Theme.accentFill)
                     : rowArea.pressed ? Theme.sidebarSelection
                     : rowArea.containsMouse ? Theme.hover
                     : row.index % 2 === 1 ? win.stripe
                       : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.fadeMs } } }
            Row { anchors.fill: parent
                Repeater { model: win.tableColumns
                    delegate: Item { id: cell; required property var modelData
                        width: win.columnWidth(cell.modelData,
                                               win.tableContentWidth(table.width))
                        property bool iconBroken: false
                        onModelDataChanged: iconBroken = false
                        height: row.height
                        GlassIcon { visible: cell.modelData.key === "name"
                                             && !!row.modelData.isGroup
                                    name: "chevron-right"
                                    width: 12; height: 12
                                    rotation: win.expandedGroups[row.modelData.groupKey] ? 90
                                        : (LayoutMirroring.enabled ? 180 : 0)
                                    color: row.selected ? Theme.accentInk
                                                        : Theme.muted
                                    anchors.left: parent.left
                                    anchors.leftMargin: 2
                                    anchors.verticalCenter: parent.verticalCenter }
                        Image { visible: cell.modelData.key === "name"
                                         && !!row.modelData.iconPath
                                         && !cell.iconBroken
                                onStatusChanged: if (status === Image.Error)
                                                     cell.iconBroken = true
                                source: Theme.fileUrl(row.modelData.iconPath)
                                width: 16; height: 16
                                sourceSize.width: 32; sourceSize.height: 32
                                fillMode: Image.PreserveAspectFit
                                anchors.left: parent.left
                                anchors.leftMargin: row.modelData.isChild ? 26 : 14
                                anchors.verticalCenter: parent.verticalCenter }
                        GlassIcon { visible: cell.modelData.key === "name"
                                             && (!row.modelData.iconPath
                                                 || cell.iconBroken)
                                    name: win.iconFor(row.modelData)
                                    width: 16; height: 16
                                    color: row.selected ? Theme.accentInk
                                                        : Theme.muted
                                    anchors.left: parent.left
                                    anchors.leftMargin: row.modelData.isChild ? 26 : 14
                                    anchors.verticalCenter: parent.verticalCenter }
                        Text { textFormat: Text.PlainText; anchors.verticalCenter: parent.verticalCenter
                               anchors.right: cell.modelData.num ? parent.right : undefined
                               anchors.rightMargin: cell.modelData.num ? 12 : 0
                               anchors.left: cell.modelData.num ? undefined : parent.left
                               anchors.leftMargin: cell.modelData.num ? 0
                                   : cell.modelData.key === "name"
                                     ? (row.modelData.isChild ? 48 : 36) : 12
                               width: Math.max(0, parent.width
                                   - (cell.modelData.num ? 24
                                      : cell.modelData.key === "name"
                                        ? (row.modelData.isChild ? 56 : 44)
                                        : 20))
                               elide: Text.ElideRight
                               horizontalAlignment: cell.modelData.num
                                                    ? Text.AlignRight : Text.AlignLeft
                               text: win.cellText(row.modelData, cell.modelData.key)
                               color: row.selected ? Theme.accentInk
                                      : cell.modelData.key === "name"
                                      ? Theme.text : Theme.muted
                               font.family: cell.modelData.num ? Theme.monoFont
                                                               : Theme.font
                               font.pixelSize: Theme.fontSize } } } }
            MouseArea { visible: !!row.modelData.isGroup; z: 2
                        width: 22; height: parent.height
                        anchors.left: parent.left
                        onClicked: win.toggleGroup(row.modelData.groupKey) }
            MouseArea { id: rowArea; anchors.fill: parent; z: -1
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                        onDoubleClicked: function(mouse) {
                            if (mouse.button !== Qt.LeftButton) return
                            win.selectRow(row.modelData)
                            win.inspectSelected() }
                        onClicked: function(mouse) {
                            win.selectRow(row.modelData)
                            table.forceActiveFocus()
                            if (mouse.button === Qt.RightButton
                                    && win.tab !== "network") {
                                var p = rowArea.mapToItem(null, mouse.x, mouse.y)
                                rowMenu.openAt(p.x, p.y) } } } }
    }
    Rectangle { id: tableThumb; z: 3; width: 5; radius: 2.5
        anchors.right: table.right; anchors.rightMargin: 2
        visible: table.contentHeight > table.height + 1
        opacity: table.moving || thumbArea.containsMouse
                 || thumbArea.pressed ? 0.85 : 0.30
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
        color: Theme.muted
        height: Math.max(36, table.height * table.height
                              / Math.max(1, table.contentHeight))
        y: table.y + (table.height - height)
           * Math.max(0, Math.min(1, table.contentY
               / Math.max(1, table.contentHeight - table.height)))
        MouseArea { id: thumbArea; anchors.fill: parent
                    anchors.leftMargin: -6; anchors.rightMargin: -2
                    hoverEnabled: true
                    drag.target: tableThumb; drag.axis: Drag.YAxis
                    drag.minimumY: table.y
                    drag.maximumY: table.y + table.height - tableThumb.height
                    onPositionChanged: if (pressed)
                        table.contentY = (tableThumb.y - table.y)
                            / Math.max(1, table.height - tableThumb.height)
                            * (table.contentHeight - table.height) } }
    EmptyState { visible: table.count === 0; anchors.centerIn: table; z: 1
                 icon: win.filter ? "search" : "monitor"
                 title: win.emptyTitle()
                 detail: win.emptyDetail() }

    Rectangle { anchors.fill: table; radius: Theme.radiusChip
                color: "transparent"
                border.color: Theme.focusRing; border.width: 1
                visible: table.activeFocus; z: 2 }
    // ---- Bottom centred stats card ----------------------------------
    // Left: first three figures (CPU: System / User / Idle).
    // Centre: CPU LOAD graph (per-tab history). Right: Threads /
    // Processes on CPU, the remaining figures on the other tabs.
    // Memory / Energy / Disk keep their detail as a quiet strip below.
    Rectangle { id: summary
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: statusBar.top; anchors.bottomMargin: 8
        width: Math.min(820, parent.width - 40)
        height: win.detailVisible ? 148 + detailStrip.height : 134
        radius: 12; color: Theme.grouped
        border.color: Theme.hairline; border.width: 1
        Behavior on height { NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.springMs
                                               easing.type: Easing.OutCubic } }
        Rectangle { anchors.top: parent.top; anchors.topMargin: 1
                    anchors.left: parent.left; anchors.right: parent.right
                    anchors.leftMargin: Theme.specularInset
                    anchors.rightMargin: Theme.specularInset
                    height: 1; color: Theme.specular; opacity: 0.55 }
        Column { anchors.fill: parent; anchors.margins: 18; spacing: 12
            Row { id: cardRow; width: parent.width
                  height: win.detailVisible ? 104 : 112; spacing: 18
                Column { id: leftStats
                         width: Math.min(196, cardRow.width * 0.26)
                         anchors.verticalCenter: parent.verticalCenter
                    Repeater { model: win.stats().slice(0, 3)
                        delegate: StatRow { required property var modelData
                            width: leftStats.width
                            label: modelData.l; value: modelData.v } } }
                Rectangle { width: 1; height: parent.height - 16
                            anchors.verticalCenter: parent.verticalCenter
                            color: Theme.separator }
                Column { width: Math.max(160, cardRow.width - leftStats.width
                                         - rightStats.width - 18 * 4 - 2)
                         anchors.verticalCenter: parent.verticalCenter
                         spacing: 5
                    Item { width: parent.width; height: 18
                        Text { textFormat: Text.PlainText; anchors.left: parent.left
                               anchors.verticalCenter: parent.verticalCenter
                               text: win.graphCaption(); color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               font.weight: Font.DemiBold
                               font.letterSpacing: 0.8 }
                        Text { textFormat: Text.PlainText; anchors.right: parent.right
                               anchors.verticalCenter: parent.verticalCenter
                               width: Math.max(80, parent.width - 118)
                               horizontalAlignment: Text.AlignRight
                               text: win.graphValue(); color: Theme.text
                               font.family: Theme.monoFont
                               font.pixelSize: Theme.callout
                               elide: Text.ElideRight } }
                    Canvas { id: graph; width: parent.width; height: 64
                        Accessible.role: Accessible.StaticText // Accessible.Image is Qt 6.5+; undefined on 6.4
                        Accessible.name: win.graphCaption()
                        Accessible.description: win.graphValue()
                            + qsTr(", last %1 minutes")
                                .arg(Math.round(60 * win.updateInterval / 60000 * 10) / 10)
                        onWidthChanged: requestPaint()
                        Connections { target: Mon; function onChanged() { graph.requestPaint() } }
                        Connections { target: win; function onTabChanged() { graph.requestPaint() } }
                        onPaint: {
                            var ctx = getContext("2d"); ctx.clearRect(0, 0, width, height)
                            ctx.strokeStyle = Theme.separator; ctx.lineWidth = 1
                            for (var g = 1; g < 4; g++) { ctx.beginPath()
                                ctx.moveTo(0, height * g / 4); ctx.lineTo(width, height * g / 4)
                                ctx.stroke() }
                            var h = win.graphData()
                            if (h.length < 1) return
                            if (h.length === 1) {
                                // One sample: a dot at the right edge
                                // at its value, never an empty graph
                                // under a live % figure.
                                var mv1 = (win.tab === "disk" || win.tab === "network")
                                    ? Math.max(1, h[0]) * 1.15 : 100
                                var y1 = height - 3 - (height - 8)
                                         * Math.min(mv1, h[0]) / mv1
                                ctx.beginPath()
                                ctx.arc(width - 3, y1, 3, 0, Math.PI * 2)
                                ctx.fillStyle = Theme.accentText; ctx.fill()
                                return
                            }
                            var maxV = (win.tab === "disk" || win.tab === "network")
                                ? Math.max.apply(null, h.concat([1])) * 1.15 : 100
                            // Latest sample pinned to the right edge; the
                            // 2-minute window fills in from there.
                            var step = width / 59
                            function px(i) { return width - (h.length - 1 - i) * step }
                            function py(v) { return height - 3
                                - (height - 8) * Math.min(maxV, v) / maxV }
                            ctx.beginPath()
                            for (var i = 0; i < h.length; i++)
                                i === 0 ? ctx.moveTo(px(i), py(h[i]))
                                        : ctx.lineTo(px(i), py(h[i]))
                            ctx.strokeStyle = Theme.accentText; ctx.lineWidth = 2.5
                            ctx.lineJoin = "round"; ctx.stroke()
                            ctx.lineTo(px(h.length - 1), height)
                            ctx.lineTo(px(0), height); ctx.closePath()
                            ctx.fillStyle = Qt.rgba(Theme.accent.r, Theme.accent.g,
                                                    Theme.accent.b,
                                                    Theme.increaseContrast ? 0.34 : 0.20); ctx.fill()
                            ctx.beginPath()
                            ctx.arc(px(h.length - 1), py(h[h.length - 1]),
                                    3, 0, Math.PI * 2)
                            ctx.fillStyle = Theme.accentText; ctx.fill() } }
                    Item { width: parent.width; height: 18
                        Text { textFormat: Text.PlainText; anchors.left: parent.left
                               anchors.verticalCenter: parent.verticalCenter
                               width: parent.width
                                      - (coreRow.visible ? coreRow.width + 12 : 0)
                               elide: Text.ElideRight
                               text: !refreshTimer.running
                                     ? qsTr("Paused")
                                     : (win.tab === "disk" || win.tab === "network"
                                     ? qsTr("Last %1 min · auto-scaled")
                                     : qsTr("Last %1 min · 0–100%"))
                                     .arg(Math.round(60 * win.updateInterval / 60000 * 10) / 10)
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead }
                        // Per-core load as quiet mini bars (CPU tab).
                        Row { id: coreRow; visible: win.tab === "cpu"
                              anchors.right: parent.right
                              anchors.bottom: parent.bottom; spacing: 3
                            Repeater { model: Mon.perCore.slice(0, 48)
                                delegate: Item { id: coreBar
                                    required property var modelData
                                    required property int index
                                    Accessible.role: Accessible.StaticText
                                    Accessible.name: qsTr("Core %1, %2%")
                                        .arg(coreBar.index + 1)
                                        .arg(Math.round(coreBar.modelData.percent))
                                    width: Math.max(2, Math.min(5,
                                        Math.floor(190 / Math.max(1, Math.min(48, Mon.perCore.length))) - 3))
                                    height: 18
                                    Rectangle { anchors.bottom: parent.bottom
                                                width: parent.width; height: parent.height
                                                radius: 2; color: Theme.off; opacity: 0.5 }
                                    Rectangle { anchors.bottom: parent.bottom
                                                width: parent.width; radius: 2
                                                color: Theme.accent // fill
                                                height: coreBar.modelData.percent > 0
                                                    ? Math.max(2, parent.height
                                                      * Math.min(1, coreBar.modelData.percent / 100))
                                                    : 0
                                                Behavior on height {
                                                    NumberAnimation {
                                                        duration: Theme.reduceMotion ? 0 : Theme.springMs
                                                        easing.type: Easing.OutCubic } } } } } } } }
                Rectangle { width: 1; height: parent.height - 16
                            anchors.verticalCenter: parent.verticalCenter
                            color: Theme.separator }
                Column { id: rightStats
                         width: Math.min(244, cardRow.width * 0.32)
                         anchors.verticalCenter: parent.verticalCenter
                    // CPU: Threads / Processes lead, load + uptime follow.
                    StatRow { shown: win.tab === "cpu"; width: rightStats.width; strong: true
                              label: qsTr("Threads"); value: String(Mon.threadCount) }
                    StatRow { shown: win.tab === "cpu"; width: rightStats.width; strong: true
                              label: qsTr("Processes"); value: String(Mon.processCount) }
                    StatRow { shown: win.tab === "cpu"; width: 244
                              label: qsTr("Load Average"); value: Mon.loadAverage }
                    StatRow { shown: win.tab === "cpu"; width: 244
                              label: qsTr("Uptime"); value: Mon.uptime }
                    Repeater { model: win.tab === "cpu" ? [] : win.stats().slice(3)
                        delegate: StatRow { required property var modelData
                            width: rightStats.width
                            label: modelData.l; value: modelData.v } } } }
            // ---- Detail strip: memory breakdown / energy / volumes --
            Rectangle { visible: win.detailVisible; width: parent.width
                        height: 1; color: Theme.separator }
            // Scrollable: many volumes / sensors / breakdown rows
            // used to clip past the cap with no way to reach them.
            Item { visible: win.detailVisible; width: parent.width
                   height: Math.min(win.tab === "memory" ? 92 : 124,
                                    detailContent.implicitHeight)
            Flickable { id: detailStrip
                   anchors.fill: parent; clip: true
                   contentWidth: width
                   contentHeight: detailContent.implicitHeight
                   boundsBehavior: Flickable.StopAtBounds
                   activeFocusOnTab: contentHeight > height
                   Accessible.role: Accessible.Grouping
                   Accessible.name: qsTr("Details")
                   Accessible.description: contentHeight > height
                       ? qsTr("Arrow keys scroll the details.") : ""
                   Keys.onUpPressed: contentY = Math.max(0, contentY - 36)
                   Keys.onDownPressed: contentY = Math.min(
                       Math.max(0, contentHeight - height), contentY + 36)
                   Keys.onPressed: function(event) {
                       var maxY = Math.max(0, contentHeight - height)
                       if (event.key === Qt.Key_PageDown)
                           contentY = Math.min(maxY, contentY + height)
                       else if (event.key === Qt.Key_PageUp)
                           contentY = Math.max(0, contentY - height)
                       else if (event.key === Qt.Key_Home) contentY = 0
                       else if (event.key === Qt.Key_End) contentY = maxY
                       else return
                       event.accepted = true }
                Item { id: detailContent; width: detailStrip.width
                       height: implicitHeight
                       implicitHeight: win.tab === "memory"
                           ? memFlow.implicitHeight
                           : win.tab === "energy"
                             ? Math.max(46, thermalFlow.implicitHeight,
                                        energyText.implicitHeight)
                             : Math.max(diskFlow.implicitHeight, 20)
                Flow { id: memFlow; visible: win.tab === "memory"
                       anchors.left: parent.left; anchors.right: parent.right
                       anchors.top: parent.top
                       spacing: 18
                    Repeater { model: Mon.memBreakdown
                        delegate: Row { id: memRow; required property var modelData
                            spacing: 8
                            Text { textFormat: Text.PlainText; text: memRow.modelData.label; width: 108
                                   color: Theme.muted; font.family: Theme.font
                                   font.pixelSize: Theme.callout
                                   elide: Text.ElideRight
                                   anchors.verticalCenter: parent.verticalCenter }
                            Rectangle { width: 72; height: 6; radius: 3; color: Theme.off
                                        anchors.verticalCenter: parent.verticalCenter
                                Rectangle { height: parent.height; radius: 3
                                            color: Theme.accent // fill
                                    width: parent.width * Math.min(1, memRow.modelData.kb
                                        / Math.max(1, Mon.memBreakdown[0].kb))
                                    Behavior on width { NumberAnimation {
                                        duration: Theme.reduceMotion ? 0 : Theme.springMs
                                        easing.type: Easing.OutCubic } } } }
                            Text { textFormat: Text.PlainText; text: memRow.modelData.value; color: Theme.text
                                   font.family: Theme.monoFont
                                   font.pixelSize: Theme.callout
                                   anchors.verticalCenter: parent.verticalCenter } } }
                    // PSI pressure: footer slot went to the mac
                    // figures, the real Linux figure stays visible.
                    Row { spacing: 8
                        Text { textFormat: Text.PlainText; text: qsTr("Pressure"); width: 108
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.callout
                               elide: Text.ElideRight
                               anchors.verticalCenter: parent.verticalCenter }
                        Item { width: 72; height: 6
                               anchors.verticalCenter: parent.verticalCenter }
                        Text { textFormat: Text.PlainText; text: win.pressureText(); color: Theme.text
                               font.family: Theme.monoFont
                               font.pixelSize: Theme.callout
                               anchors.verticalCenter: parent.verticalCenter } } }
                Row { visible: win.tab === "energy"; width: parent.width
                      height: Math.max(46, thermalFlow.implicitHeight,
                                       energyText.implicitHeight)
                      spacing: 16
                    Rectangle { visible: Mon.batteryPresent; width: 170
                                height: 8; radius: 4; color: Theme.off
                                anchors.verticalCenter: parent.verticalCenter
                        Rectangle { height: parent.height; radius: 4
                                    color: Mon.batteryPercent <= 20
                                           ? Theme.dangerFill : Theme.accent
                                    width: parent.width
                                           * Math.max(0, Mon.batteryPercent) / 100
                                    Behavior on width { NumberAnimation {
                                        duration: Theme.reduceMotion ? 0 : Theme.springMs
                                        easing.type: Easing.OutCubic } } } }
                    Text { textFormat: Text.PlainText; id: energyText
                           width: Math.min(Mon.batteryPresent ? 330 : 460,
                                           parent.width * 0.44)
                           anchors.verticalCenter: parent.verticalCenter
                           wrapMode: Text.Wrap; maximumLineCount: 2
                           elide: Text.ElideRight
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout; lineHeight: 1.25
                           text: Mon.batteryPresent ? Mon.batteryDetail
                               : qsTr("No battery or thermal sensors are reported on this machine. Energy per process is shown as CPU time.") }
                    Flow { id: thermalFlow
                           width: Math.max(110, parent.width - energyText.width
                                           - (Mon.batteryPresent ? 202 : 32))
                           anchors.verticalCenter: parent.verticalCenter
                           spacing: 14
                        Repeater { model: Mon.thermals
                            delegate: Row { id: thRow; required property var modelData
                                spacing: 6
                                Text { textFormat: Text.PlainText; text: thRow.modelData.name; color: Theme.muted
                                       width: Math.min(implicitWidth, 150)
                                       elide: Text.ElideRight
                                       font.family: Theme.font
                                       font.pixelSize: Theme.callout }
                                Text { textFormat: Text.PlainText; text: thRow.modelData.temp; color: Theme.text
                                       font.family: Theme.monoFont
                                       font.pixelSize: Theme.callout } } } } }
                Flow { id: diskFlow; visible: win.tab === "disk"
                       anchors.left: parent.left; anchors.right: parent.right
                       anchors.top: parent.top; spacing: 20
                    Repeater { model: Mon.volumes
                        delegate: Column { id: volRow; required property var modelData
                            width: Math.min(262, diskFlow.width); spacing: 4
                            Row { width: parent.width; spacing: 8
                                Text { textFormat: Text.PlainText; id: volMount
                                       text: volRow.modelData.mount; color: Theme.text
                                       width: Math.min(implicitWidth, 104)
                                       elide: Text.ElideMiddle
                                       font.family: Theme.font
                                       font.pixelSize: Theme.callout
                                       font.weight: Font.DemiBold }
                                Text { textFormat: Text.PlainText; width: parent.width - volMount.width - 8
                                       elide: Text.ElideRight
                                       text: qsTr("%1 of %2 · %3 free")
                                            .arg(volRow.modelData.used)
                                            .arg(volRow.modelData.total)
                                            .arg(volRow.modelData.avail)
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.callout } }
                            Rectangle { width: parent.width; height: 6; radius: 3
                                        color: Theme.off
                                Rectangle { height: parent.height; radius: 3
                                            color: volRow.modelData.percent > 90
                                                   ? Theme.dangerFill : Theme.accent
                                            width: parent.width * Math.min(1,
                                                   volRow.modelData.percent / 100)
                                            Behavior on width {
                                                NumberAnimation {
                                                    duration: Theme.reduceMotion ? 0 : Theme.springMs
                                                    easing.type: Easing.OutCubic } } } } } } }
                Text { textFormat: Text.PlainText; visible: win.tab === "disk" && Mon.volumes.length === 0
                       anchors.verticalCenter: parent.verticalCenter
                       text: qsTr("No mounted volumes reported.")
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.callout } }
                }
            Rectangle { anchors.fill: parent; radius: Theme.radiusChip
                        color: "transparent"
                        border.width: 1; border.color: Theme.focusRing
                        visible: detailStrip.activeFocus }
            Rectangle { width: 4; radius: 2; color: Theme.muted; opacity: 0.45
                        anchors.right: parent.right; anchors.rightMargin: 2
                        visible: detailStrip.contentHeight > detailStrip.height + 1
                        height: Math.max(24, detailStrip.height * detailStrip.height
                                         / Math.max(1, detailStrip.contentHeight))
                        y: (detailStrip.height - height)
                           * detailStrip.contentY
                           / Math.max(1, detailStrip.contentHeight
                                         - detailStrip.height) }
            }
        }
    }
    Item { id: statusBar; anchors.left: parent.left; anchors.right: parent.right
           anchors.bottom: parent.bottom; height: 36
        Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 20
               anchors.right: parent.right
               anchors.rightMargin: forceQuitBtn.visible
                                     ? forceQuitBtn.width + 32 : 20
               anchors.verticalCenter: parent.verticalCenter
               elide: Text.ElideRight
               text: (win.updatesPaused ? qsTr("Updates paused")
                      : Mon.status ? Mon.status
                      : win.selectedIsGroup
                        ? qsTr("Selected: %1 (%2 processes) — expand to act on one")
                              .arg(win.selectedName).arg(win.selectedChildCount)
                      : win.selectedPid > 0
                        ? qsTr("Selected: %1 (pid %2)").arg(win.selectedName).arg(win.selectedPid)
                        : win.tab === "network"
                          ? qsTr("Per-interface figures — per-process network is not available on this system")
                          : "")
                      + (win.updatesPaused && Mon.status
                         ? " · " + Mon.status : "")
               Accessible.role: Accessible.AlertMessage
               Accessible.name: text
               color: /^(refused|could not)/.test(Mon.status)
                      ? Theme.dangerText : Theme.muted
               font.family: Theme.font
               font.pixelSize: Theme.callout }
        GlassButton { id: forceQuitBtn
                      anchors.right: parent.right; anchors.rightMargin: 20
                      anchors.verticalCenter: parent.verticalCenter
                      visible: win.canAct
                      label: qsTr("Force Quit"); danger: true
                      onClicked: { quitAlert.force = true
                                   quitAlert.open() } } }

    // macOS Window > CPU History: small floating palette that stays
    // above other windows, live graph + current load (wieslawsoltes/
    // ActivityMonitor layout reference; original QML).
    Window { id: cpuHistoryWin
        title: qsTr("CPU History"); width: 320; height: 150
        minimumWidth: 240; minimumHeight: 120
        flags: Qt.Tool | Qt.WindowStaysOnTopHint
        color: Theme.content
        Column { anchors.fill: parent; anchors.margins: 14; spacing: 6
            // No anchors.right on the % Text: illegal inside Row
            // ("Row will not function"). Width subtraction + AlignRight
            // right-aligns it, same idiom as the disk volume row.
            Row { width: parent.width
                Text { textFormat: Text.PlainText; id: cpuLoadTitle; text: qsTr("CPU LOAD"); color: Theme.muted
                       font.family: Theme.font; font.pixelSize: Theme.subhead
                       font.weight: Font.DemiBold; font.letterSpacing: 0.8 }
                Text { textFormat: Text.PlainText; width: parent.width - cpuLoadTitle.implicitWidth
                       horizontalAlignment: Text.AlignRight
                       text: Mon.cpuReady ? Mon.cpuPercent.toFixed(0) + "%" : "0%"
                       color: Theme.text; font.family: Theme.monoFont
                       font.pixelSize: Theme.callout } }
            Canvas { id: cpuHistGraph; width: parent.width
                     height: parent.height - 52
                Accessible.role: Accessible.StaticText // Accessible.Image is Qt 6.5+; undefined on 6.4
                Accessible.name: qsTr("CPU History")
                Accessible.description: (Mon.cpuReady
                    ? Mon.cpuPercent.toFixed(0) + "%" : "0%")
                    + " · " + win.historyCaption()
                onWidthChanged: requestPaint()
                Connections { target: Mon; function onChanged() { cpuHistGraph.requestPaint() } }
                onPaint: {
                    var ctx = getContext("2d"); ctx.clearRect(0, 0, width, height)
                    ctx.strokeStyle = Theme.separator; ctx.lineWidth = 1
                    for (var g = 1; g < 4; g++) { ctx.beginPath()
                        ctx.moveTo(0, height * g / 4); ctx.lineTo(width, height * g / 4)
                        ctx.stroke() }
                    var h = Mon.cpuHistory
                    if (h.length < 1) return
                    if (h.length === 1) {
                        ctx.beginPath()
                        ctx.arc(width - 3,
                                height - 3 - (height - 8)
                                    * Math.min(100, h[0]) / 100,
                                3, 0, Math.PI * 2)
                        ctx.fillStyle = Theme.accentText; ctx.fill()
                        return
                    }
                    var step = width / 59
                    function px(i) { return width - (h.length - 1 - i) * step }
                    function py(v) { return height - 3 - (height - 8) * Math.min(100, v) / 100 }
                    ctx.beginPath()
                    for (var i = 0; i < h.length; i++)
                        i === 0 ? ctx.moveTo(px(i), py(h[i])) : ctx.lineTo(px(i), py(h[i]))
                    ctx.strokeStyle = Theme.accentText; ctx.lineWidth = 2.5
                    ctx.lineJoin = "round"; ctx.stroke()
                    ctx.lineTo(px(h.length - 1), height); ctx.lineTo(px(0), height)
                    ctx.closePath()
                    ctx.fillStyle = Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b,
                                            Theme.increaseContrast ? 0.30 : 0.14)
                    ctx.fill() } }
            Text { textFormat: Text.PlainText; text: win.historyCaption(); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead } } }
}
