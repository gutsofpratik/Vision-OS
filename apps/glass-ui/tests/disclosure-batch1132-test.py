#!/usr/bin/env python3
# batch1132: GlassDisclosure Testing1129 F1-F10 static contract.
import pathlib, sys
R = pathlib.Path(__file__).resolve().parents[3]
d = (R/"apps/glass-ui/qml/GlassDisclosure.qml").read_text()
a = (R/"apps/glass-about/qml/Main.qml").read_text()
checks = [
 ("F1 input gated on revealed progress", "readonly property bool interactive" in d and "disc.progress >= 0.5" in d and "enabled: disc.interactive" in d),
 ("F1 AT matched to visual presence", "Accessible.ignored: disc.progress < 0.5" in d),
 ("F1 caller tabbable uses interactive", "tabbable: disc.interactive" in a),
 ("F2 chevron on progress, no Behavior clock", "rotation: tr.expandProgress * 90" in a and "expandProgress: disc.progress" in a and "Behavior on rotation" not in a),
 ("F3 clip only while animating", "clip: disc._p.running || disc._h.running" in d),
 ("F4 settled signal + caller reveal/clamp", "signal settled(bool expanded)" in d and "onSettled:" in a and "function revealDisclosure" in a),
 ("F5 disabled input split", "property bool disabled: false" in d and "!disc.disabled" in d),
 ("F6 derived height, empty no gap", "contentHeight: -1" in d and "childrenRect.height" in d and "children.length === 0" in d),
 ("F7 no parent-width fallback", "width: parent ? parent.width" not in d and "width is required" in d),
 ("F8 smoothed+clamped height", "_h" in d and "8192" in d and "setTarget(disc.effectiveHeight)" in d),
 ("F9 AT toggle action + state", "Accessible.onToggleAction" in a and "Accessible.checkable: tr.isCategory" in a and "Accessible.checked: tr.isCategory && tr.isExpanded" in a),
 ("F10 dead QA surface removed", "animationsPaused" not in d and "stepForTest" not in d and "readonly property bool reduceMotion: Theme.reduceMotion" in d),
 ("batch1132 marker", "batch1132" in d),
]
bad=0
for name,ok in checks:
    print(("PASS " if ok else "FAIL ")+name); bad += 0 if ok else 1
print(f"{len(checks)-bad}/{len(checks)}")
sys.exit(1 if bad else 0)
