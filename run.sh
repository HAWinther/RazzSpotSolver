#!/usr/bin/env bash
set -euo pipefail
cd "$(dirname "$0")"
if [ ! -x .venv/bin/python ] || [ ! -x build/razz-engine ] || [ ! -f frontend/dist/index.html ]; then
  echo "Run ./setup.sh first to install dependencies and build Razz Spot Solver." >&2
  exit 1
fi
echo "Razz Spot Solver: http://127.0.0.1:${RAZZ_PORT:-8787} (Ctrl-C to stop)"
exec .venv/bin/python -m uvicorn backend.app:app --host 127.0.0.1 --port "${RAZZ_PORT:-8787}"
