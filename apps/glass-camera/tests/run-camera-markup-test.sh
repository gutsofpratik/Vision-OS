#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/../../.."
python3 apps/glass-camera/tests/camera-markup-test.py
