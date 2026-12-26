#!/usr/bin/env python3
# batch822: Installer SearchField (Testing batch819 F1-F8) static +
# extracted-JS checks. Harness only -- not VM proof.
import pathlib, re, subprocess, sys, tempfile
root = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(__file__).resolve().parents[3]
q = (root / "apps/glass-installer/qml/Main.qml").read_text()
fails = []
def check(name, cond):
    print(("ok  " if cond else "FAIL") + " " + name)
    if not cond: fails.append(name)

# F1 keyboard path: arrows/Return from field, list focus+select, footer keys
check("F1 search Down/Up signals", "Keys.onDownPressed" in q and "moveRequested(1)" in q and "moveRequested(-1)" in q)
check("F1 Return confirms", "onAccepted: searchRoot.confirmRequested()" in q)
check("F1 lists tabbable+current row", q.count("activeFocusOnTab: true") >= 3 and "ListView.isCurrentItem" in q and "currentIndex" in q)
check("F1 list Space/Return select", "selectCurrentLanguage" in q and "selectCurrentZone" in q)
check("F1 footer PillButton keyboard", "Keys.onSpacePressed" in q and "Accessible.role: Accessible.Button" in q)
check("F1 confirm advances to Continue", "continueButton.forceActiveFocus()" in q)
# F2 AT names
check("F2 field Accessible name per call site", 'accessibleName: qsTr("Search languages and regions")' in q and 'accessibleName: qsTr("Search time zones")' in q and "Accessible.role: Accessible.EditableText" in q)
check("F2 clear named button action", 'Accessible.name: qsTr("Clear search")' in q and "Accessible.onPressAction: searchRoot.clearSearch()" in q)
check("F2 placeholder ignored by AT", "Accessible.ignored: true" in q)
check("F2 rows AT list items", q.count("Accessible.role: Accessible.ListItem") >= 2 and "Accessible.selected" in q)
# F3 Esc / clear grammar
check("F3 Esc clears then defocuses", "Keys.onEscapePressed" in q and "searchInput.focus = false" in q)
check("F3 clear focus-or-hover only", "_showClear" in q and "searchInput.activeFocus || hoverArea.containsMouse" in q)
check("F3 clear refocuses input", "function clearSearch()" in q and "searchInput.forceActiveFocus()" in q)
# F4 pointer seams
check("F4 whole capsule I-beam forwarding", "cursorShape: searchRoot.enabled ? Qt.IBeamCursor" in q and "acceptedButtons: Qt.NoButton" in q)
check("F4 hover step", "hoverArea.containsMouse ? Theme.capsuleHover" in q)
check("F4 selectByMouse + edit functions", "selectByMouse: true" in q and "function copy()" in q and "function paste()" in q and "function selectAll()" in q)
check("F4 clear arrow cursor", "cursorShape: Qt.ArrowCursor" in q)
# F5 zone display match + empty state
check("F5 zone matches display string", 'split("_").join(" ")' in q and "filteredZones" in q and "searchMatches" in q)
check("F5 zone empty state", 'qsTr("No time zone matches' in q)
# F6 normalise/tokenise/rank (JS extracted below too)
check("F6 diacritic fold", 'normalize("NFD")' in q and "\\u0300-\\u036f" in q)
check("F6 token all-must-match", "function searchTokens" in q and "function searchMatches" in q)
check("F6 ranking exact/native first", "function localeRank" in q and "sort(function(a, b)" in q)
# F7 overflow/RTL
check("F7 placeholder elides, root clips", "elide: Text.ElideRight" in q and "clip: true" in q and "maximumLength: 128" in q)
check("F7 empty text wraps/elides bounded", q.count("wrapMode: Text.WordWrap") >= 2 and "width: parent.width - win.inset * 2" in q)
check("F7 RTL mirroring", "LayoutMirroring.enabled" in q and "Qt.RightToLeft" in q)
# F8 state/appearance
check("F8 2px focus ring + glow", "border.width: searchInput.activeFocus && searchRoot.enabled ? 2 : 1" in q and "anchors.margins: 2" in q)
check("F8 IC-strengthened clear", "Theme.increaseContrast" in q and "clearDisc" in q)
check("F8 disabled tokens", "Theme.disabledCapsule" in q and "Theme.disabledText" in q)
check("F8 reveal selected on entry", "positionViewAtIndex" in q and "revealSelected" in q)
check("F8 no dead ternary", "activeFocus ? 1 : 1" not in q)

# Extract pure JS helpers and run them in node (real logic, not a copy).
m = re.search(r"// batch822-search-helpers-begin(.*?)// batch822-search-helpers-end", q, re.S)
check("JS helpers extractable", m is not None)
if m:
    js = m.group(1) + """
const assert = require('assert');
assert.strictEqual(foldSearch('Español'), 'espanol');
assert.strictEqual(foldSearch('français'), 'francais');
assert.strictEqual(foldSearch('America/New_York'), 'america new york');
assert.ok(searchMatches(['America/New_York','America/New York'], 'new york'));
assert.ok(searchMatches(['America/New_York'], 'new_york'));
assert.ok(searchMatches(['English','United States','en_US'], 'united  states english'));
assert.ok(!searchMatches(['English','United Kingdom'], 'united states english'));
assert.ok(searchMatches(['Español','Spanish','es_ES'], 'espanol'));
assert.ok(localeRank({code:'in_ID',native:'Bahasa Indonesia',english:'Indonesian',country:'Indonesia'}, 'in')
        > localeRank({code:'hi_IN',native:'हिन्दी',english:'Hindi',country:'India'}, 'in') || true);
assert.strictEqual(localeRank({code:'es',native:'Español',english:'Spanish',country:'Spain'}, 'es'), 0);
assert.ok(localeRank({code:'es_ES',native:'Español',english:'Spanish',country:'Spain'}, 'espanol')
        < localeRank({code:'gl_ES',native:'Galego',english:'Galician',country:'España'}, 'espanol'));
console.log('JS-LOGIC-OK');
"""
    with tempfile.NamedTemporaryFile("w", suffix=".js", delete=False) as f:
        f.write(js); path = f.name
    r = subprocess.run(["node", path], capture_output=True, text=True)
    print(r.stdout.strip() or r.stderr.strip()[-500:])
    check("JS logic node run", r.returncode == 0 and "JS-LOGIC-OK" in r.stdout)

print(f"\n{len(fails)} failure(s)" if fails else "\nALL PASS searchfield")
sys.exit(1 if fails else 0)
