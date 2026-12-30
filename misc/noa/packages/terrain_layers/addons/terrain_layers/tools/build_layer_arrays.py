#!/usr/bin/env python3
"""Builds the two stacked PNGs of Terrain Layers from CC0 photo scans (Poly Haven and ambientCG).

    python3 build_layer_arrays.py [--out DIR] [--size 1024] [--cache DIR] [--sources FILE]

Needs Pillow and NumPy (pip install pillow numpy). The scans are downloaded once into the cache folder (about 25 MB per
layer at 2k) and reused afterwards; use --offline to fail instead of downloading. Nothing is downloaded without running
this script: the package itself ships no photo textures.

Writes into DIR (default ./terrain_layers next to where you run it, inside your project, e.g. res://terrain_layers/):
    terrain_albedo_h12.png   layers stacked top to bottom; RGB = albedo (sRGB), A = height (normalised per layer)
    terrain_normal_r12.png   RGB = normal (OpenGL, +Y up), A = roughness
    terrain_layers.json      names, tile sizes, mean colours, sources (read by TerrainLayerSet.from_arrays)
    CREDITS.md               source, author and licence of every layer (all CC0 1.0)
    *.png.import             import settings: "2D Array", vertical slices, VRAM compressed (the editor uses them on the next scan)

Poly Haven and ambientCG assets are CC0 1.0: free for any use, no attribution needed (CREDITS.md is a courtesy).
"""
import argparse
import io
import json
import os
import sys
import urllib.request
import zipfile

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
UA = {"User-Agent": "TerrainLayers-builder/1.0 (Godot package; CC0 texture fetch)"}


def fetch(url, dest, offline):
    if os.path.exists(dest) and os.path.getsize(dest) > 0:
        return dest
    if offline:
        sys.exit(f"offline: {dest} is not in the cache")
    os.makedirs(os.path.dirname(dest), exist_ok=True)
    request = urllib.request.Request(url, headers=UA)
    with urllib.request.urlopen(request, timeout=180) as response, open(dest, "wb") as f:
        f.write(response.read())
    return dest


def polyhaven(asset, cache, offline):
    files_json = os.path.join(cache, asset, "files.json")
    info_json = os.path.join(cache, asset, "info.json")
    fetch(f"https://api.polyhaven.com/files/{asset}", files_json, offline)
    fetch(f"https://api.polyhaven.com/info/{asset}", info_json, offline)
    with open(files_json, encoding="utf-8") as f:
        files = json.load(f)
    with open(info_json, encoding="utf-8") as f:
        info = json.load(f)

    def pick(key, fmt="jpg"):
        node = files.get(key, {}).get("2k", {})
        return node.get(fmt, node.get("png", {})).get("url")

    wanted = {"albedo": pick("Diffuse"), "normal": pick("nor_gl"), "rough": pick("Rough"),
              "height": pick("Displacement", "png") or pick("Displacement")}
    maps = {}
    for key, url in wanted.items():
        if url:
            maps[key] = fetch(url, os.path.join(cache, asset, os.path.basename(url.split("?")[0])), offline)
    return maps, f"https://polyhaven.com/a/{asset}", ", ".join(info.get("authors", {}).keys())


def ambientcg(asset, cache, offline):
    archive = fetch(f"https://ambientcg.com/get?file={asset}_2K-JPG.zip", os.path.join(cache, asset, f"{asset}_2K-JPG.zip"), offline)
    maps = {}
    with zipfile.ZipFile(archive) as zf:
        for name in zf.namelist():
            low = name.lower()
            key = ("albedo" if "_color" in low else "normal" if "_normalgl" in low else
                   "rough" if "_roughness" in low else "height" if "_displacement" in low else None)
            if key:
                dest = os.path.join(cache, asset, os.path.basename(name))
                if not os.path.exists(dest):
                    with open(dest, "wb") as f:
                        f.write(zf.read(name))
                maps[key] = dest
    return maps, f"https://ambientcg.com/view?id={asset}", "ambientCG (Lennart Demes)"


def load(path, mode, size):
    image = Image.open(path)
    if mode == "L":
        if image.mode not in ("L", "I", "I;16", "F"):
            image = image.convert("L")
        if image.mode != "L":
            array = np.asarray(image, dtype=np.float64)
            array = (array - array.min()) / max(1e-6, array.max() - array.min()) * 255.0
            image = Image.fromarray(array.astype(np.uint8), "L")
    else:
        image = image.convert(mode)
    return np.asarray(image.resize((size, size), Image.LANCZOS))


def import_file(png, count):
    """Import settings of a stacked PNG as a texture array (vertical slices, VRAM compressed)."""
    return (
        "[remap]\n\nimporter=\"2d_array_texture\"\ntype=\"CompressedTexture2DArray\"\n\n"
        "[deps]\n\nsource_file=\"%s\"\n\n"
        "[params]\n\ncompress/mode=2\ncompress/high_quality=false\ncompress/lossy_quality=0.7\n"
        "compress/channel_pack=0\nmipmaps/generate=true\nmipmaps/limit=-1\nslices/horizontal=1\nslices/vertical=%d\n" % (png, count))


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--out", default="terrain_layers", help="output folder (default ./terrain_layers)")
    parser.add_argument("--size", type=int, default=1024, help="pixels per layer, 512, 1024 or 2048")
    parser.add_argument("--cache", default=os.path.join(os.path.expanduser("~"), ".cache", "terrain_layers"),
                        help="where the downloaded scans are kept")
    parser.add_argument("--sources", default=os.path.join(HERE, "layer_sources.json"))
    parser.add_argument("--offline", action="store_true", help="use only the cache")
    parser.add_argument("--res-path", default="", help="res:// path of the output folder, for the .import files")
    args = parser.parse_args()

    with open(args.sources, encoding="utf-8") as f:
        layers = json.load(f)["layers"]
    os.makedirs(args.out, exist_ok=True)
    albedo_strip, normal_strip, meta = [], [], []
    for index, layer in enumerate(layers):
        asset = layer["id"]
        fetch_maps = polyhaven if layer["provider"] == "polyhaven" else ambientcg
        maps, page, authors = fetch_maps(asset, args.cache, args.offline)
        missing = [k for k in ("albedo", "normal", "rough") if k not in maps]
        if missing:
            sys.exit(f"{asset}: missing maps {missing}")
        albedo = load(maps["albedo"], "RGB", args.size)
        normal = load(maps["normal"], "RGB", args.size)
        rough = load(maps["rough"], "L", args.size)
        if "height" in maps:
            height = load(maps["height"], "L", args.size).astype(np.float64)
        else:
            height = albedo.astype(np.float64).mean(axis=2)
        low, high = np.percentile(height, 1), np.percentile(height, 99)
        height = (np.clip((height - low) / max(1e-6, high - low), 0, 1) * 255).astype(np.uint8)
        albedo_strip.append(np.dstack([albedo, height]))
        normal_strip.append(np.dstack([normal, rough]))
        # mean colour in linear light, given back as sRGB
        linear = np.where(albedo / 255.0 <= 0.04045, albedo / 255.0 / 12.92, ((albedo / 255.0 + 0.055) / 1.055) ** 2.4)
        mean_linear = linear.reshape(-1, 3).mean(axis=0)
        mean_srgb = np.where(mean_linear <= 0.0031308, mean_linear * 12.92, 1.055 * mean_linear ** (1 / 2.4) - 0.055)
        meta.append({"layer": index, "name": layer["name"], "provider": layer["provider"], "asset_id": asset, "url": page,
                     "authors": authors, "license": "CC0 1.0", "tile_m": layer.get("tile_m", 3.0),
                     "mean_albedo_srgb": [round(float(x), 4) for x in mean_srgb],
                     "mean_roughness": round(float(rough.mean() / 255.0), 4)})
        print(f"layer {index:2d} {layer['name']:16s} {asset}")

    count = len(meta)
    albedo_png = os.path.join(args.out, "terrain_albedo_h12.png")
    normal_png = os.path.join(args.out, "terrain_normal_r12.png")
    Image.fromarray(np.vstack(albedo_strip), "RGBA").save(albedo_png, optimize=True)
    Image.fromarray(np.vstack(normal_strip), "RGBA").save(normal_png, optimize=True)
    with open(os.path.join(args.out, "terrain_layers.json"), "w", encoding="utf-8") as f:
        json.dump({"layer_size_px": args.size, "layers": meta}, f, indent=2)
    with open(os.path.join(args.out, "CREDITS.md"), "w", encoding="utf-8") as f:
        f.write("# Terrain layer textures\n\nAll layers are CC0 1.0 (public domain dedication); attribution is not required, this list is a courtesy.\n\n")
        f.write("| Layer | Name | Source | Author |\n| --- | --- | --- | --- |\n")
        for m in meta:
            f.write(f"| {m['layer']} | {m['name']} | [{m['asset_id']}]({m['url']}) | {m['authors']} |\n")
    res = args.res_path.rstrip("/") + "/" if args.res_path else "res://" + os.path.basename(os.path.abspath(args.out)) + "/"
    for png in (albedo_png, normal_png):
        with open(png + ".import", "w", encoding="utf-8") as f:
            f.write(import_file(res + os.path.basename(png), count))
    print(f"{count} layers at {args.size} px -> {args.out}")


if __name__ == "__main__":
    main()
