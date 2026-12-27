#!/usr/bin/env python3
# batch1127: GlassDialog whole surface (Testing batch1124 F1-F10).
import pathlib, re, sys
R = pathlib.Path(__file__).resolve().parents[3]
def read(p): return (R/p).read_text()
dlg = read("apps/glass-ui/qml/GlassDialog.qml")
theme = read("apps/glass-ui/qml/Theme.qml")
checks = []
def ck(name, ok): checks.append((name, bool(ok)))
# F1 exit-fade ghost inert + single-fire
ck("F1 activate gated on shown+unfired",
   "if (!root._shown || root._fired) return" in dlg)
ck("F1 fired set before close", "root._fired = true" in dlg
   and dlg.index("root._fired = true") < dlg.index("root.close()", dlg.index("root._fired = true")))
btn = read("apps/glass-ui/qml/GlassButton.qml")
ck("F1 pills inert unless shown+top, colour holds",
   "inert: !root._shown || !root._isTop" in dlg
   and "property bool inert" in btn and "root.inert" in btn)
ck("F1 backdrop swallows through fade", "enabled: root._alive" in dlg)
# F2 modal leak: wheel/right/middle/hover/drag
ck("F2 backdrop all buttons+hover+steal",
   dlg.count("acceptedButtons: Qt.AllButtons") >= 2
   and dlg.count("hoverEnabled: true") >= 2
   and dlg.count("preventStealing: true") >= 2)
ck("F2 wheel swallowed both layers", dlg.count("onWheel:") >= 2
   and "wheel.accepted = true" in dlg)
ck("F2 panel has swallow MouseArea", "id: panelSwallow" in dlg)
# F3 modal stack, only top owns keys
ck("F3 Theme modal stack", "modalStack" in theme
   and "function modalPush" in theme and "function modalPop" in theme)
ck("F3 push on open pop on close", "Theme.modalPush(root" in dlg
   and "Theme.modalPop(root)" in dlg)
ck("F3 shortcuts top-only",
   dlg.count("enabled: root._shown && root._isTop") >= 3)
ck("F3 z from stack index", "z: 20000 + root._stackIndex" in dlg)
ck("F3 close refocuses buried dialog",
   "_topDialog" in dlg and "focusDefault()" in dlg)
# F4 role-scan semantics
ck("F4 cancel by id/role, never destructive",
   'e.id === "cancel"' in dlg and 'e.role === "cancel"' in dlg
   and 'e.role === "secondary"' in dlg)
ck("F4 cancel pill never confirmed",
   'entry.role === "primary" && id !== "cancel"' in dlg)
ck("F4 malformed entries refused",
   "_sanitize" in dlg and "label.length === 0" in dlg)
ck("F4 duplicate primaries demoted", "seenPrimary" in dlg)
ck("F4 no undefined pill", "String(btn.modelData.label)" not in dlg)
ck("F4 Return focused pill wins", "b.activeFocus" in dlg)
# F5 AT name+description, icon hidden, texts exposed
ck("F5 Accessible description is message",
   "Accessible.description:" in dlg and "root.message" in dlg)
ck("F5 empty title named from message/pill",
   "_accessibleName" in dlg)
ck("F5 icon ignored by AT", "Accessible.ignored: true" in dlg)
ck("F5 title/message StaticText",
   dlg.count("Accessible.role: Accessible.StaticText") >= 2)
# F6 focus containment
ck("F6 cycle from no-focus hits ends",
   "cur < 0 ? (dir > 0 ? 0 : n - 1)" in dlg)
ck("F6 Tab trapped on pills+panel",
   dlg.count("Keys.onTabPressed") >= 2
   and dlg.count("Keys.onBacktabPressed") >= 2)
ck("F6 focus-loss pulled back",
   "onActiveFocusItemChanged" in dlg and "_focusInside" in dlg)
ck("F6 model change refocuses", "on_ModelChanged" in dlg)
# F7 narrow/short/many geometry
ck("F7 panel clamped to window",
   "root.width - 8" in dlg and "root.height - 8" in dlg)
ck("F7 sideBySide falls back stacked", "_effSide" in dlg
   and "root._model.length <= 3" in dlg)
ck("F7 long tokens break", dlg.count("Text.WrapAnywhere") >= 2)
ck("F7 panel clips", "clip: true" in dlg)
ck("F7 message elides when short", "maximumLineCount" in dlg
   and "Text.ElideRight" in dlg)
# F8 RT/IC + material cross-fade, no fake rim (Dec 26 law)
ck("F8 panelColor solid under solidGlass",
   re.search(r"panelColor: solidGlass \? _solidPanel", theme))
ck("F8 backdrop solid/flat under solidGlass",
   re.search(r"backdrop: solidGlass", theme))
ck("F8 backdrop stronger neutral wash",
   "0.68" in theme.split("readonly property color backdrop")[1][:500])
ck("F8 panel+backdrop colour cross-fade",
   dlg.count("Behavior on color") >= 2)
ck("F8 hairline width token", "border.width: Theme.hairlineWidth" in dlg)
ck("F8 no painted rim returns", "Theme.specular" not in dlg
   and "rimTop" not in dlg)
# F9 RTL mirror
ck("F9 rtl from layoutDirection",
   "Qt.application.layoutDirection === Qt.RightToLeft" in dlg)
ck("F9 title/message leading aligned",
   "Text.AlignRight" in dlg)
ck("F9 side pair mirrors", "_effSide" in dlg
   and "root._rtl ? Qt.LeftToRight" in dlg)
ck("F9 Tab follows visual order", "_visualOrder" in dlg)
# F10 arrows + type-ahead + Cmd-.
ck("F10 arrow movement",
   "Keys.onLeftPressed" in dlg and "Keys.onRightPressed" in dlg
   and "Keys.onUpPressed" in dlg and "Keys.onDownPressed" in dlg)
ck("F10 type-ahead", "_typeAhead" in dlg)
ck("F10 Cmd-. cancels", '"Ctrl+."' in dlg and '"Meta+."' in dlg)
fails = [n for n, ok in checks if not ok]
for n, ok in checks: print(("PASS " if ok else "FAIL ") + n)
print(f"{len(checks)-len(fails)}/{len(checks)}")
sys.exit(1 if fails else 0)
