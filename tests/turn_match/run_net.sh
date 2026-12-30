#!/bin/bash
# One server and clients alice, bob, watch (spectator) and mallory (refused) over ENet.
# usage: run_net.sh GODOT_BINARY
GODOT=${1:?path to the godot binary}
DIR=$(cd "$(dirname "$0")" && pwd)
PORT=$((20000 + RANDOM % 20000))
OUT=$(mktemp -d)
run() { timeout 60 "$GODOT" --headless --path "$DIR" --script net.gd -- --role=$1 --port=$PORT > "$OUT/$1.log" 2>&1; }
run server &
sleep 1
for r in alice bob watch mallory; do run $r & done
wait
cat "$OUT"/*.log | grep -v "^$" | head -60
OK=1
for r in server alice bob watch mallory; do grep -q "^$r: PASS" "$OUT/$r.log" || { echo "no PASS from $r (log $OUT/$r.log)"; OK=0; }; done
grep -c "ERROR" "$OUT"/*.log | grep -v ":0" && OK=0
[ $OK = 1 ] && echo "RESULT: PASS" || echo "RESULT: FAIL"
exit $((1-OK))
