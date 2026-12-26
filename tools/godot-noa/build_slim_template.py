#!/usr/bin/env python3
"""Godot-Noa: build a slim export template that only contains the engine parts a project uses.

Steps:
  1. Run the editor headless with --detect-build-profile to scan the project and write a build profile.
  2. Compile an export template with SCons and that profile (unused classes, modules and features are left out).
  3. Print the path of the template, to be used as "Custom Template" in the export preset
     (or pass --export-preset to export directly).

Example:
  python3 tools/godot-noa/build_slim_template.py --editor bin/godot.linuxbsd.editor.x86_64 \
      --project ~/MyGame --platform linuxbsd --export-preset "Linux" --export-path ~/MyGame/build/game.x86_64
"""

import argparse
import hashlib
import os
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]

# Build options a dedicated server does not need (value False = off). Keep in step with
# editor/export/godot_noa_slim_template.cpp.
SERVER_DISABLED_OPTIONS = [
    "x11",
    "wayland",
    "pulseaudio",
    "alsa",
    "accesskit",
    "sdl",
    "vulkan",
    "d3d12",
    "metal",
    "opengl3",
    "rendering_device",
    "forward_plus_renderer",
    "forward_mobile_renderer",
    "raytracing",
]


# Classes that the dedicated server export puts into the pack in place of textures, materials, meshes, sounds and fonts.
# The project scan cannot see them (the project itself has the originals), so the server template must keep them.
# Keep in step with editor/export/godot_noa_slim_template.cpp.
SERVER_KEEP_CLASSES = [
    "AudioStreamWAV",
    "FontFile",
    "PlaceholderCubemap",
    "PlaceholderCubemapArray",
    "PlaceholderMaterial",
    "PlaceholderMesh",
    "PlaceholderTexture2D",
    "PlaceholderTexture2DArray",
    "PlaceholderTexture3D",
]


def run(cmd, **kw):
    print("+", " ".join(str(c) for c in cmd), flush=True)
    subprocess.run([str(c) for c in cmd], check=True, **kw)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--editor", required=True, help="Godot-Noa editor binary used to scan the project.")
    ap.add_argument("--project", required=True, help="Project directory (contains project.godot).")
    ap.add_argument("--platform", default={"win32": "windows", "darwin": "macos"}.get(sys.platform, "linuxbsd"))
    ap.add_argument("--target", default="template_release", choices=["template_release", "template_debug"])
    ap.add_argument("--arch", default="auto")
    ap.add_argument(
        "--profile", help="Where to write the build profile (default: <project>/godot-noa-build-profile.json)."
    )
    ap.add_argument(
        "--keep-modules",
        default="",
        help="Modules (comma separated, names as in modules/) that stay in the template whatever the scan finds, "
        "for classes the scan cannot see: created from strings, in .pck files, in C# code.",
    )
    ap.add_argument("--keep-profile", action="store_true", help="Use an existing profile, skip the project scan.")
    ap.add_argument(
        "--server",
        action="store_true",
        help="Template for a dedicated server: no window system, graphics API, renderer or sound driver, and the "
        "server_runtime module stays in. The template only runs headless (as the 'dedicated_server' export does).",
    )
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 4)
    ap.add_argument("--export-preset", help="Also export the project with this preset using the slim template.")
    ap.add_argument("--export-path", help="Output path for --export-preset.")
    ap.add_argument("scons_args", nargs="*", help="Extra SCons arguments, e.g. lto=full production=yes")
    args = ap.parse_args()

    project = Path(args.project).resolve()
    if not (project / "project.godot").exists():
        sys.exit(f"No project.godot in {project}")
    profile = Path(args.profile).resolve() if args.profile else project / "godot-noa-build-profile.json"

    if not args.keep_profile:
        run([args.editor, "--headless", "--path", project, "--detect-build-profile", profile])
    if not profile.exists():
        sys.exit(f"Build profile {profile} not found.")

    keep_modules = args.keep_modules
    if args.server:
        keep_modules = (keep_modules + "," if keep_modules else "") + "server_runtime"
    if keep_modules or args.server:
        import json

        data = json.loads(profile.read_text(encoding="utf-8"))
        merged = [m for m in data.get("keep_modules", "").split(",") if m.strip()] + keep_modules.split(",")
        data["keep_modules"] = ",".join(dict.fromkeys(m.strip() for m in merged if m.strip()))
        if args.server:
            options = data.setdefault("disabled_build_options", {})
            for name in SERVER_DISABLED_OPTIONS:
                options[name] = False
            data["disabled_classes"] = [c for c in data.get("disabled_classes", []) if c not in SERVER_KEEP_CLASSES]
            if "used_classes" in data:
                data["used_classes"] = sorted(set(data["used_classes"]) | set(SERVER_KEEP_CLASSES))
        profile.write_text(json.dumps(data, indent="\t"), encoding="utf-8")

    digest = hashlib.sha256(profile.read_bytes()).hexdigest()[:12]
    print(f"Build profile: {profile} (sha256 {digest})")

    scons = shutil.which("scons") or sys.exit("scons not found (pip install scons).")
    run(
        [
            scons,
            f"-j{args.jobs}",
            f"platform={args.platform}",
            f"target={args.target}",
            f"arch={args.arch}",
            f"build_profile={profile}",
            "optimize=size",
            "debug_symbols=no",
            *args.scons_args,
        ],
        cwd=REPO,
    )

    bins = sorted((REPO / "bin").glob(f"godot.{args.platform}.{args.target}*"), key=os.path.getmtime)
    if not bins:
        sys.exit("Build finished but no template binary was found in bin/.")
    template = bins[-1]
    print(f"\nSlim template: {template}\nSize: {template.stat().st_size / 1e6:.1f} MB")

    if args.export_preset:
        if not args.export_path:
            sys.exit("--export-preset needs --export-path.")
        # Point the preset at the slim template through the custom_template feature of the export preset.
        print(
            f"Set '{template}' as custom template of preset '{args.export_preset}' (Export dialog > Options > Custom Template),"
        )
        print("then run:")
        flag = "--export-debug" if args.target == "template_debug" else "--export-release"
        print(f'  {args.editor} --headless --path {project} {flag} "{args.export_preset}" {args.export_path}')


if __name__ == "__main__":
    main()
