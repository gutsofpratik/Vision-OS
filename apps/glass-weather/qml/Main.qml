import QtQuick
import QtQuick.Window
import GlassUI
import GlassWeather

// Weather — macOS-first, premium glass. Real Open-Meteo data only:
// search-as-you-type place picker, current conditions hero, 24-hour
// strip, 7-day range bars, details grid. Offline keeps the last real
// snapshot, clearly marked stale; nothing is ever invented. Current
// location is a system fix first, then an honest approximate fix
// from the internet connection (labelled approximate); alerts
// are Open-Meteo-derived (labelled) plus official NWS alerts for US
// places, with one-shot desktop notifications for severe alerts.
GlassWindow {
    id: win
    width: 1080; height: 720; minimumWidth: 860; minimumHeight: 560; visible: true; title: qsTr("Weather")
    appId: "org.glassos.Weather"; appName: qsTr("Weather")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Use Current Location"), action: "app:locate" },
            { label: qsTr("Refresh Place"), action: "app:refresh-place", enabled: win.place !== null },
            { label: qsTr("Refresh All"), action: "app:refresh" },
            { label: qsTr("Move Place Up"), action: "app:move-place-up", enabled: Weather.selectedIndex > 0 },
            { label: qsTr("Move Place Down"), action: "app:move-place-down", enabled: Weather.selectedIndex >= 0 && Weather.selectedIndex < Weather.places.length - 1 },
            { label: qsTr("Rename Place…"), action: "app:rename-place", enabled: win.place !== null },
            { label: qsTr("Pin / Unpin Place"), action: "app:toggle-pin", enabled: win.place !== null },
            { label: qsTr("Copy Weather Summary"), action: "app:copy-summary", enabled: win.hasData },
            { label: qsTr("Copy Summary as Markdown"), action: "app:copy-summary-markdown", enabled: win.hasData },
            { label: qsTr("Copy Hourly Table as CSV"), action: "app:copy-hourly-csv", enabled: win.hasData },
            { label: qsTr("Copy Hourly Table as Markdown"), action: "app:copy-hourly-markdown", enabled: win.hasData },
            { label: qsTr("Edit Note…"), action: "app:edit-note", enabled: win.place !== null },
            { label: qsTr("Remove Place…"), action: "app:remove-place", enabled: win.place !== null },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("View"), items: [
            { label: qsTr("Celsius"), action: "app:celsius", checked: !Weather.fahrenheit },
            { label: qsTr("Fahrenheit"), action: "app:fahrenheit", checked: Weather.fahrenheit },
            { sep: true },
            // Wind/pressure units are their own choices, not
            // chained to °C/°F (persisted; see src/units.*).
            { label: qsTr("Wind: km/h"), action: "app:wind-kmh", checked: Weather.windUnit === "kmh" },
            { label: qsTr("Wind: mph"), action: "app:wind-mph", checked: Weather.windUnit === "mph" },
            { label: qsTr("Wind: m/s"), action: "app:wind-ms", checked: Weather.windUnit === "ms" },
            { label: qsTr("Wind: knots"), action: "app:wind-kn", checked: Weather.windUnit === "kn" },
            { sep: true },
            { label: qsTr("Pressure: hPa"), action: "app:pressure-hpa", checked: Weather.pressureUnit === "hpa" },
            { label: qsTr("Pressure: inHg"), action: "app:pressure-inhg", checked: Weather.pressureUnit === "inhg" },
            { label: qsTr("Pressure: mmHg"), action: "app:pressure-mmhg", checked: Weather.pressureUnit === "mmhg" },
            { sep: true },
            { label: qsTr("Precipitation: mm"), action: "app:precip-mm", checked: Weather.precipUnit === "mm" },
            { label: qsTr("Precipitation: inches"), action: "app:precip-in", checked: Weather.precipUnit === "in" },
            { sep: true },
            { label: qsTr("Distance: km"), action: "app:distance-km", checked: Weather.distanceUnit === "km" },
            { label: qsTr("Distance: miles"), action: "app:distance-mi", checked: Weather.distanceUnit === "mi" },
            { sep: true },
            { label: qsTr("Zoom Map In"), action: "app:map-zoom-in", enabled: win.hasData && Weather.mapZoom < 16 },
            { label: qsTr("Zoom Map Out"), action: "app:map-zoom-out", enabled: win.hasData && Weather.mapZoom > 3 } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Weather"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "locate") Weather.useCurrentLocation()
        else if (actionId === "refresh") Weather.refreshAll()
        else if (actionId === "refresh-place" && win.place)
            Weather.refreshPlace(Weather.selectedIndex)
        else if (actionId === "move-place-up")
            Weather.movePlaceBy(Weather.selectedIndex, -1)
        else if (actionId === "move-place-down")
            Weather.movePlaceBy(Weather.selectedIndex, 1)
        else if (actionId === "toggle-pin" && win.place)
            Weather.togglePin(Weather.selectedIndex)
        else if (actionId === "rename-place" && win.place)
            win.requestRenamePlace(Weather.selectedIndex)
        else if (actionId === "copy-summary")
            win.copySummary()
        else if (actionId === "copy-summary-markdown")
            win.copySummaryMarkdown()
        else if (actionId === "copy-hourly-csv")
            win.copyHourlyCsv()
        else if (actionId === "copy-hourly-markdown")
            win.copyHourlyMarkdown()
        else if (actionId === "edit-note" && win.place)
            win.requestEditNote(Weather.selectedIndex)
        else if (actionId === "remove-place" && win.place)
            win.requestRemovePlace(Weather.selectedIndex)
        else if (actionId === "celsius") Weather.fahrenheit = false
        else if (actionId === "fahrenheit") Weather.fahrenheit = true
        else if (actionId.indexOf("wind-") === 0)
            Weather.windUnit = actionId.substring(5)
        else if (actionId.indexOf("pressure-") === 0)
            Weather.pressureUnit = actionId.substring(9)
        else if (actionId.indexOf("precip-") === 0)
            Weather.precipUnit = actionId.substring(7)
        else if (actionId.indexOf("distance-") === 0)
            Weather.distanceUnit = actionId.substring(9)
        else if (actionId === "map-zoom-in")
            Weather.mapZoom = Weather.mapZoom + 1
        else if (actionId === "map-zoom-out")
            Weather.mapZoom = Weather.mapZoom - 1
    }
    // Removing a saved place was one hover-click with no undo; the
    // place (and its cached forecast) is gone until re-searched.
    property int pendingRemove: -1
    property string pendingRemoveName: ""
    function requestRemovePlace(index) {
        if (index < 0 || index >= Weather.places.length) return
        win.pendingRemove = index
        win.pendingRemoveName = win.displayName(Weather.places[index])
        removeAlert.open()
    }
    GlassAlert { id: removeAlert; destructive: true
        title: qsTr("Remove %1?").arg(win.pendingRemoveName)
        message: qsTr("%1 and its saved forecast will be removed from Weather. You can add it again by searching for it.")
                     .arg(win.pendingRemoveName)
        confirmLabel: qsTr("Remove")
        onConfirmed: { if (win.pendingRemove >= 0)
                           Weather.removePlace(win.pendingRemove)
                       win.pendingRemove = -1 } }
    // Nickname ("Home") shown instead of the geocoded name, which
    // stays as the subtitle; empty nickname clears back to it.
    function displayName(p) {
        if (!p) return ""
        return p.nickname && p.nickname.length > 0 ? p.nickname : p.name
    }
    // Copy Weather Summary feedback (toolbar button, File menu and
    // Ctrl+Shift+C all land here; Ctrl+C stays with text fields).
    property string copyNote: ""
    function copySummary() {
        win.copyNote = Weather.copySummary(Weather.selectedIndex)
            ? qsTr("Weather summary copied for %1")
                  .arg(win.place ? win.displayName(win.place) : "")
            : qsTr("No forecast to copy yet for this place")
        copyNoteTimer.restart()
    }
    function copySummaryMarkdown() {
        win.copyNote = Weather.copySummaryMarkdown(
                Weather.selectedIndex)
            ? qsTr("Markdown summary copied for %1")
                  .arg(win.place ? win.displayName(win.place) : "")
            : qsTr("No forecast to copy yet for this place")
        copyNoteTimer.restart()
    }
    function copyHourlyCsv() {
        win.copyNote = Weather.copyHourlyCsv(Weather.selectedIndex)
            ? qsTr("Hourly CSV copied for %1")
                  .arg(win.place ? win.displayName(win.place) : "")
            : qsTr("No hourly forecast to copy yet for this place")
        copyNoteTimer.restart()
    }
    function copyHourlyMarkdown() {
        win.copyNote = Weather.copyHourlyMarkdownTable(
                Weather.selectedIndex)
            ? qsTr("Hourly Markdown table copied for %1")
                  .arg(win.place ? win.displayName(win.place) : "")
            : qsTr("No hourly forecast to copy yet for this place")
        copyNoteTimer.restart()
    }
    Timer { id: copyNoteTimer; interval: 2600
            onTriggered: win.copyNote = "" }
    property int pendingRename: -1
    function requestRenamePlace(index) {
        if (index < 0 || index >= Weather.places.length) return
        win.pendingRename = index
        renameField.text = Weather.places[index].nickname || ""
        renameSheet.open()
        renameField.forceActiveFocus()
    }
    GlassSheet { id: renameSheet; title: qsTr("Rename Place")
        sheetWidth: 420; sheetHeight: 260
        Column { anchors.fill: parent; spacing: 16
            Text { width: parent.width; wrapMode: Text.Wrap
                   textFormat: Text.PlainText
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   text: win.pendingRename >= 0
                       && win.pendingRename < Weather.places.length
                       ? qsTr("Nickname for %1. The place name stays as the subtitle; leave empty to clear.")
                             .arg(Weather.places[win.pendingRename].name)
                       : "" }
            GlassTextField { id: renameField; width: parent.width
                             placeholder: qsTr("Home, Office, …"); maximumLength: 60
                             onAccepted: renameSave.clicked() }
            Row { anchors.right: parent.right; spacing: 10
                GlassButton { label: qsTr("Cancel")
                              onClicked: renameSheet.close() }
                GlassButton { id: renameSave; label: qsTr("Save")
                              primary: true
                              onClicked: {
                                  if (win.pendingRename >= 0)
                                      Weather.renamePlace(
                                          win.pendingRename,
                                          renameField.text)
                                  win.pendingRename = -1
                                  renameSheet.close() } } } } }
    property int pendingNote: -1
    function requestEditNote(index) {
        if (index < 0 || index >= Weather.places.length) return
        win.pendingNote = index
        noteField.text = Weather.places[index].note || ""
        noteSheet.open()
        noteField.forceActiveFocus()
    }
    GlassSheet { id: noteSheet; title: qsTr("Place Note")
        sheetWidth: 420; sheetHeight: 260
        Column { anchors.fill: parent; spacing: 16
            Text { width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   text: qsTr("Your own note for this place. It is saved on this device, shown with the forecast and labelled as your note in copied summaries; leave empty to clear.") }
            GlassTextField { id: noteField; width: parent.width
                             placeholder: qsTr("Pack layers, water the plants, …"); maximumLength: 280
                             onAccepted: noteSave.clicked() }
            Row { anchors.right: parent.right; spacing: 10
                GlassButton { label: qsTr("Cancel")
                              onClicked: noteSheet.close() }
                GlassButton { id: noteSave; label: qsTr("Save")
                              primary: true
                              onClicked: {
                                  if (win.pendingNote >= 0)
                                      Weather.setPlaceNote(
                                          win.pendingNote,
                                          noteField.text)
                                  win.pendingNote = -1
                                  noteSheet.close() } } } } }
    color: "transparent" // Liquid Glass body from GlassWindow
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        // Screenshot QA of the remove-place confirm surface.
        var args = Qt.application.arguments
        for (var i = 1; i < args.length; i++)
            if (args[i] === "--qa-remove-place"
                    && Weather.places.length > 0)
                win.requestRemovePlace(Weather.selectedIndex)
            else if (args[i].indexOf("--qa-detail=") === 0
                     && win.hasData) {
                var k = args[i].substring(12)
                if (k === "moon")
                    win.openDetail(k, qsTr("MOON"), win.moonPhase().name,
                                   qsTr("%1% illuminated").arg(win.moonPhase().illum))
                else
                    win.openDetail(k, k.toUpperCase(),
                                   win.temp(win.place.temp), win.place.condition) }
    }

    readonly property var place: Weather.places.length > 0
        && Weather.selectedIndex < Weather.places.length
        ? Weather.places[Weather.selectedIndex] : null
    readonly property bool hasData: win.place !== null && win.place.hasData === true
    // The saved current-location place, if one exists yet. The
    // sidebar row reads it for its subtitle; the backend selects
    // it instantly on tap while a fresh fix is fetched.
    readonly property var currentPlace: {
        for (var i = 0; i < Weather.places.length; ++i)
            if (Weather.places[i].isCurrentLocation)
                return Weather.places[i]
        return null
    }
    function currentSubtitle() {
        if (Weather.locating) return qsTr("Finding your location…")
        var p = win.currentPlace
        if (!p) return qsTr("Use current location")
        if (p.locationStale)
            return qsTr("Last known · update")
        if (p.locationSource === "ip")
            return qsTr("Approximate · update")
        return qsTr("Tap to refresh")
    }
    property int _lastSel: 0
    property bool searchOpen: false
    property bool sidebarOpen: true
    // Sidebar chrome follows the theme: light glass + dark ink in
    // light mode (was dark teal in both); place cards keep their
    // sky gradient + white ink in both, like the reference.
    readonly property color sideInk: Theme.dark ? "white" : "#1c1c20"
    readonly property color sideMuted: Theme.dark ? Qt.rgba(1,1,1,0.72)
                                                   : Qt.rgba(0,0,0,0.60)
    // Tile detail popover state (video 12:03-12:31).
    property string popKey: ""; property string popTitle: ""
    property string popValue: ""; property string popSub: ""
    property var popInvoker: null
    function openDetail(key, title, value, sub) {
        win.popInvoker = win.activeFocusItem
        win.popKey = key; win.popTitle = title
        win.popValue = value; win.popSub = sub }
    function closeDetail() {
        win.popKey = ""
        if (win.popInvoker) win.popInvoker.forceActiveFocus()
        win.popInvoker = null }
    // batch932 (batch928 F1/F4/F5/F9): roving detail grid,
    // search highlight, AT hero summary, glass-token panels
    // (Clear truly clear via glassAlpha, Tinted/RT/IC solid
    // via Theme.solidGlass; Dec 19 milky/charcoal sidebar).
    property int searchHighlight: 0
    property int detailFocusPos: 0
    property var detailCards: []
    readonly property color panelGlass: Theme.solidGlass
        ? Theme.glass
        : Qt.rgba(1, 1, 1, 0.06 + Theme.glassAlpha * 0.14)
    function registerDetail(item) {
        item.gridPos = win.detailCards.length
        win.detailCards.push(item) }
    function focusDetail(pos) {
        if (win.detailCards.length === 0) return
        var i = Math.max(0, Math.min(win.detailCards.length - 1, pos))
        win.detailFocusPos = i
        win.detailCards[i].forceActiveFocus() }
    function ensureVisible(flick, item) {
        if (!flick || !item) return
        var y = item.mapToItem(flick.contentItem, 0, 0).y
        if (y < flick.contentY + 8)
            flick.contentY = Math.max(0, y - 8)
        else if (y + item.height > flick.contentY + flick.height - 8)
            flick.contentY = Math.min(
                Math.max(0, flick.contentHeight - flick.height),
                y + item.height - flick.height + 8) }
    readonly property string heroSummary: win.hasData
        ? win.displayName(win.place) + ", " + win.temp(win.place.temp)
          + win.tempUnit().charAt(1) + ", " + win.place.condition
          + qsTr(", high ") + win.temp(win.place.hi)
          + qsTr(", low ") + win.temp(win.place.lo)
          + (win.place.aqi !== undefined
             ? qsTr(", air quality ") + win.place.aqi + " "
               + win.aqiWord(win.place.aqi) : "")
          + (win.place.note ? qsTr(". Your note: ") + win.place.note : "")
        : ""
    property int clockTick: 0 // bumps each minute for place-local times
    // Batch3 P2 reopen, click-proven: focus-only reopen never
    // fires after click-away (focus never left the field), and
    // opening synchronously on press makes the click-away layer
    // visible mid-click so that click's release closes it
    // again. Delayed open lets the click finish on the field;
    // typing still opens instantly via onTextChanged.
    function reopenSearch() {
        if (sideSearchField.text.trim().length < 2) return
        reopenTimer.restart()
    }
    Timer { id: reopenTimer; interval: 60
            onTriggered: {
                if (sideSearchField.text.trim().length < 2) return
                win.searchOpen = true
                if (Weather.searchResults.length === 0
                        && !Weather.searching)
                    searchTimer.restart() } }
    function addSearchRow(index) {
        Weather.addSearchResult(index)
        searchField.text = ""; sideSearchField.text = ""
        win.searchOpen = false
    }
    // Quota-aware auto-refresh while open (30 min; backend serialises).
    Timer { interval: 30 * 60 * 1000; running: true; repeat: true
            onTriggered: Weather.refreshAll() }
    Timer { interval: 30000; running: true; repeat: true
            onTriggered: win.clockTick++ }
    function placeTime(p) {
        if (!p || !p.hasData || p.utcOffset === undefined) return ""
        var d = new Date(Date.now() + p.utcOffset * 1000)
        var local = new Date(d.getUTCFullYear(), d.getUTCMonth(),
                             d.getUTCDate(), d.getUTCHours(),
                             d.getUTCMinutes())
        return local.toLocaleTimeString(Qt.locale(),
                                        Locale.ShortFormat)
    }

    // Place-local minutes since midnight (sun arc position);
    // -1 when the offset is unknown (no forecast yet).
    function placeLocalMinutes(p) {
        if (!p || p.utcOffset === undefined) return -1
        var d = new Date(Date.now() + p.utcOffset * 1000)
        return d.getUTCHours() * 60 + d.getUTCMinutes()
    }
    property var expandedAlerts: ({})
    function severityColor(sev) {
        // Badge FILL behind a white label: dangerFill, not the
        // raw danger (white on #e5484d is 3.9:1 at caption size).
        return sev === "extreme" || sev === "severe" ? Theme.dangerFill
             : sev === "warning" ? "#f28c3d"
             : sev === "watch" ? "#f2d13d" : Theme.accent
    }
    function severityLabel(sev) {
        return sev === "extreme" ? qsTr("Extreme")
             : sev === "severe" ? qsTr("Severe")
             : sev === "warning" ? qsTr("Warning")
             : sev === "watch" ? qsTr("Watch") : qsTr("Advisory")
    }
    readonly property var placeAlerts: win.place && win.place.alerts
                                       ? win.place.alerts : []
    // Saved places side by side (backend placeComparison); the
    // places/selected reads make the binding re-run on change.
    readonly property var comparison: {
        var places = Weather.places; var sel = Weather.selectedIndex
        return Weather.comparisonRows()
    }
    readonly property int comparisonCount: {
        var n = 0
        for (var i = 0; i < win.comparison.length; ++i)
            if (win.comparison[i].hasData) n++
        return n
    }
    function temp(c) {
        if (c === undefined || c === null) return "—"
        return Math.round(Weather.fahrenheit ? c * 9 / 5 + 32 : c) + "°"
    }
    function tempUnit() { return Weather.fahrenheit ? "°F" : "°C" }
    function wind(kmh) {
        if (kmh === undefined || kmh === null) return "—"
        // Read the unit property so bindings re-evaluate when the
        // View-menu choice changes (the formatter is C++-side).
        var unit = Weather.windUnit
        return Weather.formatWind(kmh)
    }
    function pressure(hpa) {
        if (hpa === undefined || hpa === null) return "—"
        var unit = Weather.pressureUnit
        return Weather.formatPressure(hpa)
    }
    function precip(mm) {
        if (mm === undefined || mm === null) return "—"
        var unit = Weather.precipUnit
        return Weather.formatPrecip(mm)
    }
    function visibility(km) {
        if (km === undefined || km === null) return "—"
        var unit = Weather.distanceUnit
        return Weather.formatVisibility(km)
    }
    function snow(cm) {
        if (cm === undefined || cm === null) return "—"
        var unit = Weather.precipUnit
        return Weather.formatSnow(cm)
    }
    function elevation(m) {
        if (m === undefined || m === null) return "—"
        var unit = Weather.distanceUnit
        return Weather.formatElevation(m)
    }
    function uvWord(uv) {
        if (uv === undefined || uv === null) return ""
        return uv < 3 ? qsTr("Low") : uv < 6 ? qsTr("Moderate")
             : uv < 8 ? qsTr("High") : uv < 11 ? qsTr("Very high")
             : qsTr("Extreme")
    }
    // Marker colour on the Air Quality Map, matching the AQI scale
    // gradient in the panel beside it.
    function aqiColor(a) {
        if (a === undefined || a === null) return Theme.accent
        return a <= 50 ? "#39d353" : a <= 100 ? "#f2d13d"
             : a <= 150 ? "#f28c3d" : "#e5484d"
    }
    function mapAnyReady() {
        for (var i = 0; i < Weather.mapTiles.length; ++i)
            if (Weather.mapTiles[i].ready) return true
        return false
    }
    function aqiWord(a) {
        if (a === undefined || a === null) return ""
        return a <= 50 ? qsTr("Good") : a <= 100 ? qsTr("Moderate")
             : a <= 150 ? qsTr("Unhealthy for sensitive groups")
             : a <= 200 ? qsTr("Unhealthy") : a <= 300 ? qsTr("Very unhealthy")
             : qsTr("Hazardous")
    }
    // Moon phase from date (synodic month) — computed, not fetched;
    // moonrise is not shown because no source provides it here.
    function moonPhase() {
        var synodic = 29.53058867
        var known = Date.UTC(2000, 0, 6, 18, 14) / 86400000
        var age = ((Date.now() / 86400000 - known) % synodic + synodic) % synodic
        var illum = Math.round((1 - Math.cos(2 * Math.PI * age / synodic)) / 2 * 100)
        var names = [qsTr("New Moon"), qsTr("Waxing Crescent"),
                     qsTr("First Quarter"), qsTr("Waxing Gibbous"),
                     qsTr("Full Moon"), qsTr("Waning Gibbous"),
                     qsTr("Last Quarter"), qsTr("Waning Crescent")]
        return { name: names[Math.floor(age / synodic * 8 + 0.5) % 8],
                 illum: illum, age: age, synodic: synodic }
    }
    function avgHiDiff() {
        if (!win.hasData || !win.place.daily || win.place.daily.length < 2) return null
        var sum = 0
        for (var i = 0; i < win.place.daily.length; ++i) sum += win.place.daily[i].hi
        return win.place.hi - sum / win.place.daily.length
    }
    readonly property real weekLo: {
        if (!win.hasData || !win.place.daily) return 0
        var m = 1e9
        for (var i = 0; i < win.place.daily.length; ++i)
            m = Math.min(m, win.place.daily[i].lo)
        return m
    }
    readonly property real weekHi: {
        if (!win.hasData || !win.place.daily) return 1
        var m = -1e9
        for (var i = 0; i < win.place.daily.length; ++i)
            m = Math.max(m, win.place.daily[i].hi)
        return Math.max(m, win.weekLo + 1)
    }
    // Condition-tinted hero gradient (still glassy, never neon).
    function heroTop() {
        // The sky gradient is opaque content, not glass: it stays
        // saturated under Reduce Transparency, or the white hero
        // text lands on light grey and vanishes.
        // No data = no condition: neutral slate sky, never the
        // clear-day blue (it read as "sunny" before any fetch).
        if (!win.hasData) return Theme.dark ? "#3d4c63" : "#8fbfdf"
        if (!win.place.isDay) return "#1d2440"
        switch (win.place.kind) {
        case "clear": return "#1f8fd0"
        case "partly": return "#3d6ea8"
        case "rain": case "drizzle": case "thunder": return "#3a4a63"
        case "snow": return "#6d84a3"
        case "fog": return "#5c6470"
        default: return "#4a5a75"
        }
    }
    function heroBottom() {
        if (!win.hasData) return Theme.dark ? "#5a6d88" : "#b9d6ec"
        if (!win.place.isDay) return "#11162a"
        switch (win.place.kind) {
        case "clear": return "#57b6e8"
        case "partly": return "#7ba0c4"
        case "rain": case "drizzle": case "thunder": return "#5d718f"
        case "snow": return "#a9bfd6"
        case "fog": return "#8b939e"
        default: return "#7587a3"
        }
    }

    // Drawn weather glyph (original shapes, no icon font / emoji).
    component WeatherGlyph: Canvas {
        id: glyph
        // var, not string/bool: a malformed kind (" CLEAR ",
        // 42, null) or isDay ("false" string, 1) from a stored
        // or API payload must not coerce into a real condition
        // or a sun at night (batch454 F2/F7). kindNorm/dayNow
        // are the strict readings onPaint uses.
        property var kind: "cloud"
        property var isDay: true
        // Sky panels (hourly/daily) keep the white cloud in
        // either theme; the empty state sits on the pale body/
        // light sky, where white was ~1.08:1 (batch454 F1).
        property bool onSky: true
        readonly property string kindNorm:
            typeof kind === "string" ? kind.trim().toLowerCase() : ""
        readonly property bool dayNow: isDay === true
        width: 30; height: 30
        // Decorative: the condition is already grouped into the
        // row Accessible.name at every call site (batch454 F3).
        Accessible.ignored: true
        // Disabled ancestor fades the glyph like other disabled
        // glyph ink (batch454 F5).
        opacity: enabled ? 1 : Theme.menuDisabledOpacity
        // Effective ancestor opacity: an opacity-0 host must
        // not stay clickable through the glyph (batch454 F5).
        readonly property real _ancestorOpacity: {
            var o = 1
            var p = parent
            while (p) { o *= p.opacity; p = p.parent }
            return o
        }
        // Swallow right/middle only (no menu on a glyph); left
        // and wheel stay with the row / hourly Flickable. An
        // invisible (opacity-0) host swallows left too.
        MouseArea {
            anchors.fill: parent
            acceptedButtons: glyph._ancestorOpacity <= 0.01
                ? Qt.AllButtons
                : (Qt.RightButton | Qt.MiddleButton)
            onClicked: function(mouse) { mouse.accepted = true }
        }
        WheelHandler {
            enabled: glyph._ancestorOpacity <= 0.01
            onWheel: function(event) { event.accepted = true }
        }
        property bool darkNow: Theme.dark
        property bool icNow: Theme.increaseContrast
        onDarkNowChanged: requestPaint()
        onIcNowChanged: requestPaint()
        onKindChanged: requestPaint()
        onIsDayChanged: requestPaint()
        onOnSkyChanged: requestPaint()
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            var ctx = getContext("2d")
            var s = Math.min(width, height) / 30
            ctx.reset()
            // Centre the 30-unit drawing in a non-square box
            // instead of anchoring top-left (batch454 F6).
            ctx.translate((width - 30 * s) / 2,
                          (height - 30 * s) / 2)
            ctx.scale(s, s)
            // On-sky clouds stay white, never dark slate on
            // blue, byte-identical to before. Off-sky in Light
            // the cloud is slate (>=3:1 on the light body and
            // the pale empty-state sky), darker under Increase
            // Contrast; off-sky Dark keeps white, full alpha
            // under IC (batch454 F1).
            var cloud = glyph.onSky || Theme.dark
                ? (glyph.onSky ? "rgba(255,255,255,0.92)"
                   : Theme.increaseContrast
                     ? "rgba(255,255,255,1)"
                     : "rgba(255,255,255,0.92)")
                : Theme.increaseContrast
                  ? "rgba(36,66,92,0.97)"
                  : "rgba(61,90,115,0.92)"
            var cloudBack = glyph.onSky
                ? "rgba(255,255,255,0.50)"
                : Theme.dark
                  ? (Theme.increaseContrast
                     ? "rgba(255,255,255,0.70)"
                     : "rgba(255,255,255,0.50)")
                  : Theme.increaseContrast
                    ? "rgba(36,66,92,0.65)"
                    : "rgba(61,90,115,0.45)"
            // Pale moon/snow ink also vanishes off-sky in Light.
            var moonInk = !glyph.onSky && !Theme.dark
                ? "#7a86c8" : "#e6e9ff"
            var snowInk = !glyph.onSky && !Theme.dark
                ? "#4da3ff" : "#ffffff"
            // Stroke floor ~1 device px so drops/rays/fog lines
            // survive tiny sizes instead of merging to blobs.
            var lw = Math.max(2, 1 / Math.max(s, 0.01))
            function sun(cx, cy, r) {
                ctx.strokeStyle = "#f2b13d"; ctx.lineWidth = lw
                ctx.lineCap = "round"
                for (var i = 0; i < 8; ++i) {
                    var a = i * Math.PI / 4
                    ctx.beginPath()
                    ctx.moveTo(cx + Math.cos(a) * (r + 2),
                               cy + Math.sin(a) * (r + 2))
                    ctx.lineTo(cx + Math.cos(a) * (r + 4.6),
                               cy + Math.sin(a) * (r + 4.6))
                    ctx.stroke()
                }
                ctx.fillStyle = "#f7c65c"
                ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2); ctx.fill()
            }
            function moon(cx, cy, r) {
                // Crescent from the two circles' real
                // intersection points: the old fixed-angle arc
                // join left a stray speck at the top-right
                // (batch454 F6).
                var d = r * 0.55, e = -r * 0.25, R = r * 0.82
                var dist = Math.sqrt(d * d + e * e)
                var a = (r * r - R * R + dist * dist) / (2 * dist)
                var h = Math.sqrt(Math.max(0, r * r - a * a))
                var ux = d / dist, uy = e / dist
                var px = cx + a * ux, py = cy + a * uy
                var x1 = px - h * uy, y1 = py + h * ux
                var x2 = px + h * uy, y2 = py - h * ux
                ctx.fillStyle = moonInk
                ctx.beginPath()
                ctx.arc(cx, cy, r, Math.atan2(y1 - cy, x1 - cx),
                        Math.atan2(y2 - cy, x2 - cx), false)
                ctx.arc(cx + d, cy + e, R,
                        Math.atan2(y2 - cy - e, x2 - cx - d),
                        Math.atan2(y1 - cy - e, x1 - cx - d), true)
                ctx.closePath(); ctx.fill()
            }
            // One flat-bottom cloud silhouette (three full
            // circles + ellipse read as separate bubbles with a
            // scalloped underside at card size).
            function cloudShape(cx, cy, w, fill) {
                var base = cy + w * 0.24
                var left = cx - w * 0.42, right = cx + w * 0.42
                ctx.fillStyle = fill
                ctx.beginPath()
                ctx.moveTo(left, base)
                ctx.bezierCurveTo(left, base - w * 0.16,
                                  cx - w * 0.34, base - w * 0.20,
                                  cx - w * 0.24, base - w * 0.27)
                ctx.bezierCurveTo(cx - w * 0.20, base - w * 0.48,
                                  cx + w * 0.08, base - w * 0.50,
                                  cx + w * 0.17, base - w * 0.35)
                ctx.bezierCurveTo(cx + w * 0.34, base - w * 0.37,
                                  right, base - w * 0.22,
                                  right, base)
                ctx.closePath(); ctx.fill()
            }
            function drops(isLong) {
                ctx.strokeStyle = "#4da3ff"; ctx.lineWidth = lw
                ctx.lineCap = "round"
                // Tiny sizes: one centre drop, three merge.
                var n = s < 0.45 ? 0 : 1
                for (var i = -n; i <= n; ++i) {
                    ctx.beginPath()
                    ctx.moveTo(15 + i * 6 + 1.5, 23)
                    ctx.lineTo(15 + i * 6 - 1, isLong ? 28.5 : 26)
                    ctx.stroke()
                }
            }
            switch (glyph.kindNorm) {
            case "clear":
                if (glyph.dayNow) sun(15, 15, 6.5); else moon(15, 15, 9)
                break
            case "partly":
                if (glyph.dayNow) sun(10.5, 10.5, 4.6); else moon(10, 10, 6)
                cloudShape(16.5, 18.5, 21, cloud)
                break
            case "cloud":
                cloudShape(17, 13, 20, cloudBack)
                cloudShape(13.5, 17.5, 22, cloud)
                break
            case "fog":
                cloudShape(15, 12, 22, cloudBack)
                ctx.strokeStyle = cloud; ctx.lineWidth = lw; ctx.lineCap = "round"
                for (var f = 0; f < 3; ++f) {
                    ctx.beginPath()
                    ctx.moveTo(6 + (f % 2) * 3, 21 + f * 3.4)
                    ctx.lineTo(24 - (f % 2) * 3, 21 + f * 3.4)
                    ctx.stroke()
                }
                break
            case "drizzle":
                cloudShape(15, 12.5, 22, cloud); drops(false); break
            case "rain":
                cloudShape(15, 12.5, 22, cloud); drops(true); break
            case "snow":
                cloudShape(15, 12.5, 22, cloud)
                ctx.fillStyle = snowInk
                var sn = s < 0.45 ? 0 : 1
                var sr = Math.max(1.7, 0.9 / Math.max(s, 0.01))
                for (var n = -sn; n <= sn; ++n) {
                    ctx.beginPath()
                    ctx.arc(15 + n * 6, 25.5, sr, 0, Math.PI * 2); ctx.fill()
                }
                break
            case "thunder":
                cloudShape(15, 12.5, 22, cloud)
                ctx.fillStyle = "#f2b13d"
                ctx.beginPath()
                // Bolt tip at 28.5, not clipped on the 30 edge.
                ctx.moveTo(16.5, 19.5); ctx.lineTo(12, 25); ctx.lineTo(15, 25)
                ctx.lineTo(13.5, 28.5); ctx.lineTo(19, 23.5); ctx.lineTo(15.8, 23.5)
                ctx.closePath(); ctx.fill()
                break
            default:
                // Unknown/malformed kind: neutral grey cloud
                // with "?", matching the "Unknown conditions"
                // text instead of silently claiming overcast
                // (batch454 F2).
                cloudShape(15, 12.5, 22, cloudBack)
                ctx.fillStyle = cloud
                ctx.font = "bold 12px " + Theme.font
                ctx.textAlign = "center"
                ctx.textBaseline = "middle"
                ctx.fillText("?", 15, 24.5)
            }
        }
    }

    component DetailCard: GlassPanel {
        id: card
        property string label: ""
        property string value: "—"
        property string sub: ""
        property string detailKey: ""
        readonly property bool isDetailCard: true
        // Ancestor walk (batch322 F4): the details grid hides
        // with hasData and a disabled ancestor must gate
        // paint/hover/tooltip/AT/keys/click and release focus,
        // not just own enabled/visible. Empty label/key tiles
        // are inert (F3) -- real callers always pass both.
        readonly property bool _effEnabled: {
            var p = card.parent
            while (p) { if (p.enabled === false) return false
                        p = p.parent }
            return true }
        readonly property bool _effVisible: {
            var p = card.parent
            while (p) { if (p.visible === false) return false
                        p = p.parent }
            return true }
        readonly property bool _live: card.enabled
            && card.visible && card.label.length > 0
            && card.detailKey.length > 0
            && card._effEnabled && card._effVisible
        property bool _spaceHeld: false
        property bool _returnHeld: false
        property bool _tipDismissed: false
        property string _typeBuf: ""
        property double _typeStamp: 0
        property double _lastMouseOpen: 0
        height: 104; radius: Theme.radiusCard
        // The card IS a click target (opens the detail
        // popover), so hover/press brighten like the other
        // clickable tiles (F2); rest fill unchanged, Clear
        // glass untouched. Reduce Transparency steps through
        // the solid capsule tokens instead of white alpha.
        readonly property bool _pressed: card._live
            && cardHover.pressed && cardHover.containsMouse
            && (cardHover.pressedButtons & Qt.LeftButton)
        color: Theme.reduceTransparency
               ? (card._pressed
                  ? Qt.darker(Theme.capsuleHover, 1.12)
                  : card._live && cardHover.containsMouse
                    ? Theme.capsuleHover : Theme.glass)
               : card._pressed ? Qt.rgba(1, 1, 1, 0.28)
                 : card._live && cardHover.containsMouse
                   ? Qt.rgba(1, 1, 1, 0.22) : win.panelGlass
        border.width: card.activeFocus && Theme.increaseContrast ? 2 : 1
        // batch932 roving grid: one Tab stop for the detail grid.
        property int gridPos: -1
        Component.onCompleted: win.registerDetail(card)
        activeFocusOnTab: card._live
                          && card.gridPos === win.detailFocusPos
        // Focus ring is Theme.focusRing and only for keyboard
        // navigation (F5): hardcoded white was invisible on
        // the Light reduce-transparency fill and stuck on in
        // mouse modality.
        border.color: card.activeFocus
                      && Theme.keyboardNavigation
                      ? Theme.focusRing
                      : Theme.reduceTransparency ? Theme.hairline
                      : Qt.rgba(1, 1, 1, 0.22)
        on_LiveChanged: if (!card._live) {
            card._spaceHeld = false
            card._returnHeld = false
            if (card.activeFocus) card.focus = false }
        onActiveFocusChanged: {
            if (card.activeFocus) {
                if (!card._live) { card.focus = false; return }
                Theme.noteFocusArrival()
                if (card.gridPos >= 0)
                    win.detailFocusPos = card.gridPos
                win.ensureVisible(detailFlick, card)
                card._tipDismissed = false
            } else { card._spaceHeld = false
                     card._returnHeld = false } }
        // Live sibling tiles in the same Grid/Row (disabled/
        // hidden/empty tiles skipped).
        function _siblings() {
            var out = []
            if (!card.parent) return out
            var kids = card.parent.children
            for (var n = 0; n < kids.length; n++)
                if (kids[n].isDetailCard && kids[n]._live)
                    out.push(kids[n])
            return out }
        function _focusTile(tile) {
            if (!tile || tile === card) return
            Theme.noteKeyboard()
            tile.forceActiveFocus() }
        // Grid arrows (F1): Right/Left step one tile, Down/Up
        // step a row (the Grid's live column count, 3 or 2),
        // clamped, no wrap; Home/End jump first/last.
        function _move(delta) {
            var sibs = card._siblings()
            var at = sibs.indexOf(card)
            if (at < 0) return
            var next = sibs[at + delta]
            if (next) card._focusTile(next) }
        function _jump(end) {
            var sibs = card._siblings()
            if (sibs.length)
                card._focusTile(end ? sibs[sibs.length - 1]
                                    : sibs[0]) }
        // Type-ahead (F1): 800 ms buffer carried onto the tile
        // landed on so "hu" keeps narrowing; a repeated single
        // char cycles through same-initial tiles.
        function _typeAhead(ch) {
            var now = Date.now()
            card._typeBuf = now - card._typeStamp > 800
                ? ch : card._typeBuf + ch
            card._typeStamp = now
            var sibs = card._siblings(); if (!sibs.length) return
            var at = sibs.indexOf(card)
            for (var t = 0; t < 2; t++) {
                var buf = t === 0 ? card._typeBuf : ch
                for (var n = 1; n <= sibs.length; n++) {
                    var tile = sibs[(at + n) % sibs.length]
                    if (tile.label.toLowerCase().indexOf(buf) === 0) {
                        tile._typeBuf = buf; tile._typeStamp = now
                        card._focusTile(tile); return } } } }
        // Space fires on release, held Space/Return/Enter
        // never repeat-fire (F1); Esc dismisses a shown
        // tooltip or cancels a held Space, otherwise it stays
        // the popover's.
        Keys.onPressed: function(event) {
            if (!card._live) return
            var cols = card.parent && card.parent.columns
                       ? card.parent.columns : 1
            switch (event.key) {
            case Qt.Key_Right: card._move(1); break
            case Qt.Key_Left: card._move(-1); break
            case Qt.Key_Down: card._move(cols); break
            case Qt.Key_Up: card._move(-cols); break
            case Qt.Key_Home: card._jump(false); break
            case Qt.Key_End: card._jump(true); break
            case Qt.Key_Space:
                if (!event.isAutoRepeat && !card._spaceHeld) {
                    card._spaceHeld = true
                    Theme.noteKeyboard() }
                break
            case Qt.Key_Return:
            case Qt.Key_Enter:
                if (!event.isAutoRepeat && !card._returnHeld) {
                    card._returnHeld = true
                    Theme.noteKeyboard(); card.open() }
                break
            case Qt.Key_Escape:
                if (card._tipWanted) card._tipDismissed = true
                else if (card._spaceHeld) card._spaceHeld = false
                else return
                break
            default:
                if (event.text.length === 1
                        && !(event.modifiers
                             & (Qt.ControlModifier | Qt.MetaModifier
                                | Qt.AltModifier)))
                    card._typeAhead(event.text.toLowerCase())
                else return
            }
            event.accepted = true }
        Keys.onReleased: function(event) {
            if (event.key === Qt.Key_Space) {
                var fire = card._spaceHeld && card._live
                           && card.activeFocus
                card._spaceHeld = false
                if (fire) card.open()
                event.accepted = true }
            else if (event.key === Qt.Key_Return
                     || event.key === Qt.Key_Enter) {
                card._returnHeld = false; event.accepted = true } }
        function open() {
            if (!card._live) return
            win.openDetail(card.detailKey, card.label,
                           card.value, card.sub) }
        Accessible.role: Accessible.Button
        Accessible.name: card._live
            ? card.label + ": " + card.value
              + (card.sub.length > 0 ? ". " + card.sub : "")
            : ""
        Accessible.focusable: card._live
        Accessible.onPressAction: card.open()
        MouseArea { id: cardHover; anchors.fill: parent
                    hoverEnabled: true
                    cursorShape: card._live
                        ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: {
                        if (!card._live) return
                        // Mouse pick takes focus with it (F2),
                        // so Space cannot re-open the stale
                        // tile; a double-click opens once.
                        Theme.noteMouseFocus()
                        card.forceActiveFocus()
                        var now = Date.now()
                        if (now - card._lastMouseOpen < 350) return
                        card._lastMouseOpen = now
                        card.open() } }
        // Narrow tiles drop side margins before the label
        // squeezes (F3); normal cardW keeps 16.
        readonly property real _sideMargin: card.width >= 160
            ? 16 : card.width >= 110 ? 10 : 6
        Column { anchors.left: parent.left
                 anchors.leftMargin: card._sideMargin
                 anchors.right: parent.right
                 anchors.rightMargin: card._sideMargin
                 anchors.verticalCenter: parent.verticalCenter
                 spacing: 4
            Text { id: labelText; text: card.label
                   textFormat: Text.PlainText
                   color: !card._live ? Theme.disabledText
                          : Theme.reduceTransparency
                            ? Theme.muted : Qt.rgba(1,1,1,0.92)
                   width: parent.width; elide: Text.ElideRight
                   font.family: Theme.font; font.pixelSize: Theme.subhead; font.weight: Font.DemiBold }
            Text { id: valueText; text: card.value
                   textFormat: Text.PlainText
                   color: !card._live ? Theme.disabledText
                          : Theme.reduceTransparency
                            ? Theme.text : "white"
                   elide: Text.ElideRight
                   width: parent.width
                   font.family: Theme.font; font.pixelSize: Theme.title1
                   font.weight: Font.Light }
            Text { text: card.sub
                   textFormat: Text.PlainText
                   color: !card._live ? Theme.disabledText
                          : Theme.reduceTransparency
                            ? Theme.muted : Qt.rgba(1,1,1,0.92)
                   width: parent.width
                   wrapMode: Text.Wrap; maximumLineCount: 2
                   elide: Text.ElideRight; lineHeight: Theme.lineHeightBody
                   font.family: Theme.font; font.pixelSize: Theme.subhead } }
        // Elided label/value get the full text on hover/focus
        // (F3); Esc dismisses it.
        readonly property bool _tipRaw: card._live
            && (labelText.truncated || valueText.truncated)
            && (cardHover.containsMouse || card.activeFocus)
        readonly property bool _tipWanted: card._tipRaw
            && !card._tipDismissed
        on_TipRawChanged: if (!card._tipRaw)
            card._tipDismissed = false
        GlassTooltip { text: card.label + ": " + card.value
                       shown: card._tipWanted; above: false }
    }

    // Pure content ground (white light / near-black dark); glass is
    // chrome only — floating sidebar + toolbar capsules float over it.
    Rectangle { anchors.fill: parent; z: -2
                radius: win.chromeActive ? Theme.windowRadius : 0
                gradient: Gradient {
                    GradientStop { position: 0; color: win.heroTop()
                        Behavior on color { ColorAnimation {
                            duration: Theme.fadeMs } } }
                    GradientStop { position: 1; color: win.heroBottom()
                        Behavior on color { ColorAnimation {
                            duration: Theme.fadeMs } } } } }
    // Legibility scrim over the sky. Measured over every sky
    // kind and gradient position, card fill (white 0.16)
    // included: the old 0.20 -> 0.42 scrim left 0.65-alpha
    // subheads at ~2.5:1 on snow/clear and even 0.88 ink at
    // ~3.3:1 -- the "solid white past 4.5:1" claim ignored the
    // card fill lightening the ground. A black gradient
    // (0.38 top -> 0.60 bottom, hue preserved) plus card ink
    // raised to >= 0.90 puts the worst sky (clear/snow) at
    // 4.53:1 and hero 0.85 ink at ~6:1; the sidebar plate is
    // opaque over it. Alert-plate ink stays 0.65/0.75: on the
    // dark-red plate that already measures ~5.9:1.
    Rectangle { anchors.fill: parent; z: -1
                radius: win.chromeActive ? Theme.windowRadius : 0
                gradient: Gradient {
                    // Empty state has no cards to protect:
                    // keep the sky bright, scrim only enough
                    // for the white empty-state ink.
                    GradientStop { position: 0
                                   color: Qt.rgba(0, 0, 0,
                                       win.hasData ? 0.38 : 0.16) }
                    GradientStop { position: 1
                                   color: Qt.rgba(0, 0, 0,
                                       win.hasData ? 0.60 : 0.30) } } }

    // ---- Toolbar: transparent, grouped icon capsules ----------------
    GlassToolbar {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.leftMargin: win.sidebarOpen ? Theme.sidebarWidth + 16 : 0
        Behavior on anchors.leftMargin { NumberAnimation {
            duration: Theme.sidebarAnimMs; easing.type: Easing.OutCubic } }
        anchors.right: parent.right; height: Theme.toolbarHeight; z: 20
        Row { anchors.left: parent.left
              anchors.leftMargin: win.sidebarOpen ? -68 : 14
              anchors.verticalCenter: parent.verticalCenter; spacing: 10
            TrafficLights { visible: !win.sidebarOpen
                anchors.verticalCenter: parent.verticalCenter
                onCloseClicked: win.close()
                onMinimiseClicked: win.showMinimized()
                onZoomClicked: win.toggleMaximised() }
            GlassGroup {
                GlassSidebarToggle { sidebarOpen: win.sidebarOpen
                    onToggled: win.sidebarOpen = !win.sidebarOpen } } }
        Row { anchors.right: parent.right; anchors.rightMargin: 54
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { id: searchField; width: 0; visible: false
                             search: true; clearButton: true; label: qsTr("Search for a place")
                             placeholder: qsTr("Search for a place")
                             onTextChanged: {
                                 win.searchOpen = text.trim().length >= 2
                                 searchTimer.restart()
                             }
                             onAccepted: {
                                 if (Weather.searchResults.length > 0) {
                                     win.addSearchRow(Math.max(0, Math.min(
                                         win.searchHighlight,
                                         Weather.searchResults.length - 1)))
                                 } else if (!Weather.searching
                                            && text.trim().length > 0) {
                                     Weather.addPlace(text)
                                     text = ""; sideSearchField.text = ""
                                     win.searchOpen = false
                                 }
                             } }
            Timer { id: searchTimer; interval: 80
                    onTriggered: Weather.searchPlaces(searchField.text) }
            // No globe/refresh capsules in the toolbar (r1
            // t=720s: sidebar toggle only); refresh is in the
            // menu, current location is the sidebar's top row.
            }
    }

    // Reorder the selected place in the sidebar (persisted order).
    Shortcut { sequence: "Ctrl+Shift+Up"
               enabled: Weather.selectedIndex > 0
               onActivated: Weather.movePlaceBy(Weather.selectedIndex, -1) }
    Shortcut { sequence: "Ctrl+Shift+Down"
               enabled: Weather.selectedIndex >= 0
                        && Weather.selectedIndex < Weather.places.length - 1
               onActivated: Weather.movePlaceBy(Weather.selectedIndex, 1) }
    Shortcut { sequence: "Ctrl+Shift+P"
               enabled: win.place !== null
               onActivated: Weather.togglePin(Weather.selectedIndex) }
    Shortcut { sequence: "Ctrl+R"
               enabled: win.place !== null && !Weather.busy
               onActivated: Weather.refreshPlace(Weather.selectedIndex) }
    Shortcut { sequence: "Ctrl+Shift+C"
               enabled: win.hasData
               onActivated: win.copySummary() }
    Shortcut { sequence: "Ctrl+Shift+M"
               enabled: win.hasData
               onActivated: win.copySummaryMarkdown() }
    Shortcut { sequence: "Ctrl+Shift+E"
               enabled: win.hasData
               onActivated: win.copyHourlyCsv() }
    Shortcut { sequence: "Ctrl+Shift+T"
               enabled: win.hasData
               onActivated: win.copyHourlyMarkdown() }
    // Ctrl+1..9 select a saved place by sidebar position
    // (out-of-range digits are ignored by the backend setter).
    Shortcut { sequence: "Ctrl+1"
               enabled: Weather.places.length >= 1
               onActivated: Weather.selectedIndex = 0 }
    Shortcut { sequence: "Ctrl+2"
               enabled: Weather.places.length >= 2
               onActivated: Weather.selectedIndex = 1 }
    Shortcut { sequence: "Ctrl+3"
               enabled: Weather.places.length >= 3
               onActivated: Weather.selectedIndex = 2 }
    Shortcut { sequence: "Ctrl+4"
               enabled: Weather.places.length >= 4
               onActivated: Weather.selectedIndex = 3 }
    Shortcut { sequence: "Ctrl+5"
               enabled: Weather.places.length >= 5
               onActivated: Weather.selectedIndex = 4 }
    Shortcut { sequence: "Ctrl+6"
               enabled: Weather.places.length >= 6
               onActivated: Weather.selectedIndex = 5 }
    Shortcut { sequence: "Ctrl+7"
               enabled: Weather.places.length >= 7
               onActivated: Weather.selectedIndex = 6 }
    Shortcut { sequence: "Ctrl+8"
               enabled: Weather.places.length >= 8
               onActivated: Weather.selectedIndex = 7 }
    Shortcut { sequence: "Ctrl+9"
               enabled: Weather.places.length >= 9
               onActivated: Weather.selectedIndex = 8 }
    Shortcut { sequence: "Escape"
               enabled: win.searchOpen && !removeAlert.shown
               onActivated: win.searchOpen = false }
    // Click-away layer for the search dropdown (detail side
    // only: sidebar/search-field clicks must not be eaten).
    MouseArea { anchors.top: parent.top; anchors.bottom: parent.bottom
                anchors.right: parent.right
                anchors.left: parent.left
                anchors.leftMargin: win.sidebarOpen ? Theme.sidebarWidth : 0
                z: 15; visible: win.searchOpen
                onClicked: win.searchOpen = false }

    // Transient copy feedback pill (never blocks clicks).
    Rectangle { z: 29; anchors.fill: copyPill
                anchors.margins: -2
                anchors.topMargin: 4; anchors.bottomMargin: -6
                radius: copyPill.radius + 2; color: Theme.shadowSoft
                opacity: Theme.reduceTransparency ? 0
                         : copyPill.opacity * 0.55; visible: copyPill.visible }
    GlassPanel { id: copyPill; z: 30; radius: 19; color: Theme.panelGlass
                 visible: opacity > 0.01
                 opacity: win.copyNote.length > 0 ? 1 : 0
                 Behavior on opacity { NumberAnimation {
                     duration: Theme.fadeMs } }
                 anchors.bottom: parent.bottom; anchors.bottomMargin: 22
                 anchors.horizontalCenter: parent.horizontalCenter
                 anchors.horizontalCenterOffset: win.sidebarOpen ? Theme.sidebarWidth / 2 : 0
                 width: Math.min(copyNoteText.implicitWidth + 32,
                                parent.width
                                - (win.sidebarOpen ? Theme.sidebarWidth : 0)
                                - 48)
                 Accessible.role: Accessible.AlertMessage
                 Accessible.name: win.copyNote
                 height: 38
        Text { id: copyNoteText; anchors.centerIn: parent
               textFormat: Text.PlainText
               width: parent.width - 32; elide: Text.ElideRight
               horizontalAlignment: Text.AlignHCenter
               text: win.copyNote; color: Theme.text
               font.family: Theme.font; font.pixelSize: Theme.fontSize
               font.weight: Font.DemiBold } }

    property int menuPlaceIndex: -1
    GlassContextMenu { id: placeMenu
        model: [{ label: qsTr("Rename Place…"), id: "rename" },
                { label: qsTr("Edit Note…"), id: "note" },
                { label: qsTr("Pin / Unpin Place"), id: "pin" },
                { label: qsTr("Move Place Up"), id: "up",
                  enabled: win.menuPlaceIndex > 0 },
                { label: qsTr("Move Place Down"), id: "down",
                  enabled: win.menuPlaceIndex >= 0
                      && win.menuPlaceIndex < Weather.places.length - 1 },
                { separator: true },
                { label: qsTr("Remove Place…"), id: "remove",
                  danger: true }]
        onTriggered: (index, id) => {
            var i = win.menuPlaceIndex; if (i < 0) return
            if (id === "rename") win.requestRenamePlace(i)
            else if (id === "note") win.requestEditNote(i)
            else if (id === "pin") Weather.togglePin(i)
            else if (id === "up") Weather.movePlaceBy(i, -1)
            else if (id === "down") Weather.movePlaceBy(i, 1)
            else if (id === "remove") win.requestRemovePlace(i) } }
    GlassContextMenu { id: heroMenu
        model: [{ label: qsTr("Copy Weather Summary"), id: "copy",
                  enabled: win.hasData },
                { label: qsTr("Edit Note…"), id: "note",
                  enabled: win.place !== null },
                { label: qsTr("Refresh Place"), id: "refresh",
                  enabled: win.place !== null }]
        onTriggered: (index, id) => {
            if (id === "copy") win.copySummary()
            else if (id === "note")
                win.requestEditNote(Weather.selectedIndex)
            else if (id === "refresh")
                Weather.refreshPlace(Weather.selectedIndex) } }
    // ---- Search suggestions ------------------------------------------
    Rectangle { z: 15; anchors.fill: searchPanel
                anchors.margins: -2
                anchors.topMargin: 4; anchors.bottomMargin: -6
                radius: searchPanel.radius + 2; color: Theme.shadowSoft
                opacity: Theme.reduceTransparency ? 0
                         : searchPanel.opacity * 0.55
                visible: searchPanel.visible }
    GlassPanel {
        id: searchPanel
        z: 16; visible: opacity > 0.01
        opacity: win.searchOpen ? 1 : 0
        scale: win.searchOpen || Theme.reduceMotion
               ? 1 : Theme.popoverScaleFrom
        transformOrigin: Item.TopLeft
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs
                                         : Theme.popoverInMs } }
        Behavior on scale { NumberAnimation {
            duration: Theme.reduceMotion ? 0 : Theme.popoverInMs
            easing.type: Easing.OutCubic } }
        // Below the sidebar search field it belongs to (field
        // ends at y=88); toolbar+6 covered the field itself.
        anchors.top: parent.top; anchors.topMargin: 94
        anchors.left: parent.left; anchors.leftMargin: 20
        // Clamp to the window so the popover never overhangs
        // the right edge on a narrow window (batch33).
        width: Math.min(340, win.width - 40); radius: 14
        // Near-opaque popover material: glassStrong alone let the
        // sidebar "Current Location" text ghost through the first
        // result row (batch3 click w02); fill must occlude
        // (batch1142 F1: panelGlass frost, glassStrong ghosted).
        color: Theme.panelGlass
        implicitHeight: Math.min(searchCol.implicitHeight + 12,
                                 win.height - Theme.toolbarHeight - 24)
        Flickable { anchors.fill: parent; anchors.margins: 6
                    clip: true; contentWidth: width
                    contentHeight: searchCol.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
        Column { id: searchCol; width: parent.width
                 spacing: 2
            Text { visible: Weather.searching
                   Accessible.role: Accessible.StaticText
                   Accessible.name: text
                   text: qsTr("Searching…"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   leftPadding: 8; topPadding: 6; bottomPadding: 6 }
            Text { visible: !Weather.searching
                   textFormat: Text.PlainText
                           && Weather.searchNote.length > 0
                   Accessible.role: Accessible.StaticText
                   Accessible.name: Weather.searchNote
                   text: Weather.searchNote; color: Theme.muted
                   wrapMode: Text.Wrap; width: parent.width - 16
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   leftPadding: 8; topPadding: 6; bottomPadding: 6 }
            Repeater { model: Weather.searchResults
                Rectangle { id: searchRow
                            required property var modelData
                            required property int index
                            width: searchCol.width; height: Theme.rowHeight; radius: Theme.radiusRow
                            activeFocusOnTab: true
                            Keys.onSpacePressed: win.addSearchRow(searchRow.index)
                            Keys.onReturnPressed: win.addSearchRow(searchRow.index)
                            Keys.onEnterPressed: win.addSearchRow(searchRow.index)
                            scale: rowArea.pressed && !Theme.reduceMotion
                                   ? 0.99 : 1
                            Behavior on scale { NumberAnimation {
                                duration: Theme.reduceMotion ? 0
                                          : Theme.pressMs
                                easing.type: Easing.OutCubic } }
                            border.width: activeFocus ? 1 : 0
                            border.color: Theme.focusRing
                            color: rowArea.containsMouse || activeFocus
                                   || searchRow.index === win.searchHighlight
                                   ? Theme.selection : "transparent"
                            Behavior on color { ColorAnimation {
                                duration: Theme.fadeMs } }
                    Column { anchors.left: parent.left; anchors.leftMargin: 12
                             anchors.verticalCenter: parent.verticalCenter
                             spacing: 2
                        Text { text: searchRow.modelData.name
                               textFormat: Text.PlainText
                               width: searchRow.width - 48
                               elide: Text.ElideRight
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.fontSize; font.weight: Font.DemiBold }
                        Text { text: searchRow.modelData.region
                               textFormat: Text.PlainText
                               width: searchRow.width - 48
                               elide: Text.ElideRight
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.subhead } }
                    GlassIcon { anchors.right: parent.right
                                anchors.rightMargin: 12
                                anchors.verticalCenter: parent.verticalCenter
                                name: "plus"; width: 16; height: 16
                                color: Theme.accentText }
                    Accessible.role: Accessible.Button
                    Accessible.focusable: true
                    Accessible.name: searchRow.modelData.name
                        + (searchRow.modelData.region
                           ? ", " + searchRow.modelData.region : "")
                    Accessible.description:
                        qsTr("Press to add this place")
                    Accessible.onPressAction:
                        win.addSearchRow(searchRow.index)
                    MouseArea { id: rowArea; anchors.fill: parent
                                hoverEnabled: true
                                onClicked:
                                    win.addSearchRow(searchRow.index)
                                } } } } }
    }

    Row { anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true
        // ---- Integrated places sidebar (flush, full height) --------
        Item { width: win.sidebarOpen ? Theme.sidebarWidth : 0
               height: parent.height; clip: true
               Behavior on width { NumberAnimation {
                   duration: Theme.sidebarAnimMs; easing.type: Easing.OutCubic } }
            // Frosted sky glass over the sky ground: sky colour
            // carries the sidebar in both themes, flush to the
            // window edge like every other sidebar (Dec 23).
            GlassSidebar { anchors.fill: parent
                visible: win.sidebarOpen; scrollEdge: true
                color: Theme.sidebarGlass
                Flickable { id: sideFlick
                            anchors.fill: parent; clip: true
                            contentHeight: sideCol.height + 24
                            boundsBehavior: Flickable.DragAndOvershootBounds
                            flickDeceleration: 2200
                            maximumFlickVelocity: 4200
                    Column { id: sideCol; x: 12; y: 12
                             width: parent.width - 24; spacing: 8
                        Item { width: parent.width; height: 28
                            TrafficLights { anchors.left: parent.left
                                            anchors.leftMargin: 2
                                            anchors.verticalCenter: parent.verticalCenter
                                            onCloseClicked: win.close()
                                            onMinimiseClicked: win.showMinimized()
                                            onZoomClicked: win.toggleMaximised() } }
                        // On-sky search capsule (r1 t=720s):
                        // the sidebar is dark teal over sky in
                        // BOTH themes, so ink/placeholder are
                        // fixed white-alpha -- GlassTextField's
                        // Theme.muted placeholder went near-black
                        // in light theme, and its text started
                        // under the overlaid magnifier.
                        Rectangle { id: sideSearchField
                            width: parent.width; height: Theme.searchHeight
                            radius: height / 2
                            color: Theme.dark ? Qt.rgba(0, 0, 0, 0.28)
                                              : Qt.rgba(0, 0, 0, 0.06)
                            border.width: 1
                            border.color: sideInput.activeFocus
                                          ? (Theme.dark ? Qt.rgba(1,1,1,0.55)
                                                        : Qt.rgba(0,0,0,0.35))
                                          : (Theme.dark ? Qt.rgba(1,1,1,0.25)
                                                        : Qt.rgba(0,0,0,0.12))
                            Behavior on border.color { ColorAnimation {
                                duration: Theme.fadeMs } }
                            property alias text: sideInput.text
                            signal accepted()
                            GlassIcon { name: "search"; width: 14; height: 14
                                color: win.sideMuted
                                anchors.left: parent.left
                                anchors.leftMargin: 12
                                anchors.verticalCenter: parent.verticalCenter }
                            TextInput { id: sideInput
                                anchors.fill: parent
                                anchors.leftMargin: 32
                                anchors.rightMargin: 12
                                verticalAlignment: TextInput.AlignVCenter
                                clip: true; color: win.sideInk
                                font.family: Theme.font
                                font.pixelSize: Theme.fontSize
                                selectionColor: Theme.selection
                                selectedTextColor: win.sideInk
                                Accessible.role: Accessible.EditableText
                                Accessible.name: qsTr("Search")
                                onTextChanged: searchField.text = text
                                onActiveFocusChanged:
                                    if (activeFocus) win.reopenSearch()
                                Keys.onDownPressed: {
                                    win.searchOpen = true
                                    win.searchHighlight = Math.min(
                                        Weather.searchResults.length - 1,
                                        win.searchHighlight + 1) }
                                Keys.onUpPressed:
                                    win.searchHighlight = Math.max(
                                        0, win.searchHighlight - 1)
                                onAccepted: sideSearchField.accepted() }
                            Text { visible: sideInput.text.length === 0
                                anchors.fill: parent
                                anchors.leftMargin: 32
                                anchors.rightMargin: 12
                                verticalAlignment: Text.AlignVCenter
                                elide: Text.ElideRight
                                text: qsTr("Search")
                                color: win.sideMuted
                                font.family: Theme.font
                                font.pixelSize: Theme.fontSize }
                            // Press while already focused: no focus
                            // change fires, and a TapHandler is
                            // cancelled by the TextInput's grab
                            // (real click test), so observe the
                            // press here, pass it through unaccepted.
                            MouseArea { anchors.fill: parent
                                cursorShape: Qt.IBeamCursor
                                propagateComposedEvents: true
                                onPressed: mouse => {
                                    win.reopenSearch()
                                    mouse.accepted = false } }
                            onAccepted: searchField.accepted() }
                        Rectangle { id: locRow
                                    // Always present (mac grammar:
                                    // Current Location lives at the
                                    // top of the sidebar list). It
                                    // used to vanish once any place
                                    // existed, leaving no location
                                    // button anywhere in the window.
                                    width: parent.width
                                    height: 44
                                    radius: Theme.radiusRow
                                    color: locArea.containsMouse
                                           ? (Theme.dark ? Qt.rgba(1,1,1,0.14)
                                                         : Qt.rgba(0,0,0,0.06))
                                           : "transparent"
                                    Behavior on color { ColorAnimation {
                                        duration: Theme.fadeMs } }
                            border.width: locRow.activeFocus ? 1 : 0
                            border.color: Theme.focusRing
                            activeFocusOnTab: !Weather.locating
                            Keys.onSpacePressed: {
                                if (!Weather.locating)
                                    Weather.useCurrentLocation() }
                            Keys.onReturnPressed: {
                                if (!Weather.locating)
                                    Weather.useCurrentLocation() }
                            Keys.onEnterPressed: {
                                if (!Weather.locating)
                                    Weather.useCurrentLocation() }
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("Use Current Location")
                            Accessible.description: win.currentSubtitle()
                            Accessible.onPressAction: {
                                if (!Weather.locating)
                                    Weather.useCurrentLocation() }
                            scale: locArea.pressed && !Weather.locating
                                   && !Theme.reduceMotion
                                   ? 0.99 : 1
                            Behavior on scale { NumberAnimation {
                                duration: Theme.reduceMotion ? 0
                                          : Theme.pressMs
                                easing.type: Easing.OutCubic } }
                            Row { anchors.left: parent.left
                                  anchors.leftMargin: 8
                                  anchors.right: parent.right
                                  anchors.rightMargin: 8
                                  anchors.verticalCenter: parent.verticalCenter
                                  spacing: 8
                                // Filled location arrow (mac
                                // location.fill), accent-tinted
                                // like the reference; the old
                                // globe ring read as a web button.
                                GlassIcon { name: "location"; width: 16
                                            height: 16
                                            color: Weather.locating
                                                ? win.sideMuted
                                                : Theme.accentText
                                            anchors.verticalCenter: parent.verticalCenter }
                                Column { anchors.verticalCenter: parent.verticalCenter
                                         // Row width minus arrow,
                                         // spacing and (when shown)
                                         // the refresh glyph; -52
                                         // truncated the subtitle.
                                         width: parent.width - 24
                                             - (win.currentPlace !== null
                                                && !Weather.locating
                                                ? 22 : 0)
                                         spacing: 0
                                    Text { width: parent.width
                                           textFormat: Text.PlainText
                                           elide: Text.ElideRight
                                           color: Weather.locating
                                                  ? win.sideMuted : win.sideInk
                                           font.family: Theme.font
                                           font.pixelSize: Theme.fontSize
                                           font.weight: Font.DemiBold
                                           text: win.currentPlace
                                               && win.currentPlace.name
                                                  !== "Current Location"
                                               ? win.displayName(win.currentPlace)
                                               : qsTr("Current Location") }
                                    Text { width: parent.width
                                           textFormat: Text.PlainText
                                           elide: Text.ElideRight
                                           color: win.sideMuted
                                           font.family: Theme.font
                                           font.pixelSize: Theme.subhead
                                           text: win.currentSubtitle() } }
                                GlassIcon { name: "refresh"; width: 14
                                            height: 14; color: win.sideMuted
                                            visible: win.currentPlace !== null
                                                && !Weather.locating
                                            anchors.verticalCenter: parent.verticalCenter } }
                            MouseArea { id: locArea; anchors.fill: parent
                                        hoverEnabled: true
                                        enabled: !Weather.locating
                                        onClicked: Weather.useCurrentLocation() } }
                        Text { visible: Weather.locationNote.length > 0
                               textFormat: Text.PlainText
                               width: parent.width; wrapMode: Text.Wrap
                               color: win.sideMuted; font.family: Theme.font
                               font.pixelSize: Theme.subhead; lineHeight: Theme.lineHeightBody
                               leftPadding: 4; rightPadding: 4
                               Accessible.role: Accessible.StaticText
                               Accessible.name: Weather.locationNote
                               text: Weather.locationNote }
                        Repeater { id: placeRepeater
                                   model: Weather.places
                            Rectangle { id: placeCard
                                required property var modelData
                                required property int index
                                readonly property bool sel:
                                    Weather.selectedIndex === placeCard.index
                                // Hover covers the card plus its hover
                                // buttons (their MouseAreas sit on top,
                                // so cardArea alone would flicker off).
                                readonly property bool hovered:
                                    cardArea.containsMouse
                                    || removeArea.containsMouse
                                    || pinArea.containsMouse
                                    || moveUpArea.containsMouse
                                    || moveDownArea.containsMouse
                                readonly property bool chromeFocus:
                                    placeCard.hovered || placeCard.activeFocus
                                    || removeBtn.activeFocus
                                    || pinBtn.activeFocus
                                    || moveUpBtn.activeFocus
                                    || moveDownBtn.activeFocus
                                width: sideCol.width; height: 80; radius: Theme.radiusCard; clip: true
                                // Still card; hover shows its buttons,
                                // selection/focus is the border.
                                border.width: 1
                                border.color: placeCard.activeFocus
                                              || placeCard.sel
                                              ? Qt.rgba(1,1,1,0.9)
                                              : Qt.rgba(1,1,1,0.25)
                                activeFocusOnTab: placeCard.sel
                                onActiveFocusChanged:
                                    if (activeFocus)
                                        win.ensureVisible(sideFlick,
                                                          placeCard)
                                Keys.onSpacePressed:
                                    Weather.selectedIndex = placeCard.index
                                Keys.onReturnPressed:
                                    Weather.selectedIndex = placeCard.index
                                Keys.onEnterPressed:
                                    Weather.selectedIndex = placeCard.index
                                Keys.onUpPressed: {
                                    var i = Math.max(0, placeCard.index - 1)
                                    Weather.selectedIndex = i
                                    var it = placeRepeater.itemAt(i)
                                    if (it) it.forceActiveFocus() }
                                Keys.onDownPressed: {
                                    var i = Math.min(
                                        Weather.places.length - 1,
                                        placeCard.index + 1)
                                    Weather.selectedIndex = i
                                    var it = placeRepeater.itemAt(i)
                                    if (it) it.forceActiveFocus() }
                                Keys.onDeletePressed:
                                    win.requestRemovePlace(placeCard.index)
                                Keys.onPressed: event => {
                                    if (event.key === Qt.Key_F2) {
                                        win.requestRenamePlace(
                                            placeCard.index)
                                        event.accepted = true }
                                    else if (event.key === Qt.Key_P) {
                                        Weather.togglePin(placeCard.index)
                                        event.accepted = true } }
                                Behavior on border.color { ColorAnimation {
                                    duration: Theme.fadeMs } }
                                Accessible.role: Accessible.ListItem
                                Accessible.name: win.displayName(placeCard.modelData)
                                    + ", " + placeCard.modelData.region
                                Accessible.description:
                                    (placeCard.sel
                                     ? qsTr("Selected. ") : "")
                                    + (placeCard.modelData.hasData
                                       ? placeCard.modelData.condition
                                         + (placeCard.modelData.stale
                                            ? qsTr(", stale") : "")
                                       : qsTr("No forecast yet"))
                                    + (placeCard.modelData.pinned
                                       ? qsTr(", pinned") : "")
                                    + qsTr(". Press to select. Delete removes, F2 renames, P pins or unpins.")
                                Accessible.onPressAction:
                                    Weather.selectedIndex = placeCard.index
                                gradient: Gradient {
                                    GradientStop { position: 0
                                        color: placeCard.modelData.hasData
                                            && placeCard.modelData.kind === "cloud"
                                            ? "#54626d" : "#256f9f" }
                                    GradientStop { position: 1
                                        color: placeCard.modelData.hasData
                                            && placeCard.modelData.kind === "cloud"
                                            ? "#55636e" : "#2c6d9c" } }
                                Behavior on color { ColorAnimation {
                                    duration: Theme.fadeMs } }
                                scale: cardArea.pressed
                                       && !Theme.reduceMotion ? 0.99 : 1
                                Behavior on scale { NumberAnimation {
                                    duration: Theme.reduceMotion ? 0
                                              : Theme.pressMs
                                    easing.type: Easing.OutCubic } }
                                Rectangle { anchors.fill: parent
                                            radius: Theme.radiusCard
                                            color: "white"
                                            opacity: placeCard.hovered
                                                     ? 0.08 : 0
                                            Behavior on opacity {
                                                NumberAnimation {
                                                    duration: Theme.hoverMs } } }
                                Column { anchors.left: parent.left
                                         anchors.leftMargin:
                                             placeCard.modelData.pinned
                                             ? 28 : 12
                                         anchors.verticalCenter: parent.verticalCenter
                                         // Bound by temp column:
                                         // fixed width slid under
                                         // H:/L: on cold days.
                                         width: Math.max(64, Math.min(
                                             placeCard.modelData.pinned
                                                 ? 102 : 118,
                                             parent.width - tempCol.width
                                                 - (placeCard.modelData.pinned
                                                    ? 52 : 36)))
                                         spacing: 2
                                    Row { width: parent.width; spacing: 4
                                        // Mac grammar: the
                                        // current-location card
                                        // carries the location
                                        // arrow beside its name.
                                        GlassIcon { name: "location"
                                            width: 12; height: 12
                                            color: "white"
                                            visible: placeCard.modelData.isCurrentLocation === true
                                            anchors.verticalCenter: parent.verticalCenter }
                                        Text { text: win.displayName(placeCard.modelData)
                                               textFormat: Text.PlainText
                                               width: parent.width
                                                   - (placeCard.modelData.isCurrentLocation
                                                      ? 16 : 0)
                                               elide: Text.ElideRight
                                               color: "white"
                                               font.family: Theme.font
                                               font.pixelSize: Theme.title3
                                               font.weight: Font.DemiBold
                                               anchors.verticalCenter: parent.verticalCenter } }
                                    Text { width: parent.width
                                           textFormat: Text.PlainText
                                           elide: Text.ElideRight
                                           color: Qt.rgba(1,1,1,0.9)
                                           font.family: Theme.font
                                           font.pixelSize: Theme.subhead
                                           // Reference: place-local time
                                           // (region when no forecast yet).
                                           text: placeCard.modelData.hasData
                                               ? win.placeTime(placeCard.modelData)
                                                 + (win.clockTick, "")
                                               : placeCard.modelData.region }
                                    Item { width: 1; height: 8 }
                                    Text { color: Qt.rgba(1,1,1,0.9)
                                           textFormat: Text.PlainText
                                           font.family: Theme.font
                                           font.pixelSize: Theme.subhead
                                           width: parent.width
                                           elide: Text.ElideRight
                                           text: (placeCard.modelData.isCurrentLocation
                                                      ? qsTr("Current Location · ") : "")
                                               + (placeCard.modelData.hasData
                                               ? placeCard.modelData.condition
                                                 + (placeCard.modelData.stale
                                                        ? qsTr(" · stale") : "")
                                               : qsTr("No forecast yet")) } }
                                Column { id: tempCol
                                         anchors.right: parent.right
                                         anchors.rightMargin: 12
                                         anchors.verticalCenter: parent.verticalCenter
                                         spacing: 0
                                    Text { anchors.right: parent.right
                                           textFormat: Text.PlainText
                                           text: placeCard.modelData.hasData
                                               ? win.temp(placeCard.modelData.temp)
                                               : "—"
                                           color: "white"
                                           font.family: Theme.font
                                           font.pixelSize: Theme.title1
                                           font.weight: Font.Light }
                                    Text { anchors.right: parent.right
                                           textFormat: Text.PlainText
                                           visible: placeCard.modelData.hasData === true
                                           color: Qt.rgba(1,1,1,0.9)
                                           font.family: Theme.font
                                           font.pixelSize: Theme.subhead
                                           text: qsTr("H:") + win.temp(placeCard.modelData.hi)
                                               + qsTr("  L:") + win.temp(placeCard.modelData.lo) } }
                                // Pinned marker (star = pinned to top).
                                GlassIcon { name: "star"; width: 13
                                            height: 13; color: "white"
                                            anchors.top: parent.top
                                            anchors.topMargin: 7
                                            anchors.left: parent.left
                                            anchors.leftMargin: 8
                                            visible: placeCard.modelData.pinned === true }
                                // Severe-alert badge (count of alerts).
                                Rectangle { anchors.top: parent.top
                                            anchors.topMargin: 6
                                            anchors.right: parent.right
                                            anchors.rightMargin: 56
                                            height: 18; radius: 9
                                            width: badgeRow.implicitWidth + 12
                                            color: Theme.dangerFill
                                            visible: !!(placeCard.modelData.alerts
                                                && placeCard.modelData.alerts.length > 0)
                                    Row { id: badgeRow; anchors.centerIn: parent
                                          spacing: 3
                                        GlassIcon { name: "warning"; width: 11
                                                    height: 11; color: "white"
                                                    anchors.verticalCenter: parent.verticalCenter }
                                        Text { anchors.verticalCenter: parent.verticalCenter
                                               textFormat: Text.PlainText
                                               color: "white"
                                               font.family: Theme.font
                                               font.pixelSize: Theme.caption
                                               font.weight: Font.DemiBold
                                               text: placeCard.modelData.alerts
                                                   ? placeCard.modelData.alerts.length : "" } } }
                                MouseArea { id: cardArea; anchors.fill: parent
                                            hoverEnabled: true
                                            acceptedButtons: Qt.LeftButton | Qt.RightButton | Qt.MiddleButton
                                            property real pressY: 0
                                            property bool dragged: false
                                            onPressed: mouse => {
                                                pressY = mouse.y
                                                dragged = false }
                                            onPositionChanged: mouse => {
                                                if (pressed
                                                    && Math.abs(mouse.y - pressY) > 28)
                                                    dragged = true }
                                            onReleased: mouse => {
                                                if (dragged
                                                    && mouse.button === Qt.LeftButton) {
                                                    var to = Math.max(0, Math.min(
                                                        Weather.places.length - 1,
                                                        placeCard.index + Math.round(
                                                            (mouse.y - pressY) / 88)))
                                                    if (to !== placeCard.index)
                                                        Weather.movePlace(placeCard.index, to) } }
                                            onClicked: mouse => {
                                                if (mouse.button === Qt.RightButton) {
                                                    win.menuPlaceIndex = placeCard.index
                                                    var pt = cardArea.mapToItem(
                                                        win, mouse.x, mouse.y)
                                                    placeMenu.openAt(pt.x, pt.y)
                                                } else if (mouse.button === Qt.MiddleButton) {
                                                    Weather.selectedIndex = placeCard.index
                                                    win.copySummary()
                                                } else if (!dragged)
                                                    Weather.selectedIndex = placeCard.index }
                                            onDoubleClicked:
                                                win.requestRenamePlace(
                                                    placeCard.index) }
                                // Remove on hover (footer trash also works).
                                Rectangle { id: removeBtn
                                            anchors.top: parent.top
                                            anchors.topMargin: 6
                                            anchors.right: parent.right
                                            anchors.rightMargin: 6
                                            width: 20; height: 20; radius: 10
                                            visible: opacity > 0.01
                                            // Own focus included: tabbing
                                            // from the card to here used
                                            // to fade the focused button
                                            // to invisible.
                                            opacity: placeCard.chromeFocus
                                                     ? 1 : 0
                                            Accessible.role: Accessible.Button
                                            Accessible.name: qsTr("Remove %1")
                                                .arg(win.displayName(
                                                         placeCard.modelData))
                                            Accessible.onPressAction:
                                                win.requestRemovePlace(
                                                    placeCard.index)
                                            Behavior on opacity {
                                                NumberAnimation {
                                                    duration: Theme.fadeMs } }
                                            color: removeArea.containsMouse
                                                   ? Qt.rgba(0,0,0,0.55)
                                                   : Qt.rgba(0,0,0,0.35)
                                            Behavior on color {
                                                ColorAnimation {
                                                    duration: Theme.hoverMs } }
                                            border.width: activeFocus ? 1 : 0
                                            border.color: "white"
                                            activeFocusOnTab: true
                                            Keys.onSpacePressed:
                                                win.requestRemovePlace(
                                                    placeCard.index)
                                            Keys.onReturnPressed:
                                                win.requestRemovePlace(
                                                    placeCard.index)
                                            Keys.onEnterPressed:
                                                win.requestRemovePlace(
                                                    placeCard.index)
                                    GlassIcon { anchors.centerIn: parent
                                                name: "x"; width: 11; height: 11
                                                color: "white" }
                                    MouseArea { id: removeArea
                                        anchors.fill: parent; hoverEnabled: true
                                        onClicked: win.requestRemovePlace(
                                                       placeCard.index) } }
                                // Pin/unpin on hover or card focus
                                // (File menu, Ctrl+Shift+P and P on a
                                // focused card also work).
                                Rectangle { id: pinBtn
                                            anchors.top: parent.top
                                            anchors.topMargin: 6
                                            anchors.right: parent.right
                                            anchors.rightMargin: 30
                                            width: 20; height: 20; radius: 10
                                            visible: opacity > 0.01
                                            opacity: placeCard.chromeFocus
                                                     ? 1 : 0
                                            // Was mouse-only (remove/move
                                            // beside it are tabbable).
                                            border.width: activeFocus ? 1 : 0
                                            border.color: "white"
                                            activeFocusOnTab: true
                                            Keys.onSpacePressed:
                                                Weather.togglePin(placeCard.index)
                                            Keys.onReturnPressed:
                                                Weather.togglePin(placeCard.index)
                                            Keys.onEnterPressed:
                                                Weather.togglePin(placeCard.index)
                                            Accessible.role: Accessible.Button
                                            Accessible.focusable: true
                                            Accessible.name: (placeCard.modelData.pinned
                                                ? qsTr("Unpin %1")
                                                : qsTr("Pin %1"))
                                                .arg(win.displayName(
                                                         placeCard.modelData))
                                            Accessible.onPressAction:
                                                Weather.togglePin(placeCard.index)
                                            Behavior on opacity {
                                                NumberAnimation {
                                                    duration: Theme.fadeMs } }
                                            color: pinArea.containsMouse
                                                   ? Qt.rgba(0,0,0,0.55)
                                                   : Qt.rgba(0,0,0,0.35)
                                            Behavior on color {
                                                ColorAnimation {
                                                    duration: Theme.hoverMs } }
                                            scale: pinArea.pressed
                                                   && !Theme.reduceMotion
                                                   ? Theme.pressScaleIcon : 1
                                            Behavior on scale {
                                                NumberAnimation {
                                                    duration: Theme.reduceMotion
                                                        ? 0 : Theme.pressMs
                                                    easing.type: Easing.OutCubic } }
                                    GlassIcon { anchors.centerIn: parent
                                                name: "star"
                                                width: 11; height: 11
                                                color: placeCard.modelData.pinned
                                                       ? "#f2d13d" : "white" }
                                    MouseArea { id: pinArea
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                onClicked: Weather.togglePin(
                                                               placeCard.index) } }
                                // Reorder on hover (File menu +
                                // Ctrl+Shift+Up/Down also work); the
                                // end buttons dim instead of vanishing
                                // so the pair never jumps around.
                                Row { anchors.bottom: parent.bottom
                                      anchors.bottomMargin: 6
                                      anchors.right: parent.right
                                      anchors.rightMargin: 6; spacing: 4
                                      visible: opacity > 0.01
                                      opacity: (placeCard.chromeFocus)
                                               && Weather.places.length > 1
                                               ? 1 : 0
                                      Behavior on opacity {
                                          NumberAnimation {
                                              duration: Theme.fadeMs } }
                                    Rectangle { id: moveUpBtn
                                                width: 20; height: 20; radius: 10
                                                color: moveUpArea.containsMouse
                                                       ? Qt.rgba(0,0,0,0.55)
                                                       : Qt.rgba(0,0,0,0.35)
                                                Behavior on color {
                                                    ColorAnimation {
                                                        duration: Theme.hoverMs } }
                                                border.width: activeFocus ? 1 : 0
                                                border.color: "white"
                                                activeFocusOnTab:
                                                    placeCard.index > 0
                                                Keys.onSpacePressed:
                                                    Weather.movePlaceBy(
                                                        placeCard.index, -1)
                                                Keys.onReturnPressed:
                                                    Weather.movePlaceBy(
                                                        placeCard.index, -1)
                                                Keys.onEnterPressed:
                                                    Weather.movePlaceBy(
                                                        placeCard.index, -1)
                                                opacity: placeCard.index > 0
                                                         ? 1 : 0.35
                                        Accessible.role: Accessible.Button
                                        Accessible.name: qsTr("Move %1 up")
                                            .arg(win.displayName(placeCard.modelData))
                                        Accessible.description:
                                            placeCard.index > 0 ? ""
                                            : qsTr("Already first")
                                        Accessible.onPressAction: {
                                            if (placeCard.index > 0)
                                                Weather.movePlaceBy(
                                                    placeCard.index, -1) }
                                        GlassIcon { anchors.centerIn: parent
                                                    name: "chevron-down"
                                                    rotation: 180
                                                    width: 11; height: 11
                                                    color: "white" }
                                        MouseArea { id: moveUpArea
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            enabled: placeCard.index > 0
                                            onClicked: Weather.movePlaceBy(
                                                           placeCard.index, -1) } }
                                    Rectangle { id: moveDownBtn
                                                width: 20; height: 20; radius: 10
                                                color: moveDownArea.containsMouse
                                                       ? Qt.rgba(0,0,0,0.55)
                                                       : Qt.rgba(0,0,0,0.35)
                                                Behavior on color {
                                                    ColorAnimation {
                                                        duration: Theme.hoverMs } }
                                                border.width: activeFocus ? 1 : 0
                                                border.color: "white"
                                                activeFocusOnTab: placeCard.index
                                                    < Weather.places.length - 1
                                                Keys.onSpacePressed:
                                                    Weather.movePlaceBy(
                                                        placeCard.index, 1)
                                                Keys.onReturnPressed:
                                                    Weather.movePlaceBy(
                                                        placeCard.index, 1)
                                                Keys.onEnterPressed:
                                                    Weather.movePlaceBy(
                                                        placeCard.index, 1)
                                                opacity: placeCard.index
                                                         < Weather.places.length - 1
                                                         ? 1 : 0.35
                                        Accessible.role: Accessible.Button
                                        Accessible.name: qsTr("Move %1 down")
                                            .arg(win.displayName(placeCard.modelData))
                                        Accessible.description:
                                            placeCard.index
                                                < Weather.places.length - 1
                                            ? "" : qsTr("Already last")
                                        Accessible.onPressAction: {
                                            if (placeCard.index
                                                    < Weather.places.length - 1)
                                                Weather.movePlaceBy(
                                                    placeCard.index, 1) }
                                        GlassIcon { anchors.centerIn: parent
                                                    name: "chevron-down"
                                                    width: 11; height: 11
                                                    color: "white" }
                                        MouseArea { id: moveDownArea
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            enabled: placeCard.index
                                                     < Weather.places.length - 1
                                            onClicked: Weather.movePlaceBy(
                                                           placeCard.index, 1) } } }
                                } } } } } }

        // ---- Detail ---------------------------------------------------
        Flickable { id: detailFlick
                    width: parent.width - (win.sidebarOpen ? Theme.sidebarWidth : 0); height: parent.height
                    clip: true; contentHeight: mainCol.height + 24
                    activeFocusOnTab: true
                    Accessible.role: Accessible.Pane
                    Accessible.name: qsTr("Forecast")
                    // No Keys.onHome/End/PageUp/PageDownPressed in
                    // QtQuick: any one fails the whole component
                    // load. Generic dispatch (shell-degraded fix).
                    Keys.onPressed: event => {
                        if (event.key === Qt.Key_PageDown) { contentY = Math.min( Math.max(0, contentHeight - height), contentY + height * 0.9); event.accepted = true }
                        else if (event.key === Qt.Key_PageUp) { contentY = Math.max( 0, contentY - height * 0.9); event.accepted = true }
                    }
                    boundsBehavior: Flickable.DragAndOvershootBounds
                    flickDeceleration: 2200; maximumFlickVelocity: 4200
            Column { id: mainCol; x: Theme.margin; width: detailFlick.width - Theme.margin * 2
                     spacing: 16
                SequentialAnimation { id: detailFade
                    NumberAnimation { target: mainCol; property: "opacity"
                                      to: 0.35; duration: Theme.fadeMs / 2 }
                    NumberAnimation { target: mainCol; property: "opacity"
                                      to: 1; duration: Theme.fadeMs } }
                Connections { target: Weather
                    function onChanged() {
                        // Only a place switch crossfades, not every fetch.
                        if (win._lastSel !== Weather.selectedIndex) {
                            win._lastSel = Weather.selectedIndex
                            if (!Theme.reduceMotion) detailFade.restart()
                        } } }
                Item { width: 1; height: Theme.toolbarHeight + 4 }

                // Error / offline banner (honest, never hides stale data)
                GlassPanel { width: parent.width; radius: Theme.radiusCard
                             color: Theme.reduceTransparency
                                    ? Theme.glass : Theme.grouped
                             visible: Weather.error.length > 0
                             implicitHeight: errText.implicitHeight + 20
                             border.color: Theme.danger
                    Text { id: errText; x: 14; y: 10
                           Accessible.role: Accessible.AlertMessage
                           Accessible.name: Weather.error
                           textFormat: Text.PlainText
                           width: parent.width - 28; wrapMode: Text.Wrap
                           text: Weather.error; color: Theme.text
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize } }

                // Severe-weather alerts (official NWS first, then
                // derived Open-Meteo thresholds — each labelled).
                GlassPanel { width: parent.width; radius: Theme.radiusCard
                             // Near-opaque dark red plate: the old
                             // 0.34 red over the sky gradient left
                             // white small text ~3:1 in light/clear.
                             color: Qt.rgba(0.42, 0.07, 0.09, 0.88)
                             border.color: Theme.danger; border.width: Theme.hairlineWidth
                             visible: win.place !== null
                                      && win.placeAlerts.length > 0
                             implicitHeight: alertsCol.implicitHeight + 24
                             Accessible.role: Accessible.AlertMessage
                             Accessible.name: win.placeAlerts.length > 0
                                 ? win.severityLabel(win.placeAlerts[0].severity)
                                   + ": " + win.placeAlerts[0].title : ""
                    Column { id: alertsCol; x: 16; y: 12
                             width: parent.width - 32; spacing: 8
                        Row { spacing: 8
                            GlassIcon { name: "warning"; width: 18; height: 18
                                        // On the dark-red plate in both
                                        // themes: raw danger / light
                                        // dangerText both sink into it.
                                        color: "white"
                                        anchors.verticalCenter: parent.verticalCenter }
                            Text { anchors.verticalCenter: parent.verticalCenter
                                   textFormat: Text.PlainText
                                   color: "white"; font.family: Theme.font
                                   font.pixelSize: Theme.title3
                                   font.weight: Font.DemiBold
                                   text: win.placeAlerts.length === 1
                                       ? qsTr("Severe Weather Alert")
                                       : qsTr("%1 Weather Alerts")
                                             .arg(win.placeAlerts.length) }
                            Text { anchors.verticalCenter: parent.verticalCenter
                                   visible: win.place !== null
                                            && win.place.stale === true
                                   color: Qt.rgba(1,1,1,0.75)
                                   font.family: Theme.font; font.pixelSize: Theme.subhead
                                   text: qsTr("· from last fetched forecast") } }
                        Text { width: parent.width; elide: Text.ElideRight
                               textFormat: Text.PlainText
                               color: Qt.rgba(1,1,1,0.9)
                               font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               text: Weather.alertSummaryText(
                                         win.placeAlerts) }
                        Repeater { model: win.placeAlerts
                            Column { id: alertRow
                                     required property var modelData
                                     required property int index
                                     width: alertsCol.width; spacing: 2
                                     readonly property bool expanded:
                                         win.expandedAlerts[alertRow.modelData.id] === true
                                Row { spacing: 8; width: parent.width
                                    Rectangle { id: sevBadge; height: 18; radius: 9
                                                width: sevText.implicitWidth + 14
                                                color: win.severityColor(
                                                    alertRow.modelData.severity)
                                                anchors.verticalCenter: parent.verticalCenter
                                        Text { id: sevText; anchors.centerIn: parent
                                               textFormat: Text.PlainText
                                               // Dark ink on the pale fills
                                               // (watch yellow, warning
                                               // orange ~2.4:1 under white);
                                               // accentInk on an accent fill.
                                               color: alertRow.modelData.severity
                                                      === "watch"
                                                      || alertRow.modelData.severity
                                                         === "warning"
                                                      ? "#1c1c20"
                                                      : alertRow.modelData.severity
                                                        === "extreme"
                                                        || alertRow.modelData.severity
                                                           === "severe"
                                                        ? "white"
                                                        : Theme.accentInk
                                               font.family: Theme.font
                                               font.pixelSize: Theme.caption
                                               font.weight: Font.DemiBold
                                               text: win.severityLabel(
                                                   alertRow.modelData.severity) } }
                                    Text { anchors.verticalCenter: parent.verticalCenter
                                           textFormat: Text.PlainText
                                           color: "white"; font.family: Theme.font
                                           font.pixelSize: Theme.fontSize
                                           font.weight: Font.DemiBold
                                           width: Math.min(implicitWidth,
                                               Math.max(60, alertRow.width
                                                   - sevBadge.width
                                                   - alertWhen.width - 16))
                                           elide: Text.ElideRight
                                           text: alertRow.modelData.title }
                                    Text { id: alertWhen
                                           textFormat: Text.PlainText
                                           anchors.verticalCenter: parent.verticalCenter
                                           color: Qt.rgba(1,1,1,0.75)
                                           font.family: Theme.font
                                           font.pixelSize: Theme.subhead
                                           width: Math.min(implicitWidth, 150)
                                           elide: Text.ElideRight
                                           text: alertRow.modelData.when } }
                                Text { width: parent.width; wrapMode: Text.Wrap
                                       textFormat: Text.PlainText
                                       color: Qt.rgba(1,1,1,0.92)
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       lineHeight: Theme.lineHeightBody
                                       maximumLineCount: alertRow.expanded ? 0 : 3
                                       elide: Text.ElideRight
                                       text: alertRow.modelData.detail }
                                Row { spacing: 10; width: parent.width
                                    Text { color: Qt.rgba(1,1,1,0.65)
                                           textFormat: Text.PlainText
                                           font.family: Theme.font
                                           font.pixelSize: Theme.subhead
                                           width: Math.min(implicitWidth,
                                               alertRow.width - 110)
                                           elide: Text.ElideRight
                                           text: (alertRow.modelData.official
                                                      ? qsTr("Official · ") : "")
                                               + alertRow.modelData.source }
                                    // Alert detail expand was
                                    // mouse-only: Tab + Space/Return/
                                    // keypad-Enter and Accessible
                                    // press run the same toggle();
                                    // underline doubles as the focus
                                    // cue on the red alert plate.
                                    Text { id: moreText; color: "white"
                                           textFormat: Text.PlainText
                                           font.family: Theme.font
                                           font.pixelSize: Theme.subhead
                                           font.weight: Font.DemiBold
                                           font.underline:
                                               moreArea.containsMouse
                                               || moreText.activeFocus
                                           text: alertRow.expanded
                                               ? qsTr("Show less")
                                               : qsTr("Show more")
                                           activeFocusOnTab: true
                                           function toggle() {
                                               var next = {}
                                               for (var k in win.expandedAlerts)
                                                   next[k] = win.expandedAlerts[k]
                                               next[alertRow.modelData.id] =
                                                   !alertRow.expanded
                                               win.expandedAlerts = next }
                                           Accessible.role: Accessible.Button
                                           Accessible.name:
                                               (alertRow.expanded
                                                   ? qsTr("Show less: %1")
                                                   : qsTr("Show more: %1"))
                                               .arg(alertRow.modelData.title)
                                           Accessible.onPressAction:
                                               moreText.toggle()
                                           Keys.onSpacePressed:
                                               moreText.toggle()
                                           Keys.onReturnPressed:
                                               moreText.toggle()
                                           Keys.onEnterPressed: // keypad
                                               moreText.toggle()
                                        MouseArea { id: moreArea
                                            anchors.fill: parent
                                            anchors.margins: -4
                                            hoverEnabled: true
                                            onClicked: moreText.toggle() } } }
                                Rectangle { visible: alertRow.index
                                                     < win.placeAlerts.length - 1
                                            width: parent.width; height: 1
                                            color: Qt.rgba(1,1,1,0.25) } } }
                        Text { visible: win.place !== null
                               textFormat: Text.PlainText
                                        && win.place.alertsNote !== undefined
                               width: parent.width; wrapMode: Text.Wrap
                               color: Qt.rgba(1,1,1,0.65)
                               font.family: Theme.font; font.pixelSize: Theme.subhead
                               text: win.place && win.place.alertsNote
                                     ? win.place.alertsNote : "" } } }
                // Quiet status when checked and clear (never claimed
                // before a fetch has actually run).
                Row { spacing: 6; visible: win.hasData
                                            && win.placeAlerts.length === 0
                                            && win.place.alertsNote !== undefined
                    GlassIcon { name: "bell"; width: 13; height: 13
                                color: Qt.rgba(1,1,1,0.92)
                                anchors.verticalCenter: parent.verticalCenter }
                    Text { anchors.verticalCenter: parent.verticalCenter
                           textFormat: Text.PlainText
                           color: Qt.rgba(1,1,1,0.90)
                           width: Math.min(implicitWidth, mainCol.width - 30)
                           elide: Text.ElideRight
                           font.family: Theme.font; font.pixelSize: Theme.subhead
                           text: qsTr("No severe weather alerts for %1")
                                     .arg(win.place ? win.displayName(win.place) : "")
                                 + (win.place && win.place.alertsChecked
                                        ? qsTr(" · checked ")
                                          + win.place.alertsChecked : "") } }

                // Empty state: full-height sky canvas (the sky
                // ground is already behind), one message, one
                // primary action — no grey office card.
                Item { width: parent.width
                       height: Math.max(420, detailFlick.height
                                        - Theme.toolbarHeight - 60)
                       visible: win.place === null
                    Column { anchors.centerIn: parent; spacing: 14
                             width: Math.min(420, parent.width - 40)
                        // Neutral cloud, not a sun: no place
                        // means no condition to imply.
                        WeatherGlyph { anchors.horizontalCenter: parent.horizontalCenter
                                       kind: "cloud"; isDay: true
                                       onSky: false
                                       width: 84; height: 84 }
                        Text { anchors.horizontalCenter: parent.horizontalCenter
                               text: qsTr("No places yet")
                               color: Theme.dark ? "white" : "#16324a"
                               font.family: Theme.font
                               font.pixelSize: Theme.largeTitle
                               font.weight: Font.DemiBold }
                        Text { width: parent.width; wrapMode: Text.Wrap
                               horizontalAlignment: Text.AlignHCenter
                               text: qsTr("Search for a city in the sidebar and add it to see its forecast here.")
                               color: Theme.dark ? Qt.rgba(1,1,1,0.88)
                                                 : Qt.rgba(0.09,0.20,0.29,0.75)
                               font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               lineHeight: Theme.lineHeightBody }
                        GlassButton { anchors.horizontalCenter: parent.horizontalCenter
                                      label: Weather.locating
                                          ? qsTr("Finding your location…")
                                          : qsTr("Use Current Location")
                                      enabled: !Weather.locating
                                      onClicked: Weather.useCurrentLocation() }
                        Text { width: parent.width; wrapMode: Text.Wrap
                               textFormat: Text.PlainText
                               horizontalAlignment: Text.AlignHCenter
                               visible: Weather.locationNote.length > 0
                               text: Weather.locationNote
                               color: Theme.dark ? Qt.rgba(1,1,1,0.88)
                                                 : Qt.rgba(0.09,0.20,0.29,0.75)
                               font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               lineHeight: Theme.lineHeightBody } } }

                // Place saved but no successful fetch yet
                GlassPanel { width: parent.width; radius: Theme.radiusCard
                             color: Theme.reduceTransparency
                                    ? Theme.glass : Theme.grouped
                             border.width: 0
                             visible: win.place !== null && !win.hasData
                             implicitHeight: 190
                    Column { anchors.centerIn: parent; spacing: 8; width: 380
                        Text { anchors.horizontalCenter: parent.horizontalCenter
                               textFormat: Text.PlainText
                               width: parent.width
                               horizontalAlignment: Text.AlignHCenter
                               elide: Text.ElideRight
                               text: win.place ? win.displayName(win.place) : ""
                               color: Theme.text; font.family: Theme.font
                               font.pixelSize: Theme.title1; font.weight: Font.DemiBold }
                        Text { width: parent.width; wrapMode: Text.Wrap
                               textFormat: Text.PlainText
                               horizontalAlignment: Text.AlignHCenter
                               color: Theme.muted; font.family: Theme.font
                               font.pixelSize: Theme.fontSize
                               text: Weather.busy
                                   ? qsTr("Fetching the forecast…")
                                   : qsTr("No forecast yet for this place. Check your connection, then try again.") }
                        GlassButton { anchors.horizontalCenter: parent.horizontalCenter
                                      label: qsTr("Try again")
                                      enabled: !Weather.busy
                                      onClicked: Weather.refreshPlace(
                                                     Weather.selectedIndex) } } }

                // Hero — centred over the sky ground (reference)
                Item { width: parent.width; visible: win.hasData
                       height: win.place && win.place.isCurrentLocation
                               ? 236 : 216
                    Accessible.role: Accessible.StaticText
                    Accessible.name: win.heroSummary
                    MouseArea { anchors.fill: parent
                                acceptedButtons: Qt.RightButton
                                onClicked: mouse => {
                                    var pt = mapToItem(win, mouse.x,
                                                       mouse.y)
                                    heroMenu.openAt(pt.x, pt.y) } }
                    Column { anchors.centerIn: parent; spacing: 0
                        Text { anchors.horizontalCenter: parent.horizontalCenter
                               textFormat: Text.PlainText
                               text: win.place ? win.displayName(win.place) : ""
                               width: Math.min(implicitWidth, mainCol.width - 40)
                               elide: Text.ElideRight
                               horizontalAlignment: Text.AlignHCenter
                               color: "white"; font.family: Theme.font
                               font.pixelSize: 28; font.weight: Font.Medium }
                        Text { anchors.horizontalCenter: parent.horizontalCenter
                               textFormat: Text.PlainText
                               width: Math.min(implicitWidth, mainCol.width - 40)
                               horizontalAlignment: Text.AlignHCenter
                               elide: Text.ElideRight
                               visible: win.place !== null
                                        && !!win.place.region
                                        && win.place.region.length > 0
                               text: win.place
                                   ? (win.place.nickname
                                          ? win.place.name + "  ·  " : "")
                                     + (win.place.region || "")
                                     + (win.hasData
                                        ? "  ·  " + win.placeTime(win.place)
                                              + (win.clockTick, "")
                                        : "") : ""
                               color: Qt.rgba(1,1,1,0.9)
                               font.family: Theme.font; font.pixelSize: Theme.callout }
                        Text { anchors.horizontalCenter: parent.horizontalCenter
                               textFormat: Text.PlainText
                               text: win.hasData ? win.temp(win.place.temp) : ""
                               color: "white"; font.family: Theme.font
                               font.pixelSize: 84; font.weight: Font.Light }
                        Text { anchors.horizontalCenter: parent.horizontalCenter
                               textFormat: Text.PlainText
                               width: Math.min(implicitWidth, mainCol.width - 40)
                               horizontalAlignment: Text.AlignHCenter
                               elide: Text.ElideRight
                               text: win.hasData ? win.place.condition : ""
                               color: "white"; font.family: Theme.font
                               font.pixelSize: Theme.title3; font.weight: Font.DemiBold }
                        Text { anchors.horizontalCenter: parent.horizontalCenter
                               textFormat: Text.PlainText
                               width: Math.min(implicitWidth, mainCol.width - 40)
                               horizontalAlignment: Text.AlignHCenter
                               elide: Text.ElideRight
                               color: "white"; font.family: Theme.font
                               font.pixelSize: 14; font.weight: Font.DemiBold
                               text: win.hasData
                                   ? qsTr("H:") + win.temp(win.place.hi)
                                     + qsTr("  L:") + win.temp(win.place.lo) : "" }
                        Text { anchors.horizontalCenter: parent.horizontalCenter
                               textFormat: Text.PlainText
                               width: Math.min(implicitWidth, mainCol.width - 40)
                               horizontalAlignment: Text.AlignHCenter
                               elide: Text.ElideRight
                               color: Qt.rgba(1,1,1,0.85); font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               text: win.hasData
                                   ? (win.place.stale ? qsTr("Stale — last fetched ")
                                                      : qsTr("Updated "))
                                     + win.place.updated
                                     + (win.place.fetchedAt !== undefined
                                        ? qsTr(" · fetched ")
                                          + Weather.cacheAgeLabel(
                                                win.place.fetchedAt)
                                          + (win.clockTick, "")
                                        : "") : "" }
                        Text { anchors.horizontalCenter: parent.horizontalCenter
                               textFormat: Text.PlainText
                               width: Math.min(implicitWidth, mainCol.width - 40)
                               horizontalAlignment: Text.AlignHCenter
                               elide: Text.ElideRight
                               visible: win.place !== null
                                        && win.place.isCurrentLocation === true
                               color: Qt.rgba(1,1,1,0.85); font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               text: !win.place ? ""
                                   : win.place.locationStale
                                   ? qsTr("Last known location — tap Current Location to update")
                                   : win.place.locationSource === "ip"
                                   ? qsTr("Approximate location · from your internet connection")
                                   : qsTr("Current location") } } }

                Text { textFormat: Text.PlainText
                       visible: win.place !== null && !!win.place.note
                                && win.place.note.length > 0
                       width: parent.width; wrapMode: Text.Wrap
                       horizontalAlignment: Text.AlignHCenter
                       color: Qt.rgba(1,1,1,0.92)
                       font.family: Theme.font
                       font.pixelSize: Theme.callout
                       text: qsTr("Your note: ") + (win.place
                             ? win.place.note : "") }
                // Air quality + map (AQI real when fetched; the map
                // is real OpenStreetMap tiles centred on the place,
                // fetched/cached by the backend — a tile that fails
                // leaves an honest gap + note, never a fake map)
                Row { width: parent.width; spacing: 12; visible: win.hasData
                    GlassPanel { width: (parent.width - 12) / 2; height: 186
                                 radius: Theme.radiusCard
                                 // White ink below: RT glass is
                                 // light in light mode, so keep
                                 // the opaque sky (hero grammar).
                                 color: Theme.reduceTransparency
                                        ? win.heroTop()
                                        : win.panelGlass
                                 border.color: Qt.rgba(1,1,1,0.22)
                        Column { x: 16; width: parent.width - 32; spacing: 4
                                 anchors.verticalCenter: parent.verticalCenter
                            Text { text: qsTr("AIR QUALITY"); width: parent.width
                                   elide: Text.ElideRight
                                   color: Qt.rgba(1,1,1,0.92)
                                   font.family: Theme.font; font.pixelSize: Theme.subhead
                                   font.weight: Font.DemiBold }
                            Text { color: "white"; font.family: Theme.font
                                   textFormat: Text.PlainText
                                   font.pixelSize: 30; font.weight: Font.Light
                                   text: win.hasData && win.place.aqi !== undefined
                                       ? win.place.aqi : "—" }
                            Text { color: "white"; font.family: Theme.font
                                   textFormat: Text.PlainText
                                   width: parent.width; elide: Text.ElideRight
                                   font.pixelSize: Theme.fontSize; font.weight: Font.DemiBold
                                   text: win.hasData && win.place.aqi !== undefined
                                       ? win.aqiWord(win.place.aqi)
                                       : qsTr("Not available for this place") }
                            Rectangle { width: parent.width; height: 5; radius: 2.5
                                gradient: Gradient { orientation: Gradient.Horizontal
                                    GradientStop { position: 0; color: "#39d353" }
                                    GradientStop { position: 0.35; color: "#f2d13d" }
                                    GradientStop { position: 0.6; color: "#f28c3d" }
                                    GradientStop { position: 1; color: "#e5484d" } }
                                Rectangle { visible: win.hasData && win.place.aqi !== undefined
                                    width: 9; height: 9; radius: 4.5; color: "white"
                                    // White dot on the yellow
                                    // segment needs an outline.
                                    border.width: 1
                                    border.color: Qt.rgba(0, 0, 0, 0.4)
                                    y: -2
                                    x: win.hasData && win.place.aqi !== undefined
                                        ? Math.min(parent.width - 9,
                                              Math.max(0, win.place.aqi)
                                              / 500 * parent.width) : 0
                                    Behavior on x { NumberAnimation {
                                        duration: Theme.springMs
                                        easing.type: Easing.OutCubic } } } }
                            Text { width: parent.width; wrapMode: Text.Wrap
                                   textFormat: Text.PlainText
                                   maximumLineCount: 2; elide: Text.ElideRight
                                   lineHeight: Theme.lineHeightBody
                                   color: Qt.rgba(1,1,1,0.92)
                                   font.family: Theme.font; font.pixelSize: Theme.subhead
                                   text: win.hasData && win.place.aqi !== undefined
                                       ? qsTr("US AQI · PM2.5 ")
                                         + Number(win.place.pm25).toFixed(0)
                                         + qsTr(" µg/m³ · PM10 ")
                                         + Number(win.place.pm10).toFixed(0)
                                         + qsTr(" µg/m³ (Open-Meteo)")
                                       : qsTr("Open-Meteo returned no air-quality data here.") } } }
                    GlassPanel { width: (parent.width - 12) / 2; height: 186
                                 radius: Theme.radiusCard
                                 // White ink below: RT glass is
                                 // light in light mode, so keep
                                 // the opaque sky (hero grammar).
                                 color: Theme.reduceTransparency
                                        ? win.heroTop()
                                        : win.panelGlass
                                 border.color: Qt.rgba(1,1,1,0.22)
                        Column { x: 12; y: 10; width: parent.width - 24
                                 spacing: 6
                            Row { width: parent.width; spacing: 6
                                Text { text: qsTr("AIR QUALITY MAP")
                                       width: parent.width - 72
                                       anchors.verticalCenter: parent.verticalCenter
                                       elide: Text.ElideRight
                                       color: Qt.rgba(1,1,1,0.92)
                                       font.family: Theme.font
                                       font.pixelSize: Theme.subhead
                                       font.weight: Font.DemiBold }
                                Rectangle { id: zoomOutBtn
                                    width: 30; height: 22; radius: 11
                                    color: zoomOutBtnArea.containsMouse
                                           ? Qt.rgba(0,0,0,0.45)
                                           : Qt.rgba(0,0,0,0.28)
                                    Behavior on color { ColorAnimation {
                                        duration: Theme.hoverMs } }
                                    scale: zoomOutBtnArea.pressed
                                           && !Theme.reduceMotion
                                           ? Theme.pressScale : 1
                                    Behavior on scale { NumberAnimation {
                                        duration: Theme.reduceMotion ? 0
                                                  : Theme.pressMs
                                        easing.type: Easing.OutCubic } }
                                    opacity: Weather.mapZoom > 3 ? 1 : 0.35
                                    activeFocusOnTab: Weather.mapZoom > 3
                                    Accessible.role: Accessible.Button
                                    Accessible.name: qsTr("Zoom map out")
                                    Accessible.description:
                                        Weather.mapZoom > 3 ? ""
                                        : qsTr("Already at minimum zoom")
                                    Accessible.onPressAction:
                                        if (Weather.mapZoom > 3)
                                            Weather.mapZoom = Weather.mapZoom - 1
                                    Keys.onPressed: event => {
                                        if (event.key === Qt.Key_Space
                                                || event.key === Qt.Key_Return
                                                || event.key === Qt.Key_Enter) {
                                            if (Weather.mapZoom > 3)
                                                Weather.mapZoom = Weather.mapZoom - 1
                                            event.accepted = true } }
                                    Rectangle { anchors.fill: parent
                                        radius: 11; color: "transparent"
                                        border.width: 1; border.color: "white"
                                        visible: zoomOutBtn.activeFocus }
                                    GlassIcon { anchors.centerIn: parent
                                                name: "minus"
                                                width: 13; height: 13
                                                color: "white" }
                                    MouseArea { id: zoomOutBtnArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        enabled: Weather.mapZoom > 3
                                        onClicked: Weather.mapZoom
                                                   = Weather.mapZoom - 1 } }
                                Rectangle { id: zoomInBtn
                                    width: 30; height: 22; radius: 11
                                    color: zoomInBtnArea.containsMouse
                                           ? Qt.rgba(0,0,0,0.45)
                                           : Qt.rgba(0,0,0,0.28)
                                    Behavior on color { ColorAnimation {
                                        duration: Theme.hoverMs } }
                                    scale: zoomInBtnArea.pressed
                                           && !Theme.reduceMotion
                                           ? Theme.pressScale : 1
                                    Behavior on scale { NumberAnimation {
                                        duration: Theme.reduceMotion ? 0
                                                  : Theme.pressMs
                                        easing.type: Easing.OutCubic } }
                                    opacity: Weather.mapZoom < 16 ? 1 : 0.35
                                    activeFocusOnTab: Weather.mapZoom < 16
                                    Accessible.role: Accessible.Button
                                    Accessible.name: qsTr("Zoom map in")
                                    Accessible.description:
                                        Weather.mapZoom < 16 ? ""
                                        : qsTr("Already at maximum zoom")
                                    Accessible.onPressAction:
                                        if (Weather.mapZoom < 16)
                                            Weather.mapZoom = Weather.mapZoom + 1
                                    Keys.onPressed: event => {
                                        if (event.key === Qt.Key_Space
                                                || event.key === Qt.Key_Return
                                                || event.key === Qt.Key_Enter) {
                                            if (Weather.mapZoom < 16)
                                                Weather.mapZoom = Weather.mapZoom + 1
                                            event.accepted = true } }
                                    Rectangle { anchors.fill: parent
                                        radius: 11; color: "transparent"
                                        border.width: 1; border.color: "white"
                                        visible: zoomInBtn.activeFocus }
                                    GlassIcon { anchors.centerIn: parent
                                                name: "plus"
                                                width: 13; height: 13
                                                color: "white" }
                                    MouseArea { id: zoomInBtnArea
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        enabled: Weather.mapZoom < 16
                                        onClicked: Weather.mapZoom
                                                   = Weather.mapZoom + 1 } } }
                            Item { id: mapArea; width: parent.width
                                   height: 112; clip: true
                                   activeFocusOnTab: true
                                   Accessible.role: Accessible.StaticText
                                   Accessible.name: win.hasData
                                       ? qsTr("Map of %1").arg(
                                             win.displayName(win.place))
                                       : qsTr("Map")
                                   Accessible.description: win.hasData
                                       ? Number(win.place.lat).toFixed(3)
                                         + ", "
                                         + Number(win.place.lon).toFixed(3)
                                         + (win.place.aqi !== undefined
                                            ? qsTr(" · US AQI ")
                                              + win.place.aqi + " ("
                                              + win.aqiWord(win.place.aqi)
                                              + ")" : "")
                                         + qsTr(" · zoom ")
                                         + Weather.mapZoom
                                         + qsTr(". Press plus or minus to zoom.")
                                       : ""
                                   Keys.onPressed: event => {
                                       if (event.text === "+"
                                               || event.text === "=") {
                                           Weather.mapZoom
                                               = Weather.mapZoom + 1
                                           event.accepted = true
                                       } else if (event.text === "-"
                                                  || event.text === "_") {
                                           Weather.mapZoom
                                               = Weather.mapZoom - 1
                                           event.accepted = true } }
                                // Re-centre on place/resize, debounced
                                // so a drag-resize is one tile request
                                // set, not one per pixel.
                                Timer { id: mapDebounce; interval: 200
                                    onTriggered: {
                                        if (win.hasData)
                                            Weather.setMapView(
                                                win.place.lat, win.place.lon,
                                                Math.round(mapArea.width),
                                                Math.round(mapArea.height)) } }
                                Connections { target: win
                                    function onPlaceChanged() {
                                        mapDebounce.restart() }
                                    function onHasDataChanged() {
                                        mapDebounce.restart() } }
                                Component.onCompleted: mapDebounce.restart()
                                onWidthChanged: mapDebounce.restart()
                                Rectangle { anchors.fill: parent; radius: 10
                                    color: Qt.rgba(0,0,0,0.18) }
                                Repeater { model: Weather.mapTiles
                                    Image { required property var modelData
                                        x: modelData.left; y: modelData.top
                                        width: 256; height: 256
                                        source: modelData.source
                                        visible: modelData.ready
                                        cache: false; asynchronous: true
                                        smooth: true } }
                                MouseArea { anchors.fill: parent
                                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                                    property real pressX: 0
                                    property real pressY: 0
                                    onPressed: mouse => {
                                        pressX = mouse.x; pressY = mouse.y }
                                    onReleased: mouse => {
                                        if (mouse.button !== Qt.LeftButton
                                            || !win.hasData) return
                                        var dx = mouse.x - pressX
                                        var dy = mouse.y - pressY
                                        if (Math.abs(dx) < 6
                                            && Math.abs(dy) < 6) return
                                        var deg = 360 / Math.pow(2,
                                            Weather.mapZoom) / 256
                                        Weather.setMapView(
                                            win.place.lat + dy * deg,
                                            win.place.lon - dx * deg,
                                            Math.round(mapArea.width),
                                            Math.round(mapArea.height)) }
                                    onWheel: wheel => {
                                        Weather.mapZoom = Weather.mapZoom
                                            + (wheel.angleDelta.y > 0
                                               ? 1 : -1)
                                        wheel.accepted = true }
                                    onClicked: mouse => {
                                        if (mouse.button === Qt.RightButton) {
                                            var pt = mapToItem(win, mouse.x,
                                                               mouse.y)
                                            heroMenu.openAt(pt.x, pt.y) } }
                                    onDoubleClicked: Weather.mapZoom
                                                     = Weather.mapZoom + 1 }
                                // Place marker: AQI-coloured dot at
                                // the exact centre, name/AQI chip.
                                Rectangle { z: 2; width: 14; height: 14
                                    radius: 7; anchors.centerIn: parent
                                    color: win.hasData
                                        ? win.aqiColor(win.place.aqi)
                                        : Theme.accent
                                    border.width: 2.5
                                    border.color: "white" }
                                Rectangle { z: 2; radius: 10; height: 20
                                    width: Math.min(mapChipText.implicitWidth + 16,
                                                    parent.width - 16)
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    y: parent.height / 2 - 34
                                    color: Qt.rgba(0,0,0,0.55)
                                    Text { id: mapChipText
                                           textFormat: Text.PlainText
                                        anchors.centerIn: parent
                                        width: parent.width - 16
                                        elide: Text.ElideRight
                                        horizontalAlignment: Text.AlignHCenter
                                        color: "white"; font.family: Theme.font
                                        font.pixelSize: Theme.subhead
                                        font.weight: Font.DemiBold
                                        text: win.hasData
                                            ? win.displayName(win.place)
                                              + (win.place.aqi !== undefined
                                                 ? qsTr(" · AQI ")
                                                   + win.place.aqi : "")
                                            : "" } }
                                Text { z: 2; anchors.centerIn: parent
                                    visible: Weather.mapLoading
                                             && !win.mapAnyReady()
                                    color: Qt.rgba(1,1,1,0.85)
                                    font.family: Theme.font
                                    font.pixelSize: Theme.callout
                                    text: qsTr("Loading map…") }
                                Column { z: 3; x: 8; y: 8; spacing: 6
                                    width: parent.width - 16
                                    visible: Weather.mapNote.length > 0
                                    Rectangle { radius: 8
                                        width: Math.min(parent.width,
                                            mapNoteText.implicitWidth + 16)
                                        height: mapNoteText.implicitHeight + 12
                                        color: Qt.rgba(0,0,0,0.55)
                                        Text { id: mapNoteText; x: 8; y: 6
                                               textFormat: Text.PlainText
                                            width: mapArea.width - 32
                                            wrapMode: Text.Wrap
                                            maximumLineCount: 3
                                            elide: Text.ElideRight
                                            color: "white"
                                            font.family: Theme.font
                                            font.pixelSize: Theme.subhead
                                            text: Weather.mapNote } }
                                    Rectangle { id: mapRetryBtn
                                        width: 64; height: 22; radius: 11
                                        color: mapRetryArea.containsMouse
                                               ? Qt.rgba(0,0,0,0.72)
                                               : Qt.rgba(0,0,0,0.55)
                                        Behavior on color { ColorAnimation {
                                            duration: Theme.hoverMs } }
                                        scale: mapRetryArea.pressed
                                               && !Theme.reduceMotion
                                               ? Theme.pressScale : 1
                                        Behavior on scale { NumberAnimation {
                                            duration: Theme.reduceMotion ? 0
                                                      : Theme.pressMs
                                            easing.type: Easing.OutCubic } }
                                        activeFocusOnTab: true
                                        Accessible.role: Accessible.Button
                                        Accessible.name: qsTr("Retry loading map tiles")
                                        Accessible.onPressAction:
                                            Weather.retryMap()
                                        Keys.onPressed: event => {
                                            if (event.key === Qt.Key_Space
                                                    || event.key === Qt.Key_Return
                                                    || event.key === Qt.Key_Enter) {
                                                Weather.retryMap()
                                                event.accepted = true } }
                                        Rectangle { anchors.fill: parent
                                            radius: 11; color: "transparent"
                                            border.width: 1
                                            border.color: "white"
                                            visible: mapRetryBtn.activeFocus }
                                        Text { anchors.centerIn: parent
                                            text: qsTr("Retry")
                                            color: "white"
                                            font.family: Theme.font
                                            font.pixelSize: Theme.subhead
                                            font.weight: Font.DemiBold }
                                        MouseArea { id: mapRetryArea
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            onClicked: Weather.retryMap() } } }
                                Rectangle { z: 2; radius: 6; height: 16
                                    width: mapAttrText.implicitWidth + 10
                                    anchors.right: parent.right
                                    anchors.rightMargin: 6
                                    anchors.bottom: parent.bottom
                                    anchors.bottomMargin: 6
                                    color: Qt.rgba(0,0,0,0.45)
                                    Text { id: mapAttrText
                                        anchors.centerIn: parent
                                        color: "white"; font.family: Theme.font
                                        font.pixelSize: 10
                                        text: qsTr("© OpenStreetMap contributors") } }
                                Rectangle { z: 4; anchors.fill: parent
                                    radius: 10; color: "transparent"
                                    border.width: 1; border.color: "white"
                                    visible: mapArea.activeFocus } }
                            Text { width: parent.width; elide: Text.ElideRight
                                   textFormat: Text.PlainText
                                   color: Qt.rgba(1,1,1,0.85)
                                   font.family: Theme.font
                                   font.pixelSize: Theme.callout
                                   text: win.hasData
                                       ? Number(win.place.lat).toFixed(3)
                                         + ", "
                                         + Number(win.place.lon).toFixed(3)
                                         + qsTr(" · elevation ")
                                         + win.elevation(
                                               win.place.elevation)
                                         : "" } } } }
                // Hourly
                GlassPanel { width: parent.width; radius: Theme.radiusCapsule
                             color: win.panelGlass
                             border.color: Qt.rgba(1,1,1,0.22)
                             visible: win.hasData; implicitHeight: 158
                    Column { x: 16; y: 12; width: parent.width - 32
                             spacing: 8
                        Row { width: parent.width; spacing: 8
                            Text { text: qsTr("Hourly Forecast")
                                   color: Qt.rgba(1,1,1,0.90); font.family: Theme.font
                                   font.pixelSize: Theme.subhead; font.weight: Font.DemiBold }
                            Text { width: parent.width - 130
                                   textFormat: Text.PlainText
                                   horizontalAlignment: Text.AlignRight
                                   elide: Text.ElideRight
                                   color: "#d6ecff"; font.family: Theme.font
                                   font.pixelSize: Theme.subhead
                                   text: win.hasData
                                       && win.place.precipPeakProb !== undefined
                                       && win.place.precipPeakProb > 0
                                       ? qsTr("Peak %1% at %2")
                                             .arg(win.place.precipPeakProb)
                                             .arg(win.place.precipPeakLabel)
                                         + (win.place.precipNext24Mm !== undefined
                                            ? qsTr(" · %1 in 24 h")
                                                  .arg(win.precip(
                                                      win.place.precipNext24Mm))
                                            : "")
                                       : "" } }
                        Flickable { id: hourFlick
                                    width: parent.width; height: 116
                                    clip: true
                                    contentWidth: hourRow.width
                                    boundsBehavior: Flickable.StopAtBounds
                                    flickDeceleration: 2200
                                    maximumFlickVelocity: 4200
                                    activeFocusOnTab: true
                                    Accessible.role: Accessible.List
                                    Accessible.name: qsTr(
                                        "Hourly forecast, next 24 hours. "
                                        + "Use Left and Right arrows to scroll.")
                                    Keys.onLeftPressed:
                                        hourFlick.contentX = Math.max(0,
                                            hourFlick.contentX - 180)
                                    Keys.onRightPressed:
                                        hourFlick.contentX = Math.min(
                                            Math.max(0, hourFlick.contentWidth
                                                         - hourFlick.width),
                                            hourFlick.contentX + 180)
                                    Keys.onPressed: event => {
                                        if (event.key === Qt.Key_Home) {
                                            hourFlick.contentX = 0
                                            event.accepted = true
                                        } else if (event.key === Qt.Key_End) {
                                            hourFlick.contentX = Math.max(0,
                                                hourFlick.contentWidth
                                                - hourFlick.width)
                                            event.accepted = true } }
                                    Rectangle { anchors.fill: parent
                                        radius: 8; color: "transparent"
                                        border.width: 1
                                        border.color: "white"
                                        visible: hourFlick.activeFocus }
                            Row { id: hourRow; spacing: 4
                                Repeater {
                                    model: win.hasData && win.place.hourly
                                           ? win.place.hourly : []
                                    Column { id: hourCol
                                             required property var modelData
                                             required property int index
                                             width: 56; spacing: 4
                                             Accessible.role:
                                                 Accessible.StaticText
                                             Accessible.name:
                                                 modelData.label + ", "
                                                 + modelData.condition
                                                 + ", " + win.temp(modelData.temp)
                                                 + qsTr(", feels like ")
                                                 + win.temp(modelData.feels)
                                                 + (modelData.precipProb > 0
                                                    ? qsTr(", %1 percent precipitation")
                                                          .arg(modelData.precipProb)
                                                    : "")
                                                 + (modelData.snowfall !== undefined
                                                    && modelData.snowfall > 0
                                                    ? qsTr(", snow %1")
                                                          .arg(win.snow(modelData.snowfall))
                                                    : "")
                                        Text { anchors.horizontalCenter: parent.horizontalCenter
                                               textFormat: Text.PlainText
                                               width: parent.width
                                               horizontalAlignment: Text.AlignHCenter
                                               elide: Text.ElideRight
                                               text: parent.modelData.label
                                               color: parent.index === 0
                                                      ? "white"
                                                      : Qt.rgba(1,1,1,0.90)
                                               font.family: Theme.font
                                               font.pixelSize: Theme.subhead
                                               font.weight: parent.index === 0 ? Font.DemiBold : Font.Normal }
                                        WeatherGlyph {
                                            anchors.horizontalCenter: parent.horizontalCenter
                                            width: 30; height: 30
                                            kind: parent.modelData.kind
                                            isDay: parent.modelData.isDay }
                                        Text { anchors.horizontalCenter: parent.horizontalCenter
                                               textFormat: Text.PlainText
                                               width: parent.width
                                               horizontalAlignment: Text.AlignHCenter
                                               elide: Text.ElideRight
                                               text: win.temp(parent.modelData.temp)
                                               color: "white"
                                               font.family: Theme.font
                                               font.pixelSize: 14
                                               font.weight: Font.DemiBold }
                                        Text { anchors.horizontalCenter: parent.horizontalCenter
                                               textFormat: Text.PlainText
                                               width: parent.width
                                               horizontalAlignment: Text.AlignHCenter
                                               elide: Text.ElideRight
                                               text: parent.modelData.precipProb > 0
                                                   ? parent.modelData.precipProb + "%" : "—"
                                               color: parent.modelData.precipProb >= 30
                                                      ? "#d6ecff"
                                                      : Qt.rgba(1,1,1,0.90)
                                               font.family: Theme.font
                                               font.pixelSize: Theme.subhead }
                                        // Precipitation-probability bar
                                        // (chart of the same % above it).
                                        Rectangle { anchors.horizontalCenter: parent.horizontalCenter
                                                    width: 34; height: 4; radius: 2
                                                    color: Qt.rgba(0,0,0,0.25)
                                            Rectangle { height: parent.height
                                                        radius: 2
                                                        width: parent.width
                                                            * Weather.precipProbFraction(
                                                                  hourCol.modelData.precipProb)
                                                        color: "#4da3ff"
                                                        Behavior on width {
                                                            NumberAnimation {
                                                                duration: Theme.springMs
                                                                easing.type: Easing.OutCubic } } } } } } } } } }

                // Next-24 h chart: temperature + feels-like lines,
                // gust bars (same hourly list as the strip above;
                // hours the API omitted simply have no point/bar).
                GlassPanel { width: parent.width; radius: Theme.radiusCapsule
                             color: win.panelGlass
                             border.color: Qt.rgba(1,1,1,0.22)
                             visible: win.hasData; implicitHeight: 150
                    Column { x: 16; y: 12; width: parent.width - 32
                             spacing: 6
                        Row { width: parent.width; spacing: 8
                            Text { text: qsTr("Temperature & Wind — Next 24 Hours")
                                   color: Qt.rgba(1,1,1,0.90)
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead
                                   font.weight: Font.DemiBold }
                            Text { width: parent.width - 300
                                   textFormat: Text.PlainText
                                   horizontalAlignment: Text.AlignRight
                                   elide: Text.ElideRight
                                   color: Qt.rgba(1,1,1,0.90)
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead
                                   text: win.hasData
                                       && win.place.tempMin24 !== undefined
                                       ? qsTr("%1 at %2 · %3 at %4")
                                             .arg(win.temp(win.place.tempMin24))
                                             .arg(win.place.tempMin24Label)
                                             .arg(win.temp(win.place.tempMax24))
                                             .arg(win.place.tempMax24Label)
                                       : "" } }
                        Canvas { id: hourChart; width: parent.width
                                 height: 92
                            property var hours: win.hasData
                                && win.place.hourly ? win.place.hourly : []
                            property bool fahrenheit: Weather.fahrenheit
                            onHoursChanged: requestPaint()
                            onFahrenheitChanged: requestPaint()
                            onWidthChanged: requestPaint()
                            Accessible.role: Accessible.StaticText
                            Accessible.name: win.hasData
                                && win.place.tempMin24 !== undefined
                                ? qsTr("Next 24 hours: low %1 at %2, high %3 at %4")
                                      .arg(win.temp(win.place.tempMin24))
                                      .arg(win.place.tempMin24Label)
                                      .arg(win.temp(win.place.tempMax24))
                                      .arg(win.place.tempMax24Label)
                                  + (win.place.gustPeak24 !== undefined
                                     ? qsTr(", peak gust %1 at %2")
                                           .arg(win.wind(win.place.gustPeak24))
                                           .arg(win.place.gustPeak24Label)
                                     : "")
                                : qsTr("Hourly chart unavailable")
                            onPaint: {
                                var ctx = getContext("2d"); ctx.reset()
                                var hs = hourChart.hours
                                if (!hs || hs.length < 2) return
                                var lo = 1e9, hi = -1e9, gMax = 1
                                for (var i = 0; i < hs.length; ++i) {
                                    lo = Math.min(lo, hs[i].temp, hs[i].feels)
                                    hi = Math.max(hi, hs[i].temp, hs[i].feels)
                                    if (hs[i].gust !== undefined)
                                        gMax = Math.max(gMax, hs[i].gust)
                                }
                                if (hi - lo < 2) { hi += 1; lo -= 1 }
                                var padX = 8, top = 10, bot = height - 18
                                function xAt(i) {
                                    return padX + i * (width - 2 * padX)
                                        / (hs.length - 1) }
                                function yAt(t) {
                                    return top + (hi - t) / (hi - lo)
                                        * (bot - top) }
                                // Gust bars along the baseline.
                                ctx.fillStyle = "rgba(140,190,255,0.35)"
                                var bw = Math.max(3, (width - 2 * padX)
                                                  / hs.length - 4)
                                for (var g = 0; g < hs.length; ++g) {
                                    if (hs[g].gust === undefined) continue
                                    var gh = hs[g].gust / gMax * 26
                                    ctx.fillRect(xAt(g) - bw / 2,
                                                 bot - gh, bw, gh)
                                }
                                function line(key, style, dashed) {
                                    ctx.strokeStyle = style
                                    ctx.lineWidth = 2
                                    ctx.setLineDash(dashed ? [4, 3] : [])
                                    ctx.beginPath()
                                    for (var i = 0; i < hs.length; ++i) {
                                        var x = xAt(i), y = yAt(hs[i][key])
                                        if (i === 0) ctx.moveTo(x, y)
                                        else ctx.lineTo(x, y)
                                    }
                                    ctx.stroke(); ctx.setLineDash([])
                                }
                                line("feels", "#f2a13d", true)
                                line("temp", "white", false)
                                ctx.fillStyle = "rgba(255,255,255,0.8)"
                                ctx.font = "11px Inter"
                                ctx.textAlign = "left"
                                ctx.fillText(win.temp(hi), padX, top - 1)
                                ctx.fillText(win.temp(lo), padX, height - 4)
                                ctx.textAlign = "right"
                                ctx.fillText(hs[hs.length - 1].label,
                                             width - padX, height - 4)
                            } }
                        Text { width: parent.width; elide: Text.ElideRight
                               textFormat: Text.PlainText
                               color: Qt.rgba(1,1,1,0.85)
                               font.family: Theme.font
                               font.pixelSize: Theme.caption
                               text: qsTr("White: temperature · dashed: feels like · bars: wind gusts")
                                   + (win.hasData
                                      && win.place.gustPeak24 !== undefined
                                      ? qsTr(" · peak gust %1 at %2")
                                            .arg(win.wind(win.place.gustPeak24))
                                            .arg(win.place.gustPeak24Label)
                                      : "") } } }

                // 7-day
                GlassPanel { width: parent.width; radius: Theme.radiusCapsule
                             color: win.panelGlass
                             border.color: Qt.rgba(1,1,1,0.22)
                             visible: win.hasData
                             implicitHeight: dayCol.implicitHeight + 24
                    Column { id: dayCol; x: 16; y: 12
                             width: parent.width - 32; spacing: 4
                        Text { text: qsTr("10-Day Forecast")
                               color: Qt.rgba(1,1,1,0.90); font.family: Theme.font
                               font.pixelSize: Theme.subhead; font.weight: Font.DemiBold }
                        Repeater {
                            model: win.hasData && win.place.daily
                                   ? win.place.daily : []
                            Item { id: dayRow
                                   required property var modelData
                                   required property int index
                                   width: dayCol.width; height: 38
                                   Accessible.role: Accessible.StaticText
                                   Accessible.name: dayRow.modelData.day
                                       + ", " + dayRow.modelData.condition
                                       + ", " + win.temp(dayRow.modelData.lo)
                                       + " to " + win.temp(dayRow.modelData.hi)
                                       + (dayRow.modelData.precipProb > 0
                                          ? qsTr(", %1 percent precipitation")
                                                .arg(dayRow.modelData.precipProb)
                                          : "")
                                       + (dayRow.modelData.sunshineHours !== undefined
                                          ? qsTr(", %1 hours of sunshine expected")
                                                .arg(Number(dayRow.modelData.sunshineHours).toFixed(1))
                                          : "")
                                       + (dayRow.modelData.snowSum !== undefined
                                          && dayRow.modelData.snowSum > 0
                                          ? qsTr(", snow %1").arg(win.snow(dayRow.modelData.snowSum))
                                          : "")
                                       + (dayRow.modelData.gustMax !== undefined
                                          ? qsTr(", gusts to %1").arg(win.wind(dayRow.modelData.gustMax))
                                          : "")
                                Text { anchors.left: parent.left
                                       textFormat: Text.PlainText
                                       anchors.verticalCenter: parent.verticalCenter
                                       width: 58; elide: Text.ElideRight
                                       text: dayRow.modelData.day
                                       color: "white"
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       font.weight: dayRow.index === 0 ? Font.DemiBold : Font.Normal }
                                WeatherGlyph { x: 62
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 26; height: 26
                                    kind: dayRow.modelData.kind; isDay: true }
                                Text { x: 96; width: 150
                                       textFormat: Text.PlainText
                                       anchors.verticalCenter: parent.verticalCenter
                                       text: dayRow.modelData.condition
                                           + (dayRow.modelData.sunshineHours !== undefined
                                              ? qsTr(" · %1 h sun").arg(Number(dayRow.modelData.sunshineHours).toFixed(1))
                                              : "")
                                       elide: Text.ElideRight
                                       color: Qt.rgba(1,1,1,0.90)
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize }
                                Text { x: 250; width: 46
                                       textFormat: Text.PlainText
                                       anchors.verticalCenter: parent.verticalCenter
                                       horizontalAlignment: Text.AlignRight
                                       text: dayRow.modelData.precipProb > 0
                                           ? dayRow.modelData.precipProb + "%" : ""
                                       color: "#d6ecff"
                                       font.family: Theme.font
                                       font.pixelSize: Theme.subhead }
                                Text { id: loText; width: 38
                                       textFormat: Text.PlainText
                                       anchors.right: rangeTrack.left
                                       anchors.rightMargin: 8
                                       anchors.verticalCenter: parent.verticalCenter
                                       horizontalAlignment: Text.AlignRight
                                       text: win.temp(dayRow.modelData.lo)
                                       color: Qt.rgba(1,1,1,0.90)
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize }
                                Rectangle { id: rangeTrack; height: 5; radius: 2.5
                                    anchors.right: hiText.left
                                    anchors.rightMargin: 8
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: Math.max(60, dayRow.width - 430)
                                    color: Qt.rgba(0,0,0,0.25)
                                    Rectangle { height: parent.height
                                        radius: 2.5
                                        // Clamp inside the track: the
                                        // 8px minimum spilled past
                                        // the right end (into the
                                        // high-temp text) on narrow
                                        // ranges near the week high.
                                        x: Math.min(parent.width - 8,
                                            (dayRow.modelData.lo - win.weekLo)
                                            / (win.weekHi - win.weekLo)
                                            * parent.width)
                                        width: Math.min(parent.width - x,
                                            Math.max(8,
                                            (dayRow.modelData.hi
                                             - dayRow.modelData.lo)
                                            / (win.weekHi - win.weekLo)
                                            * parent.width))
                                        Behavior on x { NumberAnimation {
                                            duration: Theme.springMs
                                            easing.type: Easing.OutCubic } }
                                        Behavior on width { NumberAnimation {
                                            duration: Theme.springMs
                                            easing.type: Easing.OutCubic } }
                                        gradient: Gradient {
                                            orientation: Gradient.Horizontal
                                            GradientStop { position: 0
                                                           color: "#4da3ff" }
                                            GradientStop { position: 1
                                                           color: "#f2a13d" } } } }
                                Text { id: hiText; width: 38
                                       textFormat: Text.PlainText
                                       anchors.right: parent.right
                                       anchors.verticalCenter: parent.verticalCenter
                                       horizontalAlignment: Text.AlignRight
                                       text: win.temp(dayRow.modelData.hi)
                                       color: "white"
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       font.weight: Font.DemiBold }
                                Rectangle { visible: win.place.daily
                                                 && dayRow.index
                                                    < win.place.daily.length - 1
                                    anchors.bottom: parent.bottom
                                    anchors.left: parent.left
                                    anchors.right: parent.right; height: 1
                                    color: Qt.rgba(1,1,1,0.25) } } } } }

                // Saved places side by side (only with 2+ forecasts)
                GlassPanel { width: parent.width; radius: Theme.radiusCapsule
                             color: win.panelGlass
                             border.color: Qt.rgba(1,1,1,0.22)
                             visible: win.hasData
                                      && win.comparisonCount >= 2
                             implicitHeight: compCol.implicitHeight + 24
                    Column { id: compCol; x: 16; y: 12
                             width: parent.width - 32; spacing: 4
                        Text { text: qsTr("Saved Places Compared")
                               color: Qt.rgba(1,1,1,0.90)
                               font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               font.weight: Font.DemiBold }
                        Repeater { model: win.comparison
                            Item { id: compRow
                                   required property var modelData
                                   width: compCol.width; height: 34
                                   visible: compRow.modelData.hasData === true
                                   Accessible.role: Accessible.StaticText
                                   Accessible.name: compRow.modelData.name
                                       + (compRow.modelData.tempC !== undefined
                                          ? ", " + win.temp(compRow.modelData.tempC)
                                          : "")
                                       + (compRow.modelData.deltaC !== undefined
                                          && !compRow.modelData.selected
                                          ? qsTr(", %1 versus selected place")
                                                .arg(Weather.tempDelta(
                                                    compRow.modelData.deltaC))
                                          : "")
                                       + (compRow.modelData.feelsC !== undefined
                                          ? qsTr(", feels like %1").arg(win.temp(compRow.modelData.feelsC))
                                          : "")
                                       + (compRow.modelData.humidity !== undefined
                                          ? qsTr(", humidity %1 percent").arg(Math.round(compRow.modelData.humidity))
                                          : "")
                                       + (compRow.modelData.uvMax !== undefined
                                          ? qsTr(", UV max %1").arg(Number(compRow.modelData.uvMax).toFixed(1))
                                          : "")
                                Text { anchors.left: parent.left
                                       textFormat: Text.PlainText
                                       anchors.verticalCenter: parent.verticalCenter
                                       width: 150; elide: Text.ElideRight
                                       text: compRow.modelData.name
                                           + (compRow.modelData.selected
                                              ? qsTr("  ·  selected") : "")
                                       color: "white"; font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       font.weight: compRow.modelData.selected
                                           ? Font.DemiBold : Font.Normal }
                                Text { x: 158; width: 170
                                       textFormat: Text.PlainText
                                       anchors.verticalCenter: parent.verticalCenter
                                       elide: Text.ElideRight
                                       text: compRow.modelData.condition || ""
                                       color: Qt.rgba(1,1,1,0.90)
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize }
                                Text { anchors.right: compDelta.left
                                       textFormat: Text.PlainText
                                       anchors.rightMargin: 10
                                       anchors.verticalCenter: parent.verticalCenter
                                       text: compRow.modelData.tempC !== undefined
                                           ? win.temp(compRow.modelData.tempC)
                                           : "—"
                                       color: "white"; font.family: Theme.font
                                       font.pixelSize: Theme.fontSize
                                       font.weight: Font.DemiBold }
                                Text { id: compDelta; width: 120
                                       textFormat: Text.PlainText
                                       anchors.right: parent.right
                                       anchors.verticalCenter: parent.verticalCenter
                                       horizontalAlignment: Text.AlignRight
                                       elide: Text.ElideRight
                                       text: compRow.modelData.selected
                                           ? qsTr("H:") + win.temp(compRow.modelData.hiC)
                                             + qsTr("  L:") + win.temp(compRow.modelData.loC)
                                           : compRow.modelData.deltaC !== undefined
                                             ? Weather.tempDelta(
                                                   compRow.modelData.deltaC)
                                               + qsTr(" vs selected")
                                               + (compRow.modelData.feelsDeltaC !== undefined
                                                  ? qsTr(" · feels ")
                                                    + Weather.tempDelta(compRow.modelData.feelsDeltaC)
                                                  : "")
                                             : ""
                                       color: Qt.rgba(1,1,1,0.90)
                                       font.family: Theme.font
                                       font.pixelSize: Theme.subhead } } } } }

                // Details grid
                Grid { width: parent.width; visible: win.hasData
                       columns: width >= 700 ? 3 : 2; spacing: 12
                       readonly property real cardW:
                           (width - (columns - 1) * spacing) / columns
                    DetailCard { width: parent.cardW
                        label: qsTr("FEELS LIKE"); detailKey: "feels"
                        value: win.hasData ? win.temp(win.place.feels)
                                           + win.tempUnit().charAt(1) : "—"
                        sub: win.hasData
                            ? qsTr("Actual ") + win.temp(win.place.temp)
                              + qsTr(" · humidity ") + win.place.humidity + "%"
                              + (win.place.feelsDriver
                                 ? qsTr(" · driven by ")
                                   + win.place.feelsDriver : "")
                              + (win.place.humidex !== undefined
                                 ? qsTr(" · humidex ")
                                   + Math.round(win.place.humidex)
                                   + (win.place.humidexCategory
                                      ? " (" + win.place.humidexCategory
                                        + ")" : "") : "")
                            : "" }
                    DetailCard { width: parent.cardW
                        label: qsTr("WIND"); detailKey: "wind"
                        value: win.hasData ? win.wind(win.place.wind) : "—"
                        sub: win.hasData
                            ? qsTr("From ") + win.place.windCompass + " ("
                              + Math.round(win.place.windDir) + "°) · gusts "
                              + win.wind(win.place.gusts)
                              + (win.place.beaufortLabel
                                 ? qsTr(" · Beaufort ")
                                   + win.place.beaufort + " "
                                   + win.place.beaufortLabel : "")
                              + (win.place.gustiness
                                 ? " · " + win.place.gustiness : "")
                            : "" }
                    DetailCard { width: parent.cardW
                        label: qsTr("UV INDEX (TODAY MAX)"); detailKey: "uv"
                        value: win.hasData && win.place.uvMax !== undefined
                            ? Number(win.place.uvMax).toFixed(1) : "—"
                        sub: win.hasData
                            ? (win.place.uvCategory || win.uvWord(win.place.uvMax))
                              + (win.place.uvProtectFrom
                                 ? qsTr(" · protection ")
                                   + win.place.uvProtectFrom + "–"
                                   + win.place.uvProtectUntil
                                   + qsTr(" (UV 3+)")
                                 : win.place.uvAdvice
                                   ? qsTr(" · ") + win.place.uvAdvice : "")
                            : "" }
                    DetailCard { width: parent.cardW
                        label: qsTr("HUMIDITY"); detailKey: "humidity"
                        value: win.hasData ? win.place.humidity + "%" : "—"
                        sub: win.hasData
                            ? qsTr("Dew point ") + win.temp(win.place.dewPoint)
                              + (win.place.dewComfort
                                 ? qsTr(" · ") + win.place.dewComfort : "")
                              + (win.place.absHumidity !== undefined
                                 ? qsTr(" · ")
                                   + Number(win.place.absHumidity).toFixed(1)
                                   + qsTr(" g/m³") : "")
                              + (win.place.vpdKpa !== undefined
                                 ? qsTr(" · VPD ")
                                   + Number(win.place.vpdKpa).toFixed(2)
                                   + qsTr(" kPa") : "")
                            : "" }
                    DetailCard { width: parent.cardW
                        label: qsTr("PRECIPITATION"); detailKey: "precip"
                        value: win.hasData
                            ? win.precip(win.place.precip) : "—"
                        sub: win.hasData && win.place.daily
                             && win.place.daily.length > 0
                            ? qsTr("Last hour · ")
                              + win.precip(win.place.daily[0].precipSum)
                              + qsTr(" expected today")
                              + (win.place.rainStartInHours !== undefined
                                 && win.place.rainStartInHours > 0
                                 && win.place.rainStartInHours <= 6
                                 ? qsTr(" · rain likely in %1 h (%2)")
                                       .arg(win.place.rainStartInHours)
                                       .arg(win.place.rainStartLabel)
                                 : win.place.precipFirstLikely
                                   ? qsTr(" · likely from ")
                                     + win.place.precipFirstLikely : "")
                              + (win.place.precipDominantType
                                 ? qsTr(" · mostly ")
                                   + win.place.precipDominantType
                                         .toLowerCase() : "")
                              + (win.place.snowNext24Cm !== undefined
                                 && win.place.snowNext24Cm > 0
                                 ? qsTr(" · snow ")
                                   + win.snow(win.place.snowNext24Cm)
                                   + qsTr(" in 24 h") : "")
                              : "" }
                    GlassPanel { width: parent.cardW; height: 104; radius: Theme.radiusCard
                        color: Theme.reduceTransparency ? Theme.glass
                                                       : win.panelGlass
                        border.color: Qt.rgba(1,1,1,0.22)
                        activeFocusOnTab: true
                        Keys.onSpacePressed: win.openDetail("pressure",
                            qsTr("PRESSURE"),
                            win.hasData ? win.pressure(win.place.pressure) : "—",
                            qsTr("Mean sea-level pressure"))
                        Keys.onReturnPressed: win.openDetail("pressure",
                            qsTr("PRESSURE"),
                            win.hasData ? win.pressure(win.place.pressure) : "—",
                            qsTr("Mean sea-level pressure"))
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Pressure")
                        Accessible.onPressAction: win.openDetail("pressure",
                            qsTr("PRESSURE"),
                            win.hasData ? win.pressure(win.place.pressure) : "—",
                            qsTr("Mean sea-level pressure"))
                        MouseArea { anchors.fill: parent; hoverEnabled: true
                            onClicked: win.openDetail("pressure",
                                qsTr("PRESSURE"),
                                win.hasData ? win.pressure(win.place.pressure) : "—",
                                qsTr("Mean sea-level pressure")) }
                        Column { x: 14; y: 10; width: parent.width - 28; spacing: 2
                            Text { text: qsTr("PRESSURE")
                                   color: Theme.reduceTransparency
                                          ? Theme.muted
                                          : Qt.rgba(1,1,1,0.92)
                                   font.family: Theme.font; font.pixelSize: Theme.subhead
                                   font.weight: Font.DemiBold }
                            Canvas { width: parent.width; height: 52
                                property real val: win.hasData ? win.place.pressure : 1013
                                // Repaint in the new unit when the
                                // View-menu pressure choice changes.
                                property string unit: Weather.pressureUnit
                                // White ink only on the sky panel;
                                // Reduce Transparency glass is light
                                // in light mode (DetailCard grammar).
                                property color ink: Theme.reduceTransparency
                                    ? Theme.text : "white"
                                onValChanged: requestPaint()
                                onUnitChanged: requestPaint()
                                onInkChanged: requestPaint()
                                Accessible.role: Accessible.StaticText
                                Accessible.name: qsTr("Pressure %1")
                                    .arg(win.pressure(val))
                                    + (win.hasData
                                       && win.place.pressureTrendWord
                                       ? qsTr(", %1 over 3 hours")
                                             .arg(win.place.pressureTrendWord)
                                             + (win.place.pressureRate !== undefined
                                                ? qsTr(", %1 hPa per hour")
                                                      .arg(Number(win.place.pressureRate).toFixed(2))
                                                : "")
                                       : "")
                                onPaint: {
                                    var ctx = getContext("2d"); ctx.reset()
                                    var cx = width / 2, cy = 50, r = 42
                                    ctx.strokeStyle = Qt.rgba(ink.r, ink.g,
                                                              ink.b, 0.35)
                                    ctx.lineWidth = 5; ctx.lineCap = "round"
                                    ctx.beginPath()
                                    ctx.arc(cx, cy, r, Math.PI, 2 * Math.PI); ctx.stroke()
                                    var f = Math.max(0, Math.min(1, (val - 970) / 80))
                                    ctx.strokeStyle = ink
                                    ctx.beginPath()
                                    ctx.arc(cx, cy, r, Math.PI, Math.PI + f * Math.PI); ctx.stroke()
                                    ctx.fillStyle = ink
                                    ctx.font = "600 15px Inter"
                                    ctx.textAlign = "center"
                                    ctx.fillText(win.pressure(val), cx, cy - 8)
                                } }
                            Row { width: parent.width
                                Text { width: parent.width / 2; text: qsTr("Low")
                                       color: Theme.reduceTransparency
                                              ? Theme.muted
                                              : Qt.rgba(1,1,1,0.92)
                                       font.family: Theme.font; font.pixelSize: Theme.caption }
                                Text { width: parent.width / 2; text: qsTr("High")
                                       horizontalAlignment: Text.AlignRight
                                       color: Theme.reduceTransparency
                                              ? Theme.muted
                                              : Qt.rgba(1,1,1,0.92)
                                       font.family: Theme.font; font.pixelSize: Theme.caption } }
                            Text { width: parent.width
                                   textFormat: Text.PlainText
                                   horizontalAlignment: Text.AlignHCenter
                                   elide: Text.ElideRight
                                   color: Theme.reduceTransparency
                                          ? Theme.muted
                                          : Qt.rgba(1,1,1,0.85)
                                   font.family: Theme.font
                                   font.pixelSize: Theme.caption
                                   text: win.hasData
                                       && win.place.pressureTrendWord
                                       ? win.place.pressureTrendWord
                                         + qsTr(" (3 h)")
                                         + (win.place.pressureRate !== undefined
                                            ? qsTr(" · ")
                                              + (win.place.pressureRate >= 0 ? "+" : "")
                                              + Number(win.place.pressureRate).toFixed(2)
                                              + qsTr(" hPa/h")
                                            : "")
                                         + (win.place.pressureMin24 !== undefined
                                            ? qsTr(" · 24 h ")
                                              + win.pressure(win.place.pressureMin24)
                                              + "–"
                                              + win.pressure(win.place.pressureMax24)
                                            : "")
                                       : "" } } }
                    DetailCard { width: parent.cardW
                        label: qsTr("CLOUD COVER"); detailKey: "cloud"
                        value: win.hasData ? win.place.cloudCover + "%" : "—"
                        sub: win.hasData
                            ? (win.place.cloudWord || win.place.condition)
                              + (win.place.cloudLayerWord
                                 ? " · " + win.place.cloudLayerWord : "")
                              + (win.place.cloudMean24 !== undefined
                                 ? qsTr(" · 24 h mean ")
                                   + Math.round(win.place.cloudMean24)
                                   + "%"
                                   + (win.place.cloudClearestLabel
                                      ? qsTr(", clearest ")
                                        + win.place.cloudClearestLabel
                                      : "") : "")
                            : "" }
                    DetailCard { width: parent.cardW
                        label: qsTr("VISIBILITY"); detailKey: "visibility"
                        value: win.hasData && win.place.visibility >= 0
                            ? win.visibility(win.place.visibility)
                            : "—"
                        sub: win.hasData && win.place.visibility >= 0
                            ? (win.place.visibilityWord
                               || qsTr("Current hour"))
                              + (win.place.fogRisk
                                 && win.place.fogRisk !== "Low fog risk"
                                 ? qsTr(" · ") + win.place.fogRisk
                                   + qsTr(" (derived)")
                                 : "")
                            : qsTr("Not reported here") }
                    // Sunrise/sunset arc: sun dot at the place-local
                    // progress through daylight (derived.sunProgress);
                    // below-horizon (night) pins it to the nearer end.
                    GlassPanel { width: parent.cardW; height: 104
                        radius: Theme.radiusCard
                        color: Qt.rgba(1, 1, 1, 0.16)
                        border.width: Theme.hairlineWidth
                        border.color: Qt.rgba(1, 1, 1, 0.22)
                        activeFocusOnTab: true
                        function openSun() { win.openDetail("sun",
                            qsTr("SUNRISE / SUNSET"),
                            win.hasData ? win.place.sunrise + " / "
                                          + win.place.sunset : "—",
                            qsTr("Place local time")) }
                        Keys.onSpacePressed: openSun()
                        Keys.onReturnPressed: openSun()
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Sunrise / Sunset")
                        Accessible.onPressAction: openSun()
                        MouseArea { anchors.fill: parent; hoverEnabled: true
                                    onClicked: parent.openSun() }
                        Column { anchors.left: parent.left
                                 anchors.leftMargin: 16
                                 anchors.right: parent.right
                                 anchors.rightMargin: 16
                                 anchors.verticalCenter: parent.verticalCenter
                                 spacing: 2
                            Row { width: parent.width; spacing: 6
                                GlassIcon { name: "sun"; width: 14
                                            height: 14; color: "white"
                                            anchors.verticalCenter: parent.verticalCenter }
                                Text { text: qsTr("SUNRISE / SUNSET")
                                       color: Qt.rgba(1,1,1,0.90)
                                       font.family: Theme.font
                                       font.pixelSize: Theme.subhead
                                       font.weight: Font.DemiBold } }
                            Canvas { id: sunArc; width: parent.width
                                     height: 44
                                property real progress: win.hasData
                                    ? Weather.sunProgress(
                                          win.placeLocalMinutes(win.place)
                                              + (win.clockTick, 0),
                                          win.place.sunrise,
                                          win.place.sunset) : -1
                                onProgressChanged: requestPaint()
                                onWidthChanged: requestPaint()
                                Accessible.role: Accessible.StaticText
                                Accessible.name: win.hasData
                                    ? qsTr("Sunrise %1, sunset %2, place local time")
                                          .arg(win.place.sunrise)
                                          .arg(win.place.sunset)
                                      + (win.place.daylightMinutes !== undefined
                                         ? qsTr(", daylight %1 hours %2 minutes")
                                               .arg(Math.floor(
                                                   win.place.daylightMinutes / 60))
                                               .arg(win.place.daylightMinutes % 60)
                                         : "")
                                      + (Weather.sunCountdown(
                                             win.placeLocalMinutes(win.place)
                                                 + (win.clockTick, 0),
                                             win.place.sunrise,
                                             win.place.sunset)
                                         ? ". " + Weather.sunCountdown(
                                               win.placeLocalMinutes(win.place),
                                               win.place.sunrise,
                                               win.place.sunset)
                                         : "")
                                    : qsTr("Sunrise and sunset unavailable")
                                onPaint: {
                                    var ctx = getContext("2d"); ctx.reset()
                                    var cx = width / 2, cy = 42
                                    var r = Math.min(width / 2 - 8, 62)
                                    ctx.strokeStyle = "rgba(255,255,255,0.35)"
                                    ctx.lineWidth = 2.5; ctx.lineCap = "round"
                                    ctx.beginPath()
                                    ctx.arc(cx, cy, r, Math.PI, 2 * Math.PI)
                                    ctx.stroke()
                                    if (progress >= 0) {
                                        var a = Math.PI + progress * Math.PI
                                        ctx.strokeStyle = "#f2b13d"
                                        ctx.beginPath()
                                        ctx.arc(cx, cy, r, Math.PI, a)
                                        ctx.stroke()
                                        ctx.fillStyle = "#f7c65c"
                                        ctx.beginPath()
                                        ctx.arc(cx + Math.cos(a) * r,
                                                cy + Math.sin(a) * r,
                                                5, 0, Math.PI * 2)
                                        ctx.fill()
                                    }
                                    ctx.fillStyle = "white"
                                    ctx.font = "600 13px Inter"
                                    ctx.textAlign = "center"
                                    ctx.fillText(win.hasData
                                        ? win.place.sunrise + " / "
                                          + win.place.sunset : "—",
                                        cx, cy - 6)
                                } }
                            Text { width: parent.width; elide: Text.ElideRight
                                   textFormat: Text.PlainText
                                   color: Qt.rgba(1,1,1,0.90)
                                   font.family: Theme.font
                                   font.pixelSize: Theme.subhead
                                   text: win.hasData
                                       && win.place.polarState === "polar-day"
                                       ? qsTr("Polar day — the sun stays up")
                                       : win.hasData
                                         && win.place.polarState === "polar-night"
                                         ? qsTr("Polar night — the sun stays down")
                                           + (win.place.civilDawn
                                              ? qsTr(" · twilight ")
                                                + win.place.civilDawn + "–"
                                                + win.place.civilDusk : "")
                                         : win.hasData
                                           && win.place.daylightMinutes !== undefined
                                           ? (Weather.sunCountdown(
                                                  win.placeLocalMinutes(win.place)
                                                      + (win.clockTick, 0),
                                                  win.place.sunrise,
                                                  win.place.sunset)
                                              ? Weather.sunCountdown(
                                                    win.placeLocalMinutes(win.place),
                                                    win.place.sunrise,
                                                    win.place.sunset)
                                                + qsTr(" · ")
                                              : "")
                                             + qsTr("Daylight %1 h %2 min")
                                                 .arg(Math.floor(
                                                     win.place.daylightMinutes / 60))
                                                 .arg(win.place.daylightMinutes % 60)
                                             + (win.place.solarNoon
                                                ? qsTr(" · solar noon ")
                                                  + win.place.solarNoon : "")
                                             + (win.place.nightKind
                                                ? qsTr(" · ")
                                                  + win.place.nightKind : "")
                                           : qsTr("Place local time") } } }
                    DetailCard { width: parent.cardW
                        label: qsTr("MOON"); detailKey: "moon"
                        value: win.hasData && win.place.moonName
                            ? win.place.moonName : win.moonPhase().name
                        sub: win.hasData && win.place.moonName
                            ? qsTr("%1% illuminated").arg(win.place.moonIllum)
                              + (win.place.moonrise
                                 ? qsTr(" · rises ")
                                   + win.place.moonrise : "")
                              + (win.place.moonset
                                 ? qsTr(" · sets ")
                                   + win.place.moonset : "")
                              + (win.place.moonNote
                                 ? qsTr(" · ") + win.place.moonNote : "")
                              + (win.place.moonDistanceKm !== undefined
                                 ? qsTr(" · ")
                                   + Math.round(win.place.moonDistanceKm / 1000)
                                   + qsTr("k km")
                                   + (win.place.moonDistanceWord
                                      ? " (" + win.place.moonDistanceWord
                                        + ")" : "") : "")
                              + (win.place.nextFullMoon
                                 ? qsTr(" · full ~")
                                   + win.place.nextFullMoon : "")
                              + (win.place.moonTrend
                                 ? qsTr(" · ") + win.place.moonTrend
                                 : "")
                              + qsTr(" · computed, approx")
                            : qsTr("%1% illuminated · phase computed from date")
                                  .arg(win.moonPhase().illum) }
                    DetailCard { width: parent.cardW
                        label: qsTr("TWILIGHT")
                        value: win.hasData && win.place.civilDawn
                            ? win.place.civilDawn + "–"
                              + win.place.civilDusk
                            : win.hasData && win.place.nightKind
                              ? qsTr("All night") : "—"
                        sub: win.hasData
                            ? qsTr("Civil dawn–dusk")
                              + (win.place.astroDawn
                                 ? qsTr(" · dark ")
                                   + win.place.astroDusk + "–"
                                   + win.place.astroDawn : "")
                              + (win.place.nauticalDawn
                                 ? qsTr(" · nautical ")
                                   + win.place.nauticalDawn + "–"
                                   + win.place.nauticalDusk : "")
                              + (win.place.nightKind
                                 ? qsTr(" · ") + win.place.nightKind : "")
                              + qsTr(" · computed, approx")
                            : "" }
                    DetailCard { width: parent.cardW
                        label: qsTr("GOLDEN / BLUE HOUR"); detailKey: "sun"
                        value: win.hasData && win.place.goldenEvening
                            ? win.place.goldenEvening
                            : win.hasData && win.place.goldenMorning
                              ? win.place.goldenMorning : "—"
                        sub: win.hasData
                            ? (win.place.goldenMorning
                               ? qsTr("Golden ") + win.place.goldenMorning
                                 + qsTr(" / ") : qsTr("Golden evening "))
                              + (win.place.blueMorning
                                 ? qsTr("· blue ")
                                   + win.place.blueMorning + " / " : "")
                              + (win.place.blueEvening
                                 ? win.place.blueEvening : "")
                              + qsTr(" · computed, approx")
                            : "" }
                    DetailCard { width: parent.cardW
                        label: qsTr("POLLEN")
                        value: win.hasData
                               && win.place.pollenValue !== undefined
                            ? Math.round(win.place.pollenValue)
                              + qsTr(" grains/m³") : "—"
                        sub: win.hasData
                               && win.place.pollenValue !== undefined
                            ? win.place.pollenType + qsTr(" · ")
                              + win.place.pollenCategory
                              + (win.place.pollenPeakValue !== undefined
                                 ? qsTr(" · peaks ")
                                   + Math.round(win.place.pollenPeakValue)
                                   + (win.place.pollenPeakLabel
                                      ? qsTr(" around ")
                                        + win.place.pollenPeakLabel
                                      : "") : "")
                              + qsTr(" · CAMS via Open-Meteo")
                            : qsTr("Not reported here (CAMS covers Europe)") }
                    DetailCard { width: parent.cardW
                        label: qsTr("NEXT 24 HOURS"); detailKey: "feels"
                        value: win.hasData
                               && win.place.tempMin24 !== undefined
                            ? win.temp(win.place.tempMin24) + " / "
                              + win.temp(win.place.tempMax24) : "—"
                        sub: win.hasData
                            ? qsTr("Low / high")
                              + (win.place.feelsMax24 !== undefined
                                 ? qsTr(" · feels up to ")
                                   + win.temp(win.place.feelsMax24) : "")
                              + (win.place.frostRisk
                                 ? qsTr(" · ") + win.place.frostRisk
                                   + qsTr(" (derived)") : "")
                              + (win.place.tempTrendWord
                                 ? " · " + win.place.tempTrendWord
                                   + (win.place.tempDelta6h !== undefined
                                      ? " (" + Weather.tempDelta(
                                            win.place.tempDelta6h)
                                        + qsTr(" in 6 h)") : "")
                                 : "")
                              + (win.place.humidityMin24 !== undefined
                                 ? qsTr(" · humidity ")
                                   + Math.round(win.place.humidityMin24)
                                   + "–"
                                   + Math.round(win.place.humidityMax24)
                                   + "%" : "")
                            : "" }
                    DetailCard { width: parent.cardW
                        label: qsTr("AVERAGES"); detailKey: "averages"
                        value: win.avgHiDiff() !== null
                            ? Weather.tempDelta(win.avgHiDiff()) : "—"
                        sub: qsTr("Today's high vs the 10-day average high")
                            + (win.hasData && win.place.weekWarmestDay
                               ? qsTr(" · warmest ")
                                 + win.place.weekWarmestDay
                                 + qsTr(", coldest ")
                                 + win.place.weekColdestDay : "")
                            + (win.hasData
                               && win.place.tomorrowHiDelta !== undefined
                               ? qsTr(" · tomorrow high ")
                                 + Weather.tempDelta(
                                       win.place.tomorrowHiDelta)
                                 + qsTr(" vs today") : "")
                            + (win.hasData
                               && win.place.diurnalRange !== undefined
                               ? qsTr(" · swing ")
                                 + Weather.tempDelta(
                                       win.place.diurnalRange)
                                       .replace("+", "")
                                 + (win.place.diurnalRangeWord
                                    ? " (" + win.place.diurnalRangeWord
                                      + ")" : "") : "") }
                    DetailCard { width: parent.cardW
                        label: qsTr("WIND GUSTS"); detailKey: "gusts"
                        value: win.hasData ? win.wind(win.place.gusts) : "—"
                        sub: win.hasData
                            ? qsTr("Sustained ") + win.wind(win.place.wind)
                              + qsTr(" from ") + win.place.windCompass
                              + (win.place.gustPeak24 !== undefined
                                 ? qsTr(" · peak ") + win.wind(win.place.gustPeak24)
                                   + qsTr(" at ") + win.place.gustPeak24Label
                                   + (win.place.gustPeak24Compass
                                      ? qsTr(" from ")
                                        + win.place.gustPeak24Compass : "")
                                 : "") : "" }
                    DetailCard { width: parent.cardW
                        label: qsTr("COMFORT")
                        value: win.hasData
                               && win.place.heatIndex !== undefined
                            ? win.temp(win.place.heatIndex)
                              + win.tempUnit().charAt(1)
                            : win.hasData
                              && win.place.windChill !== undefined
                            ? win.temp(win.place.windChill)
                              + win.tempUnit().charAt(1)
                            : win.hasData
                              && win.place.wetBulb !== undefined
                            ? win.temp(win.place.wetBulb)
                              + win.tempUnit().charAt(1) : "—"
                        sub: win.hasData
                            ? (win.place.heatIndex !== undefined
                               ? qsTr("Heat index")
                               : win.place.windChill !== undefined
                               ? qsTr("Wind chill")
                               : qsTr("Wet-bulb temperature"))
                              + (win.place.wetBulb !== undefined
                                 && win.place.heatIndex !== undefined
                                 ? qsTr(" · wet-bulb ")
                                   + win.temp(win.place.wetBulb) : "")
                              + (win.place.frostPoint !== undefined
                                 ? qsTr(" · frost point ")
                                   + win.temp(win.place.frostPoint)
                                 : "")
                              + (win.place.vpdWord
                                 ? " · " + win.place.vpdWord : "")
                            : "" }
                    DetailCard { width: parent.cardW
                        label: qsTr("10-DAY OUTLOOK")
                        value: win.hasData
                               && win.place.weekAvgHi !== undefined
                            ? win.temp(win.place.weekAvgHi) + " / "
                              + win.temp(win.place.weekAvgLo) : "—"
                        sub: win.hasData
                            ? qsTr("Average high / low")
                              + (win.place.weekPrecipMm !== undefined
                                 ? qsTr(" · ")
                                   + win.precip(win.place.weekPrecipMm)
                                   + qsTr(" total precip") : "")
                              + (win.place.weekWettestDay
                                 ? qsTr(" · wettest ")
                                   + win.place.weekWettestDay : "")
                              + (win.place.weekWindiestDay
                                 ? qsTr(" · windiest ")
                                   + win.place.weekWindiestDay : "")
                              + (win.place.weekSunniestDay
                                 ? qsTr(" · sunniest ")
                                   + win.place.weekSunniestDay : "")
                              + (win.place.weekSnowCm !== undefined
                                 && win.place.weekSnowCm > 0
                                 ? qsTr(" · snow ")
                                   + win.snow(win.place.weekSnowCm)
                                 : "")
                            : "" }
                    // Second depth batch cards. Heuristics
                    // (outdoor window, clothing) are labelled
                    // derived; the rest are fetched/derived
                    // measurements, absent when unreported.
                    DetailCard { width: parent.cardW
                        label: qsTr("BEST OUTDOOR WINDOW")
                        value: win.hasData && win.place.bestWindowFrom
                            ? win.place.bestWindowFrom + "–"
                              + win.place.bestWindowUntil : "—"
                        sub: win.hasData && win.place.bestWindowFrom
                            ? win.place.bestWindowWord + qsTr(" · score ")
                              + win.place.bestWindowScore
                              + qsTr("/100 · derived from the forecast")
                            : qsTr("Not enough hourly forecast") }
                    DetailCard { width: parent.cardW
                        label: qsTr("WHAT TO WEAR")
                        value: win.hasData
                            ? win.temp(win.place.feels)
                              + win.tempUnit().charAt(1) : "—"
                        sub: win.hasData && win.place.clothingAdvice
                            ? win.place.clothingAdvice
                              + qsTr(" · derived guidance")
                            : "" }
                    DetailCard { width: parent.cardW
                        label: qsTr("AIR POLLUTANTS")
                        value: win.hasData
                               && win.place.dominantPollutant
                            ? win.place.dominantPollutant : "—"
                        sub: win.hasData
                               && win.place.dominantPollutant
                            ? Math.round(
                                  win.place.dominantPollutantValue)
                              + qsTr(" µg/m³ · ")
                              + Number(win.place
                                           .dominantPollutantRatio)
                                    .toFixed(1)
                              + qsTr("× WHO guideline (derived)")
                              + (win.place.aqiEu !== undefined
                                 ? qsTr(" · European AQI ")
                                   + win.place.aqiEu
                                   + (win.place.europeanAqiCategory
                                      ? " (" + win.place
                                            .europeanAqiCategory
                                        + ")" : "") : "")
                            : qsTr("Not reported here") }
                    DetailCard { width: parent.cardW
                        label: qsTr("SUNSHINE & SOLAR")
                        value: win.hasData
                               && win.place.sunshineFraction !== undefined
                            ? Math.round(win.place.sunshineFraction
                                         * 100) + "%" : "—"
                        sub: qsTr("Of daylight sunny today (forecast)")
                            + (win.hasData
                               && win.place.radiationPeak !== undefined
                               ? qsTr(" · radiation peaks ")
                                 + Math.round(win.place.radiationPeak)
                                 + qsTr(" W/m²")
                                 + (win.place.radiationPeakLabel
                                    ? qsTr(" at ")
                                      + win.place.radiationPeakLabel
                                    : "") : "")
                            + (win.hasData && win.place.et0Word
                               ? " · " + win.place.et0Word : "") }
                    DetailCard { width: parent.cardW
                        label: qsTr("STORM ENERGY (CAPE)")
                        value: win.hasData
                               && win.place.capePeak !== undefined
                            ? Math.round(win.place.capePeak)
                              + qsTr(" J/kg") : "—"
                        sub: win.hasData
                               && win.place.capePeak !== undefined
                            ? (win.place.capeCategory || "")
                              + (win.place.capePeakLabel
                                 ? qsTr(" · peaks ")
                                   + win.place.capePeakLabel : "")
                              + qsTr(" · forecast instability")
                            : qsTr("Not reported here") }
                    DetailCard { width: parent.cardW
                        label: qsTr("FREEZING LEVEL")
                        value: win.hasData
                               && win.place.freezingMinM !== undefined
                            ? win.elevation(win.place.freezingMinM)
                            : "—"
                        sub: win.hasData && win.place.freezingWord
                            ? win.place.freezingWord
                              + (win.place.freezingMaxM !== undefined
                                 ? qsTr(" · up to ")
                                   + win.elevation(
                                         win.place.freezingMaxM)
                                 : "")
                            : qsTr("Not reported here") }
                    // Third depth batch cards: activity/health
                    // scores are transparent derived heuristics
                    // (labelled); timing/weekend are derived
                    // from the hourly/daily forecast.
                    DetailCard { width: parent.cardW
                        label: qsTr("RUNNING & CYCLING")
                        value: win.hasData
                               && win.place.runScore !== undefined
                            ? win.place.runScore + qsTr(" / ")
                              + (win.place.cycleScore !== undefined
                                 ? win.place.cycleScore : "—")
                            : "—"
                        sub: win.hasData
                               && win.place.runScore !== undefined
                            ? qsTr("Run ") + win.place.runWord
                              + qsTr(" · cycle ")
                              + (win.place.cycleWord || "—")
                              + qsTr(" · score /100, derived heuristic")
                            : qsTr("Not enough forecast data") }
                    DetailCard { width: parent.cardW
                        label: qsTr("LAUNDRY & GARDEN")
                        value: win.hasData
                               && win.place.laundryScore !== undefined
                            ? win.place.laundryScore + qsTr("/100")
                            : "—"
                        sub: win.hasData
                            ? (win.place.laundryWord
                               ? qsTr("Drying: ")
                                 + win.place.laundryWord
                                 + qsTr(" (derived heuristic)")
                               : "")
                              + (win.place.gardenAdvice
                                 ? qsTr(" · ") + win.place.gardenAdvice
                                 : "")
                            : "" }
                    DetailCard { width: parent.cardW
                        label: qsTr("STARGAZING TONIGHT")
                        value: win.hasData
                               && win.place.starScore !== undefined
                            ? win.place.starScore + qsTr("/100")
                            : "—"
                        sub: win.hasData
                               && win.place.starScore !== undefined
                            ? win.place.starWord
                              + qsTr(" · night cloud, humidity, fog and moonlight (derived heuristic)")
                            : qsTr("Needs night hours in the forecast") }
                    DetailCard { width: parent.cardW
                        label: qsTr("DRIVING")
                        value: win.hasData && win.place.drivingRisk
                            ? win.place.drivingRisk.split(" ")[0]
                            : "—"
                        sub: win.hasData && win.place.drivingRisk
                            ? win.place.drivingRisk
                              + qsTr(" · from visibility, rain, gusts and conditions (derived)")
                            : qsTr("Not reported here") }
                    DetailCard { width: parent.cardW
                        label: qsTr("HEALTH & HUMIDITY")
                        value: win.hasData && win.place.humidityBand
                            ? win.place.humidityBand : "—"
                        sub: win.hasData
                            ? (win.place.heatHealth
                               && win.place.heatHealth.indexOf("Low") !== 0
                               ? win.place.heatHealth
                               : win.place.coldStress
                                 && win.place.coldStress.indexOf("Low") !== 0
                                 ? win.place.coldStress
                                   + (win.place.windChillCategory
                                      ? qsTr(" (")
                                        + win.place.windChillCategory
                                        + qsTr(" wind chill)")
                                      : "")
                                 : qsTr("Low heat/cold risk (derived)"))
                              + (win.place.uvBurnMinutes !== undefined
                                 ? qsTr(" · fair skin could burn in ~")
                                   + win.place.uvBurnMinutes
                                   + qsTr(" min at peak UV (rough estimate)")
                                 : "")
                            : "" }
                    DetailCard { width: parent.cardW
                        label: qsTr("RAIN TIMING")
                        value: win.hasData
                               && win.place.dryWindowHours !== undefined
                            ? win.place.dryWindowHours + qsTr(" h dry")
                            : "—"
                        sub: win.hasData
                            ? (win.place.rainNow
                               ? win.place.rainStopInHours > 0
                                 ? qsTr("Rain easing by ")
                                   + win.place.rainStopLabel
                                 : qsTr("Rain through the next 24 h")
                               : qsTr("Not raining now"))
                              + (win.place.dryWindowFrom
                                 ? qsTr(" · longest dry ")
                                   + win.place.dryWindowFrom + "–"
                                   + win.place.dryWindowUntil
                                 : "")
                              + (win.place.morningWord
                                 ? qsTr(" · ") + win.place.morningWord
                                 : "")
                              + qsTr(" (derived)")
                            : "" }
                    DetailCard { width: parent.cardW
                        label: qsTr("WEEKEND")
                        value: win.hasData && win.place.weekendLabel
                            ? win.place.weekendLabel : "—"
                        sub: win.hasData && win.place.weekendLabel
                            ? (win.place.weekendAvgHi !== undefined
                               ? qsTr("H ") + win.temp(win.place.weekendAvgHi)
                                 + qsTr(" / L ")
                                 + win.temp(win.place.weekendAvgLo)
                               : "")
                              + (win.place.weekendMaxProb !== undefined
                                 ? qsTr(" · ")
                                   + win.place.weekendMaxProb
                                   + qsTr("% peak precip")
                                 : "")
                              + (win.place.weekendWord
                                 ? qsTr(" · ") + win.place.weekendWord
                                 : "")
                              + (win.place.warmRank !== undefined
                                 ? qsTr(" · today #")
                                   + win.place.warmRank
                                   + qsTr(" warmest of ")
                                   + win.place.warmRankTotal
                                 : "")
                            : qsTr("No weekend in the forecast") }
                    DetailCard { width: parent.cardW
                        label: qsTr("WHY IT FEELS LIKE THAT")
                        value: win.hasData && win.place.feelsDelta !== undefined
                            ? Weather.tempDelta(win.place.feelsDelta) : "—"
                        sub: win.hasData && win.place.feelsExplain
                            ? win.place.feelsExplain + qsTr(" (derived)")
                            : qsTr("Not enough data") }
                    DetailCard { width: parent.cardW
                        label: qsTr("WIND DIRECTION (24 H)")
                        value: win.hasData && win.place.windDistDominant
                            ? win.place.windDistDominant + qsTr(" · ")
                              + win.place.windDistShare + "%" : "—"
                        sub: win.hasData && win.place.windDistText
                            ? win.place.windDistText
                              + qsTr(" of hours (derived from forecast)")
                            : qsTr("Not reported here") }
                    DetailCard { width: parent.cardW
                        label: qsTr("PRECIPITATION TIMELINE")
                        value: win.hasData && win.place.precipTimeline
                            ? win.place.precipTimeline.split(" · ")[0] : "—"
                        sub: win.hasData && win.place.precipTimeline
                            ? win.place.precipTimeline + qsTr(" (forecast)")
                            : qsTr("Not reported here") }
                    DetailCard { width: parent.cardW
                        label: qsTr("SNOW & ICE")
                        value: win.hasData
                               && win.place.snowDepthMaxCm !== undefined
                               && win.place.snowDepthMaxCm > 0
                            ? Number(win.place.snowDepthMaxCm).toFixed(1)
                              + qsTr(" cm depth")
                            : win.hasData && win.place.snowIceWord
                              ? win.place.snowIceWord.split(":")[0] : "—"
                        sub: win.hasData && win.place.snowIceWord
                            ? win.place.snowIceWord
                            : qsTr("Not reported here") }
                    DetailCard { width: parent.cardW
                        label: qsTr("THUNDERSTORM RISK")
                        value: win.hasData && win.place.stormRisk
                            ? win.place.stormRisk : "—"
                        sub: win.hasData && win.place.stormWord
                            ? win.place.stormWord
                            : qsTr("Needs CAPE in the forecast") }
                    DetailCard { width: parent.cardW
                        label: qsTr("FOG & VISIBILITY (24 H)")
                        value: win.hasData
                               && win.place.lowVisHours !== undefined
                            ? win.place.lowVisHours + qsTr(" low-vis h")
                            : "—"
                        sub: win.hasData && win.place.fogAdvice
                            ? win.place.fogAdvice
                            : qsTr("Not reported here") }
                    DetailCard { width: parent.cardW
                        label: qsTr("AIR & UV ADVICE")
                        value: win.hasData
                               && win.place.uvHours3 !== undefined
                            ? win.place.uvHours3 + qsTr(" h UV 3+")
                            : "—"
                        sub: win.hasData
                            ? ((win.place.aqiAdvice || "")
                               + (win.place.uvAdviceRefined
                                  ? (win.place.aqiAdvice ? " · " : "")
                                    + win.place.uvAdviceRefined : "")
                               || qsTr("Not reported here"))
                            : "" }
                    DetailCard { width: parent.cardW
                        label: qsTr("FORECAST CONTEXT")
                        value: win.hasData
                               && win.place.tempAnomaly !== undefined
                            ? Weather.tempDelta(win.place.tempAnomaly)
                            : "—"
                        sub: win.hasData
                            ? ((win.place.tempAnomalyWord || "")
                               + (win.place.forecastExtremes
                                  ? " · " + win.place.forecastExtremes : "")
                               || qsTr("Not enough forecast days"))
                            : "" }
                    DetailCard { width: parent.cardW
                        label: qsTr("COMMUTE")
                        value: win.hasData && win.place.commuteMorning
                            ? qsTr("AM ") + win.place.commuteMorning.split(",")[0]
                            : win.hasData && win.place.commuteEvening
                              ? qsTr("PM ") + win.place.commuteEvening.split(",")[0]
                              : "—"
                        sub: win.hasData
                            ? (win.place.commuteMorning
                               || win.place.commuteEvening
                               ? ((win.place.commuteMorning
                                   ? qsTr("07–09: ") + win.place.commuteMorning : "")
                                  + (win.place.commuteEvening
                                     ? (win.place.commuteMorning ? " · " : "")
                                       + qsTr("17–19: ") + win.place.commuteEvening : "")
                                  + qsTr(" (derived)"))
                               : qsTr("Commute hours not in this forecast"))
                            : "" }
                    DetailCard { width: parent.cardW
                        label: qsTr("PETS & PLANTS")
                        value: win.hasData && win.place.petHint
                            ? win.place.petHint.split(":")[0] : "—"
                        sub: win.hasData
                            ? ((win.place.petHint || "")
                               + (win.place.plantHint
                                  ? " · " + win.place.plantHint : "")
                               || qsTr("Not enough data"))
                            : "" }
                    DetailCard { width: parent.cardW
                        label: qsTr("SOLAR ESTIMATE")
                        value: win.hasData
                               && win.place.solarKwhPerKwp !== undefined
                            ? "~" + Number(win.place.solarKwhPerKwp).toFixed(2)
                              + qsTr(" kWh/kWp") : "—"
                        sub: qsTr("Rough next-24 h yield per kWp from forecast radiation (derived estimate)") }
                    DetailCard { width: parent.cardW
                        label: qsTr("LAYERS & UMBRELLA")
                        value: win.hasData && win.place.clothingLayers
                            ? win.place.clothingLayers.split(" (")[0] : "—"
                        sub: win.hasData
                            ? ((win.place.clothingLayers || "")
                               + (win.place.umbrellaAdvice
                                  ? " · " + win.place.umbrellaAdvice : "")
                               || qsTr("Not enough data"))
                            : "" } }

                // Footer
                Row { id: footerRow; width: parent.width
                      visible: win.place !== null; spacing: 10
                    Column { width: footerRow.width - 60; spacing: 4
                    Text { width: parent.width; wrapMode: Text.Wrap
                           textFormat: Text.PlainText
                           color: Qt.rgba(1,1,1,0.78); font.family: Theme.font
                           font.pixelSize: Theme.subhead; lineHeight: Theme.lineHeightBody
                           text: win.hasData
                               ? qsTr("Open-Meteo · ")
                                 + win.place.timezone + " · "
                                 + Number(win.place.lat).toFixed(2) + ", "
                                 + Number(win.place.lon).toFixed(2)
                                 + qsTr(" · elevation ")
                                 + win.elevation(win.place.elevation)
                               : qsTr("Open-Meteo") }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           color: Qt.rgba(1,1,1,0.78); font.family: Theme.font
                           font.pixelSize: Theme.subhead; lineHeight: Theme.lineHeightBody
                           text: qsTr("Derived alerts are labelled; US places also get official NWS alerts. Map © OpenStreetMap contributors. Approximate location, when shown, comes from your internet connection.") } }
                    GlassGroup {
                        anchors.verticalCenter: parent.verticalCenter
                        GlassIconButton { icon: "trash"
                            label: qsTr("Remove place")
                            onClicked: win.requestRemovePlace(
                                           Weather.selectedIndex) } } }
                Item { width: 1; height: 8 } } }
    GlassScrollBar { target: detailFlick; z: 25
                     anchors.right: parent.right
                     anchors.top: parent.top
                     anchors.bottom: parent.bottom }
    GlassScrollBar { target: sideFlick; z: 25
                     visible: win.sidebarOpen && scrollable
                     x: Theme.sidebarWidth - width
                     anchors.top: parent.top
                     anchors.bottom: parent.bottom }
    // ---- Tile detail popover (dark teal glass, video grammar) ----
    // Chart bars are the real 7-day forecast already on the place;
    // moon/sun draw from the same computed values as their tiles.
    Item { anchors.fill: parent; z: 80; visible: win.popKey.length > 0
        onVisibleChanged: if (visible) popClose.forceActiveFocus()
        Rectangle { anchors.fill: parent; color: Qt.rgba(0, 0, 0, 0.28)
            MouseArea { anchors.fill: parent
                        onClicked: win.closeDetail() } }
        Rectangle { id: popCard
            anchors.centerIn: parent
            anchors.horizontalCenterOffset: win.sidebarOpen
                ? Theme.sidebarWidth / 2 : 0
            width: Math.min(430, parent.width
                            - (win.sidebarOpen ? Theme.sidebarWidth + 48 : 48))
            height: Math.min(popCol.implicitHeight + 36, parent.height - 48)
            radius: 18; clip: true
            color: Theme.glassStrong
            border.width: 1; border.color: Theme.hairline
            Accessible.role: Accessible.Dialog
            Accessible.name: win.popTitle + ": " + win.popValue
                + (win.popSub.length > 0 ? ". " + win.popSub : "")
            Flickable { id: popFlick; anchors.fill: parent
                        anchors.margins: 4; clip: true
                        contentWidth: width
                        contentHeight: popCol.implicitHeight + 32
                        boundsBehavior: Flickable.StopAtBounds
            Column { id: popCol; x: 16; y: 14; spacing: 8
                     width: popFlick.width - 32
                Row { width: parent.width
                    Text { text: win.popTitle; color: Theme.muted
                           textFormat: Text.PlainText
                           font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           font.weight: Font.DemiBold
                           width: parent.width - 36; elide: Text.ElideRight
                           anchors.verticalCenter: parent.verticalCenter }
                    Rectangle { id: popClose; width: 28; height: 28; radius: 14
                        Keys.onTabPressed: event => event.accepted = true
                        Keys.onBacktabPressed: event => event.accepted = true
                        color: Qt.rgba(1, 1, 1, 0.16)
                        anchors.verticalCenter: parent.verticalCenter
                        activeFocusOnTab: true
                        Keys.onSpacePressed: win.closeDetail()
                        Keys.onReturnPressed: win.closeDetail()
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Close")
                        Accessible.onPressAction: win.closeDetail()
                        GlassIcon { anchors.centerIn: parent; name: "x"
                                    width: 12; height: 12; color: "white" }
                        MouseArea { anchors.fill: parent
                                    onClicked: win.closeDetail() } } }
                Text { text: win.popValue; color: Theme.text
                       textFormat: Text.PlainText
                       width: parent.width; elide: Text.ElideRight
                       font.family: Theme.font; font.pixelSize: 34
                       font.weight: Font.Light }
                Text { visible: win.popSub.length > 0
                       textFormat: Text.PlainText
                       text: win.popSub; color: Theme.text
                       width: parent.width; wrapMode: Text.Wrap
                       font.family: Theme.font
                       font.pixelSize: Theme.fontSize
                       lineHeight: Theme.lineHeightBody }
                Canvas { id: popChart; width: parent.width; height: 130
                    Accessible.role: Accessible.StaticText
                    Accessible.name: win.popTitle + " " + win.popValue
                        + (win.popSub.length > 0 ? ". " + win.popSub : "")
                    property string key: win.popKey
                    onKeyChanged: requestPaint()
                    onWidthChanged: requestPaint()
                    onPaint: {
                        var ctx = getContext("2d"); ctx.reset()
                        var daily = win.hasData && win.place.daily
                                    ? win.place.daily : []
                        ctx.font = "11px Inter"; ctx.textAlign = "center"
                        if (key === "moon") {
                            var illumPct = win.hasData
                                    && win.place.moonIllum !== undefined
                                ? win.place.moonIllum
                                : win.moonPhase().illum
                            var illum = illumPct / 100
                            // Waxing lights the right limb, waning
                            // the left (age vs half synodic month).
                            var waxing = !win.hasData
                                || win.place.moonAge === undefined
                                || win.place.moonAge < 14.77
                            var cx = width / 2, cy = 56, r = 42
                            ctx.fillStyle = "rgba(255,255,255,0.18)"
                            ctx.beginPath(); ctx.arc(cx, cy, r, 0, Math.PI * 2); ctx.fill()
                            // Lit limb + elliptical terminator (real phase shape)
                            ctx.fillStyle = "#eef1ff"
                            ctx.beginPath()
                            ctx.arc(cx, cy, r, -Math.PI / 2, Math.PI / 2,
                                    !waxing)
                            var tx = r * (1 - 2 * illum)
                            ctx.ellipse(cx, cy, Math.abs(tx), r, 0,
                                        Math.PI / 2, Math.PI * 1.5,
                                        (tx > 0) === waxing)
                            ctx.closePath(); ctx.fill()
                            ctx.fillStyle = "rgba(255,255,255,0.8)"
                            ctx.fillText(Math.round(illumPct) + "%", cx, cy + r + 20)
                            return }
                        if (key === "sun" && win.hasData) {
                            ctx.strokeStyle = "rgba(255,255,255,0.35)"
                            ctx.lineWidth = 2
                            ctx.beginPath()
                            ctx.arc(width / 2, 108, Math.min(150, width / 2 - 16),
                                    Math.PI, 2 * Math.PI); ctx.stroke()
                            ctx.fillStyle = "#f7c65c"
                            ctx.beginPath()
                            ctx.arc(width / 2, 108 - Math.min(150, width / 2 - 16),
                                    10, 0, Math.PI * 2); ctx.fill()
                            ctx.fillStyle = "rgba(255,255,255,0.85)"
                            ctx.fillText(win.place.sunrise, 44, 126)
                            ctx.fillText(win.place.sunset, width - 44, 126)
                            return }
                        if (daily.length === 0) return
                        var vals = [], max = 0.0001
                        for (var i = 0; i < daily.length; i++) {
                            var v = key === "precip" ? daily[i].precipSum
                                  : key === "uv" ? daily[i].uvMax
                                  : key === "wind" || key === "gusts"
                                    ? daily[i].windMax
                                  : daily[i].hi
                            vals.push(v); max = Math.max(max, Math.abs(v)) }
                        var bw = width / daily.length
                        for (var j = 0; j < daily.length; j++) {
                            var h = Math.max(3, Math.abs(vals[j]) / max * 88)
                            ctx.fillStyle = j === 0 ? "#ffffff"
                                                    : "rgba(255,255,255,0.55)"
                            ctx.fillRect(j * bw + bw * 0.22, 104 - h,
                                         bw * 0.56, h)
                            ctx.fillStyle = "rgba(255,255,255,0.85)"
                            ctx.fillText(daily[j].day, j * bw + bw / 2, 122) }
                    } }
                Text { width: parent.width; wrapMode: Text.Wrap
                       textFormat: Text.PlainText
                       color: Qt.rgba(1,1,1,0.65); font.family: Theme.font
                       font.pixelSize: Theme.subhead
                       text: win.popKey === "moon"
                           ? qsTr("Phase computed for this place, approx.")
                           : win.popKey === "sun"
                           ? qsTr("Sunrise and sunset in place local time.")
                           : qsTr("Bars: the next %1 days from the same forecast.").arg(win.hasData && win.place.daily ? win.place.daily.length : 0) } } }
            }
        Shortcut { sequence: "Escape"; enabled: win.popKey.length > 0
                   onActivated: win.closeDetail() } }
}
}
