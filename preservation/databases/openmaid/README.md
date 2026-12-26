# Open Maid (openmaid.org) — Kamidori database snapshots

- **Live source:** https://openmaid.org/kamidori/
- **Project repo:** https://github.com/OpenMaid/openmaid.org (branch `develop`; website code only, no data license declared at time of archive)
- **Archived:** 2026-12-27

Open Maid is a modern project that reads Kamidori Alchemy Meister's game data with Open Maid Engine's exporter and publishes a searchable database plus modding reference. It uses Aroduc's English translation (language package `English (Kamidori_Translated, imported)`, version 0.1.0) alongside the Japanese game text, and states its data is from game version 2.00.0019, revision `0294c8eafacf`.

## Files

`pages/` contains HTML snapshots of the Kamidori overview and database landing pages:

- `index.html`, `item.html`, `unit.html`, `skill.html`, `quest.html`, `recipe.html`, `condition.html`, `stage.html`, `world_area.html`, `character_profile.html`, `objective.html`, `glossary_entry.html`, `element.html`, `race.html`, `terrain.html`, `map_object.html`, `card.html`
- `docs-index.html` (modding guide index), `docs-games-kamidori.html` (Modding Kamidori)
- `openmaid-repo-README.md` (project README from GitHub at archive time)

`_index.json` lists titles, URLs, files, and byte counts. The live site has thousands of individual record pages (items, units, stages, etc.); this snapshot preserves the landing pages, while the live database and upstream project remain the authoritative detailed reference.
