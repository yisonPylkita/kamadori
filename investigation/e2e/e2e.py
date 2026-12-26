#!/usr/bin/env python3
import argparse
import datetime
import hashlib
import json
import os
import re
import shutil
import signal
import subprocess
import sys
import threading
import time
import urllib.request
import zipfile

E2E = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(os.path.dirname(E2E))
PREFIX = os.path.join(ROOT, ".wine-kamadori-e2e")
BASE_PREFIX = os.path.join(ROOT, ".wine-kamadori")
WINE_DIR = os.path.join(ROOT, ".local", "wine-12")
WINE = os.path.join(WINE_DIR, "bin", "wine")
WINESERVER = os.path.join(WINE_DIR, "bin", "wineserver")
GAME_DIR = os.path.join(ROOT, "game", "Kamadori")
BIN = os.path.join(E2E, "bin")
SRC = os.path.join(E2E, "src")
ARTIFACTS = os.path.join(E2E, "artifacts")
RUNS = os.path.join(ARTIFACTS, "runs")
STATE_DIR = os.path.join(E2E, ".state")
ACTIVE_FILE = os.path.join(STATE_DIR, "current.json")
HELPER = os.path.join(BIN, "kamihlp.exe")
HOOK_DLL = os.path.join(BIN, "kamihook.dll")
WOW64CPU_PATCHED = os.path.join(WINE_DIR, "wow64cpu_rosetta.dll")
WOW64CPU_STOCK = os.path.join(BIN, "wow64cpu_stock.dll")
IPAEX_URL = "https://moji.or.jp/wp-content/ipafont/IPAexfont/IPAexfont00401.zip"
EUSHULLY_DIR_NAME = "神採りアルケミーマイスター"
MARKER_NAME = "$$AGE.TMP"
GAME_CLASS = "ARCGameEngine"
GAME_TITLE = "神採りアルケミーマイスター"
WINEDLLOVERRIDES = "mscoree,mshtml=;wow64cpu=n"
WINEDEBUG_PRESETS = {
    "default": "fixme-all,err+all,+seh",
    "quiet": "-all",
    "trace": "fixme-all,err+all,+d3d9,+seh,+quartz,+font",
}
UMEFONT_DIR = os.path.join(ROOT, "wine-local", "fonts", "umefont")
UMEFONT_FONTS = {
    "ume-tgo4.ttf": {"family": "Ume Gothic", "sha256": "46b4748d44e9038801c6d116ad7cc59271ef3c275785b385d541543e5db0f781", "targets": ["MS Gothic", "ＭＳ ゴシック", "ＭＳ　ゴシック"]},
    "ume-pgo4.ttf": {"family": "Ume P Gothic", "sha256": "32c5aa8a8947e2b39d8fc46585d45df6de66871690a2d167ca0891f222dea7ba", "targets": ["MS PGothic", "ＭＳ Ｐゴシック"]},
    "ume-ugo4.ttf": {"family": "Ume UI Gothic", "sha256": "734f5762861b7c4fba8f70a11e74a8ceefe6bc5de8623572a8e94274cee69394", "targets": ["MS UI Gothic", "ＭＳ UIゴシック", "ＭＳ ＵＩゴシック", "Meiryo", "メイリオ"]},
    "ume-tmo3.ttf": {"family": "Ume Mincho", "sha256": "d64794f37d3e467f3144387fca45736d618cfacbf9ad5f9fc6dd7afecea446b2", "targets": ["MS Mincho", "ＭＳ 明朝", "ＭＳ　明朝"]},
    "ume-pmo3.ttf": {"family": "Ume P Mincho", "sha256": "3e9f0583077c99f8aa423a5d4ff3120e7e4f10947276f0c959910834cba8ae86", "targets": ["MS PMincho", "ＭＳ Ｐ明朝"]},
}
IPAMONA_DIR = os.path.join(E2E, "fonts", "ipamona")
IPAMONA_FONTS = {
    "ipag-mona.ttf": {"family": "IPAMonaGothic", "sha256": "59a0d42a5fdb5e2ab112d713a9bc74617ca8a572290ccff9b579d126dbe8d353", "targets": ["MS Gothic", "ＭＳ ゴシック", "ＭＳ　ゴシック"]},
    "ipagp-mona.ttf": {"family": "IPAMonaPGothic", "sha256": "3179df662aef7847e484845111cdad8625822fe2cf4295a3c1a955badaf030b1", "targets": ["MS PGothic", "ＭＳ Ｐゴシック"]},
    "ipagui-mona.ttf": {"family": "IPAMonaUIGothic", "sha256": "4dc7440e3379082020468d9d42dd221f39744f9255880198ea94502d4af9a433", "targets": ["MS UI Gothic", "ＭＳ UIゴシック", "ＭＳ ＵＩゴシック"]},
    "ipam-mona.ttf": {"family": "IPAMonaMincho", "sha256": "a0cd9f3b32917bb57437f6042b4e55d5e87b8efce4d7c1b0e7a56c3ebf7e38e9", "targets": ["MS Mincho", "ＭＳ 明朝", "ＭＳ　明朝"]},
    "ipamp-mona.ttf": {"family": "IPAMonaPMincho", "sha256": "473cc8ba2cf4742a29310518889dfb48b42a1404bf56ec72be33e17543916103", "targets": ["MS PMincho", "ＭＳ Ｐ明朝"]},
}
IPAEX_REPLACEMENTS = {
    "MS Gothic": "IPAexGothic", "MS PGothic": "IPAexGothic", "MS UI Gothic": "IPAexGothic",
    "MS Mincho": "IPAexMincho", "MS PMincho": "IPAexMincho",
    "ＭＳ ゴシック": "IPAexGothic", "ＭＳ Ｐゴシック": "IPAexGothic", "ＭＳ UIゴシック": "IPAexGothic", "ＭＳ ＵＩゴシック": "IPAexGothic",
    "ＭＳ 明朝": "IPAexMincho", "ＭＳ Ｐ明朝": "IPAexMincho", "ＭＳ　ゴシック": "IPAexGothic", "ＭＳ　明朝": "IPAexMincho",
}


def _replacements_from(fonts):
    out = {}
    for fn, info in fonts.items():
        for t in info["targets"]:
            out[t] = info["family"]
    return out


FONT_PROFILES = {
    "ume": {"fonts": UMEFONT_FONTS, "dir": UMEFONT_DIR, "replacements": _replacements_from(UMEFONT_FONTS), "label": "UmeFont 670 (metric-compatible with MS Gothic/Mincho; Proton choice)"},
    "ipamona": {"fonts": IPAMONA_FONTS, "dir": IPAMONA_DIR, "replacements": _replacements_from(IPAMONA_FONTS), "label": "IPAMona 1.0.8 (metric-compatible with MS PGothic family)"},
    "ipaex": {"fonts": {}, "dir": None, "replacements": IPAEX_REPLACEMENTS, "label": "legacy IPAexGothic/IPAexMincho mapping (reproduces dialogue overflow)"},
    "legacy-ascii": {"fonts": {}, "dir": None, "replacements": {"MS Gothic": "IPAexGothic", "MS PGothic": "IPAexGothic", "MS UI Gothic": "IPAexGothic", "MS Mincho": "IPAexMincho", "MS PMincho": "IPAexMincho"}, "label": "pre-fix state: ASCII-only IPAex mappings (reproduces Begin Game std::out_of_range crash)"},
}
DEFAULT_FONT_PROFILE = "ume"


def profile_expected_fonts(profile_name):
    p = FONT_PROFILES[profile_name]
    req = [(k, v) for k, v in p["replacements"].items()]
    req += [("IPAexGothic", "IPAexGothic"), ("IPAexMincho", "IPAexMincho")]
    return req
OCR_CROP_DIALOGUE = ("crop=900:170:200:500,scale=iw*2:ih*2:flags=lanczos,format=gray", "eng", "6")
OCR_CROP_SETTINGS = ("crop=iw*0.72:ih*0.86:iw*0.28:ih*0.10,scale=iw*2:ih*2:flags=lanczos,format=gray", "eng", "11")
UI_COORDS = {
    "new_game": (900, 383),
    "begin_game": (845, 474),
    "difficulty_hard": (1136, 163),
    "back_button": (992, 474),
}
LEVELS = {"DEBUG": 10, "INFO": 20, "WARN": 30, "ERROR": 40}
LOG_LEVEL = 20


def now_iso():
    return datetime.datetime.now().astimezone().isoformat(timespec="milliseconds")


def now_ms():
    return int(time.time() * 1000)


def win_path(path):
    return "Z:" + os.path.abspath(path).replace("/", "\\")


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def sha256_bytes(data):
    return hashlib.sha256(data).hexdigest()


def read_text(path, limit=None):
    try:
        with open(path, "r", encoding="utf-8", errors="replace") as f:
            if limit is None:
                return f.read()
            return f.read(limit)
    except OSError:
        return ""


def read_tail(path, max_bytes=65536):
    try:
        size = os.path.getsize(path)
        with open(path, "rb") as f:
            if size > max_bytes:
                f.seek(size - max_bytes)
            return f.read().decode("utf-8", errors="replace")
    except OSError:
        return ""


def write_json(path, obj):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    tmp = path + ".tmp"
    with open(tmp, "w", encoding="utf-8") as f:
        json.dump(obj, f, ensure_ascii=False, indent=2)
        f.write("\n")
    os.replace(tmp, path)


def human_size(n):
    if n is None:
        return "?"
    for unit in ["B", "KB", "MB", "GB"]:
        if abs(n) < 1024 or unit == "GB":
            return f"{n:.1f}{unit}" if unit != "B" else f"{n}B"
        n /= 1024.0


def run_cmd(cmd, env=None, cwd=None, timeout=60, log_path=None, append=False):
    t0 = time.time()
    try:
        p = subprocess.run(cmd, env=env, cwd=cwd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, timeout=timeout)
        rc = p.returncode
        out = p.stdout.decode("utf-8", errors="replace")
    except subprocess.TimeoutExpired as e:
        rc = 124
        out = (e.stdout or b"").decode("utf-8", errors="replace") + "\n[timeout]\n"
    except OSError as e:
        rc = 127
        out = f"[oserror] {e}\n"
    if log_path:
        os.makedirs(os.path.dirname(log_path), exist_ok=True)
        with open(log_path, "a" if append else "w", encoding="utf-8") as f:
            f.write(out)
    return {"cmd": cmd, "rc": rc, "output": out, "duration_ms": int((time.time() - t0) * 1000)}


def base_env(extra=None, prefix=PREFIX):
    env = os.environ.copy()
    env.update({
        "WINEPREFIX": prefix,
        "WINEDLLOVERRIDES": WINEDLLOVERRIDES,
        "LC_ALL": "ja_JP.UTF-8",
        "LANG": "ja_JP.UTF-8",
        "LC_MESSAGES": "ja_JP.UTF-8",
        "WINEDEBUG": "-all",
    })
    if extra:
        env.update(extra)
    return env


def marker_path():
    return os.path.join(PREFIX, "drive_c", "users", "w", "AppData", "Local", "Eushully", EUSHULLY_DIR_NAME, MARKER_NAME)


def save_dir():
    return os.path.join(PREFIX, "drive_c", "users", "w", "AppData", "Local", "Eushully", EUSHULLY_DIR_NAME, "SAVE")


def capture_env_scan():
    needle = f"WINEPREFIX={PREFIX}"
    res = run_cmd(["ps", "eww", "-ax", "-o", "pid,command"], timeout=10)
    out = []
    mypid = os.getpid()
    for line in res["output"].splitlines():
        if needle in line or "game\\Kamadori\\age.exe" in line or "game/Kamadori/age.exe" in line:
            parts = line.strip().split(None, 1)
            if len(parts) == 2 and parts[0].isdigit():
                pid = int(parts[0])
                cmd = parts[1]
                env_part = ""
                if needle in cmd:
                    idx = cmd.index(needle)
                    env_part = cmd[idx:idx + len(needle)]
                    cmd = cmd[:idx].strip()
                if pid == mypid or "ps eww" in cmd or "e2e.py" in cmd or "run.sh" in cmd:
                    continue
                out.append({"pid": pid, "command": cmd[:300], "prefix_match": bool(env_part)})
    return out


def wine_reg_escape(name):
    out = []
    for ch in name:
        o = ord(ch)
        if o < 0x20 or o >= 0x7f or ch in ('"', "\\"):
            out.append("\\x%04x" % o)
        else:
            out.append(ch)
    return "".join(out)


def wine_reg_unescape(name):
    def rep(m):
        return chr(int(m.group(1), 16))
    return re.sub(r"\\x([0-9a-fA-F]{4})", rep, name)


def other_wine_processes():
    res = run_cmd(["ps", "-ax", "-o", "pid,command"], timeout=10)
    out = []
    for line in res["output"].splitlines():
        if "wine" not in line.lower():
            continue
        if PREFIX in line or "game\\Kamadori\\age.exe" in line or "game/Kamadori/age.exe" in line:
            continue
        if "/e2e/" in line or "e2e.py" in line:
            continue
        out.append(line.strip()[:240])
    return out


class Events:
    def __init__(self, run_dir=None, level=None, run_id=None):
        self.run_dir = run_dir
        self.level = level or LOG_LEVEL
        self.run_id = run_id or (os.path.basename(run_dir) if run_dir else None)
        self.seq = 0
        if run_dir:
            os.makedirs(os.path.join(run_dir, "debug", "logs"), exist_ok=True)

    @property
    def jsonl_path(self):
        return os.path.join(self.run_dir, "debug", "events.jsonl") if self.run_dir else None

    @property
    def log_path(self):
        return os.path.join(self.run_dir, "debug", "events.log") if self.run_dir else None

    def emit(self, event, level="INFO", **data):
        if LEVELS.get(level, 20) < self.level:
            return
        self.seq += 1
        rec = {"seq": self.seq, "ts": now_iso(), "ts_ms": now_ms(), "run_id": self.run_id, "level": level, "event": event}
        rec.update({k: v for k, v in data.items() if v is not None})
        if self.jsonl_path:
            with open(self.jsonl_path, "a", encoding="utf-8") as f:
                f.write(json.dumps(rec, ensure_ascii=False, default=str) + "\n")
            parts = [f"[{rec['ts']}] {level:<5} {event}"]
            for key in ("step", "name", "x", "y", "desktop_x", "desktop_y", "keys", "text", "path", "source", "ok", "duration_ms"):
                if key in data and data[key] is not None:
                    parts.append(f"{key}={data[key]}")
            with open(self.log_path, "a", encoding="utf-8") as f:
                f.write(" ".join(str(p) for p in parts) + "\n")
        if LEVELS.get(level, 20) >= 20 and not self.run_dir:
            print(f"[{level}] {event} {json.dumps(data, ensure_ascii=False, default=str)[:400]}", file=sys.stderr)


def create_run_dir(run_id=None, base=RUNS):
    rid = run_id or datetime.datetime.now().strftime("%Y%m%d-%H%M%S")
    d = os.path.join(base, rid)
    n = 1
    while os.path.exists(d):
        n += 1
        d = os.path.join(base, f"{rid}-{n}")
    for sub in ["debug/logs", "debug/screenshots", "debug/capture-work", "work/capture"]:
        os.makedirs(os.path.join(d, sub), exist_ok=True)
    return d, os.path.basename(d)


class Run:
    def __init__(self, run_dir, run_id=None, events=None):
        self.dir = run_dir
        self.id = run_id or os.path.basename(run_dir)
        self.debug = os.path.join(run_dir, "debug")
        self.screenshots = os.path.join(self.debug, "screenshots")
        self.logs = os.path.join(self.debug, "logs")
        self.capture = os.path.join(run_dir, "work", "capture")
        self.events = events or Events(run_dir, run_id=self.id)
        self.state_path = os.path.join(run_dir, "state.json")
        self.state = {}
        if os.path.isfile(self.state_path):
            try:
                self.state = json.load(open(self.state_path, encoding="utf-8"))
            except Exception:
                self.state = {}

    @property
    def game_log(self):
        return os.path.join(self.logs, "wine-game.log")

    @property
    def hook_log(self):
        return os.path.join(self.capture, "hook.log")

    @property
    def samples_path(self):
        return os.path.join(self.debug, "samples.jsonl")

    def save_state(self):
        write_json(self.state_path, self.state)


def emit(events, event, level="INFO", **data):
    if events is not None:
        events.emit(event, level=level, **data)


def load_active(events=None, run_dir=None):
    if run_dir:
        return Run(os.path.abspath(run_dir), events=events)
    if os.path.isfile(ACTIVE_FILE):
        try:
            a = json.load(open(ACTIVE_FILE, encoding="utf-8"))
            if a.get("run_dir") and os.path.isdir(a["run_dir"]):
                return Run(a["run_dir"], run_id=a.get("run_id"), events=events)
        except Exception:
            return None
    return None


def set_active(run):
    os.makedirs(STATE_DIR, exist_ok=True)
    write_json(ACTIVE_FILE, {"run_dir": run.dir, "run_id": run.id, "started_at": now_iso()})


def clear_active():
    try:
        os.remove(ACTIVE_FILE)
    except OSError:
        pass


def parse_last_json(text):
    for line in reversed(text.splitlines()):
        line = line.strip()
        if line.startswith("{") and line.endswith("}"):
            try:
                return json.loads(line)
            except Exception:
                continue
    return None


def helper(run, *args, timeout=20, env_extra=None):
    cmd = [WINE, win_path(HELPER)] + [str(a) for a in args]
    t0 = time.time()
    try:
        p = subprocess.run(cmd, env=base_env(extra=env_extra), stdout=subprocess.PIPE, stderr=subprocess.PIPE, timeout=timeout)
        out = p.stdout.decode("utf-8", errors="replace")
        err = p.stderr.decode("utf-8", errors="replace")
        rc = p.returncode
    except subprocess.TimeoutExpired:
        out, err, rc = "", "timeout", 124
    res = parse_last_json(out)
    duration = int((time.time() - t0) * 1000)
    result = {"ok": bool(res and res.get("ok")), "helper": [str(a) for a in args], "rc": rc, "duration_ms": duration, "result": res, "stdout": out if res is None else None, "stderr": err[-2000:] if err else None}
    if run is not None:
        emit(run.events, "helper_call", "DEBUG", helper=str(args[0]), args=[str(a) for a in args[1:]], rc=rc, ok=result["ok"], duration_ms=duration)
    return result


def compile_helpers(events=None, force=False):
    built = []
    errors = []
    targets = [
        (HELPER, [os.path.join(SRC, "kamihlp.c")], ["i686-w64-mingw32-gcc", "-O2", "-Wall", "-Wextra", "-municode", "-static", "-o", HELPER, os.path.join(SRC, "kamihlp.c"), "-luser32", "-lgdi32", "-lpsapi", "-static-libgcc"]),
        (HOOK_DLL, [os.path.join(SRC, "kamihook.c")], ["i686-w64-mingw32-gcc", "-O2", "-Wall", "-Wextra", "-shared", "-o", HOOK_DLL, os.path.join(SRC, "kamihook.c"), "-lpsapi", "-luuid", "-static-libgcc"]),
    ]
    os.makedirs(BIN, exist_ok=True)
    for target, sources, cmd in targets:
        newest_src = max(os.path.getmtime(s) for s in sources)
        if force or not os.path.isfile(target) or os.path.getmtime(target) < newest_src:
            r = run_cmd(cmd, timeout=120)
            if r["rc"] != 0:
                errors.append({"target": target, "rc": r["rc"], "output": r["output"][-2000:]})
            else:
                built.append(target)
    src_wow = os.path.join(ROOT, "third_party", "wine", "dlls", "wow64cpu", "cpu.c")
    if force or not os.path.isfile(WOW64CPU_PATCHED) or not os.path.isfile(WOW64CPU_STOCK):
        r = run_cmd([sys.executable, os.path.join(ROOT, "wine-local", "build_wow64cpu_rosetta.py")], timeout=300)
        if r["rc"] != 0:
            errors.append({"target": WOW64CPU_PATCHED, "rc": r["rc"], "output": r["output"][-3000:]})
        else:
            built.append(WOW64CPU_PATCHED)
    if not os.path.isfile(WOW64CPU_STOCK):
        prefix_wow = os.path.join(PREFIX, "drive_c", "windows", "system32", "wow64cpu.dll")
        if os.path.isfile(prefix_wow):
            shutil.copy2(prefix_wow, WOW64CPU_STOCK)
    result = {"ok": not errors, "built": built, "errors": errors, "helper": HELPER, "hook": HOOK_DLL, "wow64cpu_patched": WOW64CPU_PATCHED, "wow64cpu_stock": WOW64CPU_STOCK}
    emit(events, "build_helpers", "INFO" if not errors else "ERROR", built=[os.path.basename(b) for b in built], errors=errors)
    return result


def reg_update_section(text, header, values):
    pat = re.compile(r"^" + re.escape(header) + r"(?: [0-9]+)?\n", re.MULTILINE)
    m = pat.search(text)
    if not m:
        sep = "" if (not text or text.endswith("\n")) else "\n"
        block = header + "\n" + "".join(f'"{k}"="{v}"\n' for k, v in values.items())
        return text + sep + ("\n" if text else "") + block
    rest = text[m.end():]
    nxt = re.search(r"^\[", rest, re.MULTILINE)
    if nxt:
        body, tail = rest[: nxt.start()], rest[nxt.start():]
    else:
        body, tail = rest, ""
    out, seen = [], set()
    for line in body.split("\n"):
        matched = False
        for key, val in values.items():
            if line.startswith(f'"{key}"='):
                out.append(f'"{key}"="{val}"')
                seen.add(key)
                matched = True
                break
        if not matched:
            out.append(line)
    missing = [f'"{k}"="{v}"' for k, v in values.items() if k not in seen]
    if missing:
        out = missing + out
    return text[: m.end()] + "\n".join(out) + tail


def reg_replace_section(text, header, values):
    pat = re.compile(r"^" + re.escape(header) + r"(?: [0-9]+)?\n((?:(?!\[).*\n)*)", re.MULTILINE)
    m = pat.search(text)
    body = "".join(f'"{k}"="{v}"\n' for k, v in values.items()) + "\n"
    if not m:
        sep = "" if (not text or text.endswith("\n")) else "\n"
        return text + sep + "\n" + header + "\n" + body
    return text[:m.start()] + header + "\n" + body + text[m.end():]


def patch_e2e_registry(events=None, profile_name=None):
    prof_name = profile_name or DEFAULT_FONT_PROFILE
    prof = FONT_PROFILES[prof_name]
    user_reg = os.path.join(PREFIX, "user.reg")
    if not os.path.isfile(user_reg):
        return False
    text = read_text(user_reg)
    before = text
    text = reg_update_section(text, r"[Software\\Wine\\Explorer\\Desktops]", {"Kamadori": "1280x800"})
    text = reg_update_section(text, r"[Software\\Wine\\AppDefaults\\age.exe\\Explorer]", {"Desktop": "Kamadori"})
    text = reg_update_section(text, r"[Software\\Wine\\AppDefaults\\kamihlp.exe\\Explorer]", {"Desktop": "Kamadori"})
    text = reg_update_section(text, r"[Software\\Wine\\AppDefaults\\age.exe\\DllOverrides]", {"d3d9": "builtin", "d3dx9_43": "builtin"})
    text = reg_replace_section(text, r"[Software\\Wine\\Fonts\\Replacements]", {wine_reg_escape(k): v for k, v in prof["replacements"].items()})
    changed = text != before
    if changed:
        with open(user_reg, "w", encoding="utf-8", errors="surrogateescape") as f:
            f.write(text)
    emit(events, "patch_registry", "INFO", changed=changed, file=user_reg, font_profile=prof_name, replacements=len(prof["replacements"]))
    return changed


def install_profile_fonts(profile_name, events=None):
    prof = FONT_PROFILES[profile_name]
    font_dir = os.path.join(PREFIX, "drive_c", "windows", "Fonts")
    os.makedirs(font_dir, exist_ok=True)
    for fn in set(IPAMONA_FONTS) | set(UMEFONT_FONTS):
        if fn not in prof["fonts"]:
            fp = os.path.join(font_dir, fn)
            if os.path.isfile(fp):
                try:
                    os.remove(fp)
                except OSError:
                    pass
    results = []
    ok = True
    for fn, info in prof["fonts"].items():
        src = os.path.join(prof["dir"], fn)
        dst = os.path.join(font_dir, fn)
        src_ok = os.path.isfile(src) and sha256_file(src) == info["sha256"]
        if not src_ok:
            ok = False
            results.append({"file": fn, "installed": False, "error": "bundled_font_missing_or_hash_mismatch", "expected_sha256": info["sha256"], "src": src})
            continue
        need = not (os.path.isfile(dst) and sha256_file(dst) == info["sha256"])
        if need:
            shutil.copy2(src, dst)
        results.append({"file": fn, "family": info["family"], "installed": True, "copied": need, "sha256": sha256_file(dst)})
    emit(events, "install_profile_fonts", "INFO", profile=profile_name, ok=ok, fonts=results)
    return {"ok": ok, "profile": profile_name, "fonts": results}


def clear_e2e_game_display_config(events=None):
    users = os.path.join(PREFIX, "drive_c", "users")
    removed = []
    if os.path.isdir(users):
        for name in os.listdir(users):
            path = os.path.join(users, name, "AppData", "Local", "Eushully", EUSHULLY_DIR_NAME, "SYS4REG.INI")
            if os.path.isfile(path):
                try:
                    os.remove(path)
                    removed.append(path)
                except OSError:
                    pass
    if removed:
        emit(events, "remove_e2e_game_config", "INFO", removed=removed)
    return removed


def install_patched_wow64cpu(events=None):
    dst = os.path.join(PREFIX, "drive_c", "windows", "system32", "wow64cpu.dll")
    os.makedirs(os.path.dirname(dst), exist_ok=True)
    if os.path.isfile(dst):
        try:
            if sha256_file(dst) == sha256_file(WOW64CPU_STOCK):
                pass
        except OSError:
            pass
    if not os.path.isfile(WOW64CPU_STOCK) and os.path.isfile(dst):
        shutil.copy2(dst, WOW64CPU_STOCK)
    need = True
    if os.path.isfile(dst) and os.path.isfile(WOW64CPU_PATCHED):
        need = sha256_file(dst) != sha256_file(WOW64CPU_PATCHED)
    if need:
        shutil.copy2(WOW64CPU_PATCHED, dst)
    emit(events, "install_wow64cpu", "INFO", installed=need, dst=dst, sha256=sha256_file(dst) if os.path.isfile(dst) else None)
    return need


def ensure_prefix(run=None, events=None, prefix_update=False, profile_name=None):
    ev = run.events if run is not None else events
    prof_name = profile_name or ((run.state.get("font_profile") if run is not None else None) or DEFAULT_FONT_PROFILE)
    if run is not None:
        run.state["font_profile"] = prof_name
    created = False
    os.makedirs(PREFIX, exist_ok=True)
    font_dir = os.path.join(PREFIX, "drive_c", "windows", "Fonts")
    os.makedirs(font_dir, exist_ok=True)
    base_font_dir = os.path.join(BASE_PREFIX, "drive_c", "windows", "Fonts")
    for fn in ["ipaexg.ttf", "ipaexm.ttf"]:
        dst = os.path.join(font_dir, fn)
        if not os.path.isfile(dst):
            src = os.path.join(base_font_dir, fn)
            if os.path.isfile(src):
                shutil.copy2(src, dst)
    if not os.path.isfile(os.path.join(PREFIX, "system.reg")):
        created = True
        logp = run.logs + "/prefix-init.log" if run is not None else None
        env = base_env(extra={"WINEDLLOVERRIDES": "mscoree,mshtml=", "WINEDEBUG": "-all"})
        r = run_cmd([WINE, "wineboot", "-u"], env=env, timeout=180, log_path=logp)
        run_cmd([WINESERVER, "-w"], env=env, timeout=60, log_path=None)
        run_cmd([WINESERVER, "-k"], env=env, timeout=60, log_path=None)
        run_cmd([WINESERVER, "-w"], env=env, timeout=60, log_path=None)
        for fn in ["ipaexg.ttf", "ipaexm.ttf"]:
            dst = os.path.join(font_dir, fn)
            if not os.path.isfile(dst):
                tmp = os.path.join(run.dir if run else ARTIFACTS, "work", "ipaex")
                os.makedirs(tmp, exist_ok=True)
                try:
                    zip_path = os.path.join(tmp, "ipaex.zip")
                    urllib.request.urlretrieve(IPAEX_URL, zip_path)
                    with zipfile.ZipFile(zip_path) as z:
                        for name in z.namelist():
                            base = os.path.basename(name)
                            if base in ("ipaexg.ttf", "ipaexm.ttf"):
                                with open(os.path.join(font_dir, base), "wb") as out:
                                    out.write(z.read(name))
                except Exception as e:
                    emit(ev, "font_download_failed", "WARN", error=str(e))
        r2 = run_cmd([sys.executable, os.path.join(ROOT, "wine-local", "patch_prefix.py"), PREFIX], timeout=30, log_path=(run.logs + "/prefix-init.log") if run is not None else None, append=True)
        emit(ev, "prefix_created", "INFO", wineboot_rc=r["rc"], patch_rc=r2["rc"], log=(run.logs + "/prefix-init.log") if run is not None else None)
    if prefix_update:
        env = base_env(extra={"WINEDLLOVERRIDES": "mscoree,mshtml=", "WINEDEBUG": "-all"})
        logp = run.logs + "/prefix-update.log" if run is not None else None
        r = run_cmd([WINE, "wineboot", "-u"], env=env, timeout=180, log_path=logp)
        run_cmd([WINESERVER, "-w"], env=env, timeout=60)
        run_cmd([WINESERVER, "-k"], env=env, timeout=60)
        run_cmd([WINESERVER, "-w"], env=env, timeout=60)
        run_cmd([sys.executable, os.path.join(ROOT, "wine-local", "patch_prefix.py"), PREFIX], timeout=30, log_path=logp, append=True)
        emit(ev, "prefix_updated", "INFO", wineboot_rc=r["rc"])
    if created:
        warm_env = base_env(extra={"WINEDLLOVERRIDES": "mscoree,mshtml=", "WINEDEBUG": "-all"}, prefix=PREFIX)
        warm_log = (run.logs + "/prefix-init.log") if run is not None else None
        warm = run_cmd([WINE, "cmd", "/c", "exit"], env=warm_env, timeout=120, log_path=warm_log, append=True)
        run_cmd([WINESERVER, "-w"], env=warm_env, timeout=60)
        run_cmd([WINESERVER, "-k"], env=warm_env, timeout=60)
        run_cmd([WINESERVER, "-w"], env=warm_env, timeout=60)
        time.sleep(0.4)
        emit(ev, "prefix_warmup", "INFO", rc=warm["rc"], duration_ms=warm["duration_ms"])
    font_install = install_profile_fonts(prof_name, ev)
    running = [p for p in capture_env_scan() if p["prefix_match"]]
    if not running:
        patch_e2e_registry(ev, prof_name)
    else:
        emit(ev, "registry_patch_skipped_prefix_running", "WARN", processes=running)
    install_patched_wow64cpu(ev)
    clear_e2e_game_display_config(ev)
    return {"created": created, "prefix": PREFIX, "configured": True, "font_profile": prof_name, "profile_fonts": font_install}


def stop_prefix(run=None, reason="cleanup"):
    ev = run.events if run is not None else None
    env = base_env()
    logp = (run.logs + "/wineserver.log") if run is not None else None
    before = capture_env_scan()
    r1 = run_cmd([WINESERVER, "-k"], env=env, timeout=30, log_path=None)
    r2 = run_cmd([WINESERVER, "-w"], env=env, timeout=30, log_path=None)
    time.sleep(0.3)
    after = capture_env_scan()
    rec = {"ts": now_iso(), "reason": reason, "before": before, "after": after, "kill_rc": r1["rc"], "wait_rc": r2["rc"]}
    if logp:
        with open(logp, "a", encoding="utf-8") as f:
            f.write(json.dumps({"kill": r1["output"][-500:], "wait": r2["output"][-500:], "after": after}, ensure_ascii=False) + "\n")
    emit(ev, "stop_prefix", "INFO", reason=reason, before_count=len(before), after_count=len(after), remaining=after, kill_rc=r1["rc"], wait_rc=r2["rc"])
    return rec


def clean_marker(events=None):
    p = marker_path()
    existed = os.path.isfile(p)
    size = os.path.getsize(p) if existed else None
    mtime = os.path.getmtime(p) if existed else None
    if existed:
        os.remove(p)
    emit(events, "remove_crash_marker", "INFO", path=p, existed=existed, size=size, mtime=mtime)
    return {"existed": existed}


def marker_state():
    p = marker_path()
    if not os.path.isfile(p):
        return {"exists": False, "path": p}
    st = os.stat(p)
    return {"exists": True, "path": p, "size": st.st_size, "mtime": datetime.datetime.fromtimestamp(st.st_mtime).astimezone().isoformat(timespec="seconds")}


def list_save_files():
    d = save_dir()
    out = []
    if os.path.isdir(d):
        for name in sorted(os.listdir(d)):
            p = os.path.join(d, name)
            if os.path.isfile(p):
                st = os.stat(p)
                item = {"name": name, "size": st.st_size, "mtime": datetime.datetime.fromtimestamp(st.st_mtime).astimezone().isoformat(timespec="seconds"), "sha256": sha256_file(p) if st.st_size <= 8 * 1024 * 1024 else None}
                if st.st_size <= 256:
                    item["head_hex"] = open(p, "rb").read(64).hex()
                out.append(item)
    return out


def prefix_snapshot(run=None):
    env = base_env()
    wine_ver = run_cmd([WINE, "--version"], env=env, timeout=15)["output"].strip()
    user_reg = read_text(os.path.join(PREFIX, "user.reg"))
    sections = {}
    for header in [r"[Software\\Wine\\Explorer\\Desktops]", r"[Software\\Wine\\AppDefaults\\age.exe\\Explorer]", r"[Software\\Wine\\AppDefaults\\kamihlp.exe\\Explorer]", r"[Software\\Wine\\AppDefaults\\age.exe\\DllOverrides]", r"[Software\\Wine\\AppDefaults\\age.exe\\Locales]", r"[Control Panel\\International]", r"[Software\\Wine\\Fonts\\Replacements]"]:
        m = re.search(r"^" + re.escape(header) + r"(?: [0-9]+)?\n((?:(?!\[).*\n)*)", user_reg, re.MULTILINE)
        sections[header] = [l for l in (m.group(1).strip().splitlines() if m else []) if l and not l.startswith("#")]
    wow = os.path.join(PREFIX, "drive_c", "windows", "system32", "wow64cpu.dll")
    font_dir = os.path.join(PREFIX, "drive_c", "windows", "Fonts")
    font_files = []
    if os.path.isdir(font_dir):
        for fn in sorted(os.listdir(font_dir)):
            if fn.lower().endswith((".ttf", ".ttc", ".otf", ".fon")):
                fp = os.path.join(font_dir, fn)
                st = os.stat(fp)
                font_files.append({"name": fn, "size": st.st_size, "sha256": sha256_file(fp) if st.st_size > 100000 else None})
    snap = {
        "ts": now_iso(),
        "prefix": PREFIX,
        "wine_version": wine_ver,
        "wow64cpu": {"prefix_sha256": sha256_file(wow) if os.path.isfile(wow) else None, "patched_sha256": sha256_file(WOW64CPU_PATCHED) if os.path.isfile(WOW64CPU_PATCHED) else None, "stock_sha256": sha256_file(WOW64CPU_STOCK) if os.path.isfile(WOW64CPU_STOCK) else None, "patched_active": os.path.isfile(wow) and os.path.isfile(WOW64CPU_PATCHED) and sha256_file(wow) == sha256_file(WOW64CPU_PATCHED)},
        "crash_marker": marker_state(),
        "save_dir": save_dir(),
        "save_files": list_save_files(),
        "registry_sections": sections,
        "font_files": font_files,
        "font_profile": (run.state.get("font_profile") if run is not None and run.state.get("font_profile") else DEFAULT_FONT_PROFILE),
        "font_replacements_expected": FONT_PROFILES[(run.state.get("font_profile") if run is not None and run.state.get("font_profile") else DEFAULT_FONT_PROFILE)]["replacements"],
        "prefix_processes": capture_env_scan(),
        "game_hashes": {"age.exe": sha256_file(os.path.join(GAME_DIR, "age.exe")) if os.path.isfile(os.path.join(GAME_DIR, "age.exe")) else None, "agerc.dll": sha256_file(os.path.join(GAME_DIR, "agerc.dll")) if os.path.isfile(os.path.join(GAME_DIR, "agerc.dll")) else None},
    }
    return snap


def environment_info():
    res = run_cmd(["sw_vers"], timeout=10)["output"].strip()
    uname = run_cmd(["uname", "-a"], timeout=10)["output"].strip()
    tools = {}
    for t in ["i686-w64-mingw32-gcc", "x86_64-w64-mingw32-gcc", "tesseract", "ffmpeg", "sips"]:
        p = shutil.which(t)
        tools[t] = p
    return {
        "ts": now_iso(),
        "host": {"sw_vers": res, "uname": uname, "machine": os.uname().machine},
        "python": sys.version.split()[0],
        "repo": ROOT,
        "wine": {"dir": WINE_DIR, "version": run_cmd([WINE, "--version"], env=base_env(), timeout=15)["output"].strip() if os.path.isfile(WINE) else None},
        "tools": tools,
        "repo_git": run_cmd(["git", "-C", ROOT, "rev-parse", "--short", "HEAD"], timeout=10)["output"].strip(),
    }


def read_hook_summary(run):
    p = run.hook_log
    text = read_text(p)
    lines = [l.strip() for l in text.splitlines() if l.strip()]
    flags = {
        "attached": any("kamihook attached" in l for l in lines),
        "iat_patched": any("IAT patched module=age.exe" in l for l in lines),
        "d3d9_hooked": any("d3d9 vtable hooked" in l for l in lines),
        "device_hooked": any("device vtable hooked" in l for l in lines),
        "present": any("first Present intercepted" in l for l in lines),
        "present_ex": any("first PresentEx intercepted" in l for l in lines),
        "endscene": any("first EndScene intercepted" in l for l in lines),
        "swapchain": any("first swapchain Present intercepted" in l for l in lines),
    }
    ticks = [int(m.group(1)) for l in lines for m in [re.match(r"\[(\d+)\]", l)] if m]
    return {"path": p, "exists": os.path.isfile(p), "lines": lines, "flags": flags, "first_tick": ticks[0] if ticks else None, "last_tick": ticks[-1] if ticks else None, "size": os.path.getsize(p) if os.path.isfile(p) else 0}


def unix_game_stats():
    res = run_cmd(["ps", "-ax", "-o", "pid,pcpu,pmem,rss,etime,time,state,command"], timeout=10)
    out = []
    for line in res["output"].splitlines()[1:]:
        if "age.exe" in line and "grep" not in line and "e2e.py" not in line and "kamihlp" not in line:
            parts = line.split(None, 7)
            if len(parts) >= 8 and parts[0].isdigit():
                out.append({"unix_pid": int(parts[0]), "pcpu": float(parts[1]), "pmem": float(parts[2]), "rss_kb": int(parts[3]), "elapsed": parts[4], "cputime": parts[5], "state": parts[6], "command": parts[7][:200]})
    return out


def windows_tree(run, children=True, desktop=None):
    args = ["windows"]
    if children:
        args.append("--children")
    if desktop:
        args += ["--desktop", desktop]
    res = helper(run, *args)
    return res["result"] if res.get("result") else {"ok": False, "error": res.get("stderr") or res.get("stdout")}


def find_window(win_data, cls=GAME_CLASS, exe_suffix="age.exe"):
    if not win_data:
        return None
    for w in win_data.get("windows", []):
        if w.get("class") == cls and (not exe_suffix or w.get("exe", "").replace("\\", "/").endswith(exe_suffix)):
            return w
    return None


def get_game_window(run):
    wt = windows_tree(run, children=False)
    w = find_window(wt)
    return w, wt


def crash_scan(run, allow_helper=True):
    log_path = run.state.get("wine_log") or run.game_log
    log_text = read_tail(log_path, 600000)
    info = {"detected": False, "kind": None, "evidence": [], "cxx_exception": None, "exception_code": None, "winedbg_dialog": None, "wine_log_path": run.game_log, "marker": marker_state()}
    for line in log_text.splitlines():
        if "Unhandled page fault" in line:
            info["detected"] = True
            info["kind"] = "page_fault"
            info["evidence"].append(line.strip()[:300])
            if "wow64cpu" in line or "1239" in line or "1249" in line:
                info["kind"] = "page_fault_wow64cpu_rosetta"
        elif "Unhandled exception 0x" in line:
            info["detected"] = True
            info["kind"] = info["kind"] or "unhandled_exception"
            m = re.search(r"Unhandled exception (0x[0-9a-fA-F]+)", line)
            if m:
                info["exception_code"] = m.group(1)
            info["evidence"].append(line.strip()[:300])
        elif "Exception frame is not in stack limits" in line:
            info["detected"] = True
            info["kind"] = info["kind"] or "seh_invalid_frame"
            info["evidence"].append(line.strip()[:300])
    if "e06d7363" in log_text.lower() or (info.get("exception_code") == "0x40000015"):
        info["cxx_exception"] = True
    wt = windows_tree(run, children=True) if allow_helper else {"windows": []}
    dialogs = []
    for w in (wt.get("windows") or []):
        exe = w.get("exe", "").replace("\\", "/").split("/")[-1].lower()
        if exe == "winedbg.exe" or (w.get("class") == "#32770" and w.get("title") in ("Program Error", "Wine Error")):
            dialogs.append(w)
    if dialogs:
        info["detected"] = True
        info["kind"] = info["kind"] or "winedbg_dialog"
        info["winedbg_dialog"] = {"hwnd": dialogs[0].get("hwnd"), "title": dialogs[0].get("title"), "class": dialogs[0].get("class"), "exe": dialogs[0].get("exe"), "pid": dialogs[0].get("pid"), "children": [{"class": c.get("class"), "title": c.get("title"), "rect": c.get("rect")} for c in dialogs[0].get("children", [])]}
        for c in dialogs[0].get("children", []):
            if c.get("title"):
                info["evidence"].append(f"dialog: {c.get('title')}")
    uv = unix_game_stats()
    if not uv and info.get("detected"):
        info["game_process"] = "exited"
    if allow_helper:
        games = helper(run, "processes", "--filter", "age.exe").get("result") or {}
        info["wine_processes"] = games.get("processes", [])
        info["foreground"] = helper(run, "foreground").get("result")
    else:
        info["wine_processes"] = []
        info["foreground"] = None
    info["unix_processes"] = uv
    info["prefix_processes"] = capture_env_scan()
    return info


def sample_state(run, step="sample", source="auto"):
    fg = helper(run, "foreground").get("result") or {}
    hook = read_hook_summary(run)
    latest = os.path.join(run.capture, "latest.bmp")
    sample = {
        "ts": now_iso(),
        "ts_ms": now_ms(),
        "step": step,
        "source": source,
        "foreground": {"hwnd": fg.get("hwnd"), "pid": fg.get("pid"), "class": fg.get("class"), "title": fg.get("title"), "exe": (fg.get("exe") or "").replace("\\", "/").split("/")[-1], "cursor": fg.get("cursor")},
        "unix_processes": unix_game_stats(),
        "prefix_processes": capture_env_scan(),
        "crash_marker": marker_state(),
        "hook_present": hook["flags"]["present"],
        "latest_bmp": {"exists": os.path.isfile(latest), "size": os.path.getsize(latest) if os.path.isfile(latest) else None, "mtime": os.path.getmtime(latest) if os.path.isfile(latest) else None},
        "wine_log_bytes": os.path.getsize(run.game_log) if os.path.isfile(run.game_log) else None,
    }
    with open(run.samples_path, "a", encoding="utf-8") as f:
        f.write(json.dumps(sample, ensure_ascii=False, default=str) + "\n")
    return sample


class Sampler:
    def __init__(self, run, step="scenario", interval=1.5):
        self.run = run
        self.step = step
        self.interval = interval
        self.stop_event = threading.Event()
        self.thread = threading.Thread(target=self.loop, daemon=True)
        self.count = 0

    def start(self):
        self.thread.start()

    def loop(self):
        while not self.stop_event.wait(self.interval):
            try:
                sample_state(self.run, step=self.step, source="sampler")
                self.count += 1
            except Exception:
                pass

    def stop(self):
        self.stop_event.set()
        self.thread.join(timeout=3)


class WineLogReader:
    def __init__(self, stream, path, max_bytes):
        self.stream = stream
        self.path = path
        self.max_bytes = max_bytes
        self.written = 0
        self.total = 0
        self.truncated = False
        self.started_at = now_iso()
        self.last_read_at = None
        self.done = threading.Event()
        self.thread = threading.Thread(target=self.loop, daemon=True)

    def start(self):
        self.thread.start()

    def loop(self):
        os.makedirs(os.path.dirname(self.path), exist_ok=True)
        with open(self.path, "ab") as f:
            while True:
                chunk = self.stream.read(65536)
                if not chunk:
                    break
                self.total += len(chunk)
                if self.written < self.max_bytes:
                    take = chunk[: self.max_bytes - self.written]
                    f.write(take)
                    f.flush()
                    self.written += len(take)
                if self.total > self.written and not self.truncated:
                    self.truncated = True
                    f.write(b"\n[log truncated by e2e harness: max bytes reached]\n")
                    f.flush()
                self.last_read_at = now_iso()
        self.done.set()

    def stop(self, timeout=3):
        self.thread.join(timeout=timeout)
        return {"written_bytes": self.written, "total_bytes": self.total, "truncated": self.truncated, "started_at": self.started_at, "last_read_at": self.last_read_at}


def start_game(run, args, winedebug="default", winedebug_custom=None, max_log_mb=200, attempts=3):
    ev = run.events
    preset = winedebug
    wd = winedebug_custom if preset == "custom" and winedebug_custom else WINEDEBUG_PRESETS.get(preset, WINEDEBUG_PRESETS["default"])
    if preset == "trace" and max_log_mb == 200:
        max_log_mb = 400
    prof_name = getattr(args, "font_profile", None) or run.state.get("font_profile") or DEFAULT_FONT_PROFILE
    run.state["font_profile"] = prof_name
    ensure_prefix(run, profile_name=prof_name)
    stop_prefix(run, reason="pre-start-clean")
    patch_e2e_registry(ev, prof_name)
    install_profile_fonts(prof_name, ev)
    install_patched_wow64cpu(ev)
    clear_e2e_game_display_config(ev)
    clean_marker(ev)
    for name in os.listdir(run.capture):
        try:
            os.remove(os.path.join(run.capture, name))
        except OSError:
            pass
    with open(os.path.join(run.capture, "latest.on"), "w") as f:
        f.write("1")
    attempt_results = []
    for attempt in range(1, attempts + 1):
        emit(ev, "launch_attempt", "INFO", step="launch", attempt=attempt, winedebug=preset, winedebug_string=wd, max_log_bytes=max_log_mb * 1024 * 1024)
        clean_marker()
        log_path = run.game_log if attempt == 1 else os.path.join(run.logs, f"wine-game-attempt{attempt}.log")
        if os.path.isfile(log_path):
            os.remove(log_path)
        env = base_env(extra={"WINEDEBUG": wd, "KAMI_CAPTURE_DIR": win_path(run.capture)})
        logf = open(log_path, "wb")
        t0 = time.time()
        proc = subprocess.Popen([WINE, "age.exe"], cwd=GAME_DIR, env=env, stdout=subprocess.PIPE, stderr=subprocess.STDOUT)
        reader = WineLogReader(proc.stdout, log_path, max_log_mb * 1024 * 1024)
        reader.start()
        time.sleep(0.15)
        inj = helper(run, "inject", "--process", "age.exe", "--dll", win_path(HOOK_DLL), "--timeout", "6000")
        emit(ev, "hook_inject", "INFO", step="launch", attempt=attempt, ok=inj["ok"], result=inj.get("result"), duration_ms=inj["duration_ms"])
        rendered = False
        failure = "timeout_waiting_present"
        window_seen = False
        deadline = time.time() + 25
        while time.time() < deadline:
            time.sleep(0.25)
            hook = read_hook_summary(run)
            if hook["flags"]["present"]:
                rendered = True
                failure = None
                break
            if not window_seen:
                w = find_window(windows_tree(run, children=False))
                if w:
                    window_seen = True
            crash = crash_scan_quick(run, log_path)
            if crash:
                failure = crash
                break
            if proc.poll() is not None and not hook["flags"]["present"]:
                failure = "process_exited"
                break
        dt = round(time.time() - t0, 2)
        attempt_rec = {"attempt": attempt, "rendered": rendered, "failure": failure, "duration_s": dt, "wine_log": log_path, "inject": inj.get("result"), "window_seen": window_seen, "pid": proc.pid}
        if rendered:
            hook = read_hook_summary(run)
            w, wt = get_game_window(run)
            attempt_rec["window"] = {"hwnd": w.get("hwnd"), "title": w.get("title"), "rect": w.get("rect"), "client": w.get("client")} if w else None
            run.state.update({"wine_debug": preset, "wine_debug_string": wd, "wine_log": log_path, "game_unix_pid": proc.pid, "attempt": attempt, "attempts": attempt_results + [attempt_rec], "started_at": run.state.get("started_at") or now_iso(), "max_log_bytes": max_log_mb * 1024 * 1024})
            run.state["reader"] = None
            run.state["log_reader_state"] = {"written_bytes": reader.written, "total_bytes": reader.total, "truncated": reader.truncated, "started_at": reader.started_at, "last_read_at": None}
            run._proc = proc
            run._reader = reader
            run.save_state()
            emit(ev, "launch_success", "INFO", step="launch", attempt=attempt, duration_s=dt, unix_pid=proc.pid, window=attempt_rec["window"], hook_inject=inj.get("result"))
            return {"rendered": True, "attempts": attempt_results + [attempt_rec], "window": attempt_rec["window"], "pid": proc.pid, "wine_log": log_path}
        attempt_results.append(attempt_rec)
        emit(ev, "launch_attempt_failed", "WARN", step="launch", attempt=attempt, failure=failure, duration_s=dt, wine_log=log_path)
        try:
            proc.terminate()
        except Exception:
            pass
        stop_prefix(run, reason=f"launch-attempt-{attempt}-failed")
        try:
            reader.thread.join(timeout=1)
        except Exception:
            pass
        clean_marker(ev)
    run.state.update({"wine_debug": preset, "wine_debug_string": wd, "wine_log": run.game_log, "attempts": attempt_results, "started_at": run.state.get("started_at") or now_iso()})
    run.save_state()
    emit(ev, "launch_failed", "ERROR", step="launch", attempts=attempt_results)
    return {"rendered": False, "attempts": attempt_results}


def crash_scan_quick(run, log_path=None):
    p = log_path or run.game_log
    text = read_tail(p, 65536)
    for line in text.splitlines():
        if "Unhandled page fault" in line or "Unhandled exception 0x" in line or "Exception frame is not in stack limits" in line:
            return line.strip()[:200]
    return None


def convert_bmp_to_png(bmp_path, png_path):
    r = run_cmd(["ffmpeg", "-y", "-loglevel", "error", "-i", bmp_path, png_path], timeout=30)
    if r["rc"] != 0 or not os.path.isfile(png_path):
        r2 = run_cmd(["sips", "-s", "format", "png", bmp_path, "--out", png_path], timeout=30)
        if r2["rc"] != 0:
            return False
    return os.path.isfile(png_path)


def bmp_info(path):
    try:
        with open(path, "rb") as f:
            hdr = f.read(54)
        if len(hdr) < 54 or hdr[:2] != b"BM":
            return None
        w = int.from_bytes(hdr[18:22], "little", signed=True)
        h = int.from_bytes(hdr[22:26], "little", signed=True)
        bpp = int.from_bytes(hdr[28:30], "little")
        return {"width": w, "height": abs(h), "bpp": bpp, "bytes": os.path.getsize(path)}
    except OSError:
        return None


def run_ocr(png_path, timeout=25):
    tess = shutil.which("tesseract")
    if not tess:
        return {"available": False, "text": None}
    r = run_cmd([tess, png_path, "stdout", "-l", "eng+jpn", "--psm", "3"], timeout=timeout)
    text = r["output"]
    norm = re.sub(r"[ \t]+", " ", text)
    norm = "\n".join(l.strip() for l in norm.splitlines() if l.strip())
    return {"available": True, "rc": r["rc"], "text": norm, "duration_ms": r["duration_ms"]}


def bmp_stats(bmp_path):
    try:
        with open(bmp_path, "rb") as f:
            data = f.read()
        if len(data) < 54 or data[:2] != b"BM":
            return None
        off = int.from_bytes(data[10:14], "little")
        w = int.from_bytes(data[18:22], "little", signed=True)
        h = int.from_bytes(data[22:26], "little", signed=True)
        bpp = int.from_bytes(data[28:30], "little")
        if w <= 0 or h == 0 or bpp not in (24, 32):
            return None
        ah = abs(h)
        step = max(1, (w * ah) // 60000)
        nonblack = 0
        bright = 0
        total = 0
        luma_sum = 0.0
        bpp_bytes = bpp // 8
        row_size = ((w * bpp_bytes + 3) // 4) * 4
        idx = 0
        for y in range(0, ah, max(1, int((step) ** 0.5))):
            row_off = off + y * row_size
            for x in range(0, w, max(1, int((step) ** 0.5))):
                p = row_off + x * bpp_bytes
                if p + 2 >= len(data):
                    continue
                b, g, r = data[p], data[p + 1], data[p + 2]
                l = 0.2126 * r + 0.7152 * g + 0.0722 * b
                luma_sum += l
                total += 1
                if l > 16:
                    nonblack += 1
                if l > 128:
                    bright += 1
        return {"width": abs(w), "height": ah, "bpp": bpp, "sampled_pixels": total, "mean_luma": round(luma_sum / total, 2) if total else 0, "nonblack_ratio": round(nonblack / total, 4) if total else 0, "bright_ratio": round(bright / total, 4) if total else 0}
    except Exception:
        return None


def run_ocr_crop(png_path, crop_kind="dialogue", timeout=25):
    tess = shutil.which("tesseract")
    ffmpeg = shutil.which("ffmpeg")
    if not tess or not ffmpeg:
        return None
    vf, lang, psm = OCR_CROP_DIALOGUE if crop_kind == "dialogue" else OCR_CROP_SETTINGS
    tmp_dir = os.path.join(os.path.dirname(os.path.dirname(png_path)), "capture-work")
    os.makedirs(tmp_dir, exist_ok=True)
    tmp_png = os.path.join(tmp_dir, f"ocr-{crop_kind}-{os.getpid()}-{int(time.time() * 1000) % 100000}.png")
    r = run_cmd([ffmpeg, "-y", "-loglevel", "error", "-i", png_path, "-vf", vf, tmp_png], timeout=20)
    if r["rc"] != 0 or not os.path.isfile(tmp_png):
        return None
    try:
        r2 = run_cmd([tess, tmp_png, "stdout", "-l", lang, "--psm", psm], timeout=timeout)
        text = r2["output"]
        lines = [re.sub(r"\s+", " ", l).strip() for l in text.splitlines()]
        lines = [l for l in lines if l]
        return {"ok": r2["rc"] == 0, "text": "\n".join(lines), "flat": " ".join(lines), "duration_ms": r2["duration_ms"]}
    finally:
        try:
            os.remove(tmp_png)
        except OSError:
            pass


def run_ocr_full_psm11(png_path, timeout=25):
    tess = shutil.which("tesseract")
    if not tess:
        return None
    r = run_cmd([tess, png_path, "stdout", "-l", "eng", "--psm", "11"], timeout=timeout)
    lines = [re.sub(r"\s+", " ", l).strip() for l in r["output"].splitlines()]
    lines = [l for l in lines if l and not l.lower().startswith("estimating resolution")]
    return {"ok": r["rc"] == 0, "text": "\n".join(lines), "flat": " ".join(lines), "duration_ms": r["duration_ms"]}


SETTINGS_KEYWORDS = ["gamesetting", "setting", "difficulty", "inheritfrom", "cleardata", "clearydata", "extramaps", "extradungeons", "gamechanges", "bonuscharacters", "newgameplus", "newgame", "begingame", "version20", "extra", "begin", "default", "hard", "normal"]


def looks_like_settings_screen(*texts):
    combined = norm_text(" ".join(t for t in texts if t))
    hits = [k for k in SETTINGS_KEYWORDS if k in combined]
    strong = [k for k in hits if k not in ("default", "hard", "normal", "begin", "extra", "newgame")]
    return len(strong) >= 1 and len(hits) >= 2, hits


def alnum_count(text):
    return len(re.sub(r"[^A-Za-z0-9]+", "", text or ""))


def norm_text(text):
    return re.sub(r"[^a-z0-9]+", "", (text or "").lower())


def looks_like_dialogue(text):
    if not text:
        return False
    if alnum_count(text) < 20:
        return False
    words = re.findall(r"[A-Za-z]{4,}", text)
    return len(words) >= 4


def font_check(run, use_helper=True, profile_name=None):
    prof_name = profile_name or ((run.state.get("font_profile") if run is not None else None) or DEFAULT_FONT_PROFILE)
    prof = FONT_PROFILES[prof_name]
    snap = prefix_snapshot(run)
    if use_helper:
        env_checked = helper(run, "envcheck", timeout=90)
    else:
        env_checked = {"ok": False, "result": {}}
    ec = env_checked.get("result") or {}
    fonts_dir = os.path.join(PREFIX, "drive_c", "windows", "Fonts")
    files = {}
    file_specs = [(fn, info["family"], info["sha256"]) for fn, info in prof["fonts"].items()] + [("ipaexg.ttf", "IPAexGothic", None), ("ipaexm.ttf", "IPAexMincho", None)]
    for fn, expect, expected_hash in file_specs:
        fp = os.path.join(fonts_dir, fn)
        h = sha256_file(fp) if os.path.isfile(fp) else None
        files[fn] = {"family": expect, "exists": os.path.isfile(fp), "size": os.path.getsize(fp) if os.path.isfile(fp) else None, "sha256": h, "expected_sha256": expected_hash, "hash_matches": (h == expected_hash) if expected_hash else bool(h)}
    repl_raw = snap["registry_sections"].get(r"[Software\\Wine\\Fonts\\Replacements]") or []
    repl = {}
    for line in repl_raw:
        m = re.match(r'^"([^"]+)"="([^"]+)"$', line)
        if m:
            repl[wine_reg_unescape(m.group(1))] = m.group(2)
    env_fonts = {f.get("requested"): f for f in ec.get("fonts", [])}
    checks = []
    for req, exp in profile_expected_fonts(prof_name):
        f = env_fonts.get(req)
        if req == exp:
            mapped = True
        else:
            mapped = repl.get(req) == exp
        glyph_ok = bool(f and all(g not in (0xFFFF, 0) for g in f.get("glyphs_jp", [])))
        fallback = bool(f and "Arial Unicode MS" in (f.get("selected") or ""))
        if use_helper:
            ok = bool(f and mapped and glyph_ok and not fallback)
        else:
            ok = bool(mapped)
        rec = {"requested": req, "expected_replacement": exp, "registry_mapping": repl.get(req), "registry_matches": mapped, "selected": f.get("selected") if f else None, "glyphs_jp": f.get("glyphs_jp") if f else None, "fallback_to_arial_unicode": fallback, "ok": ok}
        if f:
            rec.update({"tm_height": f.get("tm_height"), "tm_ascent": f.get("tm_ascent"), "tm_descent": f.get("tm_descent"), "tm_internal_leading": f.get("tm_internal_leading"), "tm_external_leading": f.get("tm_external_leading"), "tm_ave_char_width": f.get("tm_ave_char_width"), "sample_extent": f.get("sample_extent")})
        checks.append(rec)
    locale_ok = ec.get("acp") == 932 and ec.get("oemcp") == 932 and str(ec.get("system_lcid", "")).lower() == "0x0411"
    files_ok = all(files[fn]["exists"] and files[fn]["hash_matches"] for fn in prof["fonts"]) and files["ipaexg.ttf"]["exists"] and files["ipaexm.ttf"]["exists"]
    all_ok = bool(locale_ok and files_ok and all(c["ok"] for c in checks) and env_checked.get("ok"))
    out = {"ts": now_iso(), "profile": prof_name, "profile_label": prof["label"], "envcheck_ok": bool(env_checked.get("ok")), "locale": {"acp": ec.get("acp"), "oemcp": ec.get("oemcp"), "system_lcid": ec.get("system_lcid"), "user_lcid": ec.get("user_lcid"), "thread_lcid": ec.get("thread_lcid"), "ok": locale_ok}, "font_files": files, "font_files_ok": files_ok, "registry_replacements": repl, "font_checks": checks, "fonts_ok": all(c["ok"] for c in checks), "all_ok": all_ok}
    return out


def analyze_exception_log(run):
    cap = os.path.join(run.capture, "exception.log")
    if not os.path.isfile(cap):
        return {"present": False}
    text = read_text(cap)
    blocks = []
    cur = None
    for line in text.splitlines():
        if line.startswith("EXC "):
            if cur:
                blocks.append(cur)
            fields = dict(re.findall(r"(\w+)=([^\s]+)", line))
            cur = {"header": line, "code": fields.get("code"), "flags": fields.get("flags"), "addr": fields.get("addr"), "thread": fields.get("thread"), "params": fields.get("params"), "params_raw": {f"p{i}": v for i, v in re.findall(r"p(\d+)=(0x[0-9a-f]+)", line)}, "ebp_chain": [], "module_offsets": [], "font_path_strings": []}
        elif cur is not None:
            m = re.match(r"^\s*\[\s*\d+\]\s+ebp=0x([0-9a-f]+)\s+ret=0x([0-9a-f]+)", line)
            if m:
                ret = int(m.group(2), 16)
                entry = {"ret": f"0x{ret:08x}"}
                if 0x401000 <= ret < 0x700000:
                    entry["module"] = "age.exe"
                    entry["rva"] = hex(ret - 0x400000)
                cur["ebp_chain"].append(entry)
            if "logfont" in line or "invalid vector" in line or "Begin the game" in line or "font" in line.lower() or "ＭＳ" in line or "\\x82" in line:
                cur["font_path_strings"].append(line.strip()[:240])
    if cur:
        blocks.append(cur)
    text_all = text
    result = {"present": True, "path": cap, "blocks": blocks, "block_count": len(blocks), "cxx_exceptions": sum(1 for b in blocks if b["code"] == "0xe06d7363"), "fatal_app_exits": sum(1 for b in blocks if b["code"] == "0x40000015"), "access_violations": sum(1 for b in blocks if b["code"] == "0xc0000005"), "font_related_evidence": {"invalid_vector_subscript": "invalid vector<T> subscript" in text_all, "fullwidth_ms_gothic_logfont": "\\x82" in text_all or "ＭＳ" in text_all, "font_gdi_imports_in_throw_stack": any(b.get("ebp_chain") and any(e.get("rva") in ("0x517f8", "0x51bdd", "0x5bd86", "0x5c218", "0x5822c", "0x56921") for e in b.get("ebp_chain", [])) for b in blocks)}}
    return result


def next_shot_index(run):
    os.makedirs(run.screenshots, exist_ok=True)
    nums = []
    for name in os.listdir(run.screenshots):
        m = re.match(r"(\d+)-", name)
        if m:
            nums.append(int(m.group(1)))
    return (max(nums) + 1) if nums else 1


def take_screenshot(run, name, timeout=3.0, ocr=True, allow_latest=True, index=None, overwrite=False, note=None, settle_before=0.0, step=None, crop_ocr=None):
    ev = run.events
    t0 = time.time()
    if settle_before > 0:
        time.sleep(settle_before)
    os.makedirs(run.capture, exist_ok=True)
    os.makedirs(run.screenshots, exist_ok=True)
    idx = index if index is not None else next_shot_index(run)
    safe = re.sub(r"[^A-Za-z0-9_.-]+", "_", name)[:60] or "shot"
    png_path = os.path.join(run.screenshots, f"{idx:03d}-{safe}.png")
    txt_path = os.path.splitext(png_path)[0] + ".txt"
    source = "fresh"
    bmp_used = None
    req_name = f"req_{idx:03d}_{int(time.time() * 1000) % 1000000}.bmp"
    req_bmp = os.path.join(run.capture, req_name)
    req_path = os.path.join(run.capture, "capture.req")
    try:
        with open(req_path, "w", encoding="ascii") as f:
            f.write(req_name)
    except OSError:
        pass
    deadline = time.time() + timeout
    while time.time() < deadline:
        if os.path.isfile(req_bmp):
            bmp_used = req_bmp
            break
        time.sleep(0.03)
    if bmp_used is None:
        try:
            os.remove(req_path)
        except OSError:
            pass
        latest = os.path.join(run.capture, "latest.bmp")
        if allow_latest and os.path.isfile(latest) and os.path.getsize(latest) > 1000:
            source = "latest_cached"
            bmp_used = os.path.join(run.capture, f"fallback_{idx:03d}_{int(time.time() * 1000) % 1000000}.bmp")
            try:
                shutil.copy2(latest, bmp_used)
            except OSError:
                bmp_used = latest
    info = {"name": name, "png": png_path, "rel_png": os.path.relpath(png_path, run.dir), "source": None, "ok": False, "ocr_excerpt": None, "ocr_text": None, "sha256": None, "width": None, "height": None, "note": note, "index": idx, "timeout_s": timeout}
    if bmp_used is None:
        info["error"] = "no_fresh_frame_and_no_cached_frame"
        emit(ev, "screenshot_failed", "WARN", step=step, name=name, timeout_s=timeout, duration_ms=int((time.time() - t0) * 1000))
        return info
    info["source"] = source
    bi = bmp_info(bmp_used) or {}
    info["width"], info["height"] = bi.get("width"), bi.get("height")
    info["stats"] = bmp_stats(bmp_used)
    if convert_bmp_to_png(bmp_used, png_path):
        info["ok"] = True
        info["sha256"] = sha256_file(png_path)
        info["bytes"] = os.path.getsize(png_path)
        if ocr:
            o = run_ocr(png_path)
            info["ocr_text"] = o.get("text")
            info["ocr_rc"] = o.get("rc")
            if o.get("text") is not None:
                with open(txt_path, "w", encoding="utf-8") as f:
                    f.write(o["text"] + "\n")
                flat = re.sub(r"\s+", " ", o["text"]).strip()
                info["ocr_excerpt"] = flat[:600]
            if crop_ocr in ("dialogue", "settings"):
                co = run_ocr_crop(png_path, crop_ocr)
                if co is not None:
                    info[f"{crop_ocr}_text"] = co["flat"]
                    info[f"{crop_ocr}_raw"] = co["text"]
                    with open(os.path.splitext(png_path)[0] + f".{crop_ocr}.txt", "w", encoding="utf-8") as f:
                        f.write(co["text"] + "\n")
                if crop_ocr == "settings":
                    po = run_ocr_full_psm11(png_path)
                    if po is not None:
                        info["settings_psm11_text"] = po["flat"]
                        with open(os.path.splitext(png_path)[0] + ".settings-psm11.txt", "w", encoding="utf-8") as f:
                            f.write(po["text"] + "\n")
    else:
        info["error"] = "convert_failed"
    for p in [req_bmp, bmp_used if source == "latest_cached" and bmp_used != os.path.join(run.capture, "latest.bmp") else None]:
        if p and os.path.isfile(p):
            try:
                os.remove(p)
            except OSError:
                pass
    info["duration_ms"] = int((time.time() - t0) * 1000)
    emit(ev, "screenshot", "INFO", step=step, name=name, ok=info["ok"], source=source, path=info["rel_png"], bytes=info.get("bytes"), width=info["width"], height=info["height"], sha256=(info["sha256"] or "")[:16], ocr_excerpt=info["ocr_excerpt"], crop_ocr=crop_ocr, crop_text=(info.get(f"{crop_ocr}_text") if crop_ocr else None), mean_luma=(info.get("stats") or {}).get("mean_luma"), duration_ms=info["duration_ms"])
    return info


def ocr_has(text, *patterns):
    if not text:
        return False
    norm = re.sub(r"[^a-z0-9]+", "", text.lower())
    for pat in patterns:
        p = re.sub(r"[^a-z0-9]+", "", pat.lower())
        if p and p in norm:
            return True
    return False


def click_at(run, x, y, button="left", double=False, hold=90, desktop=False, settle=0.7, capture_name=None, capture_timeout=3.0, ocr=True, step=None, note=None, window=None):
    ev = run.events
    w = window or (get_game_window(run)[0])
    ox = oy = 0
    win_info = None
    if w:
        win_info = {"hwnd": w.get("hwnd"), "pid": w.get("pid"), "class": w.get("class"), "title": w.get("title"), "rect": w.get("rect"), "client": w.get("client")}
        ox, oy = w["client"]["x"], w["client"]["y"]
    dx, dy = (x, y) if desktop else (x + ox, y + oy)
    fg_before = helper(run, "foreground").get("result")
    args = ["click", str(dx), str(dy), button]
    if double:
        args.append("double")
    args.append(str(hold))
    t0 = time.time()
    hr = helper(run, *args)
    res = hr.get("result") or {}
    duration = int((time.time() - t0) * 1000)
    event = {"step": step, "x": x, "y": y, "desktop_x": dx, "desktop_y": dy, "coordinate_space": "desktop" if desktop else "client", "button": button, "double": double, "hold_ms": hold, "ok": bool(res.get("ok")), "helper_args": hr["helper"], "duration_ms": duration, "sendinput_ok": res.get("sendinput_ok"), "sendinput_total": res.get("sendinput_total"), "win32_error": res.get("win32_error"), "cursor_before": res.get("cursor_before"), "cursor_after": res.get("cursor"), "foreground_before": {"hwnd": fg_before.get("hwnd"), "class": fg_before.get("class"), "title": fg_before.get("title")} if fg_before else None, "foreground_after": {"hwnd": res.get("foreground_hwnd"), "class": res.get("foreground_class"), "title": res.get("foreground_title")}, "target_window": win_info, "note": note}
    if capture_name:
        time.sleep(settle)
        shot = take_screenshot(run, capture_name, timeout=capture_timeout, ocr=ocr, step=step, settle_before=0)
        event["screenshot"] = shot.get("rel_png")
        event["after_sha256"] = shot.get("sha256")
        event["after_ocr_excerpt"] = shot.get("ocr_excerpt")
    emit(ev, "click", "INFO", **event)
    if capture_name:
        return {"click": res, "screenshot": shot, "event": event}
    return {"click": res, "event": event}


def key_press(run, keys, hold=30, settle=0.6, capture_name=None, capture_timeout=3.0, ocr=True, step=None, note=None):
    ev = run.events
    fg_before = helper(run, "foreground").get("result")
    args = ["key"] + list(keys) + [f"hold={hold}"]
    t0 = time.time()
    hr = helper(run, *args)
    res = hr.get("result") or {}
    event = {"step": step, "keys": list(keys), "hold_ms": hold, "ok": bool(res.get("ok")), "helper_args": hr["helper"], "duration_ms": int((time.time() - t0) * 1000), "sendinput_ok": res.get("sendinput_ok"), "sendinput_total": res.get("sendinput_total"), "win32_error": res.get("win32_error"), "foreground_before": {"hwnd": fg_before.get("hwnd"), "class": fg_before.get("class"), "title": fg_before.get("title")} if fg_before else None, "note": note}
    emit(ev, "key", "INFO", **event)
    if capture_name:
        time.sleep(settle)
        shot = take_screenshot(run, capture_name, timeout=capture_timeout, ocr=ocr, step=step)
        return {"key": res, "screenshot": shot, "event": event}
    time.sleep(settle)
    return {"key": res, "event": event}


def type_text(run, text, step=None):
    hr = helper(run, "type", text)
    res = hr.get("result") or {}
    emit(run.events, "type", "INFO", step=step, text=text, length=len(text), ok=bool(res.get("ok")), sendinput_ok=res.get("sendinput_ok"), sendinput_total=res.get("sendinput_total"), win32_error=res.get("win32_error"), duration_ms=hr["duration_ms"])
    return res


def move_mouse(run, x, y, desktop=False, step=None):
    w = get_game_window(run)[0]
    ox, oy = (w["client"]["x"], w["client"]["y"]) if w else (0, 0)
    dx, dy = (x, y) if desktop else (x + ox, y + oy)
    res = helper(run, "move", str(dx), str(dy)).get("result") or {}
    emit(run.events, "move", "INFO", step=step, x=x, y=y, desktop_x=dx, desktop_y=dy, ok=bool(res.get("ok")), cursor=res.get("cursor"), sendinput_ok=res.get("sendinput_ok"), win32_error=res.get("win32_error"), duration_ms=None)
    return res


def analyze_wine_log(run):
    p = run.game_log
    out = {"path": p, "exists": os.path.isfile(p), "size_bytes": os.path.getsize(p) if os.path.isfile(p) else 0, "lines": 0, "levels": {}, "channels": {}, "notable": {}, "errors_non_harmless": [], "warnings_non_harmless": [], "truncated": bool((run.state.get("log_reader_state") or {}).get("truncated")), "reader": run.state.get("log_reader_state")}
    if not out["exists"]:
        return out
    pat = re.compile(r"^(?:[0-9a-f]+:)?(err|warn|fixme|trace):([a-z0-9_]+):(.*)$")
    notable_keys = {
        "unhandled_page_fault": "Unhandled page fault",
        "unhandled_exception": "Unhandled exception 0x",
        "seh_invalid_frame": "Exception frame is not in stack limits",
        "wow64cpu_fault": "wow64cpu.dll",
        "quit_winedbg": "starting debugger",
        "quartz_autoplug_fail": "quartz:autoplug Failed to create filter",
        "quartz_class_missing": "com_get_class_object",
        "vulkan_missing": "Wine was built without Vulkan support",
        "winebth": "winebth",
        "rpcss": "start_rpcss Failed to open RpcSs service",
        "display_settings": "NtUserChangeDisplaySettings",
        "explorer_display_settings": "initialize_display_settings Failed",
        "d3d_card_vendor": "wined3d_guess_card_vendor",
        "d3d_card_selector": "select_card_handler",
    }
    harmful = re.compile(r"Unhandled page fault|Unhandled exception 0x|Exception frame is not in stack limits|winedbg|Assertion failed|wine: ")
    harmless = re.compile(r"vulkan_init_once|winebth|start_rpcss Failed|NtUserChangeDisplaySettings|initialize_display_settings Failed|quartz:autoplug Failed to create filter for L\"MPEG-I Stream Splitter\"|com_get_class_object .*\{a8edbf98-2442-42c5-85a1-ab05a580df53\}|wined3d_guess_card_vendor|select_card_handler")
    seen_err = set()
    seen_warn = set()
    first_lines = {}
    with open(p, "rb") as f:
        for lineno, raw in enumerate(f, 1):
            if raw.startswith(b"[log truncated"):
                continue
            out["lines"] = lineno
            line = raw.decode("utf-8", errors="replace").rstrip("\r\n")
            m = pat.match(line)
            if m:
                lvl, ch, msg = m.group(1), m.group(2), m.group(3)
                out["levels"][lvl] = out["levels"].get(lvl, 0) + 1
                out["channels"][ch] = out["channels"].get(ch, 0) + 1
            for k, needle in notable_keys.items():
                if needle in line:
                    out["notable"][k] = out["notable"].get(k, 0) + 1
                    first_lines.setdefault(k, {"line": lineno, "text": line[:240]})
            if m and m.group(1) == "err" and not harmless.search(line):
                key = re.sub(r"[0-9a-f]{8,}", "<hex>", line[:160])
                if key not in seen_err and len(out["errors_non_harmless"]) < 25:
                    seen_err.add(key)
                    out["errors_non_harmless"].append({"line": lineno, "text": line[:240]})
            if m and m.group(1) == "warn" and not harmless.search(line) and not harmful.search(line):
                key = re.sub(r"[0-9a-f]{8,}", "<hex>", line[:160])
                if key not in seen_warn and len(out["warnings_non_harmless"]) < 25:
                    seen_warn.add(key)
                    out["warnings_non_harmless"].append({"line": lineno, "text": line[:240]})
    out["notable_first"] = first_lines
    out["crash_signature_present"] = any(k in out["notable"] for k in ["unhandled_page_fault", "unhandled_exception", "seh_invalid_frame"])
    analyze_ue = analyze_unhandled_cxx(run)
    if analyze_ue:
        out["cxx_exception"] = analyze_ue
    return out


def analyze_unhandled_cxx(run):
    p = run.game_log
    if not os.path.isfile(p):
        return None
    text = read_tail(p, 200000)
    if "0x40000015" not in text and "e06d7363" not in text.lower():
        return None
    age = os.path.join(GAME_DIR, "age.exe")
    info = {"exception_code": "0x40000015", "cxx_type_name": None, "throw_info_rva": None, "note": "STATUS_FATAL_APP_EXIT raised at 0x566C2A after an uncaught C++ exception (0xe06d7363)"}
    m = re.search(r"info\[2\]=(00000000005[0-9a-fA-F]{5}|005[0-9a-fA-F]{5})", text)
    if os.path.isfile(age):
        try:
            data = open(age, "rb").read()
            pe = int.from_bytes(data[0x3C:0x40], "little")
            nsec = int.from_bytes(data[pe + 6:pe + 8], "little")
            optsz = int.from_bytes(data[pe + 20:pe + 22], "little")
            opt = pe + 24
            secs = []
            so = opt + optsz
            for i in range(nsec):
                name, vsz, va, rsz, rp = int.from_bytes(data[so + i * 40:so + i * 40 + 8], "little"), 0, 0, 0, 0
                vsz, va, rsz, rp = [int.from_bytes(data[so + i * 40 + 8 + j:so + i * 40 + 12 + j], "little") for j in (0, 4, 8, 12)]
                secs.append((va, max(vsz, rsz), rp))
            def off(addr):
                rva = addr - 0x400000
                for va, sz, rp in secs:
                    if va <= rva < va + sz:
                        return rp + (rva - va)
                return None
            def cstr(addr):
                o = off(addr)
                if o is None:
                    return None
                e = data.index(b"\0", o)
                return data[o:e].decode("latin1")
            candidates = []
            for mm in re.finditer(r"info\[2\]=(0*([0-9a-fA-F]{6,8}))", text):
                v = int(mm.group(2), 16)
                if 0x400000 <= v < 0x700000:
                    candidates.append(v)
            for ti in candidates[-3:]:
                o = off(ti)
                if o is None or o + 16 > len(data):
                    continue
                attrs, unwind, fwd, cta = [int.from_bytes(data[o + j:o + j + 4], "little") for j in (0, 4, 8, 12)]
                o2 = off(cta) if cta else None
                if o2 is None:
                    continue
                cnt = int.from_bytes(data[o2:o2 + 4], "little")
                names = []
                if 0 < cnt <= 16:
                    for i in range(cnt):
                        p2 = int.from_bytes(data[o2 + 4 + i * 4:o2 + 8 + i * 4], "little")
                        o3 = off(p2)
                        if o3 is None:
                            continue
                        ptype = int.from_bytes(data[o3 + 4:o3 + 8], "little")
                        nm = cstr(ptype + 8) if off(ptype + 8) is not None else None
                        if nm:
                            names.append(nm)
                if names:
                    info["throw_info_rva"] = hex(ti - 0x400000)
                    info["cxx_catchable_types"] = names
                    for nm in names:
                        m2 = re.search(r"\?AV([A-Za-z0-9_@]+)", nm)
                        if m2:
                            raw = m2.group(1).replace("@std@@", "::std").replace("@", "::")
                            if "out_of_range" in raw:
                                info["cxx_type_name"] = "std::out_of_range"
                                break
                    if info["cxx_type_name"]:
                        break
        except Exception as e:
            info["analysis_error"] = str(e)
    return info


def collect_debug(run, step=None):
    ev = run.events
    dbg = run.debug
    os.makedirs(dbg, exist_ok=True)
    prefix_live = bool(capture_env_scan())
    if os.path.isfile(run.state_path):
        shutil.copy2(run.state_path, os.path.join(dbg, "state.json"))
    if prefix_live:
        win = windows_tree(run, children=True)
        write_json(os.path.join(dbg, "windows-tree.json"), win)
        procs = helper(run, "processes").get("result")
        write_json(os.path.join(dbg, "processes.json"), {"wine_processes": procs, "unix_age_processes": unix_game_stats(), "prefix_processes": capture_env_scan(), "other_wine_processes": other_wine_processes()})
    else:
        if not os.path.isfile(os.path.join(dbg, "windows-tree.json")):
            write_json(os.path.join(dbg, "windows-tree.json"), {"ok": None, "skipped": "prefix stopped before first snapshot", "windows": []})
        after_procs = {"wine_processes": None, "unix_age_processes": unix_game_stats(), "prefix_processes": capture_env_scan(), "other_wine_processes": other_wine_processes(), "note": "prefix stopped; live Wine process query skipped"}
        write_json(os.path.join(dbg, "processes-after-cleanup.json"), after_procs)
        if not os.path.isfile(os.path.join(dbg, "processes.json")):
            write_json(os.path.join(dbg, "processes.json"), after_procs)
    snap = prefix_snapshot(run)
    write_json(os.path.join(dbg, "prefix-state.json"), snap)
    write_json(os.path.join(dbg, "environment.json"), environment_info())
    analysis = analyze_wine_log(run)
    write_json(os.path.join(dbg, "wine-log-analysis.json"), analysis)
    crash = crash_scan(run, allow_helper=prefix_live)
    exc = analyze_exception_log(run)
    crash["exception_log"] = exc
    write_json(os.path.join(dbg, "crash-info.json"), crash)
    write_json(os.path.join(dbg, "exception-log-analysis.json"), exc)
    fc_path = os.path.join(dbg, "font-locale-check.json")
    if prefix_live:
        try:
            fc = font_check(run, use_helper=True)
            write_json(fc_path, fc)
        except Exception as e:
            emit(ev, "font_check_failed", "WARN", step=step, error=str(e))
    elif not os.path.isfile(fc_path):
        try:
            write_json(fc_path, font_check(run, use_helper=False))
        except Exception as e:
            emit(ev, "font_check_failed", "WARN", step=step, error=str(e))
    for src, dst in [(os.path.join(run.capture, "exception.log"), os.path.join(dbg, "exception.log")), (os.path.join(run.capture, "hook.log"), os.path.join(dbg, "hook.log")), (os.path.join(run.capture, "latest.meta"), os.path.join(dbg, "latest.meta"))]:
        if os.path.isfile(src):
            try:
                shutil.copy2(src, dst)
            except OSError:
                pass
    hook = read_hook_summary(run)
    write_json(os.path.join(dbg, "hook-summary.json"), hook)
    files = []
    for base, dirs, names in os.walk(dbg):
        for n in names:
            p = os.path.join(base, n)
            files.append({"path": os.path.relpath(p, run.dir), "bytes": os.path.getsize(p)})
    bundle = {"ts": now_iso(), "run_id": run.id, "run_dir": run.dir, "debug_dir": dbg, "files": files, "file_count": len(files), "wine_log_analysis_present": os.path.isfile(os.path.join(dbg, "wine-log-analysis.json")), "crash_detected": crash.get("detected")}
    write_json(os.path.join(dbg, "debug-manifest.json"), bundle)
    emit(ev, "collect_debug", "INFO", step=step, debug_dir=dbg, file_count=len(files), crash_detected=crash.get("detected"))
    return bundle


def wait_with_sampling(run, seconds, step=None):
    t0 = time.time()
    deadline = t0 + seconds
    while time.time() < deadline:
        time.sleep(min(0.5, max(0.0, deadline - time.time())))
    sample_state(run, step=step or "wait", source="wait")
    emit(run.events, "wait", "INFO", step=step, seconds=seconds, duration_ms=int((time.time() - t0) * 1000))


def status_data(run):
    if run is None:
        return {"active": False, "running": False, "hint": "no active run; run `e2e/e2e.py start` or `run-scenario`"}
    w, wt = get_game_window(run)
    fg = helper(run, "foreground").get("result")
    hook = read_hook_summary(run)
    crash = crash_scan(run) if os.path.isfile(run.game_log) else {"detected": False}
    procs_wine = helper(run, "processes").get("result") or {}
    age_procs = [p for p in procs_wine.get("processes", []) if p.get("exe", "").lower() == "age.exe"]
    winedbg_procs = [p for p in procs_wine.get("processes", []) if "winedbg" in p.get("exe", "").lower()]
    uv = unix_game_stats()
    latest = os.path.join(run.capture, "latest.bmp")
    logp = run.state.get("wine_log") or run.game_log
    data = {
        "active": True,
        "run_id": run.id,
        "run_dir": run.dir,
        "running": bool(w) and bool(uv),
        "started_at": run.state.get("started_at"),
        "wine_debug": run.state.get("wine_debug"),
        "game_window": {"hwnd": w.get("hwnd"), "pid": w.get("pid"), "class": w.get("class"), "title": w.get("title"), "rect": w.get("rect"), "client": w.get("client"), "visible": w.get("visible"), "foreground": w.get("foreground")} if w else None,
        "foreground": fg,
        "all_windows": [{"hwnd": x.get("hwnd"), "class": x.get("class"), "title": x.get("title"), "exe": (x.get("exe") or "").replace("\\", "/").split("/")[-1]} for x in (wt.get("windows") or []) if x.get("visible")],
        "wine_processes": {"age": age_procs, "winedbg": winedbg_procs},
        "unix_processes": uv,
        "prefix_processes": capture_env_scan(),
        "hook": {"flags": hook["flags"], "lines": hook["lines"], "first_tick": hook["first_tick"], "last_tick": hook["last_tick"]},
        "render_state": "present_intercepted" if hook["flags"]["present"] else ("device_hooked_waiting_present" if hook["flags"]["device_hooked"] else ("hook_attached_waiting_device" if hook["flags"]["attached"] else "no_hook")),
        "crash_marker": marker_state(),
        "crash": {"detected": crash.get("detected"), "kind": crash.get("kind"), "exception_code": crash.get("exception_code"), "cxx_exception": crash.get("cxx_exception"), "winedbg_dialog": bool(crash.get("winedbg_dialog")), "evidence": crash.get("evidence", [])[:4]},
        "wine_log": {"path": logp, "bytes": os.path.getsize(logp) if logp and os.path.isfile(logp) else 0, "truncated": bool((run.state.get("log_reader_state") or {}).get("truncated"))},
        "latest_frame": {"exists": os.path.isfile(latest), "bytes": os.path.getsize(latest) if os.path.isfile(latest) else None, "mtime": datetime.datetime.fromtimestamp(os.path.getmtime(latest)).astimezone().isoformat(timespec="seconds") if os.path.isfile(latest) else None},
        "screenshots": sorted(f for f in os.listdir(run.screenshots) if f.endswith(".png")) if os.path.isdir(run.screenshots) else [],
    }
    return data


def print_json(obj):
    print(json.dumps(obj, ensure_ascii=False, indent=2, default=str))


def finish_run(run, exit_status, result_extra=None, collect=True):
    reader = getattr(run, "_reader", None)
    if reader is not None:
        rs = reader.stop(timeout=2)
        st = run.state.get("log_reader_state") or {}
        st.update({"last_read_at": rs["last_read_at"], "truncated": rs["truncated"] or st.get("truncated", False), "written_bytes": max(rs["written_bytes"], st.get("written_bytes", 0)), "total_bytes": max(rs["total_bytes"], st.get("total_bytes", 0))})
        run.state["log_reader_state"] = st
        run.save_state()
    if collect:
        try:
            collect_debug(run, step="final")
        except Exception as e:
            emit(run.events, "collect_debug_failed", "ERROR", error=str(e))
    emit(run.events, "run_finished", "INFO", status=exit_status, result=result_extra)
    return exit_status


def cleanup_run(run, keep_running=False):
    if not keep_running:
        rec = stop_prefix(run, reason="cleanup")
    else:
        rec = {"skipped": True}
    return rec


def cmd_cleanup(args):
    run = load_active(events=None, run_dir=args.run_dir)
    if run is None:
        rec = stop_prefix(None, reason="cleanup-no-active-run")
        clear_active()
        print_json({"ok": True, "active": False, "cleanup": rec})
        return 0
    rec = cleanup_run(run, keep_running=args.keep_running)
    collect_debug(run, step="cleanup")
    if not args.keep_run:
        clear_active()
    print_json({"ok": True, "run_id": run.id, "run_dir": run.dir, "cleanup": rec})
    return 0


def cmd_setup(args):
    os.makedirs(RUNS, exist_ok=True)
    ev = Events(None)
    build = compile_helpers(ev, force=args.rebuild)
    if not build["ok"]:
        print_json({"ok": False, "stage": "build", "build": build})
        return 1
    pre = ensure_prefix(events=ev, prefix_update=args.update_prefix, profile_name=args.font_profile)
    snap = prefix_snapshot(None)
    print_json({"ok": True, "build": build, "prefix": pre, "snapshot": snap})
    return 0


def start_for_cli(args):
    run_dir, run_id = create_run_dir(args.run_id)
    run = Run(run_dir, run_id)
    set_active(run)
    emit(run.events, "run_created", "INFO", run_id=run.id, run_dir=run.dir, mode="cli")
    build = compile_helpers(run.events, force=False)
    if not build["ok"]:
        print_json({"ok": False, "stage": "build", "build": build})
        return 1, run
    res = start_game(run, args, winedebug=args.winedebug, winedebug_custom=args.winedebug_string, max_log_mb=args.max_log_mb, attempts=args.attempts)
    if res["rendered"]:
        s = Sampler(run, step="cli", interval=1.5)
        s.start()
        run._sampler = s
        run.state["sampler_started"] = True
        run.save_state()
    return res, run


def cmd_start(args):
    res, run = start_for_cli(args)
    out = {"ok": bool(res["rendered"]), "run_id": run.id, "run_dir": run.dir, "launch": res}
    if res["rendered"]:
        out["status"] = status_data(run)
    print_json(out)
    if not res["rendered"]:
        collect_debug(run, step="launch_failed")
        return 3
    return 0


def cmd_status(args):
    run = load_active(events=None, run_dir=args.run_dir)
    data = status_data(run)
    if args.json:
        print_json(data)
    else:
        if not data.get("active"):
            print("no active run")
            return 0
        print(f"run {data['run_id']} running={data['running']} render_state={data['render_state']} since={data['started_at']}")
        gw = data.get("game_window")
        if gw:
            print(f"window {gw['hwnd']} {gw['class']} '{gw['title']}' rect={gw['rect']} client={gw['client']} foreground={gw['foreground']}")
        fg = data.get("foreground") or {}
        print(f"foreground {fg.get('class')} '{fg.get('title')}' exe={fg.get('exe')}")
        for p in data.get("unix_processes", []):
            print(f"unix pid={p['unix_pid']} cpu={p['pcpu']}% rss={p['rss_kb']}KB etime={p['elapsed']}")
        print(f"crash={data['crash']['detected']} kind={data['crash']['kind']} marker={data['crash_marker']['exists']} screenshots={len(data['screenshots'])}")
    return 0


def cmd_windows(args):
    run = load_active(events=None, run_dir=args.run_dir)
    ev = run.events if run else None
    res = helper(run, "windows", *(["--children"] if args.children else []), *(["--desktop", args.desktop] if args.desktop else []))
    data = res.get("result") or {"ok": False, "error": res.get("stderr") or res.get("stdout")}
    if run:
        emit(ev, "windows_query", "INFO", children=args.children, ok=data.get("ok"), count=len(data.get("windows", [])))
        if args.save:
            write_json(os.path.join(run.debug, f"windows-{int(time.time())}.json"), data)
    print_json(data)
    return 0 if data.get("ok") else 1


def cmd_click(args):
    run = load_active(events=None, run_dir=args.run_dir)
    if run is None:
        print_json({"ok": False, "error": "no active run"})
        return 2
    res = click_at(run, args.x, args.y, button=args.button, double=args.double, hold=args.hold, desktop=args.desktop, settle=args.wait, capture_name=args.capture, capture_timeout=args.capture_timeout, ocr=not args.no_ocr, note=args.note)
    out = {"ok": bool((res["click"] or {}).get("ok")), "click": res["click"]}
    if "screenshot" in res:
        out["screenshot"] = res["screenshot"]
    print_json(out)
    return 0 if out["ok"] else 1


def cmd_key(args):
    run = load_active(events=None, run_dir=args.run_dir)
    if run is None:
        print_json({"ok": False, "error": "no active run"})
        return 2
    res = key_press(run, args.keys, hold=args.hold, settle=args.wait, capture_name=args.capture, capture_timeout=args.capture_timeout, ocr=not args.no_ocr, note=args.note)
    out = {"ok": bool((res["key"] or {}).get("ok")), "key": res["key"]}
    if "screenshot" in res:
        out["screenshot"] = res["screenshot"]
    print_json(out)
    return 0 if out["ok"] else 1


def cmd_type(args):
    run = load_active(events=None, run_dir=args.run_dir)
    if run is None:
        print_json({"ok": False, "error": "no active run"})
        return 2
    res = type_text(run, args.text)
    print_json({"ok": bool(res.get("ok")), "type": res})
    return 0 if res.get("ok") else 1


def cmd_move(args):
    run = load_active(events=None, run_dir=args.run_dir)
    if run is None:
        print_json({"ok": False, "error": "no active run"})
        return 2
    res = move_mouse(run, args.x, args.y, desktop=args.desktop)
    print_json({"ok": bool(res.get("ok")), "move": res})
    return 0 if res.get("ok") else 1


def cmd_wait(args):
    run = load_active(events=None, run_dir=args.run_dir)
    if run is not None:
        wait_with_sampling(run, args.seconds, step="cli-wait")
    else:
        time.sleep(args.seconds)
    print_json({"ok": True, "waited_s": args.seconds})
    return 0


def cmd_screenshot(args):
    run = load_active(events=None, run_dir=args.run_dir)
    if run is None:
        print_json({"ok": False, "error": "no active run"})
        return 2
    info = take_screenshot(run, args.name, timeout=args.timeout, ocr=not args.no_ocr, allow_latest=not args.no_latest, note=args.note)
    print_json(info)
    return 0 if info.get("ok") else 1


def cmd_logs(args):
    run = load_active(events=None, run_dir=args.run_dir)
    if run is None:
        print_json({"ok": False, "error": "no active run"})
        return 2
    which = args.which
    n = args.lines
    out = {"ok": True, "run_id": run.id}
    if which in ("wine", "all"):
        p = run.state.get("wine_log") or run.game_log
        out["wine"] = {"path": p, "tail": read_tail(p, 400000).splitlines()[-n:]}
    if which in ("hook", "all"):
        out["hook"] = {"path": run.hook_log, "tail": read_text(run.hook_log).splitlines()[-n:]}
    if which in ("events", "all"):
        p = run.events.jsonl_path
        lines = read_text(p).splitlines()[-n:]
        out["events"] = [json.loads(l) for l in lines if l.strip()]
    if which in ("samples", "all"):
        lines = read_text(run.samples_path).splitlines()[-n:]
        out["samples"] = [json.loads(l) for l in lines if l.strip()]
    if args.json:
        print_json(out)
    else:
        for key in ("wine", "hook"):
            if key in out:
                print(f"== {key}: {out[key]['path']}")
                for l in out[key]["tail"]:
                    print(l)
        if "events" in out:
            print("== events")
            for e in out["events"]:
                print(f"{e['ts']} {e['level']} {e['event']} " + json.dumps({k: v for k, v in e.items() if k not in ('ts', 'ts_ms', 'run_id', 'level', 'event', 'seq')}, ensure_ascii=False, default=str)[:300])
        if "samples" in out:
            print("== samples")
            for s in out["samples"]:
                print(json.dumps(s, ensure_ascii=False, default=str)[:300])
    return 0


def cmd_processes(args):
    run = load_active(events=None, run_dir=args.run_dir)
    res = helper(run, "processes", *(["--filter", args.filter] if args.filter else []))
    data = res.get("result") or {"ok": False}
    data["unix_age_processes"] = unix_game_stats()
    data["prefix_processes"] = capture_env_scan()
    data["other_wine_processes"] = other_wine_processes()
    print_json(data)
    return 0 if data.get("ok") else 1


def cmd_foreground(args):
    run = load_active(events=None, run_dir=args.run_dir)
    res = helper(run, "foreground")
    print_json(res.get("result") or {"ok": False, "error": res.get("stderr")})
    return 0 if res.get("ok") else 1


def cmd_screen(args):
    run = load_active(events=None, run_dir=args.run_dir)
    res = helper(run, "screen")
    print_json(res.get("result") or {"ok": False, "error": res.get("stderr")})
    return 0 if res.get("ok") else 1


def cmd_envcheck(args):
    run = load_active(events=None, run_dir=args.run_dir)
    res = helper(run, "envcheck")
    data = res.get("result") or {"ok": False, "error": res.get("stderr")}
    if run is not None:
        emit(run.events, "envcheck", "INFO", ok=data.get("ok"), acp=data.get("acp"), lcid=data.get("system_lcid"), fonts=[(f.get("requested"), f.get("selected")) for f in data.get("fonts", [])])
    print_json(data)
    return 0 if data.get("ok") else 1


def cmd_inspect(args):
    run = load_active(events=None, run_dir=args.run_dir)
    res = helper(run, "inspect", args.hwnd)
    print_json(res.get("result") or {"ok": False, "error": res.get("stderr")})
    return 0 if res.get("ok") else 1


def cmd_collect_debug(args):
    run = load_active(events=None, run_dir=args.run_dir)
    if run is None:
        print_json({"ok": False, "error": "no active run"})
        return 2
    bundle = collect_debug(run, step="cli")
    out = dict(bundle)
    out["ok"] = True
    out["wine_log_analysis"] = json.load(open(os.path.join(run.debug, "wine-log-analysis.json"), encoding="utf-8")) if os.path.isfile(os.path.join(run.debug, "wine-log-analysis.json")) else None
    out["crash_info"] = json.load(open(os.path.join(run.debug, "crash-info.json"), encoding="utf-8")) if os.path.isfile(os.path.join(run.debug, "crash-info.json")) else None
    print_json(out)
    return 0


def diagnose_crash(run, crash):
    exc = analyze_exception_log(run)
    la = analyze_wine_log(run)
    fc = None
    try:
        fc = font_check(run)
    except Exception:
        fc = None
    cxx = crash.get("cxx_exception") or la.get("cxx_exception")
    fe = exc.get("font_related_evidence", {}) if exc else {}
    font_related = bool(fe.get("font_gdi_imports_in_throw_stack") or fe.get("fullwidth_ms_gothic_logfont") or fe.get("invalid_vector_subscript"))
    parts = []
    if cxx:
        parts.append("uncaught C++ exception " + (cxx.get("cxx_type_name") or "std::exception") + " -> STATUS_FATAL_APP_EXIT (0x40000015) at age.exe+0x166c2a")
    if crash.get("exception_code") and crash.get("exception_code") != "0x40000015":
        parts.append("exception " + crash["exception_code"] + " kind=" + str(crash.get("kind")))
    if crash.get("kind") == "page_fault_wow64cpu_rosetta":
        parts.append("Rosetta/WoW64 wow64cpu thunk fault (WineHQ 60494); retry usually succeeds with patched prefix wow64cpu.dll")
    if font_related:
        parts.append("font-related: VEH backtrace shows the throw inside age.exe GDI font rendering (CreateFontIndirectA/GetGlyphOutlineA at age.exe+0x51340/0x51b70/0x5bd86/0x5c218) doing vector<FontEntry>::at(-1) after font lookup failed for LOGFONT face 'ＭＳ ゴシック' (not in the game's SHIFTJIS-enumerated font vector; missing full-width Japanese font replacement in prefix)")
    if la.get("notable", {}).get("quartz_autoplug_fail"):
        parts.append("Wine quartz also logs missing 'MPEG-I Stream Splitter' (winegstreamer not built); this is independent of the exception")
    if fc is not None:
        parts.append("prefix font/locale check all_ok=" + str(fc.get("all_ok")))
    reason = "; ".join(parts) or "; ".join(crash.get("evidence", [])[:2]) or "crash detected"
    return {"reason": reason, "cxx": cxx, "font_related": font_related, "font_evidence": fe, "exception_analysis": exc, "wine_log_analysis": la, "font_check_ok": fc.get("all_ok") if fc else None}


def run_scenario(args):
    run_dir, run_id = create_run_dir(args.run_id)
    run = Run(run_dir, run_id)
    set_active(run)
    ev = run.events
    scenario = args.scenario
    t_start = time.time()
    emit(ev, "run_created", "INFO", run_id=run.id, run_dir=run.dir, scenario=scenario, args={k: v for k, v in vars(args).items() if k not in ("func",)})
    result = {"run_id": run.id, "scenario": scenario, "status": "failed", "started_at": now_iso(), "finished_at": None, "duration_s": None, "milestones": [], "checks": [], "attempts": [], "story": {"reached": False, "blocked_at": None, "reason": None}, "crash": None, "cleanup": None, "artifacts": {}, "environment": None, "coords": UI_COORDS}
    sampler = None
    status = "failed"
    exit_code = 1
    try:
        result["environment"] = environment_info()
        write_json(os.path.join(run.debug, "environment.json"), result["environment"])
        build = compile_helpers(ev, force=args.rebuild)
        result["checks"].append({"name": "helpers_built", "passed": bool(build["ok"]), "details": {"built": [os.path.basename(b) for b in build["built"]], "errors": build["errors"]}})
        if not build["ok"]:
            raise RuntimeError("helper build failed")
        game_ok = os.path.isfile(os.path.join(GAME_DIR, "age.exe")) and os.path.isfile(os.path.join(GAME_DIR, "agerc.dll"))
        result["checks"].append({"name": "game_files_present", "passed": game_ok, "details": {"dir": GAME_DIR, "age_sha256": sha256_file(os.path.join(GAME_DIR, "age.exe")) if game_ok else None}})
        if not game_ok:
            raise RuntimeError("game files missing")
        stop_prefix(run, reason="scenario-preclean")
        run.state["font_profile"] = args.font_profile
        run.save_state()
        ensure_prefix(run, profile_name=args.font_profile)
        stop_prefix(run, reason="post-init-quiesce")
        patch_e2e_registry(ev, args.font_profile)
        install_profile_fonts(args.font_profile, ev)
        install_patched_wow64cpu(ev)
        snap0 = prefix_snapshot(run)
        fc0 = font_check(run, profile_name=args.font_profile)
        write_json(os.path.join(run.debug, "font-locale-check.json"), fc0)
        result["font_profile"] = args.font_profile
        result["font_check"] = {"profile": fc0["profile"], "profile_label": fc0["profile_label"], "all_ok": fc0["all_ok"], "locale": fc0["locale"], "font_files_ok": fc0["font_files_ok"], "fonts_ok": fc0["fonts_ok"], "font_files": {k: v for k, v in fc0["font_files"].items()}, "font_checks": fc0["font_checks"], "registry_replacements_count": len(fc0["registry_replacements"]), "registry_replacements": fc0["registry_replacements"], "path": "debug/font-locale-check.json"}
        result["checks"].append({"name": "isolated_prefix_ready", "passed": bool(os.path.isfile(os.path.join(PREFIX, "system.reg")) and snap0["wow64cpu"]["patched_active"]), "details": {"prefix": PREFIX, "wow64cpu_patched_active": snap0["wow64cpu"]["patched_active"], "wow64cpu_sha256": snap0["wow64cpu"]["prefix_sha256"], "marker_before": snap0["crash_marker"]}})
        result["checks"].append({"name": "fonts_and_locale_ok", "passed": bool(fc0["all_ok"]), "details": {"acp": fc0["locale"]["acp"], "oemcp": fc0["locale"]["oemcp"], "system_lcid": fc0["locale"]["system_lcid"], "font_files": {k: {"family": v["family"], "exists": v["exists"], "size": v["size"], "hash_matches": v["hash_matches"], "sha256": v["sha256"]} for k, v in fc0["font_files"].items()}, "fallbacks": [c["requested"] for c in fc0["font_checks"] if not c["ok"]], "report": "debug/font-locale-check.json"}})
        result["checks"].append({"name": "font_replacements_verified", "passed": bool(fc0["fonts_ok"]), "details": [{"requested": c["requested"], "mapped_to": c["registry_mapping"], "selected": c["selected"], "glyphs_jp": c["glyphs_jp"], "tm_height": c.get("tm_height"), "tm_ascent": c.get("tm_ascent"), "tm_descent": c.get("tm_descent"), "tm_ave_char_width": c.get("tm_ave_char_width"), "sample_extent": c.get("sample_extent"), "ok": c["ok"]} for c in fc0["font_checks"]]})
        emit(ev, "step", "INFO", step="launch", name="starting_game")
        launch = start_game(run, args, winedebug=args.winedebug, winedebug_custom=args.winedebug_string, max_log_mb=args.max_log_mb, attempts=args.attempts)
        result["attempts"] = launch["attempts"]
        result["checks"].append({"name": "game_renders_title_frame", "passed": bool(launch["rendered"]), "details": {"attempt_count": len(launch["attempts"]), "window": launch.get("window"), "attempts": [{k: a.get(k) for k in ("attempt", "rendered", "failure", "duration_s")} for a in launch["attempts"]]}})
        if not launch["rendered"]:
            result["milestones"].append({"id": "launch", "label": "Launch game", "reached": False, "notes": "game never reached Present interception"})
            result["story"].update({"reached": False, "blocked_at": "launch", "reason": "launch failed or crashed before first rendered frame"})
            status = "failed"
            raise ScenarioBlocked("launch failed")
        w, wt = get_game_window(run)
        result["checks"].append({"name": "game_window_present", "passed": bool(w and w.get("visible") and w.get("class") == GAME_CLASS), "details": {"window": {"hwnd": w.get("hwnd"), "class": w.get("class"), "title": w.get("title"), "rect": w.get("rect"), "client": w.get("client"), "visible": w.get("visible"), "foreground": w.get("foreground")} if w else None}})
        sampler = Sampler(run, step="scenario", interval=1.5)
        sampler.start()
        run._sampler = sampler
        emit(ev, "step", "INFO", step="title", name="waiting_for_title_menu")
        title_shot = None
        title_ok = False
        poll_deadline = time.time() + args.title_timeout
        poll_idx = 0
        while time.time() < poll_deadline:
            poll_idx += 1
            shot = take_screenshot(run, "title", timeout=2.5, ocr=not args.no_ocr, index=1, overwrite=True, step="title", note=f"poll {poll_idx}")
            title_shot = shot
            st = shot.get("stats") or {}
            ocr_hit = ocr_has(shot.get("ocr_text"), "New Game", "Alchemy Meister", "The God Captor", "Extra Stories", "Configuration", "Load Data")
            if shot.get("ok") and ((st.get("nonblack_ratio", 0) > 0.15 and st.get("mean_luma", 0) > 25) or ocr_hit):
                title_ok = True
                break
            crash = crash_scan_quick(run, run.game_log)
            if crash:
                break
            time.sleep(0.7)
        if title_ok and not args.no_ocr and args.settle_title > 0:
            time.sleep(args.settle_title)
            shot2 = take_screenshot(run, "title", timeout=2.5, ocr=not args.no_ocr, index=1, overwrite=True, step="title", note="settled title")
            if shot2.get("ok"):
                title_shot = shot2
        title_stats = (title_shot or {}).get("stats") or {}
        result["milestones"].append({"id": "title", "label": "Title screen", "reached": bool(title_ok), "screenshot": title_shot.get("rel_png") if title_shot else None, "ocr_excerpt": title_shot.get("ocr_excerpt") if title_shot else None, "stats": title_stats, "observed": "Alchemy Meister: The God Captor title screen with menu (Extra Stories / New Game / Load Data / Eushully's Room / Configuration / Quit)", "checks": ["non-black rendered frame with menu (mean_luma=%.1f, nonblack=%.2f)" % (title_stats.get("mean_luma", 0), title_stats.get("nonblack_ratio", 0))]})
        result["checks"].append({"name": "title_screen_visible", "passed": bool(title_ok), "details": {"screenshot": title_shot.get("rel_png") if title_shot else None, "source": title_shot.get("source") if title_shot else None, "stats": title_stats, "ocr_excerpt": title_shot.get("ocr_excerpt") if title_shot else None, "polls": poll_idx, "timeout_s": args.title_timeout}})
        if not title_ok:
            result["story"].update({"reached": False, "blocked_at": "title", "reason": "title screen not detected"})
            status = "failed"
            raise ScenarioBlocked("title not detected")
        emit(ev, "step", "INFO", step="new_game", name="clicking_new_game")
        settings_shot = None
        settings_found = False
        click_attempts = []
        nx, ny = UI_COORDS["new_game"]
        for attempt in range(1, args.ui_retries + 1):
            move_mouse(run, nx - 30, ny - 10, step="new_game")
            time.sleep(0.25)
            res = click_at(run, nx, ny, hold=90, settle=0.9, step="new_game", note=f"click New Game attempt {attempt}")
            click_attempts.append({"attempt": attempt, "click": res["click"]})
            poll_deadline = time.time() + 5.0
            while time.time() < poll_deadline:
                shot = take_screenshot(run, "new-game-settings", timeout=1.2, ocr=not args.no_ocr, index=2, overwrite=True, step="new_game", note=f"after click attempt {attempt}", crop_ocr="settings")
                settings_shot = shot
                stext = shot.get("settings_text") or ""
                ftext = shot.get("ocr_text") or ""
                ptext = shot.get("settings_psm11_text") or ""
                st = shot.get("stats") or {}
                looks_settings, settings_hits = looks_like_settings_screen(stext, ftext, ptext)
                shot["settings_hits"] = settings_hits
                if shot.get("ok") and looks_settings and (st.get("nonblack_ratio", 0) > 0.15):
                    settings_found = True
                    break
                if not args.no_ocr and not looks_settings:
                    time.sleep(0.5)
                    continue
                break
            if settings_found:
                break
            crash = crash_scan(run)
            if crash.get("detected"):
                break
            time.sleep(0.4)
        result["milestones"].append({"id": "new_game_settings", "label": "New Game configuration screen", "reached": bool(settings_found), "screenshot": settings_shot.get("rel_png") if settings_shot else None, "ocr_excerpt": settings_shot.get("ocr_excerpt") if settings_shot else None, "settings_text": settings_shot.get("settings_text") if settings_shot else None, "observed": "Game Setting screen: Version 2.0 Extra Maps / Game Changes / Bonus Characters, Game Setting Difficulty Normal/Hard, Inherit From Clear Data, New Game+ Bonus, buttons Begin Game / Back / Default", "checks": ["UI transition from title after clicking New Game", "settings-screen OCR matched", "static screen captured from cached latest frame when Present paused"], "click_attempts": len(click_attempts)})
        result["checks"].append({"name": "new_game_screen_reached", "passed": bool(settings_found), "details": {"screenshot": settings_shot.get("rel_png") if settings_shot else None, "source": settings_shot.get("source") if settings_shot else None, "settings_text": settings_shot.get("settings_text") if settings_shot else None, "settings_psm11_text": settings_shot.get("settings_psm11_text") if settings_shot else None, "settings_hits": settings_shot.get("settings_hits") if settings_shot else None, "ocr_excerpt": settings_shot.get("ocr_excerpt") if settings_shot else None, "click_attempts": len(click_attempts)}})
        if not settings_found:
            result["story"].update({"reached": False, "blocked_at": "new_game_button", "reason": "could not reach New Game configuration screen from title"})
            status = "failed"
            raise ScenarioBlocked("new game screen not reached")
        emit(ev, "step", "INFO", step="begin_game", name="clicking_begin_game")
        bx, by = UI_COORDS["begin_game"]
        move_mouse(run, bx - 30, by - 10, step="begin_game")
        time.sleep(0.25)
        click_at(run, bx, by, hold=90, settle=0.6, step="begin_game", note="click Begin Game on New Game settings screen")
        story_shot = None
        story_found = False
        story_polls = 0
        crash = None
        poll_deadline = time.time() + args.story_timeout
        while time.time() < poll_deadline:
            story_polls += 1
            crash = crash_scan(run)
            if crash.get("detected"):
                break
            shot = take_screenshot(run, "story-start", timeout=1.5, ocr=not args.no_ocr, index=4, overwrite=True, step="story", note=f"after Begin Game poll {story_polls}", crop_ocr="dialogue")
            story_shot = shot
            dtxt = shot.get("dialogue_text") or ""
            if shot.get("ok") and (looks_like_dialogue(dtxt) or ocr_has(dtxt, "Lifyna", "world born", "gods") or ocr_has(shot.get("ocr_text"), "Lifyna", "world born")):
                story_found = True
                break
            time.sleep(0.6)
        if not crash or not crash.get("detected"):
            crash = crash_scan(run)
        result["crash"] = crash
        if crash and crash.get("detected") and not story_found:
            write_json(os.path.join(run.debug, "crash-info.json"), crash)
            diag = diagnose_crash(run, crash)
            cxx = crash.get("cxx_exception") or diag.get("cxx")
            result["story"] = {"reached": False, "blocked_at": "begin_game", "reason": diag["reason"], "crash": {"kind": crash.get("kind"), "exception_code": crash.get("exception_code"), "cxx_exception": cxx, "evidence": crash.get("evidence"), "winedbg_dialog": crash.get("winedbg_dialog"), "font_related": diag["font_related"], "exception_analysis": "debug/exception-log-analysis.json", "wine_log_analysis": "debug/wine-log-analysis.json", "crash_info": "debug/crash-info.json"}}
            result["milestones"].append({"id": "story_start", "label": "New Game story start (prologue)", "reached": False, "blocked": True, "screenshot": story_shot.get("rel_png") if story_shot else None, "ocr_excerpt": story_shot.get("ocr_excerpt") if story_shot else None, "observed": "Clicking Begin Game crashed before any story frame: " + diag["reason"], "reason": diag["reason"]})
            result["checks"].append({"name": "story_start_reached", "passed": False, "blocked": True, "details": {"reason": diag["reason"], "exception_code": crash.get("exception_code"), "cxx_type": (cxx or {}).get("cxx_type_name"), "crash_kind": crash.get("kind"), "font_related": diag["font_related"]}})
            result["checks"].append({"name": "story_lines_advanced", "passed": False, "blocked": True, "details": {"reason": "story not started (blocked at Begin Game)"}})
            status = "blocked"
            exit_code = 3
            raise ScenarioBlocked(diag["reason"])
        if not story_found:
            result["story"] = {"reached": False, "blocked_at": "story_start", "reason": "no narrative frame detected after clicking Begin Game within timeout", "last_screenshot": story_shot.get("rel_png") if story_shot else None}
            result["checks"].append({"name": "story_start_reached", "passed": False, "blocked": True, "details": {"reason": "no narrative dialogue detected after Begin Game", "polls": story_polls}})
            result["checks"].append({"name": "story_lines_advanced", "passed": False, "blocked": True, "details": {"reason": "story not started"}})
            status = "blocked"
            exit_code = 3
            raise ScenarioBlocked("story start not detected")
        first_text = story_shot.get("dialogue_text") or ""
        first_stats = story_shot.get("stats") or {}
        result["milestones"].append({"id": "story_start", "label": "New Game story start (prologue)", "reached": True, "screenshot": story_shot.get("rel_png"), "ocr_excerpt": story_shot.get("ocr_excerpt"), "dialogue_text": first_text, "stats": first_stats, "observed": "Prologue narration on the world map after Begin Game: '" + first_text[:180] + "'", "checks": ["no crash after Begin Game", "dialogue crop OCR matched narrative text", "font fix active: full-width MS Gothic/Mincho replacements"]})
        result["checks"].append({"name": "story_start_reached", "passed": True, "details": {"screenshot": story_shot.get("rel_png"), "dialogue_text": first_text, "polls_after_begin": story_polls}})
        emit(ev, "step", "INFO", step="story", name="advancing_dialogue", require_lines=args.require_lines, story_lines=args.story_lines)
        lines = [{"index": 0, "key": "begin_game", "screenshot": story_shot.get("rel_png"), "dialogue_text": first_text, "changed": True, "alnum": alnum_count(first_text), "sha256": story_shot.get("sha256")}]
        prev_norm = norm_text(first_text)
        distinct = [prev_norm]
        crash_seen = False
        fails = 0
        for i in range(1, args.story_lines + 1):
            got_new = False
            shot = None
            dtxt = ""
            for press in range(1, 4):
                key_press(run, ["enter"], hold=35, settle=0.4, step="story", note=f"advance dialogue line {i} press {press}")
                poll_deadline = time.time() + 2.6
                while time.time() < poll_deadline:
                    crash = crash_scan(run)
                    if crash.get("detected"):
                        crash_seen = True
                        break
                    shot = take_screenshot(run, f"story-line-{i:02d}", timeout=1.0, ocr=not args.no_ocr, index=4 + i, overwrite=True, step="story", note=f"line {i} press {press}", crop_ocr="dialogue")
                    dtxt = shot.get("dialogue_text") or ""
                    nrm = norm_text(dtxt)
                    if shot.get("ok") and looks_like_dialogue(dtxt) and nrm != prev_norm:
                        got_new = True
                        break
                    time.sleep(0.45)
                if got_new or crash_seen:
                    break
            if crash_seen:
                result["crash"] = crash
                break
            if got_new:
                prev_norm = norm_text(dtxt)
                distinct.append(prev_norm)
                fails = 0
            else:
                fails += 1
            lines.append({"index": i, "screenshot": shot.get("rel_png") if shot else None, "dialogue_text": dtxt, "changed": bool(got_new), "alnum": alnum_count(dtxt), "sha256": shot.get("sha256") if shot else None, "key": "enter"})
            emit(ev, "story_line", "INFO", step="story", index=i, changed=bool(got_new), dialogue_text=dtxt[:160], screenshot=(shot.get("rel_png") if shot else None), distinct_count=len(distinct))
            if fails >= 2:
                break
        last_line = next((l for l in reversed(lines) if l.get("changed")), lines[-1])
        last_shot = None
        if last_line.get("screenshot"):
            for cand in (last_line.get("screenshot"),):
                last_shot = cand
        result["milestones"].append({"id": "story_lines", "label": "Prologue dialogue lines", "reached": len(distinct) > 1, "distinct_lines": len(distinct), "total_captures": len(lines), "screenshot": last_line.get("screenshot"), "dialogue_text": last_line.get("dialogue_text"), "observed": f"advanced {len(distinct)} distinct narration/dialogue lines with Enter; last: '{(last_line.get('dialogue_text') or '')[:180]}'", "lines": lines})
        result["story"] = {"reached": True, "blocked_at": None, "reason": None, "lines": lines, "distinct_lines": len(distinct), "first_dialogue": first_text, "last_dialogue": last_line.get("dialogue_text")}
        alive_after = bool(unix_game_stats()) and not (result.get("crash") and result["crash"].get("detected"))
        result["checks"].append({"name": "story_lines_advanced", "passed": len(distinct) >= min(args.require_lines, args.story_lines), "details": {"distinct_lines": len(distinct), "requested": args.story_lines, "required": min(args.require_lines, args.story_lines), "texts": [l.get("dialogue_text") for l in lines if l.get("changed")][:10]}})
        result["checks"].append({"name": "no_crash_during_story", "passed": bool(alive_after and not crash_seen), "details": {"game_alive": alive_after, "crash_seen": crash_seen, "crash_marker": marker_state()}})
        passed = len(distinct) >= min(args.require_lines, args.story_lines) and alive_after and not crash_seen and fc0["all_ok"]
        status = "passed" if passed else ("blocked" if len(distinct) >= 1 else "failed")
        exit_code = 0 if passed else 3
        try:
            collect_debug(run, step="pre-cleanup")
        except Exception as e:
            emit(ev, "collect_debug_failed", "ERROR", step="pre-cleanup", error=str(e))
    except ScenarioBlocked as e:
        emit(ev, "scenario_blocked", "WARN", step="scenario", reason=str(e))
    except Exception as e:
        emit(ev, "scenario_error", "ERROR", step="scenario", error=str(e))
        result["error"] = str(e)
        if status not in ("blocked",):
            status = "failed"
            exit_code = 1
    finally:
        if sampler is not None:
            sampler.stop()
            run._sampler = None
        other_before = other_wine_processes()
        if not args.keep_running:
            try:
                result["cleanup"] = cleanup_run(run, keep_running=False)
                after_clean = capture_env_scan()
                if after_clean:
                    time.sleep(0.8)
                    stop_prefix(run, reason="cleanup-recheck")
                    after_clean = capture_env_scan()
                result["cleanup"]["after_final"] = after_clean
                result["cleanup"]["other_wine_processes_before"] = other_before
                result["cleanup"]["other_wine_processes_after"] = other_wine_processes()
                result["checks"].append({"name": "cleanup_no_prefix_processes", "passed": len(after_clean) == 0, "details": {"remaining_prefix_processes": after_clean, "wineserver_log": "debug/logs/wineserver.log", "other_wine_processes_untouched_count": len(result["cleanup"]["other_wine_processes_after"])}})
            except Exception as e:
                result["cleanup"] = {"error": str(e)}
        else:
            result["cleanup"] = {"skipped": True, "kept_running": True}
        result["status"] = status
        result["finished_at"] = now_iso()
        result["duration_s"] = round(time.time() - t_start, 2)
        result["exit_code"] = exit_code
        result["wine_debug"] = {"preset": run.state.get("wine_debug"), "string": run.state.get("wine_debug_string"), "log": os.path.relpath(run.state.get("wine_log") or run.game_log, run.dir)}
        result["artifacts"] = {"run_dir": run.dir, "events_jsonl": "debug/events.jsonl", "events_log": "debug/events.log", "samples_jsonl": "debug/samples.jsonl", "wine_log": os.path.relpath(run.state.get("wine_log") or run.game_log, run.dir), "wine_log_analysis": "debug/wine-log-analysis.json", "font_locale_check": "debug/font-locale-check.json", "prefix_state": "debug/prefix-state.json", "environment": "debug/environment.json", "windows_tree": "debug/windows-tree.json", "processes": "debug/processes.json", "crash_info": "debug/crash-info.json", "exception_log_analysis": "debug/exception-log-analysis.json", "hook_summary": "debug/hook-summary.json", "debug_manifest": "debug/debug-manifest.json", "result_json": "result.json", "screenshots_dir": "debug/screenshots"}
        try:
            log_analysis = analyze_wine_log(run)
            result["wine_log"] = {"path": result["artifacts"]["wine_log"], "size_bytes": log_analysis["size_bytes"], "lines": log_analysis["lines"], "levels": log_analysis["levels"], "notable": log_analysis["notable"], "errors_non_harmless": log_analysis["errors_non_harmless"], "truncated": log_analysis["truncated"]}
        except Exception as e:
            result["wine_log"] = {"error": str(e)}
        result["checks_summary"] = {"total": len(result["checks"]), "passed": sum(1 for c in result["checks"] if c.get("passed")), "failed": sum(1 for c in result["checks"] if not c.get("passed") and not c.get("blocked")), "blocked": sum(1 for c in result["checks"] if c.get("blocked"))}
        write_json(os.path.join(run.dir, "result.json"), result)
        write_json(os.path.join(run.debug, "result.json"), result)
        try:
            collect_debug(run, step="final")
        except Exception as e:
            emit(ev, "collect_debug_failed", "ERROR", error=str(e))
        emit(ev, "run_finished", "INFO", status=status, exit_code=exit_code, duration_s=result["duration_s"], checks=result["checks_summary"])
        if not args.keep_running:
            clear_active()
        print_json(result)
    return exit_code

class ScenarioBlocked(Exception):
    pass


def cmd_run_scenario(args):
    code = run_scenario(args)
    return code


def cmd_launch_lowlevel(args):
    run = load_active(events=None, run_dir=args.run_dir)
    res = helper(run, "launch", "--dll", win_path(HOOK_DLL), "--cwd", win_path(GAME_DIR), "--", win_path(os.path.join(GAME_DIR, "age.exe")))
    print_json(res.get("result") or res)
    return 0 if res.get("ok") else 1


def build_parser():
    p = argparse.ArgumentParser(prog="e2e.py", description="Kamidori Alchemy Meister E2E harness under local Wine 12")
    p.add_argument("--verbose", action="store_true", help="DEBUG level events")
    p.add_argument("--log-level", choices=["DEBUG", "INFO", "WARN", "ERROR"], default=None)
    p.add_argument("--run-dir", default=None, help="target run directory instead of active run")
    sub = p.add_subparsers(dest="cmd", required=True)

    s = sub.add_parser("setup", help="build helpers, initialize isolated prefix, install patched wow64cpu")
    s.add_argument("--rebuild", action="store_true")
    s.add_argument("--update-prefix", action="store_true")
    s.add_argument("--font-profile", choices=list(FONT_PROFILES.keys()), default=DEFAULT_FONT_PROFILE)
    s.set_defaults(func=cmd_setup)

    s = sub.add_parser("start", help="launch game with hook injection and wait for first rendered frame")
    s.add_argument("--run-id", default=None)
    s.add_argument("--attempts", type=int, default=3)
    s.add_argument("--winedebug", choices=["default", "quiet", "trace", "custom"], default="default")
    s.add_argument("--winedebug-string", default=None)
    s.add_argument("--max-log-mb", type=int, default=200)
    s.add_argument("--font-profile", choices=list(FONT_PROFILES.keys()), default=DEFAULT_FONT_PROFILE)
    s.set_defaults(func=cmd_start)

    s = sub.add_parser("status", help="structured state of the active run")
    s.add_argument("--json", action="store_true")
    s.set_defaults(func=cmd_status)

    s = sub.add_parser("windows", help="list windows (JSON) with classes, titles, rects, style, children, foreground")
    s.add_argument("--children", action="store_true")
    s.add_argument("--desktop", default=None)
    s.add_argument("--save", action="store_true")
    s.add_argument("--json", action="store_true")
    s.set_defaults(func=cmd_windows)

    s = sub.add_parser("inspect", help="inspect a window handle")
    s.add_argument("hwnd")
    s.add_argument("--json", action="store_true")
    s.set_defaults(func=cmd_inspect)

    s = sub.add_parser("click", help="click client coordinates (screenshot pixels) or --desktop")
    s.add_argument("x", type=int)
    s.add_argument("y", type=int)
    s.add_argument("--button", choices=["left", "right", "middle"], default="left")
    s.add_argument("--double", action="store_true")
    s.add_argument("--hold", type=int, default=90)
    s.add_argument("--desktop", action="store_true")
    s.add_argument("--wait", type=float, default=0.7)
    s.add_argument("--capture", default=None)
    s.add_argument("--capture-timeout", type=float, default=3.0)
    s.add_argument("--no-ocr", action="store_true")
    s.add_argument("--note", default=None)
    s.add_argument("--json", action="store_true")
    s.set_defaults(func=cmd_click)

    s = sub.add_parser("key", help="send named keys (enter, space, esc, arrows, f1.., a-z, combos ctrl+s)")
    s.add_argument("keys", nargs="+")
    s.add_argument("--hold", type=int, default=30)
    s.add_argument("--wait", type=float, default=0.6)
    s.add_argument("--capture", default=None)
    s.add_argument("--capture-timeout", type=float, default=3.0)
    s.add_argument("--no-ocr", action="store_true")
    s.add_argument("--note", default=None)
    s.add_argument("--json", action="store_true")
    s.set_defaults(func=cmd_key)

    s = sub.add_parser("type", help="send unicode text")
    s.add_argument("text")
    s.set_defaults(func=cmd_type)

    s = sub.add_parser("move", help="move mouse (client coords or --desktop)")
    s.add_argument("x", type=int)
    s.add_argument("y", type=int)
    s.add_argument("--desktop", action="store_true")
    s.set_defaults(func=cmd_move)

    s = sub.add_parser("wait", help="wait seconds and sample runtime state")
    s.add_argument("seconds", type=float)
    s.add_argument("--json", action="store_true")
    s.set_defaults(func=cmd_wait)

    s = sub.add_parser("screenshot", help="capture current game frame via D3D hook (fresh Present or cached latest)")
    s.add_argument("name", nargs="?", default="shot")
    s.add_argument("--timeout", type=float, default=3.0)
    s.add_argument("--no-ocr", action="store_true")
    s.add_argument("--no-latest", action="store_true")
    s.add_argument("--note", default=None)
    s.add_argument("--json", action="store_true")
    s.set_defaults(func=cmd_screenshot)

    s = sub.add_parser("logs", help="tail wine/hook/events/samples logs")
    s.add_argument("action", nargs="?", choices=["tail"], default="tail")
    s.add_argument("--which", choices=["wine", "hook", "events", "samples", "all"], default="all")
    s.add_argument("-n", "--lines", type=int, default=20)
    s.add_argument("--json", action="store_true")
    s.set_defaults(func=cmd_logs)

    s = sub.add_parser("processes", help="Wine + unix process list")
    s.add_argument("--filter", default=None)
    s.add_argument("--json", action="store_true")
    s.set_defaults(func=cmd_processes)

    s = sub.add_parser("foreground", help="foreground window + cursor")
    s.add_argument("--json", action="store_true")
    s.set_defaults(func=cmd_foreground)

    s = sub.add_parser("screen", help="screen metrics of helper desktop")
    s.add_argument("--json", action="store_true")
    s.set_defaults(func=cmd_screen)

    s = sub.add_parser("envcheck", aliases=["fonts"], help="verify locale/codepage and GDI font substitution (MS Gothic/Mincho, full-width names, IPAex)")
    s.add_argument("--json", action="store_true")
    s.set_defaults(func=cmd_envcheck)

    s = sub.add_parser("collect-debug", help="collect debug bundle (logs, windows, processes, prefix snapshot, wine analysis, crash info)")
    s.set_defaults(func=cmd_collect_debug)

    s = sub.add_parser("cleanup", help="stop prefix processes for this run and verify")
    s.add_argument("--keep-run", action="store_true")
    s.add_argument("--keep-running", action="store_true")
    s.set_defaults(func=cmd_cleanup)

    s = sub.add_parser("run-scenario", help="full one-command E2E scenario runner")
    s.add_argument("--scenario", default="new-game-prologue", choices=["new-game-prologue"])
    s.add_argument("--run-id", default=None)
    s.add_argument("--attempts", type=int, default=3)
    s.add_argument("--winedebug", choices=["default", "quiet", "trace", "custom"], default="default")
    s.add_argument("--winedebug-string", default=None)
    s.add_argument("--max-log-mb", type=int, default=200)
    s.add_argument("--title-timeout", type=float, default=18.0)
    s.add_argument("--settle-title", type=float, default=1.5)
    s.add_argument("--ui-retries", type=int, default=3)
    s.add_argument("--story-timeout", type=float, default=16.0)
    s.add_argument("--story-lines", type=int, default=6)
    s.add_argument("--require-lines", type=int, default=3)
    s.add_argument("--no-ocr", action="store_true")
    s.add_argument("--keep-running", action="store_true")
    s.add_argument("--rebuild", action="store_true")
    s.add_argument("--font-profile", choices=list(FONT_PROFILES.keys()), default=DEFAULT_FONT_PROFILE)
    s.set_defaults(func=cmd_run_scenario)
    return p


def main():
    global LOG_LEVEL
    parser = build_parser()
    args = parser.parse_args()
    if args.log_level:
        LOG_LEVEL = LEVELS[args.log_level]
    elif args.verbose:
        LOG_LEVEL = LEVELS["DEBUG"]
    run = None
    if getattr(args, "cmd", None) in ("click", "key", "type", "move", "wait", "screenshot", "logs", "collect-debug", "cleanup"):
        pass
    code = args.func(args)
    sys.exit(code if isinstance(code, int) else 0)


if __name__ == "__main__":
    main()
