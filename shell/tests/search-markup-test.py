#!/usr/bin/env python3
# Security batch851: Spotlight result label/detail are verbatim
# file/app/calendar/contact/dictionary/mail/clipboard names.
# Every Text sink in SearchOverlay.qml must be PlainText so a
# name like <img src="http://127.0.0.1/x"> is shown literally,
# never parsed as rich text / fetched on search.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[2]
qml = (root / "shell/qml/SearchOverlay.qml").read_text()
# Split into Text { ... } blocks by brace balance.
blocks, i = [], 0
for m in re.finditer(r'\bText\s*\{', qml):
    depth, j = 1, m.end()
    while j < len(qml) and depth:
        depth += {"{": 1, "}": -1}.get(qml[j], 0); j += 1
    blocks.append(qml[m.start():j])
fails = []
if len(blocks) != 21:
    fails.append(f"expected 21 Text sinks, found {len(blocks)}")
for n, b in enumerate(blocks, 1):
    if "textFormat: Text.PlainText" not in b:
        fails.append(f"Text sink #{n} lacks PlainText: {b[:90]!r}")
for needle in ("row.modelData.label", "row.modelData.detail",
               "win.status", "win.emptyText()"):
    if needle not in qml:
        fails.append(f"dynamic sink source missing: {needle}")
for f in fails: print("FAIL", f)
print("ALL PASS" if not fails else f"{len(fails)} FAIL")
sys.exit(1 if fails else 0)
