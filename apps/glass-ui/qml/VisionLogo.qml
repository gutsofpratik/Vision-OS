import QtQuick
// Vision logo -- Pratik's eye/spiral mark (shared Dec 26
// 2026 22:22-22:23 IST, implemented exactly, no redesign).
// Colourful blue/cyan mark (assets/logo/vision-logo.png,
// transparent derivation of his file; original kept in
// assets/logo/source/) is the logo in About, first-run
// hello and everywhere the logo appears. mono:true selects
// the white boot mark (assets/logo/vision-logo-mono.png,
// luminance derivation of his white file; the same asset
// ships as the Plymouth boot logo) for dark surfaces.
// First-run hello + About only: never installer (clean, no
// logo), never lock screen (minimal, no OS name), never
// the shutdown/restart dialog.
Item {
    id: root
    // mono: white boot mark instead of the colourful mark.
    property bool mono: false
    // Kept for caller compatibility (About/hello pass the
    // surface appearance); the colourful mark reads on both
    // light and dark, so it no longer re-tints the artwork.
    property bool dark: true
    // Reveal 0..1 for the hello animation; 1 = settled.
    property real reveal: 1
    implicitWidth: 96
    implicitHeight: 96
    Accessible.role: Accessible.Graphic
    Accessible.name: qsTr("Vision logo")
    Image {
        anchors.fill: parent
        source: root.mono
            ? "qrc:/glass-ui/logo/vision-logo-mono.png"
            : "qrc:/glass-ui/logo/vision-logo.png"
        fillMode: Image.PreserveAspectFit
        smooth: true
        mipmap: true
        asynchronous: true
        // Hello reveal: fade in while settling from 92%.
        opacity: Math.max(0, Math.min(1, root.reveal))
        scale: 0.92 + 0.08 * Math.max(0, Math.min(1, root.reveal))
    }
}
