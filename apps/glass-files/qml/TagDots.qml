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
        // Pale dots (yellow/orange/green/grey) vanished on the
        // light sidebar; deepen only in light mode, dark keeps
        // the Finder-bright set.
        switch (name.toLowerCase()) {
        case "red": return "#e5484d"
        case "orange": return Theme.dark ? "#f08c2e" : "#c96a12"
        case "yellow": return Theme.dark ? "#e8b93e" : "#b8860b"
        case "green": return Theme.dark ? "#46b96a" : "#2e8b4f"
        case "blue": return "#0a84ff"
        case "purple": return "#7d5cff"
        case "grey": case "gray": return Theme.dark ? "#8e8e93" : "#6e6e73"
        default: return Theme.dark ? "#8e8e93" : "#6e6e73"
        }
    }
    Repeater { model: root.tags
        delegate: Rectangle { id: dot; required property string modelData
            width: 9; height: 9; radius: 4.5
            color: root.tagColor(dot.modelData)
            border.color: Theme.hairline; border.width: 1 } }
}
