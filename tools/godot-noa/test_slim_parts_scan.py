#!/usr/bin/env python3
"""Godot-Noa: slim_parts_scan.py leaves out engine parts (JPEG decoder, TLS, glTF/FBX, EXR/Basis, advanced GUI) only when the project provably does not use them.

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
        ALL = {"jpg", "mbedtls", "gltf", "tinyexr", "option:disable_advanced_gui"}
        check(dropped(plain)[0] == ALL, f"plain project: {dropped(plain)}")
        # The build profile that build_slim_template.py writes into the project names every class and must be ignored.
        write(plain, "godot-noa-build-profile.json", '{"used_classes": ["Crypto", "CryptoKey"]}')
        check(dropped(plain)[0] == ALL, "the build profile file must be ignored")
        check(dropped(plain, {}, "linuxbsd")[0] == set(), "only the web is handled")
        check(dropped(plain, {"scan_complete": False})[0] == set(), "an incomplete scan must keep everything")

        jpg = root / "jpg"
        write(jpg, "project.godot", "config_version=5\n")
        (jpg / "art").mkdir()
        (jpg / "art" / "sky.jpg").write_bytes(b"x")
        check(dropped(jpg)[0] == ALL - {"jpg"}, "a .jpg file keeps the JPEG decoder")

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

        # Models and packs that the game loads at run time: their textures can be JPEG and their scripts are unknown.
        gltf = root / "gltf"
        write(gltf, "project.godot", "config_version=5\n")
        write(gltf, "m.gd", "func f(path):\n\tvar doc := GLTFDocument.new()\n")
        check("jpg" not in dropped(gltf)[0], "GLTFDocument keeps the JPEG decoder")
        check("mbedtls" in dropped(gltf)[0], "GLTFDocument alone does not need TLS")
        packs_rt = root / "packs_rt"
        write(packs_rt, "project.godot", "config_version=5\n")
        write(packs_rt, "p.gd", 'func f():\n\tProjectSettings.load_resource_pack("user://extra.pck")\n')
        check(dropped(packs_rt)[0] == set(), f"load_resource_pack keeps every part: {dropped(packs_rt)}")
        fbx = root / "fbx"
        write(fbx, "project.godot", "config_version=5\n")
        write(fbx, "f.gd", "var d := FBXDocument.new()\n")
        check("jpg" not in dropped(fbx)[0], "FBXDocument keeps the JPEG decoder")

        # glTF/FBX: only models read at run time need the module.
        check("gltf" not in dropped(gltf)[0], "GLTFDocument keeps glTF")
        check("gltf" not in dropped(fbx)[0], "FBXDocument keeps glTF")
        append = root / "append"
        write(append, "project.godot", "config_version=5\n")
        write(append, "a.gd", "func f(d, s):\n\td.append_from_file('user://m.glb', s)\n")
        check("gltf" not in dropped(append)[0], "append_from_file keeps glTF")

        # EXR and Basis Universal.
        exr = root / "exr"
        write(exr, "project.godot", "config_version=5\n")
        (exr / "sky.exr").write_bytes(b"x")
        check("tinyexr" not in dropped(exr)[0], "an .exr file keeps the EXR decoder")
        ktx = root / "ktx"
        write(ktx, "project.godot", "config_version=5\n")
        (ktx / "t.ktx2").write_bytes(b"x")
        check("tinyexr" not in dropped(ktx)[0], "a .ktx2 file keeps the KTX loader and with it the transcoder")
        basis = root / "basis"
        write(basis, "project.godot", "config_version=5\n")
        write(basis, "t.png.import", "[params]\ncompress/mode=4\n")
        check("tinyexr" not in dropped(basis)[0], "a texture imported as Basis Universal keeps the transcoder")
        vram = root / "vram"
        write(vram, "project.godot", "config_version=5\n")
        write(vram, "t.png.import", "[params]\ncompress/mode=2\n")
        check("tinyexr" in dropped(vram)[0], "VRAM compressed textures do not need the transcoder")
        write(loads, "e.gd", "var x = 1\n")
        check("tinyexr" not in dropped(loads)[0], "Image.load_from_file keeps the EXR decoder")

        # Advanced GUI: any of the classes the option removes keeps all of them.
        for name, text in {
            "tree": "var t := Tree.new()\n",
            "rich": "var r: RichTextLabel\n",
            "line": "@onready var l: LineEdit = $L\n",
            "autowork": "var a := AutoworkRuntimeUI.new()\n",
            "dyn": "var n = ClassDB.instantiate(name)\n",
        }.items():
            proj = root / ("gui_" + name)
            write(proj, "project.godot", "config_version=5\n")
            write(proj, "g.gd", text)
            check("option:disable_advanced_gui" not in dropped(proj)[0], f"{name} keeps the advanced GUI classes")
        scene = root / "gui_scene"
        write(scene, "project.godot", "config_version=5\n")
        write(scene, "ui.tscn", '[node name="Menu" type="OptionButton"]\n')
        check("option:disable_advanced_gui" not in dropped(scene)[0], "a scene with OptionButton keeps the GUI classes")
        theme = root / "gui_theme"
        write(theme, "project.godot", "config_version=5\n")
        write(theme, "t.tres", "[resource]\nTree/styles/panel = null\n")
        check("option:disable_advanced_gui" not in dropped(theme)[0], "a theme with Tree keeps the GUI classes")
        binscene = root / "gui_bin"
        write(binscene, "project.godot", "config_version=5\n")
        (binscene / "ui.scn").write_bytes(b"RSCC")
        check("option:disable_advanced_gui" not in dropped(binscene)[0], "a binary scene keeps the GUI classes")
        hud = root / "gui_hud"
        write(hud, "project.godot", "config_version=5\n")
        write(
            hud,
            "hud.tscn",
            '[node name="Hud" type="Control"]\n[node name="L" type="Label" parent="."]\n[node name="B" type="Button" parent="."]\n',
        )
        check(
            "option:disable_advanced_gui" in dropped(hud)[0], "a HUD of Label and Button does not need the advanced GUI"
        )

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
