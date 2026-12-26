# Locale / UTF-8 gist verification for kamadori on macOS + local Wine 12

Researched and verified locally: 2026-12-26.
Gist: <https://gist.github.com/cfillion/4394c3b8cd051fb45721187053e92296>
("Solution for locale and character encoding issues in Japanese games on Steam Deck",
revision `12c9ce1a0011be2e410d9225e724dbc152ec183a`, 49 revisions, last active 2026-11-21).
Host: macOS 27.3.1 (26C91), arm64, `en_PL` system locale / `en-GB` preferred language.
Wine: local `wine-12.0-rc3` build (`.local/wine-12`, source `third_party/wine` at
`c8cb72863a2413b76c292ed9f2bd79cfcd1ecb32`), x86_64 + WoW64 under Rosetta 2.

---

## 1. Verdict (TL;DR)

**The gist describes a SteamOS/Proton/glibc problem that does not apply to our macOS + local
Wine 12 setup. No functional change is needed in `wine-local/run-game.sh`, `wine-local/verify.sh`,
`investigation/e2e/e2e.py`, or the prefix configuration.** Our env (`LC_ALL=ja_JP.UTF-8`,
`LANG=ja_JP.UTF-8`, `LC_MESSAGES=ja_JP.UTF-8`) is the correct and sufficient mechanism here.

| Gist item | On our macOS + Wine 12 setup | Evidence |
|---|---|---|
| Problem 1: non-ASCII filenames inaccessible because effective locale falls back to `C` (ASCII) | **Does not reproduce as described.** macOS ships `ja_JP.UTF-8` (and `UTF-8` is the canonical suffix). Wine 12 on `__APPLE__` compiles out the `unix_cp` charset mapping and keeps Unix↔UTF-16 path conversion at UTF-8 even under `LC_ALL=C`/unset, so wide (`W`) file APIs handle Japanese filenames in every locale tested. Only ANSI (`A`) APIs fail when ACP is not 932 (garbage/codepage mismatch, same root as Problem 2). | §3, §5 |
| Problem 2: Windows ANSI codepage must be SHIFT-JIS (932) | **Applies, and is already solved.** Wine derives `system_lcid` from `LC_CTYPE`/`LC_ALL`/`LANG` → `ja-JP` → `GetACP()=GetOEMCP()=932`, LCID `0x0411`. With `ja_JP.UTF-8` present, no workaround is needed. | §4, §5 |
| Problem 3: `ja_JP.UTF-8` missing so `LANG=ja_JP.UTF-8` breaks Unix charset | **Does not apply.** `locale -a` lists `ja_JP.UTF-8` (83 `.UTF-8` locales out of 288); `LC_ALL=ja_JP.UTF-8 locale charmap` → `UTF-8`. | §3 |
| Complete solution: glibc `LOCPATH` + `localedef` locale archive + `~/locales/run.sh` | **Unnecessary and not applicable.** macOS libc is not glibc; there is no glibc locale archive, Darwin ignores `LOCPATH`, and `/usr/bin/localedef` is BSD localedef (no `-f UTF-8 -i ja_JP` glibc syntax). The gist's `run.sh` also relies on bash `${@@Q}` (bash ≥ 4.4; macOS `/bin/bash` is 3.2.57). | §3 |
| `HOST_LC_ALL=ja_JP.UTF-8` | **Proton-specific, no effect on local Wine.** Proton's `init_wine()` copies `HOST_LC_ALL` to `LC_ALL` because Steam forces `LC_ALL=C`; Wine itself never reads `HOST_LC_ALL`. We invoke `wine` directly, so setting `LC_ALL` directly is equivalent. | §2, §4 |
| `PROTON_LOG=1 WINEDEBUG=+file,+nls,+msgbox` | `PROTON_LOG` is Proton-only; the three `WINEDEBUG` channels exist in Wine 12 (`file`, `nls`, `msgbox`) and are useful, verbose debugging aids (`+file` ≈ 4k trace lines for a trivial console PE). | §4, §6 |

**One real gotcha discovered:** macOS uses the `UTF-8` spelling. `ja_JP.utf8`, `en_US.utf8`
(the gist's spelling) and `ja_JP.utf-8` behave differently; `ja_JP.utf8`/`en_US.utf8` are not
installed, and an unknown or misspelled locale makes macOS silently fall back to
`C`/`US-ASCII` with exit code 0 (no warning). Keep the exact `ja_JP.UTF-8` strings in our
scripts and document that.

---

## 2. What the gist says

### Problem 1 — non-ASCII filenames inaccessible

SteamOS 3 (pre-3.5) generated only one locale, `en_US.utf8`, in `/etc/locale.gen`, while
`/etc/locale.conf` set `LANG=en_US.UTF-8`. Because the names do not match, programs get the
effective locale `C`, the character set is limited to ASCII, and filenames with non-ASCII
characters cannot be accessed.

Simple fix: Steam launch option `LANG=en_US.utf8 %command%`; desktop-wide:
`~/.config/plasma-workspace/env/utf8.sh` containing `export LANG=en_US.utf8` (then restart
desktop mode).

### Problem 2 — mojibake / question marks / VN script compile errors

The Windows ANSI codepage must be SHIFT-JIS. Wine uses the system locale (`LANG`) or
`LC_ALL` to choose the ANSI codepage (the Locale Emulator equivalent). SteamOS 3 lacks
`ja_JP.UTF-8`; Steam may also override `LC_ALL` (Proton comment in source: Steam sets
`LC_ALL=C` "to help some games", and `HOST_LC_ALL` lets Proton restore the real value), so
set `HOST_LC_ALL=ja_JP.UTF-8 %command%` to make Proton set `LC_ALL`.

### Problem 3 — the two simple fixes conflict

Requesting `ja_JP.UTF-8` on a system that does not provide it makes the effective Unix
locale fall back to `C` (ASCII) again, so `LANG=en_US.utf8` (ASCII-safe Unix charset, wrong
Windows codepage) and `LANG`/`LC_ALL=ja_JP.UTF-8` (Japanese Windows codepage, broken Unix
charset) were mutually exclusive.

### Complete solution

Provide a `ja_JP.UTF-8` glibc locale archive without root or unlocking the read-only
SteamOS partition, and point glibc at it via `LOCPATH`:

1. Extract `steam-deck-jp-locale-utf8.tar.zst` into `/home/deck` (creates `~/locales/`
   with compiled locale data and `run.sh`). Archive not downloaded here — not applicable.
2. Ensure `/home/deck/locales/run.sh` is executable.
3. Launch option: `LANG=ja_JP.UTF-8 ~/locales/run.sh %command%`.

Alternative manual steps (on Arch Linux): uncomment `ja_JP.UTF-8` in `/etc/locale.gen`,
`sudo locale-gen`, then
`mkdir locales; export LOCPATH="$HOME/locales"; localedef -f UTF-8 -i ja_JP "$LOCPATH/ja_JP.UTF-8"`,
transfer `locales/` to the Deck, and create `run.sh`:

```sh
#!/bin/bash
newlocpath=$(dirname "$(realpath "$0")")
script='
  BEGIN { FS=OFS=" '"'--'"' " }
  NF > 1 { for(i = 1; i < NF; ++i) printf "%s", $i OFS; }
  { print "env LOCPATH='"'"'" newlocpath "'"'"' " $NF }
'
command="$(awk -v newlocpath="$newlocpath" "$script" <<< "${@@Q}")"
eval "$command"
```

`chmod +x ~/locales/run.sh`, same `LANG=ja_JP.UTF-8 ~/locales/run.sh %command%` launch
option. The script rewrites Steam's expanded command line (which contains `--`-separated
key/value pairs) by appending `env LOCPATH=<dir>` in front of the real executable.

### Edge cases, caveats and comments on the gist

- **Scope:** script is for launching games through Steam/Proton; does not work outside Steam
  or if the archive was extracted flat, `run.sh` lost `+x`, the path in the launch options
  is wrong, or Proton is not enabled for the title.
- **"Doesn't work" reports:** one early commenter's failure turned out to be unrelated game
  compatibility (Monster Hunter Frontier Z missing `d3dx9` fixed with ProtonTricks), not the
  locale script.
- **Other languages:** same manual recipe works for other locales (`zh_CN.utf8`,
  `fr_FR.UTF-8` with `sudo locale-gen` + `HOST_LC_ALL`).
- **SteamOS 3.5+ update:** commenters (Jul 2023, Oct 2023, Feb 2024) and the author confirm
  SteamOS 3.5 ships multiple locales in `/etc/locale.gen`; the linked ValveSoftware/SteamOS#794
  comment (1572524252) lists `ja_JP.utf8` among them, with the `UTF-8` suffix used from 3.5
  onwards (glibc normalizes `UTF-8`/`utf8`). The author states the gist's Problem 1 "only
  applies to SteamOS prior to 3.5"; on 3.5+ the workaround is obsolete and setting the
  locale directly suffices.
- **Debugging tip in the gist:** `PROTON_LOG=1 WINEDEBUG=+file,+nls,+msgbox %command%`
  writes `steam-GAMEID.log` in the home directory, tracing file accesses, locale/charset
  conversions and message-box contents.
- **Wine source links:** the gist points to wine commit `120ca2ff52d1` lines 804–805 and
  715–719, which are the start of `init_locale()`'s `setlocale(LC_ALL, "")` and
  `unix_to_win_locale()`'s `C`/`LC_ALL` fallback. Those functions still exist, renamed/moved
  in Wine 12 (`dlls/ntdll/unix/env.c:639-712` and `:729-821`; see §4).

---

## 3. This Mac's locale environment (verified)

```
$ sw_vers
ProductName:    macOS
ProductVersion: 27.3.1
BuildVersion:   26C91

$ locale -a | wc -l                     -> 288
$ locale -a | grep -c '\.UTF-8$'        -> 83
$ locale -a | grep -c '\.utf8$'         -> 0
$ locale -a | grep -i '^ja' | sort
ja_JP
ja_JP.eucJP
ja_JP.SJIS
ja_JP.UTF-8
$ locale -a | grep -i '^C\|POSIX\|en_US'
C
POSIX
en_US
en_US.UTF-8
C.UTF-8
```

`ja_JP.UTF-8` is a built-in macOS locale. Charmap behavior:

| Invocation | `locale charmap` | Notes |
|---|---|---|
| `LC_ALL=ja_JP.UTF-8 locale charmap` | `UTF-8` | rc 0 |
| `LC_ALL= LANG=ja_JP.UTF-8 locale charmap` (LC_ALL unset) | `UTF-8` | rc 0 |
| `LC_ALL=C` / `LC_ALL=POSIX` | `US-ASCII` | rc 0 |
| `LC_ALL=xx_YY.UTF-8` (unavailable) | `US-ASCII` | rc 0, **no stderr warning**; `locale` then reports `LC_ALL="C"`, all categories `C` |
| `LC_ALL=en_US.UTF-8` | `UTF-8` | rc 0 |
| `LC_ALL=en_US.utf8` (gist spelling) | `US-ASCII` | rc 0; locale not installed |
| `LC_ALL=ja_JP.utf8` | `US-ASCII` | rc 0; locale not installed |
| `LC_ALL=ja_JP.utf-8` | `utf-8` | rc 0; `setlocale()` accepts it with codeset `"utf-8"` (not our spelling) |
| env unset (`-u LC_ALL -u LANG -u LC_MESSAGES`) | `US-ASCII` | rc 0; `setlocale(LC_ALL,"")` = `C` |

Small C probe (`setlocale(LC_ALL, "")` + `nl_langinfo(CODESET)`):

```
ja_JP.UTF-8   -> setlocale=ja_JP.UTF-8  codeset=UTF-8
xx_YY.UTF-8   -> setlocale=(null)       codeset=US-ASCII
C             -> setlocale=C            codeset=US-ASCII
unset         -> setlocale=C            codeset=US-ASCII
```

So on macOS the failure mode is silent: an unavailable locale does not print an error and
`locale charmap` exits 0 with `US-ASCII`.

### glibc `LOCPATH` / locale archive do not apply on Darwin

- macOS locale data lives in `/usr/share/locale` and is implemented by Apple's Libc, not
  glibc; there is no `locale-archive` and no `LOCPATH` lookup. Verified:
  `LOCPATH=/tmp/empty_locdir LC_ALL=ja_JP.UTF-8 locale charmap` → `UTF-8`, and
  `locale -a | wc -l` stays 288 (bogus `LOCPATH` ignored, no error).
- `/usr/bin/localedef` exists but is the BSD tool: usage
  `localedef [options] localename`, `-i locsrc` = source file, `-f charmap` = charmap file;
  the gist's glibc invocation `localedef -f UTF-8 -i ja_JP "$LOCPATH/ja_JP.UTF-8"` does not
  map to it.
- `/bin/bash` is 3.2.57; the gist's `run.sh` uses `${@@Q}` (bash ≥ 4.4).
- All three of our launch paths already export the right env:
  - `wine-local/run-game.sh:81-83`: `LC_ALL=ja_JP.UTF-8`, `LANG=ja_JP.UTF-8`,
    `LC_MESSAGES=ja_JP.UTF-8` (unconditional exports, independent of caller shell / GUI
    launch environment).
  - `wine-local/verify.sh:11-13`: same three exports.
  - `investigation/e2e/e2e.py:186-196` (`base_env()`): same three values in every subprocess env.
- Note the interactive shell on this Mac has `LANG=en_US.UTF-8 LC_ALL=en_US.UTF-8`; a manual
  `wine age.exe` without overrides would therefore run as en-US (see §5).

---

## 4. How Wine 12 maps the Unix environment to Windows locale/codepage

Source: `third_party/wine/dlls/ntdll/unix/env.c` (commit `c8cb728`, wine-12.0-rc3).

1. **`init_environment()`** (`env.c:827-839`) runs `init_unix_codepage()` then
   `init_locale()` early in every Wine process.

2. **`init_unix_codepage()` on `__APPLE__`** (`env.c:202-211`) only loads the NFC
   normalization table (`normnfc.nls`) for Apple's NFD filesystem. `unix_cp` stays at its
   static default `{ CP_UTF8, ... }` (`env.c:93`). The charset map that maps the libc
   codeset name to a Windows codepage (`env.c:217-320`; e.g. glibc's C-locale
   `ANSI_X3.4-1968` → `20127` ASCII) is compiled out on macOS. Consequently Wine's
   Unix-path ↔ UTF-16 conversion (`ntdll_umbstowcs`/`ntdll_wcstoumbs`,
   `env.c:375-435`) is always UTF-8 on macOS, regardless of `LANG`/`LC_ALL`.

3. **`init_locale()`** (`env.c:729-821`):
   - `setlocale(LC_ALL, "")` (line 736).
   - `system_locale` ← `unix_to_win_locale(setlocale(LC_CTYPE, NULL))` (line 737);
     `user_locale` ← `setlocale(LC_MESSAGES, NULL)` (line 738).
   - **`unix_to_win_locale()`** (`env.c:639-712`, the gist's lines 715-719): if the input is
     empty or `"C"`, retries `getenv("LC_ALL")`; if that is empty too, returns FALSE. Strips
     `.charset` and `@modifier`, converts `_` to `-` (`ja_JP.UTF-8` → `ja-JP`); `"C"`/
     `"POSIX"` → `"en-US"`.
   - **`__APPLE__` fallback** (`env.c:740-794`): if `system_locale` is still empty, uses
     CoreFoundation `CFLocaleCopyCurrent()` (macOS system locale); if `user_locale` is empty,
     uses the first `CFLocaleCopyPreferredLanguages()` entry.
   - **`locale.nls` lookup** (`env.c:796-818`): `system_locale` is matched against
     `locale.nls`, iteratively stripping the last `-component` on failure;
     `system_lcid = locale->idefaultlanguage`; fallback is `en-US` (`0x0409`) if nothing
     matches. `user_lcid` falls back to `system_lcid`.
   - `setlocale(LC_NUMERIC, "C")` (line 820).

4. **LCID → PEB codepage tables:** `NtInitializeNlsFiles()` (`env.c:2303-2330`) hands
   `system_lcid` to `RtlGetLocaleFileMappingAddress()` (`dlls/ntdll/locale.c:613-633`);
   `locale_init()` (`dlls/ntdll/locale.c:290-390`) reads the locale's default ANSI/OEM
   codepages and sets `PEB->AnsiCodePageData` / `PEB->OemCodePageData`.

5. **`GetACP()` / `GetOEMCP()`:** `kernelbase/locale.c:1978-2075 init_locale()` initializes
   `ansi_cpinfo`/`oem_cpinfo` from the PEB tables; `GetACP()`
   (`kernelbase/locale.c:5590-5593`) returns `ansi_cpinfo.CodePage`, `GetOEMCP()`
   (`kernelbase/locale.c:6197-6200`) returns `oem_cpinfo.CodePage`. For `ja-JP` these are
   932/932; for `en-US` 1252/437.

6. **The prefix registry follows the environment, not vice versa.** The same
   `kernelbase/locale.c:1978-2075 init_locale()` compares
   `HKCU\Control Panel\International\LocaleName` with the locale derived from the
   environment and, when different, rewrites `[Control Panel\International]` and
   `HKLM\...\Nls\Codepage` `ACP`/`OEMCP`/`MACCP` (serialized in `system.reg` as
   `[System\ControlSet001\Control\Nls\Codepage]`). Observed with `WINEDEBUG=+nls`:
   `trace:nls:init_locale updating registry, locale changed L"ja-JP" -> L"en-US"` and the
   reverse. This matches the earlier note in `wine-local/README.md:322-328`: patching
   `ACP=932` in `system.reg` does not survive a launch with a non-Japanese environment.
   The `[Software\Wine\AppDefaults\age.exe\Locales]` and `...\International` keys kept by
   `patch_prefix.py` have no reader in the Wine 12 tree (`AppDefaults` is read only for
   DllOverrides, version, drivers, Explorer, etc.); they are harmless legacy
   leftovers. `AppDefaults` is not how locale is selected.

7. **Environment pass-through:** `get_initial_environment()` (`env.c:872-911`) copies
   `LC_ALL`/`LANG`/`LC_MESSAGES` into the Windows environment block unchanged (only
   `PATH`, `PWD`, `HOME`, `TEMP`, `TMP`, `TMPDIR`, `XDG_*` get a `WINE_HOST_` prefix,
   `env.c:333-342`). `HOST_LC_ALL` is not referenced anywhere in Wine.

8. **Debug channels:** `file` (`dlls/ntdll/unix/file.c:129`, `dlls/kernelbase/file.c`), `nls`
   (`dlls/ntdll/locale.c:33`, `dlls/kernelbase/locale.c:40`, `dlls/kernel32/locale.c`),
   `msgbox` (`WINE_DECLARE_DEBUG_CHANNEL(msgbox)` in `dlls/user32/msgbox.c:35`). All three
   exist in Wine 12.

---

## 5. Runtime verification on our build

Test program: `localeprobe.exe` (PE32 console, `i686-w64-mingw32-gcc -O2 -static`, built in a
temp dir), which prints `GetACP`, `GetOEMCP`, `GetSystemDefaultLCID`, `GetUserDefaultLCID`,
`GetThreadLocale`, `GetSystemDefaultLocaleName`, `GetUserDefaultLocaleName`, then:

- creates `テスト_日本語.txt` via `CreateFileW`, writes CP932 bytes `93 fa 96 7b 8c ea 0a`
  (日本語 + `\n`), reopens and reads it back;
- creates directory `神採りアルケミーマイスター`, subdirectory `SAVE`, and file
  `SAVE\セーブ_日本語.dat` via `CreateDirectoryW`/`CreateFileW`;
- opens a host-created `unix_日本語.txt` via `CreateFileW` and reads it;
- converts `ansi_日本語.txt` with `WideCharToMultiByte(CP_ACP)` and creates it via
  `CreateFileA`, then checks `GetFileAttributesW` on the same name;
- calls `GetFileAttributesW` on a nonexistent Japanese name and `FindFirstFileW(L"*")`.

### 5.1 Our real prefix `.wine-kamadori` with the scripts' env

Env: `LC_ALL=ja_JP.UTF-8 LANG=ja_JP.UTF-8 LC_MESSAGES=ja_JP.UTF-8
WINEDLLOVERRIDES="mscoree,mshtml=;wow64cpu=n" WINEDEBUG=-all`, cwd
`.wine-kamadori/drive_c/users/Public/locale-probe`, host pre-created
`unix_日本語.txt` (`from-unix\n`).

```
acp=932 oemcp=932 sys_lcid=0x0411 user_lcid=0x0411 thread_lcid=0x0411
sys_locale=ja-JP
user_locale=ja-JP
create_w_jpname=ok gle=0
readback_w=ok bytes[7]=93fa967b8cea0a
mkdir_w_savedir=1/0 mkdir_save=1/0
create_w_savefile=ok gle=0
open_w_unix_created=ok gle=0
unix_created_bytes[10]=66726f6d2d756e69780a
ansi_name_bytes[15]=616e73695f93fa967b8cea2e747874
create_a_jpname=ok gle=0
attr_w_after_create_a=exists
attr_w_missing=ffffffff gle=2
find_w_entries=5 nonascii=4
```

Host-side listing after the run:

```
神採りアルケミーマイスター/SAVE/セーブ_日本語.dat
テスト_日本語.txt             (bytes 93fa967b8cea0a = CP932 "日本語\n")
ansi_日本語.txt               (bytes "ansi-data\n")
unix_日本語.txt               (bytes "from-unix\n")
```

So with our env: ACP/OEMCP 932, LCID 0x0411, Shift-JIS ANSI bytes
(`61 6e 73 69 5f 93 fa 96 7b 8c ea 2e 74 78 74` = `ansi_日本語.txt`) round-trip, Windows
creates the exact Japanese save path on the host filesystem, Windows reads Unix-created
Japanese files, and `FindFirstFileW` lists 4 non-ASCII entries. After the run
`.wine-kamadori/user.reg` still has `Locale=00000411`, `LocaleName=ja-JP`, `ACP=932`,
`OEMCP=932`; the probe directory was removed and no Wine processes were left running.

### 5.2 Fresh temp prefix, environment matrix

A throwaway prefix under `$TMPDIR` (created with `wineboot -u` and
`WINEDLLOVERRIDES="mscoree,mshtml="`, deleted afterwards; note `wow64cpu=n` needs the
patched DLL to be present before prefix init, otherwise the 32-bit side is incomplete —
irrelevant to `.wine-kamadori`, which `configure-prefix.sh` sets up in the right order).

| Environment for `wine localeprobe.exe` | ACP/OEMCP | LCID / locale | `CreateFileW` JP name + host file | Host-created `unix_日本語.txt` opened with `CreateFileW` | `CreateFileA` with JP name | Registry after run (`user.reg` / `system.reg`) |
|---|---|---|---|---|---|---|
| unset (`LC_ALL`/`LANG`/`LC_MESSAGES` removed) | 1252 / 437 | 0x0409 en-US | ok | ok | **fail** gle=123, name became `ansi_???.txt` | 0409 en-US; ACP 1252 / OEMCP 437 / MACCP 10000 |
| `LC_ALL=LANG=LC_MESSAGES=C` | 1252 / 437 | 0x0409 en-US | ok | ok | fail 123 | 0409 en-US; 1252 / 437 / 10000 |
| `LC_ALL=LANG=C.UTF-8` | 1252 / 437 | 0x0409 en-US | ok | ok | fail 123 | 0409 en-US; 1252 / 437 / 10000 |
| `LC_ALL=LANG=ja_JP.utf8` (unavailable on macOS) | 932 / 932 | 0x0411 ja-JP | ok | ok | ok | 0411 ja-JP; 932 / 932 / 10001 |
| `LC_ALL=LANG=xx_YY.UTF-8` (invalid) | 1252 / 437 | 0x0409 en-US | ok | ok | fail 123 | 0409 en-US; 1252 / 437 / 10000 |
| `LANG=ja_JP.utf8` only | 1252 / 437 | 0x0409 en-US | ok | ok | fail 123 | 0409 en-US; 1252 / 437 / 10000 |
| `LANG=ja_JP.UTF-8` only | 932 / 932 | 0x0411 ja-JP | ok | ok | ok | 0411 ja-JP; 932 / 932 / 10001 |
| `LANG=en_US.UTF-8` only | 1252 / 437 | 0x0409 en-US | ok | ok | fail 123 | 0409 en-US; 1252 / 437 / 10000 |
| `LANG=en_US.UTF-8 LC_MESSAGES=ja_JP.UTF-8` | 1252 / 437 | 0x0409 en-US | ok | ok | fail 123 | 0409 en-US; 1252 / 437 / 10000 |
| `LC_MESSAGES=ja_JP.UTF-8` only | 1252 / 437 | 0x0409 en-US | ok | ok | fail 123 | 0409 en-US; 1252 / 437 / 10000 |
| `LC_ALL=LANG=LC_MESSAGES=ja_JP.UTF-8` (our scripts) | 932 / 932 | 0x0411 ja-JP | ok | ok | ok | 0411 ja-JP; 932 / 932 / 10001 |

Takeaways:

- **Windows `A` APIs on Japanese names depend on ACP 932**: under 1252 the name converts
  to `ansi_???.txt` and `CreateFileA` fails with `ERROR_INVALID_NAME` (123). This is the
  only sense in which the gist's "non-ASCII filename" problem exists here, and it is the
  same ACP-932 requirement as Problem 2.
- **Wide APIs (`CreateFileW`, `CreateDirectoryW`, `FindFirstFileW`) never failed** on
  macOS for any env, including `LC_ALL=C` and unset, because `unix_cp` is fixed at UTF-8 on
  `__APPLE__` and macOS APFS stores the names fine. That is a platform difference from
  SteamOS/glibc, where `init_unix_codepage()` would map the C locale to cp 20127.
- **Unset env** resolves through Wine's macOS CoreFoundation fallback. On this Mac
  `CFLocaleCopyCurrent()` = `en_PL` and preferred language `en-GB`; `en-PL` is not a
  Windows locale, so it degrades to en-US/1252/437. On a Mac whose system locale were
  `ja_JP`, the no-env fallback would pick ja-JP/932 instead — we should not rely on macOS
  settings; our scripts set the env explicitly.
- **`LC_ALL`/`LANG` (i.e. `LC_CTYPE`/`LC_ALL`) drive the Windows locale/ACP.** Setting only
  `LC_MESSAGES=ja_JP.UTF-8` (or `LANG=en_US...` + `LC_MESSAGES=ja_JP.UTF-8`) stayed
  en-US/1252/437 in this Wine build; only `LC_MESSAGES=ja_JP.UTF-8` also produced
  `user_lcid=0x0409`. Our scripts set `LC_ALL`, `LANG` and `LC_MESSAGES` together, so this
  is a non-issue, but it is another reason not to drop `LC_ALL`/`LANG`.
- **`LC_ALL=ja_JP.utf8` accidentally yields 932** because `setlocale()` fails to C,
  `unix_to_win_locale("C")` falls back to `getenv("LC_ALL")` = `ja_JP.utf8` and ignores the
  charset part (`ja-JP`), while `unix_cp` is always UTF-8 on macOS. With `LANG=ja_JP.utf8`
  alone (no `LC_ALL`) the fallback finds nothing and resolves to en-US/1252/437. Do not rely
  on this accident; use `ja_JP.UTF-8`.

### 5.3 Existing E2E artifacts already show the Japanese save path working

- `investigation/e2e/e2e.py:36` defines `EUSHULLY_DIR_NAME = "神採りアルケミーマイスター"` and
  `MARKER_NAME = "$$AGE.TMP"`; `marker_path()`, `save_dir()`, `list_save_files()` operate
  on it.
- `investigation/e2e/artifacts/runs/final-integrated/debug/prefix-state.json` and `final-ume/...`:
  `save_dir` = `.../.wine-kamadori-e2e/drive_c/users/w/AppData/Local/Eushully/神採りアルケミーマイスター/SAVE`
  and `crash_marker.path` = `.../神採りアルケミーマイスター/$$AGE.TMP`.
- `investigation/e2e/artifacts/runs/final-integrated/result.json` contains the Japanese paths
  (`.../Eushully/神採りアルケミーマイスター/$$AGE.TMP`, window title
  `神採りアルケミーマイスター`) and `debug/events.log` logs marker removal with the
  Japanese path.
- On disk: `.wine-kamadori-e2e/drive_c/users/w/AppData/Local/Eushully/神採りアルケミーマイスター/`
  contains `SAVE/` and `$$AGE.TMP`; `.wine-kamadori/drive_c/users/w/AppData/Local/Eushully/神採りアルケミーマイスター/SAVE/`
  exists as well.
- No U+FFFD replacement characters in `final-integrated`/`final-ume` `result.json`,
  `events.log`, or `prefix-state.json`; both runs pass 13/13 checks including
  `fonts_and_locale_ok` with `acp=932`, `oemcp=932`, `system_lcid=0x0411`,
  `user_lcid=0x0411`, `thread_lcid=0x0411` (`debug/font-locale-check.json`).

No mojibake or non-ASCII filename issue appears anywhere in the artifacts.

---

## 6. Recommended changes (for the coordinator to apply; nothing was edited outside this file)

### 6.1 Scripts — no functional change required

`wine-local/run-game.sh`, `wine-local/verify.sh`, and `investigation/e2e/e2e.py` already export
`LC_ALL=ja_JP.UTF-8`, `LANG=ja_JP.UTF-8`, `LC_MESSAGES=ja_JP.UTF-8`. Keep the exact
`UTF-8` spelling; do not adopt the gist's `ja_JP.utf8`/`en_US.utf8` or add `LOCPATH`,
`localedef`, `run.sh`, or `HOST_LC_ALL`.

Optional hardening for `wine-local/verify.sh` (cheap, catches a broken/misspelled locale
before Wine silently degrades):

```bash
if ! locale -a | grep -qx 'ja_JP.UTF-8'; then
	echo "ja_JP.UTF-8 locale is not available (locale -a)" >&2
	exit 1
fi
if [ "$(LC_ALL=ja_JP.UTF-8 locale charmap)" != "UTF-8" ]; then
	echo "LC_ALL=ja_JP.UTF-8 does not resolve to the UTF-8 charmap" >&2
	exit 1
fi
```

Optional non-ASCII round-trip in `verify.sh`'s `hello32.c` (verified working from
`$TMP_DIR`): after the existing printf, add

```c
    const WCHAR jpname[] = L"\u30c6\u30b9\u30c8_\u65e5\u672c\u8a9e.txt";
    const unsigned char sjis[] = {0x93, 0xfa, 0x96, 0x7b, 0x8c, 0xea};
    unsigned char buf[8] = {0};
    HANDLE h = CreateFileW(jpname, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    DWORD w = 0, r = 0;
    BOOL rt = h != INVALID_HANDLE_VALUE && WriteFile(h, sjis, sizeof(sjis), &w, NULL);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    h = CreateFileW(jpname, GENERIC_READ, 0, NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    rt = rt && h != INVALID_HANDLE_VALUE && ReadFile(h, buf, sizeof(buf), &r, NULL) && r == sizeof(sjis) && !memcmp(buf, sjis, sizeof(sjis));
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    printf("jp_roundtrip=%s\n", rt ? "ok" : "fail");
```

return non-zero unless `rt`, and on the Unix side after the `wine hello32.exe` call assert
`test -f "$TMP_DIR/テスト_日本語.txt"` and that its bytes are `93fa967b8cea`. This exercises
the UTF-8 Unix-name path and the CP932 ANSI data path in ~15 lines. It is a nice-to-have,
not a bug fix.

### 6.2 `wine-local/README.md` — proposed wording (add near the launch-environment / locale notes, e.g. after line 192 or in the existing locale bullet at lines 322-328)

> **macOS locale vs the Steam Deck/Proton guide.** `ja_JP.UTF-8` is a built-in macOS locale
> (`locale -a` lists `ja_JP.UTF-8`, `ja_JP.SJIS`, `ja_JP.eucJP`; macOS uses the `UTF-8`
> suffix, not `utf8`). The SteamOS/Proton workaround from the cfillion gist (`LOCPATH` +
> `localedef` locale archive + `~/locales/run.sh`, `HOST_LC_ALL`) is glibc/Proton-specific
> and not used here: Darwin libc has no `LOCPATH`/locale archive and already provides the
> locale, and `run.sh`'s bash `${@@Q}` is unavailable in macOS's bash 3.2. `run-game.sh`
> sets `LC_ALL`/`LANG`/`LC_MESSAGES=ja_JP.UTF-8` directly, which is what Wine reads.
> Keep the exact `ja_JP.UTF-8` spelling: macOS has no `ja_JP.utf8`/`en_US.utf8`, and an
> unavailable locale falls back to `C`/`US-ASCII` silently (`locale charmap` still exits 0).
>
> **What Wine does on macOS.** `LC_ALL`/`LANG` at process start select `system_lcid` →
> `GetACP()`/`GetOEMCP()`/LCID (verified: `ja_JP.UTF-8` → 932/932/0x0411; `C`, unset,
> `C.UTF-8`, invalid or `LANG=ja_JP.utf8`-only → 1252/437/0x0409). Wine rewrites
> `HKCU\Control Panel\International` and the Nls CodePage values (`system.reg`,
> `[System\ControlSet001\Control\Nls\Codepage]`) on every launch to match the environment,
> so launching `.local/wine-12/bin/wine age.exe` by hand without the env silently resets
> the prefix to en-US/1252/437 until the next correctly configured run. On `__APPLE__`,
> Wine's Unix↔UTF-16 path conversion is always UTF-8 (`init_unix_codepage()` only loads NFC
> tables), so wide-char file APIs handle Japanese names even under `LC_ALL=C`; only ANSI
> APIs need ACP 932 for Shift-JIS names. `[Software\Wine\AppDefaults\age.exe\Locales]` and
> `...\International` in `patch_prefix.py` are legacy registry keys not read by Wine 12;
> they are harmless. Always launch through `run-game.sh` or export the three variables.

### 6.3 Debugging tips — proposed wording for `wine-local/README.md` and/or `investigation/e2e/README.md` (envcheck / troubleshooting section)

> To trace file opens, locale/codepage conversions and message-box text, prefix the run
> with `WINEDEBUG=+file,+nls,+msgbox` (inherited by `run-game.sh`; capture stderr, e.g.
> `WINEDEBUG=+file,+nls,+msgbox ./wine-local/run-game.sh 2>wine-debug.log`). `+nls` shows
> `init_locale updating registry, locale changed ...` and the codepage used per conversion;
> `+file` is very verbose (thousands of lines even for a console probe); `+msgbox` prints
> message-box text. The gist's `PROTON_LOG=1` and `HOST_LC_ALL` are Proton-only and have no
> effect with the local Wine build.

And for `investigation/e2e/README.md` near the font/locale verification section:

> Locale is provided natively by macOS (`LC_ALL`/`LANG`/`LC_MESSAGES=ja_JP.UTF-8`); no
> `LOCPATH`/locale archive is needed. With that env `GetACP()=GetOEMCP()=932`, LCID
> `0x0411`, and both `CreateFileW` and `CreateFileA` round-trip Shift-JIS names under
> `神採りアルケミーマイスター/SAVE/...`. Without it (manual `wine` invocation) Wine falls
> back to en-US/1252/437 and rewrites the prefix registry until the next run with the env.

### 6.4 Minor accuracy nit (optional)

`wine-local/README.md:211-213` names the `system.reg` section
`[System\CurrentControlSet\Control\Nls\Codepage]`; the hive file actually stores it as
`[System\\ControlSet001\\Control\\Nls\\Codepage]` (`CurrentControlSet` is an alias used at
runtime). `verify.sh` greps by value, so behavior is unaffected.

---

## 7. Sources

- Gist `cfillion/4394c3b8cd051fb45721187053e92296`, `ja_JP.UTF-8.md`, revision
  `12c9ce1a0011be2e410d9225e724dbc152ec183a`
  (`https://gist.githubusercontent.com/cfillion/4394c3b8cd051fb45721187053e92296/raw`),
  comments visible on the gist page (MakandaDEV/cfillion Jan 2023 thread, juri0n Jul 2023,
  PunkyBust Oct 2023, bertogg Oct 2023, sudocurse Feb 2024, denilsonsa/cfillion Feb 2024).
- Wine source referenced by the gist: commit
  `120ca2ff52d145faa925a41d494035842d47a967`, `dlls/ntdll/unix/env.c` lines 715-719 and
  804-805 (fetched raw and compared).
- Proton source referenced by the gist: commit
  `4221d9ef07cc38209ff93dbbbca9473581a38255`, `proton` lines 1081-1087 (`HOST_LC_ALL`
  copied to `LC_ALL`, else `LC_ALL` popped) (fetched raw).
- Local Wine source `third_party/wine` at `c8cb72863a2413b76c292ed9f2bd79cfcd1ecb32`
  (wine-12.0-rc3):
  - `dlls/ntdll/unix/env.c:93`, `:202-211`, `:217-320`, `:333-342`, `:375-435`,
    `:639-712`, `:729-821`, `:827-839`, `:872-911`, `:2303-2330`
  - `dlls/ntdll/locale.c:290-390`, `:613-633`
  - `dlls/kernelbase/locale.c:1978-2075`, `:5590-5593`, `:6197-6200`
  - `dlls/user32/msgbox.c:35`
- Host / project evidence: macOS `locale -a`, `locale charmap`, `sw_vers`, `CFLocale`
  probe, `/usr/bin/localedef --help`, `/bin/bash --version`; `wine-local/run-game.sh:81-83`,
  `wine-local/verify.sh:11-13`, `investigation/e2e/e2e.py:36-37,186-196,201-206`, `wine-local/README.md`,
  `investigation/e2e/README.md`, `investigation/e2e/artifacts/runs/final-integrated/` and `final-ume/`.

All probe binaries, the temp prefix and test files under `$TMPDIR` were removed after
testing; `.wine-kamadori/drive_c/users/Public/locale-probe` was deleted and no Wine
processes remain.
