#!/bin/sh
# Build + run the batch1200 Podcasts store-private harness
# against the real PodcastsBackend. Needs Qt6 Core/Gui/Network
# dev files (pkg-config) and moc. Temp XDG_DATA_HOME: no user
# data touched. timeout bounds any pre-fix FIFO block.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
moc=$(command -v moc || echo /usr/lib/qt6/libexec/moc)
"$moc" "$app/src/backend.h" -o "$work/moc_backend.cpp"
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/storeprivate-batch1200-test.cpp" \
    "$app/src/backend.cpp" "$work/moc_backend.cpp" \
    $(pkg-config --cflags --libs Qt6Core Qt6Gui Qt6Network) \
    -o "$work/storeprivate-batch1200-test"
XDG_DATA_HOME="$work/data" timeout 30 \
    "$work/storeprivate-batch1200-test"
