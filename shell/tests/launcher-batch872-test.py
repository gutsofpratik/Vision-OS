#!/usr/bin/env python3
"""Launcher whole-surface fixes (frontend batch872).

Testing batch869 F1-F10 on shell/qml/Launcher.qml. F3 AutoText
is Security batch871 READY (9/9 sinks PlainText) -- this patch
must stay stack-compatible with it: no new Text element and the
status/name sink strings batch871 checks stay byte-identical.
"""
import pathlib, re, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parents[2]
fails, n = [], 0
def check(name, cond):
    global n; n += 1
    if not cond:
        fails.append(name); print("FAIL", name)
    else:
        print("ok", name)
def read(p): return (ROOT / p).read_text()

L = read("shell/qml/Launcher.qml")
W = " ".join(L.split())  # whitespace-normalised
T = read("shell/qml/TextFieldLike.qml")

# F3 compatibility with batch871 (do not duplicate/conflict).
check("F3 stack: still 9 Text sinks", L.count("Text {") == 9)
check("F3 stack: name sink verbatim",
      "text: cell.modelData.name" in L)
check("F3 stack: status sink verbatim",
      'win.status = "Couldn\'t open " + a.name' in L)

# F1 keyboard reachability.
check("F1 field Tab leaves to controls",
      "tabToControls: true" in L and "tabToControls" in T
      and "onTabNavigate" not in L)
check("F1 token tab stop + keys + ring",
      "id: categoryToken" in L
      and "activeFocusOnTab: win.category !== \"\"" in L
      and L.count("Keys.onSpacePressed") >= 4)
check("F1 chips/sort/rows tab stops not KN-gated",
      "activeFocusOnTab: Theme.keyboardNavigation" not in L)
check("F1 click focuses clicked control",
      L.count("forceActiveFocus()") >= 8)

# F2 sort-menu grammar.
check("F2 open focuses checked row",
      "function openSortMenu()" in L
      and "sortRepeater.itemAt" in L)
check("F2 Esc closes menu only",
      "function closeSortMenu(refocusSort)" in L
      and L.count("closeSortMenu(true)") >= 2)
check("F2 grid shortcuts inert menu/control focus",
      "!win.sortMenuOpen && !win.controlFocused" in L)
check("F2 row arrows move rows",
      "Keys.onUpPressed" in L and "Keys.onDownPressed" in L)

# F4 AT.
check("F4 focusable pressables",
      L.count("Accessible.focusable: true") >= 5)
check("F4 cell description disambiguates",
      "function cellDescription(a, selected)" in L
      and "bucketOf(a)" in L.split("cellDescription")[1][:400])
check("F4 empty/status live AlertMessage",
      L.count("Accessible.AlertMessage") == 2)
check("F4 sort rows checked radio state",
      "Accessible.RadioButton" in L
      and "Accessible.checked: win.sortMode" in L
      and "Accessible.checkable: true" in L)

# F5 hover steal / single-fire / buttons / empty click.
check("F5 hover select only on real motion",
      "win.pointerSeen" in L and "onPositionChanged" in L)
check("F5 single-fire launch guard",
      "property bool launchFired" in L
      and "win.launchFired) return" in W)
check("F5 right/middle consumed no menu",
      W.count("Qt.RightButton | Qt.MiddleButton") >= 5
      and "mouse.button !== Qt.LeftButton" in L)
check("F5 empty chrome click closes",
      "empty chrome" in L.lower()
      and "ShellState.closeOverlays()" in L)

# F6 clip + geometry + status elide.
check("F6 gridWrap clips plate",
      "id: gridWrap" in L
      and "clip: true" in L.split("id: gridWrap")[1][:200])
check("F6 window capped to screen",
      "Screen.width - 16" in L and "Screen.height - 16" in L)
check("F6 status elides in width",
      "elide: Text.ElideRight" in L.split("text: win.status")[1][:400])

# F7 cache hash + search + empty + 0-count chips.
check("F7 hash covers name/categories/index",
      "entries[h].name" in L and "entries[h].categories" in L
      and "entries[h].index" in L)
check("F7 token-AND diacritic search",
      "function foldText(s)" in L and "tokens" in L
      and "tokens.every" in W)
check("F7 honest empty/loading line",
      "Loading applications" in L
      and "No applications found" in L)
check("F7 zero-count chips inert",
      "categoryCount( catChip.modelData) > 0" in W)

# F8 icon URL / fallback / ghost / duplicate drag.
check("F8 encoded file URL both icons",
      L.count("win.fileUrl(") >= 2
      and '"file://" + cell.modelData.icon' not in L
      and '"file://" + win.dragIcon' not in L)
check("F8 grapheme fallback both letters",
      L.count("win.fallbackLetter(") >= 2
      and ".name.charAt(0)" not in W and "dragName.charAt(0)" not in W)
check("F8 ghost error plate",
      "ghostImg.status === Image.Error" in L)
check("F8 duplicate-exec drag by index",
      "win.dragIndex === cell.index" in L)

# F9 i18n / RTL (status string kept for batch871, see header).
check("F9 qsTr placeholder/token/chip/empty",
      'placeholder: qsTr("Applications")' in W
      and 'qsTr( "Category %1. Press to clear.")' in W
      and 'qsTr("Show %1, %2 apps")' in W
      and "function categoryLabel(label)" in L)
check("F9 RTL mirroring header/chips/grid",
      "LayoutMirroring.enabled: win.rtl" in L
      and L.count("Qt.RightToLeft") >= 2)

# F10 RM + dead shadow + plate radius.
check("F10 sort fade RM-gated",
      "Theme.reduceMotion ? 0" in L.split("id: sortMenu")[1][:700])
check("F10 press squash RM-gated",
      "cellMouse.pressed && !Theme.reduceMotion" in W)
check("F10 dead piece-shadow deleted",
      "pieceShadow" not in L)
check("F10 selPlate edge radius matches plate",
      "GlassEdge { anchors.fill: parent; radius: 16 }" in L)

# Pure-JS helpers actually behave (extract + node).
def extract(fn):
    m = re.search(r"function %s\(.*?^    \}" % fn, L, re.S | re.M)
    return m.group(0) if m else ""
js = "\n".join(extract(f) for f in
               ("foldText", "fallbackLetter", "fileUrl"))
probe = js + """
const t = (name, cond) => { if (!cond) { console.log("FAIL", name); process.exitCode = 1 } else console.log("ok", name) };
t("fold cafe", foldText("Café") === "cafe");
t("fold strasse", foldText("Straße") === "strasse");
t("fold monitor", foldText("Activity Monitor") === "activity monitor");
t("letter empty", fallbackLetter("") === "?");
t("letter emoji pair", fallbackLetter("\\u{1F600}App").length === 2);
t("letter plain", fallbackLetter("files") === "F");
t("url encodes", fileUrl("/a b/c#d?.png") === "file:///a%20b/c%23d%3F.png");
"""
if js.strip():
    r = subprocess.run(["node", "-e", probe],
                       capture_output=True, text=True)
    print(r.stdout, end="")
    check("helpers behave under node", r.returncode == 0)
else:
    check("helpers behave under node", False)

print(f"\n{n - len(fails)}/{n} checks pass" if not fails
      else f"\n{len(fails)} FAIL of {n}")
sys.exit(1 if fails else 0)
