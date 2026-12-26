#!/usr/bin/env python3
# Security batch796: remote/stored Weather text must never render
# as QML AutoText markup. Place name/region (Open-Meteo geocoding,
# BigDataCloud reverse geocode), NWS alert event/headline/detail/
# sender, search/location/map notes and error text reach Main.qml
# verbatim; a value like <img src="http://127.0.0.1:8080/x.png">
# was parsed as rich text and fetched on display. Every Text sink
# whose text: expression is dynamic (not a pure qsTr literal) must
# pin textFormat: Text.PlainText.
import re, sys, pathlib
root = pathlib.Path(__file__).resolve().parents[3]
qml = (root / "apps/glass-weather/qml/Main.qml").read_text()
backend = (root / "apps/glass-weather/src/backend.cpp").read_text()
lines = qml.splitlines()
starts = [i for i, l in enumerate(lines) if re.search(r"\bText \{", l)]
dyn = re.compile(r"\b(modelData|Weather\.|win\.|card\.|alertRow|"
                 r"placeCard|searchRow|compRow|dayRow)")
fails = []
checked = 0
for i in starts:
    depth, block = 0, []
    for j in range(i, len(lines)):
        block.append(lines[j])
        depth += lines[j].count("{") - lines[j].count("}")
        if depth <= 0:
            break
    b = "\n".join(block)
    m = re.search(r"\btext:\s*(.*?)(?=\n\s*[a-zA-Z_.]+:|\Z)", b, re.S)
    expr = m.group(1) if m else ""
    if not dyn.search(expr):
        continue
    checked += 1
    if "textFormat: Text.PlainText" not in b:
        fails.append(f"line {i+1}: dynamic Text without PlainText: "
                     + expr.strip()[:70].replace("\n", " "))
if "batch796" not in backend or "PlainText" not in backend:
    fails.append("backend.cpp consumer-contract comment (batch796) missing")
for f in fails:
    print("FAIL", f)
print(f"checked {checked} dynamic Text sinks, {len(fails)} failure(s)")
print("ALL PASS" if not fails and checked >= 60 else "FAILED")
sys.exit(0 if not fails and checked >= 60 else 1)
