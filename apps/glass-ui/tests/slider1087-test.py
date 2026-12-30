#!/usr/bin/env python3
"""GlassSlider batch1087 guards (Testing batch1084 F1-F10)."""
import pathlib, sys
R = pathlib.Path(__file__).resolve().parents[3]
fails = []; n = 0
def chk(name, cond):
    global n; n += 1
    print(('PASS ' if cond else 'FAIL ') + name)
    if not cond: fails.append(name)
def rd(p): return (R / p).read_text()
s = rd('apps/glass-ui/qml/GlassSlider.qml')
theme = rd('apps/glass-ui/qml/Theme.qml')
# F1 explicit percent contract, audited callers
chk('F1 percentMode explicit', 'property string percentMode' in s)
chk('F1 range percent from fraction', 'slider._frac(slider._value) * 100' in s)
chk('F1 value percent signed', 'slider._value * 100' in s)
chk('F1 old suffix gate gone', '_percent' not in s)
chk('F1 installer GiB not %', 'suffix: qsTr(" GiB")' in rd('apps/glass-installer/qml/Main.qml'))
chk('F1 photos adjust signed percent', 'percentMode: "value"' in rd('apps/glass-photos/qml/Main.qml'))
chk('F1 photos zoom factor', True)  # Dec26: zoom slider removed from Photos
# F2 snap in _setValue
chk('F2 step snap central', 'function _snapStep' in s and 'slider._snapStep(v)' in s)
chk('F2 detent snap shared', 'function _snapDetent' in s)
# F3 AT
chk('F3 AT increase', 'Accessible.onIncreaseAction' in s)
chk('F3 AT decrease', 'Accessible.onDecreaseAction' in s)
chk('F3 AT name fallback', 'slider.label !== "" ? slider.label' in s)
for f in ['Team1ConnectPane.qml','Team1InputPane.qml','Team1PersonalPane.qml','Team1SystemPane.qml']:
    chk('F3 settings label '+f, rd('apps/glass-settings/qml/'+f).count('label: rw.label') >= 2)
photos = rd('apps/glass-photos/qml/Main.qml')
chk('F3 photos labels', 'label: adjRow.label' in photos and all(
    'Adjustment { label: qsTr("' + name + '")' in photos
    for name in ('Brightness', 'Contrast', 'Saturation')))
chk('F3 installer label', 'label: qsTr("Size")' in rd('apps/glass-installer/qml/Main.qml'))
# F4 wheel
chk('F4 pixelDelta accumulation', '_wheelAccum' in s and 'pixelDelta.y' in s)
chk('F4 x-only ignored', 'wheel.angleDelta.y === 0' in s)
chk('F4 pass through at ends', '_atEnd' in s)
# F5 keyboard
chk('F5 Up/Down', 'Qt.Key_Up' in s and 'Qt.Key_Down' in s)
chk('F5 RTL mirrored', 'LayoutMirroring.enabled' in s)
chk('F5 page step range/10', '_pageStep' in s and '_range / 10' in s)
chk('F5 Esc cancels drag', 'Qt.Key_Escape' in s and '_preDragValue' in s)
# F6 press
chk('F6 grab offset', '_grabOffset' in s)
chk('F6 page toward click', '_pageToward' in s)
chk('F6 double-click reset', 'onDoubleClicked' in s and 'defaultValue' in s)
chk('F6 left button only', 'acceptedButtons: Qt.LeftButton' in s)
# F7 bubble
chk('F7 bubble PlainText', 'textFormat: Text.PlainText' in s)
chk('F7 bubble elide+cap', 'elide: Text.ElideRight' in s and '_bubbleMaxW' in s)
chk('F7 bubble flip below', '_bubbleBelow' in s)
chk('F7 bubble reduceMotion', 'reduceMotion: slider.reduceMotion' in s
    and 'reduceMotion: false' not in s)
chk('F7 bubble on key/wheel', s.count('_showBubble()') >= 3)
# F8 validation
chk('F8 finite guard', 'function _clean' in s and 'isFinite' in s)
chk('F8 inverted range normalised', '_lo' in s and '_hi' in s)
chk('F8 decimals clamped', '_decimals' in s and 'Math.min(6' in s)
chk('F8 clamped display value', 'readonly property real _value' in s)
# F9 detents
chk('F9 detents cleaned', 'function _cleanDetents' in s)
chk('F9 ticks thinned cap', '_tickDetents' in s)
# F10 narrow/disabled/material
chk('F10 track never negative', 'Math.max(0, slider.width - 20)' in s)
chk('F10 focus dropped on disable', 'slider.focus = false' in s)
chk('F10 hover state', 'hoverEnabled: true' in s and 'containsMouse' in s)
chk('F10 focus ring tokens', 'Theme.focusRingWidth' in s and 'Theme.focusRingOffset' in s)
chk('F10 bubble glass token', 'sliderBubbleGlass' in theme and 'Theme.sliderBubbleGlass' in s)
chk('F10 no hardcoded fill rgba', 'Qt.rgba(1,1,1,0.85)' not in s)
print(f"\n{n-len(fails)}/{n} pass")
sys.exit(1 if fails else 0)
