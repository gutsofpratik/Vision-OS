#!/usr/bin/env python3
# Calendar Field contract (frontend batch812, Testing batch809
# F1-F8): numeric commit-on-blur, date/time segment grammar +
# field-level error, whole-field hover/cursor/right-click Edit
# menu, Return=sheet default + Esc revert/blur, AT labels,
# maximumLength/clear/RTL/PlainText, GlassTextField geometry,
# enabled/readOnly + account fields disabled while syncing.
import pathlib, re, sys
root = pathlib.Path(__file__).resolve().parents[3]
qml = (root / "apps/glass-calendar/qml/Main.qml").read_text()
field = qml[qml.index("component Field:"):qml.index("component SectionLabel:")]
fails = []
def check(name, cond):
    print(("PASS " if cond else "FAIL ") + name)
    if not cond: fails.append(name)
# F1 numeric: no self-rewrite while typing, clamp on commit
check("F1 no onTextChanged clamp at numeric sites",
      "parseInt(text) || 1" not in qml and "Math.min(366, parseInt" not in qml)
check("F1 commit on accepted/focus-loss", "function commit()" in field
      and "onActiveFocusChanged" in field and "signal committed()" in field)
check("F1 empty numeric reverts on commit", "_editStart" in field)
check("F1 numeric sites use kind number + committed",
      qml.count('kind: "number"') >= 3 and qml.count("onCommitted:") >= 3)
# F2 date/time grammar
check("F2 validator/hints/maxLength/readOnly aliases",
      all(s in field for s in ["property alias validator", "property alias inputMethodHints",
                               "property alias maximumLength", "property alias readOnly"]))
check("F2 date+time kinds at sites", qml.count('kind: "date"') >= 6
      and qml.count('kind: "time"') >= 4)
check("F2 segment Up/Down stepping", "function stepSegment" in field
      and "Keys.onUpPressed" in field and "Keys.onDownPressed" in field)
check("F2 real-date validation", "function validDate" in field
      and "function validTime" in field)
check("F2 save marks+focuses offending field",
      "function validateEventFields" in qml and ".invalid = bad" in qml
      and "forceFocus()" in qml[qml.index("function validateEventFields"):qml.index("function saveEvent")])
check("F2 email/server hints", "Qt.ImhEmailCharactersOnly" in qml
      and "Qt.ImhUrlCharactersOnly" in qml)
# F3 padding/hover/cursor/edit menu
check("F3 whole-field hover IBeam NoButton",
      "acceptedButtons: Qt.RightButton" in field and "Qt.IBeamCursor" in field
      and "Theme.capsuleHover" in field)
check("F3 padding press forwards focus+cursor",
      "positionAt" in field and "forceActiveFocus" in field)
check("F3 right-click Edit menu existing actions",
      "openFieldEditMenu" in qml and '"Cut"' in qml and '"Copy"' in qml
      and '"Paste"' in qml and '"Select All"' in qml)
check("F3 inapplicable menu rows removed not faded",
      "hasSelection" in qml and "echoMode !== TextInput.Password" in qml)
# F4 Return/Esc
check("F4 Esc reverts then blurs", "Keys.onEscapePressed" in field
      and "input.focus = false" in field)
check("F4 inspector Escape gated while field editing",
      "fieldEditCount" in qml)
check("F4 Return = editor default at editor fields",
      qml.count("onAccepted: win.saveEvent()") >= 6)
check("F4 Return = account default", "function connectAccount" in qml
      and qml.count("onAccepted: win.connectAccount()") >= 4)
check("F4 Return = inspector default",
      qml.count("onAccepted: win.saveInspector()") >= 4)
# F5 AT
check("F5 explicit labels title/location/tz/repeat",
      all(s in qml for s in ['label: qsTr("Event title")', 'label: qsTr("Location")',
                             'label: qsTr("Search city or time zone")',
                             'label: qsTr("Repeat until")', 'label: qsTr("Repeat count")']))
check("F5 Accessible.description format/error",
      "Accessible.description" in field and "errorText" in field)
check("F5 password protected description + sensitive hint",
      "Qt.ImhSensitiveData" in qml and "protected" in qml.lower())
# F6 long/RTL/clear
check("F6 maximumLength at text sites", qml.count("maximumLength:") >= 8)
check("F6 clear button search+title", "clearButton: true" in qml
      and "_showClear" in field)
check("F6 RTL mirroring + PlainText placeholder",
      "LayoutMirroring" in field and "textFormat: Text.PlainText" in field)
# F7 geometry/material
check("F7 rect form, capsule only search",
      "Theme.radiusField" in field and "search ? height / 2" in field)
check("F7 2px accent ring + glow + focus fill",
      "border.width: input.activeFocus" in field and "Theme.appAccent" in field
      and "Theme.content" in field and "anchors.margins: -3" in field)
check("F7 no dead 1:1 border ternary", "? 1 : 1" not in field)
# F8 disabled/readOnly/syncing
check("F8 disabled tokens + Tab gated on enabled",
      "Theme.disabledCapsule" in field and "Theme.disabledText" in field
      and "activeFocusOnTab: field.enabled" in field)
check("F8 account fields disabled while syncing",
      qml.count("enabled: !Calendar.syncing") >= 4)
print(f"\n{len(fails)} FAIL" if fails else "\nALL PASS")
sys.exit(1 if fails else 0)
