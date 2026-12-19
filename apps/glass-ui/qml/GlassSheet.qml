pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Window
// Attached sheet, macOS-first: slides down from the titlebar, dimmed
// window behind, glass panel with hairline + shadow, bottom corners
// rounded (top edge joins the toolbar). Esc cancels. Content in the
// default slot; footer buttons are the caller's (GlassButton row).
//   GlassSheet { id: sheet; title: "Rename"; Column { ... } }
//   sheet.open() / sheet.close()
// Motion: `shown` drives slide+fade (springMs OutCubic, no bounce);
// `visible` outlives the exit slide so closing animates too, and
// open()/close() interrupt each other cleanly mid-flight.
// Original component, no Apple/Microsoft assets.
Item {
    id: root
    default property alias content: contentHolder.data
    property string title: ""
    property int sheetWidth: 460
    property int sheetHeight: 300
    readonly property color panelColor: Theme.panelColor
    readonly property bool shown: _shown
    property bool _shown: false
    readonly property bool _hasTitle: root.title.length > 0
    // Finite sheet size: sheetWidth:NaN made every clamp NaN
    // and the sheet vanished while shown.
    readonly property real _panelW: Math.max(0,
        Math.min(Math.max(240, isFinite(root.sheetWidth)
                               ? root.sheetWidth : 460),
                 Math.max(0, root.width - 32)))
    // Short window: root.height - toolbar - 24 goes negative
    // and Math.min carried it into a negative panel height.
    readonly property real _panelH: Math.max(0,
        Math.min(isFinite(root.sheetHeight)
                     ? Math.max(0, root.sheetHeight) : 300,
                 Math.max(0, root.height
                             - Theme.toolbarHeight - 24)))
    signal cancelled()
    // Shared alive gate: visible, backdrop Loader and the square
    // strip each re-ran shown/opacity per slide frame.
    readonly property bool _alive: root._shown || panel.opacity > 0.01
    visible: root._alive
    anchors.fill: parent
    z: 18000

    property var _returnFocus: null
    function open() {
        if (!root._shown && Window.window)
            root._returnFocus = Window.window.activeFocusItem
        root._shown = true
        Theme.keyboardFocus = false // focus-visible: no ring on open
        // Focus first focusable content, not the inert root:
        // a rename sheet's field needed a click before typing.
        const first = root._firstFocusable(contentHolder)
        if (first) first.forceActiveFocus()
        else root.forceActiveFocus()
    }
    function _firstFocusable(item) {
        if (!item || !item.visible || item.opacity <= 0)
            return null
        if (item !== contentHolder && item.activeFocusOnTab
                && item.enabled !== false
                && item.width > 0 && item.height > 0)
            return item
        const kids = item.children
        for (let i = 0; i < kids.length; ++i) {
            const hit = root._firstFocusable(kids[i])
            if (hit) return hit
        }
        return null
    }
    function close() {
        if (!root._shown)
            return // never steal focus for a sheet that is not up
        root._shown = false
        // Restore focus to the invoker (mac grammar); guard a
        // destroyed/hidden invoker instead of stranding focus.
        var t = root._returnFocus; root._returnFocus = null
        if (t && t.visible && t.enabled !== false)
            t.forceActiveFocus()
    }

    focus: root._shown
    Accessible.role: Accessible.Dialog
    Accessible.name: root.title
    // Guarded: Esc with focus retained after close emitted a
    // spurious cancelled() for a sheet that was not up.
    Keys.onEscapePressed: if (root._shown) {
                              root.close(); root.cancelled()
                          }

    // Backdrop + shadow built only while the sheet is on screen;
    // the panel itself stays (it hosts the caller's content slot).
    Loader {
        width: parent.width; height: parent.height
        active: root._alive
        sourceComponent: Item {
            Rectangle { width: parent.width; height: parent.height
                        color: Theme.backdrop
                        opacity: root._shown ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs : Theme.backdropMs } }
                        MouseArea { width: parent.width
                                    height: parent.height
                                    enabled: root._shown
                                    onClicked: {} } }
            Rectangle { // shadow under sheet
                x: panel.x
                y: panel.y + Theme.shadowCentredY
                width: panel.width; height: panel.height
                radius: Theme.radiusSheet; color: Theme.shadowSoft; opacity: panel.opacity }
        }
    }
    Rectangle {
        id: panel
        x: (parent.width - width) / 2
        width: root._panelW
        height: root._panelH
        y: root._shown || Theme.reduceMotion ? Theme.toolbarHeight - 6
                        : Theme.toolbarHeight - height - 12
        radius: Theme.radiusSheet
        clip: true // caller content must not spill the corners
        color: root.panelColor
        border.color: Theme.hairline; border.width: 1
        opacity: root._shown ? 1 : 0
        Behavior on y { enabled: !Theme.reduceMotion
            NumberAnimation { duration: root._shown ? Theme.sheetInMs : Theme.sheetOutMs
            easing.type: Easing.OutCubic } }
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs
                    : root._shown ? Theme.sheetInMs : Theme.sheetOutMs } }
        // Square off the top corners so the sheet reads as attached to
        // the toolbar, not floating: cover strip in panel colour.
        Rectangle { visible: root._alive
                    x: 1; y: 1; width: Math.max(0, parent.width - 2)
                    height: 12; color: root.panelColor }
        Column {
            x: 20; y: 20; width: Math.max(0, parent.width - 40)
            height: Math.max(0, parent.height - 40); spacing: 12
            Text { id: sheetTitle; visible: root._hasTitle
                   width: parent.width; elide: Text.ElideRight
                   text: root._hasTitle ? root.title : ""
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.title3; font.bold: true }
            Item { id: contentHolder
                   width: parent.width
                   // Title space cached on the title itself: the
                   // height binding re-ran the ternary per resize.
                   readonly property real _titleSpace:
                       root._hasTitle ? sheetTitle.implicitHeight + 12 : 0
                   height: Math.max(0, parent.height - _titleSpace) }
        }
    }
}
