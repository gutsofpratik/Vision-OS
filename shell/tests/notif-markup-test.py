#!/usr/bin/env python3
# Security batch771: stripMarkup() removes <...> tags and THEN
# un-escapes &lt;/&gt;/&quot;/&amp;, so a sender-supplied
# summary/body of &lt;img src="http://127.0.0.1/x"&gt; survives
# stripping and is stored as a literal <img ...> tag. appName
# and action labels are stored verbatim. Every QML Text sink
# showing them must be PlainText, never AutoText (which parses
# markup and fetches <img> URLs from the shell process).
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[2]
fails = []
def check(name, ok):
    print(("PASS " if ok else "FAIL ") + name)
    if not ok: fails.append(name)

# Simulate stripMarkup order (notificationserver.cpp) in Python.
def strip_markup(s):
    s = re.sub(r"<[^>]*>", "", s)
    for a, b in [("&lt;", "<"), ("&gt;", ">"),
                 ("&quot;", '"'), ("&amp;", "&")]:
        s = s.replace(a, b)
    return s.strip()
payload = '&lt;img src="http://127.0.0.1:18080/x.png"&gt;'
check("stripMarkup un-escapes payload into a literal img tag",
      strip_markup(payload) == '<img src="http://127.0.0.1:18080/x.png">')

def sink_plain(path, needle):
    s = (root / path).read_text()
    i = s.find(needle)
    if i < 0: return False
    blk = s[max(0, i - 400):i + 400]
    return "Text.PlainText" in blk

check("NotificationCard summary PlainText",
      sink_plain("shell/qml/NotificationCard.qml",
                 "text: root.item.summary"))
check("NotificationCard body PlainText",
      sink_plain("shell/qml/NotificationCard.qml",
                 "text: root.item.body"))
check("NotificationCentre group appName PlainText",
      sink_plain("shell/qml/NotificationCentre.qml",
                 "text: group.appName"))
check("PillButton label PlainText (action labels)",
      sink_plain("shell/qml/PillButton.qml", "text: root.label"))
for p in ["shell/qml/NotificationCard.qml",
          "shell/qml/NotificationCentre.qml",
          "shell/qml/PillButton.qml"]:
    s = (root / p).read_text()
    check(f"{p}: no RichText/AutoText",
          "RichText" not in s and "AutoText" not in s)
be = (root / "shell/src/notificationserver.cpp").read_text()
check("backend consumer contract (batch771 PlainText)",
      "batch771" in be and "PlainText" in be)
print(f"\n{len(fails)} FAIL" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
