#!/usr/bin/env python3
"""Compare Godot runs of the Foto-Raum with the Cycles reference.

    python3 compare.py --ref reference.png --out <report folder> default=default.png preset=preset.png [pt=pt.png]

For every region of scene.json it prints the mean luminance of each run against the reference in stops
(log2 of the ratio; 0 is equal, +1 is twice as bright). Frame times are read from <run>.json next to each PNG.
Writes report.md and sheet.png (reference, runs and their difference pictures) into the output folder.
"""

import argparse
import json
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
EPS = 0.002  # linear; keeps black regions from giving huge ratios


def load_linear(path):
    px = np.asarray(Image.open(path).convert("RGB"), dtype=np.float64) / 255.0
    return np.where(px <= 0.04045, px / 12.92, ((px + 0.055) / 1.055) ** 2.4)


def luminance(lin):
    return 0.2126 * lin[..., 0] + 0.7152 * lin[..., 1] + 0.0722 * lin[..., 2]


def region_mean(lin, box):
    h, w = lin.shape[:2]
    x0, y0, x1, y1 = int(box[0] * w), int(box[1] * h), int(box[2] * w), int(box[3] * h)
    return lin[y0:y1, x0:x1].mean(axis=(0, 1))


def label(stops):
    a = abs(stops)
    return "ok" if a <= 0.5 else ("near" if a <= 1.0 else "off")


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--ref", required=True)
    p.add_argument("--out", required=True)
    p.add_argument("--scene", default=os.path.join(HERE, "scene.json"))
    p.add_argument("runs", nargs="+", help="name=file.png")
    args = p.parse_args()

    with open(args.scene) as f:
        regions = json.load(f)["regions"]
    regions = {k: v for k, v in regions.items() if isinstance(v, dict)}
    ref = load_linear(args.ref)
    runs = {}
    for item in args.runs:
        name, path = item.split("=", 1)
        if not os.path.exists(path):
            print(f"skipping {name}: {path} does not exist")
            continue
        runs[name] = path
    if not runs:
        sys.exit("no run pictures found")

    os.makedirs(args.out, exist_ok=True)
    lin = {n: load_linear(p) for n, p in runs.items()}
    ref_y = luminance(ref)

    lines = [
        "# Foto-Raum comparison",
        "",
        "Stops are log2(run / Cycles) of the mean luminance in the region: 0 = equal, +1 = twice as bright.",
        "ok = within half a stop, near = within one, off = more.",
        "",
    ]
    header = "| Region | Cycles (linear) | " + " | ".join(f"{n} (stops)" for n in runs) + " | asks |"
    lines += [header, "|" + "---|" * (3 + len(runs))]
    abs_stops = {n: [] for n in runs}
    for name, region in regions.items():
        ry = luminance(region_mean(ref, region["box"]))
        cells = []
        for n in runs:
            y = luminance(region_mean(lin[n], region["box"]))
            stops = float(np.log2((y + EPS) / (ry + EPS)))
            abs_stops[n].append(abs(stops))
            cells.append(f"{stops:+.2f} {label(stops)}")
        lines.append("| {} | {:.4f} | {} | {} |".format(name, ry, " | ".join(cells), region["asks"]))
    lines += [
        "",
        "## Whole picture",
        "",
        "| Run | mean absolute error (sRGB, of 255) | PSNR (dB) | mean abs. stops over the regions | adapter | level | frames | GPU ms | frame ms |",
        "|---|---|---|---|---|---|---|---|---|",
    ]
    ref_srgb = np.asarray(Image.open(args.ref).convert("RGB"), dtype=np.float64)
    for n, path in runs.items():
        img = np.asarray(Image.open(path).convert("RGB"), dtype=np.float64)
        err = np.abs(img - ref_srgb)
        mse = float(((img - ref_srgb) ** 2).mean())
        psnr = 99.0 if mse == 0 else 10 * np.log10(255.0**2 / mse)
        stats = {}
        js = os.path.splitext(path)[0] + ".json"
        if os.path.exists(js):
            with open(js) as f:
                stats = json.load(f)
        lines.append(
            "| {} | {:.2f} | {:.2f} | {:.2f} | {} | {} | {} | {} | {} |".format(
                n + ("" if stats.get("valid", True) else " (NOT VALID: the renderer was never ready)"),
                err.mean(),
                psnr,
                float(np.mean(abs_stops[n])),
                stats.get("adapter", "?"),
                stats.get("level", "?"),
                stats.get("frames", "?"),
                stats.get("gpu_ms", "?"),
                stats.get("wall_ms", "?"),
            )
        )
    lines += [
        "",
        "GPU ms is 0 when the driver has no GPU timestamps (the AMD iGPU under RADV); use the frame ms there.",
        "",
        "![sheet](sheet.png)",
        "",
    ]
    with open(os.path.join(args.out, "report.md"), "w") as f:
        f.write("\n".join(lines))
    print("\n".join(lines))

    # Contact sheet: reference, every run, and below every run's difference to the reference (brighter = further away).
    w, h = ref.shape[1], ref.shape[0]
    cols = 1 + len(runs)
    sheet = Image.new("RGB", (cols * w, 2 * h), (20, 20, 20))
    d = ImageDraw.Draw(sheet)
    sheet.paste(Image.open(args.ref).convert("RGB"), (0, 0))
    d.text((6, 6), "Cycles (reference)", fill=(255, 255, 0))
    for i, (n, path) in enumerate(runs.items(), start=1):
        sheet.paste(Image.open(path).convert("RGB"), (i * w, 0))
        d.text((i * w + 6, 6), n, fill=(255, 255, 0))
        diff = np.clip(np.abs(luminance(lin[n]) - ref_y) * 3.0, 0, 1)
        heat = np.stack([diff, diff**1.5, diff**3], axis=-1)
        sheet.paste(Image.fromarray((heat * 255).astype(np.uint8)), (i * w, h))
        d.text((i * w + 6, h + 6), f"{n} minus Cycles (x3)", fill=(255, 255, 0))
    sheet.save(os.path.join(args.out, "sheet.png"))


if __name__ == "__main__":
    main()
