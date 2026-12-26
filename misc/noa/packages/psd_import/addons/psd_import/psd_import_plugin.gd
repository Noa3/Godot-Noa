@tool
extends EditorImportPlugin
## Imports .psd files as textures; the layers become slices.

const Reader := preload("psd_reader.gd")


func _get_importer_name() -> String:
	return "godot_noa.psd"


func _get_visible_name() -> String:
	return "Photoshop (Texture2D)"


func _get_recognized_extensions() -> PackedStringArray:
	return PackedStringArray(["psd"])


func _get_save_extension() -> String:
	return "res"


func _get_resource_type() -> String:
	return "ImageTexture"


func _get_priority() -> float:
	return 1.0


func _get_import_order() -> int:
	return 0


func _get_preset_count() -> int:
	return 1


func _get_preset_name(_preset: int) -> String:
	return "Default"


func _get_import_options(_path: String, _preset: int) -> Array[Dictionary]:
	return [
		{"name": "include_hidden_layers", "default_value": false},
	]


func _get_option_visibility(_path: String, _option: StringName, _options: Dictionary) -> bool:
	return true


func _import(source_file: String, save_path: String, options: Dictionary, _platform_variants: Array[String], _gen_files: Array[String]) -> Error:
	var parsed := Reader.read(FileAccess.get_file_as_bytes(source_file))
	if parsed["error"] != "":
		push_error("%s: %s" % [source_file, parsed["error"]])
		return ERR_FILE_CORRUPT
	var texture := build_texture(parsed, bool(options.get("include_hidden_layers", false)))
	return ResourceSaver.save(texture, "%s.%s" % [save_path, _get_save_extension()])


## The merged picture as a texture. The layers are in the metadata "psd_layers" ({name, rect}) and, when the editor has the
## SpriteSheet class, as slices of a SpriteSheet in the metadata "sprite_sheet". Layers that are empty (no size) are left out.
static func build_texture(parsed: Dictionary, include_hidden_layers := false) -> ImageTexture:
	var texture := ImageTexture.create_from_image(parsed["image"])
	var list: Array = []
	for layer in parsed["layers"]:
		var rect: Rect2i = layer["rect"]
		if rect.size.x <= 0 or rect.size.y <= 0 or String(layer["name"]).is_empty():
			continue
		if not layer["visible"] and not include_hidden_layers:
			continue
		list.append({"name": layer["name"], "rect": rect})
	texture.set_meta("psd_layers", list)
	if not list.is_empty() and ClassDB.class_exists("SpriteSheet") and ClassDB.class_exists("SpriteSlice"):
		var sheet: Resource = ClassDB.instantiate("SpriteSheet")
		sheet.set("texture", texture)
		for entry in list:
			var slice: Resource = ClassDB.instantiate("SpriteSlice")
			slice.set("slice_name", entry["name"])
			slice.set("rect", entry["rect"])
			sheet.call("add_slice", slice)
		texture.set_meta("sprite_sheet", sheet)
	return texture
