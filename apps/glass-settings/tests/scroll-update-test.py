#!/usr/bin/env python3
"""Lane C Dec 22 regression: Settings native scroll, one-button
Software Update state machine, pacman tmpfiles z lines.
Pratik told scroll 3x: interactive:false + WheelHandler killed
drag scroll by design and clamped wheel dead on Wayland/VMware.
Settings General showed Check + Update Now together always."""
import pathlib, re, sys
R = pathlib.Path(__file__).resolve().parents[3]
fails = []
def chk(name, cond):
    print(('PASS ' if cond else 'FAIL ') + name)
    if not cond: fails.append(name)
qml = {p.name: p.read_text()
       for p in (R / 'apps/glass-settings/qml').glob('*.qml')}
allq = '\n'.join(qml.values())
chk('no interactive:false', 'interactive: false' not in allq)
chk('no WheelHandler', 'WheelHandler {' not in allq)
chk('no preventStealing in scroll content',
    'preventStealing' not in allq)
n = len(re.findall(r'Flickable \{', allq))
chk(f'all {n} Flickables VerticalFlick',
    allq.count('Flickable.VerticalFlick') >= n)
chk('all Flickables pressDelay', allq.count('pressDelay') >= n)
chk('all Flickables StopAtBounds',
    allq.count('Flickable.StopAtBounds') >= n)
main = qml['Main.qml']
chk('search results above pane container (resFlick z:1)',
    bool(re.search(r'id: resFlick; visible: search\.text\.length > 0\s+z: 1', main)))
chk('pane container hidden while searching',
    'visible: search.text.length === 0\n            Rectangle { anchors.fill: parent; color: Theme.contentSurface'
    in main)
pers = qml['Team1PersonalPane.qml']
chk('Check visible only not-checking + (failed or none)',
    'visible: !Backend.systemUpdateChecking' in pers
    and 'Backend.systemUpdateCheckFailed' in pers
    and 'Backend.systemUpdates.length === 0' in pers)
chk('Update Now visible only not-checking + updates exist',
    'Backend.systemUpdates.length > 0' in pers)
chk('checking label', 'Checking for updates…' in pers)
be = (R / 'apps/glass-settings/src/settingsbackend.cpp').read_text()
chk('backend checking flag set/cleared',
    'm_sysChecking = true' in be and 'm_sysChecking = false' in be)
chk('backend DB-unreadable root-check fallback',
    'could not open database' in be and 'pkexec' in be)
store = (R / 'apps/glass-store/qml/Main.qml').read_text()
chk('store one-button updates', 'visible: !Store.checkingUpdates' in store)
chk('store one-button system', 'visible: !Store.checkingSystem' in store)
chk('store explore filters installed',
    'rows.filter(r => !r.installed)' in store)
chk('store cancel only cancellable', 'visible: Store.cancellable' in store)
for f in ['packaging/glass-store/vision-pacman.tmpfiles',
          'profile/airootfs/etc/tmpfiles.d/vision-pacman.conf']:
    t = (R / f).read_text()
    for d in ['/var/lib/pacman', '/var/lib/pacman/local',
              '/var/lib/pacman/sync']:
        chk(f'{f} z {d}',
            bool(re.search(rf'^z {re.escape(d)} 0755 root root', t, re.M)))
au = (R / 'shell/data/systemd/glass-auto-update').read_text()
chk('auto-update root perms heal', 'chmod 00755' in au)
print(f'\n{len(fails)} FAILURES' if fails else '\nALL PASS')
sys.exit(1 if fails else 0)
