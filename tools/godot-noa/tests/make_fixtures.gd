extends SceneTree

# Usage: godot --headless --path <project> --script make_fixtures.gd
# Creates test files that cannot be written as text: a binary scene whose only link to a script is inside the
# binary file.

func _init() -> void:
	DirAccess.make_dir_recursive_absolute("res://levels")
	var root := Node2D.new()
	root.name = "BinaryLevel"
	root.set_script(load("res://scripts/only_in_binary.gd"))
	var scene := PackedScene.new()
	scene.pack(root)
	var err := ResourceSaver.save(scene, "res://levels/binary_level.scn")
	print("FIXTURE: binary scene saved, error code ", err)
	quit(0 if err == OK else 1)
