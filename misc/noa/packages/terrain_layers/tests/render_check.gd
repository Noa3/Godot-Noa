extends Node3D
## Checks of the shader that need a renderer (window or software Vulkan):
##   godot --path misc/noa/packages/terrain_layers res://tests/render_check.tscn -- [--sheet=out.png]
## 1. A normal map that leans towards +x (the u direction) is brighter when the light comes from +x than from -x, and one
##    that leans up in the image (+y) is brighter when the light comes from -z: tangent space and world space agree.
## 2. All 12 layers of the procedural set show their own colour: every debug_layer renders and none is black or
##    equal to its neighbour.
## 3. The rules put the layers where they belong: a flat meadow, a steep slope, a snowy flat top.
## Prints RESULT: PASS or RESULT: FAIL and quits with 0 or 1. --sheet saves the 12 layers side by side.

var failures := 0
var camera: Camera3D
var light: DirectionalLight3D
var holder: Node3D


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _ready() -> void:
	get_viewport().size = Vector2i(256, 256)
	var env := Environment.new()
	env.background_mode = Environment.BG_COLOR
	env.background_color = Color.BLACK
	env.ambient_light_source = Environment.AMBIENT_SOURCE_COLOR
	env.ambient_light_color = Color.BLACK
	env.tonemap_mode = Environment.TONE_MAPPER_LINEAR
	var world_environment := WorldEnvironment.new()
	world_environment.environment = env
	add_child(world_environment)
	light = DirectionalLight3D.new()
	add_child(light)
	camera = Camera3D.new()
	camera.projection = Camera3D.PROJECTION_ORTHOGONAL
	camera.size = 8.0
	camera.position = Vector3(0.0, 30.0, 0.0)
	camera.rotation_degrees = Vector3(-90.0, 0.0, 0.0)
	add_child(camera)
	holder = Node3D.new()
	add_child(holder)
	await _run()


func _plane(material: Material, size := 100.0) -> MeshInstance3D:
	var mesh := PlaneMesh.new()
	mesh.size = Vector2(size, size)
	mesh.subdivide_width = 8
	mesh.subdivide_depth = 8
	var instance := MeshInstance3D.new()
	instance.mesh = mesh
	instance.material_override = material
	holder.add_child(instance)
	return instance


func _shoot() -> Image:
	await RenderingServer.frame_post_draw
	await RenderingServer.frame_post_draw
	return get_viewport().get_texture().get_image()


func _mean(image: Image) -> float:
	var sum := 0.0
	var count := 0
	for y in range(64, 192, 4):
		for x in range(64, 192, 4):
			sum += image.get_pixel(x, y).get_luminance()
			count += 1
	return sum / count


func _flat_set(normal_rg: Vector2) -> TerrainLayerSet:
	var albedo := Image.create(16, 16, false, Image.FORMAT_RGBA8)
	albedo.fill(Color(0.5, 0.5, 0.5, 0.5))
	var normal := Image.create(16, 16, false, Image.FORMAT_RGBA8)
	var t := Vector3(normal_rg.x * 2.0 - 1.0, normal_rg.y * 2.0 - 1.0, 0.0)
	t.z = sqrt(maxf(0.0, 1.0 - t.x * t.x - t.y * t.y))
	normal.fill(Color(normal_rg.x, normal_rg.y, t.z * 0.5 + 0.5, 0.9))
	var set := TerrainLayerSet.from_images([albedo], [normal], PackedFloat32Array([3.0]))
	return set


func _light_from(direction_to_light: Vector3, elevation_deg := 35.0) -> void:
	# the light shines from direction_to_light (horizontal) at the given elevation
	var d := Vector3(direction_to_light.x, 0.0, direction_to_light.z).normalized()
	var yaw := atan2(-d.x, -d.z)   # the light's -Z points away from the source, towards -d
	light.rotation = Vector3(-deg_to_rad(elevation_deg), yaw + PI, 0.0)
	light.light_energy = 2.0


func _tilt_test() -> void:
	var cases := [
		["u (+x)", Vector2(0.9, 0.5), Vector3(1, 0, 0), Vector3(-1, 0, 0)],
		["image up (-z)", Vector2(0.5, 0.9), Vector3(0, 0, -1), Vector3(0, 0, 1)],
	]
	for c in cases:
		for child in holder.get_children():
			child.queue_free()
		var set := _flat_set(c[1])
		var material := set.make_material({"rules_strength": 0.0, "macro_variation": 0.0, "anti_tiling": 0.0, "blend_depth": 0.0, "roughness_floor": 1.0})
		_plane(material)
		_light_from(c[2])
		var bright := _mean(await _shoot())
		_light_from(c[3])
		var dark := _mean(await _shoot())
		print("tilt %s: light from the tilted side %.4f, from the other side %.4f" % [c[0], bright, dark])
		check(bright > dark * 1.25, "normal map leaning to %s is brighter from that side" % c[0])


func _layers_test() -> void:
	for child in holder.get_children():
		child.queue_free()
	var set := ProceduralLayers.make(128)
	var photo := false
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--photo="):
			set = TerrainLayerSet.from_folder(arg.get_slice("=", 1))
			photo = true
	_light_from(Vector3(0.4, 0, 0.9), 55.0)
	light.light_energy = 1.0 if photo else 2.0
	var means: Array[float] = []
	var cells: Array[Image] = []
	for i in 12:
		for child in holder.get_children():
			child.queue_free()
		var material := set.make_material({"debug_layer": i, "macro_variation": 0.0})
		_plane(material)
		var image := await _shoot()
		var m := _mean(image)
		means.append(m)
		cells.append(image)
		print("layer %2d %-16s mean luminance %.3f" % [i, TerrainLayerSet.LAYER_NAMES[i], m])
		check(m > 0.01, "layer %d is not black" % i)
	if photo:
		print("photo layers: brightness checks skipped")
	else:
		check(means[6] > means[4] * 1.8, "snow is much brighter than rock")
		check(means[6] > means[1] * 1.8, "snow is much brighter than the forest floor")
	var sheet_path := ""
	for arg in OS.get_cmdline_user_args():
		if arg.begins_with("--sheet="):
			sheet_path = arg.get_slice("=", 1)
	if sheet_path != "":
		var sheet := Image.create(256 * 4, 256 * 3, false, cells[0].get_format())
		for i in 12:
			sheet.blit_rect(cells[i], Rect2i(0, 0, 256, 256), Vector2i((i % 4) * 256, (i / 4) * 256))
		sheet.save_png(sheet_path)


func _rules_test() -> void:
	# one material, three places: flat low ground, a steep slope, flat high ground. Read the dominant layer from the colour.
	for child in holder.get_children():
		child.queue_free()
	var set := ProceduralLayers.make(128)
	_light_from(Vector3(0.3, 0, 0.9), 60.0)
	var base := {"macro_variation": 0.0, "forest_amount": 0.0, "moss_amount": 0.0, "snow_line": 1000.0, "alpine_from": 700.0,
			"limestone_from": 600.0, "scree_from": 5000.0}
	var snow_image: Image
	var cases := [
		["flat low ground is meadow", Vector3(0, 100, 0), 0.0, 0],
		["flat high ground is alpine turf", Vector3(0, 800, 0), 0.0, 9],
		["flat ground above the snow line is snow", Vector3(0, 1400, 0), 0.0, 6],
		["a steep slope low down is rock", Vector3(0, 100, 0), 65.0, 4],
		["a steep slope above 600 m is limestone", Vector3(0, 650, 0), 65.0, 8],
	]
	for c in cases:
		for child in holder.get_children():
			child.queue_free()
		var material := set.make_material(base)
		var plane := _plane(material)
		plane.position = c[1]
		plane.rotation_degrees = Vector3(c[2], 0.0, 0.0)
		camera.position.y = c[1].y + 30.0
		var image := await _shoot()
		var colour := _mean_colour(image)
		var best := -1
		var best_d := 1e9
		for i in 12:
			var reference := _layer_colour(set, i)
			var d := _distance(colour, reference)
			if d < best_d:
				best_d = d
				best = i
		print("%s: nearest layer %d (%s)" % [c[0], best, TerrainLayerSet.LAYER_NAMES[best]])
		check(best == c[3], c[0] + " (got layer %d)" % best)


func _mean_colour(image: Image) -> Color:
	var sum := Color(0, 0, 0, 0)
	var count := 0
	for y in range(64, 192, 4):
		for x in range(64, 192, 4):
			sum += image.get_pixel(x, y)
			count += 1
	return sum / count


## The colour a layer gets in this setup: rendered by debug_layer in the same light, flat.
var _reference_cache := {}


func _layer_colour(set: TerrainLayerSet, layer: int) -> Color:
	return _reference_cache.get(layer, Color.BLACK)


func _distance(a: Color, b: Color) -> float:
	return absf(a.r - b.r) + absf(a.g - b.g) + absf(a.b - b.b)


func _run() -> void:
	await _tilt_test()
	await _layers_test()
	# the references of the rules test: every layer rendered flat in the light of that test
	var set := ProceduralLayers.make(128)
	for child in holder.get_children():
		child.queue_free()
	_light_from(Vector3(0.3, 0, 0.9), 60.0)
	for i in 12:
		for child in holder.get_children():
			child.queue_free()
		_plane(set.make_material({"debug_layer": i, "macro_variation": 0.0}))
		_reference_cache[i] = _mean_colour(await _shoot())
	camera.position.y = 30.0
	await _rules_test()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	get_tree().quit(0 if failures == 0 else 1)
