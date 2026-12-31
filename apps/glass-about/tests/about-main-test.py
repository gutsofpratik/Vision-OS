#!/usr/bin/env python3
# batch717: About/System Information F1-F10 structural regression.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
qml = (root/"apps/glass-about/qml/Main.qml").read_text()
cpp = (root/"apps/glass-about/src/backend.cpp").read_text()
hdr = (root/"apps/glass-about/src/backend.h").read_text()
fails=[]
def ck(name, cond):
    print(("PASS " if cond else "FAIL ")+name)
    if not cond: fails.append(name)
# F1 back + one zoom meaning
ck("F1 breadcrumb device back", "onClicked: win.setDetails(false)" in qml)
ck("F1 Esc back", 'sequence: "Escape"' in qml and "win.setDetails(false)" in qml)
ck("F1 card green zoom not details", qml.count("onZoomClicked: win.toggleMaximised()")==2 and "onZoomClicked: win.details = true" not in qml)
ck("F1 MoreInfo via setDetails", "onClicked: win.setDetails(true)" in qml)
# F2 edit menu
ck("F2 no Paste item", '"app:paste"' not in qml)
ck("F2 copy selected row", "copySelectedRow" in qml and "copyText" in cpp and "copyText" in hdr)
ck("F2 select all rows", "selectAllRows" in qml)
ck("F2 shortcuts copy-report/refresh", "Ctrl+Shift+C" in qml and "Ctrl+R" in qml)
# F3 AT/scroll
ck("F3 row AT listitem", "Accessible.role: Accessible.ListItem" in qml and '": " + kv.modelData.value' in qml)
ck("F3 progress value", "Accessible.role: Accessible.ProgressBar" in qml and "Accessible.description: usage.modelData.detail" in qml and "Math.min(1, usage.modelData.fraction)) * 100" in qml)
ck("F3 scrollbars both", qml.count("GlassScrollBar")==2)
ck("F3 keyboard scroll", qml.count("event.key === Qt.Key_PageDown") >= 2 and qml.count("event.key === Qt.Key_PageUp") >= 2)
ck("F3 status AT name", "Accessible.name: statusText.text" in qml or "Accessible.name: cardStatus.text" in qml)
# F4 dropped data
for s in ['"Kernel"', '"Qt version"', '"Base system"', '"Home folder"', '"Home volume"']:
    ck("F4 surfaces "+s, cpp.count(s)>=2)
ck("F4 displays from count", "displayLabels" in cpp)
ck("F4 network overview not duplicate", "netOverview" in cpp)
# F5 PlainText every Text
texts=len(re.findall(r"(?m)^\s*Text \{", qml)); plain=qml.count("textFormat: Text.PlainText")
ck(f"F5 PlainText all ({plain}/{texts})", plain>=texts and texts>0)
# F6 feedback both faces, failure, persistent
ck("F6 card status", "cardStatus" in qml)
ck("F6 copy failure surfaced", "Could not copy report" in qml)
ck("F6 no auto-vanish timers", "copiedTimer" not in qml and "saveTimer" not in qml)
# F7 refresh
ck("F7 busy before work callLater", "Qt.callLater" in qml and "refreshing = true" in qml)
ck("F7 revalidate selection", "revalidateSelection" in qml)
# F8 geometry
ck("F8 card fixed", "resizable: win.details" in qml and "maximumWidth" in qml)
ck("F8 clamp recentre", "availableGeometry" in qml)
ck("F8 hero elide", bool(re.search(r"About\.deviceName[^}]*elide: Text\.ElideRight", qml, re.S)))
# F9 unknown/bars/card rows
ck("F9 one unknown grammar", '"RAM unknown"' not in cpp and '"Storage unknown"' not in cpp and "(unknown)" in cpp)
ck("F9 bar hidden unknown + percent", "fraction >= 0" in qml and "% used" in qml)
ck("F9 no min 6px overstate", "Math.max(6," not in qml)
ck("F9 card Graphics row", "graphicsSummary" in qml and "graphicsSummary" in hdr)
# F10 RTL/i18n/tokens
ck("F10 mirroring", "LayoutMirroring.enabled" in qml)
ck("F10 backend tr + stable key", "translate(" in cpp and '"key"' in cpp and "modelData.key" in qml)
ck("F10 no hard-coded art hex", all(h not in qml for h in ["#3a3a42","#e8e8ee","#7db8e8","#3a6ea8","#232329","#cfcfda","#1c1c20","#d8d8de","#b9b9c2"]))
ck("F10 logo not always dark", "dark: true" not in qml)
print(f"{len(fails)} failure(s)" if fails else "all pass")
sys.exit(1 if fails else 0)
