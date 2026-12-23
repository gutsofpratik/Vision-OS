#!/usr/bin/env python3
"""Dec 23 2026 unprompted password dialogs (Pratik: dialog
appearing without doing firewall settings or any changes;
password required at multiple areas; dialog not Mac-designed).

Guards: agent queue dedupe/cap/TTL/cancel-all, retry only on
submitted password, idle timeout, dialog names requester +
Mac sheet grammar, read-only update check never pkexec,
admin-prefs rule narrowed (everyday NM/logind/udisks never
prompt), firewall runtime+permanent one pkexec, session env
never exports empty XDG_SESSION_ID."""
import pathlib
R = pathlib.Path(__file__).resolve().parents[2]
fails = []
def chk(name, cond):
    print(('PASS ' if cond else 'FAIL ') + name)
    if not cond: fails.append(name)

agent = (R / 'shell/src/polkitagent.cpp').read_text()
sb = (R / 'apps/glass-settings/src/settingsbackend.cpp').read_text()
session = (R / 'profile/airootfs/usr/local/bin/glass-session-shell').read_text()

chk('queue dedupe identical', 'Dedupe identical queued' in agent)
chk('queue cap 3', 'm_queue.size() >= 3' in agent)
chk('stale TTL 90s drop', 'dropping stale' in agent and '90000' in agent)
chk('cancel cancels all', 'cancelAll' in agent)
chk('retry only submitted', 'if (!m_submitted)' in agent)
chk('idle timeout 120s', 'setInterval(120000)' in agent)
chk('cancel fallback timer', 'm_cancelFallback' in agent)
chk('dialog names requester', 'Requested by:' in agent)
chk('request logged with action', 'auth request' in agent)
chk('mac sheet icon centred', 'm_icon' in agent and 'AlignCenter' in agent)
chk('mac Cancel/OK split', 'tr("OK")' in agent and 'buttons->addWidget(m_cancel, 1)' in agent)
chk('rounded glass sheet', 'drawRoundedRect' in agent and 'FramelessWindowHint' in agent)
chk('session id recovered', '/proc/self/sessionid' in agent)
chk('no pkexec read-only check', 'pkexec pacman -Qu' not in sb and 'authorise once to check' not in sb)
chk('read-only never prompts comment', 'Read-only check NEVER prompts' in sb)
chk('admin rule local+active only', 'subject.local' in sb and 'subject.active' in sb)
chk('admin rule everyday excluded', 'everyday.indexOf' in sb and 'enable-disable-wifi' in sb)
chk('admin rule no blanket NM', 'org.freedesktop.NetworkManager.settings.' in sb)
chk('firewall block-all one pkexec', sb.count('firewall-cmd --zone=') >= 2)
chk('session env dbus XDG_SESSION_ID', 'DBUS_SESSION_BUS_ADDRESS XDG_SESSION_ID' in session)
chk('no empty session id export', '--setenv=XDG_SESSION_ID="${XDG_SESSION_ID:-}"' not in session)

print(f"{'FAIL' if fails else 'PASS'}: polkit-spurious-test "
      f"{21 - len(fails)}/21")
raise SystemExit(1 if fails else 0)
