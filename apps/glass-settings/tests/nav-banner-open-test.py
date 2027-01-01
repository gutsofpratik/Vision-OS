#!/usr/bin/env python3
"""Dec 23 2026 regression: Settings back buttons, banner stacking,
open lag (Pratik: "har jagah back to general or back to wale button
hai upar button diye hai phir bhi" + lag on open).

- No in-content "Back to ..." button in any Settings QML; the top
  chevron pops subpage-before-pane-history, sidebar re-click
  returns to pane root, goBack never strands on an empty stack.
- BackendError shows at most one banner per slot and never banners
  a background-refresh timeout; adjacent slots are consolidated.
- PersonalInput QML singleton defers readAll() off the GUI thread;
  only requested groups are loaded; slow-open spinner exists."""
import pathlib, re, sys
R = pathlib.Path(__file__).resolve().parents[3]
fails = []
def chk(name, cond):
    print(('PASS ' if cond else 'FAIL ') + name)
    if not cond: fails.append(name)

qdir = R / 'apps/glass-settings/qml'
qml = {p.name: p.read_text() for p in qdir.glob('*.qml')}
allq = '\n'.join(qml.values())
main = qml['Main.qml']
panes = ['Team1PersonalPane.qml', 'Team1ConnectPane.qml',
         'Team1SystemPane.qml', 'Team1InputPane.qml']

chk('no "Back to" label anywhere in Settings QML',
    'Back to' not in allq)
for p in panes:
    chk(f'{p}: subTitle row kept', 'text: root.subTitle' in qml[p])
    chk(f'{p}: resetSub exists', 'function resetSub()' in qml[p])
    chk(f'{p}: goBack empty-stack fallback to pane root',
        bool(re.search(r'if \(root.stack.length === 0\)\s*\{\s*'
                       r'if \(root.sub.length > 0\)[^}]*root.resetSub\(\)', qml[p])))
chk('top chevron Back kept', 'GlassNavButtons {' in main and 'onBack: win.goBack()' in main)
chk('top chevron Forward kept', 'GlassNavButtons {' in main and 'onForward: win.goForward()' in main)
chk('glassControls stays false (no capsule back)',
    'glassControls: false' in main)
chk('canBack includes open subpage',
    'canBack: win.history.length > 0 || win.activeSub.length > 0'
    in main)
chk('goBack pops subpage before pane history',
    main.index('win.activePaneItem.goBack()')
    < main.index('var prev = win.history[win.history.length - 1]'))
chk('forward re-enters popped subpage',
    'win.queueSub(win.pane, next.sub, next.title)' in main and 'item.goSub(q.title, q.sub)' in main)
chk('sidebar same-pane re-click clears sub',
    'win.activePaneItem.resetSub()' in main)
chk('activeSub synced via Connections (var binding goes stale)',
    'function syncActiveSub()' in main
    and main.count('function onSubChanged()') == 4)
chk('View > Back wired', 'actionId === "back"' in main)
chk('load requested pane groups once, no speculative construction',
    main.count('active: wanted || visited') == 4
    and main.count('onWantedChanged: if (wanted) visited = true') == 4
    and 'parent.preload' not in main)
for p in panes:
    chk(f'{p}: refreshReal deferred until first paint',
        '_firstPaintDone' in qml[p]
        and 'function onFrameSwapped()' in qml[p]
        and 'if (!root._firstPaintDone)' in qml[p]
        and 'if (!root.visible) return' in qml[p])
chk('slow-open spinner present, delayed',
    'id: paneSpinner' in main and 'interval: 350' in main)

be = qml['BackendError.qml']
chk('BackendError messages list (one banner per slot)',
    'property var messages' in be and 'readonly property string picked' in be)
chk('BackendError suppresses refresh timeout banner',
    'norm.indexOf("taking too long") >= 0' in be)  # batch847 F6
chk('BackendError drops timeout/duplicate lines in multi-line errors',
    'seen[norm]' in be)  # batch847 case-insensitive dedupe
chk('BackendError visible only on picked real failure',
    'visible: _displayed.length > 0' in be)  # batch847 debounce
n = allq.count('BackendError {')
chk(f'BackendError instances consolidated ({n} <= 29)', n <= 29)
chk('no adjacent BackendError stack remains',
    not re.search(r'BackendError \{[^}]*\}\s*\n\s*BackendError \{',
                  allq))

src = R / 'apps/glass-settings/src'
pih = (src / 'personalinputbackend.h').read_text()
pic = (src / 'personalinputbackend.cpp').read_text()
chk('PersonalInput QML singleton factory declared',
    'static PersonalInputBackend* create(QQmlEngine* engine' in pih)
chk('deferred ctor refreshes on worker, no sync readAll',
    'PersonalInputBackend(DeferInitialRead)' in pic
    and 'QTimer::singleShot(0, this, [this] { refresh(); })' in pic)
chk('direct ctor keeps synchronous read (tests/snapshots)',
    bool(re.search(r'PersonalInputBackend\(QObject\* parent\)\s*'
                   r': QObject\(parent\) \{\s*readAll\(\);', pic)))
sb = (src / 'settingsbackend.cpp').read_text()
ctor = sb.split('SettingsBackend::SettingsBackend(', 1)[1].split('\n}', 1)[0]
for probe in ('refreshDefaultApps()', 'refreshLoginItems()'):
    chk(f'{probe} requested by relevant panes only',
        probe not in ctor and all('Backend.' + probe in qml[name]
                                 for name in ('Team1InputPane.qml', 'Team1PersonalPane.qml')))
chk('defaults error chain dedupes identical probe errors',
    'errors->removeDuplicates();' in sb)
chk('timeout error string unchanged in backend',
    'r.error = tr("This is taking too long. Try again.");' in sb)

print(f'{len(fails)} failures')
sys.exit(1 if fails else 0)
