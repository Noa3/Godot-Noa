#!/usr/bin/env bash
# Compiling the scripts of an imported Unity project asks first in the editor; these headless tests allow it.
export GODOTN_UNITY_BUILD=1
# The editor must never put files into an ordinary Godot project. This builds a plain project that even contains
# files with Unity extensions (.unity, .prefab, .mat, .asset, .meta), opens it in the editor (import, scan, quit)
# and compares the file list before and after. Only the editor's own cache (.godot) and the import files of the
# normal resource types may appear; nothing from the Unity module (report, statistics, .import files of Unity
# types, autoload, [unity_import] section).
# Usage: run.sh   (GODOT=path to an editor binary that has the unity_import module; the doctest build is enough)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
GODOT="${GODOT:-$HERE/../../../../bin/godot.linuxbsd.editor.x86_64}"
WORK="${WORK:-/tmp/unity_plain_project}"
rm -rf "$WORK"; mkdir -p "$WORK/proj"
P="$WORK/proj"

cat > "$P/project.godot" <<'EOF'
config_version=5

[application]

config/name="Plain"
run/main_scene="res://main.tscn"
EOF
cat > "$P/main.tscn" <<'EOF'
[gd_scene format=3]

[node name="Main" type="Node2D"]
EOF
printf 'extends Node\n' > "$P/main.gd"
# Files that only look like Unity files: a plain project must not turn them into anything.
printf '%%YAML 1.1\n%%TAG !u! tag:unity3d.com,2011:\n--- !u!1 &1\nGameObject:\n  m_Name: Fake\n' > "$P/Fake.unity"
cp "$P/Fake.unity" "$P/Fake.prefab"
printf '%%YAML 1.1\n--- !u!21 &2100000\nMaterial:\n  m_Name: Fake\n' > "$P/Fake.mat"
printf '%%YAML 1.1\n--- !u!114 &11400000\nMonoBehaviour:\n  m_Name: Fake\n' > "$P/Fake.asset"
printf 'fileFormatVersion: 2\nguid: 0123456789abcdef0123456789abcdef\n' > "$P/Fake.asset.meta"

list() { (cd "$P" && find . -path ./.godot -prune -o -type f ! -name '*.import' ! -name '*.uid' -print | sort); }
list > "$WORK/before.txt"
cp "$P/project.godot" "$WORK/project.before"

run() { "$GODOT" --headless --path "$P" "$@" > "$WORK/log.txt" 2>&1 || { cat "$WORK/log.txt"; echo "editor exited with an error"; exit 1; }; }
run --import
run --editor --quit-after 30
run --editor --quit-after 30   # A second start must not change anything either.

list > "$WORK/after.txt"
fail=0
if ! diff -u "$WORK/before.txt" "$WORK/after.txt"; then echo "FAIL: files appeared or vanished"; fail=1; fi
for f in unity_import_report.md .godot/unity_import_stats.jsonl; do
  if [ -e "$P/$f" ]; then echo "FAIL: $f was written into a plain project"; fail=1; fi
done
if find "$P" -path "$P/.godot" -prune -o \( -name 'Fake.*.import' -o -name 'Fake.import' \) -print | grep -q .; then
  echo "FAIL: a Unity file type was imported"; find "$P" -name 'Fake*.import'; fail=1
fi
if grep -qi 'unity\|UnityBootstrap\|\[autoload\]' "$P/project.godot"; then
  echo "FAIL: project.godot mentions Unity or has an autoload"; cat "$P/project.godot"; fail=1
fi
if grep -qi 'unity' "$WORK/log.txt"; then echo "note: the log mentions Unity:"; grep -i unity "$WORK/log.txt" | head -5; fi
if [ $fail -ne 0 ]; then exit 1; fi
echo "plain project: nothing added ($(wc -l < "$WORK/after.txt") files)"

# A project converted from Unity does get its report, and opening it again does not rewrite the file.
U="$WORK/unity"; D="$WORK/converted"
mkdir -p "$U/Assets" "$U/ProjectSettings"
printf 'm_EditorVersion: 2022.3.10f1\n' > "$U/ProjectSettings/ProjectVersion.txt"
cat > "$U/Assets/Level.unity" <<'EOF'
%YAML 1.1
%TAG !u! tag:unity3d.com,2011:
--- !u!1 &10
GameObject:
  m_Component:
  - component: {fileID: 11}
  - component: {fileID: 12}
  m_Layer: 0
  m_Name: Thing
--- !u!4 &11
Transform:
  m_GameObject: {fileID: 10}
  m_LocalRotation: {x: 0, y: 0, z: 0, w: 1}
  m_LocalPosition: {x: 0, y: 0, z: 0}
  m_LocalScale: {x: 1, y: 1, z: 1}
  m_Father: {fileID: 0}
  m_Children: []
--- !u!320 &12
PlayableDirector:
  m_GameObject: {fileID: 10}
EOF
printf 'fileFormatVersion: 2\nguid: 0123456789abcdef0123456789abcde0\nDefaultImporter:\n  userData:\n' > "$U/Assets/Level.unity.meta"
"$GODOT" --headless -s "$HERE/../unity_user_path/convert.gd" -- "$U" "$D" > "$WORK/convert.txt" 2>&1 || { cat "$WORK/convert.txt"; exit 1; }
P="$D"
"$GODOT" --headless --path "$D" --import > "$WORK/log2.txt" 2>&1 || { cat "$WORK/log2.txt"; exit 1; }
if [ ! -s "$D/unity_import_report.md" ]; then echo "FAIL: the converted project has no report"; exit 1; fi
cp -p "$D/unity_import_report.md" "$WORK/report.first"
sleep 1.2
"$GODOT" --headless --path "$D" --editor --quit-after 30 > "$WORK/log3.txt" 2>&1 || { cat "$WORK/log3.txt"; exit 1; }
if [ "$D/unity_import_report.md" -nt "$WORK/report.first" ]; then echo "FAIL: the report was rewritten although nothing changed"; exit 1; fi
cmp "$D/unity_import_report.md" "$WORK/report.first"
echo "unity_plain_project: ALL OK"
