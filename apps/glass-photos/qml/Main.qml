pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassPhotos
// Photos — macOS-first library: sidebar (Library / Favourites / Recents /
// real ~/Pictures subfolder albums with covers), justified grid (rows
// packed by each photo's real aspect ratio), viewer with filmstrip,
// info inspector and a real edit panel. Edits write a new "-edited"
// PNG, never overwrite; trash is the system trash. No seeded photos,
// no fake EXIF: every number shown comes from the file/header.
GlassWindow {
    id: win
    width: 1180; height: 760; minimumWidth: 900; minimumHeight: 600; visible: true; title: qsTr("Photos")
    color: "transparent" // Liquid Glass body from GlassWindow
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
        Photos.refresh()
    }

    // ---- state -------------------------------------------------------
    property string current: ""          // viewer path, "" = grid
    property string selected: ""         // grid selection
    property var meta: ({})
    property string query: ""
    property string sortMode: "name"     // name | date | size
    property real rowTarget: 190         // justified row height (zoom)
    property var rows: []                // [{height, tiles:[{item,w}]}]
    property real rowsHeight: 0
    property string panel: ""            // "" | "info" | "edit"
    property real zoomScale: 0           // 0 = fit
    property real adjBright: 0
    property real adjContrast: 0
    property real adjSaturation: 0
    property string trashPath: ""
    property string section: "library" // library|collections|favourites|recent|map|videos|screenshots|people|deleted|album
    property string browseMode: "all"  // years|months|all
    property bool sidebarOpen: true
    property bool slideshow: false
    readonly property var visibleCache: win.visibleItems()
    readonly property bool hasAlbums: {
        var a = Photos.albums
        for (var i = 0; i < a.length; i++)
            if (a[i].path.indexOf("/") === 0) return true
        return false
    }
    onCurrentChanged: {
        if (!win.current) {
            win.slideshow = false
            if (win.panel === "edit") win.panel = ""
        }
        else imgFade.restart()
    }
    Timer { id: stripTimer; interval: 30
            onTriggered: win.scrollStrip() }
    NumberAnimation { id: stripScroll; target: stripFlick
                      property: "contentX"; duration: Theme.springMs
                      easing.type: Easing.OutCubic }
    Timer { interval: 3000; repeat: true
            running: win.slideshow && win.current.length > 0
            onTriggered: win.step(1) }
    readonly property bool gridSection: !win.honestSection
        && win.section !== "collections"
    readonly property bool honestSection: win.section === "map" || win.section === "videos"
        || win.section === "people" || win.section === "deleted"
    function setSection(sec, album) {
        win.section = sec; win.current = ""
        if (album !== undefined) Photos.setAlbum(album)
        win.rebuildRows()
    }

    readonly property string albumName: {
        var list = Photos.albums
        for (var i = 0; i < list.length; i++)
            if (list[i].path === Photos.album) return list[i].name
        return qsTr("Photos")
    }
    function visibleItems() {
        var out = []
        var q = win.query.trim().toLowerCase()
        var items = Photos.items
        for (var i = 0; i < items.length; i++) {
            if (q.length > 0 && items[i].name.toLowerCase().indexOf(q) < 0)
                continue
            if (win.section === "screenshots"
                    && items[i].name.toLowerCase().indexOf("screenshot") < 0
                    && items[i].name.toLowerCase().indexOf("screen shot") < 0
                    && items[i].folder.toLowerCase().indexOf("screenshot") < 0)
                continue
            out.push(items[i])
        }
        if (win.browseMode !== "all" || win.sortMode === "date")
            out.sort(function(a, b) { return b.modifiedEpoch - a.modifiedEpoch })
        else if (win.sortMode === "size")
            out.sort(function(a, b) { return b.sizeKb - a.sizeKb })
        else
            out.sort(function(a, b) {
                return a.name.toLowerCase() < b.name.toLowerCase() ? -1 : 1 })
        return out
    }
    // Justified packing: fill each row until the natural height would
    // drop to the target, then scale the whole row to fit exactly.
    // Years/Months insert a real group header row and flush the
    // partial row at every group boundary (date order, newest first).
    function groupLabel(epoch) {
        var d = new Date(epoch * 1000)
        if (win.browseMode === "years") return String(d.getFullYear())
        var months = [qsTr("January"), qsTr("February"), qsTr("March"),
                      qsTr("April"), qsTr("May"), qsTr("June"), qsTr("July"),
                      qsTr("August"), qsTr("September"), qsTr("October"),
                      qsTr("November"), qsTr("December")]
        return months[d.getMonth()] + " " + d.getFullYear()
    }
    function rebuildRows() {
        var items = win.visibleItems()
        var avail = Math.max(200, gridArea.width - 40)
        var gap = 6
        var target = win.browseMode === "years"
                     ? Math.min(win.rowTarget, 150) : win.rowTarget
        var counts = {}
        if (win.browseMode !== "all")
            for (var c = 0; c < items.length; c++) {
                var gl = win.groupLabel(items[c].modifiedEpoch)
                counts[gl] = (counts[gl] || 0) + 1
            }
        var result = [], row = [], aspectSum = 0, y = 0, curGroup = null
        function flushRow() {
            if (row.length === 0) return
            var natural = (avail - gap * (row.length - 1)) / aspectSum
            var h = natural > target ? target : natural
            var tiles = []
            for (var j = 0; j < row.length; j++)
                tiles.push({ item: row[j], w: Math.floor(row[j].aspect * h) })
            result.push({ height: Math.round(h), tiles: tiles, y: y,
                          header: "", count: 0 })
            y += Math.round(h) + gap
            row = []; aspectSum = 0
        }
        for (var i = 0; i < items.length; i++) {
            if (win.browseMode !== "all") {
                var g = win.groupLabel(items[i].modifiedEpoch)
                if (g !== curGroup) {
                    flushRow()
                    if (result.length > 0) y += 14
                    var hh = win.browseMode === "years" ? 50 : 42
                    result.push({ height: hh, tiles: [], y: y,
                                  header: g, count: counts[g] })
                    y += hh + 2
                    curGroup = g
                }
            }
            row.push(items[i])
            aspectSum += items[i].aspect
            var natural2 = (avail - gap * (row.length - 1)) / aspectSum
            if (natural2 <= target) flushRow()
        }
        flushRow()
        win.rows = result
        win.rowsHeight = y
    }
    function openPhoto(path) {
        win.current = path
        win.selected = path
        win.meta = Photos.metadata(path)
        win.zoomScale = 0
