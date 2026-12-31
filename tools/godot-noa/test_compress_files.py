#!/usr/bin/env python3
"""Godot-Noa: end-to-end test of the "Compress Files" export option.

Exports tests/compress_project to .pck files with the given editor binary (headless, no export templates needed)
plain, compressed at two levels, compressed again from the cache, encrypted with and without compression, and as
a patch on top of a compressed pack. Then it reads every pack back with the engine (whole files, seeks, textures)
and compares what a game sees with the uncompressed pack.

  python3 tools/godot-noa/test_compress_files.py --editor bin/godot.linuxbsd.editor.x86_64
"""

import argparse
import os
import re
import shutil
import struct
import subprocess
import sys
import tempfile
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "tests" / "compress_project"
KEY = "0" * 64  # The editor binary is built with an all-zero key, so it can read packs made with this one.

sys.path.insert(0, str(HERE))
import measure_pck_compression as measure  # noqa: E402

# The export log is searched for English lines, so the editor must not pick up the language of the machine.
os.environ.update(LC_ALL="C", LANG="C", LANGUAGE="en")


def run(cmd, env=None, **kw):
    print("+", " ".join(str(c) for c in cmd), flush=True)
    try:
        return subprocess.run([str(c) for c in cmd], text=True, capture_output=True, env=env, timeout=300, **kw)
    except subprocess.TimeoutExpired as e:
        sys.exit(
            f"Timed out after 300 s (the engine hangs?): {' '.join(str(c) for c in cmd)}\n{(e.stdout or b'')[-1500:]}"
        )


def pack_header(pack):
    data = pack.read_bytes()
    start = measure.find_header(data)
    version, flags = struct.unpack_from("<II", data, start + 4)[0], struct.unpack_from("<I", data, start + 20)[0]
    return version, flags


def mip_starts(ctex):
    """Offsets of the mip levels inside a .ctex with raw GPU-compressed data (payload starts at byte 52)."""
    d = ctex.read_bytes()
    w, h = struct.unpack_from("<HH", d, 40)
    fmt = struct.unpack_from("<I", d, 48)[0]
    block = {17: 8, 20: 8, 18: 16, 19: 16, 21: 16, 22: 16}[fmt]
    starts, ofs = [], 52
    while True:
        starts.append(ofs)
        ofs += ((w + 3) // 4) * ((h + 3) // 4) * block
        if w == 1 and h == 1:
            break
        w, h = max(1, w // 2), max(1, h // 2)
    return starts, ofs


def chunk_starts(raw, ofs):
    """Where the chunks of a method 3 file start in the unpacked file, from its chunk table."""
    count = struct.unpack_from("<I", raw, ofs + 16)[0]
    starts, pos = [], 0
    for i in range(count):
        n = struct.unpack_from("<I", raw, ofs + 20 + i * 8)[0]
        starts.append(pos)
        pos += n
    return starts, pos


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--editor", required=True, help="Godot-Noa editor binary.")
    args = ap.parse_args()
    editor = Path(args.editor).resolve()
    failures = []

    def check(cond, message):
        if not cond:
            failures.append(message)

    def check_mip_chunks(pack_name, raw, ofs, source):
        mips, size = mip_starts(source)
        starts, total = chunk_starts(raw, ofs)
        check(total == size, f"{pack_name}: the chunks of {source.name} add up to {total}, the file has {size} bytes")
        big = [m for i, m in enumerate(mips[1:], 1) if (mips[i + 1] if i + 1 < len(mips) else size) - m >= 64 * 1024]
        check(
            all(m in starts for m in big),
            f"{pack_name}: every mip level of {source.name} of 64 KiB and more should start a chunk (levels {big}, chunks {starts})",
        )
        check(len(starts) >= 2, f"{pack_name}: {source.name} should have several chunks")

    with tempfile.TemporaryDirectory(prefix="godot-noa-compress-") as tmp:
        work = Path(tmp)
        project = work / "project"
        shutil.copytree(PROJECT, project)
        env = dict(os.environ, XDG_CACHE_HOME=str(work / "cache"), HOME=str(work / "home"))
        (work / "home").mkdir()

        run([editor, "--headless", "--path", project, "--import"], env=env)
        r = run(
            [editor, "--headless", "--path", project, "--script", HERE / "tests" / "make_compress_fixtures.gd"], env=env
        )
        if "FIXTURE: compress files done" not in r.stdout:
            sys.stdout.write((r.stdout + r.stderr)[-3000:])
            sys.exit("Test setup error: fixtures were not made.")
        run([editor, "--headless", "--path", project, "--import"], env=env)
        # Textures in VRAM mode (where compression pays off most), and one as lossy WebP (which never shrinks).
        for name in ("tex_a", "tex_b", "tex_c", "tex_d"):
            imp = project / f"{name}.png.import"
            mode = "compress/mode=1" if name == "tex_c" else "compress/mode=2"
            text = (
                imp
                .read_text()
                .replace("compress/mode=0", mode)
                .replace("mipmaps/generate=false", "mipmaps/generate=true")
            )
            imp.write_text(text)
            # The editor only reimports when the .import file looks newer than what it saw, and a file written in
            # the same second as the import before it does not: make it newer, and remove the old result.
            later = time.time() + 10
            os.utime(imp, (later, later))
            for old in (project / ".godot" / "imported").glob(f"{name}.png-*"):
                old.unlink()
        run([editor, "--headless", "--path", project, "--import"], env=env)
        for name in ("tex_a", "tex_b", "tex_d"):
            if "path.s3tc" not in (project / f"{name}.png.import").read_text():
                sys.exit(f"Test setup error: {name}.png was not reimported as a VRAM compressed texture.")

        def export(name, edits, patch_base=None, key=False):
            run_env = dict(env, GODOT_SCRIPT_ENCRYPTION_KEY=KEY) if key else env
            text = (PROJECT / "export_presets.cfg").read_text()
            for old, new in edits.items():
                if old not in text:
                    sys.exit(f"Test setup error: {old!r} not in export_presets.cfg")
                text = text.replace(old, new)
            (project / "export_presets.cfg").write_text(text)
            pack = work / f"{name}.pck"
            if patch_base:
                r = run(
                    [editor, "--headless", "--path", project, "--export-patch", "Linux", pack, "--patches", patch_base],
                    env=run_env,
                )
            else:
                r = run([editor, "--headless", "--path", project, "--export-pack", "Linux", pack], env=run_env)
            log = r.stdout + r.stderr
            if not pack.exists():
                sys.stdout.write(log[-3000:])
                sys.exit(f"Export {name} did not produce a pack.")
            return pack, log

        def read(*packs):
            r = run(
                [
                    editor,
                    "--headless",
                    "--path",
                    work / "home",
                    "--script",
                    HERE / "tests" / "check_compress.gd",
                    "--",
                    *packs,
                ],
                env=env,
            )
            lines = [
                line
                for line in r.stdout.splitlines()
                if line.startswith(("FILE:", "SEEK:", "TEX:", "PACK:", "STREAM:", "THREAD:"))
                # The Unity importer rewrites this report on every editor run, so its content differs per export.
                and "unity_import_report.md" not in line
            ]
            if any(line.startswith("PACK:ERROR") for line in lines):
                failures.append(
                    f"engine could not load {[p.name for p in packs]}: {lines[0]}\n{(r.stdout + r.stderr)[-900:]}"
                )
            return lines

        (work / "home" / "project.godot").write_text("config_version=5\n")

        off = {"godot_noa/compress_files=true": "godot_noa/compress_files=false"}
        plain, _ = export("plain", off)
        fast, _ = export("fast", {})
        strong, log_strong = export("strong", {"compress_files_level=0": "compress_files_level=2"})
        strong2, log_cached = export("strong2", {"compress_files_level=0": "compress_files_level=2"})
        nocache, log_nocache = export(
            "nocache",
            {
                "compress_files_level=0": "compress_files_level=2",
                "compress_files_cache=true": "compress_files_cache=false",
            },
        )

        xform_edits = {
            "compress_files_level=0": "compress_files_level=2",
            "godot_noa/compress_files=true": "godot_noa/compress_files=true\ngodot_noa/compress_files_texture_transform=true",
        }
        xform, log_xform = export("xform", xform_edits)

        # 1. Format: plain packs keep version 4; compressed ones are version 5 and only the right files are compressed.
        v, flags = pack_header(plain)
        check(
            v == 4 and not flags & 0x100,
            f"plain pack must stay version 4 without the compressed flag (got version {v}, flags {flags:#x})",
        )
        for pack in (fast, strong, strong2, nocache):
            v, flags = pack_header(pack)
            check(
                v == 5 and flags & 0x100,
                f"{pack.name}: version 5 with the compressed flag expected (got version {v}, flags {flags:#x})",
            )
            files = {path: fl for path, _o, _s, fl in measure.read_pack(pack.read_bytes())}
            compressed = {p for p, fl in files.items() if fl & 0x100}
            if not pack.name.startswith("enc"):
                raw = pack.read_bytes()
                methods = {
                    p: struct.unpack_from("<I", raw, o + 4)[0] for p, o, _s, fl in measure.read_pack(raw) if fl & 0x100
                }
                check(
                    methods.get("data/large.json") == 3,
                    f"{pack.name}: data/large.json (1 MiB and more) should be stored in chunks (method 3)",
                )
                big_tex = [p for p in files if p.startswith(".godot/imported/tex_d.png-") and p.endswith(".ctex")]
                check(
                    bool(big_tex) and all(methods.get(p) == 3 for p in big_tex),
                    f"{pack.name}: the big texture (tex_d .ctex) should be stored in chunks (method 3)",
                )
                for p, o, _s, fl in measure.read_pack(raw):
                    if p in big_tex and fl & 0x100 and methods.get(p) == 3:
                        check_mip_chunks(pack.name, raw, o, project / p)
                check(methods.get("data/big.json") == 1, f"{pack.name}: data/big.json should be one block (method 1)")
                check(
                    methods.get("data/repeat.bin") == 1,
                    f"{pack.name}: data/repeat.bin repeats over long distances and should be stored as one block (method 1)",
                )
            for must in ("data/big.json", "data/large.json", "data/repeat.bin"):
                check(must in compressed, f"{pack.name}: {must} should be compressed")
            flat_tex = [p for p in files if p.startswith(".godot/imported/tex_a.png-") and p.endswith(".ctex")]
            noisy_tex = [p for p in files if p.startswith(".godot/imported/tex_c.png-") and p.endswith(".ctex")]
            check(
                bool(flat_tex) and all(p in compressed for p in flat_tex),
                f"{pack.name}: the flat VRAM texture (tex_a .ctex) should be compressed",
            )
            check(
                bool(noisy_tex) and not any(p in compressed for p in noisy_tex),
                f"{pack.name}: the lossy WebP texture (tex_c .ctex) cannot shrink and must stay as it is",
            )
            for never in ("data/random.bin", "data/tiny.json", "video/clip.ogv"):
                check(never in files and never not in compressed, f"{pack.name}: {never} must be stored as it is")
        check(fast.stat().st_size < plain.stat().st_size, "compressed pack is not smaller than the plain one")
        check(strong.stat().st_size <= fast.stat().st_size, "strong is larger than fast")
        check(strong.read_bytes() == strong2.read_bytes(), "an export from the cache differs from the first export")

        # 2. The log and the cache.
        m = re.search(r"Compressed (\d+) files \((\d+) from the cache\)", log_strong)
        check(
            m is not None and m.group(2) == "0",
            f"first strong export should compress without the cache: {m.group(0) if m else 'no line'}",
        )
        m2 = re.search(r"Compressed (\d+) files \((\d+) from the cache\)", log_cached)
        check(
            m2 is not None and m and m2.group(2) == m2.group(1) == m.group(1),
            f"second export should take every compressed file from the cache: {m2.group(0) if m2 else 'no line'}",
        )
        m3 = re.search(r"Compressed (\d+) files \((\d+) from the cache\)", log_nocache)
        check(m3 is not None and m3.group(2) == "0", "with the cache switched off nothing may come from the cache")
        check("only be read by GodotN" in log_strong, "export log does not say that only GodotN can read the pack")
        check(
            "The biggest files:" in log_strong and "Size by file type:" in log_strong,
            "export log has no list of the biggest files",
        )
        check("[compressed from" in log_strong, "the biggest-files list does not mark compressed files")
        _ = [p for p in (work / "cache").rglob("*.gnz")]
        check(len(_) > 0, "cache folder has no entries")

        # 3. What a game sees is identical, and files in a compressed pack seek and read like all others.
        reference = read(plain)
        check(
            any(line.startswith("FILE:res://data/big.json") for line in reference),
            "reference read shows no data/big.json",
        )
        check(
            any(line.startswith("TEX:res://tex_a.png:256x256") for line in reference)
            and any(line.startswith("TEX:res://tex_d.png:2048x1024") for line in reference),
            "reference read cannot load the texture",
        )
        for pack in (fast, strong, strong2, nocache):
            lines = read(pack)
            check(lines == reference, f"{pack.name}: files differ from the plain pack: {set(lines) ^ set(reference)}")

        # 3b. Texture transform (method 4): chunks of whole blocks that went through the transform, read like all others.
        raw_x = xform.read_bytes()
        methods_x = {
            p: (o, struct.unpack_from("<I", raw_x, o + 4)[0]) for p, o, _s, fl in measure.read_pack(raw_x) if fl & 0x100
        }
        tex_x = [p for p in methods_x if p.startswith(".godot/imported/tex_") and p.endswith(".ctex")]
        kinds_used = set()
        for p in tex_x:
            o, m = methods_x[p]
            if m != 4:
                continue
            count = struct.unpack_from("<I", raw_x, o + 16)[0]
            for i in range(count):
                kinds_used.add(struct.unpack_from("<I", raw_x, o + 20 + i * 8)[0] >> 28)
        check(
            any(methods_x[p][1] == 4 for p in tex_x) and kinds_used - {0},
            f"xform: at least one texture should use method 4 with a transformed chunk (methods {[methods_x[p][1] for p in tex_x]}, kinds {kinds_used})",
        )
        # Method 4 appears only where a chunk really went through the transform; everything else stays method 3 or 1.
        check(
            all(m in (1, 2, 3, 4) for _o, m in methods_x.values()),
            "xform: unexpected pack method",
        )
        check(
            xform.stat().st_size < strong.stat().st_size, "the texture transform made the pack larger than without it"
        )
        lines_x = read(xform)
        check(lines_x == reference, f"xform: files differ from the plain pack: {set(lines_x) ^ set(reference)}")
        # A kind this build does not know (as in a build without the module) must be refused with a message, not crash.
        broken = bytearray(raw_x)
        for p in tex_x:
            o, m = methods_x[p]
            if m == 4:
                v = struct.unpack_from("<I", broken, o + 20 + 8 * 1)[0]
                struct.pack_into("<I", broken, o + 20 + 8 * 1, (v & 0x0FFFFFFF) | (9 << 28))
                break
        (work / "xform_unknown_kind.pck").write_bytes(bytes(broken))
        r = run(
            [
                editor,
                "--headless",
                "--path",
                work / "home",
                "--script",
                HERE / "tests" / "check_compress.gd",
                "--",
                work / "xform_unknown_kind.pck",
            ],
            env=env,
        )
        check(
            "texture transform that this build does not contain" in r.stdout + r.stderr,
            "a chunk with an unknown transform kind should be refused with a clear message",
        )

        # 4. Encryption: compression first, encryption on the result.
        enc_edits = {
            'export_path=""': 'export_path=""\nencrypt_pck=true\nencrypt_directory=true\nencryption_include_filters="*"\nencryption_exclude_filters=""\nseed=0',
            "compress_files_level=0": "compress_files_level=2",
        }
        enc_comp, _ = export("enc_comp", enc_edits, key=True)
        enc_plain, _ = export("enc_plain", {**enc_edits, **off}, key=True)
        check(
            enc_comp.stat().st_size < enc_plain.stat().st_size,
            "an encrypted pack with compression is not smaller than without",
        )
        for pack in (enc_comp, enc_plain):
            lines = read(pack)
            check(lines == reference, f"{pack.name}: encrypted pack reads differently: {set(lines) ^ set(reference)}")

        # 5. A patch on top of a compressed pack.
        big = project / "data" / "big.json"
        original_big = big.read_text()
        big.write_text(original_big.replace('"hp": 100', '"hp": 999'))
        patch, _ = export("patch", {"compress_files_level=0": "compress_files_level=2"}, patch_base=strong)
        lines = read(strong, patch)
        check(lines != reference, "the patch changed nothing")
        changed = [line for line in lines if line.startswith("FILE:res://data/big.json")]
        check(
            bool(changed)
            and changed[0] != next(line for line in reference if line.startswith("FILE:res://data/big.json")),
            "patched data/big.json is not what the patch holds",
        )
        others = [line for line in lines if line.startswith(("FILE:", "SEEK:")) and "data/big.json" not in line]
        check(
            others
            == [line for line in reference if line.startswith(("FILE:", "SEEK:")) and "data/big.json" not in line],
            "a patch changed files it should not touch",
        )
        big.write_text(original_big)

        # 6. Small files in shared blocks (method 5): smaller, read the same, with encryption, damaged and patched.
        blocks_edits = {
            "compress_files_level=0": "compress_files_level=2",
            "godot_noa/compress_files=true": "godot_noa/compress_files=true\ngodot_noa/compress_files_small_blocks=true",
        }
        blocks, log_blocks = export("blocks", blocks_edits)
        raw_b = blocks.read_bytes()
        if os.environ.get("KEEP_BLOCKS_PACK"):  # For fuzz_pack_reader.py.
            Path(os.environ["KEEP_BLOCKS_PACK"]).write_bytes(raw_b)
        entries_b = measure.read_pack(raw_b)
        methods_b = {p: struct.unpack_from("<I", raw_b, o + 4)[0] for p, o, _s, fl in entries_b if fl & 0x100}
        shared = [p for p, m in methods_b.items() if m == 5]
        check(len(shared) >= 120, f"blocks: most of the 150 small files should be in shared blocks (got {len(shared)})")
        check(
            not any(p.endswith((".ctex", ".png", ".ogv", ".bin")) for p in shared),
            f"blocks: only small text-like files may share blocks: {[p for p in shared if p.endswith(('.ctex', '.png', '.ogv', '.bin'))]}",
        )
        check(
            all(
                methods_b.get(p) != 5 for p in ("data/big.json", "data/large.json", "data/random.bin", "data/tiny.json")
            ),
            "blocks: big, random and tiny files must not be shared blocks",
        )

        def small_cost(raw, entries):
            """Bytes the small/ files take in a pack: their own records plus the blocks they point to."""
            total, blocks_seen = 0, {}
            for p, o, size, fl in entries:
                if not p.startswith("small/"):
                    continue
                if fl & 0x100:
                    total += 16 + struct.unpack_from("<Q", raw, o + 8)[0]
                    if struct.unpack_from("<I", raw, o + 4)[0] == 5:
                        pos = o + struct.unpack_from("<q", raw, o + 16)[0]
                        blocks_seen[pos] = 12 + struct.unpack_from("<I", raw, o + 28)[0]
                else:
                    total += size
            return total + sum(blocks_seen.values())

        raw_s = strong.read_bytes()
        cost_alone, cost_blocks = small_cost(raw_s, measure.read_pack(raw_s)), small_cost(raw_b, entries_b)
        print(f"small files: {cost_alone} bytes alone, {cost_blocks} bytes in shared blocks")
        check(
            cost_blocks < cost_alone * 0.8,
            f"blocks: the small files should take at least 20% less in shared blocks ({cost_blocks} against {cost_alone})",
        )
        check(blocks.stat().st_size < strong.stat().st_size, "blocks: the pack is not smaller than without blocks")
        check("shared blocks for" in log_blocks, "blocks: the export log does not name the shared blocks")
        lines_b = read(blocks)
        check(lines_b == reference, f"blocks: files differ from the plain pack: {set(lines_b) ^ set(reference)}")
        enc_blocks, _ = export("enc_blocks", {**enc_edits, **blocks_edits}, key=True)
        check(
            enc_blocks.stat().st_size < enc_comp.stat().st_size,
            "blocks: an encrypted pack with blocks is not smaller than one with compression only",
        )
        lines_eb = read(enc_blocks)
        check(lines_eb == reference, f"enc_blocks: encrypted pack reads differently: {set(lines_eb) ^ set(reference)}")
        # Encrypted data must not be recognisable: a block of text that is stored encrypted holds none of its words.
        check(b"pickup" not in enc_blocks.read_bytes(), "enc_blocks: readable text found in an encrypted pack")
        # A damaged reference or block must be refused with a message, never crash or serve wrong bytes.
        member = next(p for p in sorted(shared) if p.endswith(".json"))
        o_member = next(o for p, o, _s, fl in entries_b if p == member)
        for what, mutate in (
            ("distance", lambda b: struct.pack_into("<q", b, o_member + 16, 1 << 40)),
            ("block size", lambda b: struct.pack_into("<I", b, o_member + 24, 0x7FFFFFFF)),
            ("start", lambda b: struct.pack_into("<I", b, o_member + 32, 0x7FFFFFFF)),
            (
                "block data",
                lambda b: b.__setitem__(
                    slice(
                        o_member + struct.unpack_from("<q", b, o_member + 16)[0] + 12 + 20,
                        o_member + struct.unpack_from("<q", b, o_member + 16)[0] + 12 + 28,
                    ),
                    b"\xff" * 8,
                ),
            ),
        ):
            broken_b = bytearray(raw_b)
            mutate(broken_b)
            bad = work / f"blocks_bad_{what.replace(' ', '_')}.pck"
            bad.write_bytes(bytes(broken_b))
            r = run(
                [
                    editor,
                    "--headless",
                    "--path",
                    work / "home",
                    "--script",
                    HERE / "tests" / "check_compress.gd",
                    "--",
                    bad,
                ],
                env=env,
            )
            out = r.stdout + r.stderr
            check(
                "Can't open pack-referenced file" in out
                and "shared block" in out
                or what == "block data"
                and "Can't" in out,
                f"blocks: a damaged {what} should give a clear message: {out[-400:]}",
            )
            check(r.returncode in (0, 1), f"blocks: a damaged {what} crashed the engine (exit {r.returncode})")
        # A patch that replaces one small file of a pack with blocks.
        item = project / "small" / "item_3.json"
        original_item = item.read_text()
        item.write_text(original_item.replace("item_3", "changed_3"))
        patch_b, _ = export("patch_b", blocks_edits, patch_base=blocks)
        lines_pb = read(blocks, patch_b)
        changed_b = [line for line in lines_pb if line.startswith("FILE:res://small/item_3.json")]
        check(
            bool(changed_b)
            and changed_b[0] != next(line for line in reference if line.startswith("FILE:res://small/item_3.json")),
            "blocks: the patch does not replace the small file",
        )
        check(
            [line for line in lines_pb if "small/item_3.json" not in line and line.startswith(("FILE:", "SEEK:"))]
            == [line for line in reference if "small/item_3.json" not in line and line.startswith(("FILE:", "SEEK:"))],
            "blocks: a patch changed small files it should not touch",
        )
        check(
            patch_b.stat().st_size < blocks.stat().st_size / 4,
            f"blocks: a patch with one small file should be small (got {patch_b.stat().st_size})",
        )
        item.write_text(original_item)

        # 7. Patch and DLC packs on top of packs with shared blocks: new small files, a changed one and a removed one, plain
        # and encrypted, with a base from before method 5 (strong) and a base with blocks; every combination must read
        # exactly like the same packs made without compression.
        enc_old, _ = export(
            "enc_old", enc_edits, key=True
        )  # Before the files change: the base of the encrypted patches.
        extra = project / "small"
        added = []
        for i in range(25):
            f = extra / f"dlc_{i}.json"
            f.write_text(f'{{"dlc": {i}, "name": "bonus_{i}", "tags": ["dlc", "extra", "tier_{i % 4}"]}}\n' * 4)
            added.append(f)
        item.write_text(original_item.replace("item_5", "patched_5"))
        removed = project / "small" / "item_7.json"
        removed_text = removed.read_text()
        removed.unlink()
        later = time.time() + 20
        for f in [*added, item]:
            os.utime(f, (later, later))
        run([editor, "--headless", "--path", project, "--import"], env=env)

        def combos(kind, base_plain, base_old, base_blocks, edits_extra, key):
            patch_plain, _ = export(f"{kind}_patch_plain", {**edits_extra, **off}, patch_base=base_plain, key=key)
            patch_blocks, _ = export(
                f"{kind}_patch_blocks", {**edits_extra, **blocks_edits}, patch_base=base_blocks, key=key
            )
            patch_old, _ = export(
                f"{kind}_patch_old",
                {**edits_extra, "compress_files_level=0": "compress_files_level=2"},
                patch_base=base_old,
                key=key,
            )
            expected = read(base_plain, patch_plain)
            check(
                any("dlc_3.json" in line for line in expected),
                f"{kind}: the patch of the reference does not hold the new files",
            )
            for label, packs in (
                ("blocks base + blocks patch", (base_blocks, patch_blocks)),
                ("old base + blocks patch", (base_old, patch_blocks)),
                ("blocks base + plain patch", (base_blocks, patch_plain)),
                ("blocks base + method 1-4 patch", (base_blocks, patch_old)),
            ):
                lines = read(*packs)
                check(
                    lines == expected,
                    f"{kind} {label}: reads differently from the plain packs: {set(lines) ^ set(expected)}",
                )
            if not key:
                raw_p = patch_blocks.read_bytes()
                shared_in_patch = [
                    p
                    for p, o, _s, fl in measure.read_pack(raw_p)
                    if fl & 0x100 and struct.unpack_from("<I", raw_p, o + 4)[0] == 5
                ]
                check(
                    len(shared_in_patch) >= 20,
                    f"{kind}: the patch should group its 25 new small files (got {len(shared_in_patch)})",
                )
            return patch_blocks

        combos("plain", plain, strong, blocks, {}, False)
        combos("enc", enc_plain, enc_old, enc_blocks, enc_edits, True)
        for f in added:
            f.unlink()
        item.write_text(original_item)
        removed.write_text(removed_text)
        if os.environ.get("KEEP_WORK"):  # For debugging a failure.
            shutil.copytree(work, os.environ["KEEP_WORK"], dirs_exist_ok=True)

        print(
            f"\nSizes: plain {plain.stat().st_size}, fast {fast.stat().st_size}, strong {strong.stat().st_size}, blocks {blocks.stat().st_size}"
        )

    if failures:
        print("\nFAILED:")
        for f in failures:
            print("  " + f)
        sys.exit(1)
    print("\nOK: Compress Files behaves as expected (format, levels, cache, encryption, patch, seeks, textures).")


if __name__ == "__main__":
    main()
