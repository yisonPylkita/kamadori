# 神採りアルケミーマイスター wiki (atwiki.jp/kamidori) — Wayback snapshots

- **Live URL:** https://w.atwiki.jp/kamidori/ (returns HTTP 403 Cloudflare challenge to non-browser clients as of 2026-12-27)
- **Snapshot used:** Wayback Machine `20241116164851` (16 November 2024)
  - Home: https://web.archive.org/web/20241116164851/https://w.atwiki.jp/kamidori/
  - Page pattern: `https://web.archive.org/web/20241116164851id_/https://w.atwiki.jp/kamidori/pages/<id>.html`
- **Archived:** 2026-12-27

## Contents

- `_home-snapshot.html` — the archived home page from which all linked page IDs and labels were collected.
- `raw/<id>.html` — raw Wayback page HTML (UTF-8) for every page successfully retrieved.
- `pages/<id>.md` — extracted text (wikibody) with title and source links for convenient reading/search.
- `_index.json` — fetched page id, title, link label, byte size, source URL, snapshot URL.
- `_errors.json` — page IDs that could not be fetched from this snapshot: `HTTP 404` (not captured by the Wayback Machine) or connection/rate-limit errors after retries.

## Coverage

Atwiki has 127 linked sub-pages from the home page (quests, route chapters, maps, units, items, monsters, append data, tips). This archive preserves **58 pages**:

- Top page, route map, quest list, FAQ, tips, carry-over/NG+ page, append data pages
- Synthesis, clothing upgrade, furniture/expansion, item lists, material reverse lookup, dungeon item list
- Routes: prologue, chapters 2–8 (Emelita/Serawi/Yuela where archived), endings
- Maps: Yuidora Mine, Elven Forest, Lake Shisetika, Yuma Lake, Rosean Mountains, Limestone Caverns, Hellas Labyrinth, Gushimera Temple, Yusof Riverbed, Flame Shrine, etc.
- Units: party overview, Yuela, Aht, Crayl, Sharty, Saerab, Melodiana, Crayanne, Gaptahl, Ragsmuena, Black Eushully, Lifia

`_errors.json` records the 69 missing pages: **51 returned HTTP 404** from the Wayback snapshot (not captured upstream; e.g. page 76 `Lv上げ＆金稼ぎ`, page 132 `闘技場`, page 188 `シーン回想条件`, page 287 `パーフェクトガイドブック`, some maps and units), and **18 were still rate-limited** by Wayback when archiving ended (e.g. some character pages, weapon/accessory pages, Advent Bay). The live wiki or a browser session remains the fallback for those; re-running `fetch_atwiki_wayback.py` (or using a fresh Wayback snapshot/your own browser) can fill them in.

## Text extraction notes

`WikibodyText` in `preservation/scripts/fetch_atwiki_wayback.py` extracts the `div#wikibody` content, strips scripts/styles, and converts headings/lists/tables to plain text (`|`-separated cells, one row per line). Raw HTML preserves tables and cell colors exactly.
