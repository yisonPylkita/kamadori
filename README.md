# Kamidori Alchemy Meister

Everything about Kamidori Alchemy Meister (神採りアルケミーマイスター / God Catching Alchemy Meister): playing it, researching it, and preserving it.

> **Game:** Kamidori Alchemy Meister (神採りアルケミーマイスター)
> **Publisher:** Eushully (2011)
> **Engine:** System4.x / AGE (`age.exe`, `agerc.dll`)
> **Platform:** Windows → Apple Silicon macOS (CrossOver 26 recommended; local Wine 12 fallback)

## Quick start

Requirements: Apple Silicon Mac with Rosetta 2, Homebrew, `unar`/`rsync`/`python3`, the game archive at `~/Downloads/Games/kamadori.rar` (or pass `--archive PATH`), and ~10 GB free disk (plus ~20 GB and Xcode CLT if using the local Wine 12 fallback).

### Recommended: CrossOver 26 (fastest, ~0.87 CPU cores at 60 fps)

```bash
brew install --cask crossover
brew install unar
# Launch CrossOver once and activate your license, then:
./setup.sh        # creates/updates the Kamadori CrossOver bottle
./start.sh        # launches fullscreen in 60 fps using CrossOver
```

`setup.sh` auto-selects CrossOver when `/Applications/CrossOver.app` is installed. It creates the `Kamadori` bottle (`win10_64`), installs UmeFont 670 with the 15 font mappings, sets the bottle's Japanese UTF-8 locale environment (so CrossOver Home launches resolve the Japanese settings/save folder correctly), applies the fullscreen display configuration, synchronizes saves from the repository `saves/` folder (falling back to an existing local Wine prefix) without touching other copies, and creates the **Kamidori Alchemy Meister** shortcut in CrossOver (Home screen icon + bottle Start Menu/Desktop). After setup, open CrossOver and double-click the game icon, or run `./start.sh`. After playing, run `./saves/sync.sh backup` to update `saves/` from the active CrossOver bottle.

**In-game HUD:** the CrossOver shortcut and `./start.sh` launch the game with a native-resolution performance overlay showing FPS, frame time, 1% low, 0.1% low, game CPU and system-wide combined CPU, peak core, per-core utilization bars, process/system RAM, display mode, and a frame-time graph. The overlay is a separate topmost click-through window rendered at screen resolution, independent of the game's internal resolution. Press **F10** or **Ctrl+Shift+H** to show/hide it, and **F9** or **Ctrl+Shift+M** to cycle **Full / Compact / Minimal** detail. See [`crossover/README.md`](crossover/README.md) and the design survey in [`investigation/research/hud-design.md`](investigation/research/hud-design.md).

### Fallback: locally built Wine 12 + WoW64 under Rosetta 2

```bash
brew install bison flex mingw-w64 pkgconf unar
./setup.sh --runtime wine   # builds Wine 12 (~20 min), extracts game, configures prefix, verifies
./start.sh --runtime wine   # launches fullscreen using local Wine 12
```

Useful commands:

```bash
./setup.sh --runtime crossover --archive /path/to/kamadori.rar
./setup.sh --force-extract                  # re-extract game files
./setup.sh --skip-extract                   # only configure runtime
./start.sh --runtime crossover --cleanup    # stop CrossOver bottle processes
./start.sh --runtime wine --cleanup         # stop local Wine prefix processes
./wine-local/verify.sh                      # local Wine 12 smoke tests
./investigation/e2e/run.sh                  # automated E2E test (local Wine 12 prefix)
```

The archive is only ever read: `wine-local/extract-game.sh` checks its SHA-256 before and after extraction. Everything generated (`.local/`, `build/`, `third_party/wine/`, `.wine-kamadori/`, `.wine-kamadori-e2e/`, `game/`, `input/`) is ignored by git.

## What the setup fixes

- **Runtime choice**: CrossOver 26.3 (Wine 11-based, win32on64/MSync) is recommended and measured at **60 fps, ~0.87 CPU cores** in world-map gameplay at 1440×900. Local Wine 12.0-rc3 and prebuilt Gcenx Wine 11 both measured **~1.5 CPU cores** for the same scene. See [`investigation/research/performance.md`](investigation/research/performance.md).
- **Game extraction** from the RAR with the English `patch/` overlay applied (`wine-local/extract-game.sh`).
- **Japanese fonts and text layout**: bundled UmeFont 670 (metric-compatible with MS Gothic/Mincho) with English, full-width Japanese, and Meiryo replacements. Fixes both the `Begin Game` font lookup crash and overflowing dialogue text.
- **Japanese locale/codepages**: `ja_JP.UTF-8`, ACP/OEMCP 932, LCID 0411.
- **Fullscreen**: Wine virtual desktop is removed and the game is configured for native fullscreen (`VirtualFullScreen=1`, stretch to display, software scaling), filling the macOS display at desktop resolution (verified at 1440x900).
- **Rosetta/WoW64 reliability (local Wine 12 fallback)**: patched per-prefix `wow64cpu.dll` (WineHQ bug 60494 workaround) built and installed by `configure-prefix.sh`.

## Repository layout

| Path | Description |
|---|---|
| `setup.sh` | End-goal one-command setup; auto-selects CrossOver or `--runtime wine` |
| `start.sh` | End-goal game launcher; auto-selects configured CrossOver bottle or `--runtime wine` |
| `crossover/` | CrossOver bottle setup and launch scripts (recommended performance path); see [`crossover/README.md`](crossover/README.md) |
| `wine-local/` | Local Wine 12/core helper scripts and bundled UmeFont; see [`wine-local/README.md`](wine-local/README.md) |
| `investigation/` | Research findings, performance benchmarks, RE tooling, E2E harness, ARM64 investigation, and detailed build notes; see [`investigation/README.md`](investigation/README.md) |
| `preservation/` | Archived Kamidori knowledge base: Ross's 2013 spreadsheet (XLS + CSV), Seiha wiki dump, Eushully/Fandom and atwiki wikitext snapshots, Fuwanovel walkthrough, Pastebin FAQs, route charts, Open Maid database snapshots, provenance/reference notes; see [`preservation/README.md`](preservation/README.md) |
| `saves/` | Canonical copy of the game's save data (18 files, including slots `SAVE00`–`SAVE04`, `SAVE200`, `SAVE201`, and `SAVE`/`RT` data) plus `sync.sh` to back up/restore against the active CrossOver bottle; see [`saves/README.md`](saves/README.md) |

## Troubleshooting

- **"Setup is not complete" / bottle not configured**: run `./setup.sh` (or `./setup.sh --runtime wine`).
- **CrossOver license prompt**: activate your license in the CrossOver app once; if CrossOver reports a license problem, use `./start.sh --runtime wine` as a fallback.
- **"Previous run did not exit normally" dialog** after a forced kill: choose No to start normally, or delete the `$$AGE.TMP` marker in the active prefix (`Bottles/Kamadori` for CrossOver, `.wine-kamadori` for local Wine).
- **Fonts/text overflow**: re-run `./setup.sh` for the selected runtime (installs UmeFont and the 15 font mappings).
- **Fullscreen / windowed mode**: `./start.sh` launches native fullscreen. Game display options are in the `Settings` dialog (`age.exe /setting`); keep `Virtual` fullscreen with stretch-to-display and software scaling.
- **Debugging**: logs from `./start.sh` go to the terminal; use `WINEDEBUG=+nls,+file,+msgbox ./start.sh --runtime wine` for local Wine logging. The E2E harness collects structured logs/debug bundles; see [`investigation/e2e/README.md`](investigation/e2e/README.md).
