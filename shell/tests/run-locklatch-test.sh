#!/bin/sh
# batch438: lock-surface configure latch harness. Compiles the
# real locksurfaces.cpp WITHOUT GLASS_HAVE_LAYER_SHELL, so
# configure() cannot succeed and must leave _glassConfigured
# unset (retry / SurfaceHost fallback stays possible).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
shell=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" -I"$shell/src" "$shell/src/locksurfaces.h" \
    -o "$work/moc_locksurfaces.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra \
    -I"$shell/src" \
    "$here/locklatch-test.cpp" \
    "$shell/src/locksurfaces.cpp" \
    "$work/moc_locksurfaces.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Quick) \
    -o "$work/locklatch-test"
QT_QPA_PLATFORM=offscreen "$work/locklatch-test"
