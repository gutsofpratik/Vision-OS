#!/usr/bin/env python3
# batch905: GlassContextMenu row label/glyph/tail come from
# callers; Files Open With submenu label is the .desktop Name=
# verbatim (openwith.cpp localised Name -> openWithApps ->
# label: String(apps[a].name)). All Text sinks must be
# PlainText so AutoText never parses <img src=...> and fetches
# a loopback/LAN URL when a menu/submenu opens.
import re, sys, pathlib
root = pathlib.Path(__file__).resolve().parents[3]
qml = (root / "apps/glass-ui/qml/GlassContextMenu.qml").read_text()
files = (root / "apps/glass-files/qml/Main.qml").read_text()
fails = []
sinks = re.findall(r"(?m)^\s*Text\s*\{", qml)
plain = qml.count("textFormat: Text.PlainText")
print(f"Text sinks={len(sinks)} PlainText={plain}")
if len(sinks) != 6: fails.append(f"expected 6 Text sinks, got {len(sinks)}")
if plain != len(sinks): fails.append(f"{len(sinks)-plain} Text sinks lack PlainText")
if "Text.RichText" in qml: fails.append("RichText present")
if "batch905" not in qml: fails.append("batch905 marker missing")
if "label: String(apps[a].name)" not in files: fails.append("Open With name sink gone")
for f in fails: print("FAIL", f)
print("ALL PASS" if not fails else f"{len(fails)} FAIL")
sys.exit(1 if fails else 0)
