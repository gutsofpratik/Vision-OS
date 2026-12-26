#!/usr/bin/env python3
# batch866: menu-bar text is app-controlled verbatim -- menu
# titles / dropdown+submenu labels / shortcut+detail come from
# the focused app's com.canonical.dbusmenu GetLayout (or a
# published compat menu), cleanLabel() in focusedapp.cpp only
# strips the "_" mnemonic, and the tray tooltip carries the
# tray item's self-claimed Title. Rendered by AutoText Text
# sinks, a label like <img src="http://127.0.0.1/x"> is parsed
# as rich text and fetched when the bar/menu/tooltip shows,
# with no click on the item. Every Text sink in MenuBar.qml
# plus the shared GlassTooltip label must be PlainText.
import pathlib
import re
import sys

root = pathlib.Path(__file__).resolve().parents[2]
fails = []


def check(name, ok):
    print(("PASS " if ok else "FAIL ") + name)
    if not ok:
        fails.append(name)


menubar = (root / "shell/qml/MenuBar.qml").read_text()
tooltip = (root / "apps/glass-ui/qml/GlassTooltip.qml").read_text()

mb_sinks = len(re.findall(r"(?<![A-Za-z])Text\s*\{", menubar))
mb_plain = menubar.count("textFormat: Text.PlainText")
check(f"MenuBar all {mb_sinks} Text sinks PlainText "
      f"({mb_plain} plain)", mb_sinks == 15 and mb_plain == 15)
check("MenuBar menu title sink present",
      "text: title.modelData.label" in menubar)
check("MenuBar dropdown label sink present",
      "text: menuItem.modelData.label" in menubar)
check("MenuBar submenu label sink present",
      "text: subItem.modelData.label" in menubar)
check("batch866 marker in MenuBar.qml", "batch866" in menubar)

tt_sinks = len(re.findall(r"(?<![A-Za-z])Text\s*\{", tooltip))
tt_plain = tooltip.count("textFormat: Text.PlainText")
check(f"GlassTooltip all {tt_sinks} Text sinks PlainText "
      f"({tt_plain} plain)", tt_sinks == 1 and tt_plain == 1)
check("batch866 marker in GlassTooltip.qml",
      "batch866" in tooltip)

print(f"{len(fails)} FAIL" if fails else "ALL PASS")
sys.exit(1 if fails else 0)
