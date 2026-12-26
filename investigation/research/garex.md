# GarEx evaluation for Kamidori (2026-12-26)

Evaluated repository: <https://github.com/TakoYune/GarEx> (clone URL `https://github.com/takoyune/GarEx.git` redirects here).
Commit tested: `e4b08d181ce562d8a7a228a0ad81cd8bc6a08729` (2026-10-27, `main`, tag `v0.1.1` = `ac9addea94`).
Everything writable lives under `investigation/research/garex/`; game archives were only read.

---

## 1. Verdict

**Do not add GarEx to the Kamidori workflow now.** It has **no Eushully support in its pure-Python code**: ALF/AGF are reachable only through a C# bridge that wraps upstream GARbro assemblies. That bridge is **not published anywhere** (0 GitHub releases, 0 CI artifacts, PyPI wheel and sdist contain only `_bridge/.gitkeep`, and `tools/fetch_bridge.py` points at the empty releases page). Building it requires Windows Visual Studio Build Tools + .NET Framework 4.6 MSBuild.

I did compile and run the bridge on this Mac (GARbro v1.5.44 DLLs + local .NET 8 Roslyn `csc` + Wine 12.0-rc3 + wine-mono 11.3.0 in an isolated prefix). Result: the bridge starts and **standalone AGF -> PNG/BMP conversion works** (7/7 real non-BMP AGF files converted, visually verified), but **ALF archive listing/extraction fails** under wine-mono because GARbro's memory-mapped `ArcView` misreads data, and **ALF creation is refused** by GARbro (`CanWrite=false`). So on macOS GarEx currently gives nothing for ALF archives, nothing for BIN scripts and nothing for `patch/` repacking.

What it is good for here: one working AGF -> PNG converter setup (kept under `investigation/research/garex/`), and as a design reference. Re-evaluate only if prebuilt bridge binaries appear **and** we have a real Windows/.NET Framework environment (Windows VM), or if Eushully formats get a native port (not planned in `docs/ENGINE_STATUS.md`).

---

## 2. What GarEx is (verified facts)

| Item | Value | Source |
|---|---|---|
| Repo | `takoyune/GarEx`, MIT (LICENSE: "Copyright (c) 2026 TakoYune; portions 2011-2023 morkt (GARbro)"; GitHub API reports `NOASSERTION`, PyPI says MIT) | repo, GitHub API |
| Created / last push | 2026-10-26 / 2026-10-27 (last commit 2 months before this evaluation) | `gh api repos/takoyune/GarEx` |
| Activity | 30 commits (first 2026-10-25), 1 contributor (`takoyune`, display name "Mizutani Yume"), 2 stars, 0 forks, 0 issues/PRs | `gh api .../contributors`, `.../commits` |
| Releases | 0 GitHub Releases, 0 Actions artifacts; tags `v0.1.0`, `v0.1.1` exist in git | `gh api .../releases`, `.../actions/artifacts` |
| CI | 9 runs, 6 success / 3 failure; `windows-latest` + `ubuntu-latest`, Python 3.10-3.13; no macOS job | `.github/workflows/ci.yml`, `gh run list` |
| PyPI | `garex 0.1.1`, uploaded 2026-10-27, `requires-python >=3.10`, wheel 122,496 bytes (33 files, sha256 `1a4fd7dd...`), sdist 71 files, zero runtime deps | pypi.org JSON, wheel/sdist listing |
| Code size | 3,186 lines `src/`; native decoders 1,740 lines (RPA, XP3, INT, SAR/NSA); rest is CLI/API/router/bridge client | `wc -l`, `git ls-files` |

Structure: `src/garex/backends/native/formats/{rpa,xp3,int,nscripter}.py` (5 tags: `INT`, `SAR`, `NSA`, `RPA`, `XP3`), `backends/bridge.py` (JSON-lines client for `garex-bridge.exe`), `bridge/Program.cs` (C# shim, 826 lines, links `GameRes.dll` + `ArcFormats.dll` from morkt/GARbro master `b09ee4570c`, pinned in `tools/build_upstream.ps1` / `CHANGELOG.md`), `tools/build_upstream.ps1` + `tools/build_bridge.ps1` (Windows MSBuild), `tools/fetch_bridge.py`, docs (`ENGINE_STATUS.md`, `FORMAT_TRACKER.md` with 831 rows).

Docs vs reality:

* `README.md` says "Pure Python for mainstream engines, 800+ formats via universal bridge ... on Windows (or Linux via Wine)". The 800+ catalog and **all Eushully formats are bridge-only**; `grep -rn -i 'eushully|\balf\b|agf' src/` returns **nothing**. The Python source contains no Wine invocation at all (`BridgeClient._ensure_process` runs `subprocess.Popen([str(self.bridge_path)])`); only two README lines mention Wine.
* `bridge/README.md` says the compiled bridge is "bundled inside the `garex` wheel". It is not: both the 0.1.1 wheel and sdist contain only `src/garex/_bridge/.gitkeep`.
* `tools/fetch_bridge.py` tells users to "download the pre-built bridge release from https://github.com/TakoYune/GarEx/releases". That page has 0 releases and 0 artifacts, so the script cannot succeed for anyone; `find_bridge_exe()`'s own error message repeats the same dead-end instruction.
* `docs/ENGINE_STATUS.md` lists Eushully `ALF`, `AGF` as "Read/Extract yes, **Repack: Planned**". There is no repack code anywhere: upstream GARbro's `AlfOpener.CanWrite` is `false` (verified in `ArcFormats/Eushully/ArcALF.cs`, v1.5.44 and master), and a live bridge returns `can_create: false` for both `ALF` and `AGF`.
* Changelog claims "51 tests, 100% pass rate"; there are 53 `test_*` functions, and the suite is 100% only on Windows with the bridge built (see section 3).

---

## 3. Pure-Python (native) backend: verified on this Mac

Setup (Python 3.12.12 via `uv`, editable install with dev extras):

```bash
cd investigation/research/garex
uv venv --python 3.12 .venv
uv pip install --python .venv/bin/python -e "./GarEx[dev]"
.venv/bin/garex --version          # garex 0.1.1
.venv/bin/garex formats
```

`garex formats` prints exactly 5 rows (`INT`, `SAR`, `NSA`, `RPA`, `XP3`) and `Total: 5 formats`. All five are `native`, `can_create=True`.

Python API smoke test (native RPA create/open/extract works):

```text
native create: RPA native 2
native open: RPA native ['a.txt', 'sub/b.bin']
native extract: a.txt hello
```

Python 3.15.3 (system/pyenv-managed Python) also works with the published PyPI wheel (`garex==0.1.1` installed into a throwaway venv): `garex formats` -> `Total: 5 formats`, CLI runs. The project's CI only covers 3.10-3.13.

Kamidori files against the native backend (no bridge binaries):

```text
$ .venv/bin/garex list ../../game/Kamadori/APPEND02.ALF
Error: Unsupported visual novel archive format: 'APPEND02.ALF'   (exit 1)

$ .venv/bin/garex list --backend bridge ../../game/Kamadori/APPEND02.ALF
Error: Bridge backend is not available to open 'APPEND02.ALF'. The C# bridge requires Windows with compiled bridge assemblies.   (exit 1)

$ .venv/bin/garex convert '../../game/Kamadori/$1$CA002KA.AGF' -o out.png
Error: garex-bridge executable not found. Expected at .../src/garex/_bridge/garex-bridge.exe. Run 'python tools/fetch_bridge.py' to obtain pre-built bridge files.   (exit 1)
```

Test suite on macOS without bridge: `pytest tests/ -q` -> **12 failed, 28 passed, 13 skipped** (0.25 s). The CI subset (`.github/workflows/ci.yml`, Linux) `pytest tests/unit/ tests/integration/test_native_*.py tests/integration/test_roundtrip.py -m "not bridge"` -> **25 passed, 13 deselected**. The 12 failures are bridge-dependent tests in `test_extract.py`, `test_convert.py`, `test_open_list.py::test_bridge_supported_formats` that lack the `bridge` marker; the 13 `@pytest.mark.bridge` tests are skipped by `tests/conftest.py`.

---

## 4. Bridge: requirements, what I had to build, Wine results

### 4.1 Official requirements and publication gap

`docs/BUILDING.md` + `tools/build_upstream.ps1` + `tools/build_bridge.ps1`: Windows 10/11, Visual Studio Build Tools 2022 (MSBuild via `vswhere.exe`), PowerShell, NuGet restore of GARbro's packages, .NET Framework 4.6 reference assemblies, then MSBuild of `bridge/GarexBridge.csproj` (targets `v4.6`, references `System.Web.Extensions`, `PresentationCore`, `GameRes.dll`, `ArcFormats.dll`) which copies output and `GameData/Formats.dat` into `src/garex/_bridge/`. No Linux/macOS instructions exist and `BridgeClient` has no Wine support.

### 4.2 What I actually ran (macOS arm64, Rosetta Wine)

All under `investigation/research/garex/` using the repo's `.local/wine-12` (`wine-12.0-rc3`):

1. **GARbro assemblies**: downloaded `GARbro-v1.5.44.2904.rar` from the `morkt/GARbro` v1.5.44 release (2019-03-31; `GameRes.dll`, `ArcFormats.dll`, `GameData/Formats.dat`, deps). This is older than the master `b09ee4570c` the bridge targets; the bridge compiled and ran against it, and the relevant `GameRes/ArcView.cs` memory-mapping code is unchanged between v1.5.44 and master (diff only touches UTF-16 string handling).
2. **Isolated Wine prefix** `investigation/research/garex/wineprefix` (never sharing `.wine-kamadori*`):
   * `WINEPREFIX=$PWD/wineprefix WINEARCH=win64 WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=;wow64cpu=n" ../../.local/wine-12/bin/wineboot -i`
   * copied `.local/wine-12/wow64cpu_rosetta.dll` over `wineprefix/drive_c/windows/system32/wow64cpu.dll`
   * installed `wine-mono-11.3.0-x86.msi` (matching `MONO_VERSION "11.3.0"` in `third_party/wine/dlls/appwiz.cpl/addons.c`; 83,348,992 bytes, sha256 `df2dfc1665c2511882e7cabd56eafd0c0a3d94e5a7e86f969277f6c189d418d3`): `WINEPREFIX=... WINEDLLOVERRIDES="mscoree,mshtml=;wow64cpu=n" wine msiexec /i wine-mono-11.3.0-x86.msi`
   * disabled crash dialogs in the prefix: `wine reg add 'HKCU\Software\Wine\WineDbg' /v ShowCrashDialog /t REG_DWORD /d 0 /f`
   * note: to run .NET code, `mscoree` must **not** be disabled (`WINEDLLOVERRIDES="wow64cpu=n"` only).
3. **Compile `bridge/Program.cs`** with a throwaway .NET SDK 8.0.428 (`dotnet-install.sh --channel 8.0`, removed after use) using Roslyn `csc.dll` and NuGet `Microsoft.NETFramework.ReferenceAssemblies.net46 1.0.3` (both in `tmp/`, removed):

```bash
dotnet dotnet/sdk/8.0.428/Roslyn/bincore/csc.dll -nologo -nostdlib+ -noconfig -target:exe -optimize+ \
  -out:bridge-build/garex-bridge.exe \
  -r:net46ref/mscorlib.dll -r:System.dll -r:System.Core.dll -r:System.Web.Extensions.dll \
  -r:bridge-build/GameRes.dll -r:bridge-build/ArcFormats.dll \
  GarEx/bridge/Program.cs GarEx/bridge/Properties/AssemblyInfo.cs
# -> 22,016-byte garex-bridge.exe
```

4. **Wrapper** `investigation/research/garex/bin/garex-bridge.exe` (POSIX shell script, selected with `GAREX_BRIDGE_EXE`) runs `wine bridge-build/garex-bridge.exe` with the isolated `WINEPREFIX`, `WINEDEBUG=-all`, `WINEDLLOVERRIDES="wow64cpu=n"`, stderr appended to `tmp/wine-bridge.err`, and `/usr/bin/timeout -k 2 90` around wine so a stuck process cannot hang the CLI forever.

### 4.3 What works under Wine + wine-mono 11.3.0

* Bridge protocol (`printf '{"id":"1","cmd":"ping","args":{}}\n...' | wine bridge-build/garex-bridge.exe`):
  `{"id":"1","ok":true,"result":{"pong":true,"version":"1.0.0"}}`
* `formats`: **964 formats** (docs say 831 from master), including `ALF` and `AGF` with `can_create: false`.
* **AGF -> PNG/BMP conversion works** through `garex convert` / `garex.convert_image` / bridge `convert_image`. Real ACGF files (signature `ACGF`), not only the BMP-in-`.AGF` files of the English patch:

| File | Result (Wine bridge, PNG) | PNG bytes |
|---|---|---|
| `CIC004EC.AGF` | 1780x576, 32 bpp (viewed: correct CG) | 569,663 |
| `CIC004ED.AGF` | 1100x576, 32 bpp | 499,542 |
| `CIC004FC.AGF` | 1780x576, 32 bpp | 609,866 |
| `CIC004FD.AGF` | 1000x576, 32 bpp | 383,617 |
| `SO009 (older one).AGF` | 1872x1300, 32 bpp | 614,496 |
| `EV302EC.AGF` | 1024x576, 24 bpp | 711,329 |
| `EV302FI.AGF` | 1024x576, 24 bpp | 628,817 |

  `$1$CA002KA.AGF` is actually a BMP (`42 4d` header) and converted to PNG (124x54 RGBA, 10,377 bytes) and BMP (26,906 bytes); most root `.AGF` files are BMP-in-AGF, only 7 are non-BMP.
  Timings: one CLI invocation takes ~2.6-4.1 s wall (Wine + Mono startup per process); batch through one Python process to amortize.
* Tiny ZIP (68-byte entry, inside the first 4 KB page): `garex list` prints the entry and `garex extract` writes it.
* `garex create tmp/created.zip tmp/src --format ZIP`: GARbro wrote a **valid** 317,217-byte ZIP (`unzip -t`: no errors, both entries intact) - but the CLI then re-opens it via `open_archive` and exits 1 (see next subsection).
* Path traversal protection at the Python layer: a ZIP with entries `../evil.txt`, `/abs.txt`, `sub/ok.txt` lists fine, and `garex extract` aborts with `Error: Archive entry path '../evil.txt' attempts to escape destination directory ...`, exit 1, nothing written (no escaped file; GARbro had normalised `/abs.txt` to `abs.txt` in the listing).

### 4.4 What fails under Wine, and why

* **All ALF archives fail**: `garex list` on `APPEND02.ALF` and `DATA3.ALF` -> `Error: Unsupported visual novel archive format` (exit 1, ~2.9 s); bridge `probe` returns `recognized:false`. Sidecar indexes exist (`SYS4INI.BIN` starts `S4IC433 `, `APPEND0*.AAI` start `S4AC433 `).
* **Large ZIPs fail** too (`mixed.zip`, 356 KB -> unsupported); only archives whose structures stay in the first 4 KB page work.
* **`garex create --format ALF`**: `Error: [FORMAT_NOT_CREATABLE] Archive format 'ALF' does not support creating archives.` (exit 1; no file). GARbro's `AlfOpener.CanWrite` is `false`; there is no ALF writer to expose.
* **Full pytest with the Wine bridge**: 40 passed, 13 failed in 56.5 s. Failures: `test_native_{int,nscripter,rpa,xp3}.py` bridge-parity tests (8, SHA-256 mismatches because bridge-extracted bytes are wrong), `test_roundtrip.py` bridge creation/reopen tests (4), `test_open_list.py::test_bridge_supported_formats` (1, passes when run alone - flaky in a long Wine session).

Root cause, pinned down with small C# probes run under the same prefix:

```text
ArcView.PageSize=1000 (4 KB)
View.ReadBytes(0x138,16) = FD-05-EB-F0-44-41-54-41-31-2E-57-41-4C-46-EB-F0   (correct: file bytes)
ArcView.CreateStream(0x138,16).Read = 02-69-02-28-47-20-72-1F-6C-23-8A-1F-9C-1F-AE-0F   (wrong bytes)
ArcView.View.ReadUInt32(0x1000) -> NullReferenceException   (first remap beyond 4 KB page)
ArcView.View.ReadUInt32(0x10000 / 0x100000 / 0x3000000) -> values returned
AlfOpener.TryOpen(DATA3.ALF) -> NULL;  AlfOpener.TryOpen(APPEND02.ALF) -> NULL
LzssStream(SYS4INI index) -> arc_count = 0   (Python LZSS of the same bytes: 5 archives DATA1..5.ALF, 18,405 files)
```

GARbro's `ArcView.Frame.Reserve()` remaps views with `MemoryMappedFile.CreateViewAccessor(offset, size)` and re-acquires raw pointers via its custom `GetPointer` extension (`AcquirePointer` + `offset % 64 KB`). Under wine-mono 11.3.0 this returns null pointers on the first 4 KB remap and garbage/offset-shifted data from `CreateStream`. The same `ArcView.cs` code is in GARbro master, so a master-built bridge would hit the same issue under wine-mono. On real Windows/.NET Framework (how the author tests, per CI) this code path is known-good; I could not verify ALF on Windows from here.

### 4.5 Robustness / crash-dialog incident

During testing one `garex list tmp/evil.zip` run hung while a visible macOS "Program Error" dialog from `winedbg --auto` appeared: I had run `wineserver -k` in parallel with the bridge starting, and Wine's crash dialog blocked the process. GarEx made the hang indefinite because `BridgeClient.send_command(cmd, args, timeout=30.0)` **never enforces `timeout`** (`proc.stdout.readline()` blocks forever), and `stderr=PIPE` is never drained. Mitigations applied afterwards and kept: `ShowCrashDialog=0` in the isolated prefix, `/usr/bin/timeout` in the wrapper, serialized runs (no parallel `wineserver -k`), and scoped cleanup (`pkill -f 'investigation/research/garex/...'` + `WINEPREFIX=.../wineprefix wineserver -k`) after every bridge or pytest failure. After that, no crash dialogs occurred; final state checked: zero `garex-bridge.exe`, `winedbg` or prefix `wineserver` processes.

---

## 5. Eushully capability matrix (GARbro source + hands-on)

| Kamidori need | GarEx native | GarEx bridge (Windows/.NET) | Verified here on macOS + Wine |
|---|---|---|---|
| List/extract `DATA1..5.ALF`, `APPEND01..03.ALF` | no | yes via GARbro `AlfOpener` (read-only, needs `sys4ini.bin` / `<name>.AAI` sidecars next to the ALF; `CanWrite=false`) | **fails** (ArcView under wine-mono) |
| Create/repack ALF (`patch/` overlays) | no | **no** (`can_create: false`) | rejected: `FORMAT_NOT_CREATABLE` |
| AGF (`ACGF`) -> PNG/BMP/JPEG | no | yes via GARbro `AgfFormat` (image read+write) | **works** (7/7 real AGFs) |
| BIN script disassembly / editing | no | **no**: no Eushully script format; only generic opaque `SCR` (`GameRes.BinScriptFormat`, ext `scr, bin`) | n/a |
| Eushully `GPC`, `SND`, `SNR`, `AOG/SYS3`, `GP/EUSHULLY` | no | bridge entries exist (read) | not tested |
| On-the-fly `extract --convert` | ignored by native backend | bridge only | works only for archives the bridge can open |

---

## 6. Value for Kamidori and overlap with existing tools

* **Archive browsing/extraction**: zero value here on macOS. On Windows this is just GARbro under a JSON-lines wrapper.
* **AGF conversion**: standalone AGF -> PNG works here through the Wine bridge (kept: `GAREX_BRIDGE_EXE=investigation/research/garex/bin/garex-bridge.exe .venv/bin/garex convert <in.AGF> -o <out.png>`; samples in `investigation/research/garex/samples/`). The same job is covered by GARbro/`Zoltanar/Agf2Bmp2Agf`/`IDerr/agetools`; our setup is useful mainly because it runs on this Mac without Windows.
* **BIN scripts**: nothing; `OpenMaid/OpenMaidEngine` (MIT, active Dec 2026) and `Kelebek1/Eushully-Decompiler` are the relevant tools.
* **Repacking / `patch/` overlays**: nothing; `IDerr/agetools` and `Zoltanar/BinExtractALF` do ALF/SYS4INI extraction and repacking, GARbro/GarEx cannot write ALF at all. Our game's English overlay already works by loose files plus the `age.exe` `.patch` loader stub, so ALF writing is not on the critical path anyway.
* **E2E/RE integration**: GarEx exposes a small typed Python API (`open_archive`, `create_archive`, `replace_entries`, `convert_image`, `supported_formats`) and structured exceptions, which is nicer than shelling out to GARbro, but none of it reaches ALF on this machine and the E2E harness does not need archive I/O.
* **Test hygiene**: `@pytest.mark.bridge` is missing on 12 bridge-requiring tests, so the advertised "100% pass" is not reproducible on macOS/Linux without a bridge.

---

## 7. Caveats and risks

* **Maturity/trust**: 2 days of commits, one author, 2 months dormant, no GitHub releases, no prebuilt bridge, CI green only because the Windows job builds the bridge from upstream GARbro and the Linux job skips bridge tests. Small codebase with zero runtime dependencies, MIT; the Python source I read is straightforward and does not execute shell or eval, and the native decoders use bounds-checked `BinaryReader`.
* **Untrusted archives**: Python `sanitize_entry_path` rejects absolute/UNC/drive paths and any `..` component and sanitises Windows-invalid characters and >200-char names (unit tests + the `evil.zip` test above confirm). The C# bridge's own check (`fullTargetPath.StartsWith(fullDest, OrdinalIgnoreCase)`) is prefix-based and bypassable by a sibling directory (`../dest-evil/x` passes when called directly); GarEx's Python layer blocks it first, but the bridge protocol is not safe standalone. `XP3` index `zlib.decompress` is unbounded (decompression-bomb risk on hostile archives). `BridgeClient` has no enforced timeout and an undrained stderr pipe.
* **Wine specifics**: our working bridge uses GARbro v1.5.44 (2019) release DLLs, not the pinned master `b09ee45`; behavior can differ slightly (e.g. 964 vs 831 formats). wine-mono is 225 MB in the prefix; the bridge/wrapper in `investigation/research/garex/` is a local experiment, not a supported GarEx configuration. Licensing of the GARbro release DLLs and bundled third-party DLLs (NAudio, NVorbis, SharpZipLib, Concentus, ...) is mixed; keep `bridge-build/` local and gitignored, do not redistribute.
* **Disk**: kept 647 MB under `investigation/research/garex/` (`wineprefix` 601 MB, `bridge-build` 32 MB, `.venv` 11 MB, samples 1.2 MB); removed the 603 MB throwaway .NET SDK, downloads and temp files.

---

## 8. How to run

Pure-Python only (what `pip install garex` gives everyone today):

```bash
cd investigation/research/garex
.venv/bin/garex --version
.venv/bin/garex formats                                  # Total: 5 formats (RPA, XP3, INT, SAR, NSA)
.venv/bin/garex list ../../game/Kamadori/APPEND02.ALF     # UnsupportedFormatError
```

With the local Wine bridge built here (AGF conversion works; ALF still fails):

```bash
cd investigation/research/garex
export GAREX_BRIDGE_EXE="$PWD/bin/garex-bridge.exe"
.venv/bin/garex convert ../../game/Kamadori/CIC004EC.AGF -o samples/CIC004EC.png
.venv/bin/garex formats | tail -1                      # Total: 964 formats
.venv/bin/garex list ../../game/Kamadori/APPEND02.ALF  # still UnsupportedFormatError (ArcView under wine-mono)
# after any bridge run/pytest failure:
pkill -f 'investigation/research/garex/bin/garex-bridge.exe'
WINEPREFIX="$PWD/wineprefix" ../../.local/wine-12/bin/wineserver -k
```

Cleanup was run after the last test: `tmp/` and `dotnet/` removed, no bridge, `winedbg` or prefix `wineserver` processes remain.

---

## 9. Files, artifacts, references

Created under `investigation/research/garex/`:

* `GarEx/` - shallow clone at `e4b08d1` (tag `v0.1.1`)
* `.venv/` - Python 3.12.12, editable `-e ".[dev]"` (pytest 9.2.0 etc.)
* `bridge-build/` - GARbro v1.5.44 release DLLs + compiled `garex-bridge.exe` (22,016 bytes)
* `bin/garex-bridge.exe` - shell wrapper (isolated prefix, timeout, stderr log) for `GAREX_BRIDGE_EXE`
* `wineprefix/` - isolated Wine prefix with wine-mono 11.3.0, patched `wow64cpu.dll`, `ShowCrashDialog=0`
* `samples/` - converted PNGs `CIC004EC.png`, `CIC004FD.png`, `EV302EC.png`
* `.gitignore` - ignores `GarEx/`, `.venv/`, `tmp/`, `dotnet/`, `wineprefix/`, `bridge-build/`, `samples/`
* `investigation/research/garex.md` - this report

References (all checked 2026-12-26):

* GarEx: <https://github.com/TakoYune/GarEx> (HEAD `e4b08d181ce562d8a7a228a0ad81cd8bc6a08729`; tags `v0.1.0`, `v0.1.1`; `bridge/Program.cs`, `src/garex/backends/bridge.py`, `src/garex/api.py`, `src/garex/security.py`, `tools/fetch_bridge.py`, `docs/BUILDING.md`, `docs/ENGINE_STATUS.md`); PyPI <https://pypi.org/project/garex/0.1.1/>
* GitHub API: `repos/takoyune/GarEx` (created 2026-10-26T15:42:21Z, pushed 2026-10-27T12:58:05Z, 2 stars, 0 forks, 0 issues), `.../releases` (0), `.../actions/artifacts` (0), `.../contributors` (1), `.../tags`
* GARbro: <https://github.com/morkt/GARbro> (3,403 stars, last push 2024-07-08, master `b09ee4570ccb1daf6ac56710ee8934dc0b8baeb0` 2023-10-27); release v1.5.44 `GARbro-v1.5.44.2904.rar` (2019-03-31); `ArcFormats/Eushully/ArcALF.cs` (`CanWrite=false`, sidecar index `sys4ini.bin`/`sys3ini.bin`/`*.AAI`, `S4AC`/`S4IC`/`S3IC`), `ArcFormats/Eushully/ImageAGF.cs`, `ArcFormats/LzssStream.cs`, `GameRes/ArcView.cs`, `GameRes/FileSystem.cs`, `GameRes/FormatCatalog.cs`
* Wine: local build `.local/wine-12` `wine-12.0-rc3`; expected wine-mono `11.3.0` from `third_party/wine/dlls/appwiz.cpl/addons.c:59`; MSI from <https://dl.winehq.org/wine/wine-mono/11.3.0/wine-mono-11.3.0-x86.msi>; .NET SDK 8.0.428 via `dotnet-install.sh`; `Microsoft.NETFramework.ReferenceAssemblies.net46 1.0.3` from NuGet
* Community tooling context (`re/README.md` §2.4): `OpenMaid/OpenMaidEngine`, `Kelebek1/Eushully-Decompiler`, `IDerr/agetools`, `Zoltanar/BinExtractALF`, `Zoltanar/Agf2Bmp2Agf`
