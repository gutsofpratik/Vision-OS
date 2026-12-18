pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassWeather

// Weather — macOS-first, premium glass. Real Open-Meteo data only:
// search-as-you-type place picker, current conditions hero, 24-hour
// strip, 7-day range bars, details grid. Offline keeps the last real
// snapshot, clearly marked stale; nothing is ever invented.
GlassWindow {
    id: win
    width: 1080; height: 720; minimumWidth: 860; minimumHeight: 560; visible: true; title: qsTr("Weather")
    appId: "org.glassos.Weather"; appName: qsTr("Weather")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Refresh All"), action: "app:refresh" },
            { label: qsTr("Remove Place…"), action: "app:remove-place" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("View"), items: [
            { label: qsTr("Celsius"), action: "app:celsius" },
            { label: qsTr("Fahrenheit"), action: "app:fahrenheit" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Weather"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "refresh") Weather.refreshAll()
        else if (actionId === "remove-place" && win.place)
            win.requestRemovePlace(Weather.selectedIndex)
        else if (actionId === "celsius") Weather.fahrenheit = false
        else if (actionId === "fahrenheit") Weather.fahrenheit = true
    }
    // Removing a saved place was one hover-click with no undo; the
    // place (and its cached forecast) is gone until re-searched.
    property int pendingRemove: -1
    property string pendingRemoveName: ""
    function requestRemovePlace(index) {
        if (index < 0 || index >= Weather.places.length) return
        win.pendingRemove = index
        win.pendingRemoveName = Weather.places[index].name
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
    color: "transparent" // Liquid Glass body from GlassWindow
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
        // Screenshot QA of the remove-place confirm surface.
        var args = Qt.application.arguments
        for (var i = 1; i < args.length; i++)
            if (args[i] === "--qa-remove-place"
                    && Weather.places.length > 0)
                win.requestRemovePlace(Weather.selectedIndex)
    }

    readonly property var place: Weather.places.length > 0
        && Weather.selectedIndex < Weather.places.length
        ? Weather.places[Weather.selectedIndex] : null
    readonly property bool hasData: win.place !== null && win.place.hasData === true
    property int _lastSel: 0
    property bool searchOpen: false
    property int clockTick: 0 // bumps each minute for place-local times
    Timer { interval: 30000; running: true; repeat: true
            onTriggered: win.clockTick++ }
    function placeTime(p) {
        if (!p || !p.hasData || p.utcOffset === undefined) return ""
        var d = new Date(Date.now() + p.utcOffset * 1000)
        var h = d.getUTCHours(), m = d.getUTCMinutes()
        var ap = h >= 12 ? qsTr("PM") : qsTr("AM")
        h = h % 12; if (h === 0) h = 12
        return h + ":" + (m < 10 ? "0" : "") + m + " " + ap
    }

    function temp(c) {
        if (c === undefined || c === null) return "—"
        return Math.round(Weather.fahrenheit ? c * 9 / 5 + 32 : c) + "°"
    }
    function tempUnit() { return Weather.fahrenheit ? "°F" : "°C" }
    function wind(kmh) {
        if (kmh === undefined || kmh === null) return "—"
        return Weather.fahrenheit ? Math.round(kmh * 0.621371) + " mph"
                                  : Math.round(kmh) + " km/h"
    }
    function uvWord(uv) {
        if (uv === undefined || uv === null) return ""
        return uv < 3 ? qsTr("Low") : uv < 6 ? qsTr("Moderate")
             : uv < 8 ? qsTr("High") : uv < 11 ? qsTr("Very high")
             : qsTr("Extreme")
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
                 illum: illum }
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
        if (!win.hasData) return Theme.dark ? "#2a2f3d" : "#7d8aa5"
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
        if (!win.hasData) return Theme.dark ? "#1b1e28" : "#5d6a84"
        if (!win.place.isDay) return "#11162a"
        switch (win.place.kind) {
