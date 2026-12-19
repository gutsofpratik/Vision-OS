pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassRecorder
GlassWindow {
    id: win
    width: 960; height: 640; visible: true; title: qsTr("Voice Memos")
    color: Theme.dark ? "#17171c" : "#ececf0"
    Rectangle { anchors.fill: parent; z: -1; color: Theme.dark ? "#17171c" : "#ececf0" }
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }

    property int seconds: 0
    function elapsedText() {
        var m = Math.floor(win.seconds / 60), s = win.seconds % 60
        return m + ":" + (s < 10 ? "0" : "") + s
    }
    appId: "org.glassos.recorder"; appName: qsTr("Voice Memos")
    appMenus: [
        { title: qsTr("File"), items: [
            { label: qsTr("Refresh"), action: "app:refresh" },
            { label: qsTr("Close Window"), action: "app:close" } ] },
        { title: qsTr("Window"), items: [
            { label: qsTr("Minimise"), action: "app:minimise" },
            { label: qsTr("Zoom"), action: "app:zoom" },
            { label: qsTr("Full Screen"), action: "app:fullscreen" } ] },
        { title: qsTr("Help"), items: [
            { label: qsTr("About Voice Memos"), action: "app:about" } ] } ]
    onMenuAction: actionId => {
        if (actionId === "refresh") Recorder.refresh() }
    property var menuRec: null
    GlassAlert { id: deleteAlert; destructive: true
        title: qsTr("Delete this recording?")
        message: win.menuRec ? win.menuRec.name : ""
        confirmLabel: qsTr("Delete")
        onConfirmed: if (win.menuRec)
                         Recorder.removeRecording(win.menuRec.path) }
    GlassContextMenu { id: recMenu
        model: [{ label: qsTr("Delete…"), id: "delete", danger: true }]
        onTriggered: (index, id) => {
            if (id === "delete") deleteAlert.open() } }
    Connections { target: Recorder
        function onChanged() { if (!Recorder.recording) win.seconds = 0 } }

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
                font.family: Theme.font; font.pixelSize: 15; font.bold: true }
        Row { anchors.right: parent.right; anchors.rightMargin: 14
              anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassButton { label: qsTr("Refresh"); onClicked: Recorder.refresh() } }
    }

    Column { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
             anchors.leftMargin: 20; anchors.rightMargin: 20; spacing: 12
        Item { width: 1; height: 8 }
        Row { spacing: 12
            Rectangle { width: 64; height: 64; radius: 32
                        color: Recorder.recording ? Theme.danger : Theme.off
                        border.color: Theme.hairline; border.width: 1
                Rectangle { anchors.centerIn: parent
                            width: Recorder.recording ? 22 : 26
                            height: Recorder.recording ? 22 : 26
                            radius: Recorder.recording ? 5 : 13
                            color: Recorder.recording ? "white" : Theme.danger }
                MouseArea { anchors.fill: parent
                            onClicked: Recorder.recording ? Recorder.stopRecording()
                                                           : Recorder.startRecording() } }
            Column { spacing: 4; anchors.verticalCenter: parent.verticalCenter
                Text { color: Theme.text; font.family: Theme.font
                       font.pixelSize: 15; font.bold: true
                       text: Recorder.recording
                           ? qsTr("Recording… ") + win.elapsedText()
                           : qsTr("Tap the circle to record") }
                Text { color: Theme.muted; font.family: Theme.font
                       font.pixelSize: Theme.fontSize; wrapMode: Text.Wrap
                       width: 640
                       text: Recorder.tool.length > 0
                           ? qsTr("Backend: ") + Recorder.tool + qsTr(" · saves WAV to ") + Recorder.folder
                           : qsTr("No recorder backend found (pw-record / arecord). Recording will report an error, not fake it.") } } }
        Text { visible: Recorder.error.length > 0; width: parent.width
               wrapMode: Text.Wrap; color: Theme.danger
               font.family: Theme.font; font.pixelSize: Theme.fontSize
               text: Recorder.error }
        Text { color: Theme.muted; font.family: Theme.font; font.pixelSize: 12
               wrapMode: Text.Wrap; width: parent.width
               text: qsTr("Playback is not built yet — memos are real WAV files in your Recordings folder; open them from Files.") }
        Flickable { width: parent.width; height: parent.height - 230; clip: true
                    contentHeight: listCol.height
            Column { id: listCol; width: parent.width; spacing: 4
                EmptyState { anchors.horizontalCenter: parent.horizontalCenter
                             visible: Recorder.recordings.length === 0
                             glyph: "●"; title: qsTr("No recordings yet")
                             detail: qsTr("Your memos will appear here.") }
                Repeater { model: Recorder.recordings
                    Row { id: recRow; required property var modelData; spacing: 8
                        SidebarItem { width: 620; label: recRow.modelData.name + "  ·  "
                                          + recRow.modelData.modified + "  ·  "
                                          + recRow.modelData.sizeKb + " KB"
                                      selected: false
                                      onRightClicked: (x, y) => {
                                          win.menuRec = recRow.modelData
                                          recMenu.openAt(x, y) } }
                        GlassButton { label: qsTr("Delete")
                            onClicked: { win.menuRec = recRow.modelData
                                         deleteAlert.open() } } } } } } }
    Timer { interval: 1000; repeat: true; running: Recorder.recording
            onTriggered: win.seconds += 1 }

}
