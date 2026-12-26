#!/bin/sh
# Security batch756: Music file-tag / ICY radio text must
# render PlainText (markup/img must not fetch). Static audit;
# needs only python3.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
python3 "$here/music-markup-test.py"
