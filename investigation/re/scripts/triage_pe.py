#!/usr/bin/env python3
from __future__ import annotations

import argparse
import collections
import hashlib
import json
import math
import re
import sys
from pathlib import Path

import pefile


def entropy(data: bytes) -> float:
    if not data:
        return 0.0
    counts = collections.Counter(data)
    n = len(data)
    return -sum((c / n) * math.log2(c / n) for c in counts.values())


def md5(data: bytes) -> str:
    return hashlib.md5(data).hexdigest()


def sha256(data: bytes) -> str:
    return hashlib.sha256(data).hexdigest()


def rva_to_offset(pe: pefile.PE, rva: int) -> int | None:
    for s in pe.sections:
        span = max(s.Misc_VirtualSize, s.SizeOfRawData)
        if s.VirtualAddress <= rva < s.VirtualAddress + span:
            delta = rva - s.VirtualAddress
            if delta < s.SizeOfRawData:
                return s.PointerToRawData + delta
            return None
    return None


def section_for_rva(pe: pefile.PE, rva: int) -> str | None:
    for s in pe.sections:
        span = max(s.Misc_VirtualSize, s.SizeOfRawData)
        if s.VirtualAddress <= rva < s.VirtualAddress + span:
            return f"{s.Name.split(b'\x00', 1)[0].decode('latin1')}@0x{s.VirtualAddress:x}"
    return None


def file_characteristics(pe: pefile.PE) -> list[str]:
    flags = pe.FILE_HEADER.Characteristics
    names = []
    table = {
        0x0001: "RELOCS_STRIPPED",
        0x0002: "EXECUTABLE_IMAGE",
        0x0004: "LINE_NUMS_STRIPPED",
        0x0008: "LOCAL_SYMS_STRIPPED",
        0x0010: "AGGRESSIVE_WS_TRIM",
        0x0020: "LARGE_ADDRESS_AWARE",
        0x0100: "32BIT_MACHINE",
        0x0200: "DEBUG_STRIPPED",
        0x0400: "REMOVABLE_RUN_FROM_SWAP",
        0x0800: "NET_RUN_FROM_SWAP",
        0x1000: "SYSTEM",
        0x2000: "DLL",
        0x4000: "UP_SYSTEM_ONLY",
    }
    for bit, name in table.items():
        if flags & bit:
            names.append(name)
    return names


def dll_characteristics(pe: pefile.PE) -> list[str]:
    flags = pe.OPTIONAL_HEADER.DllCharacteristics
    names = []
    table = {
        0x0020: "HIGH_ENTROPY_VA",
        0x0040: "DYNAMIC_BASE",
        0x0080: "FORCE_INTEGRITY",
        0x0100: "NX_COMPAT",
        0x0200: "NO_ISOLATION",
        0x0400: "NO_SEH",
        0x0800: "NO_BIND",
        0x1000: "APPCONTAINER",
        0x2000: "WDM_DRIVER",
        0x4000: "GUARD_CF",
        0x8000: "TERMINAL_SERVER_AWARE",
    }
    for bit, name in table.items():
        if flags & bit:
            names.append(name)
    return names


def sec_name(s) -> str:
    return s.Name.split(b"\x00", 1)[0].decode("latin1", "replace")


def extract_strings(data: bytes, min_len: int = 5) -> dict[str, list[dict]]:
    ascii_hits = []
    for m in re.finditer(rb"[\x20-\x7e]{%d,}" % min_len, data):
        ascii_hits.append({"offset": m.start(), "text": m.group().decode("ascii")})
    utf16_hits = []
    pattern = re.compile((rb"(?:[\x20-\x7e]\x00){%d,}" % min_len))
    for m in pattern.finditer(data):
        text = m.group().decode("utf-16le", "replace")
        utf16_hits.append({"offset": m.start(), "text": text})
    return {"ascii": ascii_hits, "utf16le": utf16_hits}


def parse_resources(pe: pefile.PE) -> list[dict]:
    out = []
    if not hasattr(pe, "DIRECTORY_ENTRY_RESOURCE"):
        return out
    for type_entry in pe.DIRECTORY_ENTRY_RESOURCE.entries:
        type_name = str(type_entry.name) if type_entry.name is not None else pefile.RESOURCE_TYPE.get(type_entry.struct.Id, str(type_entry.struct.Id))
        for name_entry in getattr(type_entry, "directory", None).entries if getattr(type_entry, "directory", None) else []:
            item_name = str(name_entry.name) if name_entry.name is not None else str(name_entry.struct.Id)
            lang_entry = getattr(name_entry, "directory", None)
            if not lang_entry:
                continue
            for lang in lang_entry.entries:
                d = lang.data.struct
                raw = d.OffsetToData
                size = d.Size
                off = pe.get_offset_from_rva(raw)
                blob = pe.__data__[off:off + size]
                out.append({
                    "type": type_name,
                    "name": item_name,
                    "lang": lang.struct.Id,
                    "rva": raw,
                    "offset": off,
                    "size": size,
                    "md5": md5(blob),
                    "sha256": sha256(blob),
                })
    return out


def version_info(pe: pefile.PE) -> dict:
    result: dict[str, str] = {}
    if not hasattr(pe, "FileInfo"):
        return result
    for fileinfo_list in pe.FileInfo:
        for entry in fileinfo_list:
            if not hasattr(entry, "StringTable"):
                continue
            for table in entry.StringTable:
                for k, v in table.entries.items():
                    key = k.decode("utf-8", "replace") if isinstance(k, bytes) else str(k)
                    val = v.decode("utf-8", "replace") if isinstance(v, bytes) else str(v)
                    result[key] = val
    return result


def rich_header(pe: pefile.PE) -> dict | None:
    try:
        rich = pe.parse_rich_header()
    except Exception:
        return None
    if not rich:
        return None
    values = rich.get("values") or []
    pairs = []
    for i in range(0, len(values) - 1, 2):
        prod = values[i]
        count = values[i + 1]
        pairs.append({"product_id": prod >> 16, "build": prod & 0xFFFF, "count": count})
    return {"checksum": f"0x{rich.get('checksum', 0):08x}", "entries": pairs}


def tls_info(pe: pefile.PE) -> dict | None:
    if not hasattr(pe, "DIRECTORY_ENTRY_TLS"):
        return None
    st = pe.DIRECTORY_ENTRY_TLS.struct
    callbacks = []
    cb_rva = st.AddressOfCallBacks - pe.OPTIONAL_HEADER.ImageBase
    off = rva_to_offset(pe, cb_rva)
    if off is not None and cb_rva > 0:
        for i in range(16):
            raw = pe.__data__[off + i * 4: off + i * 4 + 4]
            if len(raw) < 4:
                break
            value = int.from_bytes(raw, "little")
            if value == 0:
                break
            callbacks.append(f"0x{value:08x}")
    return {
        "start_address_of_raw_data": f"0x{st.StartAddressOfRawData:08x}",
        "end_address_of_raw_data": f"0x{st.EndAddressOfRawData:08x}",
        "address_of_index": f"0x{st.AddressOfIndex:08x}",
        "address_of_callbacks": f"0x{st.AddressOfCallBacks:08x}",
        "size_of_zero_fill": st.SizeOfZeroFill,
        "characteristics": f"0x{st.Characteristics:08x}",
        "callbacks": callbacks,
    }


def debug_info(pe: pefile.PE) -> list[dict]:
    out = []
    if not hasattr(pe, "DIRECTORY_ENTRY_DEBUG"):
        return out
    for entry in pe.DIRECTORY_ENTRY_DEBUG:
        d = entry.struct
        item = {
            "type": entry.struct.Type,
            "type_name": pefile.DEBUG_TYPE.get(d.Type, str(d.Type)) if hasattr(pefile, "DEBUG_TYPE") else str(d.Type),
            "timestamp": d.TimeDateStamp,
            "size": d.SizeOfData,
            "address_of_raw_data": f"0x{d.AddressOfRawData:08x}",
            "pointer_to_raw_data": f"0x{d.PointerToRawData:08x}",
        }
        if d.Type == 2 and d.SizeOfData >= 24:
            off = d.PointerToRawData
            raw = pe.__data__[off:off + d.SizeOfData]
            if raw[:4] == b"RSDS":
                guid = raw[4:20]
                age = int.from_bytes(raw[20:24], "little")
                path = raw[24:].split(b"\x00", 1)[0].decode("latin1", "replace")
                item["codeview"] = {"pdb": path, "guid": guid.hex(), "age": age}
            elif raw[:4] == b"NB10":
                item["codeview"] = {"pdb": raw[16:].split(b"\x00", 1)[0].decode("latin1", "replace")}
        out.append(item)
    return out


def load_config(pe: pefile.PE) -> dict | None:
    if not hasattr(pe, "DIRECTORY_ENTRY_LOAD_CONFIG"):
        return None
    st = pe.DIRECTORY_ENTRY_LOAD_CONFIG.struct
    out = {"size": st.Size}
    for field in ("SecurityCookie", "SEHandlerTable", "SEHandlerCount", "GuardCFCheckFunctionPointer", "GuardCFDispatchFunctionPointer", "GuardCFFunctionTable", "GuardCFFunctionCount", "GuardFlags"):
        if hasattr(st, field):
            val = getattr(st, field)
            out[field] = f"0x{val:x}" if isinstance(val, int) else val
    return out


def imports_info(pe: pefile.PE) -> list[dict]:
    out = []
    for entry in getattr(pe, "DIRECTORY_ENTRY_IMPORT", []):
        dll = entry.dll.decode("latin1", "replace")
        funcs = []
        for imp in entry.imports:
            funcs.append({"name": imp.name.decode("latin1", "replace") if imp.name else None, "ordinal": imp.ordinal, "iat_rva": f"0x{imp.address - pe.OPTIONAL_HEADER.ImageBase:08x}"})
        out.append({"dll": dll, "functions": funcs})
    return out


def delay_imports_info(pe: pefile.PE) -> list[dict]:
    out = []
    for entry in getattr(pe, "DIRECTORY_ENTRY_DELAY_IMPORT", []):
        dll = entry.dll.decode("latin1", "replace")
        funcs = [imp.name.decode("latin1", "replace") if imp.name else f"ord_{imp.ordinal}" for imp in entry.imports]
        out.append({"dll": dll, "functions": funcs})
    return out


def exports_info(pe: pefile.PE) -> list[dict]:
    out = []
    if not hasattr(pe, "DIRECTORY_ENTRY_EXPORT"):
        return out
    for exp in pe.DIRECTORY_ENTRY_EXPORT.symbols:
        out.append({
            "ordinal": exp.ordinal,
            "name": exp.name.decode("latin1", "replace") if exp.name else None,
            "rva": f"0x{exp.address:08x}",
            "offset": rva_to_offset(pe, exp.address) if exp.address else None,
            "forwarder": exp.forwarder.decode("latin1", "replace") if exp.forwarder else None,
        })
    return out


def data_directories(pe: pefile.PE) -> list[dict]:
    names = [
        "EXPORT", "IMPORT", "RESOURCE", "EXCEPTION", "SECURITY", "BASERELOC", "DEBUG", "ARCHITECTURE",
        "GLOBALPTR", "TLS", "LOAD_CONFIG", "BOUND_IMPORT", "IAT", "DELAY_IMPORT", "COM_DESCRIPTOR", "RESERVED",
    ]
    out = []
    for i, dd in enumerate(pe.OPTIONAL_HEADER.DATA_DIRECTORY):
        if dd.VirtualAddress or dd.Size:
            out.append({"index": i, "name": names[i] if i < len(names) else f"DIR_{i}", "rva": f"0x{dd.VirtualAddress:08x}", "size": dd.Size})
    return out


def triage(path: Path, min_strings: int) -> dict:
    data = path.read_bytes()
    pe = pefile.PE(data=data, fast_load=False)
    image_base = pe.OPTIONAL_HEADER.ImageBase
    sections = []
    for s in pe.sections:
        raw = data[s.PointerToRawData:s.PointerToRawData + s.SizeOfRawData]
        sections.append({
            "name": sec_name(s),
            "virtual_address": f"0x{s.VirtualAddress:08x}",
            "virtual_size": f"0x{s.Misc_VirtualSize:08x}",
            "pointer_to_raw_data": f"0x{s.PointerToRawData:08x}",
            "size_of_raw_data": f"0x{s.SizeOfRawData:08x}",
            "characteristics": f"0x{s.Characteristics:08x}",
            "entropy": round(entropy(raw), 4),
            "md5": md5(raw),
            "sha256": sha256(raw),
        })
    overlay_off = pe.get_overlay_data_start_offset()
    overlay = None
    if overlay_off is not None:
        blob = data[overlay_off:]
        overlay = {"offset": overlay_off, "size": len(blob), "md5": md5(blob), "entropy": round(entropy(blob), 4)}
    entry = pe.OPTIONAL_HEADER.AddressOfEntryPoint
    imports = imports_info(pe)
    import_count = sum(len(x["functions"]) for x in imports)
    strings = extract_strings(data, max(min_strings, 4))
    result = {
        "path": str(path),
        "size": len(data),
        "md5": md5(data),
        "sha256": sha256(data),
        "imphash": pe.get_imphash(),
        "machine": f"0x{pe.FILE_HEADER.Machine:04x}",
        "characteristics": f"0x{pe.FILE_HEADER.Characteristics:04x}",
        "characteristics_flags": file_characteristics(pe),
        "time_date_stamp": f"0x{pe.FILE_HEADER.TimeDateStamp:08x}",
        "linker": f"{pe.OPTIONAL_HEADER.MajorLinkerVersion}.{pe.OPTIONAL_HEADER.MinorLinkerVersion}",
        "optional_magic": f"0x{pe.OPTIONAL_HEADER.Magic:04x}",
        "subsystem": pe.OPTIONAL_HEADER.Subsystem,
        "dll_characteristics": f"0x{pe.OPTIONAL_HEADER.DllCharacteristics:04x}",
        "dll_characteristics_flags": dll_characteristics(pe),
        "image_base": f"0x{image_base:08x}",
        "entry_rva": f"0x{entry:08x}",
        "entry_va": f"0x{image_base + entry:08x}",
        "entry_file_offset": rva_to_offset(pe, entry),
        "entry_section": section_for_rva(pe, entry),
        "size_of_image": f"0x{pe.OPTIONAL_HEADER.SizeOfImage:08x}",
        "size_of_headers": f"0x{pe.OPTIONAL_HEADER.SizeOfHeaders:08x}",
        "checksum": f"0x{pe.OPTIONAL_HEADER.CheckSum:08x}",
        "data_directories": data_directories(pe),
        "sections": sections,
        "overlay": overlay,
        "rich_header": rich_header(pe),
        "tls": tls_info(pe),
        "debug": debug_info(pe),
        "load_config": load_config(pe),
        "resources": parse_resources(pe),
        "version_info": version_info(pe),
        "imports": imports,
        "import_count": import_count,
        "delay_imports": delay_imports_info(pe),
        "exports": exports_info(pe),
        "strings_counts": {"ascii": len(strings["ascii"]), "utf16le": len(strings["utf16le"])},
        "warnings": list(pe.get_warnings()),
    }
    result["strings"] = strings
    pe.close()
    return result


def print_summary(r: dict, max_imports: int = 12) -> None:
    print(f"== {r['path']} ==")
    print(f"size={r['size']} md5={r['md5']} sha256={r['sha256']}")
    print(f"imphash={r['imphash']} linker={r['linker']} machine={r['machine']} subsystem={r['subsystem']} dll_chars={r['dll_characteristics']} {r['dll_characteristics_flags']}")
    print(f"characteristics={r['characteristics']} {r['characteristics_flags']}")
    print(f"timestamp={r['time_date_stamp']} image_base={r['image_base']} entry={r['entry_va']} rva={r['entry_rva']} offset={r['entry_file_offset']} section={r['entry_section']}")
    print(f"size_of_image={r['size_of_image']} size_of_headers={r['size_of_headers']} checksum={r['checksum']}")
    print("sections:")
    for s in r["sections"]:
        print(f"  {s['name']:<10} va={s['virtual_address']} vsize={s['virtual_size']} raw_off={s['pointer_to_raw_data']} raw_size={s['size_of_raw_data']} chars={s['characteristics']} entropy={s['entropy']:.3f} md5={s['md5']}")
    print("data directories:")
    for d in r["data_directories"]:
        print(f"  {d['name']:<14} rva={d['rva']} size=0x{d['size']:x}")
    print("imports:")
    for i in r["imports"]:
        names = [f["name"] if f["name"] else f"ord_{f['ordinal']}" for f in i["functions"]]
        shown = ", ".join(names[:max_imports])
        more = f" (+{len(names) - max_imports} more)" if len(names) > max_imports else ""
        print(f"  {i['dll']} ({len(names)}): {shown}{more}")
    print(f"total imports: {r['import_count']} across {len(r['imports'])} DLLs")
    if r["delay_imports"]:
        print("delay imports:")
        for i in r["delay_imports"]:
            print(f"  {i['dll']} ({len(i['functions'])}): {', '.join(i['functions'][:max_imports])}")
    print(f"exports ({len(r['exports'])}):")
    for e in r["exports"][:40]:
        print(f"  ord={e['ordinal']} rva={e['rva']} off={e['offset']} name={e['name']} forwarder={e['forwarder']}")
    if r["overlay"]:
        print(f"overlay: offset={r['overlay']['offset']} size={r['overlay']['size']} md5={r['overlay']['md5']} entropy={r['overlay']['entropy']}")
    if r["rich_header"]:
        ents = ", ".join(f"{e['product_id']}/{e['build']}x{e['count']}" for e in r["rich_header"]["entries"][:12])
        print(f"rich: checksum={r['rich_header']['checksum']} entries={len(r['rich_header']['entries'])} [{ents}]")
    if r["tls"]:
        print(f"tls: {r['tls']}")
    print(f"debug entries: {len(r['debug'])}")
    for d in r["debug"]:
        print(f"  {d}")
    if r["load_config"]:
        print(f"load_config: {r['load_config']}")
    types = collections.Counter(x["type"] for x in r["resources"])
    print(f"resources: {dict(types)}")
    for res in r["resources"]:
        if res["type"] in ("RT_MANIFEST", "RT_VERSION", "RT_RCDATA") or res["size"] > 4096:
            print(f"  {res['type']} id={res['name']} lang={res['lang']} rva=0x{res['rva']:x} off=0x{res['offset']:x} size={res['size']} md5={res['md5']}")
    print(f"version_info: {r['version_info']}")
    print(f"strings: {r['strings_counts']}")
    if r["warnings"]:
        print(f"warnings ({len(r['warnings'])}): {r['warnings'][:6]}")


def main() -> int:
    ap = argparse.ArgumentParser(description="PE triage for the Kamidori engine binaries")
    ap.add_argument("binaries", nargs="+", type=Path)
    ap.add_argument("--json", type=Path, default=None, help="write full JSON report to this path")
    ap.add_argument("--strings-out", type=Path, default=None, help="write extracted strings (JSON) to this path")
    ap.add_argument("--strings", type=int, default=0, help="minimum string length; 0 keeps strings out of JSON")
    ap.add_argument("--max-imports", type=int, default=12)
    args = ap.parse_args()
    reports = []
    for b in args.binaries:
        r = triage(b, args.strings)
        print_summary(r, args.max_imports)
        print()
        if args.strings == 0:
            r.pop("strings", None)
        reports.append(r)
    if args.json:
        args.json.parent.mkdir(parents=True, exist_ok=True)
        args.json.write_text(json.dumps(reports if len(reports) > 1 else reports[0], indent=2))
    if args.strings_out:
        args.strings_out.parent.mkdir(parents=True, exist_ok=True)
        payload = {}
        for b in args.binaries:
            data = b.read_bytes()
            payload[str(b)] = extract_strings(data, max(args.strings, 4))
        args.strings_out.write_text(json.dumps(payload, indent=2))
    return 0


if __name__ == "__main__":
    sys.exit(main())
