#!/usr/bin/env bash
# Packt eine Erweiterung aus extensions/<name>/ als <name>.zip (nur der addons-Ordner).
# Aufruf: tools/godot-noa/package_extension.sh rpgmaker_import [Zielordner]
set -euo pipefail
name="${1:?Name der Erweiterung fehlt, z. B. rpgmaker_import}"
out="${2:-.}"
root="$(cd "$(dirname "$0")/../.." && pwd)"
src="$root/extensions/$name"
[ -d "$src/addons" ] || { echo "Keine Erweiterung gefunden: $src/addons" >&2; exit 1; }
mkdir -p "$out"
out="$(cd "$out" && pwd)"
(cd "$src" && python3 -c '
import sys, zipfile, os
z = zipfile.ZipFile(sys.argv[1], "w", zipfile.ZIP_DEFLATED)
for base, _, files in os.walk("addons"):
    for f in sorted(files):
        z.write(os.path.join(base, f))
z.close()
' "$out/$name.zip")
echo "$out/$name.zip"
