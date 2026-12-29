@tool
class_name ImpostorAtlas
extends Resource
## The baked pictures of one or more objects ("variants") seen from up to grid x grid directions, plus what
## the impostor shader needs to draw them. Made by [ImpostorBaker]; save it with [method save_to] and
## load it as a normal resource.
##
## Format: the pictures of all variants live in one shared array of pages ([member albedo], [member normal]).
## A page holds [member page_frames] x [member page_frames] frames. Which slot of the pages holds the
## picture of a view is listed per variant in "slots" (-1 = this view was not baked, the shader then uses the
## nearest baked one). Atlases saved by the first version of this package (no [member page_frames], one
## layer per variant with the full grid) still load: they are read as identity slots.

## Frames per side: a variant is seen from at most grid x grid directions.
@export var grid := 8
## Pixels per picture.
@export var frame := 128
## Frames per page side. 0 = first format: one layer per variant, page_frames = grid.
@export var page_frames := 0
## Albedo (sRGB) with coverage in alpha, one layer per page.
@export var albedo: Texture2DArray
## Object-space normals (n * 0.5 + 0.5). Alpha = depth along the view direction when the variant has
## "parallax" > 0 (0 = nearest to the camera, 1 = farthest, across the bounding sphere's diameter).
@export var normal: Texture2DArray
## Renderer and package version that baked this atlas, for example "forward_plus;1.1.3". Empty for atlases
## baked before 1.1.2.
@export var baked_by := ""
var _dark_checked := false
## Per variant: {center: Vector3, radius: float, height: float, through: float,
## sphere: bool (views from all sides, else the upper hemisphere), parallax: float (0 = off),
## slots: PackedInt32Array (grid x grid, -1 = not baked; absent = all baked, first format)}.
## Center and radius are the bounding sphere in model units, height is the model height in meters.
@export var variants: Array[Dictionary] = []

const MAX_VARIANTS := 64
const SHADER := preload("res://addons/lod_kit/impostor.gdshader")


## Frames per page side as the shader sees it.
func get_page_frames() -> int:
	return page_frames if page_frames > 0 else grid


## The slot of view [param k] (= i + j * grid) of variant [param variant], or -1.
func get_slot(variant: int, k: int) -> int:
	var slots: PackedInt32Array = variants[variant].get("slots", PackedInt32Array())
	if slots.is_empty():
		return variant * grid * grid + k
	return slots[k]


## How many pictures are stored.
func get_frame_count() -> int:
	var n := 0
	for i in variants.size():
		for k in grid * grid:
			if get_slot(i, k) >= 0:
				n += 1
	return n


## The lookup table of the shader: one row per variant, one pixel per view: slot in R (low) and G (high),
## B = 255 when the view exists.
func make_view_table() -> Image:
	var image := Image.create_empty(grid * grid, maxi(variants.size(), 1), false, Image.FORMAT_RGBA8)
	for i in variants.size():
		for k in grid * grid:
			var slot := get_slot(i, k)
			if slot >= 0:
				image.set_pixel(k, i, Color8(slot & 255, (slot >> 8) & 255, 255, 255))
			else:
				image.set_pixel(k, i, Color8(0, 0, 0, 255))
	return image


## True when the baked normals are too dark to be right: atlases baked in the Compatibility renderer before
## package 1.1.2 stored them linearised twice, which draws the impostors black or not at all. Reads a sample of
## the first normal page (not possible for block-compressed pages, which return false). Bake again to fix it.
func normals_look_dark() -> bool:
	if normal == null or albedo == null or normal.get_layers() == 0:
		return false
	var n: Image = normal.get_layer_data(0)
	var a: Image = albedo.get_layer_data(0)
	if n.is_compressed() or a.is_compressed():
		return false
	var sum := 0.0
	var count := 0
	var step := maxi(1, n.get_width() * n.get_height() / 4096)
	for i in range(0, n.get_width() * n.get_height(), step):
		var x := i % n.get_width()
		var y := i / n.get_width()
		if a.get_pixel(x, y).a > 0.5:
			var c := n.get_pixel(x, y)
			sum += (c.r + c.g + c.b) / 3.0
			count += 1
	return count > 16 and sum / count < 0.42


## A ready ShaderMaterial for the impostor quads. [param band] is the distance band of the impostors for
## a 25 m object: fade in over x..y, fade out over z..w.
func make_material(band := Vector4(130.0, 150.0, 5600.0, 6000.0)) -> ShaderMaterial:
	assert(variants.size() <= MAX_VARIANTS, "an impostor atlas holds at most %d variants" % MAX_VARIANTS)
	var info := PackedVector4Array()
	var lod_info := PackedVector4Array()
	info.resize(MAX_VARIANTS)
	lod_info.resize(MAX_VARIANTS)
	for i in variants.size():
		var v := variants[i]
		var c: Vector3 = v.get("center", Vector3.ZERO)
		info[i] = Vector4(c.x, c.y, c.z, float(v.get("radius", 1.0)))
		lod_info[i] = Vector4(float(v.get("height", 10.0)), float(v.get("through", 0.0)),
				1.0 if v.get("sphere", false) else 0.0, float(v.get("parallax", 0.0)))
	# a pixel read-back: only in the editor and debug builds, and once per atlas, never in an exported release
	if not _dark_checked and baked_by.is_empty() and OS.is_debug_build():
		_dark_checked = true
		if normals_look_dark():
			push_warning("LOD Kit: this impostor atlas has too dark normals (baked in the Compatibility renderer before " +
					"package 1.1.2?). Bake it again, otherwise the impostors look black.")
	var material := ShaderMaterial.new()
	material.shader = SHADER
	material.set_shader_parameter("albedo_tex", albedo)
	material.set_shader_parameter("normal_tex", normal)
	material.set_shader_parameter("view_table", ImageTexture.create_from_image(make_view_table()))
	material.set_shader_parameter("variant_info", info)
	material.set_shader_parameter("variant_lod", lod_info)
	material.set_shader_parameter("grid", float(grid))
	material.set_shader_parameter("page_frames", float(get_page_frames()))
	material.set_shader_parameter("band", band)
	return material


## Saves the atlas as a resource (use a .res path: a .tres writes every pixel as text).
func save_to(path: String) -> Error:
	return ResourceSaver.save(self, path)
