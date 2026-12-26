#!/usr/bin/env python3
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import xml.etree.ElementTree as ET

CONTENT_PAGES = {
    "Main Page": "Main_Page",
    "FAQ": "FAQ",
    "Gameplay": "Gameplay",
    "Locations": "Locations",
    "Materials": "Materials",
    "Monster": "Monster",
    "Quests": "Quests",
    "Clothes": "Clothes",
}


def child(node, name):
    for item in node:
        if item.tag.split("}")[-1] == name:
            return item
    return None


def child_text(node, name, default=""):
    item = child(node, name)
    if item is None or item.text is None:
        return default
    return item.text


def main():
    if len(sys.argv) != 3:
        print("usage: extract_seiha_wiki.py WIKIDUMP_7Z OUTPUT_DIR", file=sys.stderr)
        return 2
    archive_path, out_dir = sys.argv[1], sys.argv[2]
    pages_dir = os.path.join(out_dir, "pages")
    os.makedirs(pages_dir, exist_ok=True)
    work = tempfile.mkdtemp(prefix="seiha-wiki-")
    try:
        subprocess.run(["7z", "x", "-y", f"-o{work}", archive_path], check=True, stdout=subprocess.DEVNULL)
        xml_name = None
        for name in os.listdir(work):
            if name.endswith("-history.xml"):
                xml_name = name
                break
        if not xml_name:
            print("history xml not found in dump", file=sys.stderr)
            return 1
        xml_path = os.path.join(work, xml_name)
        index = []
        seen = {}
        for event, elem in ET.iterparse(xml_path, events=("end",)):
            if elem.tag.split("}")[-1] != "page":
                continue
            title = child_text(elem, "title")
            if title not in CONTENT_PAGES:
                elem.clear()
                continue
            revisions = [c for c in elem if c.tag.split("}")[-1] == "revision"]
            if not revisions:
                elem.clear()
                continue
            revision = revisions[-1]
            text = child_text(revision, "text")
            contributor = child(revision, "contributor")
            username = child_text(contributor, "username") if contributor is not None else ""
            entry = {
                "title": title,
                "file": f"pages/{CONTENT_PAGES[title]}.mediawiki",
                "bytes": len(text.encode("utf-8")),
                "revision_timestamp": child_text(revision, "timestamp"),
                "contributor": username,
                "source_url": f"http://kamidori.seiha.org/index.php?title={title.replace(' ', '_')}",
                "snapshot_url": "https://archive.org/details/wiki-kamidoriseihaorg",
            }
            seen[title] = (entry, text)
            elem.clear()
        for title in CONTENT_PAGES:
            if title not in seen:
                continue
            entry, text = seen[title]
            with open(os.path.join(out_dir, entry["file"]), "w", encoding="utf-8") as handle:
                handle.write(text)
            index.append(entry)
        index.sort(key=lambda item: item["title"])
        with open(os.path.join(out_dir, "_index.json"), "w", encoding="utf-8") as handle:
            json.dump(index, handle, ensure_ascii=False, indent=2)
        for entry in index:
            print(entry["title"], entry["bytes"], entry["revision_timestamp"])
    finally:
        shutil.rmtree(work, ignore_errors=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
