import QtQuick
import QtQuick.Window
// Text field (video-study 29 P1-9): form fields are soft
// rectangles with a 2px app-accent focus ring + soft glow (Notes
// sheet 08:03), search fields keep the capsule. Leading icon slot
// (magnifier for search), optional clear button, hover step,
// disabled via tokens.
// batch1162 (Testing1159 F1-F10): AT identity on the focused
// input, whole-rect press, reachable/no-jump clear, right/middle/
// wheel grammar, Esc clear/revert/blur, readOnly + invalid
// grammar, Tab-select, RTL mirroring, narrow clamps, focused
// search keeps alpha material (Clear truly clear).
Rectangle {
    id: root
    property alias text: input.text
    property alias echoMode: input.echoMode
    property alias readOnly: input.readOnly
    property alias inputMethodHints: input.inputMethodHints
    property alias maximumLength: input.maximumLength
    property alias validator: input.validator
    property alias acceptableInput: input.acceptableInput // F6
    property string placeholder: ""
    property string label: "" // Accessible name override
    property string icon: ""
    property bool search: false
    property bool clearButton: false
    readonly property bool _hasPlaceholder: root.placeholder.length > 0
    readonly property bool _empty: input.text.length === 0
    readonly property bool _showPlaceholder: root._empty && root._hasPlaceholder
    readonly property string _iconName: root.icon.length > 0 ? root.icon
                                        : root.search ? "search" : ""
    readonly property bool _hasIcon: root._iconName.length > 0
    readonly property bool _rtl: Qt.application.layoutDirection === Qt.RightToLeft
    // F9 narrow clamps: pads shrink, glyphs drop, rect never negative.
    readonly property bool _iconShown: root._hasIcon && root.width >= 56
    readonly property bool _clearShown: root.clearButton && root.width >= 72
    readonly property real _leftPad: Math.min(root._iconShown ? 30 : Theme.space10,
                                              Math.max(4, root.width / 3))
    // F3: reserve whenever clear is enabled (even empty/disabled)
    // so first char / disable never shifts text.
    readonly property bool _reserveClear: root.clearButton
    readonly property real _rightPad: Math.min(root._clearShown ? 28 : Theme.space10,
                                               Math.max(4, root.width / 3))
    readonly property bool _showClear: root._clearShown && !root._empty
                                       && root.enabled
    property bool _invalidShown: false
    property string _focusText: ""
    property bool _keyboardFocus: false
    signal accepted()
    LayoutMirroring.enabled: root._rtl // F8
    LayoutMirroring.childrenInherit: true
    readonly property bool _live: {
        if (!root.enabled || !root.visible || root.opacity <= 0)
            return false
        for (var n = root.parent; n; n = n.parent) {
            // Qt inherits visibility and enabled state. Only opacity
            // needs an ancestor walk.
            if (n.opacity === 0) return false
        }
        return true
    }
    on_LiveChanged: if (!root._live) {
                        if (input.activeFocus) input.focus = false
                        if (root.activeFocus) root.focus = false
                    }
    function copy() { input.copy() }
    function cut() { input.cut() }
    function paste() { input.paste() }
    function selectAll() { input.selectAll() }
    function select(start, end) { input.select(start, end) }
    function undo() { input.undo() }
    function redo() { input.redo() }
    function clear() { input.text = "" }
    function _clearAndRefocus() {
        input.text = ""
        root._invalidShown = false
        input.forceActiveFocus()
    }
    function _openEditMenu(x, y) { // F4 removal-based rows
        var rows = []
        var sel = input.selectedText.length > 0
        var pw = input.echoMode !== TextInput.Normal
        if (sel && !input.readOnly && !pw)
            rows.push({ label: qsTr("Cut"), id: "cut", shortcut: "Ctrl+X" })
        if (sel && !pw)
            rows.push({ label: qsTr("Copy"), id: "copy", shortcut: "Ctrl+C" })
        if (!input.readOnly && input.canPaste)
            rows.push({ label: qsTr("Paste"), id: "paste", shortcut: "Ctrl+V" })
        if (!root._empty)
            rows.push({ label: qsTr("Select All"), id: "all", shortcut: "Ctrl+A" })
        if (rows.length === 0) return
        input.forceActiveFocus()
        editMenu.model = rows
        var p = root.mapToItem(null, x, y)
        editMenu.openAt(p.x, p.y)
    }
    activeFocusOnTab: root._live
    onActiveFocusChanged: if (activeFocus && root._live) {
                              // F7: Tab path (root only takes focus
                              // via Tab/programmatic): search selects
                              // all, form lands at end predictably.
                              root._keyboardFocus = true
                              input.forceActiveFocus()
                          }
    implicitWidth: 220
    implicitHeight: Theme.fieldH
    radius: root.search ? height / 2 : Theme.radiusField
    // F10/F6: focused search keeps alpha capsule step (no opaque
    // slab on Clear/Tinted glass); form keeps pure content fill;
    // readOnly never gets the editable fill/hover step.
    color: !root.enabled ? Theme.disabledCapsule
         : input.activeFocus && !input.readOnly
           ? (root.search ? Theme.capsuleHover : Theme.content)
         : hoverArea.containsMouse && !input.readOnly
           ? Theme.capsuleHover : Theme.capsule
    border.color: root._invalidShown ? Theme.danger
                : input.activeFocus && root.enabled && !input.readOnly
                  ? Theme.appAccent
                : hoverArea.containsMouse && root.enabled && !input.readOnly
                  ? Theme.separator : Theme.hairline
    border.width: input.activeFocus && root.enabled && !input.readOnly ? 2 : 1
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    Behavior on border.color { ColorAnimation { duration: Theme.hoverMs } }
    // Focus glow INSIDE the rect (F10): never clips under a
    // clipping parent nor paints over neighbours.
    Rectangle {
        anchors.fill: parent
        anchors.margins: 2
        radius: Math.max(0, root.radius - 2)
        color: "transparent"
        border.width: 2
        border.color: Qt.rgba(Theme.appAccent.r, Theme.appAccent.g,
                              Theme.appAccent.b, 0.28)
        visible: input.activeFocus && root.enabled && !input.readOnly
    }
    // F2: whole-rect press under the input: icon/padding/clear-
    // reserve clicks focus + place cursor at nearest edge instead
    // of falling through to the sheet/row behind.
    MouseArea {
        id: pressArea
        anchors.fill: parent
        enabled: root._live
        acceptedButtons: Qt.LeftButton
        onPressed: function(mouse) {
            input.forceActiveFocus()
            var lx = root._rtl ? root.width - mouse.x : mouse.x
            input.cursorPosition = input.positionAt(
                Math.max(0, Math.min(input.width, lx - root._leftPad)))
            mouse.accepted = true
        }
    }
    GlassIcon {
        visible: root._iconShown
        anchors.left: parent.left
        anchors.leftMargin: Theme.space10
        anchors.verticalCenter: parent.verticalCenter
        name: root._iconShown ? root._iconName : ""
        width: 14; height: 14
        color: root.enabled ? Theme.muted : Theme.disabledText
    }
    TextInput {
        id: input
        anchors.fill: parent
        anchors.leftMargin: root._leftPad
        anchors.rightMargin: root._rightPad
        verticalAlignment: TextInput.AlignVCenter
        horizontalAlignment: root._rtl ? TextInput.AlignRight
                                       : TextInput.AlignLeft
        clip: true
        enabled: root._live
        color: root.enabled ? Theme.text : Theme.disabledText
        font.family: Theme.font
        font.pixelSize: Theme.fontSize
        selectionColor: Theme.selection
        selectedTextColor: Theme.text
        cursorVisible: !input.readOnly // F6 no caret in readOnly
        cursorDelegate: Rectangle {
            width: 2
            color: Theme.appAccent
            visible: input.activeFocus && !input.readOnly
        }
        // F1: AT identity on the node that actually takes focus.
        Accessible.role: Accessible.EditableText
        Accessible.ignored: !root._live
        Accessible.focusable: root._live
        Accessible.name: root.label.length > 0 ? root.label
                       : root._hasPlaceholder ? root.placeholder
                       : root.search ? qsTr("Search") : qsTr("Text field")
        Accessible.description: [
            input.echoMode !== TextInput.Normal ? qsTr("Password") : "",
            input.readOnly ? qsTr("Read only") : "",
            root._invalidShown ? qsTr("Invalid input") : "",
            !root.enabled ? qsTr("Disabled") : ""
        ].filter(function(s) { return s.length > 0 }).join(", ")
        onActiveFocusChanged: if (activeFocus) {
                                  root._focusText = input.text
                                  if (root._keyboardFocus) {
                                      root._keyboardFocus = false
                                      if (root.search) input.selectAll()
                                      else input.cursorPosition = input.length
                                  }
                              }
        onTextChanged: root._invalidShown = false
        // F6: Return never submits readOnly/invalid input.
        onAccepted: {
            if (input.readOnly) return
            if (!input.acceptableInput) { root._invalidShown = true; return }
            root.accepted()
        }
        // F5: search Esc clears then blurs; form Esc reverts the
        // edit made since focus, then blurs (parent sheet next).
        Keys.onEscapePressed: function(event) {
            if ((root.search || root.clearButton) && !root._empty) {
                root._clearAndRefocus()
            } else if (!root.search && input.text !== root._focusText
                       && !input.readOnly) {
                input.text = root._focusText
                root._invalidShown = false
            } else {
                input.focus = false
            }
            event.accepted = true
        }
    }
    Text {
        visible: root._showPlaceholder
        anchors.left: parent.left
        anchors.leftMargin: root._leftPad
        anchors.right: parent.right
        anchors.rightMargin: root._rightPad
        anchors.verticalCenter: parent.verticalCenter
        elide: root._rtl ? Text.ElideLeft : Text.ElideRight
        horizontalAlignment: root._rtl ? Text.AlignRight : Text.AlignLeft
        textFormat: Text.PlainText
        text: root._showPlaceholder ? root.placeholder : ""
        color: root.enabled ? Theme.muted : Theme.disabledText
        font.family: Theme.font
        font.pixelSize: Theme.fontSize
    }
    // F3: clear is a real button: AT name/press, Tab stop while
    // shown, Space/Return, focus ring; refocuses the field.
    Item {
        id: clearBtn
        visible: root._showClear
        anchors.right: parent.right
        anchors.rightMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        width: 20; height: 20
        activeFocusOnTab: root._showClear && root._live
        Accessible.role: Accessible.Button
        Accessible.ignored: !root._showClear || !root._live
        Accessible.focusable: root._showClear && root._live
        Accessible.name: root.search ? qsTr("Clear search")
                                     : qsTr("Clear text")
        Accessible.onPressAction: root._clearAndRefocus()
        Keys.onSpacePressed: root._clearAndRefocus()
        Keys.onReturnPressed: root._clearAndRefocus()
        Rectangle {
            anchors.fill: parent
            radius: height / 2
            color: "transparent"
            border.width: clearBtn.activeFocus ? 2 : 0
            border.color: Theme.appAccent
        }
        GlassIcon {
            anchors.centerIn: parent
            name: root._showClear ? "x" : ""
            width: 12; height: 12
            color: Theme.muted
        }
        MouseArea {
            anchors.fill: parent
            enabled: root._live
            cursorShape: Qt.ArrowCursor
            onClicked: root._clearAndRefocus()
        }
    }
    // Hover + I-beam whole field; right/middle/wheel grammar (F4).
    // Left press passes through to input/pressArea.
    MouseArea {
        id: hoverArea
        anchors.fill: parent
        hoverEnabled: true
        acceptedButtons: Qt.RightButton | Qt.MiddleButton
        cursorShape: root.enabled && !input.readOnly ? Qt.IBeamCursor
                                                     : Qt.ArrowCursor
        onPressed: function(mouse) {
            if (!root._live) { mouse.accepted = true; return }
            if (mouse.button === Qt.RightButton)
                root._openEditMenu(mouse.x, mouse.y)
            else if (mouse.button === Qt.MiddleButton
                     && !input.readOnly && input.canPaste) {
                input.forceActiveFocus()
                input.paste()
            }
            mouse.accepted = true
        }
        onWheel: function(wheel) {
            // Pan long single-line value by moving the cursor;
            // TextInput scrolls it into view. Never leak to list.
            var steps = Math.round(wheel.angleDelta.y / 40)
            if (steps === 0) steps = wheel.angleDelta.y > 0 ? 1 : -1
            input.cursorPosition = Math.max(0, Math.min(
                input.length, input.cursorPosition - steps))
            wheel.accepted = true
        }
    }
    GlassContextMenu {
        id: editMenu
        parent: root.Window.window ? root.Window.window.contentItem : root
        anchors.fill: parent
        onTriggered: function(index, id) {
            if (id === "cut") input.cut()
            else if (id === "copy") input.copy()
            else if (id === "paste") input.paste()
            else if (id === "all") input.selectAll()
            input.forceActiveFocus()
        }
    }
    Accessible.ignored: true // F1: identity lives on input/clear
}
