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
// Radio: live public stations (backend catalogue, fallback stream
// URLs, connecting/Live/stopped/unavailable stated honestly, the
// stream's own title when it sends one) above stations mixed from
// the local library. Volume lives in the Radio header + now bar.
// Genres / Composers group the embedded genre/composer tags the
// backend reads at scan time (ID3/FLAC/Ogg/Opus/MP4/WAV);
// untagged tracks stay out of those views and the empty state says where tags come from.
// Tags are editable (right-click a track, Edit Tags): the sheet
// shows the file's embedded values (date and track included)
// -- never the filename/folder
// fallback -- and saving rewrites ID3v2 / FLAC / Ogg Vorbis+Opus
// comments, WAV id3 chunks and MP4/M4A atoms atomically in the
// backend, preserving everything not edited; a file that
// cannot be rewritten safely opens the sheet with the reason
// stated and Save disabled. Ctrl/Cmd+click (Shift for a
// range) multi-selects tracks; right-clicking the set opens
// batch Edit Tags -- only Apply-ticked fields are written,
// with a per-file updated/unchanged/refused/skipped report.
// The library scan runs off the UI thread: the sidebar shows a
// running count (no invented percentage -- the total is unknown
// until the walk ends) with a cancel button; cancelling keeps the
// previous library, and results publish all at once on completion.
GlassWindow {
    id: win
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    sidebarPaneWidth: win.mini ? 0 : sidebar.width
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
    minimumWidth: win.mini ? 320 : 760
    minimumHeight: win.mini ? 188 : 520
    visible: true; title: qsTr("Music")
    // Arrow/Tab focus used to walk below the fold of the track,
    // queue, sidebar and grid flickables (focused row clipped):
    // reveal it in its innermost scroller.
    onActiveFocusItemChanged: {
        var item = win.activeFocusItem
        if (!item) return
        for (var n = item.parent; n; n = n.parent) {
            if (n.contentY === undefined
                    || n.contentHeight === undefined
                    || n.contentItem === undefined) continue
            var pos = item.mapToItem(n.contentItem, 0, 0)
            if (n.contentHeight > n.height
                    && item.height < n.height) {
                if (pos.y < n.contentY)
                    n.contentY = Math.max(0, pos.y - 8)
                else if (pos.y + item.height
                         > n.contentY + n.height)
                    n.contentY = Math.min(
                        n.contentHeight - n.height,
                        pos.y + item.height - n.height + 8)
            }
            if (n.contentWidth > n.width
                    && item.width < n.width) {
                if (pos.x < n.contentX)
                    n.contentX = Math.max(0, pos.x - 8)
                else if (pos.x + item.width
                         > n.contentX + n.width)
                    n.contentX = Math.min(
                        n.contentWidth - n.width,
                        pos.x + item.width - n.width + 8)
            }
            return
        }
    }
    color: "transparent" // Liquid Glass body from GlassWindow
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        // Screenshot QA hooks (inert in normal use, Calculator precedent).
        var args = Qt.application.arguments
        if (args.indexOf("--now-playing") >= 0) win.nowPlaying = true
        for (var i = 0; i < args.length; i++) {
            if (args[i].indexOf("--view=") === 0) {
                var v = args[i].substring(7)
                if (["home","radio","songs","albums","artists","genres",
                     "composers","favourites","recent",
                     "allplaylists"].indexOf(v) >= 0)
                    win.view = v
            }
        }
        for (var r = 0; r < args.length; r++)
            if (args[r].indexOf("--play-radio=") === 0) {
                win.view = "radio"
                Music.playRadio(args[r].substring(13))
            }
        if (args.indexOf("--mini") >= 0) win.toggleMini()
        if (args.indexOf("--mini-large") >= 0) {
            if (!win.mini) win.toggleMini()
            win.toggleMiniLarge()
        }
    }

    property string view: "home"    // home|radio|allplaylists|songs|albums|artists|genres|composers|favourites|recent|playlist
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
    // Multi-selection for batch tag editing: Ctrl/Cmd+click
    // toggles a track, Shift+click extends from the selected
    // row, a plain click collapses back to one. Right-clicking
    // inside the set offers "Edit Tags for N Tracks…".
    property var checkedPaths: []
    function isChecked(path) {
        return win.checkedPaths.indexOf(path) >= 0
    }
    function toggleChecked(path) {
        var next = win.checkedPaths.slice()
        var at = next.indexOf(path)
        if (at >= 0) next.splice(at, 1); else next.push(path)
        win.checkedPaths = next
    }
    function checkRange(toPath) {
        var list = win.currentTracks
        var from = -1, to = -1
        for (var i = 0; i < list.length; i++) {
            if (list[i].path === win.selected) from = i
            if (list[i].path === toPath) to = i
        }
        if (from < 0 || to < 0) { win.toggleChecked(toPath); return }
        var next = []
        for (var j = Math.min(from, to); j <= Math.max(from, to); j++)
            next.push(list[j].path)
        win.checkedPaths = next
    }
    readonly property string nowPath: Music.currentPath
    readonly property var queue: Music.queue   // Up Next paths (backend)
    property bool showQueue: false
    property bool nowPlaying: false
    property bool showLyrics: false
    property bool lyricsFollow: true
    readonly property int lyricsActive: Music.lyricsSynced
        ? Music.lyricsIndexAt(Music.positionMs) : -1
    readonly property bool shuffle: Music.shuffle
    readonly property bool repeat: Music.repeatOne
    property real seekDrag: -1      // 0..1 while dragging, else -1
    // Sort is per view/playlist/filter (batch787 F1): sorting
    // Songs must never reorder a playlist, Favourites, Search or
    // Recently Added, and a third click on the sorted header
    // restores that view's own order. "" = view order.
    property var sortByView: ({})
    readonly property string sortScope:
        win.view === "playlist" ? "playlist:" + win.playlistName
        : win.albumFilter ? "album:" + win.albumFilter + "|"
                            + win.albumArtistFilter
        : win.artistFilter ? "artist:" + win.artistFilter
        : win.genreFilter ? "genre:" + win.genreFilter
        : win.composerFilter ? "composer:" + win.composerFilter
        : win.view
    readonly property var _sortState: win.sortByView[win.sortScope]
    readonly property string sortKey:
        win._sortState ? win._sortState.key : ""
    readonly property bool sortAscending:
        win._sortState ? win._sortState.ascending : true
    property string _sortFocusPath: ""
    // Mini player (macOS Window > Mini Player): same window shrunk
    // to artwork + transport; library state untouched, Esc or the
    // expand button returns to the exact previous size.
    property bool sidebarOpen: true
    property bool mini: false
    property bool miniLarge: false   // mini Large Artwork state
    property int savedWidth: 1120
    property int savedHeight: 740
    function miniHeight() {
        // Mac morph (V1 f371-395): compact 320x188 (scrub +
        // time labels + volume row, batch957 F7), Large Artwork
        // 320x292, queue/lyrics 320x920 clamped to the screen
        // (batch953 F9: fixed 920 overflowed short displays).
        var cap = win.screen ? Math.max(320, win.screen.height - 48) : 920
        if (win.showQueue || win.showLyrics) return Math.min(920, cap)
        return Math.min(win.miniLarge ? 292 : 188, cap)
    }
    property var _npReturnFocus: null
    function openNowPlaying() {
        win._npReturnFocus = win.activeFocusItem
        win.nowPlaying = true
        npClose.forceActiveFocus()
    }
    function closeNowPlaying() {
        win.nowPlaying = false
        if (win._npReturnFocus && win._npReturnFocus.visible)
            win._npReturnFocus.forceActiveFocus()
        win._npReturnFocus = null
    }
    function openTrackMenu(path, item, mx, my) {
        var pt = item.mapToItem(win, mx, my)
        trackMenu.path = path
        trackMenu.rebuild()
        trackMenu.openAt(pt.x, pt.y)
    }
    function pruneSelection() {
        var vis = {}
        for (var i = 0; i < win.currentTracks.length; i++)
            vis[win.currentTracks[i].path] = true
        win.checkedPaths = win.checkedPaths.filter(
            function(path) { return vis[path] })
        if (win.selected && !vis[win.selected]
                && win.selected !== win.nowPath)
            win.selected = ""
    }
    function toggleMini() {
        if (!win.mini) {
            win.savedWidth = win.width; win.savedHeight = win.height
            win.nowPlaying = false
            win.mini = true
            win.width = 320; win.height = win.miniHeight()
        } else {
            win.mini = false; win.miniLarge = false
            win.width = Math.max(760, win.savedWidth)
            win.height = Math.max(520, win.savedHeight)
        }
    }
    function toggleMiniLarge() {
        win.miniLarge = !win.miniLarge
        if (win.mini) win.height = win.miniHeight()
    }
    function toggleMiniPanel(which) {
        if (which === "queue") {
            win.showQueue = !win.showQueue
            if (win.showQueue) win.showLyrics = false
        } else {
            win.showLyrics = !win.showLyrics
            if (win.showLyrics) {
                win.showQueue = false; win.lyricsFollow = true
                Music.reloadLyrics()
            }
        }
        if (win.mini) win.height = win.miniHeight()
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
    // Danger/accent as small text/glyph use Theme.dangerText /
    // Theme.accentText (walked to >=4.5:1; the old local copies
    // kept raw Theme.danger in dark, ~4.0:1, and a flat 1.4x
    // accent step that pale accents could still miss).
    // Track-table columns drop out as the main area narrows
    // (queue/lyrics open at minimum width left the title column
    // 43px wide, artwork covering the text).
    readonly property real mainWidth: win.width - 224
        - (win.showLyrics || win.showQueue ? 336 : 8)
    // No Time/Format/Size columns: durations are not scanned, so
    // Time read --:-- on every row but the playing one, and
    // Format/Size are not Music table grammar. Reserve is just
    // the hover heart + play buttons at the row's right edge.
    readonly property int trackFlexSubtract: 84
    // Narrow main area (batch787 F2): Album drops first, then
    // Artist (mac column grammar); hidden headers leave Tab/AT
    // entirely (inapplicable removed, never faded) and rows use
    // the same fractions so header and rows always agree.
    readonly property bool showAlbumCol: win.mainWidth >= 520
    readonly property bool showArtistCol: win.mainWidth >= 360
    readonly property real titleColFrac: !win.showArtistCol ? 1
        : !win.showAlbumCol ? 0.62 : 0.47
    readonly property real artistColFrac: !win.showAlbumCol ? 0.38 : 0.29
    readonly property real albumColFrac: 0.24

    readonly property string viewTitle: {
        if (win.view === "home") return qsTr("Home")
        if (win.view === "search") return qsTr("Search")
        if (win.view === "radio") return qsTr("Radio")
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
    readonly property var trackMap: {
        var map = {}, t = Music.tracks
        for (var i = 0; i < t.length; i++) map[t[i].path] = t[i]
        return map
    }
    function trackByPath(path) {
        return win.trackMap[path] || null
    }
    function viewTracks() {
        var dep = Music.tracks.length + Music.playlists.length
        var out
        if (win.view === "search" && win.query.length === 0) return []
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
                return win.compareTracks(a, b, key, dir)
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
                             hue: win.hueFor(win.artworkSeed(t[i].album, aa)) }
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
                     hue: win.hueFor(win.artworkSeed(n, "")) }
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
        var t = text === null || text === undefined ? "" : String(text)
        var h = 0
        for (var i = 0; i < t.length; i++)
            h = (h * 31 + t.charCodeAt(i)) % 360
        return h / 360
    }
    // Canonical artwork seed (batch472 F3): every surface seeds
    // album + NUL + albumArtist through here, so the playing
    // album matches its grid tile, "AB"+"C" never collides with
    // "A"+"BC", and unknown/no-track is one fallback everywhere.
    function artworkSeed(album, albumArtist) {
        var a = album === null || album === undefined
                ? "" : String(album)
        var aa = albumArtist === null || albumArtist === undefined
                 ? "" : String(albumArtist)
        if (!a && !aa) return "\u0000Music"
        return a + "\u0000" + aa
    }
    function artworkSeedForTrack(track) {
        return track ? win.artworkSeed(track.album,
                                       track.albumArtist || track.artist)
                     : win.artworkSeed("", "")
    }
    function play(path) {
        if (!path) return
        win.selected = path
        // Context = the visible list, so Next/end-of-track walk it
        // once Up Next is empty (backend owns queue/shuffle/repeat).
        Music.playTrack(path, win.currentTracks.map(
                            function(t) { return t.path }))
    }
    // Radio = local stations only: genre/artist/favourites mixes
    // shuffled from the real library (no streaming service, no
    // copied station content).
    function playMix(kind, name) {
        var list = Music.tracks.filter(function(tr) {
            return kind === "genre" ? win.hasValue(tr.genres, name)
                 : kind === "artist" ? tr.artist === name
                 : kind === "all" ? true
                 : tr.favourite })
        if (list.length === 0) return
        Music.setShuffle(true)
        win.setView("songs")
        if (kind === "genre") win.genreFilter = name
        else if (kind === "artist") win.artistFilter = name
        else if (kind === "favourites") win.view = "favourites"
        win.play(list[Math.floor(Math.random() * list.length)].path)
    }
    function radioStateLabel() {
        if (Music.radioState === "playing") return qsTr("Live")
        if (Music.radioState === "connecting") return qsTr("Connecting…")
        if (Music.radioState === "unavailable") return qsTr("Unavailable")
        if (Music.radioState === "stopped") return qsTr("Stopped")
        return ""
    }
    function togglePlay() {
        if (Music.isRadio) { Music.togglePlayPause(); return }
        // Play/Pause acts on PLAYBACK, never on the selection:
        // selecting another row then pressing Play used to hijack
        // the playing track. Selection only seeds a cold start.
        if (win.nowPath) Music.togglePlayPause()
        else if (win.queue.length > 0) Music.togglePlayPause() // Up Next head
        else if (win.selected) win.play(win.selected)
        else if (win.currentTracks.length > 0)
            win.play(win.currentTracks[0].path)
        else Music.togglePlayPause()
    }
    function nextTrack() {
        if (Music.isRadio) return // live station: no next track
        // Fresh launch: backend has no context yet, Next was dead
        // while enabled. Seed from the visible list instead.
        if (!win.nowPath && win.queue.length > 0) Music.next()
        else if (!win.nowPath && win.currentTracks.length > 0)
            win.play(win.currentTracks[0].path)
        else Music.next()
    }
    function fmtTime(ms) {
        if (!ms || ms <= 0) return "0:00" // elapsed at start, not unknown
        var total = Math.floor(ms / 1000)
        var m = Math.floor(total / 60), sec = total % 60
        return m + ":" + (sec < 10 ? "0" : "") + sec
    }
    function setView(v) {
        if (win.view !== v) viewFade.restart()
        // batch953 F5: query only filters visibly in Search;
        // leaving Search must not silently shrink other views.
        if (v !== "search") { win.query = ""; searchCapsule.text = "" }
        win.view = v
        Qt.callLater(win.pruneSelection)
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
    // Music collation (batch787 F4): case/diacritic-insensitive,
    // leading The/A/An skipped, numeric chunks compared as
    // numbers (Track 2 before Track 10). Empty/missing values
    // stay grouped last in BOTH directions, never the literal
    // string "undefined" under U.
    function collateKey(v) {
        var t = (v === undefined || v === null) ? "" : String(v)
        t = t.trim().toLowerCase()
        t = t.replace(/^(the|a|an)\s+/, "")
        if (t.normalize)
            t = t.normalize("NFD").replace(/[\u0300-\u036f]/g, "")
        return t
    }
    function compareText(av, bv) {
        var a = win.collateKey(av), b = win.collateKey(bv)
        if (a.length === 0 || b.length === 0)
            return a.length === b.length ? 0 : (a.length === 0 ? 1 : -1)
        var ac = a.match(/\d+|\D+/g) || [], bc = b.match(/\d+|\D+/g) || []
        for (var i = 0; i < Math.min(ac.length, bc.length); i++) {
            var an = /^\d+$/.test(ac[i]), bn = /^\d+$/.test(bc[i])
            if (an && bn) {
                var d = parseInt(ac[i], 10) - parseInt(bc[i], 10)
                if (d !== 0) return d < 0 ? -1 : 1
            } else if (ac[i] !== bc[i])
                return ac[i] < bc[i] ? -1 : 1
        }
        return ac.length === bc.length ? 0
             : (ac.length < bc.length ? -1 : 1)
    }
    function trackNo(t) {
        var m = String(t.track || "").match(/^(\d+)/)
        return m ? parseInt(m[1], 10) : 0
    }
    function compareTracks(a, b, key, dir) {
        var ae = win.collateKey(a[key]).length === 0
        var be = win.collateKey(b[key]).length === 0
        if (ae || be) return ae === be ? 0 : (ae ? 1 : -1)
        var r = win.compareText(a[key], b[key])
        if (r === 0 && key === "album") {
            r = win.compareText(a.artist, b.artist)
            if (r === 0) r = win.trackNo(a) - win.trackNo(b)
        } else if (r === 0 && key === "artist") {
            r = win.compareText(a.album, b.album)
            if (r === 0) r = win.trackNo(a) - win.trackNo(b)
        } else if (r === 0 && key === "title")
            r = win.compareText(a.artist, b.artist)
        if (r === 0) r = win.compareText(a.title, b.title)
        return (r < 0 ? -1 : r > 0 ? 1 : 0) * dir
    }
    // Three-state cycle per view (batch787 F1): ascending ->
    // descending -> the view's own order again.
    function toggleSort(key) {
        var next = {}
        for (var k in win.sortByView) next[k] = win.sortByView[k]
        if (win.sortKey !== key)
            next[win.sortScope] = { key: key, ascending: true }
        else if (win.sortAscending)
            next[win.sortScope] = { key: key, ascending: false }
        else delete next[win.sortScope]
        win.sortByView = next
        Qt.callLater(win.revealAfterSort)
    }
    function clearSort() {
        if (win.sortKey.length === 0) return
        var next = {}
        for (var k in win.sortByView) next[k] = win.sortByView[k]
        delete next[win.sortScope]
        win.sortByView = next
        Qt.callLater(win.revealAfterSort)
    }
    // Re-sorting recreates row delegates (batch787 F3): keep the
    // selected/playing row on screen and restore row focus by
    // path if the resort destroyed it.
    function revealAfterSort() {
        var list = win.currentTracks
        var target = win.selected || win.nowPath
        var at = -1
        for (var i = 0; i < list.length; i++)
            if (list[i].path === target) at = i
        if (at >= 0)
            trackList.positionViewAtIndex(at, ListView.Contain)
        if (win._sortFocusPath.length > 0
                && win.roleOf(win.activeFocusItem)
                   === Accessible.NoRole) {
            for (var j = 0; j < list.length; j++)
                if (list[j].path === win._sortFocusPath) {
                    trackList.focusTrack(j); break
                }
        }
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

    // Icons are GlassIcon directly (Vision names); the old local
    // Icon wrapper only aliased kind/stroke/filled onto it.
    component IconBtn: Rectangle {
        id: btn
        property string icon: ""
        property string label: ""
        property bool active: false
        // Toggle buttons (shuffle, repeat, favourite, panels)
        // announce as check boxes with a real checked state,
        // not plain buttons carrying a stray selected flag.
        property bool toggle: false
        property bool btnEnabled: true
        property bool tabStop: true
        property bool tipBelow: true
        property color ink: Theme.text
        signal clicked()
        objectName: "localFocus"
        width: 34; height: 28; radius: 14
        border.color: btn.activeFocus ? Theme.focusRing : "transparent"
        border.width: btn.activeFocus ? 1 : 0
        activeFocusOnTab: btn.btnEnabled && btn.tabStop
        Keys.onSpacePressed: if (btn.btnEnabled) btn.clicked()
        Keys.onReturnPressed: if (btn.btnEnabled) btn.clicked()
        Keys.onEnterPressed: if (btn.btnEnabled) btn.clicked()
        scale: btnArea.pressed && btn.btnEnabled && !Theme.reduceMotion
               ? Theme.pressScale : 1
        Behavior on scale { NumberAnimation { duration: Theme.reduceMotion ? 0 : 80
                                              easing.type: Easing.OutCubic } }
        color: btnArea.pressed && btn.btnEnabled ? Theme.selection
             : btn.active && btn.icon !== "heart" && btn.btnEnabled
               ? Theme.selection
             : (btnArea.containsMouse && btn.btnEnabled ? Theme.hover
                                                        : "transparent")
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        GlassIcon { anchors.centerIn: parent; name: btn.icon
               width: 18; height: 18
               weight: btn.active && btn.icon === "heart" ? "fill" : "bold"
               color: !btn.btnEnabled ? Theme.disabledText
                     : btn.active && btn.icon === "heart" ? win.musicRed
                     : btn.active ? win.musicRed : btn.ink }
        // Tooltip: 450 ms settle (sweeping a bar flashed every
        // label), x clamped inside the window (right-edge
        // buttons ran off-window), auto-flip when the preferred
        // side has no room. Hover stays live while disabled so
        // the label still explains the greyed button.
        readonly property bool _tipWanted: btn.label.length > 0
            && (btnArea.containsMouse || btn.activeFocus)
        property bool _tipShown: false
        property bool _tipAbove: !btn.tipBelow
        property real _tipX: 0
        function _placeTip() {
            var centred = (btn.width - tip.width) / 2
            if (!Window.window) { btn._tipX = centred; return }
            var origin = btn.mapToItem(null, 0, 0)
            var lo = 4 - origin.x
            var hi = Window.window.width - tip.width - 4 - origin.x
            btn._tipX = hi < lo ? lo
                        : Math.max(lo, Math.min(hi, centred))
            var roomBelow = origin.y + btn.height + 6 + tip.height
                            <= Window.window.height - 4
            var roomAbove = origin.y - 6 - tip.height >= 4
            btn._tipAbove = !btn.tipBelow
                ? (roomAbove || !roomBelow)
                : !(roomBelow || !roomAbove)
        }
        on_TipShownChanged: if (btn._tipShown) btn._placeTip()
        on_TipWantedChanged: {
            if (btn._tipWanted) tipTimer.restart()
            else { tipTimer.stop(); btn._tipShown = false }
        }
        Timer { id: tipTimer; interval: 150
                onTriggered: if (btn._tipWanted) btn._tipShown = true }
        Rectangle { id: tip
            visible: opacity > 0.01
            opacity: btn._tipShown ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
            anchors.top: btn._tipAbove ? undefined : parent.bottom
            anchors.topMargin: 6
            anchors.bottom: btn._tipAbove ? parent.top : undefined
            anchors.bottomMargin: 6
            x: btn._tipX
            width: Math.min(tipText.implicitWidth + 16, 240); height: 22
            radius: Theme.radiusChip; z: 60
            color: Theme.panelColor; border.color: Theme.hairline; border.width: 1
            Text { id: tipText; anchors.centerIn: parent
                   textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                   text: tip.opacity > 0.01 ? btn.label : ""
                   width: Math.min(implicitWidth, 224)
                   elide: Text.ElideRight
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.subhead }
        }
        MouseArea { id: btnArea; anchors.fill: parent; hoverEnabled: true
                    onClicked: if (btn.btnEnabled) btn.clicked() }
        Accessible.role: btn.toggle ? Accessible.CheckBox
                                    : Accessible.Button
        Accessible.name: btn.label
        Accessible.checked: btn.toggle && btn.active
        Accessible.onToggleAction: if (btn.btnEnabled) btn.clicked()
        Accessible.onPressAction: if (btn.btnEnabled) btn.clicked()
    }
    component SideRow: Rectangle {
        id: sideRow
        property string label: ""
        property string icon: ""
        property int count: -1
        property bool active: false
        signal clicked()
        signal rightClicked(real mx, real my)
        objectName: "localFocus"
        readonly property bool isSideRow: true
        width: parent ? parent.width : 196
        height: Theme.sidebarRow; radius: Theme.sidebarRowRadius
        border.color: sideRow.activeFocus ? Theme.focusRing : "transparent"
        border.width: sideRow.activeFocus ? 1 : 0
        activeFocusOnTab: true
        Keys.onSpacePressed: sideRow.clicked()
        Keys.onReturnPressed: sideRow.clicked()
        Keys.onEnterPressed: sideRow.clicked()
        Keys.onUpPressed: sideRow._move(-1)
        Keys.onDownPressed: sideRow._move(1)
        function _move(dir) {
            if (!sideRow.parent) return
            var sibs = []
            for (var i = 0; i < sideRow.parent.children.length; ++i) {
                var c = sideRow.parent.children[i]
                if (c.isSideRow && c.visible) sibs.push(c)
            }
            var next = sibs[sibs.indexOf(sideRow) + dir]
            if (next) { next.forceActiveFocus(); next.clicked() }
        }
        color: sideRow.active
               ? (sideArea.containsMouse || sideArea.pressed
                  ? Theme.sidebarSelectionHover : Theme.sidebarSelection)
             : sideArea.pressed ? Theme.sidebarSelection
             : (sideArea.containsMouse ? Theme.hover : "transparent")
        Behavior on color { ColorAnimation { duration: Theme.sidebarFadeMs } }
        GlassIcon { anchors.left: parent.left; anchors.leftMargin: Theme.sidebarPad
               anchors.verticalCenter: parent.verticalCenter
               name: sideRow.icon; width: 18; height: 18; weight: "bold"
               color: sideRow.active ? win.musicRed
                      : Theme.dark ? "white" : "#1c1c20" }
        Text { anchors.left: parent.left; anchors.leftMargin: Theme.sidebarLabelX
               textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
               anchors.right: countText.left; anchors.rightMargin: 6
               anchors.verticalCenter: parent.verticalCenter
               text: sideRow.label; elide: Text.ElideRight
               color: sideRow.active ? win.musicRed
                      : Theme.dark ? "white" : "#1c1c20"
               font.family: Theme.font; font.pixelSize: 14
               font.weight: sideRow.active ? Font.DemiBold : Font.Medium }
        Text { id: countText
               anchors.right: parent.right; anchors.rightMargin: 10
               anchors.verticalCenter: parent.verticalCenter
               visible: sideRow.count >= 0
               // No reserve when countless (label elided early).
               width: visible ? implicitWidth : 0
               text: visible ? sideRow.count : ""; color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.subhead }
        MouseArea { id: sideArea; anchors.fill: parent; hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: mouse => {
                        if (mouse.button === Qt.RightButton)
                            sideRow.rightClicked(mouse.x, mouse.y)
                        else sideRow.clicked()
                    } }
        Accessible.role: Accessible.ListItem; Accessible.name: sideRow.label
        Accessible.selected: sideRow.active
        Accessible.onPressAction: sideRow.clicked()
    }
    // Generated album tile (real embedded cover art is the
    // backend-owned remainder, batch469 F1 — never faked here).
    // Decorative by default (AT-ignored, no pointer grab, parent
    // card owns the click); button:true makes it the mini/now
    // artwork button: Tab + Space/Return/Enter, focus ring,
    // pointing cursor, right/middle/wheel swallowed, gated by
    // `gate` (a track is loaded), enabled and effective opacity.
    component Artwork: Rectangle {
        id: art
        property string seed: ""
        property real corner: 8
        property bool button: false
        property bool gate: true
        signal activated()
        // No Item.effectiveOpacity in QtQuick: walk the parent
        // chain (binding tracks each ancestor opacity/visible).
        readonly property real effOpacity: {
            if (!art.button) return 1
            var o = art.opacity
            for (var p = art.parent; p; p = p.parent) {
                if (p.visible === false) return 0
                if (p.opacity !== undefined) o *= p.opacity
            }
            return o
        }
        readonly property bool interactive: art.button && art.gate
            && art.enabled && art.visible && art.effOpacity > 0.01
        readonly property bool dimmed: !art.enabled
        readonly property real hue: win.hueFor(art.seed)
        // White-note contrast (F4): pale hues (yellow/green/cyan)
        // carry far more luminance at the same HSL lightness, so
        // cap lightness by the hue's own luminance; Increase
        // Contrast deepens both stops further.
        function stopLightness(base, hue) {
            var c = Qt.hsla(hue, 0.55, 0.5, 1)
            function lin(v) { return v <= 0.03928 ? v / 12.92
                : Math.pow((v + 0.055) / 1.055, 2.4) }
            var lum = 0.2126 * lin(c.r) + 0.7152 * lin(c.g)
                    + 0.0722 * lin(c.b)
            return Math.max(0.08, base - 0.20 * Math.min(1, lum / 0.525)
                            - (Theme.increaseContrast ? 0.07 : 0))
        }
        radius: isFinite(art.corner)
                ? Math.max(0, Math.min(art.corner,
                                       Math.min(art.width,
                                                art.height) / 2))
                : Math.min(8, Math.min(art.width, art.height) / 2)
        clip: true
        objectName: art.button ? "localFocus" : ""
        activeFocusOnTab: art.interactive
        Keys.onSpacePressed: if (art.interactive) art.activated()
        Keys.onReturnPressed: if (art.interactive) art.activated()
        Keys.onEnterPressed: if (art.interactive) art.activated()
        Accessible.ignored: !art.button
        Accessible.role: art.button ? Accessible.Button
                                    : Accessible.NoRole
        Accessible.focusable: art.interactive
        Accessible.onPressAction: if (art.interactive) art.activated()
        gradient: Gradient {
            GradientStop { position: 0
                color: Qt.hsla(art.hue, 0.55,
                               art.stopLightness(
                                   Theme.dark ? 0.38 : 0.48,
                                   art.hue), 1) }
            GradientStop { position: 1
                color: Qt.hsla((art.hue + 0.12) % 1, 0.6,
                               art.stopLightness(
                                   Theme.dark ? 0.2 : 0.34,
                                   (art.hue + 0.12) % 1), 1) }
        }
        GlassIcon { anchors.centerIn: parent; name: "music"
               weight: "bold"; color: "white"
               Accessible.ignored: true
               width: Math.min(Math.min(art.width, art.height),
                               Math.max(Math.min(18, Math.min(
                                   art.width, art.height) * 0.42),
                                   Math.min(art.width,
                                            art.height) * 0.42))
               height: width }
        Rectangle { anchors.fill: parent; radius: art.radius
            visible: art.dimmed
            color: Theme.dark
                   ? Qt.rgba(0, 0, 0, 1 - Theme.menuDisabledOpacity)
                   : Qt.rgba(1, 1, 1, 1 - Theme.menuDisabledOpacity) }
        Rectangle { anchors.fill: parent; radius: art.radius
            color: "transparent"
            visible: art.activeFocus && Theme.keyboardNavigation
            border.width: Theme.focusRingWidth
            border.color: Theme.focusRing }
        MouseArea { anchors.fill: parent
            enabled: art.button
            acceptedButtons: Qt.AllButtons
            cursorShape: art.interactive ? Qt.PointingHandCursor
                                         : Qt.ArrowCursor
            onClicked: mouse => {
                if (!art.interactive) return
                Theme.noteMouseFocus()
                art.forceActiveFocus()
                if (mouse.button === Qt.LeftButton) art.activated()
            }
            onWheel: wheel => { wheel.accepted = true } }
    }

    component HeaderCell: Item {
        id: hcell
        property string label: ""
        property string sortKeyName: ""
        property int leftInset: 0
        // A header with no sort key (or no label) is not a
        // control: no Tab stop, no click, no Accessible button
        // (it used to announce "Sort by X / Sorted ascending"
        // with a chevron whenever win.sortKey was also "").
        readonly property bool _live: hcell.enabled && hcell.visible
            && hcell.sortKeyName.length > 0 && hcell.label.length > 0
        readonly property bool _sorted: hcell.sortKeyName.length > 0
            && win.sortKey === hcell.sortKeyName
        // mac button grammar (GlassButton): Space arms on
        // key-down, fires on key-up, Esc/focus-loss/hide cancels;
        // held Return/Enter toggles once, never per auto-repeat
        // (repeat parity used to pick the sort direction).
        property bool _spaceHeld: false
        property bool _returnHeld: false
        property double _lastMouseToggle: 0
        // Header <-> header arrow grammar (batch787 F6): Left/
        // Right walk visible headers, Home/End jump, Down enters
        // the rows, type-ahead jumps by first letter.
        function _siblings() {
            var out = []
            if (!hcell.parent) return out
            var kids = hcell.parent.children
            for (var i = 0; i < kids.length; i++)
                if (kids[i].sortKeyName !== undefined
                        && kids[i].visible) out.push(kids[i])
            return out
        }
        function _moveHeader(dir) {
            var sibs = hcell._siblings()
            var at = sibs.indexOf(hcell)
            if (at < 0 || sibs.length === 0) return
            var next = sibs[Math.max(0, Math.min(
                sibs.length - 1, at + dir))]
            next.forceActiveFocus()
        }
        readonly property bool _pressed: hcell._live
            && ((hcellArea.pressed && hcellArea.containsMouse)
                || hcell._spaceHeld)
        readonly property bool _hover: hcell._live
                                       && hcellArea.containsMouse
        readonly property bool _focused: hcell.activeFocus
            && hcell._live && Theme.keyboardNavigation
        height: 34
        objectName: "localFocus"
        activeFocusOnTab: hcell._live
        onActiveFocusChanged: {
            if (hcell.activeFocus) Theme.noteFocusArrival()
            else { hcell._spaceHeld = false; hcell._returnHeld = false }
        }
        // Switching view / emptying the track list hides the
        // table Column: a focused invisible header must not
        // keep Space/Return toggling sort unseen.
        onVisibleChanged: if (!hcell.visible) {
            hcell._spaceHeld = false; hcell._returnHeld = false
            if (hcell.activeFocus) hcell.focus = false
        }
        onEnabledChanged: if (!hcell.enabled) {
            hcell._spaceHeld = false; hcell._returnHeld = false
            if (hcell.activeFocus) hcell.focus = false
        }
        Keys.onPressed: event => {
            Theme.noteKeyboard()
            if (event.key === Qt.Key_Escape && hcell._spaceHeld) {
                hcell._spaceHeld = false; event.accepted = true; return
            }
            if (!hcell._live) return
            if (event.key === Qt.Key_Escape) {
                // Esc returns to the view's own order (F1/F6).
                win.clearSort(); event.accepted = true; return
            }
            if (event.key === Qt.Key_Left
                    || event.key === Qt.Key_Right) {
                var rtl = Qt.application.layoutDirection
                          === Qt.RightToLeft
                var dir = event.key === Qt.Key_Right ? 1 : -1
                hcell._moveHeader(rtl ? -dir : dir)
                event.accepted = true; return
            }
            if (event.key === Qt.Key_Home
                    || event.key === Qt.Key_End) {
                var sibs = hcell._siblings()
                if (sibs.length > 0)
                    (event.key === Qt.Key_Home ? sibs[0]
                     : sibs[sibs.length - 1]).forceActiveFocus()
                event.accepted = true; return
            }
            if (event.key === Qt.Key_Down) {
                trackList.focusTrack(trackList.focusIndex)
                event.accepted = true; return
            }
            if (event.text && event.text.length === 1
                    && event.text.trim().length === 1) {
                var all = hcell._siblings()
                for (var j = 0; j < all.length; j++)
                    if (all[j].label.toLowerCase().charAt(0)
                            === event.text.toLowerCase()) {
                        all[j].forceActiveFocus(); break
                    }
                event.accepted = true; return
            }
            if (event.key === Qt.Key_Space) {
                if (!event.isAutoRepeat) hcell._spaceHeld = true
                event.accepted = true
            } else if (event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter) {
                if (!event.isAutoRepeat && !hcell._returnHeld) {
                    hcell._returnHeld = true
                    win.toggleSort(hcell.sortKeyName)
                }
                event.accepted = true
            }
        }
        Keys.onReleased: event => {
            if (event.isAutoRepeat) return
            if (event.key === Qt.Key_Return
                    || event.key === Qt.Key_Enter) {
                hcell._returnHeld = false; event.accepted = true; return
            }
            if (event.key !== Qt.Key_Space) return
            if (hcell._spaceHeld && hcell._live)
                win.toggleSort(hcell.sortKeyName)
            hcell._spaceHeld = false; event.accepted = true
        }
        // Files column-header ladder: hover step, pressed step,
        // drag-off un-highlights; ring only for keyboard focus.
        Rectangle { anchors.fill: parent; radius: 6
                    color: hcell._pressed ? Theme.selection
                         : hcell._hover ? Theme.hover
                         : hcell._sorted ? Theme.hover : "transparent"
                    Behavior on color { ColorAnimation {
                        duration: Theme.hoverMs } }
                    border.width: hcell._focused ? 1 : 0
                    border.color: Theme.focusRing }
        Row { anchors.verticalCenter: parent.verticalCenter
              x: hcell.leftInset; spacing: 3
            Text { id: hcellLabel
                   anchors.verticalCenter: parent.verticalCenter
                   width: Math.max(0, Math.min(implicitWidth,
                       hcell.width - hcell.leftInset
                       - (hcell._sorted ? 16 : 4)))
                   text: hcell.label
                   Accessible.ignored: true
                   elide: Qt.application.layoutDirection
                          === Qt.RightToLeft ? Text.ElideLeft
                                             : Text.ElideRight
                   color: !hcell.enabled ? Theme.disabledText
                        : hcell._sorted || hcell._hover ? Theme.text
                                                     : Theme.muted
                   Behavior on color { ColorAnimation {
                       duration: Theme.hoverMs } }
                   font.family: Theme.font
                   font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold }
            GlassIcon { visible: hcell._sorted || hcell._hover
                        Accessible.ignored: true
                        opacity: hcell._sorted ? 1 : 0.55
                        anchors.verticalCenter: parent.verticalCenter
                        name: "chevron-down"; width: 11; height: 11
                        rotation: hcell._sorted && win.sortAscending
                                  ? 180 : 0
                        Behavior on rotation { NumberAnimation {
                            duration: Theme.reduceMotion ? 0 : Theme.fadeMs
                            easing.type: Easing.OutCubic } }
                        color: Theme.muted } }
        MouseArea { id: hcellArea; anchors.fill: parent
                    hoverEnabled: hcell._live
                    enabled: hcell._live
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                     | Qt.MiddleButton
                    // Wheel over the header scrolls the table
                    // (batch787 F5); right/middle are swallowed
                    // on the header, never fall through.
                    onWheel: wheel => {
                        var maxY = Math.max(0,
                            trackList.contentHeight
                            - trackList.height)
                        trackList.contentY = Math.max(0, Math.min(
                            maxY, trackList.contentY
                                  - wheel.angleDelta.y))
                        wheel.accepted = true
                    }
                    onClicked: mouse => {
                        if (mouse.button !== Qt.LeftButton) return
                        // Double-click is one toggle, not two.
                        var now = Date.now()
                        if (now - hcell._lastMouseToggle < 400) return
                        hcell._lastMouseToggle = now
                        Theme.noteMouseFocus()
                        if (!hcell.activeFocus)
                            hcell.forceActiveFocus()
                        win.toggleSort(hcell.sortKeyName)
                    } }
        // Full name on hover only when the label actually elides.
        GlassTooltip { text: hcellLabel.truncated ? hcell.label : ""
                       shown: hcell._hover }
        Accessible.role: hcell._live ? Accessible.ColumnHeader
                                     : Accessible.StaticText
        Accessible.checked: hcell._sorted
        Accessible.name: !hcell._live ? hcell.label
            : !hcell._sorted ? qsTr("Sort by %1").arg(hcell.label)
            : win.sortAscending
              ? qsTr("%1 sorted ascending, sort descending")
                    .arg(hcell.label)
              : qsTr("%1 sorted descending, restore view order")
                    .arg(hcell.label)
        Accessible.description: hcell._sorted
            ? qsTr("Sorted %1").arg(win.sortAscending
                                    ? qsTr("ascending")
                                    : qsTr("descending")) : ""
        Accessible.focusable: hcell._live
        Accessible.onPressAction:
            if (hcell._live) win.toggleSort(hcell.sortKeyName)
    }
    component SearchPill: Rectangle {
        id: pill
        property alias text: pillInput.text
        function focusInput() { pillInput.forceActiveFocus() }
        readonly property bool focused: pillInput.activeFocus
        implicitWidth: 210; implicitHeight: 32; radius: 16
        color: Theme.capsule
        border.color: pillInput.activeFocus ? Theme.focusRing : Theme.hairline
        border.width: pillInput.activeFocus ? 1 : 1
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
            selectionColor: Theme.selection
            selectedTextColor: Theme.text
            Accessible.role: Accessible.EditableText
            Accessible.name: qsTr("Search")
            }
        Text { visible: pillInput.text.length === 0
            anchors.left: parent.left; anchors.leftMargin: 30
            anchors.right: parent.right; anchors.rightMargin: 12
            elide: Text.ElideRight
            anchors.verticalCenter: parent.verticalCenter
            text: qsTr("Search"); color: Theme.muted
            font.family: Theme.font; font.pixelSize: Theme.fontSize }
        Rectangle { id: clearBtn; visible: pillInput.text.length > 0
            anchors.right: parent.right; anchors.rightMargin: 7
            anchors.verticalCenter: parent.verticalCenter
            width: 18; height: 18; radius: 9
            color: clearArea.pressed ? Theme.selection
                 : clearArea.containsMouse ? Theme.capsuleHover
                                           : Theme.off
            Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
            border.width: clearBtn.activeFocus ? 1 : 0
            border.color: Theme.focusRing
            activeFocusOnTab: clearBtn.visible
            Keys.onSpacePressed: clearBtn.clear()
            Keys.onReturnPressed: clearBtn.clear()
            Keys.onEnterPressed: clearBtn.clear()
            function clear() { pillInput.text = ""
                               pillInput.forceActiveFocus() }
            GlassIcon { anchors.centerIn: parent; name: "x"
                        width: 10; height: 10; color: Theme.text }
            MouseArea { id: clearArea; anchors.fill: parent
                        anchors.margins: -6; hoverEnabled: true
                        onClicked: clearBtn.clear() }
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Clear search")
            Accessible.focusable: clearBtn.visible
            Accessible.onPressAction: clearBtn.clear() }
    }
    // ---- integrated sidebar (flush, lights inside) -------------------
    GlassSidebar { id: sidebar; visible: !win.mini
        // Dark sidebar sits DARKER than content (round2 Finder/
        // Store frames), not a lighter grey slab.
        color: Theme.sidebarGlass // only transparent pane (Pratik Dec 20)
        anchors.top: parent.top; anchors.bottom: parent.bottom
        anchors.left: parent.left
        width: win.sidebarOpen ? Theme.sidebarWidth : 0; z: 5; clip: true
        scrollEdge: true
        Behavior on width { NumberAnimation { duration: Theme.sidebarAnimMs
                                              easing.type: Easing.OutCubic } } }
    GlassGroup { x: 78; y: 5; z: 60; visible: !win.mini
        GlassSidebarToggle { sidebarOpen: win.sidebarOpen
            onToggled: win.sidebarOpen = !win.sidebarOpen } }
    HoverHandler { id: winHover }
    TrafficLights { visible: true
                    anchors.left: win.mini ? parent.left : sidebar.left
                    anchors.leftMargin: 14
                    anchors.top: sidebar.top; anchors.topMargin: 14; z: 6
                    onCloseClicked: win.close()
                    onMinimiseClicked: win.showMinimized()
                    onZoomClicked: win.toggleMaximised() }
    // No permanent toolbar/search (mac: Search is a sidebar view
    // with its own capsule). Spacer keeps main/queue anchors.
    Item { id: toolbar; visible: !win.mini
        anchors.top: parent.top; anchors.left: sidebar.right
        anchors.right: parent.right; height: 8 }

    // ---- sidebar content (ref order) ------------------------------------
    Item { anchors.fill: sidebar; z: 5
           visible: !win.mini && sidebar.width > 40
            Flickable {
                anchors.fill: parent
                anchors.bottomMargin: scanStatus.visible ? 98 : 64
                clip: true
                contentHeight: sideCol.implicitHeight + 68
                Column {
                    id: sideCol
                    anchors.left: parent.left; anchors.right: parent.right
                    anchors.leftMargin: 10; anchors.rightMargin: 10
                    y: 48; spacing: 2
                    SideRow { label: qsTr("Search"); icon: "search"
                              active: win.view === "search"
                              onClicked: { win.setView("search")
                                           searchCapsule.focusInput() } }
                    SideRow { label: qsTr("Home"); icon: "home"
                              active: win.view === "home"
                              onClicked: win.setView("home") }
                    SideRow { label: qsTr("Radio"); icon: "radio"
                              active: win.view === "radio"
                              onClicked: win.setView("radio") }
                    Item { width: 1; height: 14 }
                    GlassSidebarSection { text: qsTr("Library")
                                          topPadding: 2 }
                    SideRow { label: qsTr("Recently Added"); icon: "recents"
                              active: win.view === "recent"
                              onClicked: win.setView("recent") }
                    SideRow { label: qsTr("Artists"); icon: "mic"
                              active: win.view === "artists"
                              onClicked: win.setView("artists") }
                    SideRow { label: qsTr("Albums"); icon: "library"
                              active: win.view === "albums"
                              onClicked: win.setView("albums") }
                    SideRow { label: qsTr("Songs"); icon: "music"
                              active: win.view === "songs" && !win.albumFilter && !win.artistFilter
                                      && !win.genreFilter && !win.composerFilter
                              onClicked: win.setView("songs") }
                    SideRow { label: qsTr("Genres"); icon: "tag"
                              count: win.genresCache.length
                              active: win.view === "genres"
                              onClicked: win.setView("genres") }
                    SideRow { label: qsTr("Composers"); icon: "pen"
                              count: win.composersCache.length
                              active: win.view === "composers"
                              onClicked: win.setView("composers") }
                    SideRow { label: qsTr("Favourites"); icon: "heart"
                              count: Music.favouriteCount
                              active: win.view === "favourites"
                              onClicked: win.setView("favourites") }
                    Item { width: 1; height: 14 }
                    Item { width: parent.width; height: 28
                        GlassSidebarSection { text: qsTr("Playlists")
                               topPadding: 0; bottomPadding: 0
                               anchors.left: parent.left
                               anchors.verticalCenter: parent.verticalCenter }
                        IconBtn { icon: "plus"; label: qsTr("New Playlist")
                                  anchors.right: parent.right
                                  anchors.verticalCenter: parent.verticalCenter
                                  onClicked: { newPlaylistSheet.open()
                                               playlistFieldFocus.restart() } }
                    }
                    SideRow { label: qsTr("All Playlists"); icon: "list"
                              active: win.view === "allplaylists"
                              onClicked: win.setView("allplaylists") }
                    Repeater {
                        model: Music.playlists
                        delegate: SideRow {
                            id: plRow
                            required property var modelData
                            label: plRow.modelData.name
                            icon: "list"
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
                            DropArea { anchors.fill: parent
                                keys: ["music-track"]
                                onDropped: drop => {
                                    if (drop.source && drop.source.dragPath)
                                        Music.addToPlaylist(plRow.modelData.name,
                                                            drop.source.dragPath)
                                } }
                        }
                    }
                }
            }
            // Scan/watch status, above the account row: running
            // count and a cancel button while the worker thread
            // walks the Music folder, otherwise the honest watch
            // state (new/removed files rescan by themselves).
            Item { id: scanStatus
                visible: true // batch957 F9: watching state reachable
                anchors.left: parent.left; anchors.leftMargin: 16
                anchors.right: parent.right; anchors.rightMargin: 8
                anchors.bottom: parent.bottom; anchors.bottomMargin: 52
                height: 28
                GlassIcon { id: scanIcon; name: "refresh"
                    width: 15; height: 15; color: Theme.muted
                    anchors.left: parent.left
                    anchors.verticalCenter: parent.verticalCenter
                    NumberAnimation on rotation {
                        from: 0; to: 360; duration: Theme.reduceMotion ? 0 : 1400
                        loops: Animation.Infinite
                        running: Music.scanning
                                 && !Theme.reduceMotion
                        onRunningChanged: if (!running)
                                              scanIcon.rotation = 0 } }
                Text { anchors.left: scanIcon.right
                    textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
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
                IconBtn { id: scanCancel; icon: "x"
                    visible: Music.scanning
                    width: visible ? 34 : 0
                    label: qsTr("Cancel Scan"); tipBelow: false
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    onClicked: Music.cancelScan() } }
            // Mini Player entry, bottom of sidebar. No account row:
            // there is no account service behind this library.
            Row { anchors.left: parent.left; anchors.leftMargin: 16
                  anchors.bottom: parent.bottom; anchors.bottomMargin: 14
                IconBtn { icon: "mini"; label: qsTr("Mini Player")
                          tipBelow: false
                          onClicked: win.toggleMini() } }
    }

    // ---- main ------------------------------------------------------------
            Item {
                id: mainArea; visible: !win.mini
                anchors.top: toolbar.bottom; anchors.bottom: nowBar.top
                anchors.bottomMargin: 8
                anchors.left: sidebar.right
                // Hidden: title clears traffic+toggle cluster.
                anchors.leftMargin: win.sidebarOpen ? 8 : 120
                Behavior on anchors.leftMargin { NumberAnimation {
                    duration: Theme.springMs; easing.type: Easing.OutCubic } }
                anchors.right: parent.right
                anchors.rightMargin: win.showLyrics || win.showQueue ? 336 : 8
                Behavior on anchors.rightMargin { NumberAnimation {
                    duration: Theme.springMs; easing.type: Easing.OutCubic } }
                transform: Translate { id: mainShift }
                GlassTitle { id: mainTitle
                    anchors.top: parent.top; anchors.left: parent.left
                    anchors.topMargin: 8; anchors.leftMargin: 20
                    width: parent.width - 40; clip: true
                    title: win.viewTitle
                    subtitle: win.view === "home" || win.view === "radio"
                              || win.view === "search" ? ""
                        : win.view === "albums"
                        ? (win.albumsCache.length === 1 ? qsTr("1 album")
                                    : qsTr("%1 albums").arg(win.albumsCache.length))
                        : win.view === "artists"
                        ? qsTr("%1 artists").arg(win.artistsCache.length)
                        : win.view === "genres"
                        ? qsTr("%1 genres").arg(win.genresCache.length)
                        : win.view === "composers"
                        ? qsTr("%1 composers").arg(win.composersCache.length)
                        : qsTr("%1 songs").arg(win.currentTracks.length)
                    size: Theme.largeTitle }
                SearchPill { id: searchCapsule
                    visible: win.view === "search"
                    width: Math.min(398, mainArea.width - 40); height: 36
                    anchors.top: mainTitle.bottom; anchors.topMargin: 14
                    anchors.left: parent.left; anchors.leftMargin: 20
                    onTextChanged: { win.query = text; Qt.callLater(win.pruneSelection) } }
                Rectangle { visible: win.view !== "home" && win.view !== "search"
                    anchors.top: mainTitle.bottom; anchors.topMargin: 10
                    anchors.left: parent.left; anchors.leftMargin: 20
                    anchors.right: parent.right; anchors.rightMargin: 20
                    height: 1; color: Theme.separator }

                // Home: hero card (original Glass Music art) + recent albums
                Flickable { visible: win.view === "home"
                    anchors.fill: parent; anchors.topMargin: 78; clip: true
                    contentHeight: homeCol.implicitHeight + 36
                    Column { id: homeCol; x: 20; width: mainArea.width - 40
                             spacing: 22
                        Text { visible: Music.tracks.length > 0
                            text: qsTr("Recently Added"); color: Theme.text
                            font.family: Theme.font; font.pixelSize: Theme.title2
                            font.weight: Font.DemiBold }
                        Grid { id: homeGrid; spacing: 16
                            columns: Math.max(1, Math.floor((mainArea.width - 20) / 181))
                            readonly property real cellW: Math.min(168,
                                (mainArea.width - 40
                                 - (columns - 1) * spacing) / columns)
                            Repeater { model: win.recentAlbums
                                delegate: Column { id: homeCard
                                    required property var modelData
                                    width: homeGrid.cellW; spacing: 8
                                    activeFocusOnTab: true
                                    function open() {
                                        win.setView("songs")
                                        win.albumFilter = modelData.name
                                        win.albumArtistFilter
                                            = modelData.albumArtist }
                                    Keys.onSpacePressed: open()
                                    Keys.onReturnPressed: open()
                                    Keys.onEnterPressed: open()
                                    Accessible.role: Accessible.Button
                                    Accessible.name: qsTr("%1 by %2")
                                        .arg(modelData.name)
                                        .arg(modelData.artist)
                                    Accessible.onPressAction: open()
                                    Artwork { width: parent.width
                                              height: parent.width; corner: 12
                                        seed: win.artworkSeed(homeCard.modelData.name,
                                              homeCard.modelData.artist)
                                        scale: homeArea.containsMouse
                                               && !Theme.reduceMotion
                                               ? 1.02 : 1
                                        Behavior on scale { NumberAnimation {
                                            duration: Theme.reduceMotion
                                                      ? 0 : Theme.fadeMs
                                            easing.type: Easing.OutCubic } }
                                        Rectangle { anchors.fill: parent
                                            radius: Theme.radiusMedia
                                            color: "transparent"
                                            border.width: homeCard.activeFocus
                                                || homeArea.containsMouse
                                                ? 1 : 1
                                            border.color: homeCard.activeFocus
                                                || homeArea.containsMouse
                                                ? Theme.focusRing
                                                : Theme.hairline }
                                        MouseArea { id: homeArea
                                            anchors.fill: parent; hoverEnabled: true
                                            onClicked: homeCard.open() } }
                                    Text { width: parent.width; elide: Text.ElideRight
                                        textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                        text: homeCard.modelData.name; color: Theme.text
                                        font.family: Theme.font
                                        font.pixelSize: Theme.fontSize
                                        font.weight: Font.DemiBold }
                                    Text { width: parent.width; elide: Text.ElideRight
                                        textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                        text: homeCard.modelData.artist
                                        color: Theme.muted; font.family: Theme.font
                                        font.pixelSize: Theme.callout } } } } } }
                Flickable { visible: win.view === "radio"
                    anchors.fill: parent; anchors.topMargin: 78; clip: true
                    contentHeight: radioCol.implicitHeight + 36
                    Column { id: radioCol; x: 20
                             width: mainArea.width - 40; spacing: 18
                        Row { width: parent.width; spacing: 12
                            Text { text: qsTr("Live Stations")
                                color: Theme.text; font.family: Theme.font
                                font.pixelSize: Theme.title2
                                font.weight: Font.DemiBold
                                anchors.verticalCenter: parent.verticalCenter }
                            Item { width: parent.width - 330; height: 1 }
                            GlassIcon { name: Music.muted || Music.volume === 0
                                             ? "mute" : "sound"
                                width: 18; height: 18; color: Theme.muted
                                anchors.verticalCenter: parent.verticalCenter }
                            GlassSlider { width: 150; label: qsTr("Volume")
                                percentMode: "range"
                                anchors.verticalCenter: parent.verticalCenter
                                value: Music.muted ? 0 : Music.volume
                                onMoved: value => {
                                    Music.setVolume(value)
                                    if (value > 0) Music.setMuted(false)
                                } } }
                        // Now-playing station strip: real state, the
                        // stream's own title, Play/Stop. Unavailable
                        // says why and tapping Play retries.
                        Rectangle { visible: Music.radioStationId.length > 0
                            width: parent.width; height: 64
                            radius: Theme.radiusCard; color: Theme.grouped
                            border.width: 1; border.color: Theme.hairline
                            Row { anchors.fill: parent
                                  anchors.leftMargin: 16
                                  anchors.rightMargin: 16; spacing: 14
                                GlassIcon { name: "radio"; width: 26; height: 26
                                    color: win.musicRed
                                    anchors.verticalCenter: parent.verticalCenter }
                                Column { anchors.verticalCenter: parent.verticalCenter
                                         width: parent.width - 190; spacing: 1
                                    Text { width: parent.width; elide: Text.ElideRight
                                        textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                        text: Music.radioTitle
                                              ? Music.radioTitle
                                              : Music.radioStationName
                                        color: Theme.text; font.family: Theme.font
                                        font.pixelSize: Theme.title3
                                        font.weight: Font.DemiBold }
                                    Text { width: parent.width; elide: Text.ElideRight
                                        textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                        text: Music.radioState === "unavailable"
                                              ? Music.playbackError
                                              : qsTr("%1 · %2")
                                                    .arg(Music.radioStationName)
                                                    .arg(win.radioStateLabel())
                                        color: Music.radioState === "unavailable"
                                               ? Theme.dangerText : Theme.muted
                                        font.family: Theme.font
                                        font.pixelSize: Theme.callout } }
                                GlassButton {
                                    anchors.verticalCenter: parent.verticalCenter
                                    label: Music.radioState === "playing"
                                           || Music.radioState === "connecting"
                                           ? qsTr("Stop") : qsTr("Play")
                                    primary: true
                                    onClicked: Music.toggleRadio(Music.radioStationId) } } }
                        Grid { id: liveGrid; width: parent.width; spacing: 14
                            columns: Math.max(2, Math.floor(parent.width / 190))
                            readonly property real cellW:
                                (parent.width - (columns - 1) * spacing) / columns
                            Repeater { model: Music.radioStations
                                delegate: Rectangle { id: liveTile
                                    required property var modelData
                                    readonly property bool current:
                                        Music.radioStationId === modelData.id
                                    width: liveGrid.cellW; height: 118
                                    radius: Theme.radiusCard; clip: true
                                    activeFocusOnTab: true
                                    Keys.onSpacePressed: Music.toggleRadio(modelData.id)
                                    Keys.onReturnPressed: Music.toggleRadio(modelData.id)
                                    Keys.onEnterPressed: Music.toggleRadio(modelData.id)
                                    color: Theme.grouped
                                    border.width: liveTile.current ? 2 : 1
                                    border.color: liveTile.activeFocus ? Theme.focusRing
                                        : liveTile.current ? win.musicRed
                                        : Theme.hairline
                                    scale: liveArea.pressed && !Theme.reduceMotion
                                           ? Theme.pressScale : 1
                                    Behavior on scale { NumberAnimation {
                                        duration: Theme.reduceMotion ? 0 : Theme.pressMs
                                        easing.type: Easing.OutCubic } }
                                    Column { anchors.left: parent.left
                                             anchors.leftMargin: 14
                                             anchors.right: parent.right
                                             anchors.rightMargin: 14
                                             anchors.bottom: parent.bottom
                                             anchors.bottomMargin: 12; spacing: 1
                                        Row { spacing: 8
                                            GlassIcon { name: "radio"; width: 20; height: 20
                                                color: win.musicRed }
                                            Text { visible: liveTile.current
                                                textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                                text: win.radioStateLabel()
                                                color: Music.radioState === "playing"
                                                       ? win.musicRed : Theme.muted
                                                font.family: Theme.font
                                                font.pixelSize: Theme.callout
                                                font.weight: Font.DemiBold } }
                                        Text { width: parent.width; elide: Text.ElideRight
                                            textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                            text: liveTile.modelData.name
                                            color: Theme.text; font.family: Theme.font
                                            font.pixelSize: Theme.title3
                                            font.weight: Font.DemiBold }
                                        Text { width: parent.width; elide: Text.ElideRight
                                            textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                            text: liveTile.modelData.genre
                                            color: Theme.muted; font.family: Theme.font
                                            font.pixelSize: Theme.callout }
                                        Text { width: parent.width; elide: Text.ElideRight
                                            textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                            maximumLineCount: 1
                                            text: liveTile.modelData.description
                                            color: Theme.muted; font.family: Theme.font
                                            font.pixelSize: Theme.subhead } }
                                    GlassIcon { anchors.top: parent.top
                                        anchors.topMargin: 12
                                        anchors.right: parent.right
                                        anchors.rightMargin: 12
                                        width: 22; height: 22; color: win.musicRed
                                        name: liveTile.current
                                              && (Music.radioState === "playing"
                                                  || Music.radioState === "connecting")
                                              ? "stop" : "play" }
                                    MouseArea { id: liveArea; anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: Music.toggleRadio(liveTile.modelData.id) }
                                    Accessible.role: Accessible.Button
                                    Accessible.name: liveTile.current
                                        && Music.radioState === "playing"
                                        ? qsTr("Stop %1").arg(modelData.name)
                                        : qsTr("Play %1, %2").arg(modelData.name)
                                              .arg(modelData.genre)
                                    Accessible.onPressAction:
                                        Music.toggleRadio(modelData.id) } } }
                        Text { text: qsTr("Stations from your library")
                            color: Theme.text; font.family: Theme.font
                            font.pixelSize: Theme.title2
                            font.weight: Font.DemiBold }
                        Text { visible: Music.tracks.length === 0
                            width: parent.width; wrapMode: Text.Wrap
                            text: qsTr("Add audio to your Music folder and library stations appear here. Live stations above work either way.")
                            color: Theme.muted; font.family: Theme.font
                            font.pixelSize: Theme.callout }
                        Grid { id: radioGrid; width: parent.width; spacing: 14
                            columns: Math.max(2, Math.floor(parent.width / 152))
                            readonly property real cellW:
                                (parent.width - (columns - 1) * spacing) / columns
                            Repeater { model: win.genresCache.slice(0, 12)
                                delegate: Rectangle { id: station
                                    required property var modelData
                                    width: Math.min(radioGrid.cellW, 165); height: 96
                                    radius: Theme.radiusCard; clip: true
                                    activeFocusOnTab: true
                                    Keys.onSpacePressed: win.playMix("genre", modelData.name)
                                    Keys.onReturnPressed: win.playMix("genre", modelData.name)
                                    Keys.onEnterPressed: win.playMix("genre", modelData.name)
                                    color: Theme.grouped
                                    border.width: station.activeFocus ? 1 : 1
                                    border.color: station.activeFocus ? Theme.focusRing : Theme.hairline
                                    scale: stationArea.pressed && !Theme.reduceMotion ? Theme.pressScale : 1
                                    Behavior on scale { NumberAnimation { duration: Theme.reduceMotion ? 0 : Theme.pressMs; easing.type: Easing.OutCubic } }
                                    Column { anchors.left: parent.left; anchors.leftMargin: 14
                                             anchors.bottom: parent.bottom; anchors.bottomMargin: 12
                                             width: parent.width - 28; spacing: 1
                                        GlassIcon { name: "radio"; width: 20; height: 20; color: win.musicRed }
                                        Text { width: parent.width; elide: Text.ElideRight
                                            textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                            text: station.modelData.name; color: Theme.text
                                            font.family: Theme.font; font.pixelSize: Theme.title3
                                            font.weight: Font.DemiBold }
                                        Text { text: qsTr("%1 songs").arg(station.modelData.count)
                                            textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                            color: Theme.muted; font.family: Theme.font
                                            font.pixelSize: Theme.callout } }
                                    MouseArea { id: stationArea; anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: win.playMix("genre", station.modelData.name) }
                                    Accessible.role: Accessible.Button
                                    Accessible.name: qsTr("Play %1 station").arg(station.modelData.name)
                                    Accessible.onPressAction: win.playMix("genre", station.modelData.name) } }
                            Repeater { model: [
                                    { kind: "all", name: qsTr("All Songs"), icon: "shuffle",
                                      count: Music.tracks.length },
                                    { kind: "favourites", name: qsTr("Favourites Mix"), icon: "heart",
                                      count: Music.tracks.filter(function(t) { return t.favourite }).length },
                                    { kind: "artist", name: win.artistsCache.length > 0 ? win.artistsCache[0].name : "", icon: "mic",
                                      count: win.artistsCache.length > 0 ? win.artistsCache[0].count : 0 } ]
                                delegate: Rectangle { id: mixTile
                                    required property var modelData
                                    visible: modelData.name.length > 0 && modelData.count > 0
                                    width: visible ? Math.min(radioGrid.cellW, 165) : 0
                                    height: visible ? 96 : 0
                                    radius: Theme.radiusCard; clip: true
                                    color: Theme.grouped
                                    border.width: mixTile.activeFocus ? 1 : 1
                                    border.color: mixTile.activeFocus ? Theme.focusRing : Theme.hairline
                                    activeFocusOnTab: visible
                                    Keys.onSpacePressed: win.playMix(modelData.kind, modelData.name)
                                    Keys.onReturnPressed: win.playMix(modelData.kind, modelData.name)
                                    Keys.onEnterPressed: win.playMix(modelData.kind, modelData.name)
                                    Column { anchors.left: parent.left; anchors.leftMargin: 14
                                             anchors.bottom: parent.bottom; anchors.bottomMargin: 12
                                             width: parent.width - 28; spacing: 1
                                        GlassIcon { name: mixTile.modelData.icon; width: 20; height: 20; color: win.musicRed }
                                        Text { width: parent.width; elide: Text.ElideRight
                                            textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                            text: mixTile.modelData.kind === "artist"
                                                  ? qsTr("%1 Mix").arg(mixTile.modelData.name)
                                                  : mixTile.modelData.name
                                            color: Theme.text; font.family: Theme.font
                                            font.pixelSize: Theme.title3; font.weight: Font.DemiBold }
                                        Text { text: qsTr("%1 songs · shuffled").arg(mixTile.modelData.count)
                                            textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                            color: Theme.muted; font.family: Theme.font
                                            font.pixelSize: Theme.callout } }
                                    MouseArea { anchors.fill: parent
                                        onClicked: win.playMix(mixTile.modelData.kind, mixTile.modelData.name) }
                                    Accessible.role: Accessible.Button
                                    Accessible.name: mixTile.modelData.name
                                    Accessible.onPressAction: win.playMix(mixTile.modelData.kind, mixTile.modelData.name) } } } } }
                Flickable { visible: win.view === "allplaylists"
                    anchors.fill: parent; anchors.topMargin: 78; clip: true
                    contentHeight: allPlCol.implicitHeight + 36
                    Column { id: allPlCol; x: 20; width: mainArea.width - 40; spacing: 2
                        Repeater { model: Music.playlists
                            delegate: Rectangle { id: allPlRow
                                required property var modelData
                                width: allPlCol.width; height: 52
                                radius: Theme.radiusRow
                                activeFocusOnTab: true
                                function open() {
                                    win.setView("playlist")
                                    win.playlistName = modelData.name }
                                Keys.onSpacePressed: open()
                                Keys.onReturnPressed: open()
                                Keys.onEnterPressed: open()
                                border.color: allPlRow.activeFocus
                                              ? Theme.focusRing : "transparent"
                                border.width: allPlRow.activeFocus ? 1 : 0
                                color: allPlArea.pressed
                                       ? Theme.sidebarSelection
                                       : allPlArea.containsMouse
                                         ? Theme.hover : "transparent"
                                Accessible.role: Accessible.Button
                                Accessible.name: qsTr("%1, %2 songs")
                                    .arg(modelData.name)
                                    .arg(modelData.paths.length)
                                Accessible.onPressAction: open()
                                Artwork { width: 38; height: 38; corner: 6
                                    anchors.left: parent.left; anchors.leftMargin: 8
                                    anchors.verticalCenter: parent.verticalCenter
                                    seed: win.artworkSeed(allPlRow.modelData.name, "") }
                                Column { anchors.left: parent.left; anchors.leftMargin: 58
                                    anchors.right: allPlCount.left
                                    anchors.rightMargin: 12
                                    anchors.verticalCenter: parent.verticalCenter; spacing: 1
                                    Text { width: parent.width; elide: Text.ElideRight
                                        textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                        text: allPlRow.modelData.name; color: Theme.text
                                        font.family: Theme.font; font.pixelSize: Theme.title3
                                        font.weight: Font.DemiBold }
                                    Text { text: qsTr("%1 songs").arg(allPlRow.modelData.paths.length)
                                        textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                        color: Theme.muted; font.family: Theme.font
                                        font.pixelSize: Theme.callout } }
                                Text { id: allPlCount
                                    textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                    anchors.right: parent.right
                                    anchors.rightMargin: 14
                                    anchors.verticalCenter: parent.verticalCenter
                                    text: allPlRow.modelData.paths.length
                                    color: Theme.muted; font.family: Theme.font
                                    font.pixelSize: Theme.callout }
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
                                        } else allPlRow.open() } } } } } }

                EmptyState { anchors.centerIn: parent
                    width: Math.min(340, mainArea.width - 24)
                    visible: win.view === "allplaylists"
                             && Music.playlists.length === 0
                    icon: "list"; title: qsTr("No playlists yet")
                    detail: qsTr("Use + beside Playlists in the sidebar to create one.") }
                Column { anchors.centerIn: parent; spacing: 14
                    visible: Music.tracks.length === 0
                             && win.view !== "radio"
                             && win.view !== "allplaylists"
                    EmptyState { width: Math.min(340, mainArea.width - 24)
                        icon: "music"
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
                    width: Math.min(340, mainArea.width - 24)
                    visible: Music.tracks.length > 0
                             && win.view !== "albums" && win.view !== "artists"
                             && win.view !== "genres" && win.view !== "composers"
                             && win.view !== "home" && win.view !== "radio"
                             && win.view !== "allplaylists"
                             && win.currentTracks.length === 0
                    icon: win.view === "favourites" ? "heart"
                        : win.view === "playlist" ? "list" : "search"
                    title: win.view === "favourites" ? qsTr("No favourites yet")
                         : win.view === "playlist" ? qsTr("This playlist is empty")
                         : win.view === "search" && win.query.length === 0
                         ? qsTr("Search your library") : qsTr("No matches")
                    detail: win.view === "favourites"
                        ? qsTr("Tap the heart on a track to keep it here.")
                        : win.view === "playlist"
                        ? qsTr("Right-click any track and choose Add to Playlist.")
                        : win.view === "search" && win.query.length === 0
                        ? qsTr("Songs, artists and albums on this device.")
                        : qsTr("Nothing matches “%1”.").arg(win.query)
                }

                EmptyState {
                    anchors.centerIn: parent
                    width: Math.min(340, mainArea.width - 24)
                    visible: Music.tracks.length > 0
                             && ((win.view === "albums" && win.albumsCache.length === 0)
                                 || (win.view === "artists" && win.artistsCache.length === 0)
                                 || (win.view === "genres" && win.genresCache.length === 0)
                                 || (win.view === "composers" && win.composersCache.length === 0))
                    icon: win.query.length > 0 ? "search"
                        : win.view === "genres" ? "tag"
                        : win.view === "composers" ? "pen"
                        : win.view === "artists" ? "people" : "music"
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

                // Track table. Header and rows mirror together
                // in RTL (batch787 F8): artwork inset and chevron
                // land on the trailing edges mac uses.
                Column {
                    LayoutMirroring.enabled:
                        Qt.application.layoutDirection
                        === Qt.RightToLeft
                    LayoutMirroring.childrenInherit: true
                    visible: win.view !== "albums" && win.view !== "artists"
                             && win.view !== "genres" && win.view !== "composers"
                             && win.view !== "home" && win.view !== "radio"
                             && win.view !== "allplaylists"
                             && win.currentTracks.length > 0
                    anchors.fill: parent
                    anchors.topMargin: win.view === "search" ? 136 : 78
                    spacing: 0
                    Item {
                        width: parent.width; height: 34
                        Row {
                            anchors.fill: parent
                            anchors.leftMargin: 20; anchors.rightMargin: 20
                            spacing: 12
                            HeaderCell { width: (parent.width - win.trackFlexSubtract) * win.titleColFrac
                                anchors.verticalCenter: parent.verticalCenter
                                leftInset: 44
                                label: qsTr("Title"); sortKeyName: "title" }
                            HeaderCell { visible: win.showArtistCol
                                width: win.showArtistCol
                                    ? (parent.width - win.trackFlexSubtract) * win.artistColFrac : 0
                                anchors.verticalCenter: parent.verticalCenter
                                label: qsTr("Artist"); sortKeyName: "artist" }
                            HeaderCell { visible: win.showAlbumCol
                                width: win.showAlbumCol
                                    ? (parent.width - win.trackFlexSubtract) * win.albumColFrac : 0
                                anchors.verticalCenter: parent.verticalCenter
                                label: qsTr("Album"); sortKeyName: "album" }
                        }
                        Rectangle { anchors.bottom: parent.bottom
                                    anchors.left: parent.left; anchors.leftMargin: 20
                                    anchors.right: parent.right; anchors.rightMargin: 20
                                    height: 1; color: Theme.separator }
                    }
                    // batch953 F8: virtualized ListView (was
                    // Flickable+Column+Repeater over every track)
                    // with one roving Tab stop for the table.
                    ListView {
                        id: trackList
                        width: parent.width; height: parent.height - 34
                        clip: true; spacing: 0
                        boundsBehavior: Flickable.StopAtBounds
                        model: win.currentTracks
                        cacheBuffer: 500
                        property int focusIndex: 0
                        function focusTrack(i) {
                            if (count === 0) return
                            focusIndex = Math.max(0, Math.min(count - 1, i))
                            positionViewAtIndex(focusIndex, ListView.Contain)
                            var it = itemAtIndex(focusIndex)
                            if (it) it.forceActiveFocus()
                        }
                        delegate: Rectangle {
                                    id: trackRow
                                    required property var modelData
                                    required property int index
                                    readonly property string dragPath: modelData.path
                                    property bool dragArmed: false
                                    Drag.active: rowArea.drag.active
                                    Drag.keys: ["music-track"]
                                    Drag.hotSpot.x: width / 2
                                    Drag.hotSpot.y: height / 2
                                    x: 12; width: trackList.width - 24; height: 50
                                    radius: Theme.radiusRow
                                    activeFocusOnTab: trackRow.index
                                        === Math.min(trackList.focusIndex,
                                                     Math.max(0, trackList.count - 1))
                                    onActiveFocusChanged:
                                        if (activeFocus) {
                                            trackList.focusIndex = trackRow.index
                                            win.selected = modelData.path
                                            win._sortFocusPath
                                                = modelData.path
                                        }
                                    Keys.onReturnPressed:
                                        win.play(modelData.path)
                                    Keys.onEnterPressed:
                                        win.play(modelData.path)
                                    Keys.onSpacePressed: win.togglePlay()
                                    // Arrows walk the list (Tab
                                    // alone meant 3 stops per row).
                                    Keys.onUpPressed:
                                        trackList.focusTrack(trackRow.index - 1)
                                    Keys.onDownPressed:
                                        trackList.focusTrack(trackRow.index + 1)
                                    Keys.onDeletePressed: trackRow.removeHere()
                                    function removeHere() {
                                        if (win.view === "playlist")
                                            Music.removeFromPlaylist(
                                                win.playlistName, modelData.path)
                                        else if (win.view === "favourites")
                                            Music.toggleFavourite(modelData.path)
                                    }
                                    Keys.onPressed: event => {
                                        if (event.key === Qt.Key_Menu
                                                || (event.key === Qt.Key_F10
                                                    && (event.modifiers
                                                        & Qt.ShiftModifier))) {
                                            win.openTrackMenu(modelData.path,
                                                trackRow, 24, trackRow.height)
                                            event.accepted = true
                                        } else if (event.key === Qt.Key_Home) {
                                            trackList.focusTrack(0)
                                            event.accepted = true
                                        } else if (event.key === Qt.Key_End) {
                                            trackList.focusTrack(trackList.count - 1)
                                            event.accepted = true
                                        } else if (event.key === Qt.Key_PageUp) {
                                            trackList.focusTrack(trackRow.index - 10)
                                            event.accepted = true
                                        } else if (event.key === Qt.Key_PageDown) {
                                            trackList.focusTrack(trackRow.index + 10)
                                            event.accepted = true
                                        } else if (event.key === Qt.Key_Backspace) {
                                            trackRow.removeHere()
                                            event.accepted = true
                                        }
                                    }
                                    border.color: trackRow.activeFocus
                                                  ? Theme.focusRing
                                                  : "transparent"
                                    border.width: trackRow.activeFocus
                                                  ? 1 : 0
                                    Accessible.role: Accessible.ListItem
                                    Accessible.name: qsTr("%1 by %2")
                                        .arg(modelData.title)
                                        .arg(modelData.artist)
                                    Accessible.selected:
                                        win.selected === modelData.path
                                        || win.isChecked(modelData.path)
                                    Accessible.description: qsTr(
                                        "Press Menu key for track actions")
                                    Accessible.onPressAction:
                                        win.selected = modelData.path
                                    Behavior on color { ColorAnimation {
                                        duration: Theme.fadeMs } }
                                    readonly property bool isSelected:
                                        win.selected === trackRow.modelData.path
                                        || win.isChecked(
                                               trackRow.modelData.path)
                                    color: trackRow.isSelected
                                           ? (rowArea.pressed
                                              || rowArea.containsMouse
                                              ? Theme.sidebarSelectionHover
                                              : Theme.sidebarSelection)
                                           : rowArea.pressed
                                             ? Theme.sidebarSelection
                                             : (rowArea.containsMouse
                                                ? Theme.hover
                                                : "transparent")
                                    Row {
                                        anchors.fill: parent
                                        anchors.leftMargin: 8
                                        anchors.rightMargin: 8
                                        spacing: 12
                                        Item {
                                            width: (parent.width - win.trackFlexSubtract) * win.titleColFrac
                                            height: parent.height
                                            Artwork {
                                                id: rowArt
                                                width: 34; height: 34; corner: 6
                                                anchors.verticalCenter: parent.verticalCenter
                                                seed: win.artworkSeed(trackRow.modelData.album,
                                                      trackRow.modelData.albumArtist
                                                      || trackRow.modelData.artist)
                                            }
                                            Column {
                                                anchors.left: rowArt.right
                                                anchors.leftMargin: 10
                                                anchors.right: parent.right
                                                anchors.verticalCenter: parent.verticalCenter
                                                spacing: 1
                                                Text {
                                                    textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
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
                                                    textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                                    visible: trackRow.modelData.path === win.nowPath
                                                    text: Music.playing ? qsTr("Playing") : qsTr("Paused")
                                                    color: Theme.accentText
                                                    font.family: Theme.font
                                                    font.pixelSize: Theme.subhead
                                                }
                                            }
                                        }
                                        Text { visible: win.showArtistCol
                                               width: win.showArtistCol ? (parent.width - win.trackFlexSubtract) * win.artistColFrac : 0
                                               textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                               anchors.verticalCenter: parent.verticalCenter
                                               text: trackRow.modelData.artist
                                               elide: Text.ElideRight
                                               color: trackRow.isSelected
                                                      ? Theme.text
                                                      : Theme.muted
                                               font.family: Theme.font
                                               font.pixelSize: Theme.fontSize }
                                        Text { visible: win.showAlbumCol
                                               width: win.showAlbumCol ? (parent.width - win.trackFlexSubtract) * win.albumColFrac : 0
                                               textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                               anchors.verticalCenter: parent.verticalCenter
                                               text: trackRow.modelData.album
                                               elide: Text.ElideRight
                                               color: trackRow.isSelected
                                                      ? Theme.text
                                                      : Theme.muted
                                               font.family: Theme.font
                                               font.pixelSize: Theme.fontSize }
                                    }
                                    IconBtn { id: rowHeart; tabStop: false
                                        anchors.right: parent.right
                                        anchors.rightMargin: 44
                                        anchors.verticalCenter: parent.verticalCenter
                                        icon: "heart"; toggle: true
                                        label: qsTr("Favourite")
                                        active: trackRow.modelData.favourite
                                        visible: opacity > 0.01
                                        // Own/row focus included:
                                        // tabbing here used to land
                                        // on an invisible button.
                                        opacity: rowArea.containsMouse
                                                 || trackRow.activeFocus
                                                 || rowHeart.activeFocus
                                                 || trackRow.modelData.favourite ? 1 : 0
                                        Behavior on opacity { NumberAnimation {
                                            duration: Theme.fadeMs } }
                                        onClicked: Music.toggleFavourite(trackRow.modelData.path)
                                    }
                                    IconBtn { id: rowPlay; tabStop: false
                                        anchors.right: parent.right
                                        anchors.rightMargin: 8
                                        anchors.verticalCenter: parent.verticalCenter
                                        icon: "play"
                                        label: qsTr("Play")
                                        visible: opacity > 0.01
                                        opacity: rowArea.containsMouse
                                                 || trackRow.activeFocus
                                                 || rowPlay.activeFocus ? 1 : 0
                                        Behavior on opacity { NumberAnimation {
                                            duration: Theme.fadeMs } }
                                        onClicked: win.play(trackRow.modelData.path)
                                    }
                                    MouseArea {
                                        id: rowArea
                                        anchors.fill: parent; z: -1
                                        hoverEnabled: true
                                        acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                                        drag.target: trackRow.dragArmed
                                                     ? trackRow : undefined
                                        drag.axis: Drag.XAndYAxis
                                        onPressAndHold: trackRow.dragArmed = true
                                        onReleased: trackRow.dragArmed = false
                                        onClicked: mouse => {
                                            var path = trackRow.modelData.path
                                            if (mouse.button === Qt.MiddleButton) {
                                                Music.enqueue(path)
                                                win.showQueue = true
                                                return
                                            }
                                            if (mouse.button === Qt.LeftButton
                                                    && (mouse.modifiers
                                                        & (Qt.ControlModifier
                                                           | Qt.MetaModifier))) {
                                                win.toggleChecked(path)
                                                win.selected = path
                                                return
                                            }
                                            if (mouse.button === Qt.LeftButton
                                                    && (mouse.modifiers
                                                        & Qt.ShiftModifier)) {
                                                win.checkRange(path)
                                                win.selected = path
                                                return
                                            }
                                            if (mouse.button === Qt.RightButton
                                                    && win.isChecked(path)
                                                    && win.checkedPaths.length > 1) {
                                                // Menu for the whole set.
                                            } else {
                                                win.checkedPaths = []
                                                win.selected = path
                                            }
                                            if (mouse.button === Qt.RightButton)
                                                win.openTrackMenu(path, trackRow,
                                                                  mouse.x, mouse.y)
                                        }
                                        onDoubleClicked: win.play(trackRow.modelData.path)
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
                        columns: Math.max(1, Math.floor((mainArea.width - 20) / 181))
                        readonly property real cellW: Math.min(168,
                            (mainArea.width - 40
                             - (columns - 1) * spacing) / columns)
                        Repeater {
                            model: win.albumsCache
                            delegate: Column {
                                id: albumCard
                                required property var modelData
                                width: albumGrid.cellW; spacing: 8
                                activeFocusOnTab: true
                                function open() {
                                    win.setView("songs")
                                    win.albumFilter = modelData.name
                                    win.albumArtistFilter
                                        = modelData.albumArtist }
                                Keys.onSpacePressed: open()
                                Keys.onReturnPressed: open()
                                Keys.onEnterPressed: open()
                                Accessible.role: Accessible.Button
                                Accessible.name: modelData.count === 1
                                    ? qsTr("%1 by %2, 1 track")
                                        .arg(modelData.name)
                                        .arg(modelData.artist)
                                    : qsTr("%1 by %2, %3 tracks")
                                        .arg(modelData.name)
                                        .arg(modelData.artist)
                                        .arg(modelData.count)
                                Accessible.onPressAction: open()
                                Artwork {
                                    width: parent.width
                                    height: parent.width; corner: 12
                                    seed: win.artworkSeed(albumCard.modelData.name,
                                              albumCard.modelData.artist)
                                    scale: albumArea.containsMouse
                                           && !Theme.reduceMotion ? 1.02 : 1
                                    Behavior on scale { NumberAnimation {
                                        duration: Theme.reduceMotion
                                                  ? 0 : Theme.fadeMs
                                        easing.type: Easing.OutCubic } }
                                    Rectangle {
                                        anchors.fill: parent
                                        radius: Theme.radiusMedia
                                        color: "transparent"
                                        border.width: albumCard.activeFocus
                                            || albumArea.containsMouse ? 2 : 1
                                        border.color: albumCard.activeFocus
                                            || albumArea.containsMouse
                                            ? Theme.focusRing : Theme.hairline
                                    }
                                    MouseArea {
                                        id: albumArea
                                        anchors.fill: parent; hoverEnabled: true
                                        onClicked: albumCard.open()
                                    }
                                }
                                Text { width: parent.width
                                       textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                       text: albumCard.modelData.name
                                       elide: Text.ElideRight
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       font.weight: Font.DemiBold }
                                Text { width: parent.width
                                       textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                       text: albumCard.modelData.count === 1
                                                 ? qsTr("%1 · 1 track")
                                                     .arg(albumCard.modelData.artist)
                                                 : qsTr("%1 · %2 tracks")
                                                     .arg(albumCard.modelData.artist)
                                                     .arg(albumCard.modelData.count)
                                       elide: Text.ElideRight
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.callout }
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
                                required property int index
                                x: 12; width: artistCol.width - 24; height: 56
                                radius: Theme.radiusRow
                                activeFocusOnTab: true
                                function open() {
                                    var group = win.view
                                    win.setView("songs")
                                    if (group === "genres")
                                        win.genreFilter = modelData.name
                                    else if (group === "composers")
                                        win.composerFilter = modelData.name
                                    else
                                        win.artistFilter = modelData.name }
                                Keys.onSpacePressed: open()
                                Keys.onReturnPressed: open()
                                Keys.onEnterPressed: open()
                                border.color: artistRow.activeFocus
                                              ? Theme.focusRing : "transparent"
                                border.width: artistRow.activeFocus ? 1 : 0
                                color: artistArea.pressed
                                       ? Theme.sidebarSelection
                                       : artistArea.containsMouse
                                       ? Theme.hover : "transparent"
                                Accessible.role: Accessible.Button
                                Accessible.name: modelData.name
                                Accessible.onPressAction: open()
                                Artwork {
                                    id: artistArt
                                    width: 40; height: 40; corner: 20
                                    anchors.left: parent.left
                                    anchors.leftMargin: 8
                                    anchors.verticalCenter: parent.verticalCenter
                                    seed: win.artworkSeed(artistRow.modelData.name, "")
                                }
                                Column {
                                    anchors.left: artistArt.right
                                    anchors.leftMargin: 12
                                    anchors.right: parent.right
                                    anchors.rightMargin: 16
                                    anchors.verticalCenter: parent.verticalCenter
                                    spacing: 1
                                    Text { width: parent.width
                                           textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                           elide: Text.ElideRight
                                           text: artistRow.modelData.name
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.title3
                                           font.weight: Font.DemiBold }
                                    Text { width: parent.width
                                           textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                           elide: Text.ElideRight
                                           text: (artistRow.modelData.albumCount === 1
                                                      ? qsTr("1 album")
                                                      : qsTr("%1 albums")
                                                          .arg(artistRow.modelData.albumCount))
                                                 + " · "
                                                 + (artistRow.modelData.count === 1
                                                      ? qsTr("1 track")
                                                      : qsTr("%1 tracks")
                                                          .arg(artistRow.modelData.count))
                                           color: Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: Theme.callout }
                                }
                                MouseArea {
                                    id: artistArea
                                    anchors.fill: parent; hoverEnabled: true
                                    onClicked: artistRow.open()
                                }
                                Rectangle { anchors.bottom: parent.bottom
                                            visible: artistRow.index
                                                < (win.view === "genres"
                                                   ? win.genresCache.length
                                                   : win.view === "composers"
                                                     ? win.composersCache.length
                                                     : win.artistsCache.length)
                                                  - 1
                                            anchors.left: parent.left
                                            anchors.leftMargin: 60
                                            anchors.right: parent.right
                                            anchors.rightMargin: 16
                                            height: 1; color: Theme.separator }
                            }
                        }
                    }
                }
            }

            // Up Next queue: floating grouped panel
            GlassPanel {
                id: queuePanel
                z: win.nowPlaying ? 20 : 0
                visible: opacity > 0.01
                opacity: win.showQueue ? 1 : 0
                Behavior on opacity { NumberAnimation {
                    duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
                transform: Translate {
                    x: win.showQueue ? 0 : 24
                    Behavior on x { NumberAnimation {
                        duration: Theme.springMs
                        easing.type: Easing.OutCubic } } }
                anchors.top: toolbar.bottom
                anchors.bottom: win.mini ? parent.bottom : nowBar.top
                anchors.bottomMargin: 8
                anchors.right: parent.right; anchors.rightMargin: 8
                width: 320; radius: Theme.radiusCard
                color: Theme.grouped
                border.width: 1; border.color: Theme.hairline
                Column {
                    anchors.fill: parent; anchors.margins: 16; spacing: 12
                    Item { width: parent.width; height: 30
                        Text { text: qsTr("Continue Playing"); color: Theme.text
                               font.family: Theme.font; font.pixelSize: Theme.title3
                               font.weight: Font.DemiBold
                               anchors.left: parent.left
                               anchors.verticalCenter: parent.verticalCenter }
                        GlassButton { label: qsTr("Clear"); danger: true
                                      anchors.right: parent.right
                                      anchors.verticalCenter: parent.verticalCenter
                                      enabled: win.queue.length > 0
                                      onClicked: Music.clearQueue() }
                    }
                    Text { id: queueEmpty
                        visible: win.queue.length === 0
                        width: parent.width; wrapMode: Text.Wrap
                        text: qsTr("There's no music in the queue.")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.callout; lineHeight: 1.3
                    }
                    ListView {
                        id: queueList
                        width: parent.width
                        height: parent.height - 42
                                - (queueEmpty.visible
                                   ? queueEmpty.height + 12 : 0)
                        clip: true; spacing: 2
                        boundsBehavior: Flickable.StopAtBounds
                        model: win.queue
                        cacheBuffer: 400
                        property int focusIndex: 0
                        function focusQueue(i) {
                            if (count === 0) return
                            focusIndex = Math.max(0, Math.min(count - 1, i))
                            positionViewAtIndex(focusIndex, ListView.Contain)
                            var it = itemAtIndex(focusIndex)
                            if (it) it.forceActiveFocus()
                        }
                        delegate: Rectangle {
                                    id: queueRow
                                    required property string modelData
                                    required property int index
                                    width: queueList.width; height: 46
                                    radius: Theme.radiusRow
                                    activeFocusOnTab: queueRow.index
                                        === Math.min(queueList.focusIndex,
                                                     Math.max(0, queueList.count - 1))
                                    onActiveFocusChanged:
                                        if (activeFocus)
                                            queueList.focusIndex = queueRow.index
                                    Keys.onReturnPressed:
                                        win.play(modelData)
                                    Keys.onEnterPressed:
                                        win.play(modelData)
                                    Keys.onSpacePressed:
                                        win.play(modelData)
                                    Keys.onUpPressed:
                                        queueList.focusQueue(queueRow.index - 1)
                                    Keys.onDownPressed:
                                        queueList.focusQueue(queueRow.index + 1)
                                    Keys.onDeletePressed:
                                        Music.removeFromQueue(queueRow.index)
                                    Keys.onPressed: event => {
                                        if (event.key === Qt.Key_Backspace) {
                                            Music.removeFromQueue(queueRow.index)
                                            event.accepted = true
                                        } else if (event.key === Qt.Key_Home) {
                                            queueList.focusQueue(0)
                                            event.accepted = true
                                        } else if (event.key === Qt.Key_End) {
                                            queueList.focusQueue(queueList.count - 1)
                                            event.accepted = true
                                        }
                                    }
                                    border.color: queueRow.activeFocus
                                                  ? Theme.focusRing
                                                  : "transparent"
                                    border.width: queueRow.activeFocus
                                                  ? 1 : 0
                                    Accessible.role: Accessible.Button
                                    Accessible.name: win.trackByPath(modelData)
                                        ? qsTr("Play %1")
                                              .arg(win.trackByPath(modelData).title)
                                        : modelData
                                    Accessible.onPressAction:
                                        win.play(modelData)
                                    color: queueArea.pressed
                                           ? Theme.sidebarSelection
                                           : queueArea.containsMouse
                                           ? Theme.hover : "transparent"
                                    Artwork {
                                        id: queueArt
                                        width: 32; height: 32; corner: 6
                                        anchors.left: parent.left
                                        anchors.leftMargin: 6
                                        anchors.verticalCenter: parent.verticalCenter
                                        seed: win.artworkSeedForTrack(
                                              win.trackByPath(queueRow.modelData))
                                    }
                                    Column {
                                        anchors.left: queueArt.right
                                        anchors.leftMargin: 9
                                        anchors.right: queueRemove.left
                                        anchors.verticalCenter: parent.verticalCenter
                                        spacing: 0
                                        Text {
                                            textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                            width: parent.width; elide: Text.ElideRight
                                            text: win.trackByPath(queueRow.modelData)
                                                  ? win.trackByPath(queueRow.modelData).title
                                                  : queueRow.modelData
                                            color: queueRow.modelData === win.nowPath
                                                   ? win.musicRed : Theme.text
                                            font.family: Theme.font
                                            font.pixelSize: Theme.fontSize
                                        }
                                        Text {
                                            textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                            width: parent.width; elide: Text.ElideRight
                                            text: win.trackByPath(queueRow.modelData)
                                                  ? win.trackByPath(queueRow.modelData).artist : ""
                                            color: Theme.muted; font.family: Theme.font
                                            font.pixelSize: Theme.subhead
                                        }
                                    }
                                    IconBtn {
                                        id: queueRemove
                                        anchors.right: parent.right
                                        anchors.verticalCenter: parent.verticalCenter
                                        icon: "x"
                                        label: win.trackByPath(queueRow.modelData)
                                            ? qsTr("Remove %1").arg(
                                                  win.trackByPath(queueRow.modelData).title)
                                            : qsTr("Remove")
                                        width: 26; height: 24
                                        onClicked: Music.removeFromQueue(queueRow.index)
                                    }
                                    MouseArea {
                                        id: queueArea
                                        anchors.fill: parent; z: -1
                                        hoverEnabled: true
                                        acceptedButtons: Qt.LeftButton | Qt.MiddleButton
                                        onClicked: mouse => {
                                            if (mouse.button === Qt.MiddleButton)
                                                Music.removeFromQueue(queueRow.index)
                                            else win.play(queueRow.modelData)
                                        }
                                    }
                        }
                    }
                }
                DropArea { anchors.fill: parent; keys: ["music-track"]
                    onDropped: drop => {
                        if (drop.source && drop.source.dragPath)
                            Music.enqueue(drop.source.dragPath)
                    } }
            }

            // Lyrics: floating grouped panel, same slot as Up Next
            // (opening one closes the other). Synced lines highlight
            // with playback and auto-scroll while Follow is on;
            // clicking a synced line seeks to it.
            GlassPanel {
                id: lyricsPanel
                z: win.nowPlaying ? 20 : 0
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
                width: 320; radius: Theme.radiusCard; color: Theme.grouped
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
                                   textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                   width: lyricsPanel.width - 130
                                   elide: Text.ElideRight
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead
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
                            radius: height / 2
                            activeFocusOnTab: true
                            Keys.onSpacePressed: followArea.clicked(null)
                            Keys.onReturnPressed: followArea.clicked(null)
                            Keys.onEnterPressed: followArea.clicked(null)
                            color: followArea.pressed ? Theme.selection
                                 : win.lyricsFollow ? Theme.selection
                                 : followArea.containsMouse ? Theme.hover
                                                    : "transparent"
                            Behavior on color { ColorAnimation {
                                duration: Theme.hoverMs } }
                            border.width: followChip.activeFocus ? 1 : 1
                            border.color: followChip.activeFocus
                                          ? Theme.focusRing : Theme.hairline
                            Accessible.role: Accessible.CheckBox
                            Accessible.name: qsTr("Follow lyrics")
                            Accessible.checked: win.lyricsFollow
                            Accessible.onToggleAction:
                                followArea.clicked(null)
                            Text { id: followText
                                   anchors.centerIn: parent
                                   text: qsTr("Follow")
                                   color: win.lyricsFollow ? Theme.accentText
                                                           : Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead
                                   font.weight: Font.DemiBold }
                            MouseArea { id: followArea
                                anchors.fill: parent; hoverEnabled: true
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
                            : qsTr("Play a song to see lyrics here.")
                        color: Theme.muted; font.family: Theme.font
                        font.pixelSize: Theme.callout; lineHeight: 1.3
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
                        // Roving keyboard focus, independent of
                        // the playback highlight: -1 means "the
                        // active line is the Tab stop".
                        property int focusIndex: -1
                        function focusLine(i) {
                            if (count === 0) return
                            focusIndex = Math.max(0,
                                                  Math.min(count - 1, i))
                            var it = itemAtIndex(focusIndex)
                            if (it) it.forceActiveFocus()
                            positionViewAtIndex(focusIndex,
                                                ListView.Contain) }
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
                            radius: Theme.radiusRow
                            color: lyricArea.pressed && Music.lyricsSynced
                                   ? Theme.selection
                                   : lyricArea.containsMouse
                                       && Music.lyricsSynced
                                   ? Theme.hover : "transparent"
                            // Synced lines were click-to-seek
                            // only. One Tab stop (roving, starts
                            // on the active line); Up/Down walk
                            // lines, Home/End jump, Space/Return/
                            // keypad-Enter seeks -- the click
                            // action. Unsynced lines stay
                            // non-focusable, as they are inert
                            // to the mouse too.
                            activeFocusOnTab: Music.lyricsSynced
                                && lyricRow.index === Math.min(
                                    lyricsList.focusIndex >= 0
                                        ? lyricsList.focusIndex
                                        : Math.max(0, win.lyricsActive),
                                    Math.max(0, lyricsList.count - 1))
                            onActiveFocusChanged:
                                if (activeFocus)
                                    lyricsList.focusIndex = lyricRow.index
                            border.width: lyricRow.activeFocus ? 1 : 0
                            border.color: Theme.focusRing
                            Keys.onUpPressed:
                                lyricsList.focusLine(lyricRow.index - 1)
                            Keys.onDownPressed:
                                lyricsList.focusLine(lyricRow.index + 1)
                            Keys.onSpacePressed: lyricRow.seek()
                            Keys.onReturnPressed: lyricRow.seek()
                            Keys.onEnterPressed: lyricRow.seek()
                            Keys.onPressed: event => {
                                if (event.key === Qt.Key_Home) {
                                    lyricsList.focusLine(0)
                                    event.accepted = true
                                } else if (event.key === Qt.Key_End) {
                                    lyricsList.focusLine(
                                        lyricsList.count - 1)
                                    event.accepted = true } }
                            function seek() {
                                if (Music.lyricsSynced) {
                                    Music.seek(lyricRow.modelData.timeMs)
                                    win.lyricsFollow = true } }
                            Accessible.role: Accessible.ListItem
                            Accessible.name: lyricRow.modelData.text || ""
                            Accessible.selected: lyricRow.isActive
                            Accessible.focusable: lyricRow.activeFocusOnTab
                            Accessible.description: Music.lyricsSynced
                                ? qsTr("Press to play from this line.")
                                : ""
                            Accessible.onPressAction: lyricRow.seek()
                            Text { id: lyricText
                                textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                                x: 10; width: parent.width - 20
                                anchors.verticalCenter: parent.verticalCenter
                                wrapMode: Text.Wrap; lineHeight: 1.25
                                text: lyricRow.modelData.text
                                      ? lyricRow.modelData.text
                                      : Music.lyricsSynced
                                        ? qsTr("Instrumental") : ""
                                color: lyricRow.isActive
                                       || !Music.lyricsSynced
                                       ? Theme.text : Theme.muted
                                opacity: lyricRow.isActive
                                         || !Music.lyricsSynced ? 1 : 0.75
                                font.family: Theme.font
                                font.pixelSize: Theme.title2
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
                                    lyricRow.forceActiveFocus()
                                    lyricRow.seek() } }
                        }
                    }
                }
            }

    // MiniPlayer: one compact glass card — artwork, title,
    // scrub hairline, five transport controls (video 06:10).
    // Large Artwork morphs it square; queue/lyrics grow it tall.
    Item { id: miniCard; visible: win.mini; z: 5
           anchors.top: parent.top; anchors.left: parent.left
           anchors.right: parent.right
           height: win.miniHeight()
        Column { anchors.fill: parent; anchors.margins: 12
                 anchors.topMargin: 36; spacing: 6
            Row { width: parent.width; spacing: 12
                  height: win.miniLarge ? 168 : 44
                Artwork { width: win.miniLarge ? 168 : 44
                          height: width; corner: 10
                          anchors.verticalCenter: parent.verticalCenter
                          seed: win.artworkSeedForTrack(
                                    win.trackByPath(win.nowPath))
                          opacity: win.nowPath ? 1 : 0.45
                          button: true; gate: !!win.nowPath
                          Accessible.name: win.miniLarge
                              ? qsTr("Hide large artwork")
                              : qsTr("Show large artwork")
                          onActivated: win.toggleMiniLarge() }
                Column { visible: !win.miniLarge
                         width: parent.width - 68; spacing: 2
                         anchors.verticalCenter: parent.verticalCenter
                    Text { width: parent.width; elide: Text.ElideRight
                           textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                           text: Music.metaTitle ? Music.metaTitle
                               : win.trackByPath(win.nowPath)
                                 ? win.trackByPath(win.nowPath).title
                                 : qsTr("Not Playing")
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.fontSize
                           font.weight: Font.DemiBold }
                    Text { width: parent.width; elide: Text.ElideRight
                           textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                           text: win.trackByPath(win.nowPath)
                               ? (Music.metaArtist
                                  || win.trackByPath(win.nowPath).artist)
                               : ""
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead } } }
            Column { width: parent.width; spacing: 1
                Item { id: miniSeek; width: parent.width; height: 12
                    activeFocusOnTab: Music.seekable
                    Keys.onLeftPressed: Music.seek(Math.max(0, Music.positionMs - 5000))
                    Keys.onRightPressed: Music.seek(Math.min(Music.durationMs, Music.positionMs + 5000))
                    Keys.onDownPressed: Music.seek(Math.max(0, Music.positionMs - 5000))
                    Keys.onUpPressed: Music.seek(Math.min(Music.durationMs, Music.positionMs + 5000))
                    Keys.onPressed: event => {
                        if (event.key === Qt.Key_Home) { Music.seek(0); event.accepted = true }
                        else if (event.key === Qt.Key_End) { Music.seek(Music.durationMs); event.accepted = true } }
                    Rectangle { anchors.verticalCenter: parent.verticalCenter
                                width: parent.width; height: 3; radius: 2
                                color: Theme.separator }
                    Rectangle { anchors.verticalCenter: parent.verticalCenter
                                height: 3; radius: 2; color: win.musicRed
                                width: parent.width * Math.max(0, Math.min(1,
                                    win.seekDrag >= 0 ? win.seekDrag
                                    : Music.durationMs > 0
                                      ? Music.positionMs / Music.durationMs
                                      : 0)) }
                    // Drag scrub shared with the main capsule via
                    // win.seekDrag, so mini/main/Now Playing never
                    // show different positions mid-scrub.
                    MouseArea { anchors.fill: parent; anchors.topMargin: -6
                                anchors.bottomMargin: -6
                                enabled: Music.seekable
                                onPressed: mouse => win.seekDrag =
                                    Math.max(0, Math.min(1,
                                        mouse.x / parent.width))
                                onPositionChanged: mouse => {
                                    if (pressed) win.seekDrag =
                                        Math.max(0, Math.min(1,
                                            mouse.x / parent.width)) }
                                onReleased: {
                                    if (win.seekDrag >= 0)
                                        Music.seek(win.seekDrag
                                                   * Music.durationMs)
                                    win.seekDrag = -1 }
                                onCanceled: win.seekDrag = -1 }
                    Accessible.role: Accessible.Slider
                    Accessible.name: qsTr("Seek")
                    Accessible.focusable: Music.seekable
                    Accessible.description: Music.durationMs > 0
                        ? qsTr("%1 of %2").arg(win.fmtTime(Music.positionMs))
                              .arg(win.fmtTime(Music.durationMs)) : ""
                    Accessible.onIncreaseAction: Music.seek(Math.min(Music.durationMs, Music.positionMs + 5000))
                    Accessible.onDecreaseAction: Music.seek(Math.max(0, Music.positionMs - 5000)) }
                Item { width: parent.width; height: 13
                    Text { anchors.left: parent.left
                           textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                           text: win.fmtTime(win.seekDrag >= 0
                               ? win.seekDrag * Music.durationMs
                               : Music.positionMs)
                           color: Theme.muted; font.family: Theme.monoFont
                           font.pixelSize: Theme.caption }
                    Text { anchors.right: parent.right
                           textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                           text: Music.durationMs > 0
                               ? "-" + win.fmtTime(Music.durationMs
                                   - (win.seekDrag >= 0
                                      ? win.seekDrag * Music.durationMs
                                      : Music.positionMs)) : ""
                           color: Theme.muted; font.family: Theme.monoFont
                           font.pixelSize: Theme.caption } } }
            Row { width: parent.width; spacing: 8
                IconBtn { icon: Music.muted || Music.volume === 0 ? "mute" : "sound"
                          label: Music.muted ? qsTr("Unmute") : qsTr("Mute")
                          tipBelow: false
                          onClicked: Music.setMuted(!Music.muted) }
                GlassSlider { width: parent.width - 48; label: qsTr("Volume")
                    anchors.verticalCenter: parent.verticalCenter
                    value: Music.muted ? 0 : Music.volume
                    onMoved: value => { Music.setVolume(value)
                                        if (value > 0) Music.setMuted(false) } } }
            Row { anchors.horizontalCenter: parent.horizontalCenter
                  spacing: 4
                IconBtn { icon: "shuffle"; label: qsTr("Shuffle"); btnEnabled: !Music.isRadio
                          tipBelow: false; active: win.shuffle
                          onClicked: Music.setShuffle(!win.shuffle) }
                IconBtn { icon: "prev"; label: qsTr("Previous track")
                          tipBelow: false; btnEnabled: !!win.nowPath && !Music.isRadio
                          onClicked: Music.previous() }
                IconBtn { icon: Music.isRadio && Music.playing ? "stop"
                          : Music.playing ? "pause" : "play"
                          label: Music.isRadio && Music.playing ? qsTr("Stop")
                             : Music.playing ? qsTr("Pause") : qsTr("Play")
                          tipBelow: false; width: 40
                          btnEnabled: !!(win.selected || win.nowPath
                                         || win.queue.length > 0)
                          onClicked: win.togglePlay() }
                IconBtn { icon: "next"; label: qsTr("Next track")
                          tipBelow: false
                          btnEnabled: !Music.isRadio && (win.currentTracks.length > 0
                                      || win.queue.length > 0)
                          onClicked: win.nextTrack() }
                IconBtn { icon: "repeat"; label: qsTr("Repeat"); btnEnabled: !Music.isRadio
                          tipBelow: false; active: win.repeat
                          onClicked: Music.setRepeatOne(!win.repeat) }
                Item { width: 10; height: 1 }
                IconBtn { icon: "lyrics"; label: qsTr("Lyrics")
                          tipBelow: false; btnEnabled: !!win.nowPath && !Music.isRadio
                          active: win.showLyrics
                          onClicked: win.toggleMiniPanel("lyrics") }
                IconBtn { icon: "queue"; label: qsTr("Up Next")
                          tipBelow: false; active: win.showQueue
                          onClicked: win.toggleMiniPanel("queue") }
                IconBtn { icon: "expand"; label: qsTr("Exit Mini Player")
                          tipBelow: false
                          onClicked: win.toggleMini() } } } }

    // ---- bottom floating player capsule (ref) -------------------------
    GlassPanel {
        id: nowBar
        visible: !win.mini
        anchors.bottom: parent.bottom; anchors.bottomMargin: 17
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.horizontalCenterOffset: win.mini ? 0
                                                 : (sidebar.width + 8) / 2
        width: win.mini ? parent.width - 24
                        : Math.min(705, parent.width - sidebar.width - 32)
        Behavior on width { NumberAnimation { duration: Theme.springMs
                                              easing.type: Easing.OutCubic } }
        height: 51; radius: 26; color: Theme.glassStrong; z: 10
        Row { id: transportRow
              anchors.left: parent.left; anchors.leftMargin: 16
              anchors.verticalCenter: parent.verticalCenter; spacing: 4
            IconBtn { icon: "shuffle"; label: qsTr("Shuffle"); btnEnabled: !Music.isRadio; tipBelow: false
                      toggle: true
                      visible: !win.mini
                      active: win.shuffle
                      onClicked: Music.setShuffle(!win.shuffle) }
            IconBtn { icon: "prev"; label: qsTr("Previous track"); tipBelow: false
                      btnEnabled: !!win.nowPath && !Music.isRadio
                      onClicked: Music.previous() }
            IconBtn { icon: Music.isRadio && Music.playing ? "stop"
                          : Music.playing ? "pause" : "play"
                      label: Music.isRadio && Music.playing ? qsTr("Stop")
                             : Music.playing ? qsTr("Pause") : qsTr("Play")
                      tipBelow: false; width: 40
                      btnEnabled: !!(win.selected || win.nowPath
                                     || win.queue.length > 0)
                      onClicked: win.togglePlay() }
            IconBtn { icon: "next"; label: qsTr("Next track"); tipBelow: false
                      btnEnabled: !Music.isRadio && (win.currentTracks.length > 0 || win.queue.length > 0)
                      onClicked: win.nextTrack() }
            IconBtn { icon: "repeat"; label: qsTr("Repeat"); btnEnabled: !Music.isRadio; tipBelow: false
                      toggle: true
                      visible: !win.mini
                      active: win.repeat
                      onClicked: Music.setRepeatOne(!win.repeat) } }
        Item { anchors.left: transportRow.right; anchors.leftMargin: 8
               MouseArea { anchors.fill: parent; z: 3
                           enabled: !win.nowPath
                           onClicked: win.openNowPlaying() }
               Accessible.role: Accessible.Button
               Accessible.name: qsTr("Now Playing")
               Accessible.onPressAction: win.openNowPlaying()
               anchors.right: nowActions.left; anchors.rightMargin: 8
               anchors.verticalCenter: parent.verticalCenter; height: 50
        Row { id: centreRow; anchors.centerIn: parent; spacing: 12
            Artwork { id: nowArt; width: 36; height: 36; corner: 8
                visible: !win.mini && !!win.nowPath
                anchors.verticalCenter: parent.verticalCenter
                seed: Music.isRadio
                      ? win.artworkSeed(Music.radioStationName, "")
                      : win.artworkSeedForTrack(
                            win.trackByPath(win.nowPath))
                opacity: win.nowPath ? 1 : 0.45
                button: true; gate: !!win.nowPath
                Accessible.name: qsTr("Open Now Playing")
                onActivated: win.openNowPlaying()
                GlassIcon { anchors.centerIn: parent; name: "expand"
                    width: 16; height: 16; color: "white"
                    Accessible.ignored: true
                    visible: nowArtHover.hovered && !!win.nowPath }
                HoverHandler { id: nowArtHover } }
            GlassIcon { name: "music"; width: 22; height: 22
                visible: !win.nowPath && !Music.playbackError
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.muted }
            Column { anchors.verticalCenter: parent.verticalCenter; spacing: 1
                     visible: !!win.nowPath || !!Music.playbackError
                     width: win.mini ? centreRow.parent.width
                         : Math.max(110, Math.min(360,
                             centreRow.parent.width - 72))
                Text { width: parent.width; elide: Text.ElideRight
                    textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                    visible: !!win.nowPath || !!Music.playbackError
                    horizontalAlignment: Text.AlignHCenter
                    text: Music.isRadio
                          ? (Music.radioTitle || Music.radioStationName)
                          : Music.metaTitle ? Music.metaTitle
                          : win.trackByPath(win.nowPath)
                          ? win.trackByPath(win.nowPath).title
                          : qsTr("Not Playing")
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.title3; font.weight: Font.DemiBold }
                Text { width: parent.width; elide: Text.ElideRight
                    textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                    visible: !!win.nowPath || !!Music.playbackError
                    horizontalAlignment: Text.AlignHCenter
                    text: Music.isRadio && Music.radioState !== "unavailable"
                          ? qsTr("%1 · %2").arg(Music.radioStationName)
                                .arg(win.radioStateLabel())
                          : Music.playbackError ? Music.playbackError
                          : win.trackByPath(win.nowPath)
                          ? qsTr("%1 — %2")
                                .arg(Music.metaArtist
                                     || win.trackByPath(win.nowPath).artist)
                                .arg(Music.metaAlbum
                                     || win.trackByPath(win.nowPath).album)
                          : ""
                    color: Music.playbackError ? Theme.dangerText : Theme.muted
                    font.family: Theme.font
                    font.pixelSize: Theme.subhead }
                // Seek: real position/duration; dim and inert until
                // the player reports a seekable stream.
                Text { width: parent.width
                    textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                    visible: Music.isRadio
                    horizontalAlignment: Text.AlignHCenter
                    text: Music.radioState === "playing"
                          ? qsTr("LIVE · %1").arg(win.fmtTime(Music.positionMs))
                          : win.radioStateLabel()
                    color: Music.radioState === "playing"
                           ? win.musicRed : Theme.muted
                    font.family: Theme.font; font.pixelSize: Theme.caption
                    font.weight: Font.DemiBold }
                Row { width: parent.width; spacing: 6
                    visible: !!win.nowPath && !Music.isRadio
                    Text { width: 34; anchors.verticalCenter: parent.verticalCenter
                           textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                           horizontalAlignment: Text.AlignRight
                           text: win.fmtTime(win.seekDrag >= 0
                                             ? win.seekDrag * Music.durationMs
                                             : Music.positionMs)
                           color: Theme.muted; font.family: Theme.monoFont
                           font.pixelSize: Theme.caption }
                    Item { id: seekTrack
                           width: parent.width - 80; height: 14
                           anchors.verticalCenter: parent.verticalCenter
                           activeFocusOnTab: Music.seekable
                           Keys.onLeftPressed:
                               Music.seek(Math.max(0, Music.positionMs - 5000))
                           Keys.onRightPressed:
                               Music.seek(Math.min(Music.durationMs,
                                                   Music.positionMs + 5000))
                           Keys.onDownPressed:
                               Music.seek(Math.max(0, Music.positionMs - 5000))
                           Keys.onUpPressed:
                               Music.seek(Math.min(Music.durationMs,
                                                   Music.positionMs + 5000))
                           Keys.onPressed: function(event) {
                               if (event.key === Qt.Key_Home) {
                                   Music.seek(0); event.accepted = true }
                               else if (event.key === Qt.Key_End) {
                                   Music.seek(Music.durationMs)
                                   event.accepted = true } }
                           Accessible.role: Accessible.Slider
                           Accessible.name: qsTr("Seek")
                           // Slider announced no value at all.
                           Accessible.description: qsTr("%1 of %2")
                               .arg(win.fmtTime(Music.positionMs))
                               .arg(win.fmtTime(Music.durationMs))
                           Accessible.onIncreaseAction:
                               Music.seek(Math.min(Music.durationMs,
                                                   Music.positionMs + 5000))
                           Accessible.onDecreaseAction:
                               Music.seek(Math.max(0,
                                                   Music.positionMs - 5000))
                        Rectangle { anchors.fill: parent; radius: 7
                                    color: "transparent"
                                    visible: seekTrack.activeFocus
                                    border.width: 1
                                    border.color: Theme.focusRing }
                        Rectangle { anchors.verticalCenter: parent.verticalCenter
                                    width: parent.width; height: 4; radius: 2
                                    color: Theme.separator }
                        Rectangle { anchors.verticalCenter: parent.verticalCenter
                                    height: 4; radius: 2
                                    color: Music.seekable ? win.musicRed
                                                          : Theme.disabledText
                                    width: parent.width * Math.max(0, Math.min(1,
                                        win.seekDrag >= 0
                                        ? win.seekDrag
                                        : Music.durationMs > 0
                                          ? Music.positionMs / Music.durationMs
                                          : 0)) }
                        Rectangle { width: seekArea.containsMouse
                                           || seekTrack.activeFocus
                                           ? 14 : 10
                                    height: width; radius: width / 2
                                    Behavior on width { NumberAnimation {
                                        duration: Theme.reduceMotion
                                                  ? 0 : Theme.hoverMs } }
                                    color: Music.seekable ? "white"
                                                          : Theme.disabledCapsule
                                    border.color: Theme.dark ? Theme.hairline
                                                  : Qt.rgba(0, 0, 0, 0.30)
                                    border.width: 1
                                    anchors.verticalCenter: parent.verticalCenter
                                    x: Math.max(0, Math.min(
                                        parent.width - width,
                                        parent.width * (win.seekDrag >= 0
                                            ? win.seekDrag
                                            : Music.durationMs > 0
                                              ? Music.positionMs / Music.durationMs
                                              : 0) - width / 2)) }
                        MouseArea { id: seekArea; anchors.fill: parent
                                    anchors.topMargin: -7
                                    anchors.bottomMargin: -7
                                    hoverEnabled: true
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
                           textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                           text: Music.durationMs > 0
                                 ? "-" + win.fmtTime(Music.durationMs
                                     - (win.seekDrag >= 0
                                        ? win.seekDrag * Music.durationMs
                                        : Music.positionMs))
                                 : "\u2014:\u2014"
                           color: Theme.muted; font.family: Theme.monoFont
                           font.pixelSize: Theme.caption } } } } }
        Row { id: nowActions
              anchors.right: parent.right; anchors.rightMargin: 16
              anchors.verticalCenter: parent.verticalCenter; spacing: 4
            IconBtn { toggle: true; icon: "lyrics"
                      label: win.showLyrics ? qsTr("Hide lyrics")
                                            : qsTr("Lyrics")
                      tipBelow: false; btnEnabled: !!win.nowPath && !Music.isRadio
                      active: win.showLyrics
                      visible: !win.mini
                      onClicked: {
                          win.showLyrics = !win.showLyrics
                          if (win.showLyrics) {
                              win.showQueue = false
                              win.lyricsFollow = true
                              Music.reloadLyrics()
                          } } }
            IconBtn { toggle: true; icon: "queue"; visible: !win.mini
                      label: qsTr("Continue Playing"); tipBelow: false
                      active: win.showQueue
                      onClicked: {
                          win.showQueue = !win.showQueue
                          if (win.showQueue) win.showLyrics = false } }
            GlassSlider { width: 90; label: qsTr("Volume")
                          visible: nowBar.width >= 600
                          anchors.verticalCenter: parent.verticalCenter
                          value: Music.muted ? 0 : Music.volume
                          onMoved: value => { Music.setVolume(value)
                                              if (value > 0) Music.setMuted(false) } }
            IconBtn { icon: Music.muted || Music.volume === 0
                            ? "mute" : "sound"
                      label: Music.muted ? qsTr("Unmute") : qsTr("Mute")
                      tipBelow: false
                      visible: !win.mini
                      onClicked: Music.setMuted(!Music.muted) }
            }
    }
    Rectangle { id: errorBanner; z: 15
        visible: Music.playbackError.length > 0 && !win.mini
        anchors.bottom: nowBar.top; anchors.bottomMargin: 8
        anchors.horizontalCenter: nowBar.horizontalCenter
        width: Math.min(640, nowBar.width); height: 34; radius: 17
        color: Theme.grouped; border.width: 1; border.color: Theme.hairline
        Text { anchors.fill: parent; anchors.leftMargin: 16
               textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
               anchors.rightMargin: 16; verticalAlignment: Text.AlignVCenter
               elide: Text.ElideRight; text: Music.playbackError
               color: Theme.dangerText; font.family: Theme.font
               font.pixelSize: Theme.callout } }
    // ---- Now Playing: full-window immersive surface (video 06:07).
    // Intrinsic dark in both themes; artwork-derived seed, white
    // transport, scrub hairline, lyrics/queue share the right half
    // via the existing panels' state.
    Rectangle { id: nowPlayingView; z: 30
        anchors.fill: parent
        visible: opacity > 0.01
        opacity: win.nowPlaying && !win.mini ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
        // Theme glass tokens (batch953 F10): Clear stays truly
        // clear, Tinted follows the preset; no intrinsic dark.
        gradient: Gradient { orientation: Gradient.Horizontal
            GradientStop { position: 0; color: Theme.grouped }
            GradientStop { position: 1; color: Theme.capsule } }
        MouseArea { anchors.fill: parent; onClicked: {} }
        IconBtn { id: npClose; icon: "x"; label: qsTr("Close Now Playing"); ink: Theme.text
            anchors.left: parent.left; anchors.leftMargin: 20
            anchors.top: parent.top; anchors.topMargin: 16
            onClicked: win.closeNowPlaying() }
        Column { anchors.left: parent.left; anchors.leftMargin: 56
                 anchors.verticalCenter: parent.verticalCenter
                 width: Math.min(360, parent.width * 0.42); spacing: 18
            Artwork { width: parent.width; height: parent.width; corner: 14
                seed: Music.isRadio
                      ? win.artworkSeed(Music.radioStationName, "")
                      : win.artworkSeedForTrack(
                            win.trackByPath(win.nowPath)) }
            Column { width: parent.width; spacing: 2
                Text { width: parent.width; elide: Text.ElideRight
                    textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                    text: Music.isRadio
                          ? (Music.radioTitle || Music.radioStationName)
                          : Music.metaTitle || (win.trackByPath(win.nowPath)
                          ? win.trackByPath(win.nowPath).title : qsTr("Not Playing"))
                    color: Theme.text; font.family: Theme.font
                    font.pixelSize: Theme.title1; font.weight: Font.Bold }
                Text { width: parent.width; elide: Text.ElideRight
                    textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                    text: Music.isRadio
                          ? qsTr("%1 · %2").arg(Music.radioStationName)
                                .arg(win.radioStateLabel())
                          : win.trackByPath(win.nowPath)
                          ? (Music.metaArtist || win.trackByPath(win.nowPath).artist)
                            + " — " + (Music.metaAlbum || win.trackByPath(win.nowPath).album) : ""
                    color: Theme.muted; font.family: Theme.font
                    font.pixelSize: Theme.fontSize } }
            Item { id: npSeek; width: parent.width; height: 18
                activeFocusOnTab: Music.seekable
                Keys.onLeftPressed: Music.seek(Math.max(0, Music.positionMs - 5000))
                Keys.onRightPressed: Music.seek(Math.min(Music.durationMs, Music.positionMs + 5000))
                Keys.onDownPressed: Music.seek(Math.max(0, Music.positionMs - 5000))
                Keys.onUpPressed: Music.seek(Math.min(Music.durationMs, Music.positionMs + 5000))
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Home) { Music.seek(0); event.accepted = true }
                    else if (event.key === Qt.Key_End) { Music.seek(Music.durationMs); event.accepted = true } }
                Accessible.role: Accessible.Slider
                Accessible.name: qsTr("Seek")
                Accessible.focusable: Music.seekable
                Accessible.description: qsTr("%1 of %2").arg(win.fmtTime(Music.positionMs)).arg(win.fmtTime(Music.durationMs))
                Accessible.onIncreaseAction: Music.seek(Math.min(Music.durationMs, Music.positionMs + 5000))
                Accessible.onDecreaseAction: Music.seek(Math.max(0, Music.positionMs - 5000))
                Rectangle { anchors.fill: parent; radius: 6; color: "transparent"
                    visible: npSeek.activeFocus; border.width: 1; border.color: Theme.focusRing }
                Rectangle { anchors.verticalCenter: parent.verticalCenter
                    width: parent.width; height: 3; radius: 1.5
                    color: Theme.separator
                    Rectangle { height: parent.height; radius: 1.5; color: Theme.text
                        width: parent.width * (win.seekDrag >= 0 ? win.seekDrag
                            : Music.durationMs > 0
                            ? Math.max(0, Math.min(1, Music.positionMs / Music.durationMs)) : 0) } }
                MouseArea { anchors.fill: parent; anchors.topMargin: -8; anchors.bottomMargin: -8
                    enabled: Music.seekable
                    onPressed: mouse => win.seekDrag = Math.max(0, Math.min(1, mouse.x / parent.width))
                    onPositionChanged: mouse => { if (pressed) win.seekDrag = Math.max(0, Math.min(1, mouse.x / parent.width)) }
                    onReleased: { if (win.seekDrag >= 0) Music.seek(win.seekDrag * Music.durationMs); win.seekDrag = -1 }
                    onCanceled: win.seekDrag = -1 }
                Text { anchors.left: parent.left; anchors.top: parent.bottom
                    textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                    text: win.fmtTime(Music.positionMs)
                    color: Theme.muted; font.family: Theme.monoFont
                    font.pixelSize: Theme.caption }
                Text { anchors.right: parent.right; anchors.top: parent.bottom
                    textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                    text: Music.durationMs > 0
                          ? "-" + win.fmtTime(Music.durationMs - Music.positionMs) : ""
                    color: Theme.muted; font.family: Theme.monoFont
                    font.pixelSize: Theme.caption } }
            Row { anchors.horizontalCenter: parent.horizontalCenter; spacing: 10
                IconBtn { icon: "shuffle"; label: qsTr("Shuffle"); btnEnabled: !Music.isRadio; ink: Theme.text
                    toggle: true; active: win.shuffle
                    onClicked: Music.setShuffle(!win.shuffle) }
                IconBtn { icon: "prev"; label: qsTr("Previous track"); ink: Theme.text
                    btnEnabled: !!win.nowPath && !Music.isRadio; onClicked: Music.previous() }
                IconBtn { icon: Music.isRadio && Music.playing ? "stop"
                          : Music.playing ? "pause" : "play"
                    label: Music.isRadio && Music.playing ? qsTr("Stop")
                             : Music.playing ? qsTr("Pause") : qsTr("Play")
                    ink: Theme.text; width: 48
                    onClicked: win.togglePlay() }
                IconBtn { icon: "next"; label: qsTr("Next track"); ink: Theme.text
                    btnEnabled: !Music.isRadio
                    onClicked: win.nextTrack() }
                IconBtn { icon: "repeat"; label: qsTr("Repeat"); btnEnabled: !Music.isRadio; ink: Theme.text
                    toggle: true; active: win.repeat
                    onClicked: Music.setRepeatOne(!win.repeat) } }
            Row { width: parent.width; spacing: 8
                IconBtn { icon: Music.muted || Music.volume === 0 ? "mute" : "sound"
                          label: Music.muted ? qsTr("Unmute") : qsTr("Mute"); ink: Theme.text
                          onClicked: Music.setMuted(!Music.muted) }
                GlassSlider { width: parent.width - 130; label: qsTr("Volume")
                    anchors.verticalCenter: parent.verticalCenter
                    value: Music.muted ? 0 : Music.volume
                    onMoved: value => { Music.setVolume(value)
                                        if (value > 0) Music.setMuted(false) } }
                IconBtn { toggle: true; icon: "lyrics"; label: qsTr("Lyrics"); ink: Theme.text
                          btnEnabled: !!win.nowPath && !Music.isRadio; active: win.showLyrics
                          onClicked: { win.showLyrics = !win.showLyrics
                                       if (win.showLyrics) { win.showQueue = false
                                           win.lyricsFollow = true; Music.reloadLyrics() } } }
                IconBtn { toggle: true; icon: "queue"; label: qsTr("Continue Playing"); ink: Theme.text
                          active: win.showQueue
                          onClicked: { win.showQueue = !win.showQueue
                                       if (win.showQueue) win.showLyrics = false } } } }
        Column { anchors.right: parent.right; anchors.rightMargin: 56
                 anchors.verticalCenter: parent.verticalCenter
                 width: Math.max(220, parent.width * 0.38); spacing: 10
                 visible: parent.width > 640
            Text { width: parent.width; wrapMode: Text.Wrap
                visible: Music.lyricsLines.length === 0
                text: win.nowPath ? qsTr("No lyrics for this track.")
                                  : qsTr("Play a song to see lyrics here.")
                color: Theme.muted; font.family: Theme.font
                font.pixelSize: Theme.title3; font.weight: Font.DemiBold }
            Repeater { model: Music.lyricsLines.slice(
                            Math.max(0, win.lyricsActive - 2),
                            Math.max(0, win.lyricsActive - 2) + 7)
                delegate: Text { required property var modelData
                    textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                    required property int index
                    width: parent.width; wrapMode: Text.Wrap
                    text: modelData.text || ""
                    color: index === Math.min(2, win.lyricsActive)
                           ? Theme.text : Theme.muted
                    font.family: Theme.font; font.pixelSize: Theme.title2
                    font.weight: index === Math.min(2, win.lyricsActive)
                                 ? Font.Bold : Font.DemiBold } } }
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
                { label: qsTr("Favourite"), id: "fav",
                  checked: win.trackByPath(trackMenu.path)
                           ? win.trackByPath(trackMenu.path).favourite
                           : false },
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
            if (win.checkedPaths.length > 1
                    && win.isChecked(trackMenu.path))
                items.push({ label: qsTr("Edit Tags for %1 Tracks\u2026")
                                 .arg(win.checkedPaths.length),
                             id: "batchtags" })
            items.push({ label: qsTr("Edit Tags\u2026"), id: "tags" })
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
            else if (id === "tags") tagSheet.openFor(trackMenu.path)
            else if (id === "batchtags")
                batchSheet.openFor(win.checkedPaths.slice())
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
        sheetHeight: 248
        Column { width: parent.width; spacing: 12
            Text { width: parent.width; wrapMode: Text.Wrap
                   text: qsTr("Right-click a track to add it to a playlist.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.fontSize; lineHeight: 1.3 }
            GlassTextField { id: playlistNameField; width: parent.width
                             placeholder: qsTr("Playlist name")
                             onAccepted: if (createPlaylistBtn.enabled)
                                             createPlaylistBtn.clicked() }
            Text { height: Math.max(16, implicitHeight)
                   textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                   width: parent.width; wrapMode: Text.Wrap
                   maximumLineCount: 2; elide: Text.ElideRight
                   text: Music.error; color: Theme.dangerText
                   font.family: Theme.font; font.pixelSize: Theme.callout }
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
        sheetHeight: 232
        Column { width: parent.width; spacing: 12
            GlassTextField { id: renameField; width: parent.width
                             placeholder: qsTr("Playlist name")
                             onAccepted: if (renameBtn.enabled)
                                             renameBtn.clicked() }
            Text { height: Math.max(16, implicitHeight)
                   textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                   width: parent.width; wrapMode: Text.Wrap
                   maximumLineCount: 2; elide: Text.ElideRight
                   text: Music.error; color: Theme.dangerText
                   font.family: Theme.font; font.pixelSize: Theme.callout }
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

    // Edit Tags: embedded values only (never the filename/folder
    // fallback, so saving cannot bake a guess into the file).
    // Unsupported formats open the same sheet with the reason
    // stated and Save disabled -- never a silent no-op.
    component TagFieldRow: Row {
        id: tagRow
        property string label: ""
        property alias text: tagField.text
        property string placeholder: ""
        property bool fieldEnabled: true
        signal accepted()
        width: parent ? parent.width : 0
        spacing: 10
        // Narrow (batch447 F6): label column shrinks before the
        // field does; field width never goes negative.
        readonly property real _labelW: tagRow.width >= 420 ? 104
                                      : tagRow.width >= 320 ? 80 : 56
        Item { width: tagRow._labelW; height: tagField.height
               anchors.verticalCenter: parent.verticalCenter
            Text { id: tagLabel; anchors.fill: parent
                   text: tagRow.label
                   verticalAlignment: Text.AlignVCenter
                   horizontalAlignment: Text.AlignRight
                   elide: Text.ElideRight
                   color: tagRow.fieldEnabled ? Theme.muted
                                              : Theme.disabledGlyph
                   font.family: Theme.font
                   font.pixelSize: Theme.callout }
            GlassTooltip { text: tagRow.label
                           shown: tagLabel.truncated
                                  && tagLabelArea.containsMouse }
            MouseArea { id: tagLabelArea; anchors.fill: parent
                        hoverEnabled: true
                        enabled: tagRow.fieldEnabled
                        // Label click focuses its field (F5).
                        onClicked: tagField.forceActiveFocus() } }
        GlassTextField { id: tagField
                         width: Math.max(40, tagRow.width
                                         - tagRow._labelW - 10)
                         label: tagRow.label.length > 0
                             ? tagRow.label : tagRow.placeholder
                         placeholder: tagRow.placeholder
                         enabled: tagRow.fieldEnabled
                         onAccepted: tagRow.accepted() }
    }
    GlassSheet {
        id: tagSheet
        property string path: ""
        property bool supported: false
        property bool playing: false
        property string format: ""
        property string reason: ""
        property string error: ""
        property var fileSize: -1
        property var fileMtimeMs: -1
        property string original: ""
        title: qsTr("Edit Tags")
        sheetWidth: 540
        sheetHeight: 620
        function snapshot() {
            return tagTitle.text + "\u0001" + tagArtist.text
                   + "\u0001" + tagAlbumArtist.text + "\u0001"
                   + tagAlbum.text + "\u0001" + tagGenre.text
                   + "\u0001" + tagComposer.text + "\u0001"
                   + tagDate.text + "\u0001" + tagTrack.text
        }
        function openFor(trackPath) {
            var info = Music.tagEditInfo(trackPath)
            tagSheet.path = trackPath
            tagSheet.supported = info.supported
            tagSheet.playing = info.playing
            tagSheet.format = info.format
            tagSheet.reason = info.reason
            tagSheet.fileSize = info.size
            tagSheet.fileMtimeMs = info.mtimeMs
            tagSheet.error = ""
            tagTitle.text = info.title
            tagArtist.text = info.artist
            tagAlbumArtist.text = info.albumArtist
            tagAlbum.text = info.album
            tagGenre.text = info.genre
            tagComposer.text = info.composer
            tagDate.text = info.date
            tagTrack.text = info.track
            tagSheet.original = tagSheet.snapshot()
            tagSheet.open()
            tagFieldFocus.restart()
        }
        function save() {
            var err = Music.saveTags(
                tagSheet.path, tagTitle.text, tagArtist.text,
                tagAlbumArtist.text, tagAlbum.text, tagGenre.text,
                tagComposer.text, tagDate.text, tagTrack.text,
                tagSheet.fileSize, tagSheet.fileMtimeMs)
            if (err.length > 0) tagSheet.error = err
            else tagSheet.close()
        }
        Column { width: parent.width; spacing: 10
            Text { width: parent.width
                   textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                   text: tagSheet.path.split("/").pop()
                         + (tagSheet.supported
                            ? qsTr(" \u00b7 %1").arg(tagSheet.format)
                            : "")
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   font.weight: Font.DemiBold; elide: Text.ElideMiddle }
            Text { width: parent.width; wrapMode: Text.Wrap
                   textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                   visible: !tagSheet.supported || tagSheet.playing
                   text: tagSheet.playing
                       ? qsTr("That track is loaded in the player. Stop playback, then edit its tags.")
                       : tagSheet.reason
                   color: Theme.dangerText; font.family: Theme.font
                   font.pixelSize: Theme.callout; lineHeight: 1.35 }
            TagFieldRow { id: tagTitle; label: qsTr("Title")
                          placeholder: qsTr("Title")
                          fieldEnabled: tagSheet.supported
                          onAccepted: if (tagSaveBtn.enabled)
                                          tagSheet.save() }
            TagFieldRow { id: tagArtist; label: qsTr("Artist")
                          placeholder: qsTr("Artist")
                          fieldEnabled: tagSheet.supported
                          onAccepted: if (tagSaveBtn.enabled)
                                          tagSheet.save() }
            TagFieldRow { id: tagAlbumArtist
                          label: qsTr("Album Artist")
                          placeholder: qsTr("Album Artist")
                          fieldEnabled: tagSheet.supported
                          onAccepted: if (tagSaveBtn.enabled)
                                          tagSheet.save() }
            TagFieldRow { id: tagAlbum; label: qsTr("Album")
                          placeholder: qsTr("Album")
                          fieldEnabled: tagSheet.supported
                          onAccepted: if (tagSaveBtn.enabled)
                                          tagSheet.save() }
            TagFieldRow { id: tagGenre; label: qsTr("Genre")
                          placeholder: qsTr("Genre")
                          fieldEnabled: tagSheet.supported
                          onAccepted: if (tagSaveBtn.enabled)
                                          tagSheet.save() }
            TagFieldRow { id: tagComposer; label: qsTr("Composer")
                          placeholder: qsTr("Composer")
                          fieldEnabled: tagSheet.supported
                          onAccepted: if (tagSaveBtn.enabled)
                                          tagSheet.save() }
            TagFieldRow { id: tagDate; label: qsTr("Date")
                          placeholder: qsTr("YYYY-MM-DD")
                          fieldEnabled: tagSheet.supported
                          onAccepted: if (tagSaveBtn.enabled)
                                          tagSheet.save() }
            TagFieldRow { id: tagTrack; label: qsTr("Track")
                          placeholder: qsTr("e.g. 3/12")
                          fieldEnabled: tagSheet.supported
                          onAccepted: if (tagSaveBtn.enabled)
                                          tagSheet.save() }
            Text { width: parent.width; wrapMode: Text.Wrap
                   visible: tagSheet.supported
                   text: qsTr("Separate multiple artists, genres or composers with ; \u2014 clearing a field removes that tag from the file. Date is YYYY, YYYY-MM or YYYY-MM-DD; Track is a number, or 3/12 for track 3 of 12. Everything else in the file (cover art, lyrics) is kept.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead; lineHeight: 1.35 }
            Text { width: parent.width; wrapMode: Text.Wrap
                   textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                   visible: tagSheet.error.length > 0
                   text: tagSheet.error; color: Theme.dangerText
                   font.family: Theme.font
                   font.pixelSize: Theme.callout; lineHeight: 1.35 }
            Row { anchors.right: parent.right; spacing: 8
                GlassButton { label: qsTr("Stop Playback")
                              visible: tagSheet.playing
                              onClicked: { Music.stop()
                                           tagSheet.playing = false } }
                GlassButton { label: qsTr("Cancel")
                              onClicked: tagSheet.close() }
                GlassButton { id: tagSaveBtn; label: qsTr("Save")
                              primary: true
                              enabled: tagSheet.supported
                                       && !tagSheet.playing
                                       && tagSheet.snapshot()
                                          !== tagSheet.original
                              onClicked: tagSheet.save() } }
        }
    }
    // Batch Edit Tags: only fields ticked Apply are written,
    // to every selected track; unticked fields keep each
    // file's own values. Mixed fields prefill empty. Saving
    // shows the per-file report in the sheet -- updated,
    // unchanged, refused (unsupported/read-only, reason
    // stated) and skipped (playing/duplicate) -- never a
    // blanket "done".
    component BatchFieldRow: Row {
        id: batchRow
        property string label: ""
        property alias text: batchField.text
        property bool mixed: false
        property bool apply: false
        signal accepted()
        width: parent ? parent.width : 0
        spacing: 10
        // Narrow (batch447 F6): label/Apply shrink first, field
        // keeps a usable floor and never goes negative (at 200
        // the field was -6 and vanished).
        readonly property real _labelW: batchRow.width >= 420 ? 104
                                      : batchRow.width >= 320 ? 80 : 56
        readonly property real _applyW: batchRow.width >= 360 ? 82 : 64
        // Ticking Apply is to type the replacement (F1): focus
        // moves into the field, existing value selected. Unticking
        // a focused field returns focus to Apply, not nowhere.
        onApplyChanged: {
            if (batchRow.apply) {
                Qt.callLater(function() {
                    if (batchRow.apply && batchField.enabled) {
                        batchField.forceActiveFocus()
                        batchField.selectAll()
                    }
                })
            } else if (batchField.activeFocus
                       || batchField.children.length > 0
                          && batchField.children[0].activeFocus) {
                applyBtn.forceActiveFocus()
            }
        }
        Item { width: batchRow._labelW; height: batchField.height
               anchors.verticalCenter: parent.verticalCenter
            Text { id: batchLabel; anchors.fill: parent
                   text: batchRow.label
                   verticalAlignment: Text.AlignVCenter
                   horizontalAlignment: Text.AlignRight
                   elide: Text.ElideRight
                   // Unticked reads dimmer than ticked (F7):
                   // muted == disabledText, so use disabledGlyph.
                   color: batchRow.apply ? Theme.muted
                                         : Theme.disabledGlyph
                   font.family: Theme.font
                   font.pixelSize: Theme.callout }
            GlassTooltip { text: batchRow.label
                           shown: batchLabel.truncated
                                  && batchLabelArea.containsMouse }
            MouseArea { id: batchLabelArea; anchors.fill: parent
                        hoverEnabled: true
                        onClicked: batchField.forceActiveFocus() } }
        GlassTextField { id: batchField
                         width: Math.max(40, batchRow.width
                                         - batchRow._labelW
                                         - batchRow._applyW - 20)
                         label: batchRow.label.length > 0
                             ? batchRow.label
                             : batchRow.mixed
                               ? qsTr("Mixed — type to replace all")
                               : batchRow.label
                         placeholder: batchRow.mixed
                             ? qsTr("Mixed — type to replace all")
                             : batchRow.label
                         // Unticked: readOnly-but-selectable (F7)
                         // so the current value can be checked /
                         // copied; dimmed, out of Tab order.
                         readOnly: !batchRow.apply
                         opacity: batchRow.apply ? 1 : 0.6
                         activeFocusOnTab: batchRow.apply
                         onAccepted: if (batchRow.apply)
                                         batchRow.accepted() }
        GlassButton { id: applyBtn; width: batchRow._applyW
                      label: qsTr("Apply")
                      accessibleName: batchRow.label.length > 0
                          ? qsTr("Apply %1").arg(batchRow.label)
                          : qsTr("Apply")
                      primary: batchRow.apply
                      Accessible.checkable: true
                      Accessible.checked: batchRow.apply
                      anchors.verticalCenter: parent.verticalCenter
                      onClicked: batchRow.apply = !batchRow.apply }
    }
    GlassSheet {
        id: batchSheet
        property var paths: []
        property string infoText: ""
        property string reportText: ""
        property bool saved: false
        title: qsTr("Edit Tags for %1 Tracks").arg(batchSheet.paths.length)
        sheetWidth: 560
        sheetHeight: 700
        function openFor(trackPaths) {
            var info = Music.batchTagInfo(trackPaths)
            batchSheet.paths = trackPaths
            batchSheet.saved = false
            batchSheet.reportText = ""
            var bits = [qsTr("%1 tracks").arg(info.total)]
            if (info.unsupported > 0)
                bits.push(qsTr("%1 cannot be edited (reason shown after saving)")
                              .arg(info.unsupported))
            if (info.protectedCount > 0)
                bits.push(qsTr("the playing track will be skipped"))
            batchSheet.infoText = bits.join(" · ")
            batchTitle.text = info.title
            batchTitle.mixed = info.mixedTitle
            batchArtist.text = info.artist
            batchArtist.mixed = info.mixedArtist
            batchAlbumArtist.text = info.albumArtist
            batchAlbumArtist.mixed = info.mixedAlbumArtist
            batchAlbum.text = info.album
            batchAlbum.mixed = info.mixedAlbum
            batchGenre.text = info.genre
            batchGenre.mixed = info.mixedGenre
            batchComposer.text = info.composer
            batchComposer.mixed = info.mixedComposer
            batchDate.text = info.date
            batchDate.mixed = info.mixedDate
            batchTrack.text = info.track
            batchTrack.mixed = info.mixedTrack
            // Nothing applies until ticked: opening the sheet
            // and saving can never rewrite a library by
            // accident.
            batchTitle.apply = false
            batchArtist.apply = false
            batchAlbumArtist.apply = false
            batchAlbum.apply = false
            batchGenre.apply = false
            batchComposer.apply = false
            batchDate.apply = false
            batchTrack.apply = false
            batchSheet.open()
        }
        function anyApply() {
            return batchTitle.apply || batchArtist.apply
                || batchAlbumArtist.apply || batchAlbum.apply
                || batchGenre.apply || batchComposer.apply
                || batchDate.apply || batchTrack.apply
        }
        function save() {
            var patch = {}
            if (batchTitle.apply) patch.title = batchTitle.text
            if (batchArtist.apply) patch.artist = batchArtist.text
            if (batchAlbumArtist.apply)
                patch.albumArtist = batchAlbumArtist.text
            if (batchAlbum.apply) patch.album = batchAlbum.text
            if (batchGenre.apply) patch.genre = batchGenre.text
            if (batchComposer.apply)
                patch.composer = batchComposer.text
            if (batchDate.apply) patch.date = batchDate.text
            if (batchTrack.apply) patch.track = batchTrack.text
            var report = Music.saveBatchTags(batchSheet.paths, patch)
            var lines = [report.summary]
            for (var i = 0; i < report.entries.length; i++) {
                var e = report.entries[i]
                lines.push(e.name + ": " + e.status
                           + (e.reason.length > 0
                              ? " — " + e.reason : ""))
            }
            batchSheet.reportText = lines.join("\n")
            batchSheet.saved = true
        }
        Column { width: parent.width; spacing: 10
            Text { width: parent.width; wrapMode: Text.Wrap
                   textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                   text: batchSheet.infoText
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   font.weight: Font.DemiBold }
            BatchFieldRow { id: batchTitle; label: qsTr("Title")
                            onAccepted: if (batchSaveBtn.enabled)
                                            batchSheet.save() }
            BatchFieldRow { id: batchArtist; label: qsTr("Artist")
                            onAccepted: if (batchSaveBtn.enabled)
                                            batchSheet.save() }
            BatchFieldRow { id: batchAlbumArtist
                            label: qsTr("Album Artist")
                            onAccepted: if (batchSaveBtn.enabled)
                                            batchSheet.save() }
            BatchFieldRow { id: batchAlbum; label: qsTr("Album")
                            onAccepted: if (batchSaveBtn.enabled)
                                            batchSheet.save() }
            BatchFieldRow { id: batchGenre; label: qsTr("Genre")
                            onAccepted: if (batchSaveBtn.enabled)
                                            batchSheet.save() }
            BatchFieldRow { id: batchComposer
                            label: qsTr("Composer")
                            onAccepted: if (batchSaveBtn.enabled)
                                            batchSheet.save() }
            BatchFieldRow { id: batchDate; label: qsTr("Date")
                            onAccepted: if (batchSaveBtn.enabled)
                                            batchSheet.save() }
            BatchFieldRow { id: batchTrack; label: qsTr("Track")
                            onAccepted: if (batchSaveBtn.enabled)
                                            batchSheet.save() }
            Text { width: parent.width; wrapMode: Text.Wrap
                   text: qsTr("Tick Apply on the fields to write to every selected track; unticked fields keep each file's own values. Clearing a ticked field removes that tag everywhere. Separate multiple artists, genres or composers with ; Date is YYYY-MM-DD, Track is 3 or 3/12.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead; lineHeight: 1.35 }
            Item { width: parent.width
                   height: Math.max(48, Math.min(110, win.height - 524))
                   visible: batchSheet.reportText.length > 0
            Flickable { id: batchReportFlick
                        anchors.fill: parent
                        // Flexible: fixed 110 clipped the Close
                        // row off the sheet at minimum height.
                        clip: true
                        boundsBehavior: Flickable.StopAtBounds
                        activeFocusOnTab: visible
                                          && contentHeight > height
                        Accessible.role: Accessible.Grouping
                        Accessible.name: qsTr("Save report")
                        Accessible.description: qsTr("Arrow keys scroll the report.")
                        Keys.onUpPressed: contentY = Math.max(0, contentY - 36)
                        Keys.onDownPressed: contentY = Math.min(
                            Math.max(0, contentHeight - height),
                            contentY + 36)
                        contentHeight: batchReport.implicitHeight
                Text { id: batchReport; width: parent.width
                       textFormat: Text.PlainText // batch756: file/remote text, never AutoText markup
                       wrapMode: Text.Wrap
                       text: batchSheet.reportText
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: Theme.callout
                       lineHeight: 1.35 } }
            Rectangle { anchors.fill: parent; radius: Theme.radiusChip
                        color: "transparent"
                        border.width: 1; border.color: Theme.focusRing
                        visible: batchReportFlick.activeFocus } }
            Row { anchors.right: parent.right; spacing: 8
                GlassButton { label: batchSheet.saved
                                  ? qsTr("Close") : qsTr("Cancel")
                              onClicked: batchSheet.close() }
                GlassButton { id: batchSaveBtn
                              label: qsTr("Save to %1 Tracks")
                                  .arg(batchSheet.paths.length)
                              primary: true
                              visible: !batchSheet.saved
                              enabled: batchSheet.anyApply()
                              onClicked: batchSheet.save() } }
        }
    }
    Timer { id: tagFieldFocus; interval: 60
            onTriggered: if (tagTitle.children.length > 1
                             && tagTitle.children[1].children.length > 0)
                             tagTitle.children[1].children[0]
                                 .forceActiveFocus() }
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
               enabled: !!win.nowPath
               onActivated: {
                   win.showLyrics = !win.showLyrics
                   if (win.showLyrics) {
                       win.showQueue = false
                       win.lyricsFollow = true
                       Music.reloadLyrics()
                   } } }
    Shortcut { sequence: "Escape"
               enabled: (win.nowPlaying || win.mini || win.query.length > 0)
                        && !newPlaylistSheet.visible
                        && !renameSheet.visible && !tagSheet.visible && !batchSheet.visible
                        && !deletePlaylistDialog.visible
               onActivated: {
                   if (win.nowPlaying) win.closeNowPlaying()
                   else if (win.mini) win.toggleMini()
                   else { searchCapsule.text = ""; win.query = "" } } }
    Shortcut { sequence: "Up"
               // batch953 F3: bare focus + track-table view only,
               // never hijack queue/lyrics/sidebar/seek arrows.
               enabled: win.focusIsBare() && !win.nowPlaying && !win.mini
                        && !searchCapsule.focused && !newPlaylistSheet.visible
                        && !renameSheet.visible && !tagSheet.visible && !batchSheet.visible
                        && !deletePlaylistDialog.visible
                        && ["songs","search","recent","favourites","playlist"].indexOf(win.view) >= 0
               onActivated: win.moveSelection(-1) }
    Shortcut { sequence: "Down"
               // batch953 F3: bare focus + track-table view only,
               // never hijack queue/lyrics/sidebar/seek arrows.
               enabled: win.focusIsBare() && !win.nowPlaying && !win.mini
                        && !searchCapsule.focused && !newPlaylistSheet.visible
                        && !renameSheet.visible && !tagSheet.visible && !batchSheet.visible
                        && !deletePlaylistDialog.visible
                        && ["songs","search","recent","favourites","playlist"].indexOf(win.view) >= 0
               onActivated: win.moveSelection(1) }
    Shortcut { sequence: "Space"
               enabled: (win.selected.length > 0 || win.nowPath.length > 0)
                        && win.focusIsBare()
                        && !searchCapsule.focused
                        && !newPlaylistSheet.visible && !renameSheet.visible
                        && !tagSheet.visible && !batchSheet.visible
                        && !deletePlaylistDialog.visible
               onActivated: win.togglePlay() }
    Shortcut { sequence: "Ctrl+F"
               onActivated: { win.setView("search"); searchCapsule.focusInput() } }
    Shortcut { sequence: "Return"
               enabled: win.selected.length > 0 && !searchCapsule.focused
                        && win.focusIsBare()
                        && !newPlaylistSheet.visible && !renameSheet.visible
                        && !tagSheet.visible && !batchSheet.visible
                        && !deletePlaylistDialog.visible
               onActivated: win.play(win.selected) }
}
