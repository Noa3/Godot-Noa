#!/usr/bin/env python3
"""Read-only: why do script references of a Unity project have no script file in the import?

Run it on a COPY of the project. It reads Assets/, Packages/ and Library/PackageCache/ (nothing is written, nothing is sent
anywhere) and prints only counts per cause. Names of public Unity packages (com.unity.*) are printed; every other name is not.

    python3 tools/godot-noa/unity_script_causes.py /path/to/project [--detail]

--detail also lists every script of a public Unity package (com.unity.*) with its GUID, file name and use count. Those GUIDs
and class names are the same in every project that uses the package, so they say nothing about the project itself.
"""

import collections
import os
import re
import sys

GUID_RE = re.compile(r"m_Script:\s*\{fileID:\s*(-?\d+),\s*guid:\s*([0-9a-f]{32})")
META_GUID_RE = re.compile(r"^guid:\s*([0-9a-f]{32})", re.M)
TEXT_EXT = (".unity", ".prefab", ".asset")


def scan_metas(root, label):
    """{guid: (kind, path)} for the .meta files below root."""
    found = {}
    for dirpath, dirnames, filenames in os.walk(root):
        dirnames[:] = [d for d in dirnames if d != ".git"]
        for f in filenames:
            if not f.endswith(".meta"):
                continue
            base = f[:-5].lower()
            if not (base.endswith(".cs") or base.endswith(".dll")):
                continue
            try:
                with open(os.path.join(dirpath, f), "r", errors="ignore") as fh:
                    m = META_GUID_RE.search(fh.read(2000))
            except OSError:
                continue
            if m:
                found[m.group(1)] = (base.rsplit(".", 1)[1], os.path.join(dirpath, f[:-5]), label)
    return found


def has_asmdef_above(path, stop):
    d = os.path.dirname(path)
    while d.startswith(stop) and len(d) >= len(stop):
        try:
            if any(n.endswith(".asmdef") for n in os.listdir(d)):
                return True
        except OSError:
            return False
        if d == stop:
            break
        d = os.path.dirname(d)
    return False


def package_of(path, cache_root, packages_root):
    for root in (cache_root, packages_root):
        if root and path.startswith(root + os.sep):
            first = path[len(root) + 1 :].split(os.sep)[0]
            return root, first.split("@")[0], os.path.join(root, first)
    return None, None, None


def main():
    detail = "--detail" in sys.argv
    if detail:
        sys.argv.remove("--detail")
    if len(sys.argv) != 2 or not os.path.isdir(sys.argv[1]):
        print(__doc__)
        return 1
    project = os.path.abspath(sys.argv[1])
    assets = os.path.join(project, "Assets")
    packages = os.path.join(project, "Packages")
    cache = os.path.join(project, "Library", "PackageCache")

    metas = {}
    for root, label in ((cache, "cache"), (packages, "packages"), (assets, "assets")):
        if os.path.isdir(root):
            metas.update(scan_metas(root, label))

    uses = collections.Counter()
    files = collections.defaultdict(set)
    guids = collections.defaultdict(set)
    public_uses = collections.Counter()
    public_guids = collections.defaultdict(set)
    script_uses = collections.Counter()
    script_info = {}

    for root in (assets, packages):
        for dirpath, dirnames, filenames in os.walk(root):
            for f in filenames:
                if not f.lower().endswith(TEXT_EXT):
                    continue
                full = os.path.join(dirpath, f)
                try:
                    with open(full, "r", errors="ignore") as fh:
                        text = fh.read()
                except OSError:
                    continue
                if not text.startswith("%YAML"):
                    continue
                for m in GUID_RE.finditer(text):
                    guid = m.group(2)
                    cause = None
                    name = None
                    entry = metas.get(guid)
                    if guid.startswith("0000000000000000"):
                        cause = "Unity built-in"
                    elif entry is None:
                        cause = "really missing (no .meta with this GUID in Assets, Packages or PackageCache)"
                    else:
                        kind, path, label = entry
                        if kind == "dll":
                            cause = "DLL plugin (script class inside a compiled library)"
                        elif label == "assets":
                            cause = "script in Assets (found, listed for reference)"
                        else:
                            _, pkg, pkg_root = package_of(path, cache, packages)
                            asmdef = has_asmdef_above(path, pkg_root) if pkg_root else False
                            public = pkg is not None and (pkg.startswith("com.unity.") or pkg.startswith("unity."))
                            if label == "packages":
                                cause = "embedded or local package folder" + (
                                    " (has asmdef)" if asmdef else " (no asmdef)"
                                )
                            elif public:
                                cause = "public Unity package"
                                name = pkg
                                script_uses[guid] += 1
                                script_info[guid] = (pkg, os.path.basename(path))
                            else:
                                cause = "other registry or git package" + (
                                    " (has asmdef)" if asmdef else " (no asmdef)"
                                )
                    uses[cause] += 1
                    files[cause].add(full)
                    guids[cause].add(guid)
                    if name:
                        public_uses[name] += 1
                        public_guids[name].add(guid)

    print("Script references by cause (uses / files / distinct scripts):")
    for cause, n in uses.most_common():
        print("  %6d / %5d / %4d  %s" % (n, len(files[cause]), len(guids[cause]), cause))
    if public_uses:
        print("\nPublic Unity packages (uses / distinct scripts):")
        for name, n in public_uses.most_common():
            print("  %6d / %4d  %s" % (n, len(public_guids[name]), name))
    if detail and script_uses:
        print("\nPublic package scripts (GUID, package, file, uses):")
        for guid, n in script_uses.most_common():
            pkg, fname = script_info[guid]
            print("  %s  %-40s %-45s %d" % (guid, pkg, fname, n))
    return 0


if __name__ == "__main__":
    sys.exit(main())
