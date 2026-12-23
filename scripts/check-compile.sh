#!/usr/bin/env bash
# Real compile verification for glass-ui + apps + shell (not the ISO).
# Verified 2026-12-17 on Ubuntu 24.04, Qt 6.4.2. Arch Qt is newer and
# additionally provides LayerShellQt (Qt6), which Ubuntu noble lacks --
# shell then builds its plain-window fallback with a loud CMake warning.
#
# Ubuntu prerequisites:
#   qt6-base-dev qt6-declarative-dev qt6-declarative-dev-tools
#   qml6-module-qtquick qml6-module-qtquick-window qml6-module-qtqml
#   qml6-module-qtqml-workerscript qml6-module-qtqml-models
#   qml6-module-qtcore ninja-build cmake g++
set -euo pipefail
cd "$(dirname "$0")/.."
JOBS="${JOBS:-2}"
mkdir -p build-logs build/home build/runtime
chmod 700 build/runtime

build_one() { # name source-dir [extra cmake args...]
    local name="$1" src="$2"; shift 2
    cmake -S "$src" -B "build/$name" -G Ninja -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="$PWD/build/prefix" "$@" \
        > "build-logs/$name-configure.log" 2>&1
    cmake --build "build/$name" -j"$JOBS" > "build-logs/$name-build.log" 2>&1
    cmake --install "build/$name" > "build-logs/$name-install.log" 2>&1
    echo "$name: build+install OK"
}

# Shipped set only (Pratik elimination, Dec 18 2026): 20 apps
# + Mirroring (Pratik Dec 23, 2026: KDE Connect redesigned).
# Eliminated source dirs stay archived in apps/ but are not built.
SHIPPED="glass-about glass-archive glass-calculator glass-calendar glass-camera glass-clock glass-disks glass-files glass-monitor glass-music glass-notes glass-photos glass-reminders glass-screenshot glass-settings glass-store glass-terminal glass-text glass-translate glass-weather glass-mirror"
build_one glass-ui apps/glass-ui
for n in $SHIPPED; do
    build_one "$n" "apps/$n" -DCMAKE_PREFIX_PATH="$PWD/build/prefix"
done
build_one glass-shell shell

echo "--- qmllint (zero warnings required: backends/Prefs are QML"
echo "    singletons, delegates are bound with required properties)"
for n in glass-ui $SHIPPED glass-shell; do
    d="build/$n"
    cmake --build "$d" --target all_qmllint > "build-logs/$n-qmllint.log" 2>&1 || true
    total="$(grep -c '^Warning:' "build-logs/$n-qmllint.log" || true)"
    other="$(grep -E '^Warning:' "build-logs/$n-qmllint.log" | grep -vc 'Unqualified access' || true)"
    echo "$n: $total warnings, $other non-unqualified"
    [ "$total" = 0 ] || { echo "QMLLINT WARNINGS in $n -- see build-logs/$n-qmllint.log"; exit 1; }
done

echo "--- offscreen smoke (3s each; must stay running, no unexpected log lines)"
export QT_QPA_PLATFORM=offscreen
export QML_IMPORT_PATH="$PWD/build/prefix/lib/qt6/qml"
export LD_LIBRARY_PATH="$PWD/build/prefix/lib"
export HOME="$PWD/build/home" XDG_RUNTIME_DIR="$PWD/build/runtime"
fail=0
for n in $SHIPPED glass-shell; do
    d="build/$n"; bin="$d/$n"
    [ -x "$bin" ] || continue
    set +e; timeout 3 "$bin" > "build-logs/$n-smoke.log" 2>&1; rc=$?; set -e
    # Shell plain-window fallback (no Qt6 LayerShellQt on Ubuntu) warns
    # once per surface by design; any other log line is a failure.
    lines="$(grep -vc -e 'no LayerShellQt, plain-window fallback' -e 'Cannot open: file:///usr/share/glass-os/icons' "build-logs/$n-smoke.log" || true)"
    echo "$n: rc=$rc unexpected_log_lines=$lines"
    { [ "$rc" = 124 ] && [ "$lines" = 0 ]; } || fail=1
done
[ "$fail" = 0 ] && echo "ALL COMPILE + SMOKE CHECKS PASSED" || { echo "SMOKE FAILURES -- see build-logs/"; exit 1; }
