pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassScreenshot
// Screenshot — full screen, window or region capture with an optional
// delay, markup (pen, highlight, rectangle, ellipse, arrow) saved as a
// separate annotated copy, and recent captures from Pictures. The
// original capture is never modified.
GlassWindow {
    id: win
    width: 1080; height: 740; visible: true; title: qsTr("Screenshot")
    minimumWidth: 1020; minimumHeight: 600
    color: "transparent"
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
        var args = Qt.application.arguments
        if (args.length > 1) Shot.openExisting(args[1])
    }
    property string mode: "full" // full | window | region
    property int delay: 0
    property int countdown: 0
    property string tool: "pen" // pen | highlight | rect | ellipse | arrow | text
    property bool copyAfter: false
    property var textDraft: null   // {x, y} while typing a label
    property string ink: "#e5484d"
    property int strokeWidth: 4
    property var strokes: []
    property var redoStack: []
    property var currentStroke: null
    function redraw() { canvas.requestPaint() }
    function startCapture() {
        win.countdown = win.delay
        Shot.capture(win.mode, win.delay, win.copyAfter)
    }
    function saveAnnotated(thenCopy) {
        var dest = Shot.annotatedPath()
        if (!dest) return
        // The grab is of the whole stage: keep the floating markup
        // capsule and any open label field out of the saved copy.
        markupCapsule.visible = false
        textField.visible = false
        stage.grabToImage(function(result) {
            markupCapsule.visible = Qt.binding(
                function() { return markupCapsule.opacity > 0.01 })
            textField.visible = Qt.binding(
                function() { return win.textDraft !== null })
            var ok = result.saveToFile(dest)
            Shot.noteSaved(dest, ok)
            if (ok && thenCopy) Shot.copyToClipboard(dest)
        })
    }
    function copyCurrent() {
        if (!Shot.lastFile) return
        if (win.strokes.length > 0) win.saveAnnotated(true)
        else Shot.copyToClipboard(Shot.lastFile)
    }
    function undoMark() {
        if (win.strokes.length === 0) return
        var s = win.strokes.slice(); var last = s.pop()
        win.strokes = s; win.redoStack = win.redoStack.concat([last])
        win.redraw()
    }
    function redoMark() {
        if (win.redoStack.length === 0) return
        var r = win.redoStack.slice(); var next = r.pop()
        win.redoStack = r; win.strokes = win.strokes.concat([next])
        win.redraw()
    }
    Timer { interval: 1000; repeat: true
            running: Shot.busy && win.countdown > 0
            onTriggered: win.countdown = Math.max(0, win.countdown - 1) }

    GlassToolbar {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; z: 2
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 20
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        GlassGroup { anchors.right: parent.right; anchors.rightMargin: 20
                     anchors.verticalCenter: parent.verticalCenter
            GlassIconButton { icon: "folder"; label: qsTr("Show Pictures")
                              onClicked: Shot.openPictures() }
            GlassIconButton { icon: "copy"; label: qsTr("Copy to Clipboard")
                              enabled: Shot.lastFile.length > 0
                              onClicked: win.copyCurrent() }
            GlassIconButton { icon: "download"; label: qsTr("Save Annotated Copy")
                              enabled: Shot.lastFile.length > 0
                                       && win.strokes.length > 0
                              onClicked: win.saveAnnotated(false) } }
    }

    Column { anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
             anchors.leftMargin: 20; anchors.rightMargin: 20
             anchors.bottomMargin: 44; spacing: 12
        Item { width: 1; height: 2 }
        GlassTitle { width: parent.width; size: Theme.largeTitle
                     title: qsTr("Screenshot")
                     subtitle: Shot.lastFile.length > 0
                               ? Shot.lastName + " · " + Shot.lastInfo
                               : qsTr("Capture, mark up, keep the original untouched") }
        Item { width: parent.width; height: 40
          Row { anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter; spacing: 10
            GlassSegmented { anchors.verticalCenter: parent.verticalCenter
                value: win.mode
                options: [ { label: qsTr("Full Screen"), value: "full" },
                           { label: qsTr("Window"), value: "window" },
                           { label: qsTr("Region"), value: "region" } ]
                onChanged: function(v) { win.mode = v } }
            GlassSegmented { anchors.verticalCenter: parent.verticalCenter
                value: String(win.delay)
                options: [ { label: qsTr("No delay"), value: "0" },
                           { label: qsTr("5 s"), value: "5" },
                           { label: qsTr("10 s"), value: "10" } ]
                onChanged: function(v) { win.delay = parseInt(v) } }
            GlassButton { anchors.verticalCenter: parent.verticalCenter
                          label: Shot.busy
                                 ? (win.countdown > 0
                                    ? qsTr("Capturing in %1…").arg(win.countdown)
                                    : qsTr("Capturing…"))
                                 : qsTr("Capture")
                          primary: true
                          enabled: !Shot.busy && Shot.available
                          opacity: enabled ? 1 : 0.45
                          onClicked: win.startCapture() }
            GlassButton { anchors.verticalCenter: parent.verticalCenter
                          label: qsTr("Cancel"); visible: Shot.busy
                          onClicked: Shot.cancelCapture() }
            Row { anchors.verticalCenter: parent.verticalCenter; spacing: 7
                GlassToggle { on: win.copyAfter
                              anchors.verticalCenter: parent.verticalCenter
                              onToggled: v => win.copyAfter = v }
                Text { text: qsTr("Copy after capture"); color: Theme.text
                       font.family: Theme.font; font.pixelSize: Theme.callout
                       anchors.verticalCenter: parent.verticalCenter } }
          }
          Row { anchors.right: parent.right
                anchors.verticalCenter: parent.verticalCenter; spacing: 8
            GlassTextField { id: openField; width: 196; height: 36
                             placeholder: qsTr("Open an image…")
                             anchors.verticalCenter: parent.verticalCenter
                             onAccepted: Shot.openExisting(openField.text) }
