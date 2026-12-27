#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
REPO_SAVE="$REPO_ROOT/saves"
BOTTLE_NAME="${KAMADORI_CX_BOTTLE:-Kamadori}"
BOTTLE_SAVE="$HOME/Library/Application Support/CrossOver/Bottles/$BOTTLE_NAME/drive_c/users/crossover/AppData/Local/Eushully/神採りアルケミーマイスター/SAVE"
LEGACY_SAVE="$(find "$REPO_ROOT/.wine-kamadori/drive_c/users" -type d -path "*/Eushully/神採りアルケミーマイスター/SAVE" 2>/dev/null | head -1 || true)"

usage() {
	echo "Usage: $0 [backup|restore|status]"
	echo "  backup   copy newer saves from the active CrossOver bottle into saves/"
	echo "  restore  copy saves/ into the active CrossOver bottle"
	echo "  status   show the active location, repo location and differences"
}

status() {
	echo "Repo saves:    $REPO_SAVE ($(find "$REPO_SAVE" -maxdepth 1 -type f ! -name '*.md' ! -name '*.sh' | wc -l | tr -d ' ') save files)"
	echo "CrossOver:     $BOTTLE_SAVE"
	if [ -d "$BOTTLE_SAVE" ]; then
		echo "               $(find "$BOTTLE_SAVE" -maxdepth 1 -type f | wc -l | tr -d ' ') files"
	else
		echo "               (missing - is the Kamadori bottle set up?)"
	fi
	if [ -n "$LEGACY_SAVE" ] && [ -d "$LEGACY_SAVE" ]; then
		echo "Legacy Wine:   $LEGACY_SAVE (older copy, not modified by this script)"
	fi
	if [ -d "$BOTTLE_SAVE" ]; then
		local diffs
		diffs="$(diff -rq "$REPO_SAVE" "$BOTTLE_SAVE" 2>/dev/null | grep -v -E 'README\.md|sync\.sh' || true)"
		if [ -n "$diffs" ]; then
			echo "Differences:"
			echo "$diffs"
		else
			echo "Differences: none"
		fi
	fi
}

case "${1:-status}" in
backup)
	if [ ! -d "$BOTTLE_SAVE" ]; then
		echo "CrossOver bottle saves not found: $BOTTLE_SAVE" >&2
		exit 1
	fi
	rsync -au --exclude 'README.md' --exclude 'sync.sh' "$BOTTLE_SAVE/" "$REPO_SAVE/"
	echo "Backed up newer saves from $BOTTLE_SAVE to $REPO_SAVE"
	;;
restore)
	if [ ! -d "$REPO_SAVE" ]; then
		echo "Repository saves not found: $REPO_SAVE" >&2
		exit 1
	fi
	mkdir -p "$BOTTLE_SAVE"
	rsync -au --exclude 'README.md' --exclude 'sync.sh' "$REPO_SAVE/" "$BOTTLE_SAVE/"
	echo "Restored saves from $REPO_SAVE to $BOTTLE_SAVE"
	;;
status)
	status
	;;
-h|--help|help)
	usage
	;;
*)
	usage >&2
	exit 2
	;;
esac
