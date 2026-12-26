"""Checks the output of tests/run.sh. Prints one line per check and exits with 1 if any failed."""

import glob
import os
import re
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

print("FAILED" if failed else "ALL PASSED")
sys.exit(1 if failed else 0)
