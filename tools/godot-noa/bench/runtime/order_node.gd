extends Node
# Records the order in which the engine calls _process and _physics_process.

var id := 0


func _ready() -> void:
	set_physics_process(true)


func _process(_delta: float) -> void:
	Recorder.log.append(id)


func _physics_process(_delta: float) -> void:
	Recorder.log.append(-id)
