import QtQuick
import QtQuick.Window
import GlassUI
import GlassPhotos
// Photos — macOS-first library: sidebar (Library / Favourites / Recents /
// real ~/Pictures subfolder albums with covers), justified grid (rows
// packed by each photo's real aspect ratio), viewer with filmstrip,
// info inspector (file facts + real EXIF camera details when the
// file carries them), a Live Text inspector (real tesseract OCR
// of the current photo, selectable/copyable, gated by the shared
// Settings pref customize/language-live-text — off hides the
// entry entirely) and a real edit panel. Edits write a new
// "-edited" PNG, never overwrite; trash is the system trash.
// Multi-selection is macOS grammar: Cmd/Ctrl-click toggles,
// Shift-click ranges from the anchor, Cmd+Shift adds the range,
// Ctrl+A takes the visible set; batch favourite / add-to-album /
// trash report partial success honestly (backend counts). No
// seeded photos, no fake EXIF: every number shown comes from the
// file/header. People & Pets is manual tagging only: the user
// names people/pets and tags photos (grid menu, Info chips);
// there is no face recognition and the UI says so. Utilities >
// Duplicates lists exact byte-for-byte
// copies only (SHA-256, backend scan off the UI thread); merging
// a group keeps one copy and trashes the rest after the backend
// re-hashes each extra, so a copy edited since the scan is kept.
GlassWindow {
    id: win
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    sidebarPaneWidth: sidebar.width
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
    // Tabbing used to walk focus past the fold of every
    // Flickable here (grid tiles first: the focused tile's ring
    // sat clipped below the viewport, invisible). Reveal the
    // focused item in whichever scroller contains it; instant
    // (no spatial travel to gate under Reduce Motion). An item
    // taller/wider than the viewport (the Live Text edit) is
    // left alone while any of it shows, so focusing it does
    // not yank the panel back to its top.
    onActiveFocusItemChanged: {
        var item = win.activeFocusItem
        if (!item) return
        var flicks = [personPickFlick, mergePickFlick, panelFlick,
                      stripFlick, gridFlick, collFlick, dupFlick,
                      peopleFlick, sideFlick]
        for (var f = 0; f < flicks.length; f++) {
            var flick = flicks[f], inside = false
            for (var n = item; n; n = n.parent)
                if (n === flick) { inside = true; break }
            if (!inside) continue
            var pos = item.mapToItem(flick.contentItem, 0, 0)
            if (flick.contentHeight > flick.height
                    && item.height < flick.height) {
                if (pos.y < flick.contentY)
                    flick.contentY = Math.max(0, pos.y - 8)
                else if (pos.y + item.height
                         > flick.contentY + flick.height)
                    flick.contentY = Math.min(
                        flick.contentHeight - flick.height,
                        pos.y + item.height - flick.height + 8)
            }
            if (flick.contentWidth > flick.width
                    && item.width < flick.width) {
                if (pos.x < flick.contentX)
                    flick.contentX = Math.max(0, pos.x - 8)
                else if (pos.x + item.width
                         > flick.contentX + flick.width)
                    flick.contentX = Math.min(
                        flick.contentWidth - flick.width,
                        pos.x + item.width - flick.width + 8)
            }
            return
        }
    }
    width: 1180; height: 760; minimumWidth: 900; minimumHeight: 600; visible: true; title: qsTr("Photos")
    // Danger as small text/glyph: Theme.dangerText (>=5:1 both
    // bodies; the old local copy duplicated it at weaker steps).
    color: "transparent" // Liquid Glass body from GlassWindow
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        Photos.refresh()
        // Opened with image files (Files double-click / Open With):
        // show the first one instead of ignoring the argument and
        // landing on the library grid.
        var cliArgs = Qt.application.arguments
        for (var ai = 1; ai < cliArgs.length; ai++) {
            if (cliArgs[ai].startsWith("--")) continue
            win.openPhoto(cliArgs[ai])
            break
        }
        if (Photos.qaState === "info" && Photos.items.length > 0) {
            win.openPhoto(Photos.items[0].path)
            win.panel = "info"
        }
        if (Photos.qaState === "multiselect" && Photos.items.length > 0) {
            var paths = []
            for (var i = 0; i < Math.min(3, Photos.items.length); i++)
                paths.push(Photos.items[i].path)
            win.selectedPaths = paths
            win.anchorPath = paths[0]
            win.selected = paths[0]
            win.meta = Photos.metadata(paths[0])
        }
        if (Photos.qaState === "duplicates")
            win.setSection("duplicates", "")
        if (Photos.qaState === "people")
            win.setSection("people", "")
        if (Photos.qaState === "collections")
            win.setSection("collections", "")
        if (Photos.qaState === "map")
            win.setSection("map", "")
        if (Photos.qaState === "addlocation"
                && Photos.items.length > 0) {
            win.openPhoto(Photos.items[0].path)
            win.panel = "info"
            win.locationPath = Photos.items[0].path
            locationSheet.open() }
        if (Photos.qaState === "person" && Photos.people.length > 0) {
            win.setSection("people", "")
            win.openPerson(Photos.people[0])
            if (Photos.items.length > 0) {
                win.selected = Photos.items[0].path
                win.selectedPaths = [win.selected]
                win.anchorPath = win.selected
                win.meta = Photos.metadata(win.selected)
                win.panel = "info"
            }
        }
        if (Photos.qaState === "livetext" && Photos.items.length > 0
                && Photos.liveTextEnabled) {
            win.openPhoto(Photos.items[0].path)
            win.openLiveText()
        }
    }

    // ---- state -------------------------------------------------------
    property string current: ""          // viewer path, "" = grid
    property string selected: ""         // grid focus (inspector)
    property var selectedPaths: []       // multi-selection (paths)
    property string anchorPath: ""       // shift-range anchor
    readonly property bool multiSelected: win.selectedPaths.length > 1
    readonly property bool selectionAllFavourite:
        Photos.favourites.length >= 0
        && Photos.allFavourites(win.selectedPaths)
    property var meta: ({})
    property string query: ""
    property string sortMode: "date"     // chronological, mac Photos grammar; no sort UI (Dec 26 photo: Name/Date/Size row was invented clutter)
    property real rowTarget: 132         // justified row height (zoom); mac All Photos default is a dense grid, 190 gave 3 huge columns
    property var rows: []                // [{height, tiles:[{item,w}]}]
    property real rowsHeight: 0
    property string panel: ""            // "" | "info" | "edit" | "livetext"
    property bool liveTextCopied: false
    property real zoomScale: 0           // 0 = fit
    property real adjBright: 0
    property real adjContrast: 0
    property real adjSaturation: 0
    property string trashPath: ""
    property var trashPaths: []          // batch trash (multi)
    property string mergeKeeper: ""      // duplicates merge pending
    property var mergeExtras: []         // confirm in trashDialog
    property string section: "library" // library|collections|favourites|recent|map|videos|screenshots|people|deleted|album|imports|duplicates
    property string placeKey: ""     // Map: open place ("" = place list)
    property string placeLabel: ""
    property real mapLat: 20.0        // Map centre
    property real mapLon: 0.0
    property int mapZoomLevel: 3      // slippy-map zoom 2..18
    property var mapPopup: null       // open pin/cluster popup
    property string mapPickPath: ""   // photo awaiting a dropped pin
    property string locationPath: ""  // photo in Add Location sheet
    function fitMapToPlaces() {
        var ps = Photos.places
        if (!ps || ps.length === 0) {
            win.mapLat = 20; win.mapLon = 0; win.mapZoomLevel = 3
            return }
        var lo = 180, hi = -180, la = 90, lb = -90
        for (var i = 0; i < ps.length; i++) {
            lo = Math.min(lo, ps[i].longitude)
            hi = Math.max(hi, ps[i].longitude)
            la = Math.min(la, ps[i].latitude)
            lb = Math.max(lb, ps[i].latitude) }
        win.mapLat = (la + lb) / 2
        win.mapLon = (lo + hi) / 2
        var span = Math.max(hi - lo, lb - la)
        win.mapZoomLevel = span > 60 ? 3 : span > 20 ? 5
            : span > 5 ? 7 : span > 1 ? 9 : span > 0.2 ? 11 : 13
    }
    // Click a photo's location: with the Map option ON, open the
    // map centred on its pin; OFF turns the option on first so
    // the click always lands on the map (user asked for the map).
    function showOnMap(lat, lon) {
        if (!Photos.mapEnabled) Photos.setMapEnabled(true)
        win.mapLat = lat; win.mapLon = lon
        win.mapZoomLevel = Math.max(win.mapZoomLevel, 13)
        win.mapPopup = null
        win.setSection("map", "")
        // setSection resets place state; centre survives it.
        win.mapLat = lat; win.mapLon = lon
    }
    property string personId: ""     // People: open person ("" = list)
    property string personName: ""
    property var pendingTagPaths: [] // photos a New Person sheet tags
    property string personSheetMode: "create" // create | rename
    property string renamePersonId: ""
    property string personSheetError: ""
    property string removePersonId: ""
    property string removePersonName: ""
    property int removePersonTags: 0
    property string mergePersonId: ""   // person merged away
    property string mergePersonName: ""
    property string mergeTargetId: ""   // person who stays
    property string mergeTargetName: ""
    property string browseMode: "all"  // years|months|days|all
    property bool sidebarOpen: true
    property bool slideshow: false
    property real mapWheelAccum: 0
    property string pendingPhoto: ""
    property string pendingEditOp: ""
    property bool pendingCloseViewer: false
    property string albumSheetMode: "create" // create | rename
    property string renameAlbumPath: ""
    property string deleteAlbumPath: ""
    property string deleteAlbumName: ""
    readonly property bool adjDirty: win.adjBright !== 0
        || win.adjContrast !== 0 || win.adjSaturation !== 0
    readonly property bool modalOpen: trashDialog.shown
        || removePersonDialog.shown || mergePersonDialog.shown
        || discardAdjDialog.shown || deleteAlbumDialog.shown
        || locationSheet.shown || newAlbumSheet.shown
        || personSheet.shown || mergePersonSheet.shown
        || sharePop.shown || tileMenu.shown || personMenu.shown
        || albumMenu.shown || win.mapPopup !== null
    function clearMerge() { win.mergeKeeper = ""; win.mergeExtras = [] }
    function askTrash(paths, path) {
        // batch952 F1: a cancelled Duplicates merge must never
        // hijack the next ordinary trash.
        win.clearMerge()
        win.trashPaths = paths; win.trashPath = path
        if (path) win.meta = Photos.metadata(path)
        trashDialog.open()
    }
    function formatSizeKb(kb) {
        var loc = Qt.locale()
        if (kb < 1024) return qsTr("%1 KB").arg(loc.toString(kb, "f", 0))
        if (kb < 1024 * 1024)
            return qsTr("%1 MB").arg(loc.toString(kb / 1024, "f", 1))
        return qsTr("%1 GB").arg(loc.toString(kb / 1048576, "f", 2))
    }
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
            // Stepping in the viewer may leave the multi-selection
            // behind; back on the grid the focus must be inside it.
            if (win.selected && win.selectedPaths.indexOf(win.selected) < 0) {
                win.selectedPaths = [win.selected]
                win.anchorPath = win.selected
            }
            if (win.panel === "edit" || win.panel === "livetext")
                win.panel = ""
        }
        else {
            imgFade.restart()
            // Stepping through the filmstrip with Live Text open
            // recognises each photo (debounced, superseding).
            if (win.panel === "livetext") win.scheduleLiveText()
        }
    }
    // Live Text: open the inspector and recognise the current
    // photo. The backend gates on the shared pref again, so an
    // off pref can never run OCR even if this UI is stale.
    function openLiveText() {
        if (!win.current || !Photos.liveTextEnabled) return
        win.panel = "livetext"
        win.scheduleLiveText()
    }
    function scheduleLiveText() {
        if (win.panel !== "livetext" || !win.current
                || !Photos.liveTextEnabled) return
        // Already running/done for this exact photo: keep it.
        if (Photos.liveTextPath === win.current
                && (Photos.liveTextBusy
                    || Photos.liveTextState === "done")) return
        liveTextTimer.restart()
    }
    Timer { id: liveTextTimer; interval: 300
            onTriggered: if (win.panel === "livetext" && win.current)
                             Photos.recogniseLiveText(win.current) }
    Timer { id: liveTextCopiedTimer; interval: 1600
            onTriggered: win.liveTextCopied = false }
    Timer { id: stripTimer; interval: 30
            onTriggered: win.scrollStrip() }
    NumberAnimation { id: stripScroll; target: stripFlick
                      property: "contentX"; duration: Theme.springMs
                      easing.type: Easing.OutCubic }
    Timer { interval: 3000; repeat: true
            running: win.slideshow && !win.modalOpen
                     && win.current.length > 0
            onTriggered: win.slideshowStep() }
    readonly property bool gridSection: !win.honestSection
        && win.section !== "collections"
        && win.section !== "duplicates"
        && !(win.section === "map" && win.placeKey.length === 0)
        && !(win.section === "people" && win.personId.length === 0)
    readonly property bool honestSection: win.section === "videos"
        || win.section === "deleted" || win.section === "projects"
    function setSection(sec, album) {
        // Entering any section (Map/People included) starts at its
        // list; opening a place/person does not go through here.
        win.placeKey = ""; win.placeLabel = ""
        win.personId = ""; win.personName = ""
        win.query = ""; searchPill.text = ""
        win.section = sec; win.current = ""
        win.selectedPaths = []; win.anchorPath = ""; win.selected = ""
        if (album !== undefined) Photos.setAlbum(album)
        // Entering Duplicates scans (backend no-ops when a fresh
        // result is already showing or a scan is running).
        if (sec === "duplicates") Photos.scanDuplicates()
        if (sec === "map" && win.mapPickPath.length === 0)
            win.fitMapToPlaces()
        win.rebuildRows()
    }

    // People & Pets: manual tags only (backend src/people.*).
    // Opening a person reuses the normal grid via the backend's
    // "person:<id>" album, exactly like a Map place.
    function openPerson(card) {
        win.personId = card.id
        win.personName = card.name
        win.clearSelection()
        Photos.setAlbum("person:" + card.id)
        win.rebuildRows()
    }
    function backToPeople() {
        win.personId = ""; win.personName = ""
        win.clearSelection()
        Photos.setAlbum("")
        win.rebuildRows()
    }
    function filteredPeople() {
        var q = win.query.trim().toLowerCase()
        var out = []
        for (var i = 0; i < Photos.people.length; i++)
            if (q.length === 0
                    || Photos.people[i].name.toLowerCase()
                           .indexOf(q) >= 0)
                out.push(Photos.people[i])
        return out
    }
    function photoCountLabel(n) {
        return n === 1 ? qsTr("1 photo") : qsTr("%1 photos").arg(n)
    }
    function peopleSubtitle() {
        var people = Photos.people.length
        var tagged = Photos.peoplePhotoCount
        return (people === 1 ? qsTr("1 person")
                             : qsTr("%1 people").arg(people))
            + qsTr(" · ")
            + (tagged === 1 ? qsTr("1 tagged photo")
                            : qsTr("%1 tagged photos").arg(tagged))
    }
    function personNameTaken(name, excludeId) {
        var want = name.trim().toLowerCase()
        for (var i = 0; i < Photos.people.length; i++)
            if (Photos.people[i].id !== excludeId
                    && Photos.people[i].name.toLowerCase() === want)
                return true
        return false
    }
    function openNewPerson(paths) {
        win.personSheetMode = "create"
        win.renamePersonId = ""
        win.pendingTagPaths = paths
        win.personSheetError = ""
        personNameField.text = ""
        personSheet.open()
        personFieldFocus.restart()
    }
    function openRenamePerson(card) {
        win.personSheetMode = "rename"
        win.renamePersonId = card.id
        win.pendingTagPaths = []
        win.personSheetError = ""
        personNameField.text = card.name
        personSheet.open()
        personFieldFocus.restart()
    }
    function openMergePerson(card) {
        win.mergePersonId = card.id
        win.mergePersonName = card.name
        win.mergeTargetId = ""; win.mergeTargetName = ""
        mergePersonSheet.open()
    }
    function currentPersonCard() {
        for (var i = 0; i < Photos.people.length; i++)
            if (Photos.people[i].id === win.personId)
                return Photos.people[i]
        return null
    }
    function askRemovePerson(card) {
        win.removePersonId = card.id
        win.removePersonName = card.name
        win.removePersonTags = card.count + card.missingCount
        removePersonDialog.open()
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
            if (q.length > 0) {
                // Name, tagged people, album/folder, format and
                // capture/modified date (yyyy-MM-dd) all match:
                // "Pune", "2024" and a camera-folder name find
                // photos whatever the filenames are.
                var when = new Date((items[i].capturedEpoch
                                     || items[i].modifiedEpoch) * 1000)
                var hay = items[i].name + " " + (items[i].folder || "")
                    + " " + (items[i].format || "") + " "
                    + (items[i].modified || "") + " "
                    + when.getFullYear() + "-"
                    + ("0" + (when.getMonth() + 1)).slice(-2) + "-"
                    + ("0" + when.getDate()).slice(-2)
                var hit = hay.toLowerCase().indexOf(q) >= 0
                var tagged = items[i].people || []
                for (var t = 0; t < tagged.length; t++)
                    if (tagged[t].toLowerCase().indexOf(q) >= 0)
                        hit = true
                if (!hit) continue
            }
            if (win.section === "screenshots"
                    && items[i].name.toLowerCase().indexOf("screenshot") < 0
                    && items[i].name.toLowerCase().indexOf("screen shot") < 0
                    && items[i].folder.toLowerCase().indexOf("screenshot") < 0)
                continue
            out.push(items[i])
        }
        if (win.browseMode !== "all" || win.sortMode === "date")
            out.sort(function(a, b) { return (b.capturedEpoch || b.modifiedEpoch) - (a.capturedEpoch || a.modifiedEpoch) })
        else if (win.sortMode === "size")
            out.sort(function(a, b) { return b.sizeKb - a.sizeKb })
        else
            out.sort(function(a, b) {
                return a.name.localeCompare(b.name, undefined,
                    { numeric: true, sensitivity: "base" }) })
        return out
    }
    function visiblePaths() {
        var items = win.visibleItems(), out = []
        for (var i = 0; i < items.length; i++) out.push(items[i].path)
        return out
    }
    function isSelectedPath(path) {
        return win.selectedPaths.indexOf(path) >= 0
    }
    // One place selection state changes: set + focus + inspector
    // metadata stay in step; an empty set clears the focus.
    function applySelection(paths, focus) {
        win.selectedPaths = paths
        if (paths.length === 0) { win.selected = ""; return }
        win.selected = paths.indexOf(focus) >= 0 ? focus
                                                 : paths[paths.length - 1]
        win.meta = Photos.metadata(win.selected)
    }
    function clearSelection() {
        win.selectedPaths = []; win.anchorPath = ""; win.selected = ""
    }
    function selectAllVisible() {
        var paths = win.visiblePaths()
        if (paths.length === 0) return
        win.anchorPath = paths[0]
        win.applySelection(paths, win.selected || paths[0])
    }
    // Tile click, macOS grammar. Right-click inside a
    // multi-selection keeps it (the menu acts on all of it);
    // right-click outside starts a fresh single selection.
    function clickTile(path, mouse) {
        var cmd = (mouse.modifiers & Qt.ControlModifier)
                  || (mouse.modifiers & Qt.MetaModifier)
        var shift = mouse.modifiers & Qt.ShiftModifier
        if (mouse.button === Qt.RightButton) {
            if (!win.isSelectedPath(path)) {
                win.anchorPath = path
                win.applySelection([path], path)
            } else {
                win.selected = path
                win.meta = Photos.metadata(path)
            }
            return
        }
        if (shift && win.anchorPath) {
            var ranged = Photos.selectionRange(win.visiblePaths(),
                                               win.anchorPath, path)
            win.applySelection(cmd ? Photos.selectionUnion(
                                         win.selectedPaths, ranged)
                                   : ranged, path)
        } else if (cmd) {
            win.anchorPath = path
            win.applySelection(Photos.selectionToggle(
                                   win.selectedPaths, path), path)
        } else {
            win.anchorPath = path
            win.applySelection([path], path)
        }
    }
    // Library-relative path for display ("Pictures/Trip/a.jpg"
    // instead of the full home path); anything outside Pictures
    // (a favourite elsewhere) shows as-is.
    function displayPath(path) {
        var root = Photos.picturesDir + "/"
        return path.indexOf(root) === 0
               ? qsTr("Pictures/") + path.substring(root.length)
               : path
    }
    function trashSelection() {
        if (win.selectedPaths.length === 0) return
        win.askTrash(win.selectedPaths.slice(), win.selected)
    }
    // Justified packing: fill each row until the natural height would
    // drop to the target, then scale the whole row to fit exactly.
    // Years/Months insert a real group header row and flush the
    // partial row at every group boundary (date order, newest first).
    // Inspector Camera rows from the backend EXIF map: one row per
    // tag the file really carries, macOS order (camera, lens, the
    // exposure triangle, focal length, flash, location, software).
    function exifRows() {
        var e = win.meta.exif || {}
        var rows = []
        function add(label, value) {
            if (value) rows.push({ label: label, value: String(value) })
        }
        add(qsTr("Camera"), e.camera)
        add(qsTr("Lens"), e.lens)
        add(qsTr("Shutter"), e.exposure)
        add(qsTr("Aperture"), e.aperture)
        add(qsTr("ISO"), e.iso)
        add(qsTr("Focal Length"), e.focalLength35
            ? (e.focalLength ? qsTr("%1 (%2 equiv.)").arg(e.focalLength).arg(e.focalLength35)
                             : qsTr("%1 equiv.").arg(e.focalLength35))
            : e.focalLength)
        add(qsTr("Flash"), e.flash)
        add(qsTr("Orientation"), e.orientation)
        add(qsTr("Location"), e.location
            ? (e.altitude ? qsTr("%1 · %2").arg(e.location).arg(e.altitude)
                          : e.location)
            : "")
        add(qsTr("Description"), e.description)
        add(qsTr("Software"), e.software)
        return rows
    }
    function groupLabel(epoch) {
        var d = new Date(epoch * 1000)
        var loc = Qt.locale()
        if (win.browseMode === "years")
            return d.toLocaleDateString(loc, "yyyy")
        if (win.browseMode === "days") {
            var today = new Date(); today.setHours(0, 0, 0, 0)
            var day = new Date(d); day.setHours(0, 0, 0, 0)
            var diff = Math.round((today - day) / 86400000)
            if (diff === 0) return qsTr("Today")
            if (diff === 1) return qsTr("Yesterday")
            return d.toLocaleDateString(loc, loc.dateFormat(Locale.LongFormat))
        }
        return d.toLocaleDateString(loc, "MMMM yyyy")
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
                var gl = win.groupLabel(items[c].capturedEpoch || items[c].modifiedEpoch)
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
                var g = win.groupLabel(items[i].capturedEpoch || items[i].modifiedEpoch)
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
        // Selection only ever holds visible photos: narrowing the
        // search, switching album (cleared in setSection) or a
        // batch trash drops what left the view; survivors of a
        // partial trash stay selected so the failure is visible.
        if (win.selectedPaths.length > 0) {
            var vis = []
            for (var v = 0; v < items.length; v++) vis.push(items[v].path)
            var kept = Photos.selectionPrune(win.selectedPaths, vis)
            if (kept.length !== win.selectedPaths.length)
                win.applySelection(kept, win.selected)
            if (win.anchorPath && vis.indexOf(win.anchorPath) < 0)
                win.anchorPath = kept.length > 0 ? kept[0] : ""
        }
    }
    function openPhoto(path) {
        // batch952 F2: unapplied adjustments are never silently
        // dropped by stepping/opening another photo.
        if (win.adjDirty && win.current && path !== win.current) {
            win.pendingPhoto = path; win.pendingEditOp = ""
            win.pendingCloseViewer = false
            discardAdjDialog.open(); return
        }
        win.openPhotoNow(path)
    }
    function closeViewer() {
        if (win.adjDirty && win.current) {
            win.pendingPhoto = ""; win.pendingEditOp = ""
            win.pendingCloseViewer = true
            discardAdjDialog.open(); return
        }
        win.slideshow = false; win.current = ""
    }
    function openPhotoNow(path) {
        win.current = path
        // Opening one of a multi-selection keeps the set for the
        // return to the grid; opening outside it starts fresh.
        if (!win.isSelectedPath(path)) {
            win.selectedPaths = [path]
            win.anchorPath = path
        }
        win.selected = path
        win.meta = Photos.metadata(path)
        // Settings > Accessibility > Audio descriptions: speak the
        // photo's description on open (backend gates on the row).
        Photos.speakDescription(path)
        win.zoomScale = 0
        win.adjBright = 0; win.adjContrast = 0; win.adjSaturation = 0
        stripTimer.restart()
    }
    function scrollStrip() {
        var items = win.visibleItems()
        for (var i = 0; i < items.length; i++)
            if (items[i].path === win.current) {
                var maxX = Math.max(0, stripFlick.contentWidth - stripFlick.width)
                stripScroll.to = Math.max(0, Math.min(maxX,
                    20 + i * 78 - stripFlick.width / 2 + 36))
                stripScroll.restart()
                return
            }
    }
    function moveSelection(dir, extend) {
        var items = win.visibleItems()
        if (items.length === 0) return
        var at = -1
        for (var i = 0; i < items.length; i++)
            if (items[i].path === win.selected) at = i
        var next = at < 0 ? 0
                   : Math.max(0, Math.min(items.length - 1, at + dir))
        var path = items[next].path
        if (extend && win.anchorPath) {
            // Shift+arrow grows/shrinks the anchor range.
            win.applySelection(Photos.selectionRange(
                                   win.visiblePaths(),
                                   win.anchorPath, path), path)
        } else {
            win.anchorPath = path
            win.applySelection([path], path)
        }
        // Arrow-stepping the selection used to leave the newly
        // selected tile below the grid fold (selection ring and
        // name invisible until a manual scroll).
        if (gridFlick.visible) {
            for (var r = 0; r < win.rows.length; r++) {
                var tiles = win.rows[r].tiles, hit = false
                for (var t = 0; t < tiles.length; t++)
                    if (tiles[t].item.path === path) hit = true
                if (!hit) continue
                var top = 6 + win.rows[r].y
                var bottom = top + win.rows[r].height
                if (top < gridFlick.contentY)
                    gridFlick.contentY = Math.max(0, top - 8)
                else if (bottom
                         > gridFlick.contentY + gridFlick.height)
                    gridFlick.contentY = Math.min(
                        Math.max(0, gridFlick.contentHeight
                                 - gridFlick.height),
                        bottom - gridFlick.height + 8)
                break
            }
        }
    }
    function moveSelectionRow(dir, extend) {
        // Row-aware Up/Down over the justified rows geometry.
        var rows = win.rows, atRow = -1, atCol = 0
        for (var r = 0; r < rows.length; r++)
            for (var t = 0; t < rows[r].tiles.length; t++)
                if (rows[r].tiles[t].item.path === win.selected) {
                    atRow = r; atCol = t }
        if (atRow < 0) { win.moveSelection(dir > 0 ? 1 : -1, extend); return }
        var target = atRow + dir
        while (target >= 0 && target < rows.length
               && rows[target].tiles.length === 0)
            target += dir > 0 ? 1 : -1
        if (target < 0 || target >= rows.length) return
        var col = Math.min(atCol, rows[target].tiles.length - 1)
        var path = rows[target].tiles[col].item.path
        if (extend && win.anchorPath)
            win.applySelection(Photos.selectionRange(
                win.visiblePaths(), win.anchorPath, path), path)
        else { win.anchorPath = path; win.applySelection([path], path) }
        var top = 6 + rows[target].y
        var bottom = top + rows[target].height
        if (gridFlick.visible && top < gridFlick.contentY)
            gridFlick.contentY = Math.max(0, top - 8)
        else if (gridFlick.visible
                 && bottom > gridFlick.contentY + gridFlick.height)
            gridFlick.contentY = Math.min(
                Math.max(0, gridFlick.contentHeight - gridFlick.height),
                bottom - gridFlick.height + 8)
    }
    function step(dir) {
        var items = win.visibleItems()
        var at = -1
        for (var i = 0; i < items.length; i++)
            if (items[i].path === win.current) at = i
        if (at < 0 || items.length === 0) return
        var keepZoom = win.zoomScale
        win.openPhoto(items[(at + dir + items.length) % items.length].path)
        if (win.slideshow) win.zoomScale = keepZoom
    }
    function slideshowStep() {
        // Stops at the last photo instead of looping forever.
        var items = win.visibleItems(), at = -1
        for (var i = 0; i < items.length; i++)
            if (items[i].path === win.current) at = i
        if (at < 0 || at >= items.length - 1) {
            win.slideshow = false; return }
        var keepZoom = win.zoomScale
        win.openPhoto(items[at + 1].path)
        win.zoomScale = keepZoom
    }
    function edit(op) {
        if (win.adjDirty) {
            win.pendingEditOp = op; win.pendingPhoto = ""
            win.pendingCloseViewer = false
            discardAdjDialog.open(); return
        }
        var dest = Photos.editCopy(win.current, op)
        if (dest) win.openPhotoNow(dest)
    }
    Connections {
        target: Photos
        function onChanged() {
            // Keep an open person in step: a rename updates the
            // header, a removal returns to the People list.
            if (win.section === "people" && win.personId.length > 0) {
                var found = null
                for (var i = 0; i < Photos.people.length; i++)
                    if (Photos.people[i].id === win.personId)
                        found = Photos.people[i]
                if (found) win.personName = found.name
                else if (!win.current) {
                    win.personId = ""; win.personName = ""
                    Photos.setAlbum("")
                }
            }
            win.rebuildRows()
            if (win.current) win.meta = Photos.metadata(win.current)
            else if (win.selected)
                win.meta = Photos.metadata(win.selected)
        }
        function onDuplicatesChanged() {
            // Library changed under a finished scan while the
            // Duplicates view is open: rescan rather than offer
            // merges from stale groups.
            if (win.section === "duplicates"
                    && Photos.duplicatesState === "stale")
                Photos.scanDuplicates()
        }
        function onLiveTextChanged() {
            // Pref turned off in Settings while Photos is open:
            // the entry is already hidden by its visible binding;
            // close the inspector too (backend dropped the text).
            if (!Photos.liveTextEnabled && win.panel === "livetext")
                win.panel = ""
        }
    }
    Timer { id: rowsTimer; interval: 60; onTriggered: win.rebuildRows() }
    onQueryChanged: rebuildRows()
    onSectionChanged: rebuildRows()
    onBrowseModeChanged: rebuildRows()
    onSortModeChanged: rebuildRows()
    onRowTargetChanged: rebuildRows()

    // ---- icons: MacTahoe symbolic via GlassIcon (kind/stroke/filled API kept) --
    component Icon: GlassIcon {
        property string kind: ""
        property color stroke: Theme.text
        property bool filled: false
        // Local kind aliases onto Vision names (MacTahoe symbolic via GlassIcon);
        // "mic" here always drew a person (Artists), "note" a music note.
        name: kind === "mic" ? "people"
            : kind === "person" ? "user"
            : kind === "volume" ? "sound"
            : kind === "note" ? "music"
            : kind === "sliders" ? "control-centre" : kind
        color: stroke
        weight: filled ? "fill" : "bold"
        width: 18; height: 18
    }

    component IconBtn: Rectangle {
        id: btn
        property string kind: ""
        property string label: ""
        property bool active: false
        // Toggle buttons only: checked without checkable is
        // dropped by AT, so plain actions must not claim it.
        property bool checkable: false
        property bool danger: false
        property bool btnEnabled: true
        signal clicked()
        signal contextRequested(real x, real y)
        objectName: "localFocus"
        width: 34; height: 28; radius: 14
        border.color: btn.activeFocus ? Theme.focusRing : "transparent"
        border.width: btn.activeFocus ? 1 : 0
        activeFocusOnTab: btn.btnEnabled
        Keys.onSpacePressed: if (btn.btnEnabled) btn.clicked()
        Keys.onReturnPressed: if (btn.btnEnabled) btn.clicked()
        Keys.onEnterPressed: if (btn.btnEnabled) btn.clicked()
        scale: btnArea.pressed && btn.btnEnabled && !Theme.reduceMotion ? 0.92 : 1
        Behavior on scale { NumberAnimation { duration: Theme.reduceMotion ? 0 : 80
                                              easing.type: Easing.OutCubic } }
        color: !btn.btnEnabled
               ? (btn.active ? Theme.disabledCapsule : "transparent")
             : btn.active && btn.kind !== "heart" ? Theme.selection
             : btnArea.pressed ? Theme.selection
             : (btnArea.containsMouse ? Theme.hover : "transparent")
        Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
        Icon { anchors.centerIn: parent; kind: btn.kind
               stroke: !btn.btnEnabled ? Theme.disabledText
                     : btn.active && btn.kind === "heart"
                       ? (Theme.dark ? "#ff5a6e" : "#d7002e")
                     : btn.active ? Theme.accent
                     : (btn.danger ? Theme.dangerText : Theme.text)
               filled: btn.active && btn.kind === "heart" }
        // Tooltip matches GlassIconButton: 450ms settle (was
        // instant, strobing while sweeping the toolbar), pill
        // geometry, and never for a disabled button.
        readonly property bool _tipWanted: btn.btnEnabled
            && btn.label.length > 0
            && (btnArea.containsMouse || btn.activeFocus)
        property bool _tipShown: false
        on_TipWantedChanged: {
            if (btn._tipWanted) btnTipTimer.restart()
            else { btnTipTimer.stop(); btn._tipShown = false } }
        Timer { id: btnTipTimer; interval: 150
                onTriggered: if (btn._tipWanted) btn._tipShown = true }
        Rectangle {
            visible: opacity > 0.01
            opacity: btn._tipShown ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
            anchors.top: parent.bottom; anchors.topMargin: 6
            anchors.horizontalCenter: parent.horizontalCenter
            width: Math.min(tipText.implicitWidth + 20, 280)
            height: 24; radius: 12; z: 50
            color: Theme.panelColor; border.color: Theme.hairline; border.width: 1
            Text { textFormat: Text.PlainText; id: tipText; anchors.centerIn: parent
                   text: parent.opacity > 0.01 ? btn.label : ""
                   width: Math.min(implicitWidth, 260); elide: Text.ElideRight
                   color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.callout }
        }
        MouseArea { id: btnArea; anchors.fill: parent; hoverEnabled: true
                    enabled: btn.btnEnabled
                    onClicked: btn.clicked() }
        Accessible.role: Accessible.Button; Accessible.name: btn.label
        Accessible.checkable: btn.checkable
        Accessible.checked: btn.active
        Accessible.onPressAction: if (btn.btnEnabled) btn.clicked()
    }
    component SideRow: Rectangle {
        id: sideRow
        property string label: ""
        property string iconKind: ""
        property string cover: ""
        property int count: -1
        property bool active: false
        property string trailing: ""
        signal clicked()
        // Album rows open their context menu on right-click;
        // without this declaration the whole window failed to
        // load ("Cannot assign to non-existent property
        // onContextRequested", offscreen smoke Dec 30).
        signal contextRequested(real x, real y)
        objectName: "localFocus"
        width: parent ? parent.width : 196; height: Theme.sidebarRow; radius: Theme.sidebarRowRadius
        border.color: sideRow.activeFocus ? Theme.focusRing : "transparent"
        border.width: sideRow.activeFocus ? 1 : 0
        activeFocusOnTab: true
        Keys.onSpacePressed: sideRow.clicked()
        Keys.onReturnPressed: sideRow.clicked()
        Keys.onEnterPressed: sideRow.clicked()
        color: sideArea.pressed ? Theme.sidebarSelectionHover
             : sideRow.active ? Theme.sidebarSelection
             : (sideArea.containsMouse ? Theme.hover : "transparent")
        Behavior on color { ColorAnimation { duration: Theme.sidebarFadeMs } }
        Rectangle {
            id: coverBox
            anchors.left: parent.left; anchors.leftMargin: Theme.sidebarPad
            anchors.verticalCenter: parent.verticalCenter
            width: Theme.sidebarChip; height: Theme.sidebarChip; radius: Theme.sidebarChipRadius; clip: true
            color: sideRow.cover ? Theme.capsule : "transparent"
            Image { anchors.fill: parent; fillMode: Image.PreserveAspectCrop
                    asynchronous: true
                    sourceSize.width: 64
                    source: Theme.fileUrl(sideRow.cover) }
            Icon { anchors.centerIn: parent; kind: sideRow.iconKind
                   visible: !sideRow.cover
                   stroke: sideRow.active ? Theme.accentText : Theme.text }
        }
        Text { textFormat: Text.PlainText; anchors.left: coverBox.right; anchors.leftMargin: 8
               anchors.right: countText.left; anchors.rightMargin: 6
               anchors.verticalCenter: parent.verticalCenter
               text: sideRow.label; elide: Text.ElideRight
               color: sideRow.active ? Theme.accentText : Theme.text
               font.family: Theme.font; font.pixelSize: Theme.fontSize
               font.weight: sideRow.active ? Font.DemiBold : Font.Medium }
        Text { textFormat: Text.PlainText; id: countText
               // Count sits left of the trailing glyph when both show
               // (they used to overlap at the same right margin), and
               // collapses to zero width when hidden so the label can
               // use the full row instead of stopping at "-1" width.
               anchors.right: trailingIcon.visible ? trailingIcon.left
                                                   : parent.right
               anchors.rightMargin: trailingIcon.visible ? 6 : 10
               anchors.verticalCenter: parent.verticalCenter
               visible: sideRow.count >= 0
               width: visible ? implicitWidth : 0
               text: sideRow.count; color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.subhead }
        Icon { id: trailingIcon
               visible: sideRow.trailing.length > 0; kind: sideRow.trailing
               anchors.right: parent.right; anchors.rightMargin: 10
               anchors.verticalCenter: parent.verticalCenter
               width: 18; height: 18; scale: 0.72; stroke: Theme.muted }
        MouseArea { id: sideArea; anchors.fill: parent; hoverEnabled: true
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: mouse => {
                        if (mouse.button === Qt.RightButton) {
                            var p = sideRow.mapToItem(win, mouse.x, mouse.y)
                            sideRow.contextRequested(p.x, p.y)
                        } else sideRow.clicked() } }
        Accessible.role: Accessible.ListItem; Accessible.name: sideRow.label
        Accessible.onPressAction: sideRow.clicked()
    }
    // Info row (batch497, testing494 F1-F6): mac Photos Info
    // grammar — muted label, value beside it, hairline between
    // rows but not under the last (Store InfoRow precedent).
    // File-controlled values (EXIF Description/Software, long
    // paths) cap at 4 lines with elide; hover shows the full
    // capped value (or a truncated label), click copies the
    // value. Wheel/right/middle fall through to the panel
    // Flickable. Narrow rows stack value under label; RTL
    // mirrors leading/trailing. Empty rows collapse.
    component InfoRow: Item {
        id: infoRow
        property string label: ""
        property string value: ""
        property bool last: false
        signal copied(string value)
        readonly property bool _empty: label.length === 0
                                      && value.length === 0
        readonly property bool _narrow: width < 180
        readonly property bool _rtl: LayoutMirroring.enabled
        width: parent ? parent.width : 240
        implicitHeight: _empty ? 0
                        : _narrow ? labelText.implicitHeight
                                    + valueText.implicitHeight + 14
                        : Math.max(30, valueText.implicitHeight + 14)
        Accessible.role: Accessible.StaticText
        Accessible.name: label.length > 0 && value.length > 0
                         ? label + ", " + value : label + value
        function focusSearch() { pillInput.forceActiveFocus(); pillInput.selectAll() }
        Text { id: labelText
               textFormat: Text.PlainText
               x: infoRow._rtl ? Math.max(0, infoRow.width - 12 - width) : 12
               y: infoRow._narrow ? 7
                  : Math.max(0, (infoRow.height - implicitHeight) / 2)
               width: Math.max(0, Math.min(86, infoRow.width - 24))
               visible: !infoRow._empty; elide: Text.ElideRight
               text: infoRow.label
               color: infoRow.enabled ? Theme.muted : Theme.disabledText
               font.family: Theme.font; font.pixelSize: Theme.callout
               Accessible.ignored: true }
        Text { id: valueText
               textFormat: Text.PlainText
               x: infoRow._narrow ? 12
                  : infoRow._rtl ? 12 : 104
               y: infoRow._narrow ? 7 + labelText.implicitHeight
                  : Math.max(0, (infoRow.height - implicitHeight) / 2)
               width: Math.max(0, infoRow._narrow ? infoRow.width - 24
                                                  : infoRow.width - 116)
               visible: !infoRow._empty
               text: infoRow.value
               wrapMode: infoRow.value.indexOf(" ") >= 0
                         ? Text.Wrap : Text.WrapAnywhere
               maximumLineCount: 4; elide: Text.ElideRight
               color: infoRow.enabled ? Theme.text : Theme.disabledGlyph
               font.family: Theme.font; font.pixelSize: Theme.callout
               Accessible.ignored: true }
        Rectangle { id: separator
                    visible: !infoRow.last && !infoRow._empty
                    x: 12; y: Math.max(0, infoRow.height - 1)
                    width: Math.max(0, infoRow.width - 24)
                    height: 1; color: Theme.separator
                    Accessible.ignored: true }
        GlassTooltip {
            text: labelText.truncated ? infoRow.label
                  : valueText.truncated ? infoRow.value : ""
            shown: rowArea.containsMouse && text.length > 0 }
        MouseArea { id: rowArea; anchors.fill: parent
                    hoverEnabled: true
                    enabled: infoRow.enabled && !infoRow._empty
                    acceptedButtons: Qt.LeftButton
                    Accessible.ignored: true
                    onClicked: {
                        infoRow.copied(infoRow.value)
                        try { Photos.copyText(infoRow.value) }
                        catch (e) { /* harness: no backend */ }
                    } }
    }

    component SearchPill: Rectangle {
        id: pill
        property alias text: pillInput.text
        readonly property bool focused: pillInput.activeFocus
        // Ancestor visible/enabled walk (batch329 F4): the caller
        // hides this pill with visible:!win.current, so opening a
        // photo while searching must release focus and stop
        // typing into the invisible field; ancestor disable must
        // fade the ink. Item.visible/enabled are own-property
        // only, so watch every ancestor for changes.
        property bool _live: true
        property bool _ready: false
        readonly property bool _compact: pill.width < 90
        readonly property bool _tiny: pill.width < 60
        function _refreshLive() {
            var it = pill, live = true
            while (it) {
                if (!it.visible || !it.enabled) { live = false; break }
                it = it.parent
            }
            pill._live = live
            if (!live && pill._ready) {
                // try: during teardown ids null out before the
                // parent chain settles; nothing to release then.
                try {
                    if (pillInput.activeFocus) pillInput.focus = false
                    if (clearBtn.activeFocus) clearBtn.focus = false
                } catch (e) {}
            }
        }
        property var _liveWatched: []
        function _rewireLive() {
            for (var n = 0; n < pill._liveWatched.length; n++) {
                pill._liveWatched[n].visibleChanged
                    .disconnect(pill._refreshLive)
                pill._liveWatched[n].enabledChanged
                    .disconnect(pill._refreshLive)
            }
            pill._liveWatched = []
            var it = pill
            while (it) {
                it.visibleChanged.connect(pill._refreshLive)
                it.enabledChanged.connect(pill._refreshLive)
                pill._liveWatched.push(it)
                it = it.parent
            }
            pill._refreshLive()
        }
        Component.onCompleted: { pill._ready = true; pill._rewireLive() }
        onParentChanged: pill._rewireLive()
        Component.onDestruction: {
            for (var n = 0; n < pill._liveWatched.length; n++) {
                pill._liveWatched[n].visibleChanged
                    .disconnect(pill._refreshLive)
                pill._liveWatched[n].enabledChanged
                    .disconnect(pill._refreshLive)
            }
        }
        // Edit-menu compat: GlassWindow's Edit fallback calls
        // these on the focused item; forward to the inner input.
        function copy() { pillInput.copy() }
        function cut() { pillInput.cut() }
        function paste() { pillInput.paste() }
        function selectAll() { pillInput.selectAll() }
        function undo() { pillInput.undo() }
        function redo() { pillInput.redo() }
        implicitWidth: 200; implicitHeight: 32; radius: 16
        color: !pill._live ? Theme.disabledCapsule
             : pillHover.hovered ? Theme.capsuleHover : Theme.capsule
        Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
        border.color: pillInput.activeFocus && Theme.keyboardNavigation
                      ? Theme.focusRing : Theme.hairline
        border.width: 1
        Behavior on border.color { ColorAnimation { duration: Theme.fadeMs } }
        HoverHandler { id: pillHover; enabled: pill._live }
        function forceFocus() { pillInput.forceActiveFocus() }
        GlassIcon { visible: !pill._compact
            anchors.left: parent.left; anchors.leftMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            name: "search"; width: 14; height: 14
            color: !pill._live ? Theme.disabledText
                 : Theme.dark ? Qt.rgba(1, 1, 1, 0.78)
                              : Qt.rgba(0, 0, 0, 0.62) }
        TextInput { id: pillInput; anchors.fill: parent
            anchors.leftMargin: pill._tiny ? 4 : pill._compact ? 10 : 30
            anchors.rightMargin: pill._tiny ? 4
                : pillInput.text.length > 0 ? 30 : 12
            verticalAlignment: TextInput.AlignVCenter; clip: true
            enabled: pill._live
            activeFocusOnTab: pill._live
            color: pill._live ? Theme.text : Theme.disabledText
            font.family: Theme.font
            font.pixelSize: Theme.fontSize
            selectionColor: Theme.selection
            selectedTextColor: Theme.text
            Accessible.role: Accessible.EditableText
            Accessible.name: qsTr("Search")
            Accessible.focusable: pill._live
            onActiveFocusChanged: if (pillInput.activeFocus)
                                      Theme.noteFocusArrival()
            // Single-line field: strip newlines however the text
            // arrived (paste / programmatic set).
            onTextChanged: if (pillInput.text.indexOf("\n") >= 0
                               || pillInput.text.indexOf("\r") >= 0)
                pillInput.text = pillInput.text.replace(/[\r\n]+/g, " ")
            Keys.onEscapePressed: function(event) {
                if (pillInput.text.length > 0)
                    pillInput.text = ""
                else
                    pillInput.focus = false
                event.accepted = true
            }
            }
        // Placeholder shares the input's exact box + vertical
        // alignment (centring its implicit height sat it a
        // pixel off the typed-text baseline) and a step
        // stronger than Theme.muted on the capsule.
        Text { textFormat: Text.PlainText; visible: pillInput.text.length === 0
            anchors.fill: parent
            anchors.leftMargin: pill._tiny ? 4 : pill._compact ? 10 : 30
            anchors.rightMargin: pill._tiny ? 4 : 12
            elide: Text.ElideRight
            verticalAlignment: Text.AlignVCenter
            text: qsTr("Search")
            color: !pill._live ? Theme.disabledText
                 : Theme.dark ? Qt.rgba(1, 1, 1, 0.78)
                              : Qt.rgba(0, 0, 0, 0.62)
            font.family: Theme.font; font.pixelSize: Theme.fontSize }
        // Whole-pill mouse grammar: the icon zone focuses the
        // field like the text area, right-click anywhere opens
        // the real edit menu (focus kept, restored on dismiss).
        MouseArea { anchors.left: parent.left; anchors.top: parent.top
            anchors.bottom: parent.bottom
            width: pill._tiny ? 4 : pill._compact ? 10 : 30
            enabled: pill._live
            cursorShape: Qt.IBeamCursor
            onClicked: { Theme.noteMouseFocus()
                         pillInput.forceActiveFocus()
                         pillInput.cursorPosition = 0 } }
        MouseArea { anchors.fill: parent; z: 1
            acceptedButtons: Qt.RightButton
            enabled: pill._live
            onPressed: function(mouse) {
                Theme.noteMouseFocus()
                pillInput.forceActiveFocus()
                pill._openEditMenu(mouse.x, mouse.y)
            } }
        property var _editMenu: null
        function _openEditMenu(x, y) {
            if (!pill._editMenu) {
                var host = pill.Window.window
                           ? pill.Window.window.contentItem : pill
                pill._editMenu = editMenuComp.createObject(host)
            }
            var hasSel = pillInput.selectedText.length > 0
            pill._editMenu.model = [
                { label: qsTr("Cut"), id: "cut", enabled: hasSel,
                  shortcut: "Ctrl+X" },
                { label: qsTr("Copy"), id: "copy", enabled: hasSel,
                  shortcut: "Ctrl+C" },
                { label: qsTr("Paste"), id: "paste",
                  enabled: pillInput.canPaste, shortcut: "Ctrl+V" },
                { separator: true },
                { label: qsTr("Select All"), id: "selectall",
                  enabled: pillInput.text.length > 0,
                  shortcut: "Ctrl+A" } ]
            var p = pill.mapToItem(pill._editMenu.parent, x, y)
            pill._editMenu.openAt(p.x, p.y)
        }
        Component { id: editMenuComp
            GlassContextMenu {
                onTriggered: function(index, id) {
                    if (id === "cut") pillInput.cut()
                    else if (id === "copy") pillInput.copy()
                    else if (id === "paste") pillInput.paste()
                    else if (id === "selectall") pillInput.selectAll()
                    pillInput.forceActiveFocus()
                }
                onDismissed: if (pill._live)
                                 pillInput.forceActiveFocus()
            } }
        Rectangle { id: clearBtn
            visible: pillInput.text.length > 0 && !pill._tiny
            anchors.right: parent.right; anchors.rightMargin: 7
            anchors.verticalCenter: parent.verticalCenter
            width: 18; height: 18; radius: 9; z: 2
            color: clearArea.pressed ? Theme.selection
                 : clearArea.containsMouse ? Theme.capsuleHover
                                           : Theme.off
            Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
            border.width: clearBtn.activeFocus
                          && Theme.keyboardNavigation ? 1 : 0
            border.color: Theme.focusRing
            // Constant tab flag while text exists: flipping it
            // off under focus warned and stranded the repeat
            // stream; visibility already gates Tab reach.
            activeFocusOnTab: pill._live
            onActiveFocusChanged: if (clearBtn.activeFocus)
                                      Theme.noteFocusArrival()
            // Fire on release (mac button grammar): a held Space
            // must not clear on press, refocus the input, then
            // type its auto-repeat into the cleared query.
            property bool _keyHeld: false
            Keys.onPressed: function(event) {
                if (event.key === Qt.Key_Space
                        || event.key === Qt.Key_Return
                        || event.key === Qt.Key_Enter) {
                    if (!event.isAutoRepeat) clearBtn._keyHeld = true
                    event.accepted = true
                }
            }
            Keys.onReleased: function(event) {
                if (clearBtn._keyHeld
                        && (event.key === Qt.Key_Space
                            || event.key === Qt.Key_Return
                            || event.key === Qt.Key_Enter)) {
                    clearBtn._keyHeld = false
                    event.accepted = true
                    clearBtn.clear()
                }
            }
            Keys.onEscapePressed: clearBtn._keyHeld = false
            function clear() { pillInput.text = ""
                               pillInput.forceActiveFocus() }
            Icon { anchors.centerIn: parent; kind: "x"; width: 11; height: 11
                   stroke: pill._live ? Theme.text : Theme.disabledText }
            MouseArea { id: clearArea; anchors.fill: parent
                        anchors.margins: -6; hoverEnabled: true
                        enabled: pill._live
                        cursorShape: Qt.PointingHandCursor
                        onClicked: clearBtn.clear() }
            Accessible.role: Accessible.Button
            Accessible.name: qsTr("Clear search")
            Accessible.focusable: pill._live
            Accessible.onPressAction: clearBtn.clear() }
    }
    // ---- integrated sidebar (flush, lights inside) -------------------
    GlassSidebar { id: sidebar
        anchors.top: parent.top; anchors.bottom: parent.bottom
        anchors.left: parent.left
        width: win.sidebarOpen ? Theme.sidebarWidth : 0
        visible: width > 1; clip: true; z: 5; scrollEdge: true
        Behavior on width { NumberAnimation { duration: Theme.sidebarAnimMs
                                              easing.type: Easing.OutCubic } } }
    // Fixed after the traffic lights in BOTH states (was: x172
    // open -> x92 hidden, floating alone, centre 6px below the
    // lights - Pratik Dec 23 "logo and name not aligned").
    GlassGroup { x: 78; y: 5; z: 11
        GlassSidebarToggle { sidebarOpen: win.sidebarOpen
            onToggled: win.sidebarOpen = !win.sidebarOpen } }
    TrafficLights { anchors.left: sidebar.left; anchors.leftMargin: 14
                    anchors.top: sidebar.top; anchors.topMargin: 14; z: 6
                    onCloseClicked: win.close()
                    onMinimiseClicked: win.showMinimized()
                    onZoomClicked: win.toggleMaximised() }
    // ---- toolbar: Years/Months/All Photos + Search capsule (ref) ----
    GlassToolbar {
        id: toolbar
        anchors.top: parent.top; anchors.left: sidebar.right
        // Hidden: toolbar clears traffic+toggle cluster so the
        // back capsule/title never slide under the lights.
        anchors.leftMargin: win.sidebarOpen ? 8 : 128
        Behavior on anchors.leftMargin { NumberAnimation {
            duration: Theme.springMs; easing.type: Easing.OutCubic } }
        anchors.right: parent.right
        height: Theme.toolbarHeight; z: 10
        GlassNavButtons { visible: !!win.current; showForward: false
            canBack: !!win.current
            backLabel: qsTr("Back to grid")
            anchors.left: parent.left; anchors.leftMargin: 12
            anchors.verticalCenter: parent.verticalCenter
            onBack: win.closeViewer() }
        Text { textFormat: Text.PlainText; visible: !!win.current && win.meta.name !== undefined
            anchors.left: parent.left; anchors.leftMargin: 66
            anchors.verticalCenter: parent.verticalCenter
            text: win.meta.name || ""; elide: Text.ElideRight
            width: Math.max(120, toolbar.width - toolbarActions.width - 96)
            color: Theme.text; font.family: Theme.font
            font.pixelSize: Theme.title3; font.weight: Font.DemiBold }
        // Years/Months/All Photos sits centred in the toolbar
        // (r1 t=620s), search + actions pinned right.
        // Centred capsule yields before it can touch the
        // search + zoom cluster (needs ~860 toolbar: half
        // capsule ~120 + right cluster ~300 each side).
        GlassSegmented { label: qsTr("Browse")
            visible: !win.current
                                 && win.section === "library"
                                 && toolbar.width >= 860
            equalWidths: false
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.verticalCenter: parent.verticalCenter
            options: [{ label: qsTr("Years"), value: "years" },
                      { label: qsTr("Months"), value: "months" },
                      { label: qsTr("All Photos"), value: "all" }]
            value: win.browseMode
            onChanged: v => win.browseMode = v }
        Row { id: toolbarActions
              anchors.right: parent.right; anchors.rightMargin: 54
              anchors.verticalCenter: parent.verticalCenter; spacing: 10
            // Shrinks at minimum window width: segmented + search +
            // actions otherwise overflow the toolbar's left edge.
            SearchPill { id: searchPill
                width: Math.min(200, Math.max(110, toolbar.width - 520))
                anchors.verticalCenter: parent.verticalCenter
                onTextChanged: win.query = text }
            // macOS Find: Cmd/Ctrl+F lands in search from
            // anywhere in the window (grid only, like the pill).
            Shortcut { sequence: "Ctrl+F"
                       enabled: !win.current && !win.modalOpen
                       onActivated: searchPill.focusSearch() }
            Shortcut { sequence: "Meta+F"
                       enabled: !win.current && !win.modalOpen
                       onActivated: searchPill.focusSearch() }
            GlassGroup { anchors.verticalCenter: parent.verticalCenter
                IconBtn { kind: win.slideshow ? "pause" : "play"; checkable: true
                          label: win.slideshow ? qsTr("Pause slideshow")
                                               : qsTr("Slideshow")
                          visible: !!win.current
                          active: win.slideshow
                          onClicked: win.slideshow = !win.slideshow }
                IconBtn { id: shareBtn; kind: "share"; label: qsTr("Share")
                          visible: !!win.current
                                   || win.selectedPaths.length > 0
                          onClicked: { sharePop.refresh()
                                       sharePop.openAt(shareBtn) } }
                IconBtn { kind: "heart"; label: qsTr("Favourite"); checkable: true
                          visible: !!win.current
                          active: win.current.length > 0
                                  && Photos.isFavourite(win.current)
                          onClicked: Photos.toggleFavourite(win.current) }
                IconBtn { kind: "info"; label: qsTr("Info"); checkable: true
                          visible: !!win.current
                          active: win.panel === "info"
                          onClicked: win.panel = win.panel === "info" ? "" : "info" }
                // Live Text entry exists only while the shared
                // Settings pref is on (off = hidden, not greyed).
                IconBtn { kind: "livetext"; label: qsTr("Live Text"); checkable: true
                          visible: !!win.current && Photos.liveTextEnabled
                          active: win.panel === "livetext"
                          onClicked: win.panel === "livetext"
                                     ? win.panel = "" : win.openLiveText() }
                IconBtn { kind: "sliders"; label: qsTr("Edit"); checkable: true
                          visible: !!win.current
                          active: win.panel === "edit"
                          onClicked: win.panel = win.panel === "edit" ? "" : "edit" }
                IconBtn { kind: "folder"; label: qsTr("Show in Folder")
                          visible: !!win.current
                          onClicked: Photos.revealInFolder(win.current) }
                IconBtn { kind: "minus"; label: qsTr("Smaller thumbnails")
                          visible: !win.current
                          onClicked: win.rowTarget =
                              Math.max(110, win.rowTarget - 30) }
                IconBtn { kind: "plus"; label: qsTr("Larger thumbnails")
                          visible: !win.current
                          onClicked: win.rowTarget =
                              Math.min(320, win.rowTarget + 30) } } }
    }

    // Adaptive share sheet (Dec 23): installed apps that can
    // receive this photo/selection, scanned fresh at open with
    // real names/icons; absent apps never show as faded rows.
    property string shareNotice: ""
    Timer { id: shareNoticeTimer; interval: 4000
            onTriggered: win.shareNotice = "" }
    GlassPanel { visible: win.shareNotice.length > 0; z: 60
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom; anchors.bottomMargin: 24
        width: shareNoticeLabel.width + 28
        height: shareNoticeLabel.implicitHeight + 18
        radius: height / 2
        Text { textFormat: Text.PlainText; id: shareNoticeLabel; anchors.centerIn: parent
               text: win.shareNotice; color: Theme.text
               font.family: Theme.font; font.pixelSize: Theme.callout } }
    GlassSharePopover { id: sharePop
        title: sharePaths.length > 0
               ? String(sharePaths[0]).split("/").pop() : ""
        subtitle: qsTr("Photos"); icon: "gallery"
        property var sharePaths: []
        function refresh() {
            sharePaths = win.current ? [win.current]
                                     : win.selectedPaths.slice()
            const apps = ShareTargets.targetsFor(
                "files", sharePaths, "", "",
                "org.glassos.Photos.desktop")
            const rows = apps.slice()
            if (rows.length === 0)
                rows.push({ empty: true,
                    label: qsTr("No apps can receive this yet"),
                    detail: qsTr("Install an app like WhatsApp or Mail and it will appear here.") })
            rows.push({ separator: true })
            rows.push({ label: qsTr("Copy Path"), id: "copypath",
                        icon: "copy" })
            model = rows
        }
        onTriggered: (index, id) => {
            if (id === "copypath") {
                Photos.copyText(sharePaths.join("\n"))
                win.shareNotice = qsTr("Path copied")
            } else {
                const r = ShareTargets.shareTo(
                    id, "files", sharePaths, "", "",
                    sharePaths.length > 0
                        ? String(sharePaths[0]).split("/").pop() : "")
                win.shareNotice = r.message
            }
            shareNoticeTimer.restart()
        } }

    // ---- sidebar content (ref: Library/Collections/Pinned/Albums) ----
    Item { anchors.fill: sidebar; z: 5; visible: sidebar.width > 40
           opacity: win.sidebarOpen ? 1 : 0
           Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
            Flickable { id: sideFlick
                anchors.fill: parent; clip: true
                contentHeight: sideCol.implicitHeight + 68
                Column {
                    id: sideCol
                    width: parent.width - 16; x: 8; y: 48; spacing: 1
                    SideRow { label: qsTr("Library"); iconKind: "library"
                              active: win.section === "library"
                              onClicked: win.setSection("library", "") }
                    SideRow { label: qsTr("Collections"); iconKind: "collections"
                              active: win.section === "collections"
                              onClicked: win.setSection("collections", "") }
                    Item { width: 1; height: 14 }
                    Text { textFormat: Text.PlainText; text: qsTr("Pinned"); color: Theme.muted
                           font.family: Theme.font; font.pixelSize: Theme.subhead
                           font.weight: Font.DemiBold
                           leftPadding: 10; bottomPadding: 4 }
                    SideRow { label: qsTr("Favourites"); iconKind: "heart"
                              active: win.section === "favourites"
                              onClicked: win.setSection("favourites", "favourites") }
                    SideRow { label: qsTr("Recently Saved"); iconKind: "recents"
                              active: win.section === "recent"
                              onClicked: win.setSection("recent", "recents") }
                    SideRow { label: qsTr("Map"); iconKind: "map"
                              active: win.section === "map"
                              onClicked: win.setSection("map", "") }
                    SideRow { label: qsTr("Videos"); iconKind: "video"
                              active: win.section === "videos"
                              onClicked: win.setSection("videos", "") }
                    SideRow { label: qsTr("Screenshots"); iconKind: "screenshot"
                              active: win.section === "screenshots"
                              onClicked: win.setSection("screenshots", "") }
                    SideRow { label: qsTr("People & Pets"); iconKind: "people"
                              active: win.section === "people"
                              onClicked: win.setSection("people", "") }
                    SideRow { label: qsTr("Recently Deleted"); iconKind: "trash"
                              trailing: "lock"
                              active: win.section === "deleted"
                              onClicked: win.setSection("deleted", "") }
                    Item { width: 1; height: 14 }
                    Item { width: parent.width; height: 28
                        MouseArea { id: albumHeadArea; anchors.fill: parent
                                    hoverEnabled: true
                                    acceptedButtons: Qt.NoButton }
                        Text { textFormat: Text.PlainText; text: qsTr("Albums"); color: Theme.muted
                               font.family: Theme.font; font.pixelSize: Theme.subhead
                               font.weight: Font.DemiBold; leftPadding: 10
                               anchors.left: parent.left
                               anchors.verticalCenter: parent.verticalCenter }
                        GlassGroup { pad: 2
                            // No + in the resting sidebar (r1
                            // t=620s): reveal on header hover.
                            opacity: albumHeadArea.containsMouse
                                     || albumPlus.activeFocus ? 1 : 0
                            Behavior on opacity { NumberAnimation {
                                duration: Theme.fadeMs } }
                            anchors.right: parent.right; anchors.rightMargin: 4
                            anchors.verticalCenter: parent.verticalCenter
                            GlassIconButton { id: albumPlus; icon: "plus"
                                label: qsTr("New Album")
                                implicitWidth: 26; implicitHeight: 24
                                onClicked: { win.albumSheetMode = "create"
                                             albumNameField.text = ""
                                             newAlbumSheet.open()
                                             albumFieldFocus.restart() } } }
                    }
                    Repeater {
                        model: Photos.albums
                        delegate: SideRow {
                            id: albumRow
                            required property var modelData
                            visible: albumRow.modelData.path !== ""
                                     && albumRow.modelData.path !== "favourites"
                                     && albumRow.modelData.path !== "recents"
                            height: visible ? 30 : 0
                            label: albumRow.modelData.name
                            cover: albumRow.modelData.cover
                            iconKind: "folder"
                            active: win.section === "album"
                                    && Photos.album === albumRow.modelData.path
                            onClicked: win.setSection("album", albumRow.modelData.path)
                            onContextRequested: (x, y) => {
                                albumMenu.albumPath = albumRow.modelData.path
                                albumMenu.albumName = albumRow.modelData.name
                                albumMenu.rebuild(); albumMenu.openAt(x, y) }
                        }
                    }
                }
            }
    }

    // ---- main: grid or viewer -------------------------------------------
            Item {
                id: gridArea
                anchors.top: toolbar.bottom; anchors.bottom: parent.bottom
                anchors.bottomMargin: 8
                anchors.left: sidebar.right; anchors.leftMargin: 8
                anchors.right: parent.right
                anchors.rightMargin: win.panel.length > 0 ? 304 : 8
                Behavior on anchors.rightMargin { NumberAnimation {
                    duration: Theme.springMs; easing.type: Easing.OutCubic } }
                onWidthChanged: rowsTimer.restart()
                DropArea {
                    anchors.fill: parent; z: 30
                    onDropped: drop => {
                        var urls = []
                        for (var i = 0; i < drop.urls.length; i++)
                            urls.push(String(drop.urls[i]))
                        Photos.importFiles(urls)
                        drop.accept()
                    }
                    Rectangle {
                        anchors.fill: parent; radius: 14
                        visible: parent.containsDrag
                        color: Theme.hover
                        border.color: Theme.focusRing; border.width: 1
                        Text { textFormat: Text.PlainText; anchors.centerIn: parent
                               width: parent.width - 40
                               horizontalAlignment: Text.AlignHCenter
                               wrapMode: Text.Wrap
                               text: qsTr("Drop to import into Pictures")
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.title3
                               font.weight: Font.DemiBold }
                    }
                }

                // Grid header: title + count (+ selection/back actions)
                Item {
                    id: gridHeader
                    visible: !win.current && Photos.totalCount > 0
                             && !(win.section === "map"
                                  && win.placeKey.length === 0)
                    anchors.top: parent.top; anchors.left: parent.left
                    anchors.right: parent.right; height: 48
                    GlassTitle {
                        anchors.left: parent.left; anchors.leftMargin: 20
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.max(140, gridArea.width
                            - (headerControls.visible
                               ? headerControls.width + 54 : 40))
                        clip: true
                        title: win.section === "library" ? qsTr("Library")
                             : win.section === "collections" ? qsTr("Collections")
                             : win.section === "favourites" ? qsTr("Favourites")
                             : win.section === "recent" ? qsTr("Recently Saved")
                             : win.section === "imports" ? qsTr("Imports")
                             : win.section === "screenshots" ? qsTr("Screenshots")
                             : win.section === "map"
                               ? (win.placeKey.length > 0 ? win.placeLabel
                                                          : qsTr("Map"))
                             : win.section === "videos" ? qsTr("Videos")
                             : win.section === "people"
                               ? (win.personId.length > 0 ? win.personName
                                                          : qsTr("People & Pets"))
                             : win.section === "deleted" ? qsTr("Recently Deleted")
                             : win.section === "projects" ? qsTr("All Projects")
                             : win.section === "duplicates" ? qsTr("Duplicates")
                             : win.albumName
                        subtitle: win.section === "map"
                            && win.placeKey.length === 0
                            ? (Photos.places.length === 1
                               ? qsTr("1 place")
                               : qsTr("%1 places").arg(Photos.places.length))
                              + qsTr(" · ")
                              + (Photos.locatedCount === 1
                                 ? qsTr("1 photo with location")
                                 : qsTr("%1 photos with location")
                                       .arg(Photos.locatedCount))
                            : win.section === "people"
                              && win.personId.length === 0
                            ? win.peopleSubtitle()
                            : win.section === "duplicates"
                            ? (Photos.duplicatesState === "scanning"
                               ? qsTr("Scanning…")
                               : Photos.duplicateExtraCount > 0
                               ? qsTr("%1 extra copies · %2 reclaimable")
                                     .arg(Photos.duplicateExtraCount)
                                     .arg(Photos.duplicateReclaimable)
                               : Photos.duplicatesDetail)
                            : win.section === "collections"
                            ? win.photoCountLabel(Photos.totalCount)
                            : win.multiSelected
                            ? qsTr("%1 selected")
                                  .arg(win.selectedPaths.length)
                            : win.query
                            ? (win.visibleCache.length === 1
                               ? qsTr("1 result for “%1”").arg(win.query)
                               : qsTr("%1 results for “%2”")
                                     .arg(win.visibleCache.length)
                                     .arg(win.query))
                            : win.photoCountLabel(win.visibleCache.length)
                        size: Theme.title1 }
                    Row { id: headerControls
                        visible: !win.honestSection
                                 && win.section !== "collections"
                                 && win.section !== "duplicates"
                                 && !(win.section === "map"
                                      && win.placeKey.length === 0)
                                 && !(win.section === "people"
                                      && win.personId.length === 0)
                        anchors.right: parent.right; anchors.rightMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        spacing: 8
                        GlassButton { label: qsTr("Back to Places")
                            visible: win.section === "map"
                                     && win.placeKey.length > 0
                            onClicked: { win.placeKey = ""
                                         win.placeLabel = ""
                                         Photos.setAlbum("")
                                         win.clearSelection()
                                         win.rebuildRows() } }
                        GlassButton { label: qsTr("Back to People")
                            visible: win.section === "people"
                                     && win.personId.length > 0
                            onClicked: win.backToPeople() }
                        // Multi-selection actions in the header
                        // (header width is finite at minimum size).
                        Row { visible: win.multiSelected; spacing: 8
                            anchors.verticalCenter: parent.verticalCenter
                            GlassButton {
                                label: win.selectionAllFavourite
                                       ? qsTr("Unfavourite")
                                       : qsTr("Favourite")
                                onClicked: Photos.setFavourites(
                                    win.selectedPaths,
                                    !win.selectionAllFavourite) }
                            GlassButton { id: addToAlbumBtn
                                label: qsTr("Add to Album…")
                                onClicked: {
                                    tileMenu.path = win.selected
                                    tileMenu.rebuild()
                                    var pt = addToAlbumBtn.mapToItem(
                                        win, 0, addToAlbumBtn.height + 6)
                                    tileMenu.openAt(pt.x, pt.y) } }
                            // Five action buttons overflow the
                            // header at minimum width (660 grid):
                            // shorten the two long labels there
                            // instead of sliding under the title.
                            GlassButton { label: gridArea.width < 760
                                               ? qsTr("Remove")
                                               : qsTr("Remove from Person")
                                visible: win.section === "people"
                                         && win.personId.length > 0
                                onClicked: Photos.untagPeople(
                                    win.selectedPaths, win.personId) }
                            GlassButton { label: gridArea.width < 760
                                               ? qsTr("Trash")
                                               : qsTr("Move to Trash")
                                onClicked: win.trashSelection() }
                            GlassButton { label: qsTr("Deselect")
                                onClicked: win.clearSelection() } }
                        // No sort row / thumbnail slider here:
                        // mac Photos sorts chronologically and
                        // zooms from the toolbar -/+ capsule
                        // (Dec 26 photo clutter removal).
                    }
                }

                // Welcome to Photos (ref empty state, honest Vision sync)
                Column { anchors.centerIn: parent; spacing: 10
                    visible: !win.current && Photos.totalCount === 0
                             && win.section === "library"
                    Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter
                        text: qsTr("Welcome to Photos"); color: Theme.text
                        font.family: Theme.font; font.pixelSize: Theme.largeTitle
                        font.weight: Font.Bold }
                    Text { textFormat: Text.PlainText; anchors.horizontalCenter: parent.horizontalCenter
                        width: Math.min(implicitWidth, gridArea.width - 40)
                        horizontalAlignment: Text.AlignHCenter
                        wrapMode: Text.Wrap
                        text: qsTr("To get started with Photos, do any of the following:")
                        color: Theme.text; font.family: Theme.font
                        font.pixelSize: Theme.title3 }
                    Item { width: 1; height: Theme.space22 }
                    Grid { anchors.horizontalCenter: parent.horizontalCenter
                           spacing: gridArea.width < 720 ? 18 : 34
                           columns: gridArea.width < 720 ? 2 : 4
                        Repeater { model: [
                            { icon: "camera", label: qsTr("Connect a camera or\nmemory card.") },
                            { icon: "drag", label: qsTr("Drag pictures directly\ninto Photos.") },
                            { icon: "import", label: qsTr("Copy pictures into your\nPictures folder.") },
                            { icon: "cloud", label: qsTr("Vision sync isn't\navailable yet."), unavailable: true } ]
                            delegate: Item { id: welcomeOpt
                                required property var modelData
                                width: 138; height: 112
                              Column { anchors.fill: parent; spacing: 10
                                Icon { anchors.horizontalCenter: parent.horizontalCenter
                                    kind: welcomeOpt.modelData.icon
                                    width: 44; height: 44
                                    stroke: welcomeOpt.modelData.unavailable
                                            ? Theme.disabledText
                                            : Theme.muted }
                                Item { width: 1; height: Theme.space12 }
                                Text { textFormat: Text.PlainText; width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    wrapMode: Text.Wrap
                                    text: welcomeOpt.modelData.label
                                    // The sync entry is a status,
                                    // not a fourth way in: muted
                                    // like a disabled option.
                                    color: welcomeOpt.modelData.unavailable
                                           ? Theme.muted : Theme.text
                                    font.family: Theme.font
                                    font.pixelSize: Theme.callout; lineHeight: 1.3 }
                              }
                              } } }
                    }
                // Honest pinned sections with no backend yet
                EmptyState { anchors.centerIn: parent
                    visible: !win.current && win.honestSection
                    icon: win.section === "map" ? "map"
                        : win.section === "videos" ? "video"
                        : win.section === "projects" ? "folder" : "lock"
                    title: win.section === "map" ? qsTr("No places yet")
                         : win.section === "videos" ? qsTr("No videos")
                         : win.section === "projects" ? qsTr("My Projects")
                         : qsTr("Recently Deleted")
                    detail: win.section === "map"
                        ? qsTr("None of your photos carry GPS location data, so there are no places to show. Nothing is placed by guesswork.")
                        : win.section === "videos"
                        ? qsTr("Videos in Pictures aren't shown in Photos yet.")
                        : win.section === "projects"
                        ? qsTr("Photo projects aren't available yet. Albums in Collections are the way to group photos today.")
                        : qsTr("Deleted photos are in the system trash. Restore them from Files.") }
                // People & Pets, nobody named yet: manual tagging,
                // honestly labelled (no recognition is claimed).
                Column { anchors.centerIn: parent; spacing: Theme.space12
                    visible: !win.current && win.section === "people"
                             && win.personId.length === 0
                             && Photos.people.length === 0
                    EmptyState { icon: "users"
                        title: qsTr("People & Pets")
                        detail: qsTr("Name the people and pets in your photos and tag them yourself. Photos doesn't recognise faces yet — nothing is scanned or uploaded, and tags stay on this computer.") }
                    GlassButton { anchors.horizontalCenter: parent.horizontalCenter
                        label: qsTr("Add Person"); primary: true
                        onClicked: win.openNewPerson([]) } }
                // Collections: stacked sections (video 10:21) —
                // Memories, Pinned tiles, Albums, People & Pets.
                Flickable { id: collFlick
                    visible: !win.current && win.section === "collections"
                    anchors.fill: parent
                    anchors.topMargin: gridHeader.visible ? 70 : 10; clip: true
                    contentHeight: collCol.implicitHeight + 48
                    Column { id: collCol; x: 20; y: 8; spacing: 22
                        width: gridArea.width - 40
                        Row { width: parent.width
                            Text { textFormat: Text.PlainText; text: qsTr("Pinned"); color: Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.title2
                                   font.weight: Font.DemiBold }
                            GlassIcon { name: "chevron-down"; width: 14
                                        height: 14; color: Theme.muted
                                        anchors.verticalCenter: parent.verticalCenter } }
                        Row { width: parent.width; spacing: 12
                            Repeater { model: [
                                { label: qsTr("Favourites"), icon: "heart", sec: "favourites", alb: "favourites" },
                                { label: qsTr("Recently Saved"), icon: "recents", sec: "recent", alb: "recents" },
                                { label: qsTr("Map"), icon: "map", sec: "map", alb: "" },
                                { label: qsTr("Videos"), icon: "video", sec: "videos", alb: "" },
                                { label: qsTr("Screenshots"), icon: "screenshot", sec: "screenshots", alb: "" },
                                { label: qsTr("People & Pets"), icon: "people", sec: "people", alb: "" } ]
                                delegate: Rectangle { id: pinTile
                                    required property var modelData
                                    width: (collCol.width - 60) / 6
                                    height: width * 0.82; radius: 12; clip: true
                                    color: Theme.capsule
                                    border.width: pinTile.activeFocus ? 2 : 1
                                    border.color: pinTile.activeFocus
                                                  ? Theme.focusRing : Theme.hairline
                                    activeFocusOnTab: true
                                    Keys.onSpacePressed: win.setSection(pinTile.modelData.sec, pinTile.modelData.alb)
                                    Keys.onReturnPressed: win.setSection(pinTile.modelData.sec, pinTile.modelData.alb)
                                    Accessible.role: Accessible.Button
                                    Accessible.name: pinTile.modelData.label
                                    Accessible.onPressAction: win.setSection(pinTile.modelData.sec, pinTile.modelData.alb)
                                    Icon { anchors.centerIn: parent
                                           kind: pinTile.modelData.icon
                                           width: 26; height: 26; stroke: Theme.text }
                                    Text { textFormat: Text.PlainText; anchors.left: parent.left
                                           anchors.leftMargin: 10
                                           anchors.bottom: parent.bottom
                                           anchors.bottomMargin: 8
                                           width: parent.width - 16
                                           elide: Text.ElideRight
                                           text: pinTile.modelData.label
                                           color: Theme.text; font.family: Theme.font
                                           font.pixelSize: Theme.callout
                                           font.weight: Font.DemiBold }
                                    MouseArea { anchors.fill: parent
                                        hoverEnabled: true
                                        onClicked: win.setSection(pinTile.modelData.sec, pinTile.modelData.alb) } } } }
                        Row { width: parent.width; spacing: 10
                            Text { textFormat: Text.PlainText; text: qsTr("Albums"); color: Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.title2
                                   font.weight: Font.DemiBold
                                   anchors.verticalCenter: parent.verticalCenter }
                            GlassIcon { name: "chevron-down"; width: 14
                                        height: 14; color: Theme.muted
                                        anchors.verticalCenter: parent.verticalCenter }
                            Item { width: parent.width - 190; height: 1 }
                            GlassButton { label: qsTr("Create")
                                          anchors.verticalCenter: parent.verticalCenter
                                          onClicked: { win.albumSheetMode = "create"; albumNameField.text = ""; newAlbumSheet.open() } } }
                        Text { textFormat: Text.PlainText; visible: !win.hasAlbums; width: parent.width
                               wrapMode: Text.Wrap; color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.callout
                               text: qsTr("No albums yet. Albums are folders in Pictures — Create makes one.") }
                    Grid { id: collGrid; width: parent.width; spacing: 20
                        columns: Math.max(1, Math.floor((gridArea.width - 40) / 208))
                        readonly property real cellW:
                            (gridArea.width - 40
                             - (columns - 1) * spacing) / columns
                        Repeater { model: Photos.albums
                            delegate: Column { id: collCard
                                required property var modelData
                                visible: collCard.modelData.path !== ""
                                         && collCard.modelData.path !== "favourites"
                                         && collCard.modelData.path !== "recents"
                                width: visible ? collGrid.cellW : 0; spacing: 8
                                Rectangle { id: collCover
                                            width: parent.width
                                            height: parent.width * 0.745
                                            radius: 12
                                    clip: true; color: Theme.capsule
                                    border.width: collCover.activeFocus ? 1 : 1
                                    border.color: collCover.activeFocus
                                                  ? Theme.focusRing
                                                  : collArea.containsMouse
                                                  ? Theme.muted
                                                  : Theme.hairline
                                    Behavior on border.color {
                                        ColorAnimation {
                                            duration: Theme.fadeMs } }
                                    scale: collArea.pressed
                                           && !Theme.reduceMotion
                                           ? Theme.pressScale : 1
                                    Behavior on scale { NumberAnimation {
                                        duration: Theme.reduceMotion
                                                  ? 0 : Theme.pressMs
                                        easing.type: Easing.OutCubic } }
                                    activeFocusOnTab: true
                                    Keys.onSpacePressed: collCover.open()
                                    Keys.onReturnPressed: collCover.open()
                                    Keys.onEnterPressed: collCover.open()
                                    function open() {
                                        win.setSection(
                                            "album",
                                            collCard.modelData.path) }
                                    Accessible.role: Accessible.Button
                                    Accessible.name: collCard.modelData.name
                                    Accessible.onPressAction: collCover.open()
                                    Image { anchors.fill: parent
                                        fillMode: Image.PreserveAspectCrop
                                        asynchronous: true
                                        sourceSize.width: 640
                                        source: Theme.fileUrl(collCard.modelData.cover) }
                                    Icon { anchors.centerIn: parent; kind: "folder"
                                        visible: !collCard.modelData.cover
                                        width: 34; height: 34; stroke: Theme.muted }
                                    // Ring above the image: the
                                    // cover rect's own border sits
                                    // under the photo, so hover/
                                    // focus never showed.
                                    Rectangle { anchors.fill: parent
                                        radius: 12; color: "transparent"
                                        border.width: collCover.activeFocus ? 1 : 1
                                        border.color: collCover.activeFocus
                                                      ? Theme.focusRing
                                                      : collArea.containsMouse
                                                      ? Theme.muted
                                                      : Theme.hairline
                                        Behavior on border.color {
                                            ColorAnimation {
                                                duration: Theme.fadeMs } } }
                                    MouseArea { id: collArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        acceptedButtons: Qt.LeftButton | Qt.RightButton
                                        onClicked: mouse => {
                                            if (mouse.button === Qt.RightButton) {
                                                var p = collCover.mapToItem(win, mouse.x, mouse.y)
                                                albumMenu.albumPath = collCard.modelData.path
                                                albumMenu.albumName = collCard.modelData.name
                                                albumMenu.rebuild()
                                                albumMenu.openAt(p.x, p.y)
                                            } else collCover.open() } } }
                                Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
                                    text: collCard.modelData.name; color: Theme.text
                                    font.family: Theme.font; font.pixelSize: Theme.fontSize
                                    font.weight: Font.DemiBold }
                                Text { textFormat: Text.PlainText; width: parent.width
                                    text: win.photoCountLabel(collCard.modelData.count)
                                    color: Theme.muted; font.family: Theme.font
                                    font.pixelSize: Theme.callout } } } }
                        Row { width: parent.width
                            Text { textFormat: Text.PlainText; text: qsTr("People & Pets"); color: Theme.text
                                   font.family: Theme.font
                                   font.pixelSize: Theme.title2
                                   font.weight: Font.DemiBold }
                            GlassIcon { name: "chevron-down"; width: 14
                                        height: 14; color: Theme.muted
                                        anchors.verticalCenter: parent.verticalCenter } }
                        Rectangle { width: parent.width; height: 84
                            radius: 14; color: Theme.capsule
                            border.width: Theme.hairlineWidth; border.color: Theme.panelHairline
                            activeFocusOnTab: true
                            Keys.onSpacePressed: win.setSection("people", "")
                            Keys.onReturnPressed: win.setSection("people", "")
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("People & Pets")
                            Accessible.onPressAction: win.setSection("people", "")
                            Column { anchors.left: parent.left
                                     anchors.leftMargin: 18
                                     anchors.verticalCenter: parent.verticalCenter
                                     spacing: 3; width: parent.width - 36
                                Text { textFormat: Text.PlainText; text: Photos.people.length > 0
                                           ? qsTr("%1 named").arg(Photos.people.length)
                                           : qsTr("Finding People…")
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: Theme.title3
                                       font.weight: Font.DemiBold }
                                Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                                       text: qsTr("Name people and pets yourself — Photos doesn't recognise faces yet.")
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.callout } }
                            MouseArea { anchors.fill: parent; hoverEnabled: true
                                onClicked: win.setSection("people", "") } }
                    } }
                Column { anchors.centerIn: parent; spacing: Theme.space12
                    visible: !win.current && Photos.items.length === 0
                             && Photos.totalCount > 0 && !win.honestSection
                             && win.section !== "collections"
                             && win.section !== "duplicates"
                             && !(win.section === "people"
                                  && win.personId.length === 0)
                    EmptyState {
                        icon: Photos.album === "favourites" ? "heart"
                              : win.section === "people" ? "users"
                              : "gallery"
                        title: Photos.album === "favourites"
                               ? qsTr("No favourites yet")
                               : win.section === "people"
                               ? qsTr("No photos of %1 yet").arg(win.personName)
                               : qsTr("No photos here")
                        detail: Photos.album === "favourites"
                            ? qsTr("Open a photo and tap the heart to keep it here.")
                            : win.section === "people"
                            ? qsTr("Tag photos in the library: select them, right-click, and choose Add to “%1”. Or open a photo and use People in the Info panel.").arg(win.personName)
                            : qsTr("Pictures saved to your Pictures folder appear here.") }
                    GlassButton { anchors.horizontalCenter: parent.horizontalCenter
                        visible: Photos.album !== "favourites"
                                 && win.section !== "people"
                        label: qsTr("Refresh"); primary: true
                        onClicked: Photos.refresh() } }
                EmptyState {
                    anchors.centerIn: parent
                    visible: !win.current && Photos.items.length > 0
                             && win.rows.length === 0 && !win.honestSection
                             && win.section !== "collections"
                             && win.section !== "duplicates"
                             && !(win.section === "people"
                                  && win.personId.length === 0)
                             && !(win.section === "map"
                                  && win.placeKey.length === 0)
                    icon: "search"; title: qsTr("No matches")
                    detail: qsTr("No photo name, person, album, folder or date matches “%1”.").arg(win.query)
                }

                // Duplicates (Utilities): exact copies only, from
                // the backend scan. Each group names the copy a
                // merge keeps and every copy it would trash;
                // nothing moves without the confirm dialog, and
                // the backend re-hashes before trashing.
                Flickable { id: dupFlick
                    visible: !win.current
                             && win.section === "duplicates"
                    anchors.fill: parent
                    anchors.topMargin: gridHeader.visible ? 70 : 10
                    clip: true
                    contentHeight: dupCol.implicitHeight + 40
                    Column { id: dupCol
                        x: 20; y: 6; spacing: 12
                        width: gridArea.width - 40
                        Row { width: parent.width; spacing: 12
                            Text { textFormat: Text.PlainText; width: parent.width - 132
                                   anchors.verticalCenter:
                                       parent.verticalCenter
                                   wrapMode: Text.Wrap
                                   text: Photos.duplicatesDetail
                                   color: Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.callout
                                   lineHeight: 1.3 }
                            GlassButton {
                                anchors.verticalCenter:
                                    parent.verticalCenter
                                label: Photos.duplicatesState
                                           === "scanning"
                                       ? qsTr("Cancel")
                                       : qsTr("Rescan")
                                onClicked:
                                    Photos.duplicatesState === "scanning"
                                    ? Photos.cancelDuplicates()
                                    : Photos.rescanDuplicates() } }
                        Column { width: parent.width; spacing: 14
                            visible: Photos.duplicatesState !== "scanning"
                                     && Photos.duplicateGroups.length === 0
                            EmptyState { icon: "duplicates"
                                title: Photos.duplicatesState === "done"
                                       ? qsTr("No exact duplicates")
                                       : qsTr("Find exact duplicates")
                                detail: Photos.duplicatesState === "done"
                                    ? qsTr("Every photo in Pictures is "
                                           + "byte-for-byte unique. "
                                           + "Resized or edited copies "
                                           + "are not duplicates here.")
                                    : qsTr("Scans Pictures for "
                                           + "byte-for-byte identical "
                                           + "copies. Nothing is moved "
                                           + "without your confirmation.") }
                            GlassButton {
                                anchors.horizontalCenter:
                                    parent.horizontalCenter
                                visible: Photos.duplicatesState !== "done"
                                label: qsTr("Scan for Duplicates")
                                primary: true
                                onClicked: Photos.scanDuplicates() } }
                        Repeater {
                            model: Photos.duplicateGroups
                            delegate: Rectangle { id: dupCard
                                required property var modelData
                                width: dupCol.width
                                height: dupCardCol.implicitHeight + 24
                                radius: Theme.radiusMedia; color: Theme.capsule
                                border.width: 1
                                border.color: Theme.hairline
                                Row { id: dupCardCol
                                    anchors.fill: parent
                                    anchors.margins: 12; spacing: 14
                                    Rectangle { width: 76; height: 76
                                        radius: Theme.radiusRow; clip: true
                                        color: Theme.capsule
                                        Image { anchors.fill: parent
                                            fillMode:
                                                Image.PreserveAspectCrop
                                            asynchronous: true
                                            sourceSize.width: 320
                                            source: Theme.fileUrl(dupCard.modelData.keeper) } }
                                    Column { spacing: 4
                                        width: dupCard.width - 76
                                               - 14 - 24
                                        Text { textFormat: Text.PlainText; width: parent.width
                                            elide: Text.ElideRight
                                            text: qsTr("%1 identical "
                                                       + "copies · %2 "
                                                       + "each · %3 "
                                                       + "reclaimable")
                                                .arg(dupCard.modelData.count)
                                                .arg(dupCard.modelData.sizeLabel)
                                                .arg(dupCard.modelData.reclaimableLabel)
                                            color: Theme.text
                                            font.family: Theme.font
                                            font.pixelSize:
                                                Theme.fontSize
                                            font.weight: Font.DemiBold }
                                        Repeater {
                                            model: [dupCard.modelData.keeper]
                                                .concat(dupCard.modelData.extras)
                                            delegate: Text { textFormat: Text.PlainText;
                                                id: dupPath
                                                required property var modelData
                                                required property int index
                                                width: dupCard.width - 114
                                                elide: Text.ElideMiddle
                                                text: (dupPath.index === 0
                                                       ? qsTr("Keep · ")
                                                       : qsTr("Copy · "))
                                                      + win.displayPath(
                                                            dupPath.modelData)
                                                color: dupPath.index === 0
                                                       ? Theme.text
                                                       : Theme.muted
                                                font.family: Theme.font
                                                font.pixelSize:
                                                    Theme.callout } }
                                        Text { textFormat: Text.PlainText; width: parent.width
                                            wrapMode: Text.Wrap
                                            text: qsTr("Copies in albums "
                                                       + "leave those "
                                                       + "albums; a "
                                                       + "favourite mark "
                                                       + "moves to the "
                                                       + "kept copy.")
                                            color: Theme.muted
                                            font.family: Theme.font
                                            font.pixelSize: Theme.subhead
                                            lineHeight: 1.3 }
                                        GlassButton {
                                            label: dupCard.modelData.extras.length === 1
                                                ? qsTr("Keep One, Trash 1 Copy")
                                                : qsTr("Keep One, Trash %1 Copies")
                                                      .arg(dupCard.modelData.extras.length)
                                            onClicked: {
                                                win.mergeKeeper =
                                                    dupCard.modelData.keeper
                                                win.mergeExtras =
                                                    dupCard.modelData.extras
                                                win.trashPaths =
                                                    dupCard.modelData.extras
                                                win.trashPath =
                                                    dupCard.modelData.extras[0]
                                                win.meta = Photos.metadata(
                                                    win.trashPath)
                                                trashDialog.open() } } } } } } }
                }

                // Map: real OpenStreetMap tiles (backend fetches
                // only on-screen tiles, caches them, attribution
                // below) with clustered pins at photo locations --
                // EXIF GPS or a location the user added. Map option
                // OFF downloads no tiles and shows the pin canvas.
                // Offline: honest note + Retry, pins still exact.
                Item { id: mapArea
                    visible: !win.current && win.section === "map"
                             && win.placeKey.length === 0
                    anchors.fill: parent; clip: true
                    function syncView() {
                        if (width > 0 && height > 0)
                            Photos.setMapView(win.mapLat, win.mapLon,
                                              win.mapZoomLevel,
                                              Math.round(width),
                                              Math.round(height))
                    }
                    onWidthChanged: syncView()
                    onHeightChanged: syncView()
                    onVisibleChanged: if (visible) syncView()
                    Rectangle { anchors.fill: parent; color: Theme.grouped }
                    // Tiles
                    Repeater { model: Photos.mapTiles
                        delegate: Image { id: tileImg
                            required property var modelData
                            x: modelData.left; y: modelData.top
                            width: 256; height: 256
                            source: modelData.source
                            asynchronous: true; cache: true
                            visible: modelData.ready } }
                    // Pan by drag; wheel zooms. Click empty map
                    // closes the pin popup (or drops a pin when
                    // adding a location from the map).
                    MouseArea { id: mapPan; anchors.fill: parent
                        acceptedButtons: Qt.LeftButton
                        property real startX: 0; property real startY: 0
                        property real startLat: 0; property real startLon: 0
                        property bool dragged: false
                        onPressed: (mouse) => {
                            startX = mouse.x; startY = mouse.y
                            startLat = win.mapLat; startLon = win.mapLon
                            dragged = false }
                        onPositionChanged: (mouse) => {
                            if (!pressed) return
                            var dx = mouse.x - startX
                            var dy = mouse.y - startY
                            if (Math.abs(dx) + Math.abs(dy) > 4)
                                dragged = true
                            if (!dragged) return
                            var c = Photos.mapLatLonAt(
                                mapArea.width / 2 - dx,
                                mapArea.height / 2 - dy)
                            // mapLatLonAt is relative to the
                            // current centre; recompute from the
                            // drag-start centre via a temp sync.
                            win.mapLat = startLat; win.mapLon = startLon
                            mapArea.syncView()
                            c = Photos.mapLatLonAt(
                                mapArea.width / 2 - dx,
                                mapArea.height / 2 - dy)
                            if (c.latitude !== undefined) {
                                win.mapLat = c.latitude
                                win.mapLon = c.longitude
                                mapArea.syncView() } }
                        onClicked: (mouse) => {
                            if (dragged) return
                            if (win.mapPickPath.length > 0) {
                                var c = Photos.mapLatLonAt(mouse.x,
                                                           mouse.y)
                                if (c.latitude !== undefined
                                        && Photos.setPhotoLocation(
                                            win.mapPickPath,
                                            c.latitude, c.longitude,
                                            c.label)) {
                                    win.mapLat = c.latitude
                                    win.mapLon = c.longitude
                                    win.mapPickPath = ""
                                    mapArea.syncView()
                                    if (win.current || win.selected)
                                        win.meta = Photos.metadata(
                                            win.current
                                            || win.selected) }
                            } else win.mapPopup = null }
                        onWheel: (wheel) => {
                            // Accumulate trackpad deltas: one
                            // level per full notch, anchored at
                            // the cursor, never 2<->18 flooding.
                            win.mapWheelAccum += wheel.angleDelta.y
                            if (Math.abs(win.mapWheelAccum) < 120) return
                            var dir = win.mapWheelAccum > 0 ? 1 : -1
                            win.mapWheelAccum = 0
                            var before = Photos.mapLatLonAt(wheel.x, wheel.y)
                            var next = Math.max(2, Math.min(18,
                                win.mapZoomLevel + dir))
                            if (next === win.mapZoomLevel) return
                            win.mapZoomLevel = next
                            mapArea.syncView()
                            var after = Photos.mapLatLonAt(wheel.x, wheel.y)
                            if (before.latitude !== undefined
                                    && after.latitude !== undefined) {
                                win.mapLat += before.latitude - after.latitude
                                win.mapLon += before.longitude - after.longitude
                                mapArea.syncView() } } }
                    // Clustered pins
                    Repeater { model: Photos.mapPins
                        delegate: Item { id: pin
                            required property var modelData
                            x: modelData.x - 15
                            y: modelData.y - 15
                            width: 30; height: 44
                            activeFocusOnTab: true
                            Keys.onSpacePressed: pin.open()
                            Keys.onReturnPressed: pin.open()
                            function open() {
                                if (pin.modelData.clustered
                                        && win.mapZoomLevel < 16) {
                                    win.mapLat =
                                        pin.modelData.latitude
                                    win.mapLon =
                                        pin.modelData.longitude
                                    win.mapZoomLevel = Math.min(
                                        18, win.mapZoomLevel + 2)
                                    mapArea.syncView()
                                } else win.mapPopup = pin.modelData }
                            Accessible.role: Accessible.Button
                            Accessible.name: pin.modelData.label + ", "
                                + qsTr("%1 photos").arg(pin.modelData.count)
                            Accessible.onPressAction: pin.open()
                            Rectangle { width: 30; height: 30; radius: 15
                                color: Theme.accent
                                border.width: 2; border.color: "white"
                                scale: pinArea.pressed && !Theme.reduceMotion
                                       ? Theme.pressScale : 1
                                Behavior on scale { NumberAnimation {
                                    duration: Theme.reduceMotion ? 0
                                              : Theme.pressMs
                                    easing.type: Easing.OutCubic } }
                                Text { textFormat: Text.PlainText; anchors.centerIn: parent
                                       text: pin.modelData.count
                                       color: Theme.accentInk; font.family: Theme.font
                                       font.pixelSize: Theme.callout
                                       font.weight: Font.Bold } }
                            Text { textFormat: Text.PlainText; anchors.top: parent.top
                                   anchors.topMargin: 32
                                   anchors.horizontalCenter: parent.horizontalCenter
                                   width: 150; horizontalAlignment: Text.AlignHCenter
                                   elide: Text.ElideRight
                                   text: pin.modelData.label
                                   color: "white"; font.family: Theme.font
                                   font.pixelSize: Theme.subhead
                                   font.weight: Font.DemiBold
                                   style: Text.Outline
                                   styleColor: Qt.rgba(0, 0, 0, 0.55) }
                            MouseArea { id: pinArea; anchors.fill: parent
                                hoverEnabled: true
                                onClicked: pin.open() } } }
                    // Pin popup: cover + count + View Photos
                    GlassPanel { id: mapPopupCard
                        visible: win.mapPopup !== null
                        focus: visible
                        Keys.onEscapePressed: win.mapPopup = null
                        onVisibleChanged: if (visible) forceActiveFocus()
                        anchors.horizontalCenter: parent.horizontalCenter
                        anchors.bottom: parent.bottom
                        anchors.bottomMargin: 64
                        width: 300; radius: 16; color: Theme.grouped
                        border.width: Theme.hairlineWidth; border.color: Theme.panelHairline
                        implicitHeight: popupCol.implicitHeight + 24
                        Column { id: popupCol
                            x: 12; y: 12; width: parent.width - 24
                            spacing: 8
                            Rectangle { width: parent.width; height: 130
                                radius: 10; clip: true
                                color: Theme.capsule
                                Image { anchors.fill: parent
                                    fillMode: Image.PreserveAspectCrop
                                    asynchronous: true
                                    sourceSize.width: 640
                                    source: win.mapPopup
                                        ? Theme.fileUrl(
                                              win.mapPopup.cover)
                                        : "" } }
                            Text { textFormat: Text.PlainText; width: parent.width
                                elide: Text.ElideRight
                                text: win.mapPopup
                                      ? win.mapPopup.label : ""
                                color: Theme.text
                                font.family: Theme.font
                                font.pixelSize: Theme.fontSize
                                font.weight: Font.DemiBold }
                            Text { textFormat: Text.PlainText; width: parent.width
                                text: win.mapPopup
                                      ? win.photoCountLabel(
                                            win.mapPopup.count)
                                      : ""
                                color: Theme.muted
                                font.family: Theme.font
                                font.pixelSize: Theme.callout }
                            Row { spacing: 8
                                GlassButton { label: qsTr("View Photos")
                                    primary: true
                                    onClicked: {
                                        var p = win.mapPopup
                                        win.mapPopup = null
                                        if (!p) return
                                        if (p.key !== undefined
                                                && !p.clustered) {
                                            win.placeKey = p.key
                                            win.placeLabel = p.label
                                            win.clearSelection()
                                            Photos.setAlbum(
                                                "place:" + p.key)
                                        } else {
                                            win.placeKey = "cluster"
                                            win.placeLabel = p.label
                                            win.clearSelection()
                                            Photos.setAlbum(
                                                "paths:"
                                                + p.paths.join("\n"))
                                        }
                                        win.rebuildRows() } }
                                GlassButton { label: qsTr("Close")
                                    onClicked: win.mapPopup = null } } } }
                    // Map option toggle + style segmented
                    Rectangle { anchors.top: parent.top
                        anchors.topMargin: 14
                        anchors.horizontalCenter: parent.horizontalCenter
                        width: segRow.implicitWidth + 8; height: 36
                        radius: 18; color: Theme.menuGlass
                        border.width: 1
                        border.color: Theme.hairline
                        Row { id: segRow; anchors.centerIn: parent; spacing: 2
                            Repeater { model: [
                                { label: qsTr("Map"), value: "map" },
                                { label: qsTr("Pins only"), value: "pins" } ]
                                delegate: Rectangle { id: segCell
                                    required property var modelData
                                    width: segText.implicitWidth + 26
                                    height: 28; radius: 14
                                    color: (modelData.value === "map")
                                               === Photos.mapEnabled
                                           ? Theme.capsuleHover
                                           : "transparent"
                                    border.width: segCell.activeFocus ? 2 : 0
                                    border.color: Theme.focusRing
                                    activeFocusOnTab: true
                                    Keys.onSpacePressed: segCell.act()
                                    Keys.onReturnPressed: segCell.act()
                                    Keys.onEnterPressed: segCell.act()
                                    function act() {
                                        Photos.setMapEnabled(
                                            segCell.modelData.value === "map")
                                        mapArea.syncView() }
                                    Accessible.role: Accessible.Button
                                    Accessible.name: modelData.label
                                    Accessible.onPressAction:
                                        Photos.setMapEnabled(
                                            modelData.value === "map")
                                    Text { textFormat: Text.PlainText; id: segText; anchors.centerIn: parent
                                           text: segCell.modelData.label
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.callout
                                           font.weight: Font.DemiBold }
                                    MouseArea { anchors.fill: parent
                                        onClicked: {
                                            Photos.setMapEnabled(
                                                segCell.modelData.value
                                                === "map")
                                            mapArea.syncView() } } } } } }
                    // Zoom + reset pills
                    Column { anchors.right: parent.right
                             anchors.rightMargin: 14
                             anchors.bottom: parent.bottom
                             anchors.bottomMargin: 54; spacing: 8
                        Repeater { model: [
                            { icon: "plus", label: qsTr("Zoom in") },
                            { icon: "minus", label: qsTr("Zoom out") },
                            { icon: "globe", label: qsTr("Reset map") } ]
                            delegate: Rectangle { id: zoomBtn
                                required property var modelData
                                required property int index
                                width: 36; height: 36; radius: 18
                                color: Theme.menuGlass
                                border.width: zoomBtn.activeFocus ? 2 : 1
                                border.color: zoomBtn.activeFocus
                                              ? Theme.focusRing : Theme.hairline
                                activeFocusOnTab: true
                                function act() {
                                    if (index === 0)
                                        win.mapZoomLevel = Math.min(
                                            18, win.mapZoomLevel + 1)
                                    else if (index === 1)
                                        win.mapZoomLevel = Math.max(
                                            2, win.mapZoomLevel - 1)
                                    else win.fitMapToPlaces()
                                    mapArea.syncView() }
                                Keys.onSpacePressed: act()
                                Keys.onReturnPressed: act()
                                Accessible.role: Accessible.Button
                                Accessible.name: modelData.label
                                Accessible.onPressAction: act()
                                GlassIcon { anchors.centerIn: parent
                                    name: zoomBtn.modelData.icon
                                    width: 16; height: 16; color: Theme.text }
                                MouseArea { anchors.fill: parent
                                    onClicked: zoomBtn.act() } } } }
                    // Status / attribution / retry
                    Rectangle { anchors.left: parent.left
                        anchors.leftMargin: 14; anchors.bottom: parent.bottom
                        anchors.bottomMargin: 14
                        width: Math.min(parent.width - 90,
                                        mapNote.implicitWidth + 28)
                        height: 36; radius: 18
                        color: Theme.menuGlass
                        border.width: 1
                        border.color: Theme.hairline
                        Text { textFormat: Text.PlainText; id: mapNote; anchors.centerIn: parent
                               width: parent.width - 24
                               elide: Text.ElideRight
                               text: win.mapPickPath.length > 0
                                   ? qsTr("Click the map to drop the pin for this photo")
                                   : Photos.mapNote.length > 0
                                     ? Photos.mapNote
                                     : Photos.places.length === 0
                                       ? qsTr("No places yet — add a location to a photo, or photos with GPS will be pinned here.")
                                       : qsTr("%1 places · %2 photos with location · © OpenStreetMap contributors")
                                             .arg(Photos.places.length)
                                             .arg(Photos.locatedCount)
                               color: "white"; font.family: Theme.font
                               font.pixelSize: Theme.callout }
                        MouseArea { anchors.fill: parent
                            enabled: Photos.mapNote.length > 0
                                     && Photos.mapEnabled
                            onClicked: Photos.retryMap() } }
                }
                // People list: user-named people/pets with real
                // tagged-photo counts and covers. No recognition:
                // a person exists only because the user made them.
                Flickable { id: peopleFlick
                    visible: !win.current && win.section === "people"
                             && win.personId.length === 0
                             && Photos.people.length > 0
                    anchors.fill: parent
                    anchors.topMargin: gridHeader.visible ? 70 : 10
                    clip: true
                    contentHeight: peopleCol.implicitHeight + 64
                    Column { id: peopleCol
                        x: 20; y: 8; width: gridArea.width - 40
                        spacing: 14
                        Row { width: parent.width; spacing: 12
                            Text { textFormat: Text.PlainText; width: parent.width - 132
                                   anchors.verticalCenter:
                                       parent.verticalCenter
                                   wrapMode: Text.Wrap
                                   color: Theme.muted
                                   font.family: Theme.font
                                   font.pixelSize: Theme.callout
                                   lineHeight: 1.3
                                   text: qsTr("People and pets you name and tag yourself. Photos doesn't recognise faces yet — nothing is scanned or uploaded.") }
                            GlassButton {
                                anchors.verticalCenter:
                                    parent.verticalCenter
                                label: qsTr("Add Person")
                                onClicked: win.openNewPerson([]) } }
                        EmptyState {
                            visible: win.filteredPeople().length === 0
                            icon: "search"; title: qsTr("No matches")
                            detail: qsTr("No person matches “%1”.")
                                        .arg(win.query) }
                        Grid { id: peopleGrid; spacing: 20
                            columns: Math.max(1, Math.floor((gridArea.width - 40) / 208))
                            readonly property real cellW:
                                (gridArea.width - 40
                                 - (columns - 1) * spacing) / columns
                            Repeater { model: win.filteredPeople()
                                delegate: Column { id: personCard
                                    required property var modelData
                                    width: peopleGrid.cellW; spacing: 8
                                    Rectangle { id: personCover
                                                width: parent.width
                                                height: parent.width * 0.745
                                                radius: 12; clip: true
                                                color: Theme.capsule
                                                border.width: personCover.activeFocus ? 1 : 1
                                                border.color: personCover.activeFocus
                                                              ? Theme.focusRing
                                                              : personArea.containsMouse
                                                              ? Theme.muted
                                                              : Theme.hairline
                                                Behavior on border.color {
                                                    ColorAnimation {
                                                        duration: Theme.fadeMs } }
                                                scale: personArea.pressed
                                                       && !Theme.reduceMotion
                                                       ? Theme.pressScale : 1
                                                Behavior on scale {
                                                    NumberAnimation {
                                                        duration: Theme.reduceMotion
                                                                  ? 0 : Theme.pressMs
                                                        easing.type: Easing.OutCubic } }
                                                activeFocusOnTab: true
                                                Accessible.role: Accessible.Button
                                                Accessible.name: personCard.modelData.name
                                                Accessible.onPressAction:
                                                    win.openPerson(personCard.modelData)
                                                Keys.onReturnPressed:
                                                    win.openPerson(personCard.modelData)
                                                Keys.onEnterPressed:
                                                    win.openPerson(personCard.modelData)
                                                Keys.onSpacePressed:
                                                    win.openPerson(personCard.modelData)
                                        Image { anchors.fill: parent
                                            fillMode: Image.PreserveAspectCrop
                                            asynchronous: true
                                            sourceSize.width: 640
                                            source: Theme.fileUrl(personCard.modelData.cover) }
                                        Icon { anchors.centerIn: parent
                                               kind: "people"
                                               visible: !personCard.modelData.cover
                                               width: 34; height: 34
                                               stroke: Theme.muted }
                                        Rectangle { anchors.fill: parent
                                            radius: 12; color: "transparent"
                                            border.width: personCover.activeFocus ? 1 : 1
                                            border.color: personCover.activeFocus
                                                          ? Theme.focusRing
                                                          : personArea.containsMouse
                                                          ? Theme.muted
                                                          : Theme.hairline
                                            Behavior on border.color {
                                                ColorAnimation {
                                                    duration: Theme.fadeMs } } }
                                        MouseArea { id: personArea
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            acceptedButtons:
                                                Qt.LeftButton | Qt.RightButton
                                            onClicked: mouse => {
                                                if (mouse.button
                                                        === Qt.RightButton) {
                                                    personMenu.personId =
                                                        personCard.modelData.id
                                                    personMenu.personName =
                                                        personCard.modelData.name
                                                    personMenu.rebuild()
                                                    var pt = personArea.mapToItem(
                                                        win, mouse.x, mouse.y)
                                                    personMenu.openAt(pt.x, pt.y)
                                                } else {
                                                    win.openPerson(
                                                        personCard.modelData)
                                                }
                                            } }
                                        GlassGroup { pad: 2
                                            anchors.top: parent.top
                                            anchors.right: parent.right
                                            anchors.margins: 8
                                          GlassIconButton { icon: "more"
                                            label: qsTr("Options for %1")
                                                .arg(personCard.modelData.name)
                                            implicitWidth: 30
                                            implicitHeight: 26
                                            onClicked: {
                                                personMenu.personId =
                                                    personCard.modelData.id
                                                personMenu.personName =
                                                    personCard.modelData.name
                                                personMenu.rebuild()
                                                var pt = mapToItem(
                                                    win, 0, height + 6)
                                                personMenu.openAt(pt.x, pt.y)
                                            } } } }
                                    Text { textFormat: Text.PlainText; width: parent.width
                                           elide: Text.ElideRight
                                           text: personCard.modelData.name
                                           color: Theme.text
                                           font.family: Theme.font
                                           font.pixelSize: Theme.fontSize
                                           font.weight: Font.DemiBold }
                                    Text { textFormat: Text.PlainText; width: parent.width
                                           elide: Text.ElideRight
                                           text: (personCard.modelData.count > 0
                                                  ? win.photoCountLabel(
                                                        personCard.modelData.count)
                                                  : qsTr("No photos yet"))
                                               + (personCard.modelData.missingCount > 0
                                                  ? qsTr(" · %1 not in library")
                                                        .arg(personCard.modelData.missingCount)
                                                  : "")
                                           color: Theme.muted
                                           font.family: Theme.font
                                           font.pixelSize: Theme.callout } } } } } }
                Flickable {
                    id: gridFlick
                    visible: !win.current && win.rows.length > 0 && win.section !== "collections" && win.section !== "duplicates" && !win.honestSection && !(win.section === "map" && win.placeKey.length === 0) && !(win.section === "people" && win.personId.length === 0)
                    anchors.fill: parent
                    anchors.topMargin: gridHeader.visible ? 70 : 10
                    clip: true
                    contentHeight: win.rowsHeight + 36
                    Repeater {
                        model: win.rows
                        delegate: Item {
                            id: rowItem
                            required property var modelData
                            x: 20; y: 6 + rowItem.modelData.y
                            width: gridArea.width - 40
                            height: rowItem.modelData.height
                            Item {
                                visible: rowItem.modelData.header.length > 0
                                anchors.fill: parent
                                Text { textFormat: Text.PlainText; id: groupTitle
                                       anchors.left: parent.left
                                       width: Math.min(implicitWidth,
                                           parent.width
                                           - groupCount.implicitWidth - 10)
                                       elide: Text.ElideRight
                                       anchors.bottom: parent.bottom
                                       anchors.bottomMargin: 10
                                       text: rowItem.modelData.header
                                       color: Theme.text; font.family: Theme.font
                                       font.pixelSize: win.browseMode === "years"
                                                       ? Theme.title1 : Theme.title2
                                       font.weight: Font.DemiBold }
                                Text { textFormat: Text.PlainText; id: groupCount
                                       anchors.left: groupTitle.right
                                       anchors.leftMargin: 10
                                       anchors.baseline: groupTitle.baseline
                                       text: win.photoCountLabel(rowItem.modelData.count)
                                       color: Theme.muted; font.family: Theme.font
                                       font.pixelSize: Theme.callout }
                                Rectangle { anchors.left: parent.left
                                            anchors.right: parent.right
                                            anchors.bottom: parent.bottom
                                            anchors.bottomMargin: 2
                                            height: 1; color: Theme.separator }
                            }
                            Row {
                                visible: rowItem.modelData.header.length === 0
                                spacing: 6
                                Repeater {
                                    model: rowItem.modelData.tiles
                                    delegate: Rectangle {
                                        id: tile
                                        required property var modelData
                                        width: tile.modelData.w
                                        height: rowItem.modelData.height
                                        radius: 8; clip: true
                                        color: Theme.capsule
                                        // Keyboard path (was mouse /
                                        // Accessible-press only):
                                        // Space selects like a click,
                                        // Return/Enter opens.
                                        activeFocusOnTab: tile.modelData.item.path === win.selected || (win.selected === "" && win.visibleCache.length > 0 && tile.modelData.item.path === win.visibleCache[0].path)
                                        Keys.onSpacePressed: {
                                            win.anchorPath =
                                                tile.modelData.item.path
                                            win.applySelection(
                                                [tile.modelData.item.path],
                                                tile.modelData.item.path) }
                                        Keys.onReturnPressed:
                                            win.openPhoto(
                                                tile.modelData.item.path)
                                        Keys.onEnterPressed:
                                            win.openPhoto(
                                                tile.modelData.item.path)
                                        Image {
                                            id: tileImgAlt
                                            anchors.fill: parent
                                            fillMode: Image.PreserveAspectCrop
                                            asynchronous: true
                                            sourceSize.width: 640
                                            source: Theme.fileUrl(tile.modelData.item.path)
                                        }
                                        // A file that vanished or
                                        // won't decode reads as a
                                        // broken tile, not a blank.
                                        Icon { anchors.centerIn: parent
                                            kind: "image"
                                            visible: tileImgAlt.status === Image.Error
                                            width: 28; height: 28
                                            stroke: Theme.muted }
                                        Rectangle {
                                            anchors.fill: parent
                                            opacity: tileArea.containsMouse
                                                     || tile.activeFocus
                                                     || win.isSelectedPath(
                                                         tile.modelData.item.path)
                                                     ? 1 : 0
                                            Behavior on opacity { NumberAnimation {
                                                duration: Theme.fadeMs } }
                                            gradient: Gradient {
                                                GradientStop { position: 0.55; color: "transparent" }
                                                GradientStop { position: 1; color: Qt.rgba(0, 0, 0, 0.82) }
                                            }
                                        }
                                        // batch876: photo/album names are
                                        // on-disk file/folder names verbatim
                                        // -- PlainText on every sink in this
                                        // file, never AutoText markup that
                                        // would fetch an <img> URL on open.
                                        Text { textFormat: Text.PlainText;
                                            opacity: tileArea.containsMouse
                                                     || tile.activeFocus
                                                     || win.isSelectedPath(
                                                         tile.modelData.item.path)
                                                     ? 1 : 0
                                            Behavior on opacity { NumberAnimation {
                                                duration: Theme.fadeMs } }
                                            anchors.left: parent.left
                                            anchors.leftMargin: 10
                                            anchors.right: parent.right
                                            anchors.rightMargin: 30
                                            anchors.bottom: parent.bottom
                                            anchors.bottomMargin: 8
                                            text: tile.modelData.item.name
                                            elide: Text.ElideRight
                                            color: "white"
                                            font.family: Theme.font
                                            font.pixelSize: Theme.callout
                                        }
                                        Rectangle {
                                            visible: tile.modelData.item.favourite
                                            anchors.top: parent.top
                                            anchors.right: parent.right
                                            anchors.margins: 8
                                            width: 26; height: 26; radius: 13
                                            color: Qt.rgba(0, 0, 0, 0.42)
                                            Icon { anchors.centerIn: parent
                                                   width: 15; height: 15
                                                   kind: "heart"; filled: true
                                                   stroke: "#ff8a96" }
                                        }
                                        Rectangle { anchors.fill: parent
                                            radius: 8; color: "transparent"
                                            border.width: 2
                                            border.color: Theme.text
                                            opacity: win.isSelectedPath(
                                                tile.modelData.item.path)
                                                ? 1 : 0
                                            Behavior on opacity { NumberAnimation {
                                                duration: Theme.fadeMs } } }
                                        Rectangle { anchors.fill: parent
                                            radius: 8; color: "transparent"
                                            border.width: 2
                                            border.color: Theme.focusRing
                                            opacity: tile.activeFocus
                                                     ? 1 : 0
                                            Behavior on opacity { NumberAnimation {
                                                duration: Theme.fadeMs } } }
                                        // Check badge once more than one
                                        // photo is selected (macOS Photos).
                                        Rectangle {
                                            visible: win.multiSelected
                                                && win.isSelectedPath(
                                                    tile.modelData.item.path)
                                            anchors.top: parent.top
                                            anchors.left: parent.left
                                            anchors.margins: 8
                                            width: 24; height: 24; radius: 12
                                            color: Theme.accent
                                            border.width: 1.5
                                            border.color: "white"
                                            Icon { anchors.centerIn: parent
                                                   width: 14; height: 14
                                                   kind: "check"
                                                   // accentInk, not white:
                                                   // pale accent fill
                                                   // washed the check out.
                                                   stroke: Theme.accentInk } }
                                        Accessible.role: Accessible.ListItem
                                        Accessible.name: tile.modelData.item.name
                                        Accessible.selected:
                                            win.isSelectedPath(
                                                tile.modelData.item.path)
                                        Accessible.description:
                                            win.isSelectedPath(
                                                tile.modelData.item.path)
                                            ? qsTr("Selected") : ""
                                        Accessible.focusable: true
                                        Accessible.onPressAction:
                                            win.openPhoto(
                                                tile.modelData.item.path)
                                        MouseArea {
                                            id: tileArea
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                                            onClicked: mouse => {
                                                if (mouse.button === Qt.MiddleButton) {
                                                    Photos.toggleFavourite(tile.modelData.item.path); return }
                                                win.clickTile(
                                                    tile.modelData.item.path,
                                                    mouse)
                                                if (mouse.button === Qt.RightButton) {
                                                    var p = tile.mapToItem(win, mouse.x, mouse.y)
                                                    tileMenu.path = tile.modelData.item.path
                                                    tileMenu.rebuild()
                                                    tileMenu.openAt(p.x, p.y)
                                                }
                                            }
                                            onDoubleClicked: mouse => {
                                                // Cmd/Shift double-click is
                                                // selection, not opening.
                                                if (!(mouse.modifiers
                                                      & (Qt.ControlModifier
                                                         | Qt.MetaModifier
                                                         | Qt.ShiftModifier)))
                                                    win.openPhoto(
                                                        tile.modelData.item.path)
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // Viewer
                Item {
                    visible: !!win.current
                    anchors.fill: parent
                    Rectangle {
                        anchors.fill: parent
                        anchors.leftMargin: 4; anchors.rightMargin: 4
                        anchors.topMargin: 4; anchors.bottomMargin: 96
                        radius: 14; clip: true
                        color: Theme.capsule
                        TapHandler {
                            acceptedButtons: Qt.LeftButton
                            onDoubleTapped: win.zoomScale =
                                win.zoomScale > 0 ? 0 : 1
                        }
                        TapHandler { id: stageMenuArea
                            acceptedButtons: Qt.RightButton | Qt.MiddleButton
                            onTapped: (eventPoint, button) => {
                                if (button === Qt.MiddleButton) {
                                    Photos.toggleFavourite(win.current); return }
                                var p = stageImg.mapToItem(win,
                                    eventPoint.position.x, eventPoint.position.y)
                                tileMenu.path = win.current
                                tileMenu.rebuild()
                                tileMenu.openAt(p.x, p.y) } }
                        ParallelAnimation {
                            id: imgFade
                            NumberAnimation { target: stageImg; property: "opacity"
                                from: 0.35; to: 1; duration: Theme.fadeMs
                                easing.type: Easing.OutCubic }
                            NumberAnimation { target: stageImg; property: "scale"
                                from: Theme.reduceMotion ? 1 : 0.988; to: 1
                                duration: Theme.springMs
                                easing.type: Easing.OutCubic } }
                        Flickable {
                            id: stage
                            anchors.fill: parent; clip: true
                            contentWidth: Math.max(width, stageImg.width)
                            contentHeight: Math.max(height, stageImg.height)
                            Image {
                                id: stageImg
                                x: Math.max(0, (stage.width - width) / 2)
                                y: Math.max(0, (stage.height - height) / 2)
                                fillMode: Image.PreserveAspectFit
                                asynchronous: true
                                sourceSize.width: win.zoomScale > 0 ? 4096 : 2560
                                source: Theme.fileUrl(win.current)
                                width: win.zoomScale > 0 && win.meta.width
                                    ? win.meta.width * win.zoomScale
                                    : stage.width - 48
                                height: win.zoomScale > 0 && win.meta.height
                                    ? win.meta.height * win.zoomScale
                                    : stage.height - 48
                                // Live Edit preview (batch952 F2):
                                // brightness white/black wash,
                                // contrast grey wash, saturation
                                // grey wash when desaturating --
                                // sliders are never blind again.
                                Rectangle { id: adjPreview
                                    anchors.fill: parent
                                    visible: win.adjDirty
                                    color: win.adjBright >= 0 ? "white" : "black"
                                    opacity: Math.abs(win.adjBright) * 0.45 }
                                Rectangle { anchors.fill: parent
                                    visible: win.adjDirty
                                    color: win.adjContrast >= 0 ? "black" : "white"
                                    opacity: Math.abs(win.adjContrast) * 0.18 }
                                Rectangle { anchors.fill: parent
                                    visible: win.adjDirty && win.adjSaturation < 0
                                    color: "#808080"
                                    opacity: Math.abs(win.adjSaturation) * 0.45 }
                            }
                        }
                        EmptyState { anchors.centerIn: parent
                            visible: stageImg.status === Image.Error
                            icon: "warning"
                            title: qsTr("Couldn't open this photo")
                            detail: qsTr("The file may have moved, or Photos can't decode it. It has not been changed.") }
                        // Floating over the photo: soft shadow
                        // so the capsules lift off bright images,
                        // and disabled when there is nowhere to
                        // step to (single-photo library wrapped
                        // onto itself).
                        Rectangle { anchors.fill: prevGroup
                            anchors.margins: -2; anchors.topMargin: 3
                            anchors.bottomMargin: -5
                            radius: prevGroup.radius + 2
                            color: Theme.shadowSoft
                            opacity: Theme.reduceTransparency ? 0 : 0.55 }
                        GlassGroup { id: prevGroup
                            anchors.left: parent.left
                            anchors.leftMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            GlassIconButton { icon: "chevron-left"
                                label: qsTr("Previous")
                                enabled: win.visibleCache.length > 1
                                onClicked: win.step(-1) } }
                        Rectangle { anchors.fill: nextGroup
                            anchors.margins: -2; anchors.topMargin: 3
                            anchors.bottomMargin: -5
                            radius: nextGroup.radius + 2
                            color: Theme.shadowSoft
                            opacity: Theme.reduceTransparency ? 0 : 0.55 }
                        GlassGroup { id: nextGroup
                            anchors.right: parent.right
                            anchors.rightMargin: 12
                            anchors.verticalCenter: parent.verticalCenter
                            GlassIconButton { icon: "chevron-right"
                                label: qsTr("Next")
                                enabled: win.visibleCache.length > 1
                                onClicked: win.step(1) } }
                        GlassSegmented {
                            label: qsTr("Zoom")
equalWidths: false
                            anchors.bottom: parent.bottom
                            anchors.bottomMargin: 12
                            anchors.horizontalCenter: parent.horizontalCenter
                            options: [{ label: qsTr("Fit"), value: "0" },
                                      { label: "50%", value: "0.5" },
                                      { label: "100%", value: "1" },
                                      { label: "200%", value: "2" }]
                            value: String(win.zoomScale)
                            onChanged: v => win.zoomScale = parseFloat(v) }
                    }
                    // Filmstrip
                    Item {
                        anchors.bottom: parent.bottom
                        width: parent.width; height: 92
                        Flickable {
                            id: stripFlick
                            anchors.fill: parent; clip: true
                            contentWidth: stripRow.implicitWidth + 36
                            Row {
                                id: stripRow
                                x: 20; anchors.verticalCenter: parent.verticalCenter
                                spacing: 6
                                Repeater {
                                    model: win.visibleCache
                                    delegate: Rectangle {
                                        id: thumb
                                        required property var modelData
                                        width: 72; height: 64; radius: 8
                                        clip: true; color: Theme.capsule
                                        activeFocusOnTab: thumb.modelData.path === win.current
                                        Keys.onSpacePressed:
                                            win.openPhoto(thumb.modelData.path)
                                        Keys.onReturnPressed:
                                            win.openPhoto(thumb.modelData.path)
                                        Keys.onEnterPressed:
                                            win.openPhoto(thumb.modelData.path)
                                        border.width: thumb.activeFocus
                                                      || thumb.modelData.path === win.current ? 2 : 1
                                        border.color: thumb.activeFocus
                                                      ? Theme.focusRing
                                                      : thumb.modelData.path === win.current
                                                      ? Theme.text : Theme.hairline
                                        Behavior on border.width {
                                            NumberAnimation {
                                                duration: Theme.fadeMs
                                                easing.type: Easing.OutCubic } }
                                        Behavior on border.color {
                                            ColorAnimation {
                                                duration: Theme.fadeMs } }
                                        opacity: thumb.modelData.path === win.current
                                                 || thumb.activeFocus ? 1
                                                 : (thumbArea.containsMouse ? 0.92 : 0.72)
                                        Behavior on opacity { NumberAnimation {
                                            duration: Theme.fadeMs } }
                                        scale: thumb.modelData.path === win.current
                                               && !Theme.reduceMotion ? 1.04 : 1
                                        Behavior on scale { NumberAnimation {
                                            duration: Theme.reduceMotion
                                                      ? 0 : Theme.fadeMs
                                            easing.type: Easing.OutCubic } }
                                        Image {
                                            anchors.fill: parent
                                            fillMode: Image.PreserveAspectCrop
                                            asynchronous: true
                                            sourceSize.width: 192
                                            source: Theme.fileUrl(thumb.modelData.path)
                                        }
                                        // Ring above the image (the
                                        // thumb rect border is under
                                        // the photo).
                                        Rectangle { anchors.fill: parent
                                            radius: 8; color: "transparent"
                                            border.width: thumb.activeFocus
                                                          || thumb.modelData.path === win.current ? 3 : 1
                                            border.color: thumb.activeFocus
                                                          ? Theme.focusRing
                                                          : thumb.modelData.path === win.current
                                                          ? Theme.text : Theme.hairline
                                            Behavior on border.color {
                                                ColorAnimation {
                                                    duration: Theme.fadeMs } } }
                                        Accessible.role: Accessible.Button
                                        Accessible.name: thumb.modelData.name
                                        Accessible.checkable: true
                                        Accessible.checked:
                                            thumb.modelData.path === win.current
                                        Accessible.focusable: true
                                        Accessible.onPressAction:
                                            win.openPhoto(thumb.modelData.path)
                                        MouseArea {
                                            id: thumbArea
                                            anchors.fill: parent; hoverEnabled: true
                                            acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                                            onClicked: mouse => {
                                                if (mouse.button === Qt.MiddleButton) {
                                                    Photos.toggleFavourite(thumb.modelData.path); return }
                                                if (mouse.button === Qt.RightButton) {
                                                    var p = thumb.mapToItem(win, mouse.x, mouse.y)
                                                    tileMenu.path = thumb.modelData.path
                                                    tileMenu.rebuild()
                                                    tileMenu.openAt(p.x, p.y); return }
                                                win.openPhoto(thumb.modelData.path) }
                                        }
                                    }
                                }
                            }
                        }
                    }
                }
            }

            // Inspector / edit panel: floating grouped panel
            Rectangle { anchors.fill: panel; anchors.margins: -2
                        anchors.topMargin: 4; anchors.bottomMargin: -6
                        radius: Theme.radiusCard + 2
                        color: Theme.shadowSoft
                        visible: panel.visible
                        opacity: panel.opacity
                                 * (Theme.reduceTransparency ? 0 : 0.55)
                        // Follow the panel's slide-in.
                        transform: Translate {
                            x: win.panel.length > 0
                               || Theme.reduceMotion ? 0 : 24
                            Behavior on x { NumberAnimation {
                                duration: Theme.springMs
                                easing.type: Easing.OutCubic } } } }
            GlassPanel {
                id: panel
                visible: opacity > 0.01
                opacity: win.panel.length > 0 ? 1 : 0
                Behavior on opacity { NumberAnimation {
                    duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
                transform: Translate {
                    x: win.panel.length > 0 || Theme.reduceMotion ? 0 : 24
                    Behavior on x { NumberAnimation {
                        duration: Theme.springMs
                        easing.type: Easing.OutCubic } } }
                anchors.top: toolbar.bottom; anchors.bottom: parent.bottom
                anchors.bottomMargin: 8
                anchors.right: parent.right; anchors.rightMargin: 8
                width: 288; radius: 14; color: Theme.grouped
                border.width: Theme.hairlineWidth; border.color: Theme.panelHairline
                Flickable { id: panelFlick
                    anchors.fill: parent; clip: true
                    contentHeight: panelCol.implicitHeight + 32
                    Column {
                        id: panelCol
                        width: parent.width - 32; x: 16; y: 16; spacing: 14
                        Item { width: parent.width; height: 28
                            Text { textFormat: Text.PlainText;
                                anchors.left: parent.left
                                anchors.verticalCenter: parent.verticalCenter
                                text: win.panel === "edit" ? qsTr("Edit")
                                      : win.panel === "livetext"
                                        ? qsTr("Live Text") : qsTr("Info")
                                color: Theme.text; font.family: Theme.font
                                font.pixelSize: Theme.title3
                                font.weight: Font.DemiBold
                            }
                            IconBtn { kind: "x"; label: qsTr("Close panel")
                                      anchors.right: parent.right
                                      anchors.verticalCenter: parent.verticalCenter
                                      onClicked: win.panel = "" }
                        }
                        // Info
                        Column {
                            visible: win.panel === "info"
                            width: parent.width; spacing: 12
                            Rectangle {
                                width: parent.width; height: 150; radius: 12
                                clip: true; color: Theme.capsule
                                Image {
                                    anchors.fill: parent; anchors.margins: 6
                                    fillMode: Image.PreserveAspectFit
                                    asynchronous: true
                                    sourceSize.width: 640
                                    source: Theme.fileUrl(win.current || win.selected)
                                }
                                Text { textFormat: Text.PlainText;
                                    anchors.centerIn: parent; width: parent.width - 32
                                    visible: !win.current && !win.selected
                                    wrapMode: Text.Wrap
                                    horizontalAlignment: Text.AlignHCenter
                                    text: qsTr("Select a photo to see its details.")
                                    color: Theme.muted; font.family: Theme.font
                                    font.pixelSize: Theme.callout
                                }
                            }
                            GlassPanel {
                                width: parent.width; radius: 14
                                color: Theme.capsule
                                border.width: Theme.hairlineWidth; border.color: Theme.panelHairline
                                implicitHeight: infoCol.implicitHeight
                                Column { id: infoCol; width: parent.width
                                    InfoRow { label: qsTr("Name")
                                              value: win.meta.name || "—" }
                                    InfoRow { label: qsTr("Dimensions")
                                              value: win.meta.width
                                                  ? qsTr("%1 × %2 px").arg(win.meta.width).arg(win.meta.height)
                                                  : "—" }
                                    InfoRow { label: qsTr("Megapixels")
                                              value: win.meta.megapixels || "—" }
                                    InfoRow { label: qsTr("Format")
                                              value: win.meta.format || "—" }
                                    InfoRow { label: qsTr("Size")
                                              value: win.meta.sizeKb !== undefined
                                                  ? win.formatSizeKb(win.meta.sizeKb) : "—" }
                                    InfoRow { label: qsTr("Captured")
                                              visible: win.meta.capturedSource === "exif"
                                              value: win.meta.captured || "—" }
                                    InfoRow { label: qsTr("Modified")
                                              value: win.meta.modified || "—" }
                                    InfoRow { label: qsTr("Folder"); last: true
                                              value: win.meta.folder || "—" }
                                }
                            }
                            // Camera (EXIF): rows only for tags the
                            // file really carries; nothing invented.
                            Text { textFormat: Text.PlainText;
                                visible: !!(win.current || win.selected)
                                text: qsTr("Camera")
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.subhead
                                font.weight: Font.DemiBold
                            }
                            GlassPanel {
                                visible: !!win.meta.hasExif
                                width: parent.width; radius: 14
                                color: Theme.capsule
                                border.width: Theme.hairlineWidth; border.color: Theme.panelHairline
                                implicitHeight: exifCol.implicitHeight
                                Column { id: exifCol; width: parent.width
                                    Repeater { id: exifRepeater
                                        model: win.exifRows()
                                        delegate: InfoRow {
                                            required property var modelData
                                            required property int index
                                            label: modelData.label
                                            value: modelData.value
                                            last: index === exifRepeater.count - 1
                                        }
                                    }
                                }
                            }
                            Text { textFormat: Text.PlainText;
                                visible: !!(win.current || win.selected)
                                         && !win.meta.hasExif
                                width: parent.width; wrapMode: Text.Wrap
                                text: qsTr("No camera (EXIF) details in this file.")
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.subhead; lineHeight: 1.3
                            }
                            // Location: EXIF GPS or user-added.
                            Text { textFormat: Text.PlainText;
                                visible: !!(win.current || win.selected)
                                text: qsTr("Location")
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.subhead
                                font.weight: Font.DemiBold
                            }
                            Text { textFormat: Text.PlainText;
                                visible: !!(win.current || win.selected)
                                width: parent.width; wrapMode: Text.Wrap
                                text: win.meta.location
                                      && win.meta.location.label
                                      ? win.meta.location.label
                                        + (win.meta.location.source
                                               === "user"
                                           ? qsTr(" (added by you)")
                                           : qsTr(" (from photo GPS)"))
                                      : qsTr("No location for this photo yet.")
                                color: Theme.text; font.family: Theme.font
                                font.pixelSize: Theme.fontSize
                                lineHeight: 1.3
                            }
                            Row { spacing: 8
                                visible: !!(win.current || win.selected)
                                GlassButton {
                                    visible: !!(win.meta.location
                                                && win.meta.location.label)
                                    label: qsTr("Show on Map")
                                    primary: true
                                    onClicked: win.showOnMap(
                                        win.meta.location.latitude,
                                        win.meta.location.longitude) }
                                GlassButton {
                                    label: win.meta.location
                                           && win.meta.location.label
                                           ? qsTr("Edit Location…")
                                           : qsTr("Add Location…")
                                    onClicked: {
                                        win.locationPath =
                                            win.current || win.selected
                                        locationSheet.open() } }
                                GlassButton {
                                    visible: !!(win.meta.location
                                        && win.meta.location.source
                                               === "user")
                                    label: qsTr("Remove")
                                    onClicked: {
                                        Photos.clearPhotoLocation(
                                            win.current
                                            || win.selected)
                                        win.meta = Photos.metadata(
                                            win.current
                                            || win.selected) } } }
                            // People: manual tags on this photo.
                            // Chips untag; Add opens the person
                            // sheet (existing people + new name).
                            Text { textFormat: Text.PlainText;
                                visible: !!(win.current || win.selected)
                                text: qsTr("People")
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.subhead
                                font.weight: Font.DemiBold
                            }
                            Flow {
                                visible: !!(win.current || win.selected)
                                         && (win.meta.people || []).length > 0
                                width: parent.width; spacing: 6
                                Repeater {
                                    model: win.meta.people || []
                                    delegate: Rectangle {
                                        id: personChip
                                        required property var modelData
                                        height: 26; radius: 13
                                        // Cap at panel width: a long
                                        // name elides, never overflows.
                                        width: Math.min(
                                            chipName.implicitWidth + 40,
                                            panelCol.width)
                                        color: Theme.capsule
                                        border.width: personChip.activeFocus
                                                      ? 1 : 1
                                        border.color: personChip.activeFocus
                                                      ? Theme.focusRing
                                                      : Theme.hairline
                                        // Whole chip untags: it must be
                                        // reachable without a mouse too.
                                        activeFocusOnTab: true
                                        Keys.onSpacePressed: personChip.remove()
                                        Keys.onReturnPressed: personChip.remove()
                                        Keys.onEnterPressed: personChip.remove()
                                        function remove() {
                                            Photos.untagPeople(
                                                [win.current || win.selected],
                                                personChip.modelData.id) }
                                        Accessible.role: Accessible.Button
                                        Accessible.name: qsTr(
                                            "Remove %1 from this photo")
                                            .arg(personChip.modelData.name)
                                        Accessible.onPressAction:
                                            personChip.remove()
                                        Text { textFormat: Text.PlainText; id: chipName
                                               anchors.left: parent.left
                                               anchors.leftMargin: 11
                                               anchors.right: parent.right
                                               anchors.rightMargin: 29
                                               elide: Text.ElideRight
                                               anchors.verticalCenter:
                                                   parent.verticalCenter
                                               text: personChip.modelData.name
                                               color: Theme.text
                                               font.family: Theme.font
                                               font.pixelSize: Theme.fontSize }
                                        GlassIcon { anchors.right: parent.right
                                               anchors.rightMargin: 10
                                               anchors.verticalCenter:
                                                   parent.verticalCenter
                                               name: "x"; width: 12; height: 12
                                               color: Theme.muted }
                                        MouseArea { anchors.fill: parent
                                            onClicked: personChip.remove() } }
                                }
                            }
                            Text { textFormat: Text.PlainText;
                                visible: !!(win.current || win.selected)
                                         && (win.meta.people || []).length === 0
                                width: parent.width; wrapMode: Text.Wrap
                                text: qsTr("No one tagged in this photo.")
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.subhead; lineHeight: 1.3
                            }
                            GlassButton {
                                visible: !!(win.current || win.selected)
                                label: qsTr("Add to Person…")
                                onClicked: win.openNewPerson(
                                    [win.current || win.selected]) }
                            Text { textFormat: Text.PlainText;
                                visible: !!(win.current || win.selected)
                                width: parent.width; wrapMode: Text.Wrap
                                text: qsTr("Tags are yours — Photos doesn't recognise faces yet.")
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.subhead; lineHeight: 1.3
                            }
                        }
                        // Edit
                        Column {
                            visible: win.panel === "edit" && !!win.current
                            width: parent.width; spacing: 14
                            Repeater {
                                model: [
                                    { label: qsTr("Brightness"), key: "bright" },
                                    { label: qsTr("Contrast"), key: "contrast" },
                                    { label: qsTr("Saturation"), key: "sat" }
                                ]
                                delegate: Column {
                                    id: adjRow
                                    required property var modelData
                                    width: panelCol.width; spacing: 2
                                    Item { width: parent.width; height: 18
                                        Text { textFormat: Text.PlainText; text: adjRow.modelData.label
                                               anchors.left: parent.left
                                               anchors.verticalCenter: parent.verticalCenter
                                               color: Theme.text
                                               font.family: Theme.font
                                               font.pixelSize: Theme.fontSize }
                                        Text { textFormat: Text.PlainText;
                                               anchors.right: parent.right
                                               anchors.verticalCenter: parent.verticalCenter
                                            text: Math.round((adjRow.modelData.key === "bright" ? win.adjBright
                                                : adjRow.modelData.key === "contrast" ? win.adjContrast
                                                : win.adjSaturation) * 100)
                                            color: Theme.muted
                                            font.family: Theme.font
                                            font.pixelSize: Theme.callout
                                        }
                                    }
                                    GlassSlider {
                                        width: parent.width; from: -1; to: 1
                                        percentMode: "value"
                                        label: adjRow.modelData.label
                                        defaultValue: 0
                                        value: adjRow.modelData.key === "bright" ? win.adjBright
                                             : adjRow.modelData.key === "contrast" ? win.adjContrast
                                             : win.adjSaturation
                                        onMoved: value => {
                                            if (adjRow.modelData.key === "bright") win.adjBright = value
                                            else if (adjRow.modelData.key === "contrast") win.adjContrast = value
                                            else win.adjSaturation = value
                                        }
                                    }
                                }
                            }
                            Row { spacing: 8
                                GlassButton {
                                    label: qsTr("Apply adjustments")
                                    primary: true
                                    enabled: win.adjBright !== 0
                                             || win.adjContrast !== 0
                                             || win.adjSaturation !== 0
                                    onClicked: {
                                        var dest = Photos.adjustCopy(
                                            win.current,
                                            Math.round(win.adjBright * 100),
                                            Math.round(win.adjContrast * 100),
                                            Math.round(win.adjSaturation * 100))
                                        if (dest) win.openPhotoNow(dest)
                                    }
                                }
                                GlassButton {
                                    label: qsTr("Reset")
                                    enabled: win.adjBright !== 0
                                             || win.adjContrast !== 0
                                             || win.adjSaturation !== 0
                                    onClicked: { win.adjBright = 0
                                                 win.adjContrast = 0
                                                 win.adjSaturation = 0 }
                                } }
                            Rectangle { width: parent.width; height: 1
                                        color: Theme.separator }
                            Text { textFormat: Text.PlainText; text: qsTr("Rotate and Flip"); color: Theme.muted
                                   font.family: Theme.font; font.pixelSize: Theme.subhead
                                   font.weight: Font.DemiBold }
                            Row { spacing: 6
                                GlassButton { label: qsTr("Left")
                                              width: (panelCol.width - 6) / 2
                                              onClicked: win.edit("rotate-left") }
                                GlassButton { label: qsTr("Right")
                                              width: (panelCol.width - 6) / 2
                                              onClicked: win.edit("rotate-right") }
                            }
                            Row { spacing: 6
                                GlassButton { label: qsTr("Flip Horizontal")
                                              width: (panelCol.width - 6) / 2
                                              onClicked: win.edit("flip-horizontal") }
                                GlassButton { label: qsTr("Flip Vertical")
                                              width: (panelCol.width - 6) / 2
                                              onClicked: win.edit("flip-vertical") }
                            }
                            Text { textFormat: Text.PlainText; text: qsTr("Crop"); color: Theme.muted
                                   font.family: Theme.font; font.pixelSize: Theme.subhead
                                   font.weight: Font.DemiBold }
                            GlassSegmented {
                                label: qsTr("Crop")
width: panelCol.width
                                options: [{ label: qsTr("Square"), value: "centre-square" },
                                          { label: "4:3", value: "crop-4x3" },
                                          { label: "3:2", value: "crop-3x2" },
                                          { label: "16:9", value: "crop-16x9" }]
                                value: ""
                                onChanged: v => win.edit(v) }
                            Rectangle { width: parent.width; height: 1
                                        color: Theme.separator }
                            GlassButton {
                                label: qsTr("Move to Trash"); danger: true
                                onClicked: win.askTrash([], win.current)
                            }
                            Text { textFormat: Text.PlainText;
                                width: parent.width; wrapMode: Text.Wrap
                                text: qsTr("Edits save as a new copy. The original is never changed.")
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.subhead; lineHeight: 1.3
                            }
                        }
                        // Live Text: real tesseract OCR of the
                        // current photo. Selectable text, Copy
                        // (selection or all), Cancel while running,
                        // verbatim errors (missing tesseract names
                        // the install fix). Hidden entirely when
                        // the shared pref is off.
                        Column {
                            visible: win.panel === "livetext" && !!win.current
                            width: parent.width; spacing: 12
                            Text { textFormat: Text.PlainText;
                                width: parent.width; elide: Text.ElideRight
                                text: win.meta.name || ""
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.subhead
                            }
                            Text { textFormat: Text.PlainText;
                                visible: Photos.liveTextBusy
                                width: parent.width; wrapMode: Text.Wrap
                                text: qsTr("Recognising text…")
                                color: Theme.text; font.family: Theme.font
                                font.pixelSize: Theme.fontSize
                            }
                            Text { textFormat: Text.PlainText;
                                visible: Photos.liveTextState === "error"
                                width: parent.width; wrapMode: Text.Wrap
                                text: Photos.liveTextError
                                color: Theme.dangerText; font.family: Theme.font
                                font.pixelSize: Theme.fontSize
                                lineHeight: 1.3
                            }
                            GlassPanel {
                                visible: Photos.liveTextState === "done"
                                         && Photos.liveTextText.length > 0
                                width: parent.width; radius: 14
                                color: Theme.capsule
                                border.width: Theme.hairlineWidth; border.color: Theme.panelHairline
                                implicitHeight: liveTextFlick.height
                                Flickable {
                                    id: liveTextFlick
                                    width: parent.width
                                    height: Math.min(
                                        liveTextEdit.implicitHeight + 24, 340)
                                    contentHeight: liveTextEdit.height + 24
                                    clip: true
                                    boundsBehavior: Flickable.StopAtBounds
                                    TextEdit { textFormat: TextEdit.PlainText
                                        id: liveTextEdit
                                        x: 12; y: 12
                                        width: liveTextFlick.width - 24
                                        readOnly: true
                                        selectByMouse: true
                                        wrapMode: TextEdit.Wrap
                                        text: Photos.liveTextText
                                        color: Theme.text
                                        selectionColor: Theme.accent
                                        // Ink, not white: pale accents
                                        // (yellow/teal) wash white out.
                                        selectedTextColor: Theme.accentInk
                                        font.family: Theme.font
                                        font.pixelSize: Theme.fontSize
                                        Accessible.role: Accessible.EditableText
                                        Accessible.name: qsTr("Recognised text")
                                    }
                                }
                            }
                            Text { textFormat: Text.PlainText;
                                visible: Photos.liveTextState === "done"
                                         && Photos.liveTextText.length === 0
                                width: parent.width; wrapMode: Text.Wrap
                                text: qsTr("No text found in this photo.")
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.fontSize
                                lineHeight: 1.3
                            }
                            Text { textFormat: Text.PlainText;
                                visible: Photos.liveTextDetail.length > 0
                                width: parent.width; wrapMode: Text.Wrap
                                text: Photos.liveTextDetail
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.subhead
                                lineHeight: 1.3
                            }
                            Row { spacing: 8
                                GlassButton {
                                    label: win.liveTextCopied
                                           ? qsTr("Copied")
                                           : qsTr("Copy Text")
                                    primary: true
                                    visible: Photos.liveTextState === "done"
                                             && Photos.liveTextText.length > 0
                                    onClicked: {
                                        var t = liveTextEdit.selectedText.length > 0
                                                ? liveTextEdit.selectedText
                                                : Photos.liveTextText
                                        if (Photos.copyText(t)) {
                                            win.liveTextCopied = true
                                            liveTextCopiedTimer.restart()
                                        }
                                    }
                                }
                                GlassButton {
                                    label: qsTr("Cancel")
                                    visible: Photos.liveTextBusy
                                    onClicked: Photos.cancelLiveText()
                                }
                                GlassButton {
                                    label: Photos.liveTextState === "error"
                                           ? qsTr("Try Again")
                                           : qsTr("Recognise Again")
                                    visible: Photos.liveTextState === "error"
                                             || Photos.liveTextState === "done"
                                             || Photos.liveTextState === "idle"
                                    onClicked: Photos.recogniseLiveText(
                                                   win.current)
                                }
                            }
                            Text { textFormat: Text.PlainText;
                                width: parent.width; wrapMode: Text.Wrap
                                text: qsTr("Select part of the text to copy just that, or Copy Text for all of it. Recognition runs on this computer; the photo never leaves it.")
                                color: Theme.muted; font.family: Theme.font
                                font.pixelSize: Theme.subhead
                                lineHeight: 1.3
                            }
                        }
                    }
                }
            }


    // ---- menus, sheet, dialog ---------------------------------------
    GlassContextMenu {
        id: tileMenu
        property string path: ""
        function rebuild() {
            // Right-click inside a multi-selection: batch labels
            // with the real count; Open/Live Text/Reveal stay
            // about the clicked photo and say so by staying singular.
            var multi = win.multiSelected
                        && win.isSelectedPath(tileMenu.path)
            var n = win.selectedPaths.length
            var items = [
                { label: qsTr("Open"), id: "open", shortcut: "Return" },
                { label: multi
                         ? (win.selectionAllFavourite
                            ? qsTr("Unfavourite %1 Photos").arg(n)
                            : qsTr("Favourite %1 Photos").arg(n))
                         : qsTr("Favourite"), id: "fav" }
            ]
            // Same gate as the toolbar: off pref, no entry at all.
            if (Photos.liveTextEnabled)
                items[items.length] = { label: qsTr("Live Text"),
                                        id: "livetext" }
            items[items.length] = { separator: true }
            var albums = Photos.albums
            for (var i = 0; i < albums.length; i++)
                if (albums[i].path.indexOf("/") === 0)
                    items.push({ label: multi
                                     ? qsTr("Add %1 Photos to \u201c%2\u201d")
                                           .arg(n).arg(albums[i].name)
                                     : qsTr("Add to \u201c%1\u201d")
                                           .arg(albums[i].name),
                                 id: "album:" + albums[i].path })
            // People: manual tags. Single photo toggles (checked
            // = tagged); a multi-selection always adds, labelled
            // with the real count like albums above.
            var people = Photos.people
            var taggedIds = []
            if (!multi) {
                var inPhoto = Photos.peopleForPhoto(tileMenu.path)
                for (var p = 0; p < inPhoto.length; p++)
                    taggedIds.push(inPhoto[p].id)
            }
            for (var j = 0; j < people.length; j++) {
                var tagged = taggedIds.indexOf(people[j].id) >= 0
                items.push({ label: multi
                                 ? qsTr("Add %1 Photos to “%2”")
                                       .arg(n).arg(people[j].name)
                                 : tagged
                                 ? qsTr("Remove from “%1”")
                                       .arg(people[j].name)
                                 : qsTr("Add to “%1”").arg(people[j].name),
                             id: "person:" + people[j].id,
                             checked: tagged })
            }
            items.push({ label: qsTr("New Person…"), id: "newperson" })
            // Cover choice, from inside that person's grid: the
            // card shows this photo instead of the first tag.
            if (!multi && win.section === "people"
                    && win.personId.length > 0) {
                var card = win.currentPersonCard()
                if (card) {
                    var isCover = card.coverChosen
                                  && card.cover === tileMenu.path
                    items.push({
                        label: isCover
                            ? qsTr("Clear Cover Photo")
                            : qsTr("Use as Cover Photo for “%1”")
                                  .arg(card.name),
                        id: "personcover", checked: isCover })
                }
            }
            items.push({ separator: true })
            items.push({ label: qsTr("Show in Folder"), id: "reveal" })
            items.push({ label: multi
                             ? qsTr("Move %1 Photos to Trash").arg(n)
                             : qsTr("Move to Trash"), id: "trash",
                         danger: true, shortcut: "Ctrl+Delete" })
            tileMenu.model = items
        }
        onTriggered: (index, id) => {
            if (id === "open") win.openPhoto(tileMenu.path)
            else if (id === "livetext") {
                win.openPhoto(tileMenu.path)
                win.openLiveText()
            }
            else if (id === "fav") {
                if (win.multiSelected
                        && win.isSelectedPath(tileMenu.path))
                    Photos.setFavourites(win.selectedPaths,
                                         !win.selectionAllFavourite)
                else
                    Photos.toggleFavourite(tileMenu.path)
            }
            else if (id.indexOf("album:") === 0) {
                if (win.multiSelected
                        && win.isSelectedPath(tileMenu.path))
                    Photos.copyManyToAlbum(win.selectedPaths,
                                           id.substring(6))
                else
                    Photos.copyToAlbum(tileMenu.path, id.substring(6))
            }
            else if (id.indexOf("person:") === 0) {
                var personId = id.substring(7)
                if (win.multiSelected
                        && win.isSelectedPath(tileMenu.path)) {
                    Photos.tagPeople(win.selectedPaths, personId)
                } else {
                    var inPhoto = Photos.peopleForPhoto(tileMenu.path)
                    var tagged = false
                    for (var i = 0; i < inPhoto.length; i++)
                        if (inPhoto[i].id === personId) tagged = true
                    if (tagged)
                        Photos.untagPeople([tileMenu.path], personId)
                    else
                        Photos.tagPeople([tileMenu.path], personId)
                }
            }
            else if (id === "personcover") {
                var card2 = win.currentPersonCard()
                if (card2)
                    Photos.setPersonCover(
                        card2.id,
                        card2.coverChosen
                            && card2.cover === tileMenu.path
                            ? "" : tileMenu.path)
            }
            else if (id === "newperson") {
                win.openNewPerson(win.multiSelected
                        && win.isSelectedPath(tileMenu.path)
                    ? win.selectedPaths.slice() : [tileMenu.path])
            }
            else if (id === "reveal") Photos.revealInFolder(tileMenu.path)
            else if (id === "trash") {
                if (win.multiSelected
                        && win.isSelectedPath(tileMenu.path)) {
                    win.trashSelection()
                } else {
                    win.askTrash([], tileMenu.path)
                }
            }
        }
    }
    Timer { id: albumFieldFocus; interval: 60
            onTriggered: if (albumNameField.children.length > 0)
                             albumNameField.children[0].forceActiveFocus() }
    GlassSheet {
        id: locationSheet
        title: qsTr("Add Location")
        sheetHeight: 520
        Column { width: parent.width; spacing: 12
            Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                   text: qsTr("Search for a place, or drop a pin on the map. The location is saved with this photo in Photos and shows on the Map.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.fontSize; lineHeight: 1.3 }
            Row { width: parent.width; spacing: 8
                GlassTextField { id: placeSearchField
                                 width: parent.width - 108
                                 placeholder: qsTr("Search place — e.g. Pune")
                                 onAccepted: Photos.searchPlaces(text) }
                GlassButton { label: qsTr("Search")
                              primary: true
                              enabled: placeSearchField.text.trim().length > 0
                              onClicked: Photos.searchPlaces(
                                             placeSearchField.text) } }
            Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                   visible: Photos.placeSearchState === "searching"
                            || Photos.placeSearchState === "error"
                            || Photos.placeSearchState === "empty"
                   text: Photos.placeSearchState === "searching"
                         ? qsTr("Searching…")
                         : Photos.placeSearchState === "error"
                           ? qsTr("Place search couldn't be loaded — you may be offline. Drop a pin instead.")
                           : qsTr("No places found for that search.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout; lineHeight: 1.3 }
            Column { width: parent.width; spacing: 6
                Repeater { model: Photos.placeResults
                    delegate: GlassButton { id: placeBtn
                        required property var modelData
                        width: parent.width
                        label: placeBtn.modelData.label
                        onClicked: {
                            if (Photos.setPhotoLocation(
                                    win.locationPath,
                                    placeBtn.modelData.latitude,
                                    placeBtn.modelData.longitude,
                                    placeBtn.modelData.label)) {
                                locationSheet.close()
                                if (win.current || win.selected)
                                    win.meta = Photos.metadata(
                                        win.current || win.selected)
                                win.showOnMap(
                                    placeBtn.modelData.latitude,
                                    placeBtn.modelData.longitude) } } } } }
            GlassButton { label: qsTr("Drop a Pin on the Map…")
                          width: parent.width
                          onClicked: {
                              win.mapPickPath = win.locationPath
                              locationSheet.close()
                              if (!Photos.mapEnabled)
                                  Photos.setMapEnabled(true)
                              win.setSection("map", "") } }
            Row { anchors.right: parent.right; spacing: 8
                GlassButton { label: qsTr("Cancel")
                              onClicked: locationSheet.close() } }
        }
    }
    GlassSheet {
        id: newAlbumSheet
        title: win.albumSheetMode === "rename" ? qsTr("Rename Album") : qsTr("New Album")
        sheetHeight: 240
        Column { width: parent.width; spacing: 12
            Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                   text: qsTr("Creates a folder in Pictures. Move photos into it and they appear in this album.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.fontSize; lineHeight: 1.3 }
            GlassTextField { id: albumNameField; width: parent.width
                             placeholder: qsTr("Album name")
                             onAccepted: if (createAlbumBtn.enabled)
                                             createAlbumBtn.clicked() }
            Text { textFormat: Text.PlainText; height: 16; width: parent.width; elide: Text.ElideRight
                   text: Photos.status.indexOf("photos") >= 0 ? ""
                         : Photos.status
                   color: Theme.dangerText; font.family: Theme.font
                   font.pixelSize: Theme.callout }
            Row { anchors.right: parent.right; spacing: 8
                GlassButton { label: qsTr("Cancel")
                              onClicked: newAlbumSheet.close() }
                GlassButton { id: createAlbumBtn; label: win.albumSheetMode === "rename" ? qsTr("Rename") : qsTr("Create")
                              primary: true
                              enabled: albumNameField.text.trim().length > 0
                                       && albumNameField.text.trim()
                                              .charAt(0) !== "." 
                              onClicked: {
                                  var albumPath = win.albumSheetMode === "rename" ? Photos.renameAlbum(win.renameAlbumPath, albumNameField.text) : Photos.createAlbum(albumNameField.text)
                                  if (albumPath) {
                                      albumNameField.text = ""
                                      newAlbumSheet.close()
                                      win.setSection("album", albumPath)
                                  }
                              } }
            }
        }
    }
    GlassContextMenu {
        id: personMenu
        property string personId: ""
        property string personName: ""
        function rebuild() {
            var items = [
                { label: qsTr("Open"), id: "open", shortcut: "Return" },
                { label: qsTr("Rename…"), id: "rename" }
            ]
            // Same person named twice: fold this one into another.
            if (Photos.people.length > 1)
                items[items.length] = { label: qsTr("Merge into…"),
                                        id: "merge" }
            var card = personMenu.card()
            if (card && card.coverChosen)
                items[items.length] = { label: qsTr("Clear Cover Photo"),
                                        id: "clearcover" }
            items[items.length] = { separator: true }
            items[items.length] = { label: qsTr("Remove Person…"),
                                    id: "remove", danger: true }
            personMenu.model = items
        }
        function card() {
            for (var i = 0; i < Photos.people.length; i++)
                if (Photos.people[i].id === personMenu.personId)
                    return Photos.people[i]
            return null
        }
        onTriggered: (index, id) => {
            var card = personMenu.card()
            if (!card) return
            if (id === "open") win.openPerson(card)
            else if (id === "rename") win.openRenamePerson(card)
            else if (id === "merge") win.openMergePerson(card)
            else if (id === "clearcover")
                Photos.setPersonCover(card.id, "")
            else if (id === "remove") win.askRemovePerson(card)
        }
    }
    Timer { id: personFieldFocus; interval: 60
            onTriggered: if (personNameField.children.length > 0)
                             personNameField.children[0].forceActiveFocus() }
    GlassSheet {
        id: personSheet
        title: win.personSheetMode === "rename" ? qsTr("Rename Person")
               : win.pendingTagPaths.length > 0 ? qsTr("Add to Person")
               : qsTr("New Person")
        sheetHeight: win.personSheetMode === "create"
                     && win.pendingTagPaths.length > 0
                     && Photos.people.length > 0 ? 430 : 300
        onCancelled: win.pendingTagPaths = []
        Column { width: parent.width; spacing: 12
            Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                   text: win.personSheetMode === "rename"
                       ? qsTr("Renames this person everywhere. Their photo tags stay as they are.")
                       : qsTr("Name a person or pet, then tag their photos yourself. Photos doesn't recognise faces yet — nothing is scanned or uploaded.")
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.fontSize; lineHeight: 1.3 }
            GlassTextField { id: personNameField; width: parent.width
                             placeholder: qsTr("Name")
                             onAccepted: if (personSheetBtn.enabled)
                                             personSheetBtn.clicked() }
            Text { textFormat: Text.PlainText; height: 16; width: parent.width; elide: Text.ElideRight
                   text: win.personSheetError
                   color: Theme.dangerText; font.family: Theme.font
                   font.pixelSize: Theme.callout }
            Column { width: parent.width; spacing: 8
                visible: win.personSheetMode === "create"
                         && win.pendingTagPaths.length > 0
                         && Photos.people.length > 0
                Text { textFormat: Text.PlainText; text: qsTr("Or add to:")
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.subhead
                       font.weight: Font.DemiBold }
                Flickable { id: personPickFlick; width: parent.width
                            height: Math.min(Photos.people.length * 38, 152)
                            clip: true
                            contentHeight: personPickCol.implicitHeight
                    Column { id: personPickCol; width: parent.width
                             spacing: 6
                        Repeater { model: Photos.people
                            delegate: GlassButton {
                                id: personPick
                                required property var modelData
                                width: personPickCol.width
                                label: personPick.modelData.name
                                    + qsTr(" · ")
                                    + win.photoCountLabel(
                                          personPick.modelData.count)
                                onClicked: {
                                    Photos.tagPeople(
                                        win.pendingTagPaths,
                                        personPick.modelData.id)
                                    win.pendingTagPaths = []
                                    personSheet.close()
                                } } } } } }
            Row { anchors.right: parent.right; spacing: 8
                GlassButton { label: qsTr("Cancel")
                              onClicked: { personSheet.cancel() } }
                GlassButton { id: personSheetBtn
                              label: win.personSheetMode === "rename"
                                     ? qsTr("Save") : qsTr("Create")
                              primary: true
                              enabled: personNameField.text.trim().length > 0
                                       && personNameField.text.trim().length <= 80
                                       && !win.personNameTaken(
                                              personNameField.text,
                                              win.renamePersonId)
                              onClicked: {
                                  if (win.personSheetMode === "rename") {
                                      if (Photos.renamePerson(
                                              win.renamePersonId,
                                              personNameField.text)) {
                                          personSheet.close()
                                      } else {
                                          win.personSheetError =
                                              Photos.status
                                      }
                                      return
                                  }
                                  var id = Photos.createPerson(
                                      personNameField.text)
                                  if (!id) {
                                      win.personSheetError = Photos.status
                                      return
                                  }
                                  var pending = win.pendingTagPaths
                                  win.pendingTagPaths = []
                                  personSheet.close()
                                  if (pending.length > 0) {
                                      Photos.tagPeople(pending, id)
                                  } else if (win.section === "people"
                                             && win.personId.length === 0) {
                                      // Made from the People list:
                                      // open them so the empty
                                      // state can explain tagging.
                                      for (var i = 0;
                                           i < Photos.people.length; i++)
                                          if (Photos.people[i].id === id)
                                              win.openPerson(
                                                  Photos.people[i])
                                  }
                              } } }
        }
    }
    GlassSheet {
        id: mergePersonSheet
        title: qsTr("Merge Person")
        sheetHeight: 380
        Column { width: parent.width; spacing: 12
            Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                   text: qsTr("Merge “%1” into which person? Their tags move over, “%1” is removed from People, and the photos themselves stay in your library.")
                             .arg(win.mergePersonName)
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.fontSize; lineHeight: 1.3 }
            Flickable { id: mergePickFlick; width: parent.width
                        height: Math.min(Photos.people.length * 38, 190)
                        clip: true
                        contentHeight: mergePickCol.implicitHeight
                Column { id: mergePickCol; width: parent.width
                         spacing: 6
                    Repeater { model: Photos.people
                        delegate: GlassButton {
                            id: mergePick
                            required property var modelData
                            visible: mergePick.modelData.id
                                     !== win.mergePersonId
                            width: mergePickCol.width
                            label: mergePick.modelData.name
                                + qsTr(" · ")
                                + win.photoCountLabel(
                                      mergePick.modelData.count)
                            onClicked: {
                                win.mergeTargetId =
                                    mergePick.modelData.id
                                win.mergeTargetName =
                                    mergePick.modelData.name
                                mergePersonSheet.close()
                                mergePersonDialog.open()
                            } } } } }
            Row { anchors.right: parent.right; spacing: 8
                GlassButton { label: qsTr("Cancel")
                              onClicked: mergePersonSheet.close() } }
        }
    }
    GlassDialog {
        id: mergePersonDialog
        destructive: true
        title: qsTr("Merge People?")
        message: qsTr("“%1” will be merged into “%2”: every photo tagged “%1” is tagged “%2” instead, then “%1” is removed from People. The photos themselves stay in your library.")
                     .arg(win.mergePersonName).arg(win.mergeTargetName)
        confirmLabel: qsTr("Merge")
        onConfirmed: Photos.mergePeople(win.mergeTargetId,
                                        win.mergePersonId)
    }
    GlassDialog {
        id: removePersonDialog
        destructive: true
        title: qsTr("Remove Person?")
        message: win.removePersonTags === 1
                 ? qsTr("“%1” and their 1 tag will be removed. The photos themselves stay in your library.")
                       .arg(win.removePersonName)
                 : qsTr("“%1” and their %2 tags will be removed. The photos themselves stay in your library.")
                       .arg(win.removePersonName)
                       .arg(win.removePersonTags)
        confirmLabel: qsTr("Remove Person")
        onConfirmed: Photos.removePerson(win.removePersonId)
    }
    GlassContextMenu {
        id: albumMenu
        property string albumPath: ""
        property string albumName: ""
        function rebuild() {
            albumMenu.model = [
                { label: qsTr("Open"), id: "open", shortcut: "Return" },
                { label: qsTr("Rename…"), id: "rename" },
                { separator: true },
                { label: qsTr("Delete Album…"), id: "delete", danger: true } ]
        }
        onTriggered: (index, id) => {
            if (id === "open") win.setSection("album", albumMenu.albumPath)
            else if (id === "rename") {
                win.albumSheetMode = "rename"
                win.renameAlbumPath = albumMenu.albumPath
                albumNameField.text = albumMenu.albumName
                newAlbumSheet.open(); albumFieldFocus.restart()
            } else if (id === "delete") {
                win.deleteAlbumPath = albumMenu.albumPath
                win.deleteAlbumName = albumMenu.albumName
                deleteAlbumDialog.open()
            }
        }
    }
    GlassDialog {
        id: deleteAlbumDialog
        destructive: true
        title: qsTr("Delete Album?")
        message: qsTr("“%1” and the photos in it will move to the system trash. You can restore them from there.").arg(win.deleteAlbumName)
        confirmLabel: qsTr("Delete Album")
        onConfirmed: {
            if (Photos.deleteAlbum(win.deleteAlbumPath)
                    && win.section === "album")
                win.setSection("collections", "")
        }
    }
    GlassDialog {
        id: discardAdjDialog
        destructive: true
        title: qsTr("Discard Adjustments?")
        message: qsTr("Brightness, contrast and saturation changes have not been applied. Discard them?")
        confirmLabel: qsTr("Discard")
        onCancelled: { win.pendingPhoto = ""; win.pendingEditOp = ""
                       win.pendingCloseViewer = false }
        onConfirmed: {
            win.adjBright = 0; win.adjContrast = 0; win.adjSaturation = 0
            var dest = win.pendingPhoto, op = win.pendingEditOp
            var close = win.pendingCloseViewer
            win.pendingPhoto = ""; win.pendingEditOp = ""
            win.pendingCloseViewer = false
            if (op) win.edit(op)
            else if (dest) win.openPhotoNow(dest)
            else if (close) win.closeViewer()
        }
    }
    GlassDialog {
        id: trashDialog
        destructive: true
        title: qsTr("Move to Trash?")
        message: win.mergeKeeper
                 ? qsTr("%1 will move to the system trash; one "
                        + "identical copy is kept. Each copy is "
                        + "re-checked first, so anything edited "
                        + "since the scan stays put. You can "
                        + "restore from the trash.")
                       .arg(win.mergeExtras.length === 1
                            ? qsTr("1 duplicate copy")
                            : qsTr("%1 duplicate copies")
                                  .arg(win.mergeExtras.length))
                 : win.trashPaths.length > 1
                 ? qsTr("%1 photos will move to the system trash. "
                        + "You can restore them from there.")
                       .arg(win.trashPaths.length)
                 : qsTr("“%1” will move to the system trash. "
                        + "You can restore it from there.")
                       .arg(win.meta.name || "")
        confirmLabel: qsTr("Move to Trash")
        onCancelled: win.clearMerge()
        onConfirmed: {
            if (win.mergeKeeper) {
                var keeper = win.mergeKeeper
                var extras = win.mergeExtras
                win.mergeKeeper = ""; win.mergeExtras = []
                win.trashPaths = []; win.trashPath = ""
                Photos.mergeDuplicateGroup(keeper, extras)
                return
            }
            var paths = win.trashPaths
            var path = win.trashPath || win.current
            win.trashPaths = []
            win.trashPath = ""
            if (paths.length > 1) {
                if (paths.indexOf(win.current) >= 0) win.current = ""
                // Pruning on refresh drops the trashed from the
                // selection; any that failed stay selected.
                Photos.moveManyToTrash(paths)
            } else {
                if (win.current === path) win.current = ""
                Photos.moveToTrash(path)
            }
        }
    }

    Shortcut { sequence: "Left"; enabled: !!win.current && win.focusIsBare() && !win.modalOpen
               onActivated: win.step(-1) }
    Shortcut { sequence: "Right"; enabled: !!win.current && win.focusIsBare() && !win.modalOpen
               onActivated: win.step(1) }
    Shortcut { sequence: "Escape"; enabled: !!win.current && win.slideshow && !win.modalOpen
               onActivated: win.slideshow = false }
    Shortcut { sequence: "Escape"; enabled: !!win.current && !win.slideshow && !win.modalOpen
               onActivated: win.closeViewer() }
    Shortcut { sequence: "Escape"
               enabled: !win.current && win.multiSelected && !win.modalOpen
               onActivated: win.clearSelection() }
    Shortcut { sequence: "Escape"
               enabled: !win.current && !win.multiSelected
                        && win.query.length > 0 && !win.modalOpen
               onActivated: searchPill.text = "" }
    Shortcut { sequence: "Ctrl+A"
               enabled: !win.current && win.gridSection
                        && !searchPill.focused && win.focusIsBare() && !win.modalOpen
               onActivated: win.selectAllVisible() }
    Shortcut { sequence: "Ctrl+Delete"
               enabled: !win.current && win.gridSection
                        && win.selectedPaths.length > 0
                        && !searchPill.focused && win.focusIsBare() && !win.modalOpen
               onActivated: win.trashSelection() }
    Shortcut { sequence: "Delete"
               enabled: !win.current && win.gridSection
                        && win.selectedPaths.length > 0
                        && !searchPill.focused && win.focusIsBare() && !win.modalOpen
               onActivated: win.trashSelection() }
    Shortcut { sequence: "Return"
               enabled: !win.current && win.gridSection && win.selected.length > 0
                        && win.focusIsBare() && !win.modalOpen
               onActivated: win.openPhoto(win.selected) }
    Shortcut { sequence: "Enter"
               enabled: !win.current && win.gridSection && win.selected.length > 0
                        && win.focusIsBare() && !win.modalOpen
               onActivated: win.openPhoto(win.selected) }
    Shortcut { sequence: "Ctrl+["; enabled: !!win.current && !win.modalOpen // batch642 F1
               onActivated: win.closeViewer() }
    Shortcut { sequence: "Ctrl+R"; enabled: !searchPill.focused && win.focusIsBare() && !win.modalOpen
               onActivated: Photos.refresh() }
    Shortcut { sequence: "Ctrl+L"; enabled: !searchPill.focused && win.focusIsBare() && !win.modalOpen
               onActivated: { var p = win.current || win.selected
                              if (p) Photos.toggleFavourite(p) } }
    Shortcut { sequence: "Left"
               enabled: !win.current && win.gridSection
                        && !searchPill.focused && win.focusIsBare() && !win.modalOpen
               onActivated: win.moveSelection(-1, false) }
    Shortcut { sequence: "Shift+Left"
               enabled: !win.current && win.gridSection
                        && !searchPill.focused && win.focusIsBare() && !win.modalOpen
               onActivated: win.moveSelection(-1, true) }
    Shortcut { sequence: "Right"
               enabled: !win.current && win.gridSection
                        && !searchPill.focused && win.focusIsBare() && !win.modalOpen
               onActivated: win.moveSelection(1, false) }
    Shortcut { sequence: "Shift+Right"
               enabled: !win.current && win.gridSection
                        && !searchPill.focused && win.focusIsBare() && !win.modalOpen
               onActivated: win.moveSelection(1, true) }
    Shortcut { sequence: "Up"
               enabled: !win.current && win.gridSection
                        && !searchPill.focused && win.focusIsBare() && !win.modalOpen
               onActivated: win.moveSelectionRow(-1, false) }
    Shortcut { sequence: "Shift+Up"
               enabled: !win.current && win.gridSection
                        && !searchPill.focused && win.focusIsBare() && !win.modalOpen
               onActivated: win.moveSelectionRow(-1, true) }
    Shortcut { sequence: "Down"
               enabled: !win.current && win.gridSection
                        && !searchPill.focused && win.focusIsBare() && !win.modalOpen
               onActivated: win.moveSelectionRow(1, false) }
    Shortcut { sequence: "Shift+Down"
               enabled: !win.current && win.gridSection
                        && !searchPill.focused && win.focusIsBare() && !win.modalOpen
               onActivated: win.moveSelectionRow(1, true) }
    Shortcut { sequence: "Home"
               enabled: !win.current && win.gridSection && win.visibleCache.length > 0
                        && !searchPill.focused && win.focusIsBare() && !win.modalOpen
               onActivated: { var p = win.visibleCache[0].path
                              win.anchorPath = p; win.applySelection([p], p) } }
    Shortcut { sequence: "End"
               enabled: !win.current && win.gridSection && win.visibleCache.length > 0
                        && !searchPill.focused && win.focusIsBare() && !win.modalOpen
               onActivated: { var p = win.visibleCache[win.visibleCache.length - 1].path
                              win.anchorPath = p; win.applySelection([p], p) } }
    Shortcut { sequence: "PgUp"
               enabled: !win.current && win.gridSection
                        && !searchPill.focused && win.focusIsBare() && !win.modalOpen
               onActivated: win.moveSelectionRow(-5, false) }
    Shortcut { sequence: "PgDown"
               enabled: !win.current && win.gridSection
                        && !searchPill.focused && win.focusIsBare() && !win.modalOpen
               onActivated: win.moveSelectionRow(5, false) }
    Shortcut { sequence: "Space"
               enabled: !win.current && win.gridSection && win.selected.length > 0
                        && !searchPill.focused && !win.modalOpen
                        && win.focusIsBare()
               onActivated: win.openPhoto(win.selected) }
    Shortcut { sequence: "Ctrl+I"; enabled: !searchPill.focused && win.focusIsBare() && !win.modalOpen
               onActivated: win.panel = win.panel === "info" ? "" : "info" }
}
