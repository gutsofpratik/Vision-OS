#!/usr/bin/env python3
# batch1197: GlassGroup whole surface (Testing batch1194 F1-F10).
import pathlib, re, sys
R = pathlib.Path(__file__).resolve().parents[3]
def read(p): return (R / p).read_text()
grp = read("apps/glass-ui/qml/GlassGroup.qml")
theme = read("apps/glass-ui/qml/Theme.qml")
checks = []
def ck(name, ok): checks.append((name, bool(ok)))

ck("batch1197 marker", "batch1197" in grp)
# F1 dead zones swallow all buttons + hover + drag, under the Row
ck("F1 all-buttons swallow area", "acceptedButtons: Qt.AllButtons" in grp)
ck("F1 hover enabled", "hoverEnabled: true" in grp)
ck("F1 preventStealing drag", "preventStealing: true" in grp)
ck("F1 double-click accepted", "onDoubleClicked" in grp)
ck("F1 no NoButton leak", grp.count("Qt.NoButton") <= 1)  # disabled-overlay hover area
ck("F1 arrow cursor", "cursorShape: Qt.ArrowCursor" in grp)
# F2 Theme.capsule both modes + GlassSlab, no white-on-white bypass
ck("F2 GlassSlab present", "GlassSlab" in grp)
ck("F2 fill Theme.capsule", "Theme.capsule" in grp)
ck("F2 no white-alpha light fill", "0.52 + Theme.glassAlpha" not in grp
   and "Qt.rgba(1, 1, 1, 1)" not in grp)
ck("F2 slab base dark/light", '"#3a3a3c"' in grp and '"#f2f2f5"' in grp)
ck("F2 capsule token grey-step light", "Qt.rgba(0,0,0, 0.055" in theme)
# F3 empty group collapses, no sliver, no wheel
ck("F3 hasContent gate", "_hasContent" in grp)
ck("F3 empty implicit 0", re.search(r"implicitWidth:\s*root\._hasContent", grp)
   and re.search(r"implicitHeight:\s*root\._hasContent", grp))
ck("F3 capsule gated", re.search(r"visible:\s*root\._hasContent", grp))
ck("F3 child visibility wired", "visibleChanged" in grp and "_rewire" in grp)
ck("F3 content width summed", "_contentW" in grp)
# F4 AT grouping + name + arrow/Home/End nav, RTL-aware, modifiers free
ck("F4 Accessible grouping", "Accessible.role: Accessible.Grouping" in grp)
ck("F4 accessibleName property", "property string accessibleName" in grp)
ck("F4 Left/Right/Home/End", all(k in grp for k in
   ("Qt.Key_Left", "Qt.Key_Right", "Qt.Key_Home", "Qt.Key_End")))
ck("F4 skip disabled clamp", "_candidates" in grp and "forceActiveFocus" in grp)
ck("F4 modifiers not hijacked", "ControlModifier" in grp)
ck("F4 defer text/segmented/slider/toggle arrows",
   "horizontalArrowToggle" in grp and "cursorPosition" in grp
   and "options" in grp)
# F5 wheel vertical-only, horizontal passes, disabled owns rect, opacity gate
ck("F5 horizontal wheel passes", "angleDelta.x" in grp
   and "wheel.accepted = false" in grp)
ck("F5 disabled overlay swallow", "property bool enabled: true" in grp
   and re.search(r"enabled:\s*!root\.enabled", grp))
ck("F5 opacity gate", "root.opacity > 0.01" in grp)
ck("F5 focus released on disable", "onEnabledChanged" in grp)
# F6 height from tallest child, pad clamped, clip spill not tooltips
ck("F6 tallest child height", "_tallest" in grp
   and "Math.max(Theme.groupH" in grp)
ck("F6 pad clamped", "Math.max(0, Math.min(root.pad" in grp)
ck("F6 capsule clip", "clip: true" in grp)
ck("F6 row spill clip conditional", re.search(r"clip:\s*root\.width <", grp))
ck("F6 root itself unclipped (tooltips)", not re.search(
   r"^    clip: true", grp, re.M))
# F7 hover/pressed wash + all-disabled dim
ck("F7 capsuleHover wash", "Theme.capsuleHover" in grp)
ck("F7 pressed wash", "Theme.hover" in grp and "containsMouse" in grp)
ck("F7 all-disabled dim", "_allDisabled" in grp
   and "Theme.disabledCapsule" in grp)
ck("F7 hover instant", "Theme.hoverMs" in grp)
# F8 RTL mirrors once (layoutDirection xor inherited mirroring)
ck("F8 Row layoutDirection RTL", "layoutDirection:" in grp
   and "Qt.RightToLeft" in grp)
ck("F8 no double mirror", "LayoutMirroring.enabled" in grp)
# F9 dead color/radius aliases dropped, no caller sets them
ck("F9 aliases dropped", "property alias color" not in grp
   and "property alias radius" not in grp)
bad = []
for p in R.glob("apps/**/*.qml"):
    t = p.read_text(errors="ignore")
    for m in re.finditer(r"GlassGroup\s*\{([^{}]*)\}", t):
        if re.search(r"\b(color|radius)\s*:", m.group(1)):
            bad.append(str(p.relative_to(R)))
ck("F9 no caller sets color/radius", not bad)
# F10 dead specular strip deleted
ck("F10 specular strip gone", "Theme.specular" not in grp
   and "specularInset" not in grp)
# Confirmations kept: no shadow, hairline, groupH floor
ck("keep hairline rim", "Theme.hairline" in grp)
ck("keep no shadow", "shadow" not in grp.lower().replace(
   "no capsule shadow", "").replace("shadowamt", ""))

fails = [n for n, ok in checks if not ok]
for n, ok in checks:
    print(("PASS " if ok else "FAIL ") + n)
print(f"{len(checks)-len(fails)}/{len(checks)} pass")
sys.exit(1 if fails else 0)
