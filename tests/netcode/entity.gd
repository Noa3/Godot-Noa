extends Node2D
# The moving object of the netcode test: its path is a known function of the server time.

var t := 0.0 # Server time that this state belongs to; replicated like the position.

static func path_at(time: float) -> Vector2:
	return Vector2(300.0 * sin(time * 1.5), 100.0 * cos(time * 1.0))
