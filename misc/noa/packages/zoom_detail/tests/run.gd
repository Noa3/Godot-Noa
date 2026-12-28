extends SceneTree
## CPU-only checks of the Zoom Detail Kit, no window and no GPU needed:
##   godot --headless --path misc/noa/packages/zoom_detail -s tests/run.gd
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1. The pictures and the shader checks are in
## tests/shots.gd, precision.gd, cost.gd and fidelity.gd (they need a renderer).

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	test_plan_zoom()
	test_demo_meshes()
	test_frame_focus()
	test_anchor_split()
	test_strands()
	test_cheap_skin()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


func test_plan_zoom() -> void:
	var height := 720.0
	for f in [1e-3, 1e-4, 1e-5, 1e-6, 1e-8]:
		var plan := ZoomSurface.plan_zoom(f, height)
		# The pixel size of the resulting view: 2 d tan(fov/2) / H.
		var got := 2.0 * plan.x * tan(deg_to_rad(plan.y * 0.5)) / height
		check(absf(got / f - 1.0) < 1e-6, "plan_zoom pixel size for %s (got %s)" % [f, got])
		check(plan.x >= 0.05 - 1e-9 and plan.x <= 1.5 + 1e-9, "plan_zoom distance in range for %s" % f)
	for kind in [ZoomSurface.Kind.FABRIC, ZoomSurface.Kind.SKIN]:
		check(ZoomSurface.MIN_PIXEL_SIZE.has(kind) and ZoomSurface.MIN_PIXEL_SIZE[kind] > 0.0, "a minimum pixel size for every kind")
	var far := ZoomSurface.plan_zoom(1e-3, height)
	var near := ZoomSurface.plan_zoom(1e-8, height)
	check(near.y < far.y, "the lens narrows when zooming in")
	check(absf(near.x - 0.05) < 1e-6, "the dolly stops at the minimum distance")
	check(near.y < 0.01, "a 10 nm pixel needs a hundredth of a degree (got %s)" % near.y)


func test_demo_meshes() -> void:
	for mesh in [ZoomDemoMeshes.cloth(), ZoomDemoMeshes.skin()]:
		var arrays: Array = mesh.surface_get_arrays(0)
		var uvs: PackedVector2Array = arrays[Mesh.ARRAY_TEX_UV]
		check(arrays[Mesh.ARRAY_TANGENT] != null, "mesh has tangents")
		var lo := Vector2(1e9, 1e9)
		var hi := Vector2(-1e9, -1e9)
		for uv in uvs:
			lo = lo.min(uv)
			hi = hi.max(uv)
		check(lo.x >= 0.0 and lo.y >= 0.0 and hi.x <= 1.0 and hi.y <= 1.0, "UV in 0..1")


func test_frame_focus() -> void:
	for kind in [ZoomSurface.Kind.FABRIC, ZoomSurface.Kind.SKIN]:
		var surface := ZoomSurface.new()
		surface.kind = kind
		surface.mesh = ZoomDemoMeshes.cloth() if kind == ZoomSurface.Kind.FABRIC else ZoomDemoMeshes.skin()
		surface.auto_update = false
		root.add_child(surface)
		var camera := Camera3D.new()
		root.add_child(camera)
		camera.current = true
		for d in [1.0, 0.2, 0.05]:
			check(surface.frame_focus(camera, 0.4, 0.6, d, 20.0), "frame_focus finds the UV point")
			surface.update_from_camera(camera)
			check(surface.has_focus, "the ray through the screen center hits the surface at distance %s" % d)
			var relative: Vector3 = camera.global_transform.affine_inverse() * (surface.global_transform * surface_point(surface, 0.4, 0.6))
			check(absf(-relative.z / d - 1.0) < 1e-3, "the focus point is %s m in front of the camera (got %s)" % [d, -relative.z])
			check(absf(relative.x) < 1e-4 * d + 1e-7 and absf(relative.y) < 1e-4 * d + 1e-7, "the focus point is on the optical axis")
		surface.queue_free()
		camera.queue_free()


func surface_point(surface: ZoomSurface, u: float, v: float) -> Vector3:
	return surface._point_for_uv(u, v)["point"]


func test_anchor_split() -> void:
	# The anchor is (cell x, cell y, local x, local y) of band 0: cell + local is the UV position in band cells,
	# the cell is wrapped into 0..524288 and the local part is a fraction.
	for kind in [ZoomSurface.Kind.FABRIC, ZoomSurface.Kind.SKIN]:
		var surface := ZoomSurface.new()
		surface.kind = kind
		surface.mesh = ZoomDemoMeshes.cloth() if kind == ZoomSurface.Kind.FABRIC else ZoomDemoMeshes.skin()
		surface.auto_update = false
		surface.uv_scale_m = 4000.0 # a huge surface: many cells, so the wrap matters
		root.add_child(surface)
		var camera := Camera3D.new()
		root.add_child(camera)
		camera.current = true
		surface.scale = Vector3.ONE
		surface.frame_focus(camera, 0.3, 0.7, 0.2)
		surface.update_from_camera(camera)
		check(surface.has_focus, "focus on a large surface")
		var anchor: Vector4 = surface.get_zoom_material().get_shader_parameter("zoom_anchor")
		var t0: float = ZoomSurface.BAND0[kind]
		var cells_x: float = surface.focus_uv_x * surface.uv_scale_m / t0
		check(anchor.z >= 0.0 and anchor.z < 1.0 and anchor.w >= 0.0 and anchor.w < 1.0, "local part is a fraction")
		check(anchor.x >= 0.0 and anchor.x < 524288.0 and anchor.y >= 0.0 and anchor.y < 524288.0, "cell is in the wrap range")
		check(absf(fposmod(anchor.x + anchor.z - cells_x, 524288.0)) < 1e-6 or absf(fposmod(anchor.x + anchor.z - cells_x, 524288.0) - 524288.0) < 1e-6, "cell + local is the UV position (%s vs %s)" % [anchor.x + anchor.z, cells_x])
		surface.queue_free()
		camera.queue_free()


func test_strands() -> void:
	# The hash is the shader's zoom_hash: this value comes from an independent implementation of the same function.
	check(ZoomStrands.hash32(5, 7, 51) == 3336813827, "strand hash equals the shader hash")
	check(ZoomStrands.rand_cell(5 + 524288, 7, 51) == ZoomStrands.rand_cell(5, 7, 51), "cell indices wrap like the shader's")
	var st := {"yarn_height": 0.00011, "yarn_radius": 0.00018, "yarn_width": 0.86, "weave": 1, "density": 0.7, "length_scale": 1.0}
	var a := ZoomStrands.plan_fabric(0.2015, 0.2008, 0.0015, 1500, st)
	var b := ZoomStrands.plan_fabric(0.2015, 0.2008, 0.0015, 1500, st)
	check(a.size() > 20, "fibres are found around a focus (got %d)" % a.size())
	check(a == b, "the same focus gives the same fibres")
	# A shifted window sees the same fibres in the overlap: placement depends on the position only.
	var shifted := ZoomStrands.plan_fabric(0.2019, 0.2008, 0.0015, 100000, st)
	var all_a := ZoomStrands.plan_fabric(0.2015, 0.2008, 0.0015, 100000, st)
	var keyed := {}
	for d in shifted:
		keyed["%.12f,%.12f" % [d["s"], d["t"]]] = d["length"]
	var overlap := 0
	for d in all_a:
		var dx: float = d["s"] - 0.2019
		var dy: float = d["t"] - 0.2008
		if dx * dx + dy * dy < 0.0015 * 0.0015:
			overlap += 1
			check(keyed.has("%.12f,%.12f" % [d["s"], d["t"]]), "a fibre in the overlap of two windows is in both")
	check(overlap > 5, "the two windows overlap in fibres (got %d)" % overlap)
	# Budget: the nearest fibres are kept.
	var small := ZoomStrands.plan_fabric(0.2015, 0.2008, 0.0015, 10, st)
	check(small.size() == 10, "the budget limits the count")
	check(small[9]["d2"] <= a[10]["d2"] + 1e-18, "the budget keeps the nearest fibres")
	check(ZoomStrands.plan_fabric(0.2015, 0.2008, 0.0015, 0, st).is_empty(), "budget 0 gives nothing")
	for d in a:
		var h: float = d["height"]
		check(h > -2.0 * st["yarn_height"] and h < st["yarn_height"] + st["yarn_radius"] * 1.2, "a fibre root sits on the fabric surface (height %s)" % h)
		check(absf((d["dir"] as Vector2).length() - 1.0) < 1e-5, "direction is a unit vector")
		check(d["radius"] > 0.5e-6 and d["radius"] < 4e-6 and d["length"] > 30e-6 and d["length"] < 400e-6, "fibre size in range")
	# Off by default, and nothing is built without a focus.
	var node := ZoomStrands.new()
	check(not node.enabled, "strands are off by default")
	check(node.get_strand_count() == 0, "no strands before use")
	node.free()
	var mesh := ZoomStrands.make_strand_mesh()
	check(mesh.get_surface_count() == 1, "strand mesh has one surface")


func test_cheap_skin() -> void:
	var skin := ZoomSurface.new()
	skin.kind = ZoomSurface.Kind.SKIN
	check(skin.screen_space_scattering, "screen-space scattering is on by default")
	var normal_code := skin.get_zoom_material().shader.code
	check(not normal_code.contains("#define ZOOM_NO_SSS") and normal_code.contains("#ifndef ZOOM_NO_SSS"), "the skin shader has the compile-time switch")
	skin.screen_space_scattering = false
	var cheap_code := skin.get_zoom_material().shader.code
	check(cheap_code.begins_with("#define ZOOM_NO_SSS"), "cheap skin defines ZOOM_NO_SSS")
	check(cheap_code.contains("res://addons/zoom_detail/shaders/zoom_common.gdshaderinc"), "cheap skin includes the common code by full path")
	skin.free()
