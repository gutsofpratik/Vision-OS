#!/usr/bin/env python3
"""Frontend batch1097: GlassButton Testing1094 F1-F10 structural guard."""
import pathlib, sys
ROOT = pathlib.Path(__file__).resolve().parents[3]
btn = (ROOT / "apps/glass-ui/qml/GlassButton.qml").read_text()
theme = (ROOT / "apps/glass-ui/qml/Theme.qml").read_text()
tip = (ROOT / "apps/glass-ui/qml/GlassTooltip.qml").read_text()
fails = []
def check(name, ok):
    print(("PASS " if ok else "FAIL ") + name)
    if not ok: fails.append(name)

# F1 click-through: shadowed enabled keeps MouseArea swallowing,
# right/middle accepted, wheel swallowed, click gated on _live.
check("F1 shadow enabled", "property bool enabled: true" in btn)
check("F1 acceptedButtons all", "Qt.LeftButton | Qt.RightButton" in btn and "Qt.MiddleButton" in btn)
check("F1 wheel swallowed", "onWheel: wheel => wheel.accepted = true" in btn)
check("F1 click gated live+left", "mouse.button !== Qt.LeftButton" in btn and "root._activate()" in btn)
# F2 double activation latch + debounce in one _activate.
check("F2 activate latch", "function _activate()" in btn and "_lastActivateMs" in btn)
check("F2 return cancels space", "_spaceHeld = false" in btn and "root._activate()" in btn)
check("F2 space vs mouse", "area.pressed" in btn.split("Keys.onPressed")[1].split("Keys.onReleased")[0])
# F3 focused-then-disabled/hidden: ancestor liveness, focus handling, AT gate.
check("F3 ancestor live walk", "_refreshLive" in btn and "_rewireLive" in btn)
check("F3 hidden drops focus", "root.focus = false" in btn)
check("F3 keys swallow when inert", "if (!root._live)" in btn and "event.accepted = true" in btn)
check("F3 AT press gated live", "Accessible.onPressAction: root._activate()" in btn)
check("F3 tab gated live+label", "activeFocusOnTab: (root._live && root.label.length > 0)" in btn)
# F4 markup literal.
check("F4 PlainText button", "textFormat: Text.PlainText" in btn)
check("F4 PlainText tooltip", "textFormat: Text.PlainText" in tip)
# F5 colour precedence: disabled > labelColor, danger ink > primary ink.
check("F5 disabled before labelColor",
      "!root._enabledEff ? Theme.disabledText" in btn and btn.index("!root._enabledEff ? Theme.disabledText") < btn.index("root.labelColor.a > 0"))
check("F5 danger ink before primary",
      'root.danger ? "white"' in btn and btn.index('root.danger ? "white"') < btn.index("root.primary ? Theme.appAccentInk"))
# F6 empty/long/multiline/duplicate.
check("F6 width capped", "Math.min(labelText.implicitWidth, 320)" in btn)
check("F6 one line", "maximumLineCount: 1" in btn and "wrapMode: Text.NoWrap" in btn)
check("F6 newline flattened", 'replace(/\\s*\\n\\s*/g, " ")' in btn)
check("F6 truncated tooltip", "GlassTooltip" in btn and "labelText.truncated" in btn)
check("F6 empty AT fallback", 'qsTr("Button")' in btn)
# F7 AT complete.
check("F7 focusable", "Accessible.focusable:" in btn)
check("F7 description state", "Accessible.description:" in btn and 'qsTr("Default button")' in btn
      and 'qsTr("Destructive")' in btn and 'qsTr("Disabled")' in btn)
# F8 drag/scroll/hover/inactive.
check("F8 no preventStealing", "preventStealing: true" not in btn)
check("F8 hover always tracked", "hoverEnabled: true" in btn)
check("F8 window active gate", "Window.window" in btn and "_windowActive" in btn)
check("F8 inverse press scale hit area", "scale: 1 / root.scale" in btn)
# F9 RTL/narrow geometry.
check("F9 rim width clamped", "Math.max(0, root.width" in btn)
check("F9 radius clamped", "Math.min(Theme.radiusButton, root.height / 2)" in btn)
check("F9 RTL elide", "LayoutMirroring.enabled ? Text.ElideLeft" in btn and "Text.ElideRight" in btn)
# F10 Clear/Tinted: disabled rims, firmer button fill token, ring tokens.
check("F10 rims not gated on enabled", "readonly property bool _rims: Theme.edgesOn" in btn)
check("F10 button fill token", "buttonCapsule" in theme and "Theme.buttonCapsule" in btn)
check("F10 disabled capsule firmer", "disabledCapsule: dark ? Qt.rgba(1,1,1,0.10)" in theme)
check("F10 focus ring alpha lifted", "Qt.rgba(1, 1, 1, 0.62)" in theme and "Qt.rgba(0, 0, 0, 0.55)" in theme)
check("F10 ring uses width+offset tokens",
      "Theme.focusRingWidth" in btn and "Theme.focusRingOffset" in btn)
print(f"\n{len(fails)} failure(s)" if fails else "\nall button1097 guards pass")
sys.exit(1 if fails else 0)
