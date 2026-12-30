#!/bin/sh
# Build + run the burst harness. The BurstPlan rules need only Qt6
# Core; when Qt6 Multimedia dev files are present the backend
# integration cases (missing-device burst, clamp, idle cancel) are
# compiled in too. TMPDIR is honoured for the build directory.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
if pkg-config --exists Qt6Multimedia; then
    moc=$(pkg-config --variable=libexecdir Qt6Core)/moc
    [ -x "$moc" ] || moc=$(command -v moc)
    "$moc" -I"$app/src" -I"$app/../../common" $(pkg-config --cflags Qt6Core Qt6Gui Qt6Qml) \
        "$app/src/backend.h" -o "$work/moc_backend.cpp"
    # shellcheck disable=SC2046
    g++ -std=c++20 -fPIC -Wall -Wextra -DBURST_WITH_BACKEND \
        -I"$app/src" -I"$app/../../common" "$here/burst-test.cpp" "$app/src/backend.cpp" \
        "$work/moc_backend.cpp" \
        $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Qml Qt6Multimedia) \
        -o "$work/burst-test"
else
    echo "Qt6Multimedia dev files not found: BurstPlan rules only" >&2
    # shellcheck disable=SC2046
    g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" -I"$app/../../common" \
        "$here/burst-test.cpp" \
        $(pkg-config --cflags --libs Qt6Core) \
        -o "$work/burst-test"
fi
mkdir -p "$work/data" "$work/config"
XDG_DATA_HOME="$work/data" XDG_CONFIG_HOME="$work/config" \
    QT_QPA_PLATFORM=offscreen "$work/burst-test"
