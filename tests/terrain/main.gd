extends Node3D

# Builds a hilly BBTerrain from code, flies a camera over it and saves a screenshot.
# User arguments (after "--"):
#   --out=<file.png>   where to save the screenshot
#   --frames=<n>       frames to wait before the screenshot (default 40)
#   --res=<n>          height map resolution (default 257)
#   --cell=<m>         cell size in meters (default 4)
#   --cam=x,y,z        camera position (default 0,120,0 relative to the terrain center)
#   --look=x,y,z       point the camera looks at (default: terrain center, 40 m high)
#   --grid=<n>         lod_grid (default 64)
#   --levels=<n>       lod_levels (default 8)
#   --wire             wireframe debug draw (Forward+ and Mobile only)
#   --move=<m>         move the camera by this many meters between two screenshots (checks the snapping)
#   --ray              check collision, get_height_at and intersect_ray against each other and print the result
#   --lifecycle        remove and re-add the node, swap the data and change the lod settings while running (checks for errors)
#   --noslope          switch the slope rule off
#   --nomacro          switch the macro variation off
#   --flat             flat terrain at height 10 (checks the clipmap borders)
#   --brush            check the brush API (raise, lower, smooth, flatten, paint, region undo) and draw a hill and a painted patch onto the terrain
#   --crack            magenta background, counts background pixels that show through the terrain (cracks) and prints them

var out := "user://shot.png"

func _hash(x: int, z: int) -> float:
	var h := (x * 374761393 + z * 668265263) & 0x7fffffff
	h = ((h ^ (h >> 13)) * 1274126177) & 0x7fffffff
	return float(h & 0xffff) / 65535.0

func _vnoise(x: float, z: float) -> float:
	var xi := int(floor(x))
	var zi := int(floor(z))
	var fx := x - xi
	var fz := z - zi
	fx = fx * fx * (3.0 - 2.0 * fx)
	fz = fz * fz * (3.0 - 2.0 * fz)
	var a := lerpf(_hash(xi, zi), _hash(xi + 1, zi), fx)
	var b := lerpf(_hash(xi, zi + 1), _hash(xi + 1, zi + 1), fx)
	return lerpf(a, b, fz)

func _fbm(x: float, z: float) -> float:
	var amp := 1.0
	var f := 1.0
	var sum := 0.0
	var norm := 0.0
	for i in 5:
		sum += _vnoise(x * f, z * f) * amp
		norm += amp
		amp *= 0.5
		f *= 2.0
	return sum / norm

func _make_texture(base: Color, var_amount: float, scale: float, seed_off: int) -> ImageTexture:
	var img := Image.create(128, 128, true, Image.FORMAT_RGB8)
	for y in 128:
		for x in 128:
			# Tileable value noise: wrap the lattice.
			var n := 0.0
			var amp := 1.0
			var norm := 0.0
			for o in 3:
				var period := int(8 * pow(2.0, o))
				var u := float(x) / 128.0 * period
				var v := float(y) / 128.0 * period
				var xi := int(floor(u))
				var yi := int(floor(v))
				var fx := u - xi
				var fy := v - yi
				fx = fx * fx * (3.0 - 2.0 * fx)
				fy = fy * fy * (3.0 - 2.0 * fy)
				var a := lerpf(_hash((xi % period) + seed_off, (yi % period)), _hash(((xi + 1) % period) + seed_off, (yi % period)), fx)
				var b := lerpf(_hash((xi % period) + seed_off, ((yi + 1) % period)), _hash(((xi + 1) % period) + seed_off, ((yi + 1) % period)), fx)
				n += lerpf(a, b, fy) * amp
				norm += amp
				amp *= 0.5
			n /= norm
			var c := base * (1.0 + (n - 0.5) * var_amount * 2.0)
			c.a = 1.0
			img.set_pixel(x, y, c)
	img.generate_mipmaps()
	return ImageTexture.create_from_image(img)

func _ready() -> void:
	var frames := 40
	var res := 257
	var cell := 4.0
	var cam_pos := Vector3.INF
	var look := Vector3.INF
	var grid := 64
	var levels := 8
	var wire := false
	var move := 0.0
	var ray := false
	var noslope := false
	var nomacro := false
	var flat := false
	var crack := false
	var noterrain := false
	var lifecycle := false
	var brush := false
	var noshadow := false
	for a in OS.get_cmdline_user_args():
		if a.begins_with("--out="):
			out = a.substr(6)
		elif a.begins_with("--frames="):
			frames = int(a.substr(9))
		elif a.begins_with("--res="):
			res = int(a.substr(6))
		elif a.begins_with("--cell="):
			cell = float(a.substr(7))
		elif a.begins_with("--cam="):
			var p := a.substr(6).split(",")
			cam_pos = Vector3(float(p[0]), float(p[1]), float(p[2]))
		elif a.begins_with("--look="):
			var p := a.substr(7).split(",")
			look = Vector3(float(p[0]), float(p[1]), float(p[2]))
		elif a.begins_with("--grid="):
			grid = int(a.substr(7))
		elif a.begins_with("--levels="):
			levels = int(a.substr(9))
		elif a.begins_with("--move="):
			move = float(a.substr(7))
		elif a == "--wire":
			wire = true
		elif a == "--ray":
			ray = true
		elif a == "--noslope":
			noslope = true
		elif a == "--nomacro":
			nomacro = true
		elif a == "--flat":
			flat = true
		elif a == "--crack":
			crack = true
		elif a == "--noterrain":
			noterrain = true
		elif a == "--lifecycle":
			lifecycle = true
		elif a == "--brush":
			brush = true
		elif a == "--noshadow":
			noshadow = true

	var env := Environment.new()
	env.background_mode = Environment.BG_SKY
	env.sky = Sky.new()
	env.sky.sky_material = ProceduralSkyMaterial.new()
	env.ambient_light_source = Environment.AMBIENT_SOURCE_SKY
	env.reflected_light_source = Environment.REFLECTION_SOURCE_SKY
	env.tonemap_mode = Environment.TONE_MAPPER_FILMIC
	if crack:
		env.background_mode = Environment.BG_COLOR
		env.background_color = Color(1, 0, 1)
		env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
		env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
		env.ambient_light_color = Color(0.5, 0.5, 0.5)
		env.reflected_light_source = Environment.REFLECTION_SOURCE_DISABLED
	var we := WorldEnvironment.new()
	we.environment = env
	add_child(we)

	var sun := DirectionalLight3D.new()
	sun.rotation_degrees = Vector3(-35, -40, 0)
	sun.shadow_enabled = not noshadow
	sun.directional_shadow_max_distance = 600.0
	add_child(sun)

	# Height map and texture weights.
	var data := BBTerrainData.new()
	data.create(res, cell, 0.0)
	var heights := PackedFloat32Array()
	heights.resize(res * res)
	var splat := PackedByteArray()
	splat.resize(res * res * 4)
	for z in res:
		for x in res:
			var n := _fbm(x * 0.045, z * 0.045)
			var ridge := 1.0 - absf(_fbm(x * 0.02 + 40.0, z * 0.02 + 17.0) * 2.0 - 1.0)
			var h := 6.0 + n * 40.0 + ridge * ridge * 60.0
			if flat:
				h = 10.0
			heights[z * res + x] = h
			# Weights: grass low, dirt in the middle, snow high (layer 3), rock comes from the slope rule.
			var g := clampf(1.0 - (h - 30.0) / 25.0, 0.0, 1.0)
			var d := clampf(1.0 - absf(h - 55.0) / 25.0, 0.0, 1.0)
			var s := clampf((h - 80.0) / 20.0, 0.0, 1.0)
			var i := (z * res + x) * 4
			splat[i] = int(g * 255.0)
			splat[i + 1] = int(d * 255.0)
			splat[i + 2] = 0
			splat[i + 3] = int(s * 255.0)
	data.heights = heights
	data.splat = splat

	var terrain := BBTerrain.new()
	terrain.name = "Terrain"
	terrain.data = data
	terrain.lod_grid = grid
	terrain.lod_levels = levels
	terrain.set_layer_albedo(0, _make_texture(Color(0.22, 0.38, 0.12), 0.35, 1.0, 0))
	terrain.set_layer_albedo(1, _make_texture(Color(0.38, 0.30, 0.20), 0.30, 1.0, 101))
	terrain.set_layer_albedo(2, _make_texture(Color(0.45, 0.43, 0.41), 0.40, 1.0, 203))
	terrain.set_layer_albedo(3, _make_texture(Color(0.92, 0.94, 0.98), 0.10, 1.0, 307))
	terrain.set_layer_tile_size(0, 5.0)
	terrain.set_layer_tile_size(1, 6.0)
	terrain.set_layer_tile_size(2, 8.0)
	terrain.set_layer_tile_size(3, 6.0)
	if not noslope:
		terrain.slope_layer = 2
		terrain.slope_start = 32.0
		terrain.slope_end = 48.0
	if nomacro:
		terrain.macro_variation = 0.0
	if not noterrain:
		add_child(terrain)
	var center := Vector3((res - 1) * cell * 0.5, 0.0, (res - 1) * cell * 0.5)

	var cam := Camera3D.new()
	cam.far = 6000.0
	cam.fov = 70.0
	add_child(cam)
	var cp := (center + Vector3(0, 120, 0)) if cam_pos == Vector3.INF else cam_pos
	cam.position = cp
	var lk := (center + Vector3(180, 40, 120)) if look == Vector3.INF else look
	cam.look_at(lk)
	if wire:
		get_viewport().debug_draw = Viewport.DEBUG_DRAW_WIREFRAME

	for i in frames:
		await get_tree().process_frame

	if lifecycle:
		remove_child(terrain)
		await get_tree().process_frame
		add_child(terrain)
		await get_tree().process_frame
		terrain.lod_levels = 5
		terrain.lod_grid = 32
		await get_tree().process_frame
		var small := BBTerrainData.new()
		small.resolution = 129
		small.cell_size = 8.0
		small.set_height(10, 10, 30.0)
		small.notify_changed()
		terrain.data = small
		for i in 5:
			await get_tree().process_frame
		data.resolution = 129
		terrain.data = data
		for i in 5:
			await get_tree().process_frame
		terrain.data = null
		await get_tree().process_frame
		terrain.data = data
		for i in 5:
			await get_tree().process_frame
		print("LIFECYCLE done, resolution=", data.resolution, " size=", data.get_size())

	if ray:
		_check_ray(terrain, data, center)

	if brush:
		_check_brush(terrain, data, center)
		for i in 6:
			await get_tree().process_frame

	var img := get_viewport().get_texture().get_image()
	img.save_png(out)
	if crack:
		print("CRACK pixels=", _count_magenta(img))
	if move != 0.0:
		var dir := (lk - cp).normalized()
		dir.y = 0.0
		cam.position += dir.normalized() * move
		for i in 10:
			await get_tree().process_frame
		var img2 := get_viewport().get_texture().get_image()
		img2.save_png(out.replace(".png", "_moved.png"))
		if crack:
			print("CRACK pixels moved=", _count_magenta(img2))
	get_tree().quit()

func _check_ray(terrain: BBTerrain, data: BBTerrainData, center: Vector3) -> void:
	# Physics needs a few frames before a new body answers queries.
	var space := get_world_3d().direct_space_state
	var ok := 0
	var bad := 0
	var worst := 0.0
	for k in 12:
		var p := center + Vector3(randf_range(-300, 300), 0, randf_range(-300, 300))
		var h := terrain.get_height_at(p)
		var q := PhysicsRayQueryParameters3D.create(p + Vector3(0, 500, 0), p + Vector3(0, -500, 0))
		var r := space.intersect_ray(q)
		var hit := terrain.intersect_ray(p + Vector3(0, 500, 0), Vector3.DOWN, 2000.0)
		if r.is_empty():
			bad += 1
			print("RAY no physics hit at ", p)
			continue
		var d := absf(r.position.y - h)
		var d2 := absf(hit.y - h)
		worst = maxf(worst, maxf(d, d2))
		if d < 0.6 and d2 < 0.05 and r.collider == terrain:
			ok += 1
		else:
			bad += 1
			print("RAY mismatch at ", p, " height=", h, " physics=", r.position.y, " ray=", hit.y, " collider=", r.collider)
	print("RAY ok=", ok, " bad=", bad, " worst=", worst)

func _count_magenta(img: Image) -> int:
	var n := 0
	for y in img.get_height():
		for x in img.get_width():
			var p := img.get_pixel(x, y)
			if p.r > 0.9 and p.g < 0.1 and p.b > 0.9:
				n += 1
	return n


func _check_brush(terrain: BBTerrain, main_data: BBTerrainData, center: Vector3) -> void:
	var d := BBTerrainData.new()
	d.create(65, 1.0, 10.0)
	var ok := true
	var c := Vector2(32.0, 32.0)
	var original := d.heights.duplicate()

	# Raise: full strength inside the hard core, nothing outside the radius.
	var rect := d.apply_brush(BBTerrainData.BRUSH_RAISE, c, 8.0, 2.0, 0.5)
	var raised_center := d.get_height(32, 32)
	var outside := d.get_height(32 + 9, 32)
	var edge := d.get_height(32 + 7, 32)
	print("BRUSH raise: center=", raised_center, " edge(7 of 8 m)=", edge, " outside=", outside, " rect=", rect)
	ok = ok and is_equal_approx(raised_center, 12.0) and is_equal_approx(outside, 10.0) and edge > 10.0 and edge < 12.0
	ok = ok and rect.has_point(Vector2i(32, 32)) and rect.size.x <= 19

	# Region undo: put the old values back, the grid must be identical to the start.
	d.set_height_region(rect, _slice(original, 65, rect))
	var same := true
	for i in original.size():
		if d.heights[i] != original[i]:
			same = false
	print("BRUSH region restore identical: ", same)
	ok = ok and same

	# Lower is the opposite of raise.
	d.apply_brush(BBTerrainData.BRUSH_RAISE, c, 8.0, 2.0, 0.5)
	d.apply_brush(BBTerrainData.BRUSH_LOWER, c, 8.0, 2.0, 0.5)
	var back := true
	for i in original.size():
		if absf(d.heights[i] - original[i]) > 0.0001:
			back = false
	print("BRUSH raise then lower returns to the start: ", back)
	ok = ok and back

	# Smooth: a spike gets lower, the average of the neighbors stays.
	d.set_height(32, 32, 30.0)
	d.apply_brush(BBTerrainData.BRUSH_SMOOTH, c, 4.0, 1.0, 0.0)
	var smoothed := d.get_height(32, 32)
	print("BRUSH smooth: spike 30 -> ", smoothed)
	ok = ok and smoothed < 15.0 and smoothed > 10.0

	# Flatten: pulled toward the target.
	d.apply_brush(BBTerrainData.BRUSH_FLATTEN, c, 6.0, 1.0, 0.0, 0, 20.0)
	print("BRUSH flatten: ", d.get_height(32, 32), " ", d.get_height(30, 33))
	ok = ok and is_equal_approx(d.get_height(32, 32), 20.0) and is_equal_approx(d.get_height(30, 33), 20.0)

	# Paint: weights always add up to 255, layer 1 grows with each dab.
	var w0 := d.get_splat(32, 32)
	d.apply_brush(BBTerrainData.BRUSH_PAINT, c, 6.0, 0.4, 0.0, 1)
	var w1 := d.get_splat(32, 32)
	d.apply_brush(BBTerrainData.BRUSH_PAINT, c, 6.0, 0.4, 0.0, 1)
	var w2 := d.get_splat(32, 32)
	var sum := (w2.r + w2.g + w2.b + w2.a)
	print("BRUSH paint: ", w0, " ", w1, " ", w2, " sum=", sum)
	ok = ok and w1.g > w0.g and w2.g > w1.g and absf(sum - 1.0) < 0.02
	var splat_before := d.get_splat_region(Rect2i(30, 30, 4, 4))
	d.apply_brush(BBTerrainData.BRUSH_PAINT, c, 6.0, 1.0, 0.0, 3)
	d.set_splat_region(Rect2i(30, 30, 4, 4), splat_before)
	ok = ok and d.get_splat_region(Rect2i(30, 30, 4, 4)) == splat_before

	# A dab outside of the terrain does nothing.
	var none := d.apply_brush(BBTerrainData.BRUSH_RAISE, Vector2(500, 500), 5.0, 1.0, 0.5)
	print("BRUSH outside: rect=", none)
	ok = ok and none.size == Vector2i.ZERO

	# On the visible terrain: a hill and a painted patch.
	main_data.apply_brush(BBTerrainData.BRUSH_RAISE, Vector2(center.x + 100.0, center.z + 60.0), 60.0, 30.0, 0.8)
	main_data.apply_brush(BBTerrainData.BRUSH_PAINT, Vector2(center.x - 60.0, center.z + 30.0), 50.0, 1.0, 0.4, 3)
	main_data.apply_brush(BBTerrainData.BRUSH_PAINT, Vector2(center.x - 60.0, center.z + 30.0), 25.0, 1.0, 0.1, 1)
	print("BRUSH ", "ok" if ok else "FAILED")

func _slice(arr: PackedFloat32Array, res: int, r: Rect2i) -> PackedFloat32Array:
	var out := PackedFloat32Array()
	for z in r.size.y:
		for x in r.size.x:
			out.append(arr[(r.position.y + z) * res + r.position.x + x])
	return out
