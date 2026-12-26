#!/usr/bin/env python3
import datetime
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
    sources_path = os.path.join(root, "sources.json")
    with open(sources_path, encoding="utf-8") as handle:
        meta = json.load(handle)
    files = []
    for current, dirnames, filenames in os.walk(root):
        dirnames[:] = sorted(name for name in dirnames if name != "__pycache__")
        for filename in sorted(filenames):
            if filename in ("manifest.json", ".DS_Store") or filename.endswith(".pyc"):
                continue
            path = os.path.join(current, filename)
            rel = os.path.relpath(path, root).replace(os.sep, "/")
            files.append({
                "path": rel,
                "bytes": os.path.getsize(path),
                "sha256": sha256(path),
            })
    manifest = {
        "archived_at": meta.get("archived_at"),
        "generated_at": datetime.datetime.now(datetime.timezone.utc).strftime("%Y-%m-%dT%H:%M:%SZ"),
        "total_files": len(files),
        "total_bytes": sum(item["bytes"] for item in files),
        "sources": meta.get("sources", []),
        "files": files,
    }
    with open(os.path.join(root, "manifest.json"), "w", encoding="utf-8") as handle:
        json.dump(manifest, handle, ensure_ascii=False, indent=2)
    lines = [
        "# Preservation sources",
        "",
        "Human-readable index generated from `sources.json` and `manifest.json`.",
        "",
        "| Source | Author / credits | Date | Status | Local path | Links |",
        "|---|---|---|---|---|---|",
    ]
    for source in meta.get("sources", []):
        links = "<br>".join(source.get("urls", []))
        local = "<br>".join(f"`{path}`" for path in source.get("local", []))
        author = source.get("author", "").replace("|", "\\|")
        title = source.get("title", "").replace("|", "\\|")
        lines.append(f"| **{title}** | {author} | {source.get('date', '')} | {source.get('status', '')} | {local} | {links} |")
    lines.append("")
    lines.append("## Notes")
    lines.append("")
    for source in meta.get("sources", []):
        if source.get("notes"):
            lines.append(f"- **{source.get('title')}:** {source.get('notes')}")
    lines.append("")
    with open(os.path.join(root, "SOURCES.md"), "w", encoding="utf-8") as handle:
        handle.write("\n".join(lines))
    print(f"manifest: {len(files)} files, {manifest['total_bytes']} bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
