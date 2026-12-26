# Investigation, research, and testing

This directory contains the findings and tooling from debugging and research. **Nothing here is required to run the game** — the end-goal scripts are `../setup.sh`, `../start.sh`, and `../wine-local/`.

| Path | Description |
|---|---|
| `arm64/ARM64.md` | Wine 12 native ARM64 investigation + verdict; `arm64/build-wine-arm64.sh` and `arm64/verify-arm64.sh` reproduce the native arm64 build/test (separate from the x86_64 build). |
| `re/README.md` | AI-assisted reverse engineering and decompilation research (2026 landscape, Rust tooling, MCP/agent workflows) plus `age.exe`/`agerc.dll` triage and `re/scripts/`. |
| `e2e/README.md` | Agent-driven E2E harness (launch, SendInput clicks/keys, Present-hook screenshots, structured logs/debug bundle, font profiles, story progression). Run with `./investigation/e2e/run.sh` from the repo root. |
| `research/font-and-newgame-community.md` | Community research on the dialogue overflow and new-game/menu crash, MS Gothic metrics, UmeFont/IPAMona, and localized font names. |
| `research/performance.md` | Performance profiling and runtime comparison (CrossOver 26 vs local Wine 12 vs prebuilt Wine 11 vs Steam Deck), including the 60 fps CPU measurements. |
| `research/locale-utf8-gist.md` | Verification of the cfillion Steam Deck locale/UTF-8 gist against macOS + Wine 12. |
| `research/garex.md` | Evaluation of GarEx (`takoyune/GarEx`) for Eushully ALF/AGF/BIN handling on this setup. |
| `research/garex/` | Local GarEx test workspace; heavy clone/venv/bridge/wineprefix contents are gitignored. |
| `wine-build-notes.md` | Detailed initial Wine 12.0-rc3 build, launch, and verification notes for `wine-local/` (historical details before/around the font + wow64cpu integration). |

Investigation-only generated contents (`re/tools/`, `re/work/`, `re/.venv*`, `e2e/bin/`, `e2e/.state/`, `e2e/artifacts/`, GarEx sample/wineprefix dirs) are gitignored and can be rebuilt locally.
