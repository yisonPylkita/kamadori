#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
WINE_DIR="$REPO_ROOT/.local/wine-12-arm64"
WINE="$WINE_DIR/bin/wine"
WINESERVER="$WINE_DIR/bin/wineserver"
APP="$WINE_DIR/lib/wine/aarch64-unix/wine.app"
TOOLCHAIN_DIR="$REPO_ROOT/build/wine-12-arm64/toolchain/llvm-mingw-20261215-ucrt-macos-universal"
TMP_DIR="$(mktemp -d "${TMPDIR:-/tmp}/kamadori-arm64-verify.XXXXXX")"
export WINEPREFIX="${WINEPREFIX:-$REPO_ROOT/.wine-kamadori-arm64}"
export WINEDLLOVERRIDES="${WINEDLLOVERRIDES:-mscoree,mshtml=}"
trap 'rm -rf "$TMP_DIR"' EXIT

if [ ! -x "$WINE" ]; then
	echo "arm64 Wine is not built at $WINE. Run investigation/arm64/build-wine-arm64.sh first." >&2
	exit 1
fi

export PATH="$TOOLCHAIN_DIR/bin:/opt/homebrew/bin:/opt/homebrew/opt/bison/bin:$PATH"

cat >"$TMP_DIR/hello.c" <<'EOF'
#include <stdio.h>
#include <windows.h>

int main(void)
{
    BOOL wow = FALSE;
    SYSTEM_INFO si;
    IsWow64Process(GetCurrentProcess(), &wow);
    GetNativeSystemInfo(&si);
    printf("hello: ptr=%u wow64=%d native_arch=%u acp=%u\n",
           (unsigned)sizeof(void *), (int)wow, (unsigned)si.wProcessorArchitecture, GetACP());
    return 0;
}
EOF

aarch64-w64-mingw32-clang -O2 -static -o "$TMP_DIR/hello_arm64.exe" "$TMP_DIR/hello.c"
arm64ec-w64-mingw32-clang -O2 -static -o "$TMP_DIR/hello_arm64ec.exe" "$TMP_DIR/hello.c"
x86_64-w64-mingw32-gcc -O2 -static -o "$TMP_DIR/hello_x64.exe" "$TMP_DIR/hello.c"
i686-w64-mingw32-gcc -O2 -static -o "$TMP_DIR/hello_x86.exe" "$TMP_DIR/hello.c"

echo "== wine --version =="
"$WINE" --version

echo "== architectures =="
file "$WINE" "$APP/Contents/MacOS/wine" "$WINE_DIR/lib/wine/aarch64-unix/win32u.so"
file "$WINE_DIR/lib/wine/aarch64-windows/cmd.exe" "$WINE_DIR/lib/wine/aarch64-windows/kernel32.dll" "$WINE_DIR/lib/wine/aarch64-windows/d3d9.dll"
ls "$WINE_DIR/lib/wine/aarch64-windows" | wc -l
ls "$WINE_DIR/lib/wine/aarch64-unix" | wc -l
ls "$WINE_DIR/lib/wine"

echo "== test PE files =="
file "$TMP_DIR"/*.exe

echo "== code signing and host policy =="
codesign -dv --verbose=2 "$APP" 2>&1 | grep -E 'Identifier|Format|Signature|TeamIdentifier|flags' || true
codesign -d --entitlements :- "$APP" 2>/dev/null | tail -2 || true
csrutil status 2>&1 || true
security find-identity -v -p codesigning 2>&1 | tail -1 || true

run_bounded() {
	local secs="$1"
	shift
	"$@" &
	local pid=$!
	(
		sleep "$secs"
		kill -9 "$pid" >/dev/null 2>&1 || true
	) &
	local watchdog=$!
	local rc=0
	wait "$pid" || rc=$?
	kill "$watchdog" >/dev/null 2>&1 || true
	wait "$watchdog" >/dev/null 2>&1 || true
	return "$rc"
}

run_case() {
	local name="$1"
	local secs="$2"
	shift 2
	local out="$TMP_DIR/out.log"
	rm -f "$out"
	local rc=0
	run_bounded "$secs" "$@" >"$out" 2>&1 || rc=$?
	echo "-- $name: rc=$rc"
	if [ -s "$out" ]; then
		sed -n '1,8p' "$out" | sed 's/^/   /'
	fi
	"$WINESERVER" -k >/dev/null 2>&1 || true
	"$WINESERVER" -w >/dev/null 2>&1 || true
	LAST_RC="$rc"
}

echo "== PE execution under $WINEPREFIX =="
run_case "aarch64 hello" 20 "$WINE" "$TMP_DIR/hello_arm64.exe"
ARM64_RC="$LAST_RC"
run_case "arm64ec hello" 20 "$WINE" "$TMP_DIR/hello_arm64ec.exe"
run_case "x86_64 hello" 20 "$WINE" "$TMP_DIR/hello_x64.exe"
run_case "i386 hello" 20 "$WINE" "$TMP_DIR/hello_x86.exe"
run_case "cmd /c ver" 20 "$WINE" cmd /c ver
if [ -f "$REPO_ROOT/game/Kamadori/age.exe" ]; then
	pushd "$REPO_ROOT/game/Kamadori" >/dev/null
	run_case "age.exe" 15 "$WINE" age.exe
	AGE_RC="$LAST_RC"
	popd >/dev/null
else
	AGE_RC="not-run"
fi

echo "== summary =="
echo "aarch64 hello rc=$ARM64_RC; age.exe rc=$AGE_RC; prefix exists: $([ -f "$WINEPREFIX/system.reg" ] && echo yes || echo no)"
if [ "$ARM64_RC" -eq 0 ]; then
	echo "native arm64 PE execution works"
	exit 0
fi
echo "native arm64 PE execution blocked (expected on an unmodified Mac without provisioning profile; see investigation/arm64/ARM64.md)"
exit 1
