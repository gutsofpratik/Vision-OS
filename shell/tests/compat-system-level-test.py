#!/usr/bin/env python3
"""System-level foreign-app compat invariants (Dec 26 2026).

Pratik: "make everything to the system level not to the app
level... I updated Firefox and all my buttons gone." The window
buttons must be drawn by KWin for every foreign window, with no
per-app app-id list and no app-drawn-button carve-out that an
app update can reset. Run from anywhere; paths are repo-relative.
"""
import json
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
fail = []


def check(cond, msg):
    if not cond:
        fail.append(msg)


rules = (ROOT / "profile/airootfs/etc/xdg/kwinrulesrc").read_text()
active = "\n".join(l for l in rules.splitlines()
                   if not l.startswith("#"))
check("decorationpolicy=client-preference" not in active,
      "client-preference (app-drawn buttons) rule is back")
check("vision-csd-browser-shadow" not in active,
      "retired CSD shadow rule still active in shipped kwinrulesrc")
check(active.count("decorationpolicy=server") == 1,
      "exactly one foreign server-decoration rule expected")
m = re.search(r"\[vision-foreign[^\]]*\][^[]*wmclass=(.+)", rules)
check(m is not None, "foreign rule wmclass missing")
if m:
    pat = m.group(1).replace("\\\\", "\\")
    for app_id in ("firefox", "org.mozilla.firefox", "google-chrome",
                   "chromium", "org.gnome.Nautilus",
                   "some-future-browser"):
        check(bool(re.match(pat, app_id)),
              f"foreign rule does not cover {app_id}")
    for app_id in ("org.glassos.files", "org.glassos.Terminal"):
        check(not re.match(pat, app_id),
              f"foreign rule wrongly covers first-party {app_id}")
    check(not re.search(r"firefox|chrom|brave|gnome", pat),
          "foreign rule keyed to a per-app id list again")

for v in ("gtk-3.0", "gtk-4.0"):
    ini = (ROOT / f"profile/airootfs/etc/xdg/{v}/settings.ini").read_text()
    check("\ngtk-decoration-layout=:\n" in "\n" + ini,
          f"{v}: GTK CSD buttons not emptied (double chrome)")

pol = json.loads((ROOT / "profile/airootfs/etc/firefox/policies/"
                  "policies.json").read_text())
prefs = pol["policies"]["Preferences"]
check(prefs["browser.tabs.inTitlebar"] == {"Value": 0,
                                           "Status": "default"},
      "Firefox must default to system title bar, unlocked "
      "(KWin forced-server is the authority)")
check(not any(re.search(r"toolbar|download|profile", k, re.I)
              for k in prefs),
      "Firefox policy hides toolbar/profile/downloads UI")

session = (ROOT / "profile/airootfs/usr/local/bin/"
           "glass-session").read_text()
check("glass_scrub_retired_kwin_rules" in session,
      "user kwinrulesrc retired-rule scrub missing from session")

term = (ROOT / "apps/glass-terminal/qml/Main.qml").read_text()
for label in ("New Tab", "Find in Terminal", "Save Transcript",
              "Profile", '"Shell"'):
    check(label in term, f"Terminal menu missing {label}")

# Shell-level profile must mirror Terminal's real menus and
# match its case-carrying appId (Dec 30: org.glassos.Terminal
# fell through to the generic profile; Save Transcript/Profile
# missing, dead New Window/Close Tab invented).
focused = (ROOT / "shell/src/focusedapp.cpp").read_text()
check("appId.toLower()" in focused,
      "shell menu profile lookup is case-sensitive again")
for label in ("Save Transcript", "Profile", "Find in Terminal",
              "Reopen Closed Tab", "Close Pane"):
    check(label in focused, f"shell Terminal profile missing {label}")
check("app:new-window" not in focused and "app:close-tab" not in focused,
      "shell Terminal profile invents verbs Terminal never handles")

settings = (ROOT / "apps/glass-settings/qml/Main.qml").read_text()
check(settings.count("active: wanted ||") == 4,
      "Settings wanted pane must incubate parallel to first paint")

if fail:
    print("FAIL compat-system-level:")
    for f in fail:
        print(" -", f)
    sys.exit(1)
print("PASS compat-system-level")
