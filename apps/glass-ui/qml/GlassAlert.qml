pragma ComponentBehavior: Bound
import QtQuick
// Alert = GlassDialog, no preset glyph: the old "!" disc appears
// nowhere in the video grammar (07:34/13:35 alerts are title +
// body + stacked pills, icon only when it is a real app icon via
// GlassDialog.icon). Kept as its own type so call sites read as
// intent (alert vs generic dialog).
GlassDialog {
}
