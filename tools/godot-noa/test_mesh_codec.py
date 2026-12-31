#!/usr/bin/env python3
"""GodotN: end-to-end test of the "Compress Meshes" export option (modules/mesh_codec).

Imports tests/mesh_codec_project (a glTF, a binary glTF and an OBJ), exports it twice (option off and on), and checks
that
  * the pack with the option is smaller, has pack version 5, and says so in the export log,
  * every mesh and scene loads from both packs with identical surface data and node tree,
  * the codec round-trips every surface bit-identical, and refuses damaged surfaces (fuzz) without crashing.

  python3 tools/godot-noa/test_mesh_codec.py --editor bin/godot.linuxbsd.editor.x86_64
"""

import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "tests" / "mesh_codec_project"
sys.path.insert(0, str(HERE))
import measure_pck_compression as measure  # noqa: E402

os.environ.update(LC_ALL="C", LANG="C", LANGUAGE="en")

PRESET = """[preset.{n}]

name="{name}"
platform="Linux"
runnable=false
advanced_options=false
dedicated_server=false
custom_features=""
export_filter="all_resources"
include_filter=""
exclude_filter=""
export_path=""
patches=PackedStringArray()
encryption_include_filters=""
encryption_exclude_filters=""
seed=0
encrypt_pck=false
encrypt_directory=false
script_export_mode=2

[preset.{n}.options]

godot_noa/compress_files=false
godot_noa/compress_meshes={meshes}

"""


def run(cmd, env=None, timeout=600):
    print("+", " ".join(str(c) for c in cmd), flush=True)
    try:
        return subprocess.run([str(c) for c in cmd], text=True, capture_output=True, env=env, timeout=timeout)
    except subprocess.TimeoutExpired as e:
        sys.exit(f"Timed out: {' '.join(str(c) for c in cmd)}\n{(e.stdout or b'')[-1500:]}")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--editor", required=True)
    editor = Path(ap.parse_args().editor).resolve()
    failures = []

    def check(ok, msg):
        print(("ok   " if ok else "FAIL ") + msg, flush=True)
        if not ok:
            failures.append(msg)

    with tempfile.TemporaryDirectory(prefix="godot-noa-mesh-codec-") as tmp:
        work = Path(tmp)
        project = work / "project"
        shutil.copytree(PROJECT, project)
        (work / "home").mkdir()
        (work / "home" / "project.godot").write_text("config_version=5\n")
        env = dict(os.environ, XDG_CACHE_HOME=str(work / "cache"), HOME=str(work / "home"))
        (project / "export_presets.cfg").write_text(
            PRESET.format(n=0, name="plain", meshes="false") + PRESET.format(n=1, name="meshes", meshes="true")
        )

        run([editor, "--headless", "--path", project, "--import"], env=env)
        imported = list((project / ".godot" / "imported").glob("*.scn")) + list(
            (project / ".godot" / "imported").glob("*.mesh")
        )
        check(len(imported) >= 3, f"the project imported {len(imported)} scenes/meshes")

        packs = {}
        logs = {}
        for name in ("plain", "meshes"):
            out = work / f"{name}.pck"
            r = run([editor, "--headless", "--path", project, "--export-pack", name, out], env=env)
            logs[name] = r.stdout + r.stderr
            check(out.exists(), f"{name}: pack written")
            packs[name] = out

        check("Compress Meshes" in logs["meshes"], "the export log reports Compress Meshes")
        check("Compress Meshes" not in logs["plain"], "no mesh codec message without the option")
        size_plain, size_meshes = packs["plain"].stat().st_size, packs["meshes"].stat().st_size
        print(f"pack sizes: plain {size_plain}, meshes {size_meshes}")
        check(size_meshes < size_plain * 0.9, "the pack with the mesh codec is at least 10 % smaller")

        def header(pack):
            data = pack.read_bytes()
            start = measure.find_header(data)
            return struct.unpack_from("<I", data, start + 4)[0]

        check(header(packs["plain"]) == 4, "plain pack is version 4")
        check(header(packs["meshes"]) == 5, "pack with the mesh codec is version 5 (other engines refuse it)")

        results = {}
        all_errors = {}
        for name in ("plain", "meshes"):
            r = run(
                [
                    editor,
                    "--headless",
                    "--path",
                    work / "home",
                    "--script",
                    HERE / "tests" / "check_meshes_pack.gd",
                    "--",
                    packs[name],
                ],
                env=env,
            )
            lines = [line for line in r.stdout.splitlines() if line.startswith(("MESH:", "LOAD:"))]
            results[name] = lines
            check(
                not any(line.startswith("MESH:ERROR") for line in lines) and len(lines) > 3,
                f"{name}: the pack was read ({len(lines)} lines)",
            )
            for line in lines:
                if line.startswith("LOAD:"):
                    print(f"{name}: {line}")
            errors = [e for e in (r.stdout + r.stderr).splitlines() if "ERROR" in e and "fontconfig" not in e]
            all_errors[name] = errors
        # The test project has no icon and the like, so some messages are always there: the pack with the codec must
        # not add any.
        check(
            all_errors["meshes"] == all_errors["plain"],
            f"loading the packed meshes gives no errors of its own {all_errors['meshes']}",
        )
        mesh_lines = {n: [line for line in results[n] if line.startswith("MESH:")] for n in results}
        check(
            mesh_lines["plain"] == mesh_lines["meshes"] and len(mesh_lines["plain"]) >= 3,
            "all meshes and scenes load identically from both packs",
        )
        if mesh_lines["plain"] != mesh_lines["meshes"]:
            for a, b in zip(mesh_lines["plain"], mesh_lines["meshes"]):
                if a != b:
                    print("  plain :", a, "\n  meshes:", b)

        # The library: round trip and fuzz, inside the project.
        r = run(
            [editor, "--headless", "--path", project, "--script", HERE / "tests" / "check_mesh_codec.gd"],
            env=env,
            timeout=1200,
        )
        lines = [line for line in r.stdout.splitlines() if line.startswith("CODEC:")]
        print("\n".join(lines))
        done = any(line == "CODEC: done" for line in lines)
        check(done and r.returncode == 0, "codec check and fuzz ran to the end")
        m = re.search(r"surfaces=(\d+) packed=(\d+) mismatches=(\d+)", "\n".join(lines))
        check(
            bool(m) and int(m.group(2)) > 0 and int(m.group(3)) == 0,
            "every packed surface decodes to exactly the original",
        )

    if failures:
        sys.exit("FAILED:\n  " + "\n  ".join(failures))
    print("OK: Compress Meshes behaves as expected (smaller pack, identical meshes, damaged data refused).")


if __name__ == "__main__":
    main()
