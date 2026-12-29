extends Node3D

# Godot-Noa: measures rendering/limits/small_object_culling/min_pixels.
# Arguments after "--": --minpx=2 --count=20000 --extent=10000 --far=4000 --seed=1 --shadows=1 --fov=75 --scale=1.0
# --ignore=1 (set ignore_small_object_culling on every object) --multimesh=1 (use one MultiMesh instead of nodes)
# --out=/tmp/x.png (save the last frame). Prints one RESULT line.

var args := {}
var cam: Camera3D


func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--") and a.contains("="):
			var kv := a.substr(2).split("=", true, 1)
			args[kv[0]] = kv[1]
	_run()


func _run() -> void:
	var minpx := float(args.get("minpx", "0"))
	ProjectSettings.set_setting("rendering/limits/small_object_culling/min_pixels", minpx)
	ProjectSettings.set_setting("rendering/limits/small_object_culling/shadows", str(args.get("shadows", "1")) == "1")
	get_viewport().scaling_3d_scale = float(args.get("scale", "1.0"))
	var count := int(args.get("count", "20000"))
	var extent := float(args.get("extent", "10000"))
	var rng := RandomNumberGenerator.new()
	rng.seed = int(args.get("seed", "1"))

	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	env.sky = Sky.new()
	env.sky.sky_material = ProceduralSkyMaterial.new()
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var sun := DirectionalLight3D.new()
	sun.shadow_enabled = str(args.get("sunshadow", "1")) == "1"
	sun.directional_shadow_max_distance = float(args.get("shadow_dist", "4000"))
	sun.rotation_degrees = Vector3(-35, 30, 0)
	add_child(sun)

	var ground := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(extent * 4.0, extent * 4.0)
	ground.mesh = pm
	var gm := StandardMaterial3D.new()
	gm.albedo_color = Color(0.45, 0.5, 0.4)
	ground.material_override = gm
	add_child(ground)

	cam = Camera3D.new()
	cam.fov = float(args.get("fov", "75"))
	cam.near = 0.1
	cam.far = float(args.get("far", "4000"))
	add_child(cam)
	cam.look_at_from_position(Vector3(0, 2, 0), Vector3(0, 2, -100))
	cam.current = true

	# Mixed sizes from 0.3 m (pebble, lamp) to 12 m (house), many small ones; boxes and spheres, plain colors.
	var palette := [Color(0.8, 0.2, 0.15), Color(0.9, 0.85, 0.7), Color(0.2, 0.3, 0.7), Color(0.15, 0.15, 0.15), Color(0.95, 0.95, 0.95), Color(0.3, 0.6, 0.25)]
	var materials := []
	for c in palette:
		var m := StandardMaterial3D.new()
		m.albedo_color = c
		materials.append(m)
	var box := BoxMesh.new()
	var sphere := SphereMesh.new()
	var use_multimesh := str(args.get("multimesh", "0")) == "1"
	var multimesh_nodes := {}
	for i in count:
		var s := exp(rng.randf_range(log(0.3), log(12.0)))
		var pos := Vector3(rng.randf_range(-extent, extent), s * 0.5, rng.randf_range(-extent, extent))
		var mat_i := rng.randi() % materials.size()
		var is_box := rng.randf() < 0.6
		if use_multimesh:
			if not multimesh_nodes.has(mat_i):
				var mm := MultiMesh.new()
				mm.transform_format = MultiMesh.TRANSFORM_3D
				mm.mesh = box
				mm.instance_count = count
				mm.visible_instance_count = 0
				var mmi := MultiMeshInstance3D.new()
				mmi.multimesh = mm
				mmi.material_override = materials[mat_i]
				mmi.custom_aabb = AABB(Vector3(-extent, 0, -extent), Vector3(extent * 2, 12, extent * 2))
				add_child(mmi)
				multimesh_nodes[mat_i] = mmi
			var mmi: MultiMeshInstance3D = multimesh_nodes[mat_i]
			var n := mmi.multimesh.visible_instance_count
			mmi.multimesh.set_instance_transform(n, Transform3D(Basis().scaled(Vector3.ONE * s), pos))
			mmi.multimesh.visible_instance_count = n + 1
		else:
			var mi := MeshInstance3D.new()
			mi.mesh = box if is_box else sphere
			mi.scale = Vector3.ONE * s
			mi.position = pos
			mi.material_override = materials[mat_i]
			if str(args.get("ignore", "0")) == "1":
				mi.ignore_small_object_culling = true
			add_child(mi)
	# Exempt automatically: a fixed size label far away.
	var label := Label3D.new()
	label.text = "far label"
	label.fixed_size = true
	label.pixel_size = 0.0005
	label.position = Vector3(0, 6, -3000)
	label.no_depth_test = true
	if str(args.get("nolabel", "0")) != "1":
		add_child(label)

	for i in 12:
		await get_tree().process_frame
	var objs := 0
	var draws := 0
	var times := []
	for i in 30:
		var t := Time.get_ticks_usec()
		await RenderingServer.frame_post_draw
		times.append((Time.get_ticks_usec() - t) / 1000.0)
		objs = int(RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_OBJECTS_IN_FRAME))
		draws = int(RenderingServer.get_rendering_info(RenderingServer.RENDERING_INFO_TOTAL_DRAW_CALLS_IN_FRAME))
	times.sort()
	var out := str(args.get("out", ""))
	if out != "":
		get_viewport().get_texture().get_image().save_png(out)
	print("RESULT minpx=", minpx, " far=", cam.far, " total=", count, " objects_drawn=", objs, " draw_calls=", draws, " frame_ms_median=", snappedf(times[times.size() / 2], 0.01), " frame_ms_min=", snappedf(times[0], 0.01))
	get_tree().quit()
