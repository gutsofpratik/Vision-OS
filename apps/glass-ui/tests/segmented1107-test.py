#!/usr/bin/env python3
# batch1107: GlassSegmented Testing1104 F1-F10 static guards.
import pathlib, re, sys
R = pathlib.Path(__file__).resolve().parents[3]
seg = (R/"apps/glass-ui/qml/GlassSegmented.qml").read_text()
theme = (R/"apps/glass-ui/qml/Theme.qml").read_text()
cam = (R/"apps/glass-camera/qml/Main.qml").read_text()
checks = []
def ck(name, ok): checks.append((name, bool(ok)))
ck("F1 emit-only, no seg.value assign", "seg.value =" not in seg and "seg.changed(v)" in seg)
ck("F1 caller rebinds gone", "Qt.binding" not in cam)
ck("F2 AT press/inc/dec + selected description",
   all(x in seg for x in ("Accessible.onPressAction","Accessible.onIncreaseAction",
                          "Accessible.onDecreaseAction","Accessible.description")))
# every caller labelled
missing = []
for f in R.glob("apps/*/qml/*.qml"):
    s = f.read_text()
    for m in re.finditer(r'GlassSegmented\s*\{', s):
        i, d, j = m.end(), 1, m.end()
        while j < len(s) and d:
            d += (s[j] == '{') - (s[j] == '}'); j += 1
        body = re.sub(r'options:\s*\[(?:[^\[\]]|\[[^\]]*\])*\]', '', s[i:j], flags=re.S)
        if not re.search(r'(?m)^\s*label:', body):
            missing.append(f"{f.name}:{s[:m.start()].count(chr(10))+1}")
ck("F2 all callers labelled %s" % missing, not missing)
ck("F3 cancel path Esc/disable/hide/options",
   seg.count("_cancelDrag()") >= 5 and "Qt.Key_Escape" in seg
   and "_pressedIndex === seg._index" in seg)
ck("F4 empty zero-size, single no tab, coerce, duplicates",
   "_count === 0 ? 0" in seg and "_count > 1" in seg
   and "String(seg.options[i].value)" in seg and "_committedIndex" in seg)
ck("F5 compact, clip, tooltip, actual-height pill",
   "Math.min(96" in seg and "clip: true" in seg and "GlassTooltip" in seg
   and "seg.height > 0" in seg and "Math.max(92" not in seg)
ck("F6 RTL mirror, no Up/Down, type-ahead, space cycle",
   "LayoutMirroring.enabled" in seg and "Qt.Key_Up" not in seg
   and "_typeAhead" in seg and "Qt.Key_Space" in seg)
ck("F7 right/middle swallowed, pressed wash on selected",
   "Qt.RightButton" in seg and "Qt.MiddleButton" in seg
   and "_pressedIndex === seg._hoverIndex" in seg)
ck("F8 light glassAlpha, no knob shadow stack",
   "0.55 + glassAlpha * 0.45" in theme and "knobShadow" not in seg)
ck("F9 appearanceDark + per-segment disabled, DarkSeg deleted",
   "appearanceDark" in seg and "_optionEnabled" in seg
   and "DarkSeg" not in cam and cam.count("appearanceDark: true") == 2)
ck("F10 full sync options + contrast/transparency flips",
   "_syncedIndex = -2" in seg and "onIncreaseContrastChanged" in seg
   and "onReduceTransparencyChanged" in seg)
bad = [n for n, ok in checks if not ok]
for n, ok in checks: print(("PASS " if ok else "FAIL ") + n)
print(f"{len(checks)-len(bad)}/{len(checks)} pass")
sys.exit(1 if bad else 0)
