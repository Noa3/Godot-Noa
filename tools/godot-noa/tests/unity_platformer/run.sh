#!/usr/bin/env bash
# Compiling the scripts of an imported Unity project asks first in the editor; these headless tests allow it.
export GODOTN_UNITY_BUILD=1
# Imports the Unity project in UnityProject/ into a Godot project, builds its scripts and plays the level headless.
# Needs a mono editor build (module_mono_enabled, module_unity_import_enabled, module_unity_api_enabled,
# module_godot_physics_2d_enabled, module_tilemap_enabled) and a .NET 10 SDK; see ../unity_animator_cs/README.md for the
# nuget.config with the local GodotSharp packages (NUGET_CONFIG=path).
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
GODOT="${GODOT:-$HERE/../../../../bin/godot.linuxbsd.editor.x86_64.mono}"
OUT="${OUT:-/tmp/unity_platformer}"
COMPAT="$HERE/../../../../unity_compat"
rm -rf "$OUT"; mkdir -p "$OUT/addons/unity_compat"
cp -r "$HERE/UnityProject/Assets" "$OUT/Assets"
cp "$COMPAT"/UnityEngine.Core/*.cs "$COMPAT"/UnityEngine.Godot/*.cs "$OUT/addons/unity_compat/"
cp "$HERE/Playthrough.cs" "$OUT/"
python3 - "$OUT" <<'PY'
import sys, struct, zlib, wave
out = sys.argv[1]
def chunk(t, d): return struct.pack(">I", len(d)) + t + d + struct.pack(">I", zlib.crc32(t + d) & 0xffffffff)
raw = b"".join(b"\x00" + b"\xff\xd0\x00\xff" * 4 + b"\x20\xa0\xff\xff" * 4 for _ in range(4))
open(out + "/Assets/Art/coin.png", "wb").write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", 8, 4, 8, 6, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw)) + chunk(b"IEND", b""))
w = wave.open(out + "/Assets/Audio/pickup.wav", "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(8000); w.writeframes(b"\x00\x10" * 4000); w.close()
PY
[ -n "${NUGET_CONFIG:-}" ] && cp "$NUGET_CONFIG" "$OUT/nuget.config"
cat > "$OUT/project.godot" <<'P'
config_version=5
[application]
config/name="Platformer"
run/main_scene="res://Assets/Scenes/Menu.unity"
[autoload]
UnityBootstrap="*res://addons/unity_compat/UnityBootstrap.cs"
Playthrough="*res://Playthrough.cs"
[dotnet]
project/assembly_name="Platformer"
[unity_import]
source_unity_version="2022.3.10f1"
build_scenes=PackedStringArray("res://Assets/Scenes/Menu.unity", "res://Assets/Scenes/Level.unity")
[display]
window/size/viewport_width=1152
window/size/viewport_height=648
[physics]
2d/physics_engine="GodotPhysics2D"
common/physics_ticks_per_second=60
P
cat > "$OUT/Platformer.csproj" <<'P'
<Project Sdk="Godot.NET.Sdk/4.9.0-dev">
  <PropertyGroup>
    <AllowUnsafeBlocks>true</AllowUnsafeBlocks>
    <TargetFramework>net10.0</TargetFramework>
    <EnableDynamicLoading>true</EnableDynamicLoading>
    <ImplicitUsings>disable</ImplicitUsings>
    <Nullable>disable</Nullable>
    <GenerateAssemblyInfo>false</GenerateAssemblyInfo>
  </PropertyGroup>
  <Import Project="unity_excluded_scripts.props" Condition="Exists('unity_excluded_scripts.props')" />
</Project>
P
cd "$OUT"
python3 "$HERE/../../unity_build_scripts.py" "$OUT"
grep -A3 "were disabled" unity_import_report.md || true
"$GODOT" --headless --path "$OUT" --import >/tmp/platformer_import.log 2>&1 || true
timeout 300 "$GODOT" --headless --path "$OUT" --fixed-fps 60 2>&1 | grep -vE "^$|WARNING: Falling back|physics_server"
