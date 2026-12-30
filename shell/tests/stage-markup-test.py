#!/usr/bin/env python3
# batch900: StageStrip recent-app name is the .desktop Name=
# verbatim (appsmodel.cpp scan -> Apps.dock -> stageRecents ->
# stageApp.modelData.name). All Text sinks must be PlainText so
# AutoText never parses <img src=...> and fetches a loopback/LAN
# URL when the strip is shown on the desktop.
import re, sys, pathlib
root = pathlib.Path(__file__).resolve().parents[2]
qml = (root / "shell/qml/StageStrip.qml").read_text()
fails = []
sinks = re.findall(r"\bText\s*\{", qml)
plain = qml.count("textFormat: Text.PlainText")
print(f"Text sinks={len(sinks)} PlainText={plain}")
if len(sinks) != 10: fails.append(f"expected 10 Text sinks, got {len(sinks)}")
if plain != len(sinks): fails.append(f"{len(sinks)-plain} Text sinks lack PlainText")
if "Text.RichText" in qml: fails.append("RichText present")
if "batch900" not in qml: fails.append("batch900 marker missing")
if "stageApp.modelData.name" not in qml: fails.append("recent-app name sink gone")
for f in fails: print("FAIL", f)
print("ALL PASS" if not fails else f"{len(fails)} FAIL")
sys.exit(1 if fails else 0)
