#!/usr/bin/env python3
"""SDDM greeter batch827 (Testing batch824 F1-F8) static harness.

Pins macOS login grammar + shell LockScreen parity in the
standalone greeter: real secure field (no overlay MouseArea),
keyboard/AT user switching, busy lock + visible verifying,
exact session match (no picker), Caps Lock + Reduce Motion,
empty/long/many layout, AT/RTL/locale, URL-encoded mirror.
Harness only -- not VM proof.
"""
import pathlib, re, sys
ROOT = pathlib.Path(__file__).resolve().parents[2]
fails, n = [], 0
def check(name, cond):
    global n; n += 1
    if not cond:
        fails.append(name); print("FAIL", name)
q = (ROOT / "shell/data/sddm/themes/vision/Main.qml").read_text()
code = re.sub(r"//.*", "", q)

# F1 real field, no overlay swallowing mouse
check("F1 no pill overlay MouseArea", "onClicked: password.forceActiveFocus()" not in code)
check("F1 selectByMouse", "selectByMouse: true" in q)
check("F1 clip", "clip: true" in q)
check("F1 HoverHandler I-beam", "HoverHandler" in q and "Qt.IBeamCursor" in q)
# F2 keyboard/AT avatars
for t in ("activeFocusOnTab: true", "Keys.onLeftPressed", "Keys.onRightPressed",
          "Accessible.role: Accessible.Button", "Accessible.checkable: true",
          "Accessible.checked: userItem.selected", "Accessible.onPressAction",
          "focusUser", "hoverName"):
    check(f"F2 {t}", t in q)
# F3 busy lock/visible/esc/timeout/error
for t in ("if (root.busy) return", "Verifying", "busyDots", "Keys.onEscapePressed",
          "busyTimer", "loginError", "Incorrect password"):
    check(f"F3 {t}", t in q)
check("F3 avatar disabled busy", "enabled: !root.busy" in q)
# F4 exact session first, first match wins, no picker
for t in ("glass.desktop", "sessionExactFound", "sessionFallbackFound", 'name === "Vision"'):
    check(f"F4 {t}", t in q)
check("F4 no picker", "sessionPicker" not in q and "ComboBox" not in q)
# F5 caps + RM
for t in ("capsLockOn", "Caps Lock is on", "Qt.Key_CapsLock", "reduceMotion",
          "if (!root.reduceMotion) shake.restart()"):
    check(f"F5 {t}", t in q)
check("F5 entrance gated", q.count("root.reduceMotion ? 0") >= 2)
# F6 empty/long/many
for t in ("No user accounts available", "elide: Text.ElideRight", "avatarSize",
          "maximumLength: 256", "userCount"):
    check(f"F6 {t}", t in q)
# F7 AT/RTL/locale
for t in ("Accessible.role: Accessible.StaticText", "Accessible.role: Accessible.EditableText",
          "Accessible.ignored: true", "Qt.locale()", "LayoutMirroring.enabled",
          "Accessible.description"):
    check(f"F7 {t}", t in q)
check("F7 clock AT meridiem", '"PM"' in q and '"AM"' in q)
# F8 url encode, fallback, hover/pressed/cursor, placeholder contrast
for t in ("encodeURIComponent", "packagedFailed", "fallbackGradient",
          "Qt.PointingHandCursor", "hoverEnabled: true", "0.88"):
    check(f"F8 {t}", t in q)
check("F8 no raw mirror concat", '"file://" + userHome' not in code)
# invariants
check("no Confirm Update", "Confirm Update" not in q)
check("brace balance", q.count("{") == q.count("}"))
print(f"{n} checks, {len(fails)} failure(s)" if fails else f"ALL PASS {n} checks")
sys.exit(1 if fails else 0)
