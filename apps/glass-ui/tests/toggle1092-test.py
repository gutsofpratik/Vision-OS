#!/usr/bin/env python3
"""Frontend batch1092 guards: Testing1089 GlassToggle F1-F10.

Static checks against the real QML sources (harness, not VM).
Run: python3 apps/glass-ui/tests/toggle1092-test.py
"""
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(__file__), "..", "..", "..")
fails = []
count = 0


def read(p):
    with open(os.path.join(ROOT, p)) as f:
        return f.read()


def chk(name, cond):
    global count
    count += 1
    if not cond:
        fails.append(name)
        print("FAIL", name)


t = read("apps/glass-ui/qml/GlassToggle.qml")
theme = read("apps/glass-ui/qml/Theme.qml")
panes = {p: read("apps/glass-settings/qml/" + p) for p in (
    "Team1ConnectPane.qml", "Team1InputPane.qml",
    "Team1PersonalPane.qml", "Team1SystemPane.qml")}

# F1 AT name: fallback + checkable + dev warning + row titles forwarded
chk("F1 fallback name", 'qsTr("Switch")' in t)
chk("F1 checkable", "Accessible.checkable: true" in t)
chk("F1 dev warning", "console.warn" in t and "label" in t)
for name, src in panes.items():
    # every generic-row GlassToggle carries the row title
    blocks = [src[m.start():m.start() + 400] for m in re.finditer(
        r"GlassToggle \{ visible: rw\.kind === \"\w+\"", src)]
    chk("F1 %s generic rows labelled (%d)" % (name, len(blocks)),
        len(blocks) >= 2 and all("label: rw.label" in b for b in blocks))

# F2 flick decay + stale velocity
chk("F2 decay window", "_lastT > 80" in t or "- toggle._lastT > 80" in t)
chk("F2 commit velocity param", "function _commit(value, vel)" in t)
chk("F2 vel zeroed in commit", t.count("toggle._velX = 0") >= 3)
chk("F2 no stale spring vel", "toggle._velX / 18" not in t)

# F3 key grammar mirrors GlassButton
chk("F3 space held", "_spaceHeld" in t)
chk("F3 autoRepeat guard", t.count("isAutoRepeat") >= 2)
chk("F3 Enter", "Qt.Key_Enter" in t)
chk("F3 arrows", all(k in t for k in
    ("Qt.Key_Left", "Qt.Key_Right", "Qt.Key_Home", "Qt.Key_End")))
chk("F3 Esc cancels", "Qt.Key_Escape" in t and "_dragCancelled" in t)
chk("F3 keys released", "Keys.onReleased" in t)

# F4 1:1 drag from real travel
chk("F4 divide by travel", "/ toggle._travel" in t)
chk("F4 no hardcoded 18 divisor", "/ 18" not in t)
chk("F4 jitter from travel", "_jitter" in t)

# F5 drag feedback: colour follows pos, lens on press
chk("F5 track mix by pos", "_mix(" in t and "toggle._pos" in t)
chk("F5 lens on press", "active: toggle._pressed" in t)
chk("F5 lens colour mixed", "baseColor: toggle._trackColor" in t)

# F6 release-outside cancel + right/middle swallowed
chk("F6 expanded bounds cancel", "_outsideBounds" in t)
chk("F6 right/middle accepted+swallowed",
    "Qt.RightButton" in t and "Qt.MiddleButton" in t
    and "mouse.button !== Qt.LeftButton" in t)

# F7 disabled readable + focus dropped
chk("F7 disabled knob token", "toggleDisabledKnob" in theme
    and "Theme.toggleDisabledKnob" in t)
chk("F7 disabled-on muted accent", "toggleDisabledOn" in theme
    and "Theme.toggleDisabledOn" in t)
chk("F7 focus dropped on disable", "toggle.focus = false" in t)

# F8 RTL mirror
chk("F8 LayoutMirroring", "LayoutMirroring.enabled" in t)
chk("F8 mirrored pos", "_phys" in t)
chk("F8 mirrored flick", "logicalVel" in t)

# F9 geometry from height, clamped travel
chk("F9 travel clamped", "Math.max(0, toggle.width" in t)
chk("F9 knob from height", "_knobRest" in t and "toggle.height" in t)
chk("F9 radius from height", "radius: toggle.height / 2" in t)

# F10 appearance/hover/IC/ring tokens
chk("F10 hover", "hoverEnabled: true" in t and "containsMouse" in t)
chk("F10 ring tokens", "Theme.focusRingWidth" in t
    and "Theme.focusRingOffset" in t)
chk("F10 IC off token", re.search(
    r"readonly property color off: increaseContrast", theme) is not None)
chk("F10 IC disabled tokens",
    "disabledFill: increaseContrast" in theme
    and "disabledCapsule: increaseContrast" in theme)


def lum(rgb):
    def lin(v):
        v /= 255.0
        return v / 12.92 if v <= 0.03928 else ((v + 0.055) / 1.055) ** 2.4
    r, g, b = rgb
    return 0.2126 * lin(r) + 0.7152 * lin(g) + 0.0722 * lin(b)


def ratio(a, b):
    la, lb = lum(a), lum(b)
    return (max(la, lb) + 0.05) / (min(la, lb) + 0.05)


def over(fg, alpha, bg):
    return tuple(round(f * alpha + b * (1 - alpha))
                 for f, b in zip(fg, bg))


# F7/F10 contrast floors from the shipped token alphas:
# light disabled track black .08 on white; knob black .30 over it.
track_l = over((0, 0, 0), 0.08, (255, 255, 255))
knob_l = over((0, 0, 0), 0.30, track_l)
chk("F7 light disabled knob contrast %.2f" % ratio(knob_l, track_l),
    ratio(knob_l, track_l) >= 1.8)
# dark disabled track white .16 on #262626; knob white .60 over it.
track_d = over((255, 255, 255), 0.16, (38, 38, 38))
knob_d = over((255, 255, 255), 0.60, track_d)
chk("F7 dark disabled knob contrast %.2f" % ratio(knob_d, track_d),
    ratio(knob_d, track_d) >= 2.5)
# focus ring light black .50 / dark white .60 on content surfaces.
chk("F10 light ring contrast",
    ratio(over((0, 0, 0), 0.50, (255, 255, 255)), (255, 255, 255)) >= 3.0)
chk("F10 dark ring contrast",
    ratio(over((255, 255, 255), 0.60, (38, 38, 38)), (38, 38, 38)) >= 3.0)
chk("F10 ring alphas shipped", "0, 0, 0, 0.50" in theme
    and "1, 1, 1, 0.60" in theme)
chk("F7 knob alphas shipped", "toggleDisabledKnob" in theme
    and "0.30" in theme and "0.60" in theme)

print("%d/%d toggle1092 checks pass" % (count - len(fails), count))
sys.exit(1 if fails else 0)
