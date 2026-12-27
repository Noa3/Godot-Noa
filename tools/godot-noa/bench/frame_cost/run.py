#!/usr/bin/env python3
"""GPU time per render pass for the tests/frame_cost scenes.

Runs the engine once per configuration with --gpu-profile, averages the per pass lines the engine prints
(one block per second, the first blocks are dropped as warm-up) and writes a Markdown report.

  python3 tools/godot-noa/bench/frame_cost/run.py --godot bin/godot.linuxbsd.template_release.x86_64 \
      --res 2560x1440 --upscalers none,fsr3 --out /tmp/frame_cost

Needs a real GPU for meaningful numbers (software Vulkan only proves that the script runs).
"""

import argparse
import os
import re
import subprocess
import sys
from collections import OrderedDict

ABLATE = ["ssao", "ssil", "ssr", "sdfgi", "fog", "glow", "shadows", "taa"]
HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.normpath(os.path.join(HERE, "..", "..", "..", "..", "tests", "frame_cost"))
BLOCK = re.compile(r"GPU PROFILE \(total ([0-9.]+)ms\)")
LINE = re.compile(r"^\t-(.+): ([0-9.eE+-]+)ms$")
DONE = re.compile(r"^FRAMECOST (.*)$")


def run_one(args, scene, motion, upscale, off, label):
    cmd = [
        args.godot,
        "--rendering-method",
        args.method,
        "--rendering-driver",
        args.driver,
        "--gpu-profile",
        "--disable-vsync",
        "--resolution",
        args.res,
        "--path",
        PROJECT,
    ]
    if args.gpu_index is not None:
        cmd += ["--gpu-index", str(args.gpu_index)]
    if args.xvfb:  # no display (cloud, CI): software rendering only, numbers are not meaningful
        cmd = ["xvfb-run", "-a", "-s", f"-screen 0 {args.res}x24"] + cmd
    cmd += [
        "--",
        f"--scene={scene}",
        f"--motion={motion}",
        f"--upscale={upscale}",
        f"--scale={args.scale}",
        f"--frames={args.frames}",
        f"--warmup={args.warmup}",
        f"--objects={args.objects}",
        f"--turn={args.turn}",
        f"--walk={args.walk}",
        f"--off={','.join(off)}",
    ]
    if args.dry_run:
        print(" ".join(cmd))
        return None
    print(f"[run] {label}", flush=True)
    proc = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True, timeout=args.timeout)
    blocks = []
    cur = None
    summary = None
    for line in proc.stdout.splitlines():
        m = BLOCK.search(line)
        if m:
            cur = OrderedDict()
            blocks.append((float(m.group(1)), cur))
            continue
        m = LINE.match(line)
        if m and cur is not None:
            cur[m.group(1)] = float(m.group(2))
            continue
        m = DONE.match(line)
        if m:
            summary = m.group(1)
    if summary is None:
        print(proc.stdout[-2000:], file=sys.stderr)
        raise SystemExit(f"run '{label}' did not finish")
    use = blocks[args.skip_blocks :] or blocks
    passes = OrderedDict()
    total = 0.0
    for t, b in use:
        total += t
        for k, v in b.items():
            passes[k] = passes.get(k, 0.0) + v
    n = max(len(use), 1)
    return {
        "label": label,
        "summary": summary,
        "total": total / n,
        "passes": OrderedDict((k, v / n) for k, v in passes.items()),
    }


def parse_summary(s):
    d = {}
    for m in re.finditer(r"(gpu|cpu|wall) avg=([0-9.]+) p95=([0-9.]+)(?: max=([0-9.]+))?", s):
        d[m.group(1)] = (float(m.group(2)), float(m.group(3)), float(m.group(4)) if m.group(4) else 0.0)
    return d


def write_report(results, path, args):
    names = []
    for r in results:
        for k in r["passes"]:
            if k not in names:
                names.append(k)
    out = [f"# Frame cost ({args.method}, {args.res}, upscale scale {args.scale})", ""]
    out.append(
        "Frame time in ms measured by the engine (GPU = timestamp queries, wall = time between frames). "
        "p95 and max show spikes."
    )
    out.append("")
    out.append("| run | GPU avg | GPU p95 | GPU max | wall avg | wall p95 | wall max |")
    out.append("|---|---|---|---|---|---|---|")
    for r in results:
        d = parse_summary(r["summary"])
        g, w = d.get("gpu", (0, 0, 0)), d.get("wall", (0, 0, 0))
        out.append(f"| {r['label']} | {g[0]:.2f} | {g[1]:.2f} | {g[2]:.2f} | {w[0]:.2f} | {w[1]:.2f} | {w[2]:.2f} |")
    out.append("")
    out.append("## Per pass (ms per frame, engine `--gpu-profile`, passes below 0.01 ms are not printed)")
    out.append("")
    out.append("| pass | " + " | ".join(r["label"] for r in results) + " |")
    out.append("|---|" + "---|" * len(results))
    for n in names:
        if n.startswith("vp_") or n.startswith("Cull "):
            continue
        out.append(f"| {n} | " + " | ".join(f"{r['passes'].get(n, 0.0):.2f}" for r in results) + " |")
    out.append("| total GPU | " + " | ".join(f"{r['total']:.2f}" for r in results) + " |")
    with open(path, "w") as f:
        f.write("\n".join(out) + "\n")
    print(f"[done] {path}")


def main():
    p = argparse.ArgumentParser()
    p.add_argument("--godot", required=True)
    p.add_argument("--out", default="/tmp/frame_cost")
    p.add_argument("--res", default="1920x1080")
    p.add_argument("--method", default="forward_plus", choices=["forward_plus", "mobile"])
    p.add_argument("--driver", default="vulkan")
    p.add_argument("--gpu-index", type=int, default=None)
    p.add_argument("--scenes", default="outdoor,indoor,mixed")
    p.add_argument("--motions", default="stand,turn,walk,turnwalk")
    p.add_argument("--upscalers", default="none", help="none,fsr2,fsr3,bilinear")
    p.add_argument("--scale", default="0.67")
    p.add_argument("--frames", type=int, default=600)
    p.add_argument("--warmup", type=int, default=240)
    p.add_argument("--objects", type=int, default=1500)
    p.add_argument("--turn", default="1.5", help="degrees per frame (1.5 = 90 degrees per second at 60 fps)")
    p.add_argument("--walk", default="0.08", help="meters per frame")
    p.add_argument("--skip-blocks", type=int, default=3, help="per second blocks to drop as warm-up")
    p.add_argument("--only", default="all", choices=["all", "matrix", "ablation"])
    p.add_argument("--ablate", default=",".join(ABLATE))
    p.add_argument("--timeout", type=int, default=900)
    p.add_argument("--xvfb", action="store_true", help="run under xvfb-run (machines without a display)")
    p.add_argument("--dry-run", action="store_true")
    args = p.parse_args()
    os.makedirs(args.out, exist_ok=True)

    if args.only in ("all", "matrix"):
        res = []
        for scene in args.scenes.split(","):
            for up in args.upscalers.split(","):
                for motion in args.motions.split(","):
                    r = run_one(args, scene, motion, up, [], f"{scene} {motion} {up}")
                    if r:
                        res.append(r)
        if res:
            write_report(res, os.path.join(args.out, "matrix.md"), args)
    if args.only in ("all", "ablation"):
        res = []
        for motion in ("stand", "turn"):
            base = run_one(args, "outdoor", motion, args.upscalers.split(",")[0], [], f"outdoor {motion} all on")
            if base:
                res.append(base)
            for e in args.ablate.split(","):
                r = run_one(args, "outdoor", motion, args.upscalers.split(",")[0], [e], f"outdoor {motion} without {e}")
                if r:
                    res.append(r)
        if res:
            write_report(res, os.path.join(args.out, "ablation.md"), args)


if __name__ == "__main__":
    main()
