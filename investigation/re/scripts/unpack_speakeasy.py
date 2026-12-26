#!/usr/bin/env python3
from __future__ import annotations

import argparse
import sys
from pathlib import Path

import speakeasy


def main() -> int:
    ap = argparse.ArgumentParser(description="Run Speakeasy on a PE and dump the unpacked in-memory image")
    ap.add_argument("binary", type=Path)
    ap.add_argument("out", type=Path)
    ap.add_argument("--base", type=lambda x: int(x, 0), required=True)
    ap.add_argument("--size", type=lambda x: int(x, 0), required=True)
    ap.add_argument("--seconds", type=float, default=35.0)
    ap.add_argument("--entry", type=lambda x: int(x, 0), default=None)
    ap.add_argument("--dll", action="store_true")
    ap.add_argument("--no-exports", action="store_true")
    args = ap.parse_args()

    cfg = {"limits": {"per_run_time": args.seconds}}
    if args.no_exports:
        cfg["runs"] = {"exports": False, "children": False}
    se = speakeasy.Speakeasy(config=cfg)
    mod = se.load_module(str(args.binary))
    try:
        if args.entry is not None:
            se.run_module(mod, entry_point=args.entry)
        else:
            se.run_module(mod)
    except Exception as exc:
        print(f"emulation stopped: {type(exc).__name__}: {exc}", file=sys.stderr)
    try:
        print(f"stopped at pc=0x{se.get_pc():x}")
    except Exception as exc:
        print(f"pc unavailable: {exc}", file=sys.stderr)
    chunks = []
    step = 0x10000
    pos = 0
    while pos < args.size:
        n = min(step, args.size - pos)
        chunks.append(se.mem_read(args.base + pos, n))
        pos += n
    blob = b"".join(chunks)
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_bytes(blob)
    print(f"wrote {len(blob)} bytes from 0x{args.base:x} to {args.out}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
