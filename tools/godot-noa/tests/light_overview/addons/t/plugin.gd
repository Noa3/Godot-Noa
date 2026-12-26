@tool
extends EditorPlugin

func _by_name(rows: Array, n: String) -> Dictionary:
	for r in rows:
		if r.name == n: return r
	return {}

func _enter_tree():
	await get_tree().create_timer(2.0).timeout
	var ok := true
	var root := Node3D.new()
	root.name = "World"
	var omni := OmniLight3D.new(); omni.name = "Omni"; omni.light_energy = 2.0; omni.omni_range = 8.0; root.add_child(omni)
	var spot := SpotLight3D.new(); spot.name = "Spot"; spot.spot_range = 12.0; root.add_child(spot)
	var sun := DirectionalLight3D.new(); sun.name = "Sun"; root.add_child(sun)
	var probe := ReflectionProbe.new(); probe.name = "Probe"; root.add_child(probe)
	var lamp2d := PointLight2D.new(); lamp2d.name = "Lamp2D"; lamp2d.energy = 0.5; root.add_child(lamp2d)
	var mesh := MeshInstance3D.new(); mesh.name = "Neon"; mesh.mesh = BoxMesh.new()
	var mat := StandardMaterial3D.new(); mat.emission_enabled = true; mat.emission = Color.RED; mat.emission_energy_multiplier = 3.0
	mesh.material_override = mat
	root.add_child(mesh)
	var plain := MeshInstance3D.new(); plain.name = "Plain"; plain.mesh = BoxMesh.new(); plain.material_override = StandardMaterial3D.new(); root.add_child(plain)
	for c in root.get_children(): c.owner = root
	var ps := PackedScene.new(); ps.pack(root)
	ResourceSaver.save(ps, "res://main.tscn")
	EditorInterface.open_scene_from_path("res://main.tscn")
	await get_tree().create_timer(1.0).timeout
	var scene := EditorInterface.get_edited_scene_root()
	omni = scene.get_node("Omni"); spot = scene.get_node("Spot"); sun = scene.get_node("Sun"); probe = scene.get_node("Probe")
	lamp2d = scene.get_node("Lamp2D")
	mat = scene.get_node("Neon").material_override
	var rows := LightOverview.collect(scene)
	var names := []
	for r in rows: names.append(r.name + ":" + r.kind)
	print("rows: ", names)
	ok = ok and rows.size() == 6 and _by_name(rows, "Omni").kind == "light" and _by_name(rows, "Probe").kind == "probe"
	ok = ok and not ("Plain" in str(names)) and "Material Override" in str(names)
	var o := _by_name(rows, "Omni")
	ok = ok and o.has("range") and o.range == 8.0 and o.energy == 2.0
	ok = ok and not _by_name(rows, "Sun").has("range") and not _by_name(rows, "Lamp2D").has("range") and not _by_name(rows, "Probe").has("color")
	var mrow: Dictionary
	for r in rows:
		if r.kind == "material": mrow = r
	ok = ok and mrow.color == Color.RED and mrow.energy == 3.0 and mrow.enabled == true

	# Several at once: set energy to 5, multiply, turn shadows on, change color.
	var lights := []
	for r in rows:
		if r.kind != "material": lights.append(r.object)
	var n := LightOverview.apply(lights, "energy", 5.0, false, scene)
	print("set energy changed: ", n)
	ok = ok and n >= 4 and omni.light_energy == 5.0 and lamp2d.energy == 5.0 and probe.intensity == 5.0
	n = LightOverview.apply([omni, spot, lamp2d], "energy", 2.0, true, scene)
	ok = ok and omni.light_energy == 10.0 and spot.light_energy == 10.0 and lamp2d.energy == 10.0
	n = LightOverview.apply([omni, mat], "color", Color.BLUE, false, scene)
	ok = ok and omni.light_color == Color.BLUE and mat.emission == Color.BLUE
	n = LightOverview.apply([omni, spot, sun], "range", 3.0, false, scene)
	print("range changed: ", n)
	ok = ok and n == 2 and omni.omni_range == 3.0 and spot.spot_range == 3.0
	n = LightOverview.apply([sun, probe, lamp2d], "shadow", true, false, scene)
	ok = ok and sun.shadow_enabled and probe.enable_shadows and lamp2d.shadow_enabled
	n = LightOverview.apply([mat, omni, probe], "enabled", false, false, scene)
	ok = ok and not mat.emission_enabled and not omni.visible and not probe.visible

	# One undo reverts the whole change.
	var ur := EditorInterface.get_editor_undo_redo()
	var hist := ur.get_history_undo_redo(ur.get_object_history_id(scene))
	hist.undo()
	ok = ok and mat.emission_enabled and omni.visible and probe.visible
	hist.undo()
	ok = ok and sun.shadow_enabled == false and probe.enable_shadows == false
	hist.undo(); hist.undo()
	ok = ok and omni.omni_range == 8.0 and spot.spot_range == 12.0
	hist.undo(); hist.undo(); hist.undo()
	print("after undo: ", omni.light_energy, " ", lamp2d.energy, " ", probe.intensity, " ", mat.emission)
	ok = ok and omni.light_energy == 2.0 and lamp2d.energy == 0.5 and mat.emission == Color.RED

	# The dock exists and fills its table.
	EditorInterface.get_base_control().get_tree()
	var panel: Node = null
	var stack := [EditorInterface.get_base_control()]
	while not stack.is_empty():
		var nd: Node = stack.pop_back()
		if nd.is_class("LightOverviewPanel"): panel = nd; break
		stack.append_array(nd.get_children())
	ok = ok and panel != null
	if panel:
		panel.refresh()
		var tree: Tree = null
		var st := [panel]
		while not st.is_empty():
			var x: Node = st.pop_back()
			if x is Tree: tree = x; break
			st.append_array(x.get_children())
		var count := 0
		var it := tree.get_root().get_first_child()
		while it: count += 1; it = it.get_next()
		print("table rows: ", count)
		ok = ok and count == 6
	print("RESULT: ", "PASS" if ok else "FAIL")
	get_tree().quit()
