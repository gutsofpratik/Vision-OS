import QtQuick
import QtQuick.Window
// Shared sheet/form popup (pull-down) button (batch1182,
// Testing1179): grey soft-rect field, label left, up/down
// double-chevron right, checkmark menu at least as wide as
// the field. This is the SHEET popup shape (video f-0484,
// Tags/All Selected). It is NOT the Settings row control:
// Settings rows are plain label + circular double-chevron
// badge with no pill/border at rest (video f-1145) and keep
// their own `pk` in the panes -- swapping this type into a
// Settings row would paint every row as a sheet field.
//   GlassPopupButton { label: "Automatic"
//                      items: ["Automatic", "Never"]
//                      currentIndex: 0; onPicked: i => ... }
// items entries are strings or {label, enabled?, id?}
// objects (id is read back as items[i].id in onPicked).
// label/currentIndex are initial values: the control owns
// the selection after a pick and updates both, so do not
// bind them to a source the pick must also write.
Rectangle {
    id: root
    property string label: ""
    property var items: []
    property int currentIndex: -1
    // enabled is Item.enabled: ancestor disable propagates.
    signal picked(int index)

    function _itemLabel(i) {
        if (i < 0 || i >= root.items.length)
            return ""
        const e = root.items[i]
        if (typeof e === "string")
            return e
        if (e && e.label !== undefined && e.label !== null)
            return String(e.label)
        return ""
    }
    function _itemEnabled(i) {
        if (i < 0 || i >= root.items.length)
            return false
        const e = root.items[i]
        if (typeof e === "string")
            return true
        // Null / label-less entries are inert rows, never a
        // crash and never literal "undefined".
        return !!e && e.label !== undefined && e.label !== null
               && e.enabled !== false
    }
    readonly property bool _hasSelectable: {
        for (let i = 0; i < root.items.length; ++i)
            if (root._itemEnabled(i))
                return true
        return false
    }
    // Empty / all-disabled = nothing to pick: read as
    // disabled, not a live field swallowing clicks and Tab
    // stops (pk _usable grammar).
    readonly property bool _usable: root.enabled && root._hasSelectable
    // Display follows the selection; label is the fallback
    // for a value outside items (currentIndex -1).
    readonly property string _display:
        root.currentIndex >= 0 && root.currentIndex < root.items.length
        ? root._itemLabel(root.currentIndex) : root.label
    readonly property bool _focused: root.activeFocus && root._usable
                                     && Theme.keyboardNavigation
    // Long values elide instead of forcing the row/window
    // wide (pk cap: min(264, 45% of window)).
    implicitWidth: Math.min(Math.max(120, text.implicitWidth + 44),
                            264,
                            Window.window ? Window.window.width * 0.45
                                          : 264)
    implicitHeight: Theme.fieldH
    radius: Theme.radiusField
    color: !root._usable ? Theme.disabledCapsule
         : area.pressed && area.containsMouse
           ? Theme.sidebarSelectionHover
         : area.containsMouse ? Theme.capsuleHover : Theme.capsule
    // Neutral focus ring, NO blue focus anywhere (Theme
    // focusRing; pk grammar), keyboard modality only.
    border.color: root._focused ? Theme.focusRing : Theme.hairline
    border.width: 1
    Behavior on color { ColorAnimation { duration: Theme.hoverMs } }
    scale: area.pressed && area.containsMouse && !Theme.reduceMotion
           ? Theme.pressScale : 1
    Behavior on scale { NumberAnimation {
        duration: Theme.reduceMotion ? 0 : Theme.pressMs
        easing.type: Easing.OutCubic } }
    // Chevrons mirror to the leading side under RTL.
    LayoutMirroring.enabled: Qt.application.layoutDirection
                             === Qt.RightToLeft
    LayoutMirroring.childrenInherit: true
    activeFocusOnTab: root._usable
    onActiveFocusChanged: if (root.activeFocus) Theme.noteFocusArrival()
    // A menu reparented to the window outlives this subtree:
    // disabling/hiding/destroying the button closes it, so
    // no orphan menu picks into a dead control.
    onEnabledChanged: if (!root.enabled && menu.shown) menu.close()
    onVisibleChanged: if (!root.visible && menu.shown) menu.close()
    Component.onDestruction: if (menu.shown) menu.close()

    function openMenu() {
        if (!root._usable || menu.shown)
            return
        const model = []
        for (let i = 0; i < root.items.length; ++i) {
            const e = root.items[i]
            model.push({ label: root._itemLabel(i),
                         checked: i === root.currentIndex,
                         enabled: root._itemEnabled(i),
                         id: e && typeof e !== "string"
                             && e.id !== undefined ? String(e.id)
                                                   : root._itemLabel(i) })
        }
        // The menu surface is window-sized; reparent it out of
        // this button into the window content item once, or its
        // clamp math sees a button-sized root.
        if (Window.window && menu.parent !== Window.window.contentItem)
            menu.parent = Window.window.contentItem
        menu.model = model
        menu.minWidth = root.width
        const below = root.mapToItem(null, 0, root.height + 4)
        const top = root.mapToItem(null, 0, 0)
        // Flip above when below cannot fit and above fits
        // better, instead of covering the field at the
        // window's bottom edge.
        const winH = Window.window ? Window.window.height : 0
        const _openY = winH > 0
              && below.y + menu.menuHeight > winH - 4
              && top.y - menu.menuHeight - 4 >= 4
              ? top.y - menu.menuHeight - 4 : below.y
        // Checked row starts highlighted (mac popup grammar).
        menu.openAt(below.x, _openY,
                    root._itemEnabled(root.currentIndex)
                    ? root.currentIndex : -1)
    }
    function _returnFocus() {
        // Deferred: menu teardown in the same frame would
        // otherwise clear the focus we just returned.
        Qt.callLater(function() {
            if (root._usable && root.visible)
                root.forceActiveFocus()
        })
    }
    Keys.onPressed: event => {
        if (!root._usable || event.isAutoRepeat)
            return
        if ((event.modifiers & (Qt.ControlModifier | Qt.AltModifier
                                | Qt.MetaModifier)) !== 0)
            return
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return
                || event.key === Qt.Key_Enter
                || event.key === Qt.Key_Down
                || event.key === Qt.Key_Up) {
            Theme.noteKeyboard()
            root.openMenu()
            event.accepted = true
        }
    }
    Text {
        id: text
        textFormat: Text.PlainText
        anchors.left: parent.left
        anchors.leftMargin: Theme.space10
        anchors.right: chevrons.left
        anchors.rightMargin: 4
        anchors.verticalCenter: parent.verticalCenter
        elide: Text.ElideRight
        text: root._display
        color: root._usable ? Theme.text : Theme.disabledText
        font.family: Theme.font
        font.pixelSize: Theme.fontSize
    }
    // Double-chevron glyph column (up/down), drawn from two carets.
    Item {
        id: chevrons
        anchors.right: parent.right
        anchors.rightMargin: 8
        anchors.verticalCenter: parent.verticalCenter
        width: 12; height: 16
        GlassIcon {
            anchors.top: parent.top
            anchors.horizontalCenter: parent.horizontalCenter
            name: "chevron-up"; width: 11; height: 11
            color: root._usable ? Theme.muted : Theme.disabledGlyph
        }
        GlassIcon {
            anchors.bottom: parent.bottom
            anchors.horizontalCenter: parent.horizontalCenter
            name: "chevron-down"; width: 11; height: 11
            color: root._usable ? Theme.muted : Theme.disabledGlyph
        }
    }
    // Elided value gets a help tag on hover (menu closed).
    GlassTooltip { anchorPressed: area.pressed
        text: root._display
        shown: area.containsMouse && !menu.shown && text.truncated
    }
    MouseArea {
        id: area
        anchors.fill: parent
        preventStealing: true
        hoverEnabled: root._usable
        enabled: root._usable
        acceptedButtons: Qt.LeftButton | Qt.RightButton
                         | Qt.MiddleButton
        cursorShape: Qt.ArrowCursor
        // Pull-down grammar: menu opens on press, so
        // press-drag-release onto a row selects it. A plain
        // click (release on the button) leaves the menu open.
        property bool _dragging: false
        property int _dragRow: -1
        function _rowAt(mouse) {
            const p = area.mapToItem(null, mouse.x, mouse.y)
            const x = p.x - menu._panelX
            const y = p.y - menu._panelY - 6
            if (x < 0 || x > menu.menuWidth || y < 0)
                return -1
            const i = Math.floor(y / menu.rowHeight)
            return i < root.items.length ? i : -1
        }
        onPressed: mouse => {
            if (mouse.button !== Qt.LeftButton)
                return // right/middle owned inertly, no fall-through
            Theme.noteMouseFocus()
            root.forceActiveFocus()
            _dragging = true
            _dragRow = -1
            root.openMenu()
        }
        onPositionChanged: mouse => {
            if (!_dragging || !menu.shown)
                return
            _dragRow = _rowAt(mouse)
            if (_dragRow >= 0 && menu.entryEnabled(_dragRow))
                menu.currentIndex = _dragRow
        }
        onReleased: mouse => {
            if (mouse.button !== Qt.LeftButton || !_dragging)
                return
            _dragging = false
            if (!menu.shown)
                return
            const row = _rowAt(mouse)
            if (row >= 0) {
                // Dragged onto a row: release selects it.
                if (menu.entryEnabled(row))
                    menu.activate(row)
                else
                    menu.close()
            } else if (!area.containsMouse) {
                // Dragged off and released elsewhere: cancel,
                // no change (mac pull-down).
                menu.close()
            }
            // Release on the button: menu stays open.
        }
        onCanceled: _dragging = false
    }
    // Wheel over the closed button is owned inertly, matching
    // the open menu's catcher, not passed to a scroller behind.
    WheelHandler {
        enabled: root._usable
        onWheel: event => event.accepted = true
    }
    GlassContextMenu {
        id: menu
        onTriggered: index => {
            root.currentIndex = index
            root.label = root._itemLabel(index)
            root.picked(index)
            root._returnFocus()
        }
        onDismissed: root._returnFocus()
    }
    Accessible.role: Accessible.ComboBox
    Accessible.name: root._display.length > 0 ? root._display
                                              : qsTr("Pop-up button")
    Accessible.description: menu.shown ? qsTr("Expanded")
                                       : qsTr("Collapsed")
    // Empty/all-disabled announces nothing; a disabled field
    // with real items still announces as disabled.
    Accessible.ignored: root.enabled && !root._hasSelectable
    Accessible.onPressAction: root.openMenu()
}
