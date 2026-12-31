#!/usr/bin/env bash
# Makes the C# packages that ship with a GodotN editor usable by `dotnet build`, Rider and VS Code without
# opening a project by hand: starts the editor headless in a temporary C# project, which unpacks the bundled
# packages into NuGet's global packages folder and into editor_data/mono/nuget_fallback.
# Usage: prepare_nuget.sh <path to the GodotN mono editor binary>
set -euo pipefail

editor="${1:-}"
if [[ -z "$editor" || ! -x "$editor" ]]; then
	echo "Usage: $0 <path to the GodotN mono editor binary>" >&2
	exit 2
fi

project="$(mktemp -d)"
trap 'rm -rf "$project"' EXIT

cat >"$project/project.godot" <<'PROJECT'
config_version=5

[application]
config/name="prepare_nuget"
config/features=PackedStringArray("4.9", "C#")
PROJECT

# A minimal C# project, so that the editor starts the C# plugin.
cat >"$project/prepare_nuget.csproj" <<'CSPROJ'
<Project Sdk="Godot.NET.Sdk/4.9.0-dev">
  <PropertyGroup>
    <TargetFramework>net10.0</TargetFramework>
    <EnableDynamicLoading>true</EnableDynamicLoading>
  </PropertyGroup>
</Project>
CSPROJ

"$editor" --headless --editor --quit --path "$project" >/dev/null 2>&1 || true

# A self-contained editor (a "_sc_" or "._sc_" file next to it) keeps its data in editor_data/.
editor_dir="$(dirname "$editor")"
if [[ -e "$editor_dir/_sc_" || -e "$editor_dir/._sc_" ]]; then
	fallback_dir="$editor_dir/editor_data/mono/nuget_fallback"
else
	fallback_dir="${XDG_DATA_HOME:-$HOME/.local/share}/godot/mono/nuget_fallback"
fi
global_dir="${NUGET_PACKAGES:-$HOME/.nuget/packages}"
for dir in "$global_dir/godot.net.sdk" "$fallback_dir/godot.net.sdk"; do
	if [[ -d "$dir" ]]; then
		echo "Found: $dir ($(ls "$dir" | tr '\n' ' '))"
		found=1
	fi
done
if [[ -z "${found:-}" ]]; then
	echo "The packages were not unpacked. Open any C# project once with this editor." >&2
	exit 1
fi
