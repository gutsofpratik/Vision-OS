import QtQuick
import QtQuick.Window
import QtMultimedia as MM // aliased: its Camera type must not shadow the GlassCamera singleton
import GlassUI
import GlassCamera
// Camera — full-bleed stage, floating glass control capsule, no side
// slab. Devices are probed with V4L2 (name/driver/formats are the
// kernel's words) and merged with QtMultimedia's camera list; live
// preview is a real QCamera -> CaptureSession -> VideoOutput feed,
// and the shutter captures through QImageCapture into ~/Pictures,
// falling back to a direct V4L2 stream when Qt has no usable camera
// for the selected node. Video mode records through QMediaRecorder
// on the same session (microphone when one exists, honestly
// video-only otherwise; it needs the live preview -- the V4L2
// fallback is stills only; the container is a panel choice
// among what this system can encode). Recorded videos play back
// in the viewer (MediaPlayer below: play/pause, seek, skip,
// mute, loop, rate; Open in Default Player stays as fallback).
// Trim/export cuts the viewed video to a new "… Trim" file
// beside it via ffmpeg (lossless keyframe copy or accurate
// re-encode, stated in the row; no ffmpeg = stated refusal),
// and Effect export writes the whole video with Mono/Sepia/
// Vivid baked in as a new "… Mono" (etc.) file, re-encoded
// and stated as such; the recording itself stays unfiltered.
// No camera / no preview match leaves
// the stage dark with the reason on it instead of a fake
// viewfinder.
GlassWindow {
    id: win
    // True when no control holds keyboard focus (root item / no
    // Accessible role), so bare-key shortcuts may fire; a focused
    // button/field/segmented owns Space/Return/arrows instead
    // (Shortcut otherwise wins over the focused item's Keys).
    function focusIsBare() { return win.roleOf(win.activeFocusItem)
                                    === Accessible.NoRole }
    // F10 (batch912): mirror chrome in RTL locales like macOS.
    LayoutMirroring.enabled: Qt.application.layoutDirection
                             === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    // F3/F5: AT announcement sink (AlertMessage, countdown pattern).
    property string announceText: ""
    function announce(msg) { win.announceText = msg }
    // F2: closing a surface must not strand focus inside it.
    function closePanel() {
        win.panelOpen = false
        gearBtn.forceActiveFocus()
    }
    function closeViewer() {
        win.viewing = null
        if (Camera.recentPhotos.length > 0)
            lastThumb.forceActiveFocus()
        else if (win.device) shutter.forceActiveFocus()
        else gearBtn.forceActiveFocus()
    }
    // Tabbing through the settings panel used to walk focus below
    // the Flickable fold, clipped and invisible; reveal it.
    onActiveFocusItemChanged: {
        if (!win.panelOpen || !win.activeFocusItem) return
        var item = win.activeFocusItem, inside = false
        for (var n = item; n; n = n.parent)
            if (n === panelCol) { inside = true; break }
        if (!inside) return
        var y = item.mapToItem(panelCol, 0, 0).y
        if (y < panelFlick.contentY)
            panelFlick.contentY = Math.max(0, y - 8)
        else if (y + item.height
                 > panelFlick.contentY + panelFlick.height)
            panelFlick.contentY = y + item.height
                                  - panelFlick.height + 8
    }
    function roleOf(item: Item): int {
        // qmllint disable plugin
        return item ? item.Accessible.role : Accessible.NoRole
        // qmllint enable plugin
    }
    width: 1120; height: 760; minimumWidth: 760; minimumHeight: 540; visible: true; title: qsTr("Camera")
    color: "transparent"
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.increaseContrast = Prefs.increaseContrast
        Theme.reduceMotion = Prefs.reduceMotion
        win.pickDefaultDevice()
        var parts = win.resolution.split("x")
        Camera.setRequestedResolution(parseInt(parts[0]),
                                      parseInt(parts[1]))
    }

    property string selectedDevice: "" // /dev/videoN, "" = Qt-only device
    property string selectedQtId: ""   // matched QCameraDevice id
    property string mode: "photo"      // photo | video
    property int timerSeconds: 0       // 0 | 3 | 10
    property int countdown: 0
    property bool showGrid: false
    property bool panelOpen: false
    property var viewing: null         // recent photo map or null
    property var menuItem: null        // recent card for context menu
    function openRecentMenu(item, anchor) {
        win.menuItem = item
        var pt = anchor.mapToItem(null, anchor.width / 2,
                                  anchor.height / 2)
        recentMenu.openAt(pt.x, pt.y)
    }
    // Viewer volume 0..1 + mute live in the backend and
    // persist across launches (level slider + Up/Down keys;
    // mute is separate, so unmuting returns to the chosen
    // level, and raising the level unmutes).
    function setViewerVolume(v) { Camera.setViewerVolume(v) }
    property bool viewerLoop: false
    property real viewerRate: 1
    property string viewerError: ""
    readonly property bool viewingVideo: win.viewing !== null
                                         && win.viewing.kind === "video"
    function syncViewerPlayer() {
        win.viewerError = ""
        if (win.viewingVideo) {
            var url = Camera.fileUrl(win.viewing.path)
            if (String(viewerPlayer.source) !== url) {
                viewerPlayer.stop()
                viewerPlayer.source = url
            }
            // Autoplay on open -- but not into a live recording
            // (the microphone would hear the playback).
            if (!Camera.recording) viewerPlayer.play()
        } else {
            viewerPlayer.stop()
            viewerPlayer.source = ""
        }
    }
    function toggleViewerPlayback() {
        if (!win.viewingVideo) return
        if (Camera.playbackEnded(viewerPlayer.position,
                                 viewerPlayer.duration)
                && viewerPlayer.playbackState
                   !== MM.MediaPlayer.PlayingState) {
            viewerPlayer.position = 0
            viewerPlayer.play()
        } else if (viewerPlayer.playbackState
                   === MM.MediaPlayer.PlayingState) {
            viewerPlayer.pause()
        } else {
            viewerPlayer.play()
        }
    }
    // Trim in/out points for the viewed video (ms; end 0 =
    // the whole rest). Reset per file; the backend trim.h
    // rules keep the range valid when a point is set.
    property int trimStartMs: 0
    property int trimEndMs: 0
    property string trimMode: "copy"   // copy | accurate
    property string videoEffect: "mono" // mono | sepia | vivid
    // Last export's status (trim or effect), shown in its row.
    property string trimNote: ""
    property bool wasExportActive: false
    function effectiveTrimEnd() {
        return win.trimEndMs > 0 ? win.trimEndMs
                                 : viewerPlayer.duration
    }
    function setTrimStart() {
        var r = Camera.trimWithStart(win.trimStartMs,
                                     win.effectiveTrimEnd(),
                                     viewerPlayer.position,
                                     viewerPlayer.duration)
        win.trimStartMs = r[0]; win.trimEndMs = r[1]
    }
    function setTrimEnd() {
        var r = Camera.trimWithEnd(win.trimStartMs,
                                   win.effectiveTrimEnd(),
                                   viewerPlayer.position,
                                   viewerPlayer.duration)
        win.trimStartMs = r[0]; win.trimEndMs = r[1]
    }
    function skipViewer(deltaMs) {
        if (!win.viewingVideo) return
        viewerPlayer.position = Camera.skipPlaybackTarget(
            viewerPlayer.position, deltaMs, viewerPlayer.duration)
    }
    onViewingChanged: {
        win.trimStartMs = 0; win.trimEndMs = 0; win.trimNote = ""
        // The capture effect, when one is chosen, is the
        // natural starting point for the video export too.
        if (win.effect) win.videoEffect = win.effect
        win.syncViewerPlayer()
    }
    property string resolution: "1280x720"
    property string saveFormat: "jpg"
    property bool mirror: false
    property int burstCount: 1       // 1 = single photo | 5 | 10 | 20
    property int burstIntervalMs: 0  // 0 fastest | 500..10000 ladder
    property string effect: ""       // "" | mono | sepia | vivid
    function captureNow() {
        if (win.mode === "video") {
            Camera.startRecording()
            return
        }
        var parts = win.resolution.split("x")
        if (win.burstCount > 1)
            Camera.captureBurst(win.selectedDevice, win.burstCount,
                                parseInt(parts[0]), parseInt(parts[1]),
                                win.mirror, win.saveFormat, win.effect,
                                win.burstIntervalMs)
        else
            Camera.captureStill(win.selectedDevice, parseInt(parts[0]),
                                parseInt(parts[1]), win.mirror,
                                win.saveFormat, win.effect)
    }
    function cancelCountdown() {
        countdownTimer.stop(); win.countdown = 0
    }
    // Horizontal shift keeping a centred stage control clear of the
    // 300px settings panel (right margin 20, 12px breathing): without
    // it the panel covers the capsule's right end even at full width.
    function stageShift(itemWidth) {
        if (!win.panelOpen) return 0
        // Keep clear of the panel, but never past the left edge:
        // at the 760 minimum the 560 capsule cannot fit beside the
        // 300 panel, and the unclamped shift put its left third
        // (last-capture thumb, timer) offscreen. The panel then
        // overlaps the capsule's right end instead.
        return Math.max(20 + itemWidth / 2 - win.width / 2,
            Math.min(0, win.width - 332 - (win.width / 2 + itemWidth / 2)))
    }
    readonly property int viewingIndex: {
        if (!win.viewing) return -1
        var list = Camera.recentPhotos
        for (var i = 0; i < list.length; i++)
            if (list[i].path === win.viewing.path) return i
        return -1
    }
    function stepViewing(dir) {
        // F8: clamp at the ends (no silent wrap); chevrons
        // disable there and the position is announced.
        var list = Camera.recentPhotos
        var at = win.viewingIndex
        if (at < 0) return
        var next = Math.max(0, Math.min(list.length - 1, at + dir))
        if (next === at) return
        win.viewing = list[next]
        win.announce(qsTr("%1 of %2").arg(next + 1)
                                     .arg(list.length))
    }

    readonly property var device: {
        var list = Camera.deviceDetails
        for (var i = 0; i < list.length; i++) {
            if (win.selectedQtId && list[i].qtId === win.selectedQtId)
                return list[i]
            if (!win.selectedQtId && win.selectedDevice
                    && list[i].path === win.selectedDevice)
                return list[i]
        }
        return null
    }
    function setMode(m) {
        // Leaving Video mid-recording would strand the file;
        // stop first, then switch.
        if (Camera.recording && m !== "video") return
        win.mode = m
    }
    function chooseDevice(entry) {
        win.selectedDevice = entry ? entry.path : ""
        win.selectedQtId = entry ? entry.qtId : ""
        Camera.selectDevice(win.selectedDevice, win.selectedQtId)
    }
    readonly property bool canCapture: !!win.device && win.device.capture
                                       && !Camera.capturing
                                       && win.countdown === 0
    // A capture-capable V4L2 node with neither MJPG nor YUYV and no
    // QtMultimedia match cannot capture in this build (the V4L2
    // stream refuses it verbatim); the stage must say so instead of
    // "Camera ready" over green label-matched chips (batch774 F1).
    readonly property bool deviceUsable: !!win.device
        && (!win.device.capture || !!win.device.qtId
            || !!win.device.captureFormat)
    // One labelled home for format capability: the Devices detail
    // in the panel. Capped with +N, empty stated, chosen format
    // marked in words (never colour-only) -- batch774 F1/F3-F5/F8.
    function formatSummary(dev) {
        if (!dev) return ""
        var list = dev.formats || []
        if (list.length === 0)
            return dev.formatsAreResolutions
                ? qsTr("No resolutions reported")
                : qsTr("No formats reported")
        var shown = list.slice(0, 12).map(function(f) {
            return f === dev.captureFormat
                ? qsTr("%1 (used for capture)").arg(f) : f
        })
        var text = (dev.formatsAreResolutions
                        ? qsTr("Resolutions: %1")
                        : qsTr("Formats: %1")).arg(shown.join(", "))
        if (list.length > shown.length)
            text += qsTr(", +%1 more").arg(list.length - shown.length)
        return text
    }
    // The shutter stays live while recording (it stops), and in
    // Video mode without a preview it stays live too so the
    // backend can say why recording cannot start.
    readonly property bool shutterLive: win.canCapture
                                        || Camera.recording
    function pickDefaultDevice() {
        var list = Camera.deviceDetails
        // Keep the user's chosen device across refreshes; re-selecting
        // is a no-op while it previews and a retry when it does not.
        if (win.device) {
            Camera.selectDevice(win.selectedDevice, win.selectedQtId)
            return
        }
        for (var i = 0; i < list.length; i++)
            if (list[i].capture) { win.chooseDevice(list[i]); return }
        win.chooseDevice(list.length > 0 ? list[0] : null)
    }
    function shoot() {
        if (Camera.recording) { Camera.stopRecording(); return }
        if (!win.canCapture) return
        if (win.timerSeconds > 0) {
            win.countdown = win.timerSeconds
            countdownTimer.start()
        } else {
            win.captureNow()
        }
    }
    Timer {
        id: countdownTimer
        interval: 1000; repeat: true
        onTriggered: {
            win.countdown--
            if (win.countdown <= 0) {
                countdownTimer.stop()
                win.captureNow()
            }
        }
    }
    property string seenCapture: ""
    Connections {
        target: Camera
        function onChanged() {
            if (Camera.recording
                    && viewerPlayer.playbackState
                       === MM.MediaPlayer.PlayingState)
                viewerPlayer.pause()
            if (win.wasExportActive && !Camera.exportActive)
                win.trimNote = Camera.status
            win.wasExportActive = Camera.exportActive
            if (!win.device) win.pickDefaultDevice()
            if (Camera.lastCapture.length > 0
                    && Camera.lastCapture !== win.seenCapture) {
                win.seenCapture = Camera.lastCapture
                if (!Camera.burstActive) flashAnim.restart()
            }
        }
    }

    // Segmented for the always-dark stage: GlassSegmented's
    // light track/labels vanish on the black capsule (timer
    // 3s/10s and Video were invisible). White selected pill,
    // white unselected labels, one ink rule. batch842
    // (Testing batch839 F1-F8): same grammar as GlassSegmented
    // -- one Tab stop, arrows/Home/End, focus ring, AT press,
    // whole-track hover/drag-scrub, springing equal-width pill,
    // solidGlass/glassAlpha aware, legible disabled, eliding
    // labels, same-value guard.
    component DarkSeg: Rectangle {
        id: dseg
        property var options: []
        property string label: ""
        property string value: ""
        property string toolTip: ""
        HoverHandler { id: dsegHover }
        GlassTooltip { text: dseg.toolTip
                       shown: dsegHover.hovered }
        Accessible.role: Accessible.Grouping
        Accessible.name: label
        signal changed(string value)
        readonly property int _index: {
            for (var i = 0; i < dseg.options.length; i++)
                if (dseg.options[i].value === dseg.value) return i
            return -1
        }
        property real _cellW: 64
        property int _hoverIndex: -1
        property int _dragIndex: -1
        function _syncCellW() {
            var w = 44
            for (var i = 0; i < dsegRepeater.count; i++) {
                var it = dsegRepeater.itemAt(i)
                if (it) w = Math.max(w, it.implicitCellW)
            }
            dseg._cellW = Math.min(120, w)
        }
        function _select(index) {
            if (!dseg.enabled || index < 0
                    || index >= dseg.options.length) return
            var v = dseg.options[index].value
            if (v === dseg.value) return
            dseg.changed(v)
        }
        function _step(dir) {
            if (dseg.options.length === 0) return
            if (dseg._index < 0)
                dseg._select(dir > 0 ? 0 : dseg.options.length - 1)
            else
                dseg._select(Math.max(0, Math.min(
                    dseg.options.length - 1, dseg._index + dir)))
        }
        function _indexAt(mx) {
            if (dseg._cellW <= 0) return -1
            var idx = Math.floor((mx - 4) / dseg._cellW)
            return idx >= 0 && idx < dseg.options.length ? idx : -1
        }
        onOptionsChanged: Qt.callLater(dseg._syncCellW)
        Component.onCompleted: Qt.callLater(dseg._syncCellW)
        width: Math.max(8, dseg.options.length * dseg._cellW + 8)
        height: 32; radius: 16
        implicitWidth: width; implicitHeight: 32
        // batch912 whole-surface: track/pill/label follow Theme
        // (842 grammar kept); capsule slab is light in light mode.
        color: Theme.dark
               ? (Theme.solidGlass ? Qt.rgba(1, 1, 1, 0.22)
                  : Qt.rgba(1, 1, 1, 0.08 + Theme.glassAlpha * 0.12))
               : (Theme.solidGlass ? Qt.rgba(0, 0, 0, 0.10)
                  : Qt.rgba(0, 0, 0, 0.04 + Theme.glassAlpha * 0.06))
        border.color: Theme.increaseContrast
                      ? (Theme.dark ? Qt.rgba(1, 1, 1, 0.65)
                                    : Qt.rgba(0, 0, 0, 0.45))
                      : Theme.hairline
        border.width: 1
        activeFocusOnTab: dseg.enabled && dseg.options.length > 0
        onActiveFocusChanged: if (dseg.activeFocus)
                                  Theme.noteFocusArrival()
        Keys.onPressed: event => {
            Theme.noteKeyboard()
            if (event.key === Qt.Key_Left || event.key === Qt.Key_Up)
                dseg._step(-1)
            else if (event.key === Qt.Key_Right
                     || event.key === Qt.Key_Down)
                dseg._step(1)
            else if (event.key === Qt.Key_Home)
                dseg._select(0)
            else if (event.key === Qt.Key_End)
                dseg._select(dseg.options.length - 1)
            else
                return
            event.accepted = true
        }
        Rectangle { // selected pill, springs between equal cells
            visible: dseg._index >= 0
            x: 4 + Math.max(0, dseg._index) * dseg._cellW
            width: dseg._cellW; height: 26; radius: 13
            anchors.verticalCenter: parent.verticalCenter
            color: dseg.enabled ? (Theme.dark ? "white" : "#1c1c20")
                   : Theme.dark ? Qt.rgba(1, 1, 1, 0.55)
                                : Qt.rgba(0, 0, 0, 0.35)
            Behavior on x { NumberAnimation {
                duration: Theme.springMs; easing.type: Easing.OutCubic } }
            Behavior on width { NumberAnimation {
                duration: Theme.springMs; easing.type: Easing.OutCubic } }
        }
        Row { id: dsegRow; anchors.centerIn: parent; spacing: 0
            Repeater { id: dsegRepeater; model: dseg.options
                onItemAdded: Qt.callLater(dseg._syncCellW)
                delegate: Rectangle { required property var modelData
                    required property int index
                    readonly property bool sel:
                        dseg.value === modelData.value
                    // DemiBold metrics always: selection weight
                    // never resizes the cell (batch839 F5).
                    readonly property real implicitCellW:
                        dsegMetrics.width + 24
                    TextMetrics { id: dsegMetrics
                        text: modelData.label
                        font.family: Theme.font
                        font.pixelSize: Theme.callout
                        font.weight: Font.DemiBold }
                    width: dseg._cellW; height: 26; radius: 13
                    color: !sel && dseg.enabled
                           && dseg._dragIndex === index
                           ? (Theme.dark ? Qt.rgba(1, 1, 1, 0.28)
                                         : Qt.rgba(0, 0, 0, 0.14))
                           : !sel && dseg.enabled
                             && dseg._hoverIndex === index
                             ? (Theme.dark ? Qt.rgba(1, 1, 1, 0.18)
                                           : Qt.rgba(0, 0, 0, 0.08))
                             : "transparent"
                    Behavior on color { ColorAnimation {
                        duration: Theme.hoverMs } }
                    Rectangle { // hairline separator (mac grammar)
                        width: 1; height: 14
                        anchors.left: parent.left
                        anchors.verticalCenter: parent.verticalCenter
                        color: Theme.dark ? Qt.rgba(1, 1, 1, 0.28)
                                          : Qt.rgba(0, 0, 0, 0.18)
                        visible: index > 0 && !sel
                                 && dseg._index !== index - 1 }
                    Text { id: dsegLabel; anchors.centerIn: parent
                           textFormat: Text.PlainText
                           width: Math.max(0, parent.width - 16)
                           horizontalAlignment: Text.AlignHCenter
                           elide: Text.ElideRight
                           text: modelData.label
                           color: sel ? (dseg.enabled
                                         ? (Theme.dark ? "#1c1c20" : "white")
                                         : Theme.dark ? "#3a3a40" : "#d8d8de")
                                  : dseg.enabled ? Theme.text
                                                 : Theme.disabledText
                           font.family: Theme.font
                           font.pixelSize: Theme.callout
                           font.weight: sel ? Font.DemiBold
                                            : Font.Normal }
                    Accessible.role: Accessible.RadioButton
                    Accessible.name: modelData.label
                    Accessible.checked: sel
                    Accessible.focusable: true
                    Accessible.checkable: true
                    Accessible.onPressAction: dseg._select(index) } } }
        Rectangle { // focus ring, GlassSegmented grammar
            anchors.fill: parent; anchors.margins: -3
            visible: dseg.activeFocus && dseg.enabled
                     && Theme.keyboardNavigation
            radius: 19; color: "transparent"
            border.width: 2; border.color: Theme.focusRing
        }
        MouseArea { // whole track: gaps/padding/border included
            anchors.fill: parent
            enabled: dseg.enabled
            hoverEnabled: dseg.enabled
            preventStealing: true
            onEntered: dseg._hoverIndex = dseg._indexAt(mouseX)
            onExited: { dseg._hoverIndex = -1; dseg._dragIndex = -1 }
            onPressed: mouse => {
                Theme.noteMouseFocus()
                dseg.forceActiveFocus()
                dseg._dragIndex = dseg._indexAt(mouse.x)
                dseg._hoverIndex = dseg._dragIndex
            }
            onPositionChanged: mouse => {
                var idx = dseg._indexAt(mouse.x)
                dseg._hoverIndex = idx
                if (pressed) dseg._dragIndex = idx
            }
            onReleased: mouse => {
                var inside = mouse.x >= 0 && mouse.x <= dseg.width
                             && mouse.y >= 0 && mouse.y <= dseg.height
                var idx = dseg._dragIndex
                dseg._dragIndex = -1
                if (inside) dseg._select(idx)
            }
            onCanceled: dseg._dragIndex = -1
        }
    }

    Text { width: 1; height: 1; opacity: 0; font.family: Theme.font
           Accessible.role: Accessible.AlertMessage
           Accessible.name: win.announceText }
    // ---- full-bleed stage --------------------------------------------
    Rectangle {
        id: stage
        anchors.fill: parent; clip: true
        color: Theme.dark ? "#0b0b0f" : "#e9e9ee"
        // Live preview: QCamera -> CaptureSession -> this sink. The
        // mirror toggle flips the preview to match the saved photo.
        MM.VideoOutput {
            id: preview
            anchors.fill: parent
            visible: Camera.previewActive
            fillMode: MM.VideoOutput.PreserveAspectCrop
            transform: Scale { origin.x: stage.width / 2
                               xScale: win.mirror ? -1 : 1 }
            Component.onCompleted: Camera.attachPreview(preview.videoSink)
            Component.onDestruction: Camera.attachPreview(null)
        }
        // Rule-of-thirds guide over the preview (composition aid).
        Item { anchors.fill: parent; visible: opacity > 0.01
            opacity: win.showGrid ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.fadeMs } }
            Repeater { model: [1, 2]
                delegate: Rectangle { required property int modelData
                    x: stage.width * modelData / 3
                    width: 1; height: stage.height
                    color: Qt.rgba(1, 1, 1, 0.22) } }
            Repeater { model: [1, 2]
                delegate: Rectangle { required property int modelData
                    y: stage.height * modelData / 3
                    height: 1; width: stage.width
                    color: Qt.rgba(1, 1, 1, 0.22) } }
        }
        Column {
            anchors.centerIn: parent; spacing: Theme.space12
            visible: win.countdown === 0 && !Camera.previewActive
            width: Math.max(0, Math.min(460, stage.width - 80))
            GlassIcon { anchors.horizontalCenter: parent.horizontalCenter
                        name: "camera"; width: 48; height: 48
                        color: Qt.rgba(1, 1, 1, 0.55) }
            Text {
                textFormat: Text.PlainText
                width: parent.width; wrapMode: Text.Wrap
                   horizontalAlignment: Text.AlignHCenter
                   text: !win.device ? qsTr("No camera detected")
                         : !win.device.capture || !win.deviceUsable
                           ? qsTr("This device cannot capture")
                         : Camera.previewError
                           ? qsTr("Live preview unavailable")
                           : qsTr("Camera ready")
                   color: "white"; font.family: Theme.font
                   font.pixelSize: Theme.title2; font.weight: Font.DemiBold }
            Text {
                textFormat: Text.PlainText
                width: parent.width; wrapMode: Text.Wrap
                   horizontalAlignment: Text.AlignHCenter
                   text: !win.device
                       ? qsTr("No camera is connected.")
                       : !win.deviceUsable
                         ? qsTr("%1 offers neither MJPG nor YUYV, so "
                                + "this build cannot capture from it.")
                               .arg(win.device.name)
                       : win.device.error ? win.device.error
                       : Camera.previewError ? Camera.previewError
                       : qsTr("%1 is ready. The shutter saves a photo "
                              + "to Pictures.").arg(win.device.name)
                   textFormat: Text.PlainText
                   color: Qt.rgba(1, 1, 1,
                                  Theme.increaseContrast ? 0.92 : 0.68)
                   font.family: Theme.font; font.pixelSize: Theme.fontSize
                   lineHeight: 1.4 }
            GlassButton { anchors.horizontalCenter: parent.horizontalCenter
                          visible: !win.device
                          label: qsTr("Check again")
                          onClicked: { Camera.refresh()
                                       win.pickDefaultDevice() } }
        }
        Rectangle { visible: win.countdown > 0
                    anchors.centerIn: countdownText
                    width: 156; height: 156; radius: 78
                    color: Qt.rgba(0, 0, 0, 0.38) }
        Text {
            textFormat: Text.PlainText
            id: countdownText
               visible: win.countdown > 0; anchors.centerIn: parent
               text: win.countdown; color: "white"
               // Alert, not StaticText: the name changes every
               // second and AT must announce each tick (an unfocused
               // static text change is silent). Mode/burst-aware —
               // the timer also precedes recording and bursts.
               Accessible.role: Accessible.AlertMessage // Accessible.Alert is QAccessible::Event, not a Role (sets MenuBar)
               Accessible.name: win.countdown === 1
                   ? (win.mode === "video"
                      ? qsTr("Recording in 1 second")
                      : win.burstCount > 1
                        ? qsTr("Burst in 1 second")
                        : qsTr("Photo in 1 second"))
                   : (win.mode === "video"
                      ? qsTr("Recording in %1 seconds").arg(win.countdown)
                      : win.burstCount > 1
                        ? qsTr("Burst in %1 seconds").arg(win.countdown)
                        : qsTr("Photo in %1 seconds").arg(win.countdown))
               Accessible.description: qsTr("Press Esc or the shutter to cancel")
               font.family: Theme.font; font.pixelSize: 96
               font.weight: Font.Light
               onTextChanged: countdownPulse.restart() }
        SequentialAnimation {
            id: countdownPulse
            NumberAnimation { target: countdownText; property: "scale"
                              from: 1.25; to: 1
                              duration: Theme.reduceMotion ? 0 : 320
                              easing.type: Easing.OutCubic }
        }
        Text { visible: win.countdown > 0
               anchors.horizontalCenter: parent.horizontalCenter
               anchors.top: countdownText.bottom; anchors.topMargin: 8
               text: qsTr("Press Esc or the shutter to cancel")
               Accessible.ignored: true // countdown description carries it
               color: Qt.rgba(1, 1, 1, 0.88)
               font.family: Theme.font; font.pixelSize: Theme.callout }
        Rectangle { id: flash; anchors.fill: parent; color: "white"
                    opacity: 0; z: 40 }
        SequentialAnimation {
            id: flashAnim
            NumberAnimation { target: flash; property: "opacity"
                              to: Theme.reduceMotion ? 0 : 0.85; duration: Theme.reduceMotion ? 0 : 60 }
            NumberAnimation { target: flash; property: "opacity"
                              to: 0; duration: 420; easing.type: Easing.OutCubic }
        }
        Rectangle { visible: Camera.capturing
                    anchors.top: parent.top
                    anchors.topMargin: Theme.toolbarHeight + 60 // below mode pill
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.horizontalCenterOffset: win.stageShift(width)
                    Behavior on anchors.horizontalCenterOffset {
                        NumberAnimation { duration: Theme.springMs
                                          easing.type: Easing.OutCubic } }
                    width: capRow.implicitWidth + 28; height: 30; radius: Theme.radiusButton
                    color: Theme.panelColor
                    border.color: Theme.hairline; border.width: 1
            Row { id: capRow; anchors.centerIn: parent; spacing: 10
                Text {
                    textFormat: Text.PlainText
                    id: capText
                       text: Camera.burstActive
                           ? qsTr("Burst %1 of %2")
                                 .arg(Camera.burstDone)
                                 .arg(Camera.burstTotal)
                           : qsTr("Capturing…")
                       color: Theme.text
                       font.family: Theme.font
                       font.pixelSize: Theme.callout
                       Accessible.role: Accessible.AlertMessage
                       Accessible.name: capText.text
                       anchors.verticalCenter: parent.verticalCenter }
                Text { id: burstCancel; visible: Camera.burstActive
                       text: qsTr("Cancel")
                       color: burstCancelArea.containsMouse
                              || burstCancel.activeFocus
                              ? Theme.text : Theme.accentText
                       Behavior on color { ColorAnimation {
                           duration: Theme.hoverMs } }
                       font.family: Theme.font
                       font.pixelSize: Theme.callout
                       font.weight: Font.DemiBold
                       font.underline: burstCancel.activeFocus
                       anchors.verticalCenter: parent.verticalCenter
                       objectName: "localFocus"; activeFocusOnTab: true
                       Keys.onSpacePressed: Camera.cancelBurst()
                       Keys.onReturnPressed: Camera.cancelBurst()
                       Keys.onEnterPressed: Camera.cancelBurst()
                       Accessible.role: Accessible.Button
                       Accessible.name: qsTr("Cancel burst")
                       Accessible.onPressAction: Camera.cancelBurst()
                       MouseArea { id: burstCancelArea
                                   anchors.fill: parent
                                   anchors.margins: -6; hoverEnabled: true
                                   cursorShape: Qt.PointingHandCursor
                                   onClicked: Camera.cancelBurst() } } } }
        Rectangle { visible: Camera.recording
                    anchors.top: parent.top
                    anchors.topMargin: Theme.toolbarHeight + 60 // below mode pill
                    anchors.horizontalCenter: parent.horizontalCenter
                    anchors.horizontalCenterOffset: win.stageShift(width)
                    Behavior on anchors.horizontalCenterOffset {
                        NumberAnimation { duration: Theme.springMs
                                          easing.type: Easing.OutCubic } }
                    width: recRow.implicitWidth + 28; height: 30
                    radius: Theme.radiusButton; color: Theme.panelColor
                    border.color: Theme.hairline; border.width: 1
            Row { id: recRow; anchors.centerIn: parent; spacing: 8
                Rectangle { width: 10; height: 10; radius: 5
                            color: Camera.recordingPaused
                                   ? Theme.muted : Theme.dangerFill
                            anchors.verticalCenter: parent.verticalCenter }
                Text {
                    textFormat: Text.PlainText
                    text: (Camera.recordingPaused
                              ? qsTr("Paused · ") : "")
                             + Camera.recordingDurationText
                             + (Camera.recordingWithAudio
                                ? "" : qsTr(" · video only"))
                       color: Theme.text; font.family: Theme.font
                       font.pixelSize: Theme.callout
                       font.weight: Font.DemiBold
                       Accessible.role: Accessible.AlertMessage
                       Accessible.name: Camera.recordingPaused
                           ? qsTr("Recording paused")
                           : qsTr("Recording")
                       anchors.verticalCenter: parent.verticalCenter }
                Text {
                    textFormat: Text.PlainText
                    id: pauseAction
                       text: Camera.recordingPaused
                             ? qsTr("Resume") : qsTr("Pause")
                       color: pauseArea.containsMouse
                              || pauseAction.activeFocus
                              ? Theme.text : Theme.accentText
                       Behavior on color { ColorAnimation {
                           duration: Theme.hoverMs } }
                       font.family: Theme.font
                       font.pixelSize: Theme.callout
                       font.weight: Font.DemiBold
                       font.underline: pauseAction.activeFocus
                       anchors.verticalCenter: parent.verticalCenter
                       objectName: "localFocus"; activeFocusOnTab: true
                       Keys.onSpacePressed: Camera.togglePauseRecording()
                       Keys.onReturnPressed: Camera.togglePauseRecording()
                       Keys.onEnterPressed: Camera.togglePauseRecording()
                       Accessible.role: Accessible.Button
                       Accessible.name: Camera.recordingPaused
                           ? qsTr("Resume recording")
                           : qsTr("Pause recording")
                       Accessible.onPressAction: Camera.togglePauseRecording()
                       MouseArea { id: pauseArea; anchors.fill: parent
                                   anchors.margins: -6; hoverEnabled: true
                                   cursorShape: Qt.PointingHandCursor
                                   onClicked: Camera.togglePauseRecording() } } } }
        // Status banner: NO element at all while the status is
        // empty -- the old opacity-only gate left a 560px ghost
        // bar hanging under the toolbar in every screenshot.
        Rectangle { visible: (Camera.status || "").trim().length > 0
                             && !win.panelOpen
                             && !Camera.capturing && !Camera.recording
               anchors.top: parent.top
               anchors.topMargin: Theme.toolbarHeight + 112 // below mode pill
               anchors.horizontalCenter: parent.horizontalCenter
               width: statusText.width + 36
               height: statusText.implicitHeight + 18; radius: Theme.radiusCard
               color: Qt.rgba(0, 0, 0, 0.45)
               border.color: Qt.rgba(1, 1, 1, 0.18); border.width: 1
            Text {
                textFormat: Text.PlainText
                id: statusText
               anchors.centerIn: parent
               width: Math.min(524, stage.width - 84)
               horizontalAlignment: Text.AlignHCenter
               wrapMode: Text.Wrap
               text: Camera.status; color: Qt.rgba(1, 1, 1, 0.82)
               font.family: Theme.font; font.pixelSize: Theme.callout
               Accessible.role: Accessible.AlertMessage
               Accessible.name: Camera.status
               lineHeight: 1.35 } }
    }

    Rectangle { // top scrim under the toolbar (bright-preview legibility)
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight + 28
        z: 5
        gradient: Gradient {
            GradientStop { position: 0; color: Qt.rgba(0, 0, 0, 0.42) }
            GradientStop { position: 1; color: "transparent" } } }
    // ---- toolbar over the stage ---------------------------------------
    GlassToolbar {
        anchors.top: parent.top; anchors.left: parent.left
        anchors.right: parent.right; height: Theme.toolbarHeight; z: 10
        TrafficLights { anchors.left: parent.left; anchors.leftMargin: 20
                        anchors.verticalCenter: parent.verticalCenter
                        onCloseClicked: win.close()
                        onMinimiseClicked: win.showMinimized()
                        onZoomClicked: win.toggleMaximised() }
        Column { anchors.left: parent.left; anchors.leftMargin: 106
                 anchors.verticalCenter: parent.verticalCenter; spacing: 0
            Text { text: qsTr("Camera"); color: "white"
                   font.family: Theme.font; font.pixelSize: Theme.title3
                   font.weight: Font.DemiBold }
            Text {
                textFormat: Text.PlainText
                visible: Camera.deviceDetails.length > 0
                   text: win.device ? win.device.name : ""
                   color: Qt.rgba(1, 1, 1, 0.78)
                   font.family: Theme.font; font.pixelSize: Theme.subhead
                   elide: Text.ElideRight; width: 340 } }
        GlassGroup { anchors.right: parent.right; anchors.rightMargin: 20
                     anchors.verticalCenter: parent.verticalCenter
            GlassIconButton { icon: "refresh"
                label: qsTr("Refresh devices")
                onClicked: { Camera.refresh()
                             win.pickDefaultDevice() } }
            GlassIconButton { icon: "folder"; label: qsTr("Open Pictures")
                onClicked: Camera.openPictures() }
            GlassIconButton { id: gearBtn; icon: "gear"
                label: qsTr("Camera settings")
                selected: win.panelOpen
                Accessible.checkable: true
                Accessible.checked: win.panelOpen
                onClicked: win.panelOpen ? win.closePanel()
                                         : (win.panelOpen = true) } }
    }

    // Honest truncation note when Pictures outgrows the
    // bounded recent-photos scan (recentphotos.h).
    Text {
        textFormat: Text.PlainText
        visible: (Camera.recentPhotosNote || "").length > 0
           anchors.horizontalCenter: parent.horizontalCenter
           anchors.bottom: recentFlick.top; anchors.bottomMargin: 6
           width: Math.min(parent.width - 40, 560)
           horizontalAlignment: Text.AlignHCenter; wrapMode: Text.WordWrap
           text: Camera.recentPhotosNote; color: Qt.rgba(1, 1, 1, 0.82)
           font.family: Theme.font; font.pixelSize: Theme.footnote
           Accessible.role: Accessible.AlertMessage
           Accessible.name: Camera.recentPhotosNote; z: 5 }

    // ---- recent filmstrip, floating over the stage --------------------
    Flickable { id: recentFlick; visible: Camera.recentPhotos.length > 0
                anchors.left: parent.left; anchors.leftMargin: 20
                anchors.right: parent.right
                anchors.rightMargin: win.panelOpen ? 332 : 20
                Behavior on anchors.rightMargin {
                    NumberAnimation { duration: Theme.springMs
                                      easing.type: Easing.OutCubic } }
                anchors.bottom: controlCapsule.top; anchors.bottomMargin: 14
                height: 58; clip: true; z: 5
                contentWidth: recentRow.implicitWidth
                        + Math.max(0, (width - recentRow.implicitWidth) / 2)
        Row { id: recentRow; spacing: 8
            x: Math.max(0, (parent.width - implicitWidth) / 2)
            anchors.verticalCenter: parent.verticalCenter
            Repeater { model: Camera.recentPhotos
                delegate: Rectangle { id: recentCard
                    required property var modelData
                    width: 78; height: 54; radius: Theme.radiusMedia; clip: true
                    color: Qt.rgba(1, 1, 1, 0.10)
                    border.color: recentCard.activeFocus ? "white"
                                  : (win.viewing
                                  && win.viewing.path === recentCard.modelData.path
                                  ? "white"
                                  : (recentArea.containsMouse
                                     ? Qt.rgba(1, 1, 1, 0.55)
                                     : Qt.rgba(1, 1, 1, 0.25)))
                    border.width: 1
                    objectName: "localFocus"
                    activeFocusOnTab: true
                    // Tabbing the strip used to walk focus past
                    // the Flickable edge, clipped; reveal the card
                    // (x is row-relative; the row is centred).
                    onActiveFocusChanged: if (recentCard.activeFocus) {
                        var left = recentRow.x + recentCard.x
                        if (left < recentFlick.contentX)
                            recentFlick.contentX = left
                        else if (left + recentCard.width
                                 > recentFlick.contentX + recentFlick.width)
                            recentFlick.contentX = left + recentCard.width
                                                   - recentFlick.width
                    }
                    Keys.onSpacePressed: win.viewing = recentCard.modelData
                    Keys.onReturnPressed: win.viewing = recentCard.modelData
                    Keys.onEnterPressed: win.viewing = recentCard.modelData
                    Behavior on border.color { ColorAnimation {
                        duration: Theme.fadeMs } }
                    // Hover growth must paint over neighbours,
                    // not slide under the next card.
                    z: recentArea.containsMouse ? 1 : 0
                    scale: recentArea.containsMouse && !Theme.reduceMotion
                           ? 1.04 : 1
                    Behavior on scale { NumberAnimation {
                        duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
                    // Photos show themselves; videos show their
                    // extracted poster frame when one is cached
                    // (backend poster.h rules), else the plain
                    // Video badge below -- never a fake frame.
                    Image { id: recentImg; anchors.fill: parent
                            fillMode: Image.PreserveAspectCrop
                            asynchronous: true; cache: false
                            sourceSize.width: 192
                            visible: recentCard.modelData.kind !== "video"
                                     || (recentCard.modelData.poster || "") !== ""
                            source: recentCard.modelData.kind === "video"
                                ? ((recentCard.modelData.poster || "") !== ""
                                   ? Camera.fileUrl(recentCard.modelData.poster)
                                   : "")
                                : Camera.fileUrl(recentCard.modelData.path) }
                    GlassIcon { anchors.centerIn: parent; name: "image"
                           width: 20; height: 20
                           color: Qt.rgba(1, 1, 1, 0.55)
                           visible: recentCard.modelData.kind !== "video"
                                    && recentImg.status === Image.Error }
                    Column { anchors.centerIn: parent; spacing: 2
                           visible: recentCard.modelData.kind === "video"
                                    && (recentCard.modelData.poster || "") === ""
                        GlassIcon { anchors.horizontalCenter: parent.horizontalCenter
                           name: "play"; width: 18; height: 18; color: "white" }
                        Text { anchors.horizontalCenter: parent.horizontalCenter
                           text: qsTr("Video"); color: "white"
                           font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           font.weight: Font.DemiBold } }
                    Rectangle { width: 20; height: 20; radius: 10
                           anchors.left: parent.left; anchors.leftMargin: 5
                           anchors.bottom: parent.bottom
                           anchors.bottomMargin: 5
                           color: Qt.rgba(0, 0, 0, 0.55)
                           visible: recentCard.modelData.kind === "video"
                                    && (recentCard.modelData.poster || "") !== ""
                        GlassIcon { anchors.centerIn: parent
                           name: "play"; width: 11; height: 11
                           color: "white" } }
                    Keys.onMenuPressed: win.openRecentMenu(
                        recentCard.modelData, recentCard)
                    MouseArea { id: recentArea; anchors.fill: parent
                        hoverEnabled: true
                        acceptedButtons: Qt.LeftButton
                                         | Qt.RightButton
                        onClicked: function(mouse) {
                            recentCard.forceActiveFocus()
                            if (mouse.button === Qt.RightButton)
                                win.openRecentMenu(
                                    recentCard.modelData, recentCard)
                            else
                                win.viewing = recentCard.modelData } }
                    Accessible.role: Accessible.Button
                    Accessible.name: qsTr("View %1")
                        .arg(recentCard.modelData.name
                             || recentCard.modelData.path)
                    Accessible.selected: win.viewing !== null
                        && win.viewing.path === recentCard.modelData.path
                    Accessible.onPressAction:
                        win.viewing = recentCard.modelData } } } }

    // ---- floating control capsule -------------------------------------
    GlassCapsule {
        id: controlCapsule
        visible: !!win.device
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.horizontalCenterOffset: win.stageShift(width)
        Behavior on anchors.horizontalCenterOffset {
            NumberAnimation { duration: Theme.springMs
                              easing.type: Easing.OutCubic } }
        anchors.bottom: parent.bottom; anchors.bottomMargin: 20
        // F6: shrink beside the open panel instead of sliding
        // under it; F7: GlassCapsule slab = Clear/Tinted glass
        // with refraction, following Theme like the panel.
        width: Math.max(360, Math.min(560, win.panelOpen
                                      ? parent.width - 372
                                      : parent.width - 40))
        height: 76; radius: 38; z: 10
        Rectangle { anchors.top: parent.top; anchors.topMargin: 1
                    anchors.left: parent.left; anchors.right: parent.right
                    anchors.leftMargin: 38; anchors.rightMargin: 38
                    height: 1; color: Theme.specular; opacity: 0.6 }
        Item { anchors.fill: parent
            // last photo
            Rectangle { id: lastThumb
                        width: 52; height: 52; radius: Theme.radiusMedia; clip: true
                        anchors.left: parent.left; anchors.leftMargin: 20
                        anchors.verticalCenter: parent.verticalCenter
                        scale: lastArea.pressed && !Theme.reduceMotion ? Theme.pressScale : 1
                        Behavior on scale { NumberAnimation {
                            duration: Theme.reduceMotion ? 0 : 80
                            easing.type: Easing.OutCubic } }
                        color: Qt.rgba(1, 1, 1, 0.10)
                        border.color: lastThumb.activeFocus ? "white"
                                      : lastArea.containsMouse
                                        && Camera.recentPhotos.length > 0
                                        ? Qt.rgba(1, 1, 1, 0.55)
                                        : Qt.rgba(1, 1, 1, 0.28)
                        border.width: lastThumb.activeFocus ? 1 : 1
                        Behavior on border.color { ColorAnimation {
                            duration: Theme.hoverMs } }
                        objectName: "localFocus"
                        activeFocusOnTab: Camera.recentPhotos.length > 0
                        Keys.onSpacePressed:
                            if (Camera.recentPhotos.length > 0)
                                win.viewing = Camera.recentPhotos[0]
                        Keys.onReturnPressed:
                            if (Camera.recentPhotos.length > 0)
                                win.viewing = Camera.recentPhotos[0]
                        Keys.onEnterPressed:
                            if (Camera.recentPhotos.length > 0)
                                win.viewing = Camera.recentPhotos[0]
                        // No captures: not a dead button for AT.
                        Accessible.role: Camera.recentPhotos.length > 0
                            ? Accessible.Button : Accessible.StaticText
                        Accessible.focusable: Camera.recentPhotos.length > 0
                        Accessible.name: Camera.recentPhotos.length > 0
                            ? qsTr("View last capture") : qsTr("No captures yet")
                        Accessible.onPressAction:
                            if (Camera.recentPhotos.length > 0)
                                win.viewing = Camera.recentPhotos[0]
                Image { id: lastImg; anchors.fill: parent
                        fillMode: Image.PreserveAspectCrop
                        asynchronous: true; cache: false
                        visible: Camera.recentPhotos.length > 0
                                 && (Camera.recentPhotos[0].kind !== "video"
                                     || (Camera.recentPhotos[0].poster || "") !== "")
                        source: Camera.recentPhotos.length === 0 ? ""
                                : Camera.recentPhotos[0].kind === "video"
                                  ? ((Camera.recentPhotos[0].poster || "") !== ""
                                     ? Camera.fileUrl(Camera.recentPhotos[0].poster)
                                     : "")
                                  : Camera.fileUrl(Camera.recentPhotos[0].path) }
                GlassIcon { anchors.centerIn: parent; name: "play"
                       width: 22; height: 22; color: "white"
                       visible: Camera.recentPhotos.length > 0
                                && Camera.recentPhotos[0].kind === "video"
                                && (Camera.recentPhotos[0].poster || "") === "" }
                Rectangle { width: 18; height: 18; radius: 9
                       anchors.left: parent.left; anchors.leftMargin: 4
                       anchors.bottom: parent.bottom
                       anchors.bottomMargin: 4
                       color: Qt.rgba(0, 0, 0, 0.55)
                       visible: Camera.recentPhotos.length > 0
                                && Camera.recentPhotos[0].kind === "video"
                                && (Camera.recentPhotos[0].poster || "") !== ""
                    GlassIcon { anchors.centerIn: parent
                       name: "play"; width: 10; height: 10
                       color: "white" } }
                GlassIcon { anchors.centerIn: parent; name: "camera"
                            width: 22; height: 22
                            color: Qt.rgba(1, 1, 1, 0.72)
                            visible: Camera.recentPhotos.length === 0 }
                GlassIcon { anchors.centerIn: parent; name: "image"
                            width: 22; height: 22
                            color: Qt.rgba(1, 1, 1, 0.72)
                            visible: Camera.recentPhotos.length > 0
                                     && Camera.recentPhotos[0].kind !== "video"
                                     && lastImg.status === Image.Error }
                HoverHandler { id: lastHover }
                GlassTooltip { text: qsTr("View last capture")
                               shown: lastHover.hovered
                                      && Camera.recentPhotos.length > 0 }
                MouseArea { id: lastArea; anchors.fill: parent
                            hoverEnabled: true
                            enabled: Camera.recentPhotos.length > 0
                            onClicked: { lastThumb.forceActiveFocus()
                                         win.viewing = Camera.recentPhotos[0] } } }
            Text { text: qsTr("Timer"); color: Theme.text
                   font.family: Theme.font
                   font.pixelSize: Theme.footnote
                   visible: timerSeg.visible
                   anchors.horizontalCenter: timerSeg.horizontalCenter
                   anchors.bottom: timerSeg.top
                   anchors.bottomMargin: 1 }
            DarkSeg {
                id: timerSeg
                visible: controlCapsule.width >= 500
                enabled: win.canCapture && !Camera.recording
                label: qsTr("Timer")
                toolTip: qsTr("Timer (T)")
                anchors.left: shutter.right; anchors.leftMargin: 18
                anchors.verticalCenter: parent.verticalCenter
                options: [{ label: qsTr("Off"), value: "0" },
                          { label: qsTr("3s"), value: "3" },
                          { label: qsTr("10s"), value: "10" }]
                value: String(win.timerSeconds)
                onChanged: function(v) {
                    win.timerSeconds = parseInt(v)
                    timerSeg.value = Qt.binding(
                        function() { return String(win.timerSeconds) })
                }
            }
            // shutter, dead-centre of the capsule
            Rectangle { id: shutter; objectName: "localFocus"
                        width: 60; height: 60; radius: 30
                        activeFocusOnTab: win.shutterLive || win.countdown > 0
                                          || Camera.burstActive
                        Keys.onSpacePressed: Camera.burstActive
                                             ? Camera.cancelBurst()
                                             : win.countdown > 0
                                               ? win.cancelCountdown()
                                               : win.shoot()
                        Keys.onReturnPressed: Camera.burstActive
                                              ? Camera.cancelBurst()
                                              : win.countdown > 0
                                                ? win.cancelCountdown()
                                                : win.shoot()
                        Keys.onEnterPressed: Camera.burstActive
                                             ? Camera.cancelBurst()
                                             : win.countdown > 0
                                               ? win.cancelCountdown()
                                               : win.shoot()
                Rectangle { anchors.fill: parent; anchors.margins: -5
                            radius: 35; color: "transparent"
                            border.color: "white"; border.width: 1
                            visible: shutter.activeFocus }
                        anchors.centerIn: parent
                        color: "transparent"
                        border.color: win.shutterLive || win.countdown > 0
                                      || Camera.burstActive
                                      ? "white" : Qt.rgba(1, 1, 1, 0.35)
                        border.width: 4
                Rectangle { anchors.centerIn: parent
                            width: shutterArea.pressed ? 42 : 48
                            height: width; radius: width / 2
                            color: !(win.shutterLive || win.countdown > 0
                                     || Camera.burstActive)
                                   ? Qt.rgba(1, 1, 1, 0.35)
                                   : win.mode === "video" ? Theme.dangerFill
                                                          : "white"
                            Behavior on color { ColorAnimation {
                                duration: Theme.hoverMs } }
                            border.color: Theme.hairline; border.width: 1
                            Behavior on width { NumberAnimation {
                                duration: Theme.reduceMotion
                                          ? 0 : Theme.fadeMs } } }
                HoverHandler { id: shutterHover }
                GlassTooltip { text: shutter.Accessible.name
                                       + qsTr(" (Space)")
                               shown: shutterHover.hovered }
                MouseArea { id: shutterArea; anchors.fill: parent
                            enabled: win.shutterLive || win.countdown > 0
                                     || Camera.burstActive
                            onClicked: Camera.burstActive
                                       ? Camera.cancelBurst()
                                       : win.countdown > 0
                                         ? win.cancelCountdown()
                                         : win.shoot() }
                Accessible.role: Accessible.Button
                Accessible.focusable: win.shutterLive
                    || win.countdown > 0 || Camera.burstActive
                Accessible.onPressAction: Camera.burstActive
                    ? Camera.cancelBurst()
                    : win.countdown > 0 ? win.cancelCountdown() : win.shoot()
                Accessible.name: Camera.recording
                    ? qsTr("Stop recording")
                    : Camera.burstActive
                      ? qsTr("Cancel burst")
                      : win.countdown > 0
                        ? qsTr("Cancel countdown")
                        : win.mode === "video"
                          ? qsTr("Start recording")
                          : win.burstCount > 1
                            ? qsTr("Take burst of %1 photos")
                                  .arg(win.burstCount)
                            : qsTr("Take photo") }
            Row { anchors.right: parent.right; anchors.rightMargin: 14
                  anchors.verticalCenter: parent.verticalCenter; spacing: 12
                Text {
                    textFormat: Text.PlainText
                    visible: Camera.recording || win.burstCount > 1
                       text: Camera.recording
                           ? (Camera.recordingPaused
                              ? qsTr("Paused %1")
                                    .arg(Camera.recordingDurationText)
                              : Camera.recordingDurationText)
                           : qsTr("Burst ×%1").arg(win.burstCount)
                       color: Theme.text
                       font.family: Theme.font; font.pixelSize: Theme.callout
                       font.weight: Font.DemiBold
                       anchors.verticalCenter: parent.verticalCenter }
                GlassGroup { anchors.verticalCenter: parent.verticalCenter
                    GlassIconButton { icon: "grid"; label: qsTr("Composition grid")
                                      toolTipAbove: true
                                      selected: win.showGrid
                                      Accessible.checkable: true
                                      Accessible.checked: win.showGrid
                                      onClicked: win.showGrid = !win.showGrid } } }
        }
    }

    // ---- Photo / Video switch: main UI, not buried in settings ----
    // The mode used to live only inside the gear panel, so half the
    // app was invisible (and the capsule's mode label never
    // rendered). A floating dark-glass pill over the stage, like
    // the capture toolbar in the reference, with the selected
    // mode always readable. Settings keeps its own segmented.
    GlassCapsule { visible: !!win.device
                anchors.top: parent.top
                anchors.topMargin: Theme.toolbarHeight + 12
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.horizontalCenterOffset: win.stageShift(width)
                Behavior on anchors.horizontalCenterOffset {
                    NumberAnimation { duration: Theme.springMs
                                      easing.type: Easing.OutCubic } }
                width: modePillSeg.implicitWidth + 12; height: 36; radius: 18
                z: 10
        DarkSeg { id: modePillSeg; anchors.centerIn: parent
                         label: qsTr("Mode")
                         toolTip: qsTr("Mode (V)")
                         enabled: win.canCapture && !Camera.recording
                         options: [{ label: qsTr("Photo"), value: "photo" },
                                   { label: qsTr("Video"), value: "video" }]
                         value: win.mode
                         onChanged: function(v) { win.setMode(v) } } }

    // ---- settings, floating glass panel (no side slab) ----------------
    Rectangle { id: panelShadow; visible: opacity > 0.01
        opacity: win.panelOpen ? 1 : 0
        Behavior on opacity { NumberAnimation {
            duration: Theme.fadeMs; easing.type: Easing.OutCubic } }
        transform: Translate {
            x: win.panelOpen || Theme.reduceMotion ? 0 : 24
            Behavior on x { NumberAnimation { duration: Theme.springMs
                                              easing.type: Easing.OutCubic } } }
        anchors.top: parent.top
        anchors.topMargin: Theme.toolbarHeight + 14
        anchors.right: parent.right; anchors.rightMargin: 20
        anchors.bottom: parent.bottom; anchors.bottomMargin: 14
        width: 300; z: 19; radius: Theme.radiusCard
        color: Theme.shadowSoft }
    // Inspector panel (floating, mac grammar) -- GlassPanel,
    // not GlassSidebar: sidebars are flush, panels float.
    GlassPanel {
        visible: opacity > 0.01
        opacity: win.panelOpen ? 1 : 0
        radius: Theme.radiusCard
        Behavior on opacity { NumberAnimation {
            duration: Theme.sidebarAnimMs; easing.type: Easing.OutCubic } }
        transform: Translate {
            x: win.panelOpen || Theme.reduceMotion ? 0 : 24
            Behavior on x { NumberAnimation { duration: Theme.sidebarAnimMs
                                              easing.type: Easing.OutCubic } } }
        anchors.top: parent.top; anchors.topMargin: Theme.toolbarHeight + 8
        anchors.right: parent.right; anchors.rightMargin: 20
        anchors.bottom: parent.bottom; anchors.bottomMargin: 20
        width: 300; z: 20
        color: Theme.panelColor
        Flickable { id: panelFlick; anchors.fill: parent
                    anchors.margins: 20; clip: true
                    contentHeight: panelCol.implicitHeight
            Column { id: panelCol; width: parent.width; spacing: 18
                Item { width: parent.width; height: 48
                    GlassTitle { anchors.left: parent.left
                                 anchors.verticalCenter: parent.verticalCenter
                                 width: parent.width - 52; clip: true
                                 title: qsTr("Camera")
                                 subtitle: Camera.deviceDetails.length === 0
                                     ? qsTr("No camera detected")
                                     : qsTr("%1 device(s)")
                                           .arg(Camera.deviceDetails.length)
                                 size: Theme.title2 }
                    GlassGroup { anchors.right: parent.right
                                 anchors.verticalCenter: parent.verticalCenter
                        GlassIconButton { icon: "x"
                                          label: qsTr("Close settings")
                                          onClicked: win.closePanel() } } }
                Column { width: parent.width; spacing: 4
                    Text { text: qsTr("Devices"); color: Theme.muted
                           font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           font.weight: Font.DemiBold }
                    Text { visible: Camera.deviceDetails.length === 0
                           width: parent.width; wrapMode: Text.Wrap
                           text: qsTr("Connect a camera, then refresh.")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.callout; lineHeight: 1.35 }
                    Repeater { model: Camera.deviceDetails
                        delegate: Item { id: devItem
                            required property var modelData
                                   textFormat: Text.PlainText
                                   LayoutMirroring.enabled:
                                       Qt.application.layoutDirection
                                           === Qt.RightToLeft
                                   Accessible.role: Accessible.StaticText
                                   Accessible.name: qsTr("%1. %2")
                                       .arg(devItem.modelData.name)
                                       .arg(win.formatSummary(
                                                devItem.modelData))
                            width: panelCol.width
                            height: devDetail.implicitHeight + Theme.sidebarRow + 6
                            SidebarItem { label: devItem.modelData.name
                                          icon: "camera"
                                          selected: win.device !== null
                                              && ((win.selectedQtId
                                                   && devItem.modelData.qtId
                                                      === win.selectedQtId)
                                                  || (!win.selectedQtId
                                                      && devItem.modelData.path
                                                         === win.selectedDevice))
                                          badge: devItem.modelData.capture
                                              ? qsTr("Ready") : ""
                                          onClicked: win.chooseDevice(
                                              devItem.modelData) }
                            Text { id: devDetail
                                   textFormat: Text.PlainText
                                   LayoutMirroring.enabled:
                                       Qt.application.layoutDirection
                                           === Qt.RightToLeft
                                   Accessible.role: Accessible.StaticText
                                   Accessible.name: qsTr("%1. %2")
                                       .arg(devItem.modelData.name)
                                       .arg(win.formatSummary(
                                                devItem.modelData))
                                   anchors.top: parent.top
                                   anchors.topMargin: Theme.sidebarRow + 2
                                   anchors.left: parent.left
                                   anchors.leftMargin: 38
                                   anchors.right: parent.right
                                   wrapMode: Text.WrapAnywhere
                                   text: devItem.modelData.error
                                       ? devItem.modelData.error
                                       : qsTr("%1 · %2\n%3%4")
                                             .arg(devItem.modelData.path
                                                  || devItem.modelData.qtId)
                                             .arg(devItem.modelData.driver || qsTr("unknown driver"))
                                             .arg(win.formatSummary(
                                                      devItem.modelData))
                                             .arg(devItem.modelData.bus
                                                  ? "\n" + devItem.modelData.bus
                                                  : "")
                                   color: devItem.modelData.error
                                          ? Theme.dangerText : Theme.muted
                                   font.family: Theme.monoFont
                                   font.pixelSize: Theme.subhead
                                   lineHeight: 1.35 } } }
                }
                // No camera, no capture controls: Mode/Capture
                // (quality, format, resolution, mirror, burst,
                // effect) used to sit greyed-dead in this panel
                // with no device — same rule as the hidden
                // shutter/timer capsule (jo hai wahi). Devices
                // and Save to stay: both are real without one.
                Column { width: parent.width; spacing: 8
                    visible: !!win.device
                    Text { text: qsTr("Mode"); color: Theme.muted
                           font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           font.weight: Font.DemiBold }
                    GlassSegmented { id: modeSeg; equalWidths: false
                                  enabled: win.canCapture && !Camera.recording
                        label: qsTr("Mode")
                        options: [{ label: qsTr("Photo"), value: "photo" },
                                  { label: qsTr("Video"), value: "video" }]
                        value: win.mode
                        onChanged: function(v) {
                            win.setMode(v)
                            // setMode refuses to leave Video while
                            // recording; the segmented already
                            // committed its own value, so rebind or
                            // it shows Photo over a live recording.
                            modeSeg.value = Qt.binding(
                                function() { return win.mode })
                        } }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           text: qsTr("Video records to Pictures with the microphone when one is present (video only otherwise). It needs the live preview; mirror applies to photos only, and an effect can be exported onto a recording from the viewer. Press V to switch mode, P to pause or resume a recording. Shortcuts: G grid, T timer, B burst, Shift+B burst interval, E effect, V mode, I settings, Space shutter.")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead; lineHeight: 1.35 }
                    Column { width: parent.width; spacing: 6
                        Text { text: qsTr("Video Quality")
                               color: Theme.text
                               font.family: Theme.font
                               font.pixelSize: Theme.callout }
                        // Natural widths (~286) overflowed the
                        // 260 panel content and clipped Very High.
                        GlassSegmented { id: qualitySeg
                                  enabled: win.canCapture
                            width: parent.width
                            label: qsTr("Video quality")
                            options: [{ label: qsTr("Low"), value: "low" },
                                      { label: qsTr("Normal"), value: "normal" },
                                      { label: qsTr("High"), value: "high" },
                                      { label: qsTr("Very High"), value: "very-high" }]
                            value: Camera.recordingQuality
                            onChanged: function(v) {
                                Camera.setRecordingQuality(v)
                                qualitySeg.value = Qt.binding(
                                    function() {
                                        return Camera.recordingQuality })
                            } } }
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width; wrapMode: Text.Wrap
                           text: Camera.recording
                               ? qsTr("A quality change applies to the next recording.")
                               : qsTr("Higher quality makes larger files.")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead; lineHeight: 1.35 }
                    Column { width: parent.width; spacing: 6
                        Text { text: qsTr("Video Format")
                               color: Theme.text
                               font.family: Theme.font
                               font.pixelSize: Theme.callout }
                        // Backend option count/labels vary;
                        // natural widths could overflow the panel.
                        GlassSegmented { id: formatSeg
                                  enabled: win.canCapture
                            width: parent.width
                            label: qsTr("Video format")
                            options: Camera.supportedRecordingFormats
                                .map(function(f) {
                                    return { label: Camera
                                                 .recordingFormatLabel(f),
                                             value: f } })
                            value: Camera.recordingFormat
                            onChanged: function(v) {
                                Camera.setRecordingFormat(v)
                                formatSeg.value = Qt.binding(
                                    function() {
                                        return Camera.recordingFormat })
                            } } }
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width; wrapMode: Text.Wrap
                           text: Camera.recording
                               ? qsTr("A format change applies to the next recording.")
                               : qsTr("Only containers this system can record are listed; the codec is chosen by the system for the container.")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead; lineHeight: 1.35 }
                }
                Column { width: parent.width; spacing: 8
                    visible: !!win.device
                    Text { text: qsTr("Capture"); color: Theme.muted
                           font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           font.weight: Font.DemiBold }
                    Text { text: qsTr("Resolution (request)"); color: Theme.text
                           font.family: Theme.font; font.pixelSize: Theme.callout }
                    GlassSegmented { equalWidths: false
                        enabled: win.canCapture
                        label: qsTr("Resolution")
                        options: [{ label: "640×480", value: "640x480" },
                                  { label: "720p", value: "1280x720" },
                                  { label: "1080p", value: "1920x1080" }]
                        value: win.resolution
                        onChanged: function(v) {
                            win.resolution = v
                            var parts = v.split("x")
                            Camera.setRequestedResolution(
                                parseInt(parts[0]), parseInt(parts[1]))
                        } }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           text: qsTr("The camera may grant a different size; the saved size is reported after capture.")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead; lineHeight: 1.35 }
                    Item { width: parent.width; height: 30
                        Text { text: qsTr("Mirror photo")
                               width: parent.width - Theme.toggleW - 8
                               elide: Text.ElideRight; color: Theme.text
                               font.family: Theme.font
                               font.pixelSize: Theme.callout
                               anchors.left: parent.left
                               anchors.verticalCenter: parent.verticalCenter }
                        GlassToggle { on: win.mirror; enabled: win.canCapture; label: qsTr("Mirror photo")
                                      anchors.right: parent.right
                                      anchors.verticalCenter: parent.verticalCenter
                                      onToggled: v => win.mirror = v } }
                    Item { width: parent.width; height: 34
                        Text { id: formatLabel; text: qsTr("Format")
                               width: parent.width - saveFormatSeg.width - 8
                               elide: Text.ElideRight; color: Theme.text
                               font.family: Theme.font
                               font.pixelSize: Theme.callout
                               anchors.left: parent.left
                               anchors.verticalCenter: parent.verticalCenter }
                        GlassSegmented { id: saveFormatSeg; equalWidths: false
                                  enabled: win.canCapture
                            label: qsTr("Format")
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            options: [{ label: "JPEG", value: "jpg" },
                                      { label: "PNG", value: "png" }]
                            value: win.saveFormat
                            onChanged: v => win.saveFormat = v } }
                    Item { width: parent.width; height: 34
                        Text { text: qsTr("Burst")
                               width: parent.width - burstSeg.width - 8
                               elide: Text.ElideRight; color: Theme.text
                               font.family: Theme.font
                               font.pixelSize: Theme.callout
                               anchors.left: parent.left
                               anchors.verticalCenter: parent.verticalCenter }
                        GlassSegmented { id: burstSeg; equalWidths: false
                                  enabled: win.canCapture
                            label: qsTr("Burst")
                            anchors.right: parent.right
                            anchors.verticalCenter: parent.verticalCenter
                            options: [{ label: qsTr("Off"), value: "1" },
                                      { label: "5", value: "5" },
                                      { label: "10", value: "10" },
                                      { label: "20", value: "20" }]
                            value: String(win.burstCount)
                            onChanged: v => win.burstCount = parseInt(v) } }
                    Column { width: parent.width; spacing: 6
                        Text { text: qsTr("Burst Interval")
                               width: parent.width
                               elide: Text.ElideRight
                               color: win.burstCount > 1 ? Theme.text
                                                         : Theme.disabledText
                               font.family: Theme.font
                               font.pixelSize: Theme.callout }
                        // Six natural cells (~282) likewise
                        // overflowed the panel; equal cells fit.
                        GlassSegmented { id: burstIntervalSeg
                            width: parent.width
                            label: qsTr("Burst interval")
                            enabled: win.canCapture && win.burstCount > 1
                            options: [{ label: "0s", value: "0" },
                                      { label: "0.5s", value: "500" },
                                      { label: "1s", value: "1000" },
                                      { label: "2s", value: "2000" },
                                      { label: "5s", value: "5000" },
                                      { label: "10s", value: "10000" } ]
                            value: String(win.burstIntervalMs)
                            onChanged: v => win.burstIntervalMs = parseInt(v) } }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           text: qsTr("The shutter saves that many photos in a row to Pictures, spaced by the interval (Fastest is whatever the camera delivers). Press Esc or the shutter to cancel — photos already saved stay.")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead; lineHeight: 1.35 }
                    // Stacked: the four natural cells (~238) left
                    // the side label 14px -- "Effect" elided to "E…".
                    Column { width: parent.width; spacing: 6
                        Text { text: qsTr("Effect")
                               width: parent.width
                               elide: Text.ElideRight; color: Theme.text
                               font.family: Theme.font
                               font.pixelSize: Theme.callout }
                        GlassSegmented { id: effectSeg
                                  enabled: win.canCapture
                            width: parent.width
                            label: qsTr("Effect")
                            options: [{ label: qsTr("None"), value: "" },
                                      { label: qsTr("Mono"), value: "mono" },
                                      { label: qsTr("Sepia"), value: "sepia" },
                                      { label: qsTr("Vivid"), value: "vivid" }]
                            value: win.effect
                            onChanged: v => win.effect = v } }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           text: qsTr("The effect is baked into the saved photo (burst frames too). The live preview and recordings stay unfiltered — open a recorded video to export it with an effect.")
                           color: Theme.muted; font.family: Theme.font
                           font.pixelSize: Theme.subhead; lineHeight: 1.35 }
                }
                Column { width: parent.width; spacing: 8
                    Text { text: qsTr("Save to"); color: Theme.muted
                           font.family: Theme.font
                           font.pixelSize: Theme.subhead
                           font.weight: Font.DemiBold }
                    Row { width: parent.width; spacing: 8
                        Text {
                            textFormat: Text.PlainText
                            width: parent.width - 52
                               anchors.verticalCenter: parent.verticalCenter
                               text: Camera.picturesDir; color: Theme.text
                               font.family: Theme.monoFont
                               font.pixelSize: Theme.callout
                               elide: Text.ElideMiddle }
                        GlassGroup {
                            anchors.verticalCenter: parent.verticalCenter
                            GlassIconButton { icon: "folder"
                                              label: qsTr("Open Pictures")
                                              onClicked: Camera.openPictures() } } }
                }
                Text {
                    textFormat: Text.PlainText
                    visible: Camera.status.length > 0
                       width: parent.width; wrapMode: Text.Wrap
                       text: Camera.status; color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.callout; lineHeight: 1.35 }
            } }
    }

    // Viewer playback: a real MediaPlayer for recorded videos
    // (the stage preview keeps its own capture session). Source
    // is set/cleared by syncViewerPlayer on viewing changes, so
    // closing or stepping to a photo stops playback and frees
    // the file; errors land in viewerError verbatim.
    MM.MediaPlayer {
        id: viewerPlayer
        audioOutput: MM.AudioOutput { muted: Camera.viewerMuted
                                   volume: Camera.viewerVolume }
        videoOutput: viewerVideo
        loops: win.viewerLoop ? MM.MediaPlayer.Infinite : 1
        playbackRate: win.viewerRate
        onErrorOccurred: function(error, errorString) {
            if (error !== MM.MediaPlayer.NoError)
                win.viewerError = errorString.length > 0
                    ? errorString
                    : qsTr("This video could not be played here.")
        }
    }

    // ---- recent-photo/video viewer overlay ---------------------------
    Rectangle {
        visible: opacity > 0.01
        opacity: win.viewing !== null ? 1 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.fadeMs
                                                easing.type: Easing.OutCubic } }
        anchors.fill: parent; z: 15000
        color: Qt.rgba(0, 0, 0, 0.88)
        Column { anchors.fill: parent; anchors.margins: 20; spacing: 14
            Item { width: parent.width; height: 40
                Column { spacing: 1
                         anchors.left: parent.left
                         anchors.right: viewerActions.left
                         anchors.rightMargin: 16
                         anchors.verticalCenter: parent.verticalCenter
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width; elide: Text.ElideRight
                           text: win.viewing ? win.viewing.name : ""
                           color: "white"; font.family: Theme.font
                           font.pixelSize: Theme.title3
                           font.weight: Font.DemiBold }
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width; elide: Text.ElideRight
                           text: (!win.viewing ? ""
                               : win.viewing.kind === "video"
                                 ? qsTr("Video · %1 KB · %2")
                                       .arg(win.viewing.sizeKb)
                                       .arg(win.viewing.modified)
                                 : qsTr("%1 × %2 · %3 KB · %4")
                                       .arg(win.viewing.width)
                                       .arg(win.viewing.height)
                                       .arg(win.viewing.sizeKb)
                                       .arg(win.viewing.modified))
                               + (win.viewingIndex >= 0
                                  ? qsTr(" · %1 of %2")
                                        .arg(win.viewingIndex + 1)
                                        .arg(Camera.recentPhotos.length)
                                  : "")
                           color: Qt.rgba(1, 1, 1, 0.65)
                           font.family: Theme.font
                           font.pixelSize: Theme.callout } }
                GlassGroup { id: viewerActions
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    GlassIconButton { icon: "chevron-left"
                        label: win.viewingVideo
                               ? qsTr("Previous video")
                               : qsTr("Previous photo")
                        enabled: win.viewingIndex > 0
                        onClicked: win.stepViewing(-1) }
                    GlassIconButton { icon: "chevron-right"
                        label: win.viewingVideo
                               ? qsTr("Next video")
                               : qsTr("Next photo")
                        enabled: win.viewingIndex >= 0
                            && win.viewingIndex
                               < Camera.recentPhotos.length - 1
                        onClicked: win.stepViewing(1) }
                    GlassIconButton { icon: "trash"
                                      label: qsTr("Move to Trash")
                        onClicked: trashDialog.open() }
                    GlassIconButton { icon: "expand"
                                      label: win.viewingVideo
                                          ? qsTr("Open in Default Player")
                                          : qsTr("Open in viewer")
                        onClicked: if (win.viewing) Camera.openPhoto(win.viewing.path) }
                    GlassIconButton { icon: "x"; label: qsTr("Close")
                        onClicked: win.closeViewer() } } }
            Item { width: parent.width
                   height: parent.height - 54
                           - (win.viewingVideo ? 160 : 0)
                Image { id: viewerImage; anchors.fill: parent
                        fillMode: Image.PreserveAspectFit
                        asynchronous: true; cache: false
                        visible: win.viewing
                                 && win.viewing.kind !== "video"
                        scale: win.viewing !== null
                               || Theme.reduceMotion ? 1 : 0.99
                        Behavior on scale { NumberAnimation {
                            duration: Theme.springMs
                            easing.type: Easing.OutCubic } }
                        source: win.viewing
                                && win.viewing.kind !== "video"
                                ? Camera.fileUrl(win.viewing.path)
                                : "" }
                Column { anchors.centerIn: parent; spacing: 10
                         width: Math.min(420, parent.width - 40)
                         visible: win.viewing
                                  && win.viewing.kind !== "video"
                                  && viewerImage.status !== Image.Ready
                    GlassIcon { anchors.horizontalCenter: parent.horizontalCenter
                           name: "image"; width: 40; height: 40
                           color: Qt.rgba(1, 1, 1, 0.55)
                           visible: viewerImage.status === Image.Error }
                    Text {
                        textFormat: Text.PlainText
                        width: parent.width; wrapMode: Text.Wrap
                           horizontalAlignment: Text.AlignHCenter
                           text: viewerImage.status === Image.Error
                               ? qsTr("This photo could not be opened. It may have been moved or deleted.")
                               : qsTr("Loading…")
                           color: Qt.rgba(1, 1, 1, 0.78)
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize
                           lineHeight: 1.35 } }
                MM.VideoOutput { id: viewerVideo
                              anchors.fill: parent
                              visible: win.viewingVideo
                              fillMode: MM.VideoOutput.PreserveAspectFit }
                MouseArea { anchors.fill: parent
                            enabled: win.viewingVideo
                            onClicked: win.toggleViewerPlayback() }
                // Centre play/replay affordance when not playing.
                Rectangle { id: centrePlay; anchors.centerIn: parent
                            width: 68; height: 68; radius: 34
                            visible: win.viewingVideo
                                     && win.viewerError.length === 0
                                     && viewerPlayer.playbackState
                                        !== MM.MediaPlayer.PlayingState
                            activeFocusOnTab: visible
                            color: centrePlayArea.pressed
                                   ? Qt.rgba(0, 0, 0, 0.62)
                                   : centrePlayArea.containsMouse
                                     ? Qt.rgba(0, 0, 0, 0.55)
                                     : Qt.rgba(0, 0, 0, 0.45)
                            Behavior on color { ColorAnimation {
                                duration: Theme.hoverMs } }
                            border.color: centrePlay.activeFocus
                                          ? "white"
                                          : Qt.rgba(1, 1, 1, 0.35)
                            border.width: centrePlay.activeFocus ? 1 : 1
                            scale: centrePlayArea.pressed
                                   && !Theme.reduceMotion
                                   ? Theme.pressScale : 1
                            Behavior on scale { NumberAnimation {
                                duration: Theme.reduceMotion
                                          ? 0 : Theme.pressMs
                                easing.type: Easing.OutCubic } }
                            Keys.onSpacePressed: win.toggleViewerPlayback()
                            Keys.onReturnPressed: win.toggleViewerPlayback()
                            Keys.onEnterPressed: win.toggleViewerPlayback()
                            Accessible.role: Accessible.Button
                            Accessible.name: qsTr("Play")
                            Accessible.focusable: true
                            Accessible.onPressAction:
                                win.toggleViewerPlayback()
                    GlassIcon { anchors.centerIn: parent
                                // Triangle centroid sits left of
                                // its bounding box; nudge optical.
                                anchors.horizontalCenterOffset: 2
                                name: "play"; width: 30; height: 30
                                color: "white" }
                    MouseArea { id: centrePlayArea
                                anchors.fill: parent
                                hoverEnabled: true
                                onClicked: win.toggleViewerPlayback() } }
                Column { anchors.centerIn: parent; spacing: 10
                         width: Math.min(480, parent.width - 48)
                         visible: win.viewingVideo
                                  && (win.viewerError.length > 0
                                      || viewerPlayer.mediaStatus
                                         === MM.MediaPlayer.LoadingMedia
                                      || viewerPlayer.mediaStatus
                                         === MM.MediaPlayer.BufferingMedia
                                      || viewerPlayer.mediaStatus
                                         === MM.MediaPlayer.StalledMedia)
                    Text {
                        textFormat: Text.PlainText
                        anchors.horizontalCenter: parent.horizontalCenter
                           width: parent.width; wrapMode: Text.Wrap
                           horizontalAlignment: Text.AlignHCenter
                           text: win.viewerError.length > 0
                               ? win.viewerError : qsTr("Loading\u2026")
                           color: "white"; font.family: Theme.font
                           font.pixelSize: Theme.fontSize
                           Accessible.role: Accessible.AlertMessage
                           Accessible.name: text
                           lineHeight: 1.35 }
                    GlassButton { anchors.horizontalCenter:
                                      parent.horizontalCenter
                                  visible: win.viewerError.length > 0
                                  label: qsTr("Open in Default Player")
                                  onClicked: if (win.viewing)
                                      Camera.openPhoto(win.viewing.path) } } }
            // Playback controls (videos only): transport, seek,
            // elapsed/remaining, mute, loop, rate.
            Flow { width: parent.width; spacing: 8
                  height: win.viewingVideo ? implicitHeight : 0
                  visible: win.viewingVideo
                GlassIconButton { id: playBtn;
                                  toolTipAbove: true; icon: viewerPlayer.playbackState
                                        === MM.MediaPlayer.PlayingState
                                        ? "pause" : "play"
                                  label: viewerPlayer.playbackState
                                         === MM.MediaPlayer.PlayingState
                                         ? qsTr("Pause") : qsTr("Play")
                                  anchors.verticalCenter:
                                      parent.verticalCenter
                                  onClicked: win.toggleViewerPlayback() }
                GlassButton { id: backBtn; label: qsTr("-10s")
                              anchors.verticalCenter:
                                  parent.verticalCenter
                              onClicked: win.skipViewer(-10000) }
                GlassButton { id: fwdBtn; label: qsTr("+10s")
                              anchors.verticalCenter:
                                  parent.verticalCenter
                              onClicked: win.skipViewer(10000) }
                Text {
                    textFormat: Text.PlainText
                    id: elapsedText; text: Camera.formatPlaybackTime(
                                 viewerPlayer.position)
                       color: "white"; font.family: Theme.monoFont
                       font.pixelSize: Theme.callout
                       anchors.verticalCenter: parent.verticalCenter }
                GlassSlider { id: viewerSeek
                              width: Math.max(80, parent.width - playBtn.width
                                  - backBtn.width - fwdBtn.width
                                  - elapsedText.width - remainText.width
                                  - muteBtn.width - volumeSlider.width
                                  - loopBtn.width
                                  - rateBtn.width - 72)
                              anchors.verticalCenter:
                                  parent.verticalCenter
                              from: 0
                              to: Math.max(1, viewerPlayer.duration)
                              value: viewerPlayer.position
                              showBubble: false; suffix: ""
                              enabled: viewerPlayer.seekable
                                       && viewerPlayer.duration > 0
                              label: qsTr("Seek")
                              onMoved: function(v) {
                                  viewerPlayer.position =
                                      Camera.clampPlaybackSeek(
                                          Math.round(v),
                                          viewerPlayer.duration)
                              } }
                Text {
                    textFormat: Text.PlainText
                    id: remainText; text: viewerPlayer.duration > 0
                           ? "-" + Camera.formatPlaybackTime(
                                 viewerPlayer.duration
                                 - viewerPlayer.position)
                           : "--:--"
                       color: Qt.rgba(1, 1, 1, 0.65)
                       font.family: Theme.monoFont
                       font.pixelSize: Theme.callout
                       anchors.verticalCenter: parent.verticalCenter }
                GlassIconButton { id: muteBtn;
                                  toolTipAbove: true; icon: Camera.viewerMuted
                                        || Camera.viewerVolume === 0
                                        ? "mute" : "sound"
                                  label: Camera.viewerMuted
                                         ? qsTr("Unmute")
                                         : qsTr("Mute")
                                  anchors.verticalCenter:
                                      parent.verticalCenter
                                  onClicked: Camera.setViewerMuted(!Camera.viewerMuted) }
                GlassSlider { id: volumeSlider; width: 72
                              anchors.verticalCenter:
                                  parent.verticalCenter
                              from: 0; to: 100
                              value: Math.round(
                                  Camera.viewerVolume * 100)
                              showBubble: false; suffix: "%"
                              label: qsTr("Volume")
                              onMoved: function(v) {
                                  win.setViewerVolume(v / 100)
                              } }
                GlassIconButton { id: loopBtn; icon: "repeat"
                                  toolTipAbove: true
                                  label: qsTr("Loop")
                                  selected: win.viewerLoop
                                  Accessible.checkable: true
                                  Accessible.checked: win.viewerLoop
                                  anchors.verticalCenter:
                                      parent.verticalCenter
                                  onClicked: win.viewerLoop
                                             = !win.viewerLoop }
                GlassButton { id: rateBtn; label: win.viewerRate + "\u00d7"
                              anchors.verticalCenter:
                                  parent.verticalCenter
                              onClicked: win.viewerRate =
                                  Camera.nextPlaybackRate(win.viewerRate) } }
            // Trim/export (videos only): set in/out at the
            // playhead, pick lossless-keyframe or accurate
            // re-encode, export a new file beside the original.
            Flow { width: parent.width; spacing: 8
                  height: win.viewingVideo ? implicitHeight : 0
                  visible: win.viewingVideo
                Text { text: qsTr("Trim")
                       color: "white"; font.family: Theme.font
                       font.pixelSize: Theme.callout
                       font.weight: Font.DemiBold
                       anchors.verticalCenter: parent.verticalCenter }
                GlassButton { label: qsTr("Start %1").arg(
                                  Camera.formatPlaybackTime(
                                      win.trimStartMs))
                              enabled: viewerPlayer.duration > 0
                                       && !Camera.exportActive
                              anchors.verticalCenter:
                                  parent.verticalCenter
                              onClicked: win.setTrimStart() }
                GlassButton { label: qsTr("End %1").arg(
                                  win.trimEndMs > 0
                                      ? Camera.formatPlaybackTime(
                                            win.trimEndMs)
                                      : qsTr("end"))
                              enabled: viewerPlayer.duration > 0
                                       && !Camera.exportActive
                              anchors.verticalCenter:
                                  parent.verticalCenter
                              onClicked: win.setTrimEnd() }
                GlassSegmented { id: trimModeSeg; equalWidths: false
                    anchors.verticalCenter: parent.verticalCenter
                    options: [{ label: qsTr("Lossless"),
                                value: "copy" },
                              { label: qsTr("Accurate"),
                                value: "accurate" }]
                    value: win.trimMode
                    onChanged: function(v) { win.trimMode = v } }
                GlassButton { label: Camera.trimActive
                                  ? qsTr("Exporting %1%")
                                        .arg(Math.round(
                                            Camera.trimProgress
                                            * 100))
                                  : qsTr("Export Trim")
                              primary: true
                              enabled: Camera.exportAvailable
                                       && !Camera.exportActive
                                       && viewerPlayer.duration > 0
                              anchors.verticalCenter:
                                  parent.verticalCenter
                              onClicked: if (win.viewing) {
                                  viewerPlayer.pause()
                                  win.trimNote = ""
                                  Camera.trimVideo(
                                      win.viewing.path,
                                      win.trimStartMs,
                                      win.effectiveTrimEnd(),
                                      viewerPlayer.duration,
                                      win.trimMode)
                              } }
                GlassButton { label: qsTr("Cancel")
                              visible: Camera.trimActive
                              anchors.verticalCenter:
                                  parent.verticalCenter
                              onClicked: Camera.cancelTrim() }
                Text {
                    textFormat: Text.PlainText
                    width: Math.min(parent.width, Math.max(180, parent.width - 640))
                       anchors.verticalCenter: parent.verticalCenter
                       elide: Text.ElideRight
                       text: !Camera.exportAvailable
                           ? qsTr("Trimming needs ffmpeg, which is not installed on this system.")
                           : win.trimNote.length > 0
                             ? win.trimNote
                             : win.trimMode === "copy"
                               ? qsTr("Lossless copy; the cut may start at the keyframe before Start.")
                               : qsTr("Re-encodes for a frame-accurate cut; slower.")
                       color: Qt.rgba(1, 1, 1, 0.65)
                       font.family: Theme.font
                       font.pixelSize: Theme.callout } }
            // Effect export (videos only): the stills effects
            // baked into a new copy of the whole video. Always
            // a re-encode; the original stays untouched.
            Flow { width: parent.width; spacing: 8
                  height: win.viewingVideo ? implicitHeight : 0
                  visible: win.viewingVideo
                Text { text: qsTr("Effect")
                       color: "white"; font.family: Theme.font
                       font.pixelSize: Theme.callout
                       font.weight: Font.DemiBold
                       anchors.verticalCenter: parent.verticalCenter }
                GlassSegmented { id: videoEffectSeg
                    equalWidths: false
                    anchors.verticalCenter: parent.verticalCenter
                    options: [{ label: qsTr("Mono"),
                                value: "mono" },
                              { label: qsTr("Sepia"),
                                value: "sepia" },
                              { label: qsTr("Vivid"),
                                value: "vivid" }]
                    value: win.videoEffect
                    onChanged: function(v) {
                        win.videoEffect = v } }
                GlassButton { label: Camera.effectExportActive
                                  ? qsTr("Exporting %1%")
                                        .arg(Math.round(
                                            Camera.exportProgress
                                            * 100))
                                  : qsTr("Export with Effect")
                              primary: true
                              enabled: Camera.exportAvailable
                                       && !Camera.exportActive
                                       && viewerPlayer.duration > 0
                              anchors.verticalCenter:
                                  parent.verticalCenter
                              onClicked: if (win.viewing) {
                                  viewerPlayer.pause()
                                  win.trimNote = ""
                                  Camera.exportVideoEffect(
                                      win.viewing.path,
                                      win.videoEffect,
                                      viewerPlayer.duration)
                              } }
                GlassButton { label: qsTr("Cancel")
                              visible: Camera.effectExportActive
                              anchors.verticalCenter:
                                  parent.verticalCenter
                              onClicked: Camera.cancelExport() }
                Text {
                    textFormat: Text.PlainText
                    width: Math.min(parent.width, Math.max(180, parent.width - 560))
                       anchors.verticalCenter: parent.verticalCenter
                       elide: Text.ElideRight
                       text: !Camera.exportAvailable
                           ? qsTr("Effect export needs ffmpeg, which is not installed on this system.")
                           : win.trimNote.length > 0
                             ? win.trimNote
                             : qsTr("Writes a new copy with the effect baked in (re-encoded); the original is unchanged.")
                       color: Qt.rgba(1, 1, 1, 0.65)
                       font.family: Theme.font
                       font.pixelSize: Theme.callout } } }
        // F4: no click-to-close -- image/chrome clicks never
        // dismiss (macOS Photos/QuickTime); Close/Esc only.
    }
    GlassContextMenu { id: recentMenu
        model: [{ label: qsTr("View"), id: "view" },
                { label: qsTr("Open in Default App"), id: "open" },
                { separator: true },
                { label: qsTr("Move to Trash"), id: "trash",
                  danger: true }]
        onTriggered: function(index, id) {
            if (!win.menuItem) return
            if (id === "view") win.viewing = win.menuItem
            else if (id === "open")
                Camera.openPhoto(win.menuItem.path)
            else if (id === "trash") {
                win.viewing = win.menuItem
                trashDialog.open()
            }
        } }
    GlassDialog {
        id: trashDialog
        destructive: true
        title: qsTr("Move to Trash?")
        message: win.viewing
            ? qsTr("\u201c%1\u201d will move to the system trash. "
                   + "You can restore it from there.").arg(win.viewing.name)
            : ""
        confirmLabel: qsTr("Move to Trash")
        onConfirmed: if (win.viewing) {
            var p = win.viewing.path
            win.closeViewer()
            Camera.moveToTrash(p)
        }
    }
    Shortcut { sequence: "Escape"
               enabled: !trashDialog.shown
                        && (win.viewing !== null || win.countdown > 0
                        || win.panelOpen || Camera.burstActive)
               onActivated: Camera.burstActive ? Camera.cancelBurst()
                            : win.countdown > 0 ? win.cancelCountdown()
                            : win.viewing !== null ? win.closeViewer()
                            : win.closePanel() }
    Shortcut { sequence: "Space"
               enabled: win.viewing === null && !win.panelOpen
                        && win.focusIsBare()
               onActivated: win.countdown > 0 ? win.cancelCountdown()
                                              : win.shoot() }
    Shortcut { sequence: "Space"
               enabled: win.viewingVideo && !trashDialog.shown
                        && win.focusIsBare()
               onActivated: win.toggleViewerPlayback() }
    Shortcut { sequence: "K"; enabled: win.viewingVideo && !trashDialog.shown
                   && win.focusIsBare()
               onActivated: win.toggleViewerPlayback() }
    Shortcut { sequence: "J"; enabled: win.viewingVideo && !trashDialog.shown
                   && win.focusIsBare()
               onActivated: win.skipViewer(-10000) }
    Shortcut { sequence: "L"; enabled: win.viewingVideo && !trashDialog.shown
                   && win.focusIsBare()
               onActivated: win.skipViewer(10000) }
    Shortcut { sequence: "I"; enabled: win.viewingVideo && !trashDialog.shown
                   && win.focusIsBare()
               onActivated: win.setTrimStart() }
    Shortcut { sequence: "O"; enabled: win.viewingVideo && !trashDialog.shown
                   && win.focusIsBare()
               onActivated: win.setTrimEnd() }
    Shortcut { sequence: "M"; enabled: win.viewingVideo && !trashDialog.shown
                   && win.focusIsBare()
               onActivated: Camera.setViewerMuted(!Camera.viewerMuted) }
    // Arrow shortcuts must not steal keys from a focused seek /
    // volume slider (Left/Right there scrub, Up/Down set level);
    // everywhere else in the viewer they step / adjust as before.
    Shortcut { sequence: "Up"; enabled: win.viewingVideo && !trashDialog.shown
                   && win.roleOf(win.activeFocusItem)
                      !== Accessible.Slider
               onActivated: win.setViewerVolume(
                   Camera.viewerVolume + 0.1) }
    Shortcut { sequence: "Down"; enabled: win.viewingVideo && !trashDialog.shown
                   && win.roleOf(win.activeFocusItem)
                      !== Accessible.Slider
               onActivated: win.setViewerVolume(
                   Camera.viewerVolume - 0.1) }
    Shortcut { sequence: "Left"; enabled: win.viewing !== null && !trashDialog.shown
                   && win.roleOf(win.activeFocusItem)
                      !== Accessible.Slider
               onActivated: win.stepViewing(-1) }
    Shortcut { sequence: "Right"; enabled: win.viewing !== null && !trashDialog.shown
                   && win.roleOf(win.activeFocusItem)
                      !== Accessible.Slider
               onActivated: win.stepViewing(1) }
    // F3: bare cycles only with no panel/viewer, bare focus and
    // a device present (capsule/mode pill hidden otherwise);
    // every cycle announces its new value.
    Shortcut { sequence: "G"
               enabled: win.viewing === null && !win.panelOpen
                        && !!win.device && win.focusIsBare()
               onActivated: { win.showGrid = !win.showGrid
                   win.announce(win.showGrid ? qsTr("Grid on")
                                             : qsTr("Grid off")) } }
    Shortcut { sequence: "T"
               enabled: win.viewing === null && !win.panelOpen
                        && !!win.device && win.focusIsBare()
               onActivated: { win.timerSeconds =
                   win.timerSeconds === 0 ? 3
                   : (win.timerSeconds === 3 ? 10 : 0)
                   win.announce(win.timerSeconds === 0
                       ? qsTr("Timer off")
                       : qsTr("Timer %1 seconds")
                             .arg(win.timerSeconds)) } }
    Shortcut { sequence: "B"
               enabled: win.viewing === null && !win.panelOpen
                        && !!win.device && win.focusIsBare()
               onActivated: { win.burstCount =
                   win.burstCount === 1 ? 5
                   : (win.burstCount === 5 ? 10
                      : (win.burstCount === 10 ? 20 : 1))
                   win.announce(win.burstCount === 1
                       ? qsTr("Burst off")
                       : qsTr("Burst %1 photos")
                             .arg(win.burstCount)) } }
    Shortcut { sequence: "Shift+B"
               enabled: win.viewing === null && !win.panelOpen
                        && !!win.device && win.focusIsBare()
               onActivated: { win.burstIntervalMs =
                   win.burstIntervalMs === 0 ? 500
                   : (win.burstIntervalMs === 500 ? 1000
                      : (win.burstIntervalMs === 1000 ? 2000
                         : (win.burstIntervalMs === 2000 ? 5000
                            : (win.burstIntervalMs === 5000
                                   ? 10000 : 0))))
                   win.announce(qsTr("Burst interval %1")
                       .arg(win.burstIntervalMs === 0
                            ? qsTr("fastest")
                            : qsTr("%1 seconds")
                                  .arg(win.burstIntervalMs / 1000))) } }
    Shortcut { sequence: "E"
               enabled: win.viewing === null && !win.panelOpen
                        && !!win.device && win.focusIsBare()
               onActivated: { win.effect =
                   win.effect === "" ? "mono"
                   : (win.effect === "mono" ? "sepia"
                      : (win.effect === "sepia" ? "vivid" : ""))
                   win.announce(win.effect === ""
                       ? qsTr("Effect none")
                       : qsTr("Effect %1").arg(win.effect)) } }
    Shortcut { sequence: "V"
               enabled: win.viewing === null && !win.panelOpen
                        && !!win.device && win.focusIsBare()
               onActivated: { win.setMode(win.mode === "video"
                                        ? "photo" : "video")
                   win.announce(win.mode === "video"
                                ? qsTr("Video mode")
                                : qsTr("Photo mode")) } }
    Shortcut { sequence: "P"
               enabled: win.viewing === null && Camera.recording
                        && win.focusIsBare()
               onActivated: Camera.togglePauseRecording() }
    Shortcut { sequence: "I"
               enabled: win.viewing === null && win.focusIsBare()
               onActivated: win.panelOpen ? win.closePanel()
                                          : (win.panelOpen = true) }
    Shortcut { sequence: "Ctrl+R"
               onActivated: { Camera.refresh(); win.pickDefaultDevice() } }
}
