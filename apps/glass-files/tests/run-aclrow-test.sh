#!/bin/sh
# AclRow grammar harness (Testing batch769 F1-F10).
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec python3 "$here/aclrow-test.py"
