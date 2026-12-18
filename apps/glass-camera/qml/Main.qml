pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
import GlassUI
import GlassCamera
// Camera — full-bleed stage, floating glass control capsule, no side
// slab. Devices are probed with V4L2 (name/driver/formats are the
// kernel's words); the shutter runs a real V4L2 stream and saves a
// JPEG into ~/Pictures. No live preview in this build, so the stage
// stays dark and says so instead of faking a viewfinder.
GlassWindow {
    id: win
    width: 1120; height: 760; minimumWidth: 760; minimumHeight: 540; visible: true; title: qsTr("Camera")
    color: "transparent"
    Component.onCompleted: {
        Theme.dark = Prefs.dark; Theme.accent = Prefs.accent
        Theme.glassAlpha = Prefs.glassAlpha
        Theme.reduceTransparency = Prefs.reduceTransparency
        Theme.reduceMotion = Prefs.reduceMotion
        win.pickDefaultDevice()
    }

    property string selectedDevice: ""
    property string mode: "photo"      // photo | video (video unavailable)
    property int timerSeconds: 0       // 0 | 3 | 10
    property int countdown: 0
    property bool showGrid: false
    property bool panelOpen: false
    property var viewing: null         // recent photo map or null
    property string resolution: "1280x720"
    property string saveFormat: "jpg"
    property bool mirror: false
    function captureNow() {
        var parts = win.resolution.split("x")
        Camera.captureStill(win.selectedDevice, parseInt(parts[0]),
                            parseInt(parts[1]), win.mirror, win.saveFormat)
    }
    function cancelCountdown() {
        countdownTimer.stop(); win.countdown = 0
    }
    function stepViewing(dir) {
        var list = Camera.recentPhotos
        if (!win.viewing || list.length === 0) return
        var at = -1
        for (var i = 0; i < list.length; i++)
            if (list[i].path === win.viewing.path) at = i
        if (at >= 0)
            win.viewing = list[(at + dir + list.length) % list.length]
    }

    readonly property var device: {
        var list = Camera.deviceDetails
        for (var i = 0; i < list.length; i++)
            if (list[i].path === win.selectedDevice) return list[i]
        return null
    }
    readonly property bool canCapture: !!win.device && win.device.capture
                                       && !Camera.capturing
                                       && win.countdown === 0
    function pickDefaultDevice() {
        var list = Camera.deviceDetails
        // Keep the user's chosen device across refreshes.
        for (var k = 0; k < list.length; k++)
            if (list[k].path === win.selectedDevice) return
        for (var i = 0; i < list.length; i++)
            if (list[i].capture) { win.selectedDevice = list[i].path; return }
        win.selectedDevice = list.length > 0 ? list[0].path : ""
    }
    function shoot() {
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
            if (!win.device) win.pickDefaultDevice()
            if (Camera.lastCapture.length > 0
                    && Camera.lastCapture !== win.seenCapture) {
                win.seenCapture = Camera.lastCapture
                flashAnim.restart()
            }
        }
    }

    component LocalIcon: Canvas {
        id: li; property string kind: ""; property color stroke: Theme.text
        width: 18; height: 18
        onKindChanged: requestPaint(); onStrokeChanged: requestPaint()
        onPaint: { var c = getContext("2d"); c.reset(); c.scale(width / 18, height / 18)
            c.strokeStyle = li.stroke; c.fillStyle = li.stroke
            c.lineWidth = 1.6; c.lineCap = "round"; c.lineJoin = "round"
            if (li.kind === "camera") {
                c.strokeRect(2, 6, 14, 9); c.beginPath()
                c.moveTo(6, 6); c.lineTo(7.5, 3.5); c.lineTo(10.5, 3.5)
                c.lineTo(12, 6); c.stroke()
                c.beginPath(); c.arc(9, 10.5, 3, 0, Math.PI * 2); c.stroke()
            } else { // refresh
                c.beginPath(); c.arc(9, 9, 6, -0.4, Math.PI * 1.45); c.stroke()
                c.beginPath(); c.moveTo(15.4, 3.4); c.lineTo(15.2, 7.2)
                c.lineTo(11.6, 6.4); c.stroke()
            } }
    }
    component FormatChip: Rectangle {
        id: chip
        property string label: ""
        property bool good: false
        width: chipText.implicitWidth + 20; height: 24; radius: 12
        color: chip.good ? Qt.rgba(0.2, 0.75, 0.4, 0.20)
                         : Qt.rgba(1, 1, 1, 0.10)
        border.color: Qt.rgba(1, 1, 1, 0.22); border.width: 1
        Text { id: chipText; anchors.centerIn: parent; text: chip.label
               color: "white"; font.family: Theme.monoFont
               font.pixelSize: Theme.subhead }
    }

    // ---- full-bleed stage --------------------------------------------
    Rectangle {
        id: stage
        anchors.fill: parent; clip: true
        color: "#0b0b0f"
        // Rule-of-thirds guide (composition aid, not a preview).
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
            anchors.centerIn: parent; spacing: 10
            visible: win.countdown === 0
            width: Math.min(460, stage.width - 80)
            LocalIcon { anchors.horizontalCenter: parent.horizontalCenter
                        kind: "camera"; width: 47; height: 47
                        stroke: Qt.rgba(1, 1, 1, 0.55) }
            Item { width: 1; height: 16 }
            Text { anchors.horizontalCenter: parent.horizontalCenter
                   text: !win.device ? qsTr("No camera detected")
                         : win.device.capture ? qsTr("Camera ready")
                                              : qsTr("This device cannot capture")
                   color: "white"; font.family: Theme.font
                   font.pixelSize: Theme.title2; font.weight: Font.DemiBold }
            Text { width: parent.width; wrapMode: Text.Wrap
                   horizontalAlignment: Text.AlignHCenter
                   text: !win.device
                       ? qsTr("Connect a camera, then refresh.")
                       : win.device.error ? win.device.error
                       : qsTr("%1 is ready. The shutter saves a photo to Pictures; "
                              + "live preview is not available yet.")
