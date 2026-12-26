#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
WINE_DIR="$REPO_ROOT/.local/wine-12"
WINE="$WINE_DIR/bin/wine"
WINESERVER="$WINE_DIR/bin/wineserver"
export WINEPREFIX="${WINEPREFIX:-$REPO_ROOT/.wine-kamadori}"
export WINEDEBUG="${WINEDEBUG:--all}"
export WINEDLLOVERRIDES="${WINEDLLOVERRIDES:-mscoree,mshtml=;wow64cpu=n}"
export LC_ALL=ja_JP.UTF-8
export LANG=ja_JP.UTF-8
export LC_MESSAGES=ja_JP.UTF-8
TMP_DIR="$(mktemp -d "${TMPDIR:-/tmp}/kamadori-verify.XXXXXX")"
trap 'rm -rf "$TMP_DIR"' EXIT

if [ ! -x "$WINE" ]; then
	echo "Wine is not built at $WINE. Run wine-local/build-wine.sh first." >&2
	exit 1
fi

if [ ! -f "$WINEPREFIX/system.reg" ]; then
	echo "Prefix $WINEPREFIX is not initialized. Run wine-local/configure-prefix.sh first." >&2
	exit 1
fi

export PATH="/opt/homebrew/bin:/opt/homebrew/opt/bison/bin:$PATH"

echo "== locale =="
locale -a >"$TMP_DIR/locales.txt"
if grep -qx 'ja_JP.UTF-8' "$TMP_DIR/locales.txt"; then
	LC_ALL=ja_JP.UTF-8 locale charmap
else
	echo "Warning: ja_JP.UTF-8 locale not available on this Mac" >&2
fi

echo "== wine --version =="
"$WINE" --version

echo "== file arch of wine loader =="
file "$WINE"

cat >"$TMP_DIR/hello32.c" <<'EOF'
#include <stdio.h>
#include <windows.h>

int main(void)
{
    BOOL wow = FALSE;
    HANDLE h;
    DWORD written = 0;
    IsWow64Process(GetCurrentProcess(), &wow);
    printf("hello32: sizeof(void*)=%u wow64=%d acp=%u oemcp=%u lcid=%04lx\n",
           (unsigned)sizeof(void *), (int)wow, GetACP(), GetOEMCP(),
           (unsigned long)GetUserDefaultLCID());
    h = CreateFileW(L"テスト_日本語.txt", GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE)
        return 2;
    if (!WriteFile(h, "ok", 2, &written, NULL) || written != 2)
        return 3;
    CloseHandle(h);
    return (sizeof(void *) == 4 && wow && GetACP() == 932 && GetOEMCP() == 932) ? 0 : 1;
}
EOF

i686-w64-mingw32-gcc -O2 -static -o "$TMP_DIR/hello32.exe" "$TMP_DIR/hello32.c"
echo "== compiled test PE =="
file "$TMP_DIR/hello32.exe"

echo "== 32-bit PE execution =="
(
	cd "$TMP_DIR"
	"$WINE" hello32.exe
)
test -f "$TMP_DIR/テスト_日本語.txt"
echo "non-ASCII filename round-trip OK"

echo "== cmd /c ver =="
"$WINE" cmd /c ver

echo "== prefix registry checks =="
grep -E '^"(ACP|OEMCP|MACCP)"="(932|10001)"' "$WINEPREFIX/system.reg" | sort -u
grep -E '^"Locale"="00000411"' "$WINEPREFIX/user.reg" | head -1
grep -E '^"MS Gothic"="Ume Gothic"' "$WINEPREFIX/user.reg" | head -1
grep -E '^"MS Mincho"="Ume Mincho"' "$WINEPREFIX/user.reg" | head -1
if grep -qE '^\[Software\\\\Wine\\\\(AppDefaults\\\\age\.exe\\\\Explorer|Explorer\\\\Desktops)\]( [0-9]+)?$' "$WINEPREFIX/user.reg"; then
	echo "Unexpected virtual desktop configuration still present" >&2
	exit 1
fi
GAME_CONFIG="$(find "$WINEPREFIX/drive_c/users" -path '*/Eushully/*/SYS4REG.INI' -print -quit 2>/dev/null || true)"
if [ -z "$GAME_CONFIG" ] || [ ! -f "$GAME_CONFIG" ]; then
	echo "Game display config SYS4REG.INI not found" >&2
	exit 1
fi
grep -qE '^VirtualFullScreen=1[[:space:]]*$' "$GAME_CONFIG"
grep -qE '^AspectMode=1[[:space:]]*$' "$GAME_CONFIG"
grep -qE '^VirtualFullScreenType=2[[:space:]]*$' "$GAME_CONFIG"
echo "Fullscreen virtual display config OK"

echo "== UmeFont and patched wow64cpu checks =="
for f in ume-tgo4.ttf ume-pgo4.ttf ume-ugo4.ttf ume-tmo3.ttf ume-pmo3.ttf; do
	test -f "$WINEPREFIX/drive_c/windows/Fonts/$f"
done
PREFIX_WOW64CPU="$WINEPREFIX/drive_c/windows/system32/wow64cpu.dll"
BUILT_WOW64CPU="$WINE_DIR/wow64cpu_rosetta.dll"
test -f "$PREFIX_WOW64CPU"
test -f "$BUILT_WOW64CPU"
cmp -s "$PREFIX_WOW64CPU" "$BUILT_WOW64CPU"
echo "UmeFont 670 and patched wow64cpu present"

"$WINESERVER" -w >/dev/null 2>&1 || true
echo "== verify OK =="
