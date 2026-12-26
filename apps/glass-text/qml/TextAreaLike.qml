import QtQuick
import GlassUI
import GlassTextEditor
// Doc singleton is this module's own (GlassTextEditor).
// Multiline editor surface (text-editor copy): exposes the QTextDocument
// for the C++ syntax highlighter, wrap/mono/font-size, cursor-keep-
// visible. Borderless near-opaque content, generous margins, measured
// line length, relaxed line height.
Rectangle {
    id: root
    property alias text: area.text
    property alias cursorPosition: area.cursorPosition
    property alias selectedText: area.selectedText
    property alias selectionStart: area.selectionStart
    property alias selectionEnd: area.selectionEnd
    property alias textDocument: area.textDocument
    property alias canUndo: area.canUndo
    property alias canRedo: area.canRedo
    function undo() { area.undo() }
    function redo() { area.redo() }
    property bool readOnly: false
    property bool mono: false
    property bool wrap: true
    property int fontSize: 13
    signal textEdited()
    // Tab / Shift+Tab over a multi-line selection indent the
    // block (handled by the window's transform); a plain Tab
    // with no multi-line selection still inserts a tab.
    signal indentRequested(bool outdent)
    function select(start, end) { area.forceActiveFocus(); area.select(start, end) }
    function selectAndShow(start, end) {
        area.forceActiveFocus(); area.select(start, end)
        // positionToRectangle is relative to the TextEdit, which
        // sits area.y below the Flickable content origin — the
        // cursor handler below accounts for it, and this must
        // too or Find / Go to Line landings scroll 28px short.
        var r = area.positionToRectangle(start)
        if (r.y + area.y < flick.contentY)
            flick.contentY = Math.max(0, r.y + area.y - 24)
        else if (r.y + area.y + r.height > flick.contentY + flick.height)
            flick.contentY = r.y + area.y + r.height - flick.height + 24
    }
    function scrollToEnd() { flick.contentY = Math.max(0, flick.contentHeight - flick.height) }
    // Callers do editor.forceActiveFocus() (open, tab switch,
    // find-close): that lands on this Rectangle, and without
    // forwarding the keyboard goes nowhere -- typing was dead
    // until the user clicked exactly on existing text.
    onActiveFocusChanged: if (activeFocus) area.forceActiveFocus()
    // Material law: content is the pure opaque surface (white
    // light / #262626 dark), seamless with the window body --
    // the old hardcoded #1e1e1e + separator box read as a
    // near-black slab older than the rest of the system, and
    // a step darker than the sidebar/content relationship.
    // Only the sidebar is transparent/frosted.
    color: Theme.contentSurface
    radius: 0
    border.width: 0
    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
    clip: true
    // The whole page is the editor (see TextEdit height below):
    // a previous empty-page MouseArea sat at z:-1 BEHIND the
    // Flickable, which consumed every press on the empty page
    // first, so clicks below the text never focused anything
    // and typing stayed dead on a fresh document (Pratik
    // Dec 23, after the Dec 20 attempt).
    Flickable { id: flick; anchors.fill: parent; clip: true
        contentWidth: root.wrap ? width
                                : Math.max(width, area.implicitWidth + 56)
        // Bottom room so the floating format capsule never covers
        // the last line when scrolled to the end.
        contentHeight: area.implicitHeight + 84
        TextEdit { id: area
            // Generous page margins (mac TextEdit plain text):
            // text never starts at the window edge.
            x: 28
            y: 20
            width: root.wrap ? flick.width - 56
                             : Math.max(flick.width - 56, implicitWidth)
            // Fill the page height, not just the text height:
            // clicking anywhere on the page focuses and places
            // the caret (Translate/Notes grammar), instead of
            // only the lines that already contain text.
            height: Math.max(flick.height - 40, implicitHeight)
            readOnly: root.readOnly
            selectByMouse: true
            selectByKeyboard: true
            activeFocusOnTab: true
            cursorVisible: true
            Accessible.role: Accessible.EditableText
            Accessible.name: qsTr("Document text")
            // No TextEdit.lineHeight in QML (fatal); leading is
            // merged into block formats by the backend.
            Component.onCompleted: Doc.applyLineHeight(textDocument, 1.4)
            cursorDelegate: Rectangle {
                width: 2; color: Theme.text
                visible: area.activeFocus }
            color: Theme.text
            selectionColor: Theme.selection
            selectedTextColor: Theme.text
            font.family: root.mono ? Theme.monoFont : Theme.font
            font.pixelSize: root.fontSize
            wrapMode: root.wrap ? TextEdit.Wrap : TextEdit.NoWrap
            onTextChanged: { Doc.applyLineHeight(textDocument, 1.4)
                             root.textEdited() }
            Keys.onTabPressed: function(event) {
                if (area.selectedText.indexOf("\n") >= 0) {
                    root.indentRequested(false)
                    event.accepted = true
                } else event.accepted = false }
            Keys.onBacktabPressed: function(event) {
                root.indentRequested(true)
                event.accepted = true }
            onCursorPositionChanged: {
                var r = area.positionToRectangle(area.cursorPosition)
                if (r.y + area.y < flick.contentY)
                    flick.contentY = Math.max(0, r.y + area.y - 16)
                else if (r.y + area.y + r.height > flick.contentY + flick.height)
                    flick.contentY = r.y + area.y + r.height - flick.height + 16
                if (!root.wrap) {
                    if (r.x + area.x < flick.contentX)
                        flick.contentX = Math.max(0, r.x + area.x - 16)
                    else if (r.x + area.x > flick.contentX + flick.width)
                        flick.contentX = r.x + area.x - flick.width + 32 } } } }
    // Overlay scrollbar: thin thumb at the trailing edge, present
    // only when the document actually scrolls (no reserved gutter).
    Rectangle { anchors.right: parent.right; anchors.rightMargin: 3
                width: 5; radius: 2.5; z: 5
                visible: flick.contentHeight > flick.height
                height: Math.max(36, flick.height * flick.height
                                     / Math.max(1, flick.contentHeight))
                y: (flick.height - height)
                   * Math.max(0, Math.min(1, flick.contentY
                       / Math.max(1, flick.contentHeight - flick.height)))
                color: Theme.dark ? Qt.rgba(1, 1, 1, 0.28)
                                  : Qt.rgba(0, 0, 0, 0.24)
                opacity: flick.moving || flick.flicking ? 1 : 0.55
                Behavior on opacity { NumberAnimation {
                    duration: Theme.fadeMs } } }
}
