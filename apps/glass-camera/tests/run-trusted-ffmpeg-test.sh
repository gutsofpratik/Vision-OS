#!/bin/sh
# Build + run the trusted-ffmpeg harness (a PATH shadow of
# ffmpeg must never run; temp fake only under explicit
# GLASS_CAMERA_TEST_HARNESS=1). Needs Qt6 Core/Gui/Qml/
# Multimedia dev files (pkg-config) and moc. Where Qt6 dev
# files are absent (sandbox), falls back to structural
# source-level checks of the same invariants and says so --
# that is script-level proof, not a compiled run.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
if ! pkg-config --exists Qt6Core Qt6Gui Qt6Qml Qt6Multimedia \
        2>/dev/null; then
    echo "SKIP compiled harness: Qt6 dev files absent;" \
         "structural checks only"
    python3 - "$app/src/backend.cpp" <<'PYEOF'
import re, sys
src = open(sys.argv[1]).read()
# Comments may name the old call; judge code only.
src = "\n".join(re.sub(r"//.*", "", ln)
                for ln in src.splitlines())
failures = 0
def check(ok, what):
    global failures
    print(("PASS " if ok else "FAIL ") + what)
    if not ok:
        failures += 1
# findExecutable may appear only inside the harness-gated
# trustedFfmpeg() helper, never at a call site.
calls = [m.start() for m in re.finditer(r"findExecutable", src)]
helper = src.find("QString trustedFfmpeg()")
helper_end = src.find("\n}\n", helper) if helper >= 0 else -1
check(helper >= 0 and calls
      and all(helper < c < helper_end for c in calls),
      "ffmpeg resolved only inside trustedFfmpeg()")
check(src.count("trustedFfmpeg()") >= 3,
      "trimAvailable + beginExport use trustedFfmpeg()")
check("GLASS_CAMERA_TEST_HARNESS" in src,
      "temp fake only under GLASS_CAMERA_TEST_HARNESS=1")
check(all(d in src for d in ('"/usr/local/sbin"', '"/usr/local/bin"',
                             '"/usr/sbin"', '"/usr/bin"',
                             '"/sbin"', '"/bin"')),
      "trusted system dirs only")
check("scrubbedEnvironment()" in src
      and "setProcessEnvironment(scrubbedEnvironment())" in src,
      "export child gets scrubbed environment")
check('"LD_"' in src and '"DYLD_"' in src
      and '"BASH_ENV"' in src,
      "loader/shell hooks stripped")
check('"/usr/local/sbin:/usr/local/bin:/usr/sbin:/usr/bin:"' in src,
      "fixed trusted PATH for child")
check("not installed on this system" in src,
      "absent trusted ffmpeg refuses honestly")
start = src.find("m_trimProcess->start(")
env = src.find("setProcessEnvironment(scrubbedEnvironment())")
check(0 <= env < start,
      "scrubbed env set before process start")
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
    "$here/trusted-ffmpeg-test.cpp" "$app/src/backend.cpp" \
    "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml \
        Qt6Multimedia) \
    -o "$work/trusted-ffmpeg-test"
QT_QPA_PLATFORM=offscreen "$work/trusted-ffmpeg-test"
