#!/bin/sh
set -e
cd "$(dirname "$0")/../../.."
python3 apps/glass-mirror/tests/mirror-batch992-test.py
python3 apps/glass-mirror/tests/mirror-test.py
