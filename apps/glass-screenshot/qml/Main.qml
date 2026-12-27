import QtQuick
import QtQuick.Window
import QtQuick.Dialogs
import GlassUI
import GlassScreenshot
// Security batch841: capture/file/folder names and status are
// plain text, never AutoText markup (recent names are on-disk
// filenames listed automatically on open).
// Screenshot — Spectacle's options and animation in Vision design
// (Pratik Dec 23): clicking the app opens a fullscreen transparent
// overlay over the REAL screen (dim fades in, pill slides up) with
// Spectacle's capture modes (full screen / current monitor / active
// window / window under cursor / rectangular region), timer or
// on-click, pointer/decorations/pop-up-parents options. Capture
// hides this window and hands the actual pick to spectacle (region
// drag and window hover happen on the real screen in its selector;
// the capture engine itself is unchanged), then this window returns
// with the saved capture as thumbnail + markup stage. Markup
// (pen, highlight, rectangle, ellipse, arrow, text) and
// crop-before-export (drag handles, aspect presets, Return applies,
// Esc cancels — Preview grammar), each saved as a separate copy, and
// recent captures from the save folder. The Options popover (macOS
// Screenshot grammar) picks Save to (Pictures/Desktop/Documents/
// Downloads/Other Folder…), Include Mouse Pointer and Copy after
// capture — all
// persisted by the backend; annotated/cropped copies still land
// beside their source. The original capture is never modified.
GlassWindow {
    id: win
    width: 1080; height: 740; visible: false; title: qsTr("Screenshot")
    // Overlay = transparent body over the real screen; the opaque
    // GlassWindow body was the black slab in Pratik's Dec 23 photo.
    bodyTransparent: win.captureOverlay
    minimumWidth: 760; minimumHeight: 600
    LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    onActiveChanged: if (active && !win.captureOverlay) Shot.refreshRecents()
    function applyPrefs() {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
    }
    Connections { target: Prefs
        function onDarkChanged() { win.applyPrefs() }
        function onAccentChanged() { win.applyPrefs() }
        function onGlassAlphaChanged() { win.applyPrefs() }
        function onReduceTransparencyChanged() { win.applyPrefs() }
        function onIncreaseContrastChanged() { win.applyPrefs() }
        function onReduceMotionChanged() { win.applyPrefs() } }
    color: "transparent"
    Component.onCompleted: {
        win.applyPrefs()
        var args = Qt.application.arguments
        var qaOptions = false
        for (var i = 1; i < args.length; i++) {
            if (args[i] === "--crop") win.tool = "crop" // QA render
            else if (args[i] === "--overlay") { /* QA: overlay is the launch default */ }
            else if (args[i] === "--options") qaOptions = true // QA render
            else if (args[i].indexOf("--") === 0) { /* unknown flag: ignore */ }
            else if (!win.openedFile) { Shot.openExisting(args[i]); win.openedFile = true }
        }
        if (win.openedFile || qaOptions) {
            win.visible = true
            if (qaOptions) optionsPopover.openAt(optionsButton)
        } else {
            // Clicked in the launcher: straight to the capture
            // overlay on the real screen, no black window first.
            win.openOverlay(true)
        }
    }
    property bool openedFile: false
    // Spectacle modes: full | monitor | window | cursor | region
    property string mode: "region"
    // Capture is a fullscreen transparent overlay over the real
    // screen (Spectacle/Mac grammar): dim fades in, floating pill
    // slides up at the bottom. There is NO fake selection inside a
    // window any more: Capture hides this window and spectacle's
    // own selector does the region drag / window hover on the real
    // screen, exactly as Spectacle itself behaves when clicked.
    property bool captureOverlay: false
    property bool overlayFromLaunch: false
    property bool capturing: false // window hidden, spectacle working
    property bool thumbVisible: false
    function openOverlay(fromLaunch) {
        win.overlayFromLaunch = fromLaunch
        win.captureOverlay = true
        win.showFullScreen()
        overlay.forceActiveFocus()
    }
    function closeOverlay() {
        // Esc / X: launched straight into the overlay with nothing
        // captured yet -> close (Mac grammar); opened from the
        // markup window -> back to it.
        if (win.overlayFromLaunch && Shot.lastFile.length === 0) {
            win.close()
            return
        }
        win.captureOverlay = false
        win.showNormal()
        win.width = 1080; win.height = 740
    }
    function showMarkupWindow() {
        win.captureOverlay = false
        win.showNormal()
        win.width = 1080; win.height = 740
        win.visible = true
    }
    function modeHint() {
        if (win.mode === "full")
            return qsTr("Full Screen — every monitor, captured as one image.")
        if (win.mode === "monitor")
            return qsTr("Current Monitor — only the screen your pointer is on.")
        if (win.mode === "window")
            return qsTr("Active Window — the window you were just using.")
        if (win.mode === "cursor")
            return qsTr("Window Under Cursor — press Capture, then hover a window and click it.")
        return qsTr("Rectangular Region — press Capture, then drag on your screen to select.")
    }
    property int delay: 0
    property int countdown: 0
    property string tool: "pen" // pen | highlight | rect | ellipse | arrow | text | crop
    onToolChanged: { if (win.tool !== "text") win.commitTextDraft()
                     if (win.tool === "crop" && Shot.lastFile.length > 0)
                         cropOverlay.forceActiveFocus() }
    property var textDraft: null   // {x, y} while typing a label
    property string ink: "#e5484d"
    property int strokeWidth: 4
    property var strokes: []
    property var redoStack: []
    property var currentStroke: null
    function redraw() { canvas.requestPaint() }
    function startCapture() {
        if (Shot.busy || win.capturing || !Shot.available) return
        win.countdown = Shot.onClick ? 0 : win.delay
        win.capturing = true
        optionsPopover.close()
        win.captureOverlay = false
        // Hide first (Spectacle hides itself too): the dim/pill are
        // never in the shot, and the previous window becomes the
        // active one for Active Window mode. The short timer lets
        // the compositor unmap us before spectacle looks.
        win.hide()
        captureStartTimer.restart()
    }
    Timer { id: captureStartTimer; interval: 350
        onTriggered: {
            Shot.capture(win.mode, win.delay, Shot.copyAfter)
            if (!Shot.busy) { // refused (unavailable): come back
                win.capturing = false
                win.showMarkupWindow()
            }
        } }
    Connections { target: Shot
        function onCaptureFinished(ok) {
            win.capturing = false
            win.showMarkupWindow()
            if (ok) {
                win.thumbVisible = true
                thumbTimer.restart()
            }
        } }
    Timer { id: thumbTimer; interval: 5000
            onTriggered: win.thumbVisible = false }
    function saveAnnotated(thenCopy) {
        var dest = Shot.annotatedPath()
        if (!dest) return
        // The grab is of the whole stage: keep the floating markup
        // capsule and any open label field out of the saved copy.
        // Saving while the Crop tool is up must also hide the crop
        // overlay/bar, or the dim, handles and size pill are baked
        // into the annotated copy (applyCrop already hides them).
        win.contentItem.forceActiveFocus()
        markupCapsule.visible = false
        textField.visible = false
        cropOverlay.visible = false
        cropBar.visible = false
        stage.grabToImage(function(result) {
            markupCapsule.visible = Qt.binding(
                function() { return markupCapsule.opacity > 0.01 })
            textField.visible = Qt.binding(
                function() { return win.textDraft !== null })
            cropOverlay.visible = Qt.binding(
                function() { return win.tool === "crop"
                                    && Shot.lastFile.length > 0 })
            cropBar.visible = Qt.binding(
                function() { return win.tool === "crop"
                                    && Shot.lastFile.length > 0 })
            toolSeg.forceActiveFocus()
            var ok = result.saveToFile(dest)
                     && Shot.cropToFile(dest, dest,
                         win.imgX / stage.width, win.imgY / stage.height,
                         shotImg.paintedWidth / stage.width,
                         shotImg.paintedHeight / stage.height, false)
            Shot.noteSaved(dest, ok)
            if (ok && thenCopy) Shot.copyToClipboard(dest)
        })
    }
    function copyCurrent() {
        if (!Shot.lastFile) return
        if (win.tool === "crop") {
            // Copy means the cropped copy, not the full frame.
            win.cropCopyAfter = true
            win.applyCrop()
        }
        else if (win.strokes.length > 0) win.saveAnnotated(true)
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

    // ---- Crop selection (normalised to the displayed image) ----
    property var cropSel: ({ x: 0, y: 0, w: 1, h: 1 })
    property string cropAspect: "free" // free | original | 1:1 | 4:3 | 16:9
    property bool cropBusy: false
    property bool cropCopyAfter: false
    // Painted image rect inside the stage (PreserveAspectFit letterbox).
    readonly property real imgX: 1 + (shotImg.width - shotImg.paintedWidth) / 2
    readonly property real imgY: 1 + (shotImg.height - shotImg.paintedHeight) / 2
    // Locked aspect as w/h in normalised coords (0 = free). Pixel
    // aspect r means (w*srcW)/(h*srcH) = r, so w/h = r*srcH/srcW.
    function cropRatio() {
        var sw = shotImg.sourceSize.width, sh = shotImg.sourceSize.height
        if (sw <= 0 || sh <= 0) return 0
        var r = win.cropAspect === "original" ? sw / sh
              : win.cropAspect === "1:1" ? 1
              : win.cropAspect === "4:3" ? 4 / 3
              : win.cropAspect === "16:9" ? 16 / 9 : 0
        return r > 0 ? r * sh / sw : 0
    }
    function setCrop(s) {
        var minW = shotImg.paintedWidth > 0 ? 24 / shotImg.paintedWidth : 0.02
        var minH = shotImg.paintedHeight > 0 ? 24 / shotImg.paintedHeight : 0.02
        s.w = Math.max(Math.min(minW, 1), Math.min(1, s.w))
        s.h = Math.max(Math.min(minH, 1), Math.min(1, s.h))
        s.x = Math.max(0, Math.min(1 - s.w, s.x))
        s.y = Math.max(0, Math.min(1 - s.h, s.y))
        win.cropSel = s
    }
    // Shrink s to the locked aspect around its centre (preset pick /
    // Full reset); drags enforce aspect at their own anchor instead.
    function fitCropAspect(s) {
        var nr = win.cropRatio()
        if (nr <= 0) { win.setCrop(s); return }
        var cx = s.x + s.w / 2, cy = s.y + s.h / 2
        if (s.w / s.h > nr) s.w = s.h * nr; else s.h = s.w / nr
        s.x = cx - s.w / 2; s.y = cy - s.h / 2
        win.setCrop(s)
    }
    function resetCrop() { win.fitCropAspect({ x: 0, y: 0, w: 1, h: 1 }) }
    function applyCrop() {
        if (!Shot.lastFile || win.cropBusy || win.tool !== "crop") return
        var sel = win.cropSel
        var dest = Shot.croppedPath()
        if (!dest) return
        win.cropBusy = true
        if (win.strokes.length === 0) {
            // No marks: crop the source file at full resolution.
            var ok = Shot.cropToFile(Shot.lastFile, dest,
                                     sel.x, sel.y, sel.w, sel.h, false)
            Shot.noteCropped(dest, ok)
            if (ok && win.cropCopyAfter) Shot.copyToClipboard(dest)
            win.cropCopyAfter = false
            win.cropBusy = false
            if (ok) { toolSeg.forceActiveFocus(); win.tool = "pen" }
            return
        }
        // Marks live on the stage canvas: grab the stage (chrome
        // hidden, as in saveAnnotated), then crop the grab by the
        // selection mapped into stage-normalised coords. The grab is
        // a throwaway intermediate, removed after a successful crop.
        var intermediate = Shot.annotatedPath()
        win.contentItem.forceActiveFocus()
        markupCapsule.visible = false
        textField.visible = false
        cropOverlay.visible = false
        cropBar.visible = false
        stage.grabToImage(function(result) {
            markupCapsule.visible = Qt.binding(
                function() { return markupCapsule.opacity > 0.01 })
            textField.visible = Qt.binding(
                function() { return win.textDraft !== null })
            cropOverlay.visible = Qt.binding(
                function() { return win.tool === "crop"
                                    && Shot.lastFile.length > 0 })
            cropBar.visible = Qt.binding(
                function() { return win.tool === "crop"
                                    && Shot.lastFile.length > 0 })
            var ok = result.saveToFile(intermediate)
                     && Shot.cropToFile(
                         intermediate, dest,
                         (win.imgX + sel.x * shotImg.paintedWidth) / stage.width,
                         (win.imgY + sel.y * shotImg.paintedHeight) / stage.height,
                         sel.w * shotImg.paintedWidth / stage.width,
                         sel.h * shotImg.paintedHeight / stage.height,
                         true)
            Shot.noteCropped(dest, ok)
            if (ok && win.cropCopyAfter) Shot.copyToClipboard(dest)
            win.cropCopyAfter = false
            win.cropBusy = false
            if (ok) { toolSeg.forceActiveFocus(); win.tool = "pen" }
        })
    }
    // True when no control holds keyboard focus (root item / no
    // Accessible role), so bare-key shortcuts may fire; a focused
    // button/field/segmented owns Space/Return/arrows instead.
    function focusIsBare() { return win.roleOf(win.activeFocusItem)
                                    === Accessible.NoRole }
    readonly property bool imageReady: Shot.lastFile.length > 0
                                       && shotImg.status !== Image.Error
                                       && shotImg.paintedWidth > 0
    function focusSibling(item, dir) {
        if (!item || !item.parent) return
        var sibs = []
        for (var i = 0; i < item.parent.children.length; i++) {
            var c = item.parent.children[i]
            if (c.activeFocusOnTab && c.visible) sibs.push(c)
        }
        var at = sibs.indexOf(item)
        if (at < 0 || sibs.length === 0) return
        sibs[(at + dir + sibs.length) % sibs.length].forceActiveFocus()
    }
    function focusRecent(i) {
        if (i < 0 || i >= Shot.recents.length) return
        recentsList.positionViewAtIndex(i, ListView.Contain)
        var col = recentsList.itemAtIndex(i)
        if (col && col.children.length > 0) col.children[0].forceActiveFocus()
    }
    function textInputFocused() {
        return win.roleOf(win.activeFocusItem) === Accessible.EditableText }
    function commitTextDraft() {
        if (!win.textDraft) return
        var label = textField.text.trim()
        if (label.length > 0) {
            var ax = Math.max(win.imgX, Math.min(
                win.imgX + shotImg.paintedWidth - 8, win.textDraft.x))
            var ay = Math.max(win.imgY + 16, Math.min(
                win.imgY + shotImg.paintedHeight - 4, win.textDraft.y))
            win.strokes = win.strokes.concat([{
                tool: "text", color: win.ink, width: win.strokeWidth,
                text: label,
                points: [{ x: (ax - win.imgX)
                              / Math.max(1, shotImg.paintedWidth),
                           y: (ay - win.imgY)
                              / Math.max(1, shotImg.paintedHeight) }] }])
            win.redoStack = []; win.redraw()
        }
        win.textDraft = null
    }
    function roleOf(item: Item): int {
        // qmllint disable plugin
        return item ? item.Accessible.role : Accessible.NoRole
        // qmllint enable plugin
    }
    function cancelCrop() {
        if (win.tool !== "crop") return
        // Focus was on the overlay/bar; hand it back to the tool
        // picker before hiding them, not stranded on an invisible item.
        toolSeg.forceActiveFocus()
        win.tool = "pen"
    }
    Timer { interval: 1000; repeat: true
            running: Shot.busy && win.countdown > 0
            onTriggered: win.countdown = Math.max(0, win.countdown - 1) }

    GlassToolbar { visible: !win.captureOverlay
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; z: 2
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 20
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        Column { anchors.left: parent.left; anchors.leftMargin: 106
                 anchors.verticalCenter: parent.verticalCenter; spacing: 0
            Text { textFormat: Text.PlainText; text: qsTr("Screenshot"); color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   font.weight: Font.DemiBold }
            Text { textFormat: Text.PlainText; visible: Shot.lastFile.length > 0
                   text: Shot.lastName + " · " + Shot.lastInfo
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead
                   elide: Text.ElideRight; width: 340
                   Accessible.role: Accessible.StaticText
                   Accessible.name: Shot.lastName + " · " + Shot.lastInfo } }
        GlassGroup { anchors.right: parent.right; anchors.rightMargin: 54
                     anchors.verticalCenter: parent.verticalCenter
            GlassIconButton { icon: "folder"
                              label: qsTr("Show %1").arg(Shot.saveLocationLabel)
                              onClicked: Shot.openSaveFolder() }
            GlassIconButton { icon: "copy"; label: qsTr("Copy to Clipboard")
                              visible: win.imageReady
                              onClicked: win.copyCurrent() }
            GlassIconButton { icon: "save"; label: qsTr("Save Annotated Copy")
                              visible: win.imageReady && win.strokes.length > 0
                              onClicked: win.saveAnnotated(false) } }
    }

    Column { visible: !win.captureOverlay
             anchors.fill: parent; anchors.topMargin: Theme.toolbarHeight
             anchors.leftMargin: 20; anchors.rightMargin: 20
             anchors.bottomMargin: 44; spacing: 12
        Item { width: parent.width; height: 40
          Row { anchors.left: parent.left
                anchors.verticalCenter: parent.verticalCenter; spacing: 10
            GlassButton { anchors.verticalCenter: parent.verticalCenter
                          label: Shot.busy
                                 ? (win.countdown > 0
                                    ? qsTr("Capturing in %1…").arg(win.countdown)
                                    : qsTr("Capturing…"))
                                 : qsTr("Capture")
                          primary: true
                          enabled: !Shot.busy && Shot.available
                          onClicked: win.openOverlay(false) }
            GlassButton { anchors.verticalCenter: parent.verticalCenter
                          label: qsTr("Cancel"); visible: Shot.busy
                          onClicked: Shot.cancelCapture() }
            GlassButton { id: optionsButton
                          anchors.verticalCenter: parent.verticalCenter
                          label: qsTr("Options ⌄")
                          onClicked: optionsPopover.shown
                                     ? optionsPopover.close()
                                     : optionsPopover.openAt(optionsButton) }
          }
        }
        Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
               visible: text.length > 0
               color: Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.callout
               text: win.tool === "crop" && Shot.lastFile.length > 0
                     ? qsTr("Drag the handles, Return exports the cropped copy, Esc cancels.")
                     : !Shot.available
                     ? qsTr("Capture is unavailable — marking up existing images still works.")
                     : win.strokes.length > 0
                       ? (win.strokes.length === 1
                          ? qsTr("1 mark — saves as a separate annotated copy.")
                          : qsTr("%1 marks — saves as a separate annotated copy.")
                                .arg(win.strokes.length))
                       : "" }

        // ---- Stage with floating markup capsule ----
        Item { id: stage; width: parent.width
               // At minimum height the recents strip shrinks
               // (below) so the stage keeps usable room instead
               // of collapsing to ~150px under both capsules.
               height: parent.height - (Shot.recents.length > 0
                                        ? (win.height < 680 ? 230 : 270)
                                        : 152)
               Behavior on height { NumberAnimation {
                                      duration: Theme.reduceMotion ? 0 : Theme.springMs
                                                      easing.type: Easing.OutCubic } }
            // Plain stage when empty (no office card); the
            // grouped plate only frames a real capture.
            Rectangle { anchors.fill: parent; radius: Theme.radiusCard
                        color: Shot.lastFile.length > 0
                               ? Theme.grouped : "transparent"
                        border.width: Shot.lastFile.length > 0 ? 1 : 0
                        border.color: Theme.separator }
            Image { id: shotImg; anchors.fill: parent; anchors.margins: 1
                    fillMode: Image.PreserveAspectFit; asynchronous: true
                    source: Theme.fileUrl(Shot.lastFile)
                    Accessible.role: Accessible.Graphic
                    Accessible.name: shotImg.sourceSize.width > 0
                        ? qsTr("%1, %2 by %3 pixels").arg(Shot.lastName)
                              .arg(shotImg.sourceSize.width)
                              .arg(shotImg.sourceSize.height)
                        : Shot.lastName
                    onSourceChanged: { win.strokes = []; win.redoStack = []
                                       win.textDraft = null
                                       win.cropSel = { x: 0, y: 0, w: 1, h: 1 }
                                       win.redraw(); shotFade.restart() }
                    NumberAnimation { id: shotFade; target: shotImg
                        property: "opacity"; from: 0.35; to: 1
                        duration: Theme.reduceMotion ? 0 : Theme.fadeMs
                        easing.type: Easing.OutCubic } }
            EmptyState { anchors.centerIn: parent; visible: !Shot.lastFile
                         icon: "screenshot"; title: qsTr("Nothing captured yet")
                         detail: Shot.recents.length > 0
                             ? qsTr("Choose a mode and Capture, open an existing image, or pick a recent capture below.")
                             : qsTr("Choose a mode and Capture, or open an existing image below.") }
            EmptyState { anchors.centerIn: parent
                         visible: Shot.lastFile.length > 0
                                  && shotImg.status === Image.Error
                         icon: "warning"
                         title: qsTr("Couldn't open this image")
                         detail: qsTr("The file may have moved, or Screenshot can't decode it. Nothing was changed.") }
            Rectangle { anchors.centerIn: parent; width: 92; height: 92
                        radius: 46; visible: Shot.busy && win.countdown > 0
                        color: Theme.panelColor
                        border.width: 1; border.color: Theme.hairline
                Text { textFormat: Text.PlainText; id: countdownNum
                       anchors.centerIn: parent; text: win.countdown
                       Accessible.role: Accessible.AlertMessage // Accessible.Alert is QAccessible::Event, not a Role (sets MenuBar)
                       Accessible.name: win.countdown === 1
                           ? qsTr("Capturing in 1 second")
                           : qsTr("Capturing in %1 seconds")
                                 .arg(win.countdown)
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: 40; font.weight: Font.DemiBold
                       onTextChanged: countdownPulse.restart() }
                SequentialAnimation { id: countdownPulse
                    NumberAnimation { target: countdownNum; property: "scale"
                        from: Theme.reduceMotion ? 1 : 1.22; to: 1
                        duration: Theme.reduceMotion ? 0 : 320
                        easing.type: Easing.OutCubic } } }
            Canvas { id: canvas
                x: win.imgX; y: win.imgY
                width: shotImg.paintedWidth; height: shotImg.paintedHeight
                Accessible.role: Accessible.Graphic
                Accessible.name: win.strokes.length === 1
                    ? qsTr("Markup canvas, 1 mark")
                    : qsTr("Markup canvas, %1 marks").arg(win.strokes.length)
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
                        // Points are normalised to the painted image.
                        var pts = []
                        for (var k = 0; k < s.points.length; k++)
                            pts.push({ x: s.points[k].x * width,
                                       y: s.points[k].y * height })
                        if (s.tool === "text") {
                            ctx.globalAlpha = 1
                            ctx.fillStyle = s.color
                            var fs = 15 + s.width * 3
                            ctx.font = "600 " + fs + "px " + Theme.font
                            var maxW = Math.max(60, width - 16)
                            var words = s.text.split(" "), lines = [], cur = ""
                            for (var w = 0; w < words.length; w++) {
                                var trial = cur ? cur + " " + words[w] : words[w]
                                if (cur && ctx.measureText(trial).width > maxW) {
                                    lines.push(cur); cur = words[w]
                                } else cur = trial
                            }
                            if (cur) lines.push(cur)
                            var lw = 0
                            for (var li = 0; li < lines.length; li++)
                                lw = Math.max(lw, ctx.measureText(lines[li]).width)
                            var tx = Math.max(8, Math.min(pts[0].x, width - lw - 8))
                            var ty = Math.max(fs, Math.min(pts[0].y,
                                        height - (lines.length - 1) * (fs + 4) - 4))
                            for (var lj = 0; lj < lines.length; lj++)
                                ctx.fillText(lines[lj], tx, ty + lj * (fs + 4))
                            continue
                        }
                        ctx.globalAlpha = s.tool === "highlight"
                            ? (Theme.increaseContrast ? 0.55 : 0.35) : 1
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
                            enabled: win.imageReady && win.tool !== "crop"
                            acceptedButtons: Qt.LeftButton
                    property real lastPressMs: 0
                    property real lastPressX: -999
                    property real lastPressY: -999
                    onPressed: function(mouse) {
                        var now = Date.now()
                        if (win.tool !== "text" && now - lastPressMs < 350
                            && Math.abs(mouse.x - lastPressX) < 6
                            && Math.abs(mouse.y - lastPressY) < 6) return
                        lastPressMs = now; lastPressX = mouse.x; lastPressY = mouse.y
                        win.commitTextDraft()
                        if (win.tool === "text") {
                            win.textDraft = { x: win.imgX + mouse.x,
                                              y: win.imgY + mouse.y }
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
                        if (s.points.length >= 2000) return
                        var nx = Math.max(0, Math.min(1, mouse.x / canvas.width))
                        var ny = Math.max(0, Math.min(1, mouse.y / canvas.height))
                        var last = s.points[s.points.length - 1]
                        if (Math.abs(nx - last.x) * canvas.width < 2
                            && Math.abs(ny - last.y) * canvas.height < 2) return
                        s.points = s.points.concat([{ x: nx, y: ny }])
                        win.currentStroke = s; win.redraw()
                    }
                    onCanceled: { win.currentStroke = null; win.redraw() }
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
                width: 220; height: Theme.fieldH; z: 20
                placeholder: qsTr("Label, then Return")
                onAccepted: { win.commitTextDraft()
                              toolSeg.forceActiveFocus() }
                Keys.onEscapePressed: { win.textDraft = null
                                        toolSeg.forceActiveFocus() }
            }
            // ---- Crop overlay: dim outside, thirds, 8 handles ----
            Item { id: cropOverlay; anchors.fill: parent; z: 12
                   visible: win.tool === "crop" && Shot.lastFile.length > 0
                   objectName: "localFocus"
                   activeFocusOnTab: visible
                   Accessible.role: Accessible.Grouping
                   Accessible.name: qsTr("Crop selection")
                   Accessible.description: qsTr("Arrow keys move the selection. Alt plus arrows resize it. Return exports the crop, Escape cancels.")
                   readonly property real sx: win.imgX
                       + win.cropSel.x * shotImg.paintedWidth
                   readonly property real sy: win.imgY
                       + win.cropSel.y * shotImg.paintedHeight
                   readonly property real sw: win.cropSel.w
                       * shotImg.paintedWidth
                   readonly property real sh: win.cropSel.h
                       * shotImg.paintedHeight
                Keys.onEscapePressed: if (win.tool === "crop")
                                          win.cancelCrop()
                Keys.onReturnPressed: if (win.tool === "crop")
                                          win.applyCrop()
                Keys.onEnterPressed: if (win.tool === "crop")
                                         win.applyCrop()
                Keys.onPressed: function(event) {
                    if (event.key === Qt.Key_Home || event.key === Qt.Key_End
                        || event.key === Qt.Key_Delete) {
                        var hs = { x: win.cropSel.x, y: win.cropSel.y,
                                   w: win.cropSel.w, h: win.cropSel.h }
                        if (event.key === Qt.Key_Delete) win.resetCrop()
                        else if (event.key === Qt.Key_Home) { hs.x = 0; hs.y = 0; win.setCrop(hs) }
                        else { hs.x = 1 - hs.w; hs.y = 1 - hs.h; win.setCrop(hs) }
                        event.accepted = true; return
                    }
                    var step = event.modifiers & Qt.ShiftModifier ? 10 : 1
                    var dx = 0, dy = 0
                    if (event.key === Qt.Key_Left) dx = -step
                    else if (event.key === Qt.Key_Right) dx = step
                    else if (event.key === Qt.Key_Up) dy = -step
                    else if (event.key === Qt.Key_Down) dy = step
                    else return
                    var s = { x: win.cropSel.x, y: win.cropSel.y,
                              w: win.cropSel.w, h: win.cropSel.h }
                    if (event.modifiers & Qt.AltModifier) {
                        s.w += dx / Math.max(1, shotImg.paintedWidth)
                        s.h += dy / Math.max(1, shotImg.paintedHeight)
                        var nr = win.cropRatio()
                        if (nr > 0) {
                            if (dx !== 0) s.h = s.w / nr
                            else s.w = s.h * nr
                        }
                    } else {
                        s.x += dx / Math.max(1, shotImg.paintedWidth)
                        s.y += dy / Math.max(1, shotImg.paintedHeight)
                    }
                    win.setCrop(s)
                    event.accepted = true
                }
                // Dim everything outside the selection (image area only).
                Rectangle { x: win.imgX; y: win.imgY
                            width: shotImg.paintedWidth
                            height: cropOverlay.sy - win.imgY
                            color: Qt.rgba(0, 0, 0, Theme.increaseContrast ? 0.62 : 0.45) }
                Rectangle { x: win.imgX; y: cropOverlay.sy + cropOverlay.sh
                            width: shotImg.paintedWidth
                            height: win.imgY + shotImg.paintedHeight
                                    - (cropOverlay.sy + cropOverlay.sh)
                            color: Qt.rgba(0, 0, 0, Theme.increaseContrast ? 0.62 : 0.45) }
                Rectangle { x: win.imgX; y: cropOverlay.sy
                            width: cropOverlay.sx - win.imgX
                            height: cropOverlay.sh
                            color: Qt.rgba(0, 0, 0, Theme.increaseContrast ? 0.62 : 0.45) }
                Rectangle { x: cropOverlay.sx + cropOverlay.sw
                            y: cropOverlay.sy
                            width: win.imgX + shotImg.paintedWidth
                                   - (cropOverlay.sx + cropOverlay.sw)
                            height: cropOverlay.sh
                            color: Qt.rgba(0, 0, 0, Theme.increaseContrast ? 0.62 : 0.45) }
                Rectangle { x: cropOverlay.sx; y: cropOverlay.sy
                            width: cropOverlay.sw; height: cropOverlay.sh
                            color: "transparent"
                            border.width: cropOverlay.activeFocus ? 1 : 1
                            border.color: cropOverlay.activeFocus
                                          ? Theme.focusRing : "white"
                    Repeater { model: [1, 2]
                        delegate: Rectangle {
                            required property int modelData
                            x: cropOverlay.sw * modelData / 3; y: 0
                            width: 1; height: cropOverlay.sh
                            color: Qt.rgba(1, 1, 1, 0.35) } }
                    Repeater { model: [1, 2]
                        delegate: Rectangle {
                            required property int modelData
                            x: 0; y: cropOverlay.sh * modelData / 3
                            width: cropOverlay.sw; height: 1
                            color: Qt.rgba(1, 1, 1, 0.35) } } }
                Repeater { model: [[0, 0], [0.5, 0], [1, 0], [1, 0.5],
                                   [1, 1], [0.5, 1], [0, 1], [0, 0.5]]
                    delegate: Rectangle {
                        required property var modelData
                        x: cropOverlay.sx + cropOverlay.sw * modelData[0] - 5
                        y: cropOverlay.sy + cropOverlay.sh * modelData[1] - 5
                        width: 10; height: 10; radius: 2
                        color: Theme.contentSurface
                        border.width: 1; border.color: Theme.accentText } }
                Rectangle { id: cropSizePill
                            x: Math.max(win.imgX, Math.min(
                                   cropOverlay.sx + cropOverlay.sw / 2
                                   - width / 2,
                                   win.imgX + shotImg.paintedWidth - width))
                            y: cropOverlay.sy + cropOverlay.sh + 8
                                   + height
                               <= win.imgY + shotImg.paintedHeight
                               ? cropOverlay.sy + cropOverlay.sh + 8
                               : cropOverlay.sy + cropOverlay.sh
                                 - height - 8
                            width: cropSizeText.implicitWidth + 16
                            height: 22; radius: 11
                            color: Qt.rgba(0, 0, 0, 0.62)
                    Text { textFormat: Text.PlainText; id: cropSizeText; anchors.centerIn: parent
                           color: "white"; font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           text: shotImg.sourceSize.width > 0
                                 ? qsTr("%1 × %2")
                                 .arg(Math.round(win.cropSel.w
                                      * shotImg.sourceSize.width))
                                 .arg(Math.round(win.cropSel.h
                                      * shotImg.sourceSize.height))
                                 : qsTr("—") } }
                MouseArea { id: cropArea; anchors.fill: parent
                            hoverEnabled: true
                    property string mode: ""
                    property real startX: 0
                    property real startY: 0
                    property var startSel: null
                    function zone(mx, my) {
                        var l = cropOverlay.sx, t = cropOverlay.sy
                        var r = l + cropOverlay.sw, b = t + cropOverlay.sh
                        var tol = 9
                        var zx = Math.abs(mx - l) <= tol ? "w"
                               : Math.abs(mx - r) <= tol ? "e" : ""
                        var zy = Math.abs(my - t) <= tol ? "n"
                               : Math.abs(my - b) <= tol ? "s" : ""
                        if ((zx || zy) && mx >= l - tol && mx <= r + tol
                            && my >= t - tol && my <= b + tol)
                            return zy + zx
                        if (mx > l && mx < r && my > t && my < b)
                            return "move"
                        return "new"
                    }
                    function cursorFor(m) {
                        if (m === "nw" || m === "se")
                            return Qt.SizeFDiagCursor
                        if (m === "ne" || m === "sw")
                            return Qt.SizeBDiagCursor
                        if (m === "n" || m === "s")
                            return Qt.SizeVerCursor
                        if (m === "e" || m === "w")
                            return Qt.SizeHorCursor
                        if (m === "move") return Qt.SizeAllCursor
                        return Qt.CrossCursor
                    }
                    onPressed: function(mouse) {
                        cropOverlay.forceActiveFocus()
                        cropArea.mode = cropArea.zone(mouse.x, mouse.y)
                        cropArea.startX = mouse.x
                        cropArea.startY = mouse.y
                        cropArea.startSel = { x: win.cropSel.x,
                            y: win.cropSel.y, w: win.cropSel.w,
                            h: win.cropSel.h }
                        if (cropArea.mode === "new") {
                            var px = Math.max(0, Math.min(1,
                                (mouse.x - win.imgX)
                                / Math.max(1, shotImg.paintedWidth)))
                            var py = Math.max(0, Math.min(1,
                                (mouse.y - win.imgY)
                                / Math.max(1, shotImg.paintedHeight)))
                            cropArea.startSel = { x: px, y: py, w: 0, h: 0 }
                            win.cropSel = { x: px, y: py,
                                            w: 0.001, h: 0.001 }
                        }
                    }
                    onPositionChanged: function(mouse) {
                        if (!cropArea.pressed) {
                            cropArea.cursorShape = cropArea.cursorFor(
                                cropArea.zone(mouse.x, mouse.y))
                            return
                        }
                        var pw = Math.max(1, shotImg.paintedWidth)
                        var ph = Math.max(1, shotImg.paintedHeight)
                        var curX = Math.max(0, Math.min(1,
                            (mouse.x - win.imgX) / pw))
                        var curY = Math.max(0, Math.min(1,
                            (mouse.y - win.imgY) / ph))
                        var s0 = cropArea.startSel
                        var s = { x: s0.x, y: s0.y, w: s0.w, h: s0.h }
                        var m = cropArea.mode
                        if (m === "move") {
                            s.x = s0.x + (mouse.x - cropArea.startX) / pw
                            s.y = s0.y + (mouse.y - cropArea.startY) / ph
                        } else if (m === "new") {
                            s.x = Math.min(s0.x, curX)
                            s.y = Math.min(s0.y, curY)
                            s.w = Math.abs(curX - s0.x)
                            s.h = Math.abs(curY - s0.y)
                            var nr0 = win.cropRatio()
                            if (nr0 > 0) {
                                s.h = s.w / nr0
                                if (curY < s0.y) s.y = s0.y - s.h
                            }
                        } else {
                            var l = s0.x, t = s0.y
                            var r = s0.x + s0.w, b = s0.y + s0.h
                            if (m.indexOf("w") >= 0) l = curX
                            if (m.indexOf("e") >= 0) r = curX
                            if (m.indexOf("n") >= 0) t = curY
                            if (m.indexOf("s") >= 0) b = curY
                            var minW = 24 / pw, minH = 24 / ph
                            if (r - l < minW) {
                                if (m.indexOf("w") >= 0) l = r - minW
                                else r = l + minW
                            }
                            if (b - t < minH) {
                                if (m.indexOf("n") >= 0) t = b - minH
                                else b = t + minH
                            }
                            var nr = win.cropRatio()
                            if (nr > 0) {
                                if (m.length === 2
                                    || m === "e" || m === "w") {
                                    var nh = (r - l) / nr
                                    if (m.indexOf("n") >= 0) t = b - nh
                                    else if (m.indexOf("s") >= 0) b = t + nh
                                    else { var cy = (t + b) / 2
                                           t = cy - nh / 2; b = cy + nh / 2 }
                                } else {
                                    var nw = (b - t) * nr
                                    var cx = (l + r) / 2
                                    l = cx - nw / 2; r = cx + nw / 2
                                }
                            }
                            s = { x: l, y: t, w: r - l, h: b - t }
                        }
                        win.setCrop(s)
                    }
                    onReleased: cropArea.mode = ""
                    onCanceled: { if (cropArea.startSel) win.cropSel = cropArea.startSel
                                  cropArea.mode = "" } } }
            // Crop bar: aspect presets + apply/cancel (Preview grammar).
            Rectangle { anchors.fill: cropBar; anchors.margins: -2
                        anchors.topMargin: 3; anchors.bottomMargin: -5
                        radius: cropBar.radius + 2
                        color: Theme.shadowSoft; z: 17
                        visible: cropBar.visible
                        opacity: Theme.reduceTransparency ? 0 : 0.55 }
            GlassGroup { id: cropBar; z: 18
                         scale: Math.min(1, (stage.width - 16)
                                         / Math.max(1, implicitWidth))
                         transformOrigin: Item.Top
                         visible: win.tool === "crop"
                                  && Shot.lastFile.length > 0
                         anchors.horizontalCenter: parent.horizontalCenter
                         anchors.top: parent.top; anchors.topMargin: 12
                         pad: 6; implicitHeight: 44
                GlassSegmented {
                    label: qsTr("Crop aspect")
equalWidths: false
                    anchors.verticalCenter: parent.verticalCenter
                    value: win.cropAspect
                    options: [ { label: qsTr("Free"), value: "free" },
                               { label: qsTr("Original"), value: "original" },
                               { label: "1:1", value: "1:1" },
                               { label: "4:3", value: "4:3" },
                               { label: "16:9", value: "16:9" } ]
                    onChanged: function(v) {
                        win.cropAspect = v
                        win.fitCropAspect({ x: win.cropSel.x,
                            y: win.cropSel.y, w: win.cropSel.w,
                            h: win.cropSel.h })
                        cropOverlay.forceActiveFocus() } }
                Rectangle { width: 1; height: 22; color: Theme.separator
                            anchors.verticalCenter: parent.verticalCenter }
                GlassButton { anchors.verticalCenter: parent.verticalCenter
                              label: qsTr("Full Frame")
                              onClicked: { win.resetCrop()
                                           cropOverlay.forceActiveFocus() } }
                GlassButton { anchors.verticalCenter: parent.verticalCenter
                              label: qsTr("Cancel")
                              onClicked: win.cancelCrop() }
                GlassButton { anchors.verticalCenter: parent.verticalCenter
                              label: win.cropBusy ? qsTr("Exporting…")
                                                  : qsTr("Export Crop")
                              primary: true; enabled: !win.cropBusy
                              onClicked: win.applyCrop() } }
            DropArea {
                anchors.fill: parent; z: 15
                onDropped: drop => {
                    for (var i = 0; i < drop.urls.length; i++) {
                        var u = String(drop.urls[i]).toLowerCase()
                        if (u.match(/\.(png|jpe?g|webp|gif|bmp|tiff?)$/)) {
                            Shot.openExisting(String(drop.urls[i])); break
                        }
                    }
                    drop.accept()
                }
                Rectangle {
                    anchors.fill: parent; radius: Theme.radiusCard
                    visible: parent.containsDrag
                    color: Qt.rgba(Theme.accent.r, Theme.accent.g,
                                   Theme.accent.b, 0.14)
                    border.color: Theme.accentText; border.width: 2
                    Text { textFormat: Text.PlainText; anchors.centerIn: parent
                           text: qsTr("Drop to annotate this image")
                           color: Theme.text; font.family: Theme.font
                           font.pixelSize: Theme.title3
                           font.weight: Font.DemiBold }
                }
            }
            // Floating markup capsule (shadow lifts it off
            // bright captures; GlassGroup is hairline-only).
            Rectangle { anchors.fill: markupCapsule
                        anchors.margins: -2; anchors.topMargin: 3
                        anchors.bottomMargin: -5
                        radius: markupCapsule.radius + 2
                        color: Theme.shadowSoft
                        visible: markupCapsule.visible
                        opacity: markupCapsule.opacity
                                 * (Theme.reduceTransparency ? 0 : 0.55) }
            GlassGroup { id: markupCapsule
                         visible: opacity > 0.01
                         opacity: win.imageReady ? 1 : 0
                         scale: Math.min(1, (stage.width - 16)
                                         / Math.max(1, implicitWidth))
                         transformOrigin: Item.Bottom
                         Behavior on opacity { NumberAnimation {
                             duration: Theme.fadeMs
                             easing.type: Easing.OutCubic } }
                         anchors.horizontalCenter: parent.horizontalCenter
                         anchors.bottom: parent.bottom
                         anchors.bottomMargin: Shot.lastFile.length > 0 ? 14 : 4
                         Behavior on anchors.bottomMargin { NumberAnimation {
                             duration: Theme.reduceMotion ? 0 : Theme.springMs
                             easing.type: Easing.OutCubic } }
                         pad: 6; implicitHeight: 44
                GlassSegmented {
                    label: qsTr("Tool")
id: toolSeg; equalWidths: false
                    anchors.verticalCenter: parent.verticalCenter
                    value: win.tool
                    options: [ { label: qsTr("Pen"), value: "pen" },
                               { label: qsTr("Mark"), value: "highlight" },
                               { label: qsTr("Box"), value: "rect" },
                               { label: qsTr("Oval"), value: "ellipse" },
                               { label: qsTr("Arrow"), value: "arrow" },
                               { label: qsTr("Text"), value: "text" },
                               { label: qsTr("Crop"), value: "crop" } ]
                    onChanged: function(v) { win.tool = v } }
                Rectangle { width: 1; height: 22; color: Theme.separator
                            anchors.verticalCenter: parent.verticalCenter }
                Row { visible: win.tool !== "crop"
                    anchors.verticalCenter: parent.verticalCenter; spacing: 6
                    leftPadding: 6; rightPadding: 6
                    Repeater { model: [
                            { hex: "#e5484d", name: qsTr("Red") },
                            { hex: "#e8b93e", name: qsTr("Yellow") },
                            { hex: "#46b96a", name: qsTr("Green") },
                            { hex: "#0a84ff", name: qsTr("Blue") },
                            { hex: "#ffffff", name: qsTr("White") },
                            { hex: "#1c1c20", name: qsTr("Black") } ]
                        delegate: Rectangle { id: swatch
                            required property var modelData
                            width: 20; height: 20; radius: 10
                            color: swatch.modelData.hex
                            objectName: "localFocus"
                            activeFocusOnTab: true
                            Keys.onLeftPressed: win.focusSibling(swatch, -1)
                            Keys.onRightPressed: win.focusSibling(swatch, 1)
                            Keys.onSpacePressed: win.ink = swatch.modelData.hex
                            Keys.onReturnPressed: win.ink = swatch.modelData.hex
                            Keys.onEnterPressed: win.ink = swatch.modelData.hex
                            border.width: swatch.activeFocus ? 1 : 1
                            // White ink vanishes on the light
                            // capsule, black ink on the dark one:
                            // muted border keeps both readable.
                            border.color: swatch.activeFocus
                                          ? Theme.focusRing : Theme.muted
                            scale: swatchArea.containsMouse
                                   && !Theme.reduceMotion ? 1.18
                                   : (win.ink === swatch.modelData.hex ? 1.1 : 1)
                            Behavior on scale { NumberAnimation {
                                duration: Theme.reduceMotion
                                          ? 0 : Theme.fadeMs
                                easing.type: Easing.OutCubic } }
                            Rectangle { anchors.centerIn: parent
                                width: 24; height: 24; radius: 12
                                color: "transparent"; border.width: 2
                                border.color: Theme.accentText
                                opacity: win.ink === swatch.modelData.hex ? 1 : 0
                                Behavior on opacity { NumberAnimation {
                                    duration: Theme.fadeMs } } }
                            anchors.verticalCenter: parent.verticalCenter
                            MouseArea { id: swatchArea; anchors.fill: parent
                                        anchors.margins: -3; hoverEnabled: true
                                        onClicked: win.ink = swatch.modelData.hex }
                            Accessible.role: Accessible.RadioButton
                            Accessible.name: qsTr("%1 ink")
                                .arg(swatch.modelData.name)
                            Accessible.checked: win.ink === swatch.modelData.hex
                            Accessible.onPressAction:
                                win.ink = swatch.modelData.hex } } }
                Rectangle { visible: win.tool !== "crop"
                            width: 1; height: 22; color: Theme.separator
                            anchors.verticalCenter: parent.verticalCenter }
                GlassSegmented {
                    label: qsTr("Stroke width")
visible: win.tool !== "crop"
                    equalWidths: false
                    anchors.verticalCenter: parent.verticalCenter
                    value: String(win.strokeWidth)
                    options: [ { label: "2", value: "2" },
                               { label: "4", value: "4" },
                               { label: "8", value: "8" } ]
                    onChanged: function(v) { win.strokeWidth = parseInt(v) } }
                Rectangle { visible: win.tool !== "crop"
                            width: 1; height: 22; color: Theme.separator
                            anchors.verticalCenter: parent.verticalCenter }
                GlassIconButton { id: undoBtn; icon: "undo"
                                  label: qsTr("Undo"); toolTipAbove: true
                                  anchors.verticalCenter: parent.verticalCenter
                                  visible: win.strokes.length > 0
                                  onClicked: win.undoMark() }
                GlassIconButton { icon: "redo"; label: qsTr("Redo")
                                  toolTipAbove: true
                                  anchors.verticalCenter: parent.verticalCenter
                                  visible: win.redoStack.length > 0
                                  onClicked: win.redoMark() }
                GlassIconButton { icon: "trash"; label: qsTr("Clear Marks")
                                  toolTipAbove: true
                                  anchors.verticalCenter: parent.verticalCenter
                                  visible: win.strokes.length > 0
                                  onClicked: clearMarksDialog.open() }
            }
        }

        // ---- Recents ----
        Column { width: parent.width; spacing: 8
            Item { width: parent.width; height: 36
            Row { anchors.left: parent.left; spacing: 8
                  anchors.verticalCenter: parent.verticalCenter
                Text { textFormat: Text.PlainText; text: qsTr("Recent Captures"); color: Theme.text
                       font.family: Theme.font; font.pixelSize: Theme.title3
                       font.weight: Font.DemiBold
                       anchors.verticalCenter: parent.verticalCenter }
                GlassGroup { anchors.verticalCenter: parent.verticalCenter
                    GlassIconButton { icon: "refresh"
                        label: qsTr("Refresh recents")
                        onClicked: Shot.refreshRecents() } } }
            Row { anchors.right: parent.right; spacing: 8
                  anchors.verticalCenter: parent.verticalCenter
                GlassTextField { id: openField; width: 168
                                 height: Theme.fieldH
                                 placeholder: qsTr("Open an image…")
                                 anchors.verticalCenter: parent.verticalCenter
                                 onAccepted: Shot.openExisting(openField.text) }
                GlassGroup { anchors.verticalCenter: parent.verticalCenter
                    GlassIconButton { icon: "image"; label: qsTr("Open Image")
                                      enabled: openField.text.length > 0
                                      onClicked: Shot.openExisting(openField.text) } } }
            }
            Text { textFormat: Text.PlainText; visible: Shot.recents.length === 0
                   width: parent.width; wrapMode: Text.Wrap
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   text: qsTr("No captures in %1 yet.")
                             .arg(Shot.saveLocationLabel) }
            ListView { id: recentsList; width: parent.width
                       height: Shot.recents.length > 0
                               ? (win.height < 680 ? 92 : 124) : 0
                       visible: Shot.recents.length > 0
                       orientation: ListView.Horizontal; spacing: 12; clip: true
                       model: Shot.recents
                WheelHandler { acceptedDevices: PointerDevice.Mouse
                               | PointerDevice.TouchPad
                    onWheel: function(event) {
                        recentsList.contentX = Math.max(0, Math.min(
                            recentsList.contentWidth - recentsList.width,
                            recentsList.contentX - event.angleDelta.y
                                - event.angleDelta.x))
                        event.accepted = true } }
                delegate: Column { id: recent; required property var modelData
                    required property int index
                    width: 148; spacing: 4
                    Rectangle { id: recentCard
                                width: 148
                                height: win.height < 680 ? 56 : 82
                                radius: Theme.radiusMedia
                                color: Theme.grouped; clip: true
                                objectName: "localFocus"
                                activeFocusOnTab: true
                                Keys.onLeftPressed: win.focusRecent(recent.index - 1)
                                Keys.onRightPressed: win.focusRecent(recent.index + 1)
                                Keys.onPressed: function(event) {
                                    if (event.key === Qt.Key_Home) {
                                        win.focusRecent(0); event.accepted = true }
                                    else if (event.key === Qt.Key_End) {
                                        win.focusRecent(Shot.recents.length - 1)
                                        event.accepted = true } }
                                Keys.onDeletePressed: {
                                    trashRecentDialog.path = recent.modelData.path
                                    trashRecentDialog.open() }
                                Keys.onSpacePressed: Shot.openExisting(
                                    recent.modelData.path)
                                Keys.onReturnPressed: Shot.openExisting(
                                    recent.modelData.path)
                                Keys.onEnterPressed: Shot.openExisting(
                                    recent.modelData.path)
                                // Tabbing the strip walked focus
                                // past the ListView edge, clipped.
                                onActiveFocusChanged:
                                    if (recentCard.activeFocus)
                                        recentsList.positionViewAtIndex(
                                            recent.index,
                                            ListView.Contain)
                                Accessible.role: Accessible.ListItem
                                Accessible.name: recent.modelData.name + ", "
                                    + recent.modelData.path
                                Accessible.selected: Shot.lastFile
                                                    === recent.modelData.path
                                Accessible.onPressAction: Shot.openExisting(
                                    recent.modelData.path)
                                border.width: recentCard.activeFocus
                                              || Shot.lastFile
                                              === recent.modelData.path ? 2 : 1
                                border.color: recentCard.activeFocus
                                              ? Theme.focusRing
                                              : Shot.lastFile
                                              === recent.modelData.path
                                              ? Theme.text
                                              : recentArea.containsMouse
                                              ? Theme.muted : Theme.hairline
                                Behavior on border.color {
                                    ColorAnimation {
                                        duration: Theme.fadeMs } }
                                scale: recentArea.pressed
                                       && !Theme.reduceMotion
                                       ? Theme.pressScale : 1
                                Behavior on scale { NumberAnimation {
                                    duration: Theme.reduceMotion
                                              ? 0 : Theme.pressMs
                                    easing.type: Easing.OutCubic } }
                        Image { id: recentImg
                                anchors.fill: parent; anchors.margins: 1
                                fillMode: Image.PreserveAspectCrop
                                asynchronous: true
                                sourceSize.width: 640
                                source: Theme.fileUrl(recent.modelData.path) }
                        GlassIcon { anchors.centerIn: parent
                                visible: recentImg.status === Image.Error
                                name: "image"; width: 22; height: 22
                                color: Theme.muted }
                        // Ring above the thumbnail: the card
                        // border sits under the image, so the
                        // selected/focus state never showed.
                        Rectangle { anchors.fill: parent
                                radius: Theme.radiusMedia
                                color: "transparent"
                                border.width: recentCard.activeFocus
                                              || Shot.lastFile
                                              === recent.modelData.path ? 2 : 1
                                border.color: recentCard.activeFocus
                                              ? Theme.focusRing
                                              : Shot.lastFile
                                              === recent.modelData.path
                                              ? Theme.text
                                              : recentArea.containsMouse
                                              ? Theme.muted : Theme.hairline
                                Behavior on border.color {
                                    ColorAnimation {
                                        duration: Theme.fadeMs } } }
                        MouseArea { id: recentArea; anchors.fill: parent
                                    hoverEnabled: true
                                    acceptedButtons: Qt.LeftButton
                                                     | Qt.RightButton
                                                     | Qt.MiddleButton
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
                    Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideMiddle
                           text: recent.modelData.name; color: Theme.text
                           font.family: Theme.font
                           font.pixelSize: Theme.subhead }
                    Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideRight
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
    Shortcut { sequence: "Ctrl+Z"; enabled: !win.textInputFocused()
               onActivated: win.undoMark() }
    Shortcut { sequence: "Ctrl+Shift+Z"; enabled: !win.textInputFocused()
               onActivated: win.redoMark() }
    Shortcut { sequence: "Ctrl+O"; enabled: !win.captureOverlay
               onActivated: { if (openField.children.length > 0)
                                  openField.children[0].forceActiveFocus()
                              else openField.forceActiveFocus() } }
    Shortcut { sequence: "Escape"
               enabled: !win.captureOverlay && !optionsPopover.shown
                        && win.textDraft === null && win.tool !== "crop"
               onActivated: { if (win.currentStroke) {
                                  win.currentStroke = null; win.redraw() }
                              else win.contentItem.forceActiveFocus() } }
    Shortcut { sequence: "Ctrl+S"
               enabled: Shot.lastFile.length > 0 && win.strokes.length > 0
               onActivated: win.saveAnnotated(false) }
    Shortcut { sequence: "Ctrl+C"
               enabled: win.imageReady && win.textDraft === null
                        && !win.textInputFocused()
               onActivated: win.copyCurrent() }
    Shortcut { sequence: "Ctrl+1"; enabled: win.captureOverlay
               onActivated: win.mode = "full" }
    Shortcut { sequence: "Ctrl+2"; enabled: win.captureOverlay
               onActivated: win.mode = "monitor" }
    Shortcut { sequence: "Ctrl+3"; enabled: win.captureOverlay
               onActivated: win.mode = "window" }
    Shortcut { sequence: "Ctrl+4"; enabled: win.captureOverlay
               onActivated: win.mode = "cursor" }
    Shortcut { sequence: "Ctrl+5"; enabled: win.captureOverlay
               onActivated: win.mode = "region" }
    Shortcut { sequence: "Return"
               enabled: !Shot.busy && Shot.available
                        && win.textDraft === null && openField.text.length === 0
                        && win.tool !== "crop" && !optionsPopover.shown
                        && !win.captureOverlay && win.focusIsBare()
               onActivated: win.openOverlay(false) }
    // Keypad Enter is a distinct key from Return in Qt.
    Shortcut { sequence: "Enter"
               enabled: !Shot.busy && Shot.available
                        && win.textDraft === null && openField.text.length === 0
                        && win.tool !== "crop" && !optionsPopover.shown
                        && !win.captureOverlay && win.focusIsBare()
               onActivated: win.openOverlay(false) }

    // ---- Capture overlay (Spectacle grammar, Vision design) ----
    // Fullscreen + transparent body: the real screen stays visible
    // under a fading dim, the pill slides up (Spectacle's entrance),
    // Esc cancels. No fake in-window selection: Capture hides this
    // window and spectacle's selector does the drag/hover pick.
    Item { id: overlay; anchors.fill: parent; z: 50000
           visible: win.captureOverlay
           focus: visible
           Accessible.role: Accessible.Grouping
           Accessible.name: qsTr("Capture overlay")
           Keys.onEscapePressed: optionsPopover.shown
                                 ? optionsPopover.close() : win.closeOverlay()
           Keys.onReturnPressed: if (!Shot.busy && Shot.available
                                     && !optionsPopover.shown)
                                     win.startCapture()
           Keys.onEnterPressed: if (!Shot.busy && Shot.available
                                    && !optionsPopover.shown)
                                    win.startCapture()
        // Entrance driver: 0 -> 1 when the overlay opens.
        property real anim: 0
        onVisibleChanged: if (visible) { overlay.anim = 0
                                         overlayAnim.restart()
                                         overlay.forceActiveFocus() }
        NumberAnimation { id: overlayAnim; target: overlay
            property: "anim"; from: 0; to: 1
            duration: Theme.reduceMotion ? 0 : 260
            easing.type: Easing.OutCubic }
        Rectangle { anchors.fill: parent
                    color: Qt.rgba(0, 0, 0, 0.38 * overlay.anim) }
        // Clicking the dimmed screen does nothing (Spectacle keeps
        // its toolbar until Capture/Esc); crosshair in region mode
        // signals the drag that follows Capture.
        MouseArea { anchors.fill: parent
                    cursorShape: Qt.ArrowCursor
                    acceptedButtons: Qt.LeftButton | Qt.RightButton
                    onClicked: function(mouse) {
                        if (mouse.button === Qt.RightButton) win.closeOverlay()
                        else overlay.forceActiveFocus() } }
        // Mode hint above the pill, crossfades on mode change.
        Rectangle { anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: pill.top; anchors.bottomMargin: 14
                    width: Math.min(hintText.implicitWidth + 28,
                                    parent.width - 32); height: 32
                    radius: 16; opacity: overlay.anim
                    color: Theme.sidebarGlass
                    border.color: Theme.hairline; border.width: 1
            Text { textFormat: Text.PlainText; id: hintText; anchors.centerIn: parent
                   width: parent.width - 28; elide: Text.ElideRight
                   horizontalAlignment: Text.AlignHCenter
                   Accessible.role: Accessible.StaticText
                   Accessible.name: win.modeHint()
                   text: win.modeHint()
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.callout
                   onTextChanged: hintFade.restart()
                   NumberAnimation { id: hintFade; target: hintText
                       property: "opacity"; from: 0.25; to: 1
                       duration: Theme.reduceMotion ? 0 : Theme.fadeMs
                       easing.type: Easing.OutCubic } } }
        // Floating capture pill, bottom-centre, slides up on open.
        Rectangle { id: pill
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: 36 - 28 * (1 - overlay.anim)
                    opacity: overlay.anim
                    width: pillRow.implicitWidth + 24; height: 56
                    radius: 28
                    scale: Math.min(1, (parent.width - 24)
                                    / Math.max(1, width))
                    transformOrigin: Item.Bottom
                    color: Theme.sidebarGlass
                    border.color: Theme.hairline; border.width: 1
            Row { id: pillRow; anchors.centerIn: parent; spacing: 10
                GlassGroup { anchors.verticalCenter: parent.verticalCenter
                    GlassIconButton { icon: "x"; label: qsTr("Cancel capture")
                        onClicked: win.closeOverlay() }
                    GlassIconButton { icon: "folder"
                        label: qsTr("Open Screenshot window")
                        onClicked: win.showMarkupWindow() } }
                GlassSegmented {
                    label: qsTr("Capture mode")
anchors.verticalCenter: parent.verticalCenter
                    equalWidths: false
                    value: win.mode
                    options: [ { label: qsTr("Full Screen"), value: "full" },
                               { label: qsTr("Monitor"), value: "monitor" },
                               { label: qsTr("Window"), value: "window" },
                               { label: qsTr("Cursor"), value: "cursor" },
                               { label: qsTr("Region"), value: "region" } ]
                    onChanged: function(v) { win.mode = v } }
                GlassButton { id: overlayOptionsBtn
                              anchors.verticalCenter: parent.verticalCenter
                              label: qsTr("Options ⌄")
                              onClicked: optionsPopover.shown
                                         ? optionsPopover.close()
                                         : optionsPopover.openAt(overlayOptionsBtn) }
                GlassButton { anchors.verticalCenter: parent.verticalCenter
                              label: qsTr("Capture"); primary: true
                              enabled: !Shot.busy && Shot.available
                              onClicked: win.startCapture() } } }
    }

    // ---- Options popover (macOS Screenshot Options grammar) ----
    FolderDialog { id: customFolderDialog
        title: qsTr("Choose a folder for screenshots")
        onAccepted: Shot.setCustomSaveFolder(selectedFolder) }
    // Height from content: a custom save folder adds a location
    // row, and the old fixed 368 clipped the note under it.
    GlassPopover { id: optionsPopover; panelWidth: 308
        // Spectacle option set is tall: cap at the window and
        // scroll inside instead of clipping the last toggles.
        panelHeight: Math.min(optionsCol.implicitHeight + 28,
                              Math.max(320, win.height - 24))
        Flickable { anchors.fill: parent; clip: true
                    contentWidth: width
                    contentHeight: optionsCol.implicitHeight
                    boundsBehavior: Flickable.StopAtBounds
        Column { id: optionsCol; width: parent.width; spacing: 4
            Text { textFormat: Text.PlainText; text: qsTr("Save to"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold }
            Repeater { model: Shot.locations
                delegate: Rectangle { id: locRow
                    required property var modelData
                    width: parent.width; height: 34; radius: Theme.radiusRow
                    objectName: "localFocus"
                    activeFocusOnTab: true
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: locRow.modelData.label
                    Accessible.checked: locRow.modelData.checked
                    Keys.onUpPressed: win.focusSibling(locRow, -1)
                    Keys.onDownPressed: win.focusSibling(locRow, 1)
                    Keys.onSpacePressed: Shot.setSaveLocation(locRow.modelData.key)
                    Keys.onReturnPressed: Shot.setSaveLocation(locRow.modelData.key)
                    Keys.onEnterPressed: Shot.setSaveLocation(locRow.modelData.key)
                    Accessible.onPressAction:
                        Shot.setSaveLocation(locRow.modelData.key)
                    border.width: locRow.activeFocus ? 1 : 0
                    border.color: Theme.focusRing
                    color: locArea.pressed ? Theme.selection
                         : locArea.containsMouse ? Theme.hover
                                                 : "transparent"
                    Behavior on color { ColorAnimation {
                        duration: Theme.fadeMs } }
                    GlassIcon { visible: locRow.modelData.checked
                           anchors.left: parent.left; anchors.leftMargin: 10
                           anchors.verticalCenter: parent.verticalCenter
                           name: "check"; width: 14; height: 14
                           color: Theme.accentText }
                    Text { textFormat: Text.PlainText; id: locLabel
                           anchors.left: parent.left; anchors.leftMargin: 30
                           anchors.right: parent.right
                           anchors.rightMargin: 8
                           elide: Text.ElideRight
                           anchors.verticalCenter: parent.verticalCenter
                           text: locRow.modelData.label; color: Theme.text
                           font.family: Theme.font
                           font.pixelSize: Theme.callout }
                    MouseArea { id: locArea; anchors.fill: parent
                                hoverEnabled: true
                                onClicked: Shot.setSaveLocation(
                                    locRow.modelData.key) } } }
            Rectangle { id: otherFolderRow
                width: parent.width; height: 34; radius: Theme.radiusRow
                objectName: "localFocus"
                activeFocusOnTab: true
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Other Folder…")
                Keys.onSpacePressed: otherFolderRow.pick()
                Keys.onReturnPressed: otherFolderRow.pick()
                Keys.onEnterPressed: otherFolderRow.pick()
                function pick() { optionsPopover.close()
                                  customFolderDialog.open() }
                Accessible.onPressAction: otherFolderRow.pick()
                border.width: otherFolderRow.activeFocus ? 1 : 0
                border.color: Theme.focusRing
                color: otherArea.pressed ? Theme.selection
                     : otherArea.containsMouse ? Theme.hover
                                               : "transparent"
                Behavior on color { ColorAnimation {
                    duration: Theme.fadeMs } }
                Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 30
                       anchors.right: otherDir.left
                       anchors.rightMargin: 8
                       elide: Text.ElideRight
                       anchors.verticalCenter: parent.verticalCenter
                       text: qsTr("Other Folder…"); color: Theme.text
                       font.family: Theme.font
                       font.pixelSize: Theme.callout }
                Text { textFormat: Text.PlainText; id: otherDir
                       anchors.right: parent.right; anchors.rightMargin: 8
                       anchors.verticalCenter: parent.verticalCenter
                       width: Math.min(implicitWidth, 150)
                       elide: Text.ElideLeft
                       horizontalAlignment: Text.AlignRight
                       text: Shot.customDirLabel; color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.subhead }
                MouseArea { id: otherArea; anchors.fill: parent
                            hoverEnabled: true
                            onClicked: otherFolderRow.pick() } }
            Rectangle { width: parent.width; height: 1
                        color: Theme.separator }
            Text { visible: !Shot.onClick
                   textFormat: Text.PlainText
                   text: qsTr("Timer"); color: Theme.muted
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   font.weight: Font.DemiBold }
            Repeater { model: [ { label: qsTr("None"), value: 0 },
                                { label: qsTr("3 Seconds"), value: 3 },
                                { label: qsTr("5 Seconds"), value: 5 },
                                { label: qsTr("10 Seconds"), value: 10 } ]
                delegate: Rectangle { id: timerRow
                    visible: !Shot.onClick
                    required property var modelData
                    width: parent.width; height: 34; radius: Theme.radiusRow
                    objectName: "localFocus"; activeFocusOnTab: true
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: timerRow.modelData.label
                    Accessible.checked: win.delay === timerRow.modelData.value
                    Keys.onUpPressed: win.focusSibling(timerRow, -1)
                    Keys.onDownPressed: win.focusSibling(timerRow, 1)
                    Keys.onSpacePressed: win.delay = timerRow.modelData.value
                    Keys.onReturnPressed: win.delay = timerRow.modelData.value
                    Accessible.onPressAction: win.delay = timerRow.modelData.value
                    border.width: timerRow.activeFocus ? 1 : 0
                    border.color: Theme.focusRing
                    color: timerArea.pressed ? Theme.selection
                         : timerArea.containsMouse ? Theme.hover : "transparent"
                    GlassIcon { visible: win.delay === timerRow.modelData.value
                           anchors.left: parent.left; anchors.leftMargin: 10
                           anchors.verticalCenter: parent.verticalCenter
                           name: "check"; width: 14; height: 14
                           color: Theme.accentText }
                    Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 30
                           anchors.verticalCenter: parent.verticalCenter
                           text: timerRow.modelData.label; color: Theme.text
                           font.family: Theme.font
                           font.pixelSize: Theme.callout }
                    MouseArea { id: timerArea; anchors.fill: parent
                                hoverEnabled: true
                                onClicked: win.delay = timerRow.modelData.value } } }
            Rectangle { width: parent.width; height: 1
                        color: Theme.separator }
            Item { width: parent.width; height: 38
                Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 8
                       anchors.verticalCenter: parent.verticalCenter
                       text: qsTr("Include Mouse Pointer")
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: Theme.callout }
                GlassToggle { anchors.right: parent.right
                              anchors.rightMargin: 4
                              anchors.verticalCenter: parent.verticalCenter
                              label: qsTr("Include Mouse Pointer")
                              on: Shot.includePointer
                              onToggled: v => Shot.setIncludePointer(v) } }
            Item { width: parent.width; height: 38
                Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 8
                       anchors.verticalCenter: parent.verticalCenter
                       text: qsTr("Copy after capture")
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: Theme.callout }
                GlassToggle { anchors.right: parent.right
                              anchors.rightMargin: 4
                              anchors.verticalCenter: parent.verticalCenter
                              label: qsTr("Copy after capture")
                              on: Shot.copyAfter
                              onToggled: v => Shot.setCopyAfter(v) } }
            Item { width: parent.width; height: 38
                Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 8
                       anchors.verticalCenter: parent.verticalCenter
                       text: qsTr("Wait for a Click")
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: Theme.callout }
                GlassToggle { anchors.right: parent.right
                              anchors.rightMargin: 4
                              anchors.verticalCenter: parent.verticalCenter
                              label: qsTr("Wait for a Click")
                              on: Shot.onClick
                              onToggled: v => Shot.setOnClick(v) } }
            Item { width: parent.width; height: 38
                   visible: win.mode === "window" || win.mode === "cursor"
                Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 8
                       anchors.verticalCenter: parent.verticalCenter
                       text: qsTr("Include Window Decorations")
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: Theme.callout }
                GlassToggle { anchors.right: parent.right
                              anchors.rightMargin: 4
                              anchors.verticalCenter: parent.verticalCenter
                              label: qsTr("Include Window Decorations")
                              on: Shot.includeDecorations
                              onToggled: v => Shot.setIncludeDecorations(v) } }
            Item { width: parent.width; height: 38
                   visible: win.mode === "window" || win.mode === "cursor"
                Text { textFormat: Text.PlainText; anchors.left: parent.left; anchors.leftMargin: 8
                       anchors.verticalCenter: parent.verticalCenter
                       text: qsTr("Include Pop-up Parents")
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: Theme.callout }
                GlassToggle { anchors.right: parent.right
                              anchors.rightMargin: 4
                              anchors.verticalCenter: parent.verticalCenter
                              label: qsTr("Include Pop-up Parents")
                              on: Shot.includePopupParents
                              onToggled: v => Shot.setIncludePopupParents(v) } }
            Text { textFormat: Text.PlainText; width: parent.width; wrapMode: Text.Wrap
                   leftPadding: 8; rightPadding: 8
                   color: Theme.muted; font.family: Theme.font
                   font.pixelSize: Theme.subhead
                   text: Shot.available
                         ? qsTr("Annotated copies stay beside their source image.")
                         : qsTr("Capture is unavailable on this system.") }
        } }
    }
    // Thumbnail preview of the just-saved capture (Mac grammar):
    // slides up bottom-right, click dismisses, auto-hides.
    Rectangle { id: thumbCard; z: 60000
                visible: opacity > 0.01
                opacity: win.thumbVisible && !win.captureOverlay ? 1 : 0
                Behavior on opacity { NumberAnimation {
                    duration: Theme.reduceMotion ? 0 : 220
                    easing.type: Easing.OutCubic } }
                anchors.right: parent.right; anchors.rightMargin: 20
                anchors.bottom: parent.bottom
                anchors.bottomMargin: win.thumbVisible ? 58 : 34
                Behavior on anchors.bottomMargin { NumberAnimation {
                    duration: Theme.reduceMotion ? 0 : 260
                    easing.type: Easing.OutCubic } }
                width: 196; height: 138; radius: 14
                color: Theme.sidebarGlass
                objectName: "localFocus"; activeFocusOnTab: visible
                Accessible.role: Accessible.Button
                Accessible.name: qsTr("Dismiss preview of %1").arg(Shot.lastName)
                Keys.onSpacePressed: win.thumbVisible = false
                Keys.onReturnPressed: win.thumbVisible = false
                Accessible.onPressAction: win.thumbVisible = false
                border.color: Theme.hairline; border.width: 1
        Column { anchors.fill: parent; anchors.margins: 8; spacing: 6
            Image { width: parent.width; height: 96
                    fillMode: Image.PreserveAspectCrop
                    source: Theme.fileUrl(Shot.lastFile)
                    asynchronous: true }
            Text { textFormat: Text.PlainText; width: parent.width; elide: Text.ElideMiddle
                   text: Shot.lastName; color: Theme.text
                   font.family: Theme.font; font.pixelSize: Theme.subhead } }
        MouseArea { anchors.fill: parent
                    onClicked: win.thumbVisible = false } }
    Item { visible: !win.captureOverlay
           anchors.left: parent.left; anchors.right: parent.right
           anchors.bottom: parent.bottom; height: 44
        Rectangle { anchors.top: parent.top; anchors.left: parent.left
                    anchors.leftMargin: 20; anchors.right: parent.right
                    anchors.rightMargin: 20; height: 1; color: Theme.separator }
        Rectangle { id: statusDot
               anchors.left: parent.left; anchors.leftMargin: 20
               anchors.verticalCenter: parent.verticalCenter
               width: 7; height: 7; radius: 3.5
               color: Shot.isError ? Theme.dangerFill : "#46b96a"
               border.width: 1; border.color: Theme.hairline
               Behavior on color { ColorAnimation { duration: Theme.fadeMs } } }
        Text { textFormat: Text.PlainText; anchors.left: statusDot.right; anchors.leftMargin: 8
               anchors.right: parent.right; anchors.rightMargin: 20
               anchors.verticalCenter: parent.verticalCenter
               elide: Text.ElideRight; text: Shot.status
               Accessible.role: Accessible.AlertMessage
               Accessible.name: Shot.status
               color: Shot.isError ? Theme.dangerText : Theme.muted
               font.family: Theme.font; font.pixelSize: Theme.callout } }
}
