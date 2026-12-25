#!/usr/bin/env bash
# Godot-Noa: holt die neuesten Änderungen von godotengine/godot und merged sie in master.
# Aufruf: tools/godot-noa/sync_upstream.sh [upstream-branch]   (Standard: master)
set -euo pipefail

UPSTREAM_URL="https://github.com/godotengine/godot.git"
BRANCH="${1:-master}"

git remote get-url upstream >/dev/null 2>&1 || git remote add upstream "$UPSTREAM_URL"
git fetch upstream "$BRANCH"

TARGET="${TARGET_BRANCH:-master}"
git checkout "$TARGET"
git merge --no-ff -m "Merge upstream godotengine/godot $BRANCH" "upstream/$BRANCH"

echo "Fertig. Bei Konflikten: lösen, 'git commit', dann pushen und lokal testen."
