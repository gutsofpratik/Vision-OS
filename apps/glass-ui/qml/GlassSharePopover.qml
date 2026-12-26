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
// Adaptive rows (Dec 23): a row may carry iconUrl (the installed
// app's real artwork from ShareTargets) + detail ("Message",
// "Mail", ...); app rows are taller, utility rows stay 32. An
// { empty: true } row is the honest no-targets state -- text
// only, never a faded fake app.
//   share.openAt(shareButton)
// Security batch811: title/subtitle are caller-supplied file/
// photo names or a shared URL, row label/detail are an installed
// app's .desktop Name verbatim -- all untrusted text. Every Text
// sink below is PlainText: the AutoText default parsed a file
// named <img src="http://127.0.0.1:8080/x.png">.png (or a planted
// .desktop Name) as rich text and fetched that URL on sheet open.
// Original component, MacTahoe symbolic glyphs only.
GlassPopover {
    id: root
    property string title: ""
    property string subtitle: ""
    property string icon: "" // GlassIcon name, header, plain (no disc)
    property var model: []
    signal triggered(int index, string id)
    showArrow: true
    panelWidth: 292
    // Header 56 + hairline + rows + 9/separator + padding.
    panelHeight: 56 + 1 + _rowsH + 16
    readonly property int _rowsH: {
        let h = 0
        for (let i = 0; i < root.model.length; ++i) {
            const r = root.model[i]
            h += !r ? 32 : r.separator ? 9 : r.empty ? 52
                 : (r.iconUrl || r.detail) ? 38 : 32
        }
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
                       text: root.title; textFormat: Text.PlainText
                       color: Theme.text
                       font.family: Theme.font
                       font.pixelSize: Theme.fontSize
                       font.weight: Font.DemiBold }
                Text { visible: root.subtitle.length > 0
                       width: parent.width; elide: Text.ElideRight
                       text: root.subtitle; textFormat: Text.PlainText
                       color: Theme.muted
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
                readonly property bool _empty: !!row.modelData.empty
                readonly property string _iconUrl:
                    row.modelData.iconUrl !== undefined
                    ? String(row.modelData.iconUrl) : ""
                readonly property string _detail:
                    row.modelData.detail !== undefined
                    ? String(row.modelData.detail) : ""
                readonly property bool _appRow:
                    row._iconUrl.length > 0 || row._detail.length > 0
                readonly property bool _enabled:
                    !row._sep && !row._empty
                    && row.modelData.enabled !== false
                width: parent.width
                height: row._sep ? 9 : row._empty ? 52
                        : row._appRow ? 38 : 32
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
                Image { // installed app's real icon artwork
                    visible: !row._sep && !row._empty
                             && row._iconUrl.length > 0
                    x: 8; width: 26; height: 26
                    anchors.verticalCenter: parent.verticalCenter
                    source: row._iconUrl
                    sourceSize.width: 52; sourceSize.height: 52
                    fillMode: Image.PreserveAspectFit
                    smooth: true; asynchronous: true
                }
                GlassIcon { // glyph fallback when no artwork file
                    visible: !row._sep && !row._empty
                             && row._iconUrl.length === 0
                             && row._icon.length > 0
                    x: row._appRow ? 12 : 10
                    width: row._appRow ? 22 : 18
                    height: row._appRow ? 22 : 18
                    anchors.verticalCenter: parent.verticalCenter
                    name: row._icon
                    // Text at 0.72, not muted: muted (black 0.62)
                    // read near-white/faint on the light panel.
                    opacity: row._enabled ? 0.72
                               : Theme.menuDisabledOpacity
                    color: Theme.text
                }
                Rectangle { // dot fallback, column never blank
                    visible: !row._sep && !row._empty
                             && row._iconUrl.length === 0
                             && row._icon.length === 0
                    x: 16; width: 5; height: 5; radius: 2.5
                    anchors.verticalCenter: parent.verticalCenter
                    opacity: row._enabled ? 0.5 : 0.3
                    color: Theme.text
                }
                Text {
                    visible: !row._sep && !row._empty
                    x: row._appRow ? 44 : 38
                    width: parent.width - x - 8
                           - (detailText.visible
                              ? detailText.implicitWidth + 10 : 0)
                    anchors.verticalCenter: parent.verticalCenter
                    elide: Text.ElideRight; text: row._label
                    textFormat: Text.PlainText
                    opacity: row._enabled ? 1
                               : Theme.menuDisabledOpacity
                    color: Theme.text
                    font.family: Theme.font
                    font.pixelSize: Theme.fontSize
                }
                Text { id: detailText
                    visible: !row._sep && !row._empty
                             && row._detail.length > 0
                    anchors.right: parent.right; anchors.rightMargin: 12
                    anchors.verticalCenter: parent.verticalCenter
                    text: row._detail; textFormat: Text.PlainText
                    color: Theme.muted
                    font.family: Theme.font
                    font.pixelSize: Theme.subhead
                }
                Column { // honest empty state: no invented targets
                    visible: row._empty
                    x: 12; width: parent.width - 24
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Text { width: parent.width; wrapMode: Text.Wrap
                           text: row._label; textFormat: Text.PlainText
                           color: Theme.text
                           font.family: Theme.font
                           font.pixelSize: Theme.fontSize
                           font.weight: Font.DemiBold }
                    Text { width: parent.width; wrapMode: Text.Wrap
                           visible: row._detail.length > 0
                           text: row._detail; textFormat: Text.PlainText
                           color: Theme.muted
                           font.family: Theme.font
                           font.pixelSize: Theme.subhead }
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
