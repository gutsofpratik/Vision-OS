#!/usr/bin/env python3
"""batch886: LockScreen text must be PlainText, never AutoText.

Notification app/summary reach the lock screen pre-auth; the
server's stripMarkup un-escapes &lt;img ...&gt; into a literal
tag (batch771), and appName is verbatim. AutoText would parse
markup and fetch the img URL while locked. Same for displayName,
lockMessage, passwordHint and error/session text.
"""
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[2]
qml = (root / "shell/qml/LockScreen.qml").read_text()
srv = (root / "shell/src/notificationserver.cpp").read_text()
checks = []
def check(name, ok): checks.append((name, bool(ok)))
texts = len(re.findall(r"\bText\s*\{", qml))
plain = qml.count("textFormat: Text.PlainText")
check(f"all Text sinks PlainText ({plain}/{texts})", texts > 0 and plain == texts)
check("batch886 comment present", "batch886" in qml)
check("notif app sink kept verbatim", "text: notifItem.modelData.app" in qml)
check("notif summary sink kept verbatim", "text: notifItem.modelData.summary" in qml)
check("displayName sink kept verbatim", "text: win.displayName" in qml)
check("passwordHint sink kept verbatim", '"Hint: " + System.passwordHint' in qml)
check("stripMarkup un-escape premise", '&lt;' in srv and "item.summary = stripMarkup(summary)" in srv)
check("no RichText/StyledText anywhere", "RichText" not in qml and "StyledText" not in qml)
check("no onLinkActivated handler", "onLinkActivated" not in qml)
for name, ok in checks:
    print(("PASS " if ok else "FAIL ") + name)
print(f"{sum(ok for _, ok in checks)}/{len(checks)} PASS")
sys.exit(0 if all(ok for _, ok in checks) else 1)
