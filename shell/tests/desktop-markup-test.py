#!/usr/bin/env python3
# batch861: Desktop icon label is the on-disk file name from
# FolderListModel (deskItem.fileName), shown by default on the
# desktop at login. QML Text defaults to AutoText, so a file
# named <img src="http://127.0.0.1/x"> on the Desktop was parsed
# as rich text and fetched that loopback/LAN URL with no click.
# Every Text sink in Wallpaper.qml must be PlainText.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[2]
qml = (root / "shell/qml/Wallpaper.qml").read_text()
texts = len(re.findall(r"(?<![A-Za-z])Text ?\{", qml))
plain = qml.count("textFormat: Text.PlainText")
fails = []
if texts != 25:
    fails.append(f"expected 25 Text sinks, found {texts}")
if plain != texts:
    fails.append(f"{texts - plain}/{texts} Text sinks lack PlainText")
if "text: deskItem.fileName" not in qml:
    fails.append("desktop fileName sink missing")
if "batch861" not in qml:
    fails.append("batch861 marker missing")
for f in fails:
    print("FAIL", f)
print("ALL PASS" if not fails else f"{len(fails)} FAIL")
sys.exit(1 if fails else 0)
