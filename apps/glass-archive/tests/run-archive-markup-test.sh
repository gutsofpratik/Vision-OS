#!/bin/sh
# Security batch761 archive markup audit (static; see the .py).
set -eu
exec python3 "$(dirname "$0")/archive-markup-test.py"
