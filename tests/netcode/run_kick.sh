#!/bin/bash
# The server kicks the client (kick.gd); the run must print no errors on either side.
# usage: run_kick.sh GODOT_BINARY [force]   force=1 kicks at once (the peer vanishes without a signal)
GODOT=${1:?path to the godot binary}
FORCE=""; [ "${2:-0}" != 0 ] && FORCE="--force"
DIR=$(cd "$(dirname "$0")" && pwd)
PORT=$((20000 + RANDOM % 20000))
OUT=$(mktemp -d)
"$GODOT" --headless --path "$DIR" --script kick.gd -- --port=$PORT $FORCE > "$OUT/server.log" 2>&1 &
sleep 1
"$GODOT" --headless --path "$DIR" --script kick.gd -- --client --port=$PORT > "$OUT/client.log" 2>&1
wait
S=$(grep -c "ERROR" "$OUT/server.log"); C=$(grep -c "ERROR" "$OUT/client.log")
grep -q "server: kicking" "$OUT/server.log" || { echo "RESULT: FAIL (the client never joined)"; exit 1; }
echo "errors printed: server $S, client $C (logs: $OUT)"
[ "$S" = 0 ] && [ "$C" = 0 ] && echo "RESULT: PASS" || { echo "RESULT: FAIL"; grep ERROR "$OUT/server.log" "$OUT/client.log" | sort | uniq -c | head -5; exit 1; }
