#!/usr/bin/env python3
"""Security batch811: GlassSharePopover text is plain, never markup.

The popover title is a caller-supplied file/photo name (Files/
Photos) or shared URL (Browser), and each row label is an
installed app's .desktop Name verbatim (glassshare.cpp
targetsFor). A downloaded file named
<img src="http://127.0.0.1:8080/x.png">.png or a planted
.desktop Name carrying that string reached QML Text with no
textFormat, so the AutoText default parsed it as rich text and
fetched the loopback/LAN URL when the share sheet merely opened.
Every dynamic Text sink in the popover must be PlainText.
"""
import pathlib
import re
import sys

root = pathlib.Path(__file__).resolve().parents[3]
pop = (root / "apps/glass-ui/qml/GlassSharePopover.qml").read_text()
eng = (root / "apps/glass-ui/src/glassshare.cpp").read_text()
fail = 0


def check(ok, what):
    global fail
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        fail = 1


# Each dynamic sink: the text: binding and its PlainText twin
# must sit in the same Text element.
sinks = [
    ("title", "text: root.title"),
    ("subtitle", "text: root.subtitle"),
    ("row label", "text: row._label"),
    ("row detail", "text: row._detail"),
]
for name, binding in sinks:
    check(binding in pop, f"{name} sink present ({binding})")
# row._label / row._detail each appear twice (app row + empty
# state); title/subtitle once: 6 dynamic sinks in total.
check(pop.count("textFormat: Text.PlainText") >= 6,
      "all 6 dynamic Text sinks set PlainText "
      f"(found {pop.count('textFormat: Text.PlainText')})")
check("RichText" not in pop and "StyledText" not in pop
      and "onLinkActivated" not in pop,
      "no intentional rich-text rendering in the popover")
# No Text element may bind dynamic text without PlainText in
# the same element (brace-balanced scan).
bad = []
for m in re.finditer(r"\bText\s*\{", pop):
    depth, i = 1, m.end()
    while i < len(pop) and depth:
        depth += {"{": 1, "}": -1}.get(pop[i], 0)
        i += 1
    body = pop[m.end():i - 1]
    if "text:" in body and "textFormat: Text.PlainText" not in body:
        bad.append(pop[:m.start()].count("\n") + 1)
check(not bad, f"no dynamic Text without PlainText (lines {bad})")
check("batch811" in pop, "popover carries the batch811 contract")
check("batch811" in eng,
      "glassshare.cpp documents the plain-text label contract")
print("share-popover-markup:", "FAIL" if fail else "ALL PASS")
sys.exit(fail)
