#!/bin/bash
# Runs a server and a client of tests/netcode/run.gd on this computer and compares what the client shows.
# usage: run_test.sh GODOT_BINARY [latency] [jitter] [loss] [mode raw|interp] [delay] [seconds]
GODOT=${1:?path to the godot binary}
LAT=${2:-0.08}; JIT=${3:-0.02}; LOSS=${4:-0.05}; MODE=${5:-interp}; DELAY=${6:-0.2}; SECS=${7:-14}
DIR=$(cd "$(dirname "$0")" && pwd)
PORT=$((20000 + RANDOM % 20000))
OUT=$(mktemp -d)
COMMON="--headless --path $DIR --script run.gd"
"$GODOT" $COMMON -- --role=server --port=$PORT --latency=$LAT --jitter=$JIT --loss=$LOSS --seconds=$((SECS+4)) --out=$OUT/server.log >/dev/null 2>&1 &
SPID=$!
sleep 1
"$GODOT" $COMMON -- --role=client --port=$PORT --mode=$MODE --delay=$DELAY --latency=$LAT --jitter=$JIT --loss=$LOSS --seconds=$SECS --out=$OUT/client.log 2>&1 | grep -E "client done|sim "
wait $SPID
echo "latency=$LAT jitter=$JIT loss=$LOSS mode=$MODE delay=$DELAY"
python3 "$DIR/analyze.py" "$OUT/server.log" "$OUT/client.log" $([ "$MODE" = interp ] && echo $DELAY || echo 0)
