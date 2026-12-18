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
        }
        Text { width: parent.width; elide: Text.ElideRight
               color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.callout
               text: !Shot.available
                     ? qsTr("Marking up existing images still works — open one or pick a recent capture.")
                     : win.strokes.length > 0
                       ? qsTr("%1 mark(s) — saved as a separate annotated copy; the capture is never modified.")
                             .arg(win.strokes.length)
                       : qsTr("Captures save to Pictures, timestamped, never overwriting.") }

        // ---- Stage with floating markup capsule ----
        Item { id: stage; width: parent.width
               height: parent.height - (Shot.recents.length > 0 ? 352 : 234)
               Behavior on height { NumberAnimation { duration: Theme.springMs
                                                      easing.type: Easing.OutCubic } }
            Rectangle { anchors.fill: parent; radius: 14; color: Theme.grouped
                        border.width: 1; border.color: Theme.separator }
            Image { id: shotImg; anchors.fill: parent; anchors.margins: 1
                    fillMode: Image.PreserveAspectFit; asynchronous: true
                    source: Shot.lastFile ? "file://" + Shot.lastFile : ""
                    onSourceChanged: { win.strokes = []; win.redoStack = []
                                       win.textDraft = null
                                       win.redraw(); shotFade.restart() }
                    NumberAnimation { id: shotFade; target: shotImg
                        property: "opacity"; from: 0.35; to: 1
                        duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
            EmptyState { anchors.centerIn: parent; visible: !Shot.lastFile
                         icon: "expand"; title: qsTr("Nothing captured yet")
                         detail: qsTr("Choose a mode and Capture, open an existing image, or pick a recent capture below.") }
            Rectangle { anchors.centerIn: parent; width: 92; height: 92
                        radius: 46; visible: Shot.busy && win.countdown > 0
                        color: Theme.glassStrong
                        border.width: 1; border.color: Theme.hairline
                Text { id: countdownNum
                       anchors.centerIn: parent; text: win.countdown
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: 40; font.weight: Font.DemiBold
                       onTextChanged: countdownPulse.restart() }
                SequentialAnimation { id: countdownPulse
                    NumberAnimation { target: countdownNum; property: "scale"
                        from: Theme.reduceMotion ? 1 : 1.22; to: 1
                        duration: Theme.reduceMotion ? 0 : 320
                        easing.type: Easing.OutCubic } } }
            Canvas { id: canvas; anchors.fill: parent
                onWidthChanged: requestPaint()
                onHeightChanged: requestPaint()
                onPaint: {
                    var ctx = getContext("2d")
                    ctx.clearRect(0, 0, width, height)
                    ctx.lineCap = "round"; ctx.lineJoin = "round"
                    var all = win.currentStroke
                              ? win.strokes.concat([win.currentStroke])
                              : win.strokes
                    for (var i = 0; i < all.length; i++) {
                        var s = all[i]
                        if (s.points.length === 0) continue
                        // Points are normalised to the stage.
                        var pts = []
                        for (var k = 0; k < s.points.length; k++)
                            pts.push({ x: s.points[k].x * width,
                                       y: s.points[k].y * height })
                        if (s.tool === "text") {
                            ctx.globalAlpha = 1
                            ctx.fillStyle = s.color
                            ctx.font = "600 " + (15 + s.width * 3)
                                       + "px sans-serif"
                            ctx.fillText(s.text, pts[0].x, pts[0].y)
                            continue
                        }
                        ctx.globalAlpha = s.tool === "highlight" ? 0.35 : 1
                        ctx.strokeStyle = s.color
                        ctx.lineWidth = s.tool === "highlight"
                                        ? s.width * 3 : s.width
                        ctx.beginPath()
                        var a = pts[0]
                        var b = pts[pts.length - 1]
                        if (s.tool === "rect" && pts.length > 1) {
                            ctx.rect(Math.min(a.x, b.x), Math.min(a.y, b.y),
                                     Math.abs(b.x - a.x), Math.abs(b.y - a.y))
                        } else if (s.tool === "ellipse" && pts.length > 1) {
                            var cx = (a.x + b.x) / 2, cy = (a.y + b.y) / 2
                            var rx = Math.abs(b.x - a.x) / 2
                            var ry = Math.abs(b.y - a.y) / 2
                            for (var t = 0; t <= 40; t++) {
                                var ang = t / 40 * Math.PI * 2
                                var px = cx + rx * Math.cos(ang)
                                var py = cy + ry * Math.sin(ang)
                                if (t === 0) ctx.moveTo(px, py)
                                else ctx.lineTo(px, py)
                            }
                        } else {
                            ctx.moveTo(a.x, a.y)
                            for (var j = 1; j < pts.length; j++)
                                ctx.lineTo(pts[j].x, pts[j].y)
                            if (s.tool === "arrow" && pts.length > 1) {
                                var ang2 = Math.atan2(b.y - a.y, b.x - a.x)
                                var head = 14 + s.width * 2
                                ctx.moveTo(b.x, b.y)
                                ctx.lineTo(b.x - head * Math.cos(ang2 - 0.45),
                                           b.y - head * Math.sin(ang2 - 0.45))
                                ctx.moveTo(b.x, b.y)
                                ctx.lineTo(b.x - head * Math.cos(ang2 + 0.45),
                                           b.y - head * Math.sin(ang2 + 0.45))
                            }
                        }
                        ctx.stroke()
                    }
                    ctx.globalAlpha = 1
                }
                MouseArea { anchors.fill: parent
                            enabled: Shot.lastFile.length > 0
                    onPressed: function(mouse) {
                        if (win.tool === "text") {
                            win.textDraft = { x: mouse.x, y: mouse.y }
                            textField.text = ""
                            // GlassTextField wraps its TextInput;
                            // focus the inner input so typing lands.
                            if (textField.children.length > 0)
                                textField.children[0].forceActiveFocus()
                            return
                        }
                        win.currentStroke = { tool: win.tool, color: win.ink,
                                              width: win.strokeWidth,
                                              points: [{ x: mouse.x / canvas.width,
                                                         y: mouse.y / canvas.height }] }
                        win.redraw()
                    }
                    onPositionChanged: function(mouse) {
                        if (!win.currentStroke) return
                        var s = win.currentStroke
                        s.points = s.points.concat(
                            [{ x: mouse.x / canvas.width,
                               y: mouse.y / canvas.height }])
                        win.currentStroke = s; win.redraw()
                    }
                    onReleased: {
                        if (!win.currentStroke) return
                        win.strokes = win.strokes.concat([win.currentStroke])
                        win.redoStack = []
                        win.currentStroke = null; win.redraw()
                    } } }
            GlassTextField {
                id: textField
                visible: win.textDraft !== null
                x: win.textDraft ? Math.min(win.textDraft.x,
                                            stage.width - width - 8) : 0
                y: win.textDraft ? Math.max(8, win.textDraft.y - 40) : 0
                width: 220; height: 36; z: 20
                placeholder: qsTr("Label, then Return")
                onAccepted: {
                    if (textField.text.trim().length > 0 && win.textDraft) {
                        win.strokes = win.strokes.concat([{
                            tool: "text", color: win.ink,
                            width: win.strokeWidth,
                            text: textField.text.trim(),
                            points: [{ x: win.textDraft.x / stage.width,
                                       y: win.textDraft.y / stage.height }] }])
                        win.redoStack = []
                        win.redraw()
                    }
                    win.textDraft = null
                }
                Keys.onEscapePressed: win.textDraft = null
            }
            DropArea {
                anchors.fill: parent; z: 15
                onDropped: drop => {
                    if (drop.urls.length > 0)
                        Shot.openExisting(String(drop.urls[0]))
                    drop.accept()
                }
                Rectangle {
                    anchors.fill: parent; radius: 14
                    visible: parent.containsDrag
                    color: Qt.rgba(Theme.accent.r, Theme.accent.g,
                                   Theme.accent.b, 0.14)
                    border.color: Theme.accent; border.width: 2
                    Text { anchors.centerIn: parent
                           text: qsTr("Drop to annotate this image")
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.title3
                           font.weight: Font.DemiBold }
                }
            }
            // Floating markup capsule
            GlassGroup { id: markupCapsule
                         visible: opacity > 0.01
                         opacity: Shot.lastFile.length > 0 ? 1 : 0
                         Behavior on opacity { NumberAnimation {
                             duration: Theme.fadeMs
                             easing.type: Easing.OutCubic } }
                         anchors.horizontalCenter: parent.horizontalCenter
                         anchors.bottom: parent.bottom
                         anchors.bottomMargin: Shot.lastFile.length > 0 ? 14 : 4
                         Behavior on anchors.bottomMargin { NumberAnimation {
                             duration: Theme.fadeMs
                             easing.type: Easing.OutCubic } }
                         pad: 6; implicitHeight: 44
                GlassSegmented { anchors.verticalCenter: parent.verticalCenter
                    value: win.tool
                    options: [ { label: qsTr("Pen"), value: "pen" },
                               { label: qsTr("Mark"), value: "highlight" },
                               { label: qsTr("Box"), value: "rect" },
                               { label: qsTr("Oval"), value: "ellipse" },
                               { label: qsTr("Arrow"), value: "arrow" },
                               { label: qsTr("Text"), value: "text" } ]
                    onChanged: function(v) { win.tool = v } }
                Rectangle { width: 1; height: 22; color: Theme.separator
                            anchors.verticalCenter: parent.verticalCenter }
                Row { anchors.verticalCenter: parent.verticalCenter; spacing: 5
                    leftPadding: 6; rightPadding: 6
                    Repeater { model: ["#e5484d", "#e8b93e", "#46b96a",
                                       "#0a84ff", "#ffffff", "#1c1c20"]
                        delegate: Rectangle { id: swatch
                            required property string modelData
                            width: 20; height: 20; radius: 10
                            color: swatch.modelData
                            border.width: 1
                            border.color: Theme.hairline
                            scale: swatchArea.containsMouse
                                   && !Theme.reduceMotion ? 1.18
                                   : (win.ink === swatch.modelData ? 1.1 : 1)
                            Behavior on scale { NumberAnimation {
                                duration: Theme.fadeMs
                                easing.type: Easing.OutCubic } }
                            Rectangle { anchors.centerIn: parent
                                width: 24; height: 24; radius: 12
                                color: "transparent"; border.width: 2
                                border.color: Theme.accent
                                opacity: win.ink === swatch.modelData ? 1 : 0
                                Behavior on opacity { NumberAnimation {
                                    duration: Theme.fadeMs } } }
                            anchors.verticalCenter: parent.verticalCenter
                            MouseArea { id: swatchArea; anchors.fill: parent
                                        anchors.margins: -3; hoverEnabled: true
                                        onClicked: win.ink = swatch.modelData }
                            Accessible.role: Accessible.RadioButton
                            Accessible.name: swatch.modelData
                            Accessible.checked: win.ink === swatch.modelData } } }
                Rectangle { width: 1; height: 22; color: Theme.separator
                            anchors.verticalCenter: parent.verticalCenter }
                GlassSegmented { anchors.verticalCenter: parent.verticalCenter
                    value: String(win.strokeWidth)
                    options: [ { label: "2", value: "2" },
                               { label: "4", value: "4" },
                               { label: "8", value: "8" } ]
                    onChanged: function(v) { win.strokeWidth = parseInt(v) } }
                Rectangle { width: 1; height: 22; color: Theme.separator
                            anchors.verticalCenter: parent.verticalCenter }
                GlassIconButton { icon: "chevron-left"; label: qsTr("Undo")
                                  anchors.verticalCenter: parent.verticalCenter
                                  enabled: win.strokes.length > 0
                                  onClicked: win.undoMark() }
                GlassIconButton { icon: "chevron-right"; label: qsTr("Redo")
                                  anchors.verticalCenter: parent.verticalCenter
                                  enabled: win.redoStack.length > 0
                                  onClicked: win.redoMark() }
                GlassIconButton { icon: "trash"; label: qsTr("Clear Marks")
                                  anchors.verticalCenter: parent.verticalCenter
                                  enabled: win.strokes.length > 0
                                  onClicked: clearMarksDialog.open() }
            }
        }

        // ---- Recents ----
        Column { width: parent.width; spacing: 8
            Item { width: parent.width; height: 36
            Row { anchors.left: parent.left; spacing: 8
                  anchors.verticalCenter: parent.verticalCenter
                Text { text: qsTr("Recent Captures"); color: Theme.text
                       font.family: Theme.font; font.pixelSize: Theme.title3
                       font.weight: Font.DemiBold
                       anchors.verticalCenter: parent.verticalCenter }
                GlassGroup { anchors.verticalCenter: parent.verticalCenter
                    Rectangle { width: 34; height: 28; radius: 14
                        color: recentsArea.containsMouse ? Theme.hover : "transparent"
                        Canvas { anchors.centerIn: parent; width: 18; height: 18
                            onPaint: { var c = getContext("2d"); c.reset()
                                c.strokeStyle = Theme.text; c.lineWidth = 1.6
                                c.lineCap = "round"; c.lineJoin = "round"
                                c.beginPath(); c.arc(9, 9, 6, -0.4, Math.PI * 1.45); c.stroke()
                                c.beginPath(); c.moveTo(15.4, 3.4); c.lineTo(15.2, 7.2)
                                c.lineTo(11.6, 6.4); c.stroke() } }
                        MouseArea { id: recentsArea; anchors.fill: parent
                            hoverEnabled: true
                            onClicked: Shot.refreshRecents() }
                        Accessible.role: Accessible.Button
                        Accessible.name: qsTr("Refresh recents") } } }
            Row { anchors.right: parent.right; spacing: 8
                  anchors.verticalCenter: parent.verticalCenter
                GlassTextField { id: openField; width: 196; height: 36
                                 placeholder: qsTr("Open an image…")
                                 anchors.verticalCenter: parent.verticalCenter
                                 onAccepted: Shot.openExisting(openField.text) }
                GlassGroup { anchors.verticalCenter: parent.verticalCenter
                    GlassIconButton { icon: "image"; label: qsTr("Open Image")
                                      enabled: openField.text.length > 0
                                      onClicked: Shot.openExisting(openField.text) } } }
            }
            Text { visible: Shot.recents.length === 0
                   width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   text: qsTr("No captures in Pictures yet. New captures and annotated copies appear here, newest first.") }
            ListView { width: parent.width
                       height: Shot.recents.length > 0 ? 124 : 0
                       visible: Shot.recents.length > 0
                       orientation: ListView.Horizontal; spacing: 12; clip: true
                       model: Shot.recents
                delegate: Column { id: recent; required property var modelData
                    width: 148; spacing: 4
                    Rectangle { width: 148; height: 82; radius: 10
                                color: Theme.grouped; clip: true
                                border.width: Shot.lastFile
                                              === recent.modelData.path ? 3 : 1
                                border.color: Shot.lastFile
                                              === recent.modelData.path
                                              ? Theme.accent : Theme.hairline
                                scale: recentArea.containsMouse
                                       && !Theme.reduceMotion ? 0.98 : 1
                                Behavior on scale { NumberAnimation {
                                    duration: Theme.fadeMs
                                    easing.type: Easing.OutCubic } }
                        Image { anchors.fill: parent; anchors.margins: 1
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                source: "file://" + recent.modelData.path }
                        MouseArea { id: recentArea; anchors.fill: parent
                                    hoverEnabled: true
                                    acceptedButtons: Qt.LeftButton
                                                     | Qt.RightButton
                                    onClicked: mouse => {
                                        if (mouse.button === Qt.RightButton) {
                                            var p = recent.mapToItem(
                                                win, mouse.x, mouse.y)
                                            recentMenu.path =
                                                recent.modelData.path
                                            recentMenu.openAt(p.x, p.y)
                                        } else Shot.openExisting(
                                            recent.modelData.path)
                                    } } }
                    Text { width: parent.width; elide: Text.ElideMiddle
                           text: recent.modelData.name; color: Theme.text
                           font.family: Theme.font
                           font.pixelSize: Theme.subhead }
                    Text { width: parent.width; elide: Text.ElideRight
                           text: recent.modelData.modifiedText + " · "
                                 + recent.modelData.sizeText
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead } } } }
    }

    GlassContextMenu {
        id: recentMenu
        property string path: ""
        model: [
            { label: qsTr("Annotate"), id: "open" },
            { label: qsTr("Copy to Clipboard"), id: "copy" },
            { separator: true },
            { label: qsTr("Show in Folder"), id: "reveal" },
            { label: qsTr("Move to Trash"), id: "trash", danger: true }
        ]
        onTriggered: (index, id) => {
            if (id === "open") Shot.openExisting(recentMenu.path)
            else if (id === "copy") Shot.copyToClipboard(recentMenu.path)
            else if (id === "reveal") Shot.revealInFolder(recentMenu.path)
            else if (id === "trash") { trashRecentDialog.path = recentMenu.path
                                       trashRecentDialog.open() }
        }
    }
    GlassDialog {
        id: clearMarksDialog
        destructive: true
        title: qsTr("Clear All Marks?")
        message: qsTr("Every mark on this image will be removed. The capture itself is not changed.")
        confirmLabel: qsTr("Clear Marks")
        onConfirmed: { win.strokes = []; win.redoStack = []; win.redraw() }
    }
    GlassDialog {
        id: trashRecentDialog
        property string path: ""
        destructive: true
        title: qsTr("Move to Trash?")
        message: qsTr("This capture will move to the system trash. You can restore it from there.")
        confirmLabel: qsTr("Move to Trash")
        onConfirmed: Shot.moveToTrash(trashRecentDialog.path)
    }
    Shortcut { sequence: "Ctrl+Z"; onActivated: win.undoMark() }
    Shortcut { sequence: "Ctrl+Shift+Z"; onActivated: win.redoMark() }
    Shortcut { sequence: "Ctrl+S"
               enabled: Shot.lastFile.length > 0 && win.strokes.length > 0
               onActivated: win.saveAnnotated(false) }
    Shortcut { sequence: "Ctrl+C"
               enabled: Shot.lastFile.length > 0 && win.textDraft === null
               onActivated: win.copyCurrent() }
    Shortcut { sequence: "Ctrl+1"; onActivated: win.mode = "full" }
    Shortcut { sequence: "Ctrl+2"; onActivated: win.mode = "window" }
    Shortcut { sequence: "Ctrl+3"; onActivated: win.mode = "region" }
    Shortcut { sequence: "Return"
               enabled: !Shot.busy && Shot.available
                        && win.textDraft === null && openField.text.length === 0
               onActivated: win.startCapture() }
    Item { anchors.left: parent.left; anchors.right: parent.right
           anchors.bottom: parent.bottom; height: 44
        Rectangle { anchors.top: parent.top; anchors.left: parent.left
                    anchors.leftMargin: 20; anchors.right: parent.right
                    anchors.rightMargin: 20; height: 1; color: Theme.separator }
        Rectangle { id: statusDot
               anchors.left: parent.left; anchors.leftMargin: 20
               anchors.verticalCenter: parent.verticalCenter
               width: 7; height: 7; radius: 3.5
               color: Shot.isError ? Theme.danger : "#46b96a"
               Behavior on color { ColorAnimation { duration: Theme.fadeMs } } }
        Text { anchors.left: statusDot.right; anchors.leftMargin: 8
               anchors.right: parent.right; anchors.rightMargin: 20
               anchors.verticalCenter: parent.verticalCenter
               elide: Text.ElideRight; text: Shot.status
               color: Shot.isError ? Theme.danger : Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.callout } }
}
