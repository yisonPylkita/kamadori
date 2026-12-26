# Kamidori Alchemy Meister (EN fan patch) on macOS/Wine 12 — community research: text overflow and new-game/menu crashes

Researched: 2026-12-26. Scope: community reports, open-source projects, patches, configs and font resources relevant to
(a) in-game dialogue text spilling out of the bottom text box / looking too big and
(b) the historical new-game / menu crash (old note: `Exception c0000005`), for Kamidori Alchemy Meister
(Eushully, AGE/SYS4433 4.33G/4.33F, 32-bit `age.exe`/`agerc.dll`, Fuwanovel English overlay) under Wine 12
(x86_64 + WoW64 under Rosetta 2), and comparison with Proton/Linux/Windows.

All URLs were fetched or returned by web search on 2026-12-26. Confidence tags: **high** = primary source or
directly reproduced/verified locally; **medium** = credible community report, not independently reproduced;
**low** = single/older/unverified claim. Statements marked **[inference]** are our synthesis from the engine
research and Wine source, not a report found verbatim in the community.

---

## 1. Executive summary

### 1.1 Issue A — dialogue text spills out of the box and looks oversized

**Most likely cause (high confidence for the mechanism, [inference] for the exact visual):** our Wine prefix
replaces `MS Gothic`/`MS PGothic`/`MS UI Gothic` with **IPAexGothic**, which is a *proportional* font, and it
does **not** alias the full-width Japanese font names at all. The English fan translation, however, selects the
face **`ＭＳ ゴシック`** (full-width `ＭＳ`, U+0020 space, then `ゴシック`) and lays its hand-wrapped ADV text out
for **MS Gothic bold 22 px**, where every half-width character occupies an 11-px cell and every full-width
character a 22(–23)-px cell. Kamidori runs in AGE's "aspect mode 1", in which line wrapping, overflow detection
and glyph advance are derived from a **reference MS Gothic measurement of the glyph 激 (CP932 0x8C83)** requested
under the name `ＭＳ ゴシック`. With today's prefix:

1. `ＭＳ ゴシック` is not in `HKCU\Software\Wine\Fonts\Replacements` (only the English names are), and Wine's
   name comparison is case-insensitive only — it does not equate `MS Gothic` and `ＭＳ ゴシック`. So the face
   the EN patch actually asks for (and the reference-metric probe) is unresolved; Wine falls through its generic
   fallback path (macOS system fonts such as Arial Unicode MS / Hiragino are registered in the prefix; the exact
   fallback face was not runtime-verified here) and the engine's installed-family list never contains `ＭＳ ゴシック`.
2. Because the requested face is absent from the engine's family list, SYS4433 treats it as "missing": it keeps
   the default width `-height/2` and skips the aspect-mode calibration and in-cell centring that it applies to
   listed proportional faces. The fallback face's own Latin widths (proportional, often wider than 0.5 em) then
   do not match the 11-px half cells the translation was wrapped for.
3. The same missing alias corrupts the reference `激` measurement used for the overflow/wrap check, so the
   engine's idea of where the line ends disagrees with what is drawn — lines wrap into extra rows or run past
   the box edge, and glyphs look too large/wide.

Even if only the English alias `MS Gothic` → IPAexGothic is used, IPAexGothic is still proportional and cannot
reproduce MS Gothic's fixed half-cell Latin widths (local probe: `A` 0.637 em, `i` 0.270 em, `M` 0.902 em,
`激` 1.0 em; `post.isFixedPitch = 0`, PANOSE proportion 0), so the same class of mismatch remains.

**Community consensus fix (high confidence, multiple independent reports):**

- Register font replacements **under both the English and the native Japanese names**: `MS Gothic`, `ＭＳ ゴシック`,
  `MS PGothic`, `ＭＳ Ｐゴシック`, `MS UI Gothic`, `MS Mincho`, `ＭＳ 明朝`, `MS PMincho`, `ＭＳ Ｐ明朝`
  (plus `メイリオ`, which Kamidori's config screen requests, and its Latin spelling `Meiryo` as a defensive alias) — WineHQ AppDB comments for Kamidori (2020, 2022),
  WineHQ bugs 34414/34413/55132, Winetricks issue #425, and several Wine font guides all say this explicitly.
- Point the MS Gothic family at a **fixed-pitch, MS-Gothic-metric-compatible** substitute, not at IPAexGothic,
  IPAPGothic, Source Han Sans, Noto Sans JP or Meiryo. The community/Valve choice is **UmeFont 670** (`Ume Gothic`,
  `Ume P Gothic`, `Ume UI Gothic`, `Ume Mincho`, `Ume P Mincho`), which Proton ships renamed to
  `MS Gothic`/`MS PGothic`/`MS UI Gothic` (`ＭＳ ゴシック` etc.) precisely because it is metric-compatible with
  MS Japanese fonts. The other metric-compatible choice used by Wine's own `fakejapanese_ipamona` verb is
  **IPAMonaGothic / IPAMonaPGothic / IPAMonaUIGothic / IPAMonaMincho / IPAMonaPMincho**. Genuine `msgothic.ttc` /
  `msmincho.ttc` copied from a licensed Windows install is the most commonly reported fix on Linux (WineHQ AppDB,
  Fuwanovel 2016), but cannot be redistributed.
- Restart `wineserver` after changing fonts/registry and remove stale per-user game state (`SAVE.DAT`, `$$AGE.TMP`)
  so the game re-runs `INITCONFIG`/`CHECKCONFIG` against the updated font list.

Community reports specific to **text size/overflow** on Kamidori under Wine are thin: the Lutris forum guide
(2024) reports the opposite ("text will sometimes be too small… changing the font using the in-game setting and
running in fullscreen will somewhat mitigate this"), and no one found in public search reports having diagnosed
the IPAexGothic/proportional-name mismatch for Kamidori. The diagnosis here rests on OpenMaid's native reverse
engineering of SYS4433, Wine 12 source code, and a local font-file probe (Sections 2 and 3).

### 1.2 Issue B — new game / menus crash (history: `Exception c0000005`)

**Most strongly reported cause (high confidence): missing or unusable Japanese font faces for the names the game
actually requests.** Evidence spans Wine and native Windows:

- **WineHQ AppDB, Japanese 2.00.0019, Wine 5.7 (2020):** "Opening most menus without MS Gothic (the default font
  used by the game UI) crashes the game." Workaround: put real MS Gothic/Mincho into the prefix's fonts directory,
  or install `fakejapanese` and add `HKCU\Software\Wine\Fonts\Replacements` entries `"ＭＳ ゴシック"="TakaoGothic"`
  and `"ＭＳ 明朝"="TakaoMincho"` (imported as UTF-16).
- **WineHQ bugs 34414 (Soukoku no Arterial, AGE 4.38D) and 34413 (Madou Koukaku, AGE 4.43B, duplicate):** crashes
  when entering options, save/load, the first card game/battle. Wine developer Sagawa: root cause is missing
  Japanese font faces `"ＭＳ ゴシック"` and `"ＭＳ 明朝"`; the fix is font replacements under those localized
  names (explicitly not in the Wiki's example).
- **WineHQ bug 55132 comment #10 (2023):** a game found real MS Gothic under its English name but not under
  `ＭＳ ゴシック`; adding `"ＭＳ ゴシック"="MS Gothic"` fixed the settings utility, and the missing face also
  changed dialogue layout/style, "not just missing text".
- **Fuwanovel "(LINUX) Kamidori Alchemy Meister Help (Always Crashing)" (2016):** crash on clicking New Game,
  menu full of random characters/boxes; advice: run with `LC_ALL=ja_JP.utf-8` and have at least one Japanese font
  Wine can use (copy `msgothic.ttc` into `~/.wine/drive_c/windows/Fonts`), otherwise "the game will crash when
  it's about to show text".
- **Native Windows 10 (Fuwanovel 2015, threads 11654 and 11197):** `ARCGameEngine stopped working` on New Game
  (11654) and crashes on any menu button after a Windows 10 upgrade (2017 reply in 11197), fixed by installing and
  rebooting the Windows 10 **Japanese Supplemental Fonts**. The Fuwanovel patch readme says: "The game depends on
  the 'MS UI Gothic' font, which might not be installed by default on Windows 10. If you do not have this font,
  the text will be missing and the game may crash."
- **Chinese/Japanese community threads (2011–2013):** runtime errors / `ARCGameEngine` crashes when opening
  config, ADV settings, save/load or certain menus in non-Japanese locales because the game requests
  `ＭＳ ゴシック`/`ＭＳ 明朝` while the system lists them under different names; fixes: switch locale, change the
  fonts in ADV settings to `MS UI Gothic`/`ＭＳ ゴシック`/"English-named font", or copy a preconfigured save/config.

**Other confirmed or reported causes to rule out / keep in mind (medium to high):**

- Locale/codepage: the game is expected to be run in a Japanese locale (`LANG`/`LC_ALL=ja_JP.UTF-8`, ACP/OEMCP 932);
  WineHQ JP entry: "not supposed to work on any locale other than japanese, even on windows". Our launcher
  already sets `LC_ALL/LANG=ja_JP.UTF-8` and the prefix has 932 codepages.
- Video/codec path: the WineHQ JP report says `winegstreamer` must be disabled to reach the main menu; Wine bug
  44586 (2018) is a quartz memory-leak crash during battle animations (not fonts); Fuwanovel FAQ: intro crash =
  codec problem; AppDB and Lutris guides install LAV filters. The local build disables external GStreamer/FFmpeg
  (only the in-tree winedmo/ffmpeg code is built), so test the menu/new-game path with and without these media
  components if a crash persists.
- Corrupt/incomplete install: Fuwanovel threads 8458 (incomplete torrent, "new game" error) and 1095 (missing
  `SO018.AGF`); our extraction was verified byte-for-byte against the archive, so this is ruled out locally.
- Windows version XP vs 7/10: only our local legacy note says `c0000005` came from a Windows XP bottle
  and disappeared on Windows 7. **No independent community report of `Exception c0000005` in Kamidori was found**;
  reports describe crash dialogs, "runtime error", "ARCGameEngine stopped working", or access violations
  generally. Treat the XP→7 attribution as unverified; the font explanation is far better evidenced.
- English patch specifics: the translated install uses an unpacked 4.33F `age.exe` with a `patch\` overlay hook,
  a translated `agerc.dll` (English dialogs/menu resources), ~557 overlay files and 92 root-loose `$n$*.BIN`
  append records; its `INITCONFIG`/`CHECKCONFIG` settle on `ＭＳ ゴシック` while the clean Japanese install starts
  on `メイリオ`. Nothing found indicates the translated `agerc.dll` or `$n$` files corrupt font handling per se —
  they make the EN install request `ＭＳ ゴシック`, a name our prefix does not alias.

---

## 2. Why this happens: engine and Wine 12 mechanics

### 2.1 Local prefix state (read-only inspection, 2026-12-26)

| Item | Observed |
|---|---|
| Wine | `third_party/wine` at `c8cb72863a2413b76c292ed9f2bd79cfcd1ecb32` ("Release 12.0-rc3", 2026-12-18); configure flags include `--without-fontconfig` (`wine-local/README.md`) |
| Prefix fonts | `.wine-kamadori/drive_c/windows/Fonts` contains only `ipaexg.ttf` and `ipaexm.ttf` |
| Wine built-in fonts | `.local/wine-12/share/wine/fonts`: Tahoma/Tahoma Bold, Marlett, Symbol, Webdings, Wingdings and raster `.fon` files; no CJK fonts |
| Registered system fonts | `.wine-kamadori/system.reg` `[Software\Microsoft\Windows\CurrentVersion\Fonts]` has ~1000 macOS entries pointing at `/System/Library/Fonts/...` (e.g. `Arial Unicode MS`, `Hiragino Sans`/`ヒラギノ角ゴシック W3`, `Hiragino Kaku Gothic ProN`, `ヒラギノ明朝 ProN`, `Songti`, `Apple SD Gothic Neo`). Wine 12 loads these via `load_registry_fonts()` in `dlls/win32u/font.c` even in a fontconfig-less build |
| `HKCU\Software\Wine\Fonts\Replacements` | `"MS Gothic"="IPAexGothic"`, `"MS PGothic"="IPAexGothic"`, `"MS UI Gothic"="IPAexGothic"`, `"MS Mincho"="IPAexMincho"`, `"MS PMincho"="IPAexMincho"` — English names only, no full-width Japanese names, no `Meiryo`/`メイリオ` |
| Game user data | `.wine-kamadori/drive_c/users/w/AppData/Local/Eushully/神採りアルケミーマイスター/SAVE` is empty (no `SAVE.DAT`/`SYS4REG.INI` yet) |
| `SYS4INI.BIN` | Starts `S4IC433 `; its trailer (lightly obfuscated) contains `FONT` followed by bytes `82 6c 82 72 20 96 be 92 ...` = `ＭＳ 明朝` with **U+0020** space, matching OpenMaid's parse of Kamidori's 44-pair trailer (`FONT=ＭＳ 明朝`, `ENABLEANTIFONT=1`, `ANTIFONTVERSION=3`, `USEPROPORTIONALFONT=1`, `VALIDFONTCHECKER=悪/ｱ/洒`, `RUBYSHIFTMODE=1`, `SCREENX/SCREENY=1024/576`) |

### 2.2 What the translated game actually asks for (OpenMaid native-RE, high confidence)

Source: OpenMaid/OpenMaidEngine (MIT, commit `f3deccb86af2fae02573f3db2a168621ae85b148`, 2026-12-24),
`docs/localization-import-test.md` (rule 9, Gate 11/12), `docs/games/kamidori.md`, `docs/engine-re.md`,
`docs/sys4-format-notes.md`; web at <https://openmaid.org/docs/games/kamidori/>.

- Kamidori's text face is chosen in the in-game config (`CONFIG2`: `メイリオ`, `ＭＳ ゴシック` or `ＭＳ 明朝`) and
  kept in `SAVE.DAT`. The **clean Japanese install starts with `メイリオ`** (proportional; fallback `ＭＳ 明朝`
  where missing). **The translated install's `INITCONFIG@0x0`/`@0x8` store `ＭＳゴシック` (no space — "a face no
  machine has"), and `CHECKCONFIG@0x13` stores the fallback `ＭＳ 明朝` / `ＭＳ ゴシック`; the translated install
  therefore draws its English in `ＭＳ ゴシック` bold.**
- `CHECKCONFIG.BIN@0x0` calls opcode `0x2de` `find-font-family-index` against SYS4433's installed-family cache;
  `SELFONT.BIN` (called by `CONFIG2`) reads the same cache via `0x2dc` (count), `0x2dd` (name), `0x2de` (find).
- `SYS4INI.BIN` seeds `FONT=ＭＳ 明朝`; scripts call `set-font` (opcode `0x1a5`) with `ＭＳ 明朝`/`ＭＳ ゴシック`
  (in Himegari's full corpus: 168 + 39 sites; Kamidori uses the same two faces).
- The translated install's text was wrapped by hand for **11-pixel half cells** (every half-width character = 11 px
  at MS Gothic bold 22 px; translators kept lines to 64 half cells in a box that fits ≥67). OpenMaid Gate 12:
  "In `ＭＳ ゴシック` aspect mode neither calibrates nor centres"; with `メイリオ` the port and native AGE still
  matched within 1–2 px once both used aspect-mode cells. OpenMaid also notes `CONFIG2` draws its values in
  14 px `メイリオ`.
- Ops `0x2dc`–`0x2de` read the list built by `text_build_font_family_list@0x458040`: GDI `EnumFontFamiliesExA` over
  `SHIFTJIS_CHARSET`, minus FontLink `SystemLink` faces except ten Japanese families, minus non-fixed-pitch
  families only when `set:UseProportionalFont` is 0 (**Kamidori sets `USEPROPORTIONALFONT=1`, so proportional
  families stay**), minus any family lacking the `VALIDFONTCHECKER` glyphs `悪`, `ｱ`, `洒` (queried with a lead-byte
  bug as CP932 `0x87AB`, `ｱ`, `0x9EAD`; a family is dropped if any glyph's black box is under 2×2 px at
  `lfHeight=-64`, `lfWidth=-32`).
- **Aspect-mode layout metrics** (`docs/engine-re.md`, "SYS4433 live ADV aspect-mode layout metrics"): opcode
  `0x2db` (`SYSTEM4.BIN@0xbd`) sets aspect mode 1. In nonzero mode,
  `adv_text_append_horizontal_glyph_records@0x45b710` replaces the normal GDI extent check with **cursor X plus
  reference `gmCellIncX` (halved for single-byte glyphs) and cursor Y plus reference `gmCellIncY`**. The reference
  metrics come from `text_rebuild_reference_gothic_metrics@0x44fd30` / `text_measure_reference_gothic_glyph@0x44fe90`,
  which measure CP932 `0x8c83` (**激**) with face **`ＭＳ ゴシック`**, negative requested size, negative half-width and
  the current weight (700 bold for ADV text). Right-overflow inserts a line break (except `、` `。` `」`, kept on
  the overflowing line); vertical overflow stops/terminates the builder; `adv_text_layout_check_overflow@0x45efc0`
  compares glyph edges against script-configured layout bounds (strict `bound < edge`).
- **Aspect-mode font calibration / placement**: with aspect mode off, the primary font width is `-height/2`;
  **the same holds for a face missing from the font family list**. For a listed proportional face in mode 1,
  `lfWidth` is calibrated from 激 against reference `ＭＳ ゴシック` (e.g. Meiryo bold → -18 at 20 and 22 px),
  single-byte glyphs get their own calibrated fonts, glyphs are centred inside reference-width cells (brackets have
  special classes), and glyphs are raised by the ascent difference; **fixed-pitch faces are drawn as-is**.
- **Simulated bold**: AGE requests weight 700; MS Gothic has no bold style, so GDI fakes bold with each glyph's
  advance growing by one pixel (a full-width `ＭＳ ゴシック` glyph at 22 px advances 23, not 22); OpenMaid notes
  the translated Kamidori draws English in `ＭＳ ゴシック` bold, and Wine's FreeType backend similarly adds 1 px
  for fake bold (`dlls/win32u/freetype.c`, `FT_Vector vec = {1 << 6, 0}`).

### 2.3 Wine 12 font alias mechanics that matter here (source verified locally)

`third_party/wine/dlls/win32u/font.c` (Wine 12.0-rc3):

- `load_gdi_font_replacements()` reads `HKCU\Software\Wine\Fonts\Replacements`; the **value name is the font name
  applications request**, and the data is the installed family to map it onto. For each matching entry it creates a
  replacement family under the requested name (`add_family_replacement`), which is then enumerated alongside real
  families (enumeration reports the replacement name with the target face's metrics, type and charset —
  `enum_face_charsets`). `REG_MULTI_SZ` values are tried in order; the first installed target wins. If a real family
  with the requested name exists, the replacement is skipped. A vertical companion `@<name>` is added automatically
  when the target face is DBCS.
- `facename_compare()` is **case-insensitive only** (via `facename_tolower`); there is no width normalisation.
  Therefore `"MS Gothic"` and `"ＭＳ ゴシック"` are different keys and must both be present.
- When no family matches a requested face name, `find_matching_face()` falls back through `find_any_face()`:
  default sans/serif/fixed lists (`Arial`, `Liberation Sans`, `Bitstream Vera Sans`, … — none installed here), then
  the first scalable family in the family tree that satisfies the charset signature. In this `--without-fontconfig`
  prefix the candidate pool is IPAex + replacement families + Wine's built-ins + the ~1000 registered macOS fonts
  (`Arial Unicode MS`, Hiragino, …). Nothing guarantees that an unmapped `ＭＳ ゴシック` lands on a Japanese face,
  and even if it lands on IPAexGothic/Hiragino/Arial Unicode MS that family is not named `ＭＳ ゴシック` in the
  engine's list, is not fixed-pitch, and has different metrics.
- Consequences for this game: (1) the engine sees only the names present in `Replacements`/real families as
  `SELFONT`/`CHECKCONFIG` candidates; (2) a replacement key whose target is proportional is reported as a
  proportional family — so `MS Gothic`→IPAexGothic (if selected) triggers aspect calibration against a reference
  `ＭＳ ゴシック` that is itself unresolved; (3) `MS UI Gothic`→IPAexGothic via our English key also feeds Win32
  dialog font linking (Wine's built-in Tahoma SystemLink points at `MS UI Gothic`), which is why dialogs render
  today even though ADV text does not match.

### 2.4 Local font probe (verified 2026-12-26, read-only, font files outside the repo)

Metrics parsed directly from the TTF tables (unitsPerEm, `OS/2.xAvgCharWidth`, `OS/2.panose`, `post.isFixedPitch`,
`hmtx` advances scaled to ‰ of em; presence of the engine's `VALIDFONTCHECKER` targets `U+87AB`, `U+9EAD`, `ｱ`).
Files: the prefix's `ipaexg.ttf`/`ipaexm.ttf`; UmeFont 670 from Debian `fonts-horai-umefont_670.orig.tar.xz`
(<https://deb.debian.org/debian/pool/main/f/fonts-horai-umefont/fonts-horai-umefont_670.orig.tar.xz>, 21,777,296 B);
IPAMona 1.0.8 from winetricks' archived tarball
(<https://web.archive.org/web/20190309175311/http://www.geocities.jp/ipa_mona/opfc-ModuleHP-1.1.1_withIPAMonaFonts-1.0.8.tar.gz>,
SHA-256 `ab77beea3b051abf606cd8cd3badf6cb24141ef145c60f508fcfef1e3852bb9d`).

| Font file | Family names | upm | xAvg | Fixed-pitch? | `激` | `A` | `i` | `M` | `「` | `、` | `U+87AB` / `U+9EAD` |
|---|---|---:|---:|---|---:|---:|---:|---:|---:|---:|---|
| `ipaexg.ttf` | IPAexGothic / IPAexゴシック | 2048 | 956 | no (`post` 0, PANOSE 0) | 1000‰ | 637‰ | 270‰ | 902‰ | 1000‰ | 1000‰ | present / present |
| `ipaexm.ttf` | IPAexMincho / IPAex明朝 | 2048 | 974 | no | 1000‰ | 724‰ | 301‰ | 954‰ | 1000‰ | 1000‰ | present / present |
| `ume-tgo4.ttf` | Ume Gothic / 梅ゴシック | 4096 | 2048 | **yes** (PANOSE proportion 9) | 1000‰ | 500‰ | 500‰ | 500‰ | 1000‰ | 1000‰ | present / present |
| `ume-tmo3.ttf` | Ume Mincho / 梅明朝 | 4096 | 2048 | **yes** (PANOSE 9) | 1000‰ | 500‰ | 500‰ | 500‰ | 1000‰ | 1000‰ | present / present |
| `ume-pgo4.ttf` | Ume P Gothic / 梅Pゴシック | 4096 | 1714 | no (PANOSE 0) | 1000‰ | 632‰ | 210‰ | 742‰ | 500‰ | 664‰ | present / present |
| `ume-ugo4.ttf` | Ume UI Gothic / 梅UIゴシック | 4096 | 1714 | no | 1000‰ | 632‰ | 210‰ | 742‰ | 500‰ | 664‰ | present / present |
| `ume-pmo3.ttf` | Ume P Mincho / 梅P明朝 | 4096 | 1690 | no | 1000‰ | 664‰ | 242‰ | 800‰ | 500‰ | 664‰ | present / present |
| `ipag-mona.ttf` | IPAMonaGothic | 1000 | 500 | **yes** (PANOSE 9) | 1000‰ | 500‰ | 500‰ | 500‰ | 1000‰ | 1000‰ | present / present |
| `ipam-mona.ttf` | IPAMonaMincho | 1000 | 500 | **yes** (PANOSE 9) | 1000‰ | 500‰ | 500‰ | 500‰ | 1000‰ | 1000‰ | present / present |
| `ipagp-mona.ttf` | IPAMonaPGothic | 1024 | 428 | no | 1000‰ | 632‰ | 210‰ | 742‰ | 500‰ | 664‰ | present / present |
| `ipagui-mona.ttf` | IPAMonaUIGothic | 1000 | 467 | no | 1000‰ | 637‰ | 270‰ | 902‰ | 570‰ | 500‰ | present / present |
| `ipamp-mona.ttf` | IPAMonaPMincho | 1024 | 422 | no | 1000‰ | 664‰ | 242‰ | 800‰ | 500‰ | 664‰ | present / present |

Observations: Ume Gothic and IPAMonaGothic match the MS Gothic half-cell model (Latin 0.5 em, CJK/kana/punctuation
1.0 em; PANOSE monospaced; hhea ascent/descent 3520/-576 per 4096 = 0.859/0.141 em for Ume, 880/-120 = 0.88/0.12 for
IPAMona). IPAexGothic has proportional Latin glyphs (0.27–0.90 em) and xAvg 0.467 em; with AGE's requested
`lfWidth=-height/2 = -11` at 22 px, Wine scales IPAexGothic horizontally by about `11 / (956*22/2048) = 1.071`
(+7 %), widening Latin glyphs further instead of restoring half cells. `Microsoft Learn` confirms MS Gothic's
"Latin letters … are of uniform width (monospaced)" and the MS Gothic family (`msgothic.ttc`) also includes
MS UI Gothic. macOS fonts registered in the prefix are proportional too (probe: `Arial Unicode MS` xAvg 904/2048,
panose 4, CP932 true; `Hiragino Sans W3` xAvg 544/1000, panose 0, CP932 true).

---

## 3. Community evidence

### 3.1 Kamidori on Wine / Linux / Steam Deck / macOS

| Source (date) | Platform / version | Symptom | Reported cause / fix | Relevance & confidence |
|---|---|---|---|---|
| WineHQ AppDB, Kamidori 2.00.0019 **English**, "Linux Weeb", Fedora 35, Wine 7.0-rc4 (2022-01-29). Archived: <https://web.archive.org/web/20220522115703/https://appdb.winehq.org/objectManager.php?sClass=version&iId=28786&iTestingId=94842> ; entry index <https://web.archive.org/web/20240622233152/https://appdb.winehq.org/objectManager.php?sClass=version&iId=28786> | Wine (Linux), EN patch 2.00.0019 | Multiple tests: one needed `fakejapanese_ipamona` + `LC_ALL=ja_JP.utf8 wine age.exe`; another: "To get the game to work properly … 1. Run the game in japanese locale … 2. Get japanese font replacements for MS Gothic and MS Mincho and register them at HKEY_CURRENT_USER\Software\Wine\Fonts\Replacements **under their native names**, setting ＭＳ ゴシック and ＭＳ 明朝 (to TakaoGothic and TakaoMincho respectively in my case). Using 'winetricks fakejapanese' might be necessary. 3. Install LAVfilters" | **High** — the only AppDB comment naming the exact full-width keys for this game; shows metric-font family (TakaoGothic, based on IPAGothic) and Japanese locale |
| WineHQ AppDB, Kamidori 2.00.0019 **English**, older test "Christopher Suttles", Arch Linux, Wine 1.7.55 (2015-11-22, `iTestingId=91445`) | Wine (Arch), EN patch | Font rendering needs workaround | "The font 'MSGOTHIC.TFF' is needed in the .wine/windows/Fonts/ in order for the game to run correctly." | **Medium-high** — real-MS-Gothic copy recipe; also recommends `LC_ALL=ja_JP.UTF-8 LANG=ja_JP.UTF-8 wine "Kamidori English.exe"` |
| WineHQ AppDB, Kamidori 2.00.0019 **Japanese**, "wilczek", Gentoo, Wine 5.7 (2020-05-14). Archived: <https://web.archive.org/web/20220630155538/https://appdb.winehq.org/objectManager.php?sClass=version&iId=28785> | Wine (Gentoo), JP original, `LANG=ja_JP.UTF-8` | "**Opening most menus without MS Gothic (the default font used by the game UI) crashes the game**"; longer delays opening menus/unit moves | Put MS Gothic/Mincho from Windows into the fonts directory **or** run `winetricks fakejapanese` and import a UTF-16 registry file with `[HKEY_CURRENT_USER\Software\Wine\Fonts\Replacements]` `"ＭＳ ゴシック"="TakaoGothic"`, `"ＭＳ 明朝"="TakaoMincho"` (page text shows the kanji as `??` because of archive encoding; same keys as the EN entry) | **High** — direct Kamidori evidence that missing MS Gothic crashes menus, and that localized names are the workaround |
| WineHQ AppDB, same JP entry, older test comments (Wine 5.0 Silver by wilczek 2020-05-13, plus test text surfaced by search snippets from the JP entry's older rows; exact row not pinned) | Wine (Gentoo/older), JP original | "Starting the game, starting a new game, game works up to first dungeon"; "Entering the first dungeon crashes the game. Some main menu items crash the game, making certain menus inaccessible." | "**winegstreamer must be disabled to reach the main menu**"; "not supposed to work on any locale other than japanese, even on windows, so run it with `env LANG=ja_JP.UTF-8`" | **Medium** — non-font menu/new-game crash factor to know; row attribution not fully verified due to AppDB page structure |
| Fuwanovel forums, "(LINUX) Kamidori Alchemy Meister Help (Always Crashing)", BLVCK + binaryfail + ittaku (2016-03-23/25): <https://forums.fuwanovel.moe/topic/13565-linux-kamidori-alchemy-meister-help-always-crashing/> | Wine on Xubuntu/Linux, Linux thread | Crash when clicking New Game; "menu full of random characters and boxes" | binaryfail: launch with `LC_ALL=ja_JP.utf-8`; "**you need to have at least 1 Japanese font that wine can use — or else the game will crash when it's about to show text**. My preferred method is to copy 'msgothic.ttc' from a Windows installation and put it in wine's font folder"; then `cp ~/msgothic.ttc ~/.wine/drive_c/windows/Fonts`; also `wineboot`. binaryfail later reports it working on a fresh Xubuntu 15.10 VM | **High** — Linux/Wine Kamidori new-game crash tied to locale + Japanese font; OP unresolved in-thread (had separate locale install trouble) |
| Fuwanovel forums, "Kamiori Alchemist Meister cannot start a new game", Rikterson / Yuuko / GLM4475 (2015-09-21/22): <https://forums.fuwanovel.moe/topic/11654-kamiori-alchemist-meister-cannot-start-a-new-game/> | **Windows 10**, EN patched game | "can't progress past the new game button. No matter which option I select I just get the message of ARCGameEngine stopped working"; Japanese locale + admin already set | Yuuko links the Windows 10 font thread; GLM4475: install **Japanese Supplemental Fonts** ("the game will crash if they are either not installed or are corrupted"); OP: they were queued and "just needed a reset" — "Game works fine now" | **High** — native-Windows proof that the New Game crash is a font-availability issue |
| Fuwanovel forums, "Windows 10 Kamidori Alchemy Meister", Martic / binaryfail / Shaun et al. (2015-08/09, 2017-07): <https://forums.fuwanovel.moe/topic/11197-windows-10-kamidori-alchemy-meister/> | **Windows 10** (clean/upgrade), EN patch | After Win10 upgrade text "jacked up", letters appended to skill names ("Flurry qli"), resistances lowercase; in-game font list shows MS Gothic as "MS UI Gothic"; 2017 reply: "every time i click on a menu button it freaks out and crashes" (worked on Win7) | Japanese fonts like MS Gothic are not installed by default on Windows 10; install *Japanese Supplemental Fonts* (Settings → System → Apps & features → Manage optional features → Add a feature); fonts may be queued/corrupted; patch readme note quoted: "**The game depends on the 'MS UI Gothic' font, which might not be installed by default on Windows 10. If you do not have this font, the text will be missing and the game may crash.**" | **High** — explains crash-on-menu-button and text-layout corruption from missing/changed Japanese fonts |
| Lutris forums, "I managed to run Kamidori Alchemy Meister on linux mint" (2024-07-09): <https://forums.lutris.net/t/i-managed-to-run-kamidori-alchemy-meister-on-linux-mint/20959> | Wine/Lutris, Linux Mint, Win10 64-bit preset, Japanese locale, EN patch "1_1 ENG" | Runs, but "text will sometimes be too small making it difficult to read"; cursor at top toggles windowed/fullscreen; rare battle-animation crash; stutter | Installed both `fakejapanese` and `fakejapanese_ipamona` "to prevent the game from crashing when trying to display text"; LAV filters for videos; disabled DXVK/VKD3D/Esync/Fsync; "changing the font using the in-game setting and running the game in fullscreen will somewhat mitigate" the small text | **High** for Linux setup snapshot; note it uses winetricks (2026 `fakejapanese` = Source Han Sans, proportional) and reports *small* text, not overflow |
| WineHQ forums, "Failing to get past main menu in Kamidori (a visual novel)" (2013-ish, Wine 1.5.31 era; OP posts search snippets via <https://forum.winehq.org/viewtopic.php?p=83877>) | Wine on Linux, JP original + EN patch | JP: New Game plays some scenes then crashes; after EN patch: crash whenever clicking a main-menu item; quartz/devenum tweaks did not help; 1.5.31 regressed | No resolution in thread | **Low-medium** — historical unresolved report; direct fetch blocked (403), content seen via search snippets |
| WineHQ Bugzilla **bug 44586**, "Kamidori dungeon master crashes during animation after unspecified time" (2018-02, Wine 3.2; archived summaries <https://list.winehq.org/hyperkitty/list/wine-bugs@list.winehq.org/thread/E4DC2CSIGO5KDDDMEFUFGKDZZMV5KHHR/>) | Wine (Linux), quartz | After 1 min–3 h, freeze with music or runtime error/crash during battle animations; "BaseMemAllocator_Commit fnAlloc failed" | Suspected quartz memory leak; intro video black/stays-black explained by gstreamer init timing and an older video-skip bug | **Medium** — different crash class (video/quartz, not new-game/font); relevant if crashes happen in battle/intro |
| WineHQ Bugzilla **bug 38401** (2015-04) | Wine 1.7.40 installer | InstallShield media-check regression installing Kamidori | Bisected to an msi commit | **Low** — installer-only, not runtime |
| Fuwanovel forums, "[SOLVED] Kamidori Alchemy Meister - error while starting new game" (2015-02, `topic/8458`) | Windows, torrent download | Error popup every time starting a new game; locale/codec/font changes did not help | Incomplete torrent (even after "100%" re-check); re-downloading fixed it | **High** for ruling out corrupt/incomplete data; not our case (verified extraction) |
| Fuwanovel forums, "Kamidori Alchemy Meister (SOLVED)" (2013, `topic/1095`) | Windows | Errors `ENHANCE.BIN DUMP=…`, `SO018.AGF`, graphics corruption | Broken/incomplete install; missing `SO006.AGF`/`SO018.AGF` from `DATA2.ALF` | **Medium** — corrupt-install class |
| Fuwanovel "Kamidori DL/Install/Sites/FAQ" pastebins (2012–2014): <https://pastebin.com/qP639zLG>, <https://pastebin.com/wJYCQS3q> | Windows | FAQ: "My game crashes when I try and navigate away from the main menu!" | "You are missing a japanese font. Make sure that Japanese locale is enabled and reinstall the game." Intro crash = codec pack (CCCP). Must install with Japanese system locale; AppLocale not for installation | **Medium** — community FAQ |
| Lutris game page <https://lutris.net/games/kamidori-alchemy-meister/> (accessed 2026-12-26) | — | No installer/script listed (only description, 35 users) | none | Confirms there is no official Lutris installer to copy |
| ProtonDB / Steam compatibility DB | — | No Steam app / ProtonDB page for Kamidori found by search (the only `yisonPylkita/kamadori` GitHub hit is the legacy macOS playbook reproduced in this repo's README, not an independent report) | — | Not found |

### 3.2 Kamidori / Eushully on native Windows (non-Wine) — font failures and config workarounds

| Source (date) | Platform | Symptom | Reported fix | Relevance & confidence |
|---|---|---|---|---|
| Stage1st forum thread "[PC] 神採りアルケミーマイスター 讨论帖" (2011-04, pages 1, 2, 4, 8): <https://stage1st.com/2b/forum.php?mod=viewthread&tid=671723> | Windows (Chinese locale), JP original 1.0x | Runtime errors / crashes; advice "果然还是字体有问题" | Open `Local Settings/Application Data/Eushully/神採りアルケミーマイスター/SYS4REG.INI`, change `Font=ＭＳ 明朝` to `Font=ＭＳ UI Gothic`; or switch to Japanese locale, set both system and ADV fonts in ADV settings to `MS UI Gothic` (or an English-named font), then switch locale back; or copy someone's initial save | **Medium** — confirms font-name availability drives crashes/errors on Kamidori itself; the `SYS4REG.INI Font=` key is not present in Kamidori per OpenMaid's SYS4REG analysis (face lives in `SAVE.DAT`), so this may target the JP 1.0x build or conflate files; our local prefix has no `SYS4REG.INI`/`SAVE.DAT` yet |
| PTT H-GAME threads (2011-04/05/10): <https://www.pttweb.cc/bbs/H-GAME/t/26659009>, <https://www.pttweb.cc/bbs/H-GAME/M.1303430021.A.CE3>, <https://www.pttweb.cc/bbs/H-GAME/M.1320084701.A.A5C> | Windows (Chinese/Traditional locale), JP original | Crashes "in many places"; VC++ runtime / "memory cannot be written" when reading files; crashed when entering environment settings/ADV settings | "Switch OS to Japanese, enter in-game environment settings → ADV settings → change the system and ADV fonts, preferably to an English-named font, switch back, then run with NTLEA/AppLocale"; alternative: overwrite with someone else's initial save (XP path vs Vista/7 path noted) | **Medium** — same pattern; "English-named font" avoids the localized-name lookup issue analogous to Wine |
| 2dfmax/2dfan "神採りアルケミーマイスター字体补丁" (font patch, 3.78 MB) & "免转区&防错误弹窗补丁" (no-locale-change/anti-error-popup patches by Psi237 & 风织翼): <https://2dfmax.top/downloads/4668>, <https://2dfmax.top/downloads/4667>, <https://2dfmax.top/topics/5194> | Windows (Chinese/other locales) | Missing-font related crash/exit and mojibake when not running in Japanese locale | Third-party font + locale/no-popup patches; requires choosing the supplied font in the game's config/ADV options; warns Ctrl fast-forward can still randomly error; SSG editor compatibility issues | **Medium-low** — Windows-only binary patches, not usable/needed for Wine; confirms the "missing font causes crash" category |
| SSTm forum post (2013-02): <https://sstm.moe/profile/5595-闇夜の影/content/?type=forums_topic_post> | Windows (Chinese locale), Eushully games incl. Kamidori/战M | Crash on save/load or opening Option/font section in non-JP locale; "system default `ＭＳ ゴシック` is the culprit — in Chinese locale the same font is named MS Gothic … same font, different marking in different locales" | Safest: switch to JP locale → change fonts → switch back, then run with AppLocale/NTLEA; or install extra game fonts | **Medium** — direct description of the full-width vs English font-name problem outside Wine |
| Korean blog "마도교각 에러발생시" (2013-04): <http://capita.tistory.com/entry/마도교각-에러발생시> | Windows, Madou Koukaku (AGE 4.43B) | Font overlap/errors; official support page says change font first if errors appear | Author's cause: customized `HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\FontLink\SystemLink` entries named `ＭＳ 明朝`/`ＭＳ ゴシック`; deleting them and rebooting fixed it | **Low-medium** — Windows FontLink analogue of the same failure mode (do not add bad SystemLink/FontLink entries) |
| Eushully fandom wiki "God Catching Alchemy Meister" (EN translation notes, 2016–2019): <https://eushully.fandom.com/wiki/God_Catching_Alchemy_Meister> | Windows | Notes EN patch v1.0 had untranslated lines fixed in v1.1; links Tenka Seiha patch | no font details | **Low** — patch version context |
| Spanish translation guides (Pastebin 2025-07-31 <https://pastebin.com/7wFsX6a8>; visualnovelparapc 2026-08-14 <https://www.visualnovelparapc.com/2026/08/kamidori-alchemy-meister.html>) | Windows (Spanish patch) | Bad/overflowing/illegible text with default setup | Spanish patch ships **`VL-Gothic-Regular-Eushully.ttf`** (or "Grisaiam Custom" in another release) and instructs: install that font, open Configuración → Texto → Visualización de Fuente, select it in both font fields; use Locale Emulator in Japanese; run as admin | **Medium** — community practice of shipping a translation-specific font and selecting it in both config font slots; the DLL/script overlay alone is not relied on for layout |
| "Troubleshooting and Common Problems" wiki (visual-novels-general fandom, `/vn/ Troubleshooting` pastebin 2021): <https://visual-novels-general.fandom.com/wiki/Troubleshooting_and_Common_Problems>, <https://pastebin.com/BVRT6tSN> | Windows | "If you crash after trying to start a new game, it may be because the game crashes if you don't have the proper japanese font support. The default font used is a font family called Meiryo. Installing this font manually, or loading fonts from your Windows install disc(s) may prevent these crashes"; battle lag = movie/codec issue | Install Meiryo / Windows fonts, codec pack | **Low-medium** — "default Meiryo" matches the clean JP install (OpenMaid), not the EN translated install (MS Gothic); supports the font-crash and Meiryo/CONFIG2 angle |
| aumays blog release-day note (2011-04-22): <https://aumays.seesaa.net/article/2011-04-22.html> | Windows, JP original | Fullscreen software-scaling makes in-game text very crisp but images blurry; lowering monitor resolution to 1024×576 makes images clean but text blurry; "software processing seems to use a different font" | Personal observation, chooses resolution | **Low-medium** — display/scaling path affects text crispness/size impression, not box overflow; relevant if comparing screenshots under virtual desktop/scaling |

### 3.3 Same-engine (Eushully AGE) and general Wine font evidence

| Source (date) | Platform | Finding | Relevance & confidence |
|---|---|---|---|
| WineHQ Bug **34414** "Soukoku no Arterial crashes when entering certain parts of the game" (AGE 4.38D; filed 2013, resolved analysis 2016-05-22 by Sagawa): archived <https://web.archive.org/web/20240717084740/https://bugs.winehq.org/show_bug.cgi?id=34414>; mail <https://www.winehq.org/pipermail/wine-bugs/2016-May/443653.html> | Wine (Linux), JP games | Game crashes entering the first card game, options sub-menus, first save, save/load. Sagawa: "The root cause is that we don't have CJK fonts (see Bug 13829). This application requires Japanese font faces, **"ＭＳ ゴシック" (MS Gothic's localized name) and "ＭＳ 明朝" (MS Mincho's one)** … you have to add these localized names under HKCU\Software\Wine\Fonts\Replacements … not included in Wiki's example." | **High** — same engine family, exact crash sites (menus/save) and exact missing names; direct analogue of Kamidori menu/new-game crashes |
| WineHQ Bug **34413** "Madou Koukaku crashes when entering certain parts of the game" (AGE 4.43B; 2013): summary via <https://list.winehq.org/hyperkitty/list/wine-bugs@list.winehq.org/thread/KGSLFZNRGC56FXOE7R7AGOUZRR4EMULC/> | Wine (Linux), JP game | Crashes entering first battle, options menu, first save, save/load; Sagawa 2016: "Confirmed and verified dupe of bug 34414. This application requires a font face named 'ＭＳ ゴシック'." Closed as duplicate | **High** — another Eushully AGE title with identical font-name crash |
| WineHQ Bug **55132** comment #10 (2023-06-25): <https://list.winehq.org/hyperkitty/list/wine-bugs@list.winehq.org/message/GWAX6MA4J2CQKCS4D6BZCFHGR5VL25PC/> | Wine (Linux), Shoujo-tachi wa Kouya o Mezasu | Text missing in settings utility; "The only entry that is actually required in this case is `[HKEY_CURRENT_USER\Software\Wine\Fonts\Replacements] "ＭＳ ゴシック"="MS Gothic"`. In other words, even though the original MS Gothic is available, and WINE uses it in other contexts just fine (including the in-game text for this very game), something about the way it's accessed here via its Japanese name prevents it from being found." Missing font "affects the layout and style of the dialogue; it's not just missing text." | **High** — proves Wine does not alias English and Japanese family names, even with real MS Gothic installed; missing face changes dialogue layout |
| Winetricks issue **#425** (2014/2015, closed completed): <https://github.com/Winetricks/winetricks/issues/425> | Wine | `fakejapanese` originally lacked localized aliases; "Software is expected to use Takao fonts; it uses random fonts instead"; fix = add `"ＭＳ ゴシック"="TakaoGothic"`, `"ＭＳ 明朝"="TakaoMincho"`; regedit could not parse kanji in the file unless added via GUI/UTF-16 | **High** — history of localized-name support; current winetricks (checked 2026-12, `WINETRICKS_VERSION=20260125-next`) registers both English and full-width names for `fakejapanese` and `fakejapanese_ipamona` |
| Current winetricks source (2026): <https://raw.githubusercontent.com/Winetricks/winetricks/master/src/winetricks> | Wine (all) | `fakejapanese` now installs **Source Han Sans** and maps Meiryo/Meiryo UI/MS Gothic/MS PGothic/MS Mincho/MS PMincho/MS UI Gothic/UD Digi KyoKasho/Yu Gothic/Yu Mincho + `メイリオ`, `ＭＳ ゴシック`, `ＭＳ Ｐゴシック`, `ＭＳ 明朝`, `ＭＳ Ｐ明朝` to it. `fakejapanese_ipamona` installs IPAMona fonts and maps `MS UI Gothic`, `MS Gothic`, `MS PGothic`, `MS Mincho`, `MS PMincho`, `ＭＳ ゴシック`, `ＭＳ Ｐゴシック`, `ＭＳ 明朝`, `ＭＳ Ｐ明朝` to `IPAMonaUIGothic`/`IPAMonaGothic`/`IPAMonaPGothic`/`IPAMonaMincho`/`IPAMonaPMincho` (no Meiryo entry) | **High** — do not assume `fakejapanese` gives metric-compatible MS Gothic; in 2026 it is Source Han Sans (proportional). `fakejapanese_ipamona` is the metric-compatible one |
| WineHQ Bug **13829** "Wine does not have CJK fonts" (2010–): comments archived at <https://list.winehq.org/archives/list/wine-bugs@list.winehq.org/message/S2KEKPMOAHT6D7IW3XW3MXR43ECETV5Q/> ; Bug 11281 comment #23 (2009) via search snippet | Wine | Wine ships no CJK fonts; suggested replacements: Takao PGothic (sans) etc.; comment #23: replacement set `"MS Gothic"="IPAMonaGothic"`, `"MS Mincho"="IPAMonaMincho"`, `"MS PGothic"="IPAMonaPGothic"`, `"MS PMincho"="IPAMonaPMincho"`, `"MS UI Gothic"="IPAMonaUIGothic"` ("a more accurate replacement set") | **High** — long-standing Wine limitation and IPAMona recommendation |
| Proton: `fonts/ume/PROTON_NOTE.md`, `fonts/patches/UmeGothic-nametable.patch` (+ PGothic/UIGothic), commit `7a46a3cf4011ae3441cddff94d08bc280825a755` (2021-11-03, Itoh Shimon): <https://github.com/ValveSoftware/Proton/blob/e78e12322b45bb31e95420a98d41e9aa13c2c07f/fonts/ume/PROTON_NOTE.md>, <https://raw.githubusercontent.com/ValveSoftware/Proton/proton_9.0/fonts/patches/UmeGothic-nametable.patch> | Proton (Wine) | "fonts: Use Ume fonts instead of Source Han Sans Japanese. They are metrically compatible with MS Gothic fonts. Attack on Titan 2 … and Touhou Fuujinroku … are known to render better with Ume fonts." PROTON_NOTE: UmeFont 670, files `ume-tgo4.ttf` (Ume Gothic), `ume-pgo4.ttf` (Ume P Gothic), `ume-ugo4.ttf` (Ume UI Gothic), "metric-compatible fonts with MS Japanese fonts". Patches rename family/full name to `MS Gothic`/`MS PGothic`/`MS UI Gothic` and Japanese records to `ＭＳ ゴシック` / `ＭＳ Ｐゴシック` (U+0020 space verified in patch bytes); Makefile builds `msgothic.ttf`, `mspgothic.ttf`, `msuigothic.ttf` | **High** — Valve's production reference solution for exactly "metric-compatible MS Gothic names in Wine" |
| ArchWiki "Metric-compatible fonts" (last edited 2026-12-20), § Ume: <https://wiki.archlinux.org/title/Metric-compatible_fonts> | Reference | "Ume Fonts (Japanese) … provides metric-compatible fonts with MS Japanese fonts, such as: Ume Gothic (MS Gothic), Ume UI Gothic (MS UI Gothic), Ume P Gothic (MS PGothic), …" links <https://osdn.net/projects/ume-font/> | **High** |
| GitHub `willfaust/madeira` docs `GAME_LANGUAGE.md` / `JAPANESE.md` (2026-11/12): <https://github.com/willfaust/Madeira/blob/fbad430410b4075192166172447c859714726de9/docs/JAPANESE.md> | Wine wrapper on Apple platforms | Bundles Noto Sans JP and maps English + localized names (`MS Gothic, MS PGothic, MS UI Gothic, MS Mincho, MS PMincho, Meiryo, Yu Gothic, Yu Mincho` + `ＭＳ ゴシック, ＭＳ 明朝 …`); known limit: "MS Gothic … are fixed-pitch fonts and the Noto fonts are not. A game that lays out half-width Latin text in fixed columns can show it slightly misaligned. If a game needs the real metrics, installing a fixed-pitch font (for example IPAGothic) into C:\windows\Fonts takes precedence over the mapping." | **High** — current macOS/Wine guide confirming both-name mapping + fixed-pitch need |
| `stoicswe/endfield_finewine` docs "Chinese, Japanese and Korean text" (2026-12-14): <https://github.com/stoicswe/endfield_finewine/blob/64ef5390098f67215f7661c806bbc49d22e0e9ab/docs/project-information/26-chinese-japanese-and-korean-text.md> | Wine on Mac | "Programs written for these languages often ask for a font by its own name … Localized names. … without them all six names tried fell back to Arial in GDI and were missing from DirectWrite; with them both resolve every one." | **High** — recent confirmation that localized names are mandatory separately from English names |
| tsukasa-art.com "Orrery Case Notes — 履歴の文字だけ横線が欠ける" (2026-06-10): <https://tsukasa-art.com/projects/orrery/notes/backlog-text-strokes-missing/> | Wine 10.0 (Linux) | Game requested full-width `ＭＳ ゴシック`, `ＭＳ Ｐゴシック`, `ＭＳ 明朝`, `ＭＳ Ｐ明朝`; prefix Replacements had only English names; `WINEDEBUG=+font` showed requests reaching Source Han Sans. Fix: put OFL BIZ UD fonts in prefix `Fonts` and add **both English and full-width names** (`ＭＳ ゴシック → BIZ UDGothic`, `ＭＳ Ｐゴシック → BIZ UDPGothic`, `ＭＳ 明朝 → BIZ UDMincho`, etc.) to `HKCU\Software\Wine\Fonts\Replacements` | **High** — very recent analogous Wine 10 case; full-width replacement keys + fixed/proportional pairing; names BIZ UD fonts as OFL |
| azelpg note "Wine:フォント" (Japanese): <https://azelpg.gitlab.io/azsky2/note/wine/font.html> | Wine | `Replacements` registry setup; "For Japanese software … set replacements for `ＭＳ ゴシック`, `ＭＳ Ｐゴシック`, `ＭＳ 明朝`, `ＭＳ Ｐ明朝`; both the English and Japanese names must be configured." Claims the space after full-width `ＭＳ` is a full-width space (U+3000) — note our SYS4INI, OpenMaid docs and Proton patches all use U+0020, so add U+3000 variants only as optional extra keys | **Medium-high** — supports both-name keys; space-width claim differs from primary evidence |
| Qiita "Wineで日本語フォントの文字化け(豆腐)を解消する" (2021-02-18): <https://qiita.com/kerorinfather/items/7af537ba65693015fdc8> | Wine (Ubuntu 20.04) | Publishes `wine-japanese.reg` (nogajun; Public Domain / CC0 per article): `"MS Gothic"="Ume Gothic"`, `"MS Mincho"="Ume Mincho"`, `"MS UI Gothic"="Ume UI Gothic"`, `"ＭＳ Ｐゴシック"="Ume P Gothic"`, `"ＭＳ ゴシック"="Ume Gothic"`, `"游ゴシック"="Noto Sans CJK JP"`; notes .reg must be UTF-16LE + CRLF | **Medium-high** — ready-made public-domain registry mapping to Ume |
| Ubuntu Japanese forum posts (2007, 2011): <https://forums.ubuntulinux.jp/viewtopic.php?pid=124748>, <https://forums.ubuntulinux.jp/viewtopic.php?pid=104703> | Wine | Replacement config mapping `ＭＳ ゴシック`/`MS Gothic` → `IPAゴシック` (IPAGothic), `ＭＳ Ｐゴシック`/`MS PGothic` → `IPA Pゴシック`, `ＭＳ 明朝` → `IPA明朝`; IPAMona package/verb maps `ＭＳ ゴシック` → `IPA モナー ゴシック` etc.; warns `FontLink` may take precedence over replacements | **Medium** — shows IPAGothic (fixed) paired with MS Gothic vs IPA P Gothic paired with MS PGothic; register both names |
| `Microsoft Learn` "MS Gothic font family": <https://learn.microsoft.com/en-us/typography/font-list/ms-gothic> | Windows reference | MS Gothic: "The Latin letters in MS Gothic are of uniform width (monospaced)"; `msgothic.ttc` contains MS Gothic + MS UI Gothic; JIS2004-based glyphs | **High** — target metrics |
| Japanese Wikipedia "梅フォント" / "IPAモナーフォント": <https://ja.wikipedia.org/wiki/梅フォント>, <https://ja.wikipedia.org/wiki/IPAモナーフォント> | Font reference | Ume: glyph advances set to match MS Gothic / MS P Gothic / MS Mincho / MS P Mincho; fixed/proportional/UI variants. IPAMona: modified IPA fonts whose widths/heights match MS Gothic/MS Mincho families (IPAMonaGothic fixed-width ↔ ＭＳ ゴシック) | **High** |

---

## 4. Open-source projects, patches, fonts and configs (licenses and URLs)

| Project / resource | What it provides for this problem | License / status | URL |
|---|---|---|---|
| **OpenMaid / OpenMaidEngine** (C#, AGE/SYS3/SYS4 reimplementation + modding toolchain, v0.14.1-era; commit `f3deccb86af2fae02573f3db2a168621ae85b148`, 2026-12-24) | Native-RE docs for SYS4433 font handling: aspect mode `0x2db` reference metrics (`ＭＳ ゴシック` 激), font-family list (`USEPROPORTIONALFONT`, `VALIDFONTCHECKER`), `SELFONT`/`CHECKCONFIG`/`INITCONFIG` behavior for clean vs translated installs, `CONFIG2` face list, SYS4INI/SYS4REG keys, opcode reference (`0x1a5`, `0x1c1`, `0x2db`–`0x2de`), localization test showing EN layout depends on 11-px half cells. No Wine patch and no font BIN patch for Kamidori is shipped | MIT | <https://github.com/OpenMaid/OpenMaidEngine> ; docs <https://openmaid.org/docs/games/kamidori/> , <https://openmaid.org/docs/reference/opcodes/0x2db/> , …/0x1a5/, …/0x1c1/ |
| **UmeFont 670** (HORAI Wataru) — `ume-tgo4.ttf` Ume Gothic, `ume-pgo4.ttf` Ume P Gothic, `ume-ugo4.ttf` Ume UI Gothic, `ume-tmo3.ttf` Ume Mincho, `ume-pmo3.ttf` Ume P Mincho (+ C4/S4/O5 variants) | Metric-compatible with MS Gothic / MS PGothic / MS UI Gothic / MS Mincho / MS P Mincho; Gothic & Mincho are fixed-pitch (PANOSE 9, Latin 0.5 em, CJK 1.0 em); contain `U+87AB`, `U+9EAD`, `ｱ`. Preferred substitute; shipped by Proton | UmeFont license: "free software. Unlimited permission is granted to use, copy, and distribute it, with or without modification, either commercially and noncommercially. THESE FONTS ARE PROVIDED 'AS IS' WITHOUT WARRANTY." (`license.html`, 20 faces) | Upstream <https://osdn.net/projects/ume-font/> (file `umefont_670.tar.xz`, 6,900,112 B, SHA-256 `c18513cb859995576896fed5462925194d79b9731ea52c60fe2622ee135a46a5` per FreeBSD `distinfo`); verified mirror used here: <https://deb.debian.org/debian/pool/main/f/fonts-horai-umefont/fonts-horai-umefont_670.orig.tar.xz> (Debian source `fonts-horai-umefont` 670-5, <https://sources.debian.org/src/fonts-horai-umefont/670-5/>); Arch AUR `ttf-ume`; FreeBSD `ja-font-ume` 0.0.670 |
| **Proton fonts/ume** (Valve) | Ships the three Ume Gothic faces, applies name-table patches (`UmeGothic-nametable.patch`, `UmePGothic-nametable.patch`, `UmeUIGothic-nametable.patch`) turning family/full names into `MS Gothic`/`MS PGothic`/`MS UI Gothic` and Japanese records into `ＭＳ ゴシック`/`ＭＳ Ｐゴシック`, producing `msgothic.ttf`/`mspgothic.ttf`/`msuigothic.ttf` so apps resolve real MS-named families without Replacements | GPL-3.0 (Proton repo) + UmeFont license for fonts; patches are GPL-3.0 | <https://github.com/ValveSoftware/Proton> ; <https://github.com/ValveSoftware/Proton/blob/e78e12322b45bb31e95420a98d41e9aa13c2c07f/fonts/ume/PROTON_NOTE.md> ; patches under `fonts/patches/` (fetched from tag `proton_9.0`) ; commit `7a46a3cf4011ae3441cddff94d08bc280825a755` |
| **IPAMona fonts 1.0.8** (Jun Kobayashi) — `ipag-mona.ttf` IPAMonaGothic, `ipagp-mona.ttf` IPAMonaPGothic, `ipagui-mona.ttf` IPAMonaUIGothic, `ipam-mona.ttf` IPAMonaMincho, `ipamp-mona.ttf` IPAMonaPMincho | Metric-compatible with MS Gothic/MS PGothic/MS UI Gothic/MS Mincho/MS P Mincho; IPAMonaGothic & IPAMonaMincho fixed-pitch (PANOSE 9, 0.5 em Latin / 1.0 em CJK); contain checkers. Install via winetricks `ipamona` or manually | Mixed: IPA Font License 1.0 (derivative, viral) + 3-clause BSD (IPAMona modifications) + Sazanami/M+/Mona components; see Wikimedia essay and Wikipedia | Winetricks download: <https://web.archive.org/web/20190309175311/http://www.geocities.jp/ipa_mona/opfc-ModuleHP-1.1.1_withIPAMonaFonts-1.0.8.tar.gz> (SHA-256 `ab77beea3b051abf606cd8cd3badf6cb24141ef145c60f508fcfef1e3852bb9d`); homepage archived <http://www.geocities.jp/ipa_mona/>; license essay <https://commons.wikimedia.org/wiki/Commons:An_essay_on_the_copyright_status_of_IPAMonaPGothic,_and_its_suitability_for_use_in_open_source_projects_and_on_Wikimedia_Commons> |
| **Winetricks** `fakejapanese`, `fakejapanese_ipamona`, `ipamona`, `takao`, `sourcehansans` (20260125-next) | Automation for downloading fonts + writing `HKCU\Software\Wine\Fonts\Replacements` with English and localized names; `fakejapanese_ipamona` is the metric-compatible one; `fakejapanese` currently uses Source Han Sans (proportional). Issue #425 tracks localized aliases | LGPL-2.1-or-later (script) | <https://github.com/Winetricks/winetricks> ; <https://raw.githubusercontent.com/Winetricks/winetricks/master/src/winetricks> ; <https://github.com/Winetricks/winetricks/issues/425> |
| **nogajun `wine-japanese.reg`** (reproduced in Qiita 2021) | Public-domain/CC0 registry file mapping MS Gothic/MS Mincho/MS UI Gothic/`ＭＳ Ｐゴシック`/`ＭＳ ゴシック`/`游ゴシック` to Ume/Noto | Public Domain / CC0 (as stated in the Qiita article) | <https://qiita.com/kerorinfather/items/7af537ba65693015fdc8> |
| **Takao Fonts** (`TakaoGothic`, `TakaoPGothic`, `TakaoMincho`, `TakaoPMincho`, 003.02.01/00303.01) | Community derivatives of IPA fonts (renamed); TakaoGothic derives from IPAGothic (fixed-width). Used by WineHQ AppDB Kamidori reporters for `ＭＳ ゴシック`/`ＭＳ 明朝` | IPA Font License 1.0 (per Debian `fonts-takao` copyright) | <https://launchpad.net/takao-fonts> ; winetricks `takao` download `takao-fonts-ttf-003.02.01.zip` |
| **Migu 1M / MigMix 1M** (itouhiro) | Monospace M+IPA composite with regular+bold, JIS2004; not documented as MS-Gothic-metric-compatible and line spacing is larger than Ume (Puppy forum measurement); optional fallback only | M+ / IPA derived licenses (verify before redistribution; not verified here) | <https://itouhiro.github.io/mixfont-mplus-ipa/migu/> |
| **BIZ UDGothic / BIZ UDPGothic / BIZ UDMincho** | OFL Japanese UD fonts used by a 2026 Wine 10 case for full-width `ＭＳ ゴシック`/`ＭＳ Ｐゴシック`/`ＭＳ 明朝` replacement; OpenMaid lists BIZ UDGothic as fixed-width. Not probed locally | SIL OFL (per tsukasa-art note; verify from source before shipping) | <https://tsukasa-art.com/projects/orrery/notes/backlog-text-strokes-missing/> ; BIZ UD fonts are available from Japanese public/OSS channels |
| **Genuine Microsoft `msgothic.ttc` / `msmincho.ttc`** | Exact Windows metrics/glyphs. Wine's loader registers localized family names as substitutes too, which is why copying `msgothic.ttc` is the most-reported quick fix; still add explicit `ＭＳ ゴシック`→`MS Gothic` if needed | Microsoft proprietary; not redistributable; use only from a licensed Windows installation | Fuwanovel/WineHQ recipes above; `learn.microsoft.com` font list |
| **OpenMaid language packages / "translating a game" docs**, **Spanish patch `VL-Gothic-Regular-Eushully.ttf`** | Show how the EN fan patch's text was wrapped by hand and that other translations ship a custom font selected in the config; no drop-in fix for Wine/EN overflow | OpenMaid MIT; Spanish patch is third-party fan work | <https://openmaid.org/docs/languages/> , <https://openmaid.org/docs/games/kamidori/> , <https://pastebin.com/7wFsX6a8> |
| Eushully tooling: **Kelebek1/Eushully-Decompiler**, **IDerr/agetools**, **Zoltanar/BinExtractALF**, **Zoltanar/Agf2Bmp2Agf**, **morkt/GARbro**, **andreili/Eushully-Editor**, asmodean `exs4alf`, **OpenMaid** | Archive/script/GFX extraction and decompilation only. **No font-size, text-box-layout or font-metric BIN/script patch for Kamidori was found** in any of these projects or elsewhere | Various (see repo; some have no license file) | As listed in `re/README.md` §2.4; not re-verified here beyond OpenMaid |

---

## 5. Concrete recommendations for our local Wine 12 setup

### 5.1 Primary fix: install Ume Gothic family and alias every name the game uses

**Step 1 — add the fonts to the prefix** (do not remove IPAex unless you want to; it can stay as a fallback):

Copy to `.wine-kamadori/drive_c/windows/Fonts/`:

- `ume-tgo4.ttf` (family `Ume Gothic` / 梅ゴシック) — for MS Gothic / `ＭＳ ゴシック`
- `ume-pgo4.ttf` (family `Ume P Gothic` / 梅Pゴシック) — for MS PGothic / `ＭＳ Ｐゴシック`
- `ume-ugo4.ttf` (family `Ume UI Gothic` / 梅UIゴシック) — for MS UI Gothic (and optionally Meiryo/メイリオ)
- `ume-tmo3.ttf` (family `Ume Mincho` / 梅明朝) — for MS Mincho / `ＭＳ 明朝`
- `ume-pmo3.ttf` (family `Ume P Mincho` / 梅P明朝) — for MS PMincho / `ＭＳ Ｐ明朝`

Source: Debian mirror verified here
`https://deb.debian.org/debian/pool/main/f/fonts-horai-umefont/fonts-horai-umefont_670.orig.tar.xz`
(unpacks to `fonts-horai-umefont-670/ume-*.ttf` + `license.html`). Upstream OSDN was not DNS-resolvable from this
network on 2026-12-26; keep `license.html` alongside any redistribution. After copying, stop the prefix's
wineserver (`./wine-local/run-game.sh --cleanup`) before relaunching so wineboot/win32u rescans fonts.

**Step 2 — replace the English-only mapping with this `Replacements` set** (value name = name requested by the
app; data = installed family name as reported by the font):

| Value name (requested) | Data (installed family) | Why |
|---|---|---|
| `MS Gothic` | `Ume Gothic` | English alias, Win32/GDI, older config paths |
| `ＭＳ ゴシック` (U+FF2D U+FF33 U+0020 ゴシック) | `Ume Gothic` | **face selected by the EN patch's INITCONFIG/CHECKCONFIG and reference `激` probe** |
| `MS PGothic` | `Ume P Gothic` | English alias |
| `ＭＳ Ｐゴシック` (U+0020 space) | `Ume P Gothic` | localized name used by scripts/settings |
| `MS UI Gothic` | `Ume UI Gothic` | dialogs/menus; Japanese name is the same ASCII string |
| `MS Mincho` | `Ume Mincho` | English alias |
| `ＭＳ 明朝` | `Ume Mincho` | localized name used by `set-font` and SYS4INI seed |
| `MS PMincho` | `Ume P Mincho` | English alias |
| `ＭＳ Ｐ明朝` | `Ume P Mincho` | localized name |
| `Meiryo` | `Ume UI Gothic` | defensive alias (Latin spelling; harmless if unused) |
| `メイリオ` | `Ume UI Gothic` | `CONFIG2` draws values in 14 px `メイリオ`; clean-install default face |

Notes:

- Wine 12 automatically adds `@`+name vertical aliases (e.g. `@ＭＳ ゴシック` → `@Ume Gothic`) because
  `add_family_replacement` handles DBCS targets; no manual `@` entries are needed.
- Optionally add the U+3000-space variants `ＭＳ　ゴシック`, `ＭＳ　Ｐゴシック`, `ＭＳ　明朝`, `ＭＳ　Ｐ明朝`
  as extra keys (some guides, e.g. azelpg, claim Windows uses a full-width space; our primary evidence —
  SYS4INI.BIN bytes, OpenMaid docs, Proton name-table patches — uses U+0020, so U+0020 is the required key).
  Extra keys are harmless.
- Repoint or remove the old IPAex entries. If `MS Gothic`→IPAexGothic stays while `ＭＳ ゴシック`→Ume Gothic,
  the engine list shows `MS Gothic` as a proportional face and `ＭＳ ゴシック` as a fixed-pitch face; selecting
  the wrong one in the in-game font list reintroduces the mismatch.
- `REG_MULTI_SZ` fallback lists are supported by Wine 12 (first installed target wins), e.g.
  `MS Gothic` = `Ume Gothic`, `IPAMonaGothic`, `IPAexGothic`; plain `REG_SZ` is fine for the primary setup.

`wine-japanese-ume.reg` (save as **UTF-16LE with BOM, CRLF**; do not hand-edit `user.reg` with raw UTF-8, because
Wine's `user.reg` escapes non-ASCII as `\xXXXX`):

```reg
Windows Registry Editor Version 5.00

[HKEY_CURRENT_USER\Software\Wine\Fonts\Replacements]
"MS Gothic"="Ume Gothic"
"ＭＳ ゴシック"="Ume Gothic"
"MS PGothic"="Ume P Gothic"
"ＭＳ Ｐゴシック"="Ume P Gothic"
"MS UI Gothic"="Ume UI Gothic"
"MS Mincho"="Ume Mincho"
"ＭＳ 明朝"="Ume Mincho"
"MS PMincho"="Ume P Mincho"
"ＭＳ Ｐ明朝"="Ume P Mincho"
"Meiryo"="Ume UI Gothic"
"メイリオ"="Ume UI Gothic"
```

Import with `WINEPREFIX=.wine-kamadori .local/wine-12/bin/wine regedit wine-japanese-ume.reg` (or wire the same
sections into `wine-local/patch_prefix.py` if the coordinator chooses to make it permanent; that file is outside
this report's owned path).

**Step 3 — reset game-side state and relaunch**:

- Remove `.wine-kamadori/drive_c/users/w/AppData/Local/Eushully/神採りアルケミーマイスター/SAVE/SAVE.DAT` (and
  `RT.DAT` if created) so the next boot runs `INITCONFIG`/`CHECKCONFIG` fresh and `CHECKCONFIG`'s
  `find-font-family-index("ＭＳ ゴシック")` succeeds instead of falling back on a stale profile.
- Remove `$$AGE.TMP` in the game's `%LOCALAPPDATA%\Eushully\神採りアルケミーマイスター\` directory if present
  (crash marker that triggers the 前回正常終了しませんでした dialog after forced kills).
- Run via `./wine-local/run-game.sh` (it sets `LC_ALL/LANG/LC_MESSAGES=ja_JP.UTF-8`, which Wine needs for
  ACP 932).

**Step 4 — verify resolution before judging visuals**:

- Run a bounded launch with `WINEDEBUG=+font`, e.g.
  `WINEDEBUG=+font ./wine-local/run-game.sh --timeout 25 2>&1 | grep -E "mapping |Skip this replacement|Family:"`.
  Wine's trace prints the target family first and the requested alias second, e.g.
  `mapping Ume Gothic to MS Gothic`, `mapping Ume Gothic to ＭＳ ゴシック`,
  `mapping Ume UI Gothic to メイリオ` (source: `TRACE("mapping %s to %s\n", replace, new_name)` in
  `add_family_replacement`); expect those and no `... is available. Skip this replacement.` /
  `... is not available. Skip this replacement.` lines for these names. (`+font` is verbose; filter aggressively.)
- If an e2e probe is extended (not in this report's scope), enumerate families with `EnumFontFamiliesExA` on
  `SHIFTJIS_CHARSET` and confirm `ＭＳ ゴシック`, `ＭＳ 明朝`, `MS UI Gothic`, `ＭＳ Ｐゴシック`, `メイリオ`
  appear with fixed-pitch pitch bits for the MS Gothic/MS Mincho names. Alternatively call
  `CreateFontIndirectA` with `lfFaceName="ＭＳ ゴシック"`, `lfHeight=-22`, `lfWidth=-11`, `lfWeight=700` and print
  the realized face, `GetTextMetricsA` and `GetGlyphOutlineA(GGO_METRICS)` on `激` (CP932 `0x8C83`): a Ume-backed
  face should report a full-width advance around 22–23 px and a half-width `A` around 11–12 px at 22 px.
- Then launch, click New Game, advance past the opening narration pages, open/close menus, `CONFIG`/`CONFIG2`
  (ADV settings) and save/load; screenshot the dialogue box.

### 5.2 Fallbacks and alternates

1. **IPAMona (metric-compatible)**: copy `ipag-mona.ttf`, `ipagp-mona.ttf`, `ipagui-mona.ttf`, `ipam-mona.ttf`,
   `ipamp-mona.ttf` into `drive_c/windows/Fonts` and use the same Replacements table with `IPAMonaGothic`,
   `IPAMonaPGothic`, `IPAMonaUIGothic`, `IPAMonaMincho`, `IPAMonaPMincho` (Wine's `fakejapanese_ipamona` does
   exactly this, including full-width names; it does not map Meiryo/メイリオ, so add those two keys pointing to
   `IPAMonaUIGothic` or `Ume UI Gothic`). Archive URL/SHA-256 in Section 4.
2. **Genuine Microsoft fonts** (only from a licensed Windows machine): copy `msgothic.ttc` and `msmincho.ttc` into
   `drive_c/windows/Fonts`, restart wineserver, and verify with `+font` that `ＭＳ ゴシック` resolves. Wine
   registers the fonts' localized names as second names and adds substitutions, which is why this "just works"
   in most reports; if `ＭＳ ゴシック` still misses, add `"ＭＳ ゴシック"="MS Gothic"` /
   `"ＭＳ 明朝"="MS Mincho"`.
3. **BIZ UD fonts (OFL)** or **IPAGothic/TakaoGothic (fixed-width IPA derivatives)**: better than IPAexGothic
   because they keep half-width/full-width cell behavior; however only Ume and IPAMona were verified here against
   MS Gothic's 0.5 em/1.0 em advances and the engine's `VALIDFONTCHECKER` points, and Valve's Proton chose Ume.
4. **In-game font switch as a diagnostic**: in `CONFIG2` (ADV設定) the selectable list comes from `SELFONT`
   (installed families that pass `VALIDFONTCHECKER`, proportional included because `USEPROPORTIONALFONT=1`).
   After the fix the list should include both `ＭＳ ゴシック`/`MS Gothic` (Ume-backed, fixed-pitch) and
   `Ume Gothic`/`IPAex Gothic`/Hiragino etc. Choosing `ＭＳ ゴシック` mirrors the Windows/EN-patch default; choosing
   `メイリオ`/`MS UI Gothic` tests the proportional calibration path.

### 5.3 Config keys and toggles worth testing

| Key / file | Where | Relevance |
|---|---|---|
| `HKCU\Software\Wine\Fonts\Replacements` | `user.reg` | the main fix; both English and full-width names, metric-compatible fixed-pitch targets |
| `FONT`, `USEPROPORTIONALFONT`, `VALIDFONTCHECKER`, `RUBYSHIFTMODE`, `BLANKEXTENTMODE`, `SCREENX/SCREENY` | `SYS4INI.BIN` trailer (not to be edited casually; informational) | `FONT=ＭＳ 明朝` is only a seed; `USEPROPORTIONALFONT=1` keeps proportional fonts in SELFONT; `VALIDFONTCHECKER` filters families; `SCREENX/Y=1024×576` is the logical canvas |
| `message:Font` / in-game face choice | stored in `SAVE.DAT` shared profile (clean JP default `メイリオ`; EN patch settles on `ＭＳ ゴシック`) | `SAVE.DAT` must be regenerated or the face re-picked after font changes |
| `[message] UseAntiFont`, `AntiFontLevel`, `MessageSpeed`, `MesWinAlpha`, `RubyShiftMode` | `%LOCALAPPDATA%\Eushully\神採りアルケミーマイスター\SYS4REG.INI` | `UseAntiFont` (bound only when `ENABLEANTIFONT=1`; Kamidori sets it) toggles grayscale GGO_GRAY4 vs aliased GGO_BITMAP — try 0 vs 1 if glyph weight/shimmer looks wrong; `AntiFontLevel` is bound by SYS4433 (written 0); `MessageSpeed` (ms per glyph, default 5) and `MesWinAlpha` (0..16, default 8) do not change layout; `RubyShiftMode` is read but never written by Kamidori |
| `[display] VirtualFullScreenType`, `ScreenMode`, virtual desktop size | `SYS4REG.INI`, `HKCU\Software\Wine\Explorer\Desktops` | local README notes the game window chose 1280×720 even with a 640×480 virtual desktop; for clean visual comparison set the desktop to 1280×720 or disable it. aumays' blog shows fullscreen software scaling vs 1024×576 resolution changes text crispness/size impression, not the layout bounds |
| `SYS4REG.INI` `Font=` (JP 1.0x community tweak `Font=ＭＳ UI Gothic`) | reported by Stage1st/PTT for JP/Chinese-locale Windows | OpenMaid's Kamidori analysis finds the face in `SAVE.DAT` and no font key among SYS4REG's bound keys; do not rely on this key for 2.00 EN, but check the file if it appears after a run |
| Wine `winetricks` verbs | — | avoid `fakejapanese` (Source Han Sans, proportional); `fakejapanese_ipamona` only if using IPAMona |

### 5.4 Acceptance checks for the overflow issue

- Opening narration pages (especially the long page 2 narration that is three rows in Meiryo bold 22 px per
  OpenMaid Gate 11, and is laid out as two hand-wrapped lines of 61 half-width chars in the EN patch) stay inside
  the text box and wrap at the same points as on a real Windows MS Gothic installation.
- `WINEDEBUG=+font` shows `mapping Ume Gothic to ＭＳ ゴシック` (target first, requested name second) and
  CreateFont requests for `ＭＳ ゴシック` at height −22 / width −11 / weight 700 resolve to the Ume-backed family,
  not Arial Unicode/Hiragino/IPAex.
- Menu labels, `CONFIG2` (ADV設定) values, name plates, furigana and battle/status text render without tofu and
  without truncated right edges (Windows 10 thread showed garbled/appended characters when fonts were missing).
- No crash after repeated New Game, menu, config, save and load actions (the historically failing actions).
- Screenshot comparison against a Windows reference remains an open question (Section 6).

### 5.5 What not to do

- Do not rely on `Software\Wine\Fonts\External Fonts` (old legacy `patch_fonts.py`): Wine 12's font code does
  not read it for family replacement (confirmed in local README and `dlls/win32u/font.c`).
- Do not map `MS Gothic`/`ＭＳ ゴシック` to IPAexGothic, IPAPGothic, Source Han Sans, Noto Sans JP, Meiryo or
  VL Gothic. OpenMaid's port docs are explicit that proportional stand-ins break fixed-column scripts outside
  aspect mode and that even in aspect mode calibration depends on the MS Gothic reference; the EN patch was
  hand-wrapped for MS Gothic's half cells.
- Do not add only English keys: `ＭＳ ゴシック` is the exact face the EN patch chooses, and Wine does not
  normalize names.
- Do not assume `winetricks fakejapanese` (2026) installs Takao fonts — it installs Source Han Sans now.
- Do not add `FontLink\SystemLink` entries named `ＭＳ 明朝`/`ＭＳ ゴシック` (the Korean Madou Koukaku report
  traces font overlap to customized SystemLink entries; fixing via `Replacements` is the supported path).

### 5.6 If the new-game/menu crash persists once fonts are fixed

1. Confirm the four key faces resolve (`ＭＳ ゴシック`, `ＭＳ 明朝`, `MS UI Gothic`, `メイリオ`) via `+font`;
   repeat with a fresh `SAVE.DAT` and no `$$AGE.TMP`.
2. Keep launcher locale `ja_JP.UTF-8` and prefix ACP/OEMCP 932 (already in `run-game.sh`/`patch_prefix.py`).
3. Try disabling media plugins involved in the menu path: WineHQ's JP test needed `winegstreamer` disabled to
   reach the main menu; our build uses in-tree winedmo/ffmpeg, so try `WINEDLLOVERRIDES="winegstreamer=d"` or
   similar and compare; install LAV filters only if video playback on menus/intro is implicated (AppDB/Lutris).
4. Keep prefix Windows version at Windows 10 (current) or try Windows 7 if a regression appears; the old
   XP→7 `c0000005` note is not corroborated by any community source found.
5. Capture the actual faulting module/exception with `WINEDEBUG=+seh` (or local e2e crash hook) before blaming
   fonts again; if it is a real access violation in `age.exe`/`agerc.dll`, the Next step is RE-level comparison
   against a working Windows/Wine run.

---

## 6. Open questions / things we could ask the community

- Does anyone have a Windows 7/10 screenshot of the **EN-patched** Kamidori opening pages with genuine MS Gothic
  at 22 px bold that we can diff against (box bounds, line breaks, glyph size)? OpenMaid has pixel-geometry
  measurements for pages 26/37/55/56 under Windows GDI, but not a public image set from the EN patch.
- Has anyone on Wine 10/11/12 reproduced the EN patch's ADV overflow with IPAexGothic and
  confirmed Ume Gothic/IPAMonaGothic fixes it? No such report was found; a data point from a Steam Deck/Lutris
  user would confirm the mechanism end-to-end.
- On macOS Wine with `--without-fontconfig`, which exact face does Wine pick for an unmapped `ＭＳ ゴシック` and
  `メイリオ` (Arial Unicode MS vs Hiragino vs IPAexGothic)? A `+font` trace after the fix would also show whether
  `CHECKCONFIG` accepts `ＭＳ ゴシック` as expected.
- Does Ume Gothic's bold rendering (Wine synthetic bold +1 px advance) reproduce Windows GDI's simulated bold at
  22 px closely enough that hand-wrapped lines keep the same break points? (OpenMaid measured MS Gothic's Windows
  GDI advances; we have not compared Ume's Wine fake-bold advances to native GDI.)
- Does the EN `agerc.dll`'s dialog/menu rendering need anything beyond `MS UI Gothic`→Ume UI Gothic? Its Win32
  dialogs rely on Wine's Tahoma→SystemLink chain and English resource strings; a quick visual pass after the
  change is advised.
- What exactly was the original legacy `Exception c0000005` stack? If any log from the old runs
  survives, it would distinguish font-missing crash from Windows-version/D3D/other crash.
- Are there any community font patches for the EN patch specifically (e.g., a re-wrapped script/BIN or a
  bundled font such as the Spanish patch's `VL-Gothic-Regular-Eushully.ttf`)? None was found in English.

---

## 7. Search log and limits

### 7.1 Queries used (web search, English / Japanese / Chinese)

- `Kamidori Alchemy Meister Wine fonts text box overflow`; `Kamidori Alchemy Meister Linux Wine guide Japanese fonts`;
  `Kamidori Alchemy Meister crash new game Wine Exception c0000005`; `Kamidori Alchemy Meister Fuwanovel English patch fonts MS Gothic`;
  `Kamidori Alchemy Meister Proton Steam Deck Linux crash font`; `Kamidori Alchemy Meister mac compatibility fonts`;
  `reddit Kamidori Alchemy Meister linux wine font issue`; `"ARCGameEngine stopped working" Kamidori new game fonts`;
  `"Kamidori" "access violation" OR "c0000005" OR "exception" new game font`; `"Kamidori" winetricks fakejapanese_ipamona OR "Ume Gothic" OR "IPAMonaGothic" wine`;
  `"Kamidori" "Steam Deck" OR "wine-ge" OR "GE-Proton" lutris font`; `"Kamidori" Wine 10 OR "Wine 11" OR Bottles OR Whisky macOS apple silicon 2025 2026`;
  `lutris.net Kamidori Alchemy Meister installer script`; `"Failing to get past main menu in Kamidori" winehq forum`;
  `"Kamidori" wine bug 44586 animation crash gstreamer`; `"Kami_Textfix" OR "Kamidori" "text fix" seiha patch font`;
  `site:reddit.com Kamidori Alchemy Meister wine OR linux OR mac font crash`; `codeweavers.com compatibility Kamidori Alchemy Meister`;
  `"Kamidori" "MS UI Gothic" OR "MS Gothic" English patch readme crash font`; `Kamidori Alchemy Meister "font" text cut off OR overflowing OR "too big" settings`;
  `forums.fuwanovel.net Kamidori Linux Wine fonts msgothic crash new game fixed`; `"Bug 34413" winehq Eushully`;
  `winehq bug "ＭＳ ゴシック" "ＭＳ 明朝" font replacement Eushully`; `wine "Replacements" full-width Japanese font name "ＭＳ ゴシック" works enumeration alias wine 9 OR wine 10 OR wine 11`;
  `"SYS4REG.INI" "Font=" Eushully 神採り フォント 変更`; `wine "Replacements" ...`
- Japanese: `神採りアルケミーマイスター Wine フォント 文字化け`; `神採りアルケミーマイスター Wine 落ちる 新規ゲーム`;
  `"神採りアルケミーマイスター" フォント はみ出る OR 文字化け OR 落ちる`; `"神採りアルケミーマイスター" SYS4REG.INI Font`;
  `Eushully Wine fakejapanese MS Gothic 文字化け フォント 置換`; `"神採りアルケミーマイスター" "c0000005" OR "アクセス違反" OR "例外"`;
  `"神採り" Wine 動かす フォント エウシュリー Linux`; `エウシュリー Wine フォント ない 設定 落ちる MS ゴシック メイリオ`;
  `神採りアルケミーマイスター 新規ゲーム 落ちる フォント 変更 解決`; `"神採りアルケミーマイスター" 体験版 Wine フォント`;
  `"神採りアルケミーマイスター" 文字 重なる OR はみ出る OR 表示崩れ フォント Windows10`;
  `"神採りアルケミーマイスター" "フォント" 不具合 OR エラー OR フリーズ 公式 サポート`; `"神採りアルケミーマイスター" "MS UI Gothic" に変更 クラッシュ 回避`;
  `Eushully "ＭＳ ゴシック" Wine フォント 置換 名前 全角 フルネーム`; `梅ゴシック Ume Gothic MS Gothic 互換 等幅 ライセンス`;
  `IPAMonaGothic MS Gothic metric compatible IPAGothic 等幅 違い`; `Migu 1M 等幅 IPAMonaGothic ベース MS Gothic 互換`;
  `Takao fonts TakaoGothic MS Gothic 互換 等幅 ライセンス launchpad takao-fonts`; `"MS UI Gothic" 日本語名 "ＭＳ UIゴシック" OR "ＭＳ ＵＩゴシック" フォント名`;
  `umefont_670.tar.xz ume-tgo4.ttf ...`; `Proton fonts ume ... github`
- Chinese: `神採りアルケミーマイスター 字体补丁` (via search results `2dfmax.top`, `2dfan.com`, `hgame5.cc`), `神採りアルケミーマイスター 讨论帖` (Stage1st).

### 7.2 Pages fetched/verified vs blocked

- Verified directly: OpenMaidEngine repo (shallow clone, docs grepped), OpenMaid opcode pages `0x2db`, `0x1a5`,
  `0x1c1`, `0x2dd`, `CHECKCONFIG`/`INITCONFIG`/`SELFONT` script pages; Wine 12 source `dlls/win32u/font.c` and
  `freetype.c`; local prefix `user.reg`, `system.reg`, `SYS4INI.BIN`, font files; Debian Ume font archive; IPAMona
  archive; Proton raw `PROTON_NOTE.md`, name-table patches, GitHub commit API; Fuwanovel threads 11197, 11654,
  13565 (live `.moe` pages); WineHQ bugs 34414/34413/55132/44586/13829 via Wayback/list archives/pipermail;
  WineHQ AppDB entries and tests via Wayback captures; winetricks script (saved tool output) and issue #425;
  ArchWiki metric-compatible fonts; Madeira/FineWine docs; tsukasa-art blog; azelpg; Qiita; Ubuntu Japanese forum;
  Stage1st, PTT, 2dfmax, SSTm, Korean blog via search snippets.
- Blocked or limited: `appdb.winehq.org`, `bugs.winehq.org`, `wiki.winehq.org` direct fetch return Anubis bot
  protection pages (used Wayback Machine snapshots and search snippets instead); `forum.winehq.org` returned 403
  (used search snippets only); `forums.lutris.net` renders via JS (Wayback capture is a loader; content came from
  search snippets); `osdn.net` DNS did not resolve from this network (used Debian mirror for UmeFont 670);
  Reddit pages were only visible through search snippets; `forums.fuwanovel.net` is Cloudflare-protected/redirects
  to `.moe` which worked; pasted images/screenshots in old threads (prnt.sc, imgur, pastebin logs) were not
  retrievable/needed.
- Local verification of fonts was done outside the repo in temporary directories, which were deleted; no files
  outside `investigation/research/` were created or modified by this work.

### 7.3 Not found / false positives

- No public report specifically quoting `Exception c0000005` for Kamidori (Wine or Windows); no source confirming
  the old legacy note's XP→Win7 attribution.
- No Steam app / ProtonDB page / official Lutris installer for Kamidori (Lutris
  page has no installer).
- No open-source font-size, text-box or script/BIN patch for Kamidori's EN text overflow; no open-source fix
  specific to the EN patch's `agerc.dll` or root-loose `$n$*.BIN` files affecting fonts.
- `bgm.tv/subject/topic/27973` ("文字溢出窗口了" text-overflow crash) is about the doujin NScripter game
  **死埋葬** (F.T.W., 2014), not Kamidori or AGE — excluded as a false positive.
- Several scraped blogspot/weebly "save editor"/"FAQ" pages reproduce Fuwanovel/pastebin content without
  attribution; treated as copies, not independent evidence.
- The `yisonPylkita/kamadori` GitHub repo returned by many searches is the legacy macOS playbook matching
  this repo's README, not an independent third-party report.
