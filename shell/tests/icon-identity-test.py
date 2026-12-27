#!/usr/bin/env python3
"""Icon identity guards (Dec 26, 2026).

Pratik: Calendar icon was Google Calendar's (calendar-blue-31
links upstream to google-calendar), Translate had an icon issue
+ "unnecessary black fading" (translator chained to the UN-
emblem locale tile fading to black). Reminders was a blank
clipboard with a black page-curl fade. Symbolic audit: wrench
garbled/clipped, keyboard was the Command glyph, globe a
compass needle, flashlight a sun, split-* open books,
translate a dictionary book, location a paper plane.
"""
import json, pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
fails, n = [], 0
def check(name, cond):
    global n; n += 1
    if not cond: fails.append(name); print("FAIL", name)
def read(p): return (ROOT / p).read_text()

aliases = read("assets/icon-theme-src/aliases.tsv")
for row in ["org.glassos.Calendar\tapps/calendar",
            "org.glassos.Translate\tapps/gtranslator",
            "org.glassos.Reminders\tapps/planner"]:
    check(f"alias {row}", row in aliases)
for bad in ["calendar-blue-31", "apps/translator", "stock_tasks",
            "google-calendar", "google-translate"]:
    check(f"no {bad} in aliases", bad not in
          "\n".join(l for l in aliases.splitlines()
                    if not l.startswith("#")))
for p in ["shell/qml/Launcher.qml", "shell/qml/SearchOverlay.qml"]:
    t = read(p)
    for good in ["apps/scalable/calendar.svg",
                 "apps/scalable/gtranslator.svg",
                 "apps/scalable/planner.svg"]:
        check(f"{p} {good}", good in t)
    for bad in ["calendar-blue-31", "/translator.svg", "stock_tasks"]:
        check(f"{p} no {bad}", bad not in t)

manifest = json.loads(read("assets/system-icons/manifest.json"))["icons"]
want = {"globe": "globe-symbolic",
        "keyboard": "preferences-desktop-keyboard-symbolic",
        "translate": "preferences-desktop-locale-symbolic",
        "wrench": "wrench-wide-symbolic",
        "location": "mark-location-symbolic",
        "flashlight": "flashlight-on",
        "split-right": "builder-split-tab-right-symbolic"}
for k, v in want.items():
    check(f"manifest {k} -> {v}",
          manifest[k]["mactahoe_symbolic"] == v)
check("split-below rotated variant",
      "rotated" in manifest["split-below"]["mactahoe_symbolic"])
for name in list(want) + ["split-below"]:
    svg = read(f"assets/system-icons/mactahoe/{name}.svg")
    check(f"{name}.svg placeholder-white", "#363636" not in svg
          and "#ffffff" in svg.lower())
check("split-below != split-right artwork",
      read("assets/system-icons/mactahoe/split-below.svg") !=
      read("assets/system-icons/mactahoe/split-right.svg"))

# batch1187: IconMap.js == manifest + primitives, generated in sync
import re as _re, subprocess as _sp
_im = read("apps/glass-ui/qml/IconMap.js")
_pairs = dict(_re.findall(r'^\s*"([^"]+)":\s*"([^"]+)",?$', _im, _re.M))
check("IconMap keys = manifest+export+menu",
      set(_pairs) == set(manifest) | {"export", "menu"})
check("IconMap values = manifest",
      all(_pairs.get(k) == v["mactahoe_symbolic"]
          for k, v in manifest.items()))
check("IconMap generator --check",
      _sp.run(["python3", "assets/system-icons/generate_icon_map.py",
               "--check"], cwd=ROOT).returncode == 0)
print(f"{n - len(fails)}/{n} checks passed")
sys.exit(1 if fails else 0)
