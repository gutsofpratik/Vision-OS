#!/bin/sh
# Security batch781 Podcasts markup harness. Harness NOT VM.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
python3 "$here/podcasts-markup-test.py"
