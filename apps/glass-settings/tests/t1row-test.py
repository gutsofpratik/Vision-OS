#!/usr/bin/env python3
"""T1Row grouped-row engine (batch832, Testing batch829 F1-F10).

Static harness: the 4 Team1 pane copies must keep the same row
grammar -- AT-named controls, no catch-all real setters, no
auto-repeat/double activation, PlainText sinks, check/text states,
empty/unknown fallback, RTL mirroring, single hover, {app} split/join
+ non-ASCII slug hash. Harness is NOT VM proof.
"""
import pathlib, re, sys
ROOT = pathlib.Path(__file__).resolve().parents[3]
FILES = ["Team1ConnectPane.qml", "Team1InputPane.qml",
         "Team1PersonalPane.qml", "Team1SystemPane.qml"]
fails = []
def check(cond, msg):
    if not cond: fails.append(msg)

def segment(src, start, end):
    i = src.index(start); j = src.index(end, i)
    return src[i:j]

for name in FILES:
    src = (ROOT / "apps/glass-settings/qml" / name).read_text()
    picker = segment(src, "component Picker:", "component T1Row:")
    _i = src.index("component T1Row:")
    _j = src.index("\n    component ", _i + 10)
    row = src[_i:_j]
    _k = src.index("component T1Section:")
    sec = src[_k:_k + 1200]
    both = picker + row
    # F1 every toggle/slider in T1Row carries the row label; row AT
    # is not a dead duplicate for control kinds.
    for m in re.finditer(r"Glass(?:Toggle|Slider) \{", row):
        check("label: rw.label" in row[m.start():m.start()+300],
              f"{name} F1 unlabelled control @{m.start()}")
    check("Accessible.ignored: !rw.navRow" in row, f"{name} F1 row ignored")
    check("Accessible.description: rw.detail" in row, f"{name} F1 detail AT")
    # F2 no terminal catch-all real setter/value in T1Row.
    for bad in ["else Backend.setInputMuted", "else Backend.setInputVolume",
                "else Backend.setScrollDirection", "else Backend.setTimeZone",
                "else Backend.setRequirePasswordAfter",
                "else Backend.setHostName"]:
        check(bad not in row, f"{name} F2 catch-all {bad}")
    check("setBluetoothDiscoverableTimeout" not in row
          or 'rw.key === "btTimeout"' in row, f"{name} F2 btTimeout explicit")
    check('qsTr("Unknown")' in row, f"{name} F2 honest Unknown")
    # F3 activation grammar.
    check("isAutoRepeat" in row, f"{name} F3 autoRepeat guard")
    check("activateNav" in row and "_lastNav" in row, f"{name} F3 dedupe")
    check("rwArea.pressed && rwArea.containsMouse" in row,
          f"{name} F3 drag-off cancels")
    check("onClicked: rw.navClicked" not in row, f"{name} F3 click via activateNav")
    # F4 every Text sink in Picker+T1Row is PlainText.
    for m in re.finditer(r"(?<!\w)Text \{", both):
        check("textFormat: Text.PlainText" in both[m.start():m.start()+400],
              f"{name} F4 PlainText @{m.start()}")
    check("textFormat: Text.PlainText" in sec, f"{name} F4 section title")
    # F5 check hover/pressed/focus ring, hit inside row.
    if '"check"' in row or '"realCheck"' in row:
        check("anchors.margins: -6" not in row, f"{name} F5 hit margins")
        check("checkArea.containsMouse" in row or "realCheckArea.containsMouse" in row,
              f"{name} F5 check hover")
        check("border.width: activeFocus ? 1 : 1" not in row,
              f"{name} F5 dead border ternary")
    # F6 text kinds selectable, named, Esc reverts.
    for m in re.finditer(r"TextInput \{ id: (\w+)", row):
        seg = row[m.start():m.start()+1400]
        check("selectByMouse: true" in seg, f"{name} F6 selectByMouse {m.group(1)}")
        check("Accessible.name: rw.label" in seg, f"{name} F6 AT name {m.group(1)}")
        check("Keys.onEscapePressed" in seg, f"{name} F6 Esc {m.group(1)}")
    # F7 empty/unknown/long/narrow, unified 44.
    check("knownKind" in row and "emptyRow" in row, f"{name} F7 fallback")
    check("Math.max(44," in row and "Math.max(40," not in row,
          f"{name} F7 44px")
    check("Text.ElideMiddle" in row, f"{name} F7 info middle-elide")
    check("rw.width * 0.45" in row, f"{name} F7 narrow cap")
    # F8 RTL.
    check("LayoutMirroring.enabled: rw.rtl" in row, f"{name} F8 mirroring")
    check('"chevron-left"' in row, f"{name} F8 mirrored chevron")
    # F9 single hover rect, arrow cursor, focusRingWidth.
    check("id: rwHover" not in row, f"{name} F9 single hover")
    check("Qt.PointingHandCursor" not in row, f"{name} F9 arrow cursor")
    check("Theme.focusRingWidth" in row, f"{name} F9 focus token")
    # F10 {app} all occurrences + slug hash fallback.
    check('.replace("{app}"' not in both + sec, f"{name} F10 replace first-only")
    check('split("{app}").join' in row, f"{name} F10 split/join")
    check("ctxSlug" in row and "charCodeAt" in row, f"{name} F10 slug hash")

theme = (ROOT / "apps/glass-ui/qml/Theme.qml").read_text()
check("increaseContrast" in theme.split("readonly property color hover:")[1][:200],
      "Theme F9 hover IC")
check("increaseContrast" in theme.split("readonly property color selection:")[1][:200],
      "Theme F9 selection IC")

for f in fails: print("FAIL", f)
print(f"{len(fails)} failure(s)" if fails else "ALL PASS t1row")
sys.exit(1 if fails else 0)
