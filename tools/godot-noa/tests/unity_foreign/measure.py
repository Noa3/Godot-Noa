#!/usr/bin/env python3
"""Imports a foreign (openly licensed) Unity project in a scratch folder and measures how far the import gets.

Usage: measure.py UNITY_PROJECT_DIR NAME [--out /tmp/unity_foreign] [--godot PATH] [--seconds 20]
The project is only read and copied below --out; nothing of it is kept in the repository. Prints one JSON object:
  scripts       .cs files in Assets
  compiled      scripts left after unity_build_scripts.py removed the ones that do not compile
  top_errors    most frequent compiler messages of the removed scripts (names of missing APIs)
  scenes        .unity files, scenes_ok = scenes that imported into a PackedScene
  report        unsupported-feature lines of unity_import_report.md (count, key)
  start         main scene started headless: exit code and number of ERROR / exception lines in the first seconds
Needs the mono editor build with unity_import and a .NET 10 SDK (see ../unity_3d/run.sh for the environment).
Everything runs inside the container; the scripts of the project are compiled but only run through the engine's headless start.
"""

import os as _os

_os.environ.setdefault(
    "GODOTN_UNITY_BUILD", "1"
)  # Compiling an imported project asks first in the editor; measuring is headless.
import argparse
import collections
import glob
import json
import os
import re
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", "..", ".."))

ap = argparse.ArgumentParser()
ap.add_argument("project")
ap.add_argument("name")
ap.add_argument("--out", default="/tmp/unity_foreign")
ap.add_argument("--godot", default=os.path.join(ROOT, "bin", "godot.linuxbsd.editor.x86_64.mono"))
ap.add_argument("--seconds", type=int, default=20)
ap.add_argument("--main-scene", default="")
ap.add_argument("--no-start", action="store_true")
ap.add_argument("--compat", default="", help="unity_compat folder to use (default: the one in this checkout)")
ap.add_argument("--no-patch", action="store_true", help="leave whole scripts out instead of disabling lines")
a = ap.parse_args()

out = os.path.join(a.out, a.name)
shutil.rmtree(out, ignore_errors=True)
os.makedirs(out)
shutil.copytree(os.path.join(a.project, "Assets"), os.path.join(out, "Assets"))
for extra in ("ProjectSettings", "Packages"):
    if os.path.isdir(os.path.join(a.project, extra)):
        shutil.copytree(os.path.join(a.project, extra), os.path.join(out, extra))
# Packages the manifest takes from a local folder ("file:../../com.example"): their sources become part of the project.
manifest = os.path.join(a.project, "Packages", "manifest.json")
if os.path.exists(manifest):
    try:
        deps = json.load(open(manifest)).get("dependencies", {})
    except ValueError:
        deps = {}
    for pkg, ref in deps.items():
        if isinstance(ref, str) and ref.startswith("file:"):
            src = os.path.normpath(os.path.join(a.project, "Packages", ref[5:]))
            dst = os.path.join(out, "Packages", pkg)
            if os.path.isdir(src) and not os.path.exists(dst):
                shutil.copytree(src, dst, ignore=shutil.ignore_patterns(".git", "Tests~", "Documentation~"))
compat = a.compat or os.path.join(ROOT, "unity_compat")
os.makedirs(os.path.join(out, "addons", "unity_compat"))
for sub in ("UnityEngine.Core", "UnityEngine.Godot"):
    for f in glob.glob(os.path.join(compat, sub, "*.cs")):
        shutil.copy(f, os.path.join(out, "addons", "unity_compat"))
if os.environ.get("NUGET_CONFIG"):
    shutil.copy(os.environ["NUGET_CONFIG"], os.path.join(out, "nuget.config"))

# Main scene: the first enabled scene of the build settings, else the first .unity file.
main = a.main_scene
if not main:
    bs = os.path.join(a.project, "ProjectSettings", "EditorBuildSettings.asset")
    if os.path.exists(bs):
        m = re.search(r"enabled: 1\s+path: (\S.*?\.unity)", open(bs, errors="ignore").read())
        if m:
            main = m.group(1).strip()
scenes = sorted(glob.glob(os.path.join(out, "Assets", "**", "*.unity"), recursive=True))
if not main or not os.path.exists(os.path.join(out, main)):
    main = os.path.relpath(scenes[0], out).replace(os.sep, "/") if scenes else ""
LINES = (
    [(5, 3), (5, 4), (5, 5), (5, 6)]
    + [(2017, m) for m in range(1, 5)]
    + [(2018, m) for m in range(1, 5)]
    + [(2019, m) for m in range(1, 5)]
)
LINES += (
    [(2020, m) for m in range(1, 4)]
    + [(2021, m) for m in range(1, 4)]
    + [(2022, m) for m in range(1, 4)]
    + [(2023, 1), (2023, 2)]
    + [(6000, m) for m in range(0, 7)]
)


def define_constants(version):
    """The symbols UnityProject::define_constants() writes into the project file of a converted project."""
    parts = (version.split(".") + ["0", "0"])[:2]
    year, minor = (int(parts[0]), int(parts[1])) if parts[0].isdigit() and parts[1].isdigit() else (2022, 3)
    year, minor = (year, minor) if year > 0 else (2022, 3)
    out = [f"UNITY_{y}_{m}_OR_NEWER" for y, m in LINES if (y, m) <= (year, minor)]
    if os.environ.get("MEASURE_NO_DEFINES"):
        return ""
    if not os.environ.get("MEASURE_VERSION_DEFINES"):
        return "UNITY_STANDALONE;UNITY_STANDALONE_LINUX;ENABLE_MONO;UNITY_ASSERTIONS"  # What UnityProject::define_constants writes.
    return ";".join(
        out
        + [
            f"UNITY_{year}_{minor}",
            f"UNITY_{year}",
            "UNITY_STANDALONE",
            "UNITY_STANDALONE_LINUX",
            "ENABLE_MONO",
            "UNITY_ASSERTIONS",
        ]
    )


unity_version = ""
pv = os.path.join(a.project, "ProjectSettings", "ProjectVersion.txt")
if os.path.exists(pv):
    m = re.search(r"m_EditorVersion:\s*(\S+)", open(pv, errors="ignore").read())
    unity_version = m.group(1) if m else ""
open(os.path.join(out, "project.godot"), "w").write(f'''config_version=5
[application]
config/name="{a.name}"
run/main_scene="res://{main}"
[autoload]
UnityBootstrap="*res://addons/unity_compat/UnityBootstrap.cs"
[dotnet]
project/assembly_name="{a.name}"
[unity_import]
source_unity_version="{unity_version}"
[display]
window/size/viewport_width=1152
window/size/viewport_height=648
[physics]
2d/physics_engine="GodotPhysics2D"
3d/physics_engine="GodotPhysics3D"
''')
open(os.path.join(out, a.name + ".csproj"), "w").write(
    """<Project Sdk="Godot.NET.Sdk/4.9.0-dev">
  <PropertyGroup>
    <TargetFramework>net10.0</TargetFramework>
    <EnableDynamicLoading>true</EnableDynamicLoading>
    <ImplicitUsings>disable</ImplicitUsings>
    <Nullable>disable</Nullable>
    <GenerateAssemblyInfo>false</GenerateAssemblyInfo>
    <AllowUnsafeBlocks>true</AllowUnsafeBlocks>
    <DefineConstants>$(DefineConstants);@@DEFINES@@</DefineConstants>
  </PropertyGroup>
  <Import Project="unity_excluded_scripts.props" Condition="Exists('unity_excluded_scripts.props')" />
</Project>
""".replace("@@DEFINES@@", define_constants(unity_version))
)

result = {"name": a.name}
all_scripts = glob.glob(os.path.join(out, "Assets", "**", "*.cs"), recursive=True) + glob.glob(
    os.path.join(out, "Packages", "**", "*.cs"), recursive=True
)
result["scripts"] = len(all_scripts)

# 1. Compile.
r = subprocess.run(
    [sys.executable, os.path.join(ROOT, "tools", "godot-noa", "unity_build_scripts.py"), out]
    + (["--no-patch"] if a.no_patch else [])
    + ["--errors", os.path.join(out, "compile_errors.json")],
    capture_output=True,
    text=True,
    cwd=out,
)
props = os.path.join(out, "unity_excluded_scripts.props")
excluded = re.findall(r'Compile Remove="([^"]+)"', open(props).read()) if os.path.exists(props) else []
result["build"] = (r.stdout.strip().splitlines() or [r.stderr[-200:]])[-1]
m = re.search(r"(\d+) editor/test script\(s\) not in the build, (\d+) script", result["build"])
result["not_in_build"] = int(m.group(1)) if m else 0
result["failed_to_compile"] = int(m.group(2)) if m else len(excluded)
m2 = re.search(r"(\d+) line\(s\) disabled in (\d+) script", result["build"])
result["disabled_lines"] = int(m2.group(1)) if m2 else 0
result["patched_scripts"] = int(m2.group(2)) if m2 else 0
result["runtime_scripts"] = result["scripts"] - result["not_in_build"]
result["compiled"] = result["runtime_scripts"] - result["failed_to_compile"]
result["fully_compiled"] = result["compiled"] - result["patched_scripts"]
rep = os.path.join(out, "unity_import_report.md")
errs: collections.Counter[str] = collections.Counter()
if os.path.exists(rep):
    for line in open(rep, errors="ignore"):
        m = re.match(r"- `.*?`: (CS\d+: .*?) \(line \d+\)", line)
        if m:
            errs[re.sub(r"'[^']*\.cs'", "'...'", m.group(1))] += 1
result["top_errors"] = errs.most_common(12)

# 2. Import.
imp = subprocess.run([a.godot, "--headless", "--path", out, "--import"], capture_output=True, text=True, timeout=3000)
result["import_exit"] = imp.returncode
result["scenes"] = len(scenes)
result["scenes_ok"] = sum(
    1 for s in scenes if glob.glob(os.path.join(out, ".godot", "imported", os.path.basename(s) + "-*.scn"))
)
result["import_errors"] = len([ln for ln in (imp.stdout + imp.stderr).splitlines() if "ERROR" in ln])
lines = []
if os.path.exists(rep):
    for ln in open(rep, errors="ignore").read().splitlines():
        m = re.match(r"\|\s*(\d+)\s*\|\s*(\d+)\s*\|\s*(.+?)\s*\|", ln)
        if m:
            lines.append((int(m.group(1)), m.group(3)))
    lines.sort(reverse=True)
result["report"] = lines[:25]

# 3. Start the main scene.
if main and not a.no_start:
    try:
        st = subprocess.run(
            [
                a.godot,
                "--headless",
                "--path",
                out,
                "--fixed-fps",
                "60",
                "-s",
                os.path.join(os.path.dirname(os.path.abspath(__file__)), "check_scene.gd"),
            ],
            capture_output=True,
            text=True,
            timeout=a.seconds * 6 + 120,
        )
        text, code = st.stdout + st.stderr, st.returncode
    except subprocess.TimeoutExpired as e:
        text = e.stdout.decode(errors="ignore") if isinstance(e.stdout, bytes) else str(e.stdout or "")
        code = -1  # timeout
    bad = [
        ln
        for ln in text.splitlines()
        if re.search(r"ERROR|Exception", ln)
        and "leaked" not in ln
        and "still in use" not in ln
        and "Pages in use" not in ln
    ]
    kinds = collections.Counter(re.sub(r"\d+", "N", re.sub(r"'[^']*'", "'..'", ln.strip()))[:140] for ln in bad)
    chk = re.search(r"FOREIGN_CHECK (.*)", text)
    result["start"] = {
        "exit": code,
        "error_lines": len(bad),
        "top": kinds.most_common(8),
        "main": main,
        "check": chk.group(1) if chk else "no summary line (scene did not load)",
        "script_exceptions": len([
            ln for ln in text.splitlines() if re.search(r"Unhandled exception|Exception:|\bat .*\.cs:line", ln)
        ]),
    }
print(json.dumps(result, indent=1))
