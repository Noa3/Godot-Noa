#!/bin/bash
# Runs tests/server_runtime/ as a dedicated server on this computer and checks stop signals, console commands,
# options from command line, environment and file, and the idle mode.
# usage: run_test.sh GODOT_BINARY
GODOT=${1:?path to the godot binary}
DIR=$(cd "$(dirname "$0")" && pwd)
OUT=$(mktemp -d)
FAIL=0
PORT=$((20000 + RANDOM % 20000))

check() { # name, command that must succeed
	if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; FAIL=1; fi
}

# 1. Console commands through a pipe, then SIGTERM.
mkfifo "$OUT/in"
printf '[server]\nmax_players=5\nport=1\n' > "$OUT/server.cfg"
SERVER_MAX_PLAYERS=9 "$GODOT" --headless --path "$DIR" -- --server --port=$PORT --config="$OUT/server.cfg" --idle-fps=20 < "$OUT/in" > "$OUT/1.log" 2>&1 &
PID=$!
exec 3> "$OUT/in"
sleep 3
echo "status" >&3
echo "say hello \"big world\"" >&3
echo "config" >&3
echo "players" >&3
echo "nosuch" >&3
sleep 2
kill -TERM $PID
wait $PID; CODE=$?
exec 3>&-
check "exit code 0 after SIGTERM" "[ $CODE -eq 0 ]"
check "runtime started by --server" "grep -q 'TEST running=true' $OUT/1.log"
check "command line beats file" "grep -q 'TEST port=$PORT from command line' $OUT/1.log"
check "environment beats file" "grep -q 'TEST max_players=9 from environment' $OUT/1.log"
check "status works" "grep -q 'Uptime:' $OUT/1.log && grep -q 'Players: 0' $OUT/1.log"
check "idle mode in status" "grep -q 'idle mode' $OUT/1.log"
check "game command with quotes" "grep -q 'TEST say=hello big world' $OUT/1.log"
check "config lists the sources" "grep -q 'max_players.*(environment)' $OUT/1.log"
check "players command" "grep -q 'Nobody is connected' $OUT/1.log"
check "unknown command" "grep -q \"Unknown command 'nosuch'\" $OUT/1.log"
check "signal emitted" "grep -q 'TEST shutdown_requested reason=SIGTERM code=0' $OUT/1.log"
check "close request delivered" "grep -q 'TEST close_request' $OUT/1.log"

# 1b. Server log: text and json.
"$GODOT" --headless --path "$DIR" -- --server --port=$PORT --server-log="$OUT/server.log" --server-log-format=json < /dev/null > "$OUT/1b.log" 2>&1 &
PID=$!
sleep 3
kill -TERM $PID; wait $PID
check "json log has our line" "grep -q '\"message\":\"test line\"' $OUT/server.log && grep -q '\"level\":\"info\"' $OUT/server.log"
check "json log has engine output" "grep -q 'Server runtime ready' $OUT/server.log || grep -q 'Server is stopping' $OUT/server.log"
check "no Unicode parsing error at start (sysfs files are not read as text)" "! grep -qs 'Unicode parsing error' $OUT/*.log"
check "every log line is json" "python3 -c \"import json,sys; [json.loads(l) for l in open('$OUT/server.log')]\""
"$GODOT" --headless --path "$DIR" -- --server --port=$PORT --server-log="$OUT/server.log" < /dev/null > "$OUT/1c.log" 2>&1 &
PID=$!
sleep 3
kill -TERM $PID; wait $PID
check "old log kept as .1" "[ -s $OUT/server.log.1 ]"
check "text log line" "grep -q '\[INFO\] test line id=4' $OUT/server.log"
check "console line has time and level" "grep -q '\[20[0-9-]*T[0-9:]*Z\] \[INFO\] test line id=4' $OUT/1c.log"

# 2. quit command.
mkfifo "$OUT/in2"
"$GODOT" --headless --path "$DIR" -- --server --port=$PORT < "$OUT/in2" > "$OUT/2.log" 2>&1 &
PID=$!
exec 3> "$OUT/in2"
sleep 3
echo "quit" >&3
for i in $(seq 1 30); do kill -0 $PID 2>/dev/null || break; sleep 0.2; done
kill -0 $PID 2>/dev/null && { kill -KILL $PID; echo "FAIL quit command did not stop"; FAIL=1; }
wait $PID; CODE=$?
exec 3>&-
check "quit command exits with 0" "[ $CODE -eq 0 ]"
check "quit reason" "grep -q 'reason=console command' $OUT/2.log"

# 3. No terminal (standard input is /dev/null, like systemd): runs until SIGTERM.
"$GODOT" --headless --path "$DIR" -- --server --port=$PORT < /dev/null > "$OUT/3.log" 2>&1 &
PID=$!
sleep 3
check "still running without terminal" "kill -0 $PID"
kill -INT $PID
wait $PID; CODE=$?
check "SIGINT stops cleanly" "[ $CODE -eq 0 ] && grep -q 'reason=SIGINT' $OUT/3.log"

# 4. A game that does not finish: forced after the grace time; a second signal stops at once.
"$GODOT" --headless --path "$DIR" -- --server --port=$PORT --stubborn --shutdown-grace=2 < /dev/null > "$OUT/4.log" 2>&1 &
PID=$!
sleep 3
kill -TERM $PID
sleep 0.5
check "stubborn game still running before the grace ends" "kill -0 $PID"
for i in $(seq 1 40); do kill -0 $PID 2>/dev/null || break; sleep 0.2; done
kill -0 $PID 2>/dev/null && { kill -KILL $PID; echo "FAIL grace time did not force the stop"; FAIL=1; }
wait $PID; CODE=$?
check "forced stop exit code 1" "[ $CODE -eq 1 ]"

"$GODOT" --headless --path "$DIR" -- --server --port=$PORT --stubborn --shutdown-grace=60 < /dev/null > "$OUT/5.log" 2>&1 &
PID=$!
sleep 3
kill -TERM $PID; sleep 0.5; kill -TERM $PID
for i in $(seq 1 25); do kill -0 $PID 2>/dev/null || break; sleep 0.2; done
kill -0 $PID 2>/dev/null && { kill -KILL $PID; echo "FAIL second signal did not stop"; FAIL=1; }
wait $PID; CODE=$?
check "second signal stops at once with 130" "[ $CODE -eq 130 ]"

# 5. Without --server the runtime stays off (a normal game is not changed).
timeout 4 "$GODOT" --headless --path "$DIR" -- --port=$PORT < /dev/null > "$OUT/6.log" 2>&1
check "not started without --server" "grep -q 'TEST running=false' $OUT/6.log && ! grep -q 'Server runtime ready' $OUT/6.log"

# 6. A server.cfg with only comments (as the export writes it) must start without any warning or error.
printf '# the settings go here\n[server]\n# port=7777\n# max_players=16\n' > "$OUT/comments.cfg"
timeout 4 "$GODOT" --headless --path "$DIR" -- --server --port=$PORT --config="$OUT/comments.cfg" < /dev/null > "$OUT/7.log" 2>&1
check "comment-only server.cfg is read" "grep -q 'TEST running=true' $OUT/7.log"
check "comment-only server.cfg prints no error" "! grep -qi 'nonexistent section\|ERROR' $OUT/7.log"

# 7. Health file (container health checks) and live output: a pipe or file must not hold the lines back until the end.
"$GODOT" --headless --path "$DIR" -- --server --port=$PORT --health-file="$OUT/health" < /dev/null > "$OUT/8.log" 2>&1 &
PID=$!
sleep 3
check "output is flushed while the server runs" "grep -q 'TEST running=true' $OUT/8.log"
check "health file is written" "grep -Eq '^[0-9]+ players=0$' $OUT/health"
T1=$(stat -c %Y "$OUT/health")
sleep 6
T2=$(stat -c %Y "$OUT/health")
check "health file is renewed" "[ $T2 -gt $T1 ]"
kill -TERM $PID; wait $PID

echo "logs in $OUT"
exit $FAIL
