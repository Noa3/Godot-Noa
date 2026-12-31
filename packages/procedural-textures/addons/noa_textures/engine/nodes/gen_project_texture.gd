@tool
extends MMGenTexture
class_name MMGenProjectTexture
## Input node: a texture file of the project (colour, data, or a normal map) as a graph input.
##
## The file is read from the project (res://...) as it is, from the source image if that file is
## there, otherwise from the imported texture. A normal map is turned into the internal format of the
## graph here: two-channel maps (BC5, RG8) get their blue rebuilt, and DirectX maps (green down) are
## flipped to OpenGL (green up, what Godot uses). Any size works; the graph samples it like any other input.

enum Kind { COLOR_OR_DATA, NORMAL_OPENGL, NORMAL_DIRECTX }

var two_channel : bool = false
var loaded_path : String = ""
var load_error : String = ""
var image_size : Vector2i = Vector2i(1, 1)


func get_type() -> String:
	return "texture_input"

func get_type_name() -> String:
	return "Texture Input"

func get_description() -> String:
	return "A texture of the project as input: colour, data (height, mask, roughness), or a normal map in OpenGL or DirectX form."

func get_parameter_defs() -> Array:
	return [
		{ name="texture", type="image_path", label="Texture", default="", shortdesc="Texture", longdesc="A picture of the project, for example res://textures/brick_normal.png" },
		{ name="kind", type="enum", label="Kind", default=0, shortdesc="Kind", longdesc="What the picture holds. Normal maps are read with the correct direction and, for two-channel files, with the blue rebuilt.",
			values=[ { name="Colour or data", value="color" }, { name="Normal map (OpenGL, green up)", value="gl" }, { name="Normal map (DirectX, green down)", value="dx" } ] },
		{ name="clamp", type="boolean", label="Clamp", default=false, shortdesc="Clamp", longdesc="Do not repeat the picture outside the square" },
		{ name="filter", type="boolean", label="Filter", default=true, shortdesc="Filter", longdesc="Smooth when scaled; off keeps hard pixels" },
	]

func get_input_defs() -> Array:
	return []

## A hint when the file name says one thing and the setting another (the picture itself cannot tell).
func get_hint() -> String:
	if load_error != "":
		return load_error
	var kind : int = int(get_parameter("kind"))
	var file : String = String(get_parameter("texture")).get_file().to_lower()
	if kind == Kind.NORMAL_OPENGL and (file.contains("_dx") or file.contains("directx") or file.contains("-dx")):
		return "The file name says DirectX, but the kind is OpenGL. If the relief looks inverted, choose DirectX."
	if kind == Kind.NORMAL_DIRECTX and (file.contains("_gl") or file.contains("opengl") or file.contains("-gl")):
		return "The file name says OpenGL, but the kind is DirectX. If the relief looks inverted, choose OpenGL."
	if kind == Kind.COLOR_OR_DATA and (file.contains("normal") or file.ends_with("_n.png")):
		return "The file looks like a normal map. Set the kind to a normal map."
	return ""

func get_adjusted_uv(uv : String) -> String:
	uv = "clamp(%s, 0.0, 1.0)" % uv if get_parameter("clamp") else "mod(%s, 1.0)" % uv
	if not get_parameter("filter"):
		var size : Vector2i = image_size
		var tex_size : String = "vec2(%d.0, %d.0)" % [maxi(size.x, 1), maxi(size.y, 1)]
		uv = "(floor(fract(%s) * %s) + vec2(0.5)) / %s" % [uv, tex_size, tex_size]
	return uv

func set_parameter(n : String, v) -> void:
	super.set_parameter(n, v)
	if n == "texture":
		_load(String(v))

func _deserialize(data : Dictionary) -> void:
	# parameters are applied through set_parameter by the base class; nothing else is stored
	pass

func _load(path : String) -> void:
	load_error = ""
	two_channel = false
	loaded_path = path
	if path == "":
		texture.set_texture(null)
		return
	var image : Image = load_image(path)
	if image == null:
		load_error = "Cannot read the texture %s" % path
		push_warning("NoaTextures: " + load_error)
		return
	two_channel = _looks_two_channel(image)
	image_size = image.get_size()
	texture.set_texture(ImageTexture.create_from_image(image))
	mm_deps.dependency_update("o%d_tex" % get_instance_id(), texture)

## Reads a project picture. The source file is used when it exists (also in an exported game, where
## the export plugin ships it); otherwise the imported texture is decompressed.
static func load_image(path : String) -> Image:
	var image : Image = null
	if FileAccess.file_exists(path):
		var bytes : PackedByteArray = FileAccess.get_file_as_bytes(path)
		image = Image.new()
		var err : int = ERR_FILE_UNRECOGNIZED
		match path.get_extension().to_lower():
			"png": err = image.load_png_from_buffer(bytes)
			"jpg", "jpeg": err = image.load_jpg_from_buffer(bytes)
			"webp": err = image.load_webp_from_buffer(bytes)
			"tga": err = image.load_tga_from_buffer(bytes)
			"bmp": err = image.load_bmp_from_buffer(bytes)
			"exr", "hdr", "svg", "dds": err = ERR_FILE_UNRECOGNIZED   # not readable from a buffer: use the imported texture
		if err != OK:
			image = null
	if image == null and ResourceLoader.exists(path):
		var tex = load(path)
		if tex is Texture2D:
			image = tex.get_image()
			if image != null and image.is_compressed():
				image.decompress()
	if image != null and image.get_width() > 0:
		# The generator takes half or full float pictures; 8 bit values fit half floats exactly.
		if image.get_format() != Image.FORMAT_RGBAH and image.get_format() != Image.FORMAT_RGBAF:
			image.convert(Image.FORMAT_RGBAH)
		return image
	return null

## True when the blue channel carries no information while red and green do: a two-channel normal map
## (the import of "normal map" textures stores only x and y).
static func _looks_two_channel(image : Image) -> bool:
	var small : Image = image.duplicate()
	small.resize(32, 32, Image.INTERPOLATE_NEAREST)
	var max_blue : float = 0.0
	var spread : float = 0.0
	for y in 32:
		for x in 32:
			var c : Color = small.get_pixel(x, y)
			max_blue = maxf(max_blue, c.b)
			spread = maxf(spread, absf(c.r - 0.5) + absf(c.g - 0.5))
	return max_blue < 0.02 and spread > 0.002

func _get_shader_code(uv : String, output_index : int, context : MMGenContext) -> ShaderCode:
	var rv : ShaderCode = _get_shader_code_lod(uv, output_index, context)
	var kind : int = int(get_parameter("kind"))
	if kind == Kind.COLOR_OR_DATA:
		return rv
	var raw : String = rv.output_values["rgba"]
	var fixed : String = raw + "_nm"
	if rv.code != "":
		var lines : String = ""
		lines += "vec4 %s_in = %s;\n" % [fixed, raw]
		if two_channel:
			# rebuild z from x and y
			lines += "%s_in.b = sqrt(max(0.0, 1.0 - dot(%s_in.rg * 2.0 - 1.0, %s_in.rg * 2.0 - 1.0))) * 0.5 + 0.5;\n" % [fixed, fixed, fixed]
		# internal format: x and z flipped; DirectX also flips green
		if kind == Kind.NORMAL_DIRECTX:
			lines += "vec4 %s = vec4(1.0 - %s_in.r, 1.0 - %s_in.g, 1.0 - %s_in.b, 1.0);\n" % [fixed, fixed, fixed, fixed]
		else:
			lines += "vec4 %s = vec4(1.0 - %s_in.r, %s_in.g, 1.0 - %s_in.b, 1.0);\n" % [fixed, fixed, fixed, fixed]
		rv.code += lines
	rv.output_values["rgba"] = fixed
	return rv
