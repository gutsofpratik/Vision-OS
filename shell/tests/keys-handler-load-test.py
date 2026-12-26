#!/usr/bin/env python3
"""Keys handler load guards (Dec 26 2026 shell-degraded P0).

QtQuick Keys has NO onHomePressed/onEndPressed/
onPageUpPressed/onPageDownPressed signal. One such handler
anywhere in a component makes the WHOLE component fail to
load ("Cannot assign to non-existent property"), which took
Main.qml down via SearchOverlay -> TextFieldLike and left
the degraded fallback banner as the desktop. Home/End/Page
keys must dispatch through Keys.onPressed + event.key
(SliderLike pattern). Scan every shipped QML file.
"""
import pathlib, re, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
BAD = re.compile(
    r"Keys\.on(Home|End|PageUp|PageDown)Pressed\s*:"
    r"|Accessible\.(disabled|liveRegion|value|minimumValue"
    r"|maximumValue|onShowMenuAction)\s*:")
fails = []
scanned = 0
for base in ("shell", "apps", "profile"):
    for p in sorted((ROOT / base).rglob("*.qml")):
        scanned += 1
        for n, line in enumerate(p.read_text().splitlines(), 1):
            code = line.split("//", 1)[0]
            if BAD.search(code):
                fails.append(f"{p.relative_to(ROOT)}:{n}: {line.strip()}")
for f in fails:
    print("FAIL", f)
print(f"keys-handler-load: {scanned} qml scanned, "
      f"{len(fails)} invalid assignments")
sys.exit(1 if fails else 0)
