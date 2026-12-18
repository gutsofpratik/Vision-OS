pragma ComponentBehavior: Bound
import QtQuick
import QtQml
import QtQuick.Window
import GlassUI
import GlassActivityMonitor
// Activity Monitor — CPU / Memory / Energy / Disk / Network over honest
// system sources. Energy shows battery, adapter, frequency and thermals
// when the hardware reports them and says so when it does not; network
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
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
        Mon.refresh()
    }
    Timer { interval: 550; running: true; onTriggered: Mon.refresh() }
    Timer { id: refreshTimer; interval: 2000; running: true; repeat: true
            onTriggered: Mon.refresh() }

    property string tab: "cpu"
    property string filter: ""
    property string sortKey: "cpu"
    property bool sortAsc: false
    property int selectedPid: -1
    property string selectedName: ""
    property bool searchOpen: false
    property string viewFilter: "mine" // mine | all
    property var inspector: null
    readonly property bool detailVisible: win.tab === "memory"
                                        || win.tab === "energy"
                                        || win.tab === "disk"
    function setTab(id) {
        win.tab = id; win.selectedPid = -1
        win.sortKey = id === "memory" ? "rssKb" : id === "energy" ? "cpuTimeSec"
                    : id === "disk" ? "ioWriteKb" : id === "network" ? "rateKb" : "cpu"
        win.sortAsc = false
    }
    function columns() {
        if (win.tab === "network") return [
            { key: "name", label: qsTr("Interface"), w: 0 },
            { key: "rxRate", label: qsTr("Received /s"), w: 120, num: true },
            { key: "txRate", label: qsTr("Sent /s"), w: 120, num: true },
            { key: "rxTotal", label: qsTr("Received"), w: 120, num: true },
            { key: "txTotal", label: qsTr("Sent"), w: 120, num: true },
            { key: "packets", label: qsTr("Packets"), w: 170, num: true } ]
        var tail = [ { key: "user", label: qsTr("User"), w: 116 },
                     { key: "pid", label: qsTr("PID"), w: 72, num: true } ]
        if (win.tab === "memory") return [
            { key: "name", label: qsTr("Process Name"), w: 0 },
            { key: "rssKb", label: qsTr("Memory"), w: 110, num: true },
            { key: "memPercent", label: qsTr("% Memory"), w: 96, num: true },
            { key: "threads", label: qsTr("Threads"), w: 84, num: true } ].concat(tail)
        if (win.tab === "energy") return [
            { key: "name", label: qsTr("Process Name"), w: 0 },
            { key: "cpuTimeSec", label: qsTr("CPU Time"), w: 110, num: true },
            { key: "cpu", label: qsTr("% CPU"), w: 90, num: true },
            { key: "threads", label: qsTr("Threads"), w: 84, num: true } ].concat(tail)
        if (win.tab === "disk") return [
            { key: "name", label: qsTr("Process Name"), w: 0 },
            { key: "ioReadKb", label: qsTr("Bytes Read"), w: 120, num: true },
            { key: "ioWriteKb", label: qsTr("Bytes Written"), w: 130, num: true },
            { key: "ioRate", label: qsTr("I/O /s"), w: 110, num: true } ].concat(tail)
        return [
            { key: "name", label: qsTr("Process Name"), w: 0 },
            { key: "cpu", label: qsTr("% CPU"), w: 90, num: true },
            { key: "cpuTimeSec", label: qsTr("CPU Time"), w: 110, num: true },
            { key: "threads", label: qsTr("Threads"), w: 84, num: true } ].concat(tail)
    }
    function cellText(p, key) {
        if (key === "name") return p.name + (p.state && p.state !== "S" && p.state !== "R"
                                            ? "  (" + p.state + ")" : "")
        if (key === "cpu") return Mon.cpuReady ? p.cpu.toFixed(1) : "…"
        if (key === "rssKb") return p.rss
        if (key === "memPercent") return p.memPercent.toFixed(1)
        if (key === "cpuTimeSec") return p.cpuTime
        if (key === "ioReadKb") return p.ioRead
        if (key === "ioWriteKb") return p.ioWrite
        return String(p[key] !== undefined ? p[key] : "")
    }
    function rows() {
        var list = Array.from(win.tab === "network" ? Mon.interfaces : Mon.processes)
        if (win.tab !== "network" && win.viewFilter === "mine")
            list = list.filter(function(p) { return p.uid === Mon.ownUid })
        if (win.filter) {
            var f = win.filter.toLowerCase()
            list = list.filter(function(p) {
                return String(p.name).toLowerCase().indexOf(f) >= 0
                    || String(p.user || "").toLowerCase().indexOf(f) >= 0
                    || String(p.pid || "") === f })
        }
        var k = win.sortKey, asc = win.sortAsc
        list.sort(function(a, b) {
            var va = a[k], vb = b[k]
            var c = (typeof va === "string") ? String(va).localeCompare(String(vb))
                                             : (va || 0) - (vb || 0)
            return asc ? c : -c })
        return list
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
            : (Mon.cpuReady ? Mon.cpuPercent.toFixed(0) + "%" : qsTr("sampling…"))
        return Mon.cpuReady ? Mon.cpuPercent.toFixed(0) + "%" : qsTr("sampling…")
    }
    function stats() {
        if (win.tab === "memory") return [
            { l: qsTr("Physical Memory"), v: Mon.memTotal },
            { l: qsTr("Memory Used"), v: Mon.memUsed },
            { l: qsTr("Swap Used"), v: Mon.swapUsed },
            { l: qsTr("Pressure"), v: Mon.memPressure },
            { l: qsTr("Processes"), v: String(Mon.processCount) },
            { l: qsTr("Threads"), v: String(Mon.threadCount) } ]
        if (win.tab === "energy") return [
