import QtQuick
import QtQuick.Window
import GlassUI
import GlassRecorder
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Voice Memos")
    // Material law: content is pure white / pure dark, never the
    // old flat grey (testing584 F5).
    color: "transparent" // rounded GlassSurface paints the body; an opaque window colour squares the corners
    GlassSurface { anchors.fill: parent; z: -1; color: Theme.contentSurface }
    function applyPrefs() {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }
    Component.onCompleted: {
        win.applyPrefs()
        if (Recorder.recordings.length > 0)
            win.selectedPath = Recorder.recordings[0].path
    }
    // Live appearance flip while Voice Memos is open (F6).
    Connections { target: Prefs
        function onDarkChanged() { win.applyPrefs() }
        function onAccentChanged() { win.applyPrefs() }
        function onGlassAlphaChanged() { win.applyPrefs() }
        function onReduceTransparencyChanged() { win.applyPrefs() }
        function onIncreaseContrastChanged() { win.applyPrefs() }
        function onReduceMotionChanged() { win.applyPrefs() } }

    property int seconds: 0
    property string selectedPath: ""
    readonly property var selectedRec: {
        for (var i = 0; i < Recorder.recordings.length; i++)
            if (Recorder.recordings[i].path === win.selectedPath)
                return Recorder.recordings[i]
        return null
    }
    function elapsedText() {
        var h = Math.floor(win.seconds / 3600)
        var m = Math.floor((win.seconds % 3600) / 60)
        var s = win.seconds % 60
        var ss = (s < 10 ? "0" : "") + s
        if (h > 0)
            return h + ":" + (m < 10 ? "0" : "") + m + ":" + ss
        return m + ":" + ss
    }
    function sizeText(rec) {
        var bytes = rec.sizeBytes !== undefined ? rec.sizeBytes
                                                : rec.sizeKb * 1024
        if (bytes < 1024) return bytes + qsTr(" B")
        var units = [qsTr("KB"), qsTr("MB"), qsTr("GB"), qsTr("TB")]
        var v = bytes / 1024, u = 0
        while (v >= 1024 && u < units.length - 1) { v /= 1024; u++ }
        var t = v >= 100 ? Math.round(v).toString()
                         : v.toFixed(1).replace(/\.0$/, "")
        return t + " " + units[u]
    }
    function rowLabel(rec) {
        var label = rec.name + "  ·  " + rec.modified + "  ·  "
                    + win.sizeText(rec)
        // Copied-in duplicates share name+modified+size; the
        // folder-relative path is the only honest disambiguator.
        for (var i = 0; i < Recorder.recordings.length; i++) {
            var o = Recorder.recordings[i]
            if (o.path !== rec.path && o.name === rec.name
                    && o.modified === rec.modified
                    && win.sizeText(o) === win.sizeText(rec)) {
                var rel = rec.path
                if (rel.indexOf(Recorder.folder + "/") === 0)
                    rel = rel.substring(Recorder.folder.length + 1)
                return label + "  ·  " + rel
            }
        }
        return label
    }
    function toggleRecord() {
        if (Recorder.stopping) return
        if (Recorder.recording) Recorder.stopRecording()
        else Recorder.startRecording()
    }
    function requestDelete(rec) {
        if (!rec) return
        win.menuRec = rec
        deleteAlert.open()
    }
    appId: "org.glassos.recorder"; appName: qsTr("Voice Memos")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: Recorder.recording ? qsTr("Stop Recording")
                                         : qsTr("Record"),
              action: "app:record", shortcut: "Ctrl+R",
              enabled: !Recorder.stopping },
            { label: qsTr("Open Recording"), action: "app:open",
              enabled: win.selectedRec !== null },
            { label: qsTr("Reveal in Files"), action: "app:reveal",
              enabled: win.selectedRec !== null },
            { label: qsTr("Copy Path"), action: "app:copy-path",
              enabled: win.selectedRec !== null },
            { label: qsTr("Delete Recording…"), action: "app:delete",
              enabled: win.selectedRec !== null },
            { label: qsTr("Refresh"), action: "app:refresh" },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Voice Memos"), action: "app:about" } ] } ]
    // "about" / "close" are handled by GlassWindow itself before
    // menuAction is emitted; everything else lands here (F12).
    onMenuAction: actionId => {
        if (actionId === "refresh") Recorder.refresh()
        else if (actionId === "record") win.toggleRecord()
        else if (actionId === "open" && win.selectedRec)
            Recorder.openRecording(win.selectedRec.path)
        else if (actionId === "reveal" && win.selectedRec)
            Recorder.revealRecording(win.selectedRec.path)
        else if (actionId === "copy-path" && win.selectedRec)
            Recorder.copyPath(win.selectedRec.path)
        else if (actionId === "delete")
            win.requestDelete(win.selectedRec)
    }
    Shortcut { sequence: "Ctrl+R"
        onActivated: if (!deleteAlert.shown && !recMenu.shown
                           && !closeAlert.shown)
                         win.toggleRecord() }
    // Closing mid-recording must ask, never silently kill the
    // tool and keep a partial WAV (F7). GlassWindow closeGuard
    // vetoes every close path (traffic light, menu, Cmd+W).
    property bool _closeConfirmed: false
    closeGuard: function() {
        if (!Recorder.recording || win._closeConfirmed) return true
        closeAlert.open()
        return false
    }
    GlassAlert { id: closeAlert; destructive: true; z: 100
        title: qsTr("Stop recording and close?")
        message: qsTr("A recording is still in progress. Closing "
                      + "now stops it and keeps the partial memo.")
        confirmLabel: qsTr("Stop and Close")
        onConfirmed: {
            win._closeConfirmed = true
            Recorder.stopRecording()
            win.close()
        } }
    property var menuRec: null
    GlassAlert { id: deleteAlert; destructive: true; z: 100
        title: qsTr("Delete this recording?")
        message: win.menuRec ? win.menuRec.name : ""
        confirmLabel: qsTr("Delete")
        onConfirmed: if (win.menuRec)
                         Recorder.removeRecording(win.menuRec.path) }
    GlassContextMenu { id: recMenu; z: 100
        model: [
            { label: qsTr("Open"), id: "open" },
            { label: qsTr("Reveal in Files"), id: "reveal" },
            { label: qsTr("Copy Path"), id: "copy-path" },
            { separator: true },
            { label: qsTr("Delete…"), id: "delete", danger: true } ]
        onTriggered: (index, id) => {
            if (!win.menuRec) return
            if (id === "open") Recorder.openRecording(win.menuRec.path)
            else if (id === "reveal")
                Recorder.revealRecording(win.menuRec.path)
            else if (id === "copy-path")
                Recorder.copyPath(win.menuRec.path)
            else if (id === "delete") deleteAlert.open() } }
    Connections { target: Recorder
        function onChanged() {
            if (!Recorder.recording) win.seconds = 0
            // Keep selection honest: a vanished memo falls to the
            // first remaining one instead of a ghost (F3).
            if (win.selectedPath.length > 0 && !win.selectedRec)
                win.selectedPath = Recorder.recordings.length > 0
                    ? Recorder.recordings[0].path : ""
        } }

    GlassPanel {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; radius: 0; z: 2
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 14
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.visibility === Window.Maximized
                            ? win.showNormal() : win.showMaximized() }
        Text { anchors.left: parent.left; anchors.leftMargin: 104
                anchors.verticalCenter: parent.verticalCenter
                text: qsTr("Voice Memos"); color: Theme.text
                textFormat: Text.PlainText
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 54
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassButton { label: qsTr("Refresh"); onClicked: Recorder.refresh() } }
    }

    Column { id: topCol
        anchors.top: parent.top; anchors.topMargin: Theme.toolbarHeight + 8
        anchors.left: parent.left; anchors.right: parent.right
        anchors.leftMargin: 20; anchors.rightMargin: 20; spacing: 12
        Row { width: parent.width; spacing: 12
            Rectangle { id: recordCircle; width: 64; height: 64; radius: 32
                        color: Recorder.recording ? Theme.danger : Theme.off
                        border.color: Theme.hairline; border.width: 1
                        opacity: Recorder.stopping ? 0.55 : 1
                // Keyboard/AT reachable (F1): Tab focus, Space/
                // Return/Enter activate, focus ring for keyboard.
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: Recorder.stopping
                    ? qsTr("Stopping recording")
                    : Recorder.recording ? qsTr("Stop recording")
                                         : qsTr("Start recording")
                Accessible.focusable: true
                Accessible.onPressAction: win.toggleRecord()
                onActiveFocusChanged: if (activeFocus)
                                          Theme.noteFocusArrival()
                Keys.onPressed: event => {
                    Theme.noteKeyboard()
                    if (event.key === Qt.Key_Space
                            || event.key === Qt.Key_Return
                            || event.key === Qt.Key_Enter) {
                        if (!event.isAutoRepeat) win.toggleRecord()
                        event.accepted = true
                    }
                }
                Rectangle { anchors.fill: parent; radius: 32
                            visible: recordCircle.activeFocus
                                     && Theme.keyboardNavigation
                            color: "transparent"
                            border.width: 2
                            border.color: Theme.focusRing }
                Rectangle { anchors.centerIn: parent
                            width: Recorder.recording ? 22 : 26
                            height: Recorder.recording ? 22 : 26
                            radius: Recorder.recording ? 5 : 13
                            color: Recorder.recording ? "white" : Theme.danger }
                MouseArea { anchors.fill: parent
                            acceptedButtons: Qt.LeftButton
                            enabled: !Recorder.stopping
                            onClicked: {
                                Theme.noteMouseFocus()
                                recordCircle.forceActiveFocus()
                                win.toggleRecord()
                            } } }
            Column { spacing: 4; anchors.verticalCenter: parent.verticalCenter
                     width: parent.width - 76
                Text { color: Theme.text; font.family: Theme.font
                       font.pixelSize: 15; font.bold: true
                       width: parent.width; elide: Text.ElideRight
                       textFormat: Text.PlainText
                       Accessible.role: Accessible.StaticText
                       Accessible.name: text
                       text: Recorder.stopping
                           ? qsTr("Stopping… ") + win.elapsedText()
                           : Recorder.recording
                           ? qsTr("Recording… ") + win.elapsedText()
                           : qsTr("Tap the circle to record") }
                Text { color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.fontSize; wrapMode: Text.Wrap
                       width: parent.width; textFormat: Text.PlainText
                       text: Recorder.tool.length > 0
                           ? qsTr("Backend: ")
                             + Recorder.tool.split("/").pop()
                             + qsTr(" · saves WAV to ")
                             + Recorder.folder.replace(
                                   /^\/home\/[^\/]+/, "~")
                           : qsTr("No recorder backend found (pw-record / arecord). Recording will report an error, not fake it.") } } }
        Text { visible: Recorder.error.length > 0; width: parent.width
               wrapMode: Text.Wrap; color: Theme.dangerText
               font.family: Theme.font; font.pixelSize: Theme.fontSize
               textFormat: Text.PlainText
               Accessible.role: Accessible.StaticText
               Accessible.name: text
               text: Recorder.error }
        Text { color: Theme.muted; font.family: Theme.font; font.pixelSize: 12
               wrapMode: Text.Wrap; width: parent.width
               textFormat: Text.PlainText
               text: qsTr("Playback is not built yet — memos are real WAV files in your Recordings folder; open them from Files.") }
    }
    Flickable { id: listFlick
        anchors.top: topCol.bottom; anchors.topMargin: 12
        anchors.left: parent.left; anchors.right: parent.right
        anchors.bottom: parent.bottom; anchors.bottomMargin: 16
        anchors.leftMargin: 20; anchors.rightMargin: 20
        clip: true; contentHeight: listCol.height
        boundsBehavior: Flickable.StopAtBounds
        // Delete/Backspace on a focused row (F4). SidebarItem
        // accepts arrows/Space itself; Delete propagates here.
        Keys.onPressed: event => {
            var f = win.activeFocusItem
            if ((event.key === Qt.Key_Delete
                 || event.key === Qt.Key_Backspace)
                    && f && f.isSidebarItem === true && f.modelData) {
                win.requestDelete(f.modelData)
                event.accepted = true
            }
        }
        Column { id: listCol; width: listFlick.width; spacing: 4
            EmptyState { anchors.horizontalCenter: parent.horizontalCenter
                         visible: Recorder.recordings.length === 0
                         icon: "mic"; title: qsTr("No recordings yet")
                         detail: qsTr("Your memos will appear here.") }
            Repeater { model: Recorder.recordings
                // Direct Column children so SidebarItem arrow/Home/
                // End nav finds its siblings (F4); Delete rides
                // inside the row, always within the window (F2).
                SidebarItem { id: recRow; required property var modelData
                    width: listCol.width; labelRightInset: 74
                    label: win.rowLabel(recRow.modelData)
                    selected: win.selectedPath === recRow.modelData.path
                    onClicked: win.selectedPath = recRow.modelData.path
                    onRightClicked: (x, y) => {
                        win.selectedPath = recRow.modelData.path
                        win.menuRec = recRow.modelData
                        recMenu.openAt(x, y) }
                    onDoubleClicked: {
                        win.selectedPath = recRow.modelData.path
                        Recorder.openRecording(recRow.modelData.path)
                    }
                    GlassButton { label: qsTr("Delete"); small: true
                        labelColor: recRow.selected
                                    ? Theme.accentInk : "transparent"
                        anchors.right: parent.right
                        anchors.rightMargin: 6
                        anchors.verticalCenter: parent.verticalCenter
                        Accessible.name: qsTr("Delete ")
                                         + recRow.modelData.name
                        onClicked: win.requestDelete(recRow.modelData) } } } }
    }
    Timer { interval: 1000; repeat: true
            running: Recorder.recording && !Recorder.stopping
            onTriggered: win.seconds += 1 }

}
