#!/usr/bin/env python3
import hashlib
import json
import os
import sys


def sha256(path):
    digest = hashlib.sha256()
    with open(path, "rb") as handle:
        for chunk in iter(lambda: handle.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def main():
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    with open(os.path.join(root, "manifest.json"), encoding="utf-8") as handle:
        manifest = json.load(handle)
    bad = 0
    for item in manifest["files"]:
        path = os.path.join(root, item["path"])
        if not os.path.exists(path):
            print("MISSING", item["path"])
            bad += 1
            continue
        if os.path.getsize(path) != item["bytes"] or sha256(path) != item["sha256"]:
            print("CHANGED", item["path"])
            bad += 1
    print(f"verified {len(manifest['files'])} files, problems: {bad}")
    return 1 if bad else 0


if __name__ == "__main__":
    raise SystemExit(main())
