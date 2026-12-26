# CrossOver runtime (recommended on this Mac)

CrossOver 26.3.0 (Homebrew cask, Wine 11-based with win32on64/MSync) is the fastest runtime measured for Kamidori on Apple Silicon macOS.

## Scripts

| Script | Purpose |
|---|---|
| `setup-bottle.sh` | Ensure CrossOver is installed (`brew install --cask crossover`), create the `Kamadori` bottle (`win10_64`) if missing, install UmeFont 670, patch registry (`wine-local/patch_prefix.py`), set the bottle locale environment (`patch-bottle-env.py`), apply fullscreen display settings, sync saves from `.wine-kamadori` without overwriting originals, and create/sync the **Kamidori Alchemy Meister** shortcut via `mklnk.exe` + `cxmenu --sync` so it appears in CrossOver Home for double-click launching. |
| `patch-bottle-env.py` | Adds `LC_ALL`, `LANG`, `LC_MESSAGES`, `LC_CTYPE` = `ja_JP.UTF-8` to `[EnvironmentVariables]` in `cxbottle.conf`. CrossOver Home launches do not inherit `run-game.sh`'s shell exports; without this, Wine falls back to CP1252, creates a mojibake settings folder instead of `神採りアルケミーマイスター`, and the game misses its config/saves. |
| `mklnk.exe` / `mklnk.c` | Tiny 32-bit Windows helper run under CrossOver to create the Start Menu and Desktop `.lnk` shortcuts (`IShellLinkW`); source included. |
| `launch_hud.exe`, `kamihud.dll` / `hud/` | Launcher + injected HUD hook. The shortcut launches GUI-subsystem `launch_hud.exe` (no console window), which starts `age.exe` and injects `kamihud.dll`. The DLL hooks D3D9 `Present` for stats/hotkeys and renders the HUD in a separate native-resolution, topmost, click-through window owned by the game window (stays above the game when clicked). Source in `hud/kamihud.c` and `hud/launch_hud.c`; rebuild with `hud/build.sh`. |
| `run-game.sh` | Launch the game (through `launch_hud.exe` when present) from `game/Kamadori/` with `LC_ALL=ja_JP.UTF-8` via the `Kamadori` bottle. Supports `--timeout SECONDS`, `--game-dir DIR`, `--cleanup`. |

## Performance HUD (on-screen overlay)

The CrossOver shortcut launches the game with the HUD enabled:

- **Toggle:** `F10` or `Ctrl+Shift+H` (both verified under CrossOver)
- **Shows:** FPS, frame time (ms), 1% low, 0.1% low, game process CPU as combined cores + percent (`Game 0.86c (86%)`), system-wide combined CPU across all cores (`System 23% (1.84/8c)`), per-core utilization bars with labels (`C0 99%`, `C1 15%`, ...; green ≤50%, yellow ≤85%, red above), RAM MB, and a 100-frame frame-time graph (green ≤18 ms, yellow ≤25 ms, red above)
- **Native resolution:** the overlay is a separate topmost, click-through, no-activate layered window rendered with GDI at screen DPI (504×173 logical px on a 1440×900 desktop, auto-sized to text and core rows). It does not scale with the game's 800×600 backbuffer, so text stays crisp and never clips. CPU overhead is within noise (measured identical with HUD on/off).
- **HUD log:** `%TEMP%\kamihud.log` inside the bottle (`drive_c/users/crossover/AppData/Local/Temp/kamihud.log`), records attach/Present/overlay window/toggle events
- **Overhead:** negligible (window repainted at most 5×/sec; click-through `WS_EX_TRANSPARENT` + `HTTRANSPARENT` so it never takes focus or input)

Comparison with macOS-native options: Apple's Metal Performance HUD (`MTL_HUD_ENABLED=1`, toggle `Shift+F9`) does **not** attach to this game's wined3d/OpenGL path (verified: no overlay), and DXVK's `DXVK_HUD` requires DXVK which renders black for this game. The custom HUD works on CrossOver's default path.

Use them through the root entry points:

```bash
./setup.sh --runtime crossover
./start.sh --runtime crossover
./start.sh --runtime crossover --cleanup
```

Once `setup-bottle.sh` has run, open CrossOver: the `Kamidori Alchemy Meister` icon appears on the Home screen (under the `Kamadori` bottle) and can be double-clicked to play. The shortcut targets `Z:\...\kamadori\crossover\launch_hud.exe` (with `age.exe` as its icon and the game folder as working directory), which starts `age.exe` with the HUD injected.

## Configuration

- Bottle: `~/Library/Application Support/CrossOver/Bottles/Kamadori` (`win10_64` template).
- Bottle environment (`cxbottle.conf`): `LC_ALL`, `LANG`, `LC_MESSAGES`, `LC_CTYPE` set to `ja_JP.UTF-8`. Required for launches from CrossOver Home and `./start.sh` alike so Wine uses ACP/OEMCP 932 and resolves the Japanese `神採りアルケミーマイスター` settings/save folder correctly. (Verified: a launch from CrossOver Home without this created a mojibake folder containing only `SYS4REG.INI`, ran at 1024×640 with broken fonts, and crashed when loading; with the bottle env it boots correctly at 1440×900 and loads save 004.)
- HUD window: owned by the game window (`GWLP_HWNDPARENT`) plus `WS_EX_TOPMOST | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT | WS_EX_LAYERED`; `launch_hud.exe` is GUI subsystem (`-mwindows`) so no console window appears.
- UmeFont 670 installed in `drive_c/windows/Fonts` with 15 font replacements via `Software\Wine\Fonts\Replacements`.
- Game display config `SYS4REG.INI`: `ScreenMode=0`, `VirtualFullScreen=1`, `AspectMode=1` (stretch to display), `VirtualFullScreenType=2` (software scaling), matching the verified 1440×900 fullscreen layout.
- No `wow64cpu` override is used; CrossOver's win32on64 runtime does not need the Rosetta WoW64 workaround used by local upstream Wine 12.
- Graphics backend: CrossOver default (wined3d/OpenGL). `CX_GRAPHICS_BACKEND=d3dmetal` gave the same performance; `CX_GRAPHICS_BACKEND=dxvk` rendered black frames for this game and was rejected.

## Measured performance (save 004, world map gameplay, 1440×900 fullscreen, 60 fps)

| Runtime | FPS | CPU |
|---|---|---|
| CrossOver 26.3 (default) | 60–61 | **0.85–0.87 cores** |
| CrossOver 26.3 + D3DMetal | 60 | 0.87 cores |
| Local Wine 12.0-rc3 x86_64 WoW64 | 59–60 | 1.54 cores |
| Gcenx prebuilt Wine Stable 11.0_1 + patched wow64cpu | 58–61 | 1.51 cores |

Full notes and methodology: [`../investigation/research/performance.md`](../investigation/research/performance.md).
