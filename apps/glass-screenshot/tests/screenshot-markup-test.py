#!/usr/bin/env python3
# Security batch841: Screenshot chrome text must render
# PlainText, never AutoText markup. Recent-capture names are
# on-disk filenames from the save folder (Pictures/Desktop/
# Downloads/custom) listed automatically on open, lastName/
# status/save-location labels embed opened-image and folder
# names verbatim: a planted/downloaded file named e.g.
# <img src="http:&#47;&#47;127.0.0.1:8080&#47;x.png">-annotated.png
# was parsed as rich text in the recents strip and fetched
# the loopback/LAN URL before any click. Every Text sink in
# this window is plain-by-grammar.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
rel = "apps/glass-screenshot/qml/Main.qml"
src = (root / rel).read_text()
fails = []
total = 0
for m in re.finditer(r'(?m)^(\s*)Text \{', src):
    total += 1
    window = src[m.start():m.start() + 400]
    if "textFormat: Text.PlainText" not in window.split("\n\n")[0]:
        line = src[:m.start()].count("\n") + 1
        fails.append(f"{rel}:{line} Text sink lacks PlainText")
if "batch841" not in src:
    fails.append("batch841 contract comment missing in Screenshot Main.qml")
print(f"{total} Text sinks checked")
for f in fails:
    print("FAIL", f)
print("ALL PASS" if not fails else f"{len(fails)} FAIL")
sys.exit(1 if fails else 0)
