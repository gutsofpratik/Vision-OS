#!/bin/sh
# batch822: Installer SearchField static + extracted-JS checks
# (Testing batch819 F1-F8). Harness only -- not VM proof.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
root=$(CDPATH= cd -- "$here/../../.." && pwd)
exec python3 "$here/searchfield-test.py" "$root"
