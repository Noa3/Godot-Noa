#!/usr/bin/env python3
"""Godot-Noa: end-to-end test of the Content Packs module (loading parts of a game by address, from packs).

Exports tests/content_packs_project with the given editor binary (headless, no export templates needed): one
remote group, one local group, one bundled group. A small HTTP server (with Range support and faults on demand)
serves the remote pack. The engine itself, started as a game from the exported main pack, then loads by address.

  python3 tools/godot-noa/test_content_packs.py --editor bin/godot.linuxbsd.editor.x86_64

Checks: what is in the main pack and what is not, download, resume after a cut connection, hash check of a changed
pack (remote and local), signature check of a changed catalog, a live update (new catalog, only the changed pack is
loaded, the switch happens after everything is checked, stale packs are deleted), offline use from the cache, and
that scripts in a pack are refused by default.
"""

import argparse
import json
import os
import random
import re
import shutil
import socket
import struct
import subprocess
import sys
import tempfile
import threading
import time
import zlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

# The export log is searched for English lines, so the editor must not pick up the language of the machine.
os.environ.update(LC_ALL="C", LANG="C", LANGUAGE="en")

HERE = Path(__file__).resolve().parent
PROJECT = HERE / "tests" / "content_packs_project"
DRIVER = HERE / "tests" / "check_content.gd"


class State:
    root: Path | None = None
    cut_after = 0  # Cut the connection after this many bytes (once per pack file).
    cut_done: set[str] = set()
    tamper = False
    down = False
    log: list[tuple[str, str | None]] = []


def make_handler(state):
    class Handler(BaseHTTPRequestHandler):
        protocol_version = "HTTP/1.1"

        def log_message(self, *a):
            pass

        def do_GET(self):
            rng = self.headers.get("Range")
            state.log.append((self.path, rng))
            if state.down:
                self.send_response(503)
                self.send_header("Content-Length", "0")
                self.end_headers()
                return
            f = Path(state.root) / self.path.lstrip("/")
            if not f.is_file():
                self.send_response(404)
                self.send_header("Content-Length", "0")
                self.end_headers()
                return
            data = f.read_bytes()
            if state.tamper and f.suffix == ".pck":
                data = data[:5000] + bytes([data[5000] ^ 0xFF]) + data[5001:]
            start = 0
            code = 200
            if rng and rng.startswith("bytes="):
                start = int(rng[6:].split("-")[0])
                if start >= len(data):
                    self.send_response(416)
                    self.send_header("Content-Range", f"bytes */{len(data)}")
                    self.send_header("Content-Length", "0")
                    self.end_headers()
                    return
                code = 206
            body = data[start:]
            self.send_response(code)
            if code == 206:
                self.send_header("Content-Range", f"bytes {start}-{len(data) - 1}/{len(data)}")
            self.send_header("Content-Length", str(len(body)))
            self.send_header("Connection", "close")
            self.end_headers()
            if state.cut_after and f.suffix == ".pck" and f.name not in state.cut_done:
                state.cut_done.add(f.name)
                self.wfile.write(body[: state.cut_after])
                self.wfile.flush()
                self.close_connection = True
                return
            try:
                self.wfile.write(body)
            except OSError:
                pass
            self.close_connection = True

    return Handler


def png(path, w, h, seed):
    r = random.Random(seed)
    raw = b"".join(b"\x00" + bytes(r.getrandbits(8) for _ in range(w * 3)) for _ in range(h))

    def chunk(t, d):
        c = struct.pack(">I", len(d)) + t + d
        return c + struct.pack(">I", zlib.crc32(t + d) & 0xFFFFFFFF)

    Path(path).write_bytes(
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
        + chunk(b"IDAT", zlib.compress(raw, 1))
        + chunk(b"IEND", b"")
    )


def run(cmd, env=None, timeout=300):
    print("+", " ".join(str(c) for c in cmd), flush=True)
    try:
        return subprocess.run([str(c) for c in cmd], text=True, capture_output=True, env=env, timeout=timeout)
    except subprocess.TimeoutExpired as e:
        sys.exit(f"Timed out: {' '.join(str(c) for c in cmd)}\n{(e.stdout or '')[-1500:]}")


def test_unity_addressables(editor, check):
    """A fake Unity project with an Addressables setup becomes content groups."""
    with tempfile.TemporaryDirectory(prefix="godot-noa-unity-") as tmp:
        work = Path(tmp)
        proj = work / "unity"
        (proj / "Assets" / "AddressableAssetsData" / "AssetGroups" / "Schemas").mkdir(parents=True)
        (proj / "project.godot").write_text('config_version=5\n\n[application]\nconfig/name="UnityAddr"\n')
        guids = {}

        def asset(rel, guid, text="x\n"):
            f = proj / rel
            f.parent.mkdir(parents=True, exist_ok=True)
            f.write_text(text)
            Path(str(f) + ".meta").write_text(f"fileFormatVersion: 2\nguid: {guid}\n")
            guids[rel] = guid

        asset("Assets/Levels/level1.prefab", "a" * 32)
        asset("Assets/Levels/level2.prefab", "b" * 32)
        asset("Assets/Hero/hero.prefab", "c" * 32)
        asset("Assets/Dlc/extra.prefab", "d" * 32)
        asset("Assets/Old/skipped.prefab", "e" * 32)
        data = proj / "Assets" / "AddressableAssetsData"
        (data / "AddressableAssetSettings.asset").write_text(
            "MonoBehaviour:\n  m_ProfileEntryNames:\n"
            "  - m_Id: loc1\n    m_Name: Local.LoadPath\n    m_InlineUsage: 0\n"
            "  - m_Id: rem1\n    m_Name: Remote.LoadPath\n    m_InlineUsage: 0\n"
        )

        def schema(name, guid, load_id, include=1):
            asset(
                f"Assets/AddressableAssetsData/AssetGroups/Schemas/{name}.asset",
                guid,
                f"MonoBehaviour:\n  m_IncludeInBuild: {include}\n  m_LoadPath:\n    m_Id: {load_id}\n",
            )

        schema("Local_Schema", "1" * 32, "loc1")
        schema("Remote_Schema", "2" * 32, "rem1")
        schema("Skip_Schema", "3" * 32, "loc1", include=0)

        def group(file, name, schema_guid, entries):
            body = f"MonoBehaviour:\n  m_GroupName: {name}\n  m_SerializeEntries:\n"
            for guid, address, labels in entries:
                body += f"  - m_GUID: {guid}\n    m_Address: {address}\n    m_ReadOnly: 0\n"
                if labels:
                    body += "    m_SerializedLabels:\n" + "".join(f"    - {x}\n" for x in labels)
                else:
                    body += "    m_SerializedLabels: []\n"
                body += "    FlaggedDuringContentUpdateRestriction: 0\n"
            body += (
                "  m_ReadOnly: 0\n  m_SchemaSet:\n    m_Schemas:\n"
                f"    - {{fileID: 11400000, guid: {schema_guid}, type: 2}}\n"
            )
            (data / "AssetGroups" / file).write_text(body)

        group(
            "Default Local Group.asset",
            "Default Local Group (Default)",
            "1" * 32,
            [
                ("c" * 32, "hero", []),
                ("d" * 32, "Assets/Dlc/extra.prefab", ["dlc", "seasonal"]),
                ("f" * 32, "Assets/Gone/missing.prefab", []),
            ],
        )
        group(
            "Remote Levels.asset",
            "Remote Levels",
            "2" * 32,
            [("a" * 32, "Assets/Levels/level1.prefab", []), ("b" * 32, "lvl2", [])],
        )
        group("Skipped Group.asset", "Skipped Group", "3" * 32, [("e" * 32, "old", [])])

        env = dict(os.environ, HOME=str(work / "home"), XDG_DATA_HOME=str(work / "data"))
        r = run(
            [
                editor,
                "--headless",
                "--editor",
                "--path",
                proj,
                "--script",
                HERE / "tests" / "check_unity_addressables.gd",
            ],
            env=env,
        )
        text = r.stdout + r.stderr
        results = re.findall(r"^RESULT: (\S+) (ok|FAIL) ?(.*)$", text, re.M)
        for name, status, detail in results:
            check(status == "ok", f"unity addressables: {name} {detail if status == 'FAIL' else ''}")
        check("DONE failed=0" in text, "unity addressables: finished without failures")
        if "DONE" not in text:
            sys.stdout.write(text[-3000:])


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--editor", required=True)
    args = ap.parse_args()
    editor = Path(args.editor).resolve()
    failures = []

    def check(cond, message):
        print(("ok   " if cond else "FAIL ") + message)
        if not cond:
            failures.append(message)

    with tempfile.TemporaryDirectory(prefix="godot-noa-content-") as tmp:
        work = Path(tmp)
        s = socket.socket()
        s.bind(("127.0.0.1", 0))
        port = s.getsockname()[1]
        s.close()
        home = work / "home"
        data = work / "data"
        home.mkdir()
        data.mkdir()
        env = dict(os.environ, HOME=str(home), XDG_DATA_HOME=str(data), XDG_CACHE_HOME=str(work / "cache"))
        user_dir = data / "godot" / "app_userdata" / "ContentPacksTest"
        cache_dir = user_dir / "content_packs"

        project = work / "project"
        shutil.copytree(PROJECT, project)
        preset = project / "export_presets.cfg"
        preset.write_text(preset.read_text().replace("@PORT@", str(port)))

        def export(out_name):
            run([editor, "--headless", "--path", project, "--import"], env=env)
            out = work / out_name
            out.mkdir()
            r = run([editor, "--headless", "--path", project, "--export-pack", "Linux", out / "game.pck"], env=env)
            return out, r.stdout + r.stderr

        out1, log1 = export("v1")
        if not (out1 / "game.pck").exists():
            sys.stdout.write(log1[-3000:])
            sys.exit("Export v1 failed.")
        server_dir1 = out1 / "game.content-server"
        content_dir1 = out1 / "content"
        check(server_dir1.is_dir() and any(server_dir1.glob("levels-*.pck")), "export: remote pack written")
        check(content_dir1.is_dir() and any(content_dir1.glob("bonus-*.pck")), "export: local pack written")
        check(
            (server_dir1 / "catalog.json.sig").exists() and (content_dir1 / "catalog.json.sig").exists(),
            "export: catalog signed",
        )
        check((out1 / "game.content-report.txt").exists(), "export: report written")
        catalog1 = json.loads((server_dir1 / "catalog.json").read_text())
        names = {g["name"]: g for g in catalog1["groups"]}
        check(
            set(names) == {"levels", "bonus", "ui"}
            and names["levels"]["delivery"] == 2
            and names["bonus"]["delivery"] == 1,
            "catalog: groups and delivery",
        )
        check(
            names["levels"]["size"] == next(server_dir1.glob("levels-*.pck")).stat().st_size,
            "catalog: size matches the pack",
        )
        check(
            "art/shared.png" not in [e["address"] for e in catalog1["entries"]], "catalog: dependencies get no address"
        )
        check(len(log1) < 0 or "Warning" not in (out1 / "game.content-report.txt").read_text(), "report: no warnings")

        # Version 2 of the content: tex1 is smaller, level2 is gone, level3 is new.
        time.sleep(1.2)
        png(project / "art" / "tex1.png", 300, 300, 11)
        (project / "levels" / "level2.tscn").unlink()
        shutil.copy(project / "levels" / "level1.tscn", project / "levels" / "level3.tscn")
        out2, log2 = export("v2")
        server_dir2 = out2 / "game.content-server"
        check(any(server_dir2.glob("levels-*.pck")), "export v2: remote pack written")

        state = State()
        state.root = server_dir1
        server = ThreadingHTTPServer(("127.0.0.1", port), make_handler(state))
        threading.Thread(target=server.serve_forever, daemon=True).start()

        def game(scenario, *extra, content_dir=content_dir1, pack=None, extra_env=None):
            e = dict(env, GODOT_NOA_CONTENT_DIR=str(content_dir), **(extra_env or {}))
            r = run(
                [
                    editor,
                    "--headless",
                    "--main-pack",
                    pack or (out1 / "game.pck"),
                    "--script",
                    DRIVER,
                    "--",
                    scenario,
                    *extra,
                ],
                env=e,
            )
            text = r.stdout + r.stderr
            results = re.findall(r"^RESULT: (\S+) (ok|FAIL) ?(.*)$", text, re.M)
            for name, status, detail in results:
                check(status == "ok", f"{scenario}: {name} {detail if status == 'FAIL' else ''}")
            check("DONE failed=0" in text, f"{scenario}: finished without failures")
            if "DONE" not in text:
                sys.stdout.write(text[-3000:])
            return text

        def reset_cache():
            shutil.rmtree(user_dir, ignore_errors=True)
            state.log.clear()
            state.cut_done.clear()

        # 1. The basic walk.
        reset_cache()
        game("basic")
        pack_gets = [p for p, _ in state.log if p.endswith(".pck")]
        check(len(pack_gets) == 1, f"basic: the pack was fetched once ({len(pack_gets)})")

        # 2. A cut connection: the download goes on where it stopped.
        reset_cache()
        state.cut_after = 150000
        game("download")
        ranges = [r for p, r in state.log if p.endswith(".pck") and r]
        check(len(ranges) >= 1 and ranges[0] != "bytes=0-", f"resume: second request used a Range ({ranges})")
        state.cut_after = 0

        # 3. A changed pack on the server is not used.
        reset_cache()
        state.tamper = True
        game("expect_fail")
        check(not any(cache_dir.glob("levels-*.pck")), "tamper: the bad pack was deleted")
        state.tamper = False

        # 4. A changed catalog on the server is not used.
        reset_cache()
        bad_root = work / "bad_server"
        shutil.copytree(server_dir1, bad_root)
        (bad_root / "catalog.json").write_text((bad_root / "catalog.json").read_text() + " ")
        state.root = bad_root
        game("check_bad")
        state.root = server_dir1

        # 5. A changed local pack is not used.
        reset_cache()
        bad_content = work / "bad_content"
        shutil.copytree(content_dir1, bad_content)
        pck = next(bad_content.glob("bonus-*.pck"))
        raw = bytearray(pck.read_bytes())
        raw[3000] ^= 0xFF
        pck.write_bytes(bytes(raw))
        game("local_tamper", content_dir=bad_content)

        # 6. Live update: the game has version 1, the server has version 2.
        reset_cache()
        state.root = server_dir1
        game("load_v", "v1")
        old_packs = list(cache_dir.glob("levels-*.pck"))
        check(len(old_packs) == 1, "update: version 1 pack is in the cache")
        state.root = server_dir2
        state.log.clear()
        game("update")
        new_packs = list(cache_dir.glob("levels-*.pck"))
        check(
            len(new_packs) == 1 and new_packs[0].name != old_packs[0].name,
            "update: only the new pack is left in the cache",
        )
        # 7. Offline with the cache: the new catalog and pack are used without the server.
        state.down = True
        state.log.clear()
        text = game("load_v", "v2")
        check("downloaded update" in text, "update: the game starts with the downloaded catalog")
        check(not any(p.endswith(".pck") for p, _ in state.log), "offline: no pack was fetched")
        game("offline")
        state.down = False

        # 7b. The ready-made download screen: fresh game (version 1 server), then an update to version 2.
        reset_cache()
        state.root = server_dir1
        game("screen", "")
        state.root = server_dir2
        game("screen_update", "")
        check(len(list(cache_dir.glob("levels-*.pck"))) == 1, "screen: the old pack was removed after the update")

        # 7c. Running from the project (editor "Play"): addresses work without an export.
        r = run([editor, "--headless", "--path", project, "--script", DRIVER, "--", "direct"], env=env)
        text = r.stdout + r.stderr
        check("DONE failed=0" in text, "direct: addresses work when the game runs from the project")
        if "DONE failed=0" not in text:
            sys.stdout.write(text[-2000:])

        # 7d. Keys: a main key and a backup key are made, and the backup key can take over (and withdraw the main one).
        keys = sorted(k.name for k in data.rglob("signing_key*.pem"))
        check(keys == ["signing_key.pem", "signing_key_backup.pem"], f"keys: main and backup key were made ({keys})")
        report1 = (out1 / "game.content-report.txt").read_text()
        check("Backup key" in report1 and "New signing keys" in report1, "keys: the report names both keys and warns")
        fps = re.findall(r"fingerprint ([0-9a-f]{16})", report1)
        check(len(fps) == 2 and fps[0] != fps[1], f"keys: two fingerprints in the report ({fps})")
        base_cfg = preset.read_text()

        def set_options(**kv):
            lines = "".join(f"godot_noa/content_packs/{k}={v}\n" for k, v in kv.items())
            preset.write_text(base_cfg + lines)

        # Signed with the backup key: a game that shipped with both keys accepts it.
        time.sleep(1.2)
        set_options(sign_with=1)
        out_b, _ = export("v2b")
        reset_cache()
        state.root = server_dir1
        game("load_v", "v1")
        state.root = out_b / "game.content-server"
        game("key_update")
        # Signed with the backup key, withdrawing the main key.
        time.sleep(1.2)
        set_options(sign_with=1, withdrawn_keys=f'"{fps[0]}"')
        out_c, _ = export("v2c")
        reset_cache()
        state.root = server_dir1
        game("load_v", "v1")
        state.root = out_c / "game.content-server"
        game("key_update")
        check((cache_dir / "revoked_keys.json").exists(), "keys: the withdrawn key is remembered")
        # A newer catalog signed with the withdrawn main key is refused now.
        time.sleep(1.2)
        set_options(sign_with=0)
        out_d, _ = export("v2d")
        state.root = out_d / "game.content-server"
        game("check_bad")
        # Signing with a key that is also withdrawn is refused at export time.
        set_options(sign_with=0, withdrawn_keys=f'"{fps[0]}"')
        out_e = work / "v2e"
        out_e.mkdir()
        r = run([editor, "--headless", "--path", project, "--export-pack", "Linux", out_e / "game.pck"], env=env)
        check("withdrawn keys" in r.stdout + r.stderr, "keys: signing with a withdrawn key is refused")
        preset.write_text(base_cfg)
        state.root = server_dir1

        # 7e. Background download: the "system" (this script) does the download while the game is closed.
        fake = work / "fake_system"
        bg_env = {"GODOT_NOA_CONTENT_FAKE_BACKGROUND": str(fake)}

        def system_finishes(source, tamper=False):
            """Plays the part of the system's download manager for every request in the queue."""
            done = 0
            for req in sorted((fake / "queue").glob("*.json")):
                if (fake / "queue" / (req.stem + ".cancel")).exists() or (
                    fake / "queue" / (req.stem + ".status")
                ).exists():
                    continue
                info = json.loads(req.read_text())
                (fake / "files").mkdir(parents=True, exist_ok=True)
                data = bytearray((Path(source) / info["file"]).read_bytes())
                if tamper:
                    data[3000] ^= 0xFF
                (fake / "files" / info["file"]).write_bytes(bytes(data))
                (fake / "queue" / (req.stem + ".status")).write_text("successful")
                done += 1
            return done

        state.root = server_dir1
        reset_cache()
        shutil.rmtree(fake, ignore_errors=True)
        game("bg_start", extra_env=bg_env)
        check(system_finishes(server_dir1) == 1, "background: the system got one request")
        state.log.clear()
        game("bg_use", extra_env=bg_env)
        check(not any(p.endswith(".pck") for p, _ in state.log), "background: the pack was not fetched by the game")

        # A pack that the system loaded but that was changed on the way is not used; the game loads it itself.
        reset_cache()
        shutil.rmtree(fake, ignore_errors=True)
        game("bg_start", extra_env=bg_env)
        system_finishes(server_dir1, tamper=True)
        state.log.clear()
        game("bg_use", extra_env=bg_env)
        check(
            any(p.endswith(".pck") for p, _ in state.log),
            "background: a bad file from the system was replaced by a download",
        )

        # Canceling.
        reset_cache()
        shutil.rmtree(fake, ignore_errors=True)
        game("bg_start", extra_env=bg_env)
        game("bg_cancel", extra_env=bg_env)
        check(len(list((fake / "queue").glob("*.cancel"))) == 1, "background: the request was canceled")
        state.log.clear()

        # 8. Scripts are not allowed in a pack by default.
        (project / "levels" / "helper.gd").write_text("extends Node\n")
        out3 = work / "v3"
        out3.mkdir()
        run([editor, "--headless", "--path", project, "--import"], env=env)
        r = run([editor, "--headless", "--path", project, "--export-pack", "Linux", out3 / "game.pck"], env=env)
        text = r.stdout + r.stderr
        check("is code" in text and not (out3 / "game.content-server").exists(), "scripts: refused by default")
        server.shutdown()

    test_unity_addressables(editor, check)

    if failures:
        print(f"\n{len(failures)} check(s) failed.")
        sys.exit(1)
    print("\nAll checks passed.")


if __name__ == "__main__":
    main()
