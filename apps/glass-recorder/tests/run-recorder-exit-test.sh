#!/bin/sh
# Build + run the recorder exit-honesty harness (batch57):
# spontaneous nonzero/clean/crash exits are named, a crash is
# never "failed to start", a SIGTERM-ignoring recorder is not
# reported stopped while it holds the mic, and a normal user
# stop stays silent. Needs Qt6 Core/Gui/Qml dev files
# (pkg-config) and moc; without them, structural checks of the
# same invariants run instead and say so.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
if ! pkg-config --exists Qt6Core Qt6Gui Qt6Qml 2>/dev/null; then
    echo "SKIP compiled harness: Qt6 dev files absent;" \
         "structural checks only"
    python3 - "$app/src/backend.cpp" <<'PYEOF'
import sys
src = open(sys.argv[1]).read()
failures = 0
def check(ok, what):
    global failures
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        failures += 1
check("m_stopRequested" in src,
      "user stop distinguished from spontaneous exit")
check("QProcess::FailedToStart" in src,
      "errorOccurred only reports FailedToStart")
check("stopped unexpectedly (exit" in src,
      "spontaneous nonzero exit after partial WAV is named")
check("Recorder crashed" in src,
      "crash exit is named as a crash")
check("proc->kill()" in src or "m_proc->kill()" in src,
      "SIGTERM-ignoring recorder is escalated to kill")
check("QIODevice::NewOnly" in src and " (%1).wav" in src,
      "same-second memo name reserved, never overwritten")
check("Could not create the recordings folder" in src,
      "recordings-folder creation failure is named")
check("still in progress" in src,
      "deleting the in-progress memo is refused")
print(f"{failures} failure(s)")
sys.exit(1 if failures else 0)
PYEOF
    exit 0
fi
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -I"$app/src" -I"$app/../../common" \
    "$here/recorder-exit-test.cpp" "$app/src/backend.cpp" \
    "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml) \
    -o "$work/recorder-exit-test"
QT_QPA_PLATFORM=offscreen "$work/recorder-exit-test"
