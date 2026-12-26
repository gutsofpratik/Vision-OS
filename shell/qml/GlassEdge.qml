import QtQuick
import GlassShell
// Dec 26 (Pratik: fake forced refraction border -- remove
// it, make it real): this was specular top rim + inner glow
// + bottom shade + a Canvas painting white arcs around all
// four corners. All painted, all removed. Controls/cards
// now read from their fill + hairline + the real backdrop
// displacement of the panel beneath them. Component kept as
// a no-op so every call site (Dock tooltip, CC, Search,
// Launcher, pills, tiles) keeps its geometry/API.
Item {
    id: root
    property int radius: Theme.cardRadius
    property bool strong: false
}
