#!/usr/bin/env python3
# batch1157: apps GlassScrollBar whole surface (Testing batch1154 F1-F10),
# porting shell batch1042 shapes to the apps copy.
import pathlib, sys
R = pathlib.Path(__file__).resolve().parents[3]
bar = (R/"apps/glass-ui/qml/GlassScrollBar.qml").read_text()
checks = []
def ck(n, ok): checks.append((n, bool(ok)))
ck("F1 unshown press falls through", "mouse.accepted = false" in bar and "!bar._shown" in bar)
ck("F2 scrolling gates hover", 'bar._mode !== "scrolling"' in bar and "containsMouse" in bar)
ck("F3 overscroll clamp+shrink+percent", "_overshoot" in bar and "Math.max(0, Math.min(100" in bar)
ck("F4 page hold repeat", "pageTimer" in bar and "interval: 350" in bar)
ck("F5 cancelFlick+animated paging", bar.count("cancelFlick()") >= 2 and "_animateTo" in bar)
ck("F6 thumb capped at bar height", "Math.min(bar.height" in bar)
ck("F7 halo+pressed ink+always track", "border.color" in bar and "pressed ? 1" in bar and '_mode === "always"' in bar)
ck("F8 surfaceName AT", "surfaceName" in bar and "range 0 to 100" in bar)
ck("F9 right/middle+double+Esc", "RightButton" in bar and "MiddleButton" in bar and "onEscapePressed" in bar and "_lastPageMs" in bar)
ck("F10 reset+mode validation", "onTargetChanged" in bar and "onScrollableChanged" in bar and "console.warn" in bar and "_resetState" in bar)
ck("batch1157 marker", "batch1157" in bar)
fails=[n for n,ok in checks if not ok]
for n,ok in checks: print(("PASS " if ok else "FAIL ")+n)
print(f"{len(checks)-len(fails)}/{len(checks)}")
sys.exit(1 if fails else 0)
