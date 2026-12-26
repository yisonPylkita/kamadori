# Kamidori preservation archive

This directory is a local, git-tracked archive of publicly available Kamidori Alchemy Meister (神採りアルケミーマイスター / God Catching Alchemy Meister) reference material. The goal is to keep the game's knowledge base available even if wikis, forums, pastebins, file hosts, or Scribd pages disappear.

Last archived: **2026-12-27**. See `SOURCES.md` for the human-readable source table and `manifest.json` for byte sizes and SHA-256 hashes.

## What is here

| Area | Path | What is preserved |
|---|---|---|
| Community spreadsheet (2013) | `guides/kamidori-spreadsheet-20130105/` | Ross's `Kamidori_20130105.xls` (26 sheets), original `KamidoriInfo_20130105.rar`, full CSV conversion, author notes/credits from the Info sheet |
| Fuwanovel walkthrough (2014) | `guides/fuwanovel-walkthrough/` | All 32 posts from the Fuwanovel thread (Markdown + JSON), plus isolated long guide posts |
| Pastebin FAQs (2012–2014) | `guides/pastebins/` | Raw `/kamg/` download/install/troubleshooting/gameplay FAQ revisions |
| Megaden route charts (Japanese) | `guides/route-charts-megaden/` | 4-page Emelita route walkthrough, UTF-8 HTML + Markdown |
| 2DFan walkthrough (Chinese) | `guides/chinese-walkthrough-2dfdf/` | Main topic body as cleaned UTF-8 HTML + Markdown |
| Seiha Translations wiki | `wikis/seiha/` | Original WikiTeam dump 7z (2014-04-21) + extracted MediaWiki text of the 8 real pages |
| Eushully Wiki (Fandom) | `wikis/eushully-fandom/` | All 67 canonical Kamidori pages as MediaWiki wikitext + redirects map + index |
| Japanese atwiki wiki | `wikis/atwiki/` | Wayback Machine snapshots (2024-11-16) of 58 linked pages: raw HTML + extracted Markdown + index/errors (51 pages not captured by Wayback, 18 rate-limited) |
| Open Maid database | `databases/openmaid/` | HTML snapshots of Kamidori database landing pages and modding reference landing pages + upstream README |
| References | `references/` | Scribd provenance notes, web link directory, Internet Archive metadata and notes |

## Key provenance facts

- **"Kamidori walk-through" on Scribd** is not original: it is a re-upload of Ross's **KamidoriInfo_20130105 / Kamidori_20130105.xls** (5 January 2013, Seiha Translations forums; thanks to worldendDominator and Aroduc). Original archive: `guides/kamidori-spreadsheet-20130105/`.
- **"Kamidori Stages" on Scribd** is a Word/PDF copy of the Eushully Wiki (Fandom) page **God Catching Alchemy Meister:Stages Full**. Full wiki text: `wikis/eushully-fandom/`.
- **Seiha wiki** (`kamidori.seiha.org`) is offline; its 2014 WikiTeam dump is preserved in `wikis/seiha/`. Its Main Page points to Ross's spreadsheet for the comprehensive data.
- **Japanese atwiki** blocks automated access; 58 of its 127 linked pages are preserved via Wayback snapshots in `wikis/atwiki/` (see `_errors.json` for pages not captured by the archive or rate-limited).
- **Open Maid** is a current, actively developed data-mining/modding project; landing pages are snapshotted for offline reference, but detailed record pages are generated from game data and remain authoritative on the live site.

## File map and reading order

1. **Fast lookup:** `guides/kamidori-spreadsheet-20130105/csv/` — open `01_Quests.csv`, `04_Map_Info.csv`, `05_Item_Info.csv`, `18_Lists.csv`, `19_Recipe.csv`, etc. (or the original XLS for formulas, colors, dropdown lookups).
2. **Wiki-style reference:** `wikis/eushully-fandom/pages/` (`God_Catching_Alchemy_Meister__Stages_Full.mediawiki`, `..._Quests`, `..._Characters`, `..._Clothes`, `..._Skills`, `..._Weapons`, etc.).
3. **Route/walkthrough prose:** `guides/fuwanovel-walkthrough/guide-posts.md`, `guides/route-charts-megaden/*.md`, `wikis/atwiki/pages/*.md`.
4. **Technical/modding data:** `databases/openmaid/pages/` and live `openmaid.org`; `references/weblinks.md`.
5. **Provenance:** `SOURCES.md`, `manifest.json`, `references/scribd-provenance.md`.

## What is not mirrored here

- The game itself, translation patch binaries, updates, append discs, or any commercial game assets.
- Large Internet Archive scans (`kamidori-alchemy-meister`, ~811 MB, 1200 DPI box/DVD scans) — metadata and link only.
- Full live Open Maid record pages (thousands of pages generated from game data) — landing pages only.
- Download/magnet links in Pastebin files are preserved as historical text, not as binaries.

## Rights and attribution

- Each source retains its original authorship and terms. Credits are recorded in `sources.json`, `SOURCES.md`, and each subdirectory's `README.md`.
- Fandom text is CC-BY-SA unless otherwise noted; contributor names are in `wikis/eushully-fandom/_index.json`.
- Ross's spreadsheet states no license; it was shared freely on Seiha Translations with credit to worldendDominator and Aroduc.
- Material is preserved for personal/community preservation and research; remove or adjust anything on request from the original authors.

## Refreshing / verifying

Scripts live in `scripts/` (standard library Python plus `xlrd==1.2.0` for the spreadsheet conversion and `7z` for the WikiTeam dump):

- `python3 scripts/verify_manifest.py` — verify every archived file against `manifest.json`.
- `python3 scripts/build_manifest.py` — regenerate `manifest.json` and `SOURCES.md` after adding files.
- `python3 scripts/fetch_fandom.py wikis/eushully-fandom` — refresh all Fandom Kamidori pages via API.
- `python3 scripts/extract_seiha_wiki.py wikis/seiha/kamidoriseihaorg-20140421-wikidump.7z wikis/seiha` — re-extract Seiha content pages from the preserved dump.
- `python3 scripts/fetch_atwiki_wayback.py wikis/atwiki` — retry/fetch atwiki pages from the Wayback snapshot (cached `_home-snapshot.html`; existing raw files are skipped).
- `python3 scripts/extract_fuwanovel.py guides/fuwanovel-walkthrough` — refresh the Fuwanovel thread.
- `PYTHONPATH=<xlrd> python3 scripts/convert_spreadsheet.py ...` — regenerate CSV sheets from the XLS.
- MediaFire, pastebins, Megaden, 2DFan, Open Maid, and Internet Archive metadata were fetched manually on 2026-12-27; URLs and IDs are in `sources.json` and each README.
