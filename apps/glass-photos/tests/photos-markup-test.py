#!/usr/bin/env python3
"""Photos text markup (security batch876).

Photo name is the on-disk file name verbatim (backend.cpp
info.fileName() into row "name" and metadata name), album
names are Pictures folder names, duplicates/status embed
file names and paths, info rows carry EXIF values. The grid
tile label, viewer name, album cards and status render them
in QML Text sinks. With no textFormat, AutoText parses a
downloaded photo named <img src="http://127.0.0.1/x">.png as
rich text and fetches the loopback/LAN URL on merely opening
Photos / hovering the tile -- presence beacon before any
photo is opened. Every sink PlainText.
"""
import pathlib, sys

ROOT = pathlib.Path(__file__).resolve().parents[3]
fails, n = [], 0
def check(name, cond):
    global n; n += 1
    if not cond:
        fails.append(name); print("FAIL", name)
    else:
        print("ok", name)
def read(p): return (ROOT / p).read_text()

main = read("apps/glass-photos/qml/Main.qml")
backend = read("apps/glass-photos/src/backend.cpp")

check("name verbatim from file name",
      '{QStringLiteral("name"), info.fileName()}' in backend)
check("tile label sink", "text: tile.modelData.item.name" in main)
check("viewer name sink", "text: win.meta.name" in main)
check("album card sink", "text: collCard.modelData.name" in main)
check("status sink", "Photos.status" in main)
sinks = main.count("Text {")
check(f"all {sinks} Text sinks PlainText",
      main.count("textFormat: Text.PlainText") == sinks and sinks >= 60)
check("batch876 comment present", "batch876" in main)
check("live text edit explicit PlainText",
      "textFormat: TextEdit.PlainText" in main)

print(f"{n - len(fails)}/{n} PASS" if not fails else f"{len(fails)} FAIL")
sys.exit(1 if fails else 0)
