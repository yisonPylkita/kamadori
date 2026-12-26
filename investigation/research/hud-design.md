# HUD redesign: survey of leading overlays

## Goal

Improve the Kamidori performance HUD (injected into CrossOver's D3D9 game process) using the conventions of current performance overlays: clearer hierarchy, useful frame-pacing and CPU metrics, multiple detail levels, and native-resolution styling.

## Survey of leading tools (2025-2026)

| Tool | What it exposes | UX / presentation patterns |
|---|---|---|
| **MangoHud** (Linux / Steam Deck) | FPS, frametime, 1% / 0.1% lows from frame costs, frame-timing graph (line, detailed, dynamic y-axis, histogram), CPU load and per-core load (`core_load`, `core_bars`, `cpu_max_core_load`), process memory (`procmem`) and system RAM, resolution/refresh rate, API/engine, optional logging to CSV with percentile summary | FPS sampling defaults to 500 ms; presets 1-4 (FPS only, horizontal, extended, high detail); hotkeys for toggle/preset/position/logging; configurable colors, alpha, round corners, compact mode, text outline |
| **Steam / Steam Deck overlay performance monitor** | 4 detail levels (FPS only; FPS details + min/max + graph; + CPU/GPU utilization; full CPU/GPU/RAM incl. per-core), 1 s average FPS, `↓Min` (worst frame that second, turns red below half average), 90 s green FPS graph with red dips, CPU average + busiest core (`↑Max`), RAM/VRAM | Emphasizes that single long frames cause micro-stutter even when average FPS is high; average CPU hides single-core bottlenecks; size/position/hotkeys configurable in Steam settings |
| **NVIDIA App overlay / FrameView** | FPS, 1% low, frametime, GPU/CPU utilization, GPU clock/temp/power, PC/render latency (Reflex), display mode tags | Minimal, configurable stats view; `Alt+R` toggles stats; `Alt+Shift+R` cycles layouts; FrameView computes 1% low as average of slowest 1% frames |
| **Intel PresentMon** | Frame Time, CPU Busy/Wait, GPU Busy/Wait/Time, display latency, 1% / 0.1% lows, rolling averages, histograms, CSV capture | Shows bottleneck diagnosis by comparing GPU Busy to frame time; separates generated vs rendered frames |
| **RTSS / MSI Afterburner / CapFrameX** | Frametime graph, 1% / 0.1% lows (average vs time-integral definitions), min/avg/max, huge metric list (GPU/CPU/memory/IO) | OSD editor with fonts, colors, shadows, separators, per-application profiles; D3D9/OpenGL/Vulkan/12 hooks |

Common patterns across the leading tools:

- **Frametime is the primary metric**; FPS is derived from it and percentile lows come from slowest frames, not averaged FPS.
- **Percentile lows + a rolling frametime graph** expose stutter that average FPS hides.
- **CPU needs both aggregate and per-core context**; showing the busiest core is as important as total load.
- **Show both process and system memory**, plus display/API context (resolution, refresh, API).
- **Detail levels (presets)** are standard: a tiny FPS pill for normal play, a detailed view for diagnosis.
- **Toggle + preset hotkeys** are expected; **native-resolution, unobtrusive styling** with color thresholds and monospace/tabular values.

## What is measurable for Kamidori under CrossOver

Kamidori is a 32-bit Direct3D 9 game rendered through wined3d/OpenGL under CrossOver. From inside the injected process we can reliably obtain:

- **Frame timing** from the D3D9 `Present` hook: frame interval, FPS (mean over a 1 s rolling window for immediate feedback, updated 5×/s), 1% low and 0.1% low (average FPS of the slowest 1% / 0.1% frames over a 10 s rolling window), and the last 180 frames for the graph.
- **Process CPU** via `GetProcessTimes` (combined cores, e.g. `0.84c (84%)`), plus **system-wide CPU and per-core utilization** via `NtQuerySystemInformation(SystemProcessorPerformanceInformation)` (Wine implements this on macOS with `host_processor_info`), including the busiest core (`Peak`).
- **Memory**: process working set via `GetProcessMemoryInfo` and system used/total via `GlobalMemoryStatusEx`.
- **Display/API context**: `D3D9`, screen resolution and refresh via `EnumDisplaySettingsW` / `GetSystemMetrics` (1440×900 @ 60 Hz on this Mac).

Not reliably available inside this Wine guest: GPU utilization / GPU busy / VRAM, temperatures, fan speeds, clocks, package power, Reflex-style render latency, frame-generation detection. Those require host/vendor APIs that the D3D9/wined3d path does not expose (Apple's Metal Performance HUD also does not attach to this path, and DXVK renders black for this game). The redesign focuses on what is measurable and actionable for Kamidori's main symptom (single-core CPU load and frame pacing).

## Redesign

### Information hierarchy (Full preset)

1. **Header**: `KAMIDORI HUD` brand with warm-gold accent bar; right side shows `D3D9 · 1440×900 · 60 Hz`.
2. **Hero row**: large color-coded FPS number (rolling 1 s average, `≥93%` of refresh green, `≥45%` yellow, below red) with `FPS` label; three stat cells on the right separated by vertical dividers: `FRAME TIME` (latest frame, same color thresholds relative to refresh target), `1% LOW`, `0.1% LOW` (10 s rolling window).
3. **CPU / MEM rows**: `Game 0.84c (84%)`, `System 18% (1.44/8c)`, `Peak C6 45%` (busiest core highlighted), and `Game 270 MB` / `System 10.0 / 16.0 GB (62%)`.
4. **Per-core grid**: one compact cell per core with core name (`C0`…), right-aligned colored percentage, and a utilization bar (green ≤50%, yellow ≤85%, red >85%); the busiest core's label is gold.
5. **Frametime graph**: filled area/column graph of the last 180 frames (right-aligned newest), scaled 0–2× refresh interval with a dashed target line (16.7 ms at 60 Hz); green ≤1.08× target, yellow ≤1.5× target, red above. The graph header shows `FRAMETIME` and `target 16.7 ms`.
6. **Footer**: `FPS 1 s avg · lows 10 s window` and `F10 toggle · F9 detail`.

### Presets and hotkeys

| Preset | Size (logical px) | Content |
|---|---|---|
| **Full** (default) | 560×283 | Header, FPS hero + 3 stats, CPU/MEM, per-core grid, frametime graph, footer |
| **Compact** | 560×205 | Header, FPS hero + 3 stats, frametime graph, footer |
| **Minimal** | 252×64 | Compact pill: colored accent bar, large FPS, frame time |

- `F10` or `Ctrl+Shift+H`: show/hide HUD
- `F9` or `Ctrl+Shift+M`: cycle detail preset Full → Compact → Minimal → Full

### Styling and windowing

- Rendered by a separate owned (`GWLP_HWNDPARENT` = game window), topmost, click-through (`WS_EX_TRANSPARENT` + `HTTRANSPARENT`), no-activate, layered (`alpha 238/255`) window with rounded corners (`CreateRoundRectRgn` + `SetWindowRgn`), so it never scales with the game's 800×600 backbuffer and stays above the game through clicks.
- Native-res GDI text in **Bitstream Vera Sans** (bundled with CrossOver/Wine) with grayscale antialiasing; dark blue-black panel (#0D1016), subtle card/graph background, thin border and dividers, warm gold accent to match Kamidori's palette.
- UI repaints at most 5×/sec (metrics interval 200 ms); FPS uses a 1 s rolling window, percentile lows use a 10 s rolling window; measured CPU overhead with HUD Full on vs hidden is ~1–2% (within process noise).

## Verification

- Launched via the CrossOver Home path (`cxmenu --start` with locale vars unset): game boots at 1440×900 with correct Japanese settings/saves, loads save 004 into world map (~61 FPS gameplay).
- Full/Compact/Minimal screenshots captured at full Retina resolution; text crisp, unclipped, and readable.
- `F10`, `Ctrl+Shift+H`, `F9`, `Ctrl+Shift+M` all verified via HUD log and screenshots; HUD stays visible immediately after clicks on title/load screens and in world map.
- Saves verified byte-identical before/after testing; forced-kill marker cleaned.

## References

- MangoHud: https://github.com/flightlessmango/MangoHud and `data/MangoHud.conf`
- Steam Support, "Understanding the In-Game Overlay Performance Monitor": https://help.steampowered.com/en/faqs/view/3462-CD4C-36BD-5767
- NVIDIA App overlay / FrameView: https://www.nvidia.com/en-us/software/nvidia-app/ and FrameView user guide
- Intel PresentMon: https://github.com/GameTechDev/PresentMon
- CapFrameX metric definitions: https://www.capframex.com/blog/post/Explanation%20of%20different%20performance%20metrics
- RTSS / MSI Afterburner
