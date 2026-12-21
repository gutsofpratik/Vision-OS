import QtQuick
// Share popover, round1 7:48 Notes grammar: arrow nub pointing at
// the toolbar share glyph, header (app icon + title + subtitle),
// hairline, destination rows with a leading glyph each, hairline,
// utility rows (Copy / Edit Extensions...). Row hover is GREY
// (Theme.popoverRowHover), never the accent -- accent hover is
// menu grammar (round2 2:22), Share rows stay quiet.
// Usage:
//   GlassSharePopover { id: share; title: "bcn"; subtitle: "Notes"
//       icon: "note"; model: [
//           { label: "Mail", id: "mail", icon: "mail" },
//           { separator: true },
//           { label: "Copy", id: "copy", icon: "copy" } ]
//       onTriggered: (index, id) => ... }
//   share.openAt(shareButton)
// Original component, MacTahoe symbolic glyphs only.
GlassPopover {
    id: root
    property string title: ""
    property string subtitle: ""
    property string icon: "" // GlassIcon name, header, plain (no disc)
    property var model: []
    signal triggered(int index, string id)
    showArrow: true
    panelWidth: 272
    // Header 56 + hairline + 32/row + 9/separator + padding.
    panelHeight: 56 + 1 + _rowsH + 16
    readonly property int _rowsH: {
        let h = 0
        for (let i = 0; i < root.model.length; ++i)
            h += (root.model[i] && root.model[i].separator) ? 9 : 32
        return h
    }
    readonly property bool _hasHeader: root.title.length > 0

    Column {
        anchors.fill: parent
        anchors.margins: -6 // popover content margin is 14; rows inset 8
        spacing: 0
        Item { // header: icon left, title over subtitle
            visible: root._hasHeader
            width: parent.width; height: 56
            GlassIcon {
                visible: root.icon.length > 0
                x: 8; anchors.verticalCenter: parent.verticalCenter
                width: 36; height: 36
                name: root.icon.length > 0 ? root.icon : ""
                color: Theme.appAccentText
            }
            Column {
                x: root.icon.length > 0 ? 56 : 8
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - x - 8
                spacing: 1
                Text { width: parent.width; elide: Text.ElideRight
                       text: root.title; color: Theme.text
                       font.family: Theme.font
                       font.pixelSize: Theme.fontSize
                       font.weight: Font.DemiBold }
                Text { visible: root.subtitle.length > 0
                       width: parent.width; elide: Text.ElideRight
                       text: root.subtitle; color: Theme.muted
                       font.family: Theme.font
                       font.pixelSize: Theme.subhead }
            }
        }
        Rectangle { // hairline under header
            visible: root._hasHeader
            width: parent.width; height: 1; color: Theme.hairline
        }
        Repeater {
            model: root.model
            delegate: Item {
                id: row
                required property var modelData
                required property int index
                readonly property bool _sep: !!row.modelData.separator
                readonly property string _label:
                    row.modelData.label !== undefined
                    ? String(row.modelData.label) : ""
                readonly property string _icon:
                    row.modelData.icon !== undefined
                    ? String(row.modelData.icon) : ""
                readonly property bool _enabled:
                    !row._sep && row.modelData.enabled !== false
                width: parent.width
                height: row._sep ? 9 : 32
                Rectangle { // separator hairline, inset like menus
                    visible: row._sep
                    anchors.left: parent.left; anchors.right: parent.right
                    anchors.leftMargin: 10; anchors.rightMargin: 10
                    anchors.verticalCenter: parent.verticalCenter
                    height: 1; color: Theme.hairline
                }
                Rectangle { // GREY hover pill, inset (never accent)
                    visible: !row._sep && area.containsMouse && row._enabled
                    anchors.fill: parent
                    anchors.leftMargin: 2; anchors.rightMargin: 2
                    radius: 7; color: Theme.popoverRowHover
                }
                GlassIcon { // leading glyph every row
                    visible: !row._sep && row._icon.length > 0
                    x: 10; width: 18; height: 18
                    anchors.verticalCenter: parent.verticalCenter
                    name: row._icon
                    // Text at 0.72, not muted: muted (black 0.62)
                    // read near-white/faint on the light panel.
                    opacity: row._enabled ? 0.72
                               : Theme.menuDisabledOpacity
                    color: Theme.text
                }
                Rectangle { // dot fallback, column never blank
                    visible: !row._sep && row._icon.length === 0
                    x: 16; width: 5; height: 5; radius: 2.5
                    anchors.verticalCenter: parent.verticalCenter
                    opacity: row._enabled ? 0.5 : 0.3
                    color: Theme.text
                }
                Text {
                    visible: !row._sep
                    x: 38; width: parent.width - 46
                    anchors.verticalCenter: parent.verticalCenter
                    elide: Text.ElideRight; text: row._label
                    opacity: row._enabled ? 1
                               : Theme.menuDisabledOpacity
                    color: Theme.text
                    font.family: Theme.font
                    font.pixelSize: Theme.fontSize
                }
                MouseArea {
                    id: area
                    anchors.fill: parent
                    hoverEnabled: row._enabled
                    enabled: row._enabled
                    cursorShape: Qt.ArrowCursor
                    onClicked: row._activate()
                }
                Accessible.role: Accessible.MenuItem
                Accessible.name: row._label
                Accessible.onPressAction: if (row._enabled) row._activate()
                function _activate() {
                    root.close()
                    root.triggered(row.index,
                        row.modelData.id !== undefined
                        ? String(row.modelData.id) : row._label)
                }
            }
        }
    }
}
