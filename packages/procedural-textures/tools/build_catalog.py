#!/usr/bin/env python3
"""Builds addons/noa_textures/editor/node_catalog.json from Material Maker's library list.

Usage: python3 tools/build_catalog.py <path of a Material Maker checkout>
Only nodes that exist in nodes/ are listed, so the removed nodes and the helper nodes never show up.
Older versions of nodes (blend, bricks, ...) stay loadable for old graphs but are not offered.
The list of names, categories and default parameters is Material Maker's (MIT); the icons are left out.
"""

import json
import os
import sys

here = os.path.dirname(os.path.abspath(__file__))
package = os.path.join(here, "..", "addons", "noa_textures")
source = sys.argv[1]
shipped = {f[:-4] for f in os.listdir(os.path.join(package, "nodes")) if f.endswith(".mmg")}

library = json.load(open(os.path.join(source, "material_maker", "library", "base.json")))["lib"]
entries = []
seen = set()
for entry in library:
    node_type = entry.get("type")
    tree_item = entry.get("tree_item")
    if tree_item is None or node_type not in shipped:
        continue
    category, _, leaf = tree_item.rpartition("/")
    key = (tree_item, node_type)
    if key in seen:
        continue
    seen.add(key)
    item = {"type": node_type, "name": entry.get("display_name", leaf), "category": category}
    if entry.get("parameters"):
        item["parameters"] = entry["parameters"]
    entries.append(item)
# Nodes that Godot-Noa added (not in Material Maker's library list).
EXTRA = [
    {"type": "texture_input", "name": "Texture Input", "category": "Simple", "parameters": {}},
    {"type": "normal_strength", "name": "Normal Strength", "category": "Filter/Normal Map"},
    {"type": "normal_rotate", "name": "Normal Rotate", "category": "Filter/Normal Map"},
    {"type": "normal_curvature", "name": "Normal Curvature", "category": "Filter/Normal Map"},
    {"type": "normal_roughness", "name": "Normal Roughness", "category": "Filter/Normal Map"},
    {"type": "normal_to_ao", "name": "Normal to AO", "category": "Filter/Normal Map"},
]
for extra in EXTRA:
    if extra["type"] in shipped or extra["type"] == "texture_input":
        entries.append(extra)
entries.sort(key=lambda e: (e["category"], e["name"]))

aliases_path = os.path.join(source, "material_maker", "library", "aliases.json")
aliases = {}
if os.path.exists(aliases_path):
    aliases = json.load(open(aliases_path))

with open(os.path.join(package, "editor", "node_catalog.json"), "w") as f:
    json.dump({"nodes": entries, "aliases": aliases}, f, separators=(",", ":"))
listed = {e["type"] for e in entries}
print(f"{len(entries)} entries, {len(listed)} of {len(shipped)} shipped nodes listed")
print("not listed:", " ".join(sorted(shipped - listed)))
