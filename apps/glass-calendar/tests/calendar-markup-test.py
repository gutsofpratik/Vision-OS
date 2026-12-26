#!/usr/bin/env python3
# Security batch791: event/invite/calendar text is remote-chosen
# (CalDAV/ICS SUMMARY, LOCATION, ORGANIZER CN, calendar display
# name, sync error/status) and reaches QML Text sinks verbatim.
# QML Text defaults to AutoText, so a title like
# <img src="http://127.0.0.1:8080/x.png"> is parsed as markup
# and fetched on display. Every such sink must be PlainText.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
qml = (root / "apps/glass-calendar/qml/Main.qml").read_text()
be = (root / "apps/glass-calendar/src/backend.cpp").read_text()

SINKS = [
    "hit.modelData.title", "hit.modelData.location",
    "invCard.modelData.title", "invCard.modelData.organizerName",
    "Calendar.syncError", "Calendar.syncStatus",
    "remoteCal.modelData.name", "pill.modelData.title",
    "adPill.modelData.title", "blk.modelData.ev.title",
    "blk.modelData.ev.location", "Calendar.error",
    "acctCal.modelData.name", "conflictCard.modelData.title",
    "crow.label", "win.calendars.filter", "field.placeholder",
]

def enclosing_text_block(src, pos):
    start = src.rfind("Text {", 0, pos)
    if start < 0:
        return ""
    depth = 0
    for i in range(start, len(src)):
        if src[i] == "{":
            depth += 1
        elif src[i] == "}":
            depth -= 1
            if depth == 0:
                return src[start:i + 1]
    return src[start:]

fails = 0
for sink in SINKS:
    # only occurrences inside a text: binding (skip Accessible.name,
    # visible:, JS logic)
    blocks = {}
    for m in re.finditer(re.escape(sink), qml):
        line = qml[qml.rfind("\n", 0, m.start()) + 1:m.start()]
        if "Accessible" in line or "visible:" in line:
            continue
        blk = enclosing_text_block(qml, m.start())
        # sink must sit inside the text: binding, not an
        # Accessible.name/.arg() or visible: expression
        rel = m.start() - qml.rfind("Text {", 0, m.start())
        if "text:" in blk and sink in blk[blk.find("text:"):] \
                and rel > blk.find("text:"):
            blocks[blk] = blk
    if not blocks:
        print(f"FAIL no text sink found for {sink}"); fails += 1; continue
    for blk in blocks.values():
        ok = "textFormat: Text.PlainText" in blk
        print(f"{'ok  ' if ok else 'FAIL'} {sink} PlainText={ok}")
        fails += 0 if ok else 1

ok = "batch791" in be and "PlainText" in be
print(f"{'ok  ' if ok else 'FAIL'} backend consumer contract (batch791 PlainText)")
fails += 0 if ok else 1
print("ALL PASS" if fails == 0 else f"{fails} FAIL")
sys.exit(1 if fails else 0)
