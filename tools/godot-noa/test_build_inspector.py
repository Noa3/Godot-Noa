#!/usr/bin/env python3
"""Godot-Noa: end-to-end test of the Build Size Inspector.

Exports tests/build_inspector_project as a plain pack, as a pack with Compress Files, and as a zip with the given
editor binary (headless, no export templates), reads each with `--inspect-build` and checks the report: sizes, the
source file of an imported texture, what uses it, the hints (and that they go away when the option is on), files
stored twice, and the JSON.

  python3 tools/godot-noa/test_build_inspector.py --editor bin/godot.linuxbsd.editor.x86_64
"""

import argparse
import json
import os
import shutil
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "tests" / "build_inspector_project"
os.environ.update(LC_ALL="C", LANG="C", LANGUAGE="en")


def run(cmd, env=None, **kw):
    print("+", " ".join(str(c) for c in cmd), flush=True)
    try:
        return subprocess.run([str(c) for c in cmd], text=True, capture_output=True, env=env, timeout=300, **kw)
    except subprocess.TimeoutExpired as e:
        sys.exit(f"Timed out: {' '.join(str(c) for c in cmd)}\n{(e.stdout or b'')[-1500:]}")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--editor", required=True, help="Godot-Noa editor binary.")
    args = ap.parse_args()
    editor = Path(args.editor).resolve()
    failures = []

    def check(cond, message):
        if not cond:
            failures.append(message)

    with tempfile.TemporaryDirectory(prefix="godot-noa-inspector-") as tmp:
        work = Path(tmp)
        project = work / "project"
        shutil.copytree(PROJECT, project)
        env = dict(os.environ, XDG_CACHE_HOME=str(work / "cache"), HOME=str(work / "home"))
        (work / "home").mkdir()

        run([editor, "--headless", "--path", project, "--import"], env=env)
        r = run(
            [editor, "--headless", "--path", project, "--script", HERE / "tests" / "make_inspector_fixtures.gd"],
            env=env,
        )
        if "FIXTURE: inspector done" not in r.stdout:
            sys.stdout.write((r.stdout + r.stderr)[-3000:])
            sys.exit("Test setup error: fixtures were not made.")
        run([editor, "--headless", "--path", project, "--import"], env=env)
        # Imports: VRAM compressed with mipmaps (big), VRAM uncompressed (raw), the WAV without compression.
        settings = {
            "tex_big.png": ("compress/mode=2", True),
            "tex_raw.png": ("compress/mode=3", True),
            "tex_unused.png": ("compress/mode=2", True),
        }
        later = time.time() + 10
        for name, (mode, mips) in settings.items():
            imp = project / f"{name}.import"
            text = imp.read_text()
            for old in ("compress/mode=0", "compress/mode=1"):
                text = text.replace(old, mode)
            text = text.replace("mipmaps/generate=false", "mipmaps/generate=true")
            imp.write_text(text)
            os.utime(imp, (later, later))
            for old in (project / ".godot" / "imported").glob(f"{name}-*"):
                old.unlink()
        wav = project / "sound.wav.import"
        text = wav.read_text()
        if "compress/mode=" in text:
            import re

            text = re.sub(r"compress/mode=\d", "compress/mode=0", text)
            wav.write_text(text)
            os.utime(wav, (later, later))
            for old in (project / ".godot" / "imported").glob("sound.wav-*"):
                old.unlink()
        run([editor, "--headless", "--path", project, "--import"], env=env)
        for name in settings:
            if "path.s3tc" not in (project / f"{name}.import").read_text() and "mode=2" in settings[name][0]:
                sys.exit(f"Test setup error: {name} was not reimported as a VRAM compressed texture.")

        def export(name, compress):
            text = (PROJECT / "export_presets.cfg").read_text()
            text = text.replace(
                "godot_noa/compress_files=false", f"godot_noa/compress_files={'true' if compress else 'false'}"
            )
            (project / "export_presets.cfg").write_text(text)
            out = work / name
            r = run([editor, "--headless", "--path", project, "--export-pack", "Linux", out], env=env)
            if not out.exists():
                sys.stdout.write((r.stdout + r.stderr)[-3000:])
                sys.exit(f"Test setup error: {name} was not exported.")
            return out

        def inspect(build, report_name):
            report = work / report_name
            r = run(
                [
                    editor,
                    "--headless",
                    "--editor",
                    "--path",
                    project,
                    f"--inspect-build={build}",
                    f"--inspect-build-report={report}",
                ],
                env=env,
            )
            if r.returncode != 0 or not report.exists():
                sys.stdout.write((r.stdout + r.stderr)[-3000:])
                failures.append(f"{build.name}: --inspect-build failed (exit {r.returncode})")
                return None, r.stdout
            return json.loads(report.read_text()), r.stdout

        # 1. A plain pack.
        plain = export("plain.pck", False)
        data, text = inspect(plain, "plain.json")
        if data:
            files = {e["path"]: e for e in data["biggest"]}
            check(data["kind"] == "pck", f"kind should be pck, is {data['kind']}")
            check(data["game_stored_bytes"] > 0 and data["file_count"] >= 8, "the pack should have its files")
            big = next((e for p, e in files.items() if p.endswith(".ctex") and "tex_big" in p), None)
            check(big is not None, "tex_big's imported texture should be among the biggest files")
            if big:
                check(big.get("source") == "res://tex_big.png", f"source of the big texture: {big.get('source')}")
                check(big.get("source_bytes", 0) > 0, "the source file's size should be known")
                check("res://main.tscn" in big.get("used_by", []), f"main.tscn uses the texture: {big.get('used_by')}")
                check("2048 x 1024" in big.get("info", ""), f"info should name the size: {big.get('info')}")
                ids = {h["id"] for h in big["hints"]}
                check("texture_scale" in ids, f"a 2048 wide texture should get the texture_scale hint: {ids}")
                check("compress_files" in ids or big["stored_bytes"] < 300000, f"compress hint expected: {ids}")
            unused = next((e for p, e in files.items() if "tex_unused" in p), None)
            check(
                unused is not None and any(h["id"] == "unused" for h in unused["hints"]),
                "tex_unused should get the unused hint",
            )
            raw = next((e for p, e in files.items() if p.endswith(".ctex") and "tex_raw" in p), None)
            check(
                raw is not None and any(h["id"] == "texture_vram" for h in raw["hints"]),
                f"tex_raw (uncompressed) should get texture_vram: {raw}",
            )
            check(
                raw is not None and "res://main.gd" in raw.get("used_by", []),
                f"main.gd preloads tex_raw, so it should be listed as a user: {raw and raw.get('used_by')}",
            )
            check(
                raw is not None and not any(h["id"] == "unused" for h in raw["hints"]),
                "tex_raw is used by a script and must not be called unused",
            )
            sound = next((e for p, e in files.items() if p.endswith(".sample")), None)
            check(
                sound is not None and any(h["id"] == "audio_wav" for h in sound["hints"]),
                f"the WAV should get audio_wav: {sound}",
            )
            check(
                len(data["duplicates"]) == 1 and data["duplicates"][0]["wasted_bytes"] == 20000,
                f"duplicates: {data['duplicates']}",
            )
            large = files.get("res://data/large.json")
            check(
                large is not None and any(h["id"] == "compress_files" for h in large["hints"]),
                f"large.json should get compress_files: {large}",
            )
            if large:
                check(
                    large["estimated_bytes_with_compress_files"] < large["stored_bytes"] * 0.5,
                    "large.json estimate should be well below the size",
                )
            check(any(h["id"] == "compress_files" for h in data["hints"]), "the summary should list compress_files")
            check("hero" not in text and "tex_big" in text, "the text report should name the files")
        plain_total = data["game_stored_bytes"] if data else 0

        # 2. The same with Compress Files.
        packed = export("packed.pck", True)
        data2, _ = inspect(packed, "packed.json")
        if data2:
            files = {e["path"]: e for e in data2["biggest"]}
            check(data2["pack_version"] == 5, f"pack version should be 5, is {data2['pack_version']}")
            large = files.get("res://data/large.json")
            check(
                large is not None and large["compressed"] and large["stored_bytes"] < large["unpacked_bytes"] * 0.5,
                f"large.json should be stored compressed: {large}",
            )
            check(
                not any(h["id"] == "compress_files" for e in data2["biggest"] for h in e["hints"] if e["compressed"]),
                "a compressed file should not get the compress hint",
            )
            check(
                data2["game_stored_bytes"] < plain_total,
                f"compressed pack ({data2['game_stored_bytes']}) should be smaller than plain ({plain_total})",
            )
            check(data2["game_unpacked_bytes"] >= plain_total * 0.99, "unpacked size should match the plain pack")

        # 3. A zip.
        r = run([editor, "--headless", "--path", project, "--export-pack", "Linux", work / "plain.zip"], env=env)
        if (work / "plain.zip").exists():
            data3, _ = inspect(work / "plain.zip", "zip.json")
            if data3:
                check(data3["kind"] == "zip", f"kind should be zip, is {data3['kind']}")
                check(data3["file_count"] >= 8, "the zip should list its files")
        else:
            failures.append("the zip export failed")

        # 3b. A program with the pack next to it (Linux export with Embed PCK off): sizes are shown apart.
        game_pck = work / "game.pck"
        game_pck.write_bytes(plain.read_bytes())
        game_exe = work / "game.x86_64"
        game_exe.write_bytes(os.urandom(300000))
        data4, text4 = inspect(game_exe, "program.json")
        if data4 is not None:
            check(data4["pack_bytes"] == game_pck.stat().st_size, "pack_bytes should be the size of the .pck alone")
            check(data4["separate_program_bytes"] == 300000, "separate_program_bytes should be the program's size")
            check(data4["file_bytes"] == game_pck.stat().st_size + 300000, "file_bytes should be pack plus program")
            check(
                "game.pck" in text4 and "game.x86_64" in text4 and " + " in text4,
                "the header should name pack and program apart",
            )

        # 3c. --inspect-build without --editor starts the editor by itself, and without a project it stops with a message.
        report5 = work / "noeditor.json"
        r = run(
            [editor, "--headless", "--path", project, f"--inspect-build={plain}", f"--inspect-build-report={report5}"],
            env=env,
        )
        check(r.returncode == 0 and report5.exists(), "--inspect-build without --editor should work")
        r = run([editor, "--headless", f"--inspect-build={plain}"], env=env, cwd=work)
        check(
            r.returncode != 0 and "--path" in (r.stdout + r.stderr),
            "without a project it should stop with a hint about --path",
        )

        # 4. A file that is no build.
        junk = work / "junk.bin"
        junk.write_bytes(os.urandom(5000))
        r = run([editor, "--headless", "--editor", "--path", project, f"--inspect-build={junk}"], env=env)
        check(r.returncode != 0, "a file that is no build should make the tool fail")

    if failures:
        print("FAILED:")
        for f in failures:
            print(" -", f)
        sys.exit(1)
    print("RESULT: PASS")


if __name__ == "__main__":
    main()
