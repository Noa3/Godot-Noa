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

Android (needs the Android SDK/NDK, ANDROID_HOME, and Java; see docs/godot-noa/EXPORT_SIZE.md):
  python3 tools/godot-noa/build_slim_template.py --editor bin/godot.linuxbsd.editor.x86_64 \
      --project ~/MyGame --platform android --arch arm64

Web (needs Emscripten on the PATH):
  python3 tools/godot-noa/build_slim_template.py --editor bin/godot.linuxbsd.editor.x86_64 \
      --project ~/MyGame --platform web
"""

import argparse
import hashlib
import os
import re
import shlex
import shutil
import subprocess
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]

# Engine parts that cannot work without another part: the Basis Universal transcoder needs the EXR decoder and the KTX
# loader needs the transcoder (module dependencies), FBX and TrenchBroom are built on glTF.
PART_DEPENDENTS = {"tinyexr": ("basis_universal", "ktx"), "gltf": ("fbx", "trenchbroom")}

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


MANIFEST_NAME = "godotn_template.json"

BUILDER_DOCKERFILE = """FROM {base}
ENV DEBIAN_FRONTEND=noninteractive
RUN apt-get update && apt-get install -y --no-install-recommends build-essential pkg-config python3 python3-pip rsync ca-certificates \\
    && pip3 install --no-cache-dir scons zstandard \\
    && rm -rf /var/lib/apt/lists/*
"""


def max_glibc(path):
    """Highest GLIBC_2.x version a Linux program needs (plain text in its dynamic string table), or None."""
    import re

    versions = [int(m) for m in re.findall(rb"GLIBC_2\.(\d+)", Path(path).read_bytes())]
    return max(versions) if versions else None


def build_in_container(args, scons_args, profile):
    """Runs the SCons build inside a container of an older Linux (default ubuntu:22.04, glibc 2.35).

    A program links against the glibc of the computer that builds it, and needs at least that version at run time. A template
    built on a rolling distribution does not start in a small container image or on an older server. Built here, it runs
    everywhere with that glibc or newer. The source is copied into a Docker volume (kept between runs, so later builds are
    incremental); nothing is installed on this computer. Needs Docker or Podman and a network for the first image build.
    """
    tool = shutil.which("docker") or shutil.which("podman") or sys.exit("--container needs docker or podman.")
    image = "godotn-template-builder:" + re.sub(r"[^a-z0-9.]+", "-", args.container_base.lower())
    have = subprocess.run([tool, "image", "inspect", image], capture_output=True).returncode == 0
    if not have:
        print(f"Building the builder image {image} from {args.container_base} (once)...", flush=True)
        proc = subprocess.run(
            [tool, "build", "--network", "host", "-t", image, "-"],
            input=BUILDER_DOCKERFILE.format(base=args.container_base).encode(),
        )
        if proc.returncode != 0:
            sys.exit("Could not build the builder image (is the network reachable from Docker?).")
    volume = "godotn-template-build-" + hashlib.sha256((str(REPO) + image).encode()).hexdigest()[:10]
    out_dir = REPO / "bin"
    out_dir.mkdir(exist_ok=True)
    # The profile lives next to the project; mount its folder read-only and point SCons at the mounted copy.
    inner = [a if not a.startswith("build_profile=") else "build_profile=/profile/" + profile.name for a in scons_args]
    script = (
        "set -e; rsync -a --exclude=.git --exclude=/bin --exclude='*.o' --exclude='.sconsign*' /src/ /build/; "
        "cd /build; scons " + " ".join(shlex.quote(a) for a in inner) + "; "
        "cp -f bin/godot.* /out/; chown -R $HOST_UID:$HOST_GID /out || true"
    )
    cmd = [
        tool, "run", "--rm", "--network", "host",
        "-e", f"HOST_UID={os.getuid() if hasattr(os, 'getuid') else 0}",
        "-e", f"HOST_GID={os.getgid() if hasattr(os, 'getgid') else 0}",
        "-v", f"{REPO}:/src:ro", "-v", f"{volume}:/build", "-v", f"{out_dir}:/out", "-v", f"{profile.parent}:/profile:ro",
        image, "bash", "-c", script,
    ]  # fmt: skip
    run(cmd)


def write_manifest(zip_path, profile, args, drop_parts, fallback_text):
    """Puts godotn_template.json into the web template zip: what the template leaves out. The editor's export reads it and
    stops, with the names, when the project uses something that is missing (editor/export/godot_noa_slim_manifest.cpp)."""
    import json
    import zipfile

    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import slim_parts_scan

    data = json.loads(Path(profile).read_text(encoding="utf-8"))
    left_out_file = REPO / "bin" / "godotn_left_out_modules.json"
    left_out = json.loads(left_out_file.read_text(encoding="utf-8")) if left_out_file.exists() else {}
    blockers = slim_parts_scan.part_blockers()
    version = {}
    exec((REPO / "version.py").read_text(encoding="utf-8"), version)
    manifest = {
        "format": 1,
        "kind": "slim",
        "platform": "web",
        "target": args.target,
        "engine_version": f"{version['major']}.{version['minor']}.{version['status']}",
        "webgpu": False,  # Slim templates are built for the WebGL renderer only.
        "threads": bool(args.web_threads),
        "extensions": bool(args.web_extensions),
        "scan_complete": data.get("scan_complete", True),
        "disabled_classes": data.get("disabled_classes", []),
        "used_classes": data.get("used_classes", []),
        "disabled_build_options": data.get("disabled_build_options", {}),
        "keep_modules": data.get("keep_modules", ""),
        "left_out_modules": left_out,
        "parts_dropped": [{"id": m, "classes": blockers.get(m, [])} for m, _why in drop_parts],
        "fallback_text_server": bool(fallback_text),
        "built_by": "build_slim_template.py",
    }
    tmp = Path(str(zip_path) + ".tmp")
    with zipfile.ZipFile(zip_path) as zin, zipfile.ZipFile(tmp, "w", zipfile.ZIP_DEFLATED) as zout:
        for item in zin.infolist():
            if item.filename != MANIFEST_NAME:
                zout.writestr(item, zin.read(item.filename))
        zout.writestr(MANIFEST_NAME, json.dumps(manifest, indent="\t"))
    tmp.replace(zip_path)
    print(f"Manifest {MANIFEST_NAME} written into {Path(zip_path).name}.")


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--editor", required=True, help="Godot-Noa editor binary used to scan the project.")
    ap.add_argument("--project", required=True, help="Project directory (contains project.godot).")
    ap.add_argument(
        "--platform",
        default={"win32": "windows", "darwin": "macos"}.get(sys.platform, "linuxbsd"),
        choices=["windows", "linuxbsd", "macos", "android", "web"],
    )
    ap.add_argument("--target", default="template_release", choices=["template_release", "template_debug"])
    ap.add_argument(
        "--arch",
        default="auto",
        help="CPU architecture. For android a comma separated list is allowed: arm64,arm32,x86_64,x86 (default arm64).",
    )
    ap.add_argument("--web-threads", action="store_true", help="Web: build the variant with thread support.")
    ap.add_argument("--web-extensions", action="store_true", help="Web: build the variant with GDExtension support.")
    ap.add_argument(
        "--android-minify",
        action="store_true",
        help="Android: also shrink the Java/Kotlin code of the template APK with R8 (small gain, test on a device).",
    )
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
        "--fallback-text-server",
        action="store_true",
        help="Leave the advanced text server (ICU, HarfBuzz, Graphite) out of the template; it is several MB smaller. "
        "Right-to-left and complex scripts (Arabic, Hebrew, Indic, Thai, Khmer, ...) are drawn wrongly without it. The "
        "project files are scanned for them (see text_server_scan.py) and the build stops if any are found, unless "
        "--force-fallback-text-server is given. Text that the game gets at run time cannot be checked.",
    )
    ap.add_argument(
        "--force-fallback-text-server",
        action="store_true",
        help="Build with the fallback text server although the scan found scripts that need the advanced one.",
    )
    ap.add_argument(
        "--server",
        action="store_true",
        help="Template for a dedicated server: no window system, graphics API, renderer or sound driver, and the "
        "server_runtime module stays in. The template only runs headless (as the 'dedicated_server' export does).",
    )
    ap.add_argument(
        "--container",
        action="store_true",
        help="Linux: run the SCons build in a container of an older Linux (--container-base), so the template runs on any "
        "system with that glibc or newer (a small container image, an older server). Needs Docker or Podman.",
    )
    ap.add_argument(
        "--container-base",
        default="ubuntu:22.04",
        help="Image for --container (glibc 2.35 for ubuntu:22.04; use ubuntu:20.04 for 2.31 if the compiler is new enough).",
    )
    ap.add_argument(
        "--keep-all-parts",
        action="store_true",
        help="Web: do not leave out the JPEG decoder, TLS/Crypto (mbedtls), glTF/FBX, EXR/Basis Universal or the "
        "advanced GUI classes even if the project provably does not use them (see slim_parts_scan.py).",
    )
    ap.add_argument(
        "--lto",
        choices=["none", "thin", "full"],
        help="Link-time optimization. Web default: none (full is 2.3 % smaller raw and equal after compression, thin is larger; see "
        "docs/godot-noa/WEB_COMPAT.md). Other platforms: the SCons default.",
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

    fallback_text = args.fallback_text_server or args.force_fallback_text_server
    if fallback_text:
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import text_server_scan

        found = text_server_scan.find_complex_scripts(project)
        if found:
            print("These scripts need the advanced text server and would be drawn wrongly without it:")
            print(text_server_scan.describe(found))
            if not args.force_fallback_text_server:
                sys.exit(
                    "Not building with the fallback text server. Use --force-fallback-text-server to build anyway."
                )
        else:
            print(
                "No right-to-left or complex script found in the project files. Text that the game gets at run time "
                "(user input, downloads) is not known: it needs the advanced text server if it is in such a script."
            )

    drop_parts = []
    if args.platform == "web" and not args.keep_all_parts and not args.server:
        sys.path.insert(0, str(Path(__file__).resolve().parent))
        import json

        import slim_parts_scan

        wanted_keep = {m.strip() for m in args.keep_modules.split(",") if m.strip()}
        drop_parts, notes = slim_parts_scan.parts_to_drop(
            project, json.loads(profile.read_text(encoding="utf-8")), "web"
        )
        # "--keep-modules advanced_gui" keeps the advanced GUI classes ("option:disable_advanced_gui").
        drop_parts = [
            (m, why)
            for m, why in drop_parts
            if m.split(":")[-1].replace("disable_", "") not in wanted_keep and m not in wanted_keep
        ]
        for module, why in drop_parts:
            print(f"Leaving out engine part {module}: {why}")
        for note in notes:
            print(note)

    keep_modules = args.keep_modules
    if args.server:
        keep_modules = (keep_modules + "," if keep_modules else "") + "server_runtime"
    if keep_modules or args.server or fallback_text or drop_parts:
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
        for module, _why in drop_parts:
            options = data.setdefault("disabled_build_options", {})
            if module.startswith("option:"):
                options[module.split(":", 1)[1]] = True
                continue
            options[f"module_{module}_enabled"] = False
            # Modules that cannot work without it: the transcoder needs the EXR decoder, FBX and TrenchBroom are
            # built on glTF.
            for dependent in PART_DEPENDENTS.get(module, ()):
                options[f"module_{dependent}_enabled"] = False
        if fallback_text:
            options = data.setdefault("disabled_build_options", {})
            options["module_text_server_adv_enabled"] = False
            options["module_text_server_fb_enabled"] = True
        profile.write_text(json.dumps(data, indent="\t"), encoding="utf-8")

    digest = hashlib.sha256(profile.read_bytes()).hexdigest()[:12]
    print(f"Build profile: {profile} (sha256 {digest})")

    scons = shutil.which("scons") or sys.exit("scons not found (pip install scons).")
    base = [
        scons,
        f"-j{args.jobs}",
        f"platform={args.platform}",
        f"target={args.target}",
        f"build_profile={profile}",
        "optimize=size",
        "debug_symbols=no",
    ]

    if args.platform == "android":
        if not os.environ.get("ANDROID_HOME") and not os.environ.get("ANDROID_SDK_ROOT"):
            sys.exit("Set ANDROID_HOME to the Android SDK (with the NDK installed) first.")
        archs = ["arm64"] if args.arch == "auto" else args.arch.split(",")
        for i, arch in enumerate(archs):
            extra = []
            if i == len(archs) - 1:
                # The last run packs all libraries into the template APKs (calls Gradle).
                extra = ["generate_android_binaries=yes"] + (["android_minify=yes"] if args.android_minify else [])
            run([*base, f"arch={arch}", *extra, *args.scons_args], cwd=REPO)
        wanted = "android_debug.apk" if args.target == "template_debug" else "android_release.apk"
        template = REPO / "bin" / wanted
        if not template.exists():
            sys.exit(f"Build finished but {template} was not produced.")
    elif args.platform == "web":
        extra = [
            f"threads={'yes' if args.web_threads else 'no'}",
            f"dlink_enabled={'yes' if args.web_extensions else 'no'}",
        ]
        # Godot-Noa: no LTO by default (measured: full saves 2.3 % raw and 0 % compressed, thin is larger, neither is
        # faster; docs/godot-noa/WEB_COMPAT.md). --lto thin|full still works.
        wanted_lto = args.lto or "none"
        if wanted_lto and not any(a.startswith("lto=") for a in args.scons_args):
            extra.append(f"lto={wanted_lto}")
        run([*base, "arch=wasm32", *extra, *args.scons_args], cwd=REPO)
        zips = sorted((REPO / "bin").glob(f"godot.web.{args.target}.*.zip"), key=os.path.getmtime)
        if not zips:
            sys.exit("Build finished but no template zip was found in bin/.")
        template = zips[-1]
        write_manifest(template, profile, args, drop_parts, fallback_text)
    else:
        if args.container:
            if args.platform != "linuxbsd":
                sys.exit("--container is for Linux templates (--platform linuxbsd).")
            # The container has the processor type of this computer; "auto" lets SCons pick it there.
            build_in_container(args, [*base[1:], f"arch={args.arch}", *args.scons_args], profile)
        else:
            run([*base, f"arch={args.arch}", *args.scons_args], cwd=REPO)
        bins = sorted((REPO / "bin").glob(f"godot.{args.platform}.{args.target}*"), key=os.path.getmtime)
        if not bins:
            sys.exit("Build finished but no template binary was found in bin/.")
        template = bins[-1]
    print(f"\nSlim template: {template}\nSize: {template.stat().st_size / 1e6:.1f} MB")
    if args.platform == "linuxbsd":
        glibc = max_glibc(template)
        if glibc:
            print(f"Needs glibc 2.{glibc} or newer to run" + ("." if args.container else " (the glibc of this computer; --container builds against an older one)."))
    if args.platform in ("android", "web"):
        print(
            "Use it as Custom Template (release or debug) in the export preset of your project, export, then run\n"
            "  python3 tools/godot-noa/measure_export_size.py <your exported file>\nto see the result."
        )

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
