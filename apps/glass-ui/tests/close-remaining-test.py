#!/usr/bin/env python3
"""Close-remaining Dec 22 regression (Pratik 10:56 list):
Settings scroll every pane + search occlusion, Store Explore/
corner-cross/install/update-button, GlassSpring clock teardown
TypeError (gen648 guest Theme.qml:527), disabled menu fade."""
import pathlib, re, sys
R = pathlib.Path(__file__).resolve().parents[3]
fails = []
n = 0
def chk(name, cond):
    global n; n += 1
    print(('PASS ' if cond else 'FAIL ') + name)
    if not cond: fails.append(name)
def rd(p): return (R / p).read_text()

# GlassSpring clock teardown
theme = rd('apps/glass-ui/qml/Theme.qml')
spring = rd('apps/glass-ui/qml/GlassSpring.qml')
chk('springClock typeof guard', 'typeof spring.step === "function"' in theme)
chk('spring onDestruction stops clock', 'Component.onDestruction' in spring)
chk('destruction clears clock spring ref', 'spring._clock.spring = null' in spring)
chk('destruction clears dead clock ref', 'spring._deadClock.spring = null' in spring)
chk('clock created only while running', 'Theme.springClock.createObject' in spring)
chk('step settle lands exact', 'spring.value = target' in spring)

# Settings scroll: every pane native Flickable
panes = ['Main.qml', 'Team1ConnectPane.qml', 'Team1InputPane.qml',
         'Team1PersonalPane.qml', 'Team1SystemPane.qml']
for f in panes:
    q = rd(f'apps/glass-settings/qml/{f}')
    chk(f'{f} has Flickable', 'Flickable {' in q)
    chk(f'{f} no interactive:false', 'interactive: false' not in q)
    chk(f'{f} no WheelHandler', 'WheelHandler {' not in q)
    chk(f'{f} VerticalFlick', 'Flickable.VerticalFlick' in q)
    chk(f'{f} pressDelay', 'pressDelay' in q)
main = rd('apps/glass-settings/qml/Main.qml')
chk('sidebar flickable id', 'id: sideFlick' in main)
chk('search results flickable z:1', bool(re.search(
    r'id: resFlick; visible: search\.text\.length > 0\s+z: 1', main)))
chk('pane hidden while searching',
    'visible: search.text.length === 0' in main)

# Settings Software Update one-button
pers = rd('apps/glass-settings/qml/Team1PersonalPane.qml')
chk('settings check only when none/failed',
    'Backend.systemUpdates.length === 0' in pers
    and 'Backend.systemUpdateCheckFailed' in pers)
chk('settings update now only when updates',
    'Backend.systemUpdates.length > 0' in pers)
chk('settings checking hides both',
    pers.count('!Backend.systemUpdateChecking') >= 2)
chk('settings checking label', 'Checking for updates…' in pers)

# Store
store = rd('apps/glass-store/qml/Main.qml')
chk('store explore excludes installed',
    'rows.filter(r => !r.installed)' in store)
chk('store cancel only cancellable', 'visible: Store.cancellable' in store)
chk('store busy cluster gated', 'visible: Store.busy' in store)
chk('store busy label', 'Store.busyLabel' in store)
chk('store updates check-only state',
    'Store.updatesPartial' in store and 'checkingUpdates' in store)
chk('store system check-only state',
    'Store.systemPartial' in store and 'checkingSystem' in store)
chk('store update now label', 'label: qsTr("Update Now")' in store)
chk('store checking labels', store.count('Checking for updates…') >= 2)
be = rd('apps/glass-store/src/backend.cpp')
chk('store backend checkingUpdates', 'checkingUpdates()' in be)
chk('store backend checkingSystem', 'checkingSystem()' in be)

# pacman perms heal
for f in ['packaging/glass-store/vision-pacman.tmpfiles',
          'profile/airootfs/etc/tmpfiles.d/vision-pacman.conf']:
    t = rd(f)
    for d in ['/var/lib/pacman', '/var/lib/pacman/local',
              '/var/lib/pacman/sync']:
        chk(f'{f} z {d}', bool(re.search(
            rf'^z {re.escape(d)} 0755 root root', t, re.M)))
chk('auto-update chmod heal',
    'chmod 00755' in rd('shell/data/systemd/glass-auto-update'))

# Disabled menu fade (shell + submenu)
mb = rd('shell/qml/MenuBar.qml')
chk('menu disabled fade', 'menuItem.modelData.enabled === false' in mb)
chk('submenu disabled fade', 'subItem.modelData.enabled === false' in mb)

print(f'\n{n} checks, {len(fails)} FAILURES' if fails
      else f'\n{n} checks ALL PASS')
sys.exit(1 if fails else 0)
