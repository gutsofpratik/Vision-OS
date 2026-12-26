#!/usr/bin/env python3
"""batch881: Store text must be PlainText. App name/description/
developer/longDescription/screenshot caption come verbatim from
third-party AppStream catalogs (Flatpak remotes, app-info caches);
status/jobOutput embed package/remote strings. Qt AutoText would
parse <img src=...> in a catalog entry and fetch loopback/LAN URLs
merely on opening Discover/detail -- presence beacon."""
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
qml = (root / "apps/glass-store/qml/Main.qml").read_text()
checks = []
def chk(name, ok): checks.append((name, ok))
sinks = len(re.findall(r'(?<![\w.])Text\s*\{', qml))
plain = qml.count("textFormat: Text.PlainText")
chk(f"all Text sinks PlainText ({plain}/{sinks})", sinks > 0 and plain == sinks)
chk("batch881 comment present", "batch881" in qml)
chk("catalog name sink kept verbatim", "text: row.modelData.name" in qml)
chk("longDescription sink kept verbatim", "(win.detailApp || {}).longDescription" in qml)
chk("caption sink kept verbatim", "shotCol.modelData.caption" in qml)
chk("no RichText/StyledText anywhere", "RichText" not in qml and "StyledText" not in qml)
chk("no onLinkActivated handler", "onLinkActivated" not in qml)
fails = [n for n, ok in checks if not ok]
for n, ok in checks: print(("PASS " if ok else "FAIL ") + n)
print(f"{len(checks)-len(fails)}/{len(checks)} PASS")
sys.exit(1 if fails else 0)
