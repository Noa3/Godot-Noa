#!/bin/bash
# Runs a server and a client of tests/netcode/rollback.gd (NetRollback). Both print how often they rolled back and whether
# a long confirmed frame is exactly what a replay from the inputs gives (SAME), and whether the periodic checksums agreed.
# usage: run_rollback.sh GODOT_BINARY [latency] [jitter] [loss] [seconds] [stall_ms]  (stall_ms: both computers stall once a second)
GODOT=${1:?path to the godot binary}
LAT=${2:-0.05}; JIT=${3:-0.01}; LOSS=${4:-0.05}; SECS=${5:-15}; STALL=${6:-0}
EXTRA=""; [ "$STALL" != 0 ] && EXTRA="--stall=$STALL"
DIR=$(cd "$(dirname "$0")" && pwd)
PORT=$((20000 + RANDOM % 20000))
COMMON="--headless --path $DIR --script rollback.gd"
"$GODOT" $COMMON -- --role=server --port=$PORT --latency=$LAT --jitter=$JIT --loss=$LOSS --seconds=$((SECS+1)) $EXTRA 2>&1 | grep -E "^server|SCRIPT ERROR|ERROR|DESYNC" &
sleep 1
"$GODOT" $COMMON -- --role=client --port=$PORT --latency=$LAT --jitter=$JIT --loss=$LOSS --seconds=$SECS $EXTRA 2>&1 | grep -E "^client|SCRIPT ERROR|ERROR|DESYNC"
wait
echo "latency=$LAT jitter=$JIT loss=$LOSS"
