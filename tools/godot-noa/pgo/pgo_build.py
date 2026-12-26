#!/usr/bin/env python3
"""Build an engine template with profile-guided optimization (PGO) and check that it is really faster.

  python3 tools/godot-noa/pgo/pgo_build.py --out /tmp/pgo-run            # all steps
  python3 tools/godot-noa/pgo/pgo_build.py --out /tmp/pgo-run --minimal  # small CPU-only build (cloud recipe)

Steps (each one prints what it runs):
  1. baseline build  (same flags, no profile)             -> <out>/godot_base
  2. instrumented build, then training runs               -> <out>/profile
  3. optimized build that uses the profile                -> <out>/godot_pgo
  4. evaluation: every runtime benchmark, base and pgo interleaved, best of N

The training mix runs the runtime benchmarks (tools/godot-noa/bench/runtime) with GodotPhysics and with Jolt,
2D and 3D areas and rays, tweens, signals and groups, containers (UI), animation, instancing and loading,
plus the dispatch micro benchmark. Scenarios named in --holdout are left out of training, so the evaluation
shows what the profile does for code it has not seen. Add your own game with --train-project to cover what
the benchmarks do not.

The evaluation fails (exit code 1) when any scenario is more than --max-loss percent slower than the baseline.
Every step has to rebuild the engine (flags change), so expect three full builds.
Not part of the normal build: release templates are only built this way when the evaluation passes.

GCC (-fprofile-generate / -fprofile-use) and Clang (needs llvm-profdata on PATH) are supported.
"""

import argparse
import glob
import importlib.util
import json
import os
import shutil
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
BENCH = os.path.join(ROOT, "tools", "godot-noa", "bench", "runtime")
DISPATCH = os.path.join(ROOT, "tools", "godot-noa", "bench", "dispatch")

MINIMAL = (
    "accesskit=no wayland=no x11=no use_sowrap=yes vulkan=no opengl3=no use_volk=no dbus=no fontconfig=no "
    "speechd=no udev=no alsa=no pulseaudio=no modules_enabled_by_default=no module_gdscript_enabled=yes "
    "module_godot_physics_2d_enabled=yes module_godot_physics_3d_enabled=yes module_text_server_fb_enabled=yes "
    "module_tilemap_enabled=yes module_navigation_2d_enabled=yes module_navigation_3d_enabled=yes "
    "module_noise_enabled=yes module_jolt_physics_enabled=yes"
).split()

# Not trained by default so the evaluation has scenarios the profile has not seen.
DEFAULT_HOLDOUT = "churn,teardown,load_scripts"


def sh(cmd, cwd=None, env=None, check=True, quiet=False):
    print("+", " ".join(cmd), flush=True)
    r = subprocess.run(
        cmd,
        cwd=cwd,
        env=env,
        stdout=subprocess.DEVNULL if quiet else None,
        stderr=subprocess.DEVNULL if quiet else None,
    )
    if check and r.returncode != 0:
        sys.exit(f"command failed ({r.returncode}): {' '.join(cmd)}")
    return r.returncode


def scons_build(args, extra, jobs, out_binary):
    cmd = [
        "scons",
        "platform=" + args.platform,
        "target=template_release",
        "arch=" + args.arch,
        "optimize=speed",
        "debug_symbols=no",
        "lto=" + args.lto,
        "disable_path_overrides=no",  # the benchmark starts the binary inside the project folder
        "tests=no",
        f"-j{jobs}",
    ]
    if args.minimal:
        cmd += MINIMAL
    cmd += args.scons_arg + extra
    sh(cmd, cwd=args.source)
    built = glob.glob(os.path.join(args.source, "bin", f"godot.{args.platform}.template_release.*"))
    built = [b for b in built if not b.endswith((".pdb", ".dll", ".lib", ".a"))]
    if not built:
        sys.exit("no template binary found in bin/")
    shutil.copy2(sorted(built, key=os.path.getmtime)[-1], out_binary)


def make_project(variant_dir, settings):
    """Copy of the benchmark project with extra project settings, e.g. {'physics/3d/physics_engine': 'Jolt Physics'}."""
    if os.path.exists(variant_dir):
        shutil.rmtree(variant_dir)
    shutil.copytree(BENCH, variant_dir, ignore=shutil.ignore_patterns("__pycache__", ".godot", "*.json"))
    sections = {}
    for key, value in settings.items():
        section, _, name = key.partition("/")
        sections.setdefault(section, []).append(f'{name}="{value}"')
    with open(os.path.join(variant_dir, "project.godot"), "a") as f:
        for section, lines in sections.items():
            f.write(f"\n[{section}]\n\n" + "\n".join(lines) + "\n")
    return variant_dir


def load_run_module():
    spec = importlib.util.spec_from_file_location("bench_run", os.path.join(BENCH, "run.py"))
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def train(binary, args, work, env):
    run = load_run_module()
    holdout = set(filter(None, args.holdout.split(",")))
    quick = run.QUICK
    names = [n for n in quick if n not in holdout]
    projects = [
        ("default (GodotPhysics)", BENCH),
        ("Jolt", make_project(os.path.join(work, "proj_jolt"), {"physics/3d/physics_engine": "Jolt Physics"})),
    ]
    for label, project in projects:
        print(f"== training: {label}: {', '.join(names)}", flush=True)
        for name in names:
            if label == "Jolt" and not name.endswith(("3d", "areas_rays_3d")) and name != "areas_rays_3d":
                continue  # the 2D scenarios do not touch the 3D engine; the default project already ran them
            n, frames = quick[name]
            for _ in range(args.train_rounds):
                run.run_one(binary, name, n, frames, [], project) if env is None else _run_with_env(
                    run, binary, name, n, frames, project, env
                )
    if os.path.isdir(DISPATCH):
        print("== training: dispatch micro benchmark", flush=True)
        sh([os.path.abspath(binary), "--headless"], cwd=DISPATCH, env=env, check=False, quiet=True)
    for game in args.train_project:
        print(f"== training: {game}", flush=True)
        sh(
            [os.path.abspath(binary), "--headless", "--path", game, "--quit-after", str(args.train_game_frames)],
            env=env,
            check=False,
        )


def _run_with_env(run, binary, name, n, frames, project, env):
    old = os.environ.copy()
    os.environ.update(env)
    try:
        return run.run_one(binary, name, n, frames, [], project)
    finally:
        os.environ.clear()
        os.environ.update(old)


def evaluate(base, pgo, args, holdout):
    run = load_run_module()
    table = run.FULL
    metrics = ("wall_ms_per_frame", "instantiate_us_each", "serial_ms", "threaded_ms")
    failed = []
    print(f"\n{'scenario':18} {'kind':8} {'metric':22} {'base':>10} {'pgo':>10} {'change':>8}")
    only = set(filter(None, args.eval_scenarios.split(",")))
    for name, (n, frames) in table.items():
        if only and name not in only:
            continue
        best = {}
        for _ in range(args.repeat):  # interleaved so a busy machine hits both the same
            for label, binary in (("base", base), ("pgo", pgo)):
                r = run.run_one(binary, name, n, frames, [])
                if not r:
                    continue
                for m in metrics:
                    if m in r and r[m] < best.get((m, label), float("inf")):
                        best[(m, label)] = r[m]
        for m in metrics:
            # Below 0.05 ms per frame (or 5 us for one call) the timer resolution of the benchmark dominates.
            floor = 5.0 if m.endswith("_us_each") else 0.05
            if (m, "base") in best and (m, "pgo") in best and best[(m, "base")] >= floor:
                b, p = best[(m, "base")], best[(m, "pgo")]
                change = 100.0 * (p / b - 1.0)
                kind = "holdout" if name in holdout else "trained"
                flag = ""
                if change > args.max_loss:
                    flag = "  <-- too slow"
                    failed.append((name, m, change))
                print(f"{name:18} {kind:8} {m:22} {b:10.3f} {p:10.3f} {change:+7.1f}%{flag}", flush=True)
    return failed


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--out", required=True, help="folder for binaries, profile data and results")
    ap.add_argument("--source", default=ROOT, help="engine source folder (default: this repository)")
    ap.add_argument("--platform", default="linuxbsd")
    ap.add_argument("--arch", default="x86_64")
    ap.add_argument("--compiler", choices=["gcc", "clang"], default="gcc")
    ap.add_argument("--lto", default="none", help="lto= value for scons (none, full; LTO and PGO can be combined)")
    ap.add_argument("--minimal", action="store_true", help="small CPU-only build (no GPU drivers, few modules)")
    ap.add_argument("--scons-arg", action="append", default=[], help="extra scons argument, repeatable")
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    ap.add_argument("--holdout", default=DEFAULT_HOLDOUT, help="benchmark scenarios left out of training")
    ap.add_argument("--train-rounds", type=int, default=2)
    ap.add_argument("--train-project", action="append", default=[], help="extra project folder to run while training")
    ap.add_argument("--train-game-frames", type=int, default=1800)
    ap.add_argument("--repeat", type=int, default=5, help="evaluation runs per scenario and binary (best is used)")
    ap.add_argument("--max-loss", type=float, default=3.0, help="percent a scenario may lose before the check fails")
    ap.add_argument("--baseline", help="use this binary as the baseline instead of building one")
    ap.add_argument("--eval-scenarios", default="", help="evaluate only these scenarios (default: all)")
    ap.add_argument("--skip-eval", action="store_true")
    args = ap.parse_args()

    out = os.path.abspath(args.out)
    os.makedirs(out, exist_ok=True)
    work = os.path.join(out, "work")
    os.makedirs(work, exist_ok=True)
    profile = os.path.join(out, "profile")
    shutil.rmtree(profile, ignore_errors=True)
    os.makedirs(profile)
    base = os.path.join(out, "godot_base")
    gen = os.path.join(out, "godot_pgo_instrumented")
    pgo = os.path.join(out, "godot_pgo")

    llvm = args.compiler == "clang"
    cc = ["use_llvm=yes"] if llvm else []
    if args.baseline:
        base = os.path.abspath(args.baseline)
    else:
        print("== 1/4 baseline build", flush=True)
        scons_build(args, cc, args.jobs, base)

    print("== 2/4 instrumented build", flush=True)
    if llvm:
        gen_flags = ["ccflags=-fprofile-instr-generate", "linkflags=-fprofile-instr-generate"]
        env = dict(os.environ, LLVM_PROFILE_FILE=os.path.join(profile, "p-%p.profraw"))
    else:
        # prefer-atomic: the engine runs many threads; plain counters would be wrong and can crash.
        gen_flags = [
            f"ccflags=-fprofile-generate={profile} -fprofile-update=prefer-atomic",
            f"linkflags=-fprofile-generate={profile}",
        ]
        env = None
    scons_build(args, cc + gen_flags, args.jobs, gen)
    train(gen, args, work, env)

    print("== 3/4 optimized build", flush=True)
    if llvm:
        merged = os.path.join(profile, "merged.profdata")
        sh(["llvm-profdata", "merge", "-o", merged] + glob.glob(os.path.join(profile, "*.profraw")))
        use_flags = [f"ccflags=-fprofile-instr-use={merged}", f"linkflags=-fprofile-instr-use={merged}"]
    else:
        use_flags = [
            f"ccflags=-fprofile-use={profile} -fprofile-correction -Wno-missing-profile",
            f"linkflags=-fprofile-use={profile}",
        ]
    scons_build(args, cc + use_flags, args.jobs, pgo)
    print(f"optimized template: {pgo}")

    if args.skip_eval:
        return
    print("== 4/4 evaluation", flush=True)
    failed = evaluate(base, pgo, args, set(filter(None, args.holdout.split(","))))
    json.dump(
        [{"scenario": a, "metric": b, "change_percent": c} for a, b, c in failed],
        open(os.path.join(out, "failed.json"), "w"),
        indent=1,
    )
    if failed:
        print(
            f"\nFAIL: {len(failed)} measurement(s) more than {args.max_loss} % slower. Do not use this profile as it is."
        )
        sys.exit(1)
    print(f"\nPASS: no scenario lost more than {args.max_loss} %.")


if __name__ == "__main__":
    main()
