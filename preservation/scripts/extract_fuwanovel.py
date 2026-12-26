#!/usr/bin/env python3
import html
import os
import re
import sys
import urllib.request
from html.parser import HTMLParser

USER_AGENT = "Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/124.0 Safari/537.36"
PAGES = [
    "https://forums.fuwanovel.net/topic/3653-kamidori-alchemy-meister/",
    "https://forums.fuwanovel.net/topic/3653-kamidori-alchemy-meister/page/2/",
]


def fetch(url):
    request = urllib.request.Request(url, headers={"User-Agent": USER_AGENT})
    with urllib.request.urlopen(request, timeout=40) as response:
        return response.read().decode("utf-8", errors="replace")


class BodyParser(HTMLParser):
    BLOCKS = {"p", "div", "br", "li", "tr", "h1", "h2", "h3", "h4", "h5", "table", "ul", "ol", "blockquote"}
    SKIP = {"script", "style"}

    def __init__(self):
        super().__init__(convert_charrefs=True)
        self.depth = 0
        self.skip = 0
        self.parts = []
        self.links = []

    def handle_starttag(self, tag, attrs):
        attrs = dict(attrs)
        if tag == "div":
            self.depth += 1
        if tag in self.SKIP:
            self.skip += 1
            return
        if self.skip:
            return
        if tag == "br":
            self.parts.append("\n")
        elif tag in {"h1", "h2", "h3", "h4", "h5"}:
            self.parts.append("\n\n" + "#" * int(tag[1]) + " ")
        elif tag == "li":
            self.parts.append("\n- ")
        elif tag in {"td", "th"}:
            self.parts.append(" | ")
        elif tag == "img":
            alt = attrs.get("alt", "")
            src = attrs.get("src", "")
            if alt or src:
                self.parts.append(f"![{alt}]({src})")
        elif tag == "a":
            href = attrs.get("href", "")
            if href.startswith("http"):
                self.links.append(href)

    def handle_endtag(self, tag):
        if tag in self.SKIP and self.skip:
            self.skip -= 1
            return
        if tag == "div":
            self.depth -= 1
            return
        if self.skip:
            return
        if tag in self.BLOCKS or tag in {"td", "th"}:
            self.parts.append("\n")

    def handle_data(self, data):
        if not self.skip:
            self.parts.append(data)

    def text(self):
        joined = "".join(self.parts)
        lines = []
        for line in joined.splitlines():
            line = re.sub(r"[ \t]+", " ", line).strip()
            if line and line != "|":
                lines.append(line)
        text = "\n".join(lines)
        text = re.sub(r"\n{3,}", "\n\n", text)
        return text.strip() + "\n"


def extract_body(segment):
    start = re.search(r"<div\s+data-role=['\"]commentContent['\"][^>]*>", segment)
    if not start:
        return "", []
    index = start.end()
    depth = 1
    pos = index
    for match in re.finditer(r"<div\b[^>]*>|</div>", segment[index:], re.I):
        token = match.group(0).lower()
        if token.startswith("</"):
            depth -= 1
            if depth == 0:
                pos = index + match.start()
                break
        else:
            depth += 1
    else:
        pos = len(segment)
    body_html = segment[index:pos]
    parser = BodyParser()
    parser.feed(body_html)
    return parser.text(), parser.links


def main():
    if len(sys.argv) != 2:
        print("usage: extract_fuwanovel.py OUTPUT_DIR", file=sys.stderr)
        return 2
    out_dir = sys.argv[1]
    os.makedirs(out_dir, exist_ok=True)
    posts = []
    for page_number, url in enumerate(PAGES, 1):
        page_html = fetch(url)
        title_match = re.search(r"<title>(.*?)</title>", page_html, re.S)
        page_title = html.unescape(title_match.group(1)).strip() if title_match else ""
        for match in re.finditer(r"<article\s+id='elComment_(\d+)'(.*?)</article>", page_html, re.S):
            post_id, segment = match.group(1), match.group(0)
            author_match = re.search(r"title=\"Go to ([^\"]+)'s profile\"", segment)
            if not author_match:
                author_match = re.search(r"alt='([^']+)'", segment)
            author = html.unescape(author_match.group(1)) if author_match else ""
            date_match = re.search(r"<time[^>]+datetime='([^']+)'", segment)
            date = date_match.group(1) if date_match else ""
            body, links = extract_body(segment)
            posts.append({
                "id": post_id,
                "page": page_number,
                "author": author,
                "date": date,
                "url": f"{PAGES[page_number - 1]}#findComment-{post_id}" if page_number == 1 else f"{PAGES[page_number - 1]}#findComment-{post_id}",
                "body": body,
                "links": sorted(set(links)),
            })
    with open(os.path.join(out_dir, "thread.md"), "w", encoding="utf-8") as handle:
        handle.write("# Kamidori Alchemy Meister - Fuwanovel forum walkthrough thread\n\n")
        handle.write("Sources:\n")
        for url in PAGES:
            handle.write(f"- {url}\n")
        handle.write(f"\nArchived {len(posts)} posts.\n")
        for post in posts:
            handle.write(f"\n---\n\n## Post {post['id']} - {post['author']} ({post['date']}) - page {post['page']}\n\n")
            handle.write(f"Link: {post['url']}\n\n")
            handle.write(post["body"])
            if post["links"]:
                handle.write("\nExternal links in post:\n")
                for link in post["links"]:
                    handle.write(f"- {link}\n")
    guide_posts = [post for post in posts if len(post["body"]) > 3000]
    with open(os.path.join(out_dir, "guide-posts.md"), "w", encoding="utf-8") as handle:
        handle.write("# Kamidori Alchemy Meister - Fuwanovel walkthrough (main guide posts)\n\n")
        handle.write("Source: https://forums.fuwanovel.net/topic/3653-kamidori-alchemy-meister/\n\n")
        for post in guide_posts:
            handle.write(f"## Post {post['id']} - {post['author']} ({post['date']})\n\n")
            handle.write(post["body"])
            handle.write("\n---\n\n")
    with open(os.path.join(out_dir, "posts.json"), "w", encoding="utf-8") as handle:
        import json
        json.dump({"pages": PAGES, "posts": posts}, handle, ensure_ascii=False, indent=2)
    for post in posts:
        if len(post["body"]) > 500:
            print(post["id"], post["author"], post["date"], len(post["body"]))
    print("posts", len(posts), "guide posts", len(guide_posts))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
