// NO pragma ComponentBehavior: Bound here (GlassWindow/GlassIcon
// trap): on Qt 6.4 a Loader cannot instantiate ANY bound
// sourceComponent -- "Cannot instantiate bound component outside
// its creation context", item stays null. Under Bound the backdrop wash and
// layered shadow stack (panel painted, no wash/shadow)
// silently never existed. Unbound, Loader captures of root.*
// work and delegates' required modelData/index still bind.
// Accesses stay id-qualified; the captures are what qmllint calls
// unqualified without Bound, so silence only that check.
// qmllint disable unqualified
import QtQuick
import QtQuick.Window
// Sheet, Tahoe grammar (video 08:03 Notes smart folder, Settings
// sheets throughout): a CENTRED floating card with all four
// corners rounded over a pale grey desaturating wash (dark: black
// dim) -- not the pre-Tahoe slide-down attached to the toolbar.
// Esc cancels, backdrop click is swallowed (modal), focus returns
// to the invoker. Content in the default slot; footer buttons are
// the caller's (Cancel grey + primary app-accent, bottom-right).
//   GlassSheet { id: sheet; title: "Rename"; Column { ... } }
//   sheet.open() / sheet.close()
// Motion: scale+fade like GlassDialog, interruptible both ways.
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
    readonly property real _panelW:
        Math.max(240, Math.min(root.sheetWidth, root.width - 32))
    readonly property real _panelH:
        Math.min(root.sheetHeight, Math.max(160, root.height - 48))
    signal cancelled()
    readonly property bool _alive: root._shown || panel.opacity > 0.01
    visible: root._alive
    anchors.fill: parent
    z: 18000

    property var _returnFocus: null
    function open() {
        if (!root._shown && Window.window)
            root._returnFocus = Window.window.activeFocusItem
        root._shown = true
        // Focus first focusable content, not the inert root: a
        // rename sheet's field needed a click before typing.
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
        var t = root._returnFocus; root._returnFocus = null
        if (t && t.visible && t.enabled !== false)
            t.forceActiveFocus()
    }

    focus: root._shown
    Keys.onEscapePressed: if (root._shown) {
                              root.close(); root.cancelled()
                          }

    Loader {
        anchors.fill: parent
        active: root._alive
        sourceComponent: Item {
            Rectangle { anchors.fill: parent; color: Theme.backdrop
                        opacity: root._shown ? 1 : 0
                        Behavior on opacity { NumberAnimation { duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs : Theme.backdropMs } }
                        MouseArea { anchors.fill: parent; enabled: root._shown
                                    cursorShape: Qt.ArrowCursor
                                    onClicked: {} } }
            // Layered soft shadow, same recipe as GlassDialog.
            Repeater {
                model: [{ dy: 18, a: 0.35 }, { dy: 10, a: 0.55 },
                        { dy: 4, a: 0.8 }]
                delegate: Rectangle {
                    id: shadow
                    required property var modelData
                    x: panel.x - 2; y: panel.y + shadow.modelData.dy
                    width: panel.width + 4; height: panel.height
                    radius: Theme.radiusSheet + 2
                    // Scale with the panel (GlassDialog recipe):
                    // full-size shadows under the 0.96-scaling
                    // panel fringed grey/black around it during
                    // entrance/exit.
                    scale: panel.scale
                    transformOrigin: panel.transformOrigin
                    color: Theme.shadowSoft
                    opacity: panel.opacity * shadow.modelData.a
                }
            }
        }
    }
    Rectangle {
        id: panel
        anchors.centerIn: parent
        width: root._panelW
        height: root._panelH
        radius: Theme.radiusSheet
        color: root.panelColor
        border.color: Theme.hairline; border.width: 1
        opacity: root._shown ? 1 : 0
        scale: root._shown || Theme.reduceMotion
               ? 1 : Theme.dialogScaleFrom
        Behavior on opacity { NumberAnimation {
            duration: Theme.reduceMotion ? Theme.reduceMotionFadeMs
                    : root._shown ? Theme.sheetInMs : Theme.sheetOutMs } }
        Behavior on scale { enabled: !Theme.reduceMotion
            NumberAnimation {
                duration: root._shown ? Theme.sheetInMs : Theme.sheetOutMs
                easing.type: Easing.OutCubic } }
        Column {
            anchors.fill: parent; anchors.margins: 20; spacing: 12
            Text { id: sheetTitle; visible: root._hasTitle
                   width: parent.width; elide: Text.ElideRight
                   text: root._hasTitle ? root.title : ""
                   color: Theme.text; font.family: Theme.font
                   font.pixelSize: Theme.fontSize
                   font.weight: Font.DemiBold }
            Item { id: contentHolder
                   width: parent.width
                   readonly property real _titleSpace:
                       root._hasTitle ? sheetTitle.implicitHeight + 12 : 0
                   height: parent.height - contentHolder._titleSpace }
        }
    }
    Accessible.role: Accessible.Dialog; Accessible.name: root.title
}
