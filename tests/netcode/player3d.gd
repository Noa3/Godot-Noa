extends Node3D
# A character of the large world test (3D). The same script runs on the server and on every client.

var velocity := Vector3.ZERO
var log_file: FileAccess
var seen_ticks := {}
var pred: NetPredictor
var phase := 0.0

func _net_gather_input() -> Dictionary:
	var tick := pred.get_simulating_tick()
	return {"move": Vector2(0.6 + 0.4 * sin(tick * 0.05 + phase), 0.5 * cos(tick * 0.037 + phase))}

func _net_simulate(input: Dictionary, delta: float) -> void:
	velocity = Vector3(input.move.x, 0.0, input.move.y) * 8.0
	global_position += velocity * delta
	if log_file:
		var tick := pred.get_simulating_tick()
		# The first time a tick is simulated is the guess (later runs are replays after a correction).
		if not seen_ticks.has(tick):
			seen_ticks[tick] = true
			# Inside _net_simulate the exact position is the one at the start of the tick, the same on every computer.
			var d: PackedFloat64Array = pred.get_world_position().to_doubles()
			log_file.store_line("%d %.4f %.4f %.4f" % [tick, d[0], d[1], d[2]])
