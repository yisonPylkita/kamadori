#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"

if [ "${1:-}" = "-h" ] || [ "${1:-}" = "--help" ]; then
	echo "Usage: $0 [--timeout SECONDS] [--cleanup]"
	echo ""
	echo "Launches Kamidori Alchemy Meister with the local Wine 12 build."
	echo "Run ./setup.sh first if Wine, the prefix, or the game is missing."
	echo ""
	echo "  --timeout SECONDS  Stop the game and prefix after SECONDS"
	echo "  --cleanup          Stop all Wine processes in the Kamadori prefix and exit"
	exit 0
fi

if [ ! -x "$REPO_ROOT/.local/wine-12/bin/wine" ] || [ ! -f "$REPO_ROOT/.wine-kamadori/system.reg" ] || [ ! -f "$REPO_ROOT/game/Kamadori/age.exe" ]; then
	echo "Setup is not complete. Run ./setup.sh first." >&2
	exit 1
fi

exec "$REPO_ROOT/wine-local/run-game.sh" "$@"
