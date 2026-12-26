#!/usr/bin/env python3
import getpass
import os
import re
import sys

USER_SECTIONS = {
    r"[Control Panel\\International]": {
        "Locale": "00000411",
        "LocaleName": "ja-JP",
        "ACP": "932",
        "OEMCP": "932",
        "sLanguage": "JPN",
        "Country": "81",
    },
    r"[Software\\Wine\\AppDefaults\\age.exe\\Locales]": {
        "LC_ALL": "ja_JP.UTF-8",
        "LC_CTYPE": "ja_JP.UTF-8",
        "LANG": "ja_JP.UTF-8",
    },
    r"[Software\\Wine\\AppDefaults\\age.exe\\International]": {
        "Locale": "00000411",
        "ACP": "932",
        "OEMCP": "932",
    },
    r"[Software\\Wine\\AppDefaults\\age.exe\\DllOverrides]": {
        "d3d9": "builtin",
        "d3dx9_43": "builtin",
    },
}

REMOVE_SECTIONS = [
    r"[Software\\Wine\\AppDefaults\\age.exe\\X11 Driver]",
    r"[Software\\Wine\\AppDefaults\\age.exe\\Explorer]",
    r"[Software\\Wine\\AppDefaults\\kamihlp.exe\\Explorer]",
    r"[Software\\Wine\\Explorer\\Desktops]",
]

GAME_DIR_NAME = "神採りアルケミーマイスター"
DISPLAY_DEFAULTS = {
    "UseDirectDrawEmuration": "0",
    "UseWideSurface": "0",
    "ScreenMode": "0",
    "FullScreenBit": "32",
    "UseIVideoWindow": "1",
    "DeviceType": "0",
    "VertexProcessing": "0",
    "PresentInterval": "0",
    "TextureBit": "32",
    "PixelShader": "-1",
    "ForceScreen": "0",
    "VirtualFullScreen": "1",
    "AspectMode": "1",
    "FullScreenWidth": "0",
    "FullScreenHeight": "0",
    "LimitAero": "0",
    "VirtualFullScreenType": "2",
}

DEFAULT_GAME_CONFIG_SECTIONS = {
    "sound": {
        "Sound": "1",
        "Music": "2",
        "SE": "1",
        "Voice": "1",
        "Movie": "1",
        "UseDirectSound": "1",
        "UseDirectSoundEmuration": "1",
        "DirectSoundCooperativeLevel": "1",
        "Volume0": "-1",
        "Volume1": "-1",
        "Volume2": "-1",
        "Volume3": "-1",
        "Volume4": "-1",
        "MusicFadeOnVoicePlaying": "1",
        "MusicFadeOnVoicePlayingVolume": "50",
    },
    "message": {
        "Font": "ＭＳ 明朝",
        "RMouseEvent": "0",
        "MessageSpeed": "5",
        "MesWinAlpha": "8",
        "UseAntiFont": "1",
        "AntiFontLevel": "0",
        "AutoMessageTime0": "500",
        "AutoMessageTime1": "2000",
        "ReadTextSkip": "0",
        "AdvanceMesOnWheel": "0",
    },
    "system": {
        "SaveBMPPath": "",
        "UseMMX": "1",
        "EffectSkipOnClick": "0",
        "OutErrorLog": "0",
    },
}

SYSTEM_SECTIONS = {
    r"[System\\CurrentControlSet\\Control\\Nls\\Codepage]": {
        "ACP": "932",
        "OEMCP": "932",
        "MACCP": "10001",
    },
}

UMEFONT_REPLACEMENTS = {
    "MS Gothic": "Ume Gothic",
    "ＭＳ ゴシック": "Ume Gothic",
    "ＭＳ　ゴシック": "Ume Gothic",
    "MS PGothic": "Ume P Gothic",
    "ＭＳ Ｐゴシック": "Ume P Gothic",
    "MS UI Gothic": "Ume UI Gothic",
    "ＭＳ UIゴシック": "Ume UI Gothic",
    "ＭＳ ＵＩゴシック": "Ume UI Gothic",
    "Meiryo": "Ume UI Gothic",
    "メイリオ": "Ume UI Gothic",
    "MS Mincho": "Ume Mincho",
    "ＭＳ 明朝": "Ume Mincho",
    "ＭＳ　明朝": "Ume Mincho",
    "MS PMincho": "Ume P Mincho",
    "ＭＳ Ｐ明朝": "Ume P Mincho",
}


def wine_reg_escape(value):
    out = []
    for ch in value:
        code = ord(ch)
        if code < 0x20 or code >= 0x7F or ch in ('"', "\\"):
            out.append("\\x%04x" % code)
        else:
            out.append(ch)
    return "".join(out)


def update_section(text, header, values):
    pat = re.compile(r"^" + re.escape(header) + r"(?: [0-9]+)?\n", re.MULTILINE)
    m = pat.search(text)
    if not m:
        sep = "" if (not text or text.endswith("\n")) else "\n"
        block = header + "\n" + "".join(f'"{k}"="{v}"\n' for k, v in values.items())
        return text + sep + ("\n" if text else "") + block
    rest = text[m.end():]
    nxt = re.search(r"^\[", rest, re.MULTILINE)
    if nxt:
        body = rest[: nxt.start()]
        tail = rest[nxt.start():]
    else:
        body = rest
        tail = ""
    out = []
    seen = set()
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


def replace_section(text, header, values):
    pat = re.compile(r"^" + re.escape(header) + r"(?: [0-9]+)?\n((?:(?!\[).*\n)*)", re.MULTILINE)
    block = header + "\n" + "".join(f'"{k}"="{v}"\n' for k, v in values.items()) + "\n"
    m = pat.search(text)
    if not m:
        sep = "" if (not text or text.endswith("\n")) else "\n"
        return text + sep + ("\n" if text else "") + block
    return text[: m.start()] + block + text[m.end():]


def remove_section(text, header):
    pat = re.compile(r"^" + re.escape(header) + r"(?: [0-9]+)?\n((?:(?!\[).*\n)*)", re.MULTILINE)
    return pat.sub("", text)


def patch_file(path, sections, replacements=None, remove_headers=None):
    with open(path, encoding="utf-8", errors="surrogateescape") as f:
        text = f.read()
    for header in remove_headers or []:
        text = remove_section(text, header)
    for header, values in sections.items():
        text = update_section(text, header, values)
    if replacements is not None:
        escaped = {wine_reg_escape(k): v for k, v in replacements.items()}
        text = replace_section(text, r"[Software\\Wine\\Fonts\\Replacements]", escaped)
    text = re.sub(r'^"wow64cpu"=.*\n', "", text, flags=re.MULTILINE)
    with open(path, "w", encoding="utf-8", errors="surrogateescape") as f:
        f.write(text)


def update_ini_section(text, name, values, newline):
    lines = text.splitlines(keepends=True)
    header = f"[{name}]"
    start = None
    end = len(lines)
    for i, line in enumerate(lines):
        stripped = line.strip()
        if stripped == header:
            start = i
            break
    if start is not None:
        for j in range(start + 1, len(lines)):
            stripped = lines[j].strip()
            if stripped.startswith("[") and stripped.endswith("]"):
                end = j
                break
    else:
        block = [header + newline] + [f"{k}={v}{newline}" for k, v in values.items()] + [newline]
        prefix = "" if (not text or text.endswith(("\n", "\r"))) else newline
        return text + prefix + "".join(block)
    seen = set()
    out = []
    for line in lines[start + 1:end]:
        key = line.split("=", 1)[0].strip() if "=" in line else None
        if key in values:
            out.append(f"{key}={values[key]}{newline}")
            seen.add(key)
        else:
            out.append(line)
    missing = [f"{k}={v}{newline}" for k, v in values.items() if k not in seen]
    insert_at = len(out)
    while insert_at > 0 and out[insert_at - 1].strip() == "":
        insert_at -= 1
    out = out[:insert_at] + missing + out[insert_at:]
    if end < len(lines) and out and not out[-1].endswith(("\n", "\r")):
        out[-1] += newline
    return "".join(lines[:start + 1] + out + lines[end:])


def patch_game_config(prefix):
    users_root = os.path.join(prefix, "drive_c", "users")
    user_dir = None
    current = getpass.getuser()
    existing = []
    if os.path.isdir(users_root):
        for name in sorted(os.listdir(users_root)):
            if name in ("Public", "Default", "Default User", "All Users"):
                continue
            path = os.path.join(users_root, name, "AppData", "Local", "Eushully", GAME_DIR_NAME, "SYS4REG.INI")
            if os.path.isfile(path):
                existing.append(path)
        if os.path.isdir(os.path.join(users_root, current)):
            user_dir = os.path.join(users_root, current)
        else:
            candidates = [n for n in sorted(os.listdir(users_root)) if n not in ("Public", "Default", "Default User", "All Users") and os.path.isdir(os.path.join(users_root, n))]
            if candidates:
                user_dir = os.path.join(users_root, candidates[0])
    if not existing:
        if user_dir is None:
            user_dir = os.path.join(users_root, current)
        config_path = os.path.join(user_dir, "AppData", "Local", "Eushully", GAME_DIR_NAME, "SYS4REG.INI")
        os.makedirs(os.path.dirname(config_path), exist_ok=True)
        newline = "\r\n"
        sections = [("display", DISPLAY_DEFAULTS)] + list(DEFAULT_GAME_CONFIG_SECTIONS.items())
        text = ""
        for name, values in sections:
            text += f"[{name}]{newline}" + "".join(f"{k}={v}{newline}" for k, v in values.items()) + newline
        with open(config_path, "w", encoding="cp932", errors="surrogateescape", newline="") as f:
            f.write(text)
        existing.append(config_path)
    else:
        for config_path in existing:
            with open(config_path, "r", encoding="cp932", errors="surrogateescape", newline="") as f:
                text = f.read()
            newline = "\r\n" if "\r\n" in text else "\n"
            text = update_ini_section(text, "display", DISPLAY_DEFAULTS, newline)
            with open(config_path, "w", encoding="cp932", errors="surrogateescape", newline="") as f:
                f.write(text)
    return existing


def main():
    if len(sys.argv) != 2:
        print(f"Usage: {sys.argv[0]} <wineprefix>", file=sys.stderr)
        return 2
    prefix = sys.argv[1]
    user_reg = os.path.join(prefix, "user.reg")
    system_reg = os.path.join(prefix, "system.reg")
    if not os.path.isfile(user_reg) or not os.path.isfile(system_reg):
        print(f"Wine prefix registry files not found in {prefix}", file=sys.stderr)
        return 1
    patch_file(user_reg, USER_SECTIONS, UMEFONT_REPLACEMENTS, REMOVE_SECTIONS)
    patch_file(system_reg, SYSTEM_SECTIONS)
    game_configs = patch_game_config(prefix)
    print(f"Patched {user_reg}")
    print(f"Patched {system_reg}")
    for path in game_configs:
        print(f"Patched {path}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
