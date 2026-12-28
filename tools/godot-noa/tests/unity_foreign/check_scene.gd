extends SceneTree
# Loads the project's main scene, lets it run for a number of frames and prints one summary line.

var _frames := 120


func _initialize() -> void:
	var user_args := OS.get_cmdline_user_args()
	var path := user_args[0] if user_args.size() > 0 else str(ProjectSettings.get_setting("application/run/main_scene", ""))
	if path.is_empty():
		print("FOREIGN_CHECK loaded=0 reason=no_main_scene")
		quit()
		return
	var packed = load(path)
	if packed == null:
		print("FOREIGN_CHECK loaded=0 reason=load_failed")
		quit()
		return
	var inst: Node = packed.instantiate()
	root.add_child(inst)
	for i in _frames:
		await process_frame
	var nodes := 0
	var with_components := 0
	var with_script := 0
	var stack: Array[Node] = [inst]
	while not stack.is_empty():
		var n: Node = stack.pop_back()
		nodes += 1
		if n.has_meta("unity_components"):
			with_components += 1
		if n.get_script() != null:
			with_script += 1
		stack.append_array(n.get_children())
	print("FOREIGN_CHECK loaded=1 nodes=%d with_components=%d with_script=%d frames=%d" % [nodes, with_components, with_script, _frames])
	quit()
