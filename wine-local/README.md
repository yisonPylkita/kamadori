# Local Wine 12 core scripts

These are the end-goal runtime scripts used by `../setup.sh` and `../start.sh`. Detailed build notes, verification logs, and research live under `../investigation/`.

## Scripts

| Script | Purpose |
|---|---|
| `build-wine.sh` | Clone Wine `wine-12.0-rc3` into `third_party/wine/`, build x86_64 FreeType 2.15.0, configure `--build=x86_64-apple-darwin --enable-archs=i386,x86_64`, build, and install into `.local/wine-12/`. Supports `--reconfigure` and `JOBS=N`. |
| `extract-game.sh` | Read-only extraction of `~/Downloads/Games/kamadori.rar` into `game/Kamadori/` with the English `patch/` overlay; verifies the archive SHA-256 is unchanged. Supports `--archive`, `--dest`, `--force`. |
| `configure-prefix.sh` | Initialize/update `.wine-kamadori/` (or `$WINEPREFIX`): Japanese locale/codepages, 1280x800 `Kamadori` desktop, UmeFont 670 installation, 15 escaped font replacements, and patched `wow64cpu.dll`. |
| `verify.sh` | Smoke test: locale check, `wine --version`, 32-bit PE execution, Japanese filename round-trip, `cmd /c ver`, registry/font/wow64cpu checks. |
| `run-game.sh` | Launch `age.exe` from `game/Kamadori/` with `LC_ALL=ja_JP.UTF-8 LANG=ja_JP.UTF-8`, `WINEDLLOVERRIDES=mscoree,mshtml=;wow64cpu=n`. Supports `--timeout SECONDS`, `--game-dir DIR`, `--cleanup`. |
| `patch_prefix.py` | Registry patcher called by `configure-prefix.sh`. |
| `build_wow64cpu_rosetta.py` | Builds the patched `wow64cpu.dll` (CodeWeavers CW HACK 20760 / wine-mirror PR #72 Rosetta workaround) into `.local/wine-12/wow64cpu_rosetta.dll`. |
| `fonts/umefont/` | Bundled UmeFont 670 TTFs + `license.html` (metric-compatible MS Gothic/Mincho substitute). |

## Notes

- `build-wine.sh` needs `git make clang bison flex mingw-w64 pkgconf curl tar` and Rosetta 2 on Apple Silicon. Only x86_64 Wine is built: native arm64 Wine 12 cannot run this 32-bit i386 game (see `../investigation/arm64/ARM64.md`).
- Launch environment is required: `LC_ALL=ja_JP.UTF-8 LANG=ja_JP.UTF-8` makes Wine report ACP/OEMCP 932; without it Wine falls back to en-US/1252/437 even though the prefix registry has 932.
- Fonts: the English patch requests full-width `ＭＳ ゴシック`; IPAex was removed from the mapping because it is proportional and caused overflow and a `Begin Game` crash. See `../investigation/e2e/README.md` and `../investigation/research/font-and-newgame-community.md`.
- Generated paths (ignored by git): `.local/wine-12/`, `build/wine-12/`, `third_party/wine/`, `.wine-kamadori/`, `game/`.
- Historical detailed build/launch notes: `../investigation/wine-build-notes.md`.
