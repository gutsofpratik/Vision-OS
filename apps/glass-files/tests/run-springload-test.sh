#!/bin/sh
# Run the spring-loaded-folders harness (arm/open/cancel/replace/
# Trash-refusal/Columns-opener/Space) against qml/SpringLoader.qml.
# Needs qmltestrunner (Qt6 declarative tools). Honours TMPDIR.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
runner=$(command -v qmltestrunner || echo /usr/lib/qt6/bin/qmltestrunner)
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
mkdir -p "$work/cache"
XDG_CACHE_HOME="$work/cache" QT_QPA_PLATFORM=offscreen \
    "$runner" -input "$here/tst_springloader.qml"
