#!/usr/bin/env python3
"""Builds the NVIDIA DLSS package for Godot-Noa on your machine.

This repository holds none of NVIDIA's code. This script downloads NVIDIA's DLSS/NGX SDK from NVIDIA's own
GitHub repository, but only after you accepted the NVIDIA RTX SDKs License with --accept-nvidia-license.
It also fetches godot-cpp, dumps the API of your Godot-Noa editor and compiles the extension with scons.

Usage:
    python3 build.py --godot /path/to/godot-noa-editor --accept-nvidia-license [--target template_release]
                     [--install /path/to/your/project]

See README.md.
"""

import argparse
import os
import shutil
import subprocess
import sys
import urllib.request
import zipfile

NVIDIA_LICENSE_URL = "https://github.com/NVIDIA/DLSS/blob/main/LICENSE.txt"
SDK_ZIP_URL = "https://github.com/NVIDIA/DLSS/archive/refs/heads/main.zip"
GODOT_CPP_URL = "https://github.com/godotengine/godot-cpp"
# The godot-cpp commit this package was built and checked with (4.8 bindings).
GODOT_CPP_REF = "7d69bf214ce5f4bd2a75ce9047f606bdd536e679"

HERE = os.path.dirname(os.path.abspath(__file__))
BUILD = os.path.join(HERE, "build")

LICENSE_SUMMARY = f"""
NVIDIA's DLSS SDK is not part of Godot-Noa. To build this package you download it from NVIDIA, and it is under the
NVIDIA RTX SDKs License:
    {NVIDIA_LICENSE_URL}
In short (read the full text, this is not legal advice):
  * You may ship NVIDIA's runtime library only as part of your game, which must add its own functionality.
  * Your game may only use it on systems with an NVIDIA GPU, and may not fall under an open-source license for it.
  * The NVIDIA logo goes on your splash screen, in your about box and in your credits.
  * You tell NVIDIA before a commercial release.
  * NVIDIA may use screenshots of your game for marketing.
Run again with --accept-nvidia-license if you have read and accept the license.
"""


def run(cmd, cwd=None):
    print("+", " ".join(cmd), flush=True)
    subprocess.run(cmd, cwd=cwd, check=True)


def fetch_godot_cpp():
    path = os.path.join(BUILD, "godot-cpp")
    if not os.path.isdir(path):
        os.makedirs(BUILD, exist_ok=True)
        run(["git", "clone", GODOT_CPP_URL, path])
    run(["git", "fetch", "origin", GODOT_CPP_REF], cwd=path)
    run(["git", "checkout", "--quiet", GODOT_CPP_REF], cwd=path)
    return path


def dump_api(godot):
    dump_dir = os.path.join(BUILD, "api")
    os.makedirs(dump_dir, exist_ok=True)
    run(
        [
            godot,
            "--headless",
            "--dump-extension-api",
            "--dump-gdextension-interface",
            "--dump-gdextension-interface-json",
        ],
        cwd=dump_dir,
    )
    for name in ("extension_api.json", "gdextension_interface.h", "gdextension_interface.json"):
        if not os.path.isfile(os.path.join(dump_dir, name)):
            sys.exit(f"{name} was not written. Is --godot an editor build?")
    # godot-cpp also wants the schema next to the json; it comes with the engine sources.
    schema = os.path.join(HERE, "..", "..", "core", "extension", "gdextension_interface.schema.json")
    if os.path.isfile(schema):
        shutil.copy(schema, dump_dir)
    return dump_dir


def fetch_sdk():
    sdk = os.path.join(BUILD, "ngx-sdk")
    if os.path.isdir(os.path.join(sdk, "include")):
        return sdk
    os.makedirs(BUILD, exist_ok=True)
    zip_path = os.path.join(BUILD, "dlss-sdk.zip")
    print("Downloading NVIDIA's DLSS SDK from", SDK_ZIP_URL, "(about 700 MB)", flush=True)
    urllib.request.urlretrieve(SDK_ZIP_URL, zip_path)
    wanted = ("include/", "lib/Linux_x86_64/", "LICENSE.txt")
    tmp = os.path.join(BUILD, "ngx-sdk.tmp")
    shutil.rmtree(tmp, ignore_errors=True)
    with zipfile.ZipFile(zip_path) as z:
        for member in z.namelist():
            rel = member.split("/", 1)[1] if "/" in member else ""
            if rel.startswith(wanted) and not member.endswith("/"):
                target = os.path.join(tmp, rel)
                os.makedirs(os.path.dirname(target), exist_ok=True)
                with z.open(member) as src, open(target, "wb") as dst:
                    shutil.copyfileobj(src, dst)
    os.remove(zip_path)
    os.rename(tmp, sdk)
    return sdk


def vulkan_include():
    path = os.path.normpath(os.path.join(HERE, "..", "..", "thirdparty", "vulkan", "include"))
    return path if os.path.isdir(path) else ""


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--godot", help="Your Godot-Noa editor binary (to dump its API).")
    parser.add_argument(
        "--accept-nvidia-license", action="store_true", help=f"Confirms you accept {NVIDIA_LICENSE_URL}"
    )
    parser.add_argument("--target", default="template_debug", choices=["template_debug", "template_release"])
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    parser.add_argument("--install", help="Copy the package into addons/nvidia_dlss of this Godot project.")
    parser.add_argument(
        "--dev-runtime",
        action="store_true",
        help="Install NVIDIA's development runtime libraries (lib/.../dev) instead of the release ones. They log more and "
        "have a debug overlay (Ctrl+Alt+F12) that shows what DLSS receives. Never ship them.",
    )
    args = parser.parse_args()

    if not sys.platform.startswith("linux"):
        sys.exit("The DLSS package builds on Linux x86_64 only for now (Windows is planned).")
    if not args.accept_nvidia_license:
        print(LICENSE_SUMMARY)
        sys.exit(1)
    if not args.godot or not os.path.isfile(args.godot):
        sys.exit("--godot must point to your Godot-Noa editor binary.")

    godot_cpp = fetch_godot_cpp()
    api = dump_api(os.path.abspath(args.godot))
    sdk = fetch_sdk()

    cmd = [
        "scons",
        f"-j{args.jobs}",
        "platform=linux",
        "arch=x86_64",
        f"target={args.target}",
        f"godot_cpp={godot_cpp}",
        f"ngx_sdk={sdk}",
        f"custom_api_file={os.path.join(api, 'extension_api.json')}",
        f"gdextension_dir={api}",
    ]
    vk = vulkan_include()
    if vk:
        cmd.append(f"vulkan_include={vk}")
    run(cmd, cwd=HERE)

    # The runtime library NGX loads at run time. It is NVIDIA's; it only goes into your own game.
    bin_dir = os.path.join(HERE, "bin")
    runtime_dir = os.path.join(sdk, "lib", "Linux_x86_64", "dev" if args.dev_runtime else "rel")
    if os.path.isdir(runtime_dir):
        for name in os.listdir(runtime_dir):
            if name.startswith(("libnvidia-ngx-dlss.so", "libnvidia-ngx-dlssd.so")):
                shutil.copy(os.path.join(runtime_dir, name), bin_dir)

    if args.install:
        dest = os.path.join(args.install, "addons", "nvidia_dlss")
        shutil.rmtree(dest, ignore_errors=True)
        shutil.copytree(bin_dir, os.path.join(dest, "bin"))
        shutil.copy(os.path.join(HERE, "nvidia_dlss.gdextension"), dest)
        print("Installed to", dest)
    print("Done. Notice for your game, see README.md: NVIDIA logo, credits, tell NVIDIA before release.")


if __name__ == "__main__":
    main()
