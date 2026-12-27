import QtQuick
// Tahoe Liquid Glass slab (MacShell liquidglass.frag, MIT attribution
// in shader header): SDF squircle bezel -> Snell refraction ->
// dispersion -> golden-angle mip blur -> specular/meniscus/grain.
// src: ShaderEffectSource (mipmap:true) holding backdrop + srcSize +
// origin (this slab top-left inside backdrop). No src: refracts a
// flat baseColor. Shader missing/error or Reduce Transparency:
// plain frosted pane, never blank. KWin effect still owns true
// cross-window refraction; this is the in-scene layer (knobs,
// capsules, popovers over same-scene content).
Item {
    id: gs
    property var src: null
    property size srcSize: Qt.size(1, 1)
    property point origin: Qt.point(0, 0)
    property color baseColor: Theme.dark ? "#2b2b2d" : "#e8e8ec"
    property bool dark: Theme.dark
    property real cornerR: height / 2
    property real thickness: Theme.glassThickness
    property real blurPx: Theme.glassBlurPx
    property real tint: Theme.glassTintMix
    property real rim: 0 // Dec 26: no painted specular rim
    property real grain: 0.03
    property real shadowAmt: 0
    property real flatInner: 1
    property real ringW: 0
    property bool _failed: false
    // Desktop-freeze P0 (gen739 gate: 10/21 apps black, no
    // sidebar seen): under the software backend (every VM
    // session, glass-session QT_QUICK_BACKEND=software) a
    // ShaderEffect renders NOTHING -- the capsule/toggle/
    // group was invisible -- while its live+mipmap
    // ShaderEffectSource still recaptured the source item
    // every frame on the GUI thread (host bench: 10 slabs
    // +72% frame cost vs the veil rect, for zero pixels).
    // Same gate GlassWindow's corner clip already uses:
    // hardware keeps the liquid-glass shader, software
    // gets the frosted veil rect below.
    readonly property bool _hwGraphics:
        GraphicsInfo.api !== GraphicsInfo.Software
        && GraphicsInfo.api !== GraphicsInfo.NullRhi
        && GraphicsInfo.api !== GraphicsInfo.Unknown
    readonly property bool glass: !_failed && !Theme.solidGlass
        && gs._hwGraphics
    readonly property real pad: 10
    readonly property bool own: src === null
    readonly property real ownM: 40
    Item { id: ownLayer; visible: gs.own && gs.glass
        x: -gs.ownM; y: -gs.ownM
        width: gs.width + 2 * gs.ownM; height: gs.height + 2 * gs.ownM
        Rectangle { anchors.fill: parent; color: gs.baseColor } }
    ShaderEffectSource { id: ownSes
        sourceItem: (gs.own && gs.glass) ? ownLayer : null
        hideSource: true; live: true; mipmap: true; visible: false }
    Rectangle { visible: !gs.glass; anchors.fill: parent
        radius: gs.cornerR
        color: Theme.solidGlass ? Theme.glassStrong
             : gs.dark ? Qt.rgba(1,1,1,0.12) : Qt.rgba(1,1,1,0.78)
        border.width: 1
        border.color: gs.dark ? Qt.rgba(1,1,1,0.14) : Qt.rgba(0,0,0,0.06) }
    Loader { anchors.fill: parent; active: gs.glass
        sourceComponent: Item {
            ShaderEffect {
                x: -gs.pad; y: -gs.pad
                width: gs.width + 2 * gs.pad; height: gs.height + 2 * gs.pad
                fragmentShader: "qrc:/glass-ui/shaders/liquidglass.frag.qsb"
                onStatusChanged: if (status === ShaderEffect.Error) gs._failed = true
                property variant src: gs.own ? ownSes : gs.src
                property vector2d itemSize: Qt.vector2d(width, height)
                property vector2d glassSize: Qt.vector2d(gs.width, gs.height)
                property vector2d srcSize: gs.own
                    ? Qt.vector2d(ownLayer.width, ownLayer.height)
                    : Qt.vector2d(gs.srcSize.width, gs.srcSize.height)
                property vector2d srcOffset: gs.own
                    ? Qt.vector2d(gs.ownM - gs.pad, gs.ownM - gs.pad)
                    : Qt.vector2d(gs.origin.x - gs.pad, gs.origin.y - gs.pad)
                property real pad: gs.pad
                property real radius: gs.cornerR
                property real bezel: Math.min(gs.height * 0.36, 26)
                property real thickness: gs.thickness
                property real dispersion: 0 // Dec 26: no chromatic fringe
                property real magnify: 0.05
                property real rim: gs.rim
                property real grain: gs.grain * 0.2
                property real blurPx: gs.blurPx
                property real tintMix: gs.tint
                property real saturation: 1.25
                property real dark: gs.dark ? 1 : 0
                property real debug: 0
                property real shadowAmt: gs.shadowAmt
                property real flatInner: gs.flatInner
                property real rimTint: 1
                property real ringW: gs.ringW
            } } }
}
