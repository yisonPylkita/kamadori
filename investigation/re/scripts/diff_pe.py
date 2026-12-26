#!/usr/bin/env python3
from __future__ import annotations

import argparse
import hashlib
import json
import sys
from pathlib import Path

import pefile

from triage_pe import debug_info, delay_imports_info, exports_info, imports_info, load_config, parse_resources, rich_header, tls_info, version_info


def rva_map(data: bytes, pe: pefile.PE, rva: int, size: int) -> bytes | None:
    for s in pe.sections:
        span = max(s.Misc_VirtualSize, s.SizeOfRawData)
        if s.VirtualAddress <= rva < s.VirtualAddress + span:
            d = rva - s.VirtualAddress
            if d < s.SizeOfRawData:
                off = s.PointerToRawData + d
                return data[off:off + size]
    return None


def section_md5(data: bytes, s) -> str:
    return hashlib.md5(data[s.PointerToRawData:s.PointerToRawData + s.SizeOfRawData]).hexdigest()


def brief_imports(pe: pefile.PE) -> dict[str, int]:
    out = {}
    for entry in getattr(pe, "DIRECTORY_ENTRY_IMPORT", []):
        dll = entry.dll.decode("latin1", "replace").lower()
        out[dll] = out.get(dll, 0) + len(entry.imports)
    return out


def header_row(field: str, a, b) -> str:
    marker = "  " if a == b else "! "
    return f"{marker}{field:<22} {str(a):<36} {str(b)}"


def run(path_a: Path, path_b: Path, rva_compare: bool, max_clusters: int, json_out: Path | None) -> int:
    da = path_a.read_bytes()
    db = path_b.read_bytes()
    pa = pefile.PE(data=da, fast_load=False)
    pb = pefile.PE(data=db, fast_load=False)
    ia = pa.OPTIONAL_HEADER.ImageBase
    ib = pb.OPTIONAL_HEADER.ImageBase

    print(f"A = {path_a} ({len(da)} bytes, sha256 {hashlib.sha256(da).hexdigest()})")
    print(f"B = {path_b} ({len(db)} bytes, sha256 {hashlib.sha256(db).hexdigest()})")
    print()
    print(f"{'  '}{'field':<22} {'A':<36} B")
    rows = [
        ("machine", f"0x{pa.FILE_HEADER.Machine:04x}", f"0x{pb.FILE_HEADER.Machine:04x}"),
        ("characteristics", f"0x{pa.FILE_HEADER.Characteristics:04x}", f"0x{pb.FILE_HEADER.Characteristics:04x}"),
        ("timestamp", f"0x{pa.FILE_HEADER.TimeDateStamp:08x}", f"0x{pb.FILE_HEADER.TimeDateStamp:08x}"),
        ("linker", f"{pa.OPTIONAL_HEADER.MajorLinkerVersion}.{pa.OPTIONAL_HEADER.MinorLinkerVersion}", f"{pb.OPTIONAL_HEADER.MajorLinkerVersion}.{pb.OPTIONAL_HEADER.MinorLinkerVersion}"),
        ("subsystem", pa.OPTIONAL_HEADER.Subsystem, pb.OPTIONAL_HEADER.Subsystem),
        ("dll_characteristics", f"0x{pa.OPTIONAL_HEADER.DllCharacteristics:04x}", f"0x{pb.OPTIONAL_HEADER.DllCharacteristics:04x}"),
        ("image_base", f"0x{ia:08x}", f"0x{ib:08x}"),
        ("entry_rva", f"0x{pa.OPTIONAL_HEADER.AddressOfEntryPoint:08x}", f"0x{pb.OPTIONAL_HEADER.AddressOfEntryPoint:08x}"),
        ("size_of_image", f"0x{pa.OPTIONAL_HEADER.SizeOfImage:08x}", f"0x{pb.OPTIONAL_HEADER.SizeOfImage:08x}"),
        ("size_of_headers", f"0x{pa.OPTIONAL_HEADER.SizeOfHeaders:08x}", f"0x{pb.OPTIONAL_HEADER.SizeOfHeaders:08x}"),
        ("checksum", f"0x{pa.OPTIONAL_HEADER.CheckSum:08x}", f"0x{pb.OPTIONAL_HEADER.CheckSum:08x}"),
        ("sections", len(pa.sections), len(pb.sections)),
        ("libraries", len(pa.DIRECTORY_ENTRY_IMPORT), len(pb.DIRECTORY_ENTRY_IMPORT)),
        ("imports", sum(len(x.imports) for x in pa.DIRECTORY_ENTRY_IMPORT), sum(len(x.imports) for x in pb.DIRECTORY_ENTRY_IMPORT)),
        ("exports", len(pa.DIRECTORY_ENTRY_EXPORT.symbols) if hasattr(pa, "DIRECTORY_ENTRY_EXPORT") else 0, len(pb.DIRECTORY_ENTRY_EXPORT.symbols) if hasattr(pb, "DIRECTORY_ENTRY_EXPORT") else 0),
    ]
    for field, a, b in rows:
        print(header_row(field, a, b))
    ra = rich_header(pa)
    rb = rich_header(pb)
    print(header_row("rich_checksum", ra["checksum"] if ra else None, rb["checksum"] if rb else None))
    print(header_row("rich_entries", len(ra["entries"]) if ra else 0, len(rb["entries"]) if rb else 0))
    va = version_info(pa)
    vb = version_info(pb)
    print(header_row("file_version", va.get("FileVersion"), vb.get("FileVersion")))
    print(header_row("product_version", va.get("ProductVersion"), vb.get("ProductVersion")))
    print(header_row("tls", bool(tls_info(pa)), bool(tls_info(pb))))
    print(header_row("debug", len(debug_info(pa)), len(debug_info(pb))))
    print(header_row("load_config", bool(load_config(pa)), bool(load_config(pb))))
    print(header_row("delay_imports", len(delay_imports_info(pa)), len(delay_imports_info(pb))))
    print(header_row("overlay_offset", pa.get_overlay_data_start_offset(), pb.get_overlay_data_start_offset()))
    print()

    print("sections:")
    print(f"  {'A name':<10} {'A va':<10} {'A vsize':<10} {'A raw':<10} {'A md5':<34} {'B name':<10} {'B va':<10} {'B vsize':<10} {'B raw':<10} B md5")
    na, nb = len(pa.sections), len(pb.sections)
    for i in range(max(na, nb)):
        if i < na:
            sa = pa.sections[i]
            a = (sa.Name.split(b"\x00", 1)[0].decode("latin1", "replace"), f"0x{sa.VirtualAddress:08x}", f"0x{sa.Misc_VirtualSize:08x}", f"0x{sa.SizeOfRawData:08x}", section_md5(da, sa))
        else:
            a = ("-",) * 5
        if i < nb:
            sb = pb.sections[i]
            b = (sb.Name.split(b"\x00", 1)[0].decode("latin1", "replace"), f"0x{sb.VirtualAddress:08x}", f"0x{sb.Misc_VirtualSize:08x}", f"0x{sb.SizeOfRawData:08x}", section_md5(db, sb))
        else:
            b = ("-",) * 5
        changes = sum(1 for x, y in zip(a, b) if x != y)
        mark = " " if changes == 0 else "*"
        print(f"{mark} {'  '.join(a):<104} {'  '.join(b)}")
    print()

    libs_a = brief_imports(pa)
    libs_b = brief_imports(pb)
    print("import DLL set diff (case-insensitive counts):")
    for dll in sorted(set(libs_a) | set(libs_b)):
        ca, cb = libs_a.get(dll, 0), libs_b.get(dll, 0)
        if ca != cb:
            print(f"  {dll:<20} A={ca:<4} B={cb}")
    print()

    ea = exports_info(pa)
    eb = exports_info(pb)
    print(f"exports diff: A={len(ea)} B={len(eb)}")
    emap_a = {(e["ordinal"], e["name"]): e["rva"] for e in ea}
    emap_b = {(e["ordinal"], e["name"]): e["rva"] for e in eb}
    for k in sorted(set(emap_a) | set(emap_b)):
        if emap_a.get(k) != emap_b.get(k):
            print(f"  {k}: A={emap_a.get(k)} B={emap_b.get(k)}")
    print(f"  exports with identical ordinal+name+RVA: {sum(1 for k in set(emap_a) & set(emap_b) if emap_a[k] == emap_b[k])}/{max(len(emap_a), len(emap_b))}")
    print()

    resa = {(r["type"], r["name"], r["lang"]): (r["size"], r["md5"]) for r in parse_resources(pa)}
    resb = {(r["type"], r["name"], r["lang"]): (r["size"], r["md5"]) for r in parse_resources(pb)}
    same = [k for k in set(resa) & set(resb) if resa[k] == resb[k]]
    diff = [k for k in set(resa) & set(resb) if resa[k] != resb[k]]
    onlya = sorted(set(resa) - set(resb))
    onlyb = sorted(set(resb) - set(resa))
    print(f"resources: identical={len(same)} changed={len(diff)} only_A={len(onlya)} only_B={len(onlyb)}")
    for k in sorted(diff):
        print(f"  changed {k}: A={resa[k]} B={resb[k]}")
    print()

    stats = {}
    if rva_compare:
        common_base = ia == ib
        print("per-section RVA content comparison (A file mapped by RVA vs B file mapped by RVA):")
        if not common_base:
            print(f"  note: image bases differ (A 0x{ia:x}, B 0x{ib:x}); comparing by RVA, not VA")
        for sa in pa.sections:
            name = sa.Name.split(b"\x00", 1)[0].decode("latin1", "replace")
            span = max(sa.Misc_VirtualSize, sa.SizeOfRawData)
            total = 0
            equal = 0
            clusters = []
            cur = None
            rva = sa.VirtualAddress
            end = sa.VirtualAddress + span
            while rva < end:
                chunk = min(64, end - rva)
                ba = rva_map(da, pa, rva, chunk)
                bb = rva_map(db, pb, rva, chunk)
                for j in range(chunk):
                    x = ba[j] if ba and j < len(ba) else 0
                    y = bb[j] if bb and j < len(bb) else 0
                    total += 1
                    if x == y:
                        if cur:
                            clusters.append(cur)
                            cur = None
                        equal += 1
                    else:
                        if cur is None:
                            cur = [rva + j, rva + j, 0, 0]
                        cur[1] = rva + j + 1
                        cur[2] += 1
                rva += chunk
            if cur:
                clusters.append(cur)
            clusters = [c for c in clusters if c[2] > 0]
            sizes = [c[2] for c in clusters]
            print(f"  {name:<10} rva=0x{sa.VirtualAddress:08x} span=0x{span:x} equal={equal} diff={total - equal} ({100.0 * (total - equal) / total if total else 0:.2f}%) clusters={len(clusters)} max_cluster={max(sizes) if sizes else 0}")
            for c in clusters[:max_clusters]:
                a16 = rva_map(da, pa, c[0], min(16, c[1] - c[0])) or b""
                b16 = rva_map(db, pb, c[0], min(16, c[1] - c[0])) or b""
                print(f"    rva 0x{c[0]:08x}..0x{c[1]:08x} len={c[2]} A={a16.hex()} B={b16.hex()}")
            if len(clusters) > max_clusters:
                print(f"    ... {len(clusters) - max_clusters} more clusters")
            stats[name] = {"rva": hex(sa.VirtualAddress), "span": span, "equal": equal, "diff": total - equal, "clusters": len(clusters)}

    if json_out:
        json_out.parent.mkdir(parents=True, exist_ok=True)
        json_out.write_text(json.dumps({
            "a": str(path_a),
            "b": str(path_b),
            "header": {f: [a, b] for f, a, b in rows},
            "resources": {"identical": len(same), "changed": [[list(k), resa[k], resb[k]] for k in sorted(diff)], "only_a": [list(k) for k in onlya], "only_b": [list(k) for k in onlyb]},
            "exports": {"a": len(ea), "b": len(eb), "identical": sum(1 for k in set(emap_a) & set(emap_b) if emap_a[k] == emap_b[k])},
            "section_rva_compare": stats,
        }, indent=2))
    return 0


def main() -> int:
    ap = argparse.ArgumentParser(description="Structural and RVA-level diff of two PE files")
    ap.add_argument("a", type=Path)
    ap.add_argument("b", type=Path)
    ap.add_argument("--rva-compare", action="store_true")
    ap.add_argument("--max-clusters", type=int, default=4)
    ap.add_argument("--json", type=Path, default=None)
    args = ap.parse_args()
    return run(args.a, args.b, args.rva_compare, args.max_clusters, args.json)


if __name__ == "__main__":
    sys.exit(main())
