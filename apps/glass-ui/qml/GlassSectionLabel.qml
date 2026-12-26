import QtQuick
// In-pane section/field label (11px DemiBold muted above
// grouped content): one component everywhere -- Calendar,
// Reminders, Translate and Notes each carried a private copy
// and three of the four overflowed instead of eliding, none
// was exposed to assistive tech, and markup in the text was
// rendered (testing batch509 F1-F4, frontend batch512).
// Distinct from GlassSidebarSection (sidebar header with its
// own padding/size); this is the content-pane label.
Text {
    width: parent ? parent.width : implicitWidth
    elide: LayoutMirroring.enabled ? Text.ElideLeft
                                   : Text.ElideRight
    horizontalAlignment: LayoutMirroring.enabled
        ? Text.AlignRight : Text.AlignLeft
    // Label text is literal (qsTr, language/account names):
    // never let markup in it restyle or hide the label.
    textFormat: Text.PlainText
    // Theme.muted already equals Theme.disabledText, so a
    // disabled label fades that ink further instead of
    // swapping to an identical colour.
    color: enabled ? Theme.muted
        : Qt.rgba(Theme.disabledText.r, Theme.disabledText.g,
                  Theme.disabledText.b,
                  Theme.disabledText.a * 0.55)
    font.family: Theme.font
    font.pixelSize: Theme.subhead
    font.weight: Font.DemiBold
    // Full text stays recoverable when elided.
    Accessible.role: Accessible.StaticText
    Accessible.name: text
}
