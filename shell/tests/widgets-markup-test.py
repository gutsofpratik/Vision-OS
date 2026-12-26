#!/usr/bin/env python3
# batch895: WidgetsPanel weather place/condition text is remote
# geocoding/feed data persisted in places.json and returned verbatim
# by System.weatherWidget(); every Text sink must be PlainText so
# AutoText never parses <img src=...> and fetches it on panel open.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[2]
qml = (root/"shell/qml/WidgetsPanel.qml").read_text()
checks = []
def check(name, ok): checks.append((name, bool(ok)))
sinks = re.findall(r"(?m)^\s*Text\s*\{", qml)
check("16 Text sinks", len(sinks)==16)
check("all sinks PlainText", qml.count("textFormat: Text.PlainText")==16)
check("no RichText/StyledText", "Text.RichText" not in qml and "Text.StyledText" not in qml)
check("batch895 comment", "batch895" in qml)
check("weather name sink present", "win.weather.name" in qml)
check("weather condition sink present", "win.weather.condition" in qml)
check("card title sink present", "card.modelData.title" in qml)
check("hidden title sink present", "hiddenRow.modelData.title" in qml)
check("guard D492", "D492" in (root/"scripts/security-guards-test.py").read_text())
fails=[n for n,ok in checks if not ok]
for n,ok in checks: print(("PASS " if ok else "FAIL ")+n)
print(f"{len(checks)-len(fails)}/{len(checks)} PASS")
sys.exit(1 if fails else 0)
