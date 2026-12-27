import QtQuick
import "IconMap.js" as IconMap
// Empty state (mac ContentUnavailableView grammar, batch1077):
// centred icon/glyph + title + detail, transparent root -- no
// slab, so Clear glass stays truly clear over the wallpaper.
// CONTRACT: static message only. No MouseArea, no Keys, no
// focus on the root: click/right/middle/wheel/double/drag/hover
// and Tab/arrows/type/Space/Return/Esc pass through to whatever
// is behind it (overlaying it on a list means selection and
// context menus still work behind the message). The one
// exception is the optional action button below, which takes
// its own clicks/keys only when actionLabel is set.
// Size: implicitWidth 340, width clamps to the parent pane;
// callers may set width explicitly (narrow sidebars do).
// glyph: a single glyph (one symbol/emoji), not a word -- it
// shrinks to fit its 64x48 box and directional glyphs mirror
// in RTL. icon: a GlassIcon (MacTahoe) name; unknown names
// fall back to "info" with a console.warn, never the magenta
// dev "?" face. actionLabel is an app-supplied constant
// ("Retry", "Clear search"), rendered inside the column rhythm
// only when set -- no new chrome by default (jo hai wahi).
// Do not add children; there is no content slot.
Item {
    id: root
    property string glyph: ""; property string icon: ""
    property string title: ""; property string detail: ""
    property string actionLabel: ""
    signal actionClicked()
    // Whitespace is not content: a trimmed-to-empty caller
    // string must collapse, not reserve a ghost row/box.
    readonly property bool _hasGlyph: root.glyph.trim().length > 0
    readonly property bool _hasIcon: root.icon.trim().length > 0
    readonly property bool _hasTitle: root.title.trim().length > 0
    readonly property bool _hasDetail: root.detail.trim().length > 0
    readonly property bool _hasAction: root.actionLabel.trim().length > 0
    // Unknown icon names fall back to "info" (F8); warn once
    // per name so the typo still gets fixed at the call site.
    readonly property bool _iconKnown: !root._hasIcon
        || IconMap.map[root.icon.trim()] !== undefined
    readonly property string _effectiveIcon: root._hasGlyph ? ""
        : (root._hasIcon && root._iconKnown ? root.icon.trim() : "info")
    property string _warnedIcon: ""
    function _warnUnknownIcon() {
        if (root._hasIcon && !root._iconKnown
                && root._warnedIcon !== root.icon) {
            root._warnedIcon = root.icon
            console.warn("EmptyState: unknown icon name", root.icon,
                         "- falling back to info; add it to"
                         + " assets/system-icons/manifest.json")
        }
    }
    onIconChanged: root._warnUnknownIcon()
    Component.onCompleted: root._warnUnknownIcon()
    // Directional glyphs mirror in RTL; symbols/emoji do not.
    readonly property bool _glyphDirectional:
        "←→⟵⟶‹›«»◀▶◁▷".indexOf(root.glyph.trim()) >= 0
        && root.glyph.trim().length === 1
    // Legibility halo on glass (F10): opposite-tone, subtle,
    // invisible on the opaque content surface -- no milky slab.
    readonly property color _halo: Theme.dark
        ? Qt.rgba(0, 0, 0, 0.35) : Qt.rgba(1, 1, 1, 0.45)
    implicitWidth: 340
    implicitHeight: column.implicitHeight
    width: parent && parent.width > 0
           ? Math.min(340, parent.width) : 340
    height: column.implicitHeight
    // One static-text element for AT (F2); the button, when
    // present, stays its own Accessible.Button.
    Accessible.role: Accessible.StaticText
    Accessible.name: (root._hasTitle ? root.title.trim() : "")
        + (root._hasTitle && root._hasDetail ? ". " : "")
        + (root._hasDetail ? root.detail.trim() : "")
    Accessible.ignored: !root._hasTitle && !root._hasDetail
    Column {
        id: column
        width: root.width; spacing: 8
        // Bare glyph, no icon-in-circle disc (video empty states
        // are glyph + one line; the disc read as a button that
        // does nothing).
        Rectangle { anchors.horizontalCenter: parent.horizontalCenter
            width: 64; height: 48; radius: 0; color: "transparent"
            clip: true
            Accessible.ignored: true
            GlassIcon { visible: !root._hasGlyph
                anchors.centerIn: parent
                name: root._effectiveIcon
                weight: "regular"
                width: 36; height: 36; color: Theme.muted
                haloColor: root._halo
                Accessible.ignored: true }
            Text { visible: root._hasGlyph; anchors.centerIn: parent
                width: parent.width; height: parent.height
                text: root._hasGlyph ? root.glyph.trim() : ""
                textFormat: Text.PlainText
                color: Theme.muted
                style: Text.Raised; styleColor: root._halo
                font.family: Theme.font; font.pixelSize: Theme.largeTitle
                fontSizeMode: Text.Fit; minimumPixelSize: 12
                maximumLineCount: 1; elide: Text.ElideRight
                horizontalAlignment: Text.AlignHCenter
                verticalAlignment: Text.AlignVCenter
                transform: Scale {
                    origin.x: 32
                    xScale: root._glyphDirectional
                        && Qt.application.layoutDirection === Qt.RightToLeft
                        ? -1 : 1 }
                Accessible.ignored: true } }
        Text { visible: root._hasTitle
               width: root.width
               text: root._hasTitle ? root.title : ""
               textFormat: Text.PlainText
               wrapMode: Text.WordWrap; maximumLineCount: 2
               elide: Text.ElideRight
               horizontalAlignment: Text.AlignHCenter
               color: Theme.text
               style: Text.Raised; styleColor: root._halo
               font.family: Theme.font; font.pixelSize: Theme.title3
               font.weight: Font.DemiBold
               Accessible.ignored: true }
        Text { visible: root._hasDetail
               width: root.width
               text: root._hasDetail ? root.detail : ""
               textFormat: Text.PlainText
               color: Theme.muted
               style: Text.Raised; styleColor: root._halo
               font.family: Theme.font; font.pixelSize: Theme.callout
               // WrapAnywhere: one unbroken path/URL/hash token
               // wraps instead of overflowing; cap keeps a long
               // error from pushing icon+title off a short pane.
               wrapMode: Text.WrapAnywhere; maximumLineCount: 6
               elide: Text.ElideRight
               horizontalAlignment: Text.AlignHCenter
               Accessible.ignored: true }
        GlassButton { visible: root._hasAction
               anchors.horizontalCenter: parent.horizontalCenter
               label: root._hasAction ? root.actionLabel.trim() : ""
               onClicked: root.actionClicked() }
    }
}
