#!/bin/sh
# Frontend batch827 SDDM greeter harness (static, not VM proof).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
python3 "$here/greeter-test.py"
