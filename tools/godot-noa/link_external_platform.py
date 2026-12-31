#!/usr/bin/env python3
"""Links an external platform folder into platform/ so that SCons finds it.

Godot's build system discovers platforms by looking for platform/*/detect.py. A platform that lives in a private
repository (for example a port that needs a licensed SDK) can stay outside this repository and be linked in for the
build. The link is added to .git/info/exclude, so it can never be committed by accident.

Usage:
    link_external_platform.py check <dir>          Check that <dir> has what the build system needs.
    link_external_platform.py add <dir> [--copy]   Link (or copy) <dir> to platform/<folder name>.
    link_external_platform.py remove <name>        Remove a link made by this tool.
    link_external_platform.py list                  List the platforms in platform/ that are links or marked copies.

This tool changes nothing in the engine sources. It needs no console SDK.
"""

import argparse
import ast
import os
import shutil
import subprocess
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
PLATFORM_DIR = os.path.join(ROOT, "platform")
MARKER = ".external_platform_link"  # Written into copies, so that "remove" never deletes an engine platform.
REQUIRED_DETECT_FUNCTIONS = ["get_name", "can_build", "get_opts", "get_flags", "configure"]
RESERVED = {"android", "ios", "linuxbsd", "macos", "web", "windows", "visionos"}


def _functions(path):
    with open(path, "r", encoding="utf-8") as f:
        tree = ast.parse(f.read(), filename=path)
    return {node.name for node in tree.body if isinstance(node, ast.FunctionDef)}


def check(folder):
    """Returns a list of problems. An empty list means the folder looks like a platform."""
    problems = []
    folder = os.path.abspath(folder)
    if not os.path.isdir(folder):
        return [f"{folder} is not a folder."]
    name = os.path.basename(folder)
    if not name.isidentifier() or name != name.lower():
        problems.append(
            f"The folder name '{name}' must be lower case letters, digits and underscores (it becomes platform=<name>)."
        )
    if name in RESERVED:
        problems.append(f"'{name}' is the name of a platform of the engine. Use another folder name.")
    detect = os.path.join(folder, "detect.py")
    if not os.path.isfile(detect):
        problems.append("detect.py is missing.")
    else:
        try:
            funcs = _functions(detect)
        except SyntaxError as e:
            problems.append(f"detect.py has a syntax error: {e}")
            funcs = set()
        for func in REQUIRED_DETECT_FUNCTIONS:
            if funcs and func not in funcs:
                problems.append(f"detect.py has no function {func}().")
    if not os.path.isfile(os.path.join(folder, "SCsub")):
        problems.append("SCsub is missing.")
    export_dir = os.path.join(folder, "export")
    if os.path.isdir(export_dir):
        text = ""
        path = os.path.join(export_dir, "export.cpp")
        if os.path.isfile(path):
            with open(path, "r", encoding="utf-8", errors="replace") as f:
                text = f.read()
        for func in (f"register_{name}_exporter", f"register_{name}_exporter_types"):
            if func not in text:
                problems.append(f"export/export.cpp does not define {func}() (the editor build calls it).")
    api_dir = os.path.join(folder, "api")
    if os.path.isdir(api_dir):
        text = ""
        path = os.path.join(api_dir, "api.cpp")
        if os.path.isfile(path):
            with open(path, "r", encoding="utf-8", errors="replace") as f:
                text = f.read()
        if f"register_{name}_api" not in text:
            problems.append(f"api/api.cpp does not define register_{name}_api().")
    return problems


def _git_exclude(name, add):
    exclude = os.path.join(ROOT, ".git", "info", "exclude")
    if not os.path.isdir(os.path.join(ROOT, ".git")):
        return
    line = f"/platform/{name}"
    os.makedirs(os.path.dirname(exclude), exist_ok=True)
    lines = []
    if os.path.isfile(exclude):
        with open(exclude, "r", encoding="utf-8") as f:
            lines = f.read().splitlines()
    if add and line not in lines:
        lines.append(line)
    elif not add and line in lines:
        lines.remove(line)
    else:
        return
    with open(exclude, "w", encoding="utf-8") as f:
        f.write("\n".join(lines) + "\n")


def _is_link(path):
    if os.path.islink(path):
        return True
    if os.name == "nt":
        try:
            return bool(os.readlink(path))  # Junctions.
        except (OSError, ValueError):
            return False
    return False


def add(folder, copy):
    folder = os.path.abspath(folder)
    problems = check(folder)
    if problems:
        print(f"Cannot link {folder}:")
        for p in problems:
            print("  - " + p)
        return 1
    name = os.path.basename(folder)
    target = os.path.join(PLATFORM_DIR, name)
    if os.path.lexists(target):
        print(f"platform/{name} exists already. Remove it first: link_external_platform.py remove {name}")
        return 1
    mode = "copy"
    if not copy:
        try:
            os.symlink(folder, target, target_is_directory=True)
            mode = "symlink"
        except (OSError, NotImplementedError):
            if os.name == "nt":
                # Junctions need no administrator rights.
                result = subprocess.run(["cmd", "/c", "mklink", "/J", target, folder], capture_output=True)
                if result.returncode == 0:
                    mode = "junction"
    if mode == "copy":
        shutil.copytree(folder, target)
        with open(os.path.join(target, MARKER), "w", encoding="utf-8") as f:
            f.write(folder + "\n")
    _git_exclude(name, True)
    print(f"Linked platform/{name} ({mode}). Build with: scons platform={name}")
    if mode == "copy":
        print(f"This is a copy: after editing the original, run 'remove {name}' and 'add' again.")
    return 0


def remove(name):
    target = os.path.join(PLATFORM_DIR, name)
    if not os.path.lexists(target):
        print(f"platform/{name} does not exist.")
        return 1
    if _is_link(target):
        if os.name == "nt" and not os.path.islink(target):
            os.rmdir(target)  # Removes a junction without touching what it points to.
        else:
            os.unlink(target)
    elif os.path.isfile(os.path.join(target, MARKER)):
        shutil.rmtree(target)
    else:
        print(f"platform/{name} is not a link or copy made by this tool. Nothing was removed.")
        return 1
    _git_exclude(name, False)
    print(f"Removed platform/{name}.")
    return 0


def list_links():
    found = False
    for name in sorted(os.listdir(PLATFORM_DIR)):
        path = os.path.join(PLATFORM_DIR, name)
        if _is_link(path):
            print(f"{name} -> {os.path.realpath(path)}")
            found = True
        elif os.path.isfile(os.path.join(path, MARKER)):
            print(f"{name} (copy)")
            found = True
    if not found:
        print("No external platforms linked.")
    return 0


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = parser.add_subparsers(dest="command", required=True)
    p = sub.add_parser("check")
    p.add_argument("folder")
    p = sub.add_parser("add")
    p.add_argument("folder")
    p.add_argument("--copy", action="store_true", help="Copy instead of linking.")
    p = sub.add_parser("remove")
    p.add_argument("name")
    sub.add_parser("list")
    args = parser.parse_args()

    if args.command == "check":
        problems = check(args.folder)
        if problems:
            for problem in problems:
                print("- " + problem)
            return 1
        print(f"OK: {args.folder} looks like a platform folder.")
        return 0
    if args.command == "add":
        return add(args.folder, args.copy)
    if args.command == "remove":
        return remove(args.name)
    return list_links()


if __name__ == "__main__":
    sys.exit(main())
