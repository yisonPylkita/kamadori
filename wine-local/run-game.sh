#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WINE_DIR="$REPO_ROOT/.local/wine-12"
WINE="$WINE_DIR/bin/wine"
WINESERVER="$WINE_DIR/bin/wineserver"
export WINEPREFIX="${WINEPREFIX:-$REPO_ROOT/.wine-kamadori}"
export WINEDLLOVERRIDES="${WINEDLLOVERRIDES:-mscoree,mshtml=;wow64cpu=n}"
GAME_DIR="${GAME_DIR:-$REPO_ROOT/game/Kamadori}"
TIMEOUT=0
CLEANUP=0

usage() {
	echo "Usage: $0 [--timeout SECONDS] [--game-dir DIR] [--cleanup]"
	echo ""
	echo "  --timeout SECONDS  Stop the Wine prefix after SECONDS (exit 124)"
	echo "  --game-dir DIR     Game directory containing age.exe (default: game/Kamadori)"
	echo "  --cleanup          Stop all Wine processes in the prefix and exit"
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

cleanup_prefix() {
	"$WINESERVER" -k >/dev/null 2>&1 || true
	"$WINESERVER" -w >/dev/null 2>&1 || true
}

if [ "$CLEANUP" -eq 1 ]; then
	cleanup_prefix
	echo "Stopped Wine processes in $WINEPREFIX"
	exit 0
fi

if [ ! -x "$WINE" ]; then
	echo "Wine is not built at $WINE. Run wine-local/build-wine.sh first." >&2
	exit 1
fi

if [ ! -f "$WINEPREFIX/system.reg" ]; then
	echo "Prefix $WINEPREFIX is not initialized. Run wine-local/configure-prefix.sh first." >&2
	exit 1
fi

if [ ! -f "$GAME_DIR/age.exe" ] || [ ! -f "$GAME_DIR/agerc.dll" ]; then
	echo "Game files age.exe/agerc.dll not found in $GAME_DIR" >&2
	exit 1
fi

export LC_ALL=ja_JP.UTF-8
export LANG=ja_JP.UTF-8
export LC_MESSAGES=ja_JP.UTF-8

cd "$GAME_DIR"

if [ "$TIMEOUT" -gt 0 ]; then
	MARKER="$(mktemp "${TMPDIR:-/tmp}/kamadori-run.XXXXXX")"
	rm -f "$MARKER"
	"$WINE" age.exe &
	WINE_PID=$!
	(
		sleep "$TIMEOUT"
		if kill -0 "$WINE_PID" 2>/dev/null; then
			: >"$MARKER"
			echo "run-game: timeout ${TIMEOUT}s reached, stopping Wine prefix" >&2
			"$WINESERVER" -k >/dev/null 2>&1 || true
		fi
	) &
	WATCHDOG_PID=$!
	RC=0
	wait "$WINE_PID" || RC=$?
	kill "$WATCHDOG_PID" >/dev/null 2>&1 || true
	wait "$WATCHDOG_PID" >/dev/null 2>&1 || true
	cleanup_prefix
	if [ -f "$MARKER" ]; then
		rm -f "$MARKER"
		exit 124
	fi
	rm -f "$MARKER"
	exit "$RC"
fi

RC=0
"$WINE" age.exe || RC=$?
"$WINESERVER" -w >/dev/null 2>&1 || true
exit "$RC"
