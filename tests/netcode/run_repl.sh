#!/bin/bash
# Runs a server and a client of tests/netcode/repl.gd (NetReplicator) and prints what was sent and how exact it looked.
# usage: run_repl.sh GODOT_BINARY [latency] [jitter] [loss] [radius] [limit] [seconds]
GODOT=${1:?path to the godot binary}
LAT=${2:-0.05}; JIT=${3:-0.01}; LOSS=${4:-0.05}; RADIUS=${5:-500}; LIMIT=${6:-0}; SECS=${7:-14}
DIR=$(cd "$(dirname "$0")" && pwd)
PORT=$((20000 + RANDOM % 20000))
OUT=$(mktemp -d)
COMMON="--headless --path $DIR --script repl.gd"
"$GODOT" $COMMON -- --role=server --port=$PORT --latency=$LAT --jitter=$JIT --loss=$LOSS --radius=$RADIUS --limit=$LIMIT --seconds=$((SECS+3)) --out=$OUT/server.log 2>&1 | grep -E "server stats|SCRIPT ERROR" &
sleep 1
"$GODOT" $COMMON -- --role=client --port=$PORT --latency=$LAT --jitter=$JIT --loss=$LOSS --radius=$RADIUS --seconds=$SECS --out=$OUT/client.log 2>&1 | grep -E "client stats|SCRIPT ERROR"
wait
echo "latency=$LAT jitter=$JIT loss=$LOSS radius=$RADIUS limit=$LIMIT"
python3 - "$OUT/client.log" <<'PY'
import sys
rows = [tuple(map(float, line.split())) for line in open(sys.argv[1]) if line.strip()]
n = [r[1] for r in rows]
mean = [r[2] for r in rows]
worst = [r[3] for r in rows]
print("frames measured: {}, objects in range: mean {:.1f}".format(len(rows), sum(n) / len(n)))
print("error of the shown position, px: mean {:.1f}, worst {:.1f}".format(sum(mean) / len(mean), max(worst)))
PY
