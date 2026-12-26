# Kamidori Alchemy Meister E2E harness (local Wine 12, Apple Silicon)

Status: **verified passing (2026-12-26)** - a single command launches the real game in an
isolated prefix, drives it with real injected mouse/key input, reaches the title screen,
opens **New Game** (Game Setting screen), clicks **Begin Game**, enters the prologue and
advances 7 distinct narration lines, captures screenshots/OCR/logs/diagnostics, and cleans
up every process for its prefix.

Verified run: `final-ume` (`investigation/e2e/artifacts/runs/final-ume`, total 87.0 s including fresh
prefix initialization, exit 0, 13/13 checks passed, 7 distinct prologue lines).
Before/after evidence for both font bugs is under `investigation/e2e/artifacts/font-overflow-before/`,
`investigation/e2e/artifacts/font-overflow-after/` and `investigation/e2e/artifacts/font-evidence/`.

---

## 1. What this proves

- The game runs under the local x86_64 WoW64 Wine 12.0-rc3 build (`.local/wine-12`) in a
  separate prefix `.wine-kamadori-e2e` (the coordinator's `.wine-kamadori` and the arm64
  work are never touched).
- A Win32 helper + an injected hook DLL drive and observe the game **from inside Wine**, so
  no macOS Accessibility or Screen Recording permission is needed.
- Real `SendInput` mouse clicks and `Enter` key presses reach the game: title -> New Game
  -> Begin Game -> prologue dialogue advances (screenshots + OCR + pixel stats + hook logs).
- Two font problems were diagnosed and fixed in the isolated prefix:
  1. **Begin Game crash** (`std::out_of_range` / `0x40000015`): the English patch asks for
     the full-width face `ＭＳ ゴシック`; IPAex-only ASCII mappings left it out of the
     game's font vector. Fixed by mapping both ASCII and full-width names.
  2. **Dialogue text overflow**: IPAexGothic is proportional and has different GDI metrics,
     so lines wrapped into 3 lines and the third spilled past the text box. Fixed by
     installing metric-compatible **UmeFont 670** and mapping both naming variants to it.

---

## 2. Layout

| Path | Purpose |
|---|---|
| `investigation/e2e/run.sh` | single-command scenario runner (`run-scenario` wrapper) |
| `investigation/e2e/e2e.py` | agent-friendly CLI: setup/start/status/windows/screenshot/click/key/type/move/wait/logs/envcheck/collect-debug/cleanup/run-scenario |
| `investigation/e2e/bin/kamihlp.exe` (source `src/kamihlp.c`) | Win32 helper: window tree/children/styles, inspect, foreground, processes, inject, launch, click/key/type/move/scroll, envcheck (locale + font metrics), BMP capture of GDI windows |
| `investigation/e2e/src/kamihook.dll` (source `kamihook.c`) | injected into `age.exe`: IAT patch of `Direct3DCreate9`, D3D9 vtable hooks, Present-frame readback (PNG/BMP), continuous latest-frame cache, VEH exception backtrace logger (`exception.log`), hook log/module map |
| `wine-local/build_wow64cpu_rosetta.py` | builds patched `wow64cpu.dll` (CodeWeavers CW HACK 20760 / wine-mirror PR #72 Rosetta workaround) from `third_party/wine/dlls/wow64cpu/cpu.c` into `.local/wine-12/wow64cpu_rosetta.dll` |
| `investigation/e2e/font_metrics.py` | TTF metrics probe (hhea/OS2/hmtx/cmap) used for font comparison |
| `wine-local/fonts/umefont/` | bundled UmeFont 670 TTFs + `license.html` (default profile) |
| `investigation/e2e/fonts/ipamona/` | bundled IPAMona 1.0.8 TTFs + license files (alternative profile) |
| `investigation/e2e/artifacts/` | run artifacts, final result, font before/after screenshots, `+font` trace excerpt, crash repro evidence |
| `investigation/e2e/bin/` | built binaries (gitignored, rebuilt on demand) |
| `.wine-kamadori-e2e/` | isolated Wine prefix (gitignored, recreated on demand) |

### Architecture

```
e2e.py (host Python)
  |-- drives isolated prefix .wine-kamadori-e2e (wineboot -u, patch_prefix.py, e2e registry patch,
  |     UmeFont/IPAMona copy, patched wow64cpu.dll, crash marker removal)
  |-- launches `wine age.exe` (cwd game/Kamadori, LC_ALL/LANG/LC_MESSAGES=ja_JP.UTF-8,
  |     WINEDLLOVERRIDES="mscoree,mshtml=;wow64cpu=n", KAMI_CAPTURE_DIR=run/work/capture)
  |-- injects kamihook.dll via kamihlp.exe inject (CreateRemoteThread + LoadLibraryW)
  |     |-- hook: patches age.exe IAT Direct3DCreate9 -> wraps IDirect3D9Ex / IDirect3DDevice9Ex
  |     |         vtables; on Present requests read back backbuffer via GetRenderTargetData,
  |     |         write BMP atomically; latest.bmp refreshed every 250 ms while latest.on exists
  |     |-- VEH: logs C++/fatal/AV exceptions with EBP chain, stack strings, LOGFONT structs
  |-- input/screenshots via kamihlp.exe (runs on the same "Kamadori" virtual desktop as age.exe)
  |-- samples foreground/unix CPU+RSS/prefix processes every 1.5 s into samples.jsonl
  |-- writes events.jsonl + events.log for every action; debug/ bundle; result.json
```

Virtual desktop / resolution: the isolated prefix keeps the virtual desktop `Kamadori`
(configured as 1280x800, `AppDefaults\age.exe\Explorer` = `Kamadori`,
`AppDefaults\kamihlp.exe\Explorer` = `Kamadori`). The game runs at 1280x720; its window is
at desktop (0,30) with client rect 1280x720. Screenshots are the game's 1280x720 backbuffer
(client pixels), and CLI `click x y` / `move x y` use those client/screenshot coordinates;
the CLI translates to desktop coordinates (+30 y) before calling `SendInput`. Use
`--desktop` to pass raw desktop coordinates.

---

## 3. Prerequisites

- macOS on Apple Silicon with Rosetta 2; workspace at `/Users/w/h_dev/kamadori`.
- Local Wine 12 build in `.local/wine-12` (`./wine-local/build-wine.sh`).
- Extracted game in `game/Kamadori` (`age.exe`, `agerc.dll`; read-only for this harness).
- `i686-w64-mingw32-gcc`, `x86_64-w64-mingw32-gcc` (Homebrew mingw-w64), `ffmpeg`,
  `tesseract` with `eng`+`jpn` languages, `python3`, `ps`, `curl`.
- ~40 MB free for bundled fonts; `investigation/e2e/artifacts/` is about 24 MB per kept run.

The isolated prefix is created automatically on first run (wineboot ~12 s) using
`wine-local/patch_prefix.py`, copying IPAex fonts from `.wine-kamadori` (or downloading
IPAex if missing), installing the e2e registry keys, bundled fonts and patched
`wow64cpu.dll`.

---

## 4. Build commands

All builds are reproducible and automatic (`compile_helpers` on `setup`/`start`/`run-scenario`
rebuilds when sources are newer):

```sh
i686-w64-mingw32-gcc -O2 -Wall -Wextra -municode -static -o investigation/e2e/bin/kamihlp.exe \
  investigation/e2e/src/kamihlp.c -luser32 -lgdi32 -lpsapi -static-libgcc
i686-w64-mingw32-gcc -O2 -Wall -Wextra -shared -o investigation/e2e/bin/kamihook.dll \
  investigation/e2e/src/kamihook.c -lpsapi -luuid -static-libgcc
python3 wine-local/build_wow64cpu_rosetta.py   # -> .local/wine-12/wow64cpu_rosetta.dll (native, no Wine builtin marker)
```

`setup` initializes/validates everything without launching the game:

```sh
python3 investigation/e2e/e2e.py setup                 # default --font-profile ume
python3 investigation/e2e/e2e.py setup --rebuild --update-prefix
```

---

## 5. Single-command E2E scenario

```sh
./investigation/e2e/run.sh                             # new timestamped run under investigation/e2e/artifacts/runs/
./investigation/e2e/run.sh --run-id final-ume --story-lines 6 --require-lines 3
./investigation/e2e/run.sh --winedebug trace           # +d3d9,+seh,+quartz,+font (large log, slower; use larger timeouts if needed)
./investigation/e2e/run.sh --font-profile ipaex        # legacy IPAex mapping: reproduces dialogue overflow
./investigation/e2e/run.sh --font-profile legacy-ascii # pre-fix ASCII-only mapping: reproduces Begin Game std::out_of_range crash
```

Options: `--font-profile {ume,ipamona,ipaex,legacy-ascii}`, `--attempts N` (launch retries),
`--winedebug {default,quiet,trace,custom} --winedebug-string STR`, `--max-log-mb N`,
`--title-timeout S`, `--settle-title S`, `--ui-retries N`, `--story-timeout S`,
`--story-lines N`, `--require-lines N`, `--no-ocr`, `--keep-running`, `--rebuild`.

Exit codes: `0` passed, `3` blocked (e.g. repro profiles that intentionally crash / overflow
still pass the generic checks but default `ume` is expected to exit 0), `1` harness/scenario
failure. `result.json` is always written to the run directory and `debug/result.json`.
The scenario always runs `cleanup` (prefix stop + verification) unless `--keep-running`.

### Verified final run (`investigation/e2e/artifacts/runs/final-ume`, from a deleted prefix)

- Status **passed**, exit 0, duration **87.04 s** (fresh prefix init ~16 s, envcheck ~5 s,
  first rendered frame 2.37 s after launch on attempt 1, 32 process samples, 75 events,
  wine log 231 958 bytes / 2 431 lines with `WINEDEBUG=fixme-all,err+all,+seh`).
- Checks (13/13): `helpers_built`, `game_files_present`, `isolated_prefix_ready`,
  `fonts_and_locale_ok`, `font_replacements_verified`, `game_renders_title_frame`,
  `game_window_present`, `title_screen_visible`, `new_game_screen_reached`,
  `story_start_reached`, `story_lines_advanced`, `no_crash_during_story`,
  `cleanup_no_prefix_processes`.
- Milestones and screenshots (paths relative to `investigation/e2e/artifacts/runs/final-ume/`):

| Milestone | Screenshot | Observed content / OCR |
|---|---|---|
| Title screen | `debug/screenshots/001-title.png` | Alchemy Meister: The God Captor title, menu Extra Stories / New Game / Load Data / Eushully's Room / Configuration / Quit; 1280x720; mean luma 132.5, nonblack 0.63 |
| New Game settings | `debug/screenshots/002-new-game-settings.png` | Game Setting screen (Version 2.0 Extra Maps, Version 2.0 Game Changes, Bonus Characters, Difficulty Normal/Hard, Inherit From Clear Data, New Game+ Bonus, Begin Game / Back / Default); captured from cached latest frame because static screens stop calling Present (OCR hits: cleardata, gamechanges, extra, begin, normal) |
| Begin Game -> prologue start | `debug/screenshots/004-story-start.png` | No crash; world map + message box: "Dir Lifyna. The world born from the union of human industry and the works of gods." (typewriter in progress at capture) |
| Prologue line 1 | `debug/screenshots/005-story-line-01.png` | "Using power and magic passed down through the ages, a growing city-state produces new inventions every day, desired by all" - 2 lines, inside box |
| Prologue line 2 | `debug/screenshots/006-story-line-02.png` | "Located inland, far from trade routes, and surrounded by many different races, it was once a poor border city." - 2 lines, inside box |
| Prologue line 3 | `debug/screenshots/007-story-line-03.png` | "But thanks to the hard work of its residents, it overcame its disadvantageous location." |
| Prologue line 4 | `debug/screenshots/008-story-line-04.png` | "They learned to gather the sparse resources from the forests and ground, and mastered the art of excavating ancient ruins." |
| Prologue line 5 | `debug/screenshots/009-story-line-05.png` | "Alchemists worked hard and it became a technological city, the likes of which had never been seen before." |
| Prologue line 6 | `debug/screenshots/010-story-line-06.png` | "A city crowded with countless workshops that came to be known as the Workshop City." |

`Enter` advances dialogue (one press reveals/advances; OCR text changes are verified between
captures). Space mostly toggles the message box visibility, so the scenario uses Enter.
`investigation/e2e/artifacts/final-result.json` and `investigation/e2e/artifacts/latest` (symlink to `runs/final-ume`)
give direct access.

---

## 6. Agent CLI: observe -> decide -> act -> verify

Run from the repository root. State commands print JSON (accept `--json` for consistency).
The CLI keeps an active run pointer in `investigation/e2e/.state/current.json`.

```sh
python3 investigation/e2e/e2e.py start [--winedebug default] [--attempts 3] [--font-profile ume]
python3 investigation/e2e/e2e.py status --json          # running, window, foreground, unix CPU/RSS, hook state, crash, latest frame
python3 investigation/e2e/e2e.py windows --children --json   # classes, titles, rects, client origin, styles, children, foreground
python3 investigation/e2e/e2e.py inspect 0x00010070 --json   # IsWindow, GetLastError, details, children
python3 investigation/e2e/e2e.py processes --json       # Wine PIDs/threads + unix CPU/RSS + other wine processes
python3 investigation/e2e/e2e.py envcheck --json        # ACP/OEMCP/LCID + GDI font selection, glyphs, TEXTMETRIC, extent
python3 investigation/e2e/e2e.py screenshot title       # fresh Present frame or latest cached frame -> PNG + OCR text
python3 investigation/e2e/e2e.py click 900 383 --capture settings   # client/screenshot coordinates; real SendInput
python3 investigation/e2e/e2e.py key enter --capture after-key
python3 investigation/e2e/e2e.py type "name"
python3 investigation/e2e/e2e.py move 640 360
python3 investigation/e2e/e2e.py wait 2.5
python3 investigation/e2e/e2e.py logs tail --which wine -n 40       # wine | hook | events | samples | all
python3 investigation/e2e/e2e.py collect-debug          # refresh debug/ bundle and print manifest + analysis
python3 investigation/e2e/e2e.py cleanup                # stop every process in this prefix, verify none remain
```

Verified example (from a live `start` run; truncated sample of real output):

```text
$ python3 investigation/e2e/e2e.py start --winedebug default
{"ok": true, "run_id": "20261226-172758", "run_dir": ".../runs/20261226-172758",
 "launch": {"rendered": true, "attempts": [{"attempt": 1, "rendered": true, "duration_s": 2.1}],
            "window": {"hwnd": "0x00010070", "title": "神採りアルケミーマイスター",
                       "rect": {"x":0,"y":30,"w":1280,"h":720}, "client": {"x":0,"y":30,"w":1280,"h":720}}}}

$ python3 investigation/e2e/e2e.py status --json
{"active": true, "running": true, "render_state": "present_intercepted",
 "game_window": {"hwnd":"0x00010070","class":"ARCGameEngine","title":"神採りアルケミーマイスター", ...},
 "foreground": {"class":"ARCGameEngine","exe":"age.exe", ...},
 "unix_processes": [{"unix_pid": 9244, "pcpu": 164.8, "rss_kb": 207488, ...}],
 "hook": {"flags": {"attached": true, "iat_patched": true, "device_hooked": true, "present": true, ...}},
 "crash": {"detected": false, ...}, "screenshots": []}

$ python3 investigation/e2e/e2e.py screenshot title2
{"ok": true, "rel_png": "debug/screenshots/002-title2.png", "source": "fresh",
 "stats": {"width":1280,"height":720,"mean_luma":86.74,"nonblack_ratio":0.6049}, ...}

$ python3 investigation/e2e/e2e.py click 900 383 --capture settings
{"ok": true, "click": {"requested":{"x":900,"y":413},"cursor":{"x":900,"y":413},
 "sendinput_ok":3,"sendinput_total":3,"win32_error":0,"foreground_class":"ARCGameEngine", ...},
 "screenshot": {"ok": true, "source": "latest_cached", "rel_png": "debug/screenshots/003-settings.png", ...}}

$ python3 investigation/e2e/e2e.py key enter --capture afterkey
{"ok": true, "key": {"sent":["enter"],"sendinput_ok":2,"sendinput_total":2,"win32_error":0}, ...}

$ python3 investigation/e2e/e2e.py collect-debug
{"ok": true, "file_count": 25, "crash_detected": false,
 "wine_log_analysis": {"notable": {"vulkan_missing":2,"display_settings":1,"rpcss":1}}, ...}

$ python3 investigation/e2e/e2e.py cleanup
{"ok": true, "cleanup": {"before": [...], "after": [], ...}}
```

Typical loop for an agent:

1. `status --json` - confirm `running`, `render_state`, foreground, crash flag.
2. `screenshot <label>` - inspect PNG (view the file) and/or OCR text; compare hashes/stats.
3. Decide the next action using observed pixels (client coordinates = screenshot pixels).
4. `click X Y --capture after-click` or `key enter --capture after-key`.
5. Verify with `status --json` / `logs tail` / `collect-debug`; `cleanup` when done.

Notes:
- Present only runs when the game redraws. Animated screens (title, prologue) answer fresh
  capture requests immediately; static screens (Game Setting) stop calling Present after
  the transition frame. The hook refreshes `capture/latest.bmp` every 250 ms while it is
  presenting, so a timed-out fresh request falls back to the cached latest frame
  (`"source": "latest_cached"`). Always check `source` and inspect the PNG.
- Clicking title menu items can require the menu to have faded in; the scenario waits
  1.5 s after title detection, moves the mouse first, holds clicks 90 ms, and retries up to
  `--ui-retries`.
- The helper's raw `screenshot --print <hwnd>` capture works for GDI windows (e.g. winedbg
  crash dialog) but can hang on wined3d windows; use the Present hook (the CLI
  `screenshot`) for the game.

---

## 7. Logging and debugging

### Per-run structured event log

Every harness action writes one JSON object per line to `debug/events.jsonl` plus a
human-readable `debug/events.log`:

`{"seq": 37, "ts": "2026-12-26T17:51:41.123+01:00", "ts_ms": ..., "run_id": "final-ume",
"level": "INFO", "event": "click", "step": "new_game", "x": 900, "y": 383,
"desktop_x": 900, "desktop_y": 413, "coordinate_space": "client", "button": "left",
"hold_ms": 90, "ok": true, "helper_args": ["click","900","413","left","90"],
"duration_ms": 412, "sendinput_ok": 3, "sendinput_total": 3, "win32_error": 0,
"cursor_before": {"x":870,"y":403}, "cursor_after": {"x":900,"y":413},
"foreground_before": {...}, "foreground_after": {"hwnd":"0x00010070","class":"ARCGameEngine",...},
"target_window": {"hwnd":"0x00010070","class":"ARCGameEngine","rect":{...},"client":{...}},
"screenshot": "debug/screenshots/002-new-game-settings.png", ...}`

Logged event types include `run_created`, `build_helpers`, `prefix_created`,
`prefix_warmup`, `patch_registry`, `install_profile_fonts`, `install_wow64cpu`,
`remove_crash_marker`, `launch_attempt`, `hook_inject`, `launch_success`,
`launch_attempt_failed`, `helper_call` (DEBUG), `step`, `wait`, `screenshot` (path, source,
dimensions, sha256, bytes, full OCR excerpt, crop OCR, mean luma, duration), `click`, `key`,
`type`, `move`, `story_line`, `scenario_blocked`, `collect_debug`, `stop_prefix`,
`run_finished`. Levels: DEBUG/INFO/WARN/ERROR (`--verbose`, `--log-level`). Helper results
include `SendInput` ok/total counts, `GetLastError`, cursor before/after, foreground
before/after, and duration.

### Wine/game diagnostics

- Full stdout+stderr of `wine age.exe` goes to `debug/logs/wine-game.log` via a reader thread
  that streams the pipe, records total/written bytes and truncates at `--max-log-mb`
  (default 200 MB, 400 MB for `trace`), marking truncation in logs and analysis.
- `WINEDEBUG` presets: `default` = `fixme-all,err+all,+seh` (~230 KB, 2.4k lines per run,
  includes exception traces), `quiet` = `-all`, `trace` = `fixme-all,err+all,+d3d9,+seh,+quartz,+font`
  (verified run `font-trace-ume`: 148 MB, 1.93 M lines, 44 s, all checks passed with
  `--settle-title 4 --ui-retries 6 --title-timeout 30`), `custom --winedebug-string`.
- `debug/wine-log-analysis.json`: line/level/channel counts, notable patterns
  (`unhandled_page_fault`, `unhandled_exception`, `seh_invalid_frame`, `quartz_autoplug_fail`,
  harmless `vulkan_missing`/`winebth`/`rpcss`/display settings), first occurrence line+text,
  non-harmless errors/warnings (deduped), crash-signature flag, embedded C++ exception
  analysis (`analyze_unhandled_cxx`: reads the thrown type from age.exe ThrowInfo ->
  `std::out_of_range`).
- `debug/logs/prefix-init.log` (wineboot + patch_prefix), `debug/logs/wineserver.log`,
  `debug/logs/wine-game-attemptN.log` if a launch retry happens.
- Crash marker `$$AGE.TMP`: removed before launch, state recorded in every snapshot
  (`debug/prefix-state.json`, `crash-info.json`, samples). Note the game creates the marker
  at startup and removes it on clean exit, so its presence during a live run is normal.

### Runtime / process observability

- `kamihlp.exe windows [--children] [--desktop NAME]`: `EnumWindows`/`EnumDesktopWindows` +
  `EnumChildWindows` with hwnd, pid, tid, exe path, class, title, rect, client origin/size,
  visible, enabled, iconic, style, exstyle, foreground flag, and child tree (used to read
  the winedbg "Program Error" dialog text).
- `kamihlp.exe inspect HWND`: `IsWindow`, `GetLastError`, details + children.
- `kamihlp.exe foreground`, `screen`, `processes --filter NAME` (Toolhelp snapshot with Wine
  pid, ppid, threads, exe).
- `samples.jsonl`: periodic (1.5 s) samples during CLI/scenario runs: foreground window and
  cursor, unix `ps` stats (pid, %CPU, RSS, elapsed, CPU time, state), prefix processes,
  crash marker, hook flags, latest frame mtime/size, wine log size.
- `debug/windows-tree.json`, `debug/processes.json` are live snapshots captured at
  `pre-cleanup`; `debug/processes-after-cleanup.json` records the post-cleanup state.
- `hook.log`: hook module map (`age.exe`, `d3d9.dll`, `agerc.dll`, ... base addresses), IAT
  patched, CreateDevice/Present interception ticks and flags (`hook-summary.json`).

### In-process exception capture (VEH)

`kamihook.dll` registers a vectored exception handler logging `0xe06d7363` (C++ throw),
`0x40000015` (fatal app exit), `0xc0000005`, `0xc000001d` into `capture/exception.log`:
exception code/flags/address/thread/tick/params, registers, EBP chain with return
addresses, stack strings, and `LOGFONT` structs (height, weight, charset, face bytes).
`debug/exception-log-analysis.json` resolves return addresses to `age.exe` RVAs and flags
font-related evidence (`invalid_vector_subscript`, `fullwidth_ms_gothic_logfont`,
`font_gdi_imports_in_throw_stack`). See section 8.

### Font/locale verification (`envcheck`, `font_check`)

`kamihlp.exe envcheck` reports ACP/OEMCP/LCIDs and for each requested face
(`MS Gothic`, `MS PGothic`, `MS UI Gothic`, `MS Mincho`, `MS PMincho`, `ＭＳ ゴシック`,
`ＭＳ 明朝`, `ＭＳ Ｐゴシック`, `ＭＳ Ｐ明朝`, `ＭＳ UIゴシック`, `ＭＳ ＵＩゴシック`,
`ＭＳ　ゴシック`, `ＭＳ　明朝`, `Meiryo`, `メイリオ`, `IPAexGothic`, `IPAexMincho`,
`Yu Gothic`): selected face, glyph ids for 神採り, `TEXTMETRICW` (tmHeight/ascent/descent/
internal+external leading/ave/max char width) and `GetTextExtentPoint32W` of a sample line.
`debug/font-locale-check.json` combines this with prefix font file hashes and the
`[Software\Wine\Fonts\Replacements]` registry section.

Verified in `final-ume`: ACP=932, OEMCP=932, LCID=0x0411; UmeFont files hash-match pinned
values; 15 registry replacements; all English + full-width + Meiryo aliases select the Ume
families with no `Arial Unicode MS` fallback and valid Japanese glyphs.

Locale / UTF-8 note: macOS provides native `ja_JP.UTF-8`, so the glibc
`LOCPATH`/locale-archive workaround in the cfillion Steam Deck gist is not needed here.
`LC_ALL`/`LANG` (exact spelling `ja_JP.UTF-8`) drive Wine's ACP/OEMCP 932 and LCID 0x0411;
without them Wine falls back to en-US/1252/437 until the next configured launch. Wide
Win32 file APIs and the Japanese save path (`神採りアルケミーマイスター/SAVE`) round-trip
correctly; see `../investigation/research/locale-utf8-gist.md`. For debugging use
`WINEDEBUG=+nls,+file,+msgbox` (or `--winedebug-string`).

### Debug bundle (`collect-debug` / always collected)

`debug/` per run contains: `events.jsonl`, `events.log`, `samples.jsonl`, `logs/`
(`wine-game.log`, `prefix-init.log`, `wineserver.log`, retry logs), `screenshots/`
(PNG + full OCR `.txt` + `.dialogue.txt`/`.settings.txt`), `hook.log`, `hook-summary.json`,
`latest.meta`, `exception.log` (if any) + `exception-log-analysis.json`, `crash-info.json`,
`font-locale-check.json`, `prefix-state.json` (marker, SAVE files with sizes/hashes/heads,
registry excerpts, font file hashes, wow64cpu hash, game hashes), `environment.json`,
`windows-tree.json`, `processes.json`, `processes-after-cleanup.json`,
`wine-log-analysis.json`, `state.json`, `result.json`, `debug-manifest.json` (file list and
count; 48 files in `final-ume`). `collect-debug` prints the manifest plus wine log analysis
and crash info; it avoids spawning helper processes after cleanup (uses cached snapshots).

---

## 8. Font investigation A: Begin Game crash (`std::out_of_range`, historical font crash)

**Reproduction.** With the pre-fix prefix (only ASCII `MS Gothic`/`MS Mincho` ->
`IPAexGothic`/`IPAexMincho`), clicking **Begin Game** on the New Game settings screen
reproduces reliably (`./investigation/e2e/run.sh --font-profile legacy-ascii --run-id crash-repro-legacy-ascii`,
verified exit 3, 31.4 s): the screen freezes, a winedbg "Program Error" dialog appears,
`$$AGE.TMP` remains, and the wine log shows
`wine: Unhandled exception 0x40000015 in thread 70 at address 00566C2A`.
This is *not* the historical `Exception c0000005`: no access violation occurs and IPAex
fonts/locale are loaded. The legacy `External Fonts` registry fix is ignored by Wine 12;
our prefix uses `Software\Wine\Fonts\Replacements` + Fonts dir + ja-JP locale and passes
all font/locale checks (ACP 932, LCID 0x0411, IPAex fonts present, all fonts resolve).

**VEH evidence** (`investigation/e2e/artifacts/font-evidence/new-game-crash-legacy-ascii/exception.log`,
`exception-log-analysis.json`, `crash-info.json`, `wine-game.log`, `result.json`):

- `EXC code=0xe06d7363 flags=0x1 params=3 p0=0x19930520 p1=0x0026ef20 p2=0x005b2f90`;
  reading the ThrowInfo at `0x5b2f90` in `age.exe` resolves catchable types to
  `.?AVout_of_range@std@@` -> uncaught **`std::out_of_range`** -> `abort()` ->
  `0x40000015`.
- EBP chain: `0x55822c` (`__CxxThrowException`), `0x556921` (`_Xout_of_range` caller),
  `0x4517f8`, `0x451bdd`, `0x45bd86`, `0x45c218`, `0x41c576`, `0x48fd93`, `0x55a55a`.
- `0x4517ee` pushes `"invalid vector<T> subscript"`; `0x4517d4` calls `0x423a50`, which
  searches `this+0x313c0` (the game's font-family vector built by
  `EnumFontFamiliesExA(charset=SHIFTJIS_CHARSET)` in `0x458040`) for a LOGFONT face name
  and returns `-1` when absent; the game then does `vector.at(-1)`.
- VEH `LOGFONT` capture: `height=-21 weight=700 charset=0x01 face=\x82l\x82r \x83S\x83V\x83b\x83N`
  = **`ＭＳ ゴシック`** (full-width MS Gothic, bold). Stack also holds the button help text
  `"Begin the game with the current settings."`.
- Disassembly of the throwing function (`0x4517..`) calls `GDI32!CreateFontIndirectA`,
  `SelectObject`, `GetTextMetricsA`, `GetGlyphOutlineA`.

**Root cause.** The English patch requests the full-width Japanese face `ＭＳ ゴシック`
(confirmed independently by `+font` tracing and community research). Wine's replacement
matching is not name-normalised; an ASCII-only `"MS Gothic"` key does not cover
`"ＭＳ ゴシック"`. The missing face is absent from the enumerated font list, and the
game's lookup bug throws.

**Fix.** Install metric-compatible fonts and register replacements for both ASCII and
full-width names. First verified with ASCII+full-width IPAex mappings (crash gone,
overflow remained), then IPAMona (crash gone, overflow gone), final default: **UmeFont 670**
(see section 9). `--font-profile legacy-ascii` reproduces the crash; `--font-profile ume`
passes.

---

## 9. Font investigation B: dialogue text overflow out of the message box

**Before evidence** (`investigation/e2e/artifacts/font-overflow-before/`, produced by
`./investigation/e2e/run.sh --font-profile ipaex --run-id font-before-ipaex`, exit 0, 54.95 s):
`005-story-line-01.png`, `006-story-line-02.png`, `007-story-line-03.png` show 3 text lines
with the third line drawn across/below the lower border of the dialogue box (e.g.
"Located inland, far from trade routes, and surrounded / by many / different races, it was
once a poor border city." with the third line clipped). Resolution/virtual desktop:
1280x720 game client inside `Kamadori` virtual desktop (1280x800 configured, window at
0,30); text box interior approx x 210..1070, y 512..632.

**Diagnosis.**

- `+font` trace with Ume (`investigation/e2e/artifacts/font-evidence/wine-font-trace-umefont.log`, from
  `--winedebug trace --settle-title 4 --ui-retries 6 --title-timeout 30`, exit 0, 44.3 s,
  148 MB log): 120 `add_family_replacement` mapping lines, **0 `Skip this replacement`**
  lines; the game actually calls `font_SelectFont` for **`\ff2d\ff33 \30b4\30b7\30c3\30af`
  (ＭＳ ゴシック) 4 779 times at h=-22 weight=700 (bold)** and 2 370 times at h=-21 weight=700,
  plus `ＭＳ 明朝` (`\ff2d\ff33 \660e\671d`) 27 times. Both full-width names and ASCII names
  are mapped; Meiryo/メイリオ map to Ume UI Gothic.
- Metrics comparison (`investigation/e2e/artifacts/font-evidence/font-metrics.json`, helper envcheck at
  lfHeight=-20, `investigation/e2e/font_metrics.py` on the TTFs):

| Face (mapping) | tmHeight / ascent / descent | ave char width | sample extent (61 ASCII chars) | TTF hhea ratio / win ratio | ASCII avg advance | A / i / m / 神 |
|---|---|---|---|---|---|---|
| IPAexGothic (old) | 22 / 18 / 4 | 9 | 598x22 | 1.0 / 1.0757 | 0.5355 em (proportional) | 0.637 / 0.270 / 0.871 / 1.0 |
| IPAexMincho (old) | 24 / 18 / 6 | 10 | 627x24 | 1.0 / 1.1948 | 0.5390 em | 0.724 / 0.301 / 0.897 / 1.0 |
| IPAMonaGothic | 20 / 18 / 2 | 10 | 602x20 | 1.0 / 1.0 | 0.5000 em (fixed) | 0.500 / 0.500 / 0.500 / 1.0 |
| IPAMonaPGothic | 21 / 18 / 3 | 8 | 535x21 | 1.0 / 1.0 | 0.4583 em | 0.633 / 0.211 / 0.734 / 1.0 |
| **Ume Gothic (default)** | **20 / 17 / 3** | **10** | **610x20** | **1.0 / 1.0** | **0.5000 em (fixed)** | **0.500 / 0.500 / 0.500 / 1.0** |
| **Ume P Gothic** | **20 / 17 / 3** | **8** | **538x20** | **1.0 / 1.0** | **0.4583 em** | **0.633 / 0.211 / 0.734 / 1.0** |
| **Ume Mincho / P Mincho** | 20 / 17 / 3 | 10 / 8 | 610x20 / 526x20 | 1.0 / 1.0 | 0.500 / 0.457 em | fixed / proportional |

- Conclusion: the overflow is caused by using IPAexGothic for the MS Gothic family
  (proportional Latin, larger win metrics -> tmHeight 22/24 vs 20, different wrap widths)
  and by missing full-width aliases; it is not a missing-font fallback (envcheck shows the
  IPAex mappings resolve `ＭＳ ゴシック`/`ＭＳ 明朝` to IPAexGothic/IPAexMincho), locale,
  DPI or antialiasing. UmeFont 670 is metric-compatible with the MS Gothic/Mincho families
  (fixed 0.5 em ASCII, 1.0 em CJK, win/hhea line height 1.0), matching the community
  investigation/research/Proton choice.

**Fix implemented (repeatable, isolated prefix only).**

- Bundled fonts in `wine-local/fonts/umefont/`: `ume-tgo4.ttf` (Ume Gothic),
  `ume-pgo4.ttf` (Ume P Gothic), `ume-ugo4.ttf` (Ume UI Gothic), `ume-tmo3.ttf`
  (Ume Mincho), `ume-pmo3.ttf` (Ume P Mincho) + `license.html`. Source: Debian
  `fonts-horai-umefont_670.orig.tar.xz`
  (`https://deb.debian.org/debian/pool/main/f/fonts-horai-umefont/fonts-horai-umefont_670.orig.tar.xz`,
  sha256 `49ecb8f556c2448687d27bb485009ce51b90df26bb4f0c24c9e63b170c647c81`); bundled TTF
  sha256s are pinned in `IPAMONA`/`UMEFONT_FONTS` in `investigation/e2e/e2e.py`. UmeFont license:
  "Unlimited permission is granted to use, copy, and distribute it, with or without
  modification, either commercially and noncommercially. THESE FONTS ARE PROVIDED 'AS IS'
  WITHOUT WARRANTY." (`license.html`). IPAMona 1.0.8 (winetricks tar.gz sha256
  `ab77beea3b051abf606cd8cd3badf6cb24141ef145c60f508fcfef1e3852bb9d`, IPA Font License 1.0 +
  M+ license) remains available under `investigation/e2e/fonts/ipamona/` via `--font-profile ipamona`.
- `install_profile_fonts()` copies the profile's TTFs into
  `.wine-kamadori-e2e/drive_c/windows/Fonts/` (verifying hashes) and removes other
  profile fonts; `patch_e2e_registry()` rewrites
  `[Software\Wine\Fonts\Replacements]` exactly with the profile's mappings written in
  Wine's escaped `\xNNNN` registry form (Wine rewrites non-ASCII names that way; raw UTF-8
  keys are normalised/duplicated otherwise). Default `ume` mappings (15): `MS Gothic`,
  `ＭＳ ゴシック`, `ＭＳ　ゴシック` -> `Ume Gothic`; `MS PGothic`, `ＭＳ Ｐゴシック` ->
  `Ume P Gothic`; `MS UI Gothic`, `ＭＳ UIゴシック`, `ＭＳ ＵＩゴシック`, `Meiryo`,
  `メイリオ` -> `Ume UI Gothic`; `MS Mincho`, `ＭＳ 明朝`, `ＭＳ　明朝` -> `Ume Mincho`;
  `MS PMincho`, `ＭＳ Ｐ明朝` -> `Ume P Mincho`. IPAex fonts stay installed (unmapped,
  used only if called by name).
- After font changes the harness stops the prefix (`wineserver -k` scoped to
  `.wine-kamadori-e2e`), deletes `$$AGE.TMP` (stale per-user save state: none exists in the
  fresh prefix), and restarts, so `CHECKCONFIG` re-evaluates the font list.

**After evidence** (`investigation/e2e/artifacts/font-overflow-after/`, from `final-ume`):
`005-story-line-01.png` shows "Using power and magic passed down through the ages, a growing
/ city-state produces new inventions every day, desired by al" in 2 lines fully inside the
box; `006-story-line-02.png` shows the same sentence as before in 2 clean lines:
"Located inland, far from trade routes, and surrounded by many / different races, it was
once a poor border city." OCR accuracy also improves (final run reads whole sentences,
e.g. line 4 "They learned to gather the sparse resources from the forests and ground, and
mastered the art of excavating ancient ruins.").

**Integrated into `wine-local/` (verified).**

1. `wine-local/configure-prefix.sh` now installs the five UmeFont 670 TTFs from
   `wine-local/fonts/umefont/` into the prefix Fonts directory; `patch_prefix.py` replaces the
   `[Software\Wine\Fonts\Replacements]` section with the 15 mappings (Wine `\xNNNN` escaped
   keys for full-width/Meiryo names), sets the `Kamadori` desktop to 1280x800, and adds the
   `wow64cpu=native` override.
2. The Rosetta/WoW64 workaround builder now lives at `wine-local/build_wow64cpu_rosetta.py`;
   it builds `.local/wine-12/wow64cpu_rosetta.dll`, which `configure-prefix.sh` installs as
   the prefix's `drive_c/windows/system32/wow64cpu.dll`. `wine-local/run-game.sh` and
   `verify.sh` export `WINEDLLOVERRIDES=mscoree,mshtml=;wow64cpu=n`; the harness keeps its
   own isolated-prefix copy and `WINEDLLOVERRIDES` handling identical to this.
3. Verified after integration: `./wine-local/configure-prefix.sh && ./wine-local/verify.sh`
   passes on `.wine-kamadori`, and `./investigation/e2e/run.sh --run-id final-integrated` passes 13/13
   checks in 70.4 s using the shared fonts/builder. (The `final-ume` run is the original
   pre-integration baseline; both runs pass.)
4. Note: the old `ipaexg.ttf`/`ipaexm.ttf` files may remain in an existing prefix's Fonts
   directory (unmapped); they are harmless. `configure-prefix.sh` runs a warm-up `wine cmd`
   before installing the patched `wow64cpu.dll`, because Wine's prefix update step would
   otherwise restore the stock DLL on the next launch.

---

## 10. Known limitations / notes

- **Rosetta/WoW64 bug (WineHQ 60494 / Gcenx #172):** unpatched Wine 12.0-rc3 crashes or
  hangs at random under Rosetta 2 (`wow64cpu.dll` 64-bit thunk running in 32-bit mode).
  Both `.wine-kamadori-e2e` and `.wine-kamadori` now get the patched `wow64cpu.dll` via
  `configure-prefix.sh`/`setup`, plus `wow64cpu=n`; do not revert to the stock DLL. If a
  prefix is recreated with `wineboot` manually, rebuild/reinstall the patched DLL again.
- **Static screens stop Present:** `screenshot` falls back to the cached `latest.bmp` when
  no Present occurs within the timeout; inspect `source` and the PNG.
- **`???????` labels on the Game Setting screen** are present in the English-patched game
  data (untranslated/missing placeholder strings), not a font failure or overflow; they are
  unchanged across IPAex, IPAMona and UmeFont.
- **Movies / quartz:** Wine logs `quartz:autoplug Failed to create filter for "MPEG-I
  Stream Splitter"` at startup because the Wine build has `--without-gstreamer`; it does
  not prevent New Game or the prologue, but in-game MPEG movies will not play.
- **Audio** is not verified by the scenario.
- **OCR** on stylized game text is noisy; assertions use lenient keywords, pixel stats,
  hashes and VEH/log evidence, and screenshots are kept for visual inspection.
- **Space vs Enter:** Enter advances narration reliably; Space mostly toggles the message
  box. The scenario uses Enter.
- **Trace logging** (`+d3d9,+font,+seh,+quartz`) produces ~150 MB and ~2x slower startup;
  the verified trace run needed `--settle-title 4 --ui-retries 6 --title-timeout 30`.
  Default preset (`+seh`) keeps logs ~230 KB.
- **First prefix creation race:** `wineboot -u` finishes asynchronously; the harness runs a
  warm-up `wine cmd /c exit` with default overrides, then stops the prefix and installs the
  patched `wow64cpu.dll`/fonts/registry, avoiding Wine overwriting the patched file during
  prefix finalisation.
- **Filenames in helper outputs:** paths use Windows `\` separators (`Z:\...`); the Python
  CLI converts where needed.
- **Game directory** `game/Kamadori` is never modified; saves/config live only in the
  isolated prefix.
- **E2E display layout:** the end-goal prefix uses native fullscreen without a Wine virtual
  desktop, while this harness keeps its isolated prefix on the 1280x800 `Kamadori` virtual
  desktop (game window 1280x720) for stable click coordinates and Present-hook captures.
  To keep that layout, the harness removes the game's `SYS4REG.INI` from the isolated
  prefix before launching; the end-goal `patch_prefix.py` writes fullscreen display
  settings there instead.

---

## 11. Troubleshooting

- `no active run`: run `python3 investigation/e2e/e2e.py start` or `./investigation/e2e/run.sh` first (or pass
  `--run-dir`).
- Prefix stuck / stale state: `python3 investigation/e2e/e2e.py cleanup` (or
  `WINEPREFIX=$PWD/.wine-kamadori-e2e .local/wine-12/bin/wineserver -k`), then remove
  `.wine-kamadori-e2e` for a from-scratch init. Never run `wineserver -k` without
  `WINEPREFIX` set to the e2e prefix; other Wine installs on the machine are unrelated.
- Crash dialog `前回正常終了しませんでした。` / `$$AGE.TMP`: the harness removes the marker
  before every launch and on retry; for manual runs delete
  `.wine-kamadori-e2e/drive_c/users/w/AppData/Local/Eushully/神採りアルケミーマイスター/$$AGE.TMP`.
- Launch crashes at `wow64cpu.dll` / no window: check the patched DLL hash in
  `debug/prefix-state.json` (`patched_active` must be true) and rerun `e2e.py setup`.
- Font changes not taking effect: ensure prefix processes are stopped before editing
  registry/fonts (`setup` does this), verify `debug/font-locale-check.json` (`all_ok`), and
  use `--winedebug trace` to see `add_family_replacement` / `Skip this replacement` lines.
- Scenario blocked at New Game with crash: inspect `debug/crash-info.json`,
  `debug/exception-log-analysis.json` and `debug/font-locale-check.json`; compare with the
  legacy-ascii repro (`investigation/e2e/artifacts/font-evidence/new-game-crash-legacy-ascii/`).

---

## 12. Next steps

- UmeFont mapping + full-width registry entries and the patched `wow64cpu.dll` builder are
  now integrated into `wine-local/configure-prefix.sh` / `patch_prefix.py`; the E2E run
  `final-integrated` verifies the shared assets. The harness still keeps its own isolated
  prefix/profile logic for the `ipaex` and `legacy-ascii` repro profiles.
- Extend the scenario past the prologue into first gameplay (map movement, menus, saving)
  and verify save-file creation/load; add battle/save smoke checks. Note quartz/MPEG movie
  playback remains unavailable without winegstreamer.
- Long-run stability: the Rosetta workaround is not a 100% guarantee upstream; monitor the
  launch-retry counter (`attempts`) across runs and consider upstreaming/rebuilding
  `wow64cpu` with the workaround for all prefixes.
- Optional: replace OCR heuristics with a template/pixel classifier for menu buttons and
  add accessibility-free text extraction if the game's text memory can be read.
- `.gitignore`: `investigation/e2e/.gitignore` ignores `bin/`, `.state/`, `artifacts/`, `__pycache__/`.
  Root `.gitignore` now includes `/.wine-kamadori-e2e/`. If the verified run/evidence
  artifacts should be tracked, un-ignore `artifacts/` selectively.
