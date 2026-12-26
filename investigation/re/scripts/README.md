# `investigation/re/scripts` — reproducible triage helpers

All commands are run from the repository root. Inputs in `input/binaries/` are read-only; every
output goes to `investigation/re/work/` (ignored by git).

| Script | Interpreter | Purpose |
|---|---|---|
| `triage_pe.py` | `investigation/re/.venv/bin/python` (pefile) | Hashes, PE headers, sections + entropy, data directories, Rich header, imports/exports, resources, version info, TLS/debug/load config, overlay, strings. |
| `diff_pe.py` | `investigation/re/.venv/bin/python` (pefile) | Structural diff of two PEs plus optional RVA-mapped byte diff with change clusters, export/resource/import comparison. |
| `find_refs.py` | `investigation/re/.venv/bin/python` (pefile, capstone) | Finds rel32 `call`/`jmp` and dword references into a target RVA range (used to find who jumps into `.patch`). |
| `unpack_speakeasy.py` | `investigation/re/.venv-emu/bin/python` (speakeasy-emulator) | Emulates a PE up to a time limit and dumps the in-memory image (for unpacking ASPack samples; `--dll --no-exports` for DLLs, `--entry` to override the entry RVA). |

## Verified commands

```bash
investigation/re/.venv/bin/python investigation/re/scripts/triage_pe.py \
  input/binaries/age.en.exe input/binaries/agerc.en.dll \
  input/binaries/age.jp.exe input/binaries/agerc.jp.dll \
  --json investigation/re/work/reports/triage_all.json \
  --strings-out investigation/re/work/reports/strings_all.json \
  > investigation/re/work/reports/triage_all.txt

investigation/re/.venv/bin/python investigation/re/scripts/diff_pe.py input/binaries/agerc.en.dll input/binaries/agerc.jp.dll \
  --rva-compare --max-clusters 1 --json investigation/re/work/reports/diff_agerc.json \
  > investigation/re/work/reports/diff_agerc.txt

investigation/re/.venv/bin/python investigation/re/scripts/diff_pe.py input/binaries/age.en.exe input/binaries/age.jp.exe \
  --rva-compare --max-clusters 1 --json investigation/re/work/reports/diff_age.json \
  > investigation/re/work/reports/diff_age.txt

investigation/re/.venv/bin/python investigation/re/scripts/find_refs.py input/binaries/age.en.exe 230000 230300

investigation/re/.venv-emu/bin/python investigation/re/scripts/unpack_speakeasy.py input/binaries/age.jp.exe \
  investigation/re/work/age.jp.mem.bin --base 0x400000 --size 0x2da000 --seconds 35
```

## Rust CLI (`investigation/re/tools/rs-pe-triage`)

Source lives in `investigation/re/tools/rs-pe-triage/` (goblin 0.10.7, pelite 0.10.0, iced-x86 1.22.0,
yaxpeax-x86 2.2.1, object 0.41.1). Build and run:

```bash
cargo build --release --manifest-path investigation/re/tools/rs-pe-triage/Cargo.toml
investigation/re/tools/rs-pe-triage/target/release/rs-pe-triage summary input/binaries/agerc.en.dll
investigation/re/tools/rs-pe-triage/target/release/rs-pe-triage disasm input/binaries/age.en.exe 0x630000 24
```

`summary` prints PE metadata from goblin, section mapping from pelite, and header values from
`object`; `disasm` decodes with both iced-x86 and yaxpeax-x86 so the two independent decoders can be
cross-checked.
