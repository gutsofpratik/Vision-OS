#!/bin/sh
# batch937: Testing batch933 F1-F10 structural checks (harness, NOT VM proof)
set -u
cd "$(dirname "$0")/../../.." || exit 1
python3 - <<'PY'
import pathlib,sys
t=pathlib.Path("apps/glass-reminders/qml/Main.qml").read_text()
checks=[
 ("F1 smart header always shown", "visible: Reminders.smartLists.length > 0" not in t and 'label: qsTr("New smart list")' in t),
 ("F2 row keyboard delete/reorder/arrows/one-tab",
  "focusInSelectedRow" in t and "Keys.onUpPressed" in t and "Keys.onDownPressed" in t
  and "e.key === Qt.Key_Home) { win.focusRowAt(0)" in t and t.count("activeFocusOnTab: false")>=3),
 ("F3 due field stays + inline error",
  "win.editDateOn = text.length >= 10" not in t and "dueErrorText" in t
  and "Accessible.AlertMessage" in t),
 ("F4 dirty discard + gated Ctrl+N/F",
  "inspectorDirty" in t and "discardDialog" in t
  and 'Shortcut { sequence: "Ctrl+N"' in t and "anyDialogShown" in t),
 ("F5 destructive confirms",
  all(x in t for x in ["deleteListDialog","deleteSmartDialog","deleteSubDialog","clearSubDialog"])),
 ("F6 flagged card + sort control",
  'id: "flagged"' in t and "sortSegmented" in t and "win.sortMode = v" in t),
 ("F7 menu focus/arrows/checked/right-click lists",
  "ctxInvoker" in t and "Accessible.checked:" in t.split("id: subDueOpt")[1][:2000]
  and t.count("Qt.RightButton")>=3 and "focusMenuItem" in t),
 ("F8 AT summary/counts/tooltip/live",
  "rowSummary" in t and "GlassTooltip" in t and "Accessible.StaticText" in t),
 ("F9 dark title lighten", "Qt.lighter(c" in t),
 ("F10 RTL/qsTr picker/search clear/feedback/multiline notes",
  "LayoutMirroring.enabled" in t and 'qsTr("Weekly")' in t
  and "clearButton: true" in t and "quickFeedback" in t and "TextEdit" in t),
]
bad=0
for name,ok in checks:
    print(("PASS " if ok else "FAIL ")+name)
    bad += 0 if ok else 1
print(f"{len(checks)-bad}/{len(checks)}")
sys.exit(1 if bad else 0)
PY
