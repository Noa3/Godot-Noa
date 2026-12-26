@tool
class_name TextureGraph
extends Resource
## A procedural texture recipe (a Material Maker compatible graph) and the settings for
## turning it into textures.
##
## The game ships only the recipe. [method generate] renders it on the GPU while loading
## (or later, through [TextureGraphs]), builds mipmaps and returns the textures.
##
## Three ways to use a graph (the developer picks one per graph):
## 1. Bake: [method bake_to_files] writes normal image files in the editor. Set [member baked_folder]
##    and the game loads those files; no generation, no node library in the export.
## 2. Generate at start: [code]var result = await graph.generate()[/code].
## 3. Generate during the game: [code]TextureGraphs.request(graph, priority)[/code], a queue that
##    works in the background.

## Version of the generated data. Part of the cache key, raise it when output changes.
const OUTPUT_VERSION : int = 1

## Material node output index per channel (outputs of the "material" node of Material Maker).
const OUTPUT_ALBEDO : int = 0
const OUTPUT_ORM : int = 1
const OUTPUT_EMISSION : int = 2
const OUTPUT_NORMAL : int = 3
const OUTPUT_HEIGHT : int = 8
const OUTPUT_SSS : int = 5

## Input ports of the material node.
const INPUT_ALBEDO : int = 0
const INPUT_METALLIC : int = 1
const INPUT_ROUGHNESS : int = 2
const INPUT_EMISSION : int = 3
const INPUT_NORMAL : int = 4
const INPUT_AO : int = 5
const INPUT_DEPTH : int = 6
const INPUT_OPACITY : int = 7
const INPUT_SSS : int = 8

@export_file("*.ptex") var recipe_path : String = ""
## Alternative to [member recipe_path]: the recipe as JSON text, stored in this resource.
@export_multiline var recipe_text : String = ""
## Texture size as a power of two (10 = 1024). 0 takes the size set in the recipe.
@export_range(0, 13) var size_log2 : int = 0
## Random seed of the graph. -1 keeps the seed stored in the recipe.
@export var seed : int = -1
## Values of the graph's exposed parameters, by the label used in the recipe.
@export var parameters : Dictionary = {}
## Build mipmaps (needed for good looking minification).
@export var generate_mipmaps : bool = true
## Keep finished textures under user:// and reuse them while the recipe, size, seed and
## parameters stay the same.
@export var use_cache : bool = true
## Folder with baked files (see [method bake_to_files]). When it holds the textures, they are
## loaded instead of generated.
@export_dir var baked_folder : String = ""


func get_recipe_text() -> String:
	if not recipe_text.is_empty():
		return recipe_text
	if not recipe_path.is_empty():
		var file : FileAccess = FileAccess.open(recipe_path, FileAccess.READ)
		if file != null:
			return file.get_as_text()
	return ""

## Project textures the recipe reads (Texture Input nodes), as res:// paths.
func get_input_textures() -> PackedStringArray:
	var found : Dictionary = {}
	var text : String = get_recipe_text()
	if not text.is_empty():
		collect_input_textures(JSON.parse_string(text), found)
	var paths : PackedStringArray = PackedStringArray(found.keys())
	paths.sort()
	return paths

## Finds the files named by Texture Input nodes in parsed recipe data (also inside graphs in graphs).
static func collect_input_textures(value : Variant, found : Dictionary) -> void:
	if value is Dictionary:
		if value.get("type") == "texture_input":
			var path : Variant = value.get("parameters", {}).get("texture", "")
			if path is String and not path.is_empty():
				found[path] = true
		for k in value.keys():
			collect_input_textures(value[k], found)
	elif value is Array:
		for v in value:
			collect_input_textures(v, found)

func get_cache_key(size : int) -> String:
	var ctx : HashingContext = HashingContext.new()
	ctx.start(HashingContext.HASH_SHA256)
	ctx.update(get_recipe_text().to_utf8_buffer())
	# A changed input picture must not give a cached result.
	for path in get_input_textures():
		ctx.update(path.to_utf8_buffer())
		if FileAccess.file_exists(path):
			ctx.update(FileAccess.get_sha256(path).to_utf8_buffer())
	ctx.update(var_to_bytes([size, seed, parameters, generate_mipmaps, OUTPUT_VERSION]))
	return ctx.finish().hex_encode().left(32)

## Create the textures. Needs a RenderingDevice (Forward+ or Mobile renderer); with the
## Compatibility renderer use baked files.
func generate(size_override : int = 0) -> TextureGraphResult:
	return await TextureGraphs.generate_now(self, size_override)

## Writes the textures as image files [code]<prefix>_albedo.png[/code] and so on. The editor
## imports them like any other texture (including VRAM compression). Returns the written paths.
func bake_to_files(prefix : String, size_override : int = 0) -> PackedStringArray:
	var result : TextureGraphResult = await TextureGraphs.generate_now(self, size_override, true)
	var paths : PackedStringArray = PackedStringArray()
	if result == null:
		return paths
	for channel in result.images.keys():
		var image : Image = result.images[channel].duplicate()
		if image.has_mipmaps():
			image.clear_mipmaps()
		var path : String = prefix + "_" + channel
		if channel == "height":
			path += ".exr"
			image.save_exr(path, true)
		else:
			path += ".png"
			image.save_png(path)
		paths.push_back(path)
	return paths

## Loads the baked files of [member baked_folder] if they exist.
func load_baked() -> TextureGraphResult:
	if baked_folder.is_empty():
		return null
	var result : TextureGraphResult = TextureGraphResult.new()
	var base : String = baked_folder.path_join(resource_path.get_file().get_basename() if not resource_path.is_empty() else recipe_path.get_file().get_basename())
	for channel in ["albedo", "orm", "emission", "normal", "height", "sss"]:
		for ext in ["png", "exr"]:
			var path : String = "%s_%s.%s" % [base, channel, ext]
			if ResourceLoader.exists(path):
				result.textures[channel] = load(path)
				break
	if result.textures.is_empty():
		return null
	result.from_baked_files = true
	return result
