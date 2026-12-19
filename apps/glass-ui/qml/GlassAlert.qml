pragma ComponentBehavior: Bound
import QtQuick
// Alert = GlassDialog with the warning glyph preset. Same API:
// title/message/confirmLabel/cancelLabel/showCancel/destructive,
// confirmed()/cancelled(), open()/close(). Kept as its own type so
// call sites read as intent (alert vs generic dialog).
GlassDialog {
    icon: "warning"
}
