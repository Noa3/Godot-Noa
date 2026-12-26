#!/bin/bash
# Large world test: a server (player A) and a client (player B), both 100 km from the zero point, each with its own
# FloatingOrigin that is moved at other times; B meets A at 6 s, then both shoot at each other.
# usage: run_large.sh GODOT_BINARY [latency] [jitter] [loss] [seconds] [--noorigin]
GODOT=${1:?path to the godot binary}
LAT=${2:-0.05}; JIT=${3:-0.01}; LOSS=${4:-0.02}; SECS=${5:-20}; EXTRA=${6:-}   # EXTRA=--noorigin: the server has no FloatingOrigin
DIR=$(cd "$(dirname "$0")" && pwd)
PORT=$((20000 + RANDOM % 20000))
OUT=$(mktemp -d)
COMMON="--headless --path $DIR --script large.gd"
"$GODOT" $COMMON -- --role=server --port=$PORT --latency=$LAT --jitter=$JIT --loss=$LOSS --seconds=$((SECS+3)) --out=$OUT $EXTRA 2>&1 | grep -E "server|shot|SCRIPT ERROR|ERROR" &
sleep 1
"$GODOT" $COMMON -- --role=client --port=$PORT --latency=$LAT --jitter=$JIT --loss=$LOSS --seconds=$SECS --out=$OUT 2>&1 | grep -vE "^server"
wait
echo "latency=$LAT jitter=$JIT loss=$LOSS"
python3 "$DIR/analyze_large.py" "$OUT"
echo "logs: $OUT"
