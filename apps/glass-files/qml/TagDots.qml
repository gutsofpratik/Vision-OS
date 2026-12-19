pragma ComponentBehavior: Bound
import QtQuick
import GlassUI
// Finder-style tag dots. The seven preset names get their colours;
// any custom tag is grey. Colour is presentation only — the tag
// itself is the xattr string in the model.
Row {
    id: root
    property var tags: []
    spacing: 3
    function tagColor(name) {
        switch (name.toLowerCase()) {
        case "red": return "#e5484d"
        case "orange": return "#f08c2e"
        case "yellow": return "#e8b93e"
        case "green": return "#46b96a"
        case "blue": return "#0a84ff"
        case "purple": return "#7d5cff"
        case "grey": case "gray": return "#8e8e93"
        default: return "#8e8e93"
        }
    }
    Repeater { model: root.tags
        delegate: Rectangle { id: dot; required property string modelData
            width: 9; height: 9; radius: 4.5
            color: root.tagColor(dot.modelData)
            border.color: Theme.hairline; border.width: 1 } }
}
