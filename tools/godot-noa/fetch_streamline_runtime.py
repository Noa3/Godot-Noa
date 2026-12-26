#!/usr/bin/env python3
"""Copy NVIDIA Streamline / DLSS runtime DLLs next to a Godot-Noa executable.

The DLLs are NOT part of this repository: they are distributed by NVIDIA under
NVIDIA's own license. Download the Streamline SDK (and the DLSS SDK if you want
the newest DLSS models) from NVIDIA yourself, accept the license there, and
point this script at the zip or at the URL you obtained.

Examples:
    python tools/godot-noa/fetch_streamline_runtime.py --zip Streamline-SDK.zip --dest bin
    python tools/godot-noa/fetch_streamline_runtime.py --url https://example.invalid/sdk.zip --dest bin

Only runtime libraries matching WANTED are extracted. Without them the engine
still runs: path tracing falls back to no denoiser and DLSS is unavailable.
"""

import argparse
import io
import os
import sys
import urllib.request
import zipfile

WANTED = (
    "sl.interposer.dll",
    "sl.common.dll",
    "sl.dlss.dll",
    "sl.dlss_d.dll",
    "sl.pcl.dll",
    "sl.reflex.dll",
    "nvngx_dlss.dll",
    "nvngx_dlssd.dll",
)


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    src = ap.add_mutually_exclusive_group(required=True)
    src.add_argument("--zip", help="Local Streamline SDK zip file")
    src.add_argument("--url", help="URL of the Streamline SDK zip (from NVIDIA)")
    ap.add_argument("--dest", default="bin", help="Directory next to the Godot executable (default: bin)")
    args = ap.parse_args()

    if args.zip:
        data = open(args.zip, "rb").read()
    else:
        print("Downloading", args.url)
        with urllib.request.urlopen(args.url) as r:
            data = r.read()

    os.makedirs(args.dest, exist_ok=True)
    found = 0
    with zipfile.ZipFile(io.BytesIO(data)) as z:
        for info in z.infolist():
            name = os.path.basename(info.filename)
            # Release builds only: skip development and debug variants.
            if name.lower() in WANTED and "development" not in info.filename.lower():
                with z.open(info) as f, open(os.path.join(args.dest, name), "wb") as out:
                    out.write(f.read())
                print("Extracted", name)
                found += 1
    if not found:
        print("No Streamline runtime libraries found in the archive.", file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
