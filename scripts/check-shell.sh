#!/usr/bin/env bash
# CI-style shell checks. Uses qmllint/qmlformat when Qt tools exist;
# otherwise falls back to a structural lint and SAYS SO (never fakes a pass).
set -uo pipefail
cd "$(dirname "$0")/.."
fail=0
if command -v qmllint >/dev/null 2>&1; then
  echo "qmllint: $(command -v qmllint)"
  qmllint shell/qml/*.qml || fail=1
else
  echo "NOTE: qmllint not installed here — structural lint only, NOT a QML compile check."
  python3 scripts/qml_structural_lint.py shell/qml || fail=1
fi
# CMake configure only when Qt6 + LayerShellQt are actually present.
if cmake --find-package -DNAME=Qt6 -DCOMPILER_ID=GNU -DLANGUAGE=CXX -DMODE=EXIST >/dev/null 2>&1; then
  echo "Qt6 found: configuring shell build"
  cmake -S shell -B /tmp/glass-shell-build -G Ninja >/dev/null || fail=1
else
  echo "NOTE: Qt6/LayerShellQt not present — CMake configure skipped, C++ not compiled here."
fi
for f in build.sh scripts/*.sh packaging/glass-shell/PKGBUILD; do
  bash -n "$f" || { echo "bash -n FAILED: $f"; fail=1; }
done
echo "bash -n: all scripts OK"
exit $fail
