@tool
extends EditorPlugin
## Test only (enable it by hand in Project Settings > Plugins, then run): godot --editor --path misc/noa/packages/puppeteer (with this plugin enabled) writes /tmp/puppeteer_editor.png.

var _frames := 0
var _done := false


func _enter_tree() -> void:
	set_process(true)


func _process(_delta: float) -> void:
	if _done:
		return
	_frames += 1
	if _frames == 30:
		var scene := PackedScene.new()
		var root := Node2D.new()
		root.name = "Level"
		var fig: Node = load("res://addons/puppeteer/demo/pomi.puppet").instantiate()
		root.add_child(fig)
		fig.owner = root
		fig.position = Vector2(300, 330)
		fig.set("parameters/head_angle_x", 18.0)
		fig.set("parameters/mouth_open", 0.6)
		scene.pack(root)
		ResourceSaver.save(scene, "res://tests/smoke/level.tscn")
		EditorInterface.open_scene_from_path("res://tests/smoke/level.tscn")
	if _frames == 90:
		var edited := EditorInterface.get_edited_scene_root()
		if edited != null and edited.get_child_count() > 0:
			EditorInterface.get_selection().clear()
			EditorInterface.get_selection().add_node(edited.get_child(0))
			EditorInterface.edit_node(edited.get_child(0))
		else:
			print("SMOKE: no scene")
	if _frames == 120:
		EditorInterface.get_inspector().expand_all_folding()
	if _frames == 150:
		EditorInterface.get_inspector().scroll_vertical = 760
	if _frames == 200:
		var img := EditorInterface.get_base_control().get_viewport().get_texture().get_image()
		img.save_png("/tmp/puppeteer_editor.png")
		var fig: Node = EditorInterface.get_edited_scene_root().get_child(0)
		print("SMOKE: figure class ", fig.get_class(), " script ", fig.get_script() != null, " params ", fig.call("get_parameters").size())
		_done = true
		get_tree().quit()
