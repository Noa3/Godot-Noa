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
import shutil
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


PATCH_DIR = ".unity_patched"
# Errors that mean the file's structure is broken: blanking single lines cannot repair them.
SYNTAX_CODES = {
    "CS1002",
    "CS1003",
    "CS1513",
    "CS1514",
    "CS1519",
    "CS1022",
    "CS1031",
    "CS1026",
    "CS1525",
    "CS1597",
    "CS8124",
}
MAX_PATCHED_LINES = 25
MAX_BLANK_SHARE = 0.4  # a script with more than this share of its code disabled is left out instead


def file_errors(output, project):
    """{script path: [(line, code, message)]} for scripts of the project (overlay copies map back to the original)."""
    found = {}
    for line in output.splitlines():
        m = ERROR_RE.match(line.strip())
        if not m:
            continue
        f = m.group("file")
        path = os.path.relpath(os.path.join(project, f) if not os.path.isabs(f) else f, project).replace(os.sep, "/")
        if path.startswith(PATCH_DIR + "/"):
            path = path[len(PATCH_DIR) + 1 :]
        if path.startswith("addons/unity_compat/"):
            continue
        entry = (int(m.group("line")), m.group("code"), m.group("msg"))
        if entry not in found.setdefault(path, []):
            found[path].append(entry)
    return found


_STRING_RE = re.compile(r'@?"(?:[^"\\]|\\.)*"|\'(?:[^\'\\]|\\.)*\'')


def _code_of(line):
    """The line without string literals and // comments, for counting brackets."""
    line = _STRING_RE.sub('""', line)
    return line.split("//")[0]


def statement_range(text, index):
    """Zero-based [start, end] lines of the statement or member that contains text[index].

    A single-line statement is just that line. A header such as a method or an if is extended over its
    body, and an if body is followed by an else, so that blanking the range keeps the file balanced.
    """
    depth = 0
    i = index
    while i < len(text):
        code = _code_of(text[i])
        for ch in code:
            if ch in "({[":
                depth += 1
            elif ch in ")}]":
                depth -= 1
        stripped = code.strip()
        if depth <= 0 and stripped.endswith((";", "}")):
            nxt = i + 1
            while nxt < len(text) and not text[nxt].strip():
                nxt += 1
            if stripped.endswith("}") and nxt < len(text) and re.match(r"\s*(else|catch|finally)\b", text[nxt]):
                i = nxt
                continue
            return index, i
        i += 1
    return index, index


def blank_lines(text, error_lines):
    blank = set()
    for n in error_lines:
        if not 0 < n <= len(text) or n - 1 in blank:
            continue
        a, b = statement_range(text, n - 1)
        # A statement of more than 400 lines is most likely a misparse; blank only the line.
        if b - a > 400:
            b = a
        blank.update(range(a, b + 1))
    return blank


def write_patched(project, patched):
    """Copies of scripts with the statements that use missing Unity APIs blanked; the line count stays the same.

    Returns {script: number of lines blanked}.
    """
    shutil.rmtree(os.path.join(project, PATCH_DIR), ignore_errors=True)
    counts = {}
    sizes = {}
    spans = {}
    for rel, lines in patched.items():
        with open(os.path.join(project, rel), encoding="utf-8-sig", errors="replace") as f:
            text = f.read().split("\n")
        blank = blank_lines(text, lines)
        for i in blank:
            text[i] = "// [unity_import] disabled: it uses an API the compatibility layer does not have"
        counts[rel] = len(blank)
        spans[rel] = sorted(i + 1 for i in blank)
        sizes[rel] = sum(1 for t in text if t.strip() and not t.strip().startswith("//")) or 1
        dest = os.path.join(project, PATCH_DIR, rel)
        os.makedirs(os.path.dirname(dest), exist_ok=True)
        with open(dest, "w", encoding="utf-8") as f:
            f.write("\n".join(text))
    return counts, sizes, spans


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
            # Test code declares tests (a test attribute) or uses NUnit's Assert; a stray `using NUnit...;` does not count.
            if re.search(
                r"^\s*\[\s*(?:NUnit\.Framework\.|UnityEngine\.TestTools\.)?(Test|TestCase|TestCaseSource|UnityTest|SetUp|TearDown|OneTimeSetUp|OneTimeTearDown|UnitySetUp|UnityTearDown|TestFixture|Theory|Category)\b",
                head,
                re.M,
            ) or (
                re.search(r"^\s*using\s+NUnit\.Framework\s*;", head, re.M)
                and "Assert." in head
                and "UnityEngine.Assertions" not in head
            ):
                found[rel] = "test code"
    return found


def write_props(project, excluded, patched=None):
    patched = patched or {}
    items = f'    <Compile Remove="{PATCH_DIR}/**" />\n'
    items += "".join(f'    <Compile Remove="{p}" />\n' for p in sorted(excluded))
    items += "".join(
        f'    <Compile Remove="{p}" />\n    <Compile Include="{PATCH_DIR}/{p}" />\n' for p in sorted(patched)
    )
    with open(os.path.join(project, "unity_excluded_scripts.props"), "w") as f:
        f.write(f"<Project>\n  <ItemGroup>\n{items}  </ItemGroup>\n</Project>\n")


def write_report(project, excluded, summary, not_in_build=0, patched=None, blanked_total=0):
    patched = patched or {}
    path = os.path.join(project, "unity_import_report.md")
    section = "\n## Scripts that did not compile\n\n"
    if not_in_build:
        section += f"{not_in_build} editor or test script(s) are not part of a game build (Editor folders, editor/test assemblies) and were not compiled.\n\n"
    if patched:
        n = blanked_total
        section += f"{n} line(s) in {len(patched)} script(s) were disabled (whole statements or members that use Unity APIs the compatibility layer does not have); the rest of those scripts runs.\n\n"
        if not summary:
            for p, v in sorted(patched.items()):
                section += f"- `{p}`: statements at lines {', '.join(str(x) for x in sorted(v))}\n"
            section += "\n"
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
    ap.add_argument("--no-patch", action="store_true", help="leave whole scripts out instead of disabling single lines")
    ap.add_argument(
        "--errors",
        default="",
        help="write every compiler message that led to a disabled line or a left-out script to this JSON file",
    )
    a = ap.parse_args()
    seen = {}
    not_in_build = editor_and_test_scripts(a.project)
    excluded = dict(not_in_build)
    patched = {}
    for _ in range(200):
        blanked, sizes, spans = write_patched(a.project, patched)
        mostly = [r for r in blanked if blanked[r] > MAX_BLANK_SHARE * sizes[r]]
        if mostly:
            for r in mostly:
                excluded[r] = "most of the script uses APIs the compatibility layer does not have"
                patched.pop(r)
            continue
        write_props(a.project, excluded, patched)
        code, out = build(a.project, a.dotnet)
        left_out = {k: v for k, v in excluded.items() if k not in not_in_build}
        if code == 0:
            write_report(a.project, left_out, a.summary, len(not_in_build), patched, sum(blanked.values()))
            # The game logs one warning per disabled statement when it starts (UnityBootstrap reads this file).
            with open(os.path.join(a.project, "unity_disabled_statements.json"), "w") as f:
                json.dump(spans, f, indent=1, sort_keys=True)
            if a.errors:
                with open(a.errors, "w") as f:
                    json.dump({"messages": seen, "left_out": left_out}, f, indent=1, sort_keys=True)
            print(
                f"build succeeded, {len(not_in_build)} editor/test script(s) not in the build, {len(left_out)} script(s) left out, "
                f"{sum(blanked.values())} line(s) disabled in {len(patched)} script(s)"
            )
            return 0
        progress = False
        for path, errs in file_errors(out, a.project).items():
            if path in excluded:
                continue
            lines = {e[0] for e in errs}
            for e in errs:
                seen[f"{path}:{e[0]}"] = f"{e[1]}: {e[2]}"
            now = patched.get(path, set())
            bad = (
                any(e[1] in SYNTAX_CODES for e in errs)
                or not (lines - now)
                or len(now | lines) > (0 if a.no_patch else MAX_PATCHED_LINES)
            )
            if bad:
                first = errs[0]
                excluded[path] = f"{first[1]}: {first[2]} (line {first[0]})"
                patched.pop(path, None)
            else:
                patched[path] = now | lines
            progress = True
        if not progress:
            print(out)
            print("build failed for a reason that is not a single script; nothing more to leave out")
            return 1
    print("gave up after 200 rounds")
    return 1


if __name__ == "__main__":
    sys.exit(main())
