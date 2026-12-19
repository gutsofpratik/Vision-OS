#!/bin/sh
# Liquid Glass screenshot proof: render liquid-glass-proof.qml
# (real GlassPanel/Theme/NotificationCard from ../qml, labelled
# lookalikes for Dock/menu-bar/CC/Search/Launcher/Widgets/Lock)
# over a saturated backdrop in dark, light and Reduce
# Transparency, offscreen with software rendering. Theme is a
# singleton, so each variant is a separate qml run grabbing one
# PNG. Output filenames are fresh per run (timestamp + pid) --
# never overwrite a proof image a reviewer may have cached.
#
# Usage: sh shell/tests/run-liquid-glass-proof.sh [output-dir]
#   output-dir defaults to <repo>/screenshots (scripts/screenshots.sh
#   convention). QML_BIN overrides the qml tool lookup.
# Needs Qt6 Quick (qml tool + QtQuick/Window modules); no build of
# glass-shell and no compositor. This proves the QML material
# only, not KWin refraction or layer-shell placement.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
shell=$(dirname -- "$here")
root=$(dirname -- "$shell")
outdir=${1:-"$root/screenshots"}
mkdir -p "$outdir"
# Resolve to an absolute path: the qml runs use a throwaway HOME
# and must not depend on the caller's cwd for --out.
outdir=$(CDPATH= cd -- "$outdir" && pwd)

qml_bin=${QML_BIN:-}
if [ -z "$qml_bin" ]; then
    for cand in qml6 qml /usr/lib/qt6/bin/qml \
                /usr/libexec/qt6/qml /usr/lib/qt6/libexec/qml; do
        if command -v "$cand" >/dev/null 2>&1; then
            qml_bin=$cand
            break
        fi
    done
fi
if [ -z "$qml_bin" ]; then
    echo "run-liquid-glass-proof: no Qt6 qml tool found" \
         "(set QML_BIN=/path/to/qml)" >&2
    exit 1
fi

work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/GlassShell" "$work/home"
# Import root carrying ONLY the material files the proof uses,
# copied fresh from ../qml so the proof always renders the
# current sources (including uncommitted material edits) without
# building glass-shell or pulling in its C++ backends
# (System/FocusedApp/... are not instantiated by the proof).
for f in Theme ShellState GlassPanel GlassEdge NotificationCard \
         PillButton SystemIcon; do
    cp "$shell/qml/$f.qml" "$work/GlassShell/$f.qml"
done
cat > "$work/GlassShell/qmldir" <<'EOF'
module GlassShell
singleton Theme 1.0 Theme.qml
singleton ShellState 1.0 ShellState.qml
GlassPanel 1.0 GlassPanel.qml
GlassEdge 1.0 GlassEdge.qml
NotificationCard 1.0 NotificationCard.qml
PillButton 1.0 PillButton.qml
SystemIcon 1.0 SystemIcon.qml
EOF

stamp=$(date +%Y%m%d-%H%M%S)-$$
for variant in dark light reduce-transparency; do
    out="$outdir/liquid-glass-proof-$stamp-$variant.png"
    HOME="$work/home" XDG_CONFIG_HOME="$work/home/.config" \
    XDG_DATA_HOME="$work/home/.local/share" \
    QT_QPA_PLATFORM=offscreen QSG_RHI_BACKEND=software \
        timeout 30 "$qml_bin" -I "$work" \
            "$here/liquid-glass-proof.qml" -- \
            "--variant=$variant" "--out=$out"
    if [ ! -s "$out" ]; then
        echo "run-liquid-glass-proof: $variant produced no image" >&2
        exit 1
    fi
    echo "$variant: $out"
done
echo "LIQUID GLASS PROOF SAVED (dark, light, reduce-transparency)"
