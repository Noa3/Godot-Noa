#!/usr/bin/env python3
"""Godot-Noa: text_server_scan.py names the scripts that need the advanced text server, and the files where they are.

No engine needed.

  python3 tools/godot-noa/test_text_server_scan.py
"""

import subprocess
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import text_server_scan as scan  # noqa: E402


def write(root, name, text):
    path = root / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def main():
    failures = []

    def check(cond, message):
        if not cond:
            failures.append(message)

    with tempfile.TemporaryDirectory(prefix="godot-noa-textscan-") as tmp:
        root = Path(tmp)

        # A project with Latin, Cyrillic, Greek and CJK text only: the fallback text server is fine.
        plain = root / "plain"
        write(plain, "project.godot", "config_version=5\n")
        write(plain, "main.tscn", '[node name="L" type="Label"]\ntext = "Hello Привет Γειά こんにちは 你好 안녕"\n')
        write(plain, "i18n/ja.po", '"Language: ja\\n"\nmsgid "a"\nmsgstr "あ"\n')
        check(scan.find_complex_scripts(plain) == {}, "plain project: nothing may be found")

        # Characters in a scene, a script and a translation; languages named by header and CSV columns only.
        proj = root / "proj"
        write(proj, "project.godot", "config_version=5\n")
        write(proj, "ui/menu.tscn", '[node name="L" type="Label"]\ntext = "مرحبا"\n')
        write(proj, "scripts/hello.gd", 'var s := "שלום"\n')
        write(proj, "i18n/th.po", '"Language: th\\n"\nmsgid "a"\nmsgstr "สวัสดี"\n')
        write(proj, "i18n/strings.csv", "keys,en,hi,ta\nHELLO,Hello,,\n")
        write(proj, "i18n/km.po", '"Language: km\\n"\n')
        write(proj, ".godot/cache.cfg", "ignored = مرحبا\n")
        found = scan.find_complex_scripts(proj)
        check(
            set(found) == {"Arabic", "Hebrew", "Thai", "Devanagari", "Tamil", "Khmer"},
            f"scripts found: {sorted(found)}",
        )
        check("ui/menu.tscn" in found.get("Arabic", {}), "Arabic text in ui/menu.tscn is not named")
        check("scripts/hello.gd" in found.get("Hebrew", {}), "Hebrew text in scripts/hello.gd is not named")
        check("i18n/strings.csv" in found.get("Tamil", {}), "language column 'ta' in the CSV is not named")
        check("i18n/km.po" in found.get("Khmer", {}), "language header 'km' in km.po is not named")
        check(".godot/cache.cfg" not in found.get("Arabic", {}), "the .godot folder must be skipped")
        text = scan.describe(found)
        check("Arabic: ui/menu.tscn" in text and "Thai: i18n/th.po" in text, "the description does not name the files")

        # build_slim_template.py stops before it builds when the scan finds such scripts.
        (proj / "godot-noa-build-profile.json").write_text("{}")
        r = subprocess.run(
            [
                sys.executable,
                str(Path(__file__).resolve().parent / "build_slim_template.py"),
                "--editor",
                "unused",
                "--project",
                str(proj),
                "--keep-profile",
                "--fallback-text-server",
            ],
            text=True,
            capture_output=True,
        )
        check(r.returncode != 0, "the build must stop when the project needs the advanced text server")
        check("Arabic" in r.stdout and "ui/menu.tscn" in r.stdout, "the stop message does not name the script and file")
        check(
            "--force-fallback-text-server" in (r.stdout + r.stderr),
            "the stop message does not name the way to force it",
        )

    if failures:
        print("FAILED:")
        for f in failures:
            print(" -", f)
        sys.exit(1)
    print("OK: text_server_scan finds right-to-left and complex scripts and ignores the rest.")


if __name__ == "__main__":
    main()
