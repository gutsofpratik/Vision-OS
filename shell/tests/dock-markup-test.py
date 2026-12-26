#!/usr/bin/env python3
# batch856: Dock text is attacker-controlled (Downloads file
# name, window caption/title, app .desktop name, context-menu
# label) and must never render as AutoText rich text, where
# <img src="http://127.0.0.1/x"> would be fetched on hover.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[2]
qml = (root / "shell/qml/Dock.qml").read_text()
fails = []
texts = len(re.findall(r"\bText\s*\{", qml))
plain = qml.count("textFormat: Text.PlainText")
if plain != texts:
    fails.append(f"{texts-plain}/{texts} Text sinks lack PlainText")
for sink in ("win.hoverLabel", "win.contextName",
             "card.modelData.caption", "stackItem.modelData.name",
             "ctxItem.modelData.label", "win.previewName"):
    if sink not in qml:
        fails.append(f"missing sink {sink}")
if "batch856" not in qml:
    fails.append("batch856 marker missing")
for f in fails:
    print("FAIL", f)
print("dock-markup-test:", "FAIL" if fails else "ALL PASS",
      f"({plain}/{texts} PlainText)")
sys.exit(1 if fails else 0)
