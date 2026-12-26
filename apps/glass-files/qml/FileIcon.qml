import QtQuick
import QtQuick.Window
import GlassUI
// File/folder artwork: installed icon-theme mimetype artwork
// when the model resolved one (iconSource, image://mimeicon/…),
// otherwise the original drawn artwork (no icon-font, no copied
// assets): layered folder, folded-corner document with kind
// band, image/audio/video/archive/code variants. Scales
// cleanly 16-160px; a theme image that fails to load falls back
// to the drawn icon instead of an empty tile. Decorative only:
// hosts own selection, open, context menu and the accessible
// name/kind, so this whole component is ignored by AT
// (batch692, testing689 F5).
Item {
    id: root
    // Kept for call-site compatibility; deliberately not read --
    // the host row/cell announces name + kind once.
    property string name: ""
    property string suffix: ""
    property string kind: ""
    property bool isDir: false
    property string iconSource: ""
    Accessible.ignored: true
    // Square geometry from the smaller side, clamped (F9): a
    // squeezed delegate centres the artwork instead of
    // distorting fold/band/glyph independently.
    readonly property real box:
        Math.max(16, Math.min(160, Math.min(width, height)))
    // Drawn art inset to the optical box theme artwork paints
    // in (theme icons carry their own padding), so the
    // fallback<->theme swap does not change optical size (F10).
    readonly property real opticalInset: box * 0.06
    readonly property bool mirrored:
        LayoutMirroring.enabled
        || Qt.application.layoutDirection === Qt.RightToLeft
    readonly property bool themeArtwork:
        themeImg.status === Image.Ready
    // While theme art loads, hold blank -- painting the drawn
    // icon first made every scroll flash generic artwork that
    // morphed into theme art, and a recycled delegate briefly
    // showed the new file's drawn kind (F1). Drawn fallback is
    // only for an empty source or a load Error, as documented.
    readonly property bool themePending:
        iconSource.length > 0 && !themeArtwork
        && themeImg.status !== Image.Error
    readonly property bool showDrawn: !themeArtwork && !themePending
    // Bucketed raster request from displayed size x DPR (F2):
    // 18px rows no longer render/cache 192px pixmaps, 160px
    // QuickLook gets 384 at 2x instead of soft 192.
    readonly property int sourceBucket: {
        var need = box * Screen.devicePixelRatio
        var buckets = [32, 64, 128, 256, 384]
        for (var i = 0; i < buckets.length; ++i)
            if (need <= buckets[i]) return buckets[i]
        return 384
    }
    implicitWidth: 28; implicitHeight: 28
    readonly property string ext: suffix.toLowerCase()
    // Band steps darkened so the white glyph/extension clears
    // 4.5:1 on every kind (was 2.2-3.3:1 on six kinds, F4).
    readonly property color band: {
        if (kind === "Image") return "#1e7a3c"
        if (kind === "PDF Document") return "#c62f35"
        if (kind === "Audio") return "#c2337b"
        if (kind === "Video") return "#6440d6"
        if (kind === "Archive") return "#9c5206"
        if (kind === "Code") return "#147a6e"
        if (kind === "Spreadsheet") return "#1d7a3a"
        if (kind === "Presentation") return "#a85a08"
        if (kind === "Application") return "#0060c9"
        if (kind === "Design") return "#8e3ec2"
        if (kind === "Font") return "#3a3a3c"
        if (kind === "Book") return "#96550f"
        if (kind === "Disk Image") return "#636366"
        if (kind === "Document") return "#0060c9"
        if (kind === "Text") return "#5f5f64"
        if (kind === "Database") return "#4a48c9"
        return "#5f5f64"
    }
    // No database glyph exists in the repo icon set (IconMap
    // has none; none added in-house), so Database falls through
    // to fitted extension text below instead of a blank band.
    readonly property string kindIcon: {
        if (kind === "Image") return "gallery"
        if (kind === "Audio") return "music"
        if (kind === "Video") return "film"
        if (kind === "Archive") return "archive"
        if (kind === "Application") return "grid"
        if (kind === "PDF Document") return "document"
        if (kind === "Spreadsheet") return "spreadsheet"
        if (kind === "Presentation") return "presentation"
        if (kind === "Code") return "code"
        if (kind === "Design") return "pen"
        if (kind === "Font") return "font"
        if (kind === "Book") return "book"
        if (kind === "Disk Image") return "disc"
        if (kind === "Document") return "document"
        if (kind === "Text") return "note"
        return ""
    }
    // Same echo guard as filekind.cpp isEchoableSuffix (F6):
    // filename-controlled suffixes carrying bidi/control chars
    // never reach the band. Extension text only when no kind
    // glyph exists; up to 7 chars fitted at >= 44px so
    // .sqlite3/.keystore read by something (F7).
    readonly property bool echoable:
        /^[a-z0-9+_-]+$/.test(ext)
    readonly property string glyph:
        echoable && ext.length <= (box >= 44 ? 7 : 4)
            ? ext.toUpperCase() : ""
    Image { id: themeImg; anchors.centerIn: parent
        width: root.box; height: root.box
        Accessible.ignored: true
        source: root.iconSource; asynchronous: true; cache: true
        fillMode: Image.PreserveAspectFit
        sourceSize.width: root.sourceBucket
        sourceSize.height: root.sourceBucket }
    Item {
        id: art
        anchors.centerIn: parent
        width: root.box - root.opticalInset * 2
        height: width
        visible: root.showDrawn
        // Folder: back tab + front face with top highlight.
        // Tab mirrors under RTL (F8).
        Item {
            anchors.fill: parent
            visible: root.isDir
            Rectangle { x: root.mirrored ? parent.width * 0.50
                                         : parent.width * 0.04
                y: parent.height * 0.18
                width: parent.width * 0.46; height: parent.height * 0.22
                radius: parent.width * 0.07; color: "#5aa7e8" }
            Rectangle { x: parent.width * 0.02; y: parent.height * 0.30
                width: parent.width * 0.96; height: parent.height * 0.62
                radius: parent.width * 0.10
                border.width: Theme.solidGlass ? 1.5 : 0
                border.color: Qt.rgba(0, 0, 0, 0.45)
                gradient: Gradient {
                    GradientStop { position: 0; color: "#8fc9f7" }
                    GradientStop { position: 1; color: "#4a90d9" } }
                Rectangle { anchors.top: parent.top; anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.leftMargin: parent.width * 0.08
                    anchors.rightMargin: parent.width * 0.08
                    height: Math.min(1.5, root.box * 0.05); radius: height / 2
                    color: Qt.rgba(1, 1, 1, 0.55) } }
        }
        // Document: page, folded corner, kind band + glyph
        Item {
            anchors.fill: parent
            visible: !root.isDir
            Rectangle { id: page
                anchors.horizontalCenter: parent.horizontalCenter
                y: parent.height * 0.04
                width: parent.width * 0.72; height: parent.height * 0.92
                radius: parent.width * 0.08; clip: true
                color: Theme.dark ? "#f2f2f5" : "#ffffff"
                // Rim strengthens under Increase Contrast /
                // Reduce Transparency so the white page edge
                // survives white content; no slab (F4).
                border.color: Theme.solidGlass
                    ? Qt.rgba(0, 0, 0, 0.45) : Qt.rgba(0, 0, 0, 0.14)
                border.width: Theme.solidGlass ? 1.5 : 1
                Rectangle { // Fold mirrors under RTL; dropped
                    // below 24px where it collided with the band.
                    visible: root.box >= 24
                    x: root.mirrored ? 0 : parent.width - width
                    anchors.top: parent.top
                    width: parent.width * 0.30; height: width
                    color: Theme.dark ? "#c9c9d1" : "#dcdce2"
                    radius: parent.width * 0.06 }
                Rectangle { anchors.left: parent.left; anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    // Band capped at 40% of the page at list
                    // sizes (was 54-60%, swallowing the page,
                    // F3); 34% at larger sizes as before.
                    height: parent.height
                        * (root.box < 28 ? 0.40 : 0.34)
                    color: root.band
                    radius: parent.width * 0.08
                    Rectangle { anchors.top: parent.top; anchors.left: parent.left
                        anchors.right: parent.right; height: parent.height * 0.55
                        color: root.band } }
                GlassIcon { anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: parent.height * 0.045
                    Accessible.ignored: true
                    visible: root.kindIcon.length > 0
                    name: root.kindIcon; color: "white"
                    // Glyph floor shrinks below 28px so it fits
                    // inside the capped band (F3).
                    width: root.box < 28 ? root.box * 0.27
                                         : Math.max(8, root.box * 0.26)
                    height: width }
                Text { anchors.horizontalCenter: parent.horizontalCenter
                    anchors.bottom: parent.bottom
                    anchors.bottomMargin: parent.height * 0.055
                    Accessible.ignored: true
                    // Extension stays centred and LTR-isolated
                    // even when the artwork mirrors (F8).
                    LayoutMirroring.enabled: false
                    horizontalAlignment: Text.AlignHCenter
                    // Extension text only where it stays legible;
                    // at list size the kind band carries meaning.
                    visible: root.kindIcon.length === 0
                        && root.box >= 40 && root.glyph.length > 0
                    text: root.glyph; color: "white"
                    font.weight: Font.DemiBold
                    font.family: Theme.font
                    // Fit inside the page instead of shearing
                    // wide glyphs at the clip edge (F6).
                    width: page.width * 0.90
                    fontSizeMode: Text.HorizontalFit
                    minimumPixelSize: 6
                    font.pixelSize: Math.max(8, root.box * 0.21) } }
        }
    }
}
