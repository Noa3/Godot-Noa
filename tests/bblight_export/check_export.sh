#!/bin/bash
# Checks that an export packs the BBLight mesh fields of the moving meshes that are saved in scenes (s.tscn: an L in the scene,
# g.tscn: an imported l.obj plus a box). Expected: 2 field files in the pack (the box gets none), found without any run of the game.
# Needs an editor binary of the fork with the sdf_proxies module (and the Linux export template is NOT needed, only a pack is written).
#   tests/bblight_export/check_export.sh <godot editor binary>
set -e
EDITOR=$(readlink -f "$1")
SRC=$(cd "$(dirname "$0")" && pwd)
WORK=$(mktemp -d)
trap 'rm -rf "$WORK"' EXIT
cp -r "$SRC"/. "$WORK"/
cd "$WORK"
rm -rf .godot
for mode in "with import" "straight"; do
	rm -rf .godot out.pck
	if [ "$mode" = "with import" ]; then
		"$EDITOR" --headless --path . --import > /dev/null 2>&1 || true
	fi
	"$EDITOR" --headless --path . --export-pack Linux out.pck > export.log 2>&1 || { echo "FAIL: export ended with an error ($mode)"; tail -5 export.log; exit 1; }
	count=$(strings out.pck | grep -c "bblight_fields/.*\.fld" || true)
	echo "$mode: $count field files in the pack"
	if [ "$count" != "2" ]; then
		echo "FAIL: expected 2 field files ($mode)"
		exit 1
	fi
done
echo "OK"
