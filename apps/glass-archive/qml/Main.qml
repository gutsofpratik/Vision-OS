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
                    anchors.centerIn: parent
                    width: Math.min(640, parent.width)
                    height: Math.min(300, parent.height)
                    radius: 18
                    color: Theme.dark ? Theme.grouped
                                      : Qt.rgba(0, 0, 0, 0.035)
                    border.width: 1; border.color: Theme.hairline }
        Column { id: dropCol; visible: Arc.rows.length === 0
                 anchors.centerIn: parent
                 width: Math.min(560, parent.width - 40); spacing: 18
            EmptyState { anchors.horizontalCenter: parent.horizontalCenter
                         icon: "archive"; title: qsTr("Drop an archive")
                         detail: qsTr("Zip, tar, tar.gz, tar.xz, tar.bz2 and 7z. Contents are listed before anything is extracted, and unsafe paths are refused.") }
            Row { anchors.horizontalCenter: parent.horizontalCenter; spacing: 8
                GlassTextField { id: path
                                 width: Math.max(180, dropCol.width - 110)
                                 height: 36
                                 placeholder: qsTr("~/Downloads/example.zip")
                                 anchors.verticalCenter: parent.verticalCenter
                                 onAccepted: Arc.list(path.text) }
                GlassButton { label: qsTr("Open"); primary: true
                              enabled: !Arc.busy && path.text.length > 0
                              anchors.verticalCenter: parent.verticalCenter
                              onClicked: Arc.list(path.text) } }
        }
        Column { visible: Arc.rows.length > 0
                 anchors.fill: parent; spacing: 12
            Item { width: 1; height: 2 }
            GlassTitle { width: parent.width; clip: true; size: Theme.title1
                         title: Arc.archiveName
                         subtitle: Arc.archiveInfo }
            Row { id: extractRow; width: parent.width; spacing: 10
                GlassSegmented { id: destSeg; equalWidths: false
                                 anchors.verticalCenter: parent.verticalCenter
                    value: win.extractNewFolder ? "new" : "beside"
                    options: [ { label: qsTr("New folder"), value: "new" },
                               { label: qsTr("Beside archive"), value: "beside" } ]
                    onChanged: function(v) { win.extractNewFolder = v === "new" } }
                Text { id: filterCount; visible: win.filter.length > 0
                       anchors.verticalCenter: parent.verticalCenter
                       text: qsTr("%1 of %2").arg(win.visibleRows().length)
                             .arg(Arc.rows.length)
                       color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.callout }
                Item { height: 1
                       width: Math.max(0, extractRow.width - destSeg.width
                           - filterField.width - extractBtn.width
                           - verifyBtn.width - 10
                           - (filterCount.visible ? filterCount.width + 10 : 0)
                           - 30) }
                GlassTextField { id: filterField; width: 210; height: 36
                                 placeholder: qsTr("Filter")
                                 anchors.verticalCenter: parent.verticalCenter
                                 onTextChanged: win.filter = text }
                GlassButton { id: verifyBtn
                              label: qsTr("Verify")
                              enabled: !Arc.busy && Arc.rows.length > 0
                              anchors.verticalCenter: parent.verticalCenter
                              onClicked: Arc.verify(path.text) }
                GlassButton { id: extractBtn
                              label: qsTr("Extract"); primary: true
                              enabled: !Arc.busy && Arc.rows.length > 0
                                       && Arc.unsafeCount === 0
                              anchors.verticalCenter: parent.verticalCenter
                              onClicked: win.requestExtract() } }
            Text { width: parent.width; elide: Text.ElideMiddle
                   color: Theme.muted; font.family: Theme.monoFont
                   font.pixelSize: Theme.subhead
                   text: qsTr("Extracts into  %1")
                         .arg(Arc.extractDestination(path.text,
                                                     win.extractNewFolder)) }
            Text { visible: Arc.unsafeCount > 0
                   width: parent.width; wrapMode: Text.Wrap
                   color: Theme.danger; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   text: qsTr("%1 entr(ies) point outside the destination and block extraction.")
                         .arg(Arc.unsafeCount) }
            Rectangle { width: parent.width; radius: 14
                        color: Theme.dark ? Theme.grouped
                                          : Qt.rgba(0, 0, 0, 0.03)
                        border.width: 1; border.color: Theme.hairline
                        clip: true
                        height: parent.height - (Arc.unsafeCount > 0 ? 198 : 168)
                Column { anchors.fill: parent; spacing: 0
                    Row { width: parent.width; height: 32; spacing: 0
                        Text { width: parent.width - 292; height: 32
                               leftPadding: 42
                               verticalAlignment: Text.AlignVCenter
                               text: qsTr("Name"); color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               font.weight: Font.DemiBold }
                        Text { width: 130; height: 32
                               verticalAlignment: Text.AlignVCenter
                               text: qsTr("Kind"); color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               font.weight: Font.DemiBold }
                        Text { width: 110; height: 32; rightPadding: 14
                               verticalAlignment: Text.AlignVCenter
                               horizontalAlignment: Text.AlignRight
                               text: qsTr("Size"); color: Theme.muted
                               font.family: Theme.font
                               font.pixelSize: Theme.subhead
                               font.weight: Font.DemiBold }
                        Item { width: 52; height: 1 } }
                    Rectangle { width: parent.width; height: 1
                                color: Theme.separator }
                    ListView { id: contents; width: parent.width
                               height: parent.height - 33; clip: true
                               boundsBehavior: Flickable.StopAtBounds
                               model: win.visibleRows()
                               add: Transition { NumberAnimation {
                                   property: "opacity"; from: 0; to: 1
                                   duration: Theme.fadeMs } }
                               displaced: Transition { NumberAnimation {
                                   property: "y"; duration: Theme.springMs
                                   easing.type: Easing.OutCubic } }
                        delegate: Item { id: row; required property var modelData
                            width: contents.width; height: 30
                            Rectangle { anchors.fill: parent
                                color: row.modelData.unsafe
                                       ? Qt.rgba(Theme.danger.r, Theme.danger.g,
                                                 Theme.danger.b, 0.12)
                                       : (rowHover.containsMouse
                                          ? Theme.hover : "transparent")
                                Behavior on color { ColorAnimation {
                                    duration: Theme.fadeMs } } }
                            MouseArea { id: rowHover; anchors.fill: parent
                                        hoverEnabled: true; z: -1 }
                            Row { anchors.fill: parent; spacing: 0
                                Item { width: 42; height: 30
                                    GlassIcon { anchors.centerIn: parent
                                        name: row.modelData.folder
                                              ? "folder" : "file"
                                        width: 16; height: 16
                                        color: row.modelData.unsafe
                                               ? Theme.danger : Theme.muted } }
                                Text { width: row.width - 334; height: 30
                                       verticalAlignment: Text.AlignVCenter
                                       elide: Text.ElideMiddle
                                       text: row.modelData.name
                                       color: row.modelData.unsafe
                                              ? Theme.danger : Theme.text
                                       font.family: Theme.font
                                       font.pixelSize: Theme.fontSize }
                                Text { width: 130; height: 30
                                       verticalAlignment: Text.AlignVCenter
                                       text: row.modelData.kind
                                       color: Theme.muted
                                       font.family: Theme.font
                                       font.pixelSize: Theme.callout }
                                Text { width: 110; height: 30; rightPadding: 14
                                       verticalAlignment: Text.AlignVCenter
                                       horizontalAlignment: Text.AlignRight
                                       text: row.modelData.sizeText
                                       color: Theme.muted
                                       font.family: Theme.monoFont
                                       font.pixelSize: Theme.callout }
                                Item { width: 52; height: 30
                                    GlassIcon { anchors.centerIn: parent
                                        visible: row.modelData.unsafe
                                        name: "warning"; width: 15; height: 15
                                        color: Theme.danger } } }
                            Rectangle { anchors.bottom: parent.bottom
                                        anchors.left: parent.left
                                        anchors.leftMargin: 42
                                        anchors.right: parent.right; height: 1
                                        color: Theme.separator; opacity: 0.55 } } } } }
        }
    }

    Text { anchors.centerIn: parent
           width: Math.min(560, parent.width - 80)
           horizontalAlignment: Text.AlignHCenter; elide: Text.ElideRight
           visible: win.mode === "open" && Arc.rows.length > 0
                    && win.visibleRows().length === 0
           text: qsTr("No entries match “%1”").arg(win.filter)
           color: Theme.muted; font.family: Theme.font
           font.pixelSize: Theme.fontSize }

    // ---- Create ----
    Column { visible: opacity > 0.01; enabled: win.mode === "create"
             opacity: win.mode === "create" ? 1 : 0
             scale: win.mode === "create" ? 1 : 0.995
             Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
             Behavior on scale { NumberAnimation { duration: Theme.springMs
                                                  easing.type: Easing.OutCubic } }
             anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
             anchors.leftMargin: 20; anchors.rightMargin: 20
             anchors.bottomMargin: win.statusH; spacing: 12
        Item { width: 1; height: 2 }
        GlassTitle { id: createTitle; width: parent.width; clip: true
                     size: Theme.largeTitle
                     title: qsTr("New Archive")
                     subtitle: Arc.sources.length > 0
                               ? qsTr("%1 item(s) · %2").arg(Arc.sources.length)
                                     .arg(Arc.sourcesTotalText)
                               : qsTr("Drop files or folders anywhere in this window") }
        Row { id: addRow; width: parent.width; spacing: 8
            GlassTextField { id: addPath; width: parent.width - 220; height: 36
                             placeholder: qsTr("Path to a file or folder")
                             anchors.verticalCenter: parent.verticalCenter
                             onAccepted: { Arc.addSources([addPath.text])
                                           addPath.text = "" } }
            GlassGroup { anchors.verticalCenter: parent.verticalCenter
                GlassIconButton { icon: "plus"; label: qsTr("Add")
                                  onClicked: { Arc.addSources([addPath.text])
                                               addPath.text = "" } } }
            GlassButton { label: qsTr("Clear")
                          enabled: Arc.sources.length > 0
                          anchors.verticalCenter: parent.verticalCenter
                          onClicked: Arc.clearSources() } }
        Rectangle { width: parent.width; radius: 14
                    color: Theme.dark ? Theme.grouped
                                      : Qt.rgba(0, 0, 0, 0.03)
                    border.width: 1; border.color: Theme.hairline
                    clip: true
                    height: Math.max(90, parent.height - createTitle.height
                        - addRow.height - formatRow.height - destRow.height
                        - createNote.height - 74)
            ListView { id: sourceList; anchors.fill: parent; clip: true
                       boundsBehavior: Flickable.StopAtBounds
                       model: Arc.sources
                       add: Transition { NumberAnimation {
                           property: "opacity"; from: 0; to: 1
                           duration: Theme.fadeMs }
                           NumberAnimation { property: "y"
                               duration: Theme.springMs
                               easing.type: Easing.OutCubic } }
                       remove: Transition { NumberAnimation {
                           property: "opacity"; to: 0
                           duration: Theme.fadeMs } }
                       displaced: Transition { NumberAnimation {
                           property: "y"; duration: Theme.springMs
                           easing.type: Easing.OutCubic } }
                delegate: Item { id: srow; required property var modelData
                    required property int index
                    width: sourceList.width; height: 48
                    Rectangle { anchors.fill: parent; radius: 10
                                color: srowHover.containsMouse
                                       ? Theme.hover : "transparent"
                                Behavior on color { ColorAnimation {
                                    duration: Theme.fadeMs } } }
                    MouseArea { id: srowHover; anchors.fill: parent
                                hoverEnabled: true; z: -1 }
                    Item { width: 42; height: parent.height
                        GlassIcon { anchors.centerIn: parent; name: "file"
                                    width: 17; height: 17; color: Theme.muted } }
                    Column { anchors.left: parent.left; anchors.leftMargin: 42
                             anchors.right: parent.right
                             anchors.rightMargin: 230
                             anchors.verticalCenter: parent.verticalCenter
                             spacing: 1
                        Text { width: parent.width; elide: Text.ElideRight
                               text: srow.modelData.name; color: Theme.text
                               font.family: Theme.font
                               font.pixelSize: Theme.fontSize }
                        Text { width: parent.width; elide: Text.ElideMiddle
                               text: srow.modelData.path; color: Theme.muted
                               font.family: Theme.monoFont
                               font.pixelSize: Theme.subhead } }
                    Text { anchors.right: parent.right; anchors.rightMargin: 58
                           anchors.verticalCenter: parent.verticalCenter
                           width: 164; elide: Text.ElideRight
                           horizontalAlignment: Text.AlignRight
                           text: srow.modelData.kind + " · "
                                 + srow.modelData.sizeText
                           color: Theme.muted; font.family: Theme.monoFont
                           font.pixelSize: Theme.callout }
                    GlassIconButton { icon: "x"; label: qsTr("Remove")
                                      anchors.right: parent.right
                                      anchors.rightMargin: 10
                                      anchors.verticalCenter: parent.verticalCenter
                                      onClicked: Arc.removeSource(srow.index) }
                    Rectangle { anchors.bottom: parent.bottom
                                anchors.left: parent.left
                                anchors.leftMargin: 42
                                anchors.right: parent.right; height: 1
                                color: Theme.separator; opacity: 0.55 } } }
            EmptyState { anchors.centerIn: parent
                         visible: Arc.sources.length === 0
                         icon: "archive"; title: qsTr("Nothing to archive yet")
                         detail: qsTr("Drop files or folders here. Their total size is shown before you create anything.") } }
        Row { id: formatRow; width: parent.width; spacing: 12
            Text { text: qsTr("Format"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   anchors.verticalCenter: parent.verticalCenter }
            GlassSegmented { anchors.verticalCenter: parent.verticalCenter
                value: win.format
                options: [ { label: "Zip", value: ".zip" },
                           { label: "Tar.gz", value: ".tar.gz" },
                           { label: "Tar.xz", value: ".tar.xz" },
                           { label: "7z", value: ".7z" } ]
                onChanged: function(v) { win.applyFormat(v) } } }
        Row { id: destRow; width: parent.width; spacing: 8
            GlassTextField { id: destPath; width: parent.width - 176; height: 36
                             text: "~/Documents/archive.zip"
                             placeholder: qsTr("~/Documents/archive.zip")
                             anchors.verticalCenter: parent.verticalCenter }
            GlassButton { label: qsTr("Create Archive"); primary: true
                          enabled: !Arc.busy && Arc.sources.length > 0
                                   && !Arc.destinationExists(destPath.text)
                          anchors.verticalCenter: parent.verticalCenter
                          onClicked: Arc.createFromSources(destPath.text) } }
        Text { id: createNote; width: parent.width; wrapMode: Text.Wrap
               color: Arc.destinationExists(destPath.text)
                      ? Theme.danger : Theme.muted
               Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
               font.family: Theme.font; font.pixelSize: Theme.callout
               text: Arc.destinationExists(destPath.text)
                   ? qsTr("That file already exists — pick a new name. Create never overwrites.")
                   : qsTr("An existing file is never overwritten. Password-protected archives are not supported.") } }

    // ---- Status / progress ----
    Item { anchors.left: parent.left; anchors.right: parent.right
           anchors.bottom: parent.bottom; height: win.statusH; clip: true
        Rectangle { anchors.top: parent.top; anchors.left: parent.left
                    anchors.leftMargin: 20; anchors.right: parent.right
                    anchors.rightMargin: 20; height: 1; color: Theme.separator }
        Column { anchors.left: parent.left; anchors.leftMargin: 20
                 anchors.right: parent.right; anchors.rightMargin: 20
                 anchors.verticalCenter: parent.verticalCenter; spacing: 6
            Row { width: parent.width; spacing: 10
                Text { width: parent.width - (Arc.busy ? 110 : 0)
                       elide: Text.ElideRight; text: Arc.status
                       color: Arc.isError ? Theme.danger : Theme.muted
                       font.family: Theme.font; font.pixelSize: Theme.callout
                       anchors.verticalCenter: parent.verticalCenter }
                GlassButton { label: qsTr("Cancel"); visible: Arc.busy
                              anchors.verticalCenter: parent.verticalCenter
                              onClicked: Arc.cancel() } }
            Rectangle { width: parent.width; height: 5; radius: 3
                        visible: Arc.busy; color: Theme.off; clip: true
                Rectangle { id: progressFill; height: parent.height; radius: 3
                            color: Theme.accent
                            width: Arc.progressPercent >= 0
                                   ? parent.width * Arc.progressPercent / 100
                                   : parent.width * 0.28
                            x: Arc.progressPercent >= 0 ? 0 : progressAnim.value
                            Behavior on width { NumberAnimation {
                                duration: Theme.fadeMs } } }
                QtObject { id: progressAnim; property real value: 0 }
                NumberAnimation { target: progressAnim; property: "value"
                                  from: -progressFill.width; to: win.width
                                  duration: Theme.reduceMotion ? 0 : 1300
                                  loops: Animation.Infinite
                                  running: Arc.busy
                                           && Arc.progressPercent < 0
                                           && !Theme.reduceMotion } }
            Text { visible: Arc.busy; color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   text: Arc.progressPercent >= 0
                         ? qsTr("%1% · %2").arg(Arc.progressPercent)
                               .arg(Arc.jobLabel)
                         : qsTr("%1 file(s) processed · %2")
                               .arg(Arc.progressLines).arg(Arc.jobLabel) } } }

    DropArea { anchors.fill: parent; z: 50
        onDropped: function(drop) {
            if (drop.hasUrls) win.handleDrop(drop.urls)
            drop.acceptProposedAction()
        }
        Rectangle { anchors.fill: parent; anchors.margins: 12; radius: 18
                    visible: opacity > 0.01
                    opacity: parent.containsDrag ? 1 : 0
                    scale: parent.containsDrag ? 1 : 0.99
                    Behavior on opacity { NumberAnimation {
                        duration: Theme.fadeMs } }
                    Behavior on scale { NumberAnimation {
                        duration: Theme.springMs
                        easing.type: Easing.OutCubic } }
                    color: Qt.rgba(Theme.accent.r, Theme.accent.g,
                                   Theme.accent.b, 0.12)
                    border.width: 2; border.color: Theme.accent
            Column { anchors.centerIn: parent; spacing: 10
                GlassIcon { anchors.horizontalCenter: parent.horizontalCenter
                            name: "archive"; width: 36; height: 36
                            color: Theme.accent }
                Text { anchors.horizontalCenter: parent.horizontalCenter
                       text: qsTr("Drop to open, or to add to a new archive")
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: Theme.title3
                       font.weight: Font.DemiBold } } } }
}
