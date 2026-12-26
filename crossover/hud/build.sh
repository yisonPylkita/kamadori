#!/usr/bin/env bash
set -euo pipefail

REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)"
cd "$REPO_ROOT"
command -v i686-w64-mingw32-gcc >/dev/null 2>&1 || {
	echo "i686-w64-mingw32-gcc is required (brew install mingw-w64)" >&2
	exit 1
}
i686-w64-mingw32-gcc -Os -s -municode -static-libgcc -o crossover/mklnk.exe crossover/mklnk.c -lole32 -luuid -lshell32
i686-w64-mingw32-gcc -O2 -Wall -Wextra -shared -o crossover/kamihud.dll crossover/hud/kamihud.c crossover/hud/overlay.c -lpsapi -luuid -lgdi32 -luser32 -static-libgcc
i686-w64-mingw32-gcc -Os -s -municode -mwindows -static-libgcc -o crossover/launch_hud.exe crossover/hud/launch_hud.c
echo "Built crossover/mklnk.exe, crossover/kamihud.dll, crossover/launch_hud.exe"
