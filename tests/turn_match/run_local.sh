#!/bin/bash
# Tests of TurnMatch/TurnSession without a network. usage: run_local.sh GODOT_BINARY
GODOT=${1:?path to the godot binary}
DIR=$(cd "$(dirname "$0")" && pwd)
timeout 120 "$GODOT" --headless --path "$DIR" --script local.gd
