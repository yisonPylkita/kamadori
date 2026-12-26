#!/usr/bin/env python3
import json
import os
import struct
import sys

SAMPLE_TEXT = "Using power and magic passed down through the ages, a growing city-state produces new inventions every day."


def read_tables(data):
    num = struct.unpack_from(">H", data, 4)[0]
    tables = {}
    for i in range(num):
        tag, cs, off, length = struct.unpack_from(">4sIII", data, 12 + i * 16)
        tables[tag.decode("latin1")] = (off, length)
    return tables


def parse_cmap(data, off):
    version, count = struct.unpack_from(">HH", data, off)
    best = None
    for i in range(count):
        pid, eid, sub = struct.unpack_from(">HHI", data, off + 4 + i * 8)
        fmt = struct.unpack_from(">H", data, off + sub)[0]
        score = 0
        if pid == 3 and eid == 10:
            score = 5
        elif pid == 3 and eid == 1:
            score = 4
        elif pid == 0:
            score = 3
        if fmt == 4 and score:
            best = (score, off + sub)
    if not best:
        return None
    sub = best[1]
    seg_count = struct.unpack_from(">H", data, sub + 6)[0] // 2
    end_codes = struct.unpack_from(">" + "H" * seg_count, data, sub + 14)
    start_codes = struct.unpack_from(">" + "H" * seg_count, data, sub + 16 + seg_count * 2)
    id_deltas = struct.unpack_from(">" + "h" * seg_count, data, sub + 16 + seg_count * 4)
    id_range_off_pos = sub + 16 + seg_count * 6
    id_range_offs = struct.unpack_from(">" + "H" * seg_count, data, id_range_off_pos)

    def lookup(cp):
        if cp > 0xFFFF:
            return None
        for i in range(seg_count):
            if start_codes[i] <= cp <= end_codes[i]:
                if id_range_offs[i] == 0:
                    return (cp + id_deltas[i]) & 0xFFFF
                p = id_range_off_pos + i * 2 + id_range_offs[i] + (cp - start_codes[i]) * 2
                g = struct.unpack_from(">H", data, p)[0]
                if g == 0:
                    return 0
                return (g + id_deltas[i]) & 0xFFFF
        return None
    return lookup


def analyze(path):
    data = open(path, "rb").read()
    tables = read_tables(data)
    head = tables["head"][0]
    hhea = tables["hhea"][0]
    os2 = tables["OS/2"][0] if "OS/2" in tables else None
    hmtx = tables["hmtx"][0]
    maxp = tables["maxp"][0]
    units_per_em = struct.unpack_from(">H", data, head + 18)[0]
    hhea_asc, hhea_desc, hhea_gap = struct.unpack_from(">hhh", data, hhea + 4)
    num_hmetrics = struct.unpack_from(">H", data, hhea + 34)[0]
    num_glyphs = struct.unpack_from(">H", data, maxp + 4)[0]
    res = {
        "path": path,
        "size": len(data),
        "units_per_em": units_per_em,
        "num_glyphs": num_glyphs,
        "hhea_ascent": hhea_asc,
        "hhea_descent": hhea_desc,
        "hhea_line_gap": hhea_gap,
        "hhea_line_height": hhea_asc - hhea_desc + hhea_gap,
        "hhea_line_height_ratio": round((hhea_asc - hhea_desc + hhea_gap) / units_per_em, 4),
    }
    if os2:
        fs_sel = struct.unpack_from(">H", data, os2 + 62)[0]
        typo_asc, typo_desc, typo_gap, win_asc, win_desc = struct.unpack_from(">hhhHH", data, os2 + 68)
        res.update({"os2_fs_selection": hex(fs_sel), "os2_use_typo_metrics": bool(fs_sel & 0x80), "os2_typo_ascent": typo_asc, "os2_typo_descent": typo_desc, "os2_typo_line_gap": typo_gap, "os2_win_ascent": win_asc, "os2_win_descent": win_desc, "os2_win_line_height": win_asc + win_desc, "os2_win_line_height_ratio": round((win_asc + win_desc) / units_per_em, 4)})
    cmap = parse_cmap(data, tables["cmap"][0])

    def advance(ch):
        g = cmap(ord(ch)) if cmap else None
        if g is None:
            return None
        if g < num_hmetrics:
            return struct.unpack_from(">H", data, hmtx + g * 4)[0]
        return struct.unpack_from(">H", data, hmtx + (num_hmetrics - 1) * 4)[0]

    samples = {}
    for ch in ["A", "T", "e", " ", "g", "w", "0", "a", "i", "m", "神", "採", "り", "あ", "ア", "。", "、"]:
        a = advance(ch)
        samples[ch] = {"glyph": cmap(ord(ch)) if cmap else None, "advance": a, "advance_em": round(a / units_per_em, 4) if a is not None else None}
    res["samples"] = samples
    ascii_adv = [advance(c) for c in "The quick brown fox 0123456789" if advance(c) is not None]
    res["ascii_sample_avg_em"] = round(sum(ascii_adv) / len(ascii_adv) / units_per_em, 4) if ascii_adv else None
    width_units = sum((advance(c) or 0) for c in SAMPLE_TEXT)
    res["sample_line_advance_em"] = round(width_units / units_per_em, 3)
    res["sample_line_advance_px_at_21px"] = round(width_units / units_per_em * 21, 1)
    return res


def main():
    paths = sys.argv[1:]
    out = {"sample_text": SAMPLE_TEXT, "fonts": [analyze(p) for p in paths if os.path.isfile(p)]}
    print(json.dumps(out, ensure_ascii=False, indent=2))


if __name__ == "__main__":
    main()
