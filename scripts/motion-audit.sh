#!/usr/bin/env bash
# Vision OS motion+sound audit (static). No QML edits; report only.
# Usage: scripts/motion-audit.sh [--strict]
# Exit: 0 clean-ish, 1 hard cuts / missing sounds found (strict: also warnings)
set -u
cd "$(dirname "$0")/.." || exit 2
STRICT=0; [ "${1:-}" = "--strict" ] && STRICT=1
FAIL=0; WARN=0

echo "== Animation inventory (shell + glass-ui) =="
grep -rnE 'NumberAnimation|ColorAnimation|SpringAnimation|SequentialAnimation|PauseAnimation' \
  shell/qml apps/glass-ui/qml --include='*.qml' 2>/dev/null | sed 's/^/  /'
echo
echo "== Duration tokens in use =="
grep -rhoE 'duration: [^ }]+' shell/qml apps/glass-ui/qml --include='*.qml' 2>/dev/null \
  | sort | uniq -c | sort -rn | sed 's/^/  /'
echo
echo "== Hard cuts: surfaces toggled by visible: with no opacity/scale Behavior =="
for f in shell/qml/*.qml; do
  if grep -qE 'visible: ShellState\.[a-zA-Z]+Open|visible: Notifications\.banners' "$f"; then
    if grep -qE 'Behavior on (opacity|scale|x|y)' "$f"; then
      echo "  OK   $f (animated)"
    else
      echo "  CUT  $f (visible toggle, no enter/exit animation)"; FAIL=1
    fi
  fi
done
echo
echo "== Menu tracking check =="
if grep -qE 'File|Edit|View|Window|Help' shell/qml/MenuBar.qml && \
   ! grep -qE 'Menu|Popup|tracking|hovered.*open|openMenu' shell/qml/MenuBar.qml; then
  echo "  CUT  MenuBar.qml: menu titles present, no menu/tracking implementation found"; FAIL=1
else
  echo "  OK   MenuBar.qml has menu machinery"
fi
echo
echo "== Dock magnification check =="
if grep -q 'scale:.*hover' shell/qml/Dock.qml; then
  if grep -qE 'distance|gaussian|exp\(|Math\.pow.*hover|neighbour|neighbor' shell/qml/Dock.qml; then
    echo "  OK   Dock.qml: neighbour falloff present"
  else
    echo "  WARN Dock.qml: hovered icon scales alone, no neighbour falloff (warped ruler missing)"; WARN=1
  fi
else
  echo "  CUT  Dock.qml: no magnification"; FAIL=1
fi
echo
echo "== Reduce Motion wiring =="
if grep -rqiE 'reduceMotion|reduce-motion' shell/qml apps/glass-ui/qml 2>/dev/null; then
  echo "  OK   reduce-motion token found"
else
  echo "  WARN no reduceMotion token in shell/glass-ui QML"; WARN=1
fi
echo
echo "== Earcons (assets/sounds) =="
python3 - <<'PY'
import sys, wave
from pathlib import Path
expected = ["unlock","lock","error","notification","toggle-on","toggle-off",
            "volume","screenshot","trash","drop","complete",
            "window-open","window-close","window-minimise"]
bad = 0
for name in expected:
    p = Path("assets/sounds") / f"{name}.wav"
    if not p.exists():
        print(f"  MISSING {p}"); bad = 1; continue
    with wave.open(str(p)) as w:
        dur = w.getnframes() / w.getframerate()
        ok = (w.getframerate() == 48000 and w.getnchannels() == 2
              and w.getsampwidth() == 2 and 0.1 <= dur <= 1.0)
    print(f"  {'OK  ' if ok else 'BAD '} {name}.wav {dur:.2f}s")
    bad = bad or not ok
sys.exit(bad)
PY
[ $? -ne 0 ] && FAIL=1
echo
echo "== Sound playback wiring =="
if grep -rqE 'pw-play|paplay|SoundEffect|MediaPlayer|earcon' shell/qml shell/src 2>/dev/null; then
  echo "  OK   playback call found in shell"
else
  echo "  WARN earcons exist but nothing plays them yet (shell team: see docs/MOTION_SOUND.md §6)"; WARN=1
fi
echo
echo "RESULT: fail=$FAIL warn=$WARN"
if [ "$FAIL" -ne 0 ]; then exit 1; fi
if [ "$STRICT" -eq 1 ] && [ "$WARN" -ne 0 ]; then exit 1; fi
exit 0
