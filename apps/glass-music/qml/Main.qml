pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassMusic
// Music — macOS-first local library: sidebar (Songs / Albums / Artists /
// Genres / Composers / Favourites / Recently Added / real persisted
// Playlists), track table,
// album grid, Up Next queue and a now-playing bar. Playback is real
// and in-app (QtMultimedia QMediaPlayer/QAudioOutput in the backend,
// which also publishes MPRIS): queue/context advance, seek, volume.
// Title/artist/album come from the embedded tags the backend reads
// at scan time, each field falling back to the "Artist - Title"
// filename / containing folder when the tag is absent or corrupt;
// the playing track's player-reported tags still win when present.
// No audio device / undecodable file is stated in the bar, with
// Open in Default Player as the explicit fallback.
// Lyrics (button / Ctrl+L): sidecar .lrc or embedded tags
// (ID3/FLAC/Ogg/Opus/MP4/WAV) from the backend, synced lines
// highlight and auto-scroll,
// click a synced line to seek; no lyrics is stated, never invented.
// Genres / Composers group the embedded genre/composer tags the
// backend reads at scan time (ID3/FLAC/Ogg/Opus/MP4/WAV);
// untagged tracks stay out of those views and the empty state says where tags come from.
// The library scan runs off the UI thread: the sidebar shows a
// running count (no invented percentage -- the total is unknown
// until the walk ends) with a cancel button; cancelling keeps the
// previous library, and results publish all at once on completion.
GlassWindow {
    id: win
    // True when no control holds keyboard focus (root item / no
    // Accessible role), so bare-key shortcuts may fire; a focused
    // button/field/segmented owns Space/Return/arrows instead
    // (Shortcut otherwise wins over the focused item's Keys).
    function focusIsBare() { return win.roleOf(win.activeFocusItem)
                                    === Accessible.NoRole }
    function roleOf(item: Item): int {
        // qmllint disable plugin
        return item ? item.Accessible.role : Accessible.NoRole
        // qmllint enable plugin
    }
    width: 1120; height: 740
    minimumWidth: win.mini ? 360 : 900
    minimumHeight: win.mini ? 220 : 600
    visible: true; title: qsTr("Music")
    color: "transparent" // Liquid Glass body from GlassWindow
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
    }

    property string view: "home"    // home|radio|store|allplaylists|songs|albums|artists|genres|composers|favourites|recent|playlist
    property string playlistName: ""
    property string albumFilter: ""
    // Albums are name + album artist (backend albumGroupKey): the
    // filter carries both, so opening one "Greatest Hits" never
    // mixes in another artist's.
    property string albumArtistFilter: ""
    property string artistFilter: ""
    property string genreFilter: ""
    property string composerFilter: ""
    property string query: ""
    property string selected: ""
    readonly property string nowPath: Music.currentPath
    readonly property var queue: Music.queue   // Up Next paths (backend)
    property bool showQueue: false
    property bool showLyrics: false
    property bool lyricsFollow: true
    readonly property int lyricsActive: Music.lyricsSynced
        ? Music.lyricsIndexAt(Music.positionMs) : -1
    readonly property bool shuffle: Music.shuffle
    readonly property bool repeat: Music.repeatOne
    property real seekDrag: -1      // 0..1 while dragging, else -1
    property string sortKey: ""      // "" = view order; title|artist|album|format|size
    property bool sortAscending: true
    // Mini player (macOS Window > Mini Player): same window shrunk
    // to artwork + transport; library state untouched, Esc or the
    // expand button returns to the exact previous size.
    property bool mini: false
    property int savedWidth: 1120
    property int savedHeight: 740
    function toggleMini() {
        if (!win.mini) {
            win.savedWidth = win.width; win.savedHeight = win.height
            win.showQueue = false; win.showLyrics = false
            win.mini = true
            win.width = 380; win.height = 220
        } else {
            win.mini = false
            win.width = Math.max(900, win.savedWidth)
            win.height = Math.max(600, win.savedHeight)
        }
    }
    function rateLabel(rate) {
        var t = rate.toFixed(2)
        while (t.endsWith("0")) t = t.slice(0, -1)
        if (t.endsWith(".")) t = t.slice(0, -1)
        return t + "×"
    }
    // Cached derivations: bindings read these instead of recomputing
    // the lists in every sidebar row / title / grid binding.
    readonly property var currentTracks: win.viewTracks()
    readonly property var albumsCache: win.albumsList()
    readonly property var artistsCache: win.artistsList()
    readonly property var genresCache: win.facetsList("genres")
    readonly property var composersCache: win.facetsList("composers")
    readonly property var recentAlbums: win.recentAlbumsList()
    readonly property color musicRed: Theme.dark ? "#fa2d48" : "#d7002e"

    readonly property string viewTitle: {
        if (win.view === "home") return qsTr("Home")
        if (win.view === "radio") return qsTr("Radio")
        if (win.view === "store") return qsTr("Store")
        if (win.view === "allplaylists") return qsTr("All Playlists")
        if (win.view === "albums") return qsTr("Albums")
        if (win.view === "artists") return qsTr("Artists")
        if (win.view === "genres") return qsTr("Genres")
        if (win.view === "composers") return qsTr("Composers")
        if (win.view === "favourites") return qsTr("Favourites")
        if (win.view === "recent") return qsTr("Recently Added")
        if (win.view === "playlist") return win.playlistName
        if (win.albumFilter) return win.albumFilter
        if (win.artistFilter) return win.artistFilter
        if (win.genreFilter) return win.genreFilter
        if (win.composerFilter) return win.composerFilter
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
                        || out[i].album.toLowerCase().indexOf(q) >= 0
                        || (out[i].albumArtist || "")
                               .toLowerCase().indexOf(q) >= 0
                        || (out[i].genre || "").toLowerCase().indexOf(q) >= 0
                        || (out[i].composer || "").toLowerCase().indexOf(q) >= 0)
                    kept.push(out[i])
            out = kept
        }
        if (win.albumFilter)
            out = out.filter(function(t) {
                return t.album === win.albumFilter
                    && (!win.albumArtistFilter
                        || (t.albumArtist || t.artist)
                               === win.albumArtistFilter) })
        if (win.artistFilter)
            out = out.filter(function(t) { return t.artist === win.artistFilter })
        // Case-insensitive: facetsList merges casing variants onto
        // the first-seen casing, so the filter must match them all.
        if (win.genreFilter)
            out = out.filter(function(t) {
                return win.hasValue(t.genres, win.genreFilter) })
        if (win.composerFilter)
            out = out.filter(function(t) {
                return win.hasValue(t.composers, win.composerFilter) })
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
    function hasValue(values, wanted) {
        var list = values || [], w = wanted.toLowerCase()
        for (var i = 0; i < list.length; i++)
            if (list[i].toLowerCase() === w) return true
        return false
    }
    // Albums group by name + album artist (Music.albumGroupKey,
    // src/albumgroup.h): same-named albums by different artists
    // are separate cards; a compilation under one album artist
    // ("Various Artists") is one card naming that artist, never
    // a guessed "Various Artists" from differing track artists.
    function albumsList() {
        var dep = Music.tracks.length
        var map = {}, order = []
        var t = Music.search(win.query, false)
        for (var i = 0; i < t.length; i++) {
            var aa = t[i].albumArtist || t[i].artist
            var key = Music.albumGroupKey(t[i].album, aa)
            if (!map[key]) {
                map[key] = { name: t[i].album, artist: aa,
                             albumArtist: aa, count: 0,
                             hue: win.hueFor(t[i].album + aa) }
                order.push(key)
            }
            map[key].count++
        }
        order.sort(function(a, b) {
            var an = map[a].name.toLowerCase()
            var bn = map[b].name.toLowerCase()
            if (an !== bn) return an < bn ? -1 : 1
            var aa2 = map[a].artist.toLowerCase()
            var ba = map[b].artist.toLowerCase()
            return aa2 < ba ? -1 : (aa2 > ba ? 1 : 0) })
        return order.map(function(n) { return map[n] })
    }
    function recentAlbumsList() {
        var dep = Music.tracks.length
        var map = {}, order = []
        var t = Music.tracks
        for (var i = 0; i < t.length; i++) {
            var aa = t[i].albumArtist || t[i].artist
            var key = Music.albumGroupKey(t[i].album, aa)
            if (!map[key]) {
                map[key] = { name: t[i].album, artist: aa,
                             albumArtist: aa, count: 0, newest: 0 }
                order.push(key)
            }
            map[key].count++
            if (t[i].modifiedEpoch > map[key].newest)
                map[key].newest = t[i].modifiedEpoch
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
            map[t[i].artist].albums[Music.albumGroupKey(
                t[i].album, t[i].albumArtist || t[i].artist)] = true
        }
        order.sort()
        return order.map(function(n) {
            return { name: n, count: map[n].count,
                     albumCount: Object.keys(map[n].albums).length,
                     hue: win.hueFor(n) }
        })
    }
    // Genres / Composers: one row per embedded-tag value (a track
    // with two genres counts in both). Untagged tracks never appear;
    // casing variants merge onto the first-seen casing.
    function facetsList(field) {
        var dep = Music.tracks.length
        var map = {}, order = []
        var t = Music.search(win.query, false)
        for (var i = 0; i < t.length; i++) {
            var values = t[i][field] || []
            for (var j = 0; j < values.length; j++) {
                var key = values[j].toLowerCase()
                if (!map[key]) {
                    map[key] = { name: values[j], count: 0, albums: {} }
                    order.push(key)
                }
                map[key].count++
                map[key].albums[Music.albumGroupKey(
                    t[i].album, t[i].albumArtist || t[i].artist)] = true
            }
        }
        order.sort(function(a, b) {
            return map[a].name.toLowerCase() < map[b].name.toLowerCase()
                   ? -1 : 1 })
        return order.map(function(k) {
            return { name: map[k].name, count: map[k].count,
                     albumCount: Object.keys(map[k].albums).length,
                     hue: win.hueFor(map[k].name) }
        })
    }
    function hueFor(text) {
        var h = 0
        for (var i = 0; i < text.length; i++)
            h = (h * 31 + text.charCodeAt(i)) % 360
        return h / 360
    }
    function play(path) {
        if (!path) return
        win.selected = path
        // Context = the visible list, so Next/end-of-track walk it
        // once Up Next is empty (backend owns queue/shuffle/repeat).
        Music.playTrack(path, win.currentTracks.map(
                            function(t) { return t.path }))
    }
    function togglePlay() {
        if (win.selected && win.selected !== win.nowPath)
            win.play(win.selected)
        else
            Music.togglePlayPause()
    }
    function fmtTime(ms) {
        if (!ms || ms <= 0) return "\u2014:\u2014"
        var total = Math.floor(ms / 1000)
        var m = Math.floor(total / 60), sec = total % 60
        return m + ":" + (sec < 10 ? "0" : "") + sec
    }
    function setView(v) {
        if (win.view !== v) viewFade.restart()
        win.view = v
        win.albumFilter = ""
        win.albumArtistFilter = ""
        win.artistFilter = ""
        win.genreFilter = ""
        win.composerFilter = ""
        if (v !== "playlist") win.playlistName = ""
    }

    SequentialAnimation {
        id: viewFade
        ParallelAnimation {
            NumberAnimation { target: mainArea; property: "opacity"
                              to: 0.35; duration: Theme.reduceMotion ? 0 : 70 }
            NumberAnimation { target: mainShift; property: "y"
                              to: 5; duration: Theme.reduceMotion ? 0 : 70 } }
        ParallelAnimation {
            NumberAnimation { target: mainArea; property: "opacity"
                              to: 1; duration: Theme.reduceMotion ? 0 : 180
                              easing.type: Easing.OutCubic }
            NumberAnimation { target: mainShift; property: "y"
                              to: 0; duration: Theme.reduceMotion ? 0 : 180
                              easing.type: Easing.OutCubic } }
    }
    function toggleSort(key) {
        if (win.sortKey === key) win.sortAscending = !win.sortAscending
        else { win.sortKey = key; win.sortAscending = true }
    }
    function moveSelection(dir) {
        var list = win.currentTracks
        if (list.length === 0) return
        var at = -1
        for (var i = 0; i < list.length; i++)
            if (list[i].path === win.selected) at = i
        var next = at < 0 ? (dir > 0 ? 0 : list.length - 1)
                          : Math.max(0, Math.min(list.length - 1, at + dir))
        win.selected = list[next].path
    }

    // ---- drawn icons -------------------------------------------------
    component Icon: Canvas {
        id: icon
        property string kind: ""
        property color stroke: Theme.text
        property bool filled: false
        width: 18; height: 18
        onKindChanged: requestPaint()
        onStrokeChanged: requestPaint()
        onFilledChanged: requestPaint()
        onPaint: {
            var c = getContext("2d")
            c.reset(); c.scale(width / 18, height / 18)
            c.strokeStyle = icon.stroke; c.fillStyle = icon.stroke
            c.lineWidth = 1.6; c.lineCap = "round"; c.lineJoin = "round"
            var k = icon.kind
            if (k === "note") {
                c.beginPath(); c.moveTo(7, 13.5); c.lineTo(7, 3.5)
                c.lineTo(14, 2.2); c.lineTo(14, 11.5); c.stroke()
                c.beginPath(); c.ellipse(4.8, 13.8, 2.4, 1.8, -0.3, 0, Math.PI * 2)
                c.fill()
                c.beginPath(); c.ellipse(11.8, 11.8, 2.4, 1.8, -0.3, 0, Math.PI * 2)
                c.fill()
            } else if (k === "disc") {
                c.beginPath(); c.arc(9, 9, 6.8, 0, Math.PI * 2); c.stroke()
                c.beginPath(); c.arc(9, 9, 2, 0, Math.PI * 2); c.stroke()
            } else if (k === "artist") { // person in a circle
                c.beginPath(); c.arc(9, 9, 6.8, 0, Math.PI * 2); c.stroke()
                c.beginPath(); c.arc(9, 7.4, 2.2, 0, Math.PI * 2); c.stroke()
                c.beginPath(); c.moveTo(4.6, 14.6)
                c.bezierCurveTo(5.6, 11.6, 12.4, 11.6, 13.4, 14.6); c.stroke()
            } else if (k === "heart") {
                c.beginPath(); c.moveTo(9, 15.5)
                c.bezierCurveTo(2.5, 11, 2, 7.5, 4, 5)
                c.bezierCurveTo(5.6, 3.2, 8.4, 3.6, 9, 5.4)
                c.bezierCurveTo(9.6, 3.6, 12.4, 3.2, 14, 5)
                c.bezierCurveTo(16, 7.5, 15.5, 11, 9, 15.5)
                c.closePath()
                if (icon.filled) c.fill(); else c.stroke()
            } else if (k === "clock") {
                c.beginPath(); c.arc(9, 9, 6.8, 0, Math.PI * 2); c.stroke()
                c.beginPath(); c.moveTo(9, 5.6); c.lineTo(9, 9)
                c.lineTo(12, 10.6); c.stroke()
            } else if (k === "list") {
                // Unrolled: Qt 6.4 qmlcachegen segfaults on indexed
                // loops inside inline components (see glass-photos).
                c.beginPath(); c.moveTo(6.5, 4.5); c.lineTo(15.5, 4.5); c.stroke()
                c.beginPath(); c.moveTo(6.5, 9); c.lineTo(15.5, 9); c.stroke()
                c.beginPath(); c.moveTo(6.5, 13.5); c.lineTo(15.5, 13.5); c.stroke()
                c.beginPath(); c.arc(3.6, 4.5, 1.1, 0, Math.PI * 2); c.fill()
                c.beginPath(); c.arc(3.6, 9, 1.1, 0, Math.PI * 2); c.fill()
                c.beginPath(); c.arc(3.6, 13.5, 1.1, 0, Math.PI * 2); c.fill()
            } else if (k === "play") {
                c.beginPath(); c.moveTo(6, 3.5); c.lineTo(14.5, 9)
                c.lineTo(6, 14.5); c.closePath(); c.fill()
            } else if (k === "pause") {
                c.fillRect(4.5, 3.5, 3.2, 11); c.fillRect(10.3, 3.5, 3.2, 11)
            } else if (k === "next" || k === "prev") {
                var d = k === "next" ? 1 : -1
                c.beginPath()
                c.moveTo(9 - 4.5 * d, 4); c.lineTo(9 + 2.5 * d, 9)
                c.lineTo(9 - 4.5 * d, 14); c.closePath(); c.fill()
                c.beginPath(); c.moveTo(9 + 4.5 * d, 4)
                c.lineTo(9 + 4.5 * d, 14); c.stroke()
            } else if (k === "plus") {
                c.beginPath(); c.moveTo(9, 3.5); c.lineTo(9, 14.5)
                c.moveTo(3.5, 9); c.lineTo(14.5, 9); c.stroke()
            } else if (k === "refresh") {
                c.beginPath(); c.arc(9, 9, 6, -0.4, Math.PI * 1.45); c.stroke()
                c.beginPath(); c.moveTo(15.4, 3.4); c.lineTo(15.2, 7.2)
                c.lineTo(11.6, 6.4); c.stroke()
            } else if (k === "queue") {
                c.beginPath(); c.moveTo(6.5, 4.5); c.lineTo(15.5, 4.5); c.stroke()
                c.beginPath(); c.moveTo(6.5, 9); c.lineTo(15.5, 9); c.stroke()
                c.beginPath(); c.arc(3.6, 4.5, 1.1, 0, Math.PI * 2); c.fill()
                c.beginPath(); c.arc(3.6, 9, 1.1, 0, Math.PI * 2); c.fill()
                c.beginPath(); c.moveTo(11, 12); c.lineTo(15.5, 14.2)
                c.lineTo(11, 16.4); c.closePath(); c.fill()
            } else if (k === "x") {
                c.beginPath(); c.moveTo(5, 5); c.lineTo(13, 13)
                c.moveTo(13, 5); c.lineTo(5, 13); c.stroke()
            } else if (k === "home") {
                c.beginPath(); c.moveTo(3, 9); c.lineTo(9, 3); c.lineTo(15, 9)
                c.moveTo(5, 7.5); c.lineTo(5, 15); c.lineTo(13, 15); c.lineTo(13, 7.5)
                c.stroke()
            } else if (k === "radio") {
                c.beginPath(); c.arc(9, 9, 1.6, 0, Math.PI * 2); c.fill()
                c.beginPath(); c.arc(9, 9, 4.4, -0.8, 0.8); c.stroke()
                c.beginPath(); c.arc(9, 9, 4.4, Math.PI - 0.8, Math.PI + 0.8); c.stroke()
                c.beginPath(); c.arc(9, 9, 7.2, -0.8, 0.8); c.stroke()
                c.beginPath(); c.arc(9, 9, 7.2, Math.PI - 0.8, Math.PI + 0.8); c.stroke()
            } else if (k === "store") {
                c.beginPath(); c.moveTo(4, 6); c.lineTo(5, 15); c.lineTo(13, 15)
                c.lineTo(14, 6); c.closePath(); c.stroke()
                c.beginPath(); c.arc(9, 6, 2.6, Math.PI, Math.PI * 2); c.stroke()
            } else if (k === "search") {
                c.beginPath(); c.arc(8, 8, 5, 0, Math.PI * 2); c.stroke()
                c.beginPath(); c.moveTo(11.8, 11.8); c.lineTo(15.5, 15.5); c.stroke()
            } else if (k === "shuffle") {
                c.beginPath(); c.moveTo(2.5, 5); c.bezierCurveTo(7, 5, 11, 13, 15.5, 13)
                c.moveTo(2.5, 13); c.bezierCurveTo(7, 13, 11, 5, 15.5, 5); c.stroke()
                c.beginPath(); c.moveTo(13, 2.8); c.lineTo(15.8, 5); c.lineTo(13, 7.2)
                c.moveTo(13, 10.8); c.lineTo(15.8, 13); c.lineTo(13, 15.2); c.stroke()
            } else if (k === "repeat") {
                c.beginPath(); c.moveTo(4, 7); c.lineTo(13, 7); c.lineTo(11, 4.8)
                c.moveTo(14, 11); c.lineTo(5, 11); c.lineTo(7, 13.2); c.stroke()
                c.beginPath(); c.moveTo(13, 7); c.lineTo(13, 9.5)
                c.moveTo(5, 11); c.lineTo(5, 8.5); c.stroke()
            } else if (k === "lyrics") {
                c.beginPath(); c.strokeRect(3, 4, 12, 9)
                c.moveTo(6, 7.5); c.lineTo(12, 7.5); c.moveTo(6, 10.5); c.lineTo(10, 10.5)
                c.moveTo(7, 13); c.lineTo(5.5, 15.5); c.lineTo(10, 13); c.stroke()
            } else if (k === "volume") {
                c.beginPath(); c.moveTo(3, 7.5); c.lineTo(6, 7.5); c.lineTo(10.5, 4)
                c.lineTo(10.5, 14); c.lineTo(6, 10.5); c.lineTo(3, 10.5); c.closePath(); c.stroke()
                c.beginPath(); c.arc(11, 9, 3.4, -0.9, 0.9); c.stroke()
                c.beginPath(); c.arc(11, 9, 6, -0.9, 0.9); c.stroke()
            } else if (k === "mute") {
                c.beginPath(); c.moveTo(3, 7.5); c.lineTo(6, 7.5); c.lineTo(10.5, 4)
                c.lineTo(10.5, 14); c.lineTo(6, 10.5); c.lineTo(3, 10.5); c.closePath(); c.stroke()
                c.beginPath(); c.moveTo(12.5, 7); c.lineTo(15.5, 11)
                c.moveTo(15.5, 7); c.lineTo(12.5, 11); c.stroke()
            } else if (k === "person") {
                c.beginPath(); c.arc(9, 6.5, 3, 0, Math.PI * 2); c.stroke()
                c.beginPath(); c.moveTo(3.5, 15.5)
                c.bezierCurveTo(4.5, 11.5, 13.5, 11.5, 14.5, 15.5); c.stroke()
            } else if (k === "grid") {
                c.strokeRect(3, 3, 5, 5); c.strokeRect(10, 3, 5, 5)
                c.strokeRect(3, 10, 5, 5); c.strokeRect(10, 10, 5, 5)
            } else if (k === "folder") {
                c.beginPath(); c.moveTo(2.5, 5); c.lineTo(7, 5)
                c.lineTo(8.6, 7); c.lineTo(15.5, 7); c.lineTo(15.5, 14)
                c.lineTo(2.5, 14); c.closePath(); c.stroke()
            } else if (k === "tag") {
                c.beginPath(); c.moveTo(3, 3); c.lineTo(9.5, 3)
                c.lineTo(15.5, 9); c.lineTo(9, 15.5); c.lineTo(3, 9)
                c.closePath(); c.stroke()
                c.beginPath(); c.arc(6.2, 6.2, 1.3, 0, Math.PI * 2)
                c.fill()
            } else if (k === "mini") {
                c.strokeRect(3, 5, 12, 9)
                c.beginPath(); c.moveTo(11, 11); c.lineTo(14.5, 14.5)
                c.moveTo(14.5, 11.2); c.lineTo(14.5, 14.5)
                c.lineTo(11.2, 14.5); c.stroke()
            } else if (k === "expand") {
                c.strokeRect(3, 5, 12, 9)
                c.beginPath(); c.moveTo(8, 10); c.lineTo(4.5, 6.5)
                c.moveTo(4.5, 9.8); c.lineTo(4.5, 6.5)
                c.lineTo(7.8, 6.5); c.stroke()
            } else if (k === "pen") {
                c.beginPath(); c.moveTo(12.5, 2.8); c.lineTo(15.2, 5.5)
                c.lineTo(7, 13.7); c.lineTo(3.6, 14.4); c.lineTo(4.3, 11)
                c.closePath(); c.stroke()
                c.beginPath(); c.moveTo(10.8, 4.5); c.lineTo(13.5, 7.2)
                c.stroke()
            }
        }
    }
    component IconBtn: Rectangle {
        id: btn
        property string kind: ""
        property string label: ""
        property bool active: false
        property bool btnEnabled: true
        property bool tipBelow: true
        signal clicked()
        objectName: "localFocus"
        width: 34; height: 28; radius: 14
        border.color: btn.activeFocus ? Theme.accent : "transparent"
        border.width: btn.activeFocus ? 2 : 0
        activeFocusOnTab: btn.btnEnabled
        Keys.onSpacePressed: if (btn.btnEnabled) btn.clicked()
        Keys.onReturnPressed: if (btn.btnEnabled) btn.clicked()
        opacity: btn.btnEnabled ? 1 : 0.4
        scale: btnArea.pressed && btn.btnEnabled && !Theme.reduceMotion ? 0.92 : 1
        Behavior on scale { NumberAnimation { duration: Theme.reduceMotion ? 0 : 80
                                              easing.type: Easing.OutCubic } }
        color: btn.active && btn.kind !== "heart" ? Theme.selection
             : (btnArea.containsMouse ? Theme.hover : "transparent")
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        Icon { anchors.centerIn: parent; kind: btn.kind
               stroke: btn.active && btn.kind === "heart" ? win.musicRed
                     : btn.active ? Theme.accent : Theme.text
               filled: btn.active && btn.kind === "heart" }
        Rectangle {
            visible: opacity > 0.01
            opacity: btnArea.containsMouse && btn.label.length > 0 ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
            anchors.top: btn.tipBelow ? parent.bottom : undefined
            anchors.topMargin: 6
            anchors.bottom: btn.tipBelow ? undefined : parent.top
            anchors.bottomMargin: 6
            anchors.horizontalCenter: parent.horizontalCenter
            width: tipText.implicitWidth + 16; height: 22; radius: 6; z: 60
            color: Theme.glassStrong; border.color: Theme.hairline; border.width: 1
            Text { id: tipText; anchors.centerIn: parent; text: btn.label
                   color: Theme.text; font.family: Theme.font; font.pixelSize: 11 }
        }
        MouseArea { id: btnArea; anchors.fill: parent; hoverEnabled: true
                    enabled: btn.btnEnabled
                    onClicked: btn.clicked() }
        Accessible.role: Accessible.Button; Accessible.name: btn.label
    }
    component SideRow: Rectangle {
        id: sideRow
        property string label: ""
        property string iconKind: ""
        property int count: -1
        property bool active: false
        signal clicked()
        signal rightClicked(real mx, real my)
        objectName: "localFocus"
        width: parent ? parent.width : 184; height: 30; radius: 9
        border.color: sideRow.activeFocus ? Theme.accent : "transparent"
        border.width: sideRow.activeFocus ? 2 : 0
        activeFocusOnTab: true
        Keys.onSpacePressed: sideRow.clicked()
        Keys.onReturnPressed: sideRow.clicked()
        color: sideRow.active ? Theme.sidebarSelection
             : (sideArea.containsMouse ? Theme.hover : "transparent")
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        Icon { anchors.left: parent.left; anchors.leftMargin: 10
               anchors.verticalCenter: parent.verticalCenter
               kind: sideRow.iconKind
               stroke: sideRow.active ? win.musicRed : Theme.text }
        Text { anchors.left: parent.left; anchors.leftMargin: 38
               anchors.right: countText.left; anchors.rightMargin: 6
               anchors.verticalCenter: parent.verticalCenter
               text: sideRow.label; elide: Text.ElideRight
               color: sideRow.active ? win.musicRed : Theme.text
               font.family: Theme.font; font.pixelSize: Theme.fontSize
               font.weight: sideRow.active ? Font.DemiBold : Font.Normal }
        Text { id: countText
               anchors.right: parent.right; anchors.rightMargin: 10
               anchors.verticalCenter: parent.verticalCenter
               visible: sideRow.count >= 0
               text: sideRow.count; color: Theme.muted
               font.family: Theme.font; font.pixelSize: 11 }
        MouseArea { id: sideArea; anchors.fill: parent; hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: mouse => {
                        if (mouse.button === Qt.RightButton)
                            sideRow.rightClicked(mouse.x, mouse.y)
                        else sideRow.clicked()
                    } }
        Accessible.role: Accessible.ListItem; Accessible.name: sideRow.label
    }
    component Artwork: Rectangle {
        id: art
        property string seed: ""
        property real corner: 8
        radius: art.corner; clip: true
        gradient: Gradient {
            GradientStop { position: 0
                color: Qt.hsla(win.hueFor(art.seed), 0.55,
                               Theme.dark ? 0.38 : 0.48, 1) }
            GradientStop { position: 1
                color: Qt.hsla((win.hueFor(art.seed) + 0.12) % 1, 0.6,
                               Theme.dark ? 0.2 : 0.34, 1) }
        }
        Icon { anchors.centerIn: parent; kind: "note"
               stroke: Qt.rgba(1, 1, 1, 0.85)
               width: Math.max(18, art.width * 0.42)
               height: width }
    }

    component HeaderCell: Item {
        id: hcell
        property string label: ""
        property string sortKeyName: ""
        property int leftInset: 0
        height: 34
        objectName: "localFocus"
        activeFocusOnTab: hcell.sortKeyName.length > 0
        Keys.onSpacePressed: if (hcell.sortKeyName.length > 0)
                                 win.toggleSort(hcell.sortKeyName)
        Keys.onReturnPressed: if (hcell.sortKeyName.length > 0)
                                  win.toggleSort(hcell.sortKeyName)
        Rectangle { anchors.fill: parent; radius: 6; color: "transparent"
                    visible: hcell.activeFocus
                    border.width: 2; border.color: Theme.accent }
        Text { anchors.verticalCenter: parent.verticalCenter
               x: hcell.leftInset; width: parent.width - hcell.leftInset
               text: hcell.label + (win.sortKey === hcell.sortKeyName
                     ? (win.sortAscending ? "  \u2191" : "  \u2193") : "")
               elide: Text.ElideRight
               color: win.sortKey === hcell.sortKeyName
                      || hcellArea.containsMouse ? Theme.text : Theme.muted
               Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
               font.family: Theme.font; font.pixelSize: 11
               font.weight: Font.DemiBold }
        MouseArea { id: hcellArea; anchors.fill: parent; hoverEnabled: true
                    enabled: hcell.sortKeyName.length > 0
                    onClicked: win.toggleSort(hcell.sortKeyName) }
        Accessible.role: Accessible.Button
        Accessible.name: qsTr("Sort by %1").arg(hcell.label)
    }
    component SearchPill: Rectangle {
        id: pill
        property alias text: pillInput.text
        function focusInput() { pillInput.forceActiveFocus() }
        readonly property bool focused: pillInput.activeFocus
        implicitWidth: 210; implicitHeight: 32; radius: 16
        color: Theme.capsule
        border.color: pillInput.activeFocus ? Theme.accent : Theme.hairline
        border.width: 1
        Behavior on border.color { ColorAnimation { duration: Theme.fadeMs } }
        GlassIcon { anchors.left: parent.left; anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            name: "search"; width: 14; height: 14; color: Theme.muted }
        TextInput { id: pillInput; anchors.fill: parent
            anchors.leftMargin: 30
            anchors.rightMargin: pillInput.text.length > 0 ? 30 : 12
            verticalAlignment: TextInput.AlignVCenter; clip: true
            color: Theme.text; font.family: Theme.font
            font.pixelSize: Theme.fontSize
            }
        Text { visible: pillInput.text.length === 0
            anchors.left: parent.left; anchors.leftMargin: 30
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Search"); color: Theme.muted
            font.family: Theme.font; font.pixelSize: Theme.fontSize }
        Rectangle { visible: pillInput.text.length > 0
            anchors.right: parent.right; anchors.rightMargin: 7
            anchors.verticalCenter: parent.verticalCenter
            width: 18; height: 18; radius: 9; color: Theme.off
            Icon { anchors.centerIn: parent; kind: "x"; width: 11; height: 11
                   stroke: Theme.text }
            MouseArea { anchors.fill: parent
                        onClicked: { pillInput.text = ""
                                     pillInput.forceActiveFocus() } }
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Clear search") }
    }
    // ---- floating sidebar (8px inset, lights inside) -------------------
    GlassSidebar { id: sidebar; visible: !win.mini
        anchors.top: parent.top; anchors.bottom: parent.bottom
        anchors.left: parent.left; anchors.margins: 8; width: 216; z: 5 }
    TrafficLights { anchors.left: sidebar.left; anchors.leftMargin: 14
                    anchors.top: sidebar.top; anchors.topMargin: 14; z: 6
                    onCloseClicked: win.close()
                    onMinimiseClicked: win.showMinimized()
                    onZoomClicked: win.toggleMaximised() }
    // ---- toolbar: quiet, search capsule right (ref) -------------------
    GlassToolbar {
        id: toolbar; visible: !win.mini
        anchors.top: parent.top; anchors.left: sidebar.right
        anchors.leftMargin: 8; anchors.right: parent.right
        height: Theme.toolbarHeight; z: 10
        Row {
            anchors.right: parent.right; anchors.rightMargin: 14
            anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassGroup {
                IconBtn { kind: "refresh"
                    label: Music.scanning ? qsTr("Restart Scan")
                                          : qsTr("Rescan")
                    onClicked: Music.rescan() }
                IconBtn { kind: "mini"; label: qsTr("Mini Player")
                    onClicked: win.toggleMini() } }
            SearchPill { id: searchPill; width: 210
                onTextChanged: {
                    win.query = text
                    if (text.length > 0 && (win.view === "home"
                            || win.view === "radio" || win.view === "store"
                            || win.view === "allplaylists"))
                        win.setView("songs")
                } }
        }
    }

    // ---- sidebar content (ref order) ------------------------------------
    Item { anchors.fill: sidebar; z: 5; visible: !win.mini
            Flickable {
                anchors.fill: parent
                anchors.bottomMargin: scanStatus.visible ? 98 : 64
                clip: true
                contentHeight: sideCol.implicitHeight + 68
                Column {
                    id: sideCol
                    width: parent.width - 16; x: 8; y: 48; spacing: 1
                    SideRow { label: qsTr("Search"); iconKind: "search"
                              active: win.view === "songs" && win.query.length > 0
                              onClicked: { win.setView("songs")
                                           searchPill.focusInput() } }
                    SideRow { label: qsTr("Home"); iconKind: "home"
                              active: win.view === "home"
                              onClicked: win.setView("home") }
                    SideRow { label: qsTr("Radio"); iconKind: "radio"
                              active: win.view === "radio"
                              onClicked: win.setView("radio") }
                    Item { width: 1; height: 14 }
                    Text { text: qsTr("Library"); color: Theme.muted
                           font.family: Theme.font; font.pixelSize: Theme.subhead
                           font.weight: Font.DemiBold
                           leftPadding: 10; bottomPadding: 4 }
                    SideRow { label: qsTr("Recently Added"); iconKind: "clock"
                              active: win.view === "recent"
                              onClicked: win.setView("recent") }
                    SideRow { label: qsTr("Artists"); iconKind: "artist"
                              count: win.artistsCache.length
                              active: win.view === "artists"
                              onClicked: win.setView("artists") }
                    SideRow { label: qsTr("Albums"); iconKind: "disc"
                              count: win.albumsCache.length
                              active: win.view === "albums"
                              onClicked: win.setView("albums") }
                    SideRow { label: qsTr("Songs"); iconKind: "note"
                              count: Music.tracks.length
                              active: win.view === "songs" && !win.albumFilter && !win.artistFilter
                                      && !win.genreFilter && !win.composerFilter
                              onClicked: win.setView("songs") }
                    SideRow { label: qsTr("Genres"); iconKind: "tag"
                              count: win.genresCache.length
                              active: win.view === "genres"
                              onClicked: win.setView("genres") }
                    SideRow { label: qsTr("Composers"); iconKind: "pen"
                              count: win.composersCache.length
                              active: win.view === "composers"
                              onClicked: win.setView("composers") }
                    SideRow { label: qsTr("Favourites"); iconKind: "heart"
                              count: Music.favouriteCount
                              active: win.view === "favourites"
                              onClicked: win.setView("favourites") }
                    Item { width: 1; height: 14 }
                    Text { text: qsTr("Store"); color: Theme.muted
                           font.family: Theme.font; font.pixelSize: Theme.subhead
                           font.weight: Font.DemiBold
                           leftPadding: 10; bottomPadding: 4 }
                    SideRow { label: qsTr("Glass Store"); iconKind: "store"
                              active: win.view === "store"
                              onClicked: win.setView("store") }
                    Item { width: 1; height: 14 }
                    Item { width: parent.width; height: 28
                        Text { text: qsTr("Playlists"); color: Theme.muted
                               font.family: Theme.font; font.pixelSize: Theme.subhead
                               font.weight: Font.DemiBold; leftPadding: 10
                               anchors.left: parent.left
                               anchors.verticalCenter: parent.verticalCenter }
                        GlassGroup { pad: 2
                            anchors.right: parent.right; anchors.rightMargin: 4
                            anchors.verticalCenter: parent.verticalCenter
                            GlassIconButton { icon: "plus"
                                label: qsTr("New Playlist")
                                implicitWidth: 26; implicitHeight: 24
                                onClicked: { playlistNameField.text = ""
                                             newPlaylistSheet.open()
                                             playlistFieldFocus.restart() } } }
                    }
                    SideRow { label: qsTr("All Playlists"); iconKind: "grid"
                              count: Music.playlists.length
                              active: win.view === "allplaylists"
                              onClicked: win.setView("allplaylists") }
                    Repeater {
                        model: Music.playlists
                        delegate: SideRow {
                            id: plRow
                            required property var modelData
                            label: plRow.modelData.name
                            iconKind: "list"
                            count: plRow.modelData.paths.length
                            active: win.view === "playlist"
                                    && win.playlistName === plRow.modelData.name
                            onClicked: {
                                win.setView("playlist")
                                win.playlistName = plRow.modelData.name
                            }
                            onRightClicked: (mx, my) => {
                                var p = plRow.mapToItem(win, mx, my)
                                playlistMenu.name = plRow.modelData.name
                                playlistMenu.openAt(p.x, p.y)
                            }
                        }
                    }
                }
            }
            // Scan/watch status, above the account row: running
            // count and a cancel button while the worker thread
            // walks the Music folder, otherwise the honest watch
            // state (new/removed files rescan by themselves).
            Item { id: scanStatus
                visible: Music.scanning || Music.watchingLibrary
                anchors.left: parent.left; anchors.leftMargin: 16
                anchors.right: parent.right; anchors.rightMargin: 8
                anchors.bottom: parent.bottom; anchors.bottomMargin: 52
                height: 28
                Icon { id: scanIcon; kind: "refresh"
                    width: 15; height: 15; stroke: Theme.muted
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    NumberAnimation on rotation {
                        from: 0; to: 360; duration: 1400
                        loops: Animation.Infinite
                        running: Music.scanning
                                 && !Theme.reduceMotion
                        onRunningChanged: if (!running)
                                              scanIcon.rotation = 0 } }
                Text { anchors.left: scanIcon.right
                    anchors.leftMargin: 8
                    anchors.right: scanCancel.left
                    anchors.rightMargin: 4
                    anchors.verticalCenter: parent.verticalCenter
                    elide: Text.ElideRight
                    text: Music.scanning
                              ? qsTr("Scanning… %1 songs")
                                    .arg(Music.scanCount)
                              : Music.watchTruncated
                              ? qsTr("Watching part of Music folder")
                              : qsTr("Watching Music folder")
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: Theme.subhead
                    Accessible.role: Accessible.StaticText
                    Accessible.name: text }
                IconBtn { id: scanCancel; kind: "x"
                    visible: Music.scanning
                    label: qsTr("Cancel Scan"); tipBelow: false
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    onClicked: Music.cancelScan() } }
            // Account, bottom of sidebar (ref)
            Row { anchors.left: parent.left; anchors.leftMargin: 16
                  anchors.bottom: parent.bottom; anchors.bottomMargin: 14
                  spacing: 10
                Rectangle { width: 30; height: 30; radius: 15
                    color: Theme.capsule; border.width: 1; border.color: Theme.hairline
                    anchors.verticalCenter: parent.verticalCenter
                    Icon { anchors.centerIn: parent; kind: "person"
                           stroke: Theme.muted } }
                Column { anchors.verticalCenter: parent.verticalCenter; spacing: 0
                    Text { text: qsTr("Glass Account"); color: Theme.text
                           font.family: Theme.font; font.pixelSize: Theme.fontSize
                           font.weight: Font.DemiBold }
                    Text { text: qsTr("Local library"); color: Theme.muted
                           font.family: Theme.font; font.pixelSize: Theme.subhead } } }
    }

    // ---- main ------------------------------------------------------------
            Item {
                id: mainArea; visible: !win.mini
                anchors.top: toolbar.bottom; anchors.bottom: nowBar.top
                anchors.bottomMargin: 8
                anchors.left: sidebar.right; anchors.leftMargin: 8
                anchors.right: parent.right
                anchors.rightMargin: win.showLyrics ? 336
                                     : win.showQueue ? 288 : 8
                Behavior on anchors.rightMargin { NumberAnimation {
                    duration: Theme.springMs; easing.type: Easing.OutCubic } }
                transform: Translate { id: mainShift }
                GlassTitle { id: mainTitle
                    anchors.top: parent.top; anchors.left: parent.left
                    anchors.topMargin: 8; anchors.leftMargin: 20
                    width: parent.width - 40; clip: true
                    title: win.viewTitle
                    subtitle: win.view === "home" || win.view === "radio"
                              || win.view === "store" ? ""
                        : win.view === "albums"
                        ? qsTr("%1 albums").arg(win.albumsCache.length)
                        : win.view === "artists"
                        ? qsTr("%1 artists").arg(win.artistsCache.length)
                        : win.view === "genres"
                        ? qsTr("%1 genres").arg(win.genresCache.length)
                        : win.view === "composers"
                        ? qsTr("%1 composers").arg(win.composersCache.length)
                        : qsTr("%1 songs").arg(win.currentTracks.length)
                    size: Theme.largeTitle }
                Rectangle { anchors.top: mainTitle.bottom; anchors.topMargin: 10
                    anchors.left: parent.left; anchors.leftMargin: 20
                    anchors.right: parent.right; anchors.rightMargin: 20
                    height: 1; color: Theme.separator }

                // Home: hero card (original Glass Music art) + recent albums
                Flickable { visible: win.view === "home"
                    anchors.fill: parent; anchors.topMargin: 78; clip: true
                    contentHeight: homeCol.implicitHeight + 36
                    Column { id: homeCol; x: 20; width: mainArea.width - 40
                             spacing: 22
                        Rectangle { width: parent.width; height: 216; radius: 14
                            clip: true; border.width: 1
                            border.color: Theme.hairline
                            gradient: Gradient { orientation: Gradient.Horizontal
                                GradientStop { position: 0; color: "#17171d" }
                                GradientStop { position: 0.55; color: "#2b1220" }
                                GradientStop { position: 1; color: "#17171d" } }
                            Rectangle { anchors.top: parent.top
                                        anchors.topMargin: 1
                                        anchors.left: parent.left
                                        anchors.right: parent.right
                                        anchors.leftMargin: 28
                                        anchors.rightMargin: 28
                                        height: 1; color: Theme.specular
                                        opacity: 0.45 }
                            Column { anchors.centerIn: parent; spacing: 10
                                Text { anchors.horizontalCenter: parent.horizontalCenter
                                    text: qsTr("Your library. Beautifully quiet.")
                                    color: "white"; font.family: Theme.font
                                    font.pixelSize: Theme.title3
                                    font.weight: Font.DemiBold }
                                Row { anchors.horizontalCenter: parent.horizontalCenter
                                      spacing: 14
                                    Icon { kind: "note"; width: 46; height: 46
                                           stroke: "white"
                                           anchors.verticalCenter: parent.verticalCenter }
                                    Text { text: qsTr("Glass Music"); color: "white"
                                           font.family: Theme.font; font.pixelSize: 46
                                           font.weight: Font.Bold
                                           anchors.verticalCenter: parent.verticalCenter } }
                                Text { anchors.horizontalCenter: parent.horizontalCenter
                                    text: Music.scanning
                                        ? qsTr("Scanning your Music folder… %1 songs found")
                                              .arg(Music.scanCount)
                                        : Music.tracks.length > 0
                                        ? qsTr("%1 songs · %2 albums · on this device")
                                              .arg(Music.tracks.length)
                                              .arg(win.albumsCache.length)
                                        : Music.libraryLoaded
                                        ? qsTr("Add audio to your Music folder to begin.")
                                        : qsTr("Your library hasn't been scanned yet.")
                                    color: Qt.rgba(1,1,1,0.72); font.family: Theme.font
                                    font.pixelSize: Theme.callout } } }
                        Text { visible: Music.tracks.length > 0
                            text: qsTr("Recently Added"); color: Theme.text
                            font.family: Theme.font; font.pixelSize: Theme.title2
                            font.weight: Font.DemiBold }
                        Grid { id: homeGrid; spacing: 20
                            columns: Math.max(1, Math.floor((mainArea.width - 20) / 188))
                            readonly property real cellW:
                                (mainArea.width - 40
                                 - (columns - 1) * spacing) / columns
                            Repeater { model: win.recentAlbums
                                delegate: Column { id: homeCard
                                    required property var modelData
                                    width: homeGrid.cellW; spacing: 8
                                    Artwork { width: parent.width
                                              height: parent.width; corner: 12
                                        seed: homeCard.modelData.name + homeCard.modelData.artist
                                        scale: homeArea.containsMouse ? 1.02 : 1
                                        Behavior on scale { NumberAnimation {
                                            duration: Theme.fadeMs
                                            easing.type: Easing.OutCubic } }
                                        Rectangle { anchors.fill: parent; radius: 12
                                            color: "transparent"; border.width: 1
                                            border.color: homeArea.containsMouse
                                                ? Theme.accent : Theme.hairline }
                                        MouseArea { id: homeArea
                                            anchors.fill: parent; hoverEnabled: true
                                            onClicked: { win.setView("songs")
                                                win.albumFilter = homeCard.modelData.name
                                                win.albumArtistFilter = homeCard.modelData.albumArtist } } }
                                    Text { width: parent.width; elide: Text.ElideRight
                                        text: homeCard.modelData.name; color: Theme.text
                                        font.family: Theme.font
                                        font.pixelSize: Theme.fontSize
                                        font.weight: Font.DemiBold }
                                    Text { width: parent.width; elide: Text.ElideRight
                                        text: homeCard.modelData.artist
                                        color: Theme.muted; font.family: Theme.font
                                        font.pixelSize: 12 } } } } } }
                EmptyState { anchors.centerIn: parent
                    visible: win.view === "radio" || win.view === "store"
                    icon: win.view === "radio" ? "radio" : "store"
                    title: win.view === "radio" ? qsTr("Radio isn't available yet")
                                                : qsTr("Glass Store")
                    detail: win.view === "radio"
                        ? qsTr("Live radio needs a streaming service. Your local library is ready in Songs.")
                        : qsTr("Get apps and more from the Glass Store app. Music you own lives in your library.") }
                Flickable { visible: win.view === "allplaylists"
                    anchors.fill: parent; anchors.topMargin: 78; clip: true
                    contentHeight: allPlCol.implicitHeight + 36
                    Column { id: allPlCol; x: 20; width: mainArea.width - 40; spacing: 2
                        Repeater { model: Music.playlists
                            delegate: Rectangle { id: allPlRow
                                required property var modelData
                                width: allPlCol.width; height: 52; radius: 10
                                color: allPlArea.containsMouse ? Theme.hover : "transparent"
                                Artwork { width: 38; height: 38; corner: 8
                                    anchors.left: parent.left; anchors.leftMargin: 8
                                    anchors.verticalCenter: parent.verticalCenter
                                    seed: allPlRow.modelData.name }
                                Column { anchors.left: parent.left; anchors.leftMargin: 58
                                    anchors.right: allPlCount.left
                                    anchors.rightMargin: 12
                                    anchors.verticalCenter: parent.verticalCenter; spacing: 1
                                    Text { width: parent.width; elide: Text.ElideRight
                                        text: allPlRow.modelData.name; color: Theme.text
                                        font.family: Theme.font; font.pixelSize: 14
                                        font.weight: Font.DemiBold }
                                    Text { text: qsTr("%1 songs").arg(allPlRow.modelData.paths.length)
                                        color: Theme.muted; font.family: Theme.font
                                        font.pixelSize: 12 } }
                                Text { id: allPlCount
                                    anchors.right: parent.right
                                    anchors.rightMargin: 14
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: allPlRow.modelData.paths.length
                                    color: Theme.muted; font.family: Theme.font
                                    font.pixelSize: 12 }
                                Behavior on color { ColorAnimation {
                                    duration: Theme.fadeMs } }
                                MouseArea { id: allPlArea; anchors.fill: parent
                                    hoverEnabled: true
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    onClicked: mouse => {
                                        if (mouse.button === Qt.RightButton) {
                                            var p = allPlRow.mapToItem(win, mouse.x, mouse.y)
                                            playlistMenu.name = allPlRow.modelData.name
                                            playlistMenu.openAt(p.x, p.y)
                                        } else { win.setView("playlist")
                                            win.playlistName = allPlRow.modelData.name } } } } } } }

                EmptyState { anchors.centerIn: parent
                    visible: win.view === "allplaylists"
                             && Music.playlists.length === 0
                    icon: "list"; title: qsTr("No playlists yet")
                    detail: qsTr("Use + beside Playlists in the sidebar to create one.") }
                Column { anchors.centerIn: parent; spacing: 14
                    visible: Music.tracks.length === 0 && win.view !== "home"
                             && win.view !== "radio" && win.view !== "store"
                             && win.view !== "allplaylists"
                    EmptyState { icon: "music"
                        title: Music.scanning
                            ? qsTr("Scanning your Music folder")
                            : Music.libraryLoaded
                            ? qsTr("No music found")
                            : qsTr("Library not scanned yet")
                        detail: Music.scanning
                            ? qsTr("%1 songs found so far. You can keep using Music while it finishes.")
                                  .arg(Music.scanCount)
                            : Music.libraryLoaded
                            ? Music.watchingLibrary
                              ? qsTr("Put audio files in your Music folder — Music notices new and retagged files and rescans by itself.")
                              : qsTr("Put audio files in your Music folder, then rescan.")
                            : qsTr("The scan was cancelled, so Music doesn't know what's in your Music folder yet.") }
                    GlassButton { anchors.horizontalCenter: parent.horizontalCenter
                        label: Music.scanning ? qsTr("Cancel Scan")
                                              : qsTr("Rescan")
                        primary: true
                        onClicked: Music.scanning ? Music.cancelScan()
                                                  : Music.rescan() } }
                EmptyState {
                    anchors.centerIn: parent
                    visible: Music.tracks.length > 0
                             && win.view !== "albums" && win.view !== "artists"
                             && win.view !== "genres" && win.view !== "composers"
                             && win.view !== "home" && win.view !== "radio"
                             && win.view !== "store" && win.view !== "allplaylists"
                             && win.currentTracks.length === 0
                    icon: win.view === "favourites" ? "star"
                        : win.view === "playlist" ? "list" : "search"
                    title: win.view === "favourites" ? qsTr("No favourites yet")
                         : win.view === "playlist" ? qsTr("This playlist is empty")
                         : qsTr("No matches")
                    detail: win.view === "favourites"
                        ? qsTr("Tap the heart on a track to keep it here.")
                        : win.view === "playlist"
                        ? qsTr("Right-click any track and choose Add to Playlist.")
                        : qsTr("Nothing matches “%1”.").arg(win.query)
                }

                EmptyState {
                    anchors.centerIn: parent
                    visible: Music.tracks.length > 0
                             && ((win.view === "albums" && win.albumsCache.length === 0)
                                 || (win.view === "artists" && win.artistsCache.length === 0)
                                 || (win.view === "genres" && win.genresCache.length === 0)
                                 || (win.view === "composers" && win.composersCache.length === 0))
                    icon: win.query.length > 0 ? "search"
                        : win.view === "genres" ? "tag"
                        : win.view === "composers" ? "edit" : "search"
                    title: win.query.length > 0 ? qsTr("No matches")
                         : win.view === "genres" ? qsTr("No genres yet")
                         : win.view === "composers" ? qsTr("No composers yet")
                         : qsTr("No matches")
                    detail: win.query.length > 0
                        ? qsTr("Nothing matches \u201c%1\u201d.").arg(win.query)
                        : win.view === "genres"
                        ? qsTr("Genres come from the embedded tags in your files. None of your tracks carry one yet.")
                        : win.view === "composers"
                        ? qsTr("Composers come from the embedded tags in your files. None of your tracks carry one yet.")
                        : qsTr("Nothing matches \u201c%1\u201d.").arg(win.query)
                }

                // Track table
                Column {
                    visible: win.view !== "albums" && win.view !== "artists"
                             && win.view !== "genres" && win.view !== "composers"
                             && win.view !== "home" && win.view !== "radio"
                             && win.view !== "store" && win.view !== "allplaylists"
                             && win.currentTracks.length > 0
                    anchors.fill: parent; anchors.topMargin: 78; spacing: 0
                    Item {
                        width: parent.width; height: 34
                        Row {
                            anchors.fill: parent
                            anchors.leftMargin: 20; anchors.rightMargin: 20
                            spacing: 12
                            HeaderCell { width: (parent.width - 232) * 0.47
                                anchors.verticalCenter: parent.verticalCenter
                                leftInset: 44
                                label: qsTr("Title"); sortKeyName: "title" }
                            HeaderCell { width: (parent.width - 232) * 0.29
                                anchors.verticalCenter: parent.verticalCenter
                                label: qsTr("Artist"); sortKeyName: "artist" }
                            HeaderCell { width: (parent.width - 232) * 0.24
                                anchors.verticalCenter: parent.verticalCenter
                                label: qsTr("Album"); sortKeyName: "album" }
                            HeaderCell { width: 52
                                anchors.verticalCenter: parent.verticalCenter
                                label: qsTr("Time") }
                            HeaderCell { width: 56
                                anchors.verticalCenter: parent.verticalCenter
                                label: qsTr("Format"); sortKeyName: "format" }
                            HeaderCell { width: 64
                                anchors.verticalCenter: parent.verticalCenter
                                label: qsTr("Size"); sortKeyName: "size" }
                        }
                        Rectangle { anchors.bottom: parent.bottom
                                    anchors.left: parent.left; anchors.leftMargin: 20
                                    anchors.right: parent.right; anchors.rightMargin: 20
                                    height: 1; color: Theme.separator }
                    }
                    Flickable {
                        width: parent.width; height: parent.height - 34
                        clip: true
                        contentHeight: trackCol.implicitHeight + 16
                        Column {
                            id: trackCol
                            width: parent.width; spacing: 0
                            Repeater {
                                model: win.currentTracks
                                delegate: Rectangle {
                                    id: trackRow
                                    required property var modelData
                                    required property int index
                                    x: 12; width: trackCol.width - 24; height: 50
                                    radius: 10
                                    Behavior on color { ColorAnimation {
                                        duration: Theme.fadeMs } }
                                    color: win.selected === trackRow.modelData.path
                                           ? Theme.selection
                                           : (rowArea.containsMouse ? Theme.hover
                                              : "transparent")
                                    Row {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 8
                                        spacing: 12
                                        Item {
                                            width: (parent.width - 232) * 0.47
                                            height: parent.height
                                            Artwork {
                                                id: rowArt
                                                width: 34; height: 34; corner: 7
                                                anchors.verticalCenter: parent.verticalCenter
                                                seed: trackRow.modelData.album
                                            }
                                            Column {
                                                anchors.left: rowArt.right
                                                anchors.leftMargin: 10
                                                anchors.right: parent.right
                                                anchors.verticalCenter: parent.verticalCenter
                                                spacing: 1
                                                Text {
                                                    width: parent.width
                                                    text: trackRow.modelData.title
                                                    elide: Text.ElideRight
                                                    color: Theme.text
                                                    font.family: Theme.font
                                                    font.pixelSize: Theme.fontSize
                                                    font.weight: trackRow.modelData.path === win.nowPath
                                                                 ? Font.DemiBold : Font.Normal
                                                }
                                                Text {
                                                    visible: trackRow.modelData.path === win.nowPath
                                                    text: Music.playing ? qsTr("Playing") : qsTr("Paused")
                                                    color: Theme.accent
                                                    font.family: Theme.font
                                                    font.pixelSize: 11
                                                }
                                            }
                                        }
                                        Text { width: (parent.width - 232) * 0.29
                                               anchors.verticalCenter: parent.verticalCenter
                                               text: trackRow.modelData.artist
                                               elide: Text.ElideRight
                                               color: Theme.muted
                                               font.family: Theme.font
                                               font.pixelSize: Theme.fontSize }
                                        Text { width: (parent.width - 232) * 0.24
                                               anchors.verticalCenter: parent.verticalCenter
                                               text: trackRow.modelData.album
                                               elide: Text.ElideRight
                                               color: Theme.muted
                                               font.family: Theme.font
                                               font.pixelSize: Theme.fontSize }
                                        Text { width: 52
                                               anchors.verticalCenter: parent.verticalCenter
                                               text: trackRow.modelData.path === win.nowPath
                                                     && Music.durationMs > 0
                                                     ? win.fmtTime(Music.durationMs)
                                                     : "\u2014:\u2014"
                                               color: Theme.muted
                                               font.family: Theme.font
                                               font.pixelSize: 12 }
                                        Text { width: 56
                                               anchors.verticalCenter: parent.verticalCenter
                                               text: trackRow.modelData.format
                                               color: Theme.muted
                                               font.family: Theme.font
                                               font.pixelSize: 12 }
                                        Text { width: 64
                                               anchors.verticalCenter: parent.verticalCenter
                                               opacity: rowArea.containsMouse ? 0 : 1
                                               Behavior on opacity { NumberAnimation {
                                                   duration: Theme.fadeMs } }
                                               text: qsTr("%1 MB").arg(trackRow.modelData.sizeMB)
                                               color: Theme.muted
                                               font.family: Theme.font
                                               font.pixelSize: 12 }
                                    }
                                    IconBtn {
                                        anchors.right: parent.right
                                        anchors.rightMargin: 44
                                        anchors.verticalCenter: parent.verticalCenter
                                        kind: "heart"
                                        label: qsTr("Favourite")
                                        active: trackRow.modelData.favourite
                                        visible: opacity > 0.01
                                        opacity: rowArea.containsMouse
                                                 || trackRow.modelData.favourite ? 1 : 0
                                        Behavior on opacity { NumberAnimation {
                                            duration: Theme.fadeMs } }
                                        onClicked: Music.toggleFavourite(trackRow.modelData.path)
                                    }
                                    IconBtn {
                                        anchors.right: parent.right
                                        anchors.rightMargin: 8
                                        anchors.verticalCenter: parent.verticalCenter
                                        kind: "play"
                                        label: qsTr("Play")
                                        visible: opacity > 0.01
                                        opacity: rowArea.containsMouse ? 1 : 0
                                        Behavior on opacity { NumberAnimation {
                                            duration: Theme.fadeMs } }
                                        onClicked: win.play(trackRow.modelData.path)
                                    }
                                    MouseArea {
                                        id: rowArea
                                        anchors.fill: parent; z: -1
                                        hoverEnabled: true
                                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                                        onClicked: mouse => {
                                            win.selected = trackRow.modelData.path
                                            if (mouse.button === Qt.RightButton) {
                                                var p = trackRow.mapToItem(win, mouse.x, mouse.y)
                                                trackMenu.path = trackRow.modelData.path
                                                trackMenu.rebuild()
                                                trackMenu.openAt(p.x, p.y)
                                            }
                                        }
                                        onDoubleClicked: win.play(trackRow.modelData.path)
                                    }
                                }
                            }
                        }
                    }
                }

                // Albums grid
                Flickable {
                    visible: win.view === "albums"
                    anchors.fill: parent; anchors.topMargin: 78; clip: true
                    contentHeight: albumGrid.implicitHeight + 36
                    Grid {
                        id: albumGrid
                        x: 20; y: 8; spacing: 20
                        columns: Math.max(1, Math.floor((mainArea.width - 20) / 188))
                        readonly property real cellW:
                            (mainArea.width - 40
                             - (columns - 1) * spacing) / columns
                        Repeater {
                            model: win.albumsCache
                            delegate: Column {
                                id: albumCard
                                required property var modelData
                                width: albumGrid.cellW; spacing: 8
                                Artwork {
                                    width: parent.width
                                    height: parent.width; corner: 12
                                    seed: albumCard.modelData.name + albumCard.modelData.artist
                                    scale: albumArea.containsMouse
                                           && !Theme.reduceMotion ? 1.02 : 1
                                    Behavior on scale { NumberAnimation {
                                        duration: Theme.fadeMs
                                        easing.type: Easing.OutCubic } }
                                    Rectangle {
                                        anchors.fill: parent; radius: 12
                                        color: "transparent"
                                        border.width: albumArea.containsMouse ? 2 : 1
                                        border.color: albumArea.containsMouse
                                                      ? Theme.accent : Theme.hairline
                                    }
                                    MouseArea {
                                        id: albumArea
                                        anchors.fill: parent; hoverEnabled: true
                                        onClicked: {
                                            win.setView("songs")
                                            win.albumFilter = albumCard.modelData.name
                                            win.albumArtistFilter = albumCard.modelData.albumArtist
                                        }
                                    }
                                }
                                Text { width: parent.width
                                       text: albumCard.modelData.name
                                       elide: Text.ElideRight
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       font.weight: Font.DemiBold }
                                Text { width: parent.width
                                       text: qsTr("%1 · %2 track(s)")
                                                 .arg(albumCard.modelData.artist)
                                                 .arg(albumCard.modelData.count)
                                       elide: Text.ElideRight
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: 12 }
                            }
                        }
                    }
                }

                // Artists / Genres / Composers list (one grouped list;
                // the row click filters Songs by that group)
                Flickable {
                    visible: win.view === "artists" || win.view === "genres"
                             || win.view === "composers"
                    anchors.fill: parent; anchors.topMargin: 78; clip: true
                    contentHeight: artistCol.implicitHeight + 24
                    Column {
                        id: artistCol
                        width: parent.width; spacing: 0
                        Repeater {
                            model: win.view === "genres" ? win.genresCache
                                 : win.view === "composers"
                                   ? win.composersCache : win.artistsCache
                            delegate: Rectangle {
                                id: artistRow
                                required property var modelData
                                x: 12; width: artistCol.width - 24; height: 56
                                radius: 10
                                color: artistArea.containsMouse
                                       ? Theme.hover : "transparent"
                                Artwork {
                                    id: artistArt
                                    width: 40; height: 40; corner: 20
                                    anchors.left: parent.left
                                    anchors.leftMargin: 8
                                    anchors.verticalCenter: parent.verticalCenter
                                    seed: artistRow.modelData.name
                                }
                                Column {
                                    anchors.left: artistArt.right
                                    anchors.leftMargin: 12
                                    anchors.right: parent.right
                                    anchors.rightMargin: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 1
                                    Text { width: parent.width
                                           elide: Text.ElideRight
                                           text: artistRow.modelData.name
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: 14
                                           font.weight: Font.DemiBold }
                                    Text { width: parent.width
                                           elide: Text.ElideRight
                                           text: qsTr("%1 album(s) · %2 track(s)")
                                                     .arg(artistRow.modelData.albumCount)
                                                     .arg(artistRow.modelData.count)
                                           color: Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: 12 }
                                }
                                MouseArea {
                                    id: artistArea
                                    anchors.fill: parent; hoverEnabled: true
                                    onClicked: {
                                        var group = win.view
                                        win.setView("songs")
                                        if (group === "genres")
                                            win.genreFilter = artistRow.modelData.name
                                        else if (group === "composers")
                                            win.composerFilter = artistRow.modelData.name
                                        else
                                            win.artistFilter = artistRow.modelData.name
                                    }
                                }
                                Rectangle { anchors.bottom: parent.bottom
                                            anchors.left: parent.left
                                            anchors.leftMargin: 60
                                            anchors.right: parent.right
                                            height: 1; color: Theme.separator }
                            }
                        }
                    }
                }
            }

            // Up Next queue: floating grouped panel
            GlassPanel {
                id: queuePanel
                visible: opacity > 0.01
                opacity: win.showQueue ? 1 : 0
                Behavior on opacity { NumberAnimation {
                    duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
                transform: Translate {
                    x: win.showQueue ? 0 : 24
                    Behavior on x { NumberAnimation {
                        duration: Theme.springMs
                        easing.type: Easing.OutCubic } } }
                anchors.top: toolbar.bottom; anchors.bottom: nowBar.top
                anchors.bottomMargin: 8
                anchors.right: parent.right; anchors.rightMargin: 8
                width: 272; radius: 14; color: Theme.grouped
                border.width: 1; border.color: Theme.hairline
                Column {
                    anchors.fill: parent; anchors.margins: 16; spacing: 12
                    Item { width: parent.width; height: 30
                        Text { text: qsTr("Up Next"); color: Theme.text
                               font.family: Theme.font; font.pixelSize: Theme.title3
                               font.weight: Font.DemiBold
                               anchors.left: parent.left
                               anchors.verticalCenter: parent.verticalCenter }
                        GlassButton { label: qsTr("Clear")
                                      anchors.right: parent.right
                                      anchors.verticalCenter: parent.verticalCenter
                                      enabled: win.queue.length > 0
                                      onClicked: Music.clearQueue() }
                    }
                    Text { id: queueEmpty
                        visible: win.queue.length === 0
                        width: parent.width; wrapMode: Text.Wrap
                        text: qsTr("Nothing queued. Right-click a track and "
                                   + "choose Add to Up Next.")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: 12; lineHeight: 1.3
                    }
                    Flickable {
                        width: parent.width
                        height: parent.height - 42
                                - (queueEmpty.visible
                                   ? queueEmpty.height + 12 : 0)
                        clip: true
                        contentHeight: queueCol.implicitHeight
                        Column {
                            id: queueCol; width: parent.width; spacing: 2
                            Repeater {
                                model: win.queue
                                delegate: Rectangle {
                                    id: queueRow
                                    required property string modelData
                                    required property int index
                                    width: queueCol.width; height: 46; radius: 10
                                    color: queueArea.containsMouse
                                           ? Theme.hover : "transparent"
                                    Artwork {
                                        id: queueArt
                                        width: 32; height: 32; corner: 6
                                        anchors.left: parent.left
                                        anchors.leftMargin: 6
                                        anchors.verticalCenter: parent.verticalCenter
                                        seed: win.trackByPath(queueRow.modelData)
                                              ? win.trackByPath(queueRow.modelData).album : ""
                                    }
                                    Column {
                                        anchors.left: queueArt.right
                                        anchors.leftMargin: 9
                                        anchors.right: queueRemove.left
                                        anchors.verticalCenter: parent.verticalCenter
                                        spacing: 0
                                        Text {
                                            width: parent.width; elide: Text.ElideRight
                                            text: win.trackByPath(queueRow.modelData)
                                                  ? win.trackByPath(queueRow.modelData).title
                                                  : queueRow.modelData
                                            color: Theme.text; font.family: Theme.font
                                            font.pixelSize: Theme.fontSize
                                        }
                                        Text {
                                            width: parent.width; elide: Text.ElideRight
                                            text: win.trackByPath(queueRow.modelData)
                                                  ? win.trackByPath(queueRow.modelData).artist : ""
                                            color: Theme.muted; font.family: Theme.font
                                            font.pixelSize: 11
                                        }
                                    }
                                    IconBtn {
                                        id: queueRemove
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        kind: "x"; label: qsTr("Remove")
                                        width: 26; height: 24
                                        onClicked: Music.removeFromQueue(queueRow.index)
                                    }
                                    MouseArea {
                                        id: queueArea
                                        anchors.fill: parent; z: -1
                                        hoverEnabled: true
                                        onDoubleClicked: win.play(queueRow.modelData)
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Lyrics: floating grouped panel, same slot as Up Next
            // (opening one closes the other). Synced lines highlight
            // with playback and auto-scroll while Follow is on;
            // clicking a synced line seeks to it.
            GlassPanel {
                id: lyricsPanel
                visible: opacity > 0.01
                opacity: win.showLyrics ? 1 : 0
                Behavior on opacity { NumberAnimation {
                    duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
                transform: Translate {
                    x: win.showLyrics ? 0 : 24
                    Behavior on x { NumberAnimation {
                        duration: Theme.springMs
                        easing.type: Easing.OutCubic } } }
                anchors.top: toolbar.bottom; anchors.bottom: nowBar.top
                anchors.bottomMargin: 8
                anchors.right: parent.right; anchors.rightMargin: 8
                width: 320; radius: 14; color: Theme.grouped
                border.width: 1; border.color: Theme.hairline
                property bool shown: win.showLyrics
                onShownChanged: if (shown && win.lyricsActive >= 0)
                    lyricsList.positionViewAtIndex(win.lyricsActive,
                                                   ListView.Center)
                Column {
                    anchors.fill: parent; anchors.margins: 16; spacing: 10
                    Item { width: parent.width; height: 44
                        Column { anchors.left: parent.left
                                 anchors.verticalCenter: parent.verticalCenter
                                 spacing: 1
                            Text { text: qsTr("Lyrics"); color: Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.title3
                                   font.weight: Font.DemiBold }
                            Text { color: Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: 11
                                   text: Music.lyricsLines.length === 0 ? ""
                                       : (Music.lyricsSynced
                                              ? qsTr("Synced")
                                              : qsTr("Unsynced"))
                                         + " \u00b7 "
                                         + (Music.lyricsSource === "sidecar"
                                                ? Music.lyricsSourceName
                                                : qsTr("Embedded in the file")) } }
                        Rectangle { id: followChip
                            visible: Music.lyricsSynced
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            width: followText.implicitWidth + 20; height: 24
                            radius: 12
                            color: win.lyricsFollow ? Theme.selection
                                                    : "transparent"
                            border.width: 1; border.color: Theme.hairline
                            Text { id: followText
                                   anchors.centerIn: parent
                                   text: qsTr("Follow")
                                   color: win.lyricsFollow ? Theme.accent
                                                           : Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: 11
                                   font.weight: Font.DemiBold }
                            MouseArea { anchors.fill: parent
                                onClicked: {
                                    win.lyricsFollow = !win.lyricsFollow
                                    if (win.lyricsFollow
                                            && win.lyricsActive >= 0)
                                        lyricsList.positionViewAtIndex(
                                            win.lyricsActive,
                                            ListView.Center) } } }
                    }
                    Text { id: lyricsEmpty
                        visible: Music.lyricsLines.length === 0
                        width: parent.width; wrapMode: Text.Wrap
                        text: win.nowPath
                            ? qsTr("No lyrics for this track. Add a .lrc "
                                   + "file beside it, or embed lyrics "
                                   + "in its tags.")
                            : qsTr("Play a track to see its lyrics.")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: 12; lineHeight: 1.3
                    }
                    ListView {
                        id: lyricsList
                        width: parent.width
                        height: parent.height - 54
                                - (lyricsEmpty.visible
                                   ? lyricsEmpty.height + 10 : 0)
                        clip: true; spacing: 2
                        boundsBehavior: Flickable.StopAtBounds
                        model: Music.lyricsLines
                        currentIndex: win.lyricsActive
                        highlightFollowsCurrentItem: false
                        keyNavigationEnabled: false
                        onCurrentIndexChanged: {
                            if (win.showLyrics && win.lyricsFollow
                                    && currentIndex >= 0)
                                positionViewAtIndex(currentIndex,
                                                    ListView.Center) }
                        delegate: Rectangle {
                            id: lyricRow
                            required property var modelData
                            required property int index
                            readonly property bool isActive:
                                Music.lyricsSynced
                                && lyricRow.index === win.lyricsActive
                            width: lyricsList.width
                            height: lyricText.implicitHeight + 14
                            radius: 8
                            color: lyricArea.containsMouse
                                       && Music.lyricsSynced
                                   ? Theme.hover : "transparent"
                            Text { id: lyricText
                                x: 10; width: parent.width - 20
                                anchors.verticalCenter: parent.verticalCenter
                                wrapMode: Text.Wrap; lineHeight: 1.25
                                text: lyricRow.modelData.text
                                      ? lyricRow.modelData.text
                                      : Music.lyricsSynced ? "\u266a" : ""
                                color: lyricRow.isActive
                                       || !Music.lyricsSynced
                                       ? Theme.text : Theme.muted
                                opacity: lyricRow.isActive
                                         || !Music.lyricsSynced ? 1 : 0.75
                                font.family: Theme.font
                                font.pixelSize: 16
                                font.weight: lyricRow.isActive
                                             ? Font.DemiBold : Font.Normal
                                Behavior on color { ColorAnimation {
                                    duration: Theme.fadeMs } }
                                Behavior on opacity { NumberAnimation {
                                    duration: Theme.fadeMs } } }
                            MouseArea { id: lyricArea
                                anchors.fill: parent; hoverEnabled: true
                                enabled: Music.lyricsSynced
                                onClicked: {
                                    Music.seek(lyricRow.modelData.timeMs)
                                    win.lyricsFollow = true } }
                        }
                    }
                }
            }

    // Mini player artwork (the bar below carries title/transport).
    Artwork { visible: win.mini; width: 84; height: 84; corner: 12
              anchors.horizontalCenter: parent.horizontalCenter
              anchors.top: parent.top; anchors.topMargin: 34; z: 5
              seed: win.trackByPath(win.nowPath)
                    ? win.trackByPath(win.nowPath).album : "Music"
              opacity: win.nowPath ? 1 : 0.45 }

    // ---- bottom floating player capsule (ref) -------------------------
    Rectangle { // soft shadow under the floating pill
        anchors.horizontalCenter: nowBar.horizontalCenter
        y: nowBar.y + 5; width: nowBar.width; height: nowBar.height
        radius: nowBar.radius; color: Theme.shadowSoft; z: 9 }
    GlassPanel {
        id: nowBar
        anchors.bottom: parent.bottom; anchors.bottomMargin: 10
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.horizontalCenterOffset: win.mini ? 0
                                                 : (sidebar.width + 8) / 2
        width: win.mini ? parent.width - 24
                        : Math.min(880, parent.width - sidebar.width - 32)
        Behavior on width { NumberAnimation { duration: Theme.springMs
                                              easing.type: Easing.OutCubic } }
        height: 72; radius: 36; color: Theme.glassStrong; z: 10
        Row { id: transportRow
              anchors.left: parent.left; anchors.leftMargin: 16
              anchors.verticalCenter: parent.verticalCenter; spacing: 4
            IconBtn { kind: "shuffle"; label: qsTr("Shuffle"); tipBelow: false
                      visible: !win.mini
                      active: win.shuffle
                      onClicked: Music.setShuffle(!win.shuffle) }
            IconBtn { kind: "prev"; label: qsTr("Previous track"); tipBelow: false
                      btnEnabled: !!win.nowPath
                      onClicked: Music.previous() }
            IconBtn { kind: Music.playing ? "pause" : "play"
                      label: Music.playing ? qsTr("Pause") : qsTr("Play")
                      tipBelow: false; width: 40
                      btnEnabled: !!(win.selected || win.nowPath
                                     || win.queue.length > 0)
                      onClicked: win.togglePlay() }
            IconBtn { kind: "next"; label: qsTr("Next track"); tipBelow: false
                      btnEnabled: win.currentTracks.length > 0 || win.queue.length > 0
                      onClicked: Music.next() }
            IconBtn { kind: "repeat"; label: qsTr("Repeat"); tipBelow: false
                      visible: !win.mini
                      active: win.repeat
                      onClicked: Music.setRepeatOne(!win.repeat) } }
        Item { anchors.left: transportRow.right; anchors.leftMargin: 8
               anchors.right: nowActions.left; anchors.rightMargin: 8
               anchors.verticalCenter: parent.verticalCenter; height: 56
        Row { id: centreRow; anchors.centerIn: parent; spacing: 12
            Artwork { width: 44; height: 44; corner: 8
                anchors.verticalCenter: parent.verticalCenter
                seed: win.trackByPath(win.nowPath)
                      ? win.trackByPath(win.nowPath).album : "Music"
                opacity: win.nowPath ? 1 : 0.45 }
            Column { anchors.verticalCenter: parent.verticalCenter; spacing: 1
                     width: Math.max(110, Math.min(360,
                         centreRow.parent.width - 72))
                Text { width: parent.width; elide: Text.ElideRight
                    horizontalAlignment: Text.AlignHCenter
                    text: Music.metaTitle ? Music.metaTitle
                          : win.trackByPath(win.nowPath)
                          ? win.trackByPath(win.nowPath).title
                          : qsTr("Glass Music")
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: 14; font.weight: Font.DemiBold }
                Text { width: parent.width; elide: Text.ElideRight
                    horizontalAlignment: Text.AlignHCenter
                    text: Music.playbackError ? Music.playbackError
                          : win.trackByPath(win.nowPath)
                          ? qsTr("%1 — %2")
                                .arg(Music.metaArtist
                                     || win.trackByPath(win.nowPath).artist)
                                .arg(Music.metaAlbum
                                     || win.trackByPath(win.nowPath).album)
                          : qsTr("Double-click a track to play it")
                    color: Music.playbackError ? Theme.danger : Theme.muted
                    font.family: Theme.font
                    font.pixelSize: 11 }
                // Seek: real position/duration; dim and inert until
                // the player reports a seekable stream.
                Row { width: parent.width; spacing: 6
                    Text { width: 34; anchors.verticalCenter: parent.verticalCenter
                           horizontalAlignment: Text.AlignRight
                           text: win.fmtTime(win.seekDrag >= 0
                                             ? win.seekDrag * Music.durationMs
                                             : Music.positionMs)
                           color: Theme.muted; font.family: Theme.monoFont
                           font.pixelSize: 10 }
                    Item { id: seekTrack
                           width: parent.width - 80; height: 14
                           anchors.verticalCenter: parent.verticalCenter
                           opacity: Music.seekable ? 1 : 0.4
                        Rectangle { anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width; height: 4; radius: 2
                                    color: Theme.separator }
                        Rectangle { anchors.verticalCenter: parent.verticalCenter
                                    height: 4; radius: 2; color: win.musicRed
                                    width: parent.width * (win.seekDrag >= 0
                                        ? win.seekDrag
                                        : Music.durationMs > 0
                                          ? Music.positionMs / Music.durationMs
                                          : 0) }
                        Rectangle { width: 10; height: 10; radius: 5
                                    color: "white"
                                    border.color: Theme.dark ? Theme.hairline
                                                  : Qt.rgba(0, 0, 0, 0.30)
                                    border.width: 1
                                    anchors.verticalCenter: parent.verticalCenter
                                    x: Math.max(0, Math.min(parent.width - 10,
                                        parent.width * (win.seekDrag >= 0
                                            ? win.seekDrag
                                            : Music.durationMs > 0
                                              ? Music.positionMs / Music.durationMs
                                              : 0) - 5)) }
                        MouseArea { anchors.fill: parent
                                    enabled: Music.seekable
                                    onPressed: mouse => {
                                        win.seekDrag = Math.max(0, Math.min(1,
                                            mouse.x / seekTrack.width)) }
                                    onPositionChanged: mouse => {
                                        if (pressed)
                                            win.seekDrag = Math.max(0, Math.min(1,
                                                mouse.x / seekTrack.width)) }
                                    onReleased: {
                                        if (win.seekDrag >= 0)
                                            Music.seek(win.seekDrag
                                                       * Music.durationMs)
                                        win.seekDrag = -1 } } }
                    Text { width: 34; anchors.verticalCenter: parent.verticalCenter
                           text: Music.durationMs > 0
                                 ? "-" + win.fmtTime(Music.durationMs
                                     - (win.seekDrag >= 0
                                        ? win.seekDrag * Music.durationMs
                                        : Music.positionMs))
                                 : "\u2014:\u2014"
                           color: Theme.muted; font.family: Theme.monoFont
                           font.pixelSize: 10 } } } } }
        Row { id: nowActions
              anchors.right: parent.right; anchors.rightMargin: 16
              anchors.verticalCenter: parent.verticalCenter; spacing: 4
            IconBtn { kind: "lyrics"
                      label: win.showLyrics ? qsTr("Hide lyrics")
                                            : qsTr("Lyrics")
                      tipBelow: false; btnEnabled: !!win.nowPath
                      active: win.showLyrics
                      visible: !win.mini && nowBar.width >= 760
                      onClicked: {
                          win.showLyrics = !win.showLyrics
                          if (win.showLyrics) {
                              win.showQueue = false
                              win.lyricsFollow = true
                              Music.reloadLyrics()
                          } } }
            IconBtn { kind: "heart"; visible: !win.mini
                      label: qsTr("Favourite current track")
                      tipBelow: false; btnEnabled: !!win.nowPath
                      active: win.trackByPath(win.nowPath)
                              ? win.trackByPath(win.nowPath).favourite : false
                      onClicked: Music.toggleFavourite(win.nowPath) }
            IconBtn { kind: "queue"; visible: !win.mini
                      label: qsTr("Up Next"); tipBelow: false
                      active: win.showQueue
                      onClicked: {
                          win.showQueue = !win.showQueue
                          if (win.showQueue) win.showLyrics = false } }
            IconBtn { kind: Music.muted || Music.volume === 0
                            ? "mute" : "volume"
                      label: Music.muted ? qsTr("Unmute") : qsTr("Mute")
                      tipBelow: false
                      visible: !win.mini && nowBar.width >= 760
                      onClicked: Music.setMuted(!Music.muted) }
            Item { id: volumeTrack; width: 72; height: 28
                   anchors.verticalCenter: parent.verticalCenter
                   visible: !win.mini && nowBar.width >= 760
                Rectangle { anchors.verticalCenter: parent.verticalCenter
                            width: parent.width; height: 4; radius: 2
                            color: Theme.separator }
                Rectangle { anchors.verticalCenter: parent.verticalCenter
                            height: 4; radius: 2; color: Theme.text
                            width: parent.width
                                   * (Music.muted ? 0 : Music.volume) }
                Rectangle { width: 12; height: 12; radius: 6; color: "white"
                            border.color: Theme.dark ? Theme.hairline
                                          : Qt.rgba(0, 0, 0, 0.30)
                            border.width: 1
                            anchors.verticalCenter: parent.verticalCenter
                            x: Math.max(0, Math.min(parent.width - 12,
                                parent.width
                                * (Music.muted ? 0 : Music.volume) - 6)) }
                MouseArea { anchors.fill: parent
                            function apply(mx) {
                                Music.setVolume(Math.max(0, Math.min(1,
                                    mx / volumeTrack.width)))
                                if (Music.volume > 0) Music.setMuted(false)
                            }
                            onPressed: mouse => apply(mouse.x)
                            onPositionChanged: mouse => {
                                if (pressed) apply(mouse.x) } } }
            Rectangle { id: speedBtn; visible: !win.mini
                        width: 44; height: 28; radius: 14
                        anchors.verticalCenter: parent.verticalCenter
                        objectName: "localFocus"; activeFocusOnTab: true
                        Keys.onSpacePressed: speedBtn.openMenu()
                        Keys.onReturnPressed: speedBtn.openMenu()
                        function openMenu() {
                            var steps = [0.5, 0.75, 1, 1.25, 1.5, 2]
                            speedMenu.model = steps.map(function(r) {
                                return { label: win.rateLabel(r),
                                         id: "rate:" + r,
                                         checked: Math.abs(Music.playbackRate - r) < 0.001 } })
                            var pt = speedBtn.mapToItem(null, 0, 0)
                            speedMenu.openAt(pt.x - 60, pt.y - 190) }
                        color: speedArea.containsMouse ? Theme.hover
                                                       : "transparent"
                        border.width: speedBtn.activeFocus ? 2 : 0
                        border.color: Theme.accent
                        Text { anchors.centerIn: parent
                               text: win.rateLabel(Music.playbackRate)
                               color: Music.playbackRate === 1
                                      ? Theme.muted : Theme.accent
                               font.family: Theme.monoFont
                               font.pixelSize: 12
                               font.weight: Font.DemiBold }
                        MouseArea { id: speedArea; anchors.fill: parent
                                    hoverEnabled: true
                                    onClicked: speedBtn.openMenu() }
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Playback speed %1")
                            .arg(win.rateLabel(Music.playbackRate)) }
            IconBtn { kind: win.mini ? "expand" : "mini"
                      label: win.mini ? qsTr("Exit Mini Player")
                                      : qsTr("Mini Player")
                      tipBelow: false
                      onClicked: win.toggleMini() } }
    }
    GlassContextMenu { id: speedMenu
        onTriggered: (index, id) => {
            if (id.indexOf("rate:") === 0)
                Music.setPlaybackRate(parseFloat(id.slice(5))) } }

    // ---- menus + sheet ----------------------------------------------
    GlassContextMenu {
        id: trackMenu
        property string path: ""
        function rebuild() {
            var items = [
                { label: qsTr("Play"), id: "play" },
                { label: qsTr("Add to Up Next"), id: "queue" },
                { label: qsTr("Favourite"), id: "fav" },
                { separator: true }
            ]
            var pls = Music.playlists
            for (var i = 0; i < pls.length; i++)
                items.push({ label: qsTr("Add to “%1”").arg(pls[i].name),
                             id: "pl:" + pls[i].name })
            if (win.view === "playlist")
                items.push({ label: qsTr("Remove from This Playlist"),
                             id: "unpl" })
            items.push({ separator: true })
            items.push({ label: qsTr("Open in Default Player"),
                         id: "external" })
            items.push({ label: qsTr("Show in Folder"), id: "reveal" })
            trackMenu.model = items
        }
        onTriggered: (index, id) => {
            if (id === "play") win.play(trackMenu.path)
            else if (id === "external") Music.openExternally(trackMenu.path)
            else if (id === "queue") {
                Music.enqueue(trackMenu.path); win.showQueue = true
            }
            else if (id === "fav") Music.toggleFavourite(trackMenu.path)
            else if (id === "unpl")
                Music.removeFromPlaylist(win.playlistName, trackMenu.path)
            else if (id === "reveal") Music.revealInFolder(trackMenu.path)
            else if (id.indexOf("pl:") === 0)
                Music.addToPlaylist(id.substring(3), trackMenu.path)
        }
    }
    GlassContextMenu {
        id: playlistMenu
        property string name: ""
        model: [
            { label: qsTr("Open Playlist"), id: "open" },
            { label: qsTr("Rename Playlist\u2026"), id: "rename" },
            { separator: true },
            { label: qsTr("Delete Playlist"), id: "delete", danger: true }
        ]
        onTriggered: (index, id) => {
            if (id === "open") {
                win.setView("playlist")
                win.playlistName = playlistMenu.name
            } else if (id === "rename") {
                renameSheet.oldName = playlistMenu.name
                renameField.text = playlistMenu.name
                renameSheet.open()
                renameFieldFocus.restart()
            } else if (id === "delete") {
                deletePlaylistDialog.name = playlistMenu.name
                deletePlaylistDialog.open()
            }
        }
    }
    GlassDialog {
        id: deletePlaylistDialog
        property string name: ""
        destructive: true
        title: qsTr("Delete Playlist?")
        message: qsTr("\u201c%1\u201d will be deleted. The songs stay in your library.")
                     .arg(deletePlaylistDialog.name)
        confirmLabel: qsTr("Delete")
        onConfirmed: {
            if (win.playlistName === deletePlaylistDialog.name)
                win.setView("songs")
            Music.deletePlaylist(deletePlaylistDialog.name)
        }
    }
    Timer { id: playlistFieldFocus; interval: 60
            onTriggered: if (playlistNameField.children.length > 0)
                             playlistNameField.children[0].forceActiveFocus() }
    Timer { id: renameFieldFocus; interval: 60
            onTriggered: if (renameField.children.length > 0)
                             renameField.children[0].forceActiveFocus() }
    GlassSheet {
        id: newPlaylistSheet
        title: qsTr("New Playlist")
        sheetHeight: 232
        Column { width: parent.width; spacing: 12
            Text { width: parent.width; wrapMode: Text.Wrap
                   text: qsTr("Right-click a track to add it to a playlist.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.fontSize; lineHeight: 1.3 }
            GlassTextField { id: playlistNameField; width: parent.width
                             placeholder: qsTr("Playlist name")
                             onAccepted: if (createPlaylistBtn.enabled)
                                             createPlaylistBtn.clicked() }
            Text { height: 16; width: parent.width; elide: Text.ElideRight
                   text: Music.error; color: Theme.danger
                   font.family: Theme.font; font.pixelSize: 12 }
            Row { anchors.right: parent.right; spacing: 8
                GlassButton { label: qsTr("Cancel")
                              onClicked: newPlaylistSheet.close() }
                GlassButton { id: createPlaylistBtn; label: qsTr("Create")
                              primary: true
                              enabled: playlistNameField.text.trim().length > 0
                              onClicked: {
                                  if (Music.createPlaylist(playlistNameField.text)) {
                                      win.setView("playlist")
                                      win.playlistName = playlistNameField.text.trim()
                                      playlistNameField.text = ""
                                      newPlaylistSheet.close()
                                  }
                              } }
            }
        }
    }
    GlassSheet {
        id: renameSheet
        property string oldName: ""
        title: qsTr("Rename Playlist")
        sheetHeight: 216
        Column { width: parent.width; spacing: 12
            GlassTextField { id: renameField; width: parent.width
                             placeholder: qsTr("Playlist name")
                             onAccepted: if (renameBtn.enabled)
                                             renameBtn.clicked() }
            Text { height: 16; width: parent.width; elide: Text.ElideRight
                   text: Music.error; color: Theme.danger
                   font.family: Theme.font; font.pixelSize: 12 }
            Row { anchors.right: parent.right; spacing: 8
                GlassButton { label: qsTr("Cancel")
                              onClicked: renameSheet.close() }
                GlassButton { id: renameBtn; label: qsTr("Rename")
                              primary: true
                              enabled: renameField.text.trim().length > 0
                                       && renameField.text.trim()
                                          !== renameSheet.oldName
                              onClicked: {
                                  if (Music.renamePlaylist(renameSheet.oldName,
                                                           renameField.text)) {
                                      if (win.playlistName === renameSheet.oldName)
                                          win.playlistName = renameField.text.trim()
                                      renameSheet.close()
                                  }
                              } }
            }
        }
    }
    Connections { target: Music
        function onRaiseRequested() { win.show(); win.raise()
                                      win.requestActivate() }
        function onCurrentPathChanged() {
            win.lyricsFollow = true
            if (Music.currentPath) win.selected = Music.currentPath }
        // Settings > Accessibility > Captions > Prefer closed
        // captions: a track with lyrics opens the panel by itself.
        // Closing it by hand sticks for this track; the next track
        // (or turning the row on mid-track) opens it again.
        function onLyricsChanged() { win.maybeOpenLyrics() }
        function onCaptionsPreferredChanged() {
            win.maybeOpenLyrics() } }
    function maybeOpenLyrics() {
        if (Music.captionsPreferred && Music.currentPath
                && Music.lyricsLines.length > 0 && !win.showLyrics) {
            win.showQueue = false
            win.showLyrics = true
        }
    }
    Shortcut { sequence: "Ctrl+R"; onActivated: Music.rescan() }
    Shortcut { sequence: "Ctrl+Shift+M"; onActivated: win.toggleMini() }
    Shortcut { sequence: "Ctrl+L"
               enabled: !!win.nowPath && !win.mini
               onActivated: {
                   win.showLyrics = !win.showLyrics
                   if (win.showLyrics) {
                       win.showQueue = false
                       win.lyricsFollow = true
                       Music.reloadLyrics()
                   } } }
    Shortcut { sequence: "Escape"
               enabled: (win.mini || win.query.length > 0)
                        && !newPlaylistSheet.visible
                        && !renameSheet.visible
                        && !deletePlaylistDialog.visible
               onActivated: {
                   if (win.mini) win.toggleMini()
                   else searchPill.text = "" } }
    Shortcut { sequence: "Up"
               enabled: !searchPill.focused && !newPlaylistSheet.visible
                        && !renameSheet.visible
                        && !deletePlaylistDialog.visible
               onActivated: win.moveSelection(-1) }
    Shortcut { sequence: "Down"
               enabled: !searchPill.focused && !newPlaylistSheet.visible
                        && !renameSheet.visible
                        && !deletePlaylistDialog.visible
               onActivated: win.moveSelection(1) }
    Shortcut { sequence: "Space"
               enabled: (win.selected.length > 0 || win.nowPath.length > 0)
                        && win.focusIsBare()
                        && !searchPill.focused
                        && !newPlaylistSheet.visible && !renameSheet.visible
                        && !deletePlaylistDialog.visible
               onActivated: win.togglePlay() }
    Shortcut { sequence: "Ctrl+F"
               onActivated: { win.setView("songs"); searchPill.focusInput() } }
    Shortcut { sequence: "Return"
               enabled: win.selected.length > 0 && !searchPill.focused
                        && win.focusIsBare()
                        && !newPlaylistSheet.visible && !renameSheet.visible
                        && !deletePlaylistDialog.visible
               onActivated: win.play(win.selected) }
}
