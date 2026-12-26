# Kamidori Alchemy Meister — AI-assisted RE & decompilation research (2026-12-26)

Scope: research the December-2026 state of AI-assisted decompilation/reverse engineering (with an
emphasis on Rust tooling), stand up a verified local toolkit on this Apple Silicon Mac, and triage
`age.exe` / `agerc.dll` (English-patched vs Japanese-original).

All work lives under `investigation/re/`. The original rar and `input/binaries/*` were never modified; everything
writable is under `investigation/re/work/`. Tools are under `investigation/re/tools/`, Python environments under `investigation/re/.venv` and
`investigation/re/.venv-emu` (all ignored via `investigation/re/.gitignore`; no global installs were made, no Homebrew installs).

---

## 1. Executive summary

* **The practical 2026 pattern is "deterministic engines + agent orchestration", not LLM-only
  decompilation.** Frontier agents (Ghidra/Binary Ninja/IDA MCP, REA, Kuna, borer) are good at
  navigating, hypothesising, scripting, diffing and writing glue; the ground truth still comes from a
  decompiler, a disassembler, an emulator or execution. Benchmarks show LLM rewrites improve
  readability but can *reduce* behavioral fidelity, and that tool access without measurable goals
  wastes effort ([DecBench](https://decbench.com), [CODEFUSE-DEBENCH](https://arxiv.org/abs/2605.29490),
  [Decompile-Diverge summary](https://github.com/rohitg00/ai-engineering-from-scratch/blob/main/phases/13-tools-and-protocols/45-ai-assisted-reverse-engineering/docs/en.md),
  [LLM-agent Ghidra MCP study](https://ar5iv.labs.arxiv.org/html/2606.06838)).
* **Rust is now a first-class RE language.** Verified here end-to-end on 32-bit Windows PEs:
  * **borer 0.3.4** — a single pure-Rust engine (loader, disassembler, decompiler, emulator) behind CLI
    and MCP; x86/x64/ARM64/ARM32/RISC-V; decompilation is emulator-checked. Worked out of the box on
    all targets.
  * **Kuna v1.1025** — Rust port of Ghidra's decompiler, CLI-first (explicitly *no* MCP; ships an agent
    skill), fast, read-only, Apache-2.0. Worked out of the box.
  * **Rust libraries**: `goblin` 0.10.7, `pelite` 0.10.0, `iced-x86` 1.22.0, `yaxpeax-x86` 2.2.1,
    `object` 0.41.1, plus `lief` 1.0.0 (rewritten on `cxx`, Python free-threaded wheels), `capstone-rs`,
    `yara-x`, `r2pipe.rs`.
* **Ghidra 12.2 (2026-10-22) remains the reference open decompiler, but on macOS arm64 the official zip
  still ships no native decompiler** (`os/` has only `linux_x86_64` and `win_x86_64`); you must run
  `./gradlew buildNatives` or `make ghidra_opt ARCH_TYPE="-arch arm64" OSDIR=mac_arm_64`, and Ghidra
  12.2 requires JDK 25. I did **not** install Ghidra/JDK here: Kuna, borer and a relocatable
  rizin 0.9.1 + rz-ghidra 0.9.0 bundle already provide headless decompilation on macOS arm64.
* **AI tooling has consolidated around MCP + skills + headless CLIs.** Ghidra alone has ~138 competing
  MCP servers (Nov 2026 census); the main ones are GhidraMCP 2.0 (LaurieWired; 30 tools; headless via
  PyGhidra; pinned to 12.1.4), ReVa (small schema-guided outputs; Ghidra 12.0–12.2), bethington's
  `ghidra-mcp` (~219 tools), `pyghidra-mcp`; IDA has an official Hex-Rays MCP (IDA 9.4+); Binary Ninja
  6.0 has built-in MCP + commercial Sidekick; radare2 has official `radare2-mcp`; and **REA**
  (`rea-agents`, MIT, Node) is a multi-backend agent harness that can drive Hopper/Ghidra/IDA/Kuna with
  an evidence ledger. For this project the lowest-friction agent surface is **headless CLI tools**
  (Kuna/borer/our scripts) plus one small MCP server only if the agent host needs it.
* **Triage headline:** the English binaries are *not* small binary patches of the Japanese EXEs:
  * Japanese `age.exe` (4.33G) and `agerc.dll` (29.0.1.0) are **ASPack 2.12–2.42 / ASProtect** packed
    (confirmed by DIE 4.0.0 and borer).
  * English `age.exe` is an **unpacked MSVC 2010 build of 4.33F** (older version, different layout) and
    adds a single 0x300-byte RWX section `.patch` at VA `0x630000` (file offset `0x215000`). Its only
    code reference is a `jmp` at VA `0x44ec20` inside the archive/file-open routine `sub_44eab0`. The
    `.patch` stub prepends `patch\` to an archive entry name and calls `CreateFileA@IAT 0x574224`; if
    that succeeds the game loads `patch\<name>` instead of the original file. **That is the mechanism
    behind the ~557 files in `patch/` in the release archive.**
  * English `agerc.dll` is the **unpacked counterpart** of the Japanese 29.0.1.0 DLL: identical
    timestamp (`0x4d5cdec8`), version resource, Rich-header checksum (`0x30f7424d`) and all 20 exports
    at identical RVAs. Its UI resources are translated (10 dialog/menu templates are larger), and the
    archive's `Backup/agerc.dll.bak` matches the packed Japanese file's size; `patch/` contains BIN/AGF
    data plus loose `$n$*.BIN` overrides.
  * Engine wiring is now concrete: `age.exe!_GetClassObject@4` (export at `0x48a460`) returns objects for
    `"AGE:reg"` and `"AGE:IAGEService"`; `agerc.dll` resolves that export via
    `GetModuleHandleA(NULL)`/`GetProcAddress`, then resolves `"AGE:reg"`/`"AGE:IAGEService"` through it.
    `age.exe` loads `AGERC.DLL` and its `_GetInstance@0`, `_ShowDialog@12`, `_OperateMenu@16` exports
    (`sub_46e2d0`), checks its version resource, and requires `SYS4INI.BIN` (or `SYS3INI.BIN`) in
    `sub_48f110`.

---

## 2. State of the art — December 2026

### 2.1 Binary parsing, linking, patching

| Area | Tool / crate | Version seen | Notes |
|---|---|---|---|
| Multi-format parsing/editing (C++/Python/Rust) | **LIEF** | 1.0.0 (2026-07-12) | Milestone release: Rust bindings rebuilt on `cxx` (MSRV 1.85), Python stable-ABI + free-threaded wheels, Runtime API for parsing from memory. Still the widest PE/ELF/Mach-O edit API. Verified Python `lief==1.0.0`. |
| Rust PE/ELF/Mach-O parser | **goblin** | 0.10.7 (Oct 2026) | Pure Rust, zero-copy, used by borer. Verified. |
| Rust PE-focused parser | **pelite** | 0.10.0 | Zero-allocation PE32/PE32+ navigator; 0.10 split `pe32`/`pe64` APIs. Verified. |
| Rust general object reader | **object** | 0.41.1 | Unified ELF/PE/Mach-O/COFF. Verified. |
| Python PE | **pefile** | 2024.8.26 | Rich header, resources, imports/exports, TLS, load config. Verified. |
| Rust x86/x64 codec | **iced-x86** | 1.22.0 | Decoder + encoder + formatter, pure Rust. Verified. |
| Rust x86 decoders | **yaxpeax-x86** (+ `yaxpeax-arch`) | 2.2.1 / 0.3.3 | Pure Rust, fast, protected mode (`x86_32`). Verified side-by-side with iced. |
| C disassembly/emulation | **Capstone / Unicorn** (bindings: `capstone-rs` 0.14.0, `unicorn` Python 2.1.4) | Capstone 5.0.9, Unicorn 2.1.4 | Verified in Python. |
| Triage / signatures | **Detect It Easy (DIE)** | 4.0.0 (2026-11-05, MIT) | `diec` CLI on macOS arm64; correctly flags ASPack/ASProtect in our files. Verified. |
| Capability / strings | **capa 10.0.0**, **FLOSS 3.2.0**, **YARA-X 1.25.0** (Rust) | Dec 2026 retoolkit | Not installed; useful next additions. |
| PE GUI/debug (Windows) | **PE-bear 0.7.2**, **x64dbg snapshot 2026-05-27**, **ImHex** | — | Windows-native; not usable on this Mac without Wine/VM. |
| Dynamic instrumentation | **Frida**, **DynamoRIO** | active 2026 | Useful on Windows/Wine later; not needed for static work. |
| Emulation | **Speakeasy 2.2.0** (MIT; 2.0.0 shipped 2026-11-17), **Qiling 1.4.11** (2026-09-07), Unicorn | — | Speakeasy verified in `investigation/re/.venv-emu`; ran the ASPack/ASProtect stub and materialised its Delphi runtime (see §5.6). |

### 2.2 Disassembly, decompilation, IR

* **Ghidra 12.2** (2026-10-22; Apache-2.0; JDK 25 minimum) is the reference open decompiler; 12.1.4
  (2026-09-21) remains the target of GhidraMCP 2.0. Official macOS zips still omit the native
  `decompile` binary (Ghidra discussion #9536; REA PRs #7141/#13184); build with
  `./gradlew buildNatives` or `make ghidra_opt ARCH_TYPE="-arch arm64" OSDIR=mac_arm_64` + `sleigh_opt`.
  Homebrew `ghidra` 12.2 exists (depends on `openjdk@25`) but was not installed here.
* **Kuna v1.1025** (2026-12-26; Apache-2.0; Rust): started as a Ghidra decompiler port, now independent;
  single binary for Linux/macOS/Windows, WASM/browser demo, Ghidra GUI plugin, CLI. README claims top
  DecBench position (not independently verified). Deliberately **no MCP** — CLI + an embedded agent
  skill (`kuna install-skill --print`). Verified on both 32-bit PEs.
* **borer 0.3.4** (AGPL-3.0-only in the installed 0.3.4 wheel metadata; crates.io shows 0.3.6 was
  relicensed to MIT on 2026-12-18, so `uv tool upgrade borer` gets MIT; Rust): loader/lifters/emulator/decompiler written
  from scratch over `goblin`/`iced-x86`/`yaxpeax`; CLI + MCP (34 tools + `borer://` resources in 0.3.4);
  every function's decompile header reports how much was proved against the lifted IR or tested in the
  emulator. Verified; see §3.
* **Rizin 0.9.1 / Cutter 2.5.0** (LGPL-3.0 / GPL-3.0): Cutter 2.5.0 (2026-06-30) bundles rizin 0.9.1 and
  rz-ghidra + jsdec. A relocatable macOS arm64 bundle (rizin 0.9.1 + rz-ghidra 0.9.0, 2026-10-20) runs
  headless `pdg`; verified.
* **angr 10.0.x** (10.0.8, 2026-12-01; BSD-2; symbolic execution + AIL/SAILR decompiler), **Miasm**
  (updated 2026-11), **Triton** (updated 2026-11, dynamic symbolic/taint), **RetDec** (last push
  2026-05-26; slower cadence), **rev.ng** (open-source decompiler + paid UI), **Snowman** (GPL, older).
  None installed here; angr is the most useful next add for symbolic checks of parser routines.
* **Rust frameworks**: **recurse** (Recurse-Labs/recurse; native Rust + Capstone engine, optional
  r2/IDA backends, built-in C-like lift decompiler), **TPT Armature** (formats/IR/CFG + Rhai/Wasm),
  **falcon / finch** (IL + symbolic execution; 0.6.0, slower cadence), **fugue-core** (active Rust
  binary analysis framework), **radeco** (radare2-based Rust decompiler experiment), **rsleigh**
  (pure-Rust SLEIGH decoder generator), plus `ghidra-cli`, `reknife`, `Ghidrust` (Rust Ghidra-like
  platforms). Tie-break for real work: borer and Kuna are the two that are packaged, documented and
  agent-oriented end-to-end today.
* **Commercial**: IDA 9.4 (2026-07-13; `idalib` headless, official experimental `HexRaysSA/ida-mcp`
  since 2026-09-25; IDA 9.4+; code-mode: IDAPython eval + DB management + docs search);
  Binary Ninja 6.0 "Krypton" (2026-09-03; built-in MCP, headless stdio on Commercial/Ultimate macOS/Linux,
  commercial Sidekick agent service). Not available/installed here.

### 2.3 LLM / agentic RE and MCP

* **Ghidra MCP landscape** (census: 138 public Ghidra MCP servers, Nov 2026):
  * **GhidraMCP 2.0** (LaurieWired; 2026-10-10; Apache-2.0; 30 tools; stdio/streamable HTTP; headless via
    PyGhidra; requires Ghidra 12.1.4 + extension zip; `ghidra-mcp --headless --binary <file>`).
  * **ReVa** (cyberkaida/reverse-engineering-assistant; v7.3.x, Nov 2026; Apache-2.0; Ghidra 12.0–12.2;
    assistant mode or headless; schema-guided small outputs to limit context rot; exposes PyGhidra
    scripting — keep it on loopback and disable scripting if not needed).
  * **bethington/ghidra-mcp** v7.1.0 (2026-11-24; ~219 tools, Ghidra 12.2, lazy-loaded groups),
    **pyghidra-mcp** (headless PyGhidra, CI-friendly), **GhydraMCP**, **MCGhidra**, **superghidra-mcp**,
    **ryuumonbuchi** (217 tools, persistent PyGhidra worker).
  * **IDA**: official `HexRaysSA/ida-mcp` (experimental, free, IDA 9.4+, replaces community
    `mrexodia/ida-pro-mcp` for new setups); community headless frameworks (`re-mcp`, `tenrec`, etc.).
  * **Binary Ninja**: built-in MCP (6.0) + `fosdickio/binary_ninja_mcp` + headless MCP; Sidekick is
    commercial hosted/self-hosted.
  * **radare2**: official `radareorg/radare2-mcp` (MIT; r2 6.2.6+; stdio/HTTP; read-only mode).
* **REA ("Reverse Engineer Anything", morluto/rea; MIT; v7.0.0 2026-11-30)**: MCP server + CLI +
  workflow skills that coordinate Hopper/Ghidra/IDA/Kuna (and JS/Electron/.NET/APK/etc.), returning
  claims with evidence and limitations; supports Kuna as a provider. Big mindshare in late 2026; its
  main idea worth copying even without installing it: **forensics → spec → rebuild → validate loop with
  an evidence ledger**.
* **LLM decompilation research**:
  * **LLM4Decompile** (EMNLP 2024) defined End-to-end (assembly → C) and Refine (Ghidra → C) models;
    HumanEval-Decompile re-executability: End-6.7B 45.4%, Ghidra 20.1%, Ref-22B 64.2%.
  * **SK²Decompile** (ICLR 2026): split "skeleton" (CFG/data layout with placeholders) and "skin"
    (identifier naming); reports ~69–70% HumanEval / ~60% MBPP re-executability.
  * **Decaf** (2026): compiler-feedback search over candidates, ExeBench Real -O2 26.0% → 83.9%;
    **ASAP-9.3B** reports 71.9% avg HumanEval re-execution.
  * **Reality checks**: CODEFUSE-DEBENCH (2026) finds the best decompiler+LLM pair reaches only 22.3%
    program-level behavior overlap and 1.2% exact stdout; Decompile-Diverge finds 4.9% (up to 13%)
    divergence on fuzzed inputs even after tests pass; DecompileBench (23,400 functions) reports LLM
    methods more understandable but 52.2% lower functional correctness than industrial decompilers.
  * **DecBench** (live 2026-07-22) ranks decompilers on Structure / Types / Recompile perfect
    recovery and now includes LLM coding agents on a sample set (with data-leakage caveat).
  * Agent-specific: Ghidra MCP alone gave incomplete coverage (10–15% of functions genuinely analysed
    in large binaries; arXiv 2606.06838) unless paired with quantitative objectives/validation; a
    controlled study (arXiv 2610.14960) finds full decompiled-code context helps open-weight models most,
    while frontier models still benefit from interactive MCP; GPT-5.5 with Ghidra/Binary Ninja MCP
    reconstructed up to 91.7% of (synthetically) obfuscated programs, dropping to 78.8% under
    virtualization (Dec 2026 paper).
* **Awesome lists / indexes**: `zhuyansen/awesome-ai-reverse-engineering` (116–117 graded agent-ready
  repos), `songshikang0111/awesome-REA-cases` / Awesome-REA, `awesome-re-mcp`.

### 2.4 Eushully / AGE / Kamidori open-source knowledge

* **OpenMaid / OpenMaidEngine** (`OpenMaid/OpenMaidEngine`, MIT, C#, v0.14.1 2026-12-12; docs at
  openmaid.org) is the most current open AGE (SYS3/SYS4) reimplementation and modding toolchain. It
  lists Kamidori as SYS4 `4.33G`, support P3/M3, publishes script/global/opcode databases, and its
  modding docs describe the English install: untranslated `AGERC.DLL` is packed; the translated one
  shows English UI in `agerc.dll` (`Quit`, `Exit(&E)`, `Return to title(&T)`, …), the translation is an
  overlay in `patch/` (its `.AGF` pictures are actually BMP files), and root-loose `$n$*.BIN` append
  records override the appended catalog. It also has `docs/engine-re.md` (native AGE findings) and
  script tooling (`oms-*`).
* **Kelebek1/Eushully-Decompiler** (C++; BIN script disassembler/reassembler, SYS5 partial, 2024 update;
  no license file) and **IDerr/agetools** (Go, Dec 2025: ALF/SYS4INI S4/S5 extraction/repacking, AGF↔BMP),
  building on **Zoltanar/BinExtractALF** (C#, GPL) and **Zoltanar/Agf2Bmp2Agf** (C#).
  **andreili/Eushully-Editor** (Delphi, 2014) has Pascal parsers for ALF/AGF/BIN and an opcode list.
  **GARbro** (morkt/GARbro) implements ALF/AGF (ACGF signature); **asmodean exs4alf**, **foxofice/alf**,
  **PyVNTrans format notes** describe SYS4INI.BIN (`S4IC`), ALF data archives, and BIN scripts (60-byte
  header starting `SYS4…`, 32-bit opcode/operand words, opcode 0x6E text display, Shift-JIS strings,
  possibly bitwise-NOT "encrypted").
* **Game files seen in the archive** (read-only listing): `SYS4INI.BIN`, `SYS4RK.BIN`, 8 `.ALF`
  archives (`DATA1..5`, `APPEND01..03`), 557 files under `patch/` (BIN scripts, AGF images), root-loose
  `$1$…`/`$2$…` BINs, and `Backup/age.exe.bak` (1,204,736 B = size of `age.jp.exe`) /
  `Backup/agerc.dll.bak` (355,328 B = size of `agerc.jp.dll`).

---

## 3. Verified local toolkit (macOS 27.3.1 arm64, 8 cores, 16 GB)

Nothing was installed globally and no Homebrew packages were added. System LLVM 23.1.8
(`/opt/homebrew/opt/llvm/bin/llvm-objdump`, `llvm-readobj`, `llvm-nm`, `llvm-strings`) was already
present and works on PE/COFF (`llvm-objdump -p`, `-d`).

| Component | Version / license | Location | What was verified |
|---|---|---|---|
| Python triage venv | Python 3.15.3; **lief 1.0.0** (Apache-2.0), **pefile 2024.8.26** (MIT), **capstone 5.0.9** (BSD), **unicorn 2.1.4** (BSD) | `investigation/re/.venv` | imports + versions; `investigation/re/scripts/*.py` run; `lief.PE.parse` parsed all four inputs (sections/imports/exports; warns but survives `age.jp.exe`'s corrupt export table). `yara-python` failed to build (OpenSSL 4/Clang 21 header incompatibility), skipped. |
| Emulation venv | Python 3.12; **speakeasy-emulator 2.2.0** (MIT), unicorn 2.1.4 | `investigation/re/.venv-emu` | `speakeasy` CLI + `investigation/re/scripts/unpack_speakeasy.py`. `unipacker` failed to build (`unicorn-unipacker` compile failure on Py3.12/macOS arm64), skipped. |
| Rust PE triage CLI | **cargo/rustc 1.101.0**; goblin 0.10.7, pelite 0.10.0, iced-x86 1.22.0, yaxpeax-x86 2.2.1, yaxpeax-arch 0.3.3, object 0.41.1 | `investigation/re/tools/rs-pe-triage` (source) → `target/release/rs-pe-triage` | `summary` and `disasm` on all inputs; iced and yaxpeax outputs cross-checked on entry points and `.patch`. |
| borer | **0.3.4**, AGPL-3.0-only (wheel metadata; 0.3.6 upstream is MIT, upgrade if license matters) | `investigation/re/tools/bin/borer` (uv tool dir `investigation/re/tools/uv-tools`) | `triage`, `info`, `diff`, `summary`, `function`, `callgraph`, `findstr`, `strings`, `decompile`, `tools`, `unpack` (attempted). |
| Kuna | **v1.1025** (2026-12-26), Apache-2.0 | `investigation/re/tools/kuna/kuna-v1.1025-macos-arm64/kuna`; `KUNA_SPECS=investigation/re/tools/kuna/specs/specs` | `functions` (333 in agerc.en.dll) and `decompile` of exports, `_GetClassObject@4`, `sub_46e2d0`, full `sub_48f110`. |
| Rizin + rz-ghidra | rizin **0.9.1** + rz-ghidra **0.9.0**, LGPL-3.0 | `investigation/re/tools/rizin/rizin` (relocatable bundle, SHA-256 `7fdc83c6…`) | `pdg` headless decompilation of `entry0` in `agerc.en.dll`. |
| Detect It Easy | **4.0.0** (2026-11-05), MIT | `investigation/re/tools/die/die_mac_portable/die.app/Contents/MacOS/diec` | compiler/packer/protector detection on all four binaries (stderr has harmless Qt/QML warnings). |

Install/run commands that were actually used (from repo root):

```bash
mkdir -p investigation/re/scripts investigation/re/tools investigation/re/work
uv venv investigation/re/.venv --python 3.15
uv pip install --python investigation/re/.venv/bin/python lief pefile capstone unicorn
uv venv investigation/re/.venv-emu --python 3.12
uv pip install --python investigation/re/.venv-emu/bin/python speakeasy-emulator

UV_TOOL_DIR="$PWD/investigation/re/tools/uv-tools" UV_TOOL_BIN_DIR="$PWD/investigation/re/tools/bin" \
  uv tool install --python /opt/homebrew/bin/python3.15 borer

mkdir -p investigation/re/tools/kuna && cd investigation/re/tools/kuna
curl -sSL -O https://github.com/Noelo-Lab/kuna/releases/download/v1.1025/kuna-v1.1025-macos-arm64.tar.gz
curl -sSL -O https://github.com/Noelo-Lab/kuna/releases/download/v1.1025/kuna-v1.1025-specs.tar.gz
tar -xzf kuna-v1.1025-macos-arm64.tar.gz && mkdir -p specs && tar -xzf kuna-v1.1025-specs.tar.gz -C specs
cd -

mkdir -p investigation/re/tools/rizin && cd investigation/re/tools/rizin
curl -sSL -O https://github.com/GameDriver-io/gdio.rizin-bundle/releases/download/bundle-rizin0.9.1-rzghidra0.9.0-r1/gdio-rizin-bundle-rizin0.9.1-rzghidra0.9.0-r1-osx-arm64.zip
unzip -q gdio-rizin-bundle-rizin0.9.1-rzghidra0.9.0-r1-osx-arm64.zip
cd -

mkdir -p investigation/re/tools/die && cd investigation/re/tools/die
curl -sSL -o die.zip https://github.com/horsicq/DIE-engine/releases/download/4.0.0/die_4.0.0_mac_portable_arm64_qt6.zip
unzip -q die.zip
cd -

cargo build --release --manifest-path investigation/re/tools/rs-pe-triage/Cargo.toml
```

Verified quick-start commands:

```bash
export PATH="$PWD/investigation/re/tools/bin:$PATH"
export KUNA_SPECS="$PWD/investigation/re/tools/kuna/specs/specs"
K=investigation/re/tools/kuna/kuna-v1.1025-macos-arm64/kuna

borer triage input/binaries/age.en.exe
borer info input/binaries/agerc.en.dll
borer decompile input/binaries/age.en.exe 0x44eab0
borer decompile input/binaries/agerc.en.dll 0x10001070

$K functions input/binaries/agerc.en.dll --json
$K decompile input/binaries/agerc.en.dll 0x10001070
$K decompile input/binaries/age.en.exe 0x48a460

R=investigation/re/tools/rizin/rizin
RZ_LIB_PLUGINS="$PWD/$R/lib/rizin/plugins" SLEIGHHOME="$PWD/$R/lib/rizin/plugins/rz_ghidra_sleigh" \
  "$R/bin/rizin" -q -e bin.relocs.apply=true -c 'aaa; s entry0; pdg' input/binaries/agerc.en.dll

investigation/re/tools/die/die_mac_portable/die.app/Contents/MacOS/diec input/binaries/age.jp.exe 2>/dev/null
/opt/homebrew/opt/llvm/bin/llvm-objdump -d --start-address=0x630000 --stop-address=0x630030 input/binaries/age.en.exe
```

Sizes (approx., after deleting the downloaded archives): `investigation/re/` ~680 MB — Kuna 108 MB, rizin bundle 82 MB,
DIE 142 MB, Rust `target/` 157 MB (only needed for the compiled CLI), uv-tools 27 MB, venvs 148 MB,
`investigation/re/work` 13 MB. Keep `investigation/re/work` disposable.

Optional additions not installed (deliberate):
* **Ghidra 12.2 + openjdk@25** (`brew install ghidra`), then `buildNatives` for macOS arm64 — worth it
  only if you need Ghidra's full GUI/BSim or the MCP ecosystem (GhidraMCP/ReVa/pyghidra-mcp).
* **angr 10.x** (symbolic execution to validate format-parser branches) — `uv pip install angr` into a
  separate venv.
* **REA** (`npx rea-agents@latest ...`) if you want an MCP harness with evidence ledger and Kuna/Ghidra
  providers; it requires Node 22/24/26 and writes agent configs unless used via CLI only.
* **YARA-X / capa / FLOSS** (Rust CLI binaries via cargo/brew) for signature scanning.

---

## 4. Workflow playbook — working effectively with AI agents on RE

1. **Treat the binary as evidence, not as a prompt.** Keep immutable inputs (`input/binaries`, the rar),
   do write experiments under `investigation/re/work/`, and never modify originals. (Here: SHA-256 sums are in
   `input/binaries/SHA256SUMS`; re-check befoinvestigation/re/after.)
2. **Prefer headless, deterministic CLIs over chat-driven GUIs.** For agents, a command that prints
   stable, paginated text (borer/Kuna/llvm-objdump/our scripts) is faster, cheaper and reproducible
   than a GUI/MCP round-trip. Kuna's authors explicitly rejected MCP in favour of a CLI + skill; borer
   ships both and paginates/annotates outputs; REA adds an evidence ledger. Use MCP only to give an
   agent host a small, typed tool surface.
3. **Start with triage, then let the agent hypothesise with anchors.** Triage scripts should produce
   hashes, headers, sections, imports, exports, resources and stable addresses (VA, RVA, file offset,
   section). Every finding should be pinned to at least two of {VA, RVA, file offset, bytes, string}.
4. **Use 2+ independent implementations for low-level facts.** E.g., iced-x86 vs yaxpeax-x86 for
   decode; pefile vs goblin/pelite vs LIEF for headers; DIE vs borer for packer detection; emulator
   vs static decompile for semantics. Disagreement is a lead, not noise.
5. **Prefer decompilers that report uncertainty.** borer labels blocks as proved/tested/unchecked and
   emits `/* asm */` for unmodelled instructions; Kuna/rizin+rz-ghidra give classic C. Validate any
   claim that matters by disassembly at the cited address, or by running a small emulator script.
6. **Pin the scope and keep state outside the context window.** Give the agent a work queue (function
   list, export table, string xrefs), a findings file (Markdown/CSV), and small decompile outputs saved
   under `investigation/re/work/reports/` that it greps/reads instead of dumping 100 KB of pseudo-C into context.
   The arXiv 2606.06838 study observed agents stubbing out 85–90% of large binaries without explicit
   per-function completion criteria — require "decompile → explain → cite bytes → mark done" per symbol.
7. **Hypothesis-driven analysis.** For each claim: state a falsifiable hypothesis, run one decisive
   experiment (xref scan, emulation of a function, diff after unpack), record the result and update
   the findings file. This is the core of the "hypothesis debugging" agent-skill pattern circulating
   in late 2026.
8. **Guard against LLM failure modes.** LLM "refinement" hallucinates fields/types/callees and can
   reduce behavioral correctness (see CODEFUSE-DEBENCH / Decompile-Diverge); never overwrite raw
   decompiler output, keep both; never let an agent silently rename/annotate a shared Ghidra/IDA
   project without version control/backups; treat decompiled C as data, not instructions.
9. **Sandboxing / safety.** Static parsing is safe if readers are bounds-checked (LIEF 1.0 added
   allocation limits; goblin/pelite are memory-safe Rust). Anything that executes target code
   (Speakeasy, Qiling, Unicorn, Wine, x64dbg) should run in an isolated VM/container/profile
   with no network and no host mounts; here the game binaries are benign, but emulating the packed JP
   EXE burned 15M+ instructions inside the protector's Delphi runtime without finishing unpacking. Do not expose MCP HTTP ports
   beyond loopback; disable PyGhidra scripting tools if not needed (ReVa warning); audit MCP servers
   (they are arbitrary local code) and prefer pinned releases/commits.
10. **Reproducibility.** Keep every command in scripts with fixed paths and deterministic output;
    record tool versions (we pin them in this report and in `Cargo.toml` / venv). Don't trust "latest";
    re-verify versions when resuming later.
11. **Suggested agent loop for this repo:**
    `triage_pe.py` → pick a hypothesis (e.g., "this export dispatches UI messages through IAGEService")
    → `borer summary` / `Kuna decompile` → `find_refs.py`/`borer xrefs` → optional Speakeasy/Unicorn
    probe → write finding with addresses → next function. For broad sweeps use `borer index` + `grep`
    or `kuna decompile-project` to a directory and ripgrep it.

---

## 5. Hands-on triage of the four binaries

Inputs (unchanged; SHA-256 matches `input/binaries/SHA256SUMS`):

| File | Size | SHA-256 | MD5 | Imphash |
|---|---:|---|---|---|
| `age.en.exe` | 2,183,936 | `977923a7…be6ee84f4` | `cc86b339e4c38931c0a41591e8490412` | `566fa4533aec69b926f4d765c9e38447` |
| `age.jp.exe` | 1,204,736 | `52151686…ce3f8842e` | `891d2c9f0ba8c66a146147524423ba81` | `8d50b4ab38c96fbfd5c7f80e68775146` |
| `agerc.en.dll` | 428,032 | `0a583d28…8ee3764b` | `ccd713837b60e9385a64674e2ca95d34` | `7f563e36312c79422324123f34e19986` |
| `agerc.jp.dll` | 355,328 | `fe14fccc…94242ba` | `cbbfd2ed0b8e01b07dbf3b2860f39e14` | `2f156365a1441232432fb503614653ff` |

Full raw outputs: `investigation/re/work/reports/triage_all.txt` / `.json`, `strings_all.json`, `diff_age.txt`,
`diff_agerc.txt`, `rs_summary_*.txt`, `rs_disasm_patch.txt`, `borer_age_48f110.c`,
`kuna_age_48f110.c`, Speakeasy reports.

### 5.1 `age.en.exe` (English, unpacked 4.33F)

* PE32 i386 GUI, linker 10.0, timestamp `0x4d886941` = 2011-03-22 09:17:53 UTC, image base `0x400000`,
  entry RVA `0x15a5ad` (VA `0x55a5ad`, file offset `0x1599ad`), SizeOfImage `0x230300`,
  DllCharacteristics `0x8100` (NX_COMPAT, TERMINAL_SERVER_AWARE), characteristics `0x0103`
  (RELOCS_STRIPPED, EXECUTABLE_IMAGE, 32BIT_MACHINE). No TLS, debug, load-config, delay imports,
  overlay, or signature.
* Version resource: `ARCGameEngine`, ARC Software Laboratory, **FileVersion 4.33F**, ProductVersion
  4.33.6.0. Manifest `asInvoker`.
* Sections: `.text` VA `0x401000` vsize `0x173000` off `0x400` raw `0x172400` entropy 6.680;
  `.rdata` VA `0x574000` off `0x172800` raw `0x40c00` ent 5.741; `.data` VA `0x5b5000` off `0x1b3400`
  raw `0x12c00` ent 4.682; `.rsrc` VA `0x5cf000` off `0x1c6000` raw `0x4da00` ent 6.371; `.data2`
  VA `0x61d000` vsize `0x10000` raw 0 (BSS); `.edata` VA `0x62d000` off `0x213a00` raw `0x200`;
  `.idata` VA `0x62e000` off `0x213c00` raw `0x1400`; **`.patch` VA `0x630000` off `0x215000`
  raw/vsize `0x300`, chars `0xe00000e0` (RWX), entropy 1.159, md5 `87581f9b6810d7220ed82ad710139272`**.
  The 8-byte section-name field is literally `.patch\x00\x01` (not NUL-padded like every other name; tools
  display it as `.patch`).
* Imports: 256 functions from 11 DLLs — KERNEL32 135, USER32 61, WINMM 20, GDI32 19, ADVAPI32 6,
  ole32 6, VERSION 3, OLEAUT32 3, IMM32 1, d3d9 1 (`Direct3DCreate9`), SHELL32 1.
* Export (1): `_GetClassObject@4` ordinal 1 at RVA `0x8a460` (VA `0x48a460`, file offset `0x89860`).
* Rich header: checksum `0x5418ccb9`, 16 entries (MSVC 16.00 / VS2010; `0xab.30319` ×130 etc.).
* Resources (21): 15 RT_ICON, 3 RT_RCDATA (HLSL shader sources: `float Alpha; texture Tex0; texture Tex1; …`,
  ids 200/201/203), RT_GROUP_ICON, RT_VERSION (768 B), RT_MANIFEST (346 B).
* RTTI class names in `.data` (120 unique `.?AV…` strings) reveal engine architecture: `AAIFileDB`,
  `Alphadata`, `Bmpdata`, `Compress`, `Crypt`, `Data`, `File`, `FileDB`, `Font`, `Hook`, `IAGEService`,
  `Input`, `MIDI`, `Movie`, `Music`, `OggVorbis`, `PCM`, `RCDLL`, `ReadTextDB`, `Reg`, `RegFile`,
  `Renderer`, `RSACrypt`, `Scene`, `SE`, `Sound`, `Sys3Draw`, `SysCursor`, `Voice`, `WavePCM`,
  `CBunki`, `CD`, DirectShow base classes (`CBaseFilter`, `CAsyncReader`, …).
* Key strings (VA in `.rdata` unless noted): `ARCGameEngine` `0x574c70`; `ARCGameEngine Ver %c.%c%c%c`
  `0x576584`; `CALLBACK_LOAD.BIN` `0x575e6c`, `CALLBACK_TEXT.BIN` `0x575e90`, `CALLBACK_SETTING.BIN`
  `0x575ea4`, `CALLBACK_LOST.BIN` `0x57617c`, `CALLBACK_WINDOW.BIN` `0x5761f0`; `SYS3INI.BIN`
  `0x5831fc`, `SYS4INI.BIN` `0x583208`; `SYS3RK.BIN` `0x57f710`, `SYS4RK.BIN` `0x57f71c`;
  `SYS3AB.BIN` `0x57fd90`, `SYS4AB.BIN` `0x57fd9c`; `SYS3REG.INI` `0x57d42c`, `SYS4REG.INI` `0x57d438`; `AGE:reg` `0x582144`, `AGE:IAGEService` `0x582134`;
  `AGERC.DLL` `0x57eaac`/`0x57eab8`/`0x57eb24`/`0x5830d0`; `AGE.EXE %s` `0x583190`; `patch\` at
  `0x630100` in `.patch`. Config keys: `message:AutoMessageTime0/1`, `message:MessageSpeed`,
  `message:ReadTextSkip`, `message:AdvanceMesOnWheel`, `message:UseAntiFont`, `message:AntiFontLevel`,
  `message:MesWinAlpha`, `message:RMouseEvent`, `message:RubyShiftMode`, `message:Font`,
  `message:WheelKeyDownOnTW`/`WheelKeyUpOnTW`.
* Strings count (len ≥ 4): 9,834 ASCII / 261 UTF-16LE (raw includes binary noise; use xref filtering).

### 5.2 `age.jp.exe` (Japanese original, packed 4.33G)

* PE32 i386 GUI, linker 10.0, timestamp `0x4da59c6e` = 2011-04-13 12:51:58 UTC, image base `0x400000`,
  entry RVA `0x1000` (VA `0x401000`), SizeOfImage `0x2da000`, checksum `0x22ab00`, characteristics same
  (`0x0103`), DllCharacteristics `0x8100`.
* Version resource: **FileVersion 4.33G**, ProductVersion 4.33.7.0. Same 21 resources as EN with the
  same icon/manifest MD5s; RT_RCDATA (shaders) and RT_VERSION differ (expected between builds).
* 8 sections, all RWX (`0xe00000e0`): three unnamed compressed sections (RVA `0x1000`, `0x174000`,
  `0x1b5000`, entropy 7.998–8.000), `.rsrc` (0xe00), unnamed (raw 0), unnamed `.edata` (raw 0x200),
  `.data` (RVA `0x22e000`, vsize `0xab000`, raw `0x73800`, entropy 7.062), `.adata` (RVA `0x2d9000`,
  raw 0) — classic ASPack layout.
* Imports: only 15 stub APIs (kernel32 LoadLibraryA/GetProcAddress/GetModuleHandleA, imm32, winmm,
  version, d3d9, user32 RegisterClassExA, gdi32, advapi32, shell32, ole32, oleaut32 ×2, kernel32
  RaiseException). Exports: export table unreadable (packed export directory corrupted/encrypted).
* Packer: **ASPack 2.12–2.42** (DIE) / ASPack high (borer, `.adata` + entry stub at `0x401000`);
  DIE also labels ASProtect/NTkrnl Protector heuristics. Same Rich header checksum `0x5418ccb9`
  (16 entries) survives in the DOS stub area.
* `age.jp.exe.bak` in the archive is the same size (1,204,736 B) as this file.

### 5.3 `agerc.en.dll` (English, unpacked 29.0.1.0)

* PE32 i386 DLL GUI, linker 10.0, timestamp `0x4d5cdec8` = 2011-02-17 08:39:36 UTC, image base
  `0x10000000`, entry RVA `0x7d34` (VA `0x10007d34`, file offset `0x7134`), SizeOfImage `0xfb000`,
  DllCharacteristics `0x140` (DYNAMIC_BASE, NX_COMPAT), characteristics `0x2102`
  (EXECUTABLE_IMAGE, 32BIT_MACHINE, DLL). No TLS/debug/load-config/delay imports/overlay/signature.
* Version: ARC Software Laboratory **AGERC**, FileVersion 29.0.1.0, ProductVersion 29.0.1.0,
  Copyright 2011. Manifest `asInvoker`.
* Sections: `.text` RVA `0x1000` vsize/raw `0x11000` off `0x400` ent 6.607; `.rdata` `0x12000` off
  `0x11400` raw `0x4200` ent 4.517; `.data` `0x17000` off `0x15600` raw `0x1200` vsize `0x8f000` ent
  3.389; `.rsrc` `0xa6000` off `0x16800` raw `0x4fe00` ent 6.323; `.reloc` `0xf6000` off `0x66600`
  raw `0x1400`; `.edata` `0xf9000` off `0x67a00` raw `0x400`; `.idata` `0xfa000` off `0x67e00`
  raw `0xa00`.
* Imports: 127 functions from 7 DLLs — KERNEL32 76, USER32 39, SHELL32 4, VERSION 3, ADVAPI32 3,
  WINMM 1, d3d9 1 (`Direct3DCreate9`). Full list in `triage_all.json`.
* Exports (20, all stdcall-decorated, ordinal → RVA → name):
  1 `0x1630 _FindClash@20`, 2 `0x1a80 _GetEv@20`, 3 `0x1040 _GetInstance@0`,
  4 `0x19f0 _GetLand@20`, 5 `0x1340 _InitRect@20`, 6 `0x1070 _OperateMenu@16`,
  7 `0x15f0 _SetChParams@20`, 8 `0x12e0 _SetMapEvPN@20`, 9 `0x1280 _SetMapEvPX@20`,
  10 `0x12b0 _SetMapEvPY@20`, 11 `0x1250 _SetMapLandIdx@20`, 12 `0x1220 _SetMapLandPN@20`,
  13 `0x11c0 _SetMapLandPX@20`, 14 `0x11f0 _SetMapLandPY@20`, 15 `0x1310 _SetMapParams@20`,
  16 `0x1190 _SetMapWallCr@20`, 17 `0x1160 _SetMapWallPN@20`, 18 `0x1100 _SetMapWallPX@20`,
  19 `0x1130 _SetMapWallPY@20`, 20 `0x1050 _ShowDialog@12`.
* Rich header: checksum `0x30f7424d`, 10 entries (VS2010 toolchain).
* Resources (39): RT_CURSOR 2, RT_ICON 15, RT_MENU 2 (ids 110, 124), RT_DIALOG 15, RT_GROUP_CURSOR 2,
  RT_GROUP_ICON 1, RT_VERSION 1 (816 B, md5 `deb6afd7…`), RT_MANIFEST 1 (346 B, md5 `24d3b502…`).
* Strings: `AGE:IAGEService` `0x10012264`, `AGE:reg` `0x10012274`; `display:*` (`ScreenMode`,
  `ForceScreen`, `PresentInterval`, `VertexProcessing`, `DeviceType`, `FullScreenWidth/Height`,
  `VirtualFullScreenType`, `AspectMode`, `VirtualFullScreen`); `message:*` (`MesWinAlpha`,
  `MessageSpeed`, `UseAntiFont`, `RMouseEvent`, `ReadTextSkip`, `AdvanceMesOnWheel`,
  `AutoMessageTime0/1`); `CALLBACK_SETTING.BIN` `0x1001253c`, `CALLBACK_USEANTIFONT.BIN`,
  `CALLBACK_MESWINA.BIN`; `AGERC.DLL` `.edata`/`.rsrc`; `kif-i` `.rsrc`.

### 5.4 `agerc.jp.dll` (Japanese original, packed 29.0.1.0)

* Size 355,328 B; same timestamp `0x4d5cdec8`, same image base `0x10000000`, same 20 exports with
  **identical ordinals, names and RVAs (20/20)** as `agerc.en.dll`; same Rich header checksum
  `0x30f7424d` (10 entries); same version resource 29.0.1.0 (RT_VERSION md5 identical).
* Entry RVA `0xfa001` (VA `0x100fa001`, file offset `0x31a01`); SizeOfImage `0x158000`; checksum
  `0x71f58`. 8 sections, all RWX: three unnamed compressed (RVA `0x1000` raw `0x8400` ent 7.994,
  `0x12000` raw `0x2000` ent 7.979, `0x17000` raw `0x600` ent 7.873), `.rsrc` (`0xa6000`, vsize
  `0x50000`, raw `0x24c00` ent 7.989), unnamed `0xf6000` raw `0x1000`, unnamed `0xf9000` raw `0x1000`
  ent 1.088, `.data` (`0xfa000`, vsize `0x5d000`, raw `0x25200` ent 7.831), `.adata` (`0x157000`).
* Imports: 11 stub APIs only. DIE: **ASPack 2.12–2.42** + ASProtect (SKE 2.72+); borer: ASPack high,
  entry stub `pushad; call $+8; …` at `0x100fa001`.
* Resource directory is readable (39 entries), but most payloads are packed/compressed (MD5 differ from
  EN); sizes show EN menu/dialog templates are larger: RT_MENU 110 = 2032 vs 1860; RT_DIALOG 100 =
  1324 vs 1180, 101 = 704 vs 676, 102 = 788 vs 752, 103 = 1164 vs 1040, 104 = 176 vs 154, 105 = 1132
  vs 1046, 2 = 956 vs 914, 3 = 392 vs 358, 9 = 312 vs 304 → English UI string expansion.
* Archive `Backup/agerc.dll.bak` has the same size (355,328 B); `Backup/age.exe.bak` the same size as
  `age.jp.exe` (1,204,736 B).

### 5.5 What the English patch changed (findings + hypotheses)

1. **`age.exe`: added `patch\` overlay hook in a new RWX `.patch` section.**
   * `.patch` (RVA `0x230000` / VA `0x630000` / file offset `0x215000`) holds ~100 bytes of code at
     `0x630000..0x630063`, zero padding, `"patch\"` at VA `0x630100`, and a 0x1FA-byte buffer at
     `0x630106..0x6302FF` for the rewritten path.
   * The only real xref (`investigation/re/scripts/find_refs.py input/binaries/age.en.exe 230000 230300`) is
     `va=0x0044ec20 rva=0x4ec20 off=0x4e020 sec=.text jmp -> rva 0x230000` (bytes `e9 db 13 1e 00`).
     It replaces the call site inside `sub_44eab0` (VA `0x44eab0`, the archive/loose file open routine;
     borer lists 22 callers and callees CreateFileA/GetFileSize/GetLastError/SetFilePointer).
   * `borer decompile input/binaries/age.en.exe 0x44eab0` shows the patched logic: for the entry name at
     `this->field_0x414 + ((a3*5)<<4)` it writes `"patch\" + name` into `0x630100`/`0x630106`, calls
     `CreateFileA` via IAT `0x574224` (`KERNEL32.dll!CreateFileA`) with GENERIC_READ,
     FILE_SHARE_READ, OPEN_EXISTING, `FILE_ATTRIBUTE_ARCHIVE|FILE_FLAG_SEQUENTIAL_SCAN`; if the handle
     is valid it jumps back to `0x44ec27` and uses it (GetFileSize etc.), otherwise falls through to the
     original archive/loose-file open path. **Hypothesis (high confidence): this is the loader for the
     ~557 files in `patch/` (translated BIN scripts, AGF/BMP images, etc.), and root-loose `$n$*.BIN`
     files use the normal path.** Confirmed by the `.patch` disassembly:
     `push ecx; push eax; push edx; mov eax,0x630106; copy loop from [ecx]; … push 0x630100; call [0x574224]; cmp eax,-1; jne 0x44ec27; …`.
   * **Build relationship:** EN `age.exe` is vendor-built 4.33F (unpacked, MSVC 2010, Rich header,
     `.data` at RVA `0x1b5000`, normal section flags) while JP is 4.33G ASPack-packed with a different
     layout (`.data` at RVA `0x22e000`, SizeOfImage `0x2da000`). The patch therefore is not a
     byte-diff of the same build: the EN EXE is an older/different unpacked build with the `.patch`
     hook (and likely other 4.33F↔4.33G differences) rather than a decrypted 4.33G. Sharing the same
     Rich header checksum/counts indicates the same toolchain and codebase lineage.
2. **`agerc.dll`: unpacked counterpart of the same vendor build + English resources.**
   * Same timestamp, version, Rich header checksum and 20 export RVAs (20/20 identical); JP is packed
     (`.adata`, entry `0x100fa001`), EN is a clean linked DLL with named sections, relocations, proper
     imports (127 APIs vs 11 stub APIs) and no packer marks.
   * EN UI dialog/menu resources are larger than JP (see §5.4), so `agerc.dll` carries the translated
     dialogs/menus; OpenMaid's docs independently note the translated install's `agerc.dll` shows
     English text in the Quit/Exit/Return-to-title dialogs.
   * Code changes beyond unpacking cannot be byte-diffed until the JP DLL is unpacked in memory (see
     §5.6). Working hypothesis: EN `agerc.dll` = vendor 29.0.1.0 build with the same code plus
     English-specific changes (e.g., font/encoding/ANSI/UTF-8 handling mentioned in project notes) and
     translated resources.
3. **`patch/` data + loose `$n$` files (extracted samples verified).** Archive listing contains 557
   entries under `patch/` (`*.BIN`, `*.AGF`) plus loose `$n$*.BIN` files. Six sample entries were
   extracted read-only with `unar -i` into `investigation/re/work/rar_samples/`:
   * `Backup/age.exe.bak` = SHA-256 `52151686…ce3f8842e` (identical to `input/binaries/age.jp.exe`);
     `Backup/agerc.dll.bak` = SHA-256 `fe14fccc…94242ba` (identical to `agerc.jp.dll`) — the JP
     originals are literally the archive's backup copies.
   * `patch/CA000AA.AGF` starts with `BM` (BMP header: 124×54, 32 bpp) — confirms OpenMaid's note that
     the translated patch's `.AGF` files are BMPs under AGF names.
   * `patch/SC0000.bin` (645,312 B) starts with `SYS4433 ` + 32-bit header words (60-byte header), and
     its SHA-256 `54d6bc4d8cf85e32…` matches the translated `SC0000.BIN` fingerprint published by
     OpenMaid's modding docs (untranslated is `e8db06e1…`).
   * `SYS4INI.BIN` (375,969 B) starts `S4IC433 ` followed by Shift-JIS title bytes; `SYS4RK.BIN` starts
     `S4RK`.
   The `.patch` hook above is what makes the `patch/` overlay work at runtime.

### 5.6 Dynamic unpacking attempt (Speakeasy 2.2.0)

* `speakeasy -t input/binaries/age.jp.exe --limits-per-run-time 35 --code-coverage …` ran the ASPack stub
  from `0x401000`. A 60 s CLI run executed 15.47M instructions and 331 API calls — `GetLocaleInfoA`,
  `GetVersionExA`, `WSAStartup`, `GetDiskFreeSpaceExA`, `GetLocalTime`, `VirtualAlloc`, `LoadLibraryA`,
  `MapViewOfFile` and others — from call sites in the high `.data` virtual range (`0x6a7928`, `0x6c52c0`,
  `0x6a7938`, `0x6a3078`, …), then hit the per-run timeout at `pc=0x6ca1d2`. Those calls are Delphi RTL
  initialisation, not engine calls (`investigation/re/work/reports/speakeasy_age_jp_mem.json`).
* `investigation/re/scripts/unpack_speakeasy.py` dumps the in-memory image (`investigation/re/work/age.jp.mem3.bin` after 210 s;
  `investigation/re/work/agerc.jp.mem3.bin` after 210 s with `--dll --no-exports`). The original sections in the module
  image are still packed: every section's raw prefix is byte-identical to the packed file (`age.jp.exe`
  `.text` 620,020/620,032 bytes, `.rdata` 83,968/83,968, …; same for `agerc.jp.dll`). What did get
  materialised is the zero-filled virtual tail of the last section — RVA `0x2a1800..0x2d9000` for
  `age.jp.exe` and `0x11f200..0x157000` for `agerc.jp.dll`: ~167–171 KB of Delphi code/data with 523
  ASCII strings such as `SOFTWARE\Borland\Delphi\RTL`, `Portions Copyright (c) 1983,99 Borland`,
  `TFileName`, `TSearchRecX`, `EHeapException`, `EDivByZero`, `GetLongPathNameA`. That is the
  ASPack/ASProtect stub's own Delphi runtime (consistent with DIE's ASProtect verdict), not the game
  payload; after 210 s the run stopped at `pc=0x6afde2` (age) / `0x1012cc99` (agerc), both inside that
  runtime, and the dump differs from the 70 s run by only ~350 bytes.
* No engine strings (`SYS4INI.BIN`, `AGE:IAGEService`, `ARCGameEngine`, `display:ScreenMode`) appeared in
  the module image or in the captured VirtualAlloc regions (`0x50000`, `0xa0000`) of the 60 s report, so
  the protected payload was not recovered. Speakeasy's x86 emulation spends minutes inside the Delphi
  protector runtime; borer's `unpack` command likewise produced only a partial image with its step
  budget exhausted. `unipacker` could not be installed (its pinned `unicorn-unipacker` fails to build
  here).
* To finish the JP unpacking: give Speakeasy a much larger budget or script Unicorn directly, hook
  `VirtualAlloc`/`VirtualProtect`, watch for writes into the module sections or new allocations, and scan
  every committed region for `SYS4INI.BIN`/`ARCGameEngine`; alternatively unpack under a Windows VM or
  Wine with x64dbg. The goal is a JP memory image to diff against the EN 4.33F / 29.0.1.0 builds.

### 5.7 Engine entry points / API map (initial)

* **`age.exe` service factory:** `_GetClassObject@4` (VA `0x48a460`) compares the name with `"AGE:reg"`
  and returns `*(DWORD*)0x5c9bc8 + 0xa4b78`; compares with `"AGE:IAGEService"` and returns `0x5c9ab8`;
  else 0. Both globals are in BSS (assigned at runtime). This is the COM-like contract the add-on DLL
  uses.
* **`agerc.dll` startup:** entry `0x10007d34` (`_DllMainCRTStartup`) → `0x10007c3e` (`__DllMainCRTStartup`)
  → `sub_10001000` on attach. `sub_10001000` stores the incoming handle in `dat_100a2a38`; calls
  `GetModuleHandleA(NULL)` (IAT `0x10012018`) and `GetProcAddress(..., "_GetClassObject@4")` (IAT
  `0x10012014`) and stores the resulting function pointer in `dat_100a2c48`.
* **Lazy service resolution in `agerc.dll`:** `_OperateMenu@16` (`0x10001070`) and `_ShowDialog@12` →
  `sub_100025f0` (`0x100025f0`) do: if `dat_100a2c40 == 0` → `dat_100a2c40 = (*dat_100a2c48)("AGE:reg")`;
  if `dat_100a2c44 == 0` → `dat_100a2c44 = (*dat_100a2c48)("AGE:IAGEService")`. `sub_100025f0` then
  dispatches by menu/dialog id (cases 2,3,4,8,9,10,0xffffffff) into Win32 `DialogBoxParamA` (IAT
  `0x100121c0`) with callbacks `sub_10001e80`, `sub_10002040`, `sub_10002270`, `sub_10002140`,
  `sub_10006bf0`, `sub_10006600`, copying strings/state through stack structs; `_FindClash@20`,
  `_GetLand@20`, `_GetEv@20`, `_SetMap*@20` implement the strategy-map query/update exports over
  globals around `0x100a2708`/`0x1005c840`.
* **`age.exe` startup:** CRT entry `0x55a5ad` → `sub_55a440` (main) → `sub_48f110` (engine init;
  252 blocks, 61 callees). `sub_48f110` looks for `SYS4INI.BIN`/`SYS3INI.BIN` via `sub_409d50`
  (message box error if both missing), reads `PATH=`, `RPATH=`, `RKEY=` (`set:RegRootPath`,
  `set:RegSubKey`, `set:RCVersion`), calls `sub_48d7a0`, etc. It may spawn `_.exe /FIX <path>` via
  `CreateProcessA`.
* **`age.exe` loads `agerc.dll`:** `sub_46e2d0` (RVA `0x6e2d0`, VA `0x46e2d0`) calls
  `LoadLibraryA("AGERC.DLL")`, then `GetProcAddress` for `_GetInstance@0`, `_ShowDialog@12`,
  `_OperateMenu@16`; failure shows `MessageBoxA` with a formatted message (`wsprintfA`), success calls
  `sub_46e1e0` which queries `\StringFileInfo\041103a4\FileVersion` via `GetFileVersionInfoA`/
  `VerQueryValueA`. (Note `0411` = Japanese, `03a4` = Shift-JIS code page.)
* **Engine subsystems inferred from RTTI/strings:** `IAGEService`, `Reg`/`RegFile`, `File`/`FileDB`/
  `AAIFileDB`, `ReadTextDB`, `Sys3Draw`/`SysCursor`/`Renderer`/`Font`/`Bmpdata`/`Alphadata`,
  `Movie` + DirectShow base classes, `Sound`/`PCM`/`OggVorbis`/`WavePCM`/`MIDI`/`Music`/`Voice`,
  `Input`, `Scene`, `Hook`, `Crypt`/`RSACrypt`, `Compress`, `Data`. Config/registry keys
  (`display:*`, `message:*`, `set:*`) and archive files (`SYS4INI.BIN`, `SYS4RK.BIN`, `SYS4AB.BIN`,
  `SYS4REG.INI`, `CALLBACK_*.BIN`) give natural breakpoints for further RE.

---

## 6. Recommended next steps for this project

1. **Finish unpacking the JP originals in memory** with a longer Speakeasy run or a direct Unicorn
   script hooking `VirtualAlloc`/`VirtualProtect` and scanning all committed regions (or x64dbg under
   Windows/Wine). Verify `SYS4INI.BIN`/`AGE:IAGEService` strings before trusting the dump. Use it to:
   * function-match JP 4.33G vs EN 4.33F (`borer diff` or signatures/fingerprints) and separate
     "4.33F vs 4.33G changes" from "English patch changes";
   * byte-diff unpacked JP `agerc.dll` against `agerc.en.dll` to isolate English code modifications
     (font/encoding/UI resource changes) from the original vendor code.
2. **Build a small "AGE map" in the repo** (`investigation/re/notes/`): exported functions, `AGE:reg`/`AGE:IAGEService`
   vtable methods, `Sub_*` functions by xrefs to `display:*`/`message:*` keys, `SYS4*` archive
   readers (`sub_409d50`, `sub_44eab0`), BIN script interpreter (`ReadTextDB`, `Command`/`Sys3Draw`
   strings), and patch hook. borer's project annotations (`set-type`, `save_project`, `export-pack`)
   or Kuna `decompile-project` output + ripgrep are good formats for agent consumption.
3. **Decompile the high-value targets first** (all read-only, outputs into `investigation/re/work/decomp/`):
   * `agerc.en.dll`: `_InitRect@20`, `_FindClash@20`, `_GetLand@20`, `_GetEv@20`, `_OperateMenu@16`,
     `_ShowDialog@12`/`sub_100025f0`, `_SetMap*@20`, `_SetChParams@20`.
   * `age.en.exe`: `_GetClassObject@4` (`0x48a460`), `sub_46e2d0`/`sub_46e1e0` (AGERC loader/version
     check), `sub_44eab0` (file open + `.patch` hook), `sub_48f110` (init/archives/registry),
     `sub_409d50` (archive lookup), and functions referencing `SYS4INI.BIN`, `SYS4RK.BIN`,
     `SYS4AB.BIN`, `ReadTextDB`, `Command`.
   * Validate selected routines with Unicorn/Speakeasy (e.g., path-rewrite logic, archive index parsing).
4. **Use the existing ecosystem for data formats instead of re-deriving everything:** OpenMaidEngine
   docs/tools for SYS4INI/ALF/BIN script format and Kamidori tables; `agetools` / `BinExtractALF` /
   `Eushully-Decompiler` / GARbro for ALF/AGF extraction; `Agf2Bmp2Agf` for AGF. Extract a few small
   sample files from the rar (`SYS4INI.BIN`, one BIN, one AGF) into `investigation/re/work/samples/` to test against
   those tools and against `sub_409d50`/`sub_44eab0` in age.exe.
5. **If you want a Ghidra/MCP workflow** (e.g., for REA/GhidraMCP/ReVa): `brew install ghidra`
   (JDK 25), build natives for macOS arm64 (`./gradlew buildNatives` or the make recipe in §2.2), then
   use GhidraMCP 2.0 (headless, pinned 12.1.4) or ReVa (Ghidra 12.2). Otherwise stay with Kuna + borer
   + our scripts, which are already local, versioned and fast.
6. **Agent harness:** add a `investigation/re/AGENTS.md`/skill documenting the verified commands, evidence rules
   (cite VA/RVA/offset + tool + version), and "no LLM-only claims" policy; if using MCP, register
   `borer` in no-arg mode (stdio) or a Kuna CLI skill, not both for the same task. Keep Kuna
   decompile-project outputs and borer project files in `investigation/re/work/` (gitignored) and commit only
   curated notes/scripts.

---

## 7. References (all accessed 2026-12-26)

**Tools / crates**
* Kuna — https://github.com/Noelo-Lab/kuna (v1.1025 release 2026-12-26; kuna.noelo.org; docs `kuna docs`).
* borer — https://github.com/borer-lol/borer (imjustprism/borer redirects there), https://pypi.org/project/borer/ (0.3.4 wheel metadata AGPL-3.0-only), crates.io `borer` 0.3.6 (2026-12-18, MIT).
* Ghidra — https://github.com/NationalSecurityAgency/ghidra (Ghidra_12.2_build 2026-10-22), discussion #9536 on missing macOS natives: https://github.com/NationalSecurityAgency/ghidra/discussions/9536, REA macOS native decompiler recipes: https://github.com/morluto/rea/blob/main/docs/getting-started/installation.md
* GhidraMCP (LaurieWired) 2.0 — https://github.com/LaurieWired/GhidraMCP ; ReVa — https://github.com/cyberkaida/reverse-engineering-assistant ; bethington/ghidra-mcp — https://github.com/bethington/ghidra-mcp ; pyghidra-mcp — https://github.com/clearbluejar/pyghidra-mcp ; census — https://dev.to/devirt/ghidra-mcp-servers-on-github-we-counted-138-of-them-1og6 (2026-11-12).
* REA — https://github.com/morluto/rea (v7.0.0, 2026-11-30), rea.tools.
* Kuna/borer comparisons and agent-RE notes — https://awesome-rea.com, https://github.com/zhuyansen/awesome-ai-reverse-engineering, https://github.com/songshikang0111/awesome-REA-cases (Awesome-REA / awesome-REA-cases).
* Rizin 0.9.1 / Cutter 2.5.0 — https://rizin.re, https://github.com/rizinorg/cutter ; relocatable bundle — https://github.com/GameDriver-io/gdio.rizin-bundle (2026-10-20).
* LIEF 1.0.0 — https://lief.investigation/re/blog/2026-07-13-lief-1-0-0/ ; https://github.com/lief-project/LIEF.
* goblin, pelite, iced-x86, yaxpeax-x86, object, capstone-rs — crates.io (versions in §2.1/§3).
* Detect It Easy 4.0.0 — https://github.com/horsicq/DIE-engine/releases/tag/4.0.0 (2026-11-05); retoolkit 2026.12 — https://github.com/mentebinaria/retoolkit/releases/tag/2026.12.
* Speakeasy — Mandiant `speakeasy-emulator` 2.2.0 (PyPI); Qiling 1.4.11 (2026-09-07); angr 10.0.8 (2026-12-01); Triton (2026-11); Miasm (2026-11); RetDec (2026-05).
* IDA 9.4 / official MCP — https://github.com/HexRaysSA/ida-mcp ; Binary Ninja 6.0 / MCP docs — https://docs.binary.ninja/guide/mcp.html ; radare2-mcp — https://github.com/radareorg/radare2-mcp. Comparison article (2026-12-04): https://notholy.com/en/blog/ai-tools-for-reverse-engineering

**LLM decompilation / benchmarks**
* LLM4Decompile (EMNLP 2024) — https://aclanthology.org/2024.emnlp-main.203.pdf ; SK²Decompile (ICLR 2026) — arXiv 2509.22114 ; Decaf / ASAP / CodeInverter — arXiv 2503.07215 / 2610.06900.
* DecBench — https://decbench.com/leaderboard/ ; snapshots/methodology — https://decbench.com/snapshots/.
* CODEFUSE-DEBENCH — https://arxiv.org/abs/2605.29490 ; Decompile-Diverge / DecompileBench summary — https://github.com/rohitg00/ai-engineering-from-scratch/blob/main/phases/13-tools-and-protocols/45-ai-assisted-reverse-engineering/docs/en.md
* LLM-agent Ghidra MCP readability study (May 2026) — https://ar5iv.labs.arxiv.org/html/2606.06838 ; Humans vs Machines (Oct 2026) — https://arxiv.org/html/2610.14960 ; obfuscated-binary GPT-5.5 + MCP study (Dec 2026) — https://aisecurity-portal.org/en/literature-database/from-binary-to-source-code-measuring-llms-reverse-engineering-capabilities-on-obfuscated-binaries/

**Eushully / AGE / Kamidori**
* OpenMaid / OpenMaidEngine — https://github.com/OpenMaid/OpenMaidEngine (MIT, v0.14.1 2026-12-12), https://openmaid.org, https://openmaid.org/docs/games/kamidori/, `docs/engine-re.md`.
* Eushully-Decompiler — https://github.com/Kelebek1/Eushully-Decompiler ; agetools — https://github.com/IDerr/agetools ; BinExtractALF — https://github.com/Zoltanar/BinExtractALF ; Agf2Bmp2Agf — https://github.com/Zoltanar/Agf2Bmp2Agf ; Eushully-Editor — https://github.com/andreili/Eushully-Editor ; GARbro — https://github.com/morkt/GARbro ; foxofice/alf — https://github.com/foxofice/alf ; PyVNTrans format notes — http://pyvntrans.blogspot.com/2013/04/format-specs-crowd-engine.html
* EushullyHub (OpenMaid-based multi-platform launcher listing Kamidori as SYS4 4.33G) — https://github.com/TomorrowX6/EushullyHub ; Fuwanovel/Eushully wiki notes on the Tenka Seiha translation patch (v1.1) — https://eushully.fandom.com/wiki/God_Catching_Alchemy_Meister

---

## 8. Files created / changed, ignore paths

```
investigation/re/README.md                        this report
investigation/re/.gitignore                       ignores .venv/, .venv-emu/, tools/, work/, __pycache__/, *.pyc
investigation/re/scripts/README.md                script usage + verified commands
investigation/re/scripts/triage_pe.py             PE triage (pefile)
investigation/re/scripts/diff_pe.py               structural + RVA diff (pefile; imports triage_pe)
investigation/re/scripts/find_refs.py             rel32/dword reference finder (pefile + capstone)
investigation/re/scripts/unpack_speakeasy.py      Speakeasy memory-image dumper
investigation/re/tools/rs-pe-triage/              Rust crate (Cargo.toml, Cargo.lock, src/main.rs, target/)
investigation/re/tools/uv-tools/ and investigation/re/tools/bin/borer   borer 0.3.4 (uv tool install)
investigation/re/tools/kuna/                      Kuna v1.1025 binary + specs
investigation/re/tools/rizin/                     relocatable rizin 0.9.1 + rz-ghidra 0.9.0 bundle
investigation/re/tools/die/                       Detect It Easy 4.0.0 portable (diec)
investigation/re/.venv/                           Python 3.15: lief, pefile, capstone, unicorn
investigation/re/.venv-emu/                       Python 3.12: speakeasy-emulator, unicorn
investigation/re/work/reports/                    all raw triage/diff/decompile/emulation outputs
investigation/re/work/rar_samples/                6 read-only-extracted archive entries (backup EXEs, SYS4INI.BIN, SYS4RK.BIN, patch samples)
investigation/re/work/*.mem*.bin                  Speakeasy memory dumps (see §5.6)
```

Root `.gitignore` is **not** edited (outside `investigation/re/`). The other subagent already added `input/` there.
To keep generated tooling out of git, add these paths at the root (or rely on `investigation/re/.gitignore`):

```
investigation/re/.venv/
investigation/re/.venv-emu/
investigation/re/tools/
investigation/re/work/
investigation/re/scripts/__pycache__/
```

No commits, pushes, external posts, or modifications to `input/` were made. Blockers: JP originals are
ASPack/ASProtect-packed, so JP-vs-EN byte comparison requires a completed in-memory unpack; Speakeasy
is slow (tens of seconds to millions of instructions per run) and `unipacker` does not build here;
Ghidra/macOS native decompiler is not installed (documented recipe instead); no commercial IDA/Binary
Ninja available.
