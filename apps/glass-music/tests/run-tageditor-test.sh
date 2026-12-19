#!/bin/sh
# Build + run the tag-editor harness: ID3v2.2/2.3/2.4, FLAC,
# WAV, Ogg Vorbis/Opus and MP4/M4A rewrites preserving
# everything not edited, new tags on untagged MPEG audio,
# ID3v1 trailer sync, and the refusal paths (fragmented/DRM
# MP4, chained/corrupt Ogg, changed-on-disk).
# Needs Qt6 Core dev files. Honours TMPDIR for the build dir.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
app=$(dirname -- "$here")
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# shellcheck disable=SC2046
g++ -std=c++20 -fPIC -Wall -Wextra -I"$app/src" \
    "$here/tageditor-test.cpp" "$app/src/tageditor.cpp" \
    "$app/src/tracktags.cpp" \
    $(pkg-config --cflags --libs Qt6Core) \
    -o "$work/tageditor-test"
"$work/tageditor-test"
