pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassArchive
// Archive — drop an archive to inspect its contents, extract beside it
// or into a fresh folder, or drop files to create one. Create never
// overwrites; extraction refuses unsafe entry paths before writing.
// Jobs show progress and can be cancelled; failures show the real error.
GlassWindow {
    id: win
    width: 1020; height: 720; visible: true; title: qsTr("Archive")
    appId: "org.glassos.Archive"; appName: qsTr("Archive")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Open Archive"), action: "app:mode-open" },
            { label: qsTr("New Archive"), action: "app:mode-create" },
            { label: qsTr("Extract…"), action: "app:extract" },
            { sep: true },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Edit"), items: [
            { label: qsTr("Copy"), action: "app:copy" },
            { label: qsTr("Paste"), action: "app:paste" },
            { label: qsTr("Select All"), action: "app:select-all" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Archive"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "mode-open") win.mode = "open"
        else if (actionId === "mode-create") win.mode = "create"
        else if (actionId === "extract" && Arc.rows.length > 0
                 && !Arc.busy && Arc.unsafeCount === 0)
            win.requestExtract()
    }
    // Extracting into a new folder always lands in a fresh (suffixed)
    // folder, so it needs no confirm. Extracting beside the archive
    // replaces same-named files (unzip -o / tar / 7z -y) -- that is
    // the destructive case macOS grammar confirms.
    function requestExtract() {
        if (win.extractNewFolder) Arc.extract(path.text, true)
        else extractAlert.open()
    }
    GlassAlert { id: extractAlert; destructive: true
        title: qsTr("Extract beside the archive?")
        message: Arc.archiveName.length > 0
            ? qsTr("Files extracted next to %1 will replace any existing files with the same names. Extracting into a new folder never overwrites anything.")
                  .arg(Arc.archiveName)
            : qsTr("Extracted files will replace any existing files with the same names. Extracting into a new folder never overwrites anything.")
        confirmLabel: qsTr("Extract")
        onConfirmed: Arc.extract(path.text, false) }
    minimumWidth: 820; minimumHeight: 560
    color: "transparent"
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
        var args = Qt.application.arguments
        if (args.length > 1 && args[1] === "--create") {
            // Screenshot QA / "compress these" entry: rest are sources.
            win.mode = "create"
            var rest = []
            for (var j = 2; j < args.length; j++) rest[rest.length] = args[j]
            if (rest.length > 0) Arc.addSources(rest)
        } else if (args.length > 1 && args[1] === "--qa-extract-alert") {
            extractAlert.open() // screenshot QA of the confirm surface
        } else if (args.length > 1 && Arc.isArchivePath(args[1])) {
            path.text = args[1]
            Arc.list(args[1])
        }
    }
    property string mode: "open" // open | create
    property bool extractNewFolder: true
    property string filter: ""
    property string format: ".zip"
    // Status bar grows smoothly when a job starts (no layout jump).
    property real statusH: Arc.busy ? 84 : 56
    Behavior on statusH { NumberAnimation { duration: Theme.springMs
                                            easing.type: Easing.OutCubic } }
    function visibleRows() {
        var list = Array.from(Arc.rows)
        if (win.filter) {
            var f = win.filter.toLowerCase()
            list = list.filter(function(r) {
                return String(r.name).toLowerCase().indexOf(f) >= 0 })
        }
        return list
    }
    function applyFormat(ext) {
        win.format = ext
        var t = destPath.text
        var known = [".tar.gz", ".tar.xz", ".tar.bz2", ".tgz", ".tar", ".zip", ".7z"]
        for (var i = 0; i < known.length; i++) {
            if (t.toLowerCase().endsWith(known[i])) {
                destPath.text = t.slice(0, t.length - known[i].length) + ext
                return
            }
        }
        destPath.text = (t.length > 0 ? t : "~/Documents/archive") + ext
    }
    function handleDrop(urls) {
        var paths = []
        for (var i = 0; i < urls.length; i++) paths.push(String(urls[i]))
        if (paths.length === 1 && Arc.isArchivePath(paths[0])) {
            win.mode = "open"
            path.text = paths[0]
            Arc.list(paths[0])
        } else {
            win.mode = "create"
            Arc.addSources(paths)
        }
    }

    GlassToolbar {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; z: 2
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 20
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        GlassSegmented { anchors.horizontalCenter: parent.horizontalCenter
                         anchors.verticalCenter: parent.verticalCenter
                         value: win.mode
                         options: [ { label: qsTr("Open"), value: "open" },
                                    { label: qsTr("Create"), value: "create" } ]
                         onChanged: function(v) { win.mode = v } }
    }

    // ---- Open / inspect ----
    Item { visible: opacity > 0.01; enabled: win.mode === "open"
           opacity: win.mode === "open" ? 1 : 0
           scale: win.mode === "open" ? 1 : 0.995
           Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
           Behavior on scale { NumberAnimation { duration: Theme.springMs
                                                easing.type: Easing.OutCubic } }
           anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
           anchors.leftMargin: 20; anchors.rightMargin: 20
           anchors.bottomMargin: win.statusH
        GlassTitle { visible: Arc.rows.length === 0
                     anchors.top: parent.top; anchors.topMargin: 8
                     anchors.left: parent.left; size: Theme.largeTitle
                     title: qsTr("Archive")
                     subtitle: qsTr("Inspect before you extract") }
        // Quiet centred drop zone until an archive is open
        Rectangle { visible: Arc.rows.length === 0
                    anchors.centerIn: parent; width: 640; height: 300
                    radius: 18; color: Theme.grouped
                    border.width: 1; border.color: Theme.separator }
        Column { visible: Arc.rows.length === 0
