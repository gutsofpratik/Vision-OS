#!/usr/bin/env python3
"""batch852: GlassWindow corner chrome (Testing batch849 F1-F9).
Static guards: content corner clip mask (hardware-gated), AA,
per-corner typed radii + RTL divider, hairline token/IC weight,
flat-gradient invariant, frame below modals, AT-ignored chrome,
animated radii + inactive frame token. Harness, not VM proof."""
import pathlib, sys
R = pathlib.Path(__file__).resolve().parents[3]
fails = []
def chk(name, cond):
    print(('PASS ' if cond else 'FAIL ') + name)
    if not cond: fails.append(name)
def rd(p):
    f = R / p
    return f.read_text() if f.exists() else ''
win = rd('apps/glass-ui/qml/GlassWindow.qml')
pc = rd('apps/glass-ui/qml/GlassWindowCornerRectPerCorner.qml')
fb = rd('apps/glass-ui/qml/GlassWindowCornerRect.qml')
th = rd('apps/glass-ui/qml/Theme.qml')
frag = rd('apps/glass-ui/shaders/cornerclip.frag')
cm = rd('apps/glass-ui/CMakeLists.txt')

# F1 content clip mask, hardware-gated, error stands down
chk('F1 cornerclip shader SDF alpha', 'smoothstep(-0.5, 0.5, dist)' in frag
    and 'uniform sampler2D source' in frag)
chk('F1 shader in CMake', 'shaders/cornerclip.frag' in cm)
chk('F1 layer effect wired', 'cornerclip.frag.qsb' in win
    and 'win.contentItem.layer.effect' in win)
chk('F1 software RHI never enables', 'GraphicsInfo.Software' in win
    and 'GraphicsInfo.NullRhi' in win and '_hwGraphics = true' in win)
chk('F1 shader error stands down', 'ShaderEffect.Error' in win)
chk('F1 mask radii = chrome radii', 'property real topR: win._topRadius' in win
    and 'property real bottomR: win._bottomRadius' in win)
# F2 antialiasing both paths
chk('F2 AA per-corner', 'antialiasing: true' in pc)
chk('F2 AA fallback', fb.count('antialiasing: true') >= 2)
# F3 per-corner + RTL, strip deleted
for f, s in (('per-corner', pc), ('fallback', fb)):
    chk(f'F3 {f} tl/tr/bl/br inputs',
        all(f'property real {c}Radius' in s for c in ('tl','tr','bl','br')))
chk('F3 square-off strip deleted', 'width: Theme.windowRadius; height: parent.height' not in win)
chk('F3 RTL divider mirrors', 'Qt.RightToLeft' in win
    and 'anchors.rightMargin: win._rtl ? win.sidebarPaneWidth : 0' in win)
chk('F3 divider radius 0 bound', 'win.sidebarPaneWidth > 0 && !win._rtl' in win
    and 'win.sidebarPaneWidth > 0 && win._rtl' in win)
chk('F3 fallback side-square shift', '_leftSquare' in fb and '_rightSquare' in fb)
# F4 no ambient win lookup, defaulted inputs
chk('F4 no Window.window ambient', 'Window.window' not in pc and 'Window.window' not in fb)
chk('F4 defaults window radius', pc.count('Theme.windowRadius') >= 4
    and fb.count('Theme.windowRadius') >= 4)
chk('F4 frame radii bound typed', win.count('property: "tlRadius"') == 2
    and win.count('property: "brRadius"') == 2)
# F5 hairline token + IC weight + real border
chk('F5 hairlineWidth IC real', 'readonly property real hairlineWidth: increaseContrast ? 2 : 1' in th)
chk('F5 frame uses token', 'value: Theme.hairlineWidth' in win and 'value: 1 }' not in win)
chk('F5 borderWidth real both', 'property real borderWidth' in pc
    and 'property real borderWidth' in fb)
# F6 flat gradient invariant pinned
chk('F6 invariant comment', 'INVARIANT (batch852 F6)' in win)
chk('F6 gradient flat contentSurface',
    win.count('color: Theme.contentSurface }') >= 2)
# F7 frame below modals/resize
chk('F7 frame z below modal', 'anchors.fill: parent; z: 9989' in win
    and 'z: 99990' not in win)
# F8 AT ignored
chk('F8 Accessible.ignored both', 'Accessible.ignored: true' in pc
    and fb.count('Accessible.ignored: true') >= 2)
# F9 animated radii RM snap + inactive token
chk('F9 radius Behavior RM-gated', win.count('enabled: !Theme.reduceMotion') >= 2
    and 'Behavior on _topRadius' in win)
chk('F9 inactiveHairline token', 'inactiveHairline' in th
    and 'Theme.inactiveHairline' in win and ': Theme.separator }' not in win)
print(f"\n{len(fails)} failure(s)" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
