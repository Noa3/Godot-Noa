#!/usr/bin/env bash
# Fails when core/object/fork_classes.h differs from the classes this tree registers (freeze check for every bundle).
# Usage: tools/godot-noa/check_fork_classes.sh [<upstream-godot-checkout>]
# Without an argument a temporary worktree of the last upstream sync commit is used (UPSTREAM_COMMIT, update it after
# every upstream merge; tools/godot-noa/sync_upstream.sh does not know about this file).
set -euo pipefail
cd "$(dirname "$0")/../.."
UPSTREAM_COMMIT="${UPSTREAM_COMMIT:-b729a56c89}"
up="${1:-}"
tmp=""
if [ -z "$up" ]; then
	tmp="$(mktemp -d)"
	git worktree add -q --detach "$tmp/up" "$UPSTREAM_COMMIT"
	up="$tmp/up"
	trap 'git worktree remove --force "$tmp/up"; rm -rf "$tmp"' EXIT
fi
if python3 tools/godot-noa/gen_fork_classes.py "$up" --check; then
	echo "fork_classes.h: up to date"
else
	echo "fork_classes.h is out of date: run python3 tools/godot-noa/gen_fork_classes.py <upstream checkout> and commit it" >&2
	exit 1
fi
