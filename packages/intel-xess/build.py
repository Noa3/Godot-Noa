#!/usr/bin/env python3
"""Builds the Intel XeSS package for Godot-Noa on your machine (Windows x64).

This repository holds none of Intel's binaries. This script downloads Intel's XeSS SDK from Intel's GitHub repository,
but only after you accepted the Intel Simplified Software License with --accept-intel-license. It also fetches
godot-cpp, dumps the API of your Godot-Noa editor and compiles the extension with scons.

Usage:
    python build.py --godot C:\\path\\to\\godot-noa-editor.exe --accept-intel-license [--target template_release]
                    [--install C:\\path\\to\\your\\project]

See README.md. This package has not been tested on a real machine yet.
"""

import argparse
import os
import shutil
import subprocess
import sys
import urllib.request
import zipfile

INTEL_LICENSE_URL = "https://github.com/intel/xess/blob/main/LICENSE.txt"
SDK_ZIP_URL = "https://codeload.github.com/intel/xess/zip/refs/heads/main"
GODOT_CPP_URL = "https://github.com/godotengine/godot-cpp"
# The godot-cpp commit the packages were built and checked with (4.8 bindings).
GODOT_CPP_REF = "7d69bf214ce5f4bd2a75ce9047f606bdd536e679"

HERE = os.path.dirname(os.path.abspath(__file__))
BUILD = os.path.join(HERE, "build")

LICENSE_SUMMARY = f"""
Intel's XeSS SDK is not part of Godot-Noa. To build this package you download it from Intel, and it is under the
Intel Simplified Software License:
    {INTEL_LICENSE_URL}
In short (read the full text, this is not legal advice):
  * You may use and redistribute the library (libxess.dll) in binary form, unmodified.
  * You must reproduce Intel's copyright notice and the licence terms with it (XESS-LICENSE.txt of this package).
  * Intel's name may not be used to endorse or promote your game without permission.
  * No reverse engineering, decompilation or modification of the library.
Run again with --accept-intel-license if you have read and accept the licence.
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
    sdk = os.path.join(BUILD, "xess-sdk")
    if os.path.isdir(os.path.join(sdk, "inc")):
        return sdk
    os.makedirs(BUILD, exist_ok=True)
    zip_path = os.path.join(BUILD, "xess-sdk.zip")
    print("Downloading Intel's XeSS SDK from", SDK_ZIP_URL, "(about 80 MB)", flush=True)
    urllib.request.urlretrieve(SDK_ZIP_URL, zip_path)
    # Only what the package needs: headers, the import library, the dll, Intel's licence and third-party notices.
    wanted = ("inc/", "lib/libxess.lib", "bin/libxess.dll", "LICENSE.txt", "third-party-programs.txt")
    tmp = os.path.join(BUILD, "xess-sdk.tmp")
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
    parser.add_argument("--accept-intel-license", action="store_true", help=f"Confirms you accept {INTEL_LICENSE_URL}")
    parser.add_argument("--target", default="template_debug", choices=["template_debug", "template_release"])
    parser.add_argument("--jobs", type=int, default=os.cpu_count() or 2)
    parser.add_argument("--install", help="Copy the package into addons/intel_xess of this Godot project.")
    args = parser.parse_args()

    if not sys.platform.startswith("win"):
        sys.exit("The XeSS package builds on Windows x64 only: Intel publishes the Vulkan backend as libxess.dll.")
    if not args.accept_intel_license:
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
        "platform=windows",
        "arch=x86_64",
        f"target={args.target}",
        f"godot_cpp={godot_cpp}",
        f"xess_sdk={sdk}",
        f"custom_api_file={os.path.join(api, 'extension_api.json')}",
        f"gdextension_dir={api}",
    ]
    vk = vulkan_include()
    if vk:
        cmd.append(f"vulkan_include={vk}")
    run(cmd, cwd=HERE)

    # The runtime library the extension loads. It is Intel's, unmodified; it goes with your own game, together with Intel's licence.
    bin_dir = os.path.join(HERE, "bin")
    shutil.copy(os.path.join(sdk, "bin", "libxess.dll"), bin_dir)
    shutil.copy(os.path.join(sdk, "LICENSE.txt"), os.path.join(bin_dir, "XESS-LICENSE.txt"))

    if args.install:
        dest = os.path.join(args.install, "addons", "intel_xess")
        shutil.rmtree(dest, ignore_errors=True)
        shutil.copytree(bin_dir, os.path.join(dest, "bin"))
        shutil.copy(os.path.join(HERE, "intel_xess.gdextension"), dest)
        print("Installed to", dest)
    print("Done. Ship Intel's licence text with your game, see README.md.")


if __name__ == "__main__":
    main()
