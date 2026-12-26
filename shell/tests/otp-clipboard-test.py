#!/usr/bin/env python3
# Security batch801: NotificationServer::copyCode put the
# verification code on the clipboard as plain setText with no
# concealed marker, so clipboard managers (and, under the Keep
# policy, the shell's own persistent Search history) archived
# the code verbatim -- the 30s delete-after-use clear removes
# the clipboard copy, never the archived one. Batch616 taught
# the shell consumer to honour concealed markers and batch716
# fixed the Wi-Fi PSK producer; this first-party producer (the
# shell itself) never attached them. The copy must carry the
# concealed formats alongside the plain text a paste target
# needs, and the delete-after-use timer must stay.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[2]
src = (root / "shell/src/notificationserver.cpp").read_text()
m = re.search(r"void NotificationServer::copyCode\(.*?\n\}\n", src, re.S)
body = m.group(0) if m else ""
checks = [
    ("copyCode found", bool(body)),
    ("no plain setText(code)", "clip->setText(code)" not in body),
    ("QMimeData used", "QMimeData" in body and "setMimeData" in body),
    ("plain text kept for paste target", "mime->setText(code)" in body),
    ("kde passwordManagerHint marker",
     "application/x-kde-passwordManagerHint" in body),
    ("ConcealedType marker", "org.nspasteboard.ConcealedType" in body),
    ("vision-concealed marker", "application/x-vision-concealed" in body),
    ("batch801 noted", "batch801" in body),
    ("delete-after-use timer kept",
     "m_codeClearTimer.start()" in body and "m_copiedCode" in body),
    ("QMimeData included", "#include <QMimeData>" in src),
]
fails = [n for n, ok in checks if not ok]
for n, ok in checks:
    print(("PASS " if ok else "FAIL ") + n)
print(f"{len(checks)-len(fails)}/{len(checks)} " +
      ("ALL PASS" if not fails else f"{len(fails)} FAIL"))
sys.exit(1 if fails else 0)
