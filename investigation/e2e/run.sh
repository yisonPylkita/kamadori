#!/usr/bin/env bash
set -euo pipefail
E2E_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
exec python3 "$E2E_DIR/e2e.py" run-scenario "$@"
