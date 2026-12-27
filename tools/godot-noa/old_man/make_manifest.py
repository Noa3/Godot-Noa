"""Writes manifest.json (relative path -> size in bytes) for an assets folder; main.gd checks it at start and stops when a file is missing or has another size.
Python make_manifest.py <assets dir>"""
import json, os, sys
root = sys.argv[1]
out = {}
for d, _, fs in os.walk(root):
    for f in sorted(fs):
        if f == "manifest.json":
            continue
        p = os.path.join(d, f)
        out[os.path.relpath(p, root).replace(os.sep, "/")] = os.path.getsize(p)
json.dump(dict(sorted(out.items())), open(os.path.join(root, "manifest.json"), "w"), indent=1)
print(len(out), "files")
