#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
RUNTIME="${KAMADORI_RUNTIME:-auto}"
ARGS=()
BOTTLE_NAME="${KAMADORI_CX_BOTTLE:-Kamadori}"
CX_BOTTLE_DIR="$HOME/Library/Application Support/CrossOver/Bottles/$BOTTLE_NAME"

usage() {
	echo "Usage: $0 [--runtime auto|crossover|wine] [--timeout SECONDS] [--cleanup]"
	echo ""
	echo "Launches Kamidori Alchemy Meister."
	echo "  --runtime auto       CrossOver bottle if configured, otherwise local Wine 12"
	echo "  --runtime crossover  CrossOver 26 bottle (recommended: ~0.87 cores at 60 fps)"
	echo "  --runtime wine       Local Wine 12 + WoW64 under Rosetta 2"
	echo "  --timeout SECONDS    Stop the game and its prefix after SECONDS"
	echo "  --cleanup            Stop all Wine processes for the selected runtime and exit"
	echo ""
	echo "Run ./setup.sh first if the runtime, prefix, or game is missing."
}

while [ $# -gt 0 ]; do
	case "$1" in
	--runtime)
		RUNTIME="${2:?missing runtime}"
		shift 2
		;;
	-h | --help)
		usage
		exit 0
		;;
	*)
		ARGS+=("$1")
		shift
		;;
	esac
done

case "$RUNTIME" in
auto)
	if [ -d "/Applications/CrossOver.app" ] && [ -f "$CX_BOTTLE_DIR/system.reg" ]; then
		RUNTIME="crossover"
	elif [ -x "$REPO_ROOT/.local/wine-12/bin/wine" ] && [ -f "$REPO_ROOT/.wine-kamadori/system.reg" ]; then
		RUNTIME="wine"
	elif [ -d "/Applications/CrossOver.app" ]; then
		RUNTIME="crossover"
	else
		RUNTIME="wine"
	fi
	;;
crossover | wine) ;;
*)
	echo "Unknown runtime '$RUNTIME' (expected auto, crossover, or wine)" >&2
	exit 2
	;;
esac

if [ "$RUNTIME" = "crossover" ]; then
	if [ ! -f "$CX_BOTTLE_DIR/system.reg" ]; then
		echo "CrossOver bottle '$BOTTLE_NAME' is not configured. Run ./setup.sh first." >&2
		exit 1
	fi
	if [ "${#ARGS[@]}" -gt 0 ]; then
		exec "$REPO_ROOT/crossover/run-game.sh" "${ARGS[@]}"
	fi
	exec "$REPO_ROOT/crossover/run-game.sh"
fi

if [ ! -x "$REPO_ROOT/.local/wine-12/bin/wine" ] || [ ! -f "$REPO_ROOT/.wine-kamadori/system.reg" ] || [ ! -f "$REPO_ROOT/game/Kamadori/age.exe" ]; then
	echo "Local Wine setup is not complete. Run ./setup.sh --runtime wine first." >&2
	exit 1
fi

if [ "${#ARGS[@]}" -gt 0 ]; then
	exec "$REPO_ROOT/wine-local/run-game.sh" "${ARGS[@]}"
fi
exec "$REPO_ROOT/wine-local/run-game.sh"
