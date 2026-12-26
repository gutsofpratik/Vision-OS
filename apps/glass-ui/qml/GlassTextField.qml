import QtQuick
// Text field (video-study 29 P1-9): form fields are soft
// rectangles with a 2px app-accent focus ring + soft glow (Notes
// sheet 08:03), search fields keep the capsule. Leading icon slot
// (magnifier for search), optional clear button, hover step,
// disabled via tokens -- none of which existed before; the old
// field was a 1px-border capsule with no enabled/hover state.
Rectangle {
    id: root
    property alias text: input.text
    property alias echoMode: input.echoMode
    property alias readOnly: input.readOnly
    property alias inputMethodHints: input.inputMethodHints
    property alias maximumLength: input.maximumLength
    property alias validator: input.validator
    property string placeholder: ""
    property string label: "" // Accessible name override
    property string icon: ""          // leading GlassIcon name, "" = none
    property bool search: false       // capsule + magnifier default
    property bool clearButton: false
    // enabled is Item.enabled: ancestor disable propagates.
    readonly property bool _hasPlaceholder: root.placeholder.length > 0
    readonly property bool _empty: input.text.length === 0
    readonly property bool _showPlaceholder:
        root._empty && root._hasPlaceholder
    readonly property string _iconName: root.icon.length > 0 ? root.icon
                                        : root.search ? "search" : ""
    readonly property bool _hasIcon: root._iconName.length > 0
    // mac filled-field grammar (rask FilledTextField, MIT): the
    // clear button appears only while the field holds text AND
    // has focus or the pointer -- not permanently. Space stays
    // reserved so text never jumps when it fades in.
    readonly property bool _reserveClear: root.clearButton
                                          && !root._empty && root.enabled
    readonly property bool _showClear: root._reserveClear
        && (input.activeFocus || hoverArea.containsMouse)
    signal accepted()
    // Live gate (batch447 F3): a focused field under a hidden /
    // opacity-0 ancestor must not keep typing invisibly; drop
    // focus and leave Tab/AT until live again. Binding walk
    // captures ancestor visible/opacity/enabled.
    readonly property bool _live: {
        if (!root.enabled || !root.visible || root.opacity <= 0)
            return false
        for (var n = root.parent; n; n = n.parent) {
            if (n.visible === false || n.opacity === 0
                    || n.enabled === false) return false
        }
        return true
    }
    on_LiveChanged: if (!root._live) {
                        if (input.activeFocus) input.focus = false
                        if (root.activeFocus) root.focus = false
                    }
    // Edit-menu compat (Team7 polish8): GlassWindow's Edit fallback
    // calls these on the focused item; forward to the inner input.
    function copy() { input.copy() }
    function cut() { input.cut() }
    function paste() { input.paste() }
    function selectAll() { input.selectAll() }
    function select(start, end) { input.select(start, end) }
    function undo() { input.undo() }
    function redo() { input.redo() }
    function clear() { input.text = "" }
    activeFocusOnTab: root._live
    onActiveFocusChanged: if (activeFocus && root._live)
                              input.forceActiveFocus()
    implicitWidth: 220
    implicitHeight: Theme.fieldH
    radius: root.search ? height / 2 : Theme.radiusField
    color: !root.enabled ? Theme.disabledCapsule
         : input.activeFocus ? Theme.content
         : hoverArea.containsMouse ? Theme.capsuleHover : Theme.capsule
    border.color: input.activeFocus && root.enabled ? Theme.appAccent
                : hoverArea.containsMouse && root.enabled
                  ? Theme.separator : Theme.hairline
    border.width: input.activeFocus && root.enabled ? 2 : 1
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    Behavior on border.color { ColorAnimation { duration: Theme.hoverMs } }
    // Focus glow: soft accent wash outside the ring (08:03 ring
    // reads as a glow, not a hairline swap).
    Rectangle {
        anchors.fill: parent
        anchors.margins: -3
        radius: root.radius + 3
        color: "transparent"
        border.width: 3
        border.color: Qt.rgba(Theme.appAccent.r, Theme.appAccent.g,
                              Theme.appAccent.b, 0.28)
        visible: input.activeFocus && root.enabled
        z: -1
    }
    GlassIcon {
        visible: root._hasIcon
        anchors.left: parent.left
        anchors.leftMargin: Theme.space10
        anchors.verticalCenter: parent.verticalCenter
        name: root._hasIcon ? root._iconName : ""
        width: 14; height: 14
        color: root.enabled ? Theme.muted : Theme.disabledText
    }
    TextInput {
        id: input
        anchors.fill: parent
        anchors.leftMargin: root._hasIcon ? 30 : Theme.space10
        anchors.rightMargin: root._reserveClear ? 28 : Theme.space10
        verticalAlignment: TextInput.AlignVCenter
        clip: true
        enabled: root._live
        color: root.enabled ? Theme.text : Theme.disabledText
        font.family: Theme.font
        font.pixelSize: Theme.fontSize
        selectionColor: Theme.selection
        selectedTextColor: Theme.text
        cursorDelegate: Rectangle {
            width: 2
            color: Theme.appAccent
            visible: input.activeFocus
        }
        onAccepted: root.accepted()
    }
    // Placeholder is a plain Text toggled by visible: the Loader
    // version destroyed/recreated it on every empty<->typed flip
    // (search fields hit that per clear), for one Text object.
    Text {
        visible: root._showPlaceholder
        x: root._hasIcon ? 30 : Theme.space10
        width: root.width - x - Theme.space10
        anchors.verticalCenter: parent.verticalCenter
        elide: Text.ElideRight
        // Hidden placeholder carries no text: no layout/elide
        // work while the field has content.
        text: root._showPlaceholder ? root.placeholder : ""
        color: root.enabled ? Theme.muted : Theme.disabledText
        font.family: Theme.font
        font.pixelSize: Theme.fontSize
    }
    GlassIcon {
        visible: root._showClear
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        name: root._showClear ? "x" : ""
        width: 12; height: 12
        color: Theme.muted
        MouseArea {
            anchors.fill: parent
            anchors.margins: -6
            enabled: root._live
            cursorShape: Qt.ArrowCursor
            onClicked: {
                input.text = ""
                input.forceActiveFocus()
            }
        }
    }
    // Hover + I-beam over the whole field; press forwards focus
    // and places the cursor via the input itself.
    MouseArea {
        id: hoverArea
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.NoButton
        cursorShape: root.enabled ? Qt.IBeamCursor : Qt.ArrowCursor
    }
    Accessible.role: Accessible.EditableText
    Accessible.ignored: !root._live
    Accessible.name: root.label.length > 0 ? root.label : root.placeholder
}
