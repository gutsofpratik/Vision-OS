import QtQuick
import GlassUI
// Multiline transcript surface (terminal copy): profile colours + font
// size, find-selection scrolling. Borderless — the pane is the surface.
Rectangle {
    id: root
    property string text: ""
    // VT grid render: rich SGR spans, no wrap (grid lines are
    // already cols wide; wrapping would shear curses screens).
    property string richText: ""
    readonly property real contentY: flick.contentY
    // Exact rendered row height in px. Main's grid math
    // (paneRows, PTY cell size, inline-input y/height, mouse->line)
    // all assume round(fontSize * 1.35); the document leading is
    // pinned to the same fixed pixels below, so rendered lines and
    // math cannot drift apart. (Measuring the natural line height
    // here instead left the two disagreeing by ~2px per row.)
    readonly property real lineHeight: Math.round(root.fontSize * 1.35)
    // Measured cell width, not an estimate: the 0.62 guess put
    // the cursor/input visibly off the prompt glyphs.
    readonly property real charWidth: metrics.advanceWidth > 0
        ? metrics.advanceWidth : root.fontSize * 0.62
    TextMetrics { id: metrics; text: "M"
        font.family: root.fontFamily.length > 0 ? root.fontFamily
            : (root.mono ? Theme.monoFont : Theme.font)
        font.pixelSize: root.fontSize }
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
    onFontSizeChanged: Leading.applyFixed(area.textDocument,
                                         root.lineHeight)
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
    function scrollBy(dy) {
        flick.contentY = Math.max(0, Math.min(
            flick.contentY + dy,
            Math.max(0, flick.contentHeight - flick.height))) }
    signal clicked()
    function selectAll() { area.selectAll() }
    // batch637 F4: rendered plain text -- find offsets and
    // TextEdit selection share this coordinate space (rich
    // span markup never shifts them).
    function plainText() { return area.getText(0, area.length) }
    // Scroll so plainText line `line` is at the top (prompt-mark
    // jump). Line height is the same estimate the inline input uses.
    function scrollToLine(line) {
        var maxY = Math.max(0, flick.contentHeight - flick.height)
        flick.contentY = Math.max(0, Math.min(line * root.lineHeight - 10, maxY)) }
    color: root.bgColor
    radius: 0
    border.width: 0
    Flickable { id: flick; anchors.fill: parent; clip: true
        contentWidth: width; contentHeight: area.implicitHeight
        TextEdit { id: area; width: parent.width; readOnly: root.readOnly
            text: root.richText.length > 0 ? root.richText : root.text
            textFormat: root.richText.length > 0 ? TextEdit.RichText
                                                  : TextEdit.PlainText
            color: root.fgColor; selectionColor: root.selectionColor
            selectedTextColor: root.fgColor
            font.family: root.fontFamily.length > 0 ? root.fontFamily : (root.mono ? Theme.monoFont : Theme.font)
            font.pixelSize: root.fontSize
            // TextEdit has no lineHeight property (fatal); fixed
            // pixel leading on the document, exactly root.lineHeight.
            Component.onCompleted:
                Leading.applyFixed(area.textDocument, root.lineHeight)
            Accessible.role: Accessible.StaticText
            Accessible.name: qsTr("Terminal output")
            wrapMode: root.richText.length > 0 ? TextEdit.NoWrap : TextEdit.Wrap
            selectByMouse: true
            // Selection must not steal keyboard focus from the
            // terminal input: report the click, Main refocuses.
            onActiveFocusChanged: if (activeFocus) root.clicked()
            onTextChanged: root.textEdited() } }
}
