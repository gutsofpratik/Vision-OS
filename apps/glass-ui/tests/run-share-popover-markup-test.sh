#!/bin/sh
# Security batch811: share-popover plain-text contract.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
python3 "$here/share-popover-markup-test.py"
