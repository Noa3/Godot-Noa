#!/usr/bin/env python3
"""Godot-Noa: engine parts that a slim web template can leave out because the project provably does not use them.

Measured on the web template of a 2D game (wasm 21.05 MB after the slim profile, see docs/godot-noa/SLIM_PARTS.md):
  mbedtls (TLS, Crypto)  -478 KB (-2.3 %)
  jpg (JPEG codec)       -384 KB (-1.8 %)
and on a code-only 3D demo (wasm 17.2 MB with full LTO):
  advanced GUI classes (Tree, RichTextLabel, PopupMenu, ...)  -870 KB (-5.0 %)
  glTF/FBX at run time, EXR and Basis Universal textures      about -0.4 MB (-2.2 %)
Parts below 1 % each (WebP is 1.1 % but needed by default, see the document) are not handled here.

A part is only reported as removable when the scan is complete (no C# code, no GDExtension) and every rule below holds.
The checks read the project's text files; what the game gets at run time (downloaded code, user files) is not known.

  python3 tools/godot-noa/slim_parts_scan.py --project ~/MyGame [--profile godot-noa-build-profile.json]
"""

import argparse
import json
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parents[2]

TEXT_EXTENSIONS = {".gd", ".tscn", ".tres", ".cs", ".gdextension", ".godot", ".cfg", ".txt", ".json", ".shader"}
SKIP_DIRS = {".godot", ".git", ".import", "node_modules"}

# Classes whose implementation lives in the mbedtls module (the classes themselves are in core).
TLS_CLASSES = {
    "Crypto",
    "CryptoKey",
    "X509Certificate",
    "TLSOptions",
    "StreamPeerTLS",
    "PacketPeerDTLS",
    "DTLSServer",
    "HMACContext",
}
# Modules of the fork that call Crypto from C++. If the project uses one of their classes, TLS stays.
TLS_USER_MODULES = ("content_packs", "jwttool", "httpserver", "justamcp")
# Where https and wss are not done by the browser, the networking classes need TLS too (everything but web).
NETWORK_CLASSES = {"HTTPRequest", "HTTPClient", "WebSocketPeer", "ENetConnection", "StreamPeerTCP", "TCPServer"}

# Code that brings in files or scripts the scan cannot see: extra packs (their scripts and scenes are unknown) and models
# loaded at run time (their textures can be JPEG without the name appearing anywhere).
PACK_USE = re.compile(r"load_resource_pack|ContentPacks|ContentGroups|ContentDownloadScreen|ContentOperation")
MODEL_USE = re.compile(r"GLTFDocument|GLTFState|FBXDocument|FBXState|append_from_file|append_from_buffer")

# Classes that the SCons option disable_advanced_gui removes (the GDREGISTER block "ADVANCED_GUI_DISABLED" in
# scene/register_scene_types.cpp) plus the ones whose pop-ups or tab handling depend on it.
ADVANCED_GUI_CLASSES = {
    "AcceptDialog",
    "ConfirmationDialog",
    "FileDialog",
    "PopupMenu",
    "Tree",
    "TreeItem",
    "TextEdit",
    "CodeEdit",
    "SyntaxHighlighter",
    "CodeHighlighter",
    "MenuBar",
    "MenuButton",
    "OptionButton",
    "SpinBox",
    "ColorPicker",
    "ColorPickerButton",
    "RichTextLabel",
    "RichTextEffect",
    "CharFXTransform",
    "SubViewportContainer",
    "SplitContainer",
    "HSplitContainer",
    "VSplitContainer",
    "GraphElement",
    "GraphNode",
    "GraphFrame",
    "GraphEdit",
    "FoldableGroup",
    "FoldableContainer",
    "VirtualJoystick",
    # Not removed, but their context menus and pop-ups are not handled without the advanced GUI.
    "LineEdit",
    "ItemList",
    "TabBar",
    "TabContainer",
    "Popup",
    "PopupPanel",
}
# Fork modules that build nodes from those classes in C++ (module sources use memnew(RichTextLabel) and the like).
ADVANCED_GUI_USER_MODULES = ("autowork", "large_world", "justamcp", "ui_toolkit", "content_packs")
# Classes can also be made from strings.
DYNAMIC_CLASS_USE = re.compile(r"\bClassDB\b")
# Run-time image loading that could meet an EXR (or any file the scan does not know) and textures stored as Basis Universal.
IMAGE_FILE_USE = re.compile(r"exr|basis|ktx|load_from_file|\bImage\s*\.\s*load\b|\.load\s*\(\s*\"user://", re.I)

JPEG_USE = re.compile(
    r"jpe?g|load_from_file|\bload_jpg|\bsave_jpg|Image\s*\.\s*load\b|\.load\s*\(\s*\"user://|ResourceLoader\s*\.\s*load",
    re.I,
)


def module_classes(name):
    config = REPO / "modules" / name / "config.py"
    if not config.exists():
        return set()
    m = re.search(r"def get_doc_classes\(\):\s*return \[(.*?)\]", config.read_text(encoding="utf-8"), re.S)
    return set(re.findall(r'"(\w+)"', m.group(1))) if m else set()


def project_files(project):
    for path in sorted(Path(project).rglob("*")):
        if path.name.startswith("godot-noa-build-profile"):
            continue  # Written by build_slim_template.py into the project; it names every engine class.
        if path.is_file() and not any(part in SKIP_DIRS for part in path.relative_to(project).parts):
            yield path


def parts_to_drop(project, profile_data, platform="web"):
    """Returns ([(module, reason)], [notes]). Empty when the scan is not complete."""
    project = Path(project)
    drop = []
    notes = []
    if platform != "web":
        return drop, ["Only the web template is handled; other platforms are not tested."]
    if not profile_data.get("scan_complete", True):
        return drop, ["The project scan is not complete (C# code), so no engine part is left out."]

    files = list(project_files(project))
    texts = {}
    for path in files:
        if path.suffix.lower() in TEXT_EXTENSIONS:
            try:
                if path.stat().st_size <= 8 * 1024 * 1024:
                    texts[path] = path.read_text(encoding="utf-8", errors="ignore")
            except OSError:
                pass
    if any(p.suffix.lower() == ".gdextension" for p in files):
        return drop, ["The project has a GDExtension, which can use any engine part: nothing is left out."]
    # The profile's own list of used classes also holds classes that are only reached through properties of others
    # (it names CryptoKey for any project), so the class names in the project's own text are used instead.
    used = set()
    for text in texts.values():
        used.update(re.findall(r"[A-Za-z_][A-Za-z0-9_]*", text))

    # JPEG decoder: imported pictures are stored as WebP, PNG or VRAM data, so the decoder is only for JPEGs read at run time.
    pack_code = [
        p for p, t in texts.items() if p.suffix.lower() in (".gd", ".cs", ".tscn", ".tres") and PACK_USE.search(t)
    ]
    model_code = [
        p for p, t in texts.items() if p.suffix.lower() in (".gd", ".cs", ".tscn", ".tres") and MODEL_USE.search(t)
    ]
    jpeg_files = [p for p in files if p.suffix.lower() in (".jpg", ".jpeg")]
    jpeg_code = [
        p for p, t in texts.items() if p.suffix.lower() in (".gd", ".cs", ".tscn", ".tres") and JPEG_USE.search(t)
    ]
    if pack_code:
        notes.append(
            f"JPEG decoder kept: {pack_code[0].relative_to(project).as_posix()} loads extra packs, whose content is unknown."
        )
    elif model_code:
        notes.append(
            f"JPEG decoder kept: {model_code[0].relative_to(project).as_posix()} loads models at run time, whose textures can be JPEG."
        )
    elif not jpeg_files and not jpeg_code:
        drop.append(("jpg", "no .jpg file in the project and no script that loads pictures from files or names jpg"))
    else:
        why = (
            jpeg_files[0].relative_to(project).as_posix()
            if jpeg_files
            else jpeg_code[0].relative_to(project).as_posix()
        )
        notes.append(f"JPEG decoder kept ({why}).")

    # TLS and Crypto. Web does https and wss in the browser, so only the Crypto-family classes need it here.
    tls_used = sorted(TLS_CLASSES & used)
    for module in TLS_USER_MODULES:
        tls_used += sorted(module_classes(module) & used)
    if pack_code:
        notes.append(
            f"TLS kept: {pack_code[0].relative_to(project).as_posix()} loads extra packs, whose scripts are unknown."
        )
    elif not tls_used:
        drop.append((
            "mbedtls",
            "no Crypto, certificate, TLS or DTLS class, and no content packs, JWT, HTTP server or MCP class in use",
        ))
    else:
        notes.append("TLS kept (the project uses " + ", ".join(tls_used[:4]) + ").")

    # glTF and FBX documents: imported models are stored as scenes, so the module is only for models read at run time.
    gltf_names = sorted(n for n in used if n.startswith(("GLTF", "FBX")))
    if pack_code:
        notes.append(
            f"glTF/FBX kept: {pack_code[0].relative_to(project).as_posix()} loads extra packs, whose scripts are unknown."
        )
    elif model_code or gltf_names:
        notes.append("glTF/FBX kept (the project names " + ", ".join(gltf_names[:3] or ["a model loader"]) + ").")
    else:
        drop.append(("gltf", "no script or scene names GLTFDocument, FBXDocument or append_from_*, and no extra packs"))

    # EXR decoder; the Basis Universal transcoder needs it and the KTX loader needs the transcoder, so they go together.
    exr_files = [p for p in files if p.suffix.lower() in (".exr", ".basis", ".ktx", ".ktx2")]
    import_files = [p for p in files if p.suffix.lower() == ".import"]
    basis_imports = []
    for path in import_files:
        try:
            if re.search(r"^compress/mode=4\b", path.read_text(encoding="utf-8", errors="ignore"), re.M):
                basis_imports.append(path)
        except OSError:
            pass
    image_code = [
        p for p, t in texts.items() if p.suffix.lower() in (".gd", ".cs", ".tscn", ".tres") and IMAGE_FILE_USE.search(t)
    ]
    if pack_code or exr_files or basis_imports or image_code:
        why = (pack_code or exr_files or basis_imports or image_code)[0].relative_to(project).as_posix()
        notes.append(f"EXR and Basis Universal kept ({why}).")
    else:
        drop.append((
            "tinyexr",
            "no .exr, .basis or .ktx file, no texture imported as Basis Universal, no script that loads picture files, no packs",
        ))

    # Advanced GUI classes: the option is not a module, so the name starts with "option:".
    binary_scenes = [p for p in files if p.suffix.lower() in (".scn", ".res")]
    gui_used = sorted(ADVANCED_GUI_CLASSES & used)
    for module in ADVANCED_GUI_USER_MODULES:
        gui_used += sorted(module_classes(module) & used)
    dynamic = [p for p, t in texts.items() if DYNAMIC_CLASS_USE.search(t)]
    if gui_used:
        notes.append("Advanced GUI classes kept (the project uses " + ", ".join(gui_used[:4]) + ").")
    elif binary_scenes:
        notes.append(
            f"Advanced GUI classes kept: {binary_scenes[0].relative_to(project).as_posix()} is a binary scene or resource, "
            "which the scan cannot read."
        )
    elif dynamic:
        notes.append(f"Advanced GUI classes kept: {dynamic[0].relative_to(project).as_posix()} uses ClassDB.")
    elif pack_code:
        notes.append("Advanced GUI classes kept: extra packs are loaded at run time, whose scenes are unknown.")
    else:
        drop.append((
            "option:disable_advanced_gui",
            "no Tree, TextEdit, RichTextLabel, PopupMenu, OptionButton, SplitContainer, LineEdit or similar class in use",
        ))
    return drop, notes


def part_blockers():
    """The classes that keep a part in the template; the template manifest lists them so the export can run the same rule."""
    tls = set(TLS_CLASSES)
    for module in TLS_USER_MODULES:
        tls |= module_classes(module)
    gui = set(ADVANCED_GUI_CLASSES)
    for module in ADVANCED_GUI_USER_MODULES:
        gui |= module_classes(module)
    return {"mbedtls": sorted(tls), "option:disable_advanced_gui": sorted(gui)}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--project", required=True)
    ap.add_argument("--profile", help="Build profile of the project (default: <project>/godot-noa-build-profile.json).")
    ap.add_argument("--platform", default="web")
    args = ap.parse_args()
    profile = Path(args.profile) if args.profile else Path(args.project) / "godot-noa-build-profile.json"
    data = json.loads(profile.read_text(encoding="utf-8")) if profile.exists() else {}
    drop, notes = parts_to_drop(args.project, data, args.platform)
    for module, why in drop:
        print(f"can leave out {module}: {why}")
    for note in notes:
        print(note)
    if not drop:
        print("nothing to leave out")


if __name__ == "__main__":
    sys.exit(main())
