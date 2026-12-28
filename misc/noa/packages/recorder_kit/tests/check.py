"""Checks the output of tests/run.sh. Prints one line per check and exits with 1 if any failed."""

import glob
import os
import re
import shutil
import subprocess
import sys

import numpy as np
from PIL import Image

out = sys.argv[1]
failed = 0


def check(name, ok, detail=""):
    global failed
    print(("PASS " if ok else "FAIL ") + name + (" (" + detail + ")" if detail else ""))
    if not ok:
        failed += 1


def frames(case):
    return sorted(glob.glob(f"{out}/{case}/shot*.png"))


def log_frames(case):
    rows = []
    for line in open(f"{out}/{case}/log.txt", errors="replace"):
        m = re.match(r"TESTFRAME (\d+) ([\d.]+) ([\d.]+) ([-\d.]+)", line)
        if m:
            rows.append((int(m[1]), float(m[2]), float(m[3]), float(m[4])))
    return rows


def red_mask(img):
    a = np.asarray(img.convert("RGB")).astype(int)
    return (a[..., 0] - np.maximum(a[..., 1], a[..., 2])) > 25


# plain: 1 s at 30 fps
f = frames("plain")
check("plain: 30 PNG files", len(f) == 30, str(len(f)))
if f:
    check("plain: size 640x360", Image.open(f[0]).size == (640, 360), str(Image.open(f[0]).size))
wav = f"{out}/plain/shot.wav"
if os.path.exists(wav):
    size = os.path.getsize(wav)
    expect = 30 * 1600 * 8  # 48000/30 frames, 2 channels, 32 bit
    check("plain: WAV length matches 1 s", abs(size - 44 - expect) < 64, f"{size} bytes")
    data = np.fromfile(wav, dtype="<i4", offset=44)
    check("plain: WAV has sound", np.abs(data).max() > 1000 if data.size else False)
else:
    check("plain: WAV exists", False)

# camera: bigger than the window
f = frames("camera")
check("camera: 30 PNG files", len(f) == 30, str(len(f)))
if f:
    check(
        "camera: size 1280x720 from a 640x360 window", Image.open(f[0]).size == (1280, 720), str(Image.open(f[0]).size)
    )
    m = red_mask(Image.open(f[10]))
    check("camera: cube visible", m.sum() > 200, str(int(m.sum())))

# samples: same frame count, loop runs 4x, motion blur widens the cube
f = frames("samples")
rows = log_frames("samples")
check("samples: 30 PNG files", len(f) == 30, str(len(f)))
check("samples: 120 game iterations", len(rows) in (120, 121), str(len(rows)))
if rows:
    check("samples: step is 1/120 s", abs(rows[5][1] - 1 / 120) < 1e-4, str(rows[5][1]))
if f and frames("plain"):
    a = red_mask(Image.open(frames("plain")[15]))
    b = red_mask(Image.open(f[15]))
    wa = np.where(a.any(axis=0))[0]
    wb = np.where(b.any(axis=0))[0]
    if len(wa) and len(wb):
        check(
            "samples: motion blur is wider than the sharp cube",
            (wb.max() - wb.min()) > (wa.max() - wa.min()) + 4,
            f"{wa.max() - wa.min()} -> {wb.max() - wb.min()} px",
        )
    else:
        check("samples: cube found", False)

# settle: 3 frozen iterations after each advancing one
f = frames("settle")
rows = log_frames("settle")
check("settle: 30 PNG files", len(f) == 30, str(len(f)))
check("settle: 120 game iterations", len(rows) in (120, 121), str(len(rows)))
if len(rows) >= 40:
    pattern = [r[1] > 0 for r in rows[:40]]
    check(
        "settle: every 4th iteration advances time",
        all(p == (i % 4 == 0) for i, p in enumerate(pattern)),
        str(pattern[:8]),
    )
    check("settle: game time after 1 s of movie is 1 s", abs(rows[-1][2] - 1.0) < 0.07, str(rows[-1][2]))

# node: transparent background
f = frames("node")
check("node: 15 PNG files", len(f) == 15, str(len(f)))
if f:
    im = Image.open(f[5])
    check("node: size 320x180", im.size == (320, 180), str(im.size))
    al = np.asarray(im.convert("RGBA"))[..., 3]
    check("node: background transparent", al[0, 0] == 0 and al[-1, -1] == 0, f"corner alpha {al[0, 0]}")
    check("node: cube opaque", (al > 250).sum() > 100, str(int((al > 250).sum())))
    rgb = np.asarray(im.convert("RGBA"))
    floor_pixels = (rgb[..., 3] > 0) & ~red_mask(im.convert("RGB"))
    check(
        "node: nothing but the cube is drawn",
        floor_pixels.sum() < 0.1 * max(1, (al > 0).sum()),
        str(int(floor_pixels.sum())),
    )

# range: starts at 0.5 s, 15 frames
f = frames("range")
check("range: 15 PNG files", len(f) == 15, str(len(f)))
if f:
    m = red_mask(Image.open(f[0]))
    cols = np.where(m.any(axis=0))[0]
    # At 0.5 s the cube is at x = -3 + 6 * 0.5 = 0: the middle of the picture.
    check(
        "range: first frame shows the game at 0.5 s",
        len(cols) and abs(cols.mean() - 320) < 40,
        str(cols.mean() if len(cols) else None),
    )


# ---- other writers: 20 frames of 160x90 at 20 fps ----
def cube_visible(img):
    return int(red_mask(img.convert("RGB")).sum()) > 20


f = sorted(glob.glob(f"{out}/jpg/shot*.jpg"))
check("jpg: 20 files", len(f) == 20, str(len(f)))
if f:
    check("jpg: size 160x90 and cube", Image.open(f[10]).size == (160, 90) and cube_visible(Image.open(f[10])))
check(
    "jpg: WAV written",
    os.path.exists(f"{out}/jpg/shot.wav") and os.path.getsize(f"{out}/jpg/shot.wav") > 44 + 20 * 2400 * 8 - 64,
)

p = f"{out}/apng/shot.apng"
if os.path.exists(p):
    im = Image.open(p)
    check("apng: 20 frames", getattr(im, "n_frames", 1) == 20, str(getattr(im, "n_frames", 1)))
    im.seek(10)
    check("apng: size and cube", im.size == (160, 90) and cube_visible(im.convert("RGBA")))
    check("apng: frame time 50 ms", abs(im.info.get("duration", 0) - 50) <= 1, str(im.info.get("duration")))
else:
    check("apng: file exists", False)

p = f"{out}/gif/shot.gif"
if os.path.exists(p):
    im = Image.open(p)
    check("gif: 20 frames", im.n_frames == 20, str(im.n_frames))
    im.seek(10)
    check("gif: size and cube", im.size == (160, 90) and cube_visible(im.convert("RGB")))
    total = 0
    for i in range(im.n_frames):
        im.seek(i)
        total += im.info.get("duration", 0)
    check("gif: total time 1 s", abs(total - 1000) <= 50, str(total))
    im.seek(0)
    first = np.asarray(im.convert("RGB")).astype(int)
    ref = np.asarray(Image.open(sorted(glob.glob(f"{out}/jpg/shot*.jpg"))[0]).convert("RGB")).astype(int)
    check(
        "gif: first frame close to the JPG reference",
        np.abs(first - ref).mean() < 12,
        f"{np.abs(first - ref).mean():.1f}",
    )
else:
    check("gif: file exists", False)

p = f"{out}/webp/shot.webp"
if os.path.exists(p):
    im = Image.open(p)
    check("webp: 20 frames", getattr(im, "n_frames", 1) == 20, str(getattr(im, "n_frames", 1)))
    im.seek(10)
    check("webp: size and cube", im.size == (160, 90) and cube_visible(im.convert("RGBA")))
else:
    check("webp: file exists", False)

if shutil.which("ffprobe"):
    for ext, wh in (("webm", (320, 180)), ("mp4", (320, 180)), ("mkv", (320, 180))):
        p = f"{out}/{ext}/shot.{ext}"
        if not os.path.exists(p):
            check(f"{ext}: file exists", False)
            continue
        info = subprocess.run(
            [
                "ffprobe",
                "-v",
                "error",
                "-show_entries",
                "stream=codec_type,codec_name,width,height,nb_frames:format=duration",
                "-of",
                "default=noprint_wrappers=1",
                p,
            ],
            capture_output=True,
            text=True,
        ).stdout
        check(
            f"{ext}: video and audio streams",
            "codec_type=video" in info and "codec_type=audio" in info,
            info.replace("\n", " ")[:120],
        )
        check(f"{ext}: size {wh[0]}x{wh[1]}", f"width={wh[0]}" in info and f"height={wh[1]}" in info)
        dur = [float(x.split("=")[1]) for x in info.split() if x.startswith("duration=") and x.split("=")[1] != "N/A"]
        check(f"{ext}: about 1 s long", bool(dur) and all(0.9 < d < 1.2 for d in dur), str(dur))
        check(f"{ext}: temp files removed", not glob.glob(f"{out}/{ext}/*tmp*"))

# ---- live recording ----
for ext in ("webp", "gif"):
    p = f"{out}/live_{ext}/rec.{ext}"
    if os.path.exists(p):
        im = Image.open(p)
        n = getattr(im, "n_frames", 1)
        total = 0
        if ext == "webp":
            data = open(p, "rb").read()
            pos = 12
            while pos + 8 <= len(data):
                tag, size = data[pos : pos + 4], int.from_bytes(data[pos + 4 : pos + 8], "little")
                if tag == b"ANMF":
                    total += int.from_bytes(data[pos + 8 + 12 : pos + 8 + 15], "little")
                pos += 8 + size + (size & 1)
        else:
            for i in range(n):
                im.seek(i)
                total += im.info.get("duration", 0)
        # Identical frames are merged by the encoders, so the length is checked, not the count.
        check(f"live {ext}: 2 s long", 1800 <= total <= 2300, f"{total} ms in {n} frames")
        im.seek(n // 2)
        check(f"live {ext}: size 320x180", im.size == (320, 180), str(im.size))
        text = open(f"{out}/live_{ext}/log.txt", errors="replace").read()
        check(
            f"live {ext}: nothing skipped or failed",
            "'failed': false" in text.replace('"', "'").lower() or '"failed": false' in text,
        )
    else:
        check(f"live {ext}: file exists", False)

p = f"{out}/live_mp4/rec.mp4"
if os.path.exists(p) and shutil.which("ffprobe"):
    info = subprocess.run(
        ["ffprobe", "-v", "error", "-show_entries", "stream=codec_type:format=duration", "-of", "default=nw=1", p],
        capture_output=True,
        text=True,
    ).stdout
    dur = [float(x.split("=")[1]) for x in info.split() if x.startswith("duration=") and x.split("=")[1] != "N/A"]
    check(
        "live mp4: video and audio, 2 s",
        "codec_type=video" in info and "codec_type=audio" in info and bool(dur) and 1.8 < dur[0] < 2.3,
        info.replace("\n", " "),
    )
    vol = subprocess.run(
        ["ffmpeg", "-hide_banner", "-i", p, "-af", "volumedetect", "-f", "null", "-"], capture_output=True, text=True
    ).stderr
    m = re.search(r"max_volume: (-?[\d.]+) dB", vol)
    check(
        "live mp4: the audio has the tone",
        m is not None and float(m.group(1)) > -30,
        m.group(0) if m else "no volume info",
    )

print("FAILED" if failed else "ALL PASSED")
sys.exit(1 if failed else 0)
