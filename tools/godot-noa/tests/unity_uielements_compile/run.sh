#!/usr/bin/env bash
# Compile check: the UnityEngine.UIElements compat layer must accept the shapes Unity code uses in member signatures
# (Focusable, TextElement, UxmlFactory/UxmlTraits, Manipulators, Background styles, ...). Never runs anything.
# Usage: run.sh   (needs dotnet and NUGET_CONFIG with the local GodotSharp packages)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../../../.." && pwd)"
OUT="${OUT:-/tmp/unity_uielements_compile}"
rm -rf "$OUT"; mkdir -p "$OUT"
cp "$HERE/Probe.cs" "$OUT/"
[ -n "${NUGET_CONFIG:-}" ] && cp "$NUGET_CONFIG" "$OUT/nuget.config"
cat > "$OUT/UiCompile.csproj" <<EOF
<Project Sdk="Godot.NET.Sdk/4.9.0-dev">
  <PropertyGroup>
    <AllowUnsafeBlocks>true</AllowUnsafeBlocks>
    <TargetFramework>net10.0</TargetFramework>
    <EnableDynamicLoading>true</EnableDynamicLoading>
    <ImplicitUsings>disable</ImplicitUsings>
    <Nullable>disable</Nullable>
    <GenerateAssemblyInfo>false</GenerateAssemblyInfo>
    <EnableDefaultCompileItems>false</EnableDefaultCompileItems>
    <NoWarn>CA2255;CS0067;CS0108;CS0114</NoWarn>
  </PropertyGroup>
  <ItemGroup>
    <Compile Include="Probe.cs" />
    <Compile Include="$ROOT/unity_compat/UnityEngine.Core/*.cs" />
    <Compile Include="$ROOT/unity_compat/UnityEngine.Godot/*.cs" />
    <Compile Include="$ROOT/unity_compat/UnityEngine.UIElements/*.cs" />
  </ItemGroup>
</Project>
EOF
cd "$OUT"
if dotnet build UiCompile.csproj --nologo -v q 2>&1 | grep -E " error "; then echo "unity_uielements_compile: FAILED"; exit 1; fi
echo "unity_uielements_compile: ALL OK"
