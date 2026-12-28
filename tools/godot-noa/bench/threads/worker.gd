extends Node
# One script node with a little arithmetic work in _process (used by `thread_groups`).
var acc := 0.0
var work := 20

func _process(_d: float) -> void:
	var a := acc
	for i in work:
		a += sqrt(float(i) + 1.0) * 0.5
	acc = a
