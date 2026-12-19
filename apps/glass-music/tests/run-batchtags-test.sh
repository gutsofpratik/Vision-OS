#!/bin/sh
# Build + run the batch tag-editing harness (src/batchtags.*):
# flagged-field patching across many files, per-file
# refused/skipped/unchanged report (unsupported, read-only,
# protected/playing, duplicate), common/mixed prefill, and
# real ffmpeg .mp3/.flac/.m4a retags when ffmpeg is present.
# Needs Qt6 Core dev files. Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/batchtags-test.cpp" "$app/src/batchtags.cpp" \
    "$app/src/tageditor.cpp" "$app/src/tracktags.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/batchtags-test"
"$work/batchtags-test"
