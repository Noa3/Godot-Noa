#!/usr/bin/env python3
"""Builds the C# scripts of an imported Unity project and leaves out the ones that do not compile.

A Unity script that uses an API the UnityEngine compatibility layer does not have (or just a package the project
lacks) would stop the whole assembly from building. This runs `dotnet build`, reads the compiler errors, writes the
files that failed into unity_excluded_scripts.props (imported by the project's .csproj) and builds again until
everything that is left compiles. Excluded scripts are listed in unity_import_report.md; with --summary only counts are
written (no file names), like the rest of the report in summary mode.

Usage: unity_build_scripts.py PROJECT_DIR [--summary] [--dotnet PATH]
Exit code 0 if a build succeeded (possibly with scripts left out), 1 otherwise.
"""

import argparse
import json
import os
import re
import subprocess
import sys

ERROR_RE = re.compile(
    r"^(?P<file>.+?\.cs)\((?P<line>\d+),(?P<col>\d+)\): error (?P<code>CS\d+): (?P<msg>.*?)(?: \[.*\])?$"
)


def build(project, dotnet):
    r = subprocess.run([dotnet, "build", "--nologo", "-v", "q"], cwd=project, capture_output=True, text=True)
    return r.returncode, r.stdout + r.stderr


def failing_files(output, project):
    failed = {}
    for line in output.splitlines():
        m = ERROR_RE.match(line.strip())
        if not m:
            continue
        path = os.path.relpath(
            os.path.join(project, m.group("file")) if not os.path.isabs(m.group("file")) else m.group("file"), project
        )
        path = path.replace(os.sep, "/")
        if path.startswith("addons/unity_compat/"):
            continue  # A problem in the compatibility layer itself is not a user script problem.
        failed.setdefault(path, f"{m.group('code')}: {m.group('msg')} (line {m.group('line')})")
    return failed


def _asmdef_for(path, project):
    """Nearest .asmdef above a script (Unity assigns scripts to the assembly definition of their folder)."""
    d = os.path.dirname(os.path.join(project, path))
    while d.startswith(project):
        for f in os.listdir(d):
            if f.endswith(".asmdef"):
                try:
                    return json.load(open(os.path.join(d, f), encoding="utf-8-sig"))
                except (OSError, ValueError):
                    return {}
        if d == project:
            break
        d = os.path.dirname(d)
    return None


def editor_and_test_scripts(project):
    """Scripts that are not part of a player build: Editor folders, editor-only or test assemblies, files that use the
    test framework. Unity compiles them into separate assemblies that a game never loads."""
    found = {}
    for root, dirs, files in os.walk(project):
        rel_root = os.path.relpath(root, project).replace(os.sep, "/")
        if rel_root == "addons/unity_compat" or rel_root.startswith(("addons/unity_compat/", ".godot", "bin", "obj")):
            dirs[:] = []
            continue
        for f in files:
            if not f.endswith(".cs"):
                continue
            rel = (rel_root + "/" + f) if rel_root != "." else f
            parts = rel.split("/")
            if "Editor" in parts[:-1]:
                found[rel] = "editor folder"
                continue
            asm = _asmdef_for(rel, project)
            if asm:
                plats = asm.get("includePlatforms") or []
                refs = " ".join(asm.get("references", []) + asm.get("precompiledReferences", []))
                if (
                    plats == ["Editor"]
                    or "TestAssemblies" in asm.get("optionalUnityReferences", [])
                    or "UnityEngine.TestRunner" in refs
                    or "nunit.framework" in refs
                ):
                    found[rel] = "editor or test assembly"
                    continue
            try:
                head = open(os.path.join(project, rel), encoding="utf-8-sig", errors="ignore").read(6000)
            except OSError:
                continue
            if re.search(r"^\s*using\s+(NUnit\.|UnityEngine\.TestTools)", head, re.M):
                found[rel] = "test code"
    return found


def write_props(project, excluded):
    items = "".join(f'    <Compile Remove="{p}" />\n' for p in sorted(excluded))
    with open(os.path.join(project, "unity_excluded_scripts.props"), "w") as f:
        f.write(f"<Project>\n  <ItemGroup>\n{items}  </ItemGroup>\n</Project>\n")


def write_report(project, excluded, summary, not_in_build=0):
    path = os.path.join(project, "unity_import_report.md")
    section = "\n## Scripts that did not compile\n\n"
    if not_in_build:
        section += f"{not_in_build} editor or test script(s) are not part of a game build (Editor folders, editor/test assemblies) and were not compiled.\n\n"
    if not excluded:
        section += "All scripts compiled.\n"
    elif summary:
        section += f"{len(excluded)} script(s) did not compile and were left out (names hidden in summary mode).\n"
    else:
        section += (
            f"{len(excluded)} script(s) did not compile and were left out; the rest of the project is not affected:\n\n"
        )
        for p, why in sorted(excluded.items()):
            section += f"- `{p}`: {why}\n"
    text = ""
    if os.path.exists(path):
        text = open(path).read()
        text = re.sub(r"\n## Scripts that did not compile\n.*?(?=\n## |\Z)", "", text, flags=re.S)
    open(path, "w").write(text.rstrip("\n") + "\n" + section)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("project")
    ap.add_argument("--summary", action="store_true")
    ap.add_argument("--dotnet", default="dotnet")
    a = ap.parse_args()
    not_in_build = editor_and_test_scripts(a.project)
    excluded = dict(not_in_build)
    for _ in range(50):
        write_props(a.project, excluded)
        code, out = build(a.project, a.dotnet)
        if code == 0:
            write_report(
                a.project, {k: v for k, v in excluded.items() if k not in not_in_build}, a.summary, len(not_in_build)
            )
            print(
                f"build succeeded, {len(not_in_build)} editor/test script(s) not in the build, {len(excluded) - len(not_in_build)} script(s) left out"
            )
            return 0
        failed = {p: w for p, w in failing_files(out, a.project).items() if p not in excluded}
        if not failed:
            print(out)
            print("build failed for a reason that is not a single script; nothing more to leave out")
            return 1
        excluded.update(failed)
    print("gave up after 50 rounds")
    return 1


if __name__ == "__main__":
    sys.exit(main())
