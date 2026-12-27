#!/usr/bin/env python3
"""Godot-Noa: find out whether a project needs the advanced text server.

The advanced text server (ICU, HarfBuzz, Graphite) shapes right-to-left and complex scripts: Arabic, Hebrew, Indic
scripts, Thai, Khmer and so on. A template built without it (module_text_server_adv_enabled=no, the fallback text server)
is several MB smaller but draws such text wrongly. This tool reads the text files of a project (translations, scenes,
resources, scripts, project.godot) and names every script that needs the advanced server and where it is written.

Text that the game gets at run time (user input, downloads) cannot be found here.

  python3 tools/godot-noa/text_server_scan.py --project ~/MyGame
"""

import argparse
import re
import sys
from pathlib import Path

# Unicode blocks that need shaping or bidirectional layout. CJK, Latin, Cyrillic and Greek do not.
SCRIPT_RANGES = {
    "Arabic": [(0x0600, 0x06FF), (0x0750, 0x077F), (0x08A0, 0x08FF), (0xFB50, 0xFDFF), (0xFE70, 0xFEFF)],
    "Hebrew": [(0x0590, 0x05FF), (0xFB1D, 0xFB4F)],
    "Syriac": [(0x0700, 0x074F)],
    "Thaana": [(0x0780, 0x07BF)],
    "Devanagari": [(0x0900, 0x097F)],
    "Bengali": [(0x0980, 0x09FF)],
    "Gurmukhi": [(0x0A00, 0x0A7F)],
    "Gujarati": [(0x0A80, 0x0AFF)],
    "Oriya": [(0x0B00, 0x0B7F)],
    "Tamil": [(0x0B80, 0x0BFF)],
    "Telugu": [(0x0C00, 0x0C7F)],
    "Kannada": [(0x0C80, 0x0CFF)],
    "Malayalam": [(0x0D00, 0x0D7F)],
    "Sinhala": [(0x0D80, 0x0DFF)],
    "Thai": [(0x0E00, 0x0E7F)],
    "Lao": [(0x0E80, 0x0EFF)],
    "Tibetan": [(0x0F00, 0x0FFF)],
    "Myanmar": [(0x1000, 0x109F)],
    "Khmer": [(0x1780, 0x17FF), (0x19E0, 0x19FF)],
    "Mongolian": [(0x1800, 0x18AF)],
}

# Language codes (as in translation files and the locale settings) whose text needs the advanced server.
LANGUAGE_CODES = {
    "ar": "Arabic",
    "fa": "Arabic",
    "ur": "Arabic",
    "ps": "Arabic",
    "sd": "Arabic",
    "ug": "Arabic",
    "he": "Hebrew",
    "iw": "Hebrew",
    "yi": "Hebrew",
    "syr": "Syriac",
    "dv": "Thaana",
    "hi": "Devanagari",
    "mr": "Devanagari",
    "ne": "Devanagari",
    "sa": "Devanagari",
    "bn": "Bengali",
    "as": "Bengali",
    "pa": "Gurmukhi",
    "gu": "Gujarati",
    "or": "Oriya",
    "ta": "Tamil",
    "te": "Telugu",
    "kn": "Kannada",
    "ml": "Malayalam",
    "si": "Sinhala",
    "th": "Thai",
    "lo": "Lao",
    "bo": "Tibetan",
    "dz": "Tibetan",
    "my": "Myanmar",
    "km": "Khmer",
    "mn": "Mongolian",
}

TEXT_EXTENSIONS = {".po", ".pot", ".csv", ".tscn", ".tres", ".gd", ".cs", ".txt", ".json", ".cfg", ".godot", ".ini"}
SKIP_DIRS = {".godot", ".git", ".import", "node_modules"}
MAX_FILE_BYTES = 8 * 1024 * 1024


def _script_of(ch):
    cp = ord(ch)
    if cp < 0x0590:
        return None
    for name, ranges in SCRIPT_RANGES.items():
        for lo, hi in ranges:
            if lo <= cp <= hi:
                return name
    return None


def _languages_in(text, path):
    """Language codes named by a translation file: PO header, CSV header row."""
    found = set()
    if path.suffix in (".po", ".pot"):
        m = re.search(r'"Language:\s*([A-Za-z]{2,3})', text)
        if m:
            found.add(m.group(1).lower())
    elif path.suffix == ".csv":
        header = text.split("\n", 1)[0]
        for col in header.strip().split(",")[1:]:
            code = re.split(r"[_\-]", col.strip().strip('"'))[0].lower()
            if code:
                found.add(code)
    return found


def find_complex_scripts(project):
    """Returns {script name: {file (relative): reason}}; reason is 'N characters' or 'language code xx'."""
    project = Path(project)
    result = {}
    for path in sorted(project.rglob("*")):
        if not path.is_file() or path.suffix.lower() not in TEXT_EXTENSIONS:
            continue
        if any(part in SKIP_DIRS for part in path.relative_to(project).parts):
            continue
        try:
            if path.stat().st_size > MAX_FILE_BYTES:
                continue
            text = path.read_text(encoding="utf-8", errors="ignore")
        except OSError:
            continue
        rel = path.relative_to(project).as_posix()
        counts = {}
        for ch in text:
            if ord(ch) >= 0x0590:
                script = _script_of(ch)
                if script:
                    counts[script] = counts.get(script, 0) + 1
        for script, n in counts.items():
            result.setdefault(script, {})[rel] = f"{n} characters"
        for code in _languages_in(text, path.with_name(path.name.lower())):
            script = LANGUAGE_CODES.get(code)
            if script and rel not in result.get(script, {}):
                result.setdefault(script, {})[rel] = f"language code '{code}'"
    return result


def describe(found, limit=3):
    lines = []
    for script in sorted(found):
        files = found[script]
        shown = [f"{name} ({why})" for name, why in list(files.items())[:limit]]
        more = f" and {len(files) - limit} more" if len(files) > limit else ""
        lines.append(f"  {script}: " + ", ".join(shown) + more)
    return "\n".join(lines)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--project", required=True, help="Project directory (contains project.godot).")
    args = ap.parse_args()
    if not (Path(args.project) / "project.godot").exists():
        sys.exit(f"No project.godot in {args.project}")
    found = find_complex_scripts(args.project)
    if found:
        print("This project needs the advanced text server:")
        print(describe(found))
        sys.exit(1)
    print(
        "No right-to-left or complex script found in the project files. Text that the game gets at run time is not known."
    )


if __name__ == "__main__":
    main()
