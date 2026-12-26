#!/bin/bash
# Runs a server and a client of tests/netcode/predict.gd (NetPredictor) and compares the client's guesses with the server.
# usage: run_predict.sh GODOT_BINARY [latency] [jitter] [loss] [seconds]
GODOT=${1:?path to the godot binary}
LAT=${2:-0.05}; JIT=${3:-0.01}; LOSS=${4:-0.05}; SECS=${5:-14}
DIR=$(cd "$(dirname "$0")" && pwd)
PORT=$((20000 + RANDOM % 20000))
OUT=$(mktemp -d)
COMMON="--headless --path $DIR --script predict.gd"
"$GODOT" $COMMON -- --role=server --port=$PORT --latency=$LAT --jitter=$JIT --loss=$LOSS --seconds=$((SECS+3)) --out=$OUT/server.log 2>&1 | grep -E "server stats|SCRIPT ERROR|ERROR" &
sleep 1
"$GODOT" $COMMON -- --role=client --port=$PORT --latency=$LAT --jitter=$JIT --loss=$LOSS --seconds=$SECS --out=$OUT/client.log 2>&1 | grep -E "client stats|SCRIPT ERROR|ERROR"
wait
echo "latency=$LAT jitter=$JIT loss=$LOSS"
python3 "$DIR/analyze_predict.py" "$OUT/server.log" "$OUT/client.log"
echo "logs: $OUT (tick x y per line; server.log and client.log)"
