#!/usr/bin/env python3
"""batch1187: IconMap whole-surface (Testing1184 F1-F10) static guards.
Harness/static only -- NOT VM proof."""
import hashlib, json, pathlib, re, collections, sys
ROOT = pathlib.Path(__file__).resolve().parents[3]
fails, n = [], 0
def check(name, cond):
    global n; n += 1
    if not cond: fails.append(name); print("FAIL", name)
def read(p): return (ROOT / p).read_text()
gi = read("apps/glass-ui/qml/GlassIcon.qml")
im = read("apps/glass-ui/qml/IconMap.js")
manifest = json.loads(read("assets/system-icons/manifest.json"))["icons"]
pairs = re.findall(r'^\s*"([^"]+)":\s*"([^"]+)",?$', im, re.M)
pdict = dict(pairs)
# F1 inherited names cannot pass known
check("F1 hasOwnProperty guard", "hasOwnProperty" in gi)
check("F1 no bare map lookup", "IconMap.map[_effectiveName] ||" not in gi)
# F2/F7/F9 generated, one per line, values == manifest + primitives
check("F9 one entry per line", len(pairs) == 174)
check("F2 keys = manifest+export+menu",
      set(pdict) == set(manifest) | {"export", "menu"})
check("F2 values match manifest",
      all(pdict.get(k) == v["mactahoe_symbolic"] for k, v in manifest.items()))
check("F2 primitives marked", "primitives" in im and '"export"' in im)
check("F7 warn names generator+manifest",
      "generate_icon_map.py" in gi and "manifest.json" in gi)
readme = read("assets/system-icons/README.md")
check("F7 README counts 172", "172" in readme and "171" not in readme)
# F3 legacy clobber gone
check("F3 legacy generator gone",
      not (ROOT / "assets/system-icons/generate_system_icons.py").exists())
check("F3 legacy svg/ gone",
      not (ROOT / "assets/system-icons/svg").exists())
check("F3 contact sheet gone/rewritten",
      not (ROOT / "assets/system-icons/render_contact_sheet.py").exists())
check("F3 generator exists",
      (ROOT / "assets/system-icons/generate_icon_map.py").exists())
# F4 identical glyphs only as documented alias groups
h = collections.defaultdict(list)
for p in (ROOT / "assets/system-icons/mactahoe").glob("*.svg"):
    h[hashlib.sha256(p.read_bytes()).hexdigest()].append(p.stem)
groups = sorted(sorted(v) for v in h.values() if len(v) > 1)
check("F4 aliasGroups documented", "aliasGroups" in im)
for g in groups:
    check(f"F4 group documented {g}",
          all(f'"{x}"' in im.split("aliasGroups", 1)[-1] for x in g))
# F5 normalisation central, empty consistent
check("F5 trim+lower+underscore", "_normName" in gi and "toLowerCase" in gi
      and "trim()" in gi and 'replace(/_/g, "-")' in gi)
check("F5 empty after norm is silent-empty", "_hasName: _normName.length > 0" in gi)
# F6 directional set + central flip, media excluded, no hand-flips
check("F6 directional set", "directional" in im
      and '"chevron-left"' in im.split("directional", 1)[-1])
check("F6 central RTL flip", "_rtlMirror" in gi and "Qt.RightToLeft" in gi)
for p in ["shell/qml/ControlCentre.qml", "shell/qml/MenuBar.qml"]:
    check(f"F6 no hand-flip {p}", 'rtl ? "chevron' not in read(p))
check("F6 media next/prev not directional",
      '"next"' not in im.split("directional", 1)[-1].split("]")[0])
# F8 level API wifi/sound like battery
check("F8 wifi level", '"wifi-none"' in gi and '"wifi-low"' in gi)
check("F8 sound level", '"sound-mute"' in gi and '"sound-low"' in gi)
# F10 dynamic-only marked
check("F10 dynamicOnly marked", "dynamicOnly" in im
      and '"usb"' in im.split("dynamicOnly", 1)[-1])
print(f"{n-len(fails)}/{n} checks passed")
sys.exit(1 if fails else 0)
