#!/usr/bin/env python3
# batch1172: GlassNavButtons whole surface (Testing batch1169, 10 findings).
import pathlib, sys
R = pathlib.Path(__file__).resolve().parents[3]
def read(p): return (R/p).read_text()
nav = read("apps/glass-ui/qml/GlassNavButtons.qml")
grp = read("apps/glass-ui/qml/GlassGroup.qml")
store = read("apps/glass-store/qml/Main.qml")
checks = []
def ck(name, ok): checks.append((name, bool(ok)))
# P1 long-press must not also navigate on release + hold affordance
ck("P1 suppressClick after long-press", "_suppressClick" in nav
   and "onPressAndHold" in nav and nav.count("_suppressClick") >= 3)
ck("P1 hold progress affordance", "_holdProgress" in nav and "450" in nav)
# P1 swipe decay, pixelDelta, RTL sign, one wheel owner
ck("P1 swipe gesture decay", "_swipeAt" in nav and "400" in nav)
ck("P1 swipe pixelDelta", "pixelDelta" in nav)
ck("P1 swipe RTL sign", "_rtl ? -" in nav or "_rtl ?-" in nav)
ck("P1 one wheel owner", "onWheel: wheel => wheel.accepted = true" not in nav
   and "wheelSwallow" in grp and "wheelSwallow: false" in nav)
# P2 focus fallback defaults to window content, never vanishes
ck("P2 focus fallback default", "contentItem" in nav
   and nav.count("focusFallback: root._focusFallback") == 2)
# P2 capsule owns side+middle buttons even over disabled chevron/padding
ck("P2 capsule side/middle owner", "MiddleButton" in nav
   and nav.count("BackButton") >= 2)
# P2 history keyboard opener + AT hint
ck("P2 history Down/Menu/Shift+F10", "Key_Down" in nav and "Key_Menu" in nav
   and "Key_F10" in nav)
ck("P2 history AT hint", "history" in nav.lower().split("accessible.description")[-1][:200]
   or "Press Down" in nav)
# P2 history rows sanitised, deduped, stale-index safe, capped, current anchor
ck("P2 history row sanitize+dedupe", "_cleanText" in nav and "seen" in nav)
ck("P2 history stale-index resolve by id", "_histSnapshot" in nav
   and "findIndex" in nav)
ck("P2 history capped+current anchor", "Current location" in nav
   and "24" in nav)
# P2 arrows/Esc/type grammar + Space+click no double-fire
ck("P2 arrow chevron walk RTL", "Key_Left" in nav and "Key_Right" in nav)
ck("P2 Esc returns focus", "Key_Escape" in nav and nav.count("forceActiveFocus") >= 4)
ck("P2 typing swallowed", "event.text" in nav)
ck("P2 mouse/AT clears held key", nav.count("_keyHeld = false") >= 5)
# P2 capsule Clear truly clear (Theme.capsule both modes, no milky white)
ck("P2 capsule Theme.capsule", "color: Theme.capsule" in grp
   and "0.52 + Theme.glassAlpha" not in grp)
# P3 name/description not duplicated, sanitised destination, Store display name
ck("P3 description not name repeat", "description: root.canBack ? root._backName" not in nav
   and "description: root.canForward ? root._forwardName" not in nav)
ck("P3 label/destination cleaned", nav.count("_cleanText") >= 4)
ck("P3 Store destination display name", "backDestination: win.detailFrom\n" not in store and "backDestination: win.detailFromName" in store
   and "detailFromName" in store)
# P3 geometry shrink + menu anchoring above/RTL
ck("P3 chevron shrinks narrow", "Math.min(30" in nav)
ck("P3 menu above/RTL anchor", "toolTipAbove" in nav.split("_openHistory")[1][:1200]
   and "_rtl" in nav.split("_openHistory")[1][:1200])
# passes kept
ck("keep defaults disabled", "property bool canBack: false" in nav
   and "property bool canForward: false" in nav)
ck("keep auto-repeat never", "isAutoRepeat" in nav)
fails = [n for n, ok in checks if not ok]
for n, ok in checks: print(("PASS " if ok else "FAIL ") + n)
print(f"{len(checks)-len(fails)}/{len(checks)}")
sys.exit(1 if fails else 0)
