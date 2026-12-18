pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassMusic
// Music — macOS-first local library: sidebar (Songs / Albums / Artists /
// Favourites / Recently Added / real persisted Playlists), track table,
// album grid, Up Next queue and a now-playing bar. Honest limit, stated
// in the bar itself: QtMultimedia is not in this build, so Play opens
// the track in the system default player — there is no in-app progress,
// duration or volume to fake. Artist/title come from "Artist - Title"
// filenames, album from the folder; no tag reader, so no tags claimed.
GlassWindow {
    id: win
    width: 1120; height: 740; minimumWidth: 900; minimumHeight: 600; visible: true; title: qsTr("Music")
    color: "transparent" // Liquid Glass body from GlassWindow
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
    }

    property string view: "home"    // home|radio|store|allplaylists|songs|albums|artists|favourites|recent|playlist
    property string playlistName: ""
    property string albumFilter: ""
    property string artistFilter: ""
    property string query: ""
    property string selected: ""
    property string nowPath: ""     // last track opened in default player
    property var queue: []          // Up Next paths
    property bool showQueue: false
    property bool shuffle: false
    property bool repeat: false
    property string sortKey: ""      // "" = view order; title|artist|album|format|size
    property bool sortAscending: true
    property var history: []         // previously opened paths (Previous)
    // Cached derivations: bindings read these instead of recomputing
    // the lists in every sidebar row / title / grid binding.
    readonly property var currentTracks: win.viewTracks()
    readonly property var albumsCache: win.albumsList()
    readonly property var artistsCache: win.artistsList()
    readonly property var recentAlbums: win.recentAlbumsList()
    readonly property color musicRed: "#fa2d48"

    readonly property string viewTitle: {
        if (win.view === "home") return qsTr("Home")
        if (win.view === "radio") return qsTr("Radio")
        if (win.view === "store") return qsTr("Store")
        if (win.view === "allplaylists") return qsTr("All Playlists")
        if (win.view === "albums") return qsTr("Albums")
        if (win.view === "artists") return qsTr("Artists")
        if (win.view === "favourites") return qsTr("Favourites")
        if (win.view === "recent") return qsTr("Recently Added")
        if (win.view === "playlist") return win.playlistName
        if (win.albumFilter) return win.albumFilter
        if (win.artistFilter) return win.artistFilter
        return qsTr("Songs")
    }
    function trackByPath(path) {
        var t = Music.tracks
        for (var i = 0; i < t.length; i++) if (t[i].path === path) return t[i]
        return null
    }
    function viewTracks() {
        var dep = Music.tracks.length + Music.playlists.length
        var out
        if (win.view === "playlist") out = Music.playlistTracks(win.playlistName)
        else if (win.view === "favourites") out = Music.search("", true)
        else out = Music.search(win.query, false)
        if (win.view !== "playlist" && win.view !== "favourites"
                && win.query.length > 0) { /* search already applied */ }
        else if (win.query.length > 0) {
            var q = win.query.toLowerCase(), kept = []
            for (var i = 0; i < out.length; i++)
                if (out[i].title.toLowerCase().indexOf(q) >= 0
                        || out[i].artist.toLowerCase().indexOf(q) >= 0
                        || out[i].album.toLowerCase().indexOf(q) >= 0)
                    kept.push(out[i])
            out = kept
        }
        if (win.albumFilter)
            out = out.filter(function(t) { return t.album === win.albumFilter })
        if (win.artistFilter)
            out = out.filter(function(t) { return t.artist === win.artistFilter })
        if (win.view === "recent") {
            out = out.slice()
            out.sort(function(a, b) { return b.modifiedEpoch - a.modifiedEpoch })
            out = out.slice(0, 100)
        }
        if (win.sortKey.length > 0) {
            var key = win.sortKey, dir = win.sortAscending ? 1 : -1
            out = out.slice()
            out.sort(function(a, b) {
                var r
                if (key === "size") r = (a.sizeBytes || 0) - (b.sizeBytes || 0)
                else {
                    var av = String(a[key]).toLowerCase()
                    var bv = String(b[key]).toLowerCase()
                    r = av < bv ? -1 : (av > bv ? 1 : 0)
                }
                return r * dir
            })
        }
        return out
    }
    function albumsList() {
        var dep = Music.tracks.length
        var map = {}, order = []
        var t = Music.search(win.query, false)
        for (var i = 0; i < t.length; i++) {
            if (!map[t[i].album]) {
                map[t[i].album] = { name: t[i].album, artist: t[i].artist,
                                    count: 0, hue: win.hueFor(t[i].album) }
                order.push(t[i].album)
            }
            map[t[i].album].count++
            if (map[t[i].album].artist !== t[i].artist)
                map[t[i].album].artist = qsTr("Various Artists")
        }
        order.sort()
        return order.map(function(n) { return map[n] })
    }
    function recentAlbumsList() {
        var dep = Music.tracks.length
        var map = {}, order = []
        var t = Music.tracks
        for (var i = 0; i < t.length; i++) {
            if (!map[t[i].album]) {
                map[t[i].album] = { name: t[i].album, artist: t[i].artist,
                                    count: 0, newest: 0 }
                order.push(t[i].album)
            }
            map[t[i].album].count++
            if (t[i].modifiedEpoch > map[t[i].album].newest)
                map[t[i].album].newest = t[i].modifiedEpoch
            if (map[t[i].album].artist !== t[i].artist)
                map[t[i].album].artist = qsTr("Various Artists")
        }
        var out = order.map(function(n) { return map[n] })
        out.sort(function(a, b) { return b.newest - a.newest })
        return out.slice(0, 8)
    }
    function artistsList() {
        var dep = Music.tracks.length
        var map = {}, order = []
        var t = Music.search(win.query, false)
        for (var i = 0; i < t.length; i++) {
            if (!map[t[i].artist]) {
                map[t[i].artist] = { name: t[i].artist, count: 0, albums: {} }
                order.push(t[i].artist)
            }
            map[t[i].artist].count++
            map[t[i].artist].albums[t[i].album] = true
        }
        order.sort()
        return order.map(function(n) {
            return { name: n, count: map[n].count,
                     albumCount: Object.keys(map[n].albums).length,
                     hue: win.hueFor(n) }
        })
    }
    function hueFor(text) {
        var h = 0
        for (var i = 0; i < text.length; i++)
            h = (h * 31 + text.charCodeAt(i)) % 360
        return h / 360
    }
    function play(path, fromHistory) {
        if (!path) return
        if (Music.openExternally(path)) {
