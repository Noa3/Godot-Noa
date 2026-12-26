extends Node2D
# The character of the NetPredictor test.

var velocity := Vector2.ZERO
var log_file: FileAccess
var seen_ticks := {}
var clock: NetClock
var pred: NetPredictor
var old_labels := false   # label ticks with the clock (wrong after a stall) instead of the tick being played

func _tick() -> int:
	if pred and not old_labels and pred.get_simulating_tick() >= 0:
		return pred.get_simulating_tick()
	return clock.get_tick() if clock else 0

func _net_gather_input() -> Dictionary:
	var tick := _tick()
	return {"move": Vector2(sin(tick * 0.07), cos(tick * 0.05)), "boost": (tick / 120) % 2 == 0}

func _net_simulate(input: Dictionary, delta: float) -> void:
	var speed := 300.0 if input.boost else 150.0
	velocity = input.move * speed
	position += velocity * delta
	position = position.clamp(Vector2(-900, -900), Vector2(900, 900))
	if log_file:
		var tick := _tick()
		# The first time a tick is simulated is the guess (later runs are replays after a correction).
		if not seen_ticks.has(tick):
			seen_ticks[tick] = true
			log_file.store_line("%d %.4f %.4f" % [tick, position.x, position.y])
