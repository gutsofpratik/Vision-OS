#!/bin/sh
# Security batch786 Disks markup harness. Harness NOT VM.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
python3 "$here/disks-markup-test.py"
