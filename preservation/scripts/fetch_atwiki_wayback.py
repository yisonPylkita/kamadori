#!/usr/bin/env python3
import concurrent.futures
import gzip
import html
import json
import os
import re
import sys
import time
import urllib.error
import urllib.request
from html.parser import HTMLParser

USER_AGENT = "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0 Safari/537.36"
SNAPSHOT = "20241116164851"
HOME_URL = f"https://web.archive.org/web/{SNAPSHOT}/https://w.atwiki.jp/kamidori/"


class FetchError(Exception):
    pass


def fetch(url, retries=2, timeout=25):
    last = None
    for attempt in range(retries):
        try:
            request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT, "Accept-Encoding": "gzip"})
            with urllib.request.urlopen(request, timeout=timeout) as response:
                raw = response.read()
                encoding = response.headers.get("Content-Encoding", "")
                if raw[:2] == b"\x1f\x8b" or "gzip" in encoding:
                    raw = gzip.decompress(raw)
                return raw.decode("utf-8", errors="replace")
        except urllib.error.HTTPError as exc:
            last = f"HTTP {exc.code}"
            if exc.code in (404, 403):
                break
            time.sleep(1 + attempt)
        except Exception as exc:
            last = str(exc)
            time.sleep(1 + attempt)
    raise FetchError(last or "unknown error")


class WikibodyText(HTMLParser):
    BLOCKS = {"p", "div", "br", "li", "tr", "h1", "h2", "h3", "h4", "h5", "table", "ul", "ol", "pre", "blockquote"}
    SKIP = {"script", "style"}

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.depth = 0
        self.active = False
        self.skip = 0
        self.parts = []

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if not self.active and tag == "div" and attrs.get("id") == "wikibody":
            self.active = True
            self.depth = 1
            return
        if not self.active:
            return
        if tag == "div":
            self.depth += 1
        if tag in self.SKIP:
            self.skip += 1
            return
        if self.skip:
            return
        if tag in {"td", "th"}:
            self.parts.append(" | ")
        elif tag in {"h1", "h2", "h3", "h4", "h5"}:
            self.parts.append("\n\n" + "#" * int(tag[1]) + " ")
        elif tag == "li":
            self.parts.append("\n- ")
        elif tag in self.BLOCKS:
            self.parts.append("\n")

    def handle_endtag(self, tag):
        if not self.active:
            return
        if tag in self.SKIP and self.skip:
            self.skip -= 1
            return
        if tag == "div":
            self.depth -= 1
            if self.depth == 0:
                self.active = False
            return
        if self.skip:
            return
        if tag in self.BLOCKS or tag in {"td", "th"}:
            self.parts.append("\n")

    def handle_data(self, data):
        if self.active and not self.skip:
            self.parts.append(data)

    def text(self):
        joined = "".join(self.parts)
        lines = []
        for line in joined.splitlines():
            line = re.sub(r"[ \t]+", " ", line).strip()
            if line and line != "|":
                lines.append(line)
        return "\n".join(lines).strip() + "\n"


def extract_page(raw_html):
    title_match = re.search(r"<title>(.*?)</title>", raw_html, re.S)
    title = html.unescape(title_match.group(1)).strip() if title_match else ""
    parser = WikibodyText()
    parser.feed(raw_html)
    return title, parser.text()


def load_home(out_dir):
    cached = os.path.join(out_dir, "_home-snapshot.html")
    if os.path.exists(cached):
        return open(cached, encoding="utf-8", errors="replace").read()
    page = fetch(HOME_URL)
    with open(cached, "w", encoding="utf-8") as handle:
        handle.write(page)
    return page


def main():
    if len(sys.argv) != 2:
        print("usage: fetch_atwiki_wayback.py OUTPUT_DIR", file=sys.stderr)
        return 2
    out_dir = sys.argv[1]
    pages_dir = os.path.join(out_dir, "pages")
    raw_dir = os.path.join(out_dir, "raw")
    os.makedirs(pages_dir, exist_ok=True)
    os.makedirs(raw_dir, exist_ok=True)
    home = load_home(out_dir)
    link_map = {}
    for match in re.finditer(r'<a[^>]+href="[^"]*/kamidori/pages/(\d+)\.html"[^>]*>(.*?)</a>', home, re.S):
        page_id = match.group(1)
        label = html.unescape(re.sub(r"<[^>]+>", "", match.group(2))).strip()
        if page_id not in link_map or (label and not link_map[page_id]):
            link_map[page_id] = label
    print(f"home links: {len(link_map)} pages", flush=True)

    def fetch_one(page_id):
        raw_path = os.path.join(raw_dir, f"{page_id}.html")
        if os.path.exists(raw_path) and os.path.exists(os.path.join(pages_dir, f"{page_id}.md")):
            raw = open(raw_path, encoding="utf-8", errors="replace").read()
            title, text = extract_page(raw)
            return page_id, title, None
        url = f"https://web.archive.org/web/{SNAPSHOT}id_/https://w.atwiki.jp/kamidori/pages/{page_id}.html"
        try:
            raw = fetch(url)
        except FetchError as exc:
            return page_id, None, str(exc)
        title, text = extract_page(raw)
        with open(raw_path, "w", encoding="utf-8") as handle:
            handle.write(raw)
        with open(os.path.join(pages_dir, f"{page_id}.md"), "w", encoding="utf-8") as handle:
            handle.write(f"# {title}\n\nSource: https://w.atwiki.jp/kamidori/pages/{page_id}.html\n\n{text}")
        return page_id, title, None

    results = {}
    errors = {}
    with concurrent.futures.ThreadPoolExecutor(max_workers=1) as pool:
        futures = {pool.submit(fetch_one, page_id): page_id for page_id in link_map}
        for index, future in enumerate(concurrent.futures.as_completed(futures), 1):
            page_id, title, error = future.result()
            if error:
                errors[page_id] = error
                print(f"[{index}/{len(link_map)}] SKIP {page_id}: {error}", flush=True)
            else:
                results[page_id] = title
                print(f"[{index}/{len(link_map)}] {page_id} {title[:60]}", flush=True)
            time.sleep(0.5)
    index = []
    for page_id in sorted(link_map, key=int):
        if page_id not in results:
            continue
        entry = {
            "page_id": page_id,
            "title": results[page_id],
            "link_label": link_map[page_id],
            "file": f"pages/{page_id}.md",
            "raw_file": f"raw/{page_id}.html",
            "bytes": os.path.getsize(os.path.join(out_dir, f"pages/{page_id}.md")),
            "source_url": f"https://w.atwiki.jp/kamidori/pages/{page_id}.html",
            "snapshot_url": f"https://web.archive.org/web/{SNAPSHOT}/https://w.atwiki.jp/kamidori/pages/{page_id}.html",
        }
        index.append(entry)
    with open(os.path.join(out_dir, "_index.json"), "w", encoding="utf-8") as handle:
        json.dump(index, handle, ensure_ascii=False, indent=2)
    with open(os.path.join(out_dir, "_errors.json"), "w", encoding="utf-8") as handle:
        json.dump(dict(sorted(errors.items(), key=lambda item: int(item[0]))), handle, ensure_ascii=False, indent=2)
    print(f"saved {len(index)} pages, skipped {len(errors)}", flush=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
