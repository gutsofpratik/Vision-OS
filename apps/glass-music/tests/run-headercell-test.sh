#!/bin/sh
# HeaderCell sort-logic harness (batch787). Needs qml (Qt6).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec python3 "$here/headercell-test.py"
