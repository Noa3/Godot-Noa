extends Node3D
## Small scene for the play test sample: a cube that moves right while the action "move_right" is held,
## a label with its position, a camera and a light.

var speed := 3.0
var moved := 0.0

@onready var cube: MeshInstance3D = $Cube
@onready var label: Label = $Hud/Position


func _ready() -> void:
	if not InputMap.has_action("move_right"):
		InputMap.add_action("move_right")
		var ev := InputEventKey.new()
		ev.physical_keycode = KEY_D
		InputMap.action_add_event("move_right", ev)


func _process(delta: float) -> void:
	if Input.is_action_pressed("move_right"):
		cube.position.x += speed * delta
	label.text = "x = %.2f" % cube.position.x
