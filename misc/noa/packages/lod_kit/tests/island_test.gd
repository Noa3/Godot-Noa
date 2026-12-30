extends SceneTree
## Floating island seen from above, from the side and from below: the impostor must look like the model.
## Needs a renderer (software Vulkan is enough), not --headless:
##   godot --rendering-driver vulkan --path misc/noa/packages/lod_kit -s tests/island_test.gd -- [--out=/tmp/island]
## Bakes a floating island (disc with grass, rock cone below, trees on top, hanging roots below), draws
## the model and the impostor from the same camera and compares the silhouettes. Prints RESULT: PASS or FAIL.

const SIZE := 192
var failures := 0
var out_dir := ""


func _material(color: Color) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.albedo_color = color
	return m


func _add(parent: Node3D, mesh: Mesh, color: Color, at: Vector3, rot := Vector3.ZERO) -> void:
	var node := MeshInstance3D.new()
	node.mesh = mesh
	node.material_override = _material(color)
	node.position = at
	node.rotation_degrees = rot
	parent.add_child(node)


func _cone(top: float, bottom: float, height: float) -> CylinderMesh:
	var c := CylinderMesh.new()
	c.top_radius = top
	c.bottom_radius = bottom
	c.height = height
	c.radial_segments = 12
	c.rings = 1
	return c


func make_island() -> Node3D:
	var island := Node3D.new()
	_add(island, _cone(6.0, 6.0, 0.6), Color(0.25, 0.6, 0.2), Vector3(0, 0.3, 0))  # grass disc
	_add(island, _cone(6.0, 0.6, 5.0), Color(0.45, 0.35, 0.28), Vector3(0, -2.5, 0))  # rock below
	var rng := RandomNumberGenerator.new()
	rng.seed = 7
	for i in 9:  # trees
		var a := rng.randf() * TAU
		var r := rng.randf_range(0.5, 5.0)
		var p := Vector3(cos(a) * r, 0.6, sin(a) * r)
		_add(island, _cone(0.1, 0.1, 1.2), Color(0.4, 0.25, 0.12), p + Vector3(0, 0.6, 0))
		_add(island, _cone(0.0, 1.0, 2.4), Color(0.1, 0.45, 0.15), p + Vector3(0, 2.4, 0))
	for i in 8:  # hanging roots
		var a := rng.randf() * TAU
		var r := rng.randf_range(0.5, 3.0)
		_add(island, _cone(0.25, 0.0, 4.0), Color(0.5, 0.3, 0.2), Vector3(cos(a) * r, -5.0 - 1.0, sin(a) * r))
	return island


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
	print(("ok:   " if ok else "FAIL: "), what)


func _initialize() -> void:
	if DisplayServer.get_name() == "headless":
		print("SKIP: needs a renderer")
		quit(0)
		return
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--out="):
			out_dir = arg.trim_prefix("--out=")
	await process_frame
	LodGlobals.declare()
	var island := make_island()
	root.add_child(island)
	# --- bake: full sphere, and for comparison the first format's upper hemisphere only
	var sphere_atlas: ImpostorAtlas = await ImpostorBaker.bake(root, [island], 8, 96, 1, Callable(), {"sphere": true, "page_frames": 8})
	var hemi_atlas: ImpostorAtlas = await ImpostorBaker.bake(root, [island], 8, 96, 1, Callable(), {"sphere": false, "depth": false, "page_frames": 8})
	island.queue_free()
	await process_frame
	if OS.get_cmdline_user_args().has("--noparallax"):
		sphere_atlas.variants[0]["parallax"] = 0.0
	print(sphere_atlas.variants[0].center, " ", sphere_atlas.variants[0].radius, " ", sphere_atlas.variants[0].height)
	if out_dir != "":
		sphere_atlas.albedo.get_layer_data(0).save_png(out_dir + "_page_albedo.png")
		sphere_atlas.normal.get_layer_data(0).save_png(out_dir + "_page_normal.png")
	check(sphere_atlas.get_frame_count() == 64, "sphere atlas has 64 views")
	var poses := {
		"above": Vector3(0, 40, 60),
		"side": Vector3(0, 0, 70),
		"below": Vector3(0, -40, 60),
		"below_steep": Vector3(10, -70, 20),
	}
	var iou_sphere := {}
	var iou_hemi := {}
	for pose: String in poses:
		var cam: Vector3 = poses[pose]
		var model := await _render(cam, null, null)
		var imp_s := await _render(cam, sphere_atlas, "sphere")
		var imp_h := await _render(cam, hemi_atlas, "hemi")
		iou_sphere[pose] = _iou(model, imp_s)
		iou_hemi[pose] = _iou(model, imp_h)
		if out_dir != "":
			model.save_png("%s_%s_model.png" % [out_dir, pose])
			imp_s.save_png("%s_%s_sphere.png" % [out_dir, pose])
			imp_h.save_png("%s_%s_hemi.png" % [out_dir, pose])
		print("%-12s silhouette overlap: sphere %.3f, upper hemisphere only %.3f; color difference sphere %.4f" % [pose, iou_sphere[pose], iou_hemi[pose], _color_diff(model, imp_s)])
		check(iou_sphere[pose] > 0.80, "sphere impostor matches the model from %s" % pose)
	check(iou_hemi["below"] < iou_sphere["below"] - 0.1, "the hemisphere format is clearly worse from below")
	# --- sparse: only the views a camera above the island can use; below it falls back to the nearest baked view
	var positions := PackedVector3Array()
	for a in 9:  # a camera that moves on a 80 degree arc, 30 to 60 m high
		var az := deg_to_rad(-40.0 + a * 10.0)
		for h in [30.0, 45.0, 60.0]:
			positions.append(Vector3(sin(az) * 60.0, h, cos(az) * 60.0))
	var mask := ImpostorMath.views_from_positions(positions, 8, true)
	var used := 0
	for b in mask:
		used += b
	var island2 := make_island()
	root.add_child(island2)
	var sparse: ImpostorAtlas = await ImpostorBaker.bake(root, [island2], 8, 96, 1, Callable(), {"sphere": true, "views": [mask], "margin": 1})
	island2.queue_free()
	var model_above := await _render(poses["above"], null, null)
	var sparse_above := await _render(poses["above"], sparse, "sparse")
	var kept := float(sparse.get_frame_count()) / 64.0
	print("sparse atlas keeps %d of 64 views (%.0f%%)" % [sparse.get_frame_count(), kept * 100.0])
	check(sparse.get_frame_count() < 40, "sparse atlas is smaller")
	check(_iou(model_above, sparse_above) > 0.80, "sparse atlas still matches from where the camera can be")
	var sparse_below := await _render(poses["below"], sparse, "sparse")
	check(_iou(await _render(poses["below"], null, null), sparse_below) > 0.0, "sparse atlas does not crash and falls back from an unbaked side")
	# --- atlases with normals linearised twice (baked in Compatibility before 1.1.2) are recognized
	check(not sphere_atlas.normals_look_dark(), "a correctly baked atlas is not reported as dark")
	check(not sphere_atlas.baked_by.is_empty(), "the baker records renderer and version")
	var dark := ImpostorAtlas.new()
	dark.albedo = sphere_atlas.albedo
	var dark_pages: Array[Image] = []
	var normal_page: Image = sphere_atlas.normal.get_layer_data(0)
	for y in normal_page.get_height():
		for x in normal_page.get_width():
			var c := normal_page.get_pixel(x, y)
			normal_page.set_pixel(x, y, Color(pow(c.r, 2.2), pow(c.g, 2.2), pow(c.b, 2.2), c.a))
	dark_pages.append(normal_page)
	dark.normal = Texture2DArray.new()
	dark.normal.create_from_images(dark_pages)
	check(dark.normals_look_dark(), "darkened normals are reported")
	# --- block compression (BC7): about 4 times smaller pages, same picture
	var island3 := make_island()
	root.add_child(island3)
	var packed: ImpostorAtlas = await ImpostorBaker.bake(root, [island3], 8, 96, 1, Callable(), {"sphere": true, "compress": Image.COMPRESS_BPTC})
	island3.queue_free()
	var raw_bytes: int = sphere_atlas.albedo.get_layer_data(0).get_data().size()
	var packed_layer: Image = packed.albedo.get_layer_data(0)
	var packed_bytes: int = packed_layer.get_data().size()
	print("page bytes: raw %d, BC7 %d (format %d)" % [raw_bytes, packed_bytes, packed_layer.get_format()])
	if packed_layer.is_compressed() or RenderingServer.get_current_rendering_method() != "gl_compatibility":
		check(packed_bytes * 3 < raw_bytes, "compressed page is at least 3 times smaller")
	else:
		# The Compatibility renderer hands the layer back decompressed; the size cannot be read from the texture.
		print("note: the renderer returns the compressed page as RGBA, size check skipped")
	var packed_img := await _render(poses["below"], packed, "packed")
	check(_iou(await _render(poses["below"], null, null), packed_img) > 0.8, "compressed atlas still matches the model")
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


## Renders the island model (atlas == null) or its impostor from [param cam] looking at the origin.
func _render(cam: Vector3, atlas: ImpostorAtlas, _label: Variant) -> Image:
	var world := World3D.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0)
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.7, 0.7, 0.7)
	world.environment = env
	var viewport := SubViewport.new()
	viewport.size = Vector2i(SIZE, SIZE)
	viewport.world_3d = world
	viewport.msaa_3d = Viewport.MSAA_DISABLED
	viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	var camera := Camera3D.new()
	camera.fov = 30.0
	viewport.add_child(camera)
	camera.look_at_from_position(cam, Vector3.ZERO)
	var light := DirectionalLight3D.new()
	light.rotation_degrees = Vector3(-50, 30, 0)
	viewport.add_child(light)
	if atlas == null:
		var island := make_island()
		viewport.add_child(island)
	else:
		var multi := MultiMesh.new()
		multi.transform_format = MultiMesh.TRANSFORM_3D
		multi.use_custom_data = true
		var quad := QuadMesh.new()
		quad.size = Vector2.ONE
		multi.mesh = quad
		multi.instance_count = 1
		multi.set_instance_transform(0, Transform3D.IDENTITY)
		multi.set_instance_custom_data(0, Color(0, 0, 0, 0))
		var instance := MultiMeshInstance3D.new()
		instance.multimesh = multi
		instance.material_override = atlas.make_material(Vector4(0, 0, 0, 0))
		instance.custom_aabb = AABB(Vector3(-20, -20, -20), Vector3(40, 40, 40))
		viewport.add_child(instance)
	root.add_child(viewport)
	LodGlobals.set_camera(cam)
	for i in 4:
		await RenderingServer.frame_post_draw
	var image := viewport.get_texture().get_image()
	viewport.queue_free()
	return image


func _mask(image: Image) -> PackedByteArray:
	var m := PackedByteArray()
	m.resize(SIZE * SIZE)
	for y in SIZE:
		for x in SIZE:
			var c := image.get_pixel(x, y)
			m[x + y * SIZE] = 1 if (c.r + c.g + c.b) > 0.04 else 0
	return m


func _color_diff(a: Image, b: Image) -> float:
	var total := 0.0
	var n := 0
	for y in SIZE:
		for x in SIZE:
			var ca := a.get_pixel(x, y)
			var cb := b.get_pixel(x, y)
			if (ca.r + ca.g + ca.b) > 0.04 and (cb.r + cb.g + cb.b) > 0.04:
				total += absf(ca.r - cb.r) + absf(ca.g - cb.g) + absf(ca.b - cb.b)
				n += 1
	return total / maxf(n, 1) / 3.0


func _iou(a: Image, b: Image) -> float:
	var ma := _mask(a)
	var mb := _mask(b)
	var both := 0
	var either := 0
	for i in ma.size():
		if ma[i] == 1 and mb[i] == 1:
			both += 1
		if ma[i] == 1 or mb[i] == 1:
			either += 1
	return float(both) / maxf(either, 1)
