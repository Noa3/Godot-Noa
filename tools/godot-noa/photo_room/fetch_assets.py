#!/usr/bin/env python3
"""Download the CC0 textures of the Foto-Raum scene into <dest>/assets/.

Only Poly Haven textures (all CC0, https://polyhaven.com/license) are used. The files are not in the repository:
this script reads the asset names from scene.json, downloads the 1k diffuse and roughness maps, checks the MD5 sum
that the Poly Haven API reports, and writes assets/LICENSES.md with the author and source of every asset.

    python3 fetch_assets.py <dest folder>
"""

import hashlib
import json
import os
import sys
import urllib.request

API = "https://api.polyhaven.com"
HERE = os.path.dirname(os.path.abspath(__file__))
# The API asks for a client name; this one tells nothing about the person or the project.
HEADERS = {"User-Agent": "photo-room-asset-fetch/1.0"}


def get_json(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers=HEADERS), timeout=60) as r:
        return json.load(r)


def download(url, path, md5):
    with urllib.request.urlopen(urllib.request.Request(url, headers=HEADERS), timeout=120) as r:
        data = r.read()
    if hashlib.md5(data).hexdigest() != md5:
        raise SystemExit("checksum mismatch for " + url)
    with open(path, "wb") as f:
        f.write(data)


def main():
    if len(sys.argv) != 2:
        raise SystemExit(__doc__)
    dest = os.path.join(sys.argv[1], "assets")
    os.makedirs(dest, exist_ok=True)
    with open(os.path.join(HERE, "scene.json")) as f:
        scene = json.load(f)
    names = sorted({m["poly_haven"] for m in scene["materials"].values() if "poly_haven" in m})
    lines = [
        "# Licenses of the downloaded assets",
        "",
        "All assets are from Poly Haven and released under CC0 1.0 (public domain), https://polyhaven.com/license.",
        "Nothing here is part of the engine or its repository; `fetch_assets.py` downloads it for the comparison scene.",
        "",
        "| Asset | Author(s) | Source |",
        "|---|---|---|",
    ]
    for name in names:
        info = get_json(f"{API}/info/{name}")
        files = get_json(f"{API}/files/{name}")
        for kind, key in (("diff", "Diffuse"), ("rough", "Rough")):
            entry = files[key]["1k"]["jpg"]
            path = os.path.join(dest, f"{name}_{kind}_1k.jpg")
            if not os.path.exists(path):
                print("downloading", entry["url"])
                download(entry["url"], path, entry["md5"])
        authors = ", ".join(f"{a} ({role.strip()})" for a, role in info.get("authors", {}).items())
        lines.append("| {} | {} | https://polyhaven.com/a/{} |".format(info.get("name", name), authors, name))
    with open(os.path.join(dest, "LICENSES.md"), "w") as f:
        f.write("\n".join(lines) + "\n")
    print("assets ready in", dest)


if __name__ == "__main__":
    main()
