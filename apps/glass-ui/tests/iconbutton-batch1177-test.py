#!/usr/bin/env python3
# batch1177: GlassIconButton whole surface (Testing batch1174
# F1-F10). Static contract checks; the real click/hover/drag/
# keyboard proof is tst_iconbutton-batch1177.qml (QtTest,
# run-iconbutton-batch1177-test.sh against a built prefix).
import pathlib, sys
R = pathlib.Path(__file__).resolve().parents[3]
def read(p): return (R / p).read_text()
btn = read("apps/glass-ui/qml/GlassIconButton.qml")
tst = read("apps/glass-ui/tests/tst_iconbutton-batch1177.qml")
checks = []
def ck(name, ok): checks.append((name, bool(ok)))
# F1 opacity liveness, reveal-on-focus Tab, ancestor-faded inert
ck("F1 opacity in liveness", "opaque *= it.opacity" in btn
   and "root.opacity > 0.05 || root.activeFocus" in btn
   and "opacityChanged" in btn)
ck("F1 tabbable excludes self opacity",
   "activeFocusOnTab: root._tabbable" in btn)
# F2 secondary fall-through, middle owned
ck("F2 secondary opt-in only",
   "Qt.LeftButton | Qt.MiddleButton" in btn
   and "root.swallowSecondary" in btn)
# F3 long-press opt-in + suppress + progress hairline
ck("F3 long-press opt-in suppress",
   "property bool longPressEnabled: false" in btn
   and "_suppressClick" in btn
   and "pressAndHoldInterval: root.longPressEnabled" in btn)
# F4 selected AT + pressed wins
ck("F4 selected checkable/checked",
   "Accessible.checkable: root._everSelected" in btn
   and "Accessible.checked: root.selected" in btn)
ck("F4 pressed fill before selected",
   btn.index("_pressedVisual ? Theme.sidebarSelectionHover")
   < btn.index("root.selected ? (Theme.dark"))
# F5 held-key set, activation clears
ck("F5 held-key set", "_heldKeys" in btn
   and "root._heldKeys = []; root._keyArmed = false" in btn)
# F6 scoped arrows/Home/End/type-ahead, ancestor check
ck("F6 candidate ancestor+scope", "_candidateOk" in btn
   and "_edgeFocus" in btn and "_typeAhead" in btn)
# F7 disabled help tag + AT, keyboardFocusable covers AT press
ck("F7 disabled help tag", "No document" not in btn
   and 'root._name + " — " + root._description' in btn
   and "Accessible.focusable: root._atFocusable" in btn)
ck("F7 AT press opt-out",
   "if (root.keyboardFocusable) root._activate()" in btn)
# F8 trimmed naming, suffix spacing, warn
ck("F8 naming trim/fallback/warn", "root.label.trim()" in btn
   and 's + "  " + suf' in btn and "console.warn" in btn)
# F9 pill radius, ring tokens, min hit area
ck("F9 geometry", "radius: height / 2" in btn
   and "Theme.focusRingWidth" in btn
   and "Theme.focusRingOffset" in btn
   and "Layout.minimumWidth: 22" in btn
   and "root.width >= 16" in btn)
# F10 capsule material, glyph ink
ck("F10 material", "Theme.capsule" in btn
   and "batch1177" in btn and "0.9)" in btn)
ck("QtTest harness covers F1-F10",
   all(f"test_f{i}_" in tst for i in range(1, 11)))
fails = [n for n, ok in checks if not ok]
for n, ok in checks:
    print(("PASS " if ok else "FAIL ") + n)
print(f"{len(checks) - len(fails)}/{len(checks)}")
sys.exit(1 if fails else 0)
