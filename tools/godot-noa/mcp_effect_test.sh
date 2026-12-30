#!/bin/sh
# Checks that MCP input really reaches the running game (the effect, not just the reply).
# Usage: mcp_effect_test.sh <godot-editor-binary> [--headless]
# Needs a Godot-Noa editor with module justamcp. Creates a throwaway project in a temp dir.
set -u
BIN="${1:?usage: $0 <godot-editor-binary> [--headless]}"; MODE="${2:-}"
HERE="$(cd "$(dirname "$0")" && pwd)"; PORT="${MCP_TEST_PORT:-6516}"; CALL="python3 $HERE/mcp_call.py --port $PORT"
T="$(mktemp -d)"; PORT="${MCP_TEST_PORT:-6516}"
export BLAZIUM_MCP_TOKEN="effecttest-$$-0123456789abcdef"
cat > "$T/project.godot" <<'P'
config_version=5
[application]
config/name="mcp_effect_test"
run/main_scene="res://main.tscn"
P
cat > "$T/main.gd" <<'P'
extends Control
func _mark(n):
	var f = FileAccess.open("user://" + n, FileAccess.WRITE)
	f.store_string("ok")
func _ready():
	var b = Button.new()
	b.text = "Click me"
	b.size = Vector2(100, 40)
	b.pressed.connect(func(): _mark("pressed.txt"))
	add_child(b)
	var le = LineEdit.new()
	le.position = Vector2(0, 100)
	le.size = Vector2(200, 30)
	le.text_changed.connect(func(t): _mark("text_" + t + ".txt"))
	add_child(le)
	le.grab_focus()
func _input(e):
	if e is InputEventKey and e.pressed and e.keycode == KEY_A:
		_mark("key.txt")
P
printf '[gd_scene format=3]\n[ext_resource type="Script" path="res://main.gd" id="1"]\n[node name="Main" type="Control"]\nlayout_mode=3\nanchors_preset=15\nscript=ExtResource("1")\n' > "$T/main.tscn"
"$BIN" $MODE --editor --path "$T" --enable-mcp --enable-mcp-game-control --mcp-port "$PORT" >"$T/editor.log" 2>&1 </dev/null &
PID=$!; trap 'kill $PID 2>/dev/null; rm -rf "$T"' EXIT
sleep "${MCP_TEST_WAIT:-25}"
FAIL=0; check() { if [ "$2" = ok ]; then echo "PASS $1"; else echo "FAIL $1"; FAIL=1; fi; }
$CALL call editor_state | grep -q '"state"' && check "editor_state has a state" ok || check "editor_state has a state" no
$CALL call wait_for_idle '{"timeout_ms":60000}' | grep -q '"idle":true' && check "wait_for_idle returns idle" ok || check "wait_for_idle returns idle" no
$CALL --write call editor_play_scene >/dev/null 2>&1; sleep 5
UD="$(find "$HOME/.local/share/godot/app_userdata/mcp_effect_test" -maxdepth 0 2>/dev/null)"
rm -f "$UD"/pressed.txt "$UD"/key.txt
$CALL --write call simulate_mouse_click '{"x":20,"y":10}' | grep -q '"delivered":true' && echo "reply delivered" ; sleep 1
[ -f "$UD/pressed.txt" ] && check "mouse click pressed the button in the game" ok || check "mouse click pressed the button in the game" no
$CALL --write call simulate_key '{"keycode":"A"}' >/dev/null; sleep 1
[ -f "$UD/key.txt" ] && check "key reached the game" ok || check "key reached the game" no
$CALL --write call simulate_mouse_click '{"x":20,"y":110}' >/dev/null; sleep 1
$CALL --write call simulate_text '{"text":"XYZ"}' >/dev/null; sleep 1
[ -f "$UD/text_XYZ.txt" ] && check "simulate_text typed a string into the focused field" ok || check "simulate_text typed a string into the focused field" no
$CALL --write call editor_ui_windows | grep -q '"windows"' && check "editor_ui_windows lists windows" ok || check "editor_ui_windows lists windows" no
rm -f "$UD"/pressed.txt
$CALL --write call runtime_click_button_by_text '{"text":"Click me"}' >/dev/null; sleep 1
[ -f "$UD/pressed.txt" ] && check "runtime_click_button_by_text acts in the game" ok || check "runtime_click_button_by_text acts in the game" no
if [ -z "$MODE" ]; then
  $CALL call take_game_screenshot | head -c 300 | grep -q 'get_image\|error' && check "game screenshot returns an image" no || check "game screenshot returns an image" ok
fi
$CALL --write call memory_report | grep -q memory_report && check "memory_report answers from the game" ok || check "memory_report answers from the game" no
$CALL --write call debug_stop >/dev/null 2>&1
exit $FAIL
