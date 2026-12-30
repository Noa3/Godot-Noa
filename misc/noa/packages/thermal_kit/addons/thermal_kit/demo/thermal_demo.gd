extends Node3D
## Demo: a spinning cube, a governor with the example profile and the debug overlay. Press the buttons of the overlay
## (or F10 to show it) to heat the pretend-device up and watch the 3D resolution and the frame rate cap follow.
## Everything is built in code, so the scene file stays tiny.

var governor: ThermalGovernor
var cube: MeshInstance3D
var info: Label


func _ready() -> void:
	var camera := Camera3D.new()
	camera.position = Vector3(0, 1.2, 4)
	add_child(camera)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	add_child(sun)
	cube = MeshInstance3D.new()
	cube.mesh = BoxMesh.new()
	add_child(cube)

	governor = ThermalGovernor.new()
	governor.name = "ThermalGovernor"
	governor.profile = ThermalProfile.make_example()
	governor.show_debug_overlay = true
	add_child(governor)
	governor.level_changed.connect(_on_level_changed)

	var layer := CanvasLayer.new()
	add_child(layer)
	info = Label.new()
	info.position = Vector2(12, 400)
	layer.add_child(info)
	_on_level_changed(governor.level, 0)


func _process(delta: float) -> void:
	cube.rotate_y(delta)
	info.text = "3D resolution scale %.2f   frame rate cap %s   (F10: overlay)" % [get_tree().root.scaling_3d_scale, str(Engine.max_fps) if Engine.max_fps > 0 else "none"]


func _on_level_changed(level: int, _previous: int) -> void:
	print("demo: heat level is now ", ThermalLevel.name_of(level))
