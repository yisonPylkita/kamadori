#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CO="/Applications/CrossOver.app/Contents/SharedSupport/CrossOver"
CXWINE="$CO/CrossOver-Hosted Application/wine"
CXWINESERVER="$CO/CrossOver-Hosted Application/wineserver"
BOTTLE_NAME="${KAMADORI_CX_BOTTLE:-Kamadori}"
BOTTLE_DIR="$HOME/Library/Application Support/CrossOver/Bottles/$BOTTLE_NAME"
GAME_DIR="${GAME_DIR:-$REPO_ROOT/game/Kamadori}"
TIMEOUT=0
CLEANUP=0

usage() {
	echo "Usage: $0 [--timeout SECONDS] [--game-dir DIR] [--cleanup]"
	echo ""
	echo "  --timeout SECONDS  Stop the CrossOver bottle after SECONDS (exit 124)"
	echo "  --game-dir DIR     Game directory containing age.exe (default: game/Kamadori)"
	echo "  --cleanup          Stop all processes in the CrossOver bottle and exit"
}

while [ $# -gt 0 ]; do
	case "$1" in
	--timeout)
		TIMEOUT="${2:?missing seconds}"
		shift 2
		;;
	--game-dir)
		GAME_DIR="${2:?missing directory}"
		shift 2
		;;
	--cleanup)
		CLEANUP=1
		shift
		;;
	-h | --help)
		usage
		exit 0
		;;
	*)
		echo "Unknown option: $1" >&2
		usage >&2
		exit 2
		;;
	esac
done

case "$TIMEOUT" in
'' | *[!0-9]*)
	echo "Invalid timeout: $TIMEOUT" >&2
	exit 2
	;;
esac

cleanup_bottle() {
	WINEPREFIX="$BOTTLE_DIR" "$CXWINESERVER" -k >/dev/null 2>&1 || true
	WINEPREFIX="$BOTTLE_DIR" "$CXWINESERVER" -w >/dev/null 2>&1 || true
}

if [ "$CLEANUP" -eq 1 ]; then
	cleanup_bottle
	echo "Stopped CrossOver bottle processes in $BOTTLE_DIR"
	exit 0
fi

if [ ! -x "$CXWINE" ]; then
	echo "CrossOver is not installed. Run: brew install --cask crossover" >&2
	exit 1
fi

if [ ! -f "$BOTTLE_DIR/system.reg" ]; then
	echo "CrossOver bottle '$BOTTLE_NAME' is not configured. Run ./crossover/setup-bottle.sh first." >&2
	exit 1
fi

if [ ! -f "$GAME_DIR/age.exe" ] || [ ! -f "$GAME_DIR/agerc.dll" ]; then
	echo "Game files age.exe/agerc.dll not found in $GAME_DIR" >&2
	exit 1
fi

export LC_ALL=ja_JP.UTF-8
export LANG=ja_JP.UTF-8
export LC_MESSAGES=ja_JP.UTF-8
export LC_CTYPE=ja_JP.UTF-8
export WINEDLLOVERRIDES="${WINEDLLOVERRIDES:-mscoree,mshtml=}"

cd "$GAME_DIR"
WIN_REPO="Z:${REPO_ROOT//\//\\}"
GAME_CMD=("$CXWINE" --bottle "$BOTTLE_NAME")
if [ -f "$REPO_ROOT/crossover/launch_hud.exe" ] && [ -f "$REPO_ROOT/crossover/kamihud.dll" ]; then
	GAME_CMD+=("$WIN_REPO\\crossover\\launch_hud.exe")
else
	GAME_CMD+=(age.exe)
fi

if [ "$TIMEOUT" -gt 0 ]; then
	MARKER="$(mktemp "${TMPDIR:-/tmp}/kamadori-cx-run.XXXXXX")"
	rm -f "$MARKER"
	"${GAME_CMD[@]}" &
	WINE_PID=$!
	(
		sleep "$TIMEOUT"
		if kill -0 "$WINE_PID" 2>/dev/null; then
			: >"$MARKER"
			echo "run-game: timeout ${TIMEOUT}s reached, stopping CrossOver bottle" >&2
			cleanup_bottle
		fi
	) &
	WATCHDOG_PID=$!
	RC=0
	wait "$WINE_PID" || RC=$?
	kill "$WATCHDOG_PID" >/dev/null 2>&1 || true
	wait "$WATCHDOG_PID" >/dev/null 2>&1 || true
	cleanup_bottle
	if [ -f "$MARKER" ]; then
		rm -f "$MARKER"
		exit 124
	fi
	rm -f "$MARKER"
	exit "$RC"
fi

RC=0
"${GAME_CMD[@]}" || RC=$?
WINEPREFIX="$BOTTLE_DIR" "$CXWINESERVER" -w >/dev/null 2>&1 || true
exit "$RC"
