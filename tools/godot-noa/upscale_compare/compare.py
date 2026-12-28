#!/usr/bin/env python3
"""Compare ways to upscale game textures 2x: plain filters against neural models.

Test: take a real 1K colour map (the "truth"), shrink it to 512, upscale it back to 1024 with every method and
compare with the truth. Writes numbers, the time per method and one comparison picture per texture.

Needs only numpy and Pillow (install them in a local venv, see README.md). Nothing is installed system-wide.

  python compare.py fetch                    download the textures and the model runner into ./.upscale-test/
  python compare.py run --gpu 0              run all methods on all textures
  python compare.py run --local DIR          use your own PNG/JPG files (full size = truth) instead of the download list

Every file is checked against a size or hash before it is used. All textures are CC0.
"""

import argparse
import hashlib
import io
import json
import os
import stat
import subprocess
import sys
import tempfile
import time
import urllib.request
import zipfile

import numpy as np
from PIL import Image, ImageDraw, ImageFilter

HERE = os.path.dirname(os.path.abspath(__file__))
UA = "upscale-compare-test/1.0"

# The model runner. Code: MIT (Real-ESRGAN-ncnn-vulkan), ncnn: BSD-3. The model weights have no licence line of
# their own, only the repository's BSD-3 licence (see README.md): this is a test download, never ship it.
RUNNER_URL = (
    "https://github.com/xinntao/Real-ESRGAN/releases/download/v0.2.5.0/realesrgan-ncnn-vulkan-20220424-ubuntu.zip"
)
RUNNER_SHA256 = "e5aa6eb131234b87c0c51f82b89390f5e3e642b7b70f2b9bbe95b6a285a40c96"

PAD = 16  # wrap padding in pixels at input size, so tiling textures stay seamless and borders are not special


def http_get(url):
    req = urllib.request.Request(url, headers={"User-Agent": UA})
    with urllib.request.urlopen(req, timeout=120) as r:
        return r.read()


def workdir(args):
    d = os.path.abspath(args.work)
    os.makedirs(d, exist_ok=True)
    return d


# ---------------------------------------------------------------- fetch


def fetch(args):
    wd = workdir(args)
    runner_dir = os.path.join(wd, "runner")
    exe = os.path.join(runner_dir, "realesrgan-ncnn-vulkan")
    if not os.path.exists(exe):
        data = http_get(RUNNER_URL)
        if hashlib.sha256(data).hexdigest() != RUNNER_SHA256:
            sys.exit("runner zip hash differs from the pinned one, not using it")
        os.makedirs(runner_dir, exist_ok=True)
        zipfile.ZipFile(io.BytesIO(data)).extractall(runner_dir)
        os.chmod(exe, os.stat(exe).st_mode | stat.S_IXUSR)  # the zip does not keep the executable bit
        print("runner ready")
    else:
        print("have runner")

    tex_dir = os.path.join(wd, "textures")
    os.makedirs(tex_dir, exist_ok=True)
    with open(os.path.join(HERE, "textures.json")) as f:
        items = json.load(f)["textures"]
    sources = ["# Sources (all CC0)\n"]
    for t in items:
        out = os.path.join(tex_dir, t["id"] + ".jpg")
        if os.path.exists(out):
            print("have", t["id"])
        elif t["source"] == "polyhaven":
            info = json.loads(http_get("https://api.polyhaven.com/files/" + t["id"]))["Diffuse"]["1k"]["jpg"]
            data = http_get(info["url"])
            if len(data) != info["size"] or hashlib.md5(data).hexdigest() != info["md5"]:
                sys.exit("{}: size or md5 does not match what Poly Haven lists, not using it".format(t["id"]))
            open(out, "wb").write(data)
            print("got", t["id"], len(data), "bytes")
        else:
            data = http_get(t["zip"])
            if len(data) != t["zip_bytes"]:
                sys.exit(f"{t['id']}: zip size {len(data)} differs from the listed {t['zip_bytes']}, not using it")
            z = zipfile.ZipFile(io.BytesIO(data))
            names = [n for n in z.namelist() if n.lower().endswith("_color.jpg")]
            if len(names) != 1:
                sys.exit("{}: expected one *_Color.jpg in the zip, found {!r}".format(t["id"], names))
            open(out, "wb").write(z.read(names[0]))
            print("got", t["id"], "from", names[0])
        sources.append("- {} ({}): {}\n".format(t["id"], t["kind"], t["page"]))
    open(os.path.join(wd, "SOURCES.md"), "w").write("".join(sources))


# ---------------------------------------------------------------- methods


def luma(a):
    return (0.299 * a[..., 0] + 0.587 * a[..., 1] + 0.114 * a[..., 2]).astype(np.float32)


def psnr(a, b):
    mse = ((a.astype(np.float32) - b.astype(np.float32)) ** 2).mean()
    return float(10 * np.log10(255.0**2 / mse)) if mse > 0 else 99.0


def box(a, k):
    c = np.cumsum(np.cumsum(np.pad(a, ((1, 0), (1, 0))), 0), 1)
    return (c[k:, k:] - c[:-k, k:] - c[k:, :-k] + c[:-k, :-k]) / (k * k)


def ssim(a, b, k=7):
    x, y = luma(a).astype(np.float64), luma(b).astype(np.float64)
    c1, c2 = (0.01 * 255) ** 2, (0.03 * 255) ** 2
    mx, my = box(x, k), box(y, k)
    vx, vy = box(x * x, k) - mx * mx, box(y * y, k) - my * my
    cxy = box(x * y, k) - mx * my
    return float((((2 * mx * my + c1) * (2 * cxy + c2)) / ((mx * mx + my * my + c1) * (vx + vy + c2))).mean())


def fine_detail(a, sigma=1.0):
    im = Image.fromarray(np.clip(luma(a), 0, 255).astype(np.uint8))
    hp = luma(a) - np.asarray(im.filter(ImageFilter.GaussianBlur(sigma)), dtype=np.float32)
    return float(hp.std())


def wrap_pad(img, n):
    a = np.pad(np.asarray(img), ((n, n), (n, n), (0, 0)), mode="wrap")
    return Image.fromarray(a)


def unpad(img, n, scale):
    n *= scale
    return img.crop((n, n, img.width - n, img.height - n))


def m_bicubic(small, ctx):
    return small.resize((small.width * 2, small.height * 2), Image.BICUBIC)


def m_lanczos(small, ctx):
    return small.resize((small.width * 2, small.height * 2), Image.LANCZOS)


def sharpen(img, percent=60):
    return img.filter(ImageFilter.UnsharpMask(radius=1.5, percent=percent, threshold=0))


def m_lanczos_sharp(small, ctx):
    return sharpen(m_lanczos(small, ctx))


def m_lanczos_sharp_grain(small, ctx):
    """Lanczos, sharpen, then add fine grain whose strength follows the finest detail of the small image."""
    up = np.asarray(m_lanczos_sharp(small, ctx), dtype=np.float32)
    rng = np.random.default_rng(1)
    noise = rng.normal(0, 1, up.shape[:2] + (1,)).astype(np.float32)
    noise_img = Image.fromarray(np.clip(noise[..., 0] * 40 + 128, 0, 255).astype(np.uint8))
    hp = np.asarray(noise_img, dtype=np.float32) - np.asarray(
        noise_img.filter(ImageFilter.GaussianBlur(1.0)), dtype=np.float32
    )
    hp /= hp.std()
    amp = 0.4 * fine_detail(np.asarray(small), 0.8)
    return Image.fromarray(np.clip(up + hp[..., None] * amp, 0, 255).astype(np.uint8))


def run_model(exe, models, name, scale, pad_img, gpu, tmp):
    src, dst = os.path.join(tmp, "in.png"), os.path.join(tmp, "out.png")
    pad_img.save(src)
    cmd = [exe, "-i", src, "-o", dst, "-m", models, "-n", name, "-s", str(scale), "-g", str(gpu)]
    best = None
    for _ in range(2):  # first call also warms the driver cache; keep the faster one
        t = time.perf_counter()
        r = subprocess.run(cmd, capture_output=True, text=True)
        dt = time.perf_counter() - t
        if r.returncode != 0 or not os.path.exists(dst):
            raise RuntimeError("model run failed: " + r.stderr[-500:])
        best = dt if best is None else min(best, dt)
    return Image.open(dst).convert("RGB"), best


def model_method(name, scale):
    def f(small, ctx):
        padded = wrap_pad(small, PAD)
        out, dt = run_model(ctx["exe"], ctx["models"], name, scale, padded, ctx["gpu"], ctx["tmp"])
        ctx["last_time"] = dt
        target = (padded.width * 2, padded.height * 2)
        if out.size != target:  # x4 model: bring it to 2x
            out = out.resize(target, Image.LANCZOS)
        return unpad(out, PAD, 2)

    return f


METHODS = [
    ("bicubic", m_bicubic, False),
    ("lanczos", m_lanczos, False),
    ("lanczos+sharp", m_lanczos_sharp, False),
    ("lanczos+sharp+grain", m_lanczos_sharp_grain, False),
    ("x4plus (33 MB, photo)", model_method("realesrgan-x4plus", 4), True),
    ("animevideov3-x2 (1.2 MB)", model_method("realesr-animevideov3", 2), True),
]


# ---------------------------------------------------------------- picture


def best_crop(truth, size=128):
    a = luma(np.asarray(truth))
    best, pos = -1, (0, 0)
    for y in range(0, a.shape[0] - size + 1, 64):
        for x in range(0, a.shape[1] - size + 1, 64):
            v = a[y : y + size, x : x + size].std()
            if v > best:
                best, pos = v, (x, y)
    return pos


def picture(path, truth, results, size=128, zoom=3):
    x, y = best_crop(truth, size)
    tiles = [("original", truth, None)] + [(n, im, m) for n, (im, m) in results.items()]
    w = size * zoom
    sheet = Image.new("RGB", (len(tiles) * (w + 8), w + 48), (30, 30, 30))
    d = ImageDraw.Draw(sheet)
    for i, (n, im, m) in enumerate(tiles):
        tile = im.crop((x, y, x + size, y + size)).resize((w, w), Image.NEAREST)
        sheet.paste(tile, (i * (w + 8), 48))
        d.text((i * (w + 8) + 4, 6), n, fill=(230, 200, 110))
        if m:
            d.text((i * (w + 8) + 4, 24), "PSNR {:.1f}  SSIM {:.3f}".format(m["psnr"], m["ssim"]), fill=(200, 200, 200))
    sheet.save(path)


# ---------------------------------------------------------------- run


def load_truths(args, wd):
    if args.local:
        files = sorted(f for f in os.listdir(args.local) if f.lower().endswith((".png", ".jpg", ".jpeg")))
        return [(os.path.splitext(f)[0], os.path.join(args.local, f)) for f in files]
    tex = os.path.join(wd, "textures")
    with open(os.path.join(HERE, "textures.json")) as f:
        items = json.load(f)["textures"]
    out = []
    for t in items:
        p = os.path.join(tex, t["id"] + ".jpg")
        if not os.path.exists(p):
            sys.exit(f"missing {p}, run 'fetch' first")
        out.append((t["id"], p))
    return out


def run(args):
    wd = workdir(args)
    exe = os.path.join(wd, "runner", "realesrgan-ncnn-vulkan")
    models = os.path.join(wd, "runner", "models")
    methods = [m for m in METHODS if args.models or not m[2]]
    if args.models and not os.path.exists(exe):
        sys.exit("model runner not found, run 'fetch' first (or use --no-models)")
    outdir = os.path.join(wd, "results")
    os.makedirs(outdir, exist_ok=True)
    table, summary = {}, {}
    with tempfile.TemporaryDirectory() as tmp:
        ctx = {"exe": exe, "models": models, "gpu": args.gpu, "tmp": tmp}
        for tid, path in load_truths(args, wd):
            truth = Image.open(path).convert("RGB")
            side = min(truth.size) // 2 * 2
            truth = truth.crop((0, 0, side, side))  # square, even size
            if side > 1024:
                truth = truth.resize((1024, 1024), Image.LANCZOS)
            small = truth.resize((truth.width // 2, truth.height // 2), Image.LANCZOS)
            ref = np.asarray(truth)
            ref_fine = fine_detail(ref)
            results = {}
            for name, fn, is_model in methods:
                t0 = time.perf_counter()
                img = fn(small, ctx)
                dt = ctx.pop("last_time", None) if is_model else time.perf_counter() - t0
                arr = np.asarray(img.convert("RGB"))
                m = {
                    "psnr": psnr(arr, ref),
                    "ssim": ssim(arr, ref),
                    "fine_detail_ratio": fine_detail(arr) / ref_fine,
                    "seconds": dt,
                }
                results[name] = (img, m)
                summary.setdefault(name, []).append(m)
                print(
                    f"{tid:16s} {name:26s} PSNR {m['psnr']:5.2f} SSIM {m['ssim']:.3f} grain x{m['fine_detail_ratio']:.2f}  {dt:.3f}s"
                )
            picture(os.path.join(outdir, tid + ".png"), truth, results)
            table[tid] = {n: m for n, (_, m) in results.items()}
    json.dump({"gpu": args.gpu, "per_texture": table}, open(os.path.join(outdir, "results.json"), "w"), indent=1)
    lines = [
        f"# Upscale comparison (512 -> 1024, GPU index {args.gpu})\n",
        f"Mean over {len(table)} textures. grain = fine detail of the result divided by that of the original (1.0 is right).\n",
        "| method | PSNR dB | SSIM | grain | seconds per texture |",
        "|---|---|---|---|---|",
    ]
    for name, ms in summary.items():

        def mean(k):
            return sum(m[k] for m in ms) / len(ms)

        lines.append(
            "| {} | {:.2f} | {:.3f} | {:.2f} | {:.3f} |".format(
                name, mean("psnr"), mean("ssim"), mean("fine_detail_ratio"), mean("seconds")
            )
        )
    open(os.path.join(outdir, "results.md"), "w").write("\n".join(lines) + "\n")
    print("\n".join(lines))
    print("pictures and numbers are in", outdir)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("cmd", choices=["fetch", "run"])
    ap.add_argument(
        "--work", default=os.path.join(os.getcwd(), ".upscale-test"), help="working folder (default ./.upscale-test)"
    )
    ap.add_argument(
        "--gpu", type=int, default=0, help="Vulkan device index of the model runner (it lists them on start)"
    )
    ap.add_argument("--local", help="folder with your own images (full size = truth), skips the download list")
    ap.add_argument("--no-models", dest="models", action="store_false", help="only the plain filters")
    args = ap.parse_args()
    {"fetch": fetch, "run": run}[args.cmd](args)


if __name__ == "__main__":
    main()
