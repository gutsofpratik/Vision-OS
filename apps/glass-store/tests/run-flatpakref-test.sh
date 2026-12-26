#!/bin/sh
# Security batch816 flatpakref verdict harness (python3 only).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec python3 "$here/flatpakref-test.py"
