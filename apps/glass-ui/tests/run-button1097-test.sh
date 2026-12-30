#!/bin/bash
# Frontend batch1097: structural guard + QML runtime test.
# Stages a throwaway GlassUI module (Theme singleton +
# GlassButton + GlassTooltip) so qmltestrunner can import it
# without a full build. Skips runtime part if runner absent.
set -u
cd "$(dirname "$0")/../../.." || exit 1
python3 apps/glass-ui/tests/button1097-test.py || exit 1
RUNNER="$(command -v qmltestrunner || echo /usr/lib/qt6/bin/qmltestrunner)"
if [ ! -x "$RUNNER" ]; then
    echo "qmltestrunner absent: runtime test skipped (run on Arch/VM)"
    exit 0
fi
STAGE="$(mktemp -d)"
trap 'rm -rf "$STAGE"' EXIT
mkdir -p "$STAGE/GlassUI"
cp apps/glass-ui/qml/Theme.qml apps/glass-ui/qml/GlassButton.qml \
   apps/glass-ui/qml/GlassTooltip.qml apps/glass-ui/qml/GlassPanel.qml "$STAGE/GlassUI/"
cat > "$STAGE/GlassUI/qmldir" <<'EOF'
module GlassUI
singleton Theme 1.0 Theme.qml
GlassPanel 1.0 GlassPanel.qml
GlassButton 1.0 GlassButton.qml
GlassTooltip 1.0 GlassTooltip.qml
EOF
export QT_QPA_PLATFORM="${QT_QPA_PLATFORM:-offscreen}"
export XDG_RUNTIME_DIR="${XDG_RUNTIME_DIR:-/tmp/runtime-root}"
mkdir -p "$XDG_RUNTIME_DIR"
"$RUNNER" -import "$STAGE" \
    -input apps/glass-ui/tests/tst_button1097.qml
