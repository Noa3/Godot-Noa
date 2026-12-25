#!/usr/bin/env python3
"""Collects the editor strings that the Godot-Noa fork added and keeps editor/translations/godot_noa/*.po up to date.

The strings are the TTR("...") / TTRC("...") / RTR("...") literals on lines that the fork added or changed compared to
upstream Godot (git diff against the commit in tools/godot-noa/translation_base.txt). New strings are appended to
noa.pot and to every .po file with an empty msgstr, so they show up as "missing" for translators. Existing translations
are never touched. Run it from the repository root after adding texts:

    python3 tools/godot-noa/update_noa_translations.py
"""

import os
import re
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "editor", "translations", "godot_noa")
BASE_FILE = os.path.join(os.path.dirname(__file__), "translation_base.txt")

PATTERN = re.compile(r'\b(?:TTRC?|RTR|TTRGET)\(\s*"((?:[^"\\]|\\.)*)"')


def read_base():
    with open(BASE_FILE) as f:
        return f.read().strip()


def added_strings(base):
    diff = subprocess.run(
        ["git", "diff", base, "HEAD", "-U0", "--", "*.cpp", "*.h"],
        cwd=ROOT,
        capture_output=True,
        text=True,
        check=True,
    ).stdout
    found = {}
    path = ""
    for line in diff.splitlines():
        if line.startswith("+++ b/"):
            path = line[6:]
        elif line.startswith("+") and not line.startswith("+++"):
            for m in PATTERN.finditer(line):
                msg = m.group(1)
                if msg and msg not in found:
                    found[msg] = path
    return found


def parse_po_ids(path):
    ids = set()
    if not os.path.exists(path):
        return ids
    with open(path, encoding="utf-8") as f:
        text = f.read()
    for m in re.finditer(r'^msgid "((?:[^"\\]|\\.)*)"\n(?!msgstr)', text, re.M):
        pass
    for m in re.finditer(r'^msgid "((?:[^"\\]|\\.)*)"', text, re.M):
        ids.add(m.group(1))
    return ids


def header(lang):
    return (
        'msgid ""\n'
        'msgstr ""\n'
        '"Project-Id-Version: Godot-Noa editor texts\\n"\n'
        f'"Language: {lang}\\n"\n'
        '"MIME-Version: 1.0\\n"\n'
        '"Content-Type: text/plain; charset=UTF-8\\n"\n'
        '"Content-Transfer-Encoding: 8bit\\n"\n\n'
    )


def main():
    os.makedirs(OUT, exist_ok=True)
    strings = added_strings(read_base())
    files = {"noa.pot": ""}
    for name in os.listdir(OUT):
        if name.endswith(".po"):
            files[name] = name[:-3]
    for name, lang in files.items():
        path = os.path.join(OUT, name)
        have = parse_po_ids(path)
        new = [s for s in sorted(strings) if s not in have]
        if not os.path.exists(path) or os.path.getsize(path) == 0:
            with open(path, "w", encoding="utf-8") as f:
                f.write(header(lang))
        if new:
            with open(path, "a", encoding="utf-8") as f:
                for s in new:
                    f.write(f"#: {strings[s]}\nmsgid \"{s}\"\nmsgstr \"\"\n\n")
        print(f"{name}: {len(new)} new, {len(have)} known")


if __name__ == "__main__":
    sys.exit(main())
