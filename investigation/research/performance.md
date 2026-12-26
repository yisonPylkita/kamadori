# Performance investigation (2026-12-26)

Goal: understand high CPU / frame drop on Apple Silicon and find the lowest-risk runtime/configuration that locks Kamidori to 60 fps with low CPU.

## Test method

- Isolated copies only: local Wine prefix copy (`prefix-perf`) and separate CrossOver/Gcenx test bottles; user's `.wine-kamadori` saves were copied, never modified.
- Loaded save slot `004` (world map gameplay, Play Time 001:14) through the title `Load Data` menu via Win32 `SendInput` helper.
- Captured `IDirect3DDevice9::Present` rate with a temporary FPS frame counter in `kamihook.dll`; measured process CPU via `ps -o cputime` deltas over 8–10 s; verified frames via hook capture and macOS `screencapture`.
- Config: fullscreen 1440×900, `VirtualFullScreen=1`, `AspectMode=1`, `VirtualFullScreenType=2`, Japanese locale, UmeFont 670.

## Gameplay results (save 004 world map, 60 fps scene)

| Runtime | FPS | CPU (cores) | Notes |
|---|---:|---:|---|
| **CrossOver 26.3.0** (Homebrew cask, licensed) default wined3d/OpenGL | **60–61** | **0.85–0.87** | Best valid result; 44% less CPU than local Wine 12 |
| CrossOver 26.3 + `CX_GRAPHICS_BACKEND=d3dmetal` | 60 | 0.87 | Same as default |
| CrossOver 26.3 + MSync (`WINEMSYNC=1`) | 60–61 | 0.86 | Same as default within noise; left at CrossOver default |
| CrossOver 26.3 + `CX_GRAPHICS_BACKEND=dxvk` | 59–60 | 0.58 | **Invalid**: DXVK rendered black frames (confirmed with macOS `screencapture`); rejected |
| Local Wine 12.0-rc3 x86_64 + WoW64 (our build) | 59–60 | 1.54 | `PresentInterval=0`/`1` identical; `VirtualFullScreenType=0`/`2` identical |
| Gcenx prebuilt Wine Stable 11.0_1 (`wine-stable-11.0_1-macos-x64.tar.xz`) | 58–61 | 1.51 | Crashed with `0xc0000005` until `wow64cpu` patched; then same CPU as Wine 12 |
| Steam Deck native x86_64, Wine 11.0, 1280×800 | 15 (prologue) / 19 (title) | 0.22 (prologue) | Scene-specific engine caps on both Mac and Deck; not a gameplay CPU comparison |

Scene notes:
- Title and prologue screens Present at ~19 fps and ~15 fps respectively on **both** Mac and Steam Deck, so those rates are engine-side caps, not emulation lag.
- World map gameplay runs at locked 60 fps; this is where the CPU cost appears.

## Bottleneck analysis

- Wine 12 `-O2` build: sample of gameplay shows work split across the game/Rosetta JIT thread and `wined3d_cs` doing OpenGL draw calls (`glDrawElementsInstancedBaseVertex`), buffer map/unmap (`wow64_map_buffer` copies), and `CGLFlushDrawable`.
- Local Wine 12's `--without-vulkan` / OpenGL-only build is not the main difference: Gcenx's fully featured prebuilt Wine 11 (MoltenVK/Vulkan, GStreamer, SDL, etc.) measured essentially the same CPU (1.51 cores).
- CrossOver uses the same wined3d/OpenGL graphics path (module map shows `wined3d.dll`/`opengl32.dll`/`winemac.drv`, no DXMT), yet uses ~44% less CPU — consistent with CrossOver's win32on64 thunking, MSync synchronization, and optimized Wine 11 integration.
- Compiler flags (`-O3`/LTO/PGO) were not the limiting factor; the large win comes from runtime choice.

## Steam Deck comparison setup

- Deck workspace: `/home/deck/kamadori-deck` (Wine 11.0 cached at `~/.cache/fitgirl-unpacker/tools/wine/11.0`, game copied read-only; deck prefix with UmeFont + patched `SYS4REG.INI`).
- Display: SteamOS Xwayland `:0` via gamescope at 1280×800.
- Verified title and prologue rendering/capture; no user saves were modified. Deck workspace remains isolated from Mac.

## Wine 11 prebuilt notes

- Archive: `https://github.com/Gcenx/macOS_Wine_builds/releases/download/11.0_1/wine-stable-11.0_1-macos-x64.tar.xz` (177 MB), extracted under `.local/wine-11-prebuilt/`.
- As-is it hits WineHQ bug 60494 under Rosetta (`0xc0000005` at `0x7bf2123d` in 32-bit startup). Copying the Wine 12 patched `wow64cpu.dll` into the prefix and exporting `wow64cpu=n` makes it run; it includes `winegstreamer.dll`/MoltenVK (videos/Vulkan available), but CPU in gameplay is unchanged vs local Wine 12.
- Conclusion: prebuilt Wine 11 does **not** deliver the optimization win; CrossOver 26 does.

## Resulting change

- `crossover/` added with `setup-bottle.sh` and `run-game.sh`.
- Root `setup.sh`/`start.sh` auto-select CrossOver when installed/configured, with `--runtime wine` preserving the local Wine 12 fallback.
- CrossOver bottle `Kamadori` created and configured; existing saves copied from `.wine-kamadori` (originals untouched).
- On-screen HUD (`crossover/kamihud.dll` + `launch_hud.exe`): D3D9 Present hook used for frame timing/stats/hotkeys; the overlay itself is a separate owned, topmost, click-through, no-activate layered GDI window rendered at screen DPI and owned by the game window. History: first version drew into the game's 800×600 backbuffer (unreadable/clipped when scaled); replaced by a separate native-resolution topmost window (504×173); made an owned window (`GWLP_HWNDPARENT`) plus topmost to stop clicks pushing it behind the game; rebuilt `launch_hud.exe` as GUI subsystem (`-mwindows`) to avoid any console window.
- HUD redesigned after surveying MangoHud, Steam/Steam Deck overlay performance monitor, NVIDIA App/FrameView, Intel PresentMon, RTSS/CapFrameX (see [`hud-design.md`](hud-design.md)): `hud/kamihud.c` (hooks/metrics) and `hud/overlay.c` (renderer) split with `hud/hud.h`; 1 s FPS rolling window plus 10 s rolling window for 1% / 0.1% lows (average FPS of slowest frames); busy-core `Peak`; process + system RAM (`GlobalMemoryStatusEx`); display `D3D9 · 1440×900 · 60 Hz`; 180-frame area frametime graph with 16.7 ms target line; hero FPS + stat cells; color thresholds; Bitstream Vera Sans; rounded corners; 3 presets Full (560×283) / Compact (560×205) / Minimal (252×64); hotkeys F10 / Ctrl+Shift+H toggle and F9 / Ctrl+Shift+M cycle preset. Verified via CrossOver Home path: all presets render crisp at full Retina resolution, hotkeys work, clicks keep HUD visible, game CPU ~81% with HUD Full on vs ~79–80% hidden (within noise), saves byte-identical. Apple Metal HUD tested with `MTL_HUD_ENABLED=1` did not attach to the wined3d/OpenGL path; DXVK HUD invalid because DXVK renders black for this game.
- CrossOver Home launch fix: clicking the shortcut icon ran the game without `LC_ALL=ja_JP.UTF-8` (only `run-game.sh` exported it), so Wine used CP1252 and created a mojibake settings directory (` AppData/Local/Eushully/ _Ì‚èƒA…`) containing only `SYS4REG.INI`, ran windowed at 1024×640 with broken fonts, missed the real saves, and crashed on Load. Fixed by adding `LC_ALL`/`LANG`/`LC_MESSAGES`/`LC_CTYPE=ja_JP.UTF-8` to the bottle's `cxbottle.conf [EnvironmentVariables]` (applied by `crossover/patch-bottle-env.py` in `setup-bottle.sh`), which CrossOver's `wine --bottle` launcher applies to every GUI/shortcut launch. Verified via `cxmenu --start` with locale vars unset: game boots at 1440×900 with the correct `神採りアルケミーマイスター` folder, loads save 004 from the Load screen, HUD stays visible on clicks, and saves remain byte-identical.
