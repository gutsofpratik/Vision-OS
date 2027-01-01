#!/usr/bin/env python3
"""Dec 23 2026 round 2: Settings open lag + compact sidebar
(Pratik: "still 3-4 seconds", "sidebar look compact, add space,
font better, icons too"; testing audit vs frame f-1486).

- Sidebar metrics: width 224, row 30 (pitch 32), pad 10, pill
  radius 10, chip 24, labelX 42 (8px chip gap), section spacer
  14, label 14px; Notifications heads Sound/Focus section.
- Shell paints before pane creation (frameSwapped gate);
  spinner keys off painted content, not contentHeight.
- Bespoke pane sections + T1Row controls are lazy Loaders.
- refreshReal gates on real first frame; General root defers
  probe chains to subpage entry.
- scanApplications cached by dir mtime, scanned off GUI thread.
"""
import pathlib
R = pathlib.Path(__file__).resolve().parents[3]
fails = []
def chk(name, cond):
    print(('PASS ' if cond else 'FAIL ') + name)
    if not cond: fails.append(name)

qdir = R / 'apps/glass-settings/qml'
qml = {p.name: p.read_text() for p in qdir.glob('*.qml')}
main = qml['Main.qml']
panes = ['Team1PersonalPane.qml', 'Team1ConnectPane.qml',
         'Team1SystemPane.qml', 'Team1InputPane.qml']
backend = (R / 'apps/glass-settings/src/settingsbackend.cpp').read_text()
maincpp = (R / 'apps/glass-settings/src/main.cpp').read_text()

for token in ['sideWidth: 224', 'sideRowH: 30', 'sidePad: 10',
              'sideChip: 24', 'sideLabelX: 42', 'radius: 10',
              'width: 1; height: 14', 'font.pixelSize: 14']:
    chk(f'sidebar metric {token}', token in main)
chk('chip radius ~7 at 24', 'chipSize * 0.29' in qml['PaneIcon.qml'])
chk('glyph 16 at chip 24', 'root.width * 0.66' in qml['PaneIcon.qml'])
chk('Notifications heads Sound/Focus group',
    'tr("Notifications"), tr("Sound")' in backend)
chk('Notifications out of Wallpaper group',
    'tr("Wallpaper")}),' in backend)

chk('only requested groups incubate, then stay ready',
    main.count('active: wanted || visited') == 4
    and main.count('asynchronous: true') >= 4
    and 'parent.preload' not in main)
chk('contentPainted from frameSwapped',
    'function onFrameSwapped()' in main
    and 'win.contentPainted = true' in main)
chk('spinner keys off painted content',
    'running: search.text.length === 0\n                                && !win.contentPainted'
    in main)
chk('timing instrumentation env-gated',
    'GLASS_SETTINGS_TIMING' in maincpp
    and 'settings-timing first-frame' in maincpp)

for p in panes:
    n = qml[p].count('active: visible || keep')
    chk(f'{p}: lazy bespoke sections ({n} >= 5)', n >= 5)
    c = qml[p].count('Loader { active: rw.kind ===')
    chk(f'{p}: lazy row controls ({c} >= 10)', c >= 10)
    chk(f'{p}: refreshReal first-frame gate',
        'function onFrameSwapped()' in qml[p]
        and 'if (!root._firstPaintDone) return' in qml[p])
chk('General root defers probes',
    'var generalRoot' in qml['Team1PersonalPane.qml']
    and 'if (!generalRoot) PersonalInput.refresh()'
    in qml['Team1PersonalPane.qml'])

chk('scanApplications mtime cache',
    'cacheKey' in backend and 'lastModified().toMSecsSinceEpoch()'
    in backend)
chk('default-apps scan off GUI thread',
    'std::thread([self, errors, done]' in backend
    and 'const auto apps = scanApplications();' in backend)

print(f'{len(fails)} failures')
raise SystemExit(1 if fails else 0)
