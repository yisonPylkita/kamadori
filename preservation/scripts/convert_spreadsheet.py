#!/usr/bin/env python3
import csv
import json
import os
import re
import sys

import xlrd


def safe_name(name):
    cleaned = re.sub(r"[^A-Za-z0-9._-]+", "_", name).strip("_")
    return cleaned or "sheet"


def main():
    if len(sys.argv) != 3:
        print("usage: convert_spreadsheet.py XLS OUTDIR", file=sys.stderr)
        return 2
    xls_path, out_dir = sys.argv[1], sys.argv[2]
    os.makedirs(out_dir, exist_ok=True)
    workbook = xlrd.open_workbook(xls_path)
    index = []
    for sheet_index, sheet in enumerate(workbook.sheets()):
        filename = f"{sheet_index:02d}_{safe_name(sheet.name)}.csv"
        out_path = os.path.join(out_dir, filename)
        with open(out_path, "w", encoding="utf-8", newline="") as handle:
            writer = csv.writer(handle, lineterminator="\n")
            for row_index in range(sheet.nrows):
                row = []
                for col_index in range(sheet.ncols):
                    cell = sheet.cell(row_index, col_index)
                    value = cell.value
                    if cell.ctype == xlrd.XL_CELL_NUMBER and float(value).is_integer():
                        value = int(value)
                    row.append("" if value is None else str(value))
                writer.writerow(row)
        index.append({
            "index": sheet_index,
            "name": sheet.name,
            "rows": sheet.nrows,
            "columns": sheet.ncols,
            "file": filename,
        })
        print(f"{filename}: {sheet.nrows}x{sheet.ncols}")
    with open(os.path.join(out_dir, "_sheets.json"), "w", encoding="utf-8") as handle:
        json.dump(index, handle, ensure_ascii=False, indent=2)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
