#!/bin/sh
# Security batch1020: Microphone master OFF gate in Translate.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec python3 "$here/microphone-master-test.py"
