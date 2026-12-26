#!/usr/bin/env python3
"""Security batch826: Monitor process-controlled text must never
render as AutoText markup. Row name is exe basename from argv0 /
.desktop Name, inspector command is full /proc cmdline verbatim,
plus mount/interface/thermal/battery/status text. QML AutoText
parses <img src=...> and fetches it on merely opening Monitor.
Every Text sink in Main.qml must pin textFormat: Text.PlainText,
and backend.cpp must carry the consumer contract comment."""
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
qml = (root / "apps/glass-monitor/qml/Main.qml").read_text()
backend = (root / "apps/glass-monitor/src/backend.cpp").read_text()
fails = []
# brace-match each Text { ... } block (strings may contain braces rarely; strip strings)
stripped = re.sub(r'"(?:\\.|[^"\\])*"', '""', qml)
sinks = []
for m in re.finditer(r'\bText\s*\{', stripped):
    depth, i = 1, m.end()
    while i < len(stripped) and depth:
        depth += (stripped[i] == '{') - (stripped[i] == '}')
        i += 1
    sinks.append(stripped[m.start():i])
print(f"Text sinks: {len(sinks)}")
if len(sinks) < 39:
    fails.append(f"expected >=39 Text sinks, found {len(sinks)}")
bad = [n for n, s in enumerate(sinks) if "textFormat: Text.PlainText" not in s]
if bad:
    fails.append(f"{len(bad)} Text sink(s) lacking textFormat: Text.PlainText (indices {bad})")
if "batch826" not in backend or "PlainText" not in backend:
    fails.append("backend.cpp consumer-contract comment (batch826/PlainText) missing")
for f in fails:
    print("FAIL:", f)
print("ALL PASS" if not fails else f"{len(fails)} FAIL")
sys.exit(1 if fails else 0)
