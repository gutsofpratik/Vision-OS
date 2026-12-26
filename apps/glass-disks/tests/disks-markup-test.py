#!/usr/bin/env python3
# Security batch786: storage-device text must never render as QML
# AutoText markup. lsblk LABEL/MODEL are device-chosen verbatim
# strings (a USB volume label / firmware model string), parentName
# derives from them, and status/error/smartDetail embed volume
# names, mount points and tool output. A volume labelled
# <img src=http://127.0.0.1/x> was parsed as rich text and
# fetched on merely opening Disks -- a loopback/LAN presence
# beacon from plugged-in media. The confirm dialog title also
# embeds the volume name. Every dynamic Text sink must pin
# textFormat: Text.PlainText. Harness is NOT VM proof.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
fails = []
def text_blocks(src):
    blocks = []
    for m in re.finditer(r'\bText\s*\{', src):
        i, depth, j = m.end(), 1, m.end()
        while j < len(src) and depth:
            if src[j] == '{': depth += 1
            elif src[j] == '}': depth -= 1
            j += 1
        blocks.append(src[i:j])
    return blocks
def check_all_plain(rel, expect):
    src = (root / rel).read_text()
    blocks = text_blocks(src)
    missing = [b.strip().splitlines()[0][:70] for b in blocks
               if 'textFormat: Text.PlainText' not in b]
    print(f"{rel}: {len(blocks)} Text sinks, {len(missing)} lacking PlainText")
    for m in missing: print(f"  MISSING: {m}")
    if len(blocks) != expect or missing: fails.append(rel)
    else: print(f"PASS {rel} all Text sinks PlainText")
check_all_plain("apps/glass-disks/qml/Main.qml", 24)
check_all_plain("apps/glass-ui/qml/GlassDialog.qml", 2)
backend = (root / "apps/glass-disks/src/backend.cpp").read_text()
if "batch786" in backend and "PlainText" in backend:
    print("PASS backend consumer contract comment (batch786)")
else:
    print("FAIL backend consumer contract comment (batch786)"); fails.append("contract")
payload = "<img src=http://127.0.0.1/x>"
print(f"payload {payload!r} len={len(payload)} fits NTFS 32-char label: {len(payload)<=32}")
if len(payload) > 32: fails.append("payload")
print(f"{len(fails)} FAIL" if fails else "ALL PASS")
sys.exit(1 if fails else 0)
