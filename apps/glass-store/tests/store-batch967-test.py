#!/usr/bin/env python3
"""Store whole-surface regression (frontend batch967, Testing 963 F1-F10)."""
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
qml = (root / "apps/glass-store/qml/Main.qml").read_text()
checks = []
def has(name, needle): checks.append((name, needle in qml))
def hasnt(name, needle): checks.append((name, needle not in qml))

# F1 reachable Compatibility + Permissions
has("F1 compat sidebar entry", '{ id: "compat", label: qsTr("Compatibility")')
has("F1 detail permissions", "win.showPermissionsFor(\n                                win.detailApp,")
has("F1 installed permissions", "win.showPermissionsFor(instRow.modelData, true)")
has("F1 install show-all", 'qsTr("Show All Permissions (%1)")')
# F2 confirm before destructive verbs; only the alert calls them
for verb in ("Store.removeApp(", "Store.removeRemote(", "Store.reinstallApp("):
    checks.append((f"F2 {verb} only in confirm", qml.count(verb) == 1))
has("F2 pendingUninstall used", "win.pendingUninstall = app.appId")
has("F2 cancel default primary",
    '{ label: qsTr("Cancel"), role: "primary", id: "cancel" }')
has("F2 destructive secondary", 'role: "destructive", id: "destructive"')
has("F2 data deletion named", "also deletes its app data")
# F3 install gated on permissions; honest close
has("F3 permissions gate", "&& !Store.permissionsBusy\n                        && Store.permissions.ok === true")
has("F3 close continues", 'qsTr("Close — install continues")')
has("F3 busy never hidden", "visible: Store.busy // batch967 F3")
# F4 every Text is PlainText
texts = len(re.findall(r"(?<![A-Za-z])Text \{", qml))
plain = len(re.findall(r"(?<![A-Za-z])Text \{\s*(?:objectName: \"[^\"]+\"\s+)?textFormat:\s*Text\.PlainText\b", qml))
checks.append((f"F4 PlainText {plain}/{texts}", texts == plain and texts > 0))
# F5 search grammar
has("F5 trim+empty+busy gate", "const term = query.text.trim()")
has("F5 busy gate", "if (term.length === 0 || Store.busy) return")
has("F5 esc restores", "win.clearSearch(true)")
has("F5 nav sync", "function syncNav(pageId)")
has("F5 max length", "maximumLength: 128")
hasnt("F5 no raw search", "Store.search(query.text)")
# F6 keyboard
for k in ("Keys.onRightPressed", "Keys.onDownPressed", "Qt.Key_Home) { win.focusResult(0)",
          "Qt.Key_End) { win.focusResult( win.displayResults.length - 1)", "Qt.Key_PageDown) { win.focusResult(row.index + 10)", "Keys.onMenuPressed",
          "function typeAhead(text)", "scroller.contentY = 0"):
    has(f"F6 {k}", k)
checks.append(("F6 focusable rows", qml.count("activeFocusOnTab: true") >= 10))
# F7 menus/tooltip/homepage
has("F7 context menu", "GlassContextMenu { id: appMenu")
has("F7 right+middle", "Qt.RightButton\n                                            | Qt.MiddleButton")
has("F7 tooltip", "GlassTooltip {")
has("F7 homepage link", "Qt.openUrlExternally(")
has("F7 copy name", "win.copyText(app.name")
# F8 AT
has("F8 pill app name", 'label + " " + appName')
has("F8 ring value", 'qsTr("%1 percent complete").arg(shownValue)')
has("F8 row source", '", " + win.sourceLabel(row.modelData)')
has("F8 level text", "function levelLabel(level)")
has("F8 lane available text", 'qsTr("not available")')
# F9 cap+page, scrollable install sheet pinned actions
has("F9 result cap", "win.displayResults.slice(")
has("F9 show more", 'qsTr("Show More (%1 of %2)")')
has("F9 install flickable", "Flickable { id: installFlick")
has("F9 pinned actions", "Flow { id: installActions")
# F10 RTL + tokens
has("F10 mirroring", "LayoutMirroring.enabled:")
has("F10 children inherit", "LayoutMirroring.childrenInherit: true")
has("F10 capsule token", "color: Theme.capsule")
hasnt("F10 no raw capsule rgba", "Qt.rgba(0, 0, 0, 0.055)")
hasnt("F10 no hardcoded level colours", '"#e8a13a"')
hasnt("F10 no hardcoded lane green", '"#2f9e6e"')
checks.append(("braces balanced", qml.count("{") == qml.count("}")))
failed = [n for n, ok in checks if not ok]
for n, ok in checks:
    print(("PASS " if ok else "FAIL ") + n)
print(f"{len(checks)-len(failed)}/{len(checks)} PASS")
sys.exit(1 if failed else 0)
