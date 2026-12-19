import QtQuick
Rectangle {
    id: root
    property alias text: input.text
    property string placeholder: ""
    readonly property bool _hasPlaceholder: root.placeholder.length > 0
    readonly property bool _empty: input.text.length === 0
    readonly property bool _showPlaceholder:
        root._empty && root._hasPlaceholder
    signal accepted()
    // Edit-menu compat (Team7 polish8): GlassWindow's Edit fallback
    // calls these on the focused item; forward to the inner input.
    function copy() { input.copy() }
    function cut() { input.cut() }
    function paste() { input.paste() }
    function selectAll() { input.selectAll() }
    function undo() { input.undo() }
    function redo() { input.redo() }
    activeFocusOnTab: true
    onActiveFocusChanged: if (activeFocus) input.forceActiveFocus()
    implicitWidth: 220; implicitHeight: Theme.fieldH; radius: Theme.radiusCapsule
    color: Theme.capsule; border.color: input.activeFocus ? Theme.accent : Theme.hairline; border.width: 1
    TextInput { id: input; anchors.fill: parent; anchors.leftMargin: Theme.space10; anchors.rightMargin: Theme.space10
                verticalAlignment: TextInput.AlignVCenter; clip: true
                color: Theme.text; font.family: Theme.font; font.pixelSize: Theme.fontSize
                selectionColor: Theme.selection
                selectedTextColor: Theme.text
                onAccepted: root.accepted() }
    // Placeholder is a plain Text toggled by visible: the Loader
    // version destroyed/recreated it on every empty<->typed flip
    // (search fields hit that per clear), for one Text object.
    Text { visible: root._showPlaceholder
           x: Theme.space10; width: root.width - Theme.space10 * 2
           anchors.verticalCenter: parent.verticalCenter
           elide: Text.ElideRight
           // Hidden placeholder carries no text: no layout/elide
           // work while the field has content.
           text: root._showPlaceholder ? root.placeholder : ""
           color: Theme.muted; font.family: Theme.font; font.pixelSize: Theme.fontSize }
}
