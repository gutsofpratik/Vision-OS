#!/bin/sh
# Security batch910: Location Services master OFF gate in Weather.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
exec python3 "$here/location-master-test.py"
