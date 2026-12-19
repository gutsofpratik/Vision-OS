import QtQuick
Rectangle {
    id: root
    property alias text: input.text
    property alias echoMode: input.echoMode
    property alias readOnly: input.readOnly
    property alias inputMethodHints: input.inputMethodHints
    property alias maximumLength: input.maximumLength
    property alias validator: input.validator
    property string placeholder: ""
    // AT name when the placeholder is not a label (search
    // fields announced their hint as their name).
    property string label: ""
    readonly property bool _hasPlaceholder: root.placeholder.length > 0
    readonly property bool _empty: input.text.length === 0
    readonly property bool _showPlaceholder:
        root._empty && root._hasPlaceholder
    // Input + placeholder shared the same width expr per resize.
    readonly property real _innerW: Math.max(0,
        root.width - Theme.space10 * 2)
    signal accepted()
    // Edit-menu compat (Team7 polish8): GlassWindow's Edit fallback
    // calls these on the focused item; forward to the inner input.
    function copy() { input.copy() }
    function cut() { input.cut() }
    function paste() { input.paste() }
    function selectAll() { input.selectAll() }
    function undo() { input.undo() }
    function redo() { input.redo() }
    activeFocusOnTab: root.enabled
    onActiveFocusChanged: if (activeFocus && root.enabled)
                              input.forceActiveFocus()
    Accessible.role: Accessible.EditableText
    Accessible.name: root.label.length > 0 ? root.label
                     : root._hasPlaceholder ? root.placeholder
                     : qsTr("Text field")
    Accessible.readOnly: input.readOnly
    Accessible.focusable: root.enabled
    implicitWidth: 220; implicitHeight: Theme.fieldH; radius: Theme.radiusCapsule
    // 1px subtle neutral focus border (no blue outline).
    color: root.enabled ? Theme.capsule : Theme.disabledCapsule
    // Field exception to focus-visible: the border IS the focus
    // affordance (mac shows it on click), so no keyboardFocus gate.
    border.color: input.activeFocus && root.enabled ? Theme.focusRing : Theme.hairline
    border.width: Theme.hairlineWidth
    // Padding click focuses too: only the inner input strip
    // was clickable, so clicking the capsule edge did nothing.
    // Under the input (declared first), so text clicks and
    // selection still land on the TextInput itself.
    MouseArea { width: root.width; height: root.height
                enabled: root.enabled
                onPressed: Theme.keyboardFocus = false
                onClicked: input.forceActiveFocus() }
    TextInput { id: input; x: Theme.space10; height: root.height
                enabled: root.enabled
                width: root._innerW
                verticalAlignment: TextInput.AlignVCenter; clip: true
                // TextInput defaults selectByMouse:false --
                // drag-selecting field text did nothing.
                selectByMouse: true
                // Disabled text drops to disabledText (was full
                // Theme.text: a disabled field read as editable);
                // cursor follows text (default black vanished on
                // the dark capsule).
                color: root.enabled ? Theme.text : Theme.disabledText
                // No cursorColor on QtQuick TextInput (that is a
                // Controls TextField property): assigning it made
                // the whole type unavailable on Qt 6.4, so every
                // field in every app failed to load. The caret is
                // a delegate: 1px, Theme.text so it survives the
                // dark capsule (default black vanished there).
                cursorDelegate: Rectangle {
                    width: 1
                    color: root.enabled ? Theme.text
                                        : Theme.disabledText
                }
                font.family: Theme.font; font.pixelSize: Theme.fontSize
                selectionColor: Theme.selection
                selectedTextColor: Theme.text
                // Typing is keyboard modality: Tabbing out of the
                // field must ring the next control. (Tab itself is
                // consumed by the focus chain before Keys sees it
                // on a TextInput, so any key press counts.)
                Keys.onPressed: Theme.keyboardFocus = true
                onAccepted: root.accepted() }
    // Placeholder is a plain Text toggled by visible: the Loader
    // version destroyed/recreated it on every empty<->typed flip
    // (search fields hit that per clear), for one Text object.
    Text { visible: root._showPlaceholder
           x: Theme.space10; width: root._innerW
           y: (root.height - height) / 2
           elide: Text.ElideRight
           // Hidden placeholder carries no text: no layout/elide
           // work while the field has content.
           text: root._showPlaceholder ? root.placeholder : ""
           color: root.enabled ? Theme.muted : Theme.disabledText; font.family: Theme.font; font.pixelSize: Theme.fontSize }
}
