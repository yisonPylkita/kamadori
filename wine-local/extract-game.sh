#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
export PATH="/opt/homebrew/bin:$PATH"
ARCHIVE="${KAMADORI_ARCHIVE:-$HOME/Downloads/Games/kamadori.rar}"
DEST="${KAMADORI_GAME_DIR:-$REPO_ROOT/game/Kamadori}"
FORCE=0

usage() {
	echo "Usage: $0 [--archive PATH] [--dest DIR] [--force]"
	echo ""
	echo "Extracts the Kamidori Alchemy Meister archive (read-only) with the English"
	echo "patch overlay applied. Default archive: ~/Downloads/Games/kamadori.rar"
	echo "Default destination: game/Kamadori"
}

while [ $# -gt 0 ]; do
	case "$1" in
	--archive)
		ARCHIVE="${2:?missing archive path}"
		shift 2
		;;
	--dest)
		DEST="${2:?missing destination directory}"
		shift 2
		;;
	--force)
		FORCE=1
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

if [ -f "$DEST/age.exe" ] && [ -f "$DEST/agerc.dll" ] && [ "$FORCE" -eq 0 ]; then
	echo "Game already extracted at $DEST (use --force to re-extract)"
	exit 0
fi

if [ ! -f "$ARCHIVE" ]; then
	echo "Game archive not found: $ARCHIVE" >&2
	echo "Pass --archive PATH or set KAMADORI_ARCHIVE." >&2
	exit 1
fi

if ! command -v unar >/dev/null 2>&1; then
	echo "unar is required to extract the RAR archive. Install with: brew install unar" >&2
	exit 1
fi

if ! command -v rsync >/dev/null 2>&1; then
	echo "rsync is required to assemble the game directory." >&2
	exit 1
fi

ARCHIVE_REAL="$(cd "$(dirname "$ARCHIVE")" && pwd)/$(basename "$ARCHIVE")"
HASH_BEFORE="$(shasum -a 256 "$ARCHIVE_REAL" | awk '{print $1}')"
mkdir -p "$(dirname "$DEST")"
TMP_DIR="$(mktemp -d "$(dirname "$DEST")/.extract.XXXXXX")"
cleanup() {
	rm -rf "$TMP_DIR"
}
trap cleanup EXIT

echo "Extracting $(basename "$ARCHIVE_REAL") (read-only) ..."
unar -o "$TMP_DIR" -D -f -nq "$ARCHIVE_REAL" >/dev/null

ARCHIVE_ROOT="$TMP_DIR/[Fuwanovel] Kamidori Alchemy Meister -English-"
if [ ! -d "$ARCHIVE_ROOT" ]; then
	ARCHIVE_ROOT="$(find "$TMP_DIR" -mindepth 1 -maxdepth 1 -type d | head -1)"
fi
if [ ! -d "$ARCHIVE_ROOT" ] || [ ! -d "$ARCHIVE_ROOT/patch" ]; then
	echo "Unexpected archive layout under $TMP_DIR" >&2
	exit 1
fi

STAGE="$TMP_DIR/stage"
mkdir -p "$STAGE"
rsync -a --exclude 'Backup' --exclude 'patch' "$ARCHIVE_ROOT/" "$STAGE/"
rsync -a "$ARCHIVE_ROOT/patch/" "$STAGE/"

if [ ! -f "$STAGE/age.exe" ] || [ ! -f "$STAGE/agerc.dll" ]; then
	echo "Extracted game is missing age.exe or agerc.dll" >&2
	exit 1
fi

rm -rf "$DEST"
mv "$STAGE" "$DEST"

HASH_AFTER="$(shasum -a 256 "$ARCHIVE_REAL" | awk '{print $1}')"
if [ "$HASH_BEFORE" != "$HASH_AFTER" ]; then
	echo "Archive checksum changed during extraction; aborting." >&2
	exit 1
fi

echo "Game extracted to $DEST"
echo "Archive unchanged (SHA-256 $HASH_AFTER)"
echo "age.exe SHA-256: $(shasum -a 256 "$DEST/age.exe" | awk '{print $1}')"
echo "agerc.dll SHA-256: $(shasum -a 256 "$DEST/agerc.dll" | awk '{print $1}')"
