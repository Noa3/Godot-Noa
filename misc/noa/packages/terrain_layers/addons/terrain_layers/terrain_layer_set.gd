class_name TerrainLayerSet
extends Resource
## The ground textures of a terrain: up to 12 layers in two texture arrays, with the metres of ground that one repeat of
## each layer covers and each layer's mean colour (shown far away, where the detail fades out).
##
## Layer order is the contract with terrain_layers.gdshader and with the control maps (four layers per map, R G B A):
## [codeblock]
##  0 meadow        1 forest floor   2 path          3 gravel
##  4 rock          5 scree          6 snow          7 trodden earth
##  8 limestone     9 alpine turf   10 needle litter 11 moss
## [/codeblock]
## Albedo array: RGB colour (sRGB), A height. Normal array: RGB OpenGL normal (+Y up), A roughness.

const LAYER_COUNT := 12
const LAYER_NAMES := ["meadow", "forest_floor", "path", "gravel", "rock", "scree", "snow", "trodden",
		"limestone_cliff", "alpine_turf", "needle_litter", "moss"]
## Metres per repeat of each layer, for textures that are 1 to 2 m of ground in the photo.
const DEFAULT_TILES := [4.0, 3.0, 3.0, 2.5, 3.0, 3.0, 4.0, 3.0, 6.0, 8.0, 3.0, 2.0]

@export var albedo_array: TextureLayered
@export var normal_array: TextureLayered
@export var layer_count := LAYER_COUNT
@export var tile_sizes := PackedFloat32Array(DEFAULT_TILES)
## Mean colour of each layer, sRGB.
@export var mean_colors := PackedColorArray()
@export var mean_roughness := PackedFloat32Array()


## Builds a set from one image per layer. [param albedos]: RGB colour, A height. [param normals]: RGB normal, A
## roughness. All images the same square size and format RGBA8; mipmaps are made here.
static func from_images(albedos: Array[Image], normals: Array[Image], tiles := PackedFloat32Array()) -> TerrainLayerSet:
	if albedos.size() != normals.size() or albedos.is_empty() or albedos.size() > LAYER_COUNT:
		push_error("TerrainLayerSet: one albedo and one normal image per layer, 1 to %d layers" % LAYER_COUNT)
		return null
	var set := TerrainLayerSet.new()
	set.layer_count = albedos.size()
	set.mean_colors = PackedColorArray()
	set.mean_roughness = PackedFloat32Array()
	var a_images: Array[Image] = []
	var n_images: Array[Image] = []
	for i in albedos.size():
		var a := albedos[i].duplicate() as Image
		var n := normals[i].duplicate() as Image
		if a.get_format() != Image.FORMAT_RGBA8:
			a.convert(Image.FORMAT_RGBA8)
		if n.get_format() != Image.FORMAT_RGBA8:
			n.convert(Image.FORMAT_RGBA8)
		var small_a := a.duplicate() as Image
		var small_n := n.duplicate() as Image
		small_a.resize(8, 8, Image.INTERPOLATE_BILINEAR)
		small_n.resize(8, 8, Image.INTERPOLATE_BILINEAR)
		set.mean_colors.append(_mean_color(small_a, true))
		set.mean_roughness.append(_mean_color(small_n, false).a)
		a.generate_mipmaps()
		n.generate_mipmaps()
		a_images.append(a)
		n_images.append(n)
	set.albedo_array = Texture2DArray.new()
	set.albedo_array.create_from_images(a_images)
	set.normal_array = Texture2DArray.new()
	set.normal_array.create_from_images(n_images)
	if tiles.size() > 0:
		set.tile_sizes = tiles
	else:
		set.tile_sizes = PackedFloat32Array(DEFAULT_TILES.slice(0, albedos.size()))
	return set


## Loads the two stacked PNGs that tools/build_layer_arrays.py writes (layers one under the other).
## Uncompressed in video memory (about 5.3 MB per layer at 1024 px): fine to try it out. For a game, import the PNGs
## as "2D Array" with the Import dock (vertical 12, VRAM compressed) and use [method from_arrays].
static func from_strips(albedo_png: String, normal_png: String, count := LAYER_COUNT, tiles := PackedFloat32Array()) -> TerrainLayerSet:
	var a_strip := Image.load_from_file(albedo_png)
	var n_strip := Image.load_from_file(normal_png)
	if a_strip == null or n_strip == null:
		push_error("TerrainLayerSet: cannot read %s or %s" % [albedo_png, normal_png])
		return null
	return from_images(_slice(a_strip, count), _slice(n_strip, count), tiles)


## The set that tools/build_layer_arrays.py wrote into [param folder] (for example "res://terrain_layers"). The editor's
## import (2D Array, VRAM compressed) is used when the PNGs have been imported, else the PNGs are read directly. Returns
## null when the folder has no such files.
static func from_folder(folder: String) -> TerrainLayerSet:
	var albedo_path := folder.path_join("terrain_albedo_h12.png")
	var normal_path := folder.path_join("terrain_normal_r12.png")
	var meta := folder.path_join("terrain_layers.json")
	if ResourceLoader.exists(albedo_path) and ResourceLoader.exists(normal_path):
		var a = load(albedo_path)
		var n = load(normal_path)
		if a is TextureLayered and n is TextureLayered:
			return from_arrays(a, n, meta)
	if FileAccess.file_exists(albedo_path) and FileAccess.file_exists(normal_path):
		var set := from_strips(ProjectSettings.globalize_path(albedo_path), ProjectSettings.globalize_path(normal_path))
		if set != null and FileAccess.file_exists(meta):
			_apply_meta(set, meta)
		return set
	return null


## A set from arrays imported by the editor (the .png strips imported as "2D Array").
## [param mean_json] is the optional terrain_layers.json next to the PNGs (tile sizes, mean colours).
static func from_arrays(albedo: TextureLayered, normal: TextureLayered, mean_json := "") -> TerrainLayerSet:
	var set := TerrainLayerSet.new()
	set.albedo_array = albedo
	set.normal_array = normal
	set.layer_count = albedo.get_layers()
	set.tile_sizes = PackedFloat32Array(DEFAULT_TILES.slice(0, set.layer_count))
	if mean_json != "" and FileAccess.file_exists(mean_json):
		_apply_meta(set, mean_json)
	while set.mean_colors.size() < set.layer_count:
		set.mean_colors.append(Color(0.4, 0.4, 0.4))
		set.mean_roughness.append(0.85)
	return set


## A ShaderMaterial for terrain_layers.gdshader with this set. [param overrides]: shader parameters by name, for example
## {"snow_line": 1500.0, "forest_amount": 0.2}.
func make_material(overrides := {}) -> ShaderMaterial:
	var material := ShaderMaterial.new()
	material.shader = load("res://addons/terrain_layers/terrain_layers.gdshader")
	apply_to(material)
	for key in overrides:
		material.set_shader_parameter(key, overrides[key])
	return material


## Writes the layers into the shader parameters of [param material] (a ShaderMaterial with terrain_layers.gdshader).
func apply_to(material: ShaderMaterial) -> void:
	material.set_shader_parameter("albedo_array", albedo_array)
	material.set_shader_parameter("normal_array", normal_array)
	material.set_shader_parameter("layer_count", layer_count)
	var tiles := PackedFloat32Array()
	var means := PackedVector3Array()
	var rough := PackedFloat32Array()
	for i in LAYER_COUNT:
		var j := mini(i, layer_count - 1)
		tiles.append(tile_sizes[j] if j < tile_sizes.size() else 3.0)
		var c := mean_colors[j] if j < mean_colors.size() else Color(0.4, 0.4, 0.4)
		means.append(Vector3(c.r, c.g, c.b))
		rough.append(mean_roughness[j] if j < mean_roughness.size() else 0.85)
	material.set_shader_parameter("layer_tile", tiles)
	material.set_shader_parameter("layer_mean", means)
	material.set_shader_parameter("layer_mean_rough", rough)


static func _apply_meta(set: TerrainLayerSet, json_path: String) -> void:
	var data = JSON.parse_string(FileAccess.get_file_as_string(json_path))
	if not data is Dictionary:
		return
	var layers: Array = data.get("layers", [])
	set.mean_colors = PackedColorArray()
	set.mean_roughness = PackedFloat32Array()
	for i in mini(layers.size(), set.layer_count):
		var layer: Dictionary = layers[i]
		var m: Array = layer.get("mean_albedo_srgb", [0.4, 0.4, 0.4])
		set.mean_colors.append(Color(m[0], m[1], m[2]))
		set.mean_roughness.append(float(layer.get("mean_roughness", 0.85)))
		if layer.has("tile_m") and i < set.tile_sizes.size():
			set.tile_sizes[i] = float(layer["tile_m"])


static func _slice(strip: Image, count: int) -> Array[Image]:
	var size := strip.get_width()
	var result: Array[Image] = []
	if strip.get_height() != size * count:
		push_error("TerrainLayerSet: the strip must be %d x %d, it is %d x %d" % [size, size * count, size, strip.get_height()])
		return result
	for i in count:
		result.append(strip.get_region(Rect2i(0, i * size, size, size)))
	return result


## Mean of an image; the colour channels are averaged in linear light when [param srgb] (and given back as sRGB).
static func _mean_color(image: Image, srgb: bool) -> Color:
	var sum := Color(0, 0, 0, 0)
	for y in image.get_height():
		for x in image.get_width():
			var c := image.get_pixel(x, y)
			if srgb:
				c = c.srgb_to_linear()
			sum += c
	sum /= float(image.get_width() * image.get_height())
	return sum.linear_to_srgb() if srgb else sum
