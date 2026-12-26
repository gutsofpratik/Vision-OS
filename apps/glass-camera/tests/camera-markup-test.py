#!/usr/bin/env python3
# Security batch776: camera device name/driver/bus (V4L2 cap.card
# is device-chosen, 32 bytes fits <img src=http://127.0.0.1/x>;
# QtMultimedia description likewise), status/error, viewing file
# name and paths are device/file-controlled text. QML Text
# defaults to AutoText, which parses markup and fetches <img>
# sources -- every dynamic sink must be Text.PlainText.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
fails = []
def check(name, ok):
    print(("PASS " if ok else "FAIL ") + name)
    if not ok: fails.append(name)

def text_blocks(src):
    blocks = []
    for m in re.finditer(r'\bText\s*\{', src):
        i = m.end(); depth = 1
        while i < len(src) and depth:
            if src[i] == '{': depth += 1
            elif src[i] == '}': depth -= 1
            i += 1
        blocks.append(src[m.start():i])
    return blocks

for rel in ["apps/glass-camera/qml/Main.qml",
            "apps/glass-ui/qml/SidebarItem.qml"]:
    src = (root / rel).read_text()
    dyn = []
    for b in text_blocks(src):
        tm = re.search(r'\btext:\s*(.+)', b)
        if not tm: continue
        expr = tm.group(1).strip()
        # Pure literal / translated / numeric sinks are safe.
        if re.fullmatch(r'qsTr\("[^"]*"\)[;]?', expr): continue
        if re.fullmatch(r'"[^"]*"[;]?', expr): continue
        if 'qsTr(' in expr and not re.search(
                r'Camera\.|win\.|modelData|root\.label|root\.badge'
                r'|\.arg\([^)]*(name|path|driver|bus|error|modified)',
                b):
            continue
        dyn.append(b)
    bad = [b for b in dyn if "textFormat: Text.PlainText" not in b]
    print(f"{rel}: {len(dyn)} dynamic sinks, {len(bad)} lacking PlainText")
    for b in bad:
        print("  MISSING:", re.search(r'\btext:\s*(.+)', b).group(1)[:90])
    check(f"{rel} dynamic Text sinks PlainText", not bad)

backend = (root / "apps/glass-camera/src/backend.cpp").read_text()
check("backend consumer contract comment (batch776)",
      "batch776" in backend and "PlainText" in backend)
payload = "<img src=http://127.0.0.1/x>"
check("payload fits 32-byte V4L2 card field", len(payload) <= 32)
print("ALL PASS" if not fails else f"{len(fails)} FAIL")
sys.exit(1 if fails else 0)
