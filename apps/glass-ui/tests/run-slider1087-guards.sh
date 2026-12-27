#!/bin/sh
set -eu
cd "$(dirname "$0")/../../.."
exec python3 apps/glass-ui/tests/slider1087-test.py
