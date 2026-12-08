#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
if [ -n "${RAZZ_NODE_BIN:-}" ]; then export PATH="$RAZZ_NODE_BIN:$PATH"; fi
for tool in cmake python3 node npm; do
  if ! command -v "$tool" >/dev/null; then
    echo "Missing $tool. Install CMake, Python 3.11+, and Node 22.14+ before setup." >&2
    exit 1
  fi
done
python3 -m venv .venv
.venv/bin/python -m pip install -r requirements.lock.txt
if [ "$(uname -s)" = Darwin ] && [ -z "${CXX:-}" ]; then export CXX=/usr/bin/clang++; fi
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DRAZZ_FLOAT32="${RAZZ_FLOAT32:-ON}"
cmake --build build -j2
(cd frontend && npm ci --no-audit --no-fund && npm run build)
.venv/bin/python -m pytest tests -q
echo "Ready. Run ./run.sh and open http://127.0.0.1:8787"
