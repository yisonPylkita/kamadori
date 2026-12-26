# Local Wine 12 core scripts

These are the local Wine 12 runtime scripts used by `../setup.sh --runtime wine` and `../start.sh --runtime wine` (and shared font/registry tooling used by `../crossover/`). CrossOver 26 is the recommended default for performance; see `../crossover/README.md`. Detailed build notes, verification logs, and research live under `../investigation/`.

## Scripts

| Script | Purpose |
|---|---|
| `build-wine.sh` | Clone Wine `wine-12.0-rc3` into `third_party/wine/`, build x86_64 FreeType 2.15.0, configure `--build=x86_64-apple-darwin --enable-archs=i386,x86_64`, build, and install into `.local/wine-12/`. Supports `--reconfigure` and `JOBS=N`. |
| `extract-game.sh` | Read-only extraction of `~/Downloads/Games/kamadori.rar` into `game/Kamadori/` with the English `patch/` overlay; verifies the archive SHA-256 is unchanged. Supports `--archive`, `--dest`, `--force`. |
| `configure-prefix.sh` | Initialize/update `.wine-kamadori/` (or `$WINEPREFIX`): Japanese locale/codepages, removes virtual-desktop keys, writes fullscreen display settings into the game's `SYS4REG.INI` (`VirtualFullScreen=1`, `AspectMode=1`, `VirtualFullScreenType=2`), installs UmeFont 670 with 15 escaped font replacements, and installs patched `wow64cpu.dll`. |
| `verify.sh` | Smoke test: locale check, `wine --version`, 32-bit PE execution, Japanese filename round-trip, `cmd /c ver`, registry/font/wow64cpu checks, and fullscreen display config check. |
| `run-game.sh` | Launch `age.exe` from `game/Kamadori/` with `LC_ALL=ja_JP.UTF-8 LANG=ja_JP.UTF-8`, `WINEDLLOVERRIDES=mscoree,mshtml=;wow64cpu=n`. Supports `--timeout SECONDS`, `--game-dir DIR`, `--cleanup`. |
| `patch_prefix.py` | Registry patcher called by `configure-prefix.sh`. |
| `build_wow64cpu_rosetta.py` | Builds the patched `wow64cpu.dll` (CodeWeavers CW HACK 20760 / wine-mirror PR #72 Rosetta workaround) into `.local/wine-12/wow64cpu_rosetta.dll`. |
| `fonts/umefont/` | Bundled UmeFont 670 TTFs + `license.html` (metric-compatible MS Gothic/Mincho substitute). |

## Notes

- `build-wine.sh` needs `git make clang bison flex mingw-w64 pkgconf curl tar` and Rosetta 2 on Apple Silicon. Only x86_64 Wine is built: native arm64 Wine 12 cannot run this 32-bit i386 game (see `../investigation/arm64/ARM64.md`).
- Performance: local Wine 12 measures ~1.54 CPU cores at 60 fps in world-map gameplay; CrossOver 26.3 measures ~0.87 cores and is preferred on this Mac (`../investigation/research/performance.md`). `patch_prefix.py` is shared by both runtimes; the patched `wow64cpu.dll` is selected via `WINEDLLOVERRIDES=...;wow64cpu=n` in `run-game.sh`/`verify.sh` rather than a registry override.
- Launch environment is required: `LC_ALL=ja_JP.UTF-8 LANG=ja_JP.UTF-8` makes Wine report ACP/OEMCP 932; without it Wine falls back to en-US/1252/437 even though the prefix registry has 932.
- Fonts: the English patch requests full-width `ＭＳ ゴシック`; IPAex was removed from the mapping because it is proportional and caused overflow and a `Begin Game` crash. See `../investigation/e2e/README.md` and `../investigation/research/font-and-newgame-community.md`.
- Fullscreen: no Wine virtual desktop is configured. `patch_prefix.py` writes the game's `SYS4REG.INI` with `ScreenMode=0`, `VirtualFullScreen=1`, `AspectMode=1` (stretch to display), and `VirtualFullScreenType=2` (software scaling). Tested at 1440x900: game fills the display and clicks/keys align. Under Wine, `Resolution` fullscreen does not switch modes (falls back to a 1024x640 borderless window), while fixed-aspect or hardware scaling crops/zooms the image, so keep virtual/stretch/software settings. The game's `Settings` dialog (`age.exe /setting`) edits these values; `configure-prefix.sh` re-applies the working values without touching saves.
- Generated paths (ignored by git): `.local/wine-12/`, `build/wine-12/`, `third_party/wine/`, `.wine-kamadori/`, `game/`.
- Historical detailed build/launch notes: `../investigation/wine-build-notes.md`.
