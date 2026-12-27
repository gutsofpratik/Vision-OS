#!/bin/sh
# GlassTooltip harness (batch1082): Theme/GlassPanel/GlassTooltip
# are pure QML, so assemble a throwaway GlassUI module from the
# sources and run qmltestrunner offscreen -- no full build needed.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
runner=$(command -v qmltestrunner || echo /usr/lib/qt6/bin/qmltestrunner)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/GlassUI" "$work/cache"
cp "$here/../qml/Theme.qml" "$here/../qml/GlassPanel.qml" \
   "$here/../qml/GlassTooltip.qml" "$work/GlassUI/"
cat > "$work/GlassUI/qmldir" <<'EOF'
module GlassUI
singleton Theme 1.0 Theme.qml
GlassPanel 1.0 GlassPanel.qml
GlassTooltip 1.0 GlassTooltip.qml
EOF
XDG_CACHE_HOME="$work/cache" QT_QPA_PLATFORM=offscreen \
    "$runner" -import "$work" -input "$here/tst_tooltip1082.qml"
