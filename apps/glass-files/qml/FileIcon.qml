pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
// File/folder artwork: installed icon-theme mimetype artwork
// when the model resolved one (iconSource, image://mimeicon/…),
// otherwise the original drawn artwork (no icon-font, no copied
// assets): layered folder, folded-corner document with kind
// band, image/audio/video/archive/code variants. Scales
// cleanly 16-96px; a theme image that fails to load falls back
// to the drawn icon instead of an empty tile.
Item {
    id: root
    property string name: ""
    property string suffix: ""
    property string kind: ""
    property bool isDir: false
    property string iconSource: ""
    readonly property bool themeArtwork:
        themeImg.status === Image.Ready
    implicitWidth: 28; implicitHeight: 28
    readonly property string ext: suffix.toLowerCase()
    readonly property color band: {
        if (kind === "Image") return "#46b96a"
        if (kind === "PDF Document") return "#e5484d"
        if (kind === "Audio") return "#e5639e"
        if (kind === "Video") return "#7d5cff"
        if (kind === "Archive") return "#f08c2e"
        if (kind === "Code") return "#2fb3a6"
        if (kind === "Spreadsheet") return "#34a853"
        if (kind === "Presentation") return "#f2994a"
        if (kind === "Application") return "#0a84ff"
        if (kind === "Design") return "#af52de"
        if (kind === "Font") return "#3a3a3c"
        if (kind === "Book") return "#b5651d"
        if (kind === "Disk Image") return "#636366"
        if (kind === "Document") return "#0a84ff"
        if (kind === "Text") return "#8e8e93"
        if (kind === "Database") return "#5e5ce6"
        return "#8e8e93"
    }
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
    // Extension text only when no kind glyph exists (unknown kinds);
    // known kinds read by icon + band colour at every size.
    readonly property string glyph:
        ext.length > 0 && ext.length <= 4 ? ext.toUpperCase() : ""
    Image { id: themeImg; anchors.fill: parent
        source: root.iconSource; asynchronous: true; cache: true
        fillMode: Image.PreserveAspectFit
        sourceSize.width: 192; sourceSize.height: 192 }
    // Folder: back tab + front face with top highlight
    Item {
        anchors.fill: parent
        visible: root.isDir && !root.themeArtwork
        Rectangle { x: parent.width * 0.04; y: parent.height * 0.18
            width: parent.width * 0.46; height: parent.height * 0.22
            radius: parent.width * 0.07; color: "#5aa7e8" }
        Rectangle { x: parent.width * 0.02; y: parent.height * 0.30
            width: parent.width * 0.96; height: parent.height * 0.62
            radius: parent.width * 0.10
            gradient: Gradient {
                GradientStop { position: 0; color: "#8fc9f7" }
                GradientStop { position: 1; color: "#4a90d9" } }
            Rectangle { anchors.top: parent.top; anchors.left: parent.left
                anchors.right: parent.right
                anchors.leftMargin: parent.width * 0.08
                anchors.rightMargin: parent.width * 0.08
                height: 1.5; radius: 0.75
                color: Qt.rgba(1, 1, 1, 0.55) } }
    }
    // Document: page, folded corner, kind band + glyph
    Item {
        anchors.fill: parent
        visible: !root.isDir && !root.themeArtwork
        Rectangle { anchors.horizontalCenter: parent.horizontalCenter
            y: parent.height * 0.04
            width: parent.width * 0.72; height: parent.height * 0.92
            radius: parent.width * 0.08; clip: true
            color: Theme.dark ? "#f2f2f5" : "#ffffff"
            border.color: Qt.rgba(0, 0, 0, 0.14); border.width: 1
            Rectangle { anchors.top: parent.top; anchors.right: parent.right
                width: parent.width * 0.30; height: width
                color: Theme.dark ? "#c9c9d1" : "#dcdce2"
                radius: parent.width * 0.06 }
            Rectangle { anchors.left: parent.left; anchors.right: parent.right
                anchors.bottom: parent.bottom
                // Floor of 10px: at list size (20-24px) a 34% band
                // is 6-8px and the white kind glyph (8px floor)
                // spilled onto the white page above it.
                height: Math.max(parent.height * 0.34,
                                 Math.min(10, parent.height * 0.55))
                color: root.band
                radius: parent.width * 0.08
                Rectangle { anchors.top: parent.top; anchors.left: parent.left
                    anchors.right: parent.right; height: parent.height * 0.55
                    color: root.band } }
            GlassIcon { anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: parent.height * 0.045
                visible: root.kindIcon.length > 0
                name: root.kindIcon; color: "white"
                width: Math.max(8, root.width * 0.26)
                height: Math.max(8, root.width * 0.26) }
            Text { anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: parent.height * 0.055
                // Extension text only where it stays legible;
                // at list size the kind band carries the meaning.
                visible: root.kindIcon.length === 0 && root.width >= 40
                text: root.glyph; color: "white"; font.weight: Font.DemiBold
                font.family: Theme.font
                font.pixelSize: Math.max(8, root.width * 0.21) } }
    }
}
