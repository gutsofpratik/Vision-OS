#!/usr/bin/env python3
"""batch891: Notes text must be PlainText, never AutoText/RichText.

Folder sync is untrusted input (backend.cpp: "sync-folder content
is untrusted input", hostile-writer checks in storedMapFor), yet a
remote note's title/folder travel verbatim into the card list, and
the card preview is plainTextOf(body) -- an &lt;img ...&gt; in the
HTML body un-escapes to a literal tag. AutoText parsed that markup
and fetched the img URL on merely opening Notes. The card tag row
was explicit Text.RichText. frontend797 covered only 3 menu sinks.
The editor TextEdit.RichText is the note body itself and stays.
"""
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
qml = (root / "apps/glass-notes/qml/Main.qml").read_text()
be = (root / "apps/glass-notes/src/backend.cpp").read_text()
checks = []
def check(name, ok): checks.append((name, bool(ok)))
texts = len(re.findall(r"\bText\s*\{", qml))
plain = qml.count("textFormat: Text.PlainText")
check(f"all Text sinks PlainText ({plain}/{texts})", texts > 0 and plain == texts)
check("batch891 comment present", "batch891" in qml)
check("card title sink kept verbatim", "card.modelData.title" in qml)
check("card preview sink kept verbatim", "card.modelData.preview" in qml)
check("card folder sink kept verbatim", "text: card.modelData.folder" in qml)
check("sync-untrusted premise", "sync-folder content is untrusted" in be)
check("no Text.RichText/StyledText", "Text.RichText" not in qml and "StyledText" not in qml)
check("editor TextEdit.RichText kept", "textFormat: TextEdit.RichText" in qml)
check("no onLinkActivated handler", "onLinkActivated" not in qml)
for name, ok in checks:
    print(("PASS " if ok else "FAIL ") + name)
print(f"{sum(ok for _, ok in checks)}/{len(checks)} PASS")
sys.exit(0 if all(ok for _, ok in checks) else 1)
