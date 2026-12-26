# CrossOver runtime (recommended on this Mac)

CrossOver 26.3.0 (Homebrew cask, Wine 11-based with win32on64/MSync) is the fastest runtime measured for Kamidori on Apple Silicon macOS.

## Scripts

| Script | Purpose |
|---|---|
| `setup-bottle.sh` | Ensure CrossOver is installed (`brew install --cask crossover`), create the `Kamadori` bottle (`win10_64`) if missing, install UmeFont 670, patch registry (`wine-local/patch_prefix.py`), apply fullscreen display settings, sync saves from `.wine-kamadori` without overwriting originals, and create/sync the **Kamidori Alchemy Meister** shortcut via `mklnk.exe` + `cxmenu --sync` so it appears in CrossOver Home for double-click launching. |
| `mklnk.exe` / `mklnk.c` | Tiny 32-bit Windows helper run under CrossOver to create the Start Menu and Desktop `.lnk` shortcuts (`IShellLinkW`); source included. |
| `launch_hud.exe`, `kamihud.dll` / `hud/` | Launcher + injected D3D9 HUD hook. The shortcut launches `launch_hud.exe`, which starts `age.exe` and injects `kamihud.dll`. The HUD draws directly in the D3D9 backbuffer before Present (no external window needed). Source in `hud/kamihud.c` and `hud/launch_hud.c`; rebuild with `hud/build.sh`. |

## Performance HUD (on-screen overlay)

The CrossOver shortcut launches the game with the D3D9 Present hook HUD enabled:

- **Toggle:** `F10` or `Ctrl+Shift+H` (both verified under CrossOver)
- **Shows:** FPS, frame time (ms), 1% low, 0.1% low, game process CPU %, RAM MB, and a 100-frame frame-time graph (green ≤18 ms, yellow ≤25 ms, red above)
- **HUD log:** `%TEMP%\kamihud.log` inside the bottle (`drive_c/users/crossover/AppData/Local/Temp/kamihud.log`), records attach/Present/toggle events
- **Overhead:** negligible (text texture updated at most 5×/sec; D3D9 quad drawn per frame)

Comparison with macOS-native options: Apple's Metal Performance HUD (`MTL_HUD_ENABLED=1`, toggle `Shift+F9`) does **not** attach to this game's wined3d/OpenGL path (verified: no overlay), and DXVK's `DXVK_HUD` requires DXVK which renders black for this game. The custom D3D9 hook works on CrossOver's default path.
| `run-game.sh` | Launch `age.exe` from `game/Kamadori/` with `LC_ALL=ja_JP.UTF-8` via the `Kamadori` bottle. Supports `--timeout SECONDS`, `--game-dir DIR`, `--cleanup`. |

Use them through the root entry points:

```bash
./setup.sh --runtime crossover
./start.sh --runtime crossover
./start.sh --runtime crossover --cleanup
```

Once `setup-bottle.sh` has run, open CrossOver: the `Kamidori Alchemy Meister` icon appears on the Home screen (under the `Kamadori` bottle) and can be double-clicked to play. The shortcut targets `Z:\...\kamadori\game\Kamadori\age.exe` with the game folder as working directory.

## Configuration

- Bottle: `~/Library/Application Support/CrossOver/Bottles/Kamadori` (`win10_64` template).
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
