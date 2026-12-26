#!/usr/bin/env python3
# Security batch836: Terminal chrome text must render PlainText,
# never AutoText markup. Tab title is OSC 0/2 payload verbatim
# (vtgrid oscDispatch -> titleChanged -> tab.title -> tabLabel),
# cwd is OSC 7, status carries the transcript path derived from
# the title: a remote shell / catted file emitting
# OSC 2 ; <img src="http://127.0.0.1:8080/x.png"> BEL was parsed
# as rich text in the tab pill and fetched the loopback/LAN URL.
# The transcript pane itself (TextAreaLike, escaped RichText) is
# untouched; every chrome Text sink is plain-by-grammar.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
rel = "apps/glass-terminal/qml/Main.qml"
src = (root / rel).read_text()
fails = []
total = 0
for m in re.finditer(r'(?m)^(\s*)Text \{', src):
    total += 1
    window = src[m.start():m.start() + 400]
    if "textFormat: Text.PlainText" not in window.split("\n\n")[0]:
        line = src[:m.start()].count("\n") + 1
        fails.append(f"{rel}:{line} Text sink lacks PlainText")
if "batch836" not in src:
    fails.append("batch836 contract comment missing in Terminal Main.qml")
print(f"{total} Text sinks checked")
for f in fails:
    print("FAIL", f)
print("ALL PASS" if not fails else f"{len(fails)} FAIL")
sys.exit(1 if fails else 0)
