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
import threading
from collections import OrderedDict

ABLATE = ["ssao", "ssil", "ssr", "sdfgi", "fog", "glow", "shadows", "taa"]
HERE = os.path.dirname(os.path.abspath(__file__))
PROJECT = os.path.normpath(os.path.join(HERE, "..", "..", "..", "..", "tests", "frame_cost"))
BLOCK = re.compile(r"GPU PROFILE \(total ([0-9.]+)ms\)")
LINE = re.compile(r"^\t-(.+): ([0-9.eE+-]+)ms$")
DONE = re.compile(r"^FRAMECOST (.*)$")
SPIKE = re.compile(
    r"GPU SPIKE \(frame (\d+), total ([0-9.]+) ms, average ([0-9.]+) ms, wall ([0-9.]+) ms(?:, sdfgi scrolls (\d+))?\)"
)
SPIKE_LINE = re.compile(r"^\t-(.+) x(\d+): gpu ([0-9.eE+-]+) ms \(average ([0-9.eE+-]+)\), cpu ([0-9.eE+-]+) ms$")


VARIANTS = ";".join([
    "base=",
    "splits2=--sun_splits=2",
    "splits1=--sun_splits=1",
    "dist100=--sun_distance=100",
    "dist50=--sun_distance=50",
    "size1024=--dir_shadow_size=1024",
    "splits2_dist100=--sun_splits=2,--sun_distance=100",
    "radiance64=--sky_radiance=64",
    "radiance32=--sky_radiance=32",
    "panorama_sky=--sky_material=panorama",
    "sky_incremental=--sky_mode=incremental",
])


# Lines of the engine's output that mean the test scene will never run (a script that does not parse, a missing
# project). Waiting for the timeout after one of them only wastes time (it was 15 minutes per run).
FATAL = re.compile(r"SCRIPT ERROR: Parse Error|Failed to load script|Could not find base class|Couldn't load project data")


def run_engine(cmd, timeout, label):
    """Runs the engine and returns its output. Stops at once when the script fails to load, and at the timeout."""
    proc = subprocess.Popen(cmd, stdout=subprocess.PIPE, stderr=subprocess.STDOUT, text=True)
    timed_out = []

    def on_timeout():
        timed_out.append(True)
        proc.kill()

    timer = threading.Timer(timeout, on_timeout)
    timer.start()
    lines = []
    fatal = None
    try:
        for line in proc.stdout:
            lines.append(line)
            if FATAL.search(line):
                fatal = line.strip()
                proc.kill()
                break
    finally:
        timer.cancel()
        proc.stdout.close()
        proc.wait()
    out = "".join(lines)
    if fatal is not None:
        print(out[-2000:], file=sys.stderr)
        raise SystemExit(f"run '{label}' stopped: the test scene cannot load ({fatal})")
    if timed_out:
        print(out[-2000:], file=sys.stderr)
        raise SystemExit(f"run '{label}' timed out after {timeout} s")
    return out



def run_one(args, scene, motion, upscale, off, label, level="", extra=()):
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
    if args.display_driver:
        cmd += ["--display-driver", args.display_driver]
    if args.gpu_index is not None:
        cmd += ["--gpu-index", str(args.gpu_index)]
    if args.spikes:
        cmd += [f"--gpu-profile-spikes={args.spikes}"]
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
    if level:
        cmd.append(f"--level={level}")
    cmd += list(extra)
    if args.dry_run:
        print(" ".join(cmd))
        return None
    print(f"[run] {label}", flush=True)
    output = run_engine(cmd, args.timeout, label)
    blocks = []
    cur = None
    summary = None
    spikes = []
    spike = None
    for line in output.splitlines():
        m = SPIKE.search(line)
        if m:
            spike = {
                "frame": int(m.group(1)),
                "total": float(m.group(2)),
                "average": float(m.group(3)),
                "wall": float(m.group(4)),
                "scrolls": int(m.group(5) or 0),
                "passes": [],
            }
            spikes.append(spike)
            continue
        m = SPIKE_LINE.match(line)
        if m and spike is not None:
            spike["passes"].append((
                m.group(1),
                float(m.group(3)),
                float(m.group(4)),
                float(m.group(5)),
                int(m.group(2)),
            ))
            continue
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
        print(output[-2000:], file=sys.stderr)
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
        "spikes": spikes,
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
        g, w = d.get("gpu"), d.get("wall", (0, 0, 0))
        if g is None:  # The driver reported no GPU timestamps (all 0): say so instead of printing 0.00.
            gpu_cells = "n/a (no GPU timestamps) | n/a | n/a"
        else:
            gpu_cells = f"{g[0]:.2f} | {g[1]:.2f} | {g[2]:.2f}"
        out.append(f"| {r['label']} | {gpu_cells} | {w[0]:.2f} | {w[1]:.2f} | {w[2]:.2f} |")
    out.append("")
    out.append("## Per pass (ms per frame, engine `--gpu-profile`, passes below 0.01 ms are not printed)")
    out.append("")
    out.append("| pass | " + " | ".join(r["label"] for r in results) + " |")
    out.append("|---|" + "---|" * len(results))
    for n in names:
        if n.startswith("vp_") or n.startswith("Cull "):
            continue
        out.append(f"| {n} | " + " | ".join(f"{r['passes'].get(n, 0.0):.2f}" for r in results) + " |")
    out.append("| total GPU | " + " | ".join((f"{r['total']:.2f}" if r["total"] > 0 else "n/a") for r in results) + " |")
    with open(path, "w") as f:
        f.write("\n".join(out) + "\n")
    print(f"[done] {path}")


def write_spikes(results, path, args):
    """Which passes make the frames that are much slower than the average."""
    out = [
        f"# Frame spikes ({args.method}, {args.res})",
        "",
        f"A spike is a frame whose GPU time is at least {args.spikes} times the running average (and 0.2 ms more). "
        "Per run: how many spikes, how much longer than average they are, and which passes grew most "
        "(mean excess of the pass over its own average in the spike frames, GPU and CPU command recording).",
        "",
    ]
    for r in results:
        sp = r.get("spikes") or []
        out.append(f"## {r['label']}")
        out.append("")
        if not sp:
            out.append("No spike frames.")
            out.append("")
            continue
        n = len(sp)
        out.append(
            f"{n} spike frames; GPU in spikes {sum(s['total'] for s in sp) / n:.2f} ms "
            f"(average frame {sum(s['average'] for s in sp) / n:.2f} ms), "
            f"wall in spikes {sum(s['wall'] for s in sp) / n:.2f} ms, max GPU {max(s['total'] for s in sp):.2f} ms."
        )
        out.append("")
        excess = OrderedDict()
        for s in sp:
            for name, gpu, avg, cpu, runs in s["passes"]:
                e = excess.setdefault(name, [0.0, 0.0, 0, 0])
                e[0] += gpu - avg
                e[1] += cpu
                e[2] += 1
                e[3] += runs
        out.append(
            "| pass | mean GPU excess in spikes (ms) | seen in spikes | runs per frame when seen | mean CPU recording (ms) |"
        )
        out.append("|---|---|---|---|---|")
        for name, (ex, cpu, cnt, runs) in sorted(excess.items(), key=lambda kv: -kv[1][0] / n)[:12]:
            out.append(f"| {name} | {ex / n:.3f} | {cnt}/{n} | {runs / cnt:.1f} | {cpu / cnt:.3f} |")
        out.append("")
        scrolls = [s["scrolls"] for s in sp]
        out.append(
            f"SDFGI cascades that scrolled in a spike frame: none in {scrolls.count(0)}, one in {scrolls.count(1)}, "
            f"two or more in {sum(1 for c in scrolls if c >= 2)} of {n}."
        )
        out.append("")
        out.append("Worst frames:")
        out.append("")
        for s in sorted(sp, key=lambda s: -s["total"])[:5]:
            top = ", ".join(f"{name} x{runs} +{gpu - avg:.2f}" for name, gpu, avg, cpu, runs in s["passes"][:3])
            out.append(
                f"- frame {s['frame']}: GPU {s['total']:.2f} ms, wall {s['wall']:.2f} ms, SDFGI scrolls {s['scrolls']} ({top})"
            )
        out.append("")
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
    p.add_argument("--display-driver", default=None, help="x11 or wayland (the engine picks one if empty)")
    p.add_argument("--gpu-index", type=int, default=None, help="GPU to use, see the device list the engine prints")
    p.add_argument(
        "--spikes",
        nargs="?",
        const="1.4",
        default=None,
        help="also report the frames whose GPU time is this many times the average (default 1.4) in spikes.md",
    )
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
    p.add_argument("--only", default="all", choices=["all", "matrix", "ablation", "levels", "variants"])
    p.add_argument("--levels", default="low,medium,high,ultra,auto", help="for --only levels (RenderQuality levels)")
    p.add_argument("--ablate-level", default="", help="for --only ablation: apply this RenderQuality level first (low, medium, ...), to see what is left to save inside it")
    p.add_argument(
        "--variants",
        default=VARIANTS,
        help="for --only variants: name=--flag=value,--flag=value;name=... (the first one is the baseline)",
    )
    p.add_argument("--level", default="low", help="RenderQuality level for --only variants")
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
            if args.spikes:
                write_spikes(res, os.path.join(args.out, "spikes.md"), args)
    if args.only == "levels":
        # One run per RenderQuality level and scene (weak hardware: where does the frame time go at each level).
        res = []
        for scene in args.scenes.split(","):
            for level in args.levels.split(","):
                r = run_one(args, scene, "stand", "none", [], f"{scene} level {level}", level)
                if r:
                    res.append(r)
        if res:
            write_report(res, os.path.join(args.out, "levels.md"), args)
    if args.only == "variants":
        # One level, outdoor scene, standing and turning: what do cheaper shadow and sky settings buy inside it.
        res = []
        for motion in ("stand", "turn"):
            for v in args.variants.split(";"):
                name, _, flags = v.partition("=")
                extra = [f for f in flags.split(",") if f]
                r = run_one(args, "outdoor", motion, "none", [], f"outdoor {motion} {args.level} {name}", args.level, extra)
                if r:
                    res.append(r)
        if res:
            write_report(res, os.path.join(args.out, "variants.md"), args)
    if args.only in ("all", "ablation"):
        res = []
        for motion in ("stand", "turn"):
            base = run_one(args, "outdoor", motion, args.upscalers.split(",")[0], [], f"outdoor {motion} all on", args.ablate_level)
            if base:
                res.append(base)
            for e in args.ablate.split(","):
                r = run_one(args, "outdoor", motion, args.upscalers.split(",")[0], [e], f"outdoor {motion} without {e}", args.ablate_level)
                if r:
                    res.append(r)
        if res:
            write_report(res, os.path.join(args.out, "ablation.md"), args)
            if args.spikes:
                write_spikes(res, os.path.join(args.out, "spikes_ablation.md"), args)


if __name__ == "__main__":
    main()
