#!/usr/bin/env python3
"""SheetField batch742 (Testing batch739 F1-F10): static wiring
guard for the Files sheet text field in qml/Main.qml. Pins the
shortcut gate, disabled-primary Return guard, base-name
selection, AT labels, shared field paint, Open With focus/keys,
disabled/hover/context/wheel grammar, stale-text/invalid
feedback and RTL/motion seams. Harness only, not VM proof."""
import pathlib
import re
import sys

app = pathlib.Path(__file__).resolve().parent.parent
main = (app / "qml" / "Main.qml").read_text()
checks = 0
failures = []


def check(what, cond):
    global checks
    checks += 1
    if not cond:
        failures.append(what)


def section(start, end):
    i = main.index(start)
    return main[i:main.index(end, i)]


sf = section("component SheetField:", "component SheetButtons:")
sb = section("component SheetButtons:", "GlassSheet { id: newFolderSheet")
shortcuts = section("// ---- Shortcuts ----", "\n}\n")

# F1: every file/tab/view Ctrl shortcut gated on fileKeysLive
# (no sheet open + focus not EditableText).
check("F1 sheetOpen covers sheets+alerts",
      "readonly property bool sheetOpen:" in main
      and "savedSearchSheet.shown" in main
      and "emptyTrashAlert.shown" in main)
check("F1 editingText via EditableText role",
      "Accessible.EditableText" in main
      and "readonly property bool fileKeysLive:" in main)
for seq in ["Ctrl+Shift+N", "Ctrl+T", "Ctrl+W", "Ctrl+Tab",
            "Ctrl+1", "Ctrl+A", "Ctrl+C", "Ctrl+X", "Ctrl+V",
            "Ctrl+D", "Ctrl+I", "Ctrl+H", "Ctrl+F", "Ctrl+Z",
            "Ctrl+Shift+G", "Ctrl+Shift+C"]:
    m = re.search(r'Shortcut \{ sequence: "%s"[^}]*\}' % re.escape(seq),
                  shortcuts, re.S)
    check("F1 %s gated" % seq,
          bool(m) and "win.fileKeysLive" in m.group(0))

# F2: Return routes through confirm(), disabled is a no-op
# with invalid feedback; no caller emits confirmed() directly.
check("F2 confirm() guards primaryEnabled",
      "function confirm()" in sb and "if (primaryEnabled)" in sb
      and "invalidAttempt()" in sb)
check("F2 no direct confirmed() callers",
      ".confirmed()" not in main.replace("parent.confirmed()", ""))
check("F2 all 8 field callers use confirm()",
      main.count(".confirm()") >= 8)

# F3: dotted folder full-select, dotfile keeps leading dot.
check("F3 focusBaseName(isDir)",
      "function focusBaseName(isDir)" in sf
      and "renameField.focusBaseName(renameSheet.isDir)" in main)
check("F3 dotfile selects after leading dot",
      'charAt(0) === "."' in sf)

# F4: real AT label per caller, placeholder visual only.
check("F4 label property + Accessible.name label",
      "property string label:" in sf
      and "Accessible.name: sf.label" in sf)
check("F4 nine labelled callers",
      len(re.findall(r"SheetField \{[^}]*?label: qsTr", main, re.S)) >= 9)

# F5/F7/F8/F10: shared field grammar copied exactly.
for token in ["Theme.radiusField", "Theme.appAccent",
              "Theme.capsuleHover", "Theme.disabledCapsule",
              "Theme.disabledText", "Theme.space10",
              "border.width: sfInput.activeFocus && sf.enabled ? 2 : 1",
              "Qt.IBeamCursor", "LayoutMirroring.enabled",
              "Theme.hoverMs"]:
    check("F5/F7/F8/F10 %s" % token, token in sf)
check("F5 no capsule radius / dead border ternary",
      "radiusCapsule" not in sf and "? 1 : 1" not in sf)
check("F7 input enabled + AT focusable follow sf.enabled",
      "enabled: sf.enabled" in sf
      and "Accessible.focusable: sf.enabled" in sf
      and "activeFocusOnTab: sf.enabled" in sf)
check("F8 right-click Edit menu, middle swallowed, wheel fwd",
      "contextRequested" in sf and "Qt.MiddleButton" in sf
      and "wheelRequested" in sf and "sheetEditMenu" in main)
check("F8 edit menu rows removal-based",
      'id: "cut"' in main and 'id: "select-all"' in main)

# F6: Open With focuses filter, arrows forwarded to list.
check("F6 filter focused on open",
      "openWithFilter.focusField()" in main)
check("F6 resetChoice does not steal focus",
      "appList.forceActiveFocus()" not in
      section("function resetChoice()", "function confirmChoice()"))
check("F6 Up/Down/Page keys forwarded via keyTarget",
      "keyTarget: appList" in main and "Keys.onDownPressed" in sf
      and "Keys.onUpPressed" in sf
      and all("Qt.Key_Page" + key in sf for key in ("Up", "Down"))
      and all(f"sf.moveKeyTarget({step})" in sf for step in (-10, -1, 1, 10)))

# F9: stale text cleared / select-all, invalid reason, tooltip.
check("F9 focusField selects all",
      "sfInput.selectAll()" in sf)
check("F9 new-folder/go/batch clear on open",
      'folderName.text = ""' in main and 'goToField.text = ""' in main
      and 'batchField.text = ""' in main)
check("F9 invalidText danger + AT description + shake",
      "invalidText" in sf and "Theme.dangerText" in sf
      and "Accessible.description" in sf
      and "function shake()" in sf)
check("F9 tooltip when elided + maximumLength on name fields",
      "GlassTooltip" in sf and main.count("maximumLength: 255") >= 5)

# F10: CriteriaRow + compress suffix mirror; RM shake off.
check("F10 criteria/compress mirroring",
      main.count("LayoutMirroring.enabled") >= 3)
check("F10 shake respects reduceMotion",
      "Theme.reduceMotion" in sf)

print("%d checks, %d failure(s)" % (checks, len(failures)))
for f in failures:
    print("FAIL", f)
sys.exit(1 if failures else 0)
