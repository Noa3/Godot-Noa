#!/usr/bin/env python3
"""Builds templates/<version>/index.json from the template folders.

Every folder with a template.json is one project template. All its other files (except template.json and
preview.png) are copied into a new project. The index lists them with their size and SHA-256 so that the
editor can check what it downloads. Run this after changing anything below templates/.

    python3 tools/godot-noa/make_template_index.py [--check] [templates-dir]

With --check nothing is written. The script exits with 1 and lists the stale index.json files when an index
does not match the template folders, otherwise with 0 (for a pre-push hook or CI).
"""

import hashlib
import json
import os
import sys

args = [a for a in sys.argv[1:] if a != "--check"]
check = len(args) != len(sys.argv) - 1
root = args[0] if args else os.path.join(os.path.dirname(__file__), "..", "..", "templates")
root = os.path.abspath(root)
stale = []


def sha256_of(path):
    h = hashlib.sha256()
    with open(path, "rb") as fh:
        h.update(fh.read())
    return h.hexdigest()


for version in sorted(os.listdir(root)):
    version_dir = os.path.join(root, version)
    if not os.path.isdir(version_dir):
        continue
    templates = []
    for tid in sorted(os.listdir(version_dir)):
        tdir = os.path.join(version_dir, tid)
        meta_path = os.path.join(tdir, "template.json")
        if not os.path.isfile(meta_path):
            continue
        with open(meta_path, encoding="utf-8") as fh:
            meta = json.load(fh)
        meta["id"] = tid
        files = []
        preview = None
        for dirpath, _dirs, names in os.walk(tdir):
            for name in sorted(names):
                full = os.path.join(dirpath, name)
                rel = os.path.relpath(full, tdir).replace(os.sep, "/")
                if rel == "template.json":
                    continue
                entry = {"path": rel, "size": os.path.getsize(full), "sha256": sha256_of(full)}
                if rel == "preview.png":
                    preview = entry
                else:
                    files.append(entry)
        files.sort(key=lambda e: e["path"])
        meta["files"] = files
        if preview:
            meta["preview"] = preview
        templates.append(meta)
    index = {"format": 1, "engine": version, "templates": templates}
    index_path = os.path.join(version_dir, "index.json")
    if check:
        try:
            with open(index_path, encoding="utf-8", newline="") as fh:
                current = fh.read().replace("\r\n", "\n")
        except OSError:
            current = ""
        if current != json.dumps(index, indent="\t") + "\n":
            stale.append(index_path)
            print(f"{version}: index.json is stale")
        else:
            print(f"{version}: index.json is up to date")
        continue
    with open(index_path, "w", encoding="utf-8", newline="\n") as fh:
        json.dump(index, fh, indent="\t")
        fh.write("\n")
    print(f"{version}: {len(templates)} templates")

if stale:
    print("Run python3 tools/godot-noa/make_template_index.py and commit the result.")
    sys.exit(1)
