#!/usr/bin/env python3
import json
import os
import re
import sys
import time
import urllib.parse
import urllib.request

API = "https://eushully.fandom.com/api.php"
USER_AGENT = "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0 Safari/537.36"
PREFIXES = ["God Catching Alchemy Meister", "Kamidori Alchemy Meister"]


def api(params):
    query = urllib.parse.urlencode(params)
    request = urllib.request.Request(f"{API}?{query}", headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(request, timeout=40) as response:
        return json.load(response)


def list_titles(prefix):
    titles = []
    cont = None
    while True:
        params = {
            "action": "query",
            "list": "allpages",
            "apprefix": prefix,
            "apnamespace": "0",
            "aplimit": "500",
            "format": "json",
        }
        if cont:
            params["apcontinue"] = cont
        data = api(params)
        titles.extend(item["title"] for item in data["query"]["allpages"])
        if "continue" in data:
            cont = data["continue"]["apcontinue"]
        else:
            break
    return titles


def safe_name(title):
    name = title.replace("Kamidori Alchemy Meister", "KAMIDORI")
    name = re.sub(r"[^A-Za-z0-9]+", "_", name).strip("_")
    return name[:120] or "page"


def main():
    if len(sys.argv) != 2:
        print("usage: fetch_fandom.py OUTPUT_DIR", file=sys.stderr)
        return 2
    out_dir = sys.argv[1]
    pages_dir = os.path.join(out_dir, "pages")
    os.makedirs(pages_dir, exist_ok=True)
    titles = []
    for prefix in PREFIXES:
        titles.extend(list_titles(prefix))
    titles = list(dict.fromkeys(titles))
    canonical = {}
    redirects = {}
    for index, title in enumerate(titles):
        data = api({"action": "parse", "page": title, "prop": "wikitext", "format": "json", "redirects": "1", "disablelimitreport": "1"})
        if "parse" not in data:
            print(f"missing: {title}", file=sys.stderr)
            continue
        parsed = data["parse"]
        target = parsed["title"]
        text = parsed["wikitext"]["*"]
        canonical[target] = text
        if target != title:
            redirects[title] = target
        if index % 15 == 0:
            print(f"{index + 1}/{len(titles)} {target} ({len(text)} bytes)")
        time.sleep(0.15)
    meta = {}
    target_titles = sorted(canonical)
    for start in range(0, len(target_titles), 40):
        batch = target_titles[start:start + 40]
        data = api({
            "action": "query",
            "titles": "|".join(batch),
            "prop": "revisions",
            "rvprop": "timestamp|user",
            "rvslots": "main",
            "format": "json",
            "formatversion": "2",
        })
        normalized = {item["to"]: item["from"] for item in data.get("query", {}).get("normalized", [])}
        for page in data.get("query", {}).get("pages", []):
            title = page["title"]
            revisions = page.get("revisions") or []
            if revisions:
                meta[title] = {
                    "timestamp": revisions[-1].get("timestamp"),
                    "user": revisions[-1].get("user"),
                }
    index = []
    used = set()
    for title in target_titles:
        filename = f"pages/{safe_name(title)}.mediawiki"
        base, ext = os.path.splitext(filename)
        counter = 2
        while filename in used:
            filename = f"{base}_{counter}{ext}"
            counter += 1
        used.add(filename)
        with open(os.path.join(out_dir, filename), "w", encoding="utf-8") as handle:
            handle.write(canonical[title])
        entry = {
            "title": title,
            "file": filename,
            "bytes": len(canonical[title].encode("utf-8")),
            "source_url": "https://eushully.fandom.com/wiki/" + urllib.parse.quote(title.replace(" ", "_")),
            "revision_timestamp": meta.get(title, {}).get("timestamp"),
            "contributor": meta.get(title, {}).get("user"),
        }
        index.append(entry)
    with open(os.path.join(out_dir, "_index.json"), "w", encoding="utf-8") as handle:
        json.dump(index, handle, ensure_ascii=False, indent=2)
    with open(os.path.join(out_dir, "_redirects.json"), "w", encoding="utf-8") as handle:
        json.dump(dict(sorted(redirects.items())), handle, ensure_ascii=False, indent=2)
    print(f"saved {len(index)} pages, {len(redirects)} redirects")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
