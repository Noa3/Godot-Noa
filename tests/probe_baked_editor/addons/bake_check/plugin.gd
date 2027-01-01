@tool
extends EditorPlugin

# Builds a small room scene with a baked reflection probe, opens it in the editor, selects the probe, presses the
# "Bake Reflection Probe" button of the 3D toolbar and prints what happened ("EDITORBAKE ..." lines).

func _find_button(n: Node, text: String) -> Button:
	if n is Button and n.text == text:
		return n
	for c in n.get_children():
		var r := _find_button(c, text)
		if r:
			return r
	return null

func _enter_tree() -> void:
	# Wait until the editor is up.
	get_tree().create_timer(6.0).timeout.connect(_run)

func _run() -> void:
	var root := Node3D.new()
	root.name = "Room"
	var mat := StandardMaterial3D.new()
	mat.albedo_color = Color(0.8, 0.8, 0.8)
	for box in [[Vector3(0, -1.9, 0), Vector3(6, 0.1, 6)], [Vector3(0, 1.9, 0), Vector3(6, 0.1, 6)]]:
		var mi := MeshInstance3D.new()
		mi.name = "Box%d" % root.get_child_count()
		var bm := BoxMesh.new()
		bm.size = box[1]
		mi.mesh = bm
		mi.material_override = mat
		mi.position = box[0]
		root.add_child(mi)
		mi.owner = root
	var probe := ReflectionProbe.new()
	probe.name = "Probe"
	probe.size = Vector3(5.8, 3.9, 5.8)
	probe.update_mode = ReflectionProbe.UPDATE_BAKED
	root.add_child(probe)
	probe.owner = root
	var packed := PackedScene.new()
	packed.pack(root)
	ResourceSaver.save(packed, "res://room.tscn")
	EditorInterface.open_scene_from_path("res://room.tscn")
	get_tree().create_timer(3.0).timeout.connect(_select)

func _select() -> void:
	var scene_root := EditorInterface.get_edited_scene_root()
	print("EDITORBAKE scene=", scene_root.name if scene_root else "none")
	var probe := scene_root.get_node("Probe") as ReflectionProbe
	EditorInterface.get_selection().clear()
	EditorInterface.get_selection().add_node(probe)
	get_tree().create_timer(2.0).timeout.connect(_press.bind(probe))

func _press(probe: ReflectionProbe) -> void:
	var button := _find_button(EditorInterface.get_base_control(), "Bake Reflection Probe")
	print("EDITORBAKE button_found=", button != null, " visible=", button.is_visible_in_tree() if button else false)
	if not button:
		get_tree().quit(1)
		return
	button.pressed.emit()
	for i in 400:
		await get_tree().process_frame
		if probe.baked_data:
			break
	for i in 10:
		await get_tree().process_frame
	var d := probe.baked_data
	print("EDITORBAKE baked=", d != null)
	if d:
		print("EDITORBAKE mips=%d bytes=%d path=%s mode=%d outdated=%s" % [d.get_mip_count(), d.get_data_size(), d.resource_path, probe.update_mode, str(probe.is_baked_data_outdated())])
		print("EDITORBAKE file_exists=", FileAccess.file_exists(d.resource_path))
	probe.position += Vector3(1, 0, 0)
	await get_tree().create_timer(1.5).timeout
	var label := ""
	for c in EditorInterface.get_base_control().find_children("*", "Label", true, false):
		if "out of date" in c.text or "up to date" in c.text:
			label = c.text
	print("EDITORBAKE status_after_move=", label, " outdated=", probe.is_baked_data_outdated())
	print("EDITORBAKE done")
	get_tree().quit()
