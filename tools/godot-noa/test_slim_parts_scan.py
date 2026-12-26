#!/usr/bin/env python3
"""Godot-Noa: slim_parts_scan.py leaves out the JPEG decoder and TLS only when the project provably does not use them.

No engine needed.

  python3 tools/godot-noa/test_slim_parts_scan.py
"""

import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import slim_parts_scan as scan  # noqa: E402


def write(root, name, text):
    path = root / name
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def main():
    failures = []

    def check(cond, message):
        if not cond:
            failures.append(message)

    def dropped(project, profile=None, platform="web"):
        drop, notes = scan.parts_to_drop(project, profile or {}, platform)
        return {m for m, _ in drop}, notes

    with tempfile.TemporaryDirectory(prefix="godot-noa-parts-") as tmp:
        root = Path(tmp)

        plain = root / "plain"
        write(plain, "project.godot", "config_version=5\n")
        write(plain, "main.gd", "extends Node\nfunc _ready():\n\tprint(HTTPRequest.new())\n")
        check(dropped(plain)[0] == {"jpg", "mbedtls"}, f"plain project: {dropped(plain)}")
        # The build profile that build_slim_template.py writes into the project names every class and must be ignored.
        write(plain, "godot-noa-build-profile.json", '{"used_classes": ["Crypto", "CryptoKey"]}')
        check(dropped(plain)[0] == {"jpg", "mbedtls"}, "the build profile file must be ignored")
        check(dropped(plain, {}, "linuxbsd")[0] == set(), "only the web is handled")
        check(dropped(plain, {"scan_complete": False})[0] == set(), "an incomplete scan must keep everything")

        jpg = root / "jpg"
        write(jpg, "project.godot", "config_version=5\n")
        (jpg / "art").mkdir()
        (jpg / "art" / "sky.jpg").write_bytes(b"x")
        check(dropped(jpg)[0] == {"mbedtls"}, "a .jpg file keeps the JPEG decoder")

        loads = root / "loads"
        write(loads, "project.godot", "config_version=5\n")
        write(loads, "pick.gd", "func f(p):\n\treturn Image.load_from_file(p)\n")
        check("jpg" not in dropped(loads)[0], "Image.load_from_file keeps the JPEG decoder")

        crypto = root / "crypto"
        write(crypto, "project.godot", "config_version=5\n")
        write(crypto, "c.gd", "var c := Crypto.new()\n")
        check("mbedtls" not in dropped(crypto)[0], "Crypto keeps TLS")
        packs = root / "packs"
        write(packs, "project.godot", "config_version=5\n")
        write(packs, "s.tscn", '[node name="X" type="ContentDownloadScreen"]\n')
        check("mbedtls" not in dropped(packs)[0], "a content packs class keeps TLS")

        ext = root / "ext"
        write(ext, "project.godot", "config_version=5\n")
        write(ext, "x.gdextension", "[configuration]\n")
        check(dropped(ext)[0] == set(), "a GDExtension keeps everything")

    if failures:
        print("FAILED:")
        for f in failures:
            print(" -", f)
        sys.exit(1)
    print("OK: slim_parts_scan leaves out only what the project provably does not use.")


if __name__ == "__main__":
    main()
