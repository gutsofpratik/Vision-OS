#!/usr/bin/env python3
"""Guards: adaptive share sheet wiring stays honest + complete."""
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
fail = 0
def check(ok, what):
    global fail
    if not ok:
        print("GUARD FAIL:", what); fail = 1
def read(p): return (root / p).read_text()

eng = read("apps/glass-ui/src/glassshare.cpp")
for token in ["x-scheme-handler/mailto", "x-scheme-handler/whatsapp",
              "wa.me", "tg://msg", "InstantMessaging", "WebBrowser",
              "FileManager", "flatpak/exports", "NoDisplay",
              "no longer installed", "scanApps()"]:
    check(token in eng, f"engine missing {token}")
check("WhatsApp\"" not in eng.split("messengerKey")[0],
      "engine seeds a WhatsApp row")

pop = read("apps/glass-ui/qml/GlassSharePopover.qml")
for token in ["iconUrl", "empty", "detail", "Theme.font"]:
    check(token in pop, f"popover missing {token}")

for app, src in [("Files", "apps/glass-files/qml/Main.qml"),
                 ("Photos", "apps/glass-photos/qml/Main.qml"),
                 ("Browser", "apps/glass-browser/qml/Main.qml")]:
    qml = read(src)
    check("ShareTargets.targetsFor" in qml, f"{app} does not scan targets")
    check("ShareTargets.shareTo" in qml, f"{app} does not launch targets")
    check("No apps can receive this yet" in qml, f"{app} empty state")
    check("GlassSharePopover" in qml, f"{app} share popover")

for desk, mime in [
        ("apps/glass-mail/data/org.glassos.Mail.desktop",
         "x-scheme-handler/mailto"),
        ("apps/glass-browser/data/org.glassos.Browser.desktop",
         "x-scheme-handler/https"),
        ("apps/glass-messages/data/org.glassos.Messages.desktop",
         "InstantMessaging")]:
    check(mime in read(desk), f"{desk} missing {mime}")

check("mailto:" in read("apps/glass-mail/src/backend.cpp"),
      "Mail mailto intake")
check("initialUrl" in read("apps/glass-browser/src/backend.cpp"),
      "Browser url intake")
check("Shared" in read("apps/glass-messages/src/backend.cpp"),
      "Messages share intake")
check("glassshare.cpp" in read("apps/glass-ui/CMakeLists.txt"),
      "glass-ui builds share engine")
print("share guards:", "FAIL" if fail else "ok")
sys.exit(fail)
