#!/bin/sh
# TagDots guard (batch712): static host wiring + node-run pure JS.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
python3 "$here/tagdots-test.py"
