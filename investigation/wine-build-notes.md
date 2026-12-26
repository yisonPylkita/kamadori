# Local Wine 12 build for Kamidori Alchemy Meister — detailed build notes

Historical detailed build/verification notes (originally `wine-local/README.md`).
Current end-goal scripts are documented in `../wine-local/README.md`. Wine is
cloned and built from source inside this repo and installed under
`.local/wine-12/`; the game prefix lives in `.wine-kamadori/`. Note: later fixes
replaced the old 1280x800 virtual desktop / IPAex setup described below with
native fullscreen (`VirtualFullScreen=1`, stretch, software scaling) and UmeFont
plus the patched `wow64cpu.dll` (see `../wine-local/README.md`).

Status: **verified locally (2026-12-26)** - `wine-12.0-rc3` builds and installs,
32-bit x86 PE code executes through WoW64 under Rosetta 2, `cmd /c ver` reports
Windows 10.0.19045, Japanese locale/codepages are active, and `age.exe` reaches
its `ARCGameEngine` main window with Direct3D 9 through wined3d/OpenGL.

**Current integrated configuration (updated after E2E + community research):**
- Fonts: bundled **UmeFont 670** (`wine-local/fonts/umefont/`, metric-compatible with
  MS Gothic/Mincho, same approach as Proton) installed into the prefix with **15
  replacements** covering English names, full-width Japanese names (`ＭＳ ゴシック`,
  `ＭＳ 明朝`, ...), and `Meiryo`/`メイリオ`. This fixes both the dialogue text
  overflow and the `Begin Game` font-lookup crash; see `investigation/e2e/README.md` and
  `investigation/research/font-and-newgame-community.md`.
- Reliability: `wine-local/build_wow64cpu_rosetta.py` builds a patched `wow64cpu.dll`
  (Rosetta 2 workaround for WineHQ bug 60494) into `.local/wine-12/wow64cpu_rosetta.dll`;
  `configure-prefix.sh` installs it into the prefix, and `run-game.sh`/`verify.sh` use
  `WINEDLLOVERRIDES=mscoree,mshtml=;wow64cpu=n`.
- Virtual desktop: `Kamadori` is 1280x800 so the game's 1280x720 window fits.
- Verified end-to-end: `./investigation/e2e/run.sh --run-id final-integrated` passes 13/13 checks in
  70.4 s (title -> New Game -> Begin Game -> 7 prologue lines with clean text layout).
  Native ARM64 findings are in `ARM64.md`; the sections below retain the historical
  build/verification details from before the font/wow64cpu integration.

## Why this approach

- `age.exe` and `agerc.dll` are 32-bit x86 PE32 binaries (i386). Apple Silicon
  macOS has no 32-bit process support, and Wine's new native ARM64 macOS support
  (upstream in Wine 12, macOS 27+) executes ARM64 Windows code, not i386 code.
  Running i386 Windows code natively on arm64 would need an x86 CPU emulator such
  as Box64/FEX, which upstream Wine does not ship.
- Wine's **WoW64** mode (default in modern Wine; selected with
  `--enable-archs=i386,x86_64`) builds both 32-bit PE modules (`i386-windows`)
  and 64-bit PE modules (`x86_64-windows`) and runs 32-bit PE code in x86
  compatibility mode inside the 64-bit x86_64 Wine process.
- On Apple Silicon the practical path is therefore an **x86_64 Wine build executed
  under Rosetta 2**. Rosetta 2 translates the x86_64 Unix side and the
  compatibility-mode 32-bit Windows code. This is the same configuration used by
  upstream WineHQ macOS packages and the Gcenx macOS builds
  (`--build=x86_64-apple-darwin --enable-archs=i386,x86_64`). Upstream WoW64
  needs no custom-patched Clang.

## Wine source

| Item | Value |
|---|---|
| Clone URL | `https://gitlab.winehq.org/wine/wine.git` |
| Ref | tag `wine-12.0-rc3` (shallow clone, `--depth 1`) |
| Commit | `c8cb72863a2413b76c292ed9f2bd79cfcd1ecb32` (`Release 12.0-rc3.`, 2026-12-18 21:46:11 +0100) |
| Local path | `third_party/wine` (nested git repo, 494 MB) |
| Version string | `wine-12.0-rc3` |

Why `wine-12.0-rc3`: as of 2026-12-26 it is the newest 12.x release tag.
Wine 12.0 is in its yearly code freeze; `wine-12.0-rc1` (Dec 4), `rc2` (Dec 11)
and `rc3` (Dec 18) are tagged, `rc4`/final `wine-12.0` are not released yet
(expected January 2027). `master` was slightly ahead at check time
(`4b6832c74120862389b8a273a68a00efd1fbc288`) but the rc3 tag is reproducible and
already includes the Wine 12.0 features relevant here (ARM64 macOS support,
cross-process OpenGL rendering on macOS).

Clone command used:

```sh
git clone --branch wine-12.0-rc3 --depth 1 \
  https://gitlab.winehq.org/wine/wine.git third_party/wine
```

## Artifacts and paths

| Path | Contents |
|---|---|
| `third_party/wine/` | Shallow Wine 12.0-rc3 source clone |
| `build/wine-12/` | Out-of-tree build tree, logs (`configure.log`, `build.log`, `install.log`), and `deps/` (FreeType source + build) |
| `.local/wine-12/` | Install prefix: `bin/wine`, `bin/wineserver`, `lib/wine/i386-windows`, `lib/wine/x86_64-windows`, `lib/wine/x86_64-unix`, plus `deps/` with x86_64 FreeType 2.15.0 |
| `.wine-kamadori/` | Wine prefix (Windows 10 default, Japanese locale, 1280x800 desktop, UmeFont 670, patched `wow64cpu.dll`) |
| `game/Kamadori/` | Extracted game with English patch overlay |
| `wine-local/fonts/umefont/` | Bundled UmeFont 670 TTFs + license (installed by `configure-prefix.sh`) |
| `wine-local/build_wow64cpu_rosetta.py` | Builds `.local/wine-12/wow64cpu_rosetta.dll` (Rosetta/WoW64 workaround) |
| `wine-local/` | These helper scripts and documentation |

## Build dependencies and why FreeType is built locally

Machine: macOS 27.3.1 (Darwin 27.3.0), Apple Silicon M1 arm64, 8 cores, 16 GB RAM,
Xcode clang 21 (`Apple clang version 21.0.0`), Rosetta 2 working.

Homebrew at `/opt/homebrew` is **arm64-only**: its `libfreetype`, `libgnutls`,
`libSDL2`, `libMoltenVK`, etc. cannot be linked into or loaded by an x86_64 Wine.
`/usr/local` is root-owned, so a second x86_64 Homebrew under `/usr/local` would
require `sudo` (avoided). Instead:

- **x86_64 FreeType 2.15.0** (released 2026-10-12) is built from source with
  `/usr/bin/clang -arch x86_64` into `.local/wine-12/deps/`, shared library only,
  with zlib/bzip2/png/harfbuzz/brotli disabled. It is required for font rendering
  (Japanese text). Wine does not link FreeType at build time: `win32u` and
  `dwrite` call `dlopen("libfreetype.6.dylib")` at runtime (see
  `dlls/win32u/freetype.c`), and the Unix modules carry `LC_RPATH=@loader_path/`.
  Without the dylib next to `win32u.so` Wine prints "Wine cannot find the FreeType
  font library" and fonts do not work. `build-wine.sh` therefore copies
  `libfreetype.6.dylib` into `.local/wine-12/lib/wine/x86_64-unix/` after
  `make install`; the copy in `.local/wine-12/deps/lib` has an absolute install
  name pointing inside the repo.
- Build tools come from arm64 Homebrew and run natively as arm64: `bison`
  3.8.2 from `/opt/homebrew/opt/bison/bin` (system `/usr/bin/bison` is 2.3, too
  old), `flex` 2.7.26, `mingw-w64` 14.0.0 (`i686-w64-mingw32-gcc` and
  `x86_64-w64-mingw32-gcc` 16.2.0) for the PE side, and `pkg-config`.
- Everything else uses macOS system frameworks: CoreAudio, CoreText/CoreFoundation,
  OpenGL (CGL via `winemac.drv`), AppKit, Security, etc.
- Optional dependencies are disabled: GnuTLS, SDL2, gettext, external FFmpeg,
  Vulkan/MoltenVK, CUPS, DBus, OpenCL, pcap, PCSC, udev, etc. The in-tree
  `winedmo`/`libs/ffmpeg` code is still built as part of Wine.
- No Vulkan/MoltenVK means `wined3d` uses its **OpenGL** backend for Direct3D 9.
- EGL is not present; Wine 12 treats missing EGL as a hard error only when
  `--with-opengl` is passed explicitly. Without that flag OpenGL stays enabled
  (default) and configure only prints a notice about EGL.

## Build configuration

Run configure/make **natively as arm64** (do not wrap in `arch -x86_64`: Apple's
`arch -x86_64` refuses to launch arm64-only Homebrew tools with "Bad CPU type",
and `/usr/bin/clang` under Rosetta still defaults to an arm64 target). Instead
`CC`/`CXX`/`OBJC` are pinned to `-arch x86_64` and `--build=x86_64-apple-darwin`
is passed. The resulting host tools are x86_64 binaries that macOS runs through
Rosetta transparently, while `make` itself and the mingw/bison/pkg-config tools
run as native arm64.

Environment and configure line used (also in `wine-local/build-wine.sh`):

```sh
export PATH="/opt/homebrew/opt/bison/bin:/opt/homebrew/opt/flex/bin:/opt/homebrew/bin:/usr/bin:/bin:/usr/sbin:/sbin"
export CC="/usr/bin/clang -arch x86_64"
export CXX="/usr/bin/clang++ -arch x86_64"
export OBJC="/usr/bin/clang -arch x86_64"
export CFLAGS="-O2" CXXFLAGS="-O2" CROSSCFLAGS="-O2"
export LDFLAGS="-Wl,-headerpad_max_install_names"
export PKG_CONFIG_PATH=""
export PKG_CONFIG_LIBDIR="$PWD/.local/wine-12/deps/lib/pkgconfig"

./third_party/wine/configure \
  --build=x86_64-apple-darwin \
  --prefix="$PWD/.local/wine-12" \
  --enable-archs=i386,x86_64 \
  --disable-tests \
  --without-alsa --without-capi --with-coreaudio --without-cups \
  --without-dbus --without-ffmpeg --without-fontconfig --with-freetype \
  --without-gettext --without-gphoto --without-gnutls --without-gssapi \
  --without-gstreamer --without-krb5 --without-netapi --without-opencl \
  --without-oss --without-pcap --without-pcsclite --with-pthread \
  --without-pulse --without-sane --without-sdl --without-udev \
  --without-usb --without-v4l2 --without-va --without-vulkan \
  --without-wayland --without-x

make -j8
make install
```

Key configure results (see `build/wine-12/configure.log`):

- `build_cpu = x86_64`, `host_cpu = x86_64`, `HOST_ARCH = x86_64`
- `PE_ARCHS = i386 x86_64`
- `i386_CC = i686-w64-mingw32-gcc`, `x86_64_CC = x86_64-w64-mingw32-gcc`
- `FREETYPE_CFLAGS = -I.../.local/wine-12/deps/include/freetype2`,
  `FREETYPE_LIBS = -L.../.local/wine-12/deps/lib -lfreetype`
- `SONAME_LIBFREETYPE = "libfreetype.6.dylib"`; EGL, Vulkan, GnuTLS, SDL, FFmpeg
  are not enabled.
- `PKG_CONFIG_LIBDIR` is restricted to the x86_64 FreeType prefix so
  `pkg-config` never picks up arm64 `/opt/homebrew` libraries.
- Optimisation-only flags (no `-g`) keep the build tree lean; `--disable-tests`
  skips the Wine test executables.

## Scripts

All scripts resolve the repo root from their own location and can be run from the
repository root.

```sh
./wine-local/build-wine.sh            # clone (if needed), build FreeType + Wine, install to .local/wine-12
./wine-local/build-wine.sh --reconfigure
JOBS=4 ./wine-local/build-wine.sh     # override parallelism (default 8)
./wine-local/configure-prefix.sh      # initialize .wine-kamadori: locale, UmeFont, 1280x800 desktop, patched wow64cpu
./wine-local/verify.sh                # smoke-test: version, 32-bit PE, cmd /c ver, fonts/registry/wow64cpu checks
./wine-local/run-game.sh              # launch age.exe from game/Kamadori (blocks until exit)
./wine-local/run-game.sh --timeout 20 # bounded run; stops the prefix afterwards (exit 124 on timeout)
./wine-local/run-game.sh --cleanup    # kill all Wine processes in the prefix
```

Launch environment used by `run-game.sh`: `LC_ALL=ja_JP.UTF-8`, `LANG=ja_JP.UTF-8`,
`LC_MESSAGES=ja_JP.UTF-8`, `WINEPREFIX=<repo>/.wine-kamadori`,
`WINEDLLOVERRIDES=mscoree,mshtml=;wow64cpu=n` (prevents Mono/Gecko prompts and loads the
patched per-prefix `wow64cpu.dll`), working directory `game/Kamadori`, command
`.local/wine-12/bin/wine age.exe`.

`configure-prefix.sh` always runs `wineboot -u` with those overrides (it also
completes pending prefix updates after a Wine rebuild; otherwise the loader's
automatic prefix update can block on a prompt). Rerun `configure-prefix.sh`
after `build-wine.sh` if you keep the existing prefix.

### Locale and UTF-8 notes

macOS already ships `ja_JP.UTF-8` (unlike old SteamOS, which is why the
[cfillion locale gist](https://gist.github.com/cfillion/4394c3b8cd051fb45721187053e92296)
needs a glibc locale archive/`LOCPATH`/`run.sh`/`HOST_LC_ALL` workaround); none of
that glibc/Proton machinery is needed or functional on macOS. Keep the exact
spelling `ja_JP.UTF-8` (not `ja_JP.utf8`). Wine derives its Windows ANSI/OEM
codepage and locale from `LC_ALL`/`LANG` and rewrites the prefix's locale
registry on each launch, so `LC_ALL=ja_JP.UTF-8 LANG=ja_JP.UTF-8` (as set by
`run-game.sh`, `verify.sh`, and the E2E harness) is required for ACP/OEMCP 932
and LCID 0411; launching `wine age.exe` manually without them degrades to
en-US/1252/437 even though `patch_prefix.py` wrote 932. The
`AppDefaults\age.exe\Locales`/`International` registry values are legacy
legacy registry keys with no reader in Wine 12. On macOS, Wine's Unix charset
remains UTF-8 even under `C`, so wide (`W`) file APIs still handle Japanese
filenames; non-ASCII save paths such as
`.../Eushully/神採りアルケミーマイスター/SAVE` work. For locale/filename debugging,
use `WINEDEBUG=+nls,+file,+msgbox` (inherited from the environment; `+file` is
very verbose; `PROTON_LOG`/`HOST_LC_ALL` are Proton-only). Full verification:
`investigation/research/locale-utf8-gist.md`.

## Prefix configuration

`wine-local/configure-prefix.sh` initializes the prefix with
`WINEDLLOVERRIDES="mscoree,mshtml=" wineboot -u` (so Wine does not prompt to
download Mono/Gecko), installs fonts, and runs `wine-local/patch_prefix.py` with
`wineserver` stopped. Settings:

- **Japanese locale** (`user.reg`): `[Control Panel\International]` `Locale=00000411`,
  `LocaleName=ja-JP`, `ACP=932`, `OEMCP=932`, `sLanguage=JPN`, `Country=81`;
  `[Software\Wine\AppDefaults\age.exe\Locales]` `LC_ALL`/`LANG`/`LC_CTYPE=ja_JP.UTF-8`;
  `[Software\Wine\AppDefaults\age.exe\International]` `Locale=00000411`, `ACP=932`,
  `OEMCP=932`.
- **Japanese codepages** (`system.reg`):
  `[System\CurrentControlSet\Control\Nls\Codepage]` `ACP=932`, `OEMCP=932`,
  `MACCP=10001`.
- **Virtual desktop**: the old `X11 Driver` keys (`Managed=Y`,
  `VirtualDesktop=1280x800`, `WindowDecorated=Y`) are kept for parity but are inert
  under the macOS `winemac.drv`. Current Wine uses
  `HKCU\Software\Wine\AppDefaults\age.exe\Explorer` `Desktop=Kamadori` plus
  `HKCU\Software\Wine\Explorer\Desktops` `Kamadori=1280x800`, which starts a
  1280x800 explorer desktop automatically for `age.exe` only (the game runs at
  1280x720). The global `Software\Wine\Explorer\Desktop` value is left unset so
  console tools (`cmd`, `reg`) stay windowless.
- **DLL overrides**: `[Software\Wine\AppDefaults\age.exe\DllOverrides]`
  `d3d9=builtin`, `d3dx9_43=builtin`, `wow64cpu=native` (patched per-prefix
  `wow64cpu.dll`; use `wow64cpu=n` in `WINEDLLOVERRIDES` at runtime).
- **Fonts**: UmeFont 670 (`ume-tgo4.ttf` = Ume Gothic, `ume-pgo4.ttf` = Ume P Gothic,
  `ume-ugo4.ttf` = Ume UI Gothic, `ume-tmo3.ttf` = Ume Mincho, `ume-pmo3.ttf` = Ume P
  Mincho) is copied from `wine-local/fonts/umefont/` into `drive_c/windows/Fonts`.
  `[Software\Wine\Fonts\Replacements]` is replaced with 15 mappings (escaped with Wine's
  `\xNNNN` notation for non-ASCII keys): `MS Gothic`/`ＭＳ ゴシック`/`ＭＳ　ゴシック` ->
  `Ume Gothic`; `MS PGothic`/`ＭＳ Ｐゴシック` -> `Ume P Gothic`; `MS UI Gothic`/
  `ＭＳ UIゴシック`/`ＭＳ ＵＩゴシック`/`Meiryo`/`メイリオ` -> `Ume UI Gothic`;
  `MS Mincho`/`ＭＳ 明朝`/`ＭＳ　明朝` -> `Ume Mincho`; `MS PMincho`/`ＭＳ Ｐ明朝` ->
  `Ume P Mincho`. The English patch requests the full-width `ＭＳ ゴシック` face and lays
  out text using MS Gothic metrics, so both full-width names and metric-compatible fonts
  are required (ASCII-only names with IPAex caused the `Begin Game` crash and dialogue
  overflow). Legacy IPAex files left in an old prefix are unmapped and harmless.
- Default prefix Windows version is Windows 10 (Wine 12 default), which avoids
  the legacy Windows XP template `c0000005` issue.

## Game extraction

`~/Downloads/Games/kamadori.rar` was only read (SHA-256 checked before and after:
`c08ec7894f2250f092277b65405afd9b54014690025bd2fbcef9dac13ababad6`). It was
extracted with `unar 1.10.7` into a temporary directory under `game/`, then
assembled to match the old script's overlay semantics:

1. Copy all root files of `[Fuwanovel] Kamidori Alchemy Meister -English-/`
   except `Backup/` and `patch/` into `game/Kamadori/`.
2. Overlay `patch/` on top (overwriting root files).
3. Remove the temporary extraction directory; no `Backup/` or `patch/` directory
   remains in `game/Kamadori/`.

Result: 742 files, 5,025,976,271 bytes (~4.7 GiB on disk). The archive lists 253
root files and 556 patch files; 53 pairs differ only in filename case (for
example `ALINIT.bin` vs `ALINIT.BIN`), which collapse on macOS's case-insensitive
APFS, and 12 same-name files are overwritten by the patch, leaving 742 files. All
556 patch files match their archive contents byte-for-byte in `game/Kamadori/`,
and all 53 case-collision entries contain the patch version (same size as the
patch entry).

`game/Kamadori/age.exe` SHA-256 =
`977923a70f4170a5bb5847cef2a1f05ef1e79b45699c1204af29243be6ee84f4` (matches
`input/binaries/age.en.exe`); `game/Kamadori/agerc.dll` SHA-256 =
`0a583d282fcd09ceb488e84578280a29781d7b829cff56ea08d5fde98ee3764b` (matches
`input/binaries/agerc.en.dll`).

## Verification results

Wine build: configure finished cleanly (only notices: EGL and libinotify not
found; both optional on this setup). `make -j8` ran from 15:44:39 to 16:04:58
(about 20 minutes), `MAKE_EXIT:0`, no `error:` lines, `make install` succeeded.
Build logs: `build/wine-12/configure.log`, `build/wine-12/install.log`,
`build/wine-12/build-script.log`; the last incremental `make` output is in
`build/wine-12/build.log`.

`./wine-local/verify.sh` output after the UmeFont + patched-wow64cpu integration:

```text
== wine --version ==
wine-12.0-rc3
== file arch of wine loader ==
/Users/w/h_dev/kamadori/.local/wine-12/bin/wine: Mach-O 64-bit executable x86_64
== compiled test PE ==
.../hello32.exe: PE32 executable (console) Intel 80386, for MS Windows
== 32-bit PE execution ==
hello32: sizeof(void*)=4 wow64=1 acp=932 oemcp=932 lcid=0411
== cmd /c ver ==

Microsoft Windows 10.0.19045
== prefix registry checks ==
"ACP"="932"
"MACCP"="10001"
"OEMCP"="932"
"Locale"="00000411"
"Kamadori"="1280x800"
"MS Gothic"="Ume Gothic"
"MS Mincho"="Ume Mincho"
== UmeFont and patched wow64cpu checks ==
UmeFont 670 and patched wow64cpu present
== verify OK ==
```

Earlier output before the integration showed `Kamadori=640x480` and
`MS Gothic=IPAexGothic`; the sections below document the initial build/launch
verification.

The test program is compiled with `i686-w64-mingw32-gcc -O2 -static` and checks
`sizeof(void*) == 4`, `IsWow64Process() == TRUE`, `GetACP() == 932`,
`GetOEMCP() == 932`. Notes:

- `wine --version` printed `wine-12.0-rc3`.
- The Unix loader and modules are x86_64 (`file`, `otool -L`), the PE modules
  exist for both `i386-windows` (1092 files) and `x86_64-windows` (1004 files).
- `wineboot -u` initializes the prefix in about 22 seconds (first run, with
  `WINEDLLOVERRIDES="mscoree,mshtml="` and `WINEDEBUG=-all`).
- Expected stderr noise: `err:ntoskrnl:ZwLoadDriver failed to create driver
  L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\winebth" ...` and
  `fixme:service:scmdatabase_autostart_services Auto-start service L"winebth"
  failed to start: 1359` (Bluetooth driver is not built; harmless).
- `LC_ALL=ja_JP.UTF-8 LANG=ja_JP.UTF-8` is required at runtime: Wine derives its
  locale/codepage from the Unix environment and rewrites
  `HKCU\Control Panel\International` (`Locale`, `LocaleName`) accordingly. With
  the environment set, `GetACP()=932`, `GetOEMCP()=932`, LCID `0411`, locale
  `ja-JP`; without it Wine reports `1252`/`437`/`0409` (`en-US`) even though the
  registry patcher set `ACP=932`. This matches the old README's note about
  `LC_ALL=ja_JP.UTF-8`.
- `cmd /c chcp` prints `Active code page: 0` when stdout is a pipe (Wine console
  codepage is not attached), so `verify.sh` checks `GetACP()`/`GetOEMCP()`
  directly instead.
- Prefix update after reinstalling Wine: Wine detected refreshed install
  timestamps and auto-ran `wineboot --init` on the next command; without the
  Mono/Gecko override this blocked for minutes at `setupapi,InstallHinfSection`.
  `configure-prefix.sh` now always runs `wineboot -u` with
  `WINEDLLOVERRIDES=mscoree,mshtml=`, which completed the update in 15 seconds
  in a forced test (`.update-timestamp` set back to 1).

## Game launch test

Extraction: `unar 1.10.7` extracted the 823-entry archive in 2m20s; assembling
root + patch overlay produced 742 files / 5,025,976,271 bytes in
`game/Kamadori/`. SHA-256 checks: archive unchanged, `age.exe` and `agerc.dll`
match `input/binaries/age.en.exe` and `agerc.en.dll`, all `input/binaries/`
checksums OK.

Bounded runs via `wine-local/run-game.sh`:

```sh
WINEDEBUG=fixme-all ./wine-local/run-game.sh --timeout 25
# exit code 124 (still running at timeout, no crash)
```

`build/wine-12/game-launch.log` is the final 8 s scripted run (the 25 s run and
the earlier runs logged the same startup lines):

```text
00c0:err:ntoskrnl:ZwLoadDriver failed to create driver L"\\Registry\\Machine\\System\\CurrentControlSet\\Services\\winebth": c00000e5
0100:err:vulkan:vulkan_init_once Wine was built without Vulkan support.
00f4:err:vulkan:vulkan_init_once Wine was built without Vulkan support.
run-game: timeout 8s reached, stopping Wine prefix
```

Process/window inspection during bounded runs (custom helper enumerating the
`Kamadori` desktop; the helper is not kept in the repo):

- `age.exe` runs as `Z:\Users\w\h_dev\kamadori\game\Kamadori\age.exe`, about
  90-118 MB RSS, ~100% CPU while rendering; `explorer.exe /desktop` is spawned
  automatically for the `Kamadori` desktop by the registry configuration.
- **First cleanup note**: killing the game with `wineserver -k` leaves a zero-byte
  `%LOCALAPPDATA%\Eushully\神採りアルケミーマイスター\$$AGE.TMP` marker. The next
  launch then shows dialog class `#32770` titled
  `前回正常終了しませんでした．` ("the previous run did not exit normally") asking
  `設定を変更しますか？` with buttons `&Yes` (open startup configuration) and
  `&No` (start normally without changes). Clicking No (or deleting `$$AGE.TMP`)
  proceeds to the game. The marker was removed after testing.
- After removing `$$AGE.TMP`, the game creates window class `ARCGameEngine`,
  title `神採りアルケミーマイスター`, rect 1280x720 at 0,30 (`vis=0` in
  cross-desktop enumeration, but the window and process are active). The game's
  own configuration chose 1280x720 even though the virtual desktop is configured
  as 640x480.
- `WINEDEBUG=+d3d9` trace (`build/wine-12/game-launch-d3d9.log`, 8 s run):

```text
trace:d3d9:Direct3DCreate9 sdk_version 0x20.
fixme:d3d:wined3d_guess_gl_vendor Received unrecognized GL_VENDOR "Apple". Returning GL_VENDOR_UNKNOWN.
fixme:d3d:wined3d_guess_card_vendor Received unrecognized GL_VENDOR "Apple". Returning HW_VENDOR_NVIDIA.
fixme:d3d:select_card_handler Couldn't find a suitable card selector for GL vendor 0000 (using GL_RENDERER "Apple M1")
trace:d3d9:Direct3DCreate9 Created d3d9 object 0015C580.
trace:d3d9:d3d9_CreateDevice iface 0015C580, adapter 0, device_type 0x1, focus_window 00010070, flags 0x44, ...
trace:d3d9:device_parent_wined3d_device_created device_parent 0015D708, device 00A74D30.
warn:d3d9:d3d9_swapchain_QueryInterface {580ca87e-1d3c-4d54-991d-b7d3e3c298ce} not implemented, returning E_NOINTERFACE.
warn:d3d9:d3d9_device_QueryInterface {580ca87e-1d3c-4d54-991d-b7d3e3c298ce} not implemented, returning E_NOINTERFACE.
```

Also seen in non-trace output: `fixme:icon:NtUserDrawIconEx Error retrieving icon
frame 0` (twice), `fixme:heap:RtlSetHeapInformation HEAP_INFORMATION_CLASS 1 not
implemented!`, `fixme:dwmapi:DwmEnableComposition (0) stub`,
`fixme:ntdll:NtQuerySystemInformation info_class SYSTEM_PERFORMANCE_INFORMATION`,
`fixme:thread:set_native_thread_name setting other thread name not supported`.
No page faults, unhandled exceptions, or d3d9 device-creation failures were
logged. `wined3d` selected the OpenGL backend with Apple's GL renderer
(`GL_RENDERER "Apple M1"`), with the expected fallback card-selector fixmes.

Limits of this test: no keyboard/mouse input was sent to the game; the log
shows it reached an actively rendering main window, not that a new game was
started or that audio works. After every run `pgrep` found zero processes from
`.local/wine-12` (the other `explorer.exe /desktop` processes on the machine
belong to a different Wine install and were left untouched).

## Known issues and limitations

- **No Vulkan/MoltenVK, DXVK, or D3DMetal**: Direct3D 9 goes through
  `d3d9.dll` (builtin) -> `wined3d` OpenGL backend -> `winemac.drv` CGL ->
  macOS OpenGL. macOS OpenGL is deprecated (4.1 cap); rendering correctness and
  performance in the game are untested beyond the bounded launch test. If needed,
  an x86_64 MoltenVK and a `--with-vulkan` rebuild would enable the Vulkan backend.
- **Optional libraries disabled**: no GnuTLS (schannel/TLS), SDL2 (gamepads), external
  FFmpeg/GStreamer, gettext (NLS messages), CUPS, DBus, OpenCL, pcap. Wine's own
  winedmo/FFmpeg code is built. OGG music playback and audio output through
  CoreAudio/winmm are not verified by the smoke test.
- **Rosetta 2 dependency**: the Wine binaries are x86_64 and require Rosetta 2.
  They are not native arm64. x86_64 binaries do not need code signing to run;
  a native arm64 Wine build would require the macOS 27 SDK plus provisioning/code
  signing and still could not execute i386 code without an x86 emulator.
- **FreeType placement**: `win32u`/`dwrite` `dlopen("libfreetype.6.dylib")` and
  rely on `LC_RPATH=@loader_path/`. The dylib is copied next to `win32u.so` in
  `.local/wine-12/lib/wine/x86_64-unix/`; if the install prefix is copied or
  moved, rerun `build-wine.sh`/`configure-prefix.sh` checks rather than relying
  on the old absolute path inside `.local/wine-12/deps/lib`.
- **Crash marker dialog**: after `run-game.sh --timeout` (or a crash/kill) the
  game shows the Japanese "前回正常終了しませんでした．" Yes/No dialog described
  above. Delete
  `.wine-kamadori/drive_c/users/w/AppData/Local/Eushully/神採りアルケミーマイスター/$$AGE.TMP`
  or choose No to start normally.
- **Prefix auto-update after rebuild**: rerun `configure-prefix.sh` after
  reinstalling Wine; it runs `wineboot -u` with `WINEDLLOVERRIDES=mscoree,mshtml=`.
- **`wined3d` card selection**: GL_VENDOR "Apple" is unrecognized by wined3d, so
  it falls back to the NVIDIA card selector with GL_RENDERER "Apple M1". This
  worked for the D3D9 device creation and title screen but may affect visual
  details/performance in-game; no in-game rendering check was done.
- **Release candidate**: built from `wine-12.0-rc3` while Wine 12.0 is in code
  freeze. Update `WINE_TAG` in `wine-local/build-wine.sh` when `wine-12.0-rc4` or
  final `wine-12.0` is tagged; re-clone `third_party/wine` and rebuild.
- **Legacy root scripts**: `patch_fonts.py` (External Fonts) and
  `patch_game_config.py` (X11 Driver virtual desktop) target legacy wrapper
  behavior. They are harmless but not sufficient for local Wine; use
  `wine-local/configure-prefix.sh` which applies the working keys via
  `patch_prefix.py`.
- **Disk usage**: `third_party/wine` 494 MB, `build/wine-12` 1.3 GB,
  `.local/wine-12` 712 MB, `.wine-kamadori` 575 MB, `game/Kamadori` 4.7 GiB
  (about 7.8 GB total; 57 GiB free on the volume after the work).
- **First launch may show a brief 640x480 window** (virtual desktop) even for
  crash diagnostics; no game or Wine processes are left running after
  `run-game.sh --timeout` returns.

## Suggested .gitignore additions

The coordinator should add these generated paths to `.gitignore` (root tracked
files were not modified by this work):

```gitignore
/third_party/wine/
/build/
/.local/
/.wine-kamadori/
/game/
```

`wine-local/` itself is meant to be tracked. `/input/` is already added in the
working tree.

## Sources

- WineHQ news: Wine 12.0-rc3 (2026-12-18), 12.0-rc2 (2026-12-11), 12.0-rc1
  (2026-12-04) - https://www.winehq.org/
- Wine source repository and tag `wine-12.0-rc3` -
  https://gitlab.winehq.org/wine/wine
- Wine README requirements (macOS 10.15+ for x86_64, macOS 27 for ARM64) and
  `configure.ac` in `third_party/wine`
- Wine build documentation - https://gitlab.winehq.org/wine/wine/-/wikis/Building-Wine
- Gcenx/macOS_Wine_builds configure options (reference x86_64 i386,x86_64 build) -
  https://github.com/Gcenx/macOS_Wine_builds
- MetalSharp building notes (x86_64 Wine under Rosetta with i386/x86_64 WoW64) -
  https://github.com/metalsharp/winemetalgl/blob/main/docs/building.md
- WineForge README (reference macOS x86_64/WoW64 configure shape) -
  https://github.com/Alien4042x/WineForge
- FreeType 2.15.0 announcement (2026-10-12) - https://freetype.org/
