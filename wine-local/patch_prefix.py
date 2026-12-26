#!/usr/bin/env python3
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
    r"[Software\\Wine\\AppDefaults\\age.exe\\X11 Driver]": {
        "Managed": "Y",
        "VirtualDesktop": "1280x800",
        "WindowDecorated": "Y",
    },
    r"[Software\\Wine\\AppDefaults\\age.exe\\Explorer]": {
        "Desktop": "Kamadori",
    },
    r"[Software\\Wine\\AppDefaults\\age.exe\\DllOverrides]": {
        "d3d9": "builtin",
        "d3dx9_43": "builtin",
        "wow64cpu": "native",
    },
    r"[Software\\Wine\\Explorer\\Desktops]": {
        "Kamadori": "1280x800",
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


def patch_file(path, sections, replacements=None):
    with open(path, encoding="utf-8", errors="surrogateescape") as f:
        text = f.read()
    for header, values in sections.items():
        text = update_section(text, header, values)
    if replacements is not None:
        escaped = {wine_reg_escape(k): v for k, v in replacements.items()}
        text = replace_section(text, r"[Software\\Wine\\Fonts\\Replacements]", escaped)
    with open(path, "w", encoding="utf-8", errors="surrogateescape") as f:
        f.write(text)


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
    patch_file(user_reg, USER_SECTIONS, UMEFONT_REPLACEMENTS)
    patch_file(system_reg, SYSTEM_SECTIONS)
    print(f"Patched {user_reg}")
    print(f"Patched {system_reg}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
