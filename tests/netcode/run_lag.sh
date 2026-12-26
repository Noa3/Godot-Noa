#!/bin/bash
# Runs a server and a client of tests/netcode/lag.gd (NetLagCompensator): the client shoots at where it sees a moving bot.
# The last line shows how many shots a server with and without rewind would count as hits.
# usage: run_lag.sh GODOT_BINARY [latency] [jitter] [loss] [seconds]
GODOT=${1:?path to the godot binary}
LAT=${2:-0.05}; JIT=${3:-0.01}; LOSS=${4:-0.02}; SECS=${5:-14}
DIR=$(cd "$(dirname "$0")" && pwd)
PORT=$((20000 + RANDOM % 20000))
COMMON="--headless --path $DIR --script lag.gd"
"$GODOT" $COMMON -- --role=server --port=$PORT --latency=$LAT --jitter=$JIT --loss=$LOSS --seconds=$((SECS+2)) 2>&1 | grep -E "server shots|SCRIPT ERROR|ERROR" &
sleep 1
"$GODOT" $COMMON -- --role=client --port=$PORT --latency=$LAT --jitter=$JIT --loss=$LOSS --seconds=$SECS 2>&1 | grep -E "client rtt|SCRIPT ERROR|ERROR"
wait
echo "latency=$LAT jitter=$JIT loss=$LOSS"
