#!/usr/bin/env bash
# Compiling the scripts of an imported Unity project asks first in the editor; these headless tests allow it.
export GODOTN_UNITY_BUILD=1
# Imports a Unity folder like a user does (no manual script): the mono editor copies it, creates the Godot project and
# on the first import compiles the C# scripts in the background (headless: blocking), then the project is started.
# Usage: run.sh [--platformer | --3d | UNITY_PROJECT_DIR NAME [res://scene.unity]]
# With a scene the project is started on it for 120 frames and the log is checked (foreign projects).
# STUBS=1 with --platformer adds a script that must become a stub plus one that uses it.
# --platformer builds a Unity folder from ../unity_platformer and plays the level. Needs a .NET 10 SDK on PATH and
# NUGET_CONFIG=path to the nuget.config with the local GodotSharp packages (see ../unity_animator_cs/README.md).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
GODOT="${GODOT:-$HERE/../../../../bin/godot.linuxbsd.editor.x86_64.mono}"
WORK="${WORK:-/tmp/unity_user_path}"
rm -rf "$WORK"; mkdir -p "$WORK"
if [ "${1:-}" = "--platformer" ]; then
  NAME=Platformer
  SRC="$WORK/src/$NAME"
  mkdir -p "$SRC/ProjectSettings"
  cp -r "$HERE/../unity_platformer/UnityProject/Assets" "$SRC/Assets"
  if [ "${STUBS:-}" = "1" ]; then
    # One script that cannot compile (most of it uses an API that does not exist) and one that depends on it:
    # the first must become a stub, the second must still compile.
    cat > "$SRC/Assets/Scripts/StubTarget.cs" <<'CS'
using UnityEngine;
public class StubTarget : MonoBehaviour
{
    public static int Count;
    public int Level { get; set; }
    public float Speed;
    public int Compute(int x) { return NoSuchApi.Twice(x); }
    void Update()
    {
        NoSuchApi.A();
        NoSuchApi.B();
        NoSuchApi.C();
        NoSuchApi.D();
        NoSuchApi.E();
        NoSuchApi.F();
        NoSuchApi.G();
        NoSuchApi.H();
        NoSuchApi.I();
        NoSuchApi.J();
        NoSuchApi.K();
        NoSuchApi.L();
        NoSuchApi.M();
        NoSuchApi.N();
        NoSuchApi.O();
        NoSuchApi.P();
        NoSuchApi.Q();
        NoSuchApi.R();
        NoSuchApi.S();
        NoSuchApi.T();
        NoSuchApi.U();
        NoSuchApi.V();
        Count++;
    }
}
CS
    cat > "$SRC/Assets/Scripts/StubUser.cs" <<'CS'
using UnityEngine;
public class StubUser : MonoBehaviour
{
    void Start() { var t = new GameObject("stubhost").AddComponent<StubTarget>(); t.Level = 3; int r = t.Compute(4); Debug.Log("STUBUSER ok level=" + t.Level + " r=" + r); }
}
CS
    printf 'fileFormatVersion: 2\nguid: 5a0000000000000000000000000000a1\nMonoImporter:\n  serializedVersion: 2\n' > "$SRC/Assets/Scripts/StubTarget.cs.meta"
    printf 'fileFormatVersion: 2\nguid: 5a0000000000000000000000000000a2\nMonoImporter:\n  serializedVersion: 2\n' > "$SRC/Assets/Scripts/StubUser.cs.meta"
  fi
  python3 - "$SRC" <<'PY'
import sys, struct, zlib, wave
out = sys.argv[1]
def chunk(t, d): return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
raw = b"".join(b"\x00" + b"\xff\xd0\x00\xff" * 4 + b"\x20\xa0\xff\xff" * 4 for _ in range(4))
open(out + "/Assets/Art/coin.png", "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 8, 4, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))
w = wave.open(out + "/Assets/Audio/pickup.wav", "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(8000); w.writeframes(b"\x00\x10" * 4000); w.close()
open(out + "/ProjectSettings/ProjectVersion.txt", "w").write("m_EditorVersion: 2022.3.10f1\n")
open(out + "/ProjectSettings/EditorBuildSettings.asset", "w").write("""%YAML 1.1
%TAG !u! tag:unity3d.com,2011:
--- !u!1045 &1
EditorBuildSettings:
  m_Scenes:
  - enabled: 1
    path: Assets/Scenes/Menu.unity
  - enabled: 1
    path: Assets/Scenes/Level.unity
""")
PY
elif [ "${1:-}" = "--3d" ]; then
  NAME=Arena3D
  SRC="$WORK/src/$NAME"
  mkdir -p "$SRC/ProjectSettings"
  cp -r "$HERE/../unity_3d/UnityProject/Assets" "$SRC/Assets"
  python3 "$HERE/../unity_3d/make_scene.py" "$SRC/Assets/Scenes/Arena.unity"
  printf 'm_EditorVersion: 2022.3.10f1\n' > "$SRC/ProjectSettings/ProjectVersion.txt"
  printf '%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n--- !u!1045 &1\nEditorBuildSettings:\n  m_Scenes:\n  - enabled: 1\n    path: Assets/Scenes/Arena.unity\n' > "$SRC/ProjectSettings/EditorBuildSettings.asset"
else
  SRC="$1"; NAME="$2"
fi
DEST="$WORK/$NAME"
BEFORE="$(cd "$SRC" && find . -type f -print0 | sort -z | xargs -0 md5sum | md5sum)"
"$GODOT" --headless -s "$HERE/convert.gd" -- "$SRC" "$DEST"
[ -n "${NUGET_CONFIG:-}" ] && cp "$NUGET_CONFIG" "$DEST/nuget.config"
# The only call a user makes: opening the project (here headless, so the first import runs without a window).
( cd "$DEST" && time "$GODOT" --headless --path "$DEST" --import ) > "$WORK/import.log" 2>&1 || echo "import exit $?"
grep -E "statement disabled|SDK|could not be compiled|Unity import" "$WORK/import.log" | head -10 || true
# Nothing in the log may look like a failure on a normal first open.
for bad in "Unrecognized binary resource file" "Failed to create an autoload"; do
  if grep -q "$bad" "$WORK/import.log"; then echo "FAIL log contains: $bad"; exit 1; else echo "ok   log has no '$bad'"; fi
done
ls "$DEST"/unity_disabled_statements.json "$DEST"/unity_excluded_scripts.props
grep -A4 "Scripts that did not compile" "$DEST/unity_import_report.md" | head -8 || true
if [ "${STUBS:-}" = "1" ]; then grep -q "StubTarget" "$DEST/unity_import_report.md" && grep -qi "stub" "$DEST/unity_import_report.md" && echo "ok   StubTarget reported as stub" || { echo "FAIL StubTarget not reported as stub"; exit 1; }; fi
AFTER="$(cd "$SRC" && find . -type f -print0 | sort -z | xargs -0 md5sum | md5sum)"
[ "$BEFORE" = "$AFTER" ] && echo "ok   the original Unity folder is unchanged" || { echo "FAIL the original Unity folder changed"; exit 1; }
if [ "${1:-}" = "--platformer" ]; then
  cp "$HERE/../unity_platformer/Playthrough.cs" "$DEST/"
  # Test only: the scripted player; a user does not add this.
  python3 - "$DEST/project.godot" <<'PY'
import sys
p = sys.argv[1]; s = open(p).read()
s = s.replace('UnityBootstrap="*res://addons/unity_compat/UnityBootstrap.cs"', 'UnityBootstrap="*res://addons/unity_compat/UnityBootstrap.cs"\nPlaythrough="*res://Playthrough.cs"', 1)
open(p, "w").write(s)
PY
  # The scripted player is a new script: the project is built once more by the editor before it runs.
  ( cd "$DEST" && PATH="$PATH" dotnet build "$DEST"/*.csproj --nologo -v q 2>&1 | tail -2 ) || true
  timeout 300 "$GODOT" --headless --path "$DEST" --fixed-fps 60 2>&1 | grep -vE "^$|WARNING: Falling back|physics_server" | tail -45
elif [ -n "${3:-}" ]; then
  # What the editor's Build button does before a run.
  ( cd "$DEST" && dotnet build "$DEST"/*.csproj --nologo -v q 2>&1 | tail -2 )
  timeout 300 "$GODOT" --headless --path "$DEST" --fixed-fps 60 -s "$HERE/../unity_foreign/check_scene.gd" -- "$3" 2>&1 | grep -E "FOREIGN_CHECK|Exception|ERROR" | head -10
fi
