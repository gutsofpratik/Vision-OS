import QtQuick
import GlassUI
// Multiline transcript surface (terminal copy): profile colours + font
// size, find-selection scrolling. Borderless — the pane is the surface.
Rectangle {
    id: root
    property alias text: area.text
    property alias cursorPosition: area.cursorPosition
    property alias selectedText: area.selectedText
    property alias selectionStart: area.selectionStart
    property alias selectionEnd: area.selectionEnd
    property bool readOnly: false
    property bool mono: false
    property string fontFamily: ""
    property color bgColor: Theme.dark ? "#101014" : "#ffffff"
    property color fgColor: Theme.text
    property color selectionColor: Theme.selection
    property int fontSize: 13
    // End-of-transcript position in viewport coordinates, so the
    // command input can sit inline right after the shell prompt.
    readonly property rect endRect: {
        var deps = [flick.width, area.implicitHeight] // rewrap/resize
        var r = area.positionToRectangle(area.length)
        return Qt.rect(r.x, r.y - flick.contentY, r.width, r.height) }
    signal textEdited()
    function select(start, end) { area.forceActiveFocus(); area.select(start, end) }
    function selectAndShow(start, end) {
        area.select(start, end)
        var r = area.positionToRectangle(start)
        if (r.y < flick.contentY) flick.contentY = Math.max(0, r.y - 20)
        else if (r.y + r.height > flick.contentY + flick.height)
            flick.contentY = r.y + r.height - flick.height + 20
    }
    function scrollToEnd() { flick.contentY = Math.max(0, flick.contentHeight - flick.height) }
    color: root.bgColor
    radius: 0
    border.width: 0
    Flickable { id: flick; anchors.fill: parent; clip: true
        contentWidth: width; contentHeight: area.implicitHeight
        TextEdit { id: area; width: parent.width; readOnly: root.readOnly
            color: root.fgColor; selectionColor: root.selectionColor
            selectedTextColor: root.fgColor
            font.family: root.fontFamily.length > 0 ? root.fontFamily : (root.mono ? Theme.monoFont : Theme.font)
            font.pixelSize: root.fontSize; wrapMode: TextEdit.Wrap
            onTextChanged: root.textEdited() } }
}
