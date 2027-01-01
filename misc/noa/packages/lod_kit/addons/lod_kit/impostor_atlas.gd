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
## Renderer and package version that baked this atlas, for example "forward_plus;1.2.0". Empty for atlases
## baked before 1.1.2.
@export var baked_by := ""
var _dark_checked := false
## Per variant: {center: Vector3, radius: float, height: float, through: float,
## sphere: bool (views from all sides, else the upper hemisphere), parallax: float (0 = off),
## slots: PackedInt32Array (grid x grid, -1 = not baked; absent = all baked, first format)}.
## Center and radius are the bounding sphere in model units, height is the model height in meters.
@export var variants: Array[Dictionary] = []
## Silhouette strips for the tight impostor quads (see [method ImpostorMath.strips_of_picture]): per variant,
## per patch of four neighbouring views ((grid - 1) x (grid - 1), index i + j * (grid - 1)), per band, two
## bytes (column min, column max of what the object covers seen from any direction in the patch).
## Empty = atlases baked before 1.2, which are drawn with one full quad as before.
@export var strips := PackedByteArray()
## The baker raised the alpha of the mip levels to keep the coverage (option alpha_mips).
@export var alpha_mips := false
## Bands per picture in [member strips] (0 = none).
@export var strip_bands := 0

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


## Number of patches (four neighbouring views) of the strip table.
func get_patch_count() -> int:
	return (grid - 1) * (grid - 1)


## True when the impostors can be drawn as tight strips: the atlas has the strip records and the strip table
## fits the width every renderer has.
func has_strips() -> bool:
	return strip_bands > 0 and strips.size() == variants.size() * get_patch_count() * strip_bands * 2 \
			and get_patch_count() * strip_bands <= ImpostorMath.STRIP_MAX_WIDTH


## The strip table of the shader: one row per variant, one pixel per patch and band: (column min, column max)
## of the silhouette in 1/255 of the quad width.
func make_strip_table() -> Image:
	return Image.create_from_data(get_patch_count() * strip_bands, maxi(variants.size(), 1), false, Image.FORMAT_RG8, strips)


## The mesh of the tight impostor quads: [param bands] horizontal strips, UV2.x = number of the strip, UV.y
## counts from the top of the quad. The shader sets the position of every corner itself.
static func make_strip_mesh(bands: int) -> ArrayMesh:
	var vertices := PackedVector3Array()
	var uvs := PackedVector2Array()
	var uv2s := PackedVector2Array()
	var indices := PackedInt32Array()
	for b in bands:
		var top := float(b) / bands
		var bottom := float(b + 1) / bands
		var n := vertices.size()
		vertices.append_array([Vector3(-0.5, 0.5 - top, 0.0), Vector3(0.5, 0.5 - top, 0.0),
				Vector3(-0.5, 0.5 - bottom, 0.0), Vector3(0.5, 0.5 - bottom, 0.0)])
		uvs.append_array([Vector2(0.0, top), Vector2(1.0, top), Vector2(0.0, bottom), Vector2(1.0, bottom)])
		for i in 4:
			uv2s.append(Vector2(b, 0.0))
		indices.append_array([n, n + 1, n + 2, n + 2, n + 1, n + 3])
	var arrays := []
	arrays.resize(Mesh.ARRAY_MAX)
	arrays[Mesh.ARRAY_VERTEX] = vertices
	arrays[Mesh.ARRAY_TEX_UV] = uvs
	arrays[Mesh.ARRAY_TEX_UV2] = uv2s
	arrays[Mesh.ARRAY_INDEX] = indices
	var mesh := ArrayMesh.new()
	mesh.add_surface_from_arrays(Mesh.PRIMITIVE_TRIANGLES, arrays)
	return mesh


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
## a 25 m object: fade in over x..y, fade out over z..w. [param tight] draws them as strips (use the mesh of
## [method make_strip_mesh]; needs [method has_strips], otherwise it is ignored and a plain quad is meant).
## [param parallax_min_pixels]: the parallax step fades out for impostors smaller than this on the screen
## (full from this size, none below half of it; 0 = never). [param strip_min_pixels]: with [param tight], the
## strip mesh draws the impostors from this size on the screen; make a second material with [param tight] false
## and the same value for the plain quad mesh, which then draws the smaller ones (0 = strips for all sizes).
func make_material(band := Vector4(130.0, 150.0, 5600.0, 6000.0), tight := false, parallax_min_pixels := 0.0, strip_min_pixels := 0.0) -> ShaderMaterial:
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
	material.set_shader_parameter("frame_px", float(frame))
	material.set_shader_parameter("parallax_min_px", parallax_min_pixels)
	material.set_shader_parameter("strip_min_px", strip_min_pixels if has_strips() else 0.0)
	if tight and has_strips():
		material.set_shader_parameter("strip_table", ImageTexture.create_from_image(make_strip_table()))
		material.set_shader_parameter("strip_bands", float(strip_bands))
		# boosted mip alpha reaches further beyond the edge of a picture
		material.set_shader_parameter("strip_margin", 4.0 if alpha_mips else 2.0)
	return material


## Saves the atlas as a resource (use a .res path: a .tres writes every pixel as text).
func save_to(path: String) -> Error:
	return ResourceSaver.save(self, path)
