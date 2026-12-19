import QtQuick
import GlassUI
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
    property int fontSize: 15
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
    color: Theme.contentGlass
    radius: Theme.radiusCard
    border.width: area.activeFocus ? 1 : 1
    border.color: area.activeFocus ? Theme.focusRing : Theme.separator
    Behavior on color { ColorAnimation { duration: Theme.fadeMs } }
    Behavior on border.color { ColorAnimation { duration: Theme.hoverMs } }
    clip: true
    Flickable { id: flick; anchors.fill: parent; clip: true
        contentWidth: root.wrap ? width
                                : Math.max(width, area.implicitWidth + 96)
        // Bottom room so the floating format capsule never covers
        // the last line when scrolled to the end.
        contentHeight: area.implicitHeight + 108
        Text { visible: area.text.length === 0
               x: area.x; y: area.y; width: area.width
               wrapMode: Text.Wrap; lineHeight: 1.4
               text: qsTr("Start typing…")
               color: Theme.muted
               font.family: root.mono ? Theme.monoFont : Theme.font
               font.pixelSize: root.fontSize }
        TextEdit { id: area
            // Generous margins; prose measure capped and centred.
            x: root.wrap ? Math.max(48, (flick.width - width) / 2) : 48
            y: 28
            width: root.wrap ? Math.min(flick.width - 96, 760)
                             : Math.max(flick.width - 96, implicitWidth)
            readOnly: root.readOnly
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
