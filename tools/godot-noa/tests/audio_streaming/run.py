#!/usr/bin/env python3
"""Tests audio that is streamed from disk against the same audio in memory.

Needs ffmpeg (with libmp3lame and libvorbis) and a GodotN editor build with the mp3, ogg and vorbis modules.

    python3 tools/godot-noa/tests/audio_streaming/run.py --editor bin/godot.linuxbsd.editor.x86_64

It makes a project in a temporary folder (never in the repository), imports MP3 and Ogg files twice (Load Mode "In
Memory" and "Streamed From Disk"), compares what both play bit for bit, and plays several streams in real time on
the dummy audio driver. Prints the results; exits with 1 if something failed.
"""

import argparse
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))


def run(cmd, **kwargs):
    return subprocess.run(cmd, check=True, **kwargs)


def make_audio(project):
    # A 60 s stereo test sound: a sine sweep plus a little noise on one side, so that the two channels differ and
    # a decoder mistake shows. Same seed and parameters each run.
    src = "aevalsrc='0.3*sin(2*PI*(220+t*10)*t)|0.3*sin(2*PI*(330+t*7)*t)+0.05*sin(2*PI*1234*t)':d=60:s=44100"
    for name, args in (
        ("music.mp3", ["-c:a", "libmp3lame", "-b:a", "128k"]),
        ("music.ogg", ["-c:a", "libvorbis", "-q:a", "4"]),
    ):
        run(["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", src] + args + [os.path.join(project, "mem_" + name)])
        shutil.copy(os.path.join(project, "mem_" + name), os.path.join(project, "str_" + name))
    # 20 minutes, for the memory and load time comparison.
    long_src = "aevalsrc='0.3*sin(2*PI*(220+mod(t,60)*10)*t)|0.3*sin(2*PI*(330+mod(t,45)*7)*t)':d=1200:s=44100"
    for name, args in (
        ("big.mp3", ["-c:a", "libmp3lame", "-b:a", "128k"]),
        ("big.ogg", ["-c:a", "libvorbis", "-q:a", "4"]),
    ):
        ext = name.split(".")[1]
        path = os.path.join(project, "big_mem." + ext)
        run(["ffmpeg", "-v", "error", "-y", "-f", "lavfi", "-i", long_src] + args + [path])
        shutil.copy(path, os.path.join(project, "big_str." + ext))


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--editor", required=True)
    parser.add_argument("--keep", action="store_true", help="keep the temporary project and print its path")
    args = parser.parse_args()
    editor = os.path.abspath(args.editor)

    project = tempfile.mkdtemp(prefix="godotn_audio_streaming_")
    try:
        with open(os.path.join(project, "project.godot"), "w") as f:
            f.write('config_version=5\n\n[application]\nconfig/name="audio_streaming_test"\n')
        make_audio(project)
        shutil.copy(os.path.join(HERE, "test_streaming.gd"), project)

        # First import with the defaults; this writes the .import files. Then switch the str_ and big_str files
        # to streaming and import again.
        run([editor, "--headless", "--path", project, "--import"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
        count = 0
        for name in os.listdir(project):
            if name.endswith(".import") and (name.startswith("str_") or name.startswith("big_str")):
                path = os.path.join(project, name)
                text = open(path).read()
                if "load_mode=0" not in text:
                    print(f"The import file {name} has no load_mode option; the importers did not offer it.")
                    return 1
                open(path, "w").write(text.replace("load_mode=0", "load_mode=1"))
                count += 1
        assert count == 4, count
        run([editor, "--headless", "--path", project, "--import"], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)

        imported = os.path.join(project, ".godot", "imported")
        audiodata = [n for n in os.listdir(imported) if n.endswith(".audiodata")]
        print(f"Streamed files next to the imported resources: {len(audiodata)}")
        if len(audiodata) != 4:
            print("FAIL expected 4 .audiodata files")
            return 1

        try:
            proc = subprocess.run(
                [
                    editor,
                    "--headless",
                    "--audio-driver",
                    "Dummy",
                    "--path",
                    project,
                    "--script",
                    "res://test_streaming.gd",
                ],
                stdout=subprocess.PIPE,
                stderr=subprocess.STDOUT,
                text=True,
                timeout=600,
            )
        except subprocess.TimeoutExpired as e:
            # A script error leaves the main loop running, so a hang is a failure, not a long test.
            print((e.stdout or b"").decode() if isinstance(e.stdout, bytes) else (e.stdout or ""))
            print("FAILED: the test did not finish in 10 minutes")
            return 1
        out = proc.stdout
        failed = False
        for line in out.splitlines():
            if line.startswith(("RESULT", "FAIL", "DONE")):
                print(line)
            if line.startswith("FAIL") or "ERROR" in line or "SCRIPT ERROR" in line:
                failed = True
                if not line.startswith("FAIL"):
                    print(line)
        if proc.returncode != 0 or "DONE failures=0" not in out:
            failed = True
        print("FAILED" if failed else "OK")
        return 1 if failed else 0
    finally:
        if args.keep:
            print("Project kept in", project)
        else:
            shutil.rmtree(project, ignore_errors=True)


if __name__ == "__main__":
    sys.exit(main())
