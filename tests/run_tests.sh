#!/usr/bin/env bash
# Host tests that need no FM-1 hardware: the host simulator's script expects and the browser-engine
# fidelity check (node). Uses fm1-base's own build.py, as the release workflow does.
set -euo pipefail
cd "$(dirname "$0")/.."
PY=python3
[ -x base/.venv/bin/python ] && PY=base/.venv/bin/python
if "$PY" -c 'import PIL' 2>/dev/null; then
    "$PY" base/tools/build.py app --host > /dev/null
    app/build/host/oxo_host app/tests/basic.txt app/build/host
else
    echo "skip: host sim (Pillow not installed; run base/tools/setup_toolchain.sh)"
fi
if command -v node >/dev/null; then
    ./app/tests/verify.sh
else
    echo "skip: browser-engine fidelity check (node not installed)"
fi
echo "ALL TESTS PASSED"
