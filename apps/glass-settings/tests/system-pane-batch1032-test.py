#!/usr/bin/env python3
"""Frontend batch1032: Testing batch1029 F1-F10 Team1SystemPane."""
import pathlib, re
R = pathlib.Path(__file__).resolve().parents[3]
s = (R/"apps/glass-settings/qml/Team1SystemPane.qml").read_text()
fails=[]
def chk(n,c):
    print(("PASS " if c else "FAIL ")+n)
    if not c: fails.append(n)
chk("F1 focus editors reseed on mode entry", "function reseedFocusEditors()" in s and "allowedInput.text = Backend.focusAllowedApps(" in s and "peopleInput.text = root.focusListText" in s and "filterInput.text = root.focusListText" in s and "onSubTitleChanged" in s)
chk("F2 comm editor reseeds on bucket change", "function reseedCommEditor()" in s and "commAppsInput.text = root.commAppsText()" in s and "onSubChanged" in s)
chk("F3 add-user sheet waits for backend result + in-sheet error", s.count("BackendError { message: Backend.usersError }")>=3 and "_submitted" in s and "addUserSheet.close()" in s and "Backend.addUser(auName" in s and not re.search(r"Backend\.addUser\([^)]*\)\s*auPw\.text = \"\"; auPw2\.text = \"\"\s*addUserSheet\.close", s, re.S))
chk("F3 change-pw sheet waits + in-sheet error", "changePwSheet._submitted" in s or "property bool _submitted" in s)
chk("F4 cancel/Esc clears passwords", "onCancelled:" in s and s.count("auPw.text = \"\"; auPw2.text = \"\"")>=2 and s.count("cpNew.text = \"\"; cpNew2.text = \"\"")>=2)
chk("F5 custom focus deletable via context menu only", "Backend.removeFocusMode(fm.modelData.id)" in s and "fm.modelData.custom" in s and "Delete Focus" in s)
chk("F6 return adds focus, capped 40", "maximumLength: 40" in s and "Keys.onReturnPressed: if (Backend.addFocusMode(newFocusName.text))" in s)
chk("F7 account rows focusable + AT name", "acct" in s and "Accessible.name: qsTr(\"%1, account %2" in s and re.search(r"id: acct.*?activeFocusOnTab: true", s, re.S) is not None)
chk("F8 sound radio roving tab + arrows move/select", "isTabStop" in s and "function moveSelection(dir)" in s and "Keys.onDownPressed: dev.moveSelection(1)" in s and "Keys.onUpPressed: dev.moveSelection(-1)" in s)
chk("F9 firewall toggle label port/proto/state", "Allow %1 port %2/%3, currently %4" in s)
chk("F10 picker honours enabled + blocked reason", "readonly property bool _usable: pk.enabled" in s and "&& pk.options.length > 0" in s and "disabledReason" in s and "blocked by master switch" in s)
print(f"{10-len(fails)}/10" if not fails else f"FAILURES {fails}")
raise SystemExit(1 if fails else 0)
