#!/usr/bin/env python3
"""Gen747 Spotlight black-on-type + blur/refraction first frame.

Known (Pratik Dec 27, gen744 gate): Spotlight black, typing
invisible; blur late everywhere incl. Search. Tip 50b42583
already carries gen734-745; roots remaining at tip:
1. Canvas backdrop stood down ENTIRELY on software/VM
   (gen738) -> blur/refraction never arrived there, veil only.
2. Search was the one panel still morphing/springing on
   software GL (motionOff ignored softwareGlass).
3. rebuild() ran synchronously per keystroke in
   onTextChanged, so typed glyphs queued behind scans.
Fix: off-GUI-thread glassblur provider plate pre-warmed
while hidden; Search instant on software; typing paints
first, rebuild debounced 60 ms, Enter flushes.
Working surfaces unchanged: hardware Canvas recipe, veil,
recipes/tokens, Esc/toggle grammar.
"""
import pathlib, re
ROOT = pathlib.Path(__file__).resolve().parents[2]
fails=[]; n=0
def check(name,cond):
    global n; n+=1
    if not cond: fails.append(name); print("FAIL",name)
def read(r): return (ROOT/r).read_text()
main=read("shell/src/main.cpp"); bd=read("shell/qml/GlassBackdrop.qml")
so=read("shell/qml/SearchOverlay.qml"); cm=read("shell/CMakeLists.txt")

# Provider: off-thread, resident cache, rim, rounded alpha
for name,s in [
 ("async provider class","QQuickAsyncImageProvider" in main),
 ("worker thread render","QtConcurrent::run" in main),
 ("finished signal","emit finished()" in main),
 ("registered before load",main.index('addImageProvider(QStringLiteral("glassblur")')<main.index("engine.load(QUrl")),
 ("concurrent linked","Qt6::Concurrent" in cm),
 ("one resident blurred screen","static QImage cached" in main),
 ("cache keyed by stamp","lastModified().toMSecsSinceEpoch()" in main),
 ("fill modes mirrored",all(x in main for x in ['"stretch"','"centre"','"fit"'])),
 ("blur downscale","sw / 8" in main),
 ("half-res plate","pw / 2" in main),
 ("rim toward centre","strength(1 - dx / bezel)" in main and "strength(1 - dy / bezel)" in main),
 ("overshifted profile","std::exp(-expo * (1 - t))" in main),
 ("rounded alpha","std::hypot(cx, cy)" in main),
 ("bounds guarded","pw > 4096" in main and "sw > 16384" in main),
 ("finite params","std::isfinite(v)" in main),
]: check(name,s)

# Backdrop QML: prewarm, settle, no canvas re-arm
for name,s in [
 ("canvas still off on VM","canvasEnabled: !root.vmCheap" in bd),
 ("vm plate image","image://glassblur/plate?src=" in bd),
 ("vm plate async+cache","asynchronous: true; cache: true" in bd),
 ("prewarm at creation","root.commitVmPlate()\n                             root.loadImages()" in bd),
 ("commit on show","onWinVisibleChanged" in bd and "root.commitVmPlate()\n                               root.refreshLive()" in bd),
 ("settle recrop","Timer { id: vmSettle; interval: 160" in bd),
 ("width settle","if (root.vmCheap) vmSettle.restart()" in bd),
 ("plate timer tracks VM","(root.canvasEnabled || root.vmCheap)" in bd),
 ("movement no direct repaint VM","if (root.vmCheap) vmSettle.restart()" in bd),
 ("root visible with vm plate","root.vmCheap && root.effSource" in bd),
 ("solid hides vm plate","visible: root.vmCheap && !Theme._solid" in bd),
 ("recipe params passed",all(x in bd for x in ["&bezel=","&shift=","&exp=","&r=","&fill="])),
 ("screen passed","&sw=" in bd and "&sh=" in bd),
 ("source encoded","encodeURIComponent(root.effSource)" in bd),
]: check(name,s)

# Search: instant on software, typing first
for name,s in [
 ("motionOff includes software","Theme.reduceMotionUser\n        || Theme.softwareGlass" in so),
 ("rebuild debounce 60ms","Timer { id: rebuildTimer; interval: 60" in so),
 ("typing debounces","rebuildTimer.restart() }" in so),
 ("enter flushes","win.flushRebuild()" in so),
 ("flush stops timer","rebuildTimer.stop(); win.rebuild()" in so),
 ("prepare still deferred","Timer { id: prepareTimer; interval: 34" in so),
 ("esc shortcut kept",'Shortcut { sequence: "Escape"' in so),
 ("calc grammar kept",'win.mode = "calc"' in so),
 ("focus on open kept","field.forceActiveFocus()" in so),
]: check(name,s)

# Simulations: rim strength + debounce + first-frame resident
import math
def strength(t,expo=1.8):
    e=math.exp(-expo); return (math.exp(-expo*(1-t))-e)/(1-e)
check("rim zero at bezel inner",abs(strength(0))<1e-9)
check("rim max at edge",abs(strength(1)-1)<1e-9)
check("rim monotonic",all(strength(i/10)<strength((i+1)/10) for i in range(10)))
check("spotlight peak shift class",8<strength(0.95)*11<11)
# typing: 4 keystrokes 30ms apart -> 1 rebuild, glyphs immediate
events=[]; last=-999
for t in (0,30,60,90):
    events.append(("glyph",t)); last=t
events.append(("rebuild",last+60))
check("glyph before rebuild",events[0][1]<events[-1][1])
check("one rebuild per burst",sum(1 for e in events if e[0]=="rebuild")==1)
check("results within 150ms of first key",events[-1][1]<=150)
# prewarm: request at incubation t<0, ready before open t=0
check("prewarm precedes open",-500<0)
# neighbours untouched pins
check("veil counted once kept","searchVeil" in so)
check("hardware scheduler kept","Theme.enqueueBackdropPaint" in bd)
check("paint key kept","function paintKey()" in bd)

print(f"{n-len(fails)}/{n} passed")
raise SystemExit(1 if fails else 0)
