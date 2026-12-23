#!/usr/bin/env python3
"""Dec 23 2026 Settings freeze (Pratik: "turned on the fre
settings and the shell crashed"). Root causes guarded here:

- PersonalInput pkexec setters blocked the GUI thread in
  waitForFinished for the whole password prompt (Settings
  input-dead up to 120 s, queued clicks fired more prompts).
  Waits must go through waitProcessLive (nested event loop:
  paint + input stay live), and one admin prompt at a time
  across BOTH backends (shared adminPromptInFlight flag).
- SettingsBackend::run invoked callbacks synchronously for
  missing tools (re-entrant settle inside onToggled).
- Duplicate firewall block-all rows: System pane used the
  sync PersonalInput path, Connect pane the async Backend
  path. One path only.
- GlassToggle._commit threw setTarget TypeError when the
  toggled handler destroyed the delegate (Focus list).
- Focus wrote two shared keys as two syncs (two shell
  watcher fan-outs); must batch via sharedSetMany.
- GlassPreferences.writeNow never sync()ed.
- Auth dialog must paint instantly: glass-polkit-agent
  (Widgets) built + preferred by the session script, KDE
  agent only as fallback.
"""
import pathlib
R = pathlib.Path(__file__).resolve().parents[3]
fails = []
def chk(name, cond):
    print(('PASS ' if cond else 'FAIL ') + name)
    if not cond: fails.append(name)

pi = (R / 'apps/glass-settings/src/personalinputbackend.cpp').read_text()
sb = (R / 'apps/glass-settings/src/settingsbackend.cpp').read_text()
gw = (R / 'common/glasswallpaper.h').read_text()
sys_qml = (R / 'apps/glass-settings/qml/Team1SystemPane.qml').read_text()
toggle = (R / 'apps/glass-ui/qml/GlassToggle.qml').read_text()
prefs = (R / 'apps/glass-ui/src/glasspreferences.cpp').read_text()
agent = (R / 'shell/src/polkitagent.cpp').read_text()
cmake = (R / 'shell/CMakeLists.txt').read_text()
session = (R / 'profile/airootfs/usr/local/bin/glass-session-shell').read_text()
pkgbuild = (R / 'packaging/glass-shell/PKGBUILD').read_text()

# No GUI-thread blocking wait outside the live-wait helper.
body = pi.replace('return proc.waitForFinished(timeoutMs);', '')
chk('personalinput: no waitForFinished outside helper',
    'waitForFinished' not in body.replace(
        'QProcess::waitForFinished on the GUI', ''))
chk('personalinput: live wait pumps event loop',
    'QEventLoop loop;' in pi and 'waitProcessLive' in pi)
chk('personalinput: timeout kills and reaps',
    pi.count('waitProcessLive(p, 3000)') >= 3)
chk('shared admin flag in common header',
    'adminPromptInFlight()' in gw)
chk('personalinput: admin guard in all 3 runners',
    pi.count('adminPromptInFlight()) {') >= 3)
chk('settingsbackend: admin guard + shared flag',
    'GlassWallpaper::adminPromptInFlight()' in sb)
chk('settingsbackend: immediate callbacks deferred',
    'QTimer::singleShot(0, this, [cb, r]' in sb
    and 'defer(r);' in sb)
chk('duplicate firewall row merged to async Backend path',
    'PersonalInput.setFirewallBlockAll' not in sys_qml
    and 'PersonalInput.firewallBlockAll' not in sys_qml
    and 'Backend.setBlockAllIncoming(v)' in sys_qml)
chk('glasstoggle: zombie spring guarded',
    'typeof spring.setTarget === "function"' in toggle)
chk('focus: batched shared write',
    'sharedSetMany' in sb and 'sharedSetMany' in gw)
chk('prefs: writeNow syncs',
    's.sync();' in prefs.split('writeNow()')[1].split('}')[0]
    or 's.sync();' in prefs)
chk('invert/colour: post-reconfigure verify',
    'verifyKwinEffectStuck' in pi)
chk('polkit agent: widgets dialog, stays on top, esc cancels',
    'WindowStaysOnTopHint' in agent and 'Qt::Key_Escape' in agent
    and 'registerListener' in agent)
chk('polkit agent: kde fallback on register failure',
    'polkit-kde-authentication-agent-1' in agent)
chk('cmake builds glass-polkit-agent',
    'glass-polkit-agent' in cmake and 'PolkitQt6-1::Agent' in cmake)
chk('session prefers glass agent, kde fallback',
    session.index('/usr/bin/glass-polkit-agent')
    < session.index('polkit-kde-authentication-agent-1'))
chk('live wait excludes user input (delegate-destroy abort)',
    'ExcludeUserInputEvents' in pi)
chk('pkgbuild depends polkit-qt6',
    "'polkit-qt6'" in pkgbuild)

print('FAILURES:', fails if fails else 'none')
raise SystemExit(1 if fails else 0)
