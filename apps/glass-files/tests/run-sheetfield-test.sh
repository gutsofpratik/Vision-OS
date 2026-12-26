#!/bin/sh
# SheetField batch742 static wiring guard (Testing batch739
# F1-F10). No build needed; harness only, not VM proof.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec python3 "$here/sheetfield-test.py"
