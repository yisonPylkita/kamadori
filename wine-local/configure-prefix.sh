#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WINE_DIR="$REPO_ROOT/.local/wine-12"
WINE="$WINE_DIR/bin/wine"
WINESERVER="$WINE_DIR/bin/wineserver"
export WINEPREFIX="${WINEPREFIX:-$REPO_ROOT/.wine-kamadori}"
LOG_DIR="$REPO_ROOT/build/wine-12"
FONT_SRC="$REPO_ROOT/wine-local/fonts/umefont"
WOW64CPU_BUILDER="$REPO_ROOT/wine-local/build_wow64cpu_rosetta.py"
WOW64CPU_SRC="$REPO_ROOT/third_party/wine/dlls/wow64cpu/cpu.c"
WOW64CPU_BUILT="$WINE_DIR/wow64cpu_rosetta.dll"
WOW64CPU_DST="$WINEPREFIX/drive_c/windows/system32/wow64cpu.dll"
export PATH="/opt/homebrew/bin:/opt/homebrew/opt/bison/bin:$PATH"

if [ ! -x "$WINE" ]; then
	echo "Wine is not built at $WINE. Run wine-local/build-wine.sh first." >&2
	exit 1
fi

mkdir -p "$LOG_DIR"
export WINEDLLOVERRIDES="${WINEDLLOVERRIDES:-mscoree,mshtml=}"

if [ ! -f "$WINEPREFIX/system.reg" ]; then
	echo "Initializing Wine prefix at $WINEPREFIX"
else
	echo "Updating Wine prefix at $WINEPREFIX"
fi
WINEDEBUG=-all "$WINE" wineboot -u >"$LOG_DIR/prefix-wineboot.log" 2>&1 || true
"$WINESERVER" -w >/dev/null 2>&1 || true
"$WINESERVER" -k >/dev/null 2>&1 || true
"$WINESERVER" -w >/dev/null 2>&1 || true
WINEDEBUG=-all "$WINE" cmd /c exit >>"$LOG_DIR/prefix-wineboot.log" 2>&1 || true
"$WINESERVER" -w >/dev/null 2>&1 || true
"$WINESERVER" -k >/dev/null 2>&1 || true
"$WINESERVER" -w >/dev/null 2>&1 || true

FONT_DIR="$WINEPREFIX/drive_c/windows/Fonts"
mkdir -p "$FONT_DIR"

for f in ume-tgo4.ttf ume-pgo4.ttf ume-ugo4.ttf ume-tmo3.ttf ume-pmo3.ttf; do
	if [ ! -f "$FONT_SRC/$f" ]; then
		echo "Missing bundled UmeFont file: $FONT_SRC/$f" >&2
		exit 1
	fi
	cp -f "$FONT_SRC/$f" "$FONT_DIR/$f"
done
echo "UmeFont 670 installed in $FONT_DIR"

python3 "$REPO_ROOT/wine-local/patch_prefix.py" "$WINEPREFIX"

if [ ! -f "$WOW64CPU_BUILT" ] || [ "$WOW64CPU_BUILDER" -nt "$WOW64CPU_BUILT" ] || [ "$WOW64CPU_SRC" -nt "$WOW64CPU_BUILT" ]; then
	echo "Building patched wow64cpu.dll (Rosetta workaround)"
	if ! python3 "$WOW64CPU_BUILDER" >"$LOG_DIR/wow64cpu-build.log" 2>&1; then
		tail -30 "$LOG_DIR/wow64cpu-build.log" >&2
		echo "Failed to build patched wow64cpu.dll" >&2
		exit 1
	fi
fi

mkdir -p "$(dirname "$WOW64CPU_DST")"
cp -f "$WOW64CPU_BUILT" "$WOW64CPU_DST"
echo "Patched wow64cpu.dll installed in $WOW64CPU_DST"

echo "Prefix configured: $WINEPREFIX"
echo "  Japanese locale: ja-JP, ACP/OEMCP 932"
echo "  Fonts: UmeFont 670 with 15 English/full-width/Meiryo replacements"
echo "  Display: native fullscreen via VirtualFullScreen=1, AspectMode=1, VirtualFullScreenType=2"
echo "  Rosetta/WoW64: patched wow64cpu.dll (run with WINEDLLOVERRIDES including wow64cpu=n)"
