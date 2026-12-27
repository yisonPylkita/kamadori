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
python3 "$REPO_ROOT/crossover/patch-bottle-env.py" "$BOTTLE_DIR/cxbottle.conf"

REPO_SAVE="$REPO_ROOT/saves"
SRC_SAVE=""
if [ -d "$REPO_SAVE" ] && [ -n "$(find "$REPO_SAVE" -maxdepth 1 -type f ! -name 'README.md' ! -name 'sync.sh' 2>/dev/null | head -1)" ]; then
	SRC_SAVE="$REPO_SAVE"
else
	SRC_SAVE="$(find "$REPO_ROOT/.wine-kamadori/drive_c/users" -type d -path "*/Eushully/$GAME_DIR_NAME/SAVE" 2>/dev/null | head -1 || true)"
fi
TARGET_SAVE="$BOTTLE_DIR/drive_c/users/crossover/AppData/Local/Eushully/$GAME_DIR_NAME/SAVE"
if [ -n "$SRC_SAVE" ] && [ -d "$SRC_SAVE" ]; then
	mkdir -p "$TARGET_SAVE"
	rsync -au --exclude 'README.md' --exclude 'sync.sh' "$SRC_SAVE/" "$TARGET_SAVE/"
	echo "Synchronized saves from $SRC_SAVE (other save copies left untouched)"
fi

if [ ! -f "$REPO_ROOT/crossover/launch_hud.exe" ] || [ ! -f "$REPO_ROOT/crossover/kamihud.dll" ] || [ ! -f "$REPO_ROOT/crossover/mklnk.exe" ]; then
	echo "Missing CrossOver helper binaries. Run: ./crossover/hud/build.sh" >&2
	exit 1
fi

export LC_ALL=ja_JP.UTF-8 LANG=ja_JP.UTF-8 LC_MESSAGES=ja_JP.UTF-8
WIN_REPO="Z:${REPO_ROOT//\//\\}"
WIN_GAME="$WIN_REPO\\game\\Kamadori"
WIN_EXE="$WIN_GAME\\age.exe"
WIN_LAUNCHER="$WIN_REPO\\crossover\\launch_hud.exe"
for lnk in 'C:\users\crossover\AppData\Roaming\Microsoft\Windows\Start Menu\Programs\Kamidori Alchemy Meister.lnk' 'C:\users\crossover\Desktop\Kamidori Alchemy Meister.lnk'; do
	"$CXWINE" --bottle "$BOTTLE_NAME" "$WIN_REPO\\crossover\\mklnk.exe" "$WIN_LAUNCHER" "$WIN_GAME" "$lnk" "Kamidori Alchemy Meister" "$WIN_EXE" >/dev/null 2>&1 || true
done
"$CO/bin/cxmenu" --bottle "$BOTTLE_NAME" --sync >/dev/null 2>&1 || true
"$CXWINE" --bottle "$BOTTLE_NAME" cmd /c ver >/dev/null 2>&1
WINEPREFIX="$BOTTLE_DIR" "$CXWINESERVER" -k >/dev/null 2>&1 || true

echo "CrossOver bottle configured: $BOTTLE_DIR"
echo "  Display: native fullscreen via VirtualFullScreen=1, AspectMode=1, VirtualFullScreenType=2"
echo "  Fonts: UmeFont 670 with 15 English/full-width/Meiryo replacements"
echo "  CrossOver Home: 'Kamidori Alchemy Meister' shortcut created (double-click to launch with HUD)"
echo "  HUD hotkeys: F10 or Ctrl+Shift+H toggles FPS / frame time / 1% low / CPU / RAM overlay"
echo "  Launch from CLI with: ./start.sh --runtime crossover"
