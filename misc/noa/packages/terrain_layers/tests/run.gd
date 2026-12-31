extends SceneTree
## Checks of Terrain Layers without a window:
##   godot --headless --path misc/noa/packages/terrain_layers -s tests/run.gd
## Prints "RESULT: PASS" and exits 0, or "RESULT: FAIL" and exits 1. What the shader draws is checked by
## tests/render_check.tscn (needs a renderer).

var failures := 0


func check(ok: bool, what: String) -> void:
	if not ok:
		failures += 1
		print("FAIL: ", what)


func _initialize() -> void:
	await process_frame
	_test_procedural()
	_test_strips()
	_test_material()
	_test_sources()
	print("RESULT: ", "PASS" if failures == 0 else "FAIL (%d)" % failures)
	quit(0 if failures == 0 else 1)


func _test_procedural() -> void:
	var set := ProceduralLayers.make(64)
	check(set.layer_count == 12, "12 layers")
	check(set.albedo_array.get_layers() == 12 and set.normal_array.get_layers() == 12, "both arrays have 12 layers")
	check(set.albedo_array.get_width() == 64 and set.albedo_array.has_mipmaps(), "arrays are 64 px with mipmaps")
	check(set.mean_colors.size() == 12 and set.mean_roughness.size() == 12 and set.tile_sizes.size() == 12, "means and tiles per layer")
	var snow := set.mean_colors[6]
	var forest := set.mean_colors[1]
	check(snow.get_luminance() > forest.get_luminance() * 2.0, "snow is brighter than the forest floor (%f, %f)" % [snow.get_luminance(), forest.get_luminance()])
	check(absf(set.mean_roughness[3] - 0.85) < 0.02, "roughness comes through (gravel %f)" % set.mean_roughness[3])


func _flat(colour: Color, rough: float, size := 8) -> Array[Image]:
	var a := Image.create(size, size, false, Image.FORMAT_RGBA8)
	a.fill(colour)
	var n := Image.create(size, size, false, Image.FORMAT_RGBA8)
	n.fill(Color(0.5, 0.5, 1.0, rough))
	return [a, n]


func _test_strips() -> void:
	# two layers stacked as the builder writes them, read back through from_strips
	var dir := OS.get_temp_dir().path_join("terrain_layers_test_%d" % OS.get_process_id())
	DirAccess.make_dir_recursive_absolute(dir)
	var a := Image.create(8, 16, false, Image.FORMAT_RGBA8)
	var n := Image.create(8, 16, false, Image.FORMAT_RGBA8)
	for y in 16:
		for x in 8:
			a.set_pixel(x, y, Color(0.8, 0.2, 0.1, 0.5) if y < 8 else Color(0.1, 0.2, 0.8, 0.5))
			n.set_pixel(x, y, Color(0.5, 0.5, 1.0, 0.3 if y < 8 else 0.9))
	a.save_png(dir.path_join("a.png"))
	n.save_png(dir.path_join("n.png"))
	var set := TerrainLayerSet.from_strips(dir.path_join("a.png"), dir.path_join("n.png"), 2)
	check(set != null and set.layer_count == 2, "strips give 2 layers")
	if set != null:
		check(set.mean_colors[0].r > 0.7 and set.mean_colors[0].b < 0.2, "layer 0 is red, mean %s" % set.mean_colors[0])
		check(set.mean_colors[1].b > 0.7 and set.mean_colors[1].r < 0.2, "layer 1 is blue, mean %s" % set.mean_colors[1])
		check(absf(set.mean_roughness[0] - 0.3) < 0.02 and absf(set.mean_roughness[1] - 0.9) < 0.02, "roughness per layer")
	var wrong := TerrainLayerSet.from_strips(dir.path_join("a.png"), dir.path_join("n.png"), 3)
	check(wrong == null, "a wrong layer count gives null (and two errors on purpose)")
	DirAccess.remove_absolute(dir.path_join("a.png"))
	DirAccess.remove_absolute(dir.path_join("n.png"))
	DirAccess.remove_absolute(dir)
	# the mean is taken in linear light: half black and half white is not sRGB 0.5
	var half := Image.create(8, 8, false, Image.FORMAT_RGBA8)
	for y in 8:
		for x in 8:
			half.set_pixel(x, y, Color.BLACK if x < 4 else Color.WHITE)
	var mixed := TerrainLayerSet.from_images([half], [_flat(Color.WHITE, 0.5)[1]])
	check(absf(mixed.mean_colors[0].r - 0.735) < 0.02, "mean of black and white is sRGB 0.735, not 0.5 (%f)" % mixed.mean_colors[0].r)


func _test_material() -> void:
	var set := ProceduralLayers.make(32)
	set.tile_sizes[0] = 7.5
	var material := set.make_material({"snow_line": 1234.0})
	check(material != null and material.shader != null, "material has a shader")
	check(material.get_shader_parameter("snow_line") == 1234.0, "override is applied")
	var tiles: PackedFloat32Array = material.get_shader_parameter("layer_tile")
	check(tiles.size() == 12 and tiles[0] == 7.5, "tile sizes reach the shader")
	var means: PackedVector3Array = material.get_shader_parameter("layer_mean")
	check(means.size() == 12, "12 mean colours reach the shader")
	check(material.get_shader_parameter("albedo_array") == set.albedo_array, "albedo array reaches the shader")
	# a set with fewer layers fills the arrays up with its last layer so that indexing never runs out
	var small := TerrainLayerSet.from_images(_two(), _two(true))
	var m2 := small.make_material()
	check((m2.get_shader_parameter("layer_tile") as PackedFloat32Array).size() == 12, "a 2-layer set still gives 12 entries")
	check(m2.get_shader_parameter("layer_count") == 2, "layer_count is 2")


func _two(normal := false) -> Array[Image]:
	var result: Array[Image] = []
	for i in 2:
		result.append(_flat(Color(0.3 + 0.3 * i, 0.4, 0.2), 0.8)[1 if normal else 0])
	return result


func _test_sources() -> void:
	var text := FileAccess.get_file_as_string("res://addons/terrain_layers/tools/layer_sources.json")
	var data = JSON.parse_string(text)
	check(data is Dictionary, "layer_sources.json parses")
	if data is Dictionary:
		var layers: Array = data["layers"]
		check(layers.size() == 12, "12 sources")
		for i in layers.size():
			check(layers[i]["name"] == TerrainLayerSet.LAYER_NAMES[i] or i == 7 or i == 9, "source %d is named like the layer (%s)" % [i, layers[i]["name"]])
			check(layers[i]["provider"] in ["polyhaven", "ambientcg"], "source %d is from Poly Haven or ambientCG" % i)
