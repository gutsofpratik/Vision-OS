#!/usr/bin/env python3
"""Launcher text markup (security batch871).

App name/category are the .desktop Name=/Categories= values
verbatim (appsmodel.cpp scan, no stripping); the grid label,
category chips/token, empty-state and status line ("Couldn't
open " + name) render them in QML Text sinks. With no
textFormat, AutoText parses a planted Name like
<img src="http://127.0.0.1/x"> as rich text and fetches the
loopback/LAN URL on merely opening the Launcher -- presence
beacon before any app is launched. Every sink PlainText.
"""
import pathlib, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
fails, n = [], 0
def check(name, cond):
    global n; n += 1
    if not cond:
        fails.append(name); print("FAIL", name)
    else:
        print("ok", name)
def read(p): return (ROOT / p).read_text()

launcher = read("shell/qml/Launcher.qml")
apps = read("shell/src/appsmodel.cpp")

# Source: .desktop Name verbatim into the model.
check("name verbatim from .desktop",
      'a.name=s.value(QStringLiteral("Name")).toString()' in apps)
# Sinks carrying external text exist.
check("grid label sink", "text: cell.modelData.name" in launcher)
check("chip sink", "text: catChip.modelData" in launcher)
check("token sink", "text: win.tokenLabel" in launcher)
check("status sink", "text: win.status" in launcher)
check("status embeds name",
      'win.status = "Couldn\'t open " + a.name' in launcher)
# Every Text sink in the file is PlainText (9 sinks).
check("all 9 sinks PlainText",
      launcher.count("textFormat: Text.PlainText") == 9
      and launcher.count("Text {") == 9)
check("batch871 comment", "batch871" in launcher)

print(f"\n{n - len(fails)}/{n} checks pass" if not fails
      else f"\n{len(fails)} FAIL of {n}")
sys.exit(1 if fails else 0)
