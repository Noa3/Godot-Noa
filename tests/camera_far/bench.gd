extends Node3D

# Usage (window needed): godot ... -- --case=zfight|cost [--near=0.05 --far=4000] ...
# Prints "RESULT ..." lines.
#
# zfight: two opaque unshaded planes, the red one a gap g above (and, as a second picture, below) the gray one, seen at
#         grazing angle at distance d. For every (near, far, d) it finds the smallest gap g that is drawn in the right order
#         in both pictures (>= 98 % of the center pixels right).
# cost:   many boxes spread over a big area; counts what is drawn and measures the frame time with a tiny viewport.

var case_name := "zfight"
var args := {}
var cam: Camera3D
var ground: MeshInstance3D
var overlay: MeshInstance3D


func _ready() -> void:
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--") and "=" in a:
			args[a.substr(2, a.find("=") - 2)] = a.substr(a.find("=") + 1)
	case_name = args.get("case", "zfight")
	print("RESULT renderer=", RenderingServer.get_current_rendering_method(), " driver=", RenderingServer.get_current_rendering_driver_name(), " double=", OS.has_feature("double"))
	await get_tree().process_frame
	match case_name:
		"zfight":
			await _zfight()
		"cost":
			await _cost()
		"scene":
			await _scene()
		"farlayer":
			await _farlayer()
		"farshift":
			await _farshift()
	get_tree().quit()


func _unshaded(c: Color) -> StandardMaterial3D:
	var m := StandardMaterial3D.new()
	m.shading_mode = BaseMaterial3D.SHADING_MODE_UNSHADED
	m.albedo_color = c
	return m


func _grab() -> Image:
	await RenderingServer.frame_post_draw
	await RenderingServer.frame_post_draw
	return get_viewport().get_texture().get_image()


func _red_fraction(img: Image) -> float:
	var w := img.get_width()
	var h := img.get_height()
	var red := 0
	var n := 0
	for y in range(h / 4, h * 3 / 4):
		for x in range(w / 4, w * 3 / 4):
			var c := img.get_pixel(x, y)
			n += 1
			if c.r > c.g + 0.2:
				red += 1
	return float(red) / n


func _zfight() -> void:
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0, 0, 0.3)
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	ground = MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(1, 1)
	ground.mesh = pm
	ground.material_override = _unshaded(Color(0.5, 0.5, 0.5))
	add_child(ground)
	overlay = MeshInstance3D.new()
	overlay.mesh = pm
	overlay.material_override = _unshaded(Color(0.9, 0.1, 0.1))
	add_child(overlay)
	cam = Camera3D.new()
	cam.fov = 10.0
	add_child(cam)
	cam.current = true
	var nears: Array = str(args.get("nears", "0.05,0.1,0.2,0.5,1,5")).split(",")
	var fars: Array = str(args.get("fars", "200,4000,20000,100000")).split(",")
	var dists: Array = str(args.get("dists", "20,200,2000,10000")).split(",")
	var gaps := [0.00002, 0.00005, 0.0002, 0.0005, 0.001, 0.002, 0.005, 0.01, 0.02, 0.05, 0.1, 0.2, 0.5, 1.0, 2.0, 5.0]
	for d_s in dists:
		var d := float(d_s)
		# The planes are big enough to fill the picture at this distance.
		var size := d * 6.0
		(pm as PlaneMesh).size = Vector2(size, size)
		ground.position = Vector3(0, 0, -d)
		for far_s in fars:
			var far := float(far_s)
			if d * 1.3 > far:
				continue
			var row := ""
			for near_s in nears:
				var near := float(near_s)
				cam.near = near
				cam.far = far
				# Camera above the ground, looking at the ground point at distance d (grazing angle about 14 degrees).
				var h := d * 0.25
				cam.position = Vector3(0, h, 0)
				cam.look_at(Vector3(0, 0, -d), Vector3.UP)
				var found := -1.0
				# A gap counts as resolved only if BOTH orders come out right: red plane above the gray one shows red, red plane
				# below it shows gray. (If only one order were tested, a tie in depth could always be won by the plane drawn last.)
				for g in gaps:
					overlay.position = Vector3(0, g, -d)
					await get_tree().process_frame
					var above := _red_fraction(await _grab())
					overlay.position = Vector3(0, -g, -d)
					await get_tree().process_frame
					var below := _red_fraction(await _grab())
					if above >= 0.98 and below <= 0.02:
						found = g
						break
				row += " near=%s:%s" % [near_s, ("%.4f" % found) if found > 0 else ">5"]
			print("RESULT zfight d=", d_s, " far=", far_s, row)


func _cost() -> void:
	var near := float(args.get("near", "0.1"))
	var far := float(args.get("far", "4000"))
	var count := int(args.get("count", "20000"))
	var extent := float(args.get("extent", "10000"))
	var seed_ := int(args.get("seed", "1"))
	var rng := RandomNumberGenerator.new()
	rng.seed = seed_
	cam = Camera3D.new()
	cam.near = near
	cam.far = far
	add_child(cam)
	cam.current = true
	cam.position = Vector3(0, 5, 0)
	cam.rotation_degrees = Vector3(-5, 0, 0)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var box := BoxMesh.new()
	box.size = Vector3(4, 4, 4)
	var mat := _unshaded(Color(0.6, 0.6, 0.6))
	box.material = mat
	var mm := MultiMesh.new()
	# One MeshInstance3D per object, as in a normal scene (culling happens per instance).
	for i in count:
		var mi := MeshInstance3D.new()
		mi.mesh = box
		mi.position = Vector3(rng.randf_range(-extent, extent), 2, rng.randf_range(-extent, extent))
		add_child(mi)
	for i in 10:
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
	print("RESULT cost near=", near, " far=", far, " objects_total=", count, " extent=", extent, " objects_drawn=", objs, " draw_calls=", draws, " frame_ms_median=", snappedf(times[times.size() / 2], 0.01), " frame_ms_min=", snappedf(times[0], 0.01))


# A lit scene (sun with shadows, sky, fog, glow, MSAA) saved as a picture, to compare runs with different depth settings.
func _scene() -> void:
	var msaa := int(args.get("msaa", "0"))
	get_viewport().msaa_3d = msaa as Viewport.MSAA
	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	env.sky = Sky.new()
	env.sky.sky_material = ProceduralSkyMaterial.new()
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.fog_enabled = true
	env.fog_density = 0.01
	env.glow_enabled = true
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var sun := DirectionalLight3D.new()
	sun.shadow_enabled = true
	sun.rotation_degrees = Vector3(-50, 30, 0)
	add_child(sun)
	var floor_mesh := MeshInstance3D.new()
	var pm := PlaneMesh.new()
	pm.size = Vector2(400, 400)
	floor_mesh.mesh = pm
	add_child(floor_mesh)
	for i in 12:
		var m := MeshInstance3D.new()
		m.mesh = BoxMesh.new() if i % 2 == 0 else SphereMesh.new()
		m.position = Vector3(-10 + i * 2.0, 0.5, -6 - (i % 3) * 6.0)
		add_child(m)
	var glass := MeshInstance3D.new()
	glass.mesh = SphereMesh.new()
	var gm := StandardMaterial3D.new()
	gm.transparency = BaseMaterial3D.TRANSPARENCY_ALPHA
	gm.albedo_color = Color(0.3, 0.6, 1.0, 0.4)
	glass.material_override = gm
	glass.position = Vector3(0, 1, -3)
	add_child(glass)
	cam = Camera3D.new()
	cam.near = float(args.get("near", "0.1"))
	cam.far = float(args.get("far", "4000"))
	add_child(cam)
	cam.look_at_from_position(Vector3(0, 3, 4), Vector3(0, 0.5, -8))
	cam.current = true
	for i in 5:
		await get_tree().process_frame
	var img := await _grab()
	var out := str(args.get("out", ""))
	if out != "":
		img.save_png(out)
	var sum := 0.0
	for y in img.get_height():
		for x in img.get_width():
			sum += img.get_pixel(x, y).get_luminance()
	print("RESULT scene msaa=", msaa, " mean_luminance=", snappedf(sum / (img.get_width() * img.get_height()), 0.0001))


# Beyond about 4 km on Mobile/Compatibility: one camera for everything (near 0.1, far 100 km) against the near view (far 4 km)
# plus a WorldSpaceLayer3D that draws the far content with its own camera (near 3.5 km). Same test as zfight, at far distances.
func _farlayer() -> void:
	var use_layer := str(args.get("layer", "1")) == "1"
	var env := Environment.new()
	env.background_mode = Environment.BG_CANVAS if use_layer else Environment.BG_COLOR
	env.background_color = Color(0, 0, 0.3)
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)
	var holder: Node = self
	if use_layer:
		var layer := ClassDB.instantiate("WorldSpaceLayer3D")
		layer.space_id = 0
		layer.source_space_id = 0
		layer.near_distance = 3500.0
		layer.far_distance = 100000.0
		add_child(layer)
		holder = layer
		# The layer's own light-free unshaded content needs no light; its background must stay transparent so that it is only drawn where it has geometry.
	var pm := PlaneMesh.new()
	ground = MeshInstance3D.new()
	ground.mesh = pm
	ground.material_override = _unshaded(Color(0.5, 0.5, 0.5))
	holder.add_child(ground)
	overlay = MeshInstance3D.new()
	overlay.mesh = pm
	overlay.material_override = _unshaded(Color(0.9, 0.1, 0.1))
	holder.add_child(overlay)
	cam = Camera3D.new()
	cam.fov = 10.0
	cam.near = 0.1
	cam.far = 4000.0 if use_layer else 100000.0
	add_child(cam)
	cam.current = true
	var dists: Array = str(args.get("dists", "5000,10000,20000,50000")).split(",")
	var gaps := [0.001, 0.005, 0.02, 0.05, 0.1, 0.2, 0.5, 1.0, 2.0, 5.0, 10.0, 20.0, 50.0]
	for d_s in dists:
		var d := float(d_s)
		pm.size = Vector2(d * 6.0, d * 6.0)
		ground.position = Vector3(0, 0, -d)
		var h := d * 0.25
		cam.look_at_from_position(Vector3(0, h, 0), Vector3(0, 0, -d), Vector3.UP)
		var found := -1.0
		for g in gaps:
			overlay.position = Vector3(0, g, -d)
			for i in 2:
				await get_tree().process_frame
			var above := _red_fraction(await _grab())
			overlay.position = Vector3(0, -g, -d)
			for i in 2:
				await get_tree().process_frame
			var below := _red_fraction(await _grab())
			if above >= 0.98 and below <= 0.02:
				found = g
				break
		print("RESULT farlayer layer=", use_layer, " d=", d_s, " smallest_gap_m=", ("%.3f" % found) if found > 0 else ">50")


# A far view (far 100 km, boxes at 3, 10, 30 and 60 km) with a FloatingOrigin: the picture must stay the same when the origin shifts.
func _farshift() -> void:
	var world := Node3D.new()
	world.name = "World"
	add_child(world)
	var origin = ClassDB.instantiate("FloatingOrigin")
	origin.name = "Origin"
	origin.enabled = false
	world.add_child(origin)
	var we := WorldEnvironment.new()
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color(0.1, 0.1, 0.2)
	we.environment = env
	world.add_child(we)
	var colors := [Color(1, 0, 0), Color(0, 1, 0), Color(0, 0.5, 1), Color(1, 1, 0)]
	var dists := [3000.0, 10000.0, 30000.0, 60000.0]
	for i in 4:
		var m := MeshInstance3D.new()
		var b := BoxMesh.new()
		b.size = Vector3(1, 1, 1) * dists[i] * 0.1
		m.mesh = b
		m.material_override = _unshaded(colors[i])
		m.position = Vector3(-dists[i] * 0.05 * (3 - i), b.size.y * 0.5, -dists[i])
		world.add_child(m)
	cam = Camera3D.new()
	cam.near = float(args.get("near", "0.1"))
	cam.far = 100000.0
	world.add_child(cam)
	cam.look_at_from_position(Vector3(0, 20, 0), Vector3(0, 100, -20000))
	cam.current = true
	for i in 5:
		await get_tree().process_frame
	var a := await _grab()
	origin.shift_by_cells(Vector3i(0, 0, 1))
	for i in 3:
		await get_tree().process_frame
	var b2 := await _grab()
	var da := a.get_data()
	var db := b2.get_data()
	var bytes := da.size() / (a.get_width() * a.get_height())
	var n := 0
	for i in range(0, da.size(), bytes):
		var d := 0
		for k in 3:
			d = maxi(d, absi(da[i + k] - db[i + k]))
		if d > 12:
			n += 1
	var out := str(args.get("out", ""))
	if out != "":
		a.save_png(out + "_A.png")
		b2.save_png(out + "_B.png")
	print("RESULT farshift px_changed_by_shift=", n, " of ", a.get_width() * a.get_height(), " mean_before=", snappedf(_mean_lum(a), 0.0001), " mean_after=", snappedf(_mean_lum(b2), 0.0001))


func _mean_lum(img: Image) -> float:
	var sum := 0.0
	for y in img.get_height():
		for x in img.get_width():
			sum += img.get_pixel(x, y).get_luminance()
	return sum / (img.get_width() * img.get_height())
