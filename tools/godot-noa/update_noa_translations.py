#!/usr/bin/env python3
"""Collects the editor strings that the Godot-Noa fork added and keeps editor/translations/godot_noa/*.po up to date.

The strings are the TTR("...") / TTRC("...") / RTR("...") literals on lines that the fork added or changed compared to
upstream Godot (git diff against the commit in tools/godot-noa/translation_base.txt). New strings are appended to
noa.pot and to every .po file with an empty msgstr, so they show up as "missing" for translators. Existing translations
are never touched. Run it from the repository root after adding texts:

    python3 tools/godot-noa/update_noa_translations.py [--fix]

Godot's own translation must win: the script warns about entries that replace one (ALLOWED_OVERRIDES are exceptions);
with --fix it empties those msgstr.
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


# Unity's fixed terms stay English on purpose, even when Godot has a translation of the same word.
ALLOWED_OVERRIDES = {"Inspector", "Hierarchy", "Prefab", "GameObject", "Component", "Overrides", "Revert Value", "Revert Bone"}

UPSTREAM_DIR = os.path.join(ROOT, "editor", "translations", "editor")


def parse_po(path):
    """Returns {msgid: msgstr} for single-form entries (multi-line strings are joined)."""
    entries = {}
    if not os.path.exists(path):
        return entries
    with open(path, encoding="utf-8") as f:
        text = f.read()
    for block in re.split(r"\n\s*\n", text):
        m_id = re.search(r'^msgid ((?:"(?:[^"\\]|\\.)*"\s*)+)', block, re.M)
        m_str = re.search(r'^msgstr ((?:"(?:[^"\\]|\\.)*"\s*)+)', block, re.M)
        if not m_id or not m_str or re.search(r"^msgctxt", block, re.M):
            continue
        join = lambda g: "".join(re.findall(r'"((?:[^"\\]|\\.)*)"', g))
        entries[join(m_id.group(1))] = join(m_str.group(1))
    return entries


def check_overrides(lang, path, fix):
    """Godot's own translation must win where it exists: warn (or empty the msgstr) for entries that replace it."""
    upstream = parse_po(os.path.join(UPSTREAM_DIR, lang + ".po"))
    ours = parse_po(path)
    clash = [k for k, v in ours.items() if k and v and upstream.get(k) and k not in ALLOWED_OVERRIDES and upstream[k] != v]
    for k in sorted(clash):
        print(f'WARNING {lang}.po: "{k}" replaces the Godot translation "{upstream[k]}"')
    if fix and clash:
        with open(path, encoding="utf-8") as f:
            text = f.read()
        for k in clash:
            pattern = re.compile(r'(^msgid "' + re.escape(k) + r'"\nmsgstr )((?:"(?:[^"\\]|\\.)*"\n?)+)', re.M)
            text = pattern.sub(lambda m: m.group(1) + '""\n', text, count=1)
        with open(path, "w", encoding="utf-8") as f:
            f.write(text)
        print(f"{lang}.po: emptied {len(clash)} entries (--fix)")
    return len(clash)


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
        if name.endswith(".po"):
            check_overrides(lang, path, "--fix" in sys.argv)


if __name__ == "__main__":
    sys.exit(main())
