# Kamidori saves

Canonical copy of the current Kamidori Alchemy Meister save data, tracked in git.

## Where the game keeps saves

- **Active CrossOver bottle (used by the game):**
  `~/Library/Application Support/CrossOver/Bottles/Kamadori/drive_c/users/crossover/AppData/Local/Eushully/神採りアルケミーマイスター/SAVE`
- **Legacy local Wine prefix (older copy, untouched):**
  `./.wine-kamadori/drive_c/users/w/AppData/Local/Eushully/神採りアルケミーマイスター/SAVE`
- **Repository master copy:** `./saves/` (this folder)

The parent settings folder also contains `SYS4REG.INI` and a `$$AGE.TMP` marker file; `$$AGE.TMP` means the previous run was force-stopped and is not a save file.

## Contents

18 files, copied from the active CrossOver bottle on 2026-12-27:

- `SAVE00.DAT` / `.STH` through `SAVE04.DAT` / `.STH` — regular save slots 00–04
- `SAVE200.DAT` / `.STH`, `SAVE201.DAT` / `.STH` — additional slots
- `SAVE.DAT`, `SAVE.BAK`, `RT.DAT`, `RT.BAK` — global save/system data and backups

The CrossOver copies of `SAVE.DAT`, `SAVE.BAK`, and `RT.DAT` were newer (23:45) than the legacy local Wine copies, so `saves/` was seeded from the CrossOver bottle.

## Keeping in sync

`crossover/setup-bottle.sh` now prefers `saves/` when seeding a new/updated bottle.

```bash
./saves/sync.sh backup    # copy newer saves from the active CrossOver bottle into saves/
./saves/sync.sh restore   # copy saves/ into the active CrossOver bottle
./saves/sync.sh status    # show both locations and differences
```

After playing, run `./saves/sync.sh backup`, then commit and push `saves/`. Close the game first so files are not changing mid-copy.
