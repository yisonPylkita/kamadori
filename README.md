# Kamidori Alchemy Meister — macOS Playbook

> **Game:** Kamidori Alchemy Meister (神採りアルケミーマイスター)
> **Publisher:** Eushully (2011)
> **Engine:** System4.x / AGE (`age.exe`, `agerc.dll`)
> **Platform:** Windows → Apple Silicon macOS via locally built Wine 12 (x86_64 WoW64 under Rosetta 2)

## Quick start

Requirements: Apple Silicon Mac with Rosetta 2, Xcode Command Line Tools, Homebrew tools (`bison flex mingw-w64 pkgconf unar`), ~20 GB free disk, and the game archive at `~/Downloads/Games/kamadori.rar` (or pass `--archive PATH`). First-time Wine compilation takes about 20 minutes.

```bash
brew install bison flex mingw-w64 pkgconf unar
./setup.sh        # build Wine 12, extract game, configure prefix, verify
./start.sh        # launch the game
```

Useful commands:

```bash
./setup.sh --archive /path/to/kamadori.rar   # custom archive location
./setup.sh --force-extract                  # re-extract game files
./setup.sh --skip-extract                   # only build/configure/verify
./start.sh --cleanup                        # stop game/Wine processes in the prefix
./wine-local/verify.sh                      # re-run smoke tests
./investigation/e2e/run.sh                  # full automated E2E test (title -> New Game -> prologue)
```

The archive is only ever read: `wine-local/extract-game.sh` checks its SHA-256 before and after extraction. Everything generated (`.local/`, `build/`, `third_party/wine/`, `.wine-kamadori/`, `.wine-kamadori-e2e/`, `game/`, `input/`) is ignored by git.

## What the setup fixes

- **Local Wine 12.0-rc3** built from source (`wine-local/build-wine.sh`) for x86_64 + WoW64 under Rosetta 2.
- **Game extraction** from the RAR with the English `patch/` overlay applied (`wine-local/extract-game.sh`).
- **Japanese fonts and text layout**: bundled UmeFont 670 (metric-compatible with MS Gothic/Mincho) with English, full-width Japanese, and Meiryo replacements. This fixes both the `Begin Game` font lookup crash and overflowing dialogue text.
- **Japanese locale/codepages**: `ja_JP.UTF-8`, ACP/OEMCP 932, LCID 0411.
- **Fullscreen**: the Wine virtual desktop is removed and the game is configured for native fullscreen (`VirtualFullScreen=1`, stretch to display, software scaling), filling the macOS display at desktop resolution (verified at 1440x900).
- **Rosetta/WoW64 reliability**: patched per-prefix `wow64cpu.dll` (WineHQ bug 60494 workaround) built and installed by `configure-prefix.sh`.

## Repository layout

| Path | Description |
|---|---|
| `setup.sh` | End-goal one-command setup (Wine build, extraction, prefix config, verify) |
| `start.sh` | End-goal game launcher |
| `wine-local/` | Core scripts and bundled fonts used by `setup.sh`/`start.sh`; see [`wine-local/README.md`](wine-local/README.md) |
| `investigation/` | Research findings, RE tooling, E2E harness, ARM64 investigation, and detailed build notes; see [`investigation/README.md`](investigation/README.md) |

## Troubleshooting

- **"Setup is not complete"**: run `./setup.sh`.
- **"Previous run did not exit normally" dialog** after a forced kill: choose No to start normally, or delete `.wine-kamadori/drive_c/users/w/AppData/Local/Eushully/神採りアルケミーマイスター/$$AGE.TMP`.
- **Fonts/text overflow**: make sure `./wine-local/configure-prefix.sh` was run (it installs UmeFont and the 15 font mappings) and check `./wine-local/verify.sh`.
- **Fullscreen / windowed mode**: `./start.sh` launches in native fullscreen. Game display options are in the `Settings` dialog (`age.exe /setting`); keep `Virtual` fullscreen with software scaling for full-display rendering under Wine, because Wine's display-mode switching (`Resolution`) and hardware scaling paths do not resize/crop correctly here.
- **Debugging**: logs from `./start.sh` go to the terminal; `WINEDEBUG=+nls,+file,+msgbox ./start.sh` enables extra Wine logging. The E2E harness collects structured logs/debug bundles; see [`investigation/e2e/README.md`](investigation/e2e/README.md).
