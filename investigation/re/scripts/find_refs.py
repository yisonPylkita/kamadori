#!/usr/bin/env python3
from __future__ import annotations

import argparse
import struct
import sys
from pathlib import Path

import pefile
from capstone import CS_ARCH_X86, CS_MODE_32, Cs


def rva_to_off(pe: pefile.PE, rva: int) -> int | None:
    for s in pe.sections:
        span = max(s.Misc_VirtualSize, s.SizeOfRawData)
        if s.VirtualAddress <= rva < s.VirtualAddress + span:
            d = rva - s.VirtualAddress
            if d < s.SizeOfRawData:
                return s.PointerToRawData + d
    return None


def off_to_rva(pe: pefile.PE, off: int) -> tuple[int, str] | None:
    for s in pe.sections:
        start = s.PointerToRawData
        if start <= off < start + s.SizeOfRawData:
            name = s.Name.rstrip(b"\x00 ").decode("latin1", "replace")
            return s.VirtualAddress + (off - start), name
    return None


def main() -> int:
    ap = argparse.ArgumentParser(description="Find code/data references into a target RVA range")
    ap.add_argument("binary", type=Path)
    ap.add_argument("start_rva", type=lambda x: int(x, 16))
    ap.add_argument("end_rva", type=lambda x: int(x, 16))
    ap.add_argument("--limit", type=int, default=80)
    args = ap.parse_args()

    data = args.binary.read_bytes()
    pe = pefile.PE(data=data, fast_load=True)
    base = pe.OPTIONAL_HEADER.ImageBase
    md = Cs(CS_ARCH_X86, CS_MODE_32)
    md.detail = False
    hits: list[tuple[int, str, str]] = []

    for s in pe.sections:
        raw = data[s.PointerToRawData:s.PointerToRawData + s.SizeOfRawData]
        sname = s.Name.rstrip(b"\x00 ").decode("latin1", "replace")
        va0 = base + s.VirtualAddress
        for i in range(len(raw) - 4):
            b0 = raw[i]
            if b0 in (0xE8, 0xE9):
                rel = struct.unpack_from("<i", raw, i + 1)[0]
                tgt_va = va0 + i + 5 + rel
                tgt_rva = tgt_va - base
                if args.start_rva <= tgt_rva < args.end_rva:
                    insns = list(md.disasm(raw[i:i + 16], va0 + i, count=1))
                    text = f"{insns[0].mnemonic} {insns[0].op_str}" if insns else raw[i:i + 5].hex()
                    hits.append((va0 + i, sname, f"{'call' if b0 == 0xE8 else 'jmp'} -> rva 0x{tgt_rva:x}: {text}"))
            val = struct.unpack_from("<I", raw, i)[0]
            if args.start_rva <= (val - base) < args.end_rva:
                hits.append((va0 + i, sname, f"dword 0x{val:08x} -> rva 0x{val - base:x}"))
    seen = set()
    shown = 0
    for va, sname, what in hits:
        if va in seen:
            continue
        seen.add(va)
        off = rva_to_off(pe, va - base)
        print(f"va=0x{va:08x} rva=0x{va - base:08x} off=0x{off or 0:x} sec={sname:<8} {what}")
        shown += 1
        if shown >= args.limit:
            break
    print(f"total hits: {len(seen)}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
