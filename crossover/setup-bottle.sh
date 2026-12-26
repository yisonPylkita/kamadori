#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
CO="/Applications/CrossOver.app/Contents/SharedSupport/CrossOver"
CXBOTTLE="$CO/bin/cxbottle"
CXWINE="$CO/CrossOver-Hosted Application/wine"
CXWINESERVER="$CO/CrossOver-Hosted Application/wineserver"
BOTTLE_NAME="${KAMADORI_CX_BOTTLE:-Kamadori}"
BOTTLE_DIR="$HOME/Library/Application Support/CrossOver/Bottles/$BOTTLE_NAME"
FONT_SRC="$REPO_ROOT/wine-local/fonts/umefont"
GAME_DIR_NAME="神採りアルケミーマイスター"

if [ ! -d "/Applications/CrossOver.app" ] || [ ! -x "$CXBOTTLE" ]; then
	echo "CrossOver is not installed. Install it with:" >&2
	echo "  brew install --cask crossover" >&2
	echo "Then sign in/activate CrossOver and rerun this script." >&2
	exit 1
fi

if [ ! -f "$REPO_ROOT/game/Kamadori/age.exe" ] || [ ! -f "$REPO_ROOT/game/Kamadori/agerc.dll" ]; then
	echo "Game files not found in $REPO_ROOT/game/Kamadori. Run wine-local/extract-game.sh first." >&2
	exit 1
fi

if [ ! -f "$BOTTLE_DIR/system.reg" ]; then
	echo "Creating CrossOver bottle '$BOTTLE_NAME' (Windows 10 64-bit)"
	"$CXBOTTLE" --bottle "$BOTTLE_NAME" --create --template win10_64 --description "Kamidori Alchemy Meister"
fi

WINEPREFIX="$BOTTLE_DIR" "$CXWINESERVER" -k >/dev/null 2>&1 || true
WINEPREFIX="$BOTTLE_DIR" "$CXWINESERVER" -w >/dev/null 2>&1 || true

FONT_DIR="$BOTTLE_DIR/drive_c/windows/Fonts"
mkdir -p "$FONT_DIR"
for f in ume-tgo4.ttf ume-pgo4.ttf ume-ugo4.ttf ume-tmo3.ttf ume-pmo3.ttf; do
	if [ ! -f "$FONT_SRC/$f" ]; then
		echo "Missing bundled UmeFont file: $FONT_SRC/$f" >&2
		exit 1
	fi
	cp -f "$FONT_SRC/$f" "$FONT_DIR/$f"
done

python3 "$REPO_ROOT/wine-local/patch_prefix.py" "$BOTTLE_DIR"

SRC_SAVE="$(find "$REPO_ROOT/.wine-kamadori/drive_c/users" -type d -path "*/Eushully/$GAME_DIR_NAME/SAVE" 2>/dev/null | head -1 || true)"
TARGET_SAVE="$BOTTLE_DIR/drive_c/users/crossover/AppData/Local/Eushully/$GAME_DIR_NAME/SAVE"
if [ -n "$SRC_SAVE" ] && [ -d "$SRC_SAVE" ]; then
	mkdir -p "$TARGET_SAVE"
	rsync -au "$SRC_SAVE/" "$TARGET_SAVE/"
	echo "Synchronized saves from local Wine 12 prefix (original saves left untouched)"
fi

export LC_ALL=ja_JP.UTF-8 LANG=ja_JP.UTF-8 LC_MESSAGES=ja_JP.UTF-8
"$CXWINE" --bottle "$BOTTLE_NAME" cmd /c ver >/dev/null 2>&1
WINEPREFIX="$BOTTLE_DIR" "$CXWINESERVER" -k >/dev/null 2>&1 || true

echo "CrossOver bottle configured: $BOTTLE_DIR"
echo "  Display: native fullscreen via VirtualFullScreen=1, AspectMode=1, VirtualFullScreenType=2"
echo "  Fonts: UmeFont 670 with 15 English/full-width/Meiryo replacements"
echo "  Launch with: ./start.sh --runtime crossover"
