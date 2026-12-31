#!/usr/bin/env python3
# AclRow (Get Info Sharing & Permissions) grammar guards,
# Testing batch769 F1-F10 -> Frontend batch772. Static harness:
# the row is QML over the real setxattr backend (acl-model-test
# covers that); this pins the interaction/AT/appearance contract
# so a delegate-recreate or token change cannot silently regress
# focus survival, named destructive actions, or effective access.
import pathlib, sys
root = pathlib.Path(__file__).resolve().parents[3]
def read(p): return (root / p).read_text()
gi = read("apps/glass-files/qml/GetInfo.qml")
theme = read("apps/glass-ui/qml/Theme.qml")
button = read("apps/glass-ui/qml/GlassButton.qml")
model = read("apps/glass-files/src/filesmodel.cpp")
perm = read("apps/glass-files/src/permissions.cpp")
# AclRow slice only: PermRow above shares chip shapes by design.
acl = gi[gi.index("component AclRow"):gi.index("Text { visible: root.row < 0")]
checks = []
def check(name, ok): checks.append((name, bool(ok)))
# F1 focus survival across delegate recreation
check("F1 focus key registry", "_aclFocusKey" in gi and "_registerAclFocus" in gi)
check("F1 restore after refresh", "_restoreAclFocus" in gi and "Qt.callLater" in gi)
check("F1 restore only when focus lost", "activeFocusItem" in gi)
check("F1 nearest surviving fallback", "_aclFocusFallback" in gi)
check("F1 toggle records key first", acl.count("root._aclFocusKey = aclChip.focusKey") >= 1)
# F2 named, confirmable Remove out of chip flow
check("F2 remove accessible name", "accessibleName" in acl and "Remove %1" in acl)
check("F2 remove scope in name", "default access control list" in acl)
check("F2 remove confirms", "removeAlert.open()" in acl and "destructive: true" in acl)
check("F2 remove own line", "id: aclRemove" in acl and acl.index("id: aclRemove") > acl.index("GlassContextMenu"))
check("F2 GlassButton accessibleName", "property string accessibleName" in button
      and "Accessible.name: root.accessibleName" in button)
# F3 AT identity scope/effective/reason, read-only non-actionable
check("F3 chip name scope+label+perm", "scopeLabel" in acl and "Accessible.name" in acl)
check("F3 chip description effective+why", "Accessible.description" in acl
      and "permEditWhy" in acl and "effective" in acl)
check("F3 empty label fallback", "principalLabel" in acl and "Unknown principal" in acl)
check("F3 AT toggle gated", "Accessible.onToggleAction: if (root.info.canEditPermissions" in acl)
check("F3 label/effective AT text", acl.count("Accessible.role: Accessible.StaticText") >= 2)
# F4 granted vs effective
check("F4 backend effectivePerms+capped", '"effectivePerms"' in model and '"capped"' in model)
check("F4 capped chip struck", "font.strikeout: aclChip.capped" in acl)
check("F4 capped tooltip", "GlassTooltip" in acl and "capped by the mask" in acl)
# F5 keyboard grammar
check("F5 space press/release+esc", "_spaceHeld" in acl and "Keys.onReleased" in acl
      and "Qt.Key_Escape" in acl)
check("F5 return does not toggle", "Keys.onReturnPressed: aclChip.toggle" not in acl
      and "Keys.onEnterPressed: aclChip.toggle" not in acl)
check("F5 arrows/home/end roving", "moveAclFocus" in gi and "Qt.Key_Home" in acl
      and "Qt.Key_End" in acl and "Qt.Key_Up" in acl)
check("F5 2px keyboard ring", "Theme.keyboardNavigation ? 2 : 1" in acl)
check("F5 click focuses", "noteMouseFocus" in acl and "forceActiveFocus" in acl)
# F6 pointer grammar
check("F6 context menu applicable only", "GlassContextMenu" in acl
      and "removable === true" in acl and "Copy principal" in acl)
check("F6 arrow cursor", "Qt.ArrowCursor" in acl and "PointingHandCursor" not in acl)
check("F6 distinct pressed shade", "Theme.selectionPressed" in acl
      and "selectionPressed" in theme)
check("F6 double-click guard", "_lastMouseToggle" in acl)
check("F6 copy principal backend", "copyText" in model)
# F7 read-only read
check("F7 read-only on fill distinct", "Theme.disabledSelection" in acl
      and "disabledSelection" in theme)
check("F7 remove hidden read-only", "visible: aclRow.entry.removable === true\n" in acl
      or "canEditPermissions === true" in acl.split("id: aclRemove")[1][:400])
# F8 mask/group/execute semantics
check("F8 mask labelled cap", "Mask (cap)" in model and "Caps named" in acl)
check("F8 execute wording by kind", "Search (traverse)" in acl and "Run this file" in acl)
check("F8 group one name", 'return QStringLiteral("Owning group")' in perm)
check("F8 default cross-reference", "mode rows above" in acl)
# F9 geometry/RTL
check("F9 label elide+tooltip", "maximumLineCount: 2" in acl and "elide: Text.ElideRight" in acl)
check("F9 chip width capped+elide", "Math.min(aclText.implicitWidth + 18" in acl)
check("F9 RTL mirroring", "LayoutMirroring.enabled" in gi)
# F10 appearance
check("F10 IC selection", "increaseContrast ?" in theme.split("property color selection:", 1)[1].split("property color", 1)[0])
check("F10 IC disabledCapsule", "disabledCapsule: increaseContrast" in theme)
check("F10 effective ink up", "color: Theme.text" in acl.split("effectiveText")[1][:300]
      if "effectiveText" in acl else False)
check("F10 plain text labels", acl.count("textFormat: Text.PlainText") >= 3)
fails = [n for n, ok in checks if not ok]
for n, ok in checks: print(("PASS " if ok else "FAIL ") + n)
print(f"\n{len(checks)-len(fails)}/{len(checks)} PASS")
sys.exit(1 if fails else 0)
