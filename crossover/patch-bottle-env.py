#!/usr/bin/env python3
import re
import sys

VARS = {
    "LC_ALL": "ja_JP.UTF-8",
    "LANG": "ja_JP.UTF-8",
    "LC_MESSAGES": "ja_JP.UTF-8",
    "LC_CTYPE": "ja_JP.UTF-8",
}

path = sys.argv[1]
with open(path, encoding="utf-8") as f:
    text = f.read()
lines = text.splitlines()

start = None
for i, line in enumerate(lines):
    if line.strip() == "[EnvironmentVariables]":
        start = i
        break
if start is None:
    if lines and lines[-1].strip():
        lines.append("")
    lines.append("[EnvironmentVariables]")
    start = len(lines) - 1

end = len(lines)
for i in range(start + 1, len(lines)):
    stripped = lines[i].strip()
    if stripped.startswith("[") and stripped.endswith("]"):
        end = i
        break

section = lines[start + 1:end]
for key, value in VARS.items():
    pattern = re.compile(r'^\s*"?' + re.escape(key) + r'"?\s*=')
    replaced = False
    for j, line in enumerate(section):
        if pattern.match(line):
            section[j] = f'"{key}" = "{value}"'
            replaced = True
            break
    if not replaced:
        section.append(f'"{key}" = "{value}"')

lines[start + 1:end] = section
with open(path, "w", encoding="utf-8") as f:
    f.write("\n".join(lines) + "\n")
