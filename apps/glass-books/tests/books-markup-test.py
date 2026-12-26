#!/usr/bin/env python3
# Security batch831: Books book/title/path/error text must render
# PlainText, never AutoText markup. A downloaded .txt/.md book body
# is verbatim file content; QML Text defaults to AutoText, so a
# book containing <img src="http://127.0.0.1:8080/x.png"> was parsed
# as rich text and fetched on open. Same for the filename title
# (sidebar/reader/Get Info sheet), library path and error text.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
files = ["apps/glass-books/qml/Main.qml",
         "apps/glass-ui/qml/SidebarItem.qml",
         "apps/glass-ui/qml/EmptyState.qml",
         "apps/glass-ui/qml/GlassSheet.qml"]
fails = []
total = 0
for rel in files:
    src = (root / rel).read_text()
    for m in re.finditer(r'(?m)^(\s*)Text \{', src):
        total += 1
        window = src[m.start():m.start() + 400]
        if "textFormat: Text.PlainText" not in window.split("\n\n")[0]:
            line = src[:m.start()].count("\n") + 1
            fails.append(f"{rel}:{line} Text sink lacks PlainText")
main = (root / files[0]).read_text()
if "batch831" not in main:
    fails.append("batch831 contract comment missing in Books Main.qml")
print(f"{total} Text sinks checked")
for f in fails:
    print("FAIL", f)
print("ALL PASS" if not fails else f"{len(fails)} FAIL")
sys.exit(1 if fails else 0)
