#!/usr/bin/env python3
# Security batch766: font family names are font-file-controlled
# (batch416) and fc-list stderr reaches Fonts.error; every
# dynamic Text sink showing them must be PlainText, never
# AutoText (which parses markup and fetches <img> URLs).
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
fails = []
def check(name, ok):
    print(("PASS " if ok else "FAIL ") + name)
    if not ok: fails.append(name)
def sinks(path):
    s = (root / path).read_text()
    out = []
    for m in re.finditer(r'\bText\s*\{', s):
        blk = s[m.start():].split('}', 1)[0]
        tm = re.search(r'text:\s*([^\n]+)', blk)
        if tm and not tm.group(1).strip().startswith(('"', "'", 'qsTr')):
            out.append((tm.group(1).strip()[:60], 'Text.PlainText' in blk[:tm.end()+200]))
    return s, out
for path, want in [("apps/glass-fonts/qml/Main.qml", 5),
                   ("apps/glass-ui/qml/EmptyState.qml", 3),
                   ("apps/glass-ui/qml/SidebarItem.qml", 2)]:
    s, dyn = sinks(path)
    check(f"{path}: {len(dyn)} dynamic sinks (want {want})", len(dyn) == want)
    for expr, plain in dyn:
        check(f"{path}: PlainText for {expr}", plain)
    check(f"{path}: no RichText/AutoText",
          "RichText" not in s and "AutoText" not in s)
be = (root / "apps/glass-fonts/src/backend.cpp").read_text()
check("backend consumer contract (batch766 PlainText)",
      "batch766" in be and "PlainText" in be)
print(f"\n{len(fails)} FAIL" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
