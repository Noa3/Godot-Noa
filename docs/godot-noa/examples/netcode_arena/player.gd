extends Node2D
# One player of the arena. The same script runs on the server and on every client.
#
# NetPredictor needs exactly two functions from it:
#   _net_gather_input() -> Dictionary   what the player wants (only the wishes, not the result)
#   _net_simulate(input, delta)         what happens in one tick (the only place that moves the player)

const SPEED := 220.0
const ARENA := Vector2(1000, 600)

var velocity := Vector2.ZERO
var peer_id := 1
var hp := 100
var scripted := false   # a bot instead of a human (used by the automatic test)
var is_mine := false

func _net_gather_input() -> Dictionary:
	if scripted:
		var t := Time.get_ticks_msec() / 1000.0
		return {"move": Vector2(cos(t * 0.8), sin(t * 0.6))}
	return {"move": Input.get_vector("ui_left", "ui_right", "ui_up", "ui_down")}

func _net_simulate(input: Dictionary, delta: float) -> void:
	velocity = input.move * SPEED
	position += velocity * delta
	position = position.clamp(Vector2(20, 20), ARENA - Vector2(20, 20))

func _process(_delta: float) -> void:
	queue_redraw()

func _draw() -> void:
	draw_circle(Vector2.ZERO, 16, Color.GREEN if is_mine else Color.TOMATO)
	draw_rect(Rect2(-16, -26, 32.0 * hp / 100.0, 4), Color.WHITE)
