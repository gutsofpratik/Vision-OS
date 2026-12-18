#!/usr/bin/env bash
# Check the kwin-glass effect skeleton as far as this machine allows.
# Honest scope: structural shader lint + host-compiled parameter logic.
# GLSL compilation needs glslangValidator; plugin compilation needs an
# Arch host with KWin headers. Neither is faked here.
set -euo pipefail
cd "$(dirname "$0")/.."

echo "==> shader structural lint (not GLSL compilation)"
python3 scripts/shader_structural_lint.py
if command -v glslangValidator >/dev/null; then
  echo "==> glslangValidator found: real GLSL compile check"
  for s in effects/kwin-glass/shaders/*.frag effects/kwin-glass/shaders/*.vert; do
    glslangValidator "$s"
  done
  # Link vertex+fragment together: catches varying mismatches a
  # per-file compile cannot see.
  for s in effects/kwin-glass/shaders/*.frag; do
    glslangValidator -l effects/kwin-glass/shaders/glass.vert "$s" >/dev/null
    echo "    linked glass.vert + $(basename "$s") ok"
  done
else
  echo "    glslangValidator absent: GLSL NOT compiled (Arch: pacman -S glslang)"
fi

echo "==> glassparams.h logic check (host g++)"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
cat > "$tmp/test_params.cpp" <<'EOF'
#include "glassparams.h"
#include <cassert>
#include <cmath>
using namespace Glass;
int main() {
    auto dock = presetFor(SurfaceKind::Dock);
    assert(dock.displaced && dock.bezelPx == 18.0f && dock.rimShiftPx == 12.0f);
    auto generic = presetFor(SurfaceKind::GenericWindow);
    assert(!generic.displaced && generic.rimShiftPx == 0.0f);
    GlassOverrides rt; rt.reduceTransparency = true;
    auto solid = applyOverrides(dock, rt);
    assert(!solid.displaced && solid.tintStrength == 1.0f);
    GlassOverrides lp; lp.lowPower = true;
    auto tierA = applyOverrides(dock, lp);
    assert(!tierA.displaced && tierA.blurPx >= 12.0f);
    GlassParams wild = dock; wild.dispersionPx = 9.0f; wild.rimShiftPx = 99.0f;
    auto capped = applyOverrides(wild, GlassOverrides{});
    assert(capped.dispersionPx <= 1.0f && capped.rimShiftPx <= 16.0f);
    assert(surfaceKindForRole("glass-dock") == SurfaceKind::Dock);
    assert(surfaceKindForRole("something-else") == SurfaceKind::GenericWindow);
    return 0;
}
EOF
g++ -std=c++20 -Wall -Wextra -I effects/kwin-glass/src \
    "$tmp/test_params.cpp" -o "$tmp/test_params"
"$tmp/test_params"
echo "    glassparams logic ok"

echo "==> PKGBUILD shell syntax"
bash -n packaging/kwin-effect-glass/PKGBUILD
echo "    ok"
echo "NOTE: shaders GLSL-compiled+linked when glslangValidator present;"
echo "plugin C++ not compiled (no KWin headers here). Arch host required."
