pragma ComponentBehavior: Bound
import QtQuick
// GlassChevron: canonical control (formerly Team8Chevron, polish8).
// No-bounce spring, interruptible, RM0/RM1, keyboard+focus.
Item {
    id: chev
    property bool expanded: false
    property color color: Theme.muted
    property bool reduceMotion: Theme.reduceMotion
    implicitWidth: 13
    implicitHeight: 13
    property GlassSpring _rot: GlassSpring {
        response: 0.18
        epsilon: 0.1
        reduceMotion: chev.reduceMotion
        onValueChanged: glyph.rotation = value
    }
    onColorChanged: glyph._repaint()
    onExpandedChanged: chev._rot.setTarget(chev.expanded ? 90 : 0)
    Component.onCompleted: {
        chev._rot.jumpTo(chev.expanded ? 90 : 0)
        glyph.rotation = chev.expanded ? 90 : 0
    }
    Canvas {
        id: glyph
        anchors.fill: parent
        antialiasing: true
        transformOrigin: Item.Center
        onPaint: {
            _paintedSig = chev.color + "|" + width + "x" + height
            var ctx = getContext("2d")
            ctx.reset()
            ctx.strokeStyle = chev.color
            ctx.lineWidth = 1.8
            ctx.lineCap = "round"
            ctx.lineJoin = "round"
            ctx.beginPath()
            ctx.moveTo(width * 0.38, height * 0.24)
            ctx.lineTo(width * 0.64, height * 0.5)
            ctx.lineTo(width * 0.38, height * 0.76)
            ctx.stroke()
        }
        renderStrategy: Canvas.Cooperative
        renderTarget: Canvas.FramebufferObject
        property bool _queued: false
        property string _paintedSig: ""
        function _repaint() {
            if (_paintedSig !== ""
                    && _paintedSig === chev.color + "|" + width + "x" + height)
                return
            if (_queued || !visible || width <= 0 || height <= 0) return
            _queued = true
            Qt.callLater(function() { _queued = false
                if (visible && width > 0 && height > 0) requestPaint() })
        }
        onWidthChanged: _repaint()
        onHeightChanged: _repaint()
        onVisibleChanged: _repaint()
    }
    function stepForTest(dtMs) { chev._rot.stepForTest(dtMs) }

}
