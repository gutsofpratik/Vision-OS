#!/usr/bin/env bash
# CI-style checks for apps/* (glass-ui + all first-party app skeletons).
# qmllint when Qt tools exist; otherwise structural lint and SAYS SO.
# Never fakes a compile pass: no Qt6 in the sandbox = not compiled.
set -uo pipefail
cd "$(dirname "$0")/.."
fail=0
for app in apps/*/; do app=${app%/}
  echo "== $app"
  if command -v qmllint >/dev/null 2>&1; then
    qmllint "$app"/qml/*.qml || fail=1
  else
    echo "NOTE: qmllint not installed here — structural lint only, NOT a QML compile check."
    python3 scripts/qml_structural_lint.py "$app/qml" || fail=1
  fi
done
if cmake --find-package -DNAME=Qt6 -DCOMPILER_ID=GNU -DLANGUAGE=CXX -DMODE=EXIST >/dev/null 2>&1; then
  echo "Qt6 found: configuring glass-ui (apps need it installed first)"
  cmake -S apps/glass-ui -B /tmp/glass-ui-build -G Ninja >/dev/null || fail=1
else
  echo "NOTE: Qt6 not present — CMake configure skipped, C++ not compiled here."
fi
for f in scripts/check-apps.sh packaging/*/PKGBUILD; do
  bash -n "$f" || { echo "bash -n FAILED: $f"; fail=1; }
done
echo "bash -n: app packaging OK"
exit $fail
