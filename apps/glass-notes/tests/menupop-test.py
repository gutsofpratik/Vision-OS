#!/usr/bin/env python3
# MenuPop container grammar (frontend batch797, testing batch794
# F1-F8): static checks over apps/glass-notes/qml/Main.qml.
# Harness only -- NOT VM proof.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
q = (root / "apps/glass-notes/qml/Main.qml").read_text()
fails = []
def check(name, ok):
    print(("PASS " if ok else "FAIL ") + name)
    if not ok: fails.append(name)

# F1 user text is PlainText (MenuRow label, share + locked title)
check("F1 MenuRow label PlainText",
      re.search(r"Text\s*\{[^{}]*textFormat: Text\.PlainText[^{}]*text: mrow\.label\b", q) is not None)
check("F1 share title PlainText",
      q.count("textFormat: Text.PlainText") >= 3)
# F2 catcher: all buttons, press-dismiss, wheel dismiss+consume,
# toolbar strip exempt so anchors switch/toggle in one click
check("F2 catcher all buttons + press + wheel",
      "acceptedButtons: Qt.LeftButton | Qt.RightButton" in q
      and "onPressed: win.closeMenu()" in q
      and "onWheel: wheel => { win.closeMenu()" in q)
check("F2 toolbar exempt from catcher",
      "anchors.topMargin: Theme.toolbarHeight\n                acceptedButtons" in q)
# F3 AT/focus grammar
check("F3 pop role+name, focus first, restore anchor",
      "Accessible.role: Accessible.PopupMenu" in q
      and "Accessible.name: pop.menuName" in q
      and "_focusFirstRow" in q and "_restoreAnchorFocus" in q)
check("F3 ToolBtn expanded state in AT name",
      "property string menuId" in q and "expanded" in q)
# F4 shortcuts gated while menu open (Esc stays live)
for seq in ["Ctrl+N", "Ctrl+F", "Ctrl+Shift+P", "Ctrl+D",
            "Ctrl+Shift+F", "Ctrl+Shift+L"]:
    i = q.find('sequence: "%s"' % seq)
    check("F4 %s gated" % seq,
          i >= 0 and "menuOpen.length === 0" in q[i:i+220])
# F5 scroll affordance
check("F5 GlassScrollBar + edge fades",
      "GlassScrollBar { target: popFlick" in q
      and "popFlick.contentY > 1" in q)
# F6 clamp/recompute/RTL
check("F6 clamp + reposition + RTL mirror",
      "function repositionMenu()" in q
      and "LayoutMirroring.enabled: pop._rtl" in q
      and "Math.min(Math.max(12" in q)
# F7 exit motion + menuGlass + dead shadow gone
check("F7 shown/visible split, menuGlass, no shadow comp",
      "readonly property bool shown:" in q
      and "visible: pop.shown || pop.opacity > 0.01" in q
      and "color: Theme.menuGlass" in q
      and "menuShadowComp" not in q
      and "Theme.popoverOutMs" in q)
# F8 duplicate separator gone, menuId guard
check("F8 no double separator, menuId guard",
      q.count("Rectangle { width: parent.width; height: 1; color: Theme.separator }\n        Rectangle { width: parent.width; height: 1; color: Theme.separator }") == 0
      and "pop.menuId.length > 0" in q
      and "_menuIds" in q)
print(f"\n{len(fails)} failure(s)" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
