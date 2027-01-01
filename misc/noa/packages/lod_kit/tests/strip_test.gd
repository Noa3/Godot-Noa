extends SceneTree
## Tight impostor strips: the picture must be the same as with the full quad from every side, near and
## far, and the strips must cover clearly fewer pixels. Needs a renderer (software Vulkan is enough):
##   godot --rendering-driver vulkan --path misc/noa/packages/lod_kit -s tests/strip_test.gd -- [--out=/tmp/strips] [--method=mobile]
## Draws a pine, a sparse leafy tree (alpha-tested cards) and a floating island (full sphere), each twice
## (turned and scaled), from ten directions including straight above and below and from 3.6 to 120 radii away,
## once with the full quad and once with the strips. The strict check compares the strips with strips of the
## full width (same triangles, so the same mip levels): every pixel they cover that the tight ones lose is a
## real cut. Against the plain full quad a few pixels along the diagonal of the quad may differ (the mip level
## comes from screen-space derivatives, which differ at a triangle edge), so that bound is loose. A pass with
## show_area (every rasterized pixel white) counts the pixels the builds rasterize, and a last build with the
## default tight_min_pixels (plain quads below that size, strips above) is compared with the plain quad too.
## Prints RESULT: PASS or FAIL.

const Models := preload("res://tests/strip_models.gd")
const SIZE := 320
const BACKGROUND := Color(0.45, 0.55, 0.75)
var failures := 0
var out_dir := ""


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
	print(("ok:   " if ok else "FAIL: "), what)


enum Mode { FULL_QUAD, STRIPS, FLAT_STRIPS, SPLIT }


func _view(atlas: ImpostorAtlas, near: Array[Mesh], transforms: Array[Transform3D], variants: PackedInt32Array, mode: Mode, area: bool) -> Dictionary:
	var viewport := SubViewport.new()
	viewport.size = Vector2i(SIZE, SIZE)
	viewport.world_3d = World3D.new()
	viewport.msaa_3d = Viewport.MSAA_DISABLED
	viewport.screen_space_aa = Viewport.SCREEN_SPACE_AA_DISABLED
	viewport.render_target_update_mode = SubViewport.UPDATE_ALWAYS
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0) if area else BACKGROUND
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color(0.5, 0.5, 0.5)
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	viewport.world_3d.environment = env
	var camera := Camera3D.new()
	camera.fov = 35.0
	viewport.add_child(camera)
	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-50, 30, 0)
	viewport.add_child(sun)
	var forest := LodForest.new()
	forest.atlas = atlas
	forest.near_meshes = near
	forest.switch_start = 0.0
	forest.switch_end = 0.0
	forest.far_start = 0.0
	forest.far_end = 0.0
	forest.near_casts_shadows = false
	forest.tight_impostors = mode != Mode.FULL_QUAD
	forest.tight_min_pixels = 64.0 if mode == Mode.SPLIT else 0.0  # the others: strips at every size
	forest.debug_full_width_strips = mode == Mode.FLAT_STRIPS
	viewport.add_child(forest)
	root.add_child(viewport)
	forest.build(transforms, variants)
	if area:
		for material in forest.get_impostor_materials():
			material.set_shader_parameter("show_area", 1.0)
	return {"viewport": viewport, "camera": camera, "forest": forest}


func _count(image: Image, area: bool) -> int:
	var n := 0
	for y in image.get_height():
		for x in image.get_width():
			var c := image.get_pixel(x, y)
			if area:
				if c.r > 0.5:
					n += 1
			elif absf(c.r - BACKGROUND.r) + absf(c.g - BACKGROUND.g) + absf(c.b - BACKGROUND.b) > 0.05:
				n += 1
	return n


## [different pixels, first one, pixels drawn with the full quad but missing with strips]. Pixels along the
## diagonal of the two triangles of a quad may differ a little: the mip level comes from screen-space
## derivatives, which differ at a triangle edge. Missing pixels must not exist.
func _diff(a: Image, b: Image) -> Array:
	var n := 0
	var lost := 0
	var first := Vector2i(-1, -1)
	for y in a.get_height():
		for x in a.get_width():
			var ca := a.get_pixel(x, y)
			var cb := b.get_pixel(x, y)
			if absf(ca.r - cb.r) + absf(ca.g - cb.g) + absf(ca.b - cb.b) > 0.02:
				n += 1
				if first.x < 0:
					first = Vector2i(x, y)
				if absf(cb.r - BACKGROUND.r) + absf(cb.g - BACKGROUND.g) + absf(cb.b - BACKGROUND.b) < 0.05:
					lost += 1
	return [n, first, lost]


## Pixels the full-width strips draw and the tight ones do not, split by whether the tight strips rasterized the
## pixel at all (from their show_area picture): [lost outside the strips, lost inside them]. A pixel outside was
## removed by the width of the strips, a cut. One inside was shaded and then discarded by the alpha test, which
## the width cannot cause (the triangles are the same): a rounding difference of the derivatives or of the
## filter on that GPU.
func _lost_split(flat: Image, tight: Image, tight_area: Image) -> Array:
	var outside := 0
	var inside := 0
	var far := 0  # of the outside ones: the farthest from the strips' area (pixels along the row)
	for y in flat.get_height():
		for x in flat.get_width():
			var cf := flat.get_pixel(x, y)
			var ct := tight.get_pixel(x, y)
			if absf(cf.r - BACKGROUND.r) + absf(cf.g - BACKGROUND.g) + absf(cf.b - BACKGROUND.b) > 0.05 \
					and absf(ct.r - BACKGROUND.r) + absf(ct.g - BACKGROUND.g) + absf(ct.b - BACKGROUND.b) < 0.05:
				if tight_area.get_pixel(x, y).r > 0.5:
					inside += 1
				else:
					outside += 1
					var reach := 1
					while reach < 40 and (x - reach < 0 or tight_area.get_pixel(x - reach, y).r < 0.5) \
							and (x + reach >= flat.get_width() or tight_area.get_pixel(x + reach, y).r < 0.5):
						reach += 1
					far = maxi(far, reach)
	return [outside, inside, far]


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
	var models: Array[Node3D] = [Models.make_pine(), Models.make_leafy(), Models.make_island()]
	for m in models:
		root.add_child(m)
	var atlas: ImpostorAtlas = await ImpostorBaker.bake(root, models, 8, 96, 1, Callable(), {"sphere": [false, false, true], "page_frames": 8})
	for m in models:
		m.queue_free()
	await process_frame
	check(atlas.has_strips(), "the baker stores strips (%d bytes, %d bands)" % [atlas.strips.size(), atlas.strip_bands])
	print("renderer: ", RenderingServer.get_current_rendering_method())
	var near: Array[Mesh] = []
	for i in 3:
		near.append(LodForest.convert_mesh(ArrayMesh.new(), 10.0))  # nothing: the near layer stays empty
	# two instances of every model: plain, and turned and scaled
	var transforms: Array[Transform3D] = []
	var variants := PackedInt32Array()
	var centers: Array[Vector3] = []
	var radii: Array[float] = []
	var n := 0
	for v in 3:
		for config in 2:
			var basis := Basis.IDENTITY if config == 0 else Basis.from_euler(Vector3(0, deg_to_rad(37.0 + v * 50.0), 0)).scaled(Vector3.ONE * 1.35)
			var t := Transform3D(basis, Vector3(n * 400.0, 0, 0))
			transforms.append(t)
			variants.append(v)
			centers.append(t * (atlas.variants[v].center as Vector3))
			radii.append(float(atlas.variants[v].radius) * basis.y.length())
			n += 1
	var full_lit := _view(atlas, near, transforms, variants, Mode.FULL_QUAD, false)
	var tight_lit := _view(atlas, near, transforms, variants, Mode.STRIPS, false)
	var flat_lit := _view(atlas, near, transforms, variants, Mode.FLAT_STRIPS, false)
	var split_lit := _view(atlas, near, transforms, variants, Mode.SPLIT, false)
	var full_area := _view(atlas, near, transforms, variants, Mode.FULL_QUAD, true)
	var tight_area := _view(atlas, near, transforms, variants, Mode.STRIPS, true)
	check((split_lit.forest as LodForest).get_impostor_materials().size() == 2, "tight_min_pixels > 0 makes two materials (strips and plain quad)")
	check((tight_lit.forest as LodForest).get_impostor_material().get_shader_parameter("strip_bands") == float(atlas.strip_bands), "the forest draws with strips")
	check((tight_lit.forest as LodForest).get_impostor_material().get_shader_parameter("parallax_min_px") == 24.0, "parallax_min_pixels = -1 means 24 px for an atlas with strips")
	check((full_lit.forest as LodForest).get_impostor_material().get_shader_parameter("strip_bands") == null, "tight_impostors = false draws the plain quad")
	# [distance in radii of the bounding sphere, elevation (degrees), azimuth (degrees)]
	var poses := [[3.6, 0.0, 10.0], [4.5, 30.0, 100.0], [5.5, 60.0, 200.0], [8.0, 85.0, 300.0], [12.0, 89.7, 20.0],
			[4.0, -30.0, 50.0], [6.0, -60.0, 150.0], [10.0, -89.7, 260.0], [40.0, 10.0, 250.0], [120.0, -20.0, 330.0]]
	var rng := RandomNumberGenerator.new()
	rng.seed = 99
	for i in 20:  # more directions: random, near enough to fill a good part of the picture
		poses.append([rng.randf_range(3.6, 9.0), rng.randf_range(-82.0, 82.0), rng.randf_range(0.0, 360.0)])
	var total_full := 0
	var total_tight := 0
	var worst := 0
	var worst_cut := 0
	var worst_inside := 0
	var worst_flat := 0
	var ratio_big := []
	var step := 0
	for i in centers.size():
		for pose in poses:
			var dir := Vector3(cos(deg_to_rad(pose[1])) * cos(deg_to_rad(pose[2])), sin(deg_to_rad(pose[1])), cos(deg_to_rad(pose[1])) * sin(deg_to_rad(pose[2])))
			var at: Vector3 = centers[i] + dir * float(pose[0]) * radii[i]
			for view: Dictionary in [full_lit, tight_lit, flat_lit, split_lit, full_area, tight_area]:
				var camera: Camera3D = view.camera
				var up := Vector3.UP if absf(dir.y) < 0.99 else Vector3.FORWARD
				camera.look_at_from_position(at, centers[i], up)
			LodGlobals.set_camera(at)
			for f in 3:
				await RenderingServer.frame_post_draw
			var a: Image = full_lit.viewport.get_texture().get_image()
			var b: Image = tight_lit.viewport.get_texture().get_image()
			var fl: Image = flat_lit.viewport.get_texture().get_image()
			var sp: Image = split_lit.viewport.get_texture().get_image()
			var pa: Image = full_area.viewport.get_texture().get_image()
			var pb: Image = tight_area.viewport.get_texture().get_image()
			var drawn := _count(a, false)
			var area_full := _count(pa, true)
			var area_tight := _count(pb, true)
			var d := _diff(a, b)
			var cut := _diff(fl, b)  # the strict one: same triangles, only the width differs
			var gained: int = _diff(b, fl)[2]  # drawn with the tight strips but not with the wide ones: pure rounding
			var lost_split := _lost_split(fl, b, pb)
			var flat := _diff(a, fl)  # what the triangles alone do to the picture (no cut by construction)
			var split := _diff(a, sp)
			var label := "instance %d pose %s" % [i, pose]
			check(drawn > 5, "%s: the impostor is drawn (%d pixels)" % [label, drawn])
			# A cut is a pixel that the full-width strips draw and the tight strips do not even rasterize. One that
			# they rasterized and the alpha test then discarded is not caused by the width (same triangles): on real
			# GPUs a few single pixels flip there in both directions (derivatives and filtering are not bit-exact
			# between the two triangulations), so these are counted against the flips in the other direction.
			check(lost_split[0] == 0, "%s: nothing is cut off by the strips (%d pixels outside the strips' area, up to %d px away from it, first %s)" % [label, lost_split[0], lost_split[2], cut[1]])
			check(lost_split[1] <= gained + 6, "%s: few pixels flip to discarded inside the strips (%d lost inside, %d gained)" % [label, lost_split[1], gained])
			worst_inside = maxi(worst_inside, lost_split[1])
			# Colour differences (not lost pixels) between two triangulations of the same quad: on real GPUs the mip
			# level of a pixel at the edge of a narrow strip differs by rounding in sparse alpha-tested foliage.
			# No cut is involved (checked above), so the limit follows the drawn pixels (3 %, at least 16).
			check(cut[0] <= maxi(16, drawn * 3 / 100), "%s: strips change next to no pixel of the full-width strips (%d differ)" % [label, cut[0]])
			check(d[2] <= 6 and d[0] <= maxi(16, drawn * 3 / 100), "%s: about the picture of the plain quad (%d of %d pixels differ, %d missing; flat strips alone: %d)" % [label, d[0], drawn, d[2], flat[0]])
			check(split[2] <= 6 and split[0] <= maxi(16, drawn * 3 / 100), "%s: the split build looks like the plain quad (%d differ, %d missing)" % [label, split[0], split[2]])
			check(area_tight <= area_full, "%s: strips rasterize no more pixels (%d against %d)" % [label, area_tight, area_full])
			worst = maxi(worst, d[0])
			worst_cut = maxi(worst_cut, cut[2])
			worst_flat = maxi(worst_flat, flat[0])
			total_full += area_full
			total_tight += area_tight
			var sphere: bool = i >= 4  # the island variant is baked for the full sphere
			if pose[0] <= 9.0 and pose[1] < 75.0 and (sphere and pose[1] > -75.0 or pose[1] > 1.0):
				ratio_big.append(float(area_tight) / maxf(area_full, 1.0))
			if out_dir != "" and (cut[0] > 0 or d[0] > 12 or step % 12 == 0):
				DirAccess.make_dir_recursive_absolute(out_dir)
				a.save_png("%s/s%02d_full.png" % [out_dir, step])
				b.save_png("%s/s%02d_tight.png" % [out_dir, step])
				fl.save_png("%s/s%02d_flat.png" % [out_dir, step])
				pa.save_png("%s/s%02d_area_full.png" % [out_dir, step])
				pb.save_png("%s/s%02d_area_tight.png" % [out_dir, step])
			step += 1
	var mean_ratio := 0.0
	for r: float in ratio_big:
		mean_ratio += r
	mean_ratio /= maxf(ratio_big.size(), 1.0)
	print("rasterized pixels: full quad %d, strips %d (%.0f %%); big impostors where strips apply (%d views): strips %.0f %% of the quad" % [total_full, total_tight, 100.0 * total_tight / maxf(total_full, 1.0), ratio_big.size(), 100.0 * mean_ratio])
	print("worst: %d pixels differ from the plain quad (%d of them from the triangles alone), %d pixels lost against full-width strips (up to %d of them inside the rasterized area)" % [worst, worst_flat, worst_cut, worst_inside])
	check(total_tight < total_full * 0.8, "strips rasterize clearly fewer pixels")
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)
